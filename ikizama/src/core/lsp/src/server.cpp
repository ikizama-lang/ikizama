#include "serverimpl.h"

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/compiler/designer.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/project/project.h>

#include "designer.h"

#include <algorithm>
#include <memory>

namespace ikizama {
namespace core {
namespace lsp {

// --- Messages ---

Value Server::Impl::request(const std::string& method, const Value& params)
{
    if (method == "initialize") {
        return initialize(params);
    }

    if (!initialized) {
        throw RequestError{SERVER_NOT_INITIALIZED, "the server is not initialized"};
    }

    if (shutdown) {
        throw RequestError{INVALID_REQUEST, "the server is shutting down"};
    }

    if (method == "shutdown") {
        shutdown = true;
        return Value();
    }

    if (method == "textDocument/completion") {
        return completion(params);
    }

    if (method == "textDocument/hover") {
        return hover(params);
    }

    if (method == "textDocument/definition") {
        return definition(params);
    }

    if (method == "textDocument/references") {
        return references(params);
    }

    if (method == "textDocument/documentHighlight") {
        return documentHighlight(params);
    }

    if (method == "textDocument/documentSymbol") {
        return documentSymbol(params);
    }

    if (method == "workspace/symbol") {
        return workspaceSymbol(params);
    }

    if (method == "textDocument/signatureHelp") {
        return signatureHelp(params);
    }

    if (method == "textDocument/prepareRename") {
        return prepareRename(params);
    }

    if (method == "textDocument/rename") {
        return rename(params);
    }

    if (method == "textDocument/semanticTokens/full") {
        return semanticTokens(params);
    }

    if (method == "textDocument/inlayHint") {
        return inlayHint(params);
    }

    if (method == "textDocument/codeAction") {
        return codeAction(params);
    }

    if (method == "textDocument/formatting") {
        return formatting(params, false);
    }

    if (method == "textDocument/rangeFormatting") {
        return formatting(params, true);
    }

    // U35.
    if (method.starts_with("ikui/designer/")) {
        return designer(method, params);
    }

    if (method == "ikizama/project") {
        return projectInfo(params);
    }

    if (method == "ikizama/fixAll") {
        return fixAll(params);
    }

    if (method == "ikizama/tests") {
        return tests(params);
    }

    throw RequestError{METHOD_NOT_FOUND, "unknown method " + method};
}

void Server::Impl::notify(const std::string& method, const Value& params)
{
    if (!initialized) {
        return; // notifications before `initialize` are dropped (except `exit`, handled by the Server)
    }

    if (method == "textDocument/didOpen") {
        didOpen(params);
    }
    else if (method == "textDocument/didChange") {
        didChange(params);
    }
    else if (method == "textDocument/didClose") {
        didClose(params);
    }
    else if (method == "workspace/didChangeWatchedFiles") {
        // A file of the disk changed: it may be a module of an open document; the documents read from the disk are
        // read again.
        std::erase_if(m_documents, [](const auto& entry) { return !entry.second.open; });
        std::erase_if(m_analyses, [this](const auto& entry) { return !m_documents.contains(entry.first); });

        for (auto& [uri, document] : m_documents) {
            document.dirty = true;
        }

        // T77c: also the files that a pattern of a project file finds.
        for (auto& [file, entry] : m_projects) {
            entry->dirty = true;
        }

        m_workspaceSymbols.clear();
    }

    // Others (initialized, didSave, $/cancelRequest, $/setTrace, ...): nothing to do.
}

Value Server::Impl::initialize(const Value& params)
{
    if (initialized) {
        throw RequestError{INVALID_REQUEST, "the server is already initialized"};
    }

    initialized = true;

    for (const auto& folder : params["workspaceFolders"].asArray()) {
        if (const auto path = uriToPath(folder["uri"].asString())) {
            m_roots.push_back(*path);
        }
    }

    if (m_roots.empty()) {
        if (const auto path = uriToPath(params["rootUri"].asString())) {
            m_roots.push_back(*path);
        }
    }

    m_snippets = params["capabilities"]["textDocument"]["completion"]["completionItem"]["snippetSupport"].asBool(false);
    const auto& format = params["initializationOptions"]["format"];

    if (const auto width = format["width"].asInteger(); width > 0 && width <= 1000) {
        m_formatOptions.width = static_cast<int>(width);
    }

    if (const auto indent = format["indent"].asInteger(); indent > 0 && indent <= 16) {
        m_formatOptions.indent = static_cast<int>(indent);
    }

    auto tokenTypes = Value::makeArray(
        {"namespace", "class", "function", "method", "variable", "parameter", "property", "type", "event"});
    auto tokenModifiers = Value::makeArray({"declaration", "readonly", "defaultLibrary"});
    auto capabilities = Value::makeObject({
        {"positionEncoding", "utf-16"},
        {"textDocumentSync", Value::makeObject({{"openClose", true}, {"change", 2}})},
        {"completionProvider", Value::makeObject({{"triggerCharacters", Value::makeArray({".", ":", "\"", "/"})}})},
        {"hoverProvider", true},
        {"definitionProvider", true},
        {"referencesProvider", true},
        {"documentHighlightProvider", true},
        {"documentSymbolProvider", true},
        {"workspaceSymbolProvider", true},
        {"signatureHelpProvider", Value::makeObject({{"triggerCharacters", Value::makeArray({"(", ","})}})},
        {"renameProvider", Value::makeObject({{"prepareProvider", true}})},
        {"semanticTokensProvider",
         Value::makeObject(
             {{"legend", Value::makeObject({{"tokenTypes", tokenTypes}, {"tokenModifiers", tokenModifiers}})},
              {"full", true}})},
        {"inlayHintProvider", true},
        {"codeActionProvider", Value::makeObject({{"codeActionKinds", Value::makeArray({"quickfix", FIX_ALL_KIND})}})},
        {"documentFormattingProvider", true},
        {"documentRangeFormattingProvider", true},
        // U35: the requests `ikui/designer/...` of the visual editor.
        {"experimental", Value::makeObject({{"ikuiDesigner", 1}})},
    });
    return Value::makeObject({{"capabilities", capabilities},
                              {"serverInfo",
                               Value::makeObject({{"name", "ikizama-lsp"},
                                                  {"version", ::ikizama::core::driver::versionText("ikizama-lsp")}})}});
}

void Server::Impl::didOpen(const Value& params)
{
    const auto& item = params["textDocument"];
    const auto& uri = item["uri"].asString();
    Document doc;
    doc.uri = uri;

    if (const auto path = uriToPath(uri)) {
        doc.path = *path;
    }
    else {
        // Not a file: no modules.
        doc.path = std::filesystem::current_path() /
                   (item["languageId"].asString() == "ikui" ? "untitled.ikui" : "untitled.iki");
    }

    doc.identity = m_loader.identify(doc.path);
    doc.text = item["text"].asString();
    doc.version = item["version"].asInteger();
    doc.open = true;

    // What was read from the disk for the server itself, under another way of writing the URI.
    for (auto it = m_documents.begin(); it != m_documents.end();) {
        if (!it->second.open && it->first != uri && it->second.identity == doc.identity) {
            m_analyses.erase(it->first);
            it = m_documents.erase(it);
        }
        else {
            ++it;
        }
    }

    m_documents[uri] = std::move(doc);

    // The documents that import it see its text now.
    const auto& opened = m_documents[uri];
    touch(uri, opened.identity);
}

void Server::Impl::didChange(const Value& params)
{
    const auto& uri = params["textDocument"]["uri"].asString();
    const auto it = m_documents.find(uri);

    if (it == m_documents.end() || !it->second.open) {
        throw RequestError{INVALID_PARAMS, "change of a document that is not open: " + uri};
    }

    auto& doc = it->second;

    for (const auto& change : params["contentChanges"].asArray()) {
        const auto* range = change.find("range");

        if (!range) {
            doc.text = change["text"].asString();
            continue;
        }

        const auto start = utf8Offset(
            doc.text, positionNumber((*range)["start"]["line"]), positionNumber((*range)["start"]["character"]));
        const auto end = std::max(
            start,
            utf8Offset(
                doc.text, positionNumber((*range)["end"]["line"]), positionNumber((*range)["end"]["character"])));
        doc.text.replace(start, end - start, change["text"].asString());
    }

    doc.version = params["textDocument"]["version"].asInteger(doc.version);
    doc.dirty = true;

    // The open documents that import it.
    touch(uri, doc.identity);
}

void Server::Impl::didClose(const Value& params)
{
    const auto& uri = params["textDocument"]["uri"].asString();
    const auto it = m_documents.find(uri);

    if (it == m_documents.end()) {
        return;
    }

    // Its diagnostics, and the ones it published for its modules, go away.
    std::set<std::string> files{uri};

    if (const auto analysis = m_analyses.find(uri); analysis != m_analyses.end()) {
        files.insert(analysis->second.published.begin(), analysis->second.published.end());
        m_analyses.erase(analysis);
    }

    const auto identity = it->second.identity;
    m_documents.erase(it);

    for (const auto& file : files) {
        send(Value::makeObject({{"jsonrpc", "2.0"},
                                {"method", "textDocument/publishDiagnostics"},
                                {"params", Value::makeObject({{"uri", file}, {"diagnostics", Value::makeArray()}})}}));
    }

    // The documents that imported it read it from the disk again.
    touch(uri, identity);
}

// --- Server ---

Server::Server(Send send) : Server(std::move(send), Options{})
{
}

Server::Server(Send send, Options options) : m_impl(std::make_unique<Impl>(*this, std::move(send), std::move(options)))
{
}

Server::~Server() = default;

void Server::log(int type, const std::string& message)
{
    m_impl->send(Value::makeObject({{"jsonrpc", "2.0"},
                                    {"method", "window/logMessage"},
                                    {"params", Value::makeObject({{"type", type}, {"message", message}})}}));
}

void Server::handle(const Value& message)
{
    const auto* method = message.find("method");
    const auto* id = message.find("id");

    if (!method) {
        return; // a response of the client: the server sends no requests
    }

    const auto& name = method->asString();
    const auto answerError = [&](int code, const std::string& text) {
        if (id) {
            m_impl->send(Value::makeObject(
                {{"jsonrpc", "2.0"}, {"id", *id}, {"error", Value::makeObject({{"code", code}, {"message", text}})}}));
        }
    };

    try {
        if (!id) {
            if (name == "exit") {
                m_exit = true;
                return;
            }

            m_impl->notify(name, message["params"]);
            return;
        }

        auto result = m_impl->request(name, message["params"]);
        m_shutdown = m_impl->shutdown;
        m_impl->send(Value::makeObject({{"jsonrpc", "2.0"}, {"id", *id}, {"result", std::move(result)}}));
    } catch (const RequestError& error) {
        if (!id) {
            log(2, name + ": " + error.message);
        }

        answerError(error.code, error.message);
    } catch (const std::exception& error) {
        // A bug of the server or of the compiler: the server goes on.
        log(1, name + ": " + error.what());
        answerError(INTERNAL_ERROR, name + ": " + error.what());
    }
}

bool Server::hasPendingChanges() const
{
    return m_impl->hasPendingChanges();
}

void Server::compilePending(const std::atomic<bool>* cancel)
{
    try {
        m_impl->compilePending(cancel);
    } catch (const CompilationCancelled&) {
        // The documents stay changed.
    } catch (const std::exception& error) {
        log(1, std::string("compilation: ") + error.what());
    }
}

} // namespace lsp
} // namespace core
} // namespace ikizama
