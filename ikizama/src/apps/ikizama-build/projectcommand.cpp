// ikizama-build (T77): builds, runs and tests the targets of a project; see docs/projects.md and docs/tools.md.

#include "projectcommand.h"

#include "ikizama-dev/test.h"

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/json.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/sha256.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/project/builder.h>
#include <ikizama/project/package.h>
#include <ikizama/project/project.h>
#include <ikizama/testing/testreport.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace common = ikizama::core::common;
namespace compiler = ikizama::core::compiler;
namespace driver = ikizama::core::driver;
namespace json = ikizama::core::common::json;
namespace project = ikizama::project;
namespace testing = ikizama::testing;
namespace fs = std::filesystem;

namespace {

using Kind = project::Target::Kind;
using Status = project::TargetResult::Status;

const std::string USAGE = R"(Usage: ikizama-build <command> [options] [targets...] [-- arguments...]

Builds the project declared by the nearest `project.iki`, in the current folder or above it.

Commands:
  build [targets...]    compile the targets (all of them by default) and the libraries they use, only when something
                        changed: `build/lib/<name>.ikl`, `build/bin/<name>.ikb`
  run [target]          build an executable and run it; the arguments after `--` are the program's (os::args())
  test [targets...]     build the libraries of the tests and run their `#[test]` functions
  package [targets...]  make the packages, in build/package: an executable (all of them by default) as one file with the
                        VM and its libraries, in an archive; for a library, the sources of the project
  update [names...]     choose again the versions of the projects of git repositories that this one uses (all of them by
                        default) and write project.lock
  clean                 remove what the builds wrote
  describe [--json]     print the project and its targets
  init [folder]         create a project in a folder (default: the current one)

Options:
  --project <path>      the project file, or its folder, instead of the nearest one
  -j, --jobs <n>        compile at most <n> targets at the same time (default: the number of processors)
  --lib-path <dir>      look for the compiled libraries that are not of the project in <dir> (repeatable), before
                        IKIZAMA_PATH and lib/ikizama of the installation
  --natives <path>      the declarations of native modules of an application, as for ikizamac (repeatable)
  --no-debug-info       leave out lines and source positions
  --color <when>        colors of the diagnostics: auto (default), always, never
  -W error, -W <code>, -A <code>
                        warnings, as for ikizamac
  --runtime <file>      package: the VM to use, the executable `ikizama` of this version (default: the one beside this
                        tool)
  --filter <text>, --only <function>, --list, --format <text|json>, --bless
                        test: as for `ikizama-dev test`
  -h, --help            print this help and exit
  --version             print the version and exit

The permissions are of `run` and `test`; for `package`, the ones that the program will always have.
)" + std::string(driver::PERMISSION_OPTIONS_USAGE) +
                          "\n" + driver::DETERMINISTIC_OPTIONS_USAGE + "\n" + driver::LIMIT_OPTIONS_USAGE + "\n" +
                          driver::PROFILE_OPTIONS_USAGE +
                          R"(
The projects of git repositories are kept in IKIZAMA_CACHE (default: the cache folder of the user).

Exit codes: 0 done (run: or the code of os::exit), 1 errors in the project file or in a target, 2 runtime error or a
failed test, 4 a library is missing or incompatible, 5 run: the program went above a limit, 64 wrong command line,
66 no project or a file not readable, 73 output not writable, 101 internal compiler error.
)";

struct Arguments
{
    std::string command;
    std::vector<std::string> targets;
    std::optional<std::string> project;
    std::vector<std::string> libraryPaths;
    std::vector<std::string> natives;
    project::BuildOptions build;
    std::optional<bool> colors;
    bool json = false;
    TestArguments test;
    // T77b: of `package`; the permissions as they were written.
    project::PackageOptions package;
    std::vector<std::string> programArguments;
    bool help = false;
    bool version = false;
};

