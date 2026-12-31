#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/deterministicoptions.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/driver/exitcodes.h>
#include <ikizama/core/driver/limits.h>
#include <ikizama/core/driver/profiling.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace driver {

// What the executables share (T20, decision D5). The library links only `common` and `vm`, so that the VM
// executable does not contain the compiler; the compilation steps are in compiler/pipeline.h.

// A wrong command line: reported with the usage of the tool and EXIT_USAGE.
class UsageError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// Paths are UTF-8 strings on the command line and in diagnostics (D7).
[[nodiscard]] std::filesystem::path pathFromUtf8(const std::string& path);
[[nodiscard]] std::string pathToUtf8(const std::filesystem::path& path);

// The text of a source file (UTF-8, an initial byte order mark removed). Throws std::runtime_error with the reason
// when it cannot be read.
[[nodiscard]] std::string readTextFile(const std::filesystem::path& path);

// `--color=auto|always|never`: whether the diagnostics on stderr use colors. Throws UsageError on another value.
[[nodiscard]] bool colorsFromOption(std::string_view value);
// The default (auto): stderr is a terminal and NO_COLOR is not set.
[[nodiscard]] bool defaultColors();

// "error: <message>" (in red with colors) on stderr, for the problems that are not diagnostics of a program.
void printError(std::ostream& err, const std::string& message, bool colors);
// T66: the same, or a line of JSON (`--errors-format=json`).
void printError(std::ostream& err, const std::string& message, bool colors, bool json);

// T66: the value of an option whose values are `text` and `json`: whether it is json; else a UsageError.
[[nodiscard]] bool jsonFromOption(std::string_view value, std::string_view option);

// T66: for the usage texts.
inline constexpr const char* ERRORS_FORMAT_USAGE =
    R"(  --errors-format <format>
                        how an error that ends the program is written on stderr: text (default) or json, one line for
                        the tools (see docs/tools.md)
)";

// T28: what a .ikb or .ikl file offers and needs: the name and version of a library, its exports and classes, and the
// compiled libraries it imports with the names it uses. Empty for a program without exports and imports.
[[nodiscard]] std::string describeInterface(const ::ikizama::core::common::BytecodeReader::Program& program);

// The disassembly of a function and of the functions nested in it, recursively, each one with its name.
// T53: debugInfo, also the debug information of every function (Function::DebugInfo).
[[nodiscard]] std::string disassembleProgram(const ::ikizama::core::common::Function& script, bool debugInfo = false);

// The source of a program read from a .ikb file, for the runtime errors: sourceName as recorded by the compiler
// (relative to the current directory or absolute), otherwise a file with that name next to the .ikb file. Empty
// when it cannot be found.
[[nodiscard]] std::optional<::ikizama::core::common::SourceFile> findSource(const std::string& sourceName,
                                                                            const std::filesystem::path& bytecodePath);

// T93: where that file is, nullopt when it cannot be found.
[[nodiscard]] std::optional<std::filesystem::path> findSourcePath(const std::string& sourceName,
                                                                  const std::filesystem::path& bytecodePath);

struct RunSettings
{
    bool colors = false;
    // T28: where the compiled libraries that the program imports are found; nullptr: none.
    const ::ikizama::core::common::LibraryLoader* libraries = nullptr;
    // T47: what the garbage collector did, printed on stderr at the end (`ikizama-dev run --gc-stats`).
    bool gcStatistics = false;
    // T69: what the program may access (`--allow-read`, ...); nothing by default.
    ::ikizama::core::common::Permissions permissions;
    // T71: a deterministic run (`--deterministic`).
    std::optional<::ikizama::core::common::DeterministicOptions> deterministic;
    // T44b: the arguments of the program (os::args()).
    std::vector<std::string> arguments;
    // T85: none by default.
    RunLimits limits;
    // T93: none by default.
    ProfileArguments profile;
    // T93: where the source files are, by file id, for the profile; empty, or shorter, when unknown.
    std::vector<std::filesystem::path> sourcePaths;
    // T66: the error that ends the program is written as JSON (`--errors-format=json`).
    bool jsonErrors = false;
};

// T28: the directories where the compiled libraries (.ikl) are looked for, in order: the directory of the program
// (when given: its main .iki or .ikb file), the ones given on the command line (`--lib-path`), the ones of the
// environment variable IKIZAMA_PATH, then `lib/ikizama` of the installation (next to the directory of the executable:
// `<prefix>/bin/ikizama` uses `<prefix>/lib/ikizama`).
[[nodiscard]] std::vector<std::filesystem::path> librarySearchPath(const std::vector<std::string>& commandLine,
                                                                   const std::filesystem::path& program = {});

// T80: the files of declarations of native modules (common/nativedeclarations.h) that the tools read, in order: the ones
// given on the command line (`--natives`), then the ones of the environment variable IKIZAMA_NATIVES, then the ones in
// `share/ikizama/natives` of the installation (`<prefix>/bin/ikizamac` reads `<prefix>/share/ikizama/natives`). Each
// path is a file or a directory, whose `.json` files are read in the order of their names; a missing directory of the
// environment or of the installation is skipped, a missing path of the command line is not (readNatives() reports it).
[[nodiscard]] std::vector<std::filesystem::path> nativeDeclarationFiles(const std::vector<std::string>& commandLine);

