// ikizama-dev: the development tool (T20). Compiles and runs a .iki file in memory, prints the bytecode or the
// syntax tree; see docs/tools.md.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/astprinter.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>

#include "debug.h"
#include "format.h"
#include "ikizama-build/projectcommand.h"
#include "ikizama-dap/debugadapter.h"
#include "ikizama-lsp/languageserver.h"
#include "ikizama-mcp/mcpserver.h"
#include "ikizamac/fix.h"
#include "ikizamac/ikizamac.h"
#include "query.h"
#include "test.h"

#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace common = ikizama::core::common;
namespace compiler = ikizama::core::compiler;
namespace driver = ikizama::core::driver;

namespace {

const std::string USAGE = R"(Usage: ikizama-dev <command> [options] <file> [-- arguments...]

Development tool of Ikizama.

Commands:
  run <file.iki>              compile and run in memory; the arguments after `--` are the program's (os::args())
  disasm <file.iki|.ikb|.ikl> print the bytecode of every function (a .ikb or .ikl file is recognized by its
                              content; with its exports, classes and imported libraries)
  ast <file.iki|.ikui>        print the syntax tree
  components <file.ikui>      print the catalog of the components of the file and of the files it imports, as JSON
                              (their properties, signals and documentation, for the tools)
  test <file.iki|dir>         run the `#[test]` functions of the file, or of every .iki file of the directory (and
                              of its subdirectories) that has some (T44f)
  fmt <file.iki|.ikui|dir|->...
                              format the files in place (a directory: its .iki and .ikui files and those of its
                              subdirectories; `-`: stdin to stdout); a file with syntax errors is not changed
  query <question> <file>...  the type of an expression, where a name is declared and used, the interface of a module or
                              of a library, ... (`ikizama-dev query --help`)
  reference                   the language and its library in a few pages, for an AI assistant that has never seen it
  compile [options] <file>    ikizamac, with its options (`ikizama-dev compile --help`)
  check [options] <file>...   ikizamac --check: the errors and the warnings of the programs, without writing anything
  lsp [options]               ikizama-lsp, the language server, with its options
  dap [options]               ikizama-dap, the debug adapter, with its options
  mcp [options]               ikizama-mcp, the server of the tools for an AI assistant, with its options
  project <command> [options] ikizama-build, with its commands and options (`ikizama-dev project --help`)

Options:
  --lib-path <dir>      look for the compiled libraries (.ikl) in <dir> (repeatable), as ikizamac and ikizama
  --natives <path>      the declarations of native modules of an application (a .json file or a directory of
                        them; repeatable), as ikizamac: compiled against, a call of one of their functions fails (E0516)
  --time                print the compilation and run times on stderr
  --gc-stats            run: print what the garbage collector did on stderr (cycles, steps, the longest step)
  --debug-info          disasm: also the debug information of every function (its id, locals, upvalues and
                        statements)
  --bless               test: write the snapshots that are new or different (also IKIZAMA_BLESS=1)
  --filter <text>       test: only the tests whose name contains the text
  --only <function>     test: only the test of this function (with its namespaces, as `--list` shows it; repeatable)
  --format <format>     test: text (default) or json
  --list                test: list the tests without running them
  --components          fmt: what `-` reads is a file of components (.ikui)
  --check               fmt: change nothing, list the files that are not formatted (exit code 1 if any)
  --width <columns>     fmt: the longest line (default 120)
  --indent <spaces>     fmt: the spaces of a level of indentation (default 4)
  --fix                 run: apply the safe fixes of the diagnostics to the files of the program (and of the modules it
                        imports), then compile what they are now
  --fix-unsafe          run: also the fixes to review: look at the changes
  --color <when>        colors of the diagnostics: auto (default), always, never
  -W error, -W <code>, -A <code>
                        warnings, as for ikizamac
)" + std::string(driver::ERRORS_FORMAT_USAGE) +
                          R"(                        (run: also the errors and the warnings of the compilation)
  -h, --help            print this help and exit
  --version             print the version and exit

)" + std::string(driver::PERMISSION_OPTIONS_USAGE) +
                          "\n" + DEBUG_OPTIONS_USAGE + "\n" + driver::DETERMINISTIC_OPTIONS_USAGE + "\n" +
                          driver::LIMIT_OPTIONS_USAGE + "\n" + driver::PROFILE_OPTIONS_USAGE +
                          R"(