Arguments parse(const std::vector<std::string>& args)
{
    Arguments result;
    driver::DeterministicArguments deterministic;
    // The options that only some commands have, checked at the end.
    std::vector<std::pair<std::string, std::string>> particular;
    bool separator = false;

    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto& arg = args[i];
        const auto is = [&](const std::string& name) {
            return arg == name || (name.starts_with("--") && arg.starts_with(name + "="));
        };
        const auto value = [&](const std::string& name) {
            if (arg.size() > name.size() && arg.starts_with(name + "=")) {
                return arg.substr(name.size() + 1);
            }

            if (i + 1 >= args.size()) {
                throw driver::UsageError("missing value after " + name);
            }

            return args[++i];
        };

        if (arg == "--") {
            separator = true;
            result.programArguments.assign(args.begin() + static_cast<std::ptrdiff_t>(i) + 1, args.end());
            break;
        }

        if (arg == "-h" || arg == "--help") {
            result.help = true;
        }
        else if (arg == "--version") {
            result.version = true;
        }
        else if (is("--project")) {
            result.project = value("--project");
        }
        else if (arg == "-j" || is("--jobs")) {
            const auto text = value(arg == "-j" ? "-j" : "--jobs");
            const auto digits =
                !text.empty() && text.size() <= 4 && text.find_first_not_of("0123456789") == std::string::npos;

            if (!digits || std::stoi(text) == 0) {
                throw driver::UsageError("invalid value '" + text + "' for --jobs: a number from 1");
            }

            result.build.jobs = static_cast<unsigned>(std::stoi(text));
        }
        else if (is("--lib-path")) {
            result.libraryPaths.push_back(value("--lib-path"));
        }
        else if (is("--natives")) {
            result.natives.push_back(value("--natives"));
        }
        else if (arg == "--no-debug-info") {
            result.build.debugInfo = false;
        }
        else if (is("--color")) {
            result.colors = driver::colorsFromOption(value("--color"));
        }
        else if (arg == "-W" || arg == "-A") {
            const auto flag = value(arg);

            if (!result.build.compilerOptions.applyFlag(arg, flag)) {
                throw driver::UsageError("invalid value '" + flag + "' for " + arg);
            }
        }
        else if (is("--filter")) {
            particular.emplace_back("--filter", "test");
            result.test.filter = value("--filter");
        }
        else if (is("--only")) {
            particular.emplace_back("--only", "test");
            result.test.only.push_back(value("--only"));
        }
        else if (arg == "--list") {
            particular.emplace_back(arg, "test");
            result.test.list = true;
        }
        else if (arg == "--bless") {
            particular.emplace_back(arg, "test");
            result.test.bless = true;
        }
        else if (is("--format")) {
            particular.emplace_back("--format", "test");
            const auto format = value("--format");

            if (format != "text" && format != "json") {
                throw driver::UsageError("invalid value '" + format + "' for --format: text or json");
            }

            result.test.json = format == "json";
        }
        else if (is("--runtime")) {
            particular.emplace_back("--runtime", "package");
            result.package.runtime = driver::pathFromUtf8(value("--runtime"));
        }
        else if (arg == "--json") {
            particular.emplace_back(arg, "describe");
            result.json = true;
        }
        else if (driver::parsePermissionOption(arg, result.test.permissions)) {
            particular.emplace_back(arg.substr(0, arg.find('=')), "run test package");
            result.package.permissions.push_back(arg);
        }
        else if (deterministic.parse(args, i)) {
            particular.emplace_back(arg.substr(0, arg.find('=')), "run test");
        }
        else if (driver::parseLimitOption(args, i, result.test.limits)) {
            particular.emplace_back(arg.substr(0, arg.find('=')), "run test");
        }
        else if (result.test.profile.parse(args, i)) {
            particular.emplace_back(arg.substr(0, arg.find('=')), "run test");
        }
        else if (arg.size() > 1 && arg.starts_with("-")) {
            throw driver::UsageError("unknown option '" + arg + "'");
        }
        else if (result.command.empty()) {
            static const std::vector<std::string> commands{
                "build", "run", "test", "package", "update", "clean", "describe", "init"};

            if (std::find(commands.begin(), commands.end(), arg) == commands.end()) {
                throw driver::UsageError("unknown command '" + arg + "'");
            }

            result.command = arg;
        }
        else {
            result.targets.push_back(arg);
        }
    }

    if (result.help || result.version) {
        return result;
    }

    if (result.command.empty()) {
        throw driver::UsageError("no command");
    }

    result.test.deterministic = deterministic.options();
    result.test.profile.check();

    for (const auto& [option, commands] : particular) {
        if (commands.find(result.command) == std::string::npos) {
            throw driver::UsageError("the command '" + result.command + "' has no option " + option);
        }
    }

    if (separator && result.command != "run" && result.command != "test") {
        throw driver::UsageError("the command '" + result.command +
                                 "' runs no program: it takes no arguments after `--`");
    }

    if ((result.command == "run" || result.command == "init") && result.targets.size() > 1) {
        throw driver::UsageError(
            "'" + result.command + "' takes one " +
            (result.command == "run" ? "target: the arguments of the program go after `--`" : "folder"));
    }

    if ((result.command == "clean" || result.command == "describe") && !result.targets.empty()) {
        throw driver::UsageError("'" + result.command + "' takes no targets");
    }

    return result;
}

