// ikizamac: the compiler (T20). Compiles a .iki file into a .ikb file; see docs/tools.md.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/bytecodeverifier.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>

#include "fix.h"
#include "ikizamac.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace common = ikizama::core::common;
namespace compiler = ikizama::core::compiler;
namespace driver = ikizama::core::driver;

namespace {

constexpr const char* USAGE = R"(Usage: ikizamac [options] <file.iki>
       ikizamac --check [options] <file.iki>...
       ikizamac --explain <code>

Compiles an Ikizama program into a .ikb file, run by `ikizama`, or a library into a .ikl file.

Options:
  -o <file>             write the program to <file> (default: the source file with the .ikb extension)
  --lib <name>          compile a library named <name>, imported with `import <name>;` (default output:
                        <name>.ikl next to the source file); several files are one module of the library:
                        `ikizamac --lib <name> <a.iki> <b.iki>`
  --lib-version <ver>   the version of the library (default 0.0.0), shown when a program is linked to it
  --lib-path <dir>      look for the compiled libraries that the source imports in <dir> (repeatable), before
                        IKIZAMA_PATH and lib/ikizama of the installation (after the directory of the program)
  --natives <path>      the declarations of native modules of an application (a .json file written by it, or a
                        directory of them; repeatable), before IKIZAMA_NATIVES and share/ikizama/natives of the
                        installation: the program can import them (see docs/embedding.md)
  --check               only look for errors and warnings, without writing anything; several files are several programs
                        (with --lib one library)
  --disassemble         also print the bytecode of every function on stdout
  --no-debug-info       leave out lines and source positions (runtime errors without position)
  --color <when>        colors of the diagnostics: auto (default), always, never
  --diagnostics-format <format>
                        text (default: rendered on stderr) or json (on stdout, for the tools; see docs/tools.md)
  --fix                 apply the safe fixes of the diagnostics to the files of the program (and of the modules it
                        imports), then compile what they are now
  --fix-unsafe          also the fixes to review: look at the changes
  -W error              treat warnings as errors
  -W <code>             enable the warning <code> (e.g. -W W0007)
  -A <code>             allow (disable) the warning <code>
  --explain <code>      print the explanation of an error or warning code (e.g. E0300) and exit
  -h, --help            print this help and exit
  --version             print the version and exit

Exit codes: 0 compiled (or, with --check, no errors), 1 compilation errors, 64 wrong command line, 66 source or
declarations not readable, 73 output (or a fixed file) not writable, 101 internal compiler error.
)";

struct Arguments
{
    std::string input;
    // U20: the other files of a library.
    std::vector<std::string> moreInputs;
    std::optional<std::string> output;
    std::optional<std::string> library;
    std::string libraryVersion = "0.0.0";
    std::vector<std::string> libraryPaths;
    std::vector<std::string> natives;
    bool disassemble = false;
    // T85.
    bool check = false;
    // T66.
    bool fix = false;
    bool fixUnsafe = false;
    bool debugInfo = true;
    std::optional<bool> colors;
    bool jsonDiagnostics = false;
    compiler::CompilerOptions compilerOptions;
    std::optional<std::string> explain;
    bool help = false;
    bool version = false;
};

// `--name value` or `--name=value`.
std::string optionValue(const std::vector<std::string>& args, std::size_t& i, const std::string& name)
{
    const auto& arg = args[i];

    if (arg.size() > name.size() && arg.starts_with(name + "=")) {
        return arg.substr(name.size() + 1);
    }

    if (i + 1 >= args.size()) {
        throw driver::UsageError("missing value after " + name);
    }

    return args[++i];
}