Exit codes: as ikizamac and ikizama (0 ok or the code of os::exit, 1 compilation errors, 2 runtime error, 3 invalid
.ikb file, 4 a library is missing or incompatible, 5 the program went above a limit, 64 wrong command line, 66 file
not readable, 73 the profile cannot be written, 101 internal compiler error); test: 0 every test passed, 1 a file does
not compile, 2 a test failed or a program stopped before its tests (a limit is for each test);
fmt: 0 done, 1 syntax errors (or, with --check, a file not formatted), 66 a file not readable or writable, 101 a bug
of the formatter.
)";

struct Arguments
{
    std::string command;
    std::string input;
    bool time = false;
    bool gcStatistics = false;
    bool debugInfo = false;
    std::optional<bool> colors;
    // T66: run.
    bool fix = false;
    bool fixUnsafe = false;
    bool jsonErrors = false;
    std::vector<std::string> libraryPaths;
    std::vector<std::string> natives;
    compiler::CompilerOptions compilerOptions;
    bool help = false;
    bool version = false;
    // T69: run.
    common::Permissions permissions;
    // T71: run and test.
    std::optional<common::DeterministicOptions> deterministic;
    // T85: run and test.
    driver::RunLimits limits;
    // T93: run and test.
    driver::ProfileArguments profile;
    // T86: run.
    ikizama::probe::Options debug;
    // The first of its options, as written.
    std::string debugOption;
    // T44b: run, the arguments after `--`.
    std::vector<std::string> programArguments;
    // T44f: test.
    bool bless = false;
    std::string filter;
    std::vector<std::string> only;
    bool json = false;
    bool list = false;
    // T52: fmt, its files.
    std::vector<std::string> inputs;
    bool check = false;
    compiler::FormatOptions formatOptions;
};