// --- init ---

constexpr const char* MAIN_TEMPLATE = R"(import io;
import "greeting.iki";

io::println(greeting::greet("world"));
)";

constexpr const char* GREETING_TEMPLATE = R"(// The text that greets someone.
export fun greet(name : string) : string {
    return $"hello, {name}";
}
)";

constexpr const char* TEST_TEMPLATE = R"(import "../greeting.iki";

#[test("a greeting has the name")]
fun greetsByName() {
    assert(greeting::greet("Ada") == "hello, Ada");
}
)";

std::string projectTemplate(const std::string& name)
{
    return "import build;\n\nconst app = build::executable(name: \"" + name +
           "\", main: \"main.iki\");\nconst tests = build::test(name: \"tests\", sources: "
           "build::files(\"tests/**/*.iki\"));\n\nbuild::project(name: \"" +
           name + "\", version: \"0.1.0\", targets: [app, tests]);\n";
}

std::string agentsTemplate(const std::string& name)
{
    return "# " + name + R"(

A project in Ikizama, a statically typed interpreted language (`.iki` files). `project.iki` declares its targets
(libraries, executables, tests); a new file is compiled when a target or a file that it imports names it.

| To | Run |
|---|---|
| compile everything | `ikizama-build build` |
| run the program | `ikizama-build run` (its arguments after `--`) |
| run the tests | `ikizama-build test` |
| make the package of the program | `ikizama-build package` |
| list the targets, as JSON | `ikizama-build describe --json` |
| format the code | `ikizama-dev fmt .` |
| explain an error code | `ikizamac --explain E0300` |
| learn the language, in one page for an assistant | `ikizama-dev reference` |
| give these tools to an assistant (MCP) | `ikizama-mcp` |

- After a change: compile, run the tests, format.
- The tests are the `#[test]` functions of the files in `tests/`.
- A program can read files, the environment or the network only with the options `--allow-read`, `--allow-env`,
  `--allow-net`, ... of `run` and `test`.
- `build/` holds the outputs: it is not edited, nor kept in git.
)";
}

// The name of the project of a folder: its own, without what a target cannot have.
std::string nameOf(const fs::path& folder)
{
    std::string name;

    for (const auto c : driver::pathToUtf8(folder.filename())) {
        const auto valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                           static_cast<unsigned char>(c) >= 0x80;
        name += valid ? c : '-';
    }

    name.erase(0, name.find_first_not_of('-'));
    // `tests` is the other target.
    return name.empty() || name == "tests" ? "app" : name;
}

int init(const Arguments& args, bool colors)
{
    std::error_code error;
    const auto given = driver::pathFromUtf8(args.targets.empty() ? "." : args.targets.front());
    auto folder = fs::absolute(given, error).lexically_normal();

    if (!folder.has_filename()) {
        folder = folder.parent_path();
    }

    if (fs::exists(folder / project::PROJECT_FILE, error)) {
        driver::printError(
            std::cerr, "'" + driver::pathToUtf8(given / project::PROJECT_FILE) + "' already exists", colors);
        return driver::EXIT_CANNOT_CREATE;
    }

    const auto name = nameOf(folder);
    const std::vector<std::pair<std::string, std::string>> files{{project::PROJECT_FILE, projectTemplate(name)},
                                                                 {"main.iki", MAIN_TEMPLATE},
                                                                 {"greeting.iki", GREETING_TEMPLATE},
                                                                 {"tests/greeting_tests.iki", TEST_TEMPLATE},
                                                                 {".gitignore", "/build/\n"},
                                                                 {"AGENTS.md", agentsTemplate(name)},
                                                                 {"CLAUDE.md", "@AGENTS.md\n"}};

    for (const auto& [file, text] : files) {
        const auto path = folder / driver::pathFromUtf8(file);

        // Never over a file of the user.
        if (fs::exists(path, error)) {
            std::cout << "kept    " << file << " (it was there)\n";
            continue;
        }

        fs::create_directories(path.parent_path(), error);
        std::ofstream out(path, std::ios::binary);
        out << text;
        out.close();

        if (!out) {
            driver::printError(std::cerr, "cannot write '" + driver::pathToUtf8(path) + "'", colors);
            return driver::EXIT_CANNOT_CREATE;
        }

        std::cout << "created " << file << "\n";
    }

    return driver::EXIT_OK;
}

