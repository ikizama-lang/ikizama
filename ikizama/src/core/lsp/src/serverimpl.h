#pragma once

// The language server (T51: server.h), for the files of its requests.
#include <ikizama/core/lsp/server.h>

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/compiler/attributes.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/designer.h>
#include <ikizama/core/compiler/examples.h>
#include <ikizama/core/compiler/fixer.h>
#include <ikizama/core/compiler/formatter.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/semanticmodel.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/symboltext.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/lsp/protocol.h>
#include <ikizama/project/project.h>
#include <ikizama/project/sourceproject.h>
#include <ikizama/project/sources.h>

#include "designer.h"
#include "textedits.h"
#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <cctype>
#include <chrono>
#include <fstream>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <tuple>

namespace ikizama::core::lsp {

using ::ikizama::core::common::Diagnostic;
using ::ikizama::core::common::Label;
using ::ikizama::core::common::LibraryLoader;
using ::ikizama::core::common::Severity;
using ::ikizama::core::common::Span;
using ::ikizama::core::common::Type;
using ::ikizama::core::common::VariableType;
using ::ikizama::core::common::json::Value;
using ::ikizama::core::compiler::Compilation;
using ::ikizama::core::compiler::CompilationCancelled;
using ::ikizama::core::compiler::CompilationOptions;
using ::ikizama::core::compiler::FileModuleLoader;
using ::ikizama::core::compiler::FunDeclarationStmt;
using ::ikizama::core::compiler::memberSymbol;
using ::ikizama::core::compiler::ModuleLoader;
using ::ikizama::core::compiler::NamespaceStmt;
using ::ikizama::core::compiler::ParseCache;
using ::ikizama::core::compiler::SemanticModel;
using ::ikizama::core::compiler::Stmt;
using ::ikizama::core::compiler::symbolSignature;
namespace project = ::ikizama::project;
using SymbolKind = SemanticModel::SymbolInfo::Kind;

// JSON-RPC and LSP error codes.
constexpr int METHOD_NOT_FOUND = -32601;
constexpr int INVALID_PARAMS = -32602;
constexpr int INTERNAL_ERROR = -32603;
constexpr int INVALID_REQUEST = -32600;
constexpr int SERVER_NOT_INITIALIZED = -32002;
constexpr int REQUEST_FAILED = -32803;

// T66: the code action with every safe fix of a file (`editor.codeActionsOnSave` of VS Code).
constexpr const char* FIX_ALL_KIND = "source.fixAll.ikizama";

struct RequestError
{
    int code;
    std::string message;
};

class Server::Impl
{
public:
    Impl(Server& owner, Send send, Options options)
        : m_owner(owner)
        , m_send(std::move(send))
        , m_options(std::move(options))
        , m_natives(m_options.natives ? m_options.natives : &::ikizama::core::stdlib::standardLibrary())
        , m_loader(*this)
    {
    }

    void send(Value message)
    {
        m_send(message);
    }

    Value request(const std::string& method, const Value& params);
    void notify(const std::string& method, const Value& params);
    [[nodiscard]] bool hasPendingChanges() const;
    void compilePending(const std::atomic<bool>* cancel);

    bool initialized = false;
    bool shutdown = false;

private:
    struct Document
    {
        std::string uri;
        std::filesystem::path path;
        std::filesystem::path identity;
        std::string text;
        std::int64_t version = 0;
        bool open = false;
        bool dirty = true;
        // T77c: the project file above it, found by its last compilation; empty: none.
        std::filesystem::path projectFile;
    };

    struct Analysis
    {
        std::shared_ptr<const Compilation> compilation;
        // T77c: the file id of the document: not the first one for the other files of a library.
        int32_t file = 0;
        // T77c: the sources of the libraries of the project that it uses (identities).
        std::set<std::filesystem::path> libraryFiles;
        // The URI of each file of the compilation, by file id.
        std::vector<std::string> uris;
        std::int64_t version = 0;
        // The other files whose diagnostics this compilation published.
        std::set<std::string> published;

        [[nodiscard]] const SemanticModel& model() const
        {
            return *compilation->model;
        }
    };

    // T77c: a project (docs/projects.md), read from its project file, also while the user writes it.
    struct Project
    {
        explicit Project(project::SourceProject read) : source(std::move(read))
        {
        }

        project::SourceProject source;
        bool dirty = true;
        // Its errors were published while the project file is not open.
        bool published = false;
    };

    // The modules: the open documents, else the files of the disk.
    class Loader : public ModuleLoader
    {
    public:
        explicit Loader(Impl& impl) : m_impl(impl)
        {
        }

        [[nodiscard]] std::filesystem::path identify(const std::filesystem::path& path) const override
        {
            return m_files.identify(path);
        }

        [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& path) const override
        {
            const auto identity = identify(path);

            for (const auto& [uri, document] : m_impl.m_documents) {
                if (document.open && document.identity == identity) {
                    return document.text;
                }
            }

            return m_files.read(path);
        }

