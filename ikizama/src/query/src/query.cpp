#include <ikizama/query/query.h>

#include "answers.h"
#include "outline.h"

#include <ikizama/core/common/library.h>
#include <ikizama/core/compiler/symboltext.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/project/sourceproject.h>

#include <algorithm>
#include <charconv>
#include <memory>
#include <span>
#include <stdexcept>

namespace common = ::ikizama::core::common;
namespace compiler = ::ikizama::core::compiler;
namespace driver = ::ikizama::core::driver;
namespace project = ::ikizama::project;
namespace fs = std::filesystem;

using namespace ::ikizama::query;
using common::Span;
using common::VariableType;
using compiler::symbolSignature;
using Kind = SemanticModel::SymbolInfo::Kind;
using Status = Answer::Status;

namespace {

constexpr std::pair<Question, const char*> QUESTIONS[] = {{Question::Type, "type"},
                                                          {Question::Definition, "definition"},
                                                          {Question::References, "references"},
                                                          {Question::Symbols, "symbols"},
                                                          {Question::Members, "members"},
                                                          {Question::Signature, "signature"},
                                                          {Question::Visible, "visible"},
                                                          {Question::Outline, "outline"}};

// The function whose parameter gets the type written in a question (Asker::typeNamed()).
constexpr const char* TYPE_PROBE = "ikizama_query_type";

std::string quoted(const std::string& text)
{
    return "`" + text + "`";
}

// There is nothing to answer.
struct NoAnswer
{
    std::string message;
    Status status = Status::NotFound;
};

bool isSource(const fs::path& path)
{
    return path.extension() == ".iki" || path.extension() == ".ikui";
}

// One library with its name, the others from another loader.
class OneLibrary : public common::LibraryLoader
{
public:
    OneLibrary(std::shared_ptr<const common::BytecodeReader::Program> library, const common::LibraryLoader& others)
        : m_library(std::move(library))
        , m_others(others)
    {
    }

    [[nodiscard]] std::shared_ptr<const common::BytecodeReader::Program> load(const std::string& name) const override
    {
        return name == m_library->library->name ? m_library : m_others.load(name);
    }

    [[nodiscard]] std::string describe() const override
    {
        return m_others.describe();
    }

private:
    std::shared_ptr<const common::BytecodeReader::Program> m_library;
    const common::LibraryLoader& m_others;
};

class Asker
{
public:
    Asker(const Request& request, const Options& options)
        : m_request(request)
        , m_options(options)
        , m_natives(options.natives ? options.natives : &::ikizama::core::stdlib::standardLibrary())
        , m_loader(options.loader ? *options.loader : m_files)
    {
    }

    Answer run()
    {
        try {
            if (m_request.question == Question::Outline) {
                outline();
            }
            else {
                m_path = driver::pathFromUtf8(m_request.target.file);
                m_text = read(m_path);
                compile(m_text);
                answer();
            }
        } catch (const NoAnswer& none) {
            m_answer.status = none.status;
            m_answer.message = none.message;
            m_answer.text.clear();
            m_answer.value = Value();
        }

        return std::move(m_answer);
    }

private:
    // What a question is about.
    struct Subject
    {
        // Followed through the aliases.
        const SemanticModel::SymbolInfo* symbol = nullptr;
        std::optional<SemanticModel::Member> member;
        std::optional<common::Type> type;
        // Where it is written, for a position.
        std::optional<Span> span;
    };

    const Request& m_request;
    const Options& m_options;
    const common::NativeRegistry* m_natives;
    compiler::FileModuleLoader m_files;
    const compiler::ModuleLoader& m_loader;
    Answer m_answer;
    fs::path m_path;
    std::string m_text;
    std::unique_ptr<project::SourceProject> m_project;
    bool m_projectRead = false;
    std::unique_ptr<common::FileLibraryLoader> m_libraries;
    compiler::Compilation m_compilation;
    // The file asked about.
    int32_t m_file = 0;
    std::optional<Places> m_places;

    [[nodiscard]] const SemanticModel& model() const
    {
        return *m_compilation.model;
    }