// --- describe ---

int describe(const project::Project& project, bool asJson)
{
    auto targets = json::Value::makeArray();

    for (const auto& target : project.targets) {
        auto sources = json::Value::makeArray();
        auto libraries = json::Value::makeArray();

        for (const auto& source : target.sources) {
            sources.push(source);
        }

        for (const auto library : target.libraries) {
            libraries.push(project.targets[library].name);
        }

        const auto output = project::Project::outputOf(target);
        auto value = json::Value::makeObject({{"name", target.name}, {"kind", project::kindName(target.kind)}});

        if (target.kind == Kind::Library) {
            value.set("version", target.version);
        }

        // T77b: the sources are relative to the folder of its project.
        if (target.dependency) {
            value.set("dependency", project.dependencies[*target.dependency].source);
        }

        value.set("sources", std::move(sources)).set("libraries", std::move(libraries));
        value.set("output", output.empty() ? json::Value() : json::Value(output));
        targets.push(std::move(value));
    }

    if (asJson) {
        auto dependencies = json::Value::makeArray();

        for (const auto& dependency : project.dependencies) {
            auto value = json::Value::makeObject({{"name", dependency.name},
                                                  {"version", dependency.version},
                                                  {"source", dependency.source},
                                                  {"root", driver::pathToUtf8(dependency.root)}});

            if (!dependency.url.empty()) {
                value.set("reference", dependency.reference).set("commit", dependency.commit);
            }

            dependencies.push(std::move(value));
        }

        std::cout << json::Value::makeObject({{"name", project.name},
                                              {"version", project.version},
                                              {"root", driver::pathToUtf8(project.root)},
                                              {"dependencies", std::move(dependencies)},
                                              {"targets", std::move(targets)}})
                         .dump()
                  << "\n";
        return driver::EXIT_OK;
    }

    std::cout << project.name << " " << project.version << "\n";

    for (const auto& dependency : project.dependencies) {
        std::cout << "  project " << dependency.name << " " << dependency.version << ": " << dependency.source
                  << (dependency.url.empty() ? "" : " (" + dependency.reference + ")") << "\n";
    }

    for (const auto& target : project.targets) {
        std::cout << "  " << project::kindName(target.kind) << " " << target.name;

        if (target.kind == Kind::Library) {
            std::cout << " " << target.version;
        }

        if (target.dependency) {
            std::cout << " of " << project.dependencies[*target.dependency].name;
        }

        std::cout << ":";

        for (const auto& source : target.sources) {
            std::cout << " " << source;
        }

        for (std::size_t i = 0; i < target.libraries.size(); ++i) {
            std::cout << (i == 0 ? " (uses " : ", ") << project.targets[target.libraries[i]].name;
        }

        std::cout << (target.libraries.empty() ? "\n" : ")\n");
    }

    return driver::EXIT_OK;
}

// --- build, run, test ---

std::string quotedNames(const project::Project& project, std::optional<Kind> kind)
{
    std::string names;

    for (const auto& target : project.targets) {
        if (!kind || target.kind == *kind) {
            names += (names.empty() ? "'" : ", '") + target.name + "'";
        }
    }

    return names.empty() ? "none" : names;
}