Arguments parse(const std::vector<std::string>& args)
{
    Arguments result;
    driver::DeterministicArguments deterministic;

    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto& arg = args[i];
        const auto position = i;

        if (arg == "--") {
            // T44b: the rest is the program's.
            result.programArguments.assign(args.begin() + static_cast<std::ptrdiff_t>(i) + 1, args.end());
            break;
        }

        const auto value = [&](const std::string& name) {
            if (arg.size() > name.size() && arg.starts_with(name + "=")) {
                return arg.substr(name.size() + 1);
            }

            if (i + 1 >= args.size()) {
                throw driver::UsageError("missing value after " + name);
            }

            return args[++i];
        };

        if (arg == "-h" || arg == "--help") {
            result.help = true;
        }
        else if (arg == "--version") {
            result.version = true;
        }
        else if (arg == "--time") {
            result.time = true;
        }
        else if (arg == "--fix" || arg == "--fix-unsafe") {
            result.fix = true;
            result.fixUnsafe = result.fixUnsafe || arg == "--fix-unsafe";
        }
        else if (arg == "--errors-format" || arg.starts_with("--errors-format=")) {
            result.jsonErrors = driver::jsonFromOption(value("--errors-format"), "--errors-format");
        }
        else if (arg == "--gc-stats") {
            result.gcStatistics = true;
        }
        else if (arg == "--debug-info") {
            result.debugInfo = true;
        }
        else if (arg == "--bless") {
            result.bless = true;
        }
        else if (arg == "--list") {
            result.list = true;
        }
        else if (arg == "--check") {
            result.check = true;
        }
        else if (arg == "--components") {
            result.formatOptions.components = true;
        }
        else if (arg == "--width" || arg.starts_with("--width=") || arg == "--indent" || arg.starts_with("--indent=")) {
            const auto name = arg.starts_with("--width") ? std::string("--width") : std::string("--indent");
            const auto text = value(name);
            int number = 0;

            try {
                std::size_t used = 0;
                number = std::stoi(text, &used);

                if (used != text.size()) {
                    number = 0;
                }
            } catch (const std::exception&) {
                number = 0;
            }

            if (number < 1 || number > (name == "--width" ? 1000 : 16)) {
                throw driver::UsageError("invalid value '" + text + "' for " + name);
            }

            (name == "--width" ? result.formatOptions.width : result.formatOptions.indent) = number;
        }
        else if (arg == "--filter" || arg.starts_with("--filter=")) {
            result.filter = value("--filter");
        }
        else if (arg == "--only" || arg.starts_with("--only=")) {
            result.only.push_back(value("--only"));
        }
        else if (arg == "--format" || arg.starts_with("--format=")) {
            const auto format = value("--format");

            if (format != "text" && format != "json") {
                throw driver::UsageError("invalid value '" + format + "' for --format: text or json");
            }

            result.json = format == "json";
        }
        else if (arg == "--color" || arg.starts_with("--color=")) {
            result.colors = driver::colorsFromOption(value("--color"));
        }
        else if (arg == "--lib-path" || arg.starts_with("--lib-path=")) {
            result.libraryPaths.push_back(value("--lib-path"));
        }
        else if (arg == "--natives" || arg.starts_with("--natives=")) {
            result.natives.push_back(value("--natives"));
        }
        else if (arg == "-W" || arg == "-A") {
            const auto flagValue = value(arg);

            if (!result.compilerOptions.applyFlag(arg, flagValue)) {
                throw driver::UsageError("invalid value '" + flagValue + "' for " + arg);
            }
        }
        else if (driver::parsePermissionOption(arg, result.permissions)) {
        }
        else if (deterministic.parse(args, i)) {
        }
        else if (driver::parseLimitOption(args, i, result.limits)) {
        }
        else if (result.profile.parse(args, i)) {
        }
        else if (parseDebugOption(args, i, result.debug)) {
            if (result.debugOption.empty()) {
                result.debugOption = args[position].substr(0, args[position].find('='));
            }
        }
        else if (arg.size() > 1 && arg.starts_with("-")) {
            throw driver::UsageError("unknown option '" + arg + "'");
        }
        else if (result.command.empty()) {
            if (arg != "run" && arg != "disasm" && arg != "ast" && arg != "components" && arg != "test" &&
                arg != "fmt" && arg != "reference") {
                throw driver::UsageError("unknown command '" + arg + "'");
            }

            result.command = arg;
        }
        else if (result.command == "fmt") {
            result.inputs.push_back(arg);
            result.input = arg;
        }
        else if (result.input.empty()) {
            result.input = arg;
        }
        else {
            throw driver::UsageError("more than one input file ('" + result.input + "', '" + arg +
                                     "'): the arguments of the program go after `--`");
        }
    }

    if (!result.help && !result.version) {
        if (result.command.empty()) {
            throw driver::UsageError("no command");
        }

        // T68.
        if (result.command == "reference") {
            if (!result.input.empty()) {
                throw driver::UsageError("`reference` takes no file");
            }
        }
        else if (result.input.empty()) {
            throw driver::UsageError("no input file");
        }
    }

    if ((result.fix || result.jsonErrors) && !result.command.empty() && result.command != "run") {
        throw driver::UsageError(std::string(result.fix ? "--fix" : "--errors-format") + " is an option of `run`" +
                                 (result.fix ? " and of `check` and `compile`" : ""));
    }

    result.deterministic = deterministic.options();
    result.profile.check();

    // T86.
    if (!result.debugOption.empty() && !result.command.empty()) {
        if (result.command != "run") {
            throw driver::UsageError(result.debugOption + " is an option of `run`");
        }

        if (!result.debug.enabled()) {
            throw driver::UsageError("the option " + result.debugOption +
                                     " needs --break, --print, --trace-calls or --on-error");
        }

        if (result.profile.enabled() || result.gcStatistics) {
            throw driver::UsageError(result.debugOption + " and " +
                                     (result.gcStatistics ? "--gc-stats" : "the options of the profile") +
                                     " cannot be used together: the debugger changes what they measure");
        }
    }

    return result;
}

