// ikizama: the virtual machine (T20). Runs a .ikb file written by ikizamac; see docs/tools.md. It does not contain
// the compiler (decision D5).

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/driver/packagedprogram.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace common = ikizama::core::common;
namespace driver = ikizama::core::driver;
namespace stdlib = ikizama::core::stdlib;

namespace {

const std::string USAGE = R"(Usage: ikizama [options] <file.ikb> [arguments...]

Runs an Ikizama program compiled by `ikizamac`. The arguments after the file are the program's (os::args()).

Options:
  --lib-path <dir>      look for the compiled libraries (.ikl) the program imports in <dir> (repeatable), before
                        IKIZAMA_PATH and lib/ikizama of the installation (after the directory of the program)
  --color <when>        colors of the diagnostics: auto (default), always, never
)" + std::string(driver::ERRORS_FORMAT_USAGE) +
                          R"(  -h, --help            print this help and exit
  --version             print the version and exit

)" + std::string(driver::PERMISSION_OPTIONS_USAGE) +
                          "\n" + driver::DETERMINISTIC_OPTIONS_USAGE + "\n" + driver::LIMIT_OPTIONS_USAGE + "\n" +
                          driver::PROFILE_OPTIONS_USAGE +
                          R"(
Exit codes: 0 the program ended (or the code of os::exit), 2 runtime error, 3 not a valid .ikb file, 4 a library is
missing or incompatible, 5 the program went above a limit, 64 wrong command line, 66 file not readable, 73 the profile
cannot be written.
)";

struct Arguments
{
    std::string input;
    std::optional<bool> colors;
    // T66.
    bool jsonErrors = false;
    std::vector<std::string> libraryPaths;
    bool help = false;
    bool version = false;
    common::Permissions permissions;
    // T71.
    std::optional<common::DeterministicOptions> deterministic;
    // T85.
    driver::RunLimits limits;
    // T93.
    driver::ProfileArguments profile;
    // T44b: everything after the file.
    std::vector<std::string> programArguments;
};

Arguments parse(const std::vector<std::string>& args)
{
    Arguments result;
    driver::DeterministicArguments deterministic;

    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto& arg = args[i];

        if (arg == "-h" || arg == "--help") {
            result.help = true;
        }
        else if (arg == "--version") {
            result.version = true;
        }
        else if (arg == "--color" || arg.starts_with("--color=")) {
            if (arg == "--color" && i + 1 >= args.size()) {
                throw driver::UsageError("missing value after --color");
            }

            result.colors = driver::colorsFromOption(arg == "--color" ? args[++i] : arg.substr(8));
        }
        else if (arg == "--errors-format" || arg.starts_with("--errors-format=")) {
            if (arg == "--errors-format" && i + 1 >= args.size()) {
                throw driver::UsageError("missing value after --errors-format");
            }

            result.jsonErrors =
                driver::jsonFromOption(arg == "--errors-format" ? args[++i] : arg.substr(16), "--errors-format");
        }
        else if (arg == "--lib-path" || arg.starts_with("--lib-path=")) {
            if (arg == "--lib-path" && i + 1 >= args.size()) {
                throw driver::UsageError("missing value after --lib-path");
            }

            result.libraryPaths.push_back(arg == "--lib-path" ? args[++i] : arg.substr(11));
        }
        else if (driver::parsePermissionOption(arg, result.permissions)) {
        }
        else if (deterministic.parse(args, i)) {
        }
        else if (driver::parseLimitOption(args, i, result.limits)) {
        }
        else if (result.profile.parse(args, i)) {
        }
        else if (arg.size() > 1 && arg.starts_with("-")) {
            throw driver::UsageError("unknown option '" + arg + "'");
        }
        else {
            // T44b: the file, then the arguments of the program.
            result.input = arg;
            result.programArguments.assign(args.begin() + static_cast<std::ptrdiff_t>(i) + 1, args.end());
            break;
        }
    }

    if (!result.help && !result.version && result.input.empty()) {
        throw driver::UsageError("no input file");
    }

    result.deterministic = deterministic.options();
    result.profile.check();

    return result;
}