// The targets named on the command line, all of a kind when it is given (every one of them without names).
std::vector<std::size_t> chooseTargets(const project::Project& project,
                                       const std::vector<std::string>& names,
                                       std::optional<Kind> kind)
{
    std::vector<std::size_t> targets;

    for (const auto& name : names) {
        const auto target = project.find(name);

        if (!target) {
            throw driver::UsageError("the project has no target '" + name + "': it has " + quotedNames(project, kind));
        }

        if (kind && project.targets[*target].kind != *kind) {
            throw driver::UsageError("the target '" + name + "' is of kind " +
                                     project::kindName(project.targets[*target].kind) + ", not " +
                                     project::kindName(*kind));
        }

        if (std::find(targets.begin(), targets.end(), *target) == targets.end()) {
            targets.push_back(*target);
        }
    }

    if (names.empty()) {
        for (std::size_t i = 0; i < project.targets.size(); ++i) {
            if (!kind || project.targets[i].kind == *kind) {
                targets.push_back(i);
            }
        }
    }

    return targets;
}

// Builds the targets, with their diagnostics and what was done on stderr (stdout is of the program run).
int buildTargets(const project::Project& project,
                 const std::vector<std::size_t>& targets,
                 const project::Environment& environment,
                 const Arguments& args,
                 bool summary)
{
    std::size_t built = 0;
    std::size_t upToDate = 0;
    std::size_t failed = 0;
    const auto code = project::build(project, targets, environment, args.build, [&](const auto& result) {
        const auto& target = project.targets[result.target];
        std::cerr << result.diagnostics;

        switch (result.status) {
            case Status::UpToDate:
                upToDate += target.kind == Kind::Test ? 0 : 1;
                break;
            case Status::Built:
                ++built;
                std::cerr << "built " << project::Project::outputOf(target) << "\n";
                break;
            case Status::Failed:
                ++failed;
                driver::printError(
                    std::cerr,
                    std::string("the ") + project::kindName(target.kind) + " `" + target.name + "` was not built",
                    args.build.colors);
                break;
            case Status::Skipped:
                ++failed;
                std::cerr << "skipped `" << target.name << "`: a library it uses was not built\n";
                break;
        }
    });

    if (summary) {
        std::cerr << project.name << ": " << built << " built, " << upToDate << " up to date"
                  << (failed > 0 ? ", " + std::to_string(failed) + " not built" : "") << "\n";
    }

    return code;
}

int run(const project::Project& project,
        std::size_t index,
        const project::Environment& environment,
        const Arguments& args)
{
    const auto& target = project.targets[index];
    const auto output = project::Project::outputOf(target);
    common::BytecodeReader::Program program;

    try {
        program = common::BytecodeReader(environment.natives)
                      .read(common::readBytecodeFile(project.root / driver::pathFromUtf8(output)));
    } catch (const common::BytecodeFormatException& e) {
        driver::printError(
            std::cerr, "'" + output + "' is not a valid Ikizama program: " + e.what(), args.build.colors);
        return driver::EXIT_INVALID_BYTECODE;
    } catch (const std::runtime_error& e) {
        driver::printError(std::cerr, "cannot read '" + output + "': " + e.what(), args.build.colors);
        return driver::EXIT_NO_INPUT;
    }

    auto names = program.sourceNames;

    if (names.empty()) {
        names.push_back(output);
    }

    // The sources, for the runtime errors: the main file is named from the root, its modules from its folder.
    std::vector<std::optional<common::SourceFile>> sources;
    std::vector<std::filesystem::path> sourcePaths;
    const auto main = project.root / driver::pathFromUtf8(target.sources.front());

    for (std::size_t i = 0; i < program.sourceNames.size(); ++i) {
        const auto path = i == 0 ? main : main.parent_path() / driver::pathFromUtf8(program.sourceNames[i]);
        sourcePaths.push_back(path);

        try {
            sources.emplace_back(common::SourceFile::fromUtf8(program.sourceNames[i], driver::readTextFile(path)));
        } catch (const std::runtime_error&) {
            sources.emplace_back(std::nullopt);
        }
    }

    const project::TargetLibraries libraries(project, index, environment);
    driver::RunSettings settings{args.build.colors, &libraries};
    settings.permissions = args.test.permissions;
    settings.deterministic = args.test.deterministic;
    settings.limits = args.test.limits;
    settings.profile = args.test.profile;
    settings.sourcePaths = std::move(sourcePaths);
    settings.arguments = args.programArguments;
    return driver::runProgram(program.script, names, sources, settings);
}