using Clock = std::chrono::steady_clock;

void printTime(const char* what, Clock::time_point start)
{
    const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    std::cerr << what << ": " << elapsed << " ms\n";
}

int run(const Arguments& args, bool colors)
{
    // T52: the formatter needs no native module.
    if (args.command == "fmt") {
        FormatArguments format;
        format.inputs = args.inputs;
        format.check = args.check;
        format.options = args.formatOptions;
        return runFormatCommand(format, colors);
    }

    // T68.
    if (args.command == "reference") {
        std::cout << driver::languageReference();
        return driver::EXIT_OK;
    }

    // T80: the native modules: the standard library and the declared ones.
    std::shared_ptr<const common::NativeRegistry> natives;

    try {
        natives = driver::readNatives(driver::nativeDeclarationFiles(args.natives));
    } catch (const std::runtime_error& e) {
        driver::printError(
            std::cerr, "cannot read the declarations of the native modules: " + std::string(e.what()), colors);
        return driver::EXIT_NO_INPUT;
    }

    // T44f: the tests.
    if (args.command == "test") {
        TestArguments test;
        test.input = args.input;
        test.bless =
            args.bless || common::platform::environmentVariable("IKIZAMA_BLESS") == std::optional<std::string>("1");
        test.filter = args.filter;
        test.only = args.only;
        test.json = args.json;
        test.list = args.list;
        test.libraryPaths = args.libraryPaths;
        test.natives = natives.get();
        test.compilerOptions = args.compilerOptions;
        test.permissions = args.permissions;
        test.deterministic = args.deterministic;
        test.limits = args.limits;
        test.profile = args.profile;
        test.programArguments = args.programArguments;
        return runTestCommand(test, colors);
    }

    std::string text;

    try {
        text = driver::readTextFile(driver::pathFromUtf8(args.input));
    } catch (const std::runtime_error& e) {
        driver::printError(std::cerr, "cannot read '" + args.input + "': " + e.what(), colors, args.jsonErrors);
        return driver::EXIT_NO_INPUT;
    }

    // disasm of a .ikb file.
    if (args.command == "disasm" && text.starts_with("IKBC")) {
        try {
            const auto program = common::BytecodeReader(natives.get()).read(std::as_bytes(std::span(text)));
            std::cout << driver::describeInterface(program)
                      << driver::disassembleProgram(*program.script, args.debugInfo);
            return driver::EXIT_OK;
        } catch (const common::BytecodeFormatException& e) {
            driver::printError(std::cerr, "'" + args.input + "' is not a valid Ikizama program: " + e.what(), colors);
            return driver::EXIT_INVALID_BYTECODE;
        }
    }

    compiler::CompilationOptions options;
    options.compilerOptions = args.compilerOptions;
    options.parseOnly = args.command == "ast";
    options.components = args.command == "components";
    options.natives = natives.get();
    const common::FileLibraryLoader libraries(
        driver::librarySearchPath(args.libraryPaths, driver::pathFromUtf8(args.input)), natives.get());
    options.libraries = &libraries;

    const auto compileStart = Clock::now();
    const auto inputPath = driver::pathFromUtf8(args.input);
    const compiler::FileModuleLoader files;
    compiler::Compilation compilation;

    if (args.fix) {
        auto fixed = fixProgramFiles({args.input, inputPath, text, files, options, args.fixUnsafe}, colors);
        compilation = std::move(fixed.compilation);

        if (!fixed.written) {
            return driver::EXIT_CANNOT_CREATE;
        }
    }
    else {
        compilation = compiler::compileProgram(args.input, inputPath, text, files, options);
    }

    if (args.time) {
        printTime(options.parseOnly ? "parse" : "compile", compileStart);
    }

    std::vector<const common::SourceFile*> sources;
    std::vector<std::string> fileNames;
    std::vector<std::optional<common::SourceFile>> sourceTexts;

    for (const auto& file : compilation.sources) {
        sources.push_back(&file);
        fileNames.push_back(file.name());
        sourceTexts.emplace_back(file);
    }

    const common::DiagnosticRenderer renderer(sources, common::DiagnosticRenderer::Options{colors});

    if (!compilation.diagnostics.diagnostics().empty()) {
        if (args.jsonErrors) {
            std::vector<std::string> diagnostics;

            for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
                diagnostics.push_back(common::diagnosticToJson(diagnostic, sources));
            }

            std::cerr << common::diagnosticsToJsonLine(diagnostics);
        }
        else {
            std::cerr << renderer.render(compilation.diagnostics);
        }
    }

    if (compilation.failedStage == compiler::Compilation::Stage::Internal) {
        return driver::EXIT_INTERNAL_ERROR;
    }

    if (!compilation.succeeded()) {
        return driver::EXIT_COMPILE_ERROR;
    }

    if (args.command == "ast") {
        std::cout << compiler::AstPrinter().print(compilation.statements) << "\n";
        return driver::EXIT_OK;
    }

    if (args.command == "components") {
        std::cout << compiler::writeComponentCatalog(compilation.components);
        return driver::EXIT_OK;
    }

    if (args.command == "disasm") {
        std::cout << driver::disassembleProgram(*compilation.script, args.debugInfo);
        return driver::EXIT_OK;
    }

    const auto runStart = Clock::now();

    // T86.
    if (args.debug.enabled()) {
        DebugArguments debug;
        debug.input = args.input;
        // As it is now, after `--fix`.
        compilation.sources.front().text().toUTF8String(debug.text);
        debug.natives = natives.get();
        debug.libraries = &libraries;
        debug.compilerOptions = args.compilerOptions;
        debug.permissions = args.permissions;
        debug.deterministic = args.deterministic;
        debug.limits = args.limits;
        debug.programArguments = args.programArguments;
        debug.debug = args.debug;
        debug.jsonErrors = args.jsonErrors;
        const auto exitCode = runWithDebugger(debug, colors);

        if (args.time) {
            printTime("run", runStart);
        }

        return exitCode;
    }

    driver::RunSettings settings{colors, &libraries, args.gcStatistics};
    settings.permissions = std::move(args.permissions);
    settings.deterministic = args.deterministic;
    settings.limits = args.limits;
    settings.profile = args.profile;
    settings.sourcePaths = compilation.paths;
    settings.arguments = args.programArguments;
    settings.jsonErrors = args.jsonErrors;
    const auto exitCode = driver::runProgram(compilation.script, fileNames, sourceTexts, settings);

    if (args.time) {
        printTime("run", runStart);
    }

    return exitCode;
}

} // namespace

