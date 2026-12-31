// UI tests (in the style of rustc/tests/ui): every .iki file below this folder is a test case, and every .ikui file
// (components, U17).
//
// Expectations are declared in comments, anywhere in the file:
//
//   // expect-value: 42                          typed literal: none, true, 42, 42.0, "text"
//   // expect-output: hello\n                     appended in order; \n \t \r \" \\ escapes
//   // expect-error: compile 3:12 E0201 message   stage line[:column] [code] substring of the message
//   // expect-trace: f:5 g:9 <script>:12           runtime errors: stack trace, innermost frame first
//                                                 (a library function has no line: `math::sqrt <script>:3`)
//   // expect-fixed: safe                         T84: what `--fix` (safe) or `--fix-unsafe` (review) leaves has no
//                                                 errors; it is in `<name>.fixed`
//   // compile-flags: -W error -A W0001 -W W0007    options of the compiler, as on the command line (T17)
//
// Stages: scan, parse, compile, runtime. The line is mandatory, the column and the code are checked when given.
// A file must declare at least one expectation; expect-value and expect-error are exclusive.
// Every program runs three times: normally, with the GC in stress mode (a collection after every allocation) and
// from its .ikb form (T18: written, read back and compared by disassembly).
//
// Programs made of several files (T26): a folder below `modules/` is one test case, `main.iki` with the
// expectations; the other files of the folder are the modules it imports (not test cases themselves).
//
// Components (U18): `components/**/*.ikui` (and the `.iki` files there) run with the module `ui` of componentsmodule.h,
// whose `$show` prints the tree of the component of the program.
//
// Golden files: a program with errors or warnings (T17) has a `<name>.stderr` next to it with the diagnostics
// exactly as rendered for users (without colors). Run the tests with IKIZAMA_BLESS=1 to create or update them (like
// `--bless` in rustc), then review the diff.

#include <ikizama/tests/global/componentsmodule.h>
#include <ikizama/tests/global/runner.h>

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/fixes.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/compiler/fixer.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

#include <gtest/gtest.h>

namespace fs = std::filesystem;
using namespace ::ikizama::tests;
using ::ikizama::core::vm::Heap;

