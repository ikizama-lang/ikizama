// The language server: what changes the text: the renames, the fixes, the formatting.
#include "serverimpl.h"

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/semanticmodel.h>
#include <ikizama/project/sources.h>

#include <algorithm>
#include <map>
#include <cctype>

namespace ikizama::core::lsp {

namespace {

bool isIdentifier(const std::string& name)
{
    if (name.empty() || std::isdigit(static_cast<unsigned char>(name.front()))) {
        return false;
    }

    return std::all_of(
        name.begin(), name.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
}

} // namespace

Value Server::Impl::prepareRename(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto& model = analysis.model();
    const auto occurrence = model.symbolAt(analysis.file, offsetOf(analysis, params["position"]));

    if (!occurrence) {
        return Value();
    }

    const auto& symbol = model.symbol(occurrence->symbol);

    if (!symbol.declaration || !symbol.library.empty()) {
        throw RequestError{REQUEST_FAILED,
                           "`" + symbol.name + "` is not declared in the program: it cannot be renamed"};
    }

    if (symbol.kind == SymbolKind::Module) {
        // The name of a module is its file name, unless it is given with `as`.
        const auto& source = model.sources().at(static_cast<std::size_t>(symbol.declaration->fileId));
        std::string written;
        source.text(*symbol.declaration).toUTF8String(written);

        if (written != symbol.name) {
            throw RequestError{REQUEST_FAILED, "the name of the module is its file name: give it a name with `as`"};
        }
    }

    // U19: from the name of a handler (`onOpened`) the editor asks the new name of the signal.
    return Value::makeObject({{"range", range(analysis, occurrence->span)}, {"placeholder", symbol.name}});
}

Value Server::Impl::rename(const Value& params)
{
    std::ignore = prepareRename(params);
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto& model = analysis.model();
    const auto occurrence = model.symbolAt(analysis.file, offsetOf(analysis, params["position"]));

    if (!occurrence) {
        throw RequestError{REQUEST_FAILED, "no symbol at this position"};
    }

    const auto& symbol = model.symbol(occurrence->symbol);
    const auto& newName = params["newName"].asString();

    if (symbol.kind == SymbolKind::Label) {
        if (!newName.starts_with("@") || !isIdentifier(newName.substr(1))) {
            throw RequestError{REQUEST_FAILED, "`" + newName + "` is not a label: write `@name`"};
        }
    }
    else if (!isIdentifier(newName) || isKeyword(newName)) {
        throw RequestError{REQUEST_FAILED, "`" + newName + "` is not a valid name"};
    }

    // U19: E0261, E0129.
    if (symbol.kind == SymbolKind::Property && newName.size() > 2 && newName.starts_with("on") && newName[2] >= 'A' &&
        newName[2] <= 'Z') {
        throw RequestError{REQUEST_FAILED, "`" + newName + "` is the name of a handler"};
    }

    if (symbol.kind == SymbolKind::Object && (newName == "self" || newName == "parent")) {
        throw RequestError{REQUEST_FAILED, "`" + newName + "` is an object in the tree of a component"};
    }

    if (newName == symbol.name) {
        return Value::makeObject({{"changes", Value::makeObject()}});
    }

    // E0201: the new name is declared in the same scope.
    for (const auto& scope : model.scopes()) {
        if (std::find(scope.symbols.begin(), scope.symbols.end(), symbol.id) == scope.symbols.end()) {
            continue;
        }

        for (const auto other : scope.symbols) {
            if (other != symbol.id && model.symbol(other).name == newName) {
                throw RequestError{REQUEST_FAILED, "`" + newName + "` is already declared in the same scope"};
            }
        }
    }

    // A use of the symbol would find another declaration with the new name, declared in a scope inside the one of the
    // symbol; or a use of another symbol with the new name would find the renamed one, declared inside its scope.
    const auto scopeOf = [&model](SemanticModel::SymbolId id) -> std::optional<SemanticModel::ScopeId> {
        for (const auto& scope : model.scopes()) {
            if (std::find(scope.symbols.begin(), scope.symbols.end(), id) != scope.symbols.end()) {
                return scope.id;
            }
        }

        return std::nullopt;
    };
    // True when outer encloses inner (strictly).
    const auto encloses = [&model](std::optional<SemanticModel::ScopeId> outer,
                                   std::optional<SemanticModel::ScopeId> inner) {
        if (!outer || !inner) {
            return false;
        }

        for (auto current = model.scopes().at(*inner).parent; current; current = model.scopes().at(*current).parent) {
            if (*current == *outer) {
                return true;
            }
        }

        return false;
    };
    const auto references = model.references(symbol.id);
    const auto own = scopeOf(symbol.id);
    // U19: the members of a component are used by their names in it (`count`), elsewhere after an object (`this.count`).
    const bool ofComponent = own && model.scopes().at(*own).kind == SemanticModel::ScopeInfo::Kind::Component;
    const auto afterObject = [&model](const Span& span) {
        const auto& text = model.sources().at(static_cast<std::size_t>(span.fileId)).text();
        return span.start > 0 && text.charAt(span.start - 1) == u'.';
    };

    if (ofComponent ||
        (symbol.kind != SymbolKind::Field && symbol.kind != SymbolKind::Method && symbol.kind != SymbolKind::Label &&
         symbol.kind != SymbolKind::Property && symbol.kind != SymbolKind::Signal)) {
        for (const auto& reference : references) {
            if (ofComponent && afterObject(reference.span)) {
                continue;
            }

            for (const auto& visible : model.visibleSymbolsAt(reference.span.fileId, reference.span.start)) {
                if (visible.name == newName && visible.symbol != symbol.id && encloses(own, scopeOf(visible.symbol))) {
                    throw RequestError{
                        REQUEST_FAILED,
                        "`" + newName + "` would refer to another declaration where `" + symbol.name + "` is used"};
                }
            }
        }

        for (const auto& other : model.occurrences()) {
            if (model.symbol(other.symbol).name != newName || other.symbol == symbol.id ||
                other.role == SemanticModel::Occurrence::Role::Declaration ||
                (ofComponent && afterObject(other.span))) {
                continue;
            }

            for (const auto& visible : model.visibleSymbolsAt(other.span.fileId, other.span.start)) {
                if (visible.symbol == symbol.id && encloses(scopeOf(other.symbol), own)) {
                    throw RequestError{REQUEST_FAILED,
                                       "the renamed `" + symbol.name + "` would hide another `" + newName + "`"};
                }
            }
        }
    }

    Value changes = Value::makeObject();
    std::map<std::string, Value> edits;

    for (const auto& reference : references) {
        const auto file = static_cast<std::size_t>(reference.span.fileId);

        if (file < analysis.uris.size()) {
            edits[analysis.uris[file]].push(Value::makeObject(
                {{"range", range(analysis, reference.span)}, {"newText", reference.written(newName)}}));
        }
    }

    for (auto& [uri, list] : edits) {
        changes.set(uri, std::move(list));
    }

    return Value::makeObject({{"changes", changes}});
}

Value Server::Impl::codeAction(const Value& params)
{
    const auto& uri = params["textDocument"]["uri"].asString();
    const auto& only = params["context"]["only"].asArray();
    // A kind contains the ones below it: `source` asks for `source.fixAll.ikizama` too.
    const auto asked = [&only](const std::string& kind) {
        return std::any_of(only.begin(), only.end(), [&kind](const Value& value) {
            const auto& wanted = value.asString();
            return kind == wanted || kind.starts_with(wanted + ".");
        });
    };
    Value actions = Value::makeArray();

    if (only.empty() || asked("quickfix")) {
        const auto& analysis = this->analysis(uri);
        std::vector<Value> current;

        for (const auto& diagnostic : analysis.compilation->diagnostics.diagnostics()) {
            if (!diagnostic.fixes.empty()) {
                current.push_back(toLsp(diagnostic, analysis));
            }
        }

        for (const auto& diagnostic : params["context"]["diagnostics"].asArray()) {
            // The fixes of a diagnostic of an older text would write in the wrong place.
            const auto it = std::find_if(current.begin(), current.end(), [&diagnostic](const Value& other) {
                return other["range"] == diagnostic["range"] && other["code"] == diagnostic["code"] &&
                       other["message"] == diagnostic["message"];
            });

            if (it == current.end()) {
                continue;
            }

            bool preferred = true;

            for (const auto& fix : (*it)["data"]["fixes"].asArray()) {
                auto title = fix["title"].asString();
                title.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(title.front())));
                const bool safe = fix["safety"].asString() == "safe";
                actions.push(Value::makeObject({{"title", title},
                                                {"kind", "quickfix"},
                                                {"diagnostics", Value::makeArray({diagnostic})},
                                                {"isPreferred", safe && preferred},
                                                {"edit", Value::makeObject({{"changes", fix["changes"]}})}}));
                preferred = preferred && !safe;
            }
        }
    }