    std::string read(const fs::path& path) const
    {
        if (auto text = m_loader.read(path)) {
            return std::move(*text);
        }

        throw NoAnswer{"cannot read '" + driver::pathToUtf8(path) + "'", Status::Unreadable};
    }

    // The name of a file in the answers: the one asked about as it was given, the others from the current folder.
    [[nodiscard]] std::string shown(const fs::path& file) const
    {
        if (!m_path.empty() && file == m_loader.identify(m_path)) {
            return driver::pathToUtf8(m_path);
        }

        const auto folder = m_options.folder.empty() ? fs::path() : m_loader.identify(m_options.folder);
        const auto relative = m_path.is_absolute() || folder.empty() ? fs::path() : file.lexically_relative(folder);
        const auto text = (relative.empty() ? file : relative).generic_u8string();
        return std::string(text.begin(), text.end());
    }

    void useCompilation(compiler::Compilation compilation, int32_t file)
    {
        m_compilation = std::move(compilation);
        m_file = file;
        m_answer.errors = 0;

        for (const auto& diagnostic : m_compilation.diagnostics.diagnostics()) {
            m_answer.errors += diagnostic.severity == common::Severity::Error ? 1 : 0;
        }

        if (!m_compilation.model) {
            throw NoAnswer{"the compiler failed on this program"};
        }

        m_places.emplace(m_compilation, [this](const fs::path& path) { return shown(path); });
    }

    [[nodiscard]] compiler::CompilationOptions compilationOptions() const
    {
        compiler::CompilationOptions options;
        options.semanticModel = true;
        options.natives = m_natives;
        options.compilerOptions = m_options.compilerOptions;
        return options;
    }

    // The project of a folder, evaluated the first time; nullptr when there is none.
    project::SourceProject* projectOf(const fs::path& folder)
    {
        if (m_projectRead) {
            return m_project.get();
        }

        m_projectRead = true;
        const auto file = project::findProjectFile(m_loader.identify(folder.empty() ? fs::path(".") : folder));

        if (!file.empty()) {
            project::Environment environment;
            environment.natives = m_natives;
            environment.libraryDirectories = m_options.libraryPaths;
            m_project = std::make_unique<project::SourceProject>(
                m_loader.identify(file), std::move(environment), m_loader, nullptr);
            m_project->evaluate();

            if (m_project->error()) {
                m_answer.projectError = m_project->error()->message;
            }
        }

        return m_project.get();
    }

    const common::FileLibraryLoader& librariesNear(const fs::path& folder)
    {
        auto paths = m_options.libraryPaths;
        paths.insert(paths.begin(), folder.empty() ? fs::path(".") : folder);
        m_libraries = std::make_unique<common::FileLibraryLoader>(std::move(paths), m_natives);
        return *m_libraries;
    }

    // The file asked about, with a text, as the language server compiles it: as a part of its project, when it has one.
    void compile(const std::string& text)
    {
        auto options = compilationOptions();
        const auto identity = m_loader.identify(m_path);
        auto* owner = projectOf(m_path.parent_path());

        if (m_path.filename() == project::PROJECT_FILE || (owner && owner->files().contains(identity))) {
            options.natives = &project::projectFileNatives();
        }
        else if (owner && owner->project()) {
            const auto program =
                owner->programOf(identity, driver::pathToUtf8(m_path), m_path, text, std::move(options));
            useCompilation(
                compiler::compileProgram(program.name, program.path, program.text, m_loader, program.options),
                program.file);
            return;
        }
        else {
            options.libraries = &librariesNear(m_path.parent_path());
        }

        useCompilation(compiler::compileProgram(driver::pathToUtf8(m_path), m_path, text, m_loader, options), 0);
    }

    // --- What is asked about ---