int test(const project::Project& project,
         const std::vector<std::size_t>& targets,
         const project::Environment& environment,
         const Arguments& args)
{
    auto options = args.test;
    options.natives = environment.natives;
    options.compilerOptions = args.build.compilerOptions;
    options.programArguments = args.programArguments;
    options.updateCommand = "ikizama-build test --bless";
    options.bless =
        options.bless || common::platform::environmentVariable("IKIZAMA_BLESS") == std::optional<std::string>("1");

    return withTestProfile(options, args.build.colors, [&] {
        std::vector<testing::FileReport> reports;

        for (const auto index : targets) {
            for (const auto& source : project.targets[index].sources) {
                const project::TargetLibraries libraries(project, index, environment);
                reports.push_back(runTestFile(source,
                                              project.root / driver::pathFromUtf8(source),
                                              libraries,
                                              options,
                                              args.build.colors && !options.json));
            }
        }

        return testing::printReports(
            std::cout, std::cerr, reports, {project.name, options.json, options.list, args.build.colors});
    });
}

// T77b: the packages of the executables named (all of them by default), and of the sources for a library named or when
// the project has no executables.
int package(const project::Project& project,
            const std::vector<std::size_t>& targets,
            const project::Environment& environment,
            const project::LoadOptions& load,
            const Arguments& args)
{
    bool sources = false;

    try {
        for (const auto index : targets) {
            if (project.targets[index].kind != Kind::Executable) {
                sources = true;
                continue;
            }

            const auto file = project::packageExecutable(project, index, environment, args.package);
            std::cerr << "packaged " << file << " (";

            if (args.package.permissions.empty()) {
                std::cerr << "no permissions";
            }

            for (std::size_t i = 0; i < args.package.permissions.size(); ++i) {
                std::cerr << (i == 0 ? "" : " ") << args.package.permissions[i];
            }

            std::cerr << ")\n";
        }

        if (sources) {
            const auto file = project::packageSources(project, environment, load);
            std::cerr << "packaged " << file << " (sources)\n";
        }
    } catch (const project::PackageError& e) {
        driver::printError(std::cerr, e.what(), args.build.colors);
        return e.exitCode();
    }

    return driver::EXIT_OK;
}

// T77b: what changed in the lock file.
void printUpdate(const std::vector<project::LockedDependency>& before, const project::Project& project)
{
    const auto shown = [](const project::LockedDependency& locked) {
        return locked.reference.starts_with("commit ") ? locked.reference.substr(0, 19)
                                                       : locked.reference + " (" + locked.commit.substr(0, 12) + ")";
    };

    for (const auto& now : project.lock) {
        const auto old = std::find_if(
            before.begin(), before.end(), [&](const auto& dependency) { return dependency.url == now.url; });

        if (old == before.end()) {
            std::cerr << now.name << ": " << shown(now) << "\n";
        }
        else if (old->commit != now.commit || old->reference != now.reference) {
            std::cerr << now.name << ": " << shown(*old) << " -> " << shown(now) << "\n";
        }
        else {
            std::cerr << now.name << ": " << shown(now) << ", unchanged\n";
        }
    }

    if (project.lock.empty()) {
        std::cerr << project.name << ": no projects of git repositories\n";
    }
}