// T77b: the program at the end of this executable (`ikizama-build package`): every argument is its own, its permissions are
// the ones given by who made the package.
int runPackaged(driver::PackagedProgram packaged, const std::vector<std::string>& arguments)
{
    const auto colors = driver::defaultColors();

    try {
        const auto program = common::BytecodeReader(&stdlib::standardLibrary()).read(packaged.program);
        common::MemoryLibraryLoader libraries(&stdlib::standardLibrary());

        for (auto& [name, bytes] : packaged.libraries) {
            libraries.add(name, std::move(bytes));
        }

        auto names = program.sourceNames;

        if (names.empty()) {
            names.push_back(packaged.name);
        }

        driver::RunSettings settings{colors, &libraries};

        for (const auto& permission : packaged.permissions) {
            driver::parsePermissionOption(permission, settings.permissions);
        }

        settings.arguments.assign(arguments.begin() + (arguments.empty() ? 0 : 1), arguments.end());
        // The sources stay with who made it: a file with the same name here is another one.
        return driver::runProgram(program.script, names, {}, settings);
    } catch (const std::exception& e) {
        driver::printError(std::cerr, "cannot run '" + packaged.name + "': " + e.what(), colors);
        return driver::EXIT_INVALID_BYTECODE;
    }
}

} // namespace

int main(int argc, char* argv[])
{
    std::locale::global(std::locale("C"));
    common::platform::prepareConsole();

    const auto commandLine = common::platform::commandLineArguments(argc, argv);

    try {
        if (auto packaged = driver::readPackagedProgram(common::platform::executablePath())) {
            return runPackaged(std::move(*packaged), commandLine);
        }
    } catch (const std::runtime_error& e) {
        driver::printError(std::cerr, e.what(), driver::defaultColors());
        return driver::EXIT_INVALID_BYTECODE;
    }

    Arguments args;

    try {
        args = parse(commandLine);
    } catch (const driver::UsageError& e) {
        driver::printError(std::cerr, e.what(), driver::defaultColors());
        std::cerr << "\n" << USAGE;
        return driver::EXIT_USAGE;
    }

    const auto colors = args.colors.value_or(driver::defaultColors());

    if (args.help) {
        std::cout << USAGE;
        return driver::EXIT_OK;
    }

    if (args.version) {
        std::cout << driver::versionText("ikizama") << "\n";
        return driver::EXIT_OK;
    }

    const auto path = driver::pathFromUtf8(args.input);
    std::vector<std::byte> bytes;

    try {
        bytes = common::readBytecodeFile(path);
    } catch (const std::runtime_error& e) {
        driver::printError(std::cerr, "cannot read '" + args.input + "': " + e.what(), colors, args.jsonErrors);
        return driver::EXIT_NO_INPUT;
    }

    common::BytecodeReader::Program program;

    try {
        program = common::BytecodeReader(&stdlib::standardLibrary()).read(bytes);
    } catch (const common::BytecodeFormatException& e) {
        driver::printError(
            std::cerr, "'" + args.input + "' is not a valid Ikizama program: " + e.what(), colors, args.jsonErrors);
        return driver::EXIT_INVALID_BYTECODE;
    }

    // Runtime errors name the source files recorded by the compiler (the modules too, T26); without debug
    // information, the .ikb file.
    auto fileNames = program.sourceNames;

    if (fileNames.empty()) {
        fileNames.push_back(args.input);
    }

    // The names of the modules are relative to the directory of the main file.
    std::vector<std::optional<common::SourceFile>> sources;
    // T93.
    std::vector<std::filesystem::path> sourcePaths;

    for (std::size_t i = 0; i < program.sourceNames.size(); ++i) {
        const auto& name = program.sourceNames[i];

        if (i > 0) {
            const auto mainDirectory = driver::pathFromUtf8(program.sourceNames.front()).parent_path();
            const auto relativeToMain = driver::pathToUtf8(mainDirectory / driver::pathFromUtf8(name));

            if (auto source = driver::findSource(relativeToMain, path)) {
                sources.emplace_back(common::SourceFile(name, source->text()));
                sourcePaths.push_back(driver::findSourcePath(relativeToMain, path).value_or(std::filesystem::path()));
                continue;
            }
        }

        sources.push_back(driver::findSource(name, path));
        sourcePaths.push_back(driver::findSourcePath(name, path).value_or(std::filesystem::path()));
    }

    if (program.library) {
        driver::printError(std::cerr, "'" + args.input + "' is a library, not a program", colors, args.jsonErrors);
        return driver::EXIT_INVALID_BYTECODE;
    }

    // T28: the compiled libraries it imports.
    const common::FileLibraryLoader libraries(
        driver::librarySearchPath(args.libraryPaths, driver::pathFromUtf8(args.input)), &stdlib::standardLibrary());
    driver::RunSettings settings{colors, &libraries};
    settings.permissions = std::move(args.permissions);
    settings.deterministic = args.deterministic;
    settings.limits = args.limits;
    settings.profile = std::move(args.profile);
    settings.sourcePaths = std::move(sourcePaths);
    settings.arguments = std::move(args.programArguments);
    settings.jsonErrors = args.jsonErrors;
    return driver::runProgram(program.script, fileNames, sources, settings);
}