    [[nodiscard]] int32_t offset() const
    {
        const auto [line, column] = *m_request.target.position;
        const auto& source = m_compilation.sources.at(static_cast<std::size_t>(m_file));
        const auto lines = static_cast<int>(source.lineCount());

        if (line > lines) {
            throw NoAnswer{m_request.target.file + " has " + std::to_string(lines) + (lines == 1 ? " line" : " lines")};
        }

        const auto text = source.lineText(static_cast<ikisize_t>(line - 1));
        const auto characters = text.countChar32();

        // Right after the last character too: the end of a name.
        if (column > characters + 1) {
            throw NoAnswer{"line " + std::to_string(line) + " of " + m_request.target.file + " has " +
                           std::to_string(characters) + (characters == 1 ? " character" : " characters")};
        }

        return source.lineStart(static_cast<ikisize_t>(line - 1)) + text.moveIndex32(0, column - 1);
    }

    [[nodiscard]] std::string place() const
    {
        const auto& position = *m_request.target.position;
        return m_request.target.file + ":" + std::to_string(position.line) + ":" + std::to_string(position.column);
    }

    [[nodiscard]] Subject subject()
    {
        auto found = m_request.target.position ? subjectAt(offset()) : subjectNamed(m_request.name);

        if (!found.symbol && !found.member && !found.type) {
            throw NoAnswer{m_request.target.position ? "nothing is known of " + place()
                                                     : "no " + quoted(m_request.name) + " in " + m_request.target.file};
        }

        return found;
    }

    [[nodiscard]] Subject subjectAt(int32_t offset) const
    {
        Subject found;
        const auto* expression = model().expressionAt(m_file, offset);

        if (const auto occurrence = model().symbolAt(m_file, offset)) {
            found.symbol = &model().resolve(model().symbol(occurrence->symbol));
            found.span = occurrence->span;
            found.type = found.symbol->type;

            // The use of a name: the type it has there (a union narrowed by a condition).
            if (occurrence->role != SemanticModel::Occurrence::Role::Declaration && expression &&
                expression->span.end == occurrence->span.end) {
                found.type = expression->type;
            }

            return found;
        }

        if (auto member = model().memberAt(m_file, offset)) {
            found.type = member->type;
            found.member = std::move(member);

            if (expression) {
                found.span = expression->span;
            }

            return found;
        }

        if (expression) {
            found.type = expression->type;
            found.span = expression->span;
        }

        return found;
    }

    // `geo::Point.length`: a name of the top level, or a type, then its members.
    [[nodiscard]] Subject subjectNamed(const std::string& name)
    {
        const auto dot = name.find('.');
        const auto first = name.substr(0, dot);
        Subject found;

        if (const auto* symbol = symbolNamed(first)) {
            found.symbol = symbol;
            found.type = symbol->type;
        }
        else if (auto type = typeNamed(first)) {
            found.type = std::move(type);
        }
        else {
            return found;
        }

        for (auto start = dot; start != std::string::npos;) {
            const auto end = name.find('.', start + 1);
            const auto part = name.substr(start + 1, end == std::string::npos ? end : end - start - 1);
            const auto members = found.type ? model().membersOf(*found.type) : std::vector<SemanticModel::Member>();
            const auto it =
                std::find_if(members.begin(), members.end(), [&part](const auto& m) { return m.name == part; });

            if (it == members.end()) {
                return Subject{};
            }

            found = Subject{it->symbol ? &model().symbol(*it->symbol) : nullptr, *it, it->type, std::nullopt};
            start = end;
        }

        return found;
    }

    [[nodiscard]] const SemanticModel::SymbolInfo* memberNamed(SemanticModel::ScopeId scope,
                                                               const std::string& name) const
    {
        for (const auto id : model().scopes().at(scope).symbols) {
            if (model().symbol(id).name == name) {
                return &model().resolve(model().symbol(id));
            }
        }

        return nullptr;
    }

    [[nodiscard]] std::optional<SemanticModel::ScopeId> fileScope() const
    {
        for (const auto& scope : model().scopes()) {
            if (scope.kind == SemanticModel::ScopeInfo::Kind::File &&
                std::any_of(scope.ranges.begin(), scope.ranges.end(), [this](const Span& range) {
                    return range.fileId == m_file;
                })) {
                return scope.id;
            }
        }

        return std::nullopt;
    }

