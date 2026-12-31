// The language server: what is shown of a symbol, where it is declared and used, the symbols of a document and of the workspace.
#include "serverimpl.h"

#include <ikizama/core/compiler/semanticmodel.h>

#include <algorithm>
#include <cctype>
#include <functional>
#include <tuple>

namespace ikizama::core::lsp {

namespace {

int symbolKind(SymbolKind kind)
{
    switch (kind) {
        case SymbolKind::Namespace:
            return 3;
        case SymbolKind::Module:
        case SymbolKind::Library:
            return 2;
        case SymbolKind::Class:
            return 5;
        case SymbolKind::Method:
            return 6;
        case SymbolKind::Field:
            return 8;
        case SymbolKind::Function:
        case SymbolKind::NativeFunction:
            return 12;
        case SymbolKind::Constant:
            return 14;
        case SymbolKind::TypeAlias:
        case SymbolKind::TypeParameter:
            return 26; // type parameter
        case SymbolKind::Enum:
            return 10;
        // U19.
        case SymbolKind::Property:
            return 7;
        case SymbolKind::Signal:
            return 24; // event
        case SymbolKind::Object:
            return 19;
        default:
            return 13; // variable
    }
}

} // namespace

Value Server::Impl::hover(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto& model = analysis.model();
    const auto offset = offsetOf(analysis, params["position"]);

    // T34b: the name of an attribute.
    if (const auto attribute = model.attributeAt(analysis.file, offset)) {
        const auto* definition = ::ikizama::core::compiler::findAttribute(attribute->name);
        // T78a: an attribute of a native module.
        const auto description = attribute->description ? *attribute->description
                                 : definition           ? definition->description
                                 : attribute->name.find("::") != std::string::npos
                                     ? std::string("Not an attribute of an imported module.")
                                     : std::string("Not an attribute of the language.");
        return Value::makeObject(
            {{"contents",
              Value::makeObject(
                  {{"kind", "markdown"}, {"value", markdown("#[" + attribute->name + "]", description, {})}})},
             {"range", range(analysis, attribute->span)}});
    }

    if (const auto occurrence = model.symbolAt(analysis.file, offset)) {
        const auto& symbol = model.symbol(occurrence->symbol);
        const auto& shown = model.resolve(symbol);
        // T34b: a deprecated declaration says so first.
        const auto documentation =
            shown.deprecation.empty()
                ? shown.documentation
                : "**" + shown.deprecation + "**" + (shown.documentation.empty() ? "" : "\n\n" + shown.documentation);
        return Value::makeObject(
            {{"contents",
              Value::makeObject(
                  {{"kind", "markdown"}, {"value", markdown(symbolSignature(shown), documentation, shown.library)}})},
             {"range", range(analysis, occurrence->span)}});
    }

    // T78a: a property of a class of the host: its type and its documentation.
    if (const auto member = model.memberAt(analysis.file, offset);
        member && member->kind == SemanticModel::Member::Kind::Property && member->type) {
        return Value::makeObject(
            {{"contents",
              Value::makeObject({{"kind", "markdown"},
                                 {"value",
                                  markdown(symbolSignature(memberSymbol(*member)),
                                           member->isReadOnly ? "Read-only." + (member->documentation.empty()
                                                                                    ? std::string()
                                                                                    : " " + member->documentation)
                                                              : member->documentation,
                                           {})}})}});
    }

    // T80: a method of a class of the host: its signature and its documentation. U19: a signal of a component of a
    // compiled library.
    if (const auto member = model.memberAt(analysis.file, offset);
        member && !member->symbol && member->type &&
        (member->kind == SemanticModel::Member::Kind::Method || member->kind == SemanticModel::Member::Kind::Signal)) {
        return Value::makeObject(
            {{"contents",
              Value::makeObject(
                  {{"kind", "markdown"},
                   {"value", markdown(symbolSignature(memberSymbol(*member)), member->documentation, {})}})}});
    }

    if (const auto type = model.typeAt(analysis.file, offset)) {
        // T89: `0xff` also shows its decimal value.
        const auto value = model.literalValueAt(analysis.file, offset);
        const auto code = type->toString() + (value.empty() ? "" : " = " + value);
        return Value::makeObject(
            {{"contents", Value::makeObject({{"kind", "markdown"}, {"value", markdown(code, {}, {})}})}});
    }

    return Value();
}

Value Server::Impl::definition(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto& model = analysis.model();
    const auto offset = offsetOf(analysis, params["position"]);

    const auto span = model.definition(analysis.file, offset);
    std::optional<SemanticModel::SymbolId> id;

    if (const auto occurrence = model.symbolAt(analysis.file, offset)) {
        id = occurrence->symbol;
    }
    else if (const auto member = model.memberAt(analysis.file, offset)) {
        id = member->symbol;
    }

    // T77c: a name of a library of the project, or the library itself (else its `import`).
    if (id && (!span || model.symbol(*id).kind == SymbolKind::Library)) {
        auto found =
            libraryDefinition(document(params["textDocument"]["uri"].asString()), model.resolve(model.symbol(*id)));

        if (!found.isNull()) {
            return found;
        }
    }

    return span ? location(analysis, *span) : Value();
}

Value Server::Impl::libraryDefinition(const Document& doc, const SemanticModel::SymbolInfo& symbol)
{
    const auto it = m_projects.find(doc.projectFile);
    const auto declaration = it == m_projects.end() ? std::nullopt : it->second->source.declarationOf(symbol);

    if (!declaration) {
        return Value();
    }

    const auto& [compilation, span] = *declaration;
    const auto [line, character] = compilation->model->positionOf(span.fileId, span.start);
    const auto [endLine, endCharacter] = compilation->model->positionOf(span.fileId, span.end);
    return Value::makeObject(
        {{"uri", uriOf(compilation->paths.at(static_cast<std::size_t>(span.fileId)))},
         {"range",
          Value::makeObject({{"start", position(line, character)}, {"end", position(endLine, endCharacter)}})}});
}

Value Server::Impl::references(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto& model = analysis.model();
    const auto occurrence = model.symbolAt(analysis.file, offsetOf(analysis, params["position"]));
    Value result = Value::makeArray();

    if (!occurrence) {
        return result;
    }

    const bool declarations = params["context"]["includeDeclaration"].asBool(true);

    for (const auto& reference : model.references(occurrence->symbol)) {
        if (declarations || reference.role != SemanticModel::Occurrence::Role::Declaration) {
            result.push(location(analysis, reference.span));
        }
    }

    return result;
}

Value Server::Impl::documentHighlight(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto& model = analysis.model();
    const auto occurrence = model.symbolAt(analysis.file, offsetOf(analysis, params["position"]));
    Value result = Value::makeArray();

    if (!occurrence) {
        return result;
    }

    for (const auto& reference : model.references(occurrence->symbol)) {
        if (reference.span.fileId == analysis.file) {
            const int kind = reference.role == SemanticModel::Occurrence::Role::Write  ? 3
                             : reference.role == SemanticModel::Occurrence::Role::Read ? 2
                                                                                       : 1;
            result.push(Value::makeObject({{"range", range(analysis, reference.span)}, {"kind", kind}}));
        }
    }

    return result;
}

Value Server::Impl::documentSymbol(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto convert = [&](const auto& self, const SemanticModel::DocumentSymbol& symbol) -> Value {
        auto result = Value::makeObject({{"name", symbol.name},
                                         {"kind", symbolKind(symbol.kind)},
                                         {"range", range(analysis, symbol.range)},
                                         {"selectionRange", range(analysis, symbol.selection)}});
        if (!symbol.detail.empty()) {
            result.set("detail", symbol.detail);
        }

        if (!symbol.children.empty()) {
            Value children = Value::makeArray();

            for (const auto& child : symbol.children) {
                children.push(self(self, child));
            }

            result.set("children", std::move(children));
        }

        return result;
    };
    Value result = Value::makeArray();

    for (const auto& symbol : analysis.model().documentSymbols(analysis.file)) {
        result.push(convert(convert, symbol));
    }

    return result;
}

void Server::Impl::forEachWorkspaceFile(const std::function<void(const std::filesystem::path&)>& visit) const
{
    std::size_t files = 0;

    for (const auto& root : m_roots) {
        std::error_code error;
        auto it = std::filesystem::recursive_directory_iterator(
            root, std::filesystem::directory_options::skip_permission_denied, error);

        for (; !error && it != std::filesystem::recursive_directory_iterator() && files < 2000; it.increment(error)) {
            const auto name = toUtf8(it->path().filename());

            if (it->is_directory(error)) {
                if (name.starts_with(".") || name == "out" || name == "build" || name == "node_modules") {
                    it.disable_recursion_pending();
                }

                continue;
            }

            if (it->path().extension() == ".iki" || it->path().extension() == ".ikui") {
                ++files;
                visit(it->path());
            }
        }
    }
}

Value Server::Impl::workspaceSymbol(const Value& params)
{
    // The query matches a name whose letters contain it in order, ignoring the case.
    auto query = params["query"].asString();
    std::transform(query.begin(), query.end(), query.begin(), [](unsigned char c) { return std::tolower(c); });
    const auto matches = [&query](const std::string& name) {
        std::size_t next = 0;

        for (const char c : name) {
            if (next < query.size() && std::tolower(static_cast<unsigned char>(c)) == query[next]) {
                ++next;
            }
        }

        return next == query.size();
    };

    // The declarations of a compiled file, flattened.
    const auto flatten = [&](const Analysis& analysis) {
        std::vector<Value> symbols;
        const auto walk =
            [&](const auto& self, const SemanticModel::DocumentSymbol& symbol, const std::string& container) -> void {
            auto item = Value::makeObject({{"name", symbol.name},
                                           {"kind", symbolKind(symbol.kind)},
                                           {"location", location(analysis, symbol.selection)}});
            if (!container.empty()) {
                item.set("containerName", container);
            }

            symbols.push_back(std::move(item));

            for (const auto& child : symbol.children) {
                self(self, child, container.empty() ? symbol.name : container + "::" + symbol.name);
            }
        };

        for (const auto& symbol : analysis.model().documentSymbols(analysis.file)) {
            walk(walk, symbol, {});
        }

        return symbols;
    };

    Value result = Value::makeArray();
    std::set<std::filesystem::path> seen;
    const auto add = [&](const std::vector<Value>& symbols) {
        for (const auto& symbol : symbols) {
            if (result.asArray().size() < 500 && matches(symbol["name"].asString())) {
                result.push(symbol);
            }
        }
    };

    for (auto& [uri, document] : m_documents) {
        if (document.open) {
            add(flatten(analysis(uri)));
            seen.insert(document.identity);
        }
    }

    // The other files of the workspace, compiled again only when they changed on the disk.
    forEachWorkspaceFile([&](const std::filesystem::path& path) {
        const auto identity = m_loader.identify(path);

        if (!seen.insert(identity).second) {
            return;
        }

        std::error_code error;
        const auto time = std::filesystem::last_write_time(path, error);
        auto& cached = m_workspaceSymbols[identity];

        if (cached.symbols.empty() || cached.time != time) {
            const auto text = FileModuleLoader().read(path);

            if (!text) {
                return;
            }

            Document doc;
            doc.uri = pathToUri(identity);
            doc.path = path;
            doc.identity = identity;
            doc.text = *text;
            const auto analysis = analyze(doc, doc.text, nullptr, &m_cache);
            cached.time = time;
            cached.symbols = flatten(analysis);
        }

        add(cached.symbols);
    });

    // In a stable order (the directories are not read in one).
    auto symbols = result.asArray();
    std::stable_sort(symbols.begin(), symbols.end(), [](const Value& a, const Value& b) {
        return std::tuple(a["name"].asString(),
                          a["location"]["uri"].asString(),
                          a["location"]["range"]["start"]["line"].asInteger()) <
               std::tuple(b["name"].asString(),
                          b["location"]["uri"].asString(),
                          b["location"]["range"]["start"]["line"].asInteger());
    });
    return Value(std::move(symbols));
}

Value Server::Impl::semanticTokens(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto& model = analysis.model();
    Value data = Value::makeArray();
    int previousLine = 0;
    int previousCharacter = 0;
    int32_t previousEnd = -1;

    for (const auto& occurrence : model.occurrences()) {
        if (occurrence.span.fileId != analysis.file || occurrence.span.length() <= 0 ||
            occurrence.span.start < previousEnd) {
            continue;
        }

        const auto& symbol = model.resolve(model.symbol(occurrence.symbol));
        int type = -1;
        int modifiers = 0;

        switch (symbol.kind) {
            case SymbolKind::Namespace:
            case SymbolKind::Module:
            case SymbolKind::Library:
                type = 0;
                break;
            case SymbolKind::Class:
                type = 1;
                break;
            case SymbolKind::TypeAlias:
            case SymbolKind::Enum:
            case SymbolKind::TypeParameter:
                type = 7;
                break;
            case SymbolKind::Function:
            case SymbolKind::NativeFunction:
                type = 2;
                break;
            case SymbolKind::Method:
                type = 3;
                break;
            case SymbolKind::Variable:
                type = 4;
                break;
            case SymbolKind::Constant:
                type = 4;
                modifiers |= 2;
                break;
            case SymbolKind::Parameter:
                type = 5;
                break;
            case SymbolKind::Field:
            case SymbolKind::Property:
                type = 6;
                break;
            case SymbolKind::Signal:
                type = 8;
                break;
            case SymbolKind::Object:
                type = 4;
                modifiers |= 2;
                break;
            default:
                break;
        }

        // U19: a handler has the color that the grammar gives to all of them, also the ones of the host.
        if (occurrence.spelling != SemanticModel::Occurrence::Spelling::Name) {
            continue;
        }

        // The declaration of a module named by its file is the path (a string), not a name.
        if (type < 0 || (symbol.kind == SymbolKind::Module && occurrence.span.length() != utf16Length(symbol.name))) {
            continue;
        }

        if (occurrence.role == SemanticModel::Occurrence::Role::Declaration) {
            modifiers |= 1;
        }

        if (!symbol.library.empty()) {
            modifiers |= 4;
        }

        const auto [line, character] = model.positionOf(analysis.file, occurrence.span.start);
        const auto [endLine, endCharacter] = model.positionOf(analysis.file, occurrence.span.end);

        if (endLine != line) {
            continue;
        }

        data.push(line - previousLine);
        data.push(line == previousLine ? character - previousCharacter : character);
        data.push(endCharacter - character);
        data.push(type);
        data.push(modifiers);
        previousLine = line;
        previousCharacter = character;
        previousEnd = occurrence.span.end;
    }

    return Value::makeObject({{"data", data}});
}

Value Server::Impl::inlayHint(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto& model = analysis.model();
    const auto start = model.offsetOf(analysis.file,
                                      static_cast<int32_t>(params["range"]["start"]["line"].asInteger()),
                                      static_cast<int32_t>(params["range"]["start"]["character"].asInteger()));
    const auto end = model.offsetOf(analysis.file,
                                    static_cast<int32_t>(params["range"]["end"]["line"].asInteger(1 << 30)),
                                    static_cast<int32_t>(params["range"]["end"]["character"].asInteger()));
    Value hints = Value::makeArray();

    for (const auto& symbol : model.symbols()) {
        if (!symbol.inferred || !symbol.type || !symbol.declaration || symbol.declaration->fileId != analysis.file ||
            symbol.declaration->end < start || symbol.declaration->end > end) {
            continue;
        }

        const auto [line, character] = model.positionOf(analysis.file, symbol.declaration->end);
        hints.push(Value::makeObject(
            {{"position", position(line, character)}, {"label", " : " + symbol.type->toString()}, {"kind", 1}}));
    }

    return hints;
}

} // namespace ikizama::core::lsp
