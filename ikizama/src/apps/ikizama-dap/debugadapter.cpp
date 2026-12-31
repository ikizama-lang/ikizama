// ikizama-dap: the debug adapter (T53), the Debug Adapter Protocol on stdin/stdout; see docs/tools.md.
//
// The messages are read and handled in order on the main thread; the program being debugged runs on a thread of the
// session, which answers the requests about it while it is stopped.

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/lsp/protocol.h>
#include <ikizama/dap/session.h>

#include "debugadapter.h"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace common = ikizama::core::common;
namespace driver = ikizama::core::driver;
namespace json = ikizama::core::common::json;
namespace lsp = ikizama::core::lsp;

namespace {

constexpr const char* USAGE = R"(Usage: ikizama-dap [options]

The debug adapter of Ikizama: speaks the Debug Adapter Protocol on stdin and stdout (started by the editor), runs the
program of the `launch` request, or the executable of a project that it names (`target`), and debugs it.

Options:
  --lib-path <dir>      look for the compiled libraries that the program imports in <dir> (repeatable), before
                        IKIZAMA_PATH and lib/ikizama of the installation (after the directory of the program)
  --natives <path>      the declarations of native modules of an application (a .json file or a directory of
                        them; repeatable), as ikizamac: a call of one of their functions stops the program (E0516);
                        the application's own runner debugs it with its modules (docs/embedding.md)
  -W error              treat warnings as errors
  -W <code>             enable the warning <code> (e.g. -W W0007)
  -A <code>             allow (disable) the warning <code>
  -h, --help            print this help and exit
  --version             print the version and exit
)";

} // namespace

int ikizama::apps::runDebugAdapter(const std::vector<std::string>& args)
{
    std::vector<std::string> libraryPaths;
    std::vector<std::string> nativePaths;
    ikizama::dap::Session::Options options;

    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "-h" || args[i] == "--help") {
            std::cout << USAGE;
            return driver::EXIT_OK;
        }

        if (args[i] == "--version") {
            std::cout << driver::versionText("ikizama-dap") << "\n";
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
        else {
            std::cerr << "ikizama-dap: unknown option '" << args[i] << "'\n\n" << USAGE;
            return driver::EXIT_USAGE;
        }
    }

    // T80: the declared native modules.
    std::shared_ptr<const common::NativeRegistry> natives;

    try {
        const auto files = driver::nativeDeclarationFiles(nativePaths);
        natives = driver::readNatives(files);
        options.nativesFingerprint = driver::nativesFingerprint(files);
    } catch (const std::runtime_error& error) {
        std::cerr << "ikizama-dap: cannot read the declarations of the native modules: " << error.what() << "\n";
        return driver::EXIT_NO_INPUT;
    }

    options.natives = natives.get();
    common::platform::setBinaryStdio();

    options.libraryPaths = driver::librarySearchPath(libraryPaths);
    ikizama::dap::Session session([](const json::Value& message) { lsp::writeMessage(std::cout, message.dump()); },
                                  options);

    while (!session.finished()) {
        std::optional<std::string> body;

        try {
            body = lsp::readMessage(std::cin);
        } catch (const std::exception& error) {
            std::cerr << "ikizama-dap: " << error.what() << "\n";
            continue;
        }

        if (!body) {
            break; // the client went away: the session stops the program
        }

        try {
            session.handle(json::parse(*body));
        } catch (const json::ParseError& error) {
            std::cerr << "ikizama-dap: " << error.what() << "\n";
        }
    }

    return driver::EXIT_OK;
}