    [[nodiscard]] const SemanticModel::SymbolInfo* symbolNamed(const std::string& name) const
    {
        const SemanticModel::SymbolInfo* found = nullptr;
        auto scope = fileScope();

        for (std::size_t start = 0; scope;) {
            const auto end = name.find("::", start);
            found = memberNamed(*scope, name.substr(start, end == std::string::npos ? end : end - start));

            if (!found || end == std::string::npos) {
                return found;
            }

            scope = found->members;
            start = end + 2;
        }

        return nullptr;
    }

    // A type as the file can write it (`list<geo::Point>`): the one of the parameter of a function added at its end.
    [[nodiscard]] std::optional<common::Type> typeNamed(const std::string& text)
    {
        if (text.empty() || text.find_first_of("\r\n{};=/\"#") != std::string::npos) {
            return std::nullopt;
        }

        const auto file = m_request.target.file;
        const auto errors = m_answer.errors;
        compile(m_text + "\nfun " + TYPE_PROBE + "(value : " + text + ") {}\n");
        m_answer.errors = errors;
        const auto* probe = symbolNamed(TYPE_PROBE);

        if (!probe || !probe->type || !probe->type->isFunction() || probe->type->parameters().size() != 1 ||
            probe->type->parameters().front().kind() == VariableType::None) {
            return std::nullopt;
        }

        return probe->type->parameters().front();
    }

    // --- The answers ---

    // The place where a symbol is declared, also in the sources of a library of the project; empty for the others.
    [[nodiscard]] std::string declarationText(const SemanticModel::SymbolInfo& symbol, Value& value)
    {
        if (symbol.kind == Kind::Module && symbol.moduleFile) {
            const Span start{0, 0, *symbol.moduleFile};
            m_places->add(value, start);
            return m_places->text(start);
        }

        const auto declaration = m_project && (!symbol.declaration || symbol.kind == Kind::Library)
                                     ? m_project->declarationOf(symbol)
                                     : std::nullopt;

        if (declaration) {
            const Places places(*declaration->compilation, [this](const fs::path& path) { return shown(path); });
            places.add(value, declaration->span);
            return places.text(declaration->span);
        }

        if (symbol.declaration && symbol.kind != Kind::Library) {
            m_places->add(value, *symbol.declaration);
            return m_places->text(*symbol.declaration);
        }

        return {};
    }

    void line(const std::string& text)
    {
        m_answer.text += text + "\n";
    }

    void lines(const std::string& prefix, const std::string& text)
    {
        for (const auto& each : linesOf(text)) {
            line(prefix + each);
        }
    }

    void answer()
    {
        switch (m_request.question) {
            case Question::Type:
                return type();
            case Question::Definition:
                return definition();
            case Question::References:
                return references();
            case Question::Symbols:
                return symbols();
            case Question::Members:
                return members();
            case Question::Signature:
                return signature();
            case Question::Visible:
                return visible();
            case Question::Outline:
                return;
        }
    }

    void type()
    {
        const auto asked = subject();
        std::string text;

        if (asked.type) {
            text = asked.symbol && asked.symbol->kind == Kind::TypeAlias ? asked.type->structuralString()
                                                                         : asked.type->toString();
        }
        else if (asked.symbol && !asked.symbol->overloads.empty()) {
            // A function of a library with several types.
            for (const auto& overload : asked.symbol->overloads) {
                text += (text.empty() ? "" : "\n") + overload.toString();
            }
        }
        else {
            throw NoAnswer{quoted(asked.symbol ? asked.symbol->qualifiedName : asked.member->name) + " has no type"};
        }

        auto value = Value::makeObject({{"type", text}});
        std::string where;

        if (asked.span) {
            m_places->add(value, *asked.span);
            where = m_places->text(*asked.span) + ": ";
        }

        if (m_request.target.position) {
            if (const auto literal = model().literalValueAt(m_file, offset()); !literal.empty()) {
                value.set("value", literal);
                text += " = " + literal;
            }
        }

        lines(where, text);
        m_answer.value = std::move(value);
    }