Arguments parse(const std::vector<std::string>& args)
{
    Arguments result;

    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto& arg = args[i];

        if (arg == "-h" || arg == "--help") {
            result.help = true;
        }
        else if (arg == "--version") {
            result.version = true;
        }
        else if (arg == "-o") {
            result.output = optionValue(args, i, arg);
        }
        else if (arg == "--lib" || arg.starts_with("--lib=")) {
            result.library = optionValue(args, i, "--lib");

            if (!common::isLibraryName(*result.library)) {
                throw driver::UsageError("invalid library name '" + *result.library +
                                         "': it must be a name like the ones of the variables");
            }
        }
        else if (arg == "--lib-version" || arg.starts_with("--lib-version=")) {
            result.libraryVersion = optionValue(args, i, "--lib-version");
        }
        else if (arg == "--lib-path" || arg.starts_with("--lib-path=")) {
            result.libraryPaths.push_back(optionValue(args, i, "--lib-path"));
        }
        else if (arg == "--natives" || arg.starts_with("--natives=")) {
            result.natives.push_back(optionValue(args, i, "--natives"));
        }
        else if (arg == "--check") {
            result.check = true;
        }
        else if (arg == "--fix" || arg == "--fix-unsafe") {
            result.fix = true;
            result.fixUnsafe = result.fixUnsafe || arg == "--fix-unsafe";
        }
        else if (arg == "--disassemble") {
            result.disassemble = true;
        }
        else if (arg == "--no-debug-info") {
            result.debugInfo = false;
            // U18: nor the places of the objects of the components.
            result.compilerOptions.componentSources = false;
        }
        else if (arg == "--color" || arg.starts_with("--color=")) {
            result.colors = driver::colorsFromOption(optionValue(args, i, "--color"));
        }
        else if (arg == "--diagnostics-format" || arg.starts_with("--diagnostics-format=")) {
            result.jsonDiagnostics =
                driver::jsonFromOption(optionValue(args, i, "--diagnostics-format"), "--diagnostics-format");
        }
        else if (arg == "--explain" || arg.starts_with("--explain=")) {
            result.explain = optionValue(args, i, "--explain");
        }
        else if (arg == "-W" || arg == "-A") {
            const auto value = optionValue(args, i, arg);

            if (!result.compilerOptions.applyFlag(arg, value)) {
                throw driver::UsageError("invalid value '" + value + "' for " + arg);
            }
        }
        else if (arg.size() > 1 && arg.starts_with("-")) {
            throw driver::UsageError("unknown option '" + arg + "'");
        }
        else if (result.input.empty()) {
            result.input = arg;
        }
        else {
            result.moreInputs.push_back(arg);
        }
    }

    if (!result.moreInputs.empty() && !result.library && !result.check) {
        throw driver::UsageError("more than one input file ('" + result.input + "', '" + result.moreInputs.front() +
                                 "'): only a library (--lib) is made of several files");
    }

    if (result.check && (result.output || result.disassemble)) {
        throw driver::UsageError(std::string("--check only looks for errors: it has no ") +
                                 (result.output ? "output file (-o)" : "--disassemble"));
    }

    if (!result.help && !result.version && !result.explain && result.input.empty()) {
        throw driver::UsageError("no input file");
    }

    return result;
}

// What a source and the files it is made of compile to; T85: also without writing it.
struct CompiledInput
{
    std::filesystem::path path;
    // EXIT_OK, or why there is no program.
    int exitCode = driver::EXIT_OK;
    // Missing when a file cannot be read (already reported).
    std::optional<compiler::Compilation> compilation;
};

// The native modules: the standard library and the declared ones (T80); nullptr when a file of declarations cannot be
// read (already reported).
std::shared_ptr<const common::NativeRegistry> readNatives(const Arguments& args, bool colors)
{
    try {
        return driver::readNatives(driver::nativeDeclarationFiles(args.natives));
    } catch (const std::runtime_error& e) {
        driver::printError(
            std::cerr, "cannot read the declarations of the native modules: " + std::string(e.what()), colors);
        return nullptr;
    }
}

CompiledInput compileInput(const std::string& input,
                           const Arguments& args,
                           const common::NativeRegistry& natives,
                           bool colors)
{
    CompiledInput result;
    result.path = driver::pathFromUtf8(input);
    std::string text;

    try {
        text = driver::readTextFile(result.path);
    } catch (const std::runtime_error& e) {
        driver::printError(std::cerr, "cannot read '" + input + "': " + e.what(), colors);
        result.exitCode = driver::EXIT_NO_INPUT;
        return result;
    }

    compiler::CompilationOptions options;
    options.compilerOptions = args.compilerOptions;
    options.natives = &natives;
    // T28: the compiled libraries it imports, and the library it is.
    const common::FileLibraryLoader libraries(driver::librarySearchPath(args.libraryPaths, result.path), &natives);
    options.libraries = &libraries;
    options.libraryName = args.library;

    // U20: the other files of the library, named relative to the first as the modules are.
    if (args.library) {
        for (const auto& other : args.moreInputs) {
            const auto path = driver::pathFromUtf8(other);

            try {
                auto relative = path.lexically_relative(result.path.parent_path());
                options.libraryFiles.push_back(
                    {driver::pathToUtf8(relative.empty() ? path : relative), path, driver::readTextFile(path)});
            } catch (const std::runtime_error& e) {
                driver::printError(std::cerr, "cannot read '" + other + "': " + e.what(), colors);
                result.exitCode = driver::EXIT_NO_INPUT;
                return result;
            }
        }
    }

    // The modules it imports are read from the disk, relative to the importing file (T26).
    const compiler::FileModuleLoader files;

    if (args.fix) {
        auto fixed = fixProgramFiles({input, result.path, text, files, options, args.fixUnsafe}, colors);
        result.compilation = std::move(fixed.compilation);

        if (!fixed.written) {
            result.exitCode = driver::EXIT_CANNOT_CREATE;
            return result;
        }
    }
    else {
        result.compilation = compiler::compileProgram(input, result.path, text, files, options);
    }

    if (result.compilation->failedStage == compiler::Compilation::Stage::Internal) {
        result.exitCode = driver::EXIT_INTERNAL_ERROR;
    }
    else if (!result.compilation->succeeded()) {
        result.exitCode = driver::EXIT_COMPILE_ERROR;
    }

    return result;
}