int runCommand(const Arguments& args)
{
    const auto colors = args.build.colors;

    if (args.command == "init") {
        return init(args, colors);
    }

    fs::path file;
    std::error_code error;

    if (args.project) {
        file = driver::pathFromUtf8(*args.project);

        if (fs::is_directory(file, error)) {
            file /= project::PROJECT_FILE;
        }

        if (!fs::is_regular_file(file, error)) {
            driver::printError(
                std::cerr, "no project file '" + driver::pathToUtf8(file.generic_u8string()) + "'", colors);
            return driver::EXIT_NO_INPUT;
        }
    }
    else {
        file = project::findProjectFile(fs::current_path(error));

        if (file.empty()) {
            driver::printError(std::cerr,
                               std::string("no `") + project::PROJECT_FILE +
                                   "` in this folder or above it (`ikizama-build init` creates a project)",
                               colors);
            return driver::EXIT_NO_INPUT;
        }
    }

    // Also when the project file has errors.
    if (args.command == "clean") {
        for (const auto& removed : project::clean(driver::programDirectory(file))) {
            std::cerr << "removed " << removed << "\n";
        }

        return driver::EXIT_OK;
    }

    project::LoadOptions load;
    load.colors = colors;
    load.onDownload = [](const std::string& what) {
        std::cerr << what << "\n";
    };
    std::vector<project::LockedDependency> locked;

    if (args.command == "update") {
        load.update = args.targets;

        try {
            locked = project::readLock(driver::programDirectory(file));
        } catch (const std::runtime_error&) {
            // It is written again; with names, loadProject() needs it.
            locked.clear();
        }
    }

    const auto loaded = project::loadProject(file, load);

    if (!loaded) {
        std::cerr << loaded.error().text;
        return driver::EXIT_COMPILE_ERROR;
    }

    const auto& project = loaded.value();
    std::cerr << project.warnings;
    project::writeLock(project);

    if (args.command == "update") {
        printUpdate(locked, project);
        return driver::EXIT_OK;
    }

    if (args.command == "describe") {
        return describe(project, args.json);
    }

    std::optional<Kind> kind;

    if (args.command == "run" || args.command == "test") {
        kind = args.command == "run" ? Kind::Executable : Kind::Test;
    }

    auto targets = chooseTargets(project, args.targets, kind);

    if (args.command == "package") {
        for (const auto target : targets) {
            if (!args.targets.empty() && project.targets[target].dependency) {
                throw driver::UsageError("the target '" + project.targets[target].name + "' is of another project");
            }

            if (!args.targets.empty() && project.targets[target].kind == Kind::Test) {
                throw driver::UsageError("the target '" + project.targets[target].name +
                                         "' is a test: it has no package");
            }
        }

        const auto isExecutable = [&](std::size_t target) {
            return project.targets[target].kind == Kind::Executable;
        };
        const auto executables = std::any_of(targets.begin(), targets.end(), isExecutable);

        if (args.targets.empty() && executables) {
            std::erase_if(targets, [&](std::size_t target) { return !isExecutable(target); });
        }

        if (!executables && !args.package.permissions.empty()) {
            throw driver::UsageError("a package of sources has no permissions: they are of who runs its programs");
        }
    }

    if (args.command == "run" && targets.size() != 1) {
        throw driver::UsageError(targets.empty() ? "the project has no executable to run"
                                                 : "which executable? The project has " + quotedNames(project, kind));
    }

    project::Environment environment;
    std::shared_ptr<const common::NativeRegistry> natives;

    try {
        const auto files = driver::nativeDeclarationFiles(args.natives);
        natives = driver::readNatives(files);
        environment.nativesFingerprint = driver::nativesFingerprint(files);
    } catch (const std::runtime_error& e) {
        driver::printError(
            std::cerr, "cannot read the declarations of the native modules: " + std::string(e.what()), colors);
        return driver::EXIT_NO_INPUT;
    }

    environment.natives = natives.get();
    environment.libraryDirectories = driver::librarySearchPath(args.libraryPaths);

    if (const auto code = buildTargets(project, targets, environment, args, args.command == "build");
        code != driver::EXIT_OK || args.command == "build") {
        return code;
    }

    if (args.command == "package") {
        return package(project, targets, environment, load, args);
    }

    return args.command == "run" ? run(project, targets.front(), environment, args)
                                 : test(project, targets, environment, args);
}

} // namespace

int ikizama::apps::runProjectCommand(const std::vector<std::string>& arguments)
{
    try {
        auto args = parse(arguments);
        args.build.colors = args.colors.value_or(driver::defaultColors());

        if (args.help) {
            std::cout << USAGE;
            return driver::EXIT_OK;
        }

        if (args.version) {
            std::cout << driver::versionText("ikizama-build") << "\n";
            return driver::EXIT_OK;
        }

        return runCommand(args);
    } catch (const driver::UsageError& e) {
        driver::printError(std::cerr, e.what(), driver::defaultColors());
        std::cerr << "\nTry `ikizama-build --help`.\n";
        return driver::EXIT_USAGE;
    } catch (const std::runtime_error& e) {
        driver::printError(std::cerr, e.what(), driver::defaultColors());
        return driver::EXIT_CANNOT_CREATE;
    }
}
