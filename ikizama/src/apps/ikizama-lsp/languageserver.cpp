// ikizama-lsp: the language server (T51), JSON-RPC on stdin/stdout; see docs/tools.md.
//
// A thread reads the messages; the main thread handles them in order and compiles the changed documents when the
// typing pauses (DEBOUNCE). A change that arrives while a compilation runs cancels it (the reader sets the flag that
// the compiler checks between statements): the compilation starts again after the next pause.

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/lsp/protocol.h>
#include <ikizama/core/lsp/server.h>

#include "languageserver.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace common = ikizama::core::common;
namespace driver = ikizama::core::driver;
namespace json = ikizama::core::common::json;
namespace lsp = ikizama::core::lsp;

namespace {

constexpr auto DEBOUNCE = std::chrono::milliseconds(250);

constexpr const char* USAGE = R"(Usage: ikizama-lsp [options]

The language server of Ikizama: speaks the Language Server Protocol on stdin and stdout (started by the editor).

Options:
  --lib-path <dir>      look for the compiled libraries that the sources import in <dir> (repeatable), before
                        IKIZAMA_PATH and lib/ikizama of the installation (after the directory of the program)
  --natives <path>      the declarations of native modules of an application (a .json file or a directory of
                        them; repeatable), before IKIZAMA_NATIVES and share/ikizama/natives of the installation
  -W error              treat warnings as errors
  -W <code>             enable the warning <code> (e.g. -W W0007)
  -A <code>             allow (disable) the warning <code>
  -h, --help            print this help and exit
  --version             print the version and exit
)";

// The notifications that change the documents: they cancel a running compilation.
bool changesDocuments(const json::Value& message)
{
    const auto& method = message["method"].asString();
    return method == "textDocument/didChange" || method == "textDocument/didOpen" ||
           method == "textDocument/didClose" || method == "workspace/didChangeWatchedFiles" || method == "exit";
}

} // namespace

int ikizama::apps::runLanguageServer(const std::vector<std::string>& args)
{
    std::vector<std::string> libraryPaths;
    std::vector<std::string> nativePaths;
    lsp::Server::Options options;

    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "-h" || args[i] == "--help") {
            std::cout << USAGE;
            return driver::EXIT_OK;
        }

        if (args[i] == "--version") {
            std::cout << driver::versionText("ikizama-lsp") << "\n";
            return driver::EXIT_OK;
        }

        if (args[i] == "--lib-path" && i + 1 < args.size()) {
            libraryPaths.push_back(args[++i]);
        }
        else if (args[i].starts_with("--lib-path=")) {
            libraryPaths.push_back(args[i].substr(11));
        }
        else if (args[i] == "--natives" && i + 1 < args.size()) {
            nativePaths.push_back(args[++i]);
        }
        else if (args[i].starts_with("--natives=")) {
            nativePaths.push_back(args[i].substr(10));
        }
        else if ((args[i] == "-W" || args[i] == "-A") && i + 1 < args.size() &&
                 options.compilerOptions.applyFlag(args[i], args[i + 1])) {
            ++i;
        }
        else if (args[i] != "--stdio") { // the option that some clients always pass
            std::cerr << "ikizama-lsp: unknown option '" << args[i] << "'\n\n" << USAGE;
            return driver::EXIT_USAGE;
        }
    }

    common::platform::setBinaryStdio();

    // T80: the declared native modules; a file that cannot be read is reported in the log of the client, and the server
    // works with the standard library and the files read before it.
    std::shared_ptr<const common::NativeRegistry> natives;
    std::string nativesError;

    try {
        natives = driver::readNatives(driver::nativeDeclarationFiles(nativePaths));
    } catch (const std::runtime_error& error) {
        nativesError = std::string("cannot read the declarations of the native modules: ") + error.what();
        natives = driver::readNatives({});
    }

    options.natives = natives.get();

    std::mutex outputMutex;
    options.libraryPaths = driver::librarySearchPath(libraryPaths);
    lsp::Server server(
        [&](const json::Value& message) {
            const std::lock_guard lock(outputMutex);
            lsp::writeMessage(std::cout, message.dump());
        },
        options);
    if (!nativesError.empty()) {
        std::cerr << "ikizama-lsp: " << nativesError << "\n";
        server.log(1, nativesError);
    }

    std::mutex queueMutex;
    std::condition_variable queueChanged;
    std::deque<json::Value> queue;
    bool inputEnded = false;
    std::atomic<bool> cancel = false;

    std::thread reader([&] {
        while (true) {
            std::optional<std::string> body;

            try {
                body = lsp::readMessage(std::cin);
            } catch (const std::exception& error) {
                server.log(1, error.what());
                continue;
            }

            if (!body) {
                break;
            }

            json::Value message;

            try {
                message = json::parse(*body);
            } catch (const json::ParseError& error) {
                const std::lock_guard lock(outputMutex);
                lsp::writeMessage(
                    std::cout,
                    json::Value::makeObject(
                        {{"jsonrpc", "2.0"},
                         {"id", nullptr},
                         {"error", json::Value::makeObject({{"code", -32700}, {"message", error.what()}})}})
                        .dump());
                continue;
            }

            const bool exit = message["method"].asString() == "exit";
            {
                const std::lock_guard lock(queueMutex);

                if (changesDocuments(message)) {
                    cancel = true;
                }

                queue.push_back(std::move(message));
            }
            queueChanged.notify_one();

            if (exit) {
                break;
            }
        }

        const std::lock_guard lock(queueMutex);
        inputEnded = true;
        queueChanged.notify_one();
    });

    auto lastChange = std::chrono::steady_clock::now();

    while (!server.exitRequested()) {
        std::deque<json::Value> messages;
        {
            std::unique_lock lock(queueMutex);
            queueChanged.wait_for(lock, DEBOUNCE, [&] { return !queue.empty() || inputEnded; });
            messages.swap(queue);

            if (messages.empty() && inputEnded) {
                break;
            }

            cancel = false;
        }

        for (const auto& message : messages) {
            if (changesDocuments(message)) {
                lastChange = std::chrono::steady_clock::now();
            }

            server.handle(message);

            if (server.exitRequested()) {
                break;
            }
        }

        if (messages.empty() && server.hasPendingChanges() &&
            std::chrono::steady_clock::now() - lastChange >= DEBOUNCE) {
            server.compilePending(&cancel);
        }
    }

    // The reader stops after `exit` or at the end of the input.
    reader.join();
    return server.exitRequested() ? server.exitCode() : 1;
}