    void definition()
    {
        const auto asked = subject();

        if (!asked.symbol && !asked.member) {
            throw NoAnswer{"no name at " + place() + ": it is an expression of type " + quoted(asked.type->toString())};
        }

        const auto symbol = asked.symbol ? *asked.symbol : compiler::memberSymbol(*asked.member);
        auto value = asked.symbol ? symbolValue(symbol, nullptr) : memberValue(model(), *asked.member, nullptr);
        auto where = declarationText(symbol, value);

        if (where.empty()) {
            where = symbol.kind == Kind::Library                   ? "library"
                    : !symbol.library.empty()                      ? "library " + symbol.library
                    : asked.member && !asked.member->owner.empty() ? "class " + asked.member->owner
                                                                   : "built in";
        }

        lines(where + ": ", symbolSignature(symbol));

        if (!symbol.deprecation.empty()) {
            line("    // " + symbol.deprecation);
        }

        for (const auto& each : linesOf(symbol.documentation)) {
            line(each.empty() ? "    //" : "    // " + each);
        }

        m_answer.value = std::move(value);
    }

    void references()
    {
        const auto asked = subject();

        if (!asked.symbol) {
            throw NoAnswer{asked.member
                               ? "the uses of " + quoted(asked.member->name) +
                                     (asked.member->declaration
                                          ? " are not known: it is abstract, ask about the methods that override it"
                                          : " are not known: it is not declared in the program")
                               : "no name at " + place()};
        }

        auto list = Value::makeArray();

        for (const auto& reference : model().references(asked.symbol->id)) {
            const std::string role = reference.role == SemanticModel::Occurrence::Role::Declaration ? "declaration"
                                     : reference.role == SemanticModel::Occurrence::Role::Write     ? "write"
                                                                                                    : "read";
            auto value = Value::makeObject({{"role", role}});
            m_places->add(value, reference.span);
            const auto written = m_places->line(reference.span);
            value.set("line", written);
            list.push(std::move(value));
            line(m_places->text(reference.span) + ": " + role + ": " + written);
        }

        if (m_answer.text.empty()) {
            throw NoAnswer{quoted(asked.symbol->qualifiedName) + " is not used"};
        }

        m_answer.value =
            Value::makeObject({{"symbol", symbolValue(*asked.symbol, &*m_places)}, {"references", std::move(list)}});
    }

    Value symbolTree(const std::vector<SemanticModel::DocumentSymbol>& symbols, const std::string& indent)
    {
        auto list = Value::makeArray();

        for (const auto& symbol : symbols) {
            const auto kind = compiler::symbolKindName(symbol.kind);
            auto value = Value::makeObject({{"name", symbol.name}, {"kind", kind}});

            if (!symbol.detail.empty()) {
                value.set("type", symbol.detail);
            }

            value.set("range", m_places->range(symbol.range)).set("selectionRange", m_places->range(symbol.selection));
            const bool typed = !symbol.detail.empty() && symbol.kind != Kind::Class;
            line(m_places->text(symbol.selection) + ": " + indent + kind + " " + symbol.name +
                 (typed ? " : " + symbol.detail : ""));

            if (!symbol.children.empty()) {
                value.set("children", symbolTree(symbol.children, indent + "  "));
            }

            list.push(std::move(value));
        }

        return list;
    }

    void symbols()
    {
        m_answer.value = symbolTree(model().documentSymbols(m_file), "");

        if (m_answer.text.empty()) {
            throw NoAnswer{m_request.target.file + " declares nothing"};
        }
    }

    void addSymbol(Value& list, const SemanticModel::SymbolInfo& symbol)
    {
        list.push(symbolValue(symbol, &*m_places));
        lines("", symbolSignature(symbol));
    }

    void addMembers(Value& list, const std::vector<SemanticModel::Member>& members)
    {
        for (const auto& member : members) {
            if (member.isPublic || m_request.all) {
                list.push(memberValue(model(), member, &*m_places));
                line(std::string(member.isPublic      ? ""
                                 : member.isProtected ? "protected "
                                                      : "private ") +
                     symbolSignature(compiler::memberSymbol(member)));
            }
        }
    }