void printDiagnostics(const common::DiagnosticBag& diagnostics,
                      const std::vector<common::SourceFile>& files,
                      const Arguments& args,
                      bool colors)
{
    std::vector<const common::SourceFile*> sources;

    for (const auto& file : files) {
        sources.push_back(&file);
    }

    if (args.jsonDiagnostics) {
        // T50: always one JSON document, also without diagnostics.
        std::cout << common::diagnosticsToJson(diagnostics, sources);
    }
    else if (!diagnostics.diagnostics().empty()) {
        const common::DiagnosticRenderer renderer(sources, common::DiagnosticRenderer::Options{colors});
        std::cerr << renderer.render(diagnostics);
    }
}

// T85: `--check`: every file is a program (or with --lib they are one library), compiled and verified; nothing is written.
int check(const Arguments& args, bool colors)
{
    const auto natives = readNatives(args, colors);

    if (!natives) {
        return driver::EXIT_NO_INPUT;
    }

    std::vector<std::string> inputs{args.input};

    if (!args.library) {
        inputs.insert(inputs.end(), args.moreInputs.begin(), args.moreInputs.end());
    }

    // As JSON the diagnostics of all the programs are one document, as text each program has its own; the ones of a file
    // that several programs import are given once.
    common::DiagnosticBag diagnostics(std::numeric_limits<std::size_t>::max());
    std::vector<common::SourceFile> files;
    std::set<std::tuple<std::filesystem::path, std::int64_t, std::int64_t, std::string, std::string>> known;
    int exitCode = driver::EXIT_OK;

    for (const auto& input : inputs) {
        auto compiled = compileInput(input, args, *natives, colors);

        if (compiled.exitCode == driver::EXIT_OK) {
            try {
                common::BytecodeVerifier().verify(*compiled.compilation->script);
            } catch (const common::BytecodeVerificationException& e) {
                compiled.exitCode = driver::EXIT_INTERNAL_ERROR;
                compiled.compilation->diagnostics.add(common::Diagnostic::error(
                    "", "internal compiler error: the program made from '" + input + "' is not valid: " + e.what()));
            }
        }

        // The worst one: the codes grow with it.
        exitCode = std::max(exitCode, compiled.exitCode);

        if (!compiled.compilation) {
            continue;
        }

        const auto& compilation = *compiled.compilation;

        // As they are when it is compiled.
        if (inputs.size() == 1) {
            printDiagnostics(compilation.diagnostics, compilation.sources, args, colors);
            return exitCode;
        }

        if (!args.jsonDiagnostics) {
            diagnostics = common::DiagnosticBag(std::numeric_limits<std::size_t>::max());
            files.clear();
        }

        const auto firstFile = static_cast<std::int32_t>(files.size());

        for (std::size_t i = 0; i < compilation.sources.size(); ++i) {
            const auto& source = compilation.sources[i];

            // The modules are named from the folder of their program, which here can be one of many.
            if (i > 0) {
                const auto path = compiled.path.parent_path() / driver::pathFromUtf8(source.name());
                const auto name = path.lexically_normal().generic_u8string();
                files.emplace_back(std::string(name.begin(), name.end()), source.text());
            }
            else {
                files.push_back(source);
            }
        }

        for (auto diagnostic : compilation.diagnostics.diagnostics()) {
            // A label that knows only its line would be of the first file of all.
            if (diagnostic.primary && !diagnostic.primary->span && diagnostic.primary->line) {
                const auto start = compilation.sources.front().lineStart(*diagnostic.primary->line);
                diagnostic.primary->span = common::Span{start, start, 0};
            }

            if (diagnostic.primary && diagnostic.primary->span) {
                const auto& span = *diagnostic.primary->span;
                const auto file = static_cast<std::size_t>(span.fileId);

                if (file < compilation.paths.size() &&
                    !known.emplace(compilation.paths[file], span.start, span.end, diagnostic.code, diagnostic.message)
                         .second) {
                    continue;
                }

                diagnostic.primary->span->fileId += firstFile;
            }

            for (auto& label : diagnostic.secondary) {
                if (label.span) {
                    label.span->fileId += firstFile;
                }
            }

            for (auto& fix : diagnostic.fixes) {
                for (auto& edit : fix.edits) {
                    edit.span.fileId += firstFile;
                }
            }

            diagnostics.add(std::move(diagnostic));
        }

        if (!args.jsonDiagnostics) {
            printDiagnostics(diagnostics, files, args, colors);
        }
    }

    if (args.jsonDiagnostics) {
        printDiagnostics(diagnostics, files, args, colors);
    }

    return exitCode;
}