    // Only when it is asked for: it compiles the file again and again, too much for every move of the cursor.
    if (asked(FIX_ALL_KIND)) {
        auto& doc = document(uri);
        const auto [text, count] = fixed(doc);

        if (count > 0) {
            auto changes = Value::makeObject();
            changes.set(uri, lineTextEdits(doc.text, text));
            actions.push(Value::makeObject({{"title", "Fix all the problems with a safe fix"},
                                            {"kind", FIX_ALL_KIND},
                                            {"edit", Value::makeObject({{"changes", std::move(changes)}})}}));
        }
    }

    return actions;
}

std::pair<std::string, std::size_t> Server::Impl::fixed(Document& doc)
{
    // Not the cache of the documents, which keeps the tree of the text that the editor has.
    ParseCache cache;
    const auto result = ::ikizama::core::compiler::fixProgram(
        [&](const ::ikizama::core::compiler::ChangedFiles& changed) {
            const auto it = changed.find(doc.identity);
            return *analyze(doc, it != changed.end() ? it->second : doc.text, nullptr, &cache).compilation;
        },
        {false, doc.identity});
    const auto it = result.files.find(doc.identity);
    return {it != result.files.end() ? it->second : doc.text, result.count};
}

Value Server::Impl::fixAll(const Value& params)
{
    std::map<std::string, Value> edits;
    std::size_t count = 0;
    const auto fix = [&](Document& doc) {
        const auto [text, made] = fixed(doc);

        if (made > 0) {
            edits.emplace(doc.uri, lineTextEdits(doc.text, text));
            count += made;
        }
    };

    if (const auto& uri = params["textDocument"]["uri"].asString(); !uri.empty()) {
        fix(document(uri));
    }
    else {
        std::set<std::filesystem::path> seen;

        for (auto& [file, doc] : m_documents) {
            if (doc.open) {
                seen.insert(doc.identity);
                fix(doc);
            }
        }

        forEachWorkspaceFile([&](const std::filesystem::path& path) {
            Document doc;
            doc.identity = m_loader.identify(path);

            if (!seen.insert(doc.identity).second) {
                return;
            }

            if (auto text = FileModuleLoader().read(path)) {
                doc.uri = pathToUri(doc.identity);
                doc.path = path;
                doc.text = std::move(*text);
                fix(doc);
            }
        });
    }

    auto changes = Value::makeObject();

    for (auto& [uri, list] : edits) {
        changes.set(uri, std::move(list));
    }

    return Value::makeObject(
        {{"fixed", count}, {"files", edits.size()}, {"edit", Value::makeObject({{"changes", std::move(changes)}})}});
}

Value Server::Impl::formatting(const Value& params, bool range)
{
    const auto& uri = params["textDocument"]["uri"].asString();
    const auto it = m_documents.find(uri);

    if (it == m_documents.end()) {
        return Value();
    }

    const auto& text = it->second.text;
    std::optional<::ikizama::core::compiler::FormatResult> result;

    try {
        auto options = m_formatOptions;
        options.components = ::ikizama::core::compiler::isComponentFile(toUtf8(it->second.path.filename()));
        result = ::ikizama::core::compiler::formatSource(text, options);
    } catch (const ::ikizama::core::compiler::FormatterError&) {
        // A bug of the formatter: the document is not changed.
        return Value();
    }

    if (!result->text) {
        // Syntax errors (reported by the diagnostics): nothing to format.
        return Value();
    }

    std::optional<LineRange> lines;

    if (range) {
        const auto line = [&params](const char* end) {
            return static_cast<std::size_t>(std::max<std::int64_t>(0, params["range"][end]["line"].asInteger()));
        };
        lines = LineRange{line("start"), line("end") + 1};
    }

    return lineTextEdits(text, *result->text, lines);
}

} // namespace ikizama::core::lsp