    void members()
    {
        auto list = Value::makeArray();

        // After `p.`, as the completion: also the ones that only `this` can use.
        if (m_request.target.position) {
            if (const auto after = model().membersAt(m_file, offset())) {
                addMembers(list, *after);
                return finishMembers(std::move(list), Subject{});
            }
        }

        const auto asked = subject();
        const auto* symbol = asked.symbol;
        const bool isScope =
            symbol && symbol->members &&
            (symbol->kind == Kind::Namespace || symbol->kind == Kind::Module || symbol->kind == Kind::Library ||
             symbol->kind == Kind::Enum || symbol->kind == Kind::Class);

        if (isScope) {
            for (const auto id : model().scopes().at(*symbol->members).symbols) {
                const auto& member = model().symbol(id);
                const bool shown = symbol->kind == Kind::Class ? member.isStatic && (member.isPublic || m_request.all)
                                   : symbol->kind == Kind::Module ? member.exported || m_request.all
                                                                  : true;

                if (shown) {
                    addSymbol(list, model().resolve(member));
                }
            }
        }

        if (asked.type && (!isScope || symbol->kind == Kind::Class || symbol->kind == Kind::Enum)) {
            addMembers(list, model().membersOf(*asked.type));
        }

        finishMembers(std::move(list), asked);
    }

    void finishMembers(Value list, const Subject& asked)
    {
        if (m_answer.text.empty()) {
            const auto what = asked.type     ? "the type " + quoted(asked.type->toString())
                              : asked.symbol ? quoted(asked.symbol->qualifiedName)
                                             : "what is before " + place();
            throw NoAnswer{what + " has no members"};
        }

        auto value = Value::makeObject();

        if (asked.type) {
            value.set("type", asked.type->toString());
        }

        m_answer.value = std::move(value.set("members", std::move(list)));
    }

    void signature()
    {
        std::vector<SemanticModel::Signature> signatures;
        auto value = Value::makeObject();
        std::optional<std::size_t> active;
        std::size_t argument = 0;

        // Between the parentheses of a call: the function called there.
        if (const auto help = m_request.target.position ? model().signatureAt(m_file, offset()) : std::nullopt) {
            signatures = help->signatures;
            active = help->activeSignature;
            argument = help->activeParameter;
        }

        if (const auto asked =
                signatures.empty() || m_request.target.position ? std::optional(callable()) : std::nullopt;
            asked && !asked->empty()) {
            // A name there wins: `f(g|(1))`.
            signatures = *asked;
            active.reset();
        }

        if (signatures.empty()) {
            throw NoAnswer{m_request.target.position ? "no function is called at " + place()
                                                     : quoted(m_request.name) + " is not a function"};
        }

        auto list = Value::makeArray();

        for (std::size_t i = 0; i < signatures.size(); ++i) {
            auto each = signatureValue(signatures[i]);

            if (!signatures[i].documentation.empty()) {
                each.set("documentation", signatures[i].documentation);
            }

            list.push(std::move(each));
            line(signatures[i].label());
        }

        value.set("signatures", std::move(list));

        if (active) {
            value.set("activeSignature", *active).set("activeParameter", argument);

            if (*active < signatures.size() && argument < signatures[*active].parameters.size()) {
                line("argument " + std::to_string(argument + 1) + ": " +
                     signatures[*active].parameters[argument].label());
            }
        }

        m_answer.value = std::move(value);
    }

    // The signatures of the name asked about, none when it is not one that can be called.
    [[nodiscard]] std::vector<SemanticModel::Signature> callable()
    {
        const auto asked = m_request.target.position ? subjectAt(offset()) : subject();
        std::vector<SemanticModel::Signature> signatures;

        // T67: with the type arguments of the object, for a member.
        if (asked.member) {
            signatures = compiler::memberSymbol(*asked.member).signatures;
        }
        else if (asked.symbol) {
            signatures = asked.symbol->signatures;
        }

        if (signatures.empty() && (asked.symbol || asked.member) && asked.type && asked.type->isFunction()) {
            // A value of a function type.
            SemanticModel::Signature signature;
            signature.name = asked.symbol ? asked.symbol->name : asked.member->name;
            signature.returnType = asked.type->returnType();

            for (const auto& parameter : asked.type->parameters()) {
                signature.parameters.push_back({{}, parameter, {}});
            }

            signatures.push_back(std::move(signature));
        }

        if (asked.symbol && signatures.empty() && asked.symbol->kind == Kind::Class && !m_request.target.position) {
            throw NoAnswer{"a program cannot make a " + quoted(asked.symbol->qualifiedName)};
        }

        return signatures;
    }