int main(int argc, char* argv[])
{
    std::locale::global(std::locale("C"));
    const auto arguments = common::platform::commandLineArguments(argc, argv);

    // T54: the commands of the other tools, with their own options (the rest of the command line, as theirs).
    if (arguments.size() > 1 &&
        (arguments[1] == "compile" || arguments[1] == "check" || arguments[1] == "lsp" || arguments[1] == "dap" ||
         arguments[1] == "project" || arguments[1] == "query" || arguments[1] == "mcp")) {
        std::vector<std::string> rest{"ikizama-dev " + arguments[1]};

        // T85.
        if (arguments[1] == "check") {
            rest.push_back("--check");
        }

        rest.insert(rest.end(), arguments.begin() + 2, arguments.end());

        if (arguments[1] == "lsp") {
            return ikizama::apps::runLanguageServer(rest);
        }

        if (arguments[1] == "dap") {
            return ikizama::apps::runDebugAdapter(rest);
        }

        if (arguments[1] == "mcp") {
            return ikizama::apps::runMcpServer(rest, common::platform::executablePath());
        }

        common::platform::prepareConsole();

        if (arguments[1] == "project") {
            return ikizama::apps::runProjectCommand(rest);
        }

        // T67.
        if (arguments[1] == "query") {
            return runQueryCommand(rest);
        }

        return ikizama::apps::runCompiler(rest);
    }

    common::platform::prepareConsole();

    Arguments args;

    try {
        args = parse(arguments);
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
        std::cout << driver::versionText("ikizama-dev") << "\n";
        return driver::EXIT_OK;
    }

    return run(args, colors);
}