// T80: the native modules known to the tools: the standard library and the modules declared by the files (the first
// declaration of a module wins). Without files, the standard library itself. Throws std::runtime_error ("<file>:
// <reason>") when a file cannot be read or is not valid.
[[nodiscard]] std::shared_ptr<const ::ikizama::core::common::NativeRegistry> readNatives(
    const std::vector<std::filesystem::path>& files);

// T77c: what tells apart the native modules declared by some files, for the state of a build (project/builder.h): the
// tools that read the same files do not compile again what another one compiled. Throws std::runtime_error.
[[nodiscard]] std::string nativesFingerprint(const std::vector<std::filesystem::path>& files);

// T69: the options that grant permissions to the program run (`ikizama`, `ikizama-dev run`), for the usage texts.
inline constexpr const char* PERMISSION_OPTIONS_USAGE =
    R"(Permissions (none by default; the console is always allowed; lists separated by commas):
  --allow-read[=<paths>]   read the files, or only these files and folders (with everything below them)
  --allow-write[=<paths>]  write, create and remove files, or only in these files and folders
  --allow-env[=<names>]    read the environment variables, or only these
  --allow-net[=<hosts>]    use the network, or only these hosts (`host` or `host:port`)
  --allow-run[=<programs>] start other programs, or only these
  --allow-all              all of them
)";

// T69: reads an option `--allow-...` of the command line into permissions: false for another option; a malformed one
// is a UsageError.
bool parsePermissionOption(const std::string& argument, ::ikizama::core::common::Permissions& permissions);

// T71: the options of a deterministic run, for the usage texts.
inline constexpr const char* DETERMINISTIC_OPTIONS_USAGE =
    R"(Deterministic runs (the same input gives the same output, every time):
  --deterministic          the time starts from a fixed instant and moves with the steps of the program, the local zone is
                           UTC, the random numbers come from a seed, the only environment variables are the ones named by
                           --allow-env=<names>
  --now <instant>          with --deterministic: when the program starts (default 2026-01-01T00:00:00Z)
  --seed <n>               with --deterministic: the seed of the random numbers of the system (default 0)
)";

// T71: the options of a deterministic run as they are read from a command line.
class DeterministicArguments
{
public:
    // Reads args[index] when it is one of them (index moves to its value when it is the next argument): false for another
    // option; a wrong or missing value is a UsageError.
    bool parse(const std::vector<std::string>& args, std::size_t& index);
    // After the whole command line: nullopt without `--deterministic`, a UsageError when `--now` or `--seed` are given
    // without it.
    [[nodiscard]] std::optional<::ikizama::core::common::DeterministicOptions> options() const;

private:
    bool m_enabled = false;
    // The first option that needs `--deterministic`.
    std::string m_needing;
    ::ikizama::core::common::DeterministicOptions m_options;
};

// The value of `--now`, or of `--seed` (0 to 2^64 - 1), into the options; a UsageError when it is wrong.
void setDeterministicNow(::ikizama::core::common::DeterministicOptions& options, const std::string& text);
void setDeterministicSeed(::ikizama::core::common::DeterministicOptions& options, const std::string& text);

// The directory of a program file, absolute (the current directory for a bare file name).
[[nodiscard]] std::filesystem::path programDirectory(const std::filesystem::path& program);

// T28: a program that cannot be linked to its libraries (vm::LinkError), rendered as a diagnostic on stderr.
void printLinkError(std::ostream& err, const std::runtime_error& error, bool colors, bool json = false);

// Runs a verified script, linked to the compiled libraries it imports (T28: EXIT_LINK_ERROR when one is missing or
// incompatible); print goes to stdout. fileNames: the source files by file id (the main one first, then
// the modules, T26); sources: their text when available. A runtime error is rendered on stderr with the source of
// its file when it is available (otherwise with the file name and the line, when known). Returns EXIT_OK,
// EXIT_RUNTIME_ERROR, EXIT_INVALID_BYTECODE or EXIT_LINK_ERROR; T44b: the code of os::exit(code), without a message;
// T85: EXIT_LIMIT_EXCEEDED above one of the limits. A program that the time limit cannot stop ends the whole process
// (exitStuckProgram()). T93: the profile is written at the end however the program ended; EXIT_CANNOT_CREATE when it
// cannot be and the program ended well.
[[nodiscard]] int runProgram(const std::shared_ptr<::ikizama::core::common::Function>& script,
                             const std::vector<std::string>& fileNames,
                             const std::vector<std::optional<::ikizama::core::common::SourceFile>>& sources,
                             const RunSettings& settings);

// The entry of the error catalog (docs/errors.md, embedded at build time) for a code such as E0308 or W0001;
// empty when there is none.
[[nodiscard]] std::optional<std::string> explainError(std::string_view code);

// T68: docs/ai-reference.md, the language in a few pages for an AI assistant (embedded at build time).
[[nodiscard]] const std::string& languageReference();
// T87: docs/stdlib.md, the standard library (embedded at build time).
[[nodiscard]] const std::string& libraryReference();
// The whole catalog (generated source).
[[nodiscard]] const std::string& errorCatalog();

// Version line of the tools: "<tool> <version> (.ikb format <major>.<minor>)".
[[nodiscard]] std::string versionText(const std::string& tool);

} // namespace driver
} // namespace core
} // namespace ikizama