    void visible()
    {
        auto list = Value::makeArray();

        for (const auto& name : model().visibleSymbolsAt(m_file, offset())) {
            const auto& symbol = model().symbol(name.symbol);
            auto value = symbolValue(symbol, &*m_places);
            value.set("name", name.name);
            list.push(std::move(value));
            const auto written = linesOf(symbolSignature(symbol));
            line(name.name + ": " + (written.empty() ? "" : written.front()) +
                 (written.size() > 1 ? " (+" + std::to_string(written.size() - 1) + " overloads)" : ""));
        }

        if (m_answer.text.empty()) {
            throw NoAnswer{"no name is visible at " + place()};
        }

        m_answer.value = std::move(list);
    }

    // --- The interface of a module ---

    void outline()
    {
        const auto& target = m_request.target.file;
        const auto path = driver::pathFromUtf8(target);

        if (isSource(path)) {
            m_path = path;
            m_text = read(path);
            compile(m_text);
            const auto scope = fileScope();
            auto items = scope ? outlineOf(model(), *scope, m_request.all, m_request.all) : std::vector<OutlineItem>();
            // The files of a library of the project are one module: only what this one declares.
            std::erase_if(items, [this](const OutlineItem& item) {
                return item.symbol.declaration && item.symbol.declaration->fileId != m_file;
            });

            if (items.empty()) {
                throw NoAnswer{m_request.all ? target + " declares nothing"
                                             : target + " exports nothing: --all shows all its declarations"};
            }

            return finishOutline(items, "file", target, true, &*m_places);
        }

        if (path.extension() == common::LIBRARY_EXTENSION) {
            return compiledLibrary(path);
        }

        namedLibrary(target);
    }

    void finishOutline(const std::vector<OutlineItem>& items,
                       const std::string& kind,
                       const std::string& name,
                       bool exports,
                       const Places* places)
    {
        m_answer.text = outlineText(items, exports);
        m_answer.value =
            Value::makeObject({{"kind", kind}, {"name", name}, {"declarations", outlineValue(model(), items, places)}});
    }

    void compiledLibrary(const fs::path& path)
    {
        const auto bytes = read(path);
        std::shared_ptr<const common::BytecodeReader::Program> library;

        try {
            library = std::make_shared<common::BytecodeReader::Program>(
                common::BytecodeReader(m_natives).read(std::as_bytes(std::span(bytes))));
        } catch (const common::BytecodeFormatException& e) {
            throw NoAnswer{"'" + m_request.target.file + "' is not a valid library: " + e.what(),
                           Status::InvalidLibrary};
        }

        if (!library->library) {
            throw NoAnswer{"'" + m_request.target.file + "' is a program, not a library", Status::InvalidLibrary};
        }

        const auto name = library->library->name;
        const OneLibrary libraries(std::move(library), librariesNear(path.parent_path()));
        importLibrary(name, m_natives, libraries, "library");
    }

    // A library of the language or of the application, a compiled one found in the search path, or one of the project of
    // the current folder.
    void namedLibrary(const std::string& name)
    {
        if (!common::isLibraryName(name)) {
            throw NoAnswer{"'" + name + "' is not a source file, a compiled library (.ikl) nor the name of a library"};
        }

        if (m_natives->findModule(name)) {
            return importLibrary(name, m_natives, librariesNear(m_options.folder), "native");
        }

        const auto& projectNatives = project::projectFileNatives();

        if (projectNatives.findModule(name)) {
            return importLibrary(name, &projectNatives, librariesNear(m_options.folder), "native");
        }

        auto* owner = projectOf(m_options.folder);

        if (owner && owner->project()) {
            const auto target = owner->project()->find(name);

            if (target && owner->project()->targets[*target].kind == project::Target::Kind::Library) {
                return importLibrary(name, m_natives, *owner->libraries()->forTarget(std::nullopt), "library");
            }
        }

        importLibrary(name, m_natives, librariesNear(m_options.folder), "library");
    }

