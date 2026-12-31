// The language server: the documents, their compilations and their diagnostics.
#include "serverimpl.h"

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/compiler/semanticmodel.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/project/project.h>
#include <ikizama/project/sourceproject.h>

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <cctype>

namespace ikizama::core::lsp {

int utf16Length(const std::string& text)
{
    int units = 0;

    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);

        if ((c & 0xC0) == 0x80) {
            continue;
        }

        units += c >= 0xF0 ? 2 : 1;
    }

    return units;
}

std::string toUtf8(const std::filesystem::path& path)
{
    const auto text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

Value position(int line, int character)
{
    return Value::makeObject({{"line", line}, {"character", character}});
}

namespace {

// The anchor of a code in the error catalog, as GitHub makes it from the heading (`### E0300 — mismatched types`).
std::string catalogAnchor(const std::string& code)
{
    const auto entry = ::ikizama::core::driver::explainError(code);

    if (!entry) {
        return {};
    }

    auto heading = entry->substr(0, entry->find('\n'));

    if (heading.starts_with("### ")) {
        heading.erase(0, 4);
    }

    std::string anchor;

    for (const char c : heading) {
        const auto byte = static_cast<unsigned char>(c);

        if (std::isalnum(byte)) {
            anchor += static_cast<char>(std::tolower(byte));
        }
        else if (c == ' ' || c == '-') {
            anchor += '-';
        }
        else if (c == '_') {
            anchor += '_';
        }
    }

    return anchor;
}

} // namespace

std::string markdown(const std::string& code, const std::string& documentation, const std::string& library)
{
    std::string text = "```ikizama\n" + code + "\n```";

    if (!library.empty()) {
        text += "\n\nlibrary `" + library + "`";
    }

    if (!documentation.empty()) {
        text += "\n\n" + ::ikizama::core::compiler::documentationMarkdown(documentation);
    }

    return text;
}

// --- Documents and compilations ---

Server::Impl::Document& Server::Impl::document(const std::string& uri)
{
    if (const auto it = m_documents.find(uri); it != m_documents.end()) {
        return it->second;
    }

    Document document;
    document.uri = uri;
    const auto path = uriToPath(uri);

    if (!path) {
        throw RequestError{INVALID_PARAMS, "not a file: " + uri};
    }

    document.path = *path;
    document.identity = m_loader.identify(*path);
    const auto text = FileModuleLoader().read(*path);

    if (!text) {
        throw RequestError{REQUEST_FAILED, "cannot read " + uri};
    }

    document.text = *text;
    return m_documents.emplace(uri, std::move(document)).first->second;
}

Server::Impl::Analysis& Server::Impl::analysis(const std::string& uri)
{
    auto& doc = document(uri);
    const auto it = m_analyses.find(uri);

    if (doc.dirty || it == m_analyses.end()) {
        return compile(doc, nullptr);
    }

    return it->second;
}

std::string Server::Impl::uriOf(const std::filesystem::path& identity) const
{
    const std::string* found = nullptr;

    for (const auto& [uri, document] : m_documents) {
        // As the client writes it, when it is open there.
        if (document.identity == identity && (!found || document.open)) {
            found = &uri;
        }
    }

    return found ? *found : pathToUri(identity);
}

const ::ikizama::core::common::FileLibraryLoader& Server::Impl::librariesFor(const std::filesystem::path& file)
{
    auto directory = file.parent_path().lexically_normal();
    std::lock_guard lock(m_librariesMutex);
    auto& loader = m_libraries[directory];

    if (!loader) {
        auto paths = m_options.libraryPaths;

        if (!directory.empty()) {
            paths.insert(paths.begin(), directory);
        }

        loader = std::make_unique<::ikizama::core::common::FileLibraryLoader>(std::move(paths), m_natives);
    }

    return *loader;
}

Server::Impl::Project* Server::Impl::projectOf(Document& doc)
{
    // Not a file.
    if (!uriToPath(doc.uri)) {
        return nullptr;
    }

    const auto file = project::findProjectFile(doc.path.parent_path());
    doc.projectFile = file.empty() ? file : m_loader.identify(file);

    if (file.empty()) {
        return nullptr;
    }

    auto& entry = m_projects[doc.projectFile];

    if (!entry) {
        project::Environment environment;
        environment.natives = m_natives;
        environment.libraryDirectories = m_options.libraryPaths;
        entry = std::make_unique<Project>(
            project::SourceProject(doc.projectFile, std::move(environment), m_loader, &m_cache));
    }

    if (entry->dirty) {
        entry->dirty = false;
        entry->source.evaluate();
    }

    return entry.get();
}

Server::Impl::Analysis Server::Impl::analyze(Document& doc,
                                             const std::string& text,
                                             const std::atomic<bool>* cancel,
                                             ParseCache* cache)
{
    CompilationOptions options;
    options.semanticModel = true;
    options.cache = cache;
    options.cancel = cancel;
    options.natives = m_natives;
    options.compilerOptions = m_options.compilerOptions;
    const auto name = toUtf8(doc.path.filename());
    Analysis analysis;
    analysis.version = doc.version;
    auto* owner = projectOf(doc);

    if (name == project::PROJECT_FILE || (owner && owner->source.files().contains(doc.identity))) {
        // The module `build` exists only here.
        options.natives = &project::projectFileNatives();
    }
    else if (owner && owner->source.project()) {
        const auto program = owner->source.programOf(doc.identity, name, doc.path, text, options, cancel);
        analysis.compilation = std::make_shared<Compilation>(
            compileProgram(program.name, program.path, program.text, m_loader, program.options));
        analysis.file = program.file;
        analysis.libraryFiles = owner->source.libraries()->files(program.used);
    }
    else {
        options.libraries = &librariesFor(doc.path);
    }

    if (!analysis.compilation) {
        analysis.compilation = std::make_shared<Compilation>(compileProgram(name, doc.path, text, m_loader, options));
    }

    for (const auto& file : analysis.compilation->paths) {
        analysis.uris.push_back(uriOf(file));
    }

    return analysis;
}

Server::Impl::Analysis& Server::Impl::compile(Document& doc, const std::atomic<bool>* cancel)
{
    auto result = analyze(doc, doc.text, cancel, &m_cache);
    auto& analysis = m_analyses[doc.uri];
    result.published = std::move(analysis.published);
    analysis = std::move(result);
    doc.dirty = false;
    const auto& compilation = analysis.compilation;

    if (compilation->model && !compilation->model->internalError().empty()) {
        m_owner.log(1, doc.uri + ": " + compilation->model->internalError());
    }

    if (doc.open) {
        publish(doc.uri, analysis);

        if (const auto it = m_projects.find(doc.projectFile); it != m_projects.end()) {
            publishProject(*it->second);
        }
    }

    return analysis;
}

void Server::Impl::publishProject(Project& entry)
{
    const auto uri = uriOf(entry.source.file());

    if (const auto it = m_documents.find(uri); it != m_documents.end() && it->second.open) {
        // Its own compilation publishes them.
        entry.published = false;
        return;
    }

    if (!entry.source.error() && !entry.published) {
        return;
    }

    auto diagnostics = Value::makeArray();

    if (entry.source.error()) {
        // The compilation of the project file is needed for the positions; the next one reads it again.
        std::erase_if(m_analyses, [&](const auto& analysis) { return analysis.first == uri; });
        std::erase_if(m_documents, [&](const auto& document) { return document.first == uri; });
        diagnostics = projectDiagnostics(analysis(uri), entry);
    }

    entry.published = entry.source.error().has_value();
    send(Value::makeObject({{"jsonrpc", "2.0"},
                            {"method", "textDocument/publishDiagnostics"},
                            {"params", Value::makeObject({{"uri", uri}, {"diagnostics", std::move(diagnostics)}})}}));
}

Value Server::Impl::projectDiagnostics(const Analysis& analysis, const Project& entry) const
{
    auto diagnostics = Value::makeArray();
    const auto add = [&](const Diagnostic& diagnostic) {
        if (!diagnostic.primary || !diagnostic.primary->span || diagnostic.primary->span->fileId == analysis.file) {
            diagnostics.push(toLsp(diagnostic, analysis));
        }
    };

    for (const auto& diagnostic : analysis.compilation->diagnostics.diagnostics()) {
        add(diagnostic);
    }

    // What its evaluation says: its files are the ones of the compilation, in the same order.
    if (entry.source.error() && analysis.compilation->succeeded()) {
        for (const auto& diagnostic : entry.source.error()->diagnostics) {
            add(diagnostic);
        }

        if (diagnostics.asArray().empty()) {
            auto diagnostic = Diagnostic::error(entry.source.error()->code, entry.source.error()->message);
            diagnostics.push(toLsp(diagnostic, analysis));
        }
    }

    return diagnostics;
}

void Server::Impl::touch(const std::string& uri, const std::filesystem::path& identity)
{
    for (auto& [other, analysis] : m_analyses) {
        // By the file, not by its URI: the client may write it in another way than the server (`file:///d%3A/x` of
        // VS Code, `file:///D:/x`).
        const auto& paths = analysis.compilation->paths;
        const auto reads =
            std::ranges::find(paths, identity) != paths.end() || analysis.libraryFiles.contains(identity);

        if (const auto it = m_documents.find(other); reads && other != uri && it != m_documents.end()) {
            it->second.dirty = true;
        }
    }

    // T77c: a project file changes what all the files of the project are.
    for (auto& [file, entry] : m_projects) {
        if (!entry->source.files().contains(identity)) {
            continue;
        }

        entry->dirty = true;

        for (auto& [other, document] : m_documents) {
            document.dirty = document.dirty || document.projectFile == file;
        }
    }
}

bool Server::Impl::hasPendingChanges() const
{
    return std::any_of(m_documents.begin(), m_documents.end(), [](const auto& entry) {
        return entry.second.open && entry.second.dirty;
    });
}

void Server::Impl::compilePending(const std::atomic<bool>* cancel)
{
    for (auto& [uri, document] : m_documents) {
        if (document.open && document.dirty) {
            compile(document, cancel);
        }
    }
}

Value Server::Impl::range(const Analysis& analysis, const Span& span) const
{
    const auto& model = analysis.model();
    const auto [startLine, startCharacter] = model.positionOf(span.fileId, span.start);
    const auto [endLine, endCharacter] = model.positionOf(span.fileId, span.end);
    return Value::makeObject(
        {{"start", position(startLine, startCharacter)}, {"end", position(endLine, endCharacter)}});
}

Value Server::Impl::location(const Analysis& analysis, const Span& span) const
{
    const auto file = static_cast<std::size_t>(span.fileId);
    return Value::makeObject(
        {{"uri", file < analysis.uris.size() ? analysis.uris[file] : std::string()}, {"range", range(analysis, span)}});
}

int32_t Server::Impl::offsetOf(const Analysis& analysis, const Value& position) const
{
    return analysis.model().offsetOf(
        analysis.file, positionNumber(position["line"]), positionNumber(position["character"]));
}

Value Server::Impl::toLsp(const Diagnostic& diagnostic, const Analysis& analysis) const
{
    Value result;
    const auto labelRange = [&](const Label& label) {
        if (label.span) {
            return range(analysis, *label.span);
        }

        const auto line = static_cast<int>(label.line.value_or(0));
        return Value::makeObject({{"start", position(line, 0)}, {"end", position(line, 0)}});
    };
    result.set("range",
               diagnostic.primary ? labelRange(*diagnostic.primary)
                                  : Value::makeObject({{"start", position(0, 0)}, {"end", position(0, 0)}}));
    result.set("severity", diagnostic.severity == Severity::Error ? 1 : 2);

    // T34b: DiagnosticTag.Deprecated (the editors strike the name through).
    if (diagnostic.code == "W0009") {
        auto tags = Value::makeArray();
        tags.push(Value(2));
        result.set("tags", std::move(tags));
    }

    if (!diagnostic.code.empty()) {
        result.set("code", diagnostic.code);

        if (const auto anchor = catalogAnchor(diagnostic.code); !anchor.empty()) {
            result.set("codeDescription", Value::makeObject({{"href", m_options.errorCatalogUrl + "#" + anchor}}));
        }
    }

    result.set("source", "ikizama");
    auto message = diagnostic.message;

    // The label of the position, unless it says what the message says.
    if (diagnostic.primary && !diagnostic.primary->message.empty() &&
        message.find(diagnostic.primary->message) == std::string::npos) {
        message += ": " + diagnostic.primary->message;
    }

    for (const auto& note : diagnostic.notes) {
        message += "\nnote: " + note;
    }

    for (const auto& help : diagnostic.help) {
        message += "\nhelp: " + help;
    }

    result.set("message", message);
    Value related = Value::makeArray();

    for (const auto& label : diagnostic.secondary) {
        if (label.span && !label.message.empty()) {
            related.push(
                Value::makeObject({{"location", location(analysis, *label.span)}, {"message", label.message}}));
        }
    }

    if (!related.asArray().empty()) {
        result.set("relatedInformation", related);
    }

    // T66: the fixes, given back by the client with the request of the code actions.
    Value fixes = Value::makeArray();

    for (const auto& fix : diagnostic.fixes) {
        std::map<std::string, Value> edits;

        for (const auto& edit : fix.edits) {
            const auto place = location(analysis, edit.span);
            auto& list = edits.try_emplace(place["uri"].asString(), Value::makeArray()).first->second;
            list.push(Value::makeObject({{"range", place["range"]}, {"newText", edit.text}}));
        }

        auto changes = Value::makeObject();

        for (auto& [file, list] : edits) {
            changes.set(file, std::move(list));
        }

        fixes.push(Value::makeObject(
            {{"title", fix.title}, {"safety", fix.isSafe() ? "safe" : "maybe"}, {"changes", std::move(changes)}}));
    }

    if (!fixes.asArray().empty()) {
        result.set("data", Value::makeObject({{"fixes", std::move(fixes)}}));
    }

    return result;
}

void Server::Impl::publish(const std::string& uri, Analysis& analysis)
{
    // The diagnostics of each file: the main one, and the modules that are not open (an open module is compiled by
    // itself, its diagnostics come from there).
    std::map<std::string, Value> byFile;
    byFile[uri] = Value::makeArray();
    // With syntax errors (code being typed) the other files keep the diagnostics they had: the compilation reports
    // only the syntax errors, the warnings of the modules would disappear at every keystroke.
    const auto stage = analysis.compilation->failedStage;
    const bool syntaxOnly = stage == Compilation::Stage::Scan || stage == Compilation::Stage::Parse;

    for (const auto& diagnostic : analysis.compilation->diagnostics.diagnostics()) {
        const auto fileId = diagnostic.primary && diagnostic.primary->span
                                ? static_cast<std::size_t>(diagnostic.primary->span->fileId)
                                : static_cast<std::size_t>(analysis.file);
        const auto& file = fileId < analysis.uris.size() ? analysis.uris[fileId] : uri;

        if (file != uri) {
            const auto open = m_documents.find(file);

            if (open != m_documents.end() && open->second.open) {
                continue;
            }
        }

        if (file == uri || !syntaxOnly) {
            byFile[file].push(toLsp(diagnostic, analysis));
        }
    }

    // T77c: the project file itself, with the errors of its evaluation.
    if (const auto it = m_documents.find(uri); it != m_documents.end()) {
        const auto entry = m_projects.find(it->second.identity);

        if (entry != m_projects.end() && !syntaxOnly) {
            byFile[uri] = projectDiagnostics(analysis, *entry->second);
        }
    }

    if (syntaxOnly) {
        auto params = Value::makeObject({{"uri", uri}, {"version", analysis.version}});
        params.set("diagnostics", std::move(byFile[uri]));
        send(Value::makeObject(
            {{"jsonrpc", "2.0"}, {"method", "textDocument/publishDiagnostics"}, {"params", std::move(params)}}));
        return;
    }

    // The files that had diagnostics from this compilation and have none now (not the open ones: their own
    // compilation publishes them).
    for (const auto& file : analysis.published) {
        const auto open = m_documents.find(file);

        if (open == m_documents.end() || !open->second.open) {
            byFile.try_emplace(file, Value::makeArray());
        }
    }

    analysis.published.clear();

    for (auto& [file, diagnostics] : byFile) {
        auto params = Value::makeObject({{"uri", file}});

        if (file == uri) {
            params.set("version", analysis.version);
        }
        else if (!diagnostics.asArray().empty()) {
            analysis.published.insert(file);
        }

        params.set("diagnostics", std::move(diagnostics));
        send(Value::makeObject(
            {{"jsonrpc", "2.0"}, {"method", "textDocument/publishDiagnostics"}, {"params", std::move(params)}}));
    }
}

} // namespace ikizama::core::lsp
