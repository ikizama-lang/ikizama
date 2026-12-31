#pragma once

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/compiler/pipeline.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace lsp {

// T51: the language server of Ikizama (docs/tools.md), without its input and output: handle() receives the messages of
// the client (JSON-RPC requests and notifications) and the answers, the diagnostics and the log go to the Send function.
// The changes of the documents are compiled by compilePending() (the executable calls it after a pause of the typing,
// the tests after every message); a request compiles its document first when it changed. Every open document is
// compiled as the main file of a program, its modules read from the open documents or else from the disk.
class Server
{
public:
    using Send = std::function<void(const ::ikizama::core::common::json::Value&)>;

    struct Options
    {
        // The libraries of `import name;`; nullptr: the standard library. Must outlive the server.
        const ::ikizama::core::common::NativeRegistry* natives = nullptr;
        // Where the compiled libraries (.ikl) are found, after the directory of the file compiled.
        std::vector<std::filesystem::path> libraryPaths;
        // T54a: the warnings (`-W`/`-A` of the command line).
        ::ikizama::core::compiler::CompilerOptions compilerOptions;
        // The address of the error catalog, for the links of the codes of the diagnostics (an anchor is added).
        std::string errorCatalogUrl = "https://github.com/ikizama-lang/ikizama/blob/main/ikizama/docs/errors.md";
    };

    explicit Server(Send send);
    Server(Send send, Options options);
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // One message of the client. Never throws: an error becomes the error answer of the request, and the log.
    void handle(const ::ikizama::core::common::json::Value& message);

    // True when some open document changed since its last compilation.
    [[nodiscard]] bool hasPendingChanges() const;
    // Compiles the changed documents and publishes their diagnostics. When cancel becomes true the compilation stops
    // and the documents stay changed (compiled again by the next call).
    void compilePending(const std::atomic<bool>* cancel = nullptr);

    // After the `exit` notification: the process ends, with this code (0 after `shutdown`, else 1).
    [[nodiscard]] bool exitRequested() const
    {
        return m_exit;
    }
    [[nodiscard]] int exitCode() const
    {
        return m_shutdown ? 0 : 1;
    }

    // A message for the log of the client (window/logMessage); type 1 error, 2 warning, 3 info, 4 log.
    void log(int type, const std::string& message);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
    bool m_exit = false;
    bool m_shutdown = false;
};

} // namespace lsp
} // namespace core
} // namespace ikizama
