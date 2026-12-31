// ikizama-mcp: the server of the Model Context Protocol (T87), JSON-RPC on stdin/stdout; see docs/tools.md.

#include "mcpserver.h"

#include <ikizama/core/common/platform.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/mcp/server.h>

#include <iostream>
#include <stdexcept>
#include <system_error>

namespace driver = ikizama::core::driver;
namespace mcp = ikizama::mcp;
namespace platform = ikizama::core::common::platform;

namespace {

const std::string USAGE = std::string(R"(Usage: ikizama-mcp [options]

The tools of Ikizama for an AI assistant: a server of the Model Context Protocol on stdin and stdout, started by the
client of the assistant (docs/tools.md tells how to configure it). It checks, fixes, runs, tests, formats, debugs and
profiles programs, answers questions about them and gives the reference of the language.

What the programs may do is decided here, by who configures the server: the assistant cannot change it.

Options:
  --folder <dir>        the files that the tools read and write are in <dir>, or below it (repeatable; the first one is
                        where the relative paths start; default: the current folder)
  --lib-path <dir>      look for the compiled libraries (.ikl) in <dir> (repeatable), as ikizamac
  --natives <path>      the declarations of native modules of an application (repeatable), as ikizamac
  --tool <file>         the executable `ikizama-dev` (default: the one beside this one, then the one in PATH)
  -h, --help            print this help and exit
  --version             print the version and exit

Limits of each program (always on; a tool can ask for a shorter time):
  --timeout <seconds>   how long it runs (default 10)
  --max-memory <size>   the memory of its objects: bytes, or with K, M or G (default 512M)
  --max-steps <n>       its loop iterations and calls (default: no limit)

)") + driver::PERMISSION_OPTIONS_USAGE;

// Absolute: the server changes its current folder.
std::string absolutePath(const std::string& path)
{
    return driver::pathToUtf8(std::filesystem::absolute(driver::pathFromUtf8(path)));
}

std::filesystem::path findTool()
{
#ifdef _WIN32
    const std::filesystem::path name = "ikizama-dev.exe";
#else
    const std::filesystem::path name = "ikizama-dev";
#endif
    std::error_code ignored;
    auto beside = platform::executablePath().parent_path() / name;
    return std::filesystem::exists(beside, ignored) ? beside : name;
}

} // namespace

int ikizama::apps::runMcpServer(const std::vector<std::string>& arguments, const std::filesystem::path& tool)
{
    mcp::ToolboxOptions options;
    options.tool = tool;

    try {
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const auto& argument = arguments[i];
            const auto is = [&argument](const std::string& name) {
                return argument == name || argument.starts_with(name + "=");
            };
            const auto value = [&](const std::string& name) {
                if (argument.size() > name.size()) {
                    return argument.substr(name.size() + 1);
                }

                if (i + 1 >= arguments.size()) {
                    throw driver::UsageError("missing value after " + name);
                }

                return arguments[++i];
            };

            if (argument == "-h" || argument == "--help") {
                std::cout << USAGE;
                return driver::EXIT_OK;
            }

            if (argument == "--version") {
                std::cout << driver::versionText("ikizama-mcp") << "\n";
                return driver::EXIT_OK;
            }

            if (is("--folder")) {
                const auto folder = value("--folder");
                std::error_code error;
                auto path = std::filesystem::canonical(driver::pathFromUtf8(folder), error);

                if (error || !std::filesystem::is_directory(path, error)) {
                    throw driver::UsageError("'" + folder + "' is not a folder");
                }

                options.folders.push_back(std::move(path));
            }
            else if (is("--lib-path")) {
                options.libraryPaths.push_back(absolutePath(value("--lib-path")));
            }
            else if (is("--natives")) {
                options.natives.push_back(absolutePath(value("--natives")));
            }
            else if (is("--tool")) {
                options.tool = std::filesystem::absolute(driver::pathFromUtf8(value("--tool")));
            }
            else if (!driver::parseLimitOption(arguments, i, options.limits) &&
                     !driver::parsePermissionOption(argument, options.permissions)) {
                throw driver::UsageError("unknown option '" + argument + "'");
            }
        }

        if (options.folders.empty()) {
            options.folders.push_back(std::filesystem::canonical(std::filesystem::current_path()));
        }

        for (const auto& folder : options.folders) {
            if (driver::pathToUtf8(folder).find(platform::PATH_SEPARATOR) != std::string::npos) {
                throw driver::UsageError("the name of a folder cannot contain `" +
                                         std::string(1, platform::PATH_SEPARATOR) + "`: '" +
                                         driver::pathToUtf8(folder) + "'");
            }
        }
    } catch (const driver::UsageError& e) {
        driver::printError(std::cerr, e.what(), driver::defaultColors());
        std::cerr << "\n" << USAGE;
        return driver::EXIT_USAGE;
    }

    if (options.tool.empty()) {
        options.tool = findTool();
    }

    platform::setBinaryStdio();
    // The permissions with a relative path were already made absolute, against the folder where the server was started.
    std::filesystem::current_path(options.folders.front());
    mcp::Server(std::move(options)).serve(std::cin, std::cout);
    return driver::EXIT_OK;
}