    private:
        Impl& m_impl;
        FileModuleLoader m_files;
    };

    Value initialize(const Value& params);
    void didOpen(const Value& params);
    void didChange(const Value& params);
    void didClose(const Value& params);

    Value completion(const Value& params);
    // U19: the members of an object of a component that can be written at the offset.
    Value treeCompletion(const Analysis& analysis,
                         const SemanticModel::TreePosition& at,
                         const std::string& text,
                         int32_t offset) const;
    Value hover(const Value& params);
    Value definition(const Value& params);
    Value references(const Value& params);
    Value documentHighlight(const Value& params);
    Value documentSymbol(const Value& params);
    Value workspaceSymbol(const Value& params);
    Value signatureHelp(const Value& params);
    Value prepareRename(const Value& params);
    Value rename(const Value& params);
    Value semanticTokens(const Value& params);
    Value inlayHint(const Value& params);
    Value codeAction(const Value& params);
    // T66: the safe fixes of the document of the parameters, or of the whole workspace.
    Value fixAll(const Value& params);
    // T66: the text of a document with all its safe fixes, and how many they are.
    std::pair<std::string, std::size_t> fixed(Document& document);
    // The sources of the workspace, on the disk.
    void forEachWorkspaceFile(const std::function<void(const std::filesystem::path&)>& visit) const;
    // T52: the edits that format a document, or the lines of a range of it.
    Value formatting(const Value& params, bool range);
    Value tests(const Value& params);
    // U35: the requests of the visual editor.
    Value designer(const std::string& method, const Value& params);
    Value palette(Document& document, const designer::Document& current);

    // The document of a URI: an open one, or the file of the disk (read now).
    Document& document(const std::string& uri);
    // The compilation of a document, compiled now when it changed.
    Analysis& analysis(const std::string& uri);
    Analysis& compile(Document& document, const std::atomic<bool>* cancel);
    // T77c: compiles a document, with a text, as a part of its project (a file of a library with the others of the
    // library) or as a program of its own.
    Analysis analyze(Document& document, const std::string& text, const std::atomic<bool>* cancel, ParseCache* cache);
    // T77c: the project of a document, evaluated again when it changed; nullptr: none.
    Project* projectOf(Document& document);
    // The errors of a project file that is not open.
    void publishProject(Project& project);
    [[nodiscard]] Value projectDiagnostics(const Analysis& analysis, const Project& project) const;
    // The open documents that read a file are compiled again.
    void touch(const std::string& uri, const std::filesystem::path& identity);
    // T77c: the declaration of a name of a library of the project, in its source; null when there is none.
    Value libraryDefinition(const Document& document, const SemanticModel::SymbolInfo& symbol);
    // T77c: the project of a file, for the editor.
    Value projectInfo(const Value& params);
    void publish(const std::string& uri, Analysis& analysis);
    [[nodiscard]] Value toLsp(const Diagnostic& diagnostic, const Analysis& analysis) const;
    [[nodiscard]] std::string uriOf(const std::filesystem::path& identity) const;
    [[nodiscard]] Value range(const Analysis& analysis, const Span& span) const;
    [[nodiscard]] Value location(const Analysis& analysis, const Span& span) const;
    // The offset in the main file of the position of a request.
    [[nodiscard]] int32_t offsetOf(const Analysis& analysis, const Value& position) const;

    Server& m_owner;
    Send m_send;
    Options m_options;
    const ::ikizama::core::common::NativeRegistry* m_natives;
    // The compiled libraries of the programs of a directory: that directory first, then Options::libraryPaths (one
    // loader per directory, each with the libraries it loaded).
    const ::ikizama::core::common::FileLibraryLoader& librariesFor(const std::filesystem::path& file);
    std::mutex m_librariesMutex;
    std::map<std::filesystem::path, std::unique_ptr<::ikizama::core::common::FileLibraryLoader>> m_libraries;
    Loader m_loader;
    ParseCache m_cache;
    // T77c: by project file.
    std::map<std::filesystem::path, std::unique_ptr<Project>> m_projects;
    std::map<std::string, Document> m_documents;
    std::map<std::string, Analysis> m_analyses;
    std::vector<std::filesystem::path> m_roots;
    // T52: `initializationOptions.format` (`width`, `indent`).
    ::ikizama::core::compiler::FormatOptions m_formatOptions;
    // U19: whether the editor fills in the places of a snippet (`width: $0;`).
    bool m_snippets = false;

    struct FileSymbols
    {
        std::filesystem::file_time_type time;
        std::vector<Value> symbols;
    };
    std::map<std::filesystem::path, FileSymbols> m_workspaceSymbols;
};

// The length of a UTF-8 text in UTF-16 code units.
int utf16Length(const std::string& text);

std::string toUtf8(const std::filesystem::path& path);

Value position(int line, int character);

std::string markdown(const std::string& code, const std::string& documentation, const std::string& library);

// The words that cannot be names (T55: also those reserved for a future version, never completed).
bool isKeyword(const std::string& name);

} // namespace ikizama::core::lsp