namespace {

struct ExpectedError
{
    Stage stage;
    int line;
    std::optional<int> column;
    std::string code;
    std::string message;
};

struct Expectations
{
    std::optional<::ikizama::core::common::Variant> value;
    std::optional<std::string> output;
    std::optional<ExpectedError> error;
    std::optional<std::vector<std::string>> trace;
    // T84: "safe" or "review".
    std::string fixed;
    ::ikizama::core::compiler::CompilerOptions compilerOptions;
    // Problems in the expectation comments themselves.
    std::vector<std::string> problems;
};

std::string trim(const std::string& s)
{
    const auto begin = s.find_first_not_of(" \t\r");

    if (begin == std::string::npos) {
        return {};
    }

    const auto end = s.find_last_not_of(" \t\r");
    return s.substr(begin, end - begin + 1);
}

Expectations parseExpectations(const std::string& source)
{
    static const std::regex directive(
        R"(^\s*//\s*(expect-value|expect-output|expect-error|expect-trace|expect-fixed|compile-flags):\s?(.*)$)");
    static const std::regex errorSpec(R"(^(\w+)\s+(\d+)(?::(\d+))?\s+(?:([EW]\d{4})\s+)?(.+)$)");

    Expectations e;
    std::istringstream lines(source);
    std::string line;
    int lineNumber = 0;

    while (std::getline(lines, line)) {
        ++lineNumber;

        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        std::smatch m;

        if (!std::regex_match(line, m, directive)) {
            continue;
        }

        const auto kind = m[1].str();
        const auto arg = m[2].str();
        const auto where = "line " + std::to_string(lineNumber) + ": ";

        if (kind == "expect-value") {
            if (e.value) {
                e.problems.push_back(where + "expect-value declared more than once");
            }

            if (auto v = parseLiteral(trim(arg)); v) {
                e.value = v;
            }
            else {
                e.problems.push_back(where + "invalid literal in expect-value: " + arg);
            }
        }
        else if (kind == "compile-flags") {
            std::istringstream words(arg);

            for (std::string flag, value; words >> flag >> value;) {
                if (!e.compilerOptions.applyFlag(flag, value)) {
                    e.problems.push_back(where + "unknown compile flag: " + flag + " " + value);
                }
            }
        }
        else if (kind == "expect-fixed") {
            e.fixed = trim(arg);

            if (e.fixed != "safe" && e.fixed != "review") {
                e.problems.push_back(where + "expect-fixed must be `safe` or `review`: " + arg);
            }
        }
        else if (kind == "expect-output") {
            e.output = e.output.value_or("") + unescape(arg);
        }
        else if (kind == "expect-trace") {
            std::istringstream frames(arg);
            std::vector<std::string> trace;

            for (std::string frame; frames >> frame;) {
                trace.push_back(frame);
            }

            e.trace = trace;
        }
        else {
            std::smatch em;
            const auto spec = trim(arg);

            if (e.error) {
                e.problems.push_back(where + "expect-error declared more than once");
            }
            else if (!std::regex_match(spec, em, errorSpec) || !stageFromString(em[1].str())) {
                e.problems.push_back(where + "expect-error must be '<stage> <line>[:<column>] <message>': " + arg);
            }
            else {
                ExpectedError error{
                    *stageFromString(em[1].str()), std::stoi(em[2].str()), std::nullopt, em[4].str(), em[5].str()};
                if (em[3].matched) {
                    error.column = std::stoi(em[3].str());
                }

                e.error = error;
            }
        }
    }

    if (!e.value && !e.output && !e.error) {
        e.problems.push_back("no expect-value, expect-output or expect-error declared");
    }

    if (e.value && e.error) {
        e.problems.push_back("expect-value and expect-error are mutually exclusive");
    }

    if (e.trace && (!e.error || e.error->stage != Stage::Runtime)) {
        e.problems.push_back("expect-trace requires a runtime expect-error");
    }

    return e;
}

std::string readFile(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

std::vector<fs::path> discoverPrograms()
{
    std::vector<fs::path> files;

    for (const auto& entry : fs::recursive_directory_iterator(IKIZAMA_TEST_PROGRAMS_DIR)) {
        if (entry.is_regular_file() && (entry.path().extension() == ".iki" || entry.path().extension() == ".ikui")) {
            // In the folders of the module tests only main.iki is a test case.
            const auto relative = fs::relative(entry.path(), IKIZAMA_TEST_PROGRAMS_DIR).generic_string();

            if ((relative.starts_with("modules/") || relative.starts_with("components/modules/")) &&
                entry.path().filename() != "main.iki") {
                continue;
            }

            files.push_back(entry.path());
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

// Path of a program relative to the programs folder, with '/' separators: the file name in diagnostics.
std::string relativeName(const fs::path& path)
{
    return fs::relative(path, IKIZAMA_TEST_PROGRAMS_DIR).generic_string();
}

// The modules are read from the disk, next to the program (T26).
std::shared_ptr<const ::ikizama::core::compiler::ModuleLoader> moduleLoader()
{
    static const auto loader = std::make_shared<const ::ikizama::core::compiler::FileModuleLoader>();
    return loader;
}

bool blessing()
{
    return ::ikizama::core::common::platform::environmentVariable("IKIZAMA_BLESS").value_or("0") == "1";
}

void writeFile(const fs::path& path, const std::string& content)
{
    std::ofstream file(path, std::ios::binary);
    file << content;
}

// U18: the programs of `components/` are compiled and run with a small module of items (componentsmodule.h); those that
// need a compiler without one are in `components/without_library/`.
const ::ikizama::core::common::NativeRegistry* nativesOf(const fs::path& path)
{
    const auto name = relativeName(path);
    return name.starts_with("components/") && !name.starts_with("components/without_library/") ? &componentsRegistry()
                                                                                               : nullptr;
}

std::string testName(const fs::path& path)
{
    auto name = fs::relative(path, IKIZAMA_TEST_PROGRAMS_DIR).replace_extension().generic_string();
    std::replace_if(name.begin(), name.end(), [](unsigned char c) { return !std::isalnum(c); }, '_');
    return name;
}

} // namespace

struct ProgramCase
{
    fs::path path;
    // T47: a step of the incremental collector after every allocating instruction (`_gcstress`, the colors checked in
    // Debug builds), or a whole collection (`_gcfull`).
    Heap::Stress gcStress;
    // T18: the program is run from its .ikb form (written and read back).
    bool roundTrip = false;
};

void PrintTo(const ProgramCase& c, std::ostream* os)
{
    *os << c.path.generic_string()
        << (c.gcStress == Heap::Stress::Incremental ? " (GC stress)"
            : c.gcStress == Heap::Stress::Full      ? " (GC stress, full collections)"
                                                    : "")
        << (c.roundTrip ? " (.ikb round trip)" : "");
}

// Checks the value, output, error and stack trace of a run against the expectations of the program.
void checkExpectations(const Expectations& expected, const RunResult& result)
{
    const auto report = [&] {
        std::string s = "\n--- output ---\n" + result.output;

        if (!result.disassembly.empty()) {
            s += "\n--- disassembly ---\n" + result.disassembly;
        }

        return s;
    };

    if (expected.error) {
        ASSERT_TRUE(result.error.has_value())
            << "expected error, got value " << (result.value ? toLiteral(*result.value) : "<none>") << report();

        const auto& actual = *result.error;
        EXPECT_EQ(toString(actual.stage), toString(expected.error->stage)) << toString(actual);
        EXPECT_EQ(actual.line.value_or(-1), expected.error->line) << toString(actual);

        if (expected.error->column) {
            EXPECT_EQ(actual.column.value_or(-1), *expected.error->column) << toString(actual);
        }

        EXPECT_NE(actual.message.find(expected.error->message), std::string::npos)
            << "message '" << actual.message << "' does not contain '" << expected.error->message << "'";
        if (!expected.error->code.empty()) {
            EXPECT_EQ(actual.code, expected.error->code) << toString(actual);
        }

        if (expected.trace) {
            EXPECT_EQ(actual.stackTrace, *expected.trace) << actual.details;
        }
    }
    else {
        ASSERT_FALSE(result.error.has_value()) << "unexpected error: " << toString(*result.error) << report();

        if (expected.value) {
            EXPECT_EQ(toLiteral(*result.value), toLiteral(*expected.value)) << report();
        }
    }

    if (expected.output) {
        EXPECT_EQ(escape(result.output), escape(*expected.output));
    }
}

class ProgramTests : public ::testing::TestWithParam<ProgramCase>
{
};

TEST_P(ProgramTests, run)
{
    const auto& path = GetParam().path;
    const auto source = readFile(path);
    const auto expected = parseExpectations(source);

    for (const auto& problem : expected.problems) {
        ADD_FAILURE() << path.generic_string() << ": " << problem;
    }

    if (!expected.problems.empty()) {
        return;
    }

    const auto result = runSource(source,
                                  RunOptions{.disassemble = true,
                                             .gcStressMode = GetParam().gcStress,
                                             .fileName = relativeName(path),
                                             .roundTrip = GetParam().roundTrip,
                                             .moduleLoader = moduleLoader(),
                                             .mainPath = path,
                                             .compilerOptions = expected.compilerOptions,
                                             .natives = nativesOf(path)});

    SCOPED_TRACE(path.generic_string());
    checkExpectations(expected, result);

    // Golden file with the rendered diagnostics.
    auto stderrPath = path;
    stderrPath.replace_extension(".stderr");

    if (blessing()) {
        if (GetParam().gcStress == Heap::Stress::Off && !GetParam().roundTrip) {
            if (result.diagnostics.empty()) {
                fs::remove(stderrPath);
            }
            else {
                writeFile(stderrPath, result.diagnostics);
            }
        }
    }
    else if (fs::exists(stderrPath)) {
        EXPECT_EQ(result.diagnostics, readFile(stderrPath))
            << "rendered diagnostics differ from " << stderrPath.filename().generic_string()
            << " (run with IKIZAMA_BLESS=1 to update it)";
    }
    else {
        EXPECT_TRUE(result.diagnostics.empty())
            << "missing " << stderrPath.filename().generic_string() << " (run with IKIZAMA_BLESS=1 to create it):\n"
            << result.diagnostics;
    }
}

std::vector<ProgramCase> programCases()
{
    std::vector<ProgramCase> cases;

    for (const auto& path : discoverPrograms()) {
        cases.push_back(ProgramCase{path, Heap::Stress::Off});
        cases.push_back(ProgramCase{path, Heap::Stress::Incremental});
        cases.push_back(ProgramCase{path, Heap::Stress::Full});
        cases.push_back(ProgramCase{path, Heap::Stress::Off, true});
    }

    return cases;
}

INSTANTIATE_TEST_SUITE_P(Programs,
                         ProgramTests,
                         ::testing::ValuesIn(programCases()),
                         [](const ::testing::TestParamInfo<ProgramCase>& info) {
                             return testName(info.param.path) +
                                    (info.param.gcStress == Heap::Stress::Incremental ? "_gcstress"
                                     : info.param.gcStress == Heap::Stress::Full      ? "_gcfull"
                                                                                      : "") +
                                    (info.param.roundTrip ? "_roundtrip" : "");
                         });

// T66: the fixes of the diagnostics of every program: each one, made alone, takes its problem away without breaking the
// syntax, and what `--fix` leaves has nothing more to fix.
class FixTests : public ::testing::TestWithParam<fs::path>
{
};

TEST_P(FixTests, everyFixSolvesItsProblem)
{
    namespace common = ::ikizama::core::common;
    namespace compiler = ::ikizama::core::compiler;
    const auto& path = GetParam();
    const auto source = readFile(path);
    const auto files = moduleLoader();
    const auto mainFile = files->identify(path);
    const auto compile = [&](const compiler::ChangedFiles& changed) {
        compiler::CompilationOptions options;
        options.compilerOptions = parseExpectations(source).compilerOptions;
        options.natives = nativesOf(path);
        const compiler::ChangedModuleLoader loader(*files, changed);
        const auto it = changed.find(mainFile);
        return compiler::compileProgram(
            relativeName(path), path, it != changed.end() ? it->second : source, loader, options);
    };
    const auto isSyntaxError = [](const compiler::Compilation& compilation) {
        return compilation.failedStage == compiler::Compilation::Stage::Scan ||
               compilation.failedStage == compiler::Compilation::Stage::Parse;
    };
    const auto original = compile({});
    std::vector<const common::SourceFile*> sources;

    for (const auto& file : original.sources) {
        sources.push_back(&file);
    }

    for (const auto& diagnostic : original.diagnostics.diagnostics()) {
        const auto same = [&diagnostic](const compiler::Compilation& compilation) {
            const auto& all = compilation.diagnostics.diagnostics();
            return std::count_if(all.begin(), all.end(), [&diagnostic](const common::Diagnostic& other) {
                return other.code == diagnostic.code && other.message == diagnostic.message;
            });
        };

        for (const auto& fix : diagnostic.fixes) {
            auto alone = diagnostic;
            alone.fixes = {fix};
            const auto applied = common::applyFixes({alone}, sources, {.unsafe = true});
            ASSERT_EQ(applied.count, 1U);
            compiler::ChangedFiles changed;
            std::string text;

            for (const auto& [file, fixed] : applied.texts) {
                text.clear();
                fixed.toUTF8String(text);
                changed[original.paths[static_cast<std::size_t>(file)]] = text;
            }

            const auto after = compile(changed);
            const auto shown = diagnostic.code + " " + diagnostic.message + "\nfix: " + fix.title + "\n" + text;
            EXPECT_LT(same(after), same(original)) << shown;
            EXPECT_TRUE(!isSyntaxError(after) || isSyntaxError(original)) << shown;
        }
    }

    for (const bool unsafe : {false, true}) {
        const auto fixed = compiler::fixProgram(compile, {unsafe, {}});
        const auto again = compiler::fixProgram(
            [&](const compiler::ChangedFiles& changed) {
                auto all = fixed.files;

                for (const auto& [file, text] : changed) {
                    all[file] = text;
                }

                return compile(all);
            },
            {unsafe, {}});
        EXPECT_EQ(again.count, 0U) << (unsafe ? "--fix-unsafe" : "--fix");
        EXPECT_TRUE(!isSyntaxError(fixed.compilation) || isSyntaxError(original))
            << (unsafe ? "--fix-unsafe" : "--fix");

        // T84: the program corrected, for the ones whose errors can all be corrected.
        const auto expected = parseExpectations(source).fixed;

        if (expected.empty() || (expected == "review") != unsafe) {
            continue;
        }

        const auto main = fixed.files.find(mainFile);
        ASSERT_NE(main, fixed.files.end());
        EXPECT_EQ(fixed.compilation.diagnostics.errorCount(), 0U) << main->second;
        auto fixedPath = path;
        fixedPath.replace_extension(".fixed");

        if (blessing()) {
            writeFile(fixedPath, main->second);
        }
        else {
            EXPECT_EQ(main->second, readFile(fixedPath)) << "(run with IKIZAMA_BLESS=1 to update it)";
        }
    }
}

INSTANTIATE_TEST_SUITE_P(Programs,
                         FixTests,
                         ::testing::ValuesIn(discoverPrograms()),
                         [](const ::testing::TestParamInfo<fs::path>& info) { return testName(info.param); });

// T18: reference .ikb files, checked in next to the programs of tests/programs/bytecode. On every platform the
// compiler must produce exactly these bytes (the format is platform-independent, D7) and the VM must run them
// with the expected results. IKIZAMA_BLESS=1 regenerates them (needed when the compiler or IKIZAMA_VERSION
// changes the output).
class ReferenceBytecodeTests : public ::testing::TestWithParam<fs::path>
{
};

TEST_P(ReferenceBytecodeTests, run)
{
    const auto& path = GetParam();
    const auto source = readFile(path);
    const auto expected = parseExpectations(source);
    ASSERT_TRUE(expected.problems.empty());

    auto ikbPath = path;
    ikbPath.replace_extension(".ikb");
    SCOPED_TRACE(ikbPath.generic_string());

    RunOptions options{.fileName = relativeName(path),
                       .moduleLoader = moduleLoader(),
                       .mainPath = path,
                       .compilerOptions = expected.compilerOptions};
    if (blessing()) {
        options.roundTrip = true;
        const auto compiled = runSource(source, options);
        ASSERT_FALSE(compiled.bytecode.empty());
        ::ikizama::core::common::writeBytecodeFile(ikbPath, compiled.bytecode);
        return;
    }

    ASSERT_TRUE(fs::exists(ikbPath)) << "missing " << ikbPath.filename().generic_string()
                                     << " (run with IKIZAMA_BLESS=1 to create it)";
    options.runBytecode = ::ikizama::core::common::readBytecodeFile(ikbPath);
    const auto result = runSource(source, options);

    EXPECT_TRUE(result.bytecode == *options.runBytecode)
        << "the compiler output differs from " << ikbPath.filename().generic_string()
        << " (run with IKIZAMA_BLESS=1 to update it after a change of the compiler)";
    checkExpectations(expected, result);
}

std::vector<fs::path> referencePrograms()
{
    std::vector<fs::path> programs;

    for (const auto& path : discoverPrograms()) {
        if (path.parent_path().filename() == "bytecode") {
            programs.push_back(path);
        }
    }

    return programs;
}

INSTANTIATE_TEST_SUITE_P(Bytecode,
                         ReferenceBytecodeTests,
                         ::testing::ValuesIn(referencePrograms()),
                         [](const ::testing::TestParamInfo<fs::path>& info) { return testName(info.param); });

// Self-tests of the harness: a bug here would make the tests above pass for the wrong reason.
TEST(RunnerTests, literalsRoundTripAndKeepTheType)
{
    for (const auto* literal : {"none", "true", "false", "42", "-7", "42.0", "4.5", "\"a\\n\\\"b\\\"\""}) {
        const auto value = parseLiteral(literal);
        ASSERT_TRUE(value.has_value()) << literal;
        EXPECT_EQ(toLiteral(*value), literal);
    }

    EXPECT_NE(toLiteral(*parseLiteral("42")), toLiteral(*parseLiteral("42.0")));
    EXPECT_FALSE(parseLiteral("42x").has_value());
    EXPECT_FALSE(parseLiteral("").has_value());
}

TEST(RunnerTests, capturesOutputValueAndErrors)
{
    const auto ok =
        runSource(std::string("import io; use io::print; use io::println; println('a'); print(1); 41 + 1;"));
    ASSERT_FALSE(ok.error.has_value()) << toString(*ok.error);
    EXPECT_EQ(ok.output, "a\n1");
    EXPECT_EQ(toLiteral(*ok.value), "42");

    const auto failed =
        runSource(std::string("import io; io::println('x');\nvar zero : int = 0;\nvar a : int = 1 / zero;"));
    ASSERT_TRUE(failed.error.has_value());
    EXPECT_EQ(failed.error->stage, Stage::Runtime);
    EXPECT_EQ(failed.error->line.value_or(-1), 3);
    EXPECT_EQ(failed.output, "x\n");
    EXPECT_FALSE(failed.value.has_value());

    const auto parse = runSource(std::string("var = 1;"));
    ASSERT_TRUE(parse.error.has_value());
    EXPECT_EQ(parse.error->stage, Stage::Parse);
}

// The discovery itself must find the programs: protects against a wrong IKIZAMA_TEST_PROGRAMS_DIR.
TEST(ProgramDiscovery, findsPrograms)
{
    EXPECT_FALSE(discoverPrograms().empty()) << "no .iki file found in " << IKIZAMA_TEST_PROGRAMS_DIR;
}