int compile(const Arguments& args, bool colors)
{
    const auto natives = readNatives(args, colors);

    if (!natives) {
        return driver::EXIT_NO_INPUT;
    }

    const auto compiled = compileInput(args.input, args, *natives, colors);

    if (!compiled.compilation) {
        return compiled.exitCode;
    }

    const auto& inputPath = compiled.path;
    const auto& compilation = *compiled.compilation;
    printDiagnostics(compilation.diagnostics, compilation.sources, args, colors);

    if (compiled.exitCode != driver::EXIT_OK) {
        return compiled.exitCode;
    }

    if (args.disassemble) {
        std::cout << driver::disassembleProgram(*compilation.script);
    }

    auto outputPath = args.output ? driver::pathFromUtf8(*args.output) : inputPath;

    if (!args.output && args.library) {
        outputPath = inputPath.parent_path() / driver::pathFromUtf8(*args.library + common::LIBRARY_EXTENSION);
    }
    else if (!args.output) {
        outputPath.replace_extension(".ikb");
    }

    std::vector<std::string> modules;

    for (std::size_t i = 1; i < compilation.sources.size(); ++i) {
        modules.push_back(compilation.sources[i].name());
    }

    common::BytecodeWriter::Options writerOptions{args.debugInfo, args.input, modules};

    // Where the sources are, for a debugger (with the debug information only): relative to the file written, so that
    // the two can move together and no absolute path of this machine is kept.
    if (args.debugInfo) {
        const auto sources = driver::programDirectory(inputPath);
        const auto relative = sources.lexically_relative(driver::programDirectory(outputPath));
        // With `/` on every platform (the file can be used on another one).
        const auto root = (relative.empty() ? sources : relative).generic_u8string();
        writerOptions.sourceRoot = std::string(root.begin(), root.end());
    }

    if (args.library) {
        writerOptions.library = common::LibraryInfo{*args.library, args.libraryVersion};
        // The source names of a library are relative to its main file: the file name, not the path given here.
        writerOptions.sourceName = driver::pathToUtf8(inputPath.filename());
    }

    const auto bytes = common::BytecodeWriter(writerOptions).write(*compilation.script);

    try {
        common::writeBytecodeFile(outputPath, bytes);
    } catch (const std::runtime_error& e) {
        driver::printError(std::cerr, "cannot write '" + driver::pathToUtf8(outputPath) + "': " + e.what(), colors);
        return driver::EXIT_CANNOT_CREATE;
    }

    return driver::EXIT_OK;
}

} // namespace

int ikizama::apps::runCompiler(const std::vector<std::string>& arguments)
{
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
        std::cout << driver::versionText("ikizamac") << "\n";
        return driver::EXIT_OK;
    }

    if (args.explain) {
        if (const auto text = driver::explainError(*args.explain)) {
            std::cout << *text;
            return driver::EXIT_OK;
        }

        driver::printError(std::cerr, "no error or warning with the code '" + *args.explain + "'", colors);
        return driver::EXIT_USAGE;
    }

    return args.check ? check(args, colors) : compile(args, colors);
}