    // The interface of a library as a program that imports it sees it.
    void importLibrary(const std::string& name,
                       const common::NativeRegistry* natives,
                       const common::LibraryLoader& libraries,
                       const std::string& kind)
    {
        if (kind == "library") {
            std::string reason = "no library " + quoted(name);

            try {
                if (libraries.load(name)) {
                    reason.clear();
                }
                else if (const auto places = libraries.describe(); !places.empty()) {
                    reason += ": " + places;
                }
            } catch (const common::LibraryLoadError& e) {
                throw NoAnswer{e.what(), Status::InvalidLibrary};
            }

            if (!reason.empty()) {
                reason += "; the native ones are ";

                for (const auto& module : m_natives->moduleNames()) {
                    reason += (reason.ends_with("are ") ? "" : ", ") + module;
                }

                throw NoAnswer{reason};
            }
        }

        const compiler::MemoryModuleLoader none;
        auto options = compilationOptions();
        options.natives = natives;
        options.libraries = &libraries;
        useCompilation(compiler::compileProgram("import.iki", "import.iki", "import " + name + ";\n", none, options),
                       0);
        const auto* library = symbolNamed(name);

        if (!library || !library->members) {
            throw NoAnswer{"the library " + quoted(name) + " cannot be imported"};
        }

        const auto items = outlineOf(model(), *library->members, true, m_request.all);

        if (items.empty()) {
            throw NoAnswer{"the library " + quoted(name) + " exports nothing"};
        }

        finishOutline(items, kind, name, false, nullptr);
    }
};

} // namespace

std::optional<Question> ikizama::query::questionNamed(std::string_view name)
{
    for (const auto& [question, word] : QUESTIONS) {
        if (name == word) {
            return question;
        }
    }

    return std::nullopt;
}

const char* ikizama::query::questionName(Question question)
{
    return std::find_if(std::begin(QUESTIONS),
                        std::end(QUESTIONS),
                        [question](const auto& each) { return each.first == question; })
        ->second;
}

Target Target::parse(const std::string& text)
{
    // `:<number>` at the end of a text, taken off.
    const auto number = [](std::string& rest) -> std::optional<int> {
        const auto colon = rest.rfind(':');

        if (colon == std::string::npos || colon + 1 == rest.size() ||
            rest.find_first_not_of("0123456789", colon + 1) != std::string::npos) {
            return std::nullopt;
        }

        int value = 0;
        const auto [end, error] = std::from_chars(rest.data() + colon + 1, rest.data() + rest.size(), value);

        if (error != std::errc() || value < 1) {
            throw std::invalid_argument("invalid position '" + rest.substr(colon + 1) +
                                        "': lines and columns start at 1");
        }

        rest.resize(colon);
        return value;
    };

    auto file = text;
    const auto last = number(file);

    if (!last) {
        return Target{text, std::nullopt};
    }

    const auto line = number(file);

    if (!line) {
        throw std::invalid_argument("'" + text + "' has a line without a column: <file>:<line>:<column>");
    }

    return Target{file, Position{*line, *last}};
}

Value Answer::json(const Request& request) const
{
    auto document = Value::makeObject({{"query", questionName(request.question)}, {"target", request.target.file}});

    if (request.target.position) {
        document.set("line", request.target.position->line).set("column", request.target.position->column);
    }

    if (!request.name.empty()) {
        document.set("name", request.name);
    }

    document.set("errors", errors);

    if (!projectError.empty()) {
        document.set("projectError", projectError);
    }

    if (!message.empty()) {
        document.set("message", message);
    }

    return document.set("answer", value);
}

Answer ikizama::query::ask(const Request& request, const Options& options)
{
    return Asker(request, options).run();
}
