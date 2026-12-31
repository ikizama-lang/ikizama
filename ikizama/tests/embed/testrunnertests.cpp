// T44f: the test runner of the embedding API (Program::tests(), Vm::runTests()): the outcomes of the tests, the
// top-level code, the filter, and the snapshots kept in files of a temporary folder.

#include <ikizama/embed.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace ::ikizama::embed;

namespace fs = std::filesystem;

namespace {

std::string readFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void writeFile(const fs::path& path, const std::string& bytes)
{
    std::ofstream(path, std::ios::binary) << bytes;
}

class TestRunnerTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_root = fs::temp_directory_path() / fs::path(u8"ikizama-test-runner テスト");
        fs::remove_all(m_root);
        fs::create_directories(m_root);
        m_options.onOutput = [this](std::string_view text) {
            m_output += text;
        };
    }

    void TearDown() override
    {
        std::error_code ignored;
        fs::remove_all(m_root, ignored);
    }

    // Compiles a program from a string and runs its tests.
    TestReport run(const std::string& source, TestOptions options = {})
    {
        Vm vm(m_options);
        auto program = vm.compile(source, "tests.iki");
        EXPECT_TRUE(program.ok()) << program.error().text;

        if (!program.ok()) {
            return {};
        }

        auto report = vm.runTests(program.value(), options);
        EXPECT_TRUE(report.ok()) << report.error().text;
        return report.ok() ? report.value() : TestReport{};
    }

    // The tests of a file of the temporary folder, whose snapshots are next to it.
    TestReport runFile(const std::string& source, bool update = false)
    {
        writeFile(m_root / "math.iki", source);
        Vm vm(m_options);
        auto program = vm.compileFile(m_root / "math.iki");
        EXPECT_TRUE(program.ok()) << program.error().text;

        if (!program.ok()) {
            return {};
        }

        TestOptions options;
        options.updateSnapshots = update;
        auto report = vm.runTests(program.value(), options);
        EXPECT_TRUE(report.ok()) << report.error().text;
        return report.ok() ? report.value() : TestReport{};
    }

    // A snapshot of runFile() as the messages show it: next to the main file, named as it is.
    [[nodiscard]] std::string shown(const std::string& name) const
    {
        const auto text = (m_root / "math.snapshots" / (name + ".txt")).generic_u8string();
        return std::string(text.begin(), text.end());
    }

    fs::path m_root;
    Options m_options;
    std::string m_output;
};

constexpr const char* OUTCOMES = R"(import io;
import test;

var runs = 0;
io::println("top level");

#[test("adds the numbers")]
fun adds() {
    runs += 1;
    assert(1 + 1 == 2);
}

#[test]
fun fails() {
    runs += 1;
    assert(runs == 10, "runs");
}

#[test]
fun divides() {
    io::println(1 / (runs - runs));
}

#[test]
fun returnsError() : error? {
    return error("not ready", "NOTREADY");
}

#[test]
fun returnsNone() : error? {
    return none;
}

namespace parsing {
    #[test]
    fun empty() {
        test::fail($"after {runs} runs");
    }
}

fun notATest() {
}
)";

} // namespace

TEST_F(TestRunnerTests, listsTheTestsOfTheMainFile)
{
    Vm vm;
    ::ikizama::core::compiler::MemoryModuleLoader loader;
    loader.add("util.iki", "#[test]\nfun ofTheModule() {\n}\nexport fun two() : int {\n    return 2;\n}\n");
    auto program = vm.compile("import \"util.iki\";\n" + std::string(OUTCOMES), "main.iki", "main.iki", loader);
    ASSERT_TRUE(program.ok()) << program.error().text;
    const auto tests = program.value().tests();
    ASSERT_EQ(tests.size(), 6u);
    EXPECT_EQ(tests[0].name, "adds the numbers");
    EXPECT_EQ(tests[0].function, "adds");
    EXPECT_EQ(tests[0].file, "main.iki");
    EXPECT_EQ(tests[0].line, 9);
    EXPECT_EQ(tests[0].column, 5);
    EXPECT_EQ(tests[1].name, "fails");
    EXPECT_EQ(tests[5].name, "parsing::empty");
    EXPECT_EQ(tests[5].function, "parsing::empty");
    EXPECT_EQ(tests[5].line, 37);

    // A loaded program has no tests.
    auto loaded = vm.load(program.value().bytecode());
    ASSERT_TRUE(loaded.ok());
    EXPECT_TRUE(loaded.value().tests().empty());
    auto report = vm.runTests(loaded.value());
    ASSERT_FALSE(report.ok());
    EXPECT_EQ(report.error().kind, Error::Kind::Usage);
}

TEST_F(TestRunnerTests, outcomes)
{
    std::vector<std::string> events;
    TestOptions options;
    options.onStart = [&](const TestCase& test) {
        events.push_back("start " + test.name);
    };
    options.onResult = [&](const TestResult& result) {
        events.push_back("end " + result.test.name);
    };
    const auto report = run(OUTCOMES, options);
    ASSERT_FALSE(report.error);
    ASSERT_EQ(report.results.size(), 6u);
    EXPECT_FALSE(report.passed());
    EXPECT_EQ(report.count(TestResult::Outcome::Passed), 2u);
    EXPECT_EQ(report.count(TestResult::Outcome::Failed), 2u);
    EXPECT_EQ(report.count(TestResult::Outcome::Error), 2u);
    EXPECT_EQ(m_output, "top level\n");

    EXPECT_EQ(report.results[0].outcome, TestResult::Outcome::Passed);
    EXPECT_FALSE(report.results[0].error);

    // The tests share the variables of the program, in the order of their declarations.
    const auto& fails = report.results[1];
    EXPECT_EQ(fails.outcome, TestResult::Outcome::Failed);
    ASSERT_TRUE(fails.error);
    EXPECT_EQ(fails.error->code, "E0527");
    EXPECT_EQ(fails.error->message, "assertion `runs == 10` failed: runs\n  left: 2\n  right: 10");
    EXPECT_NE(fails.error->text.find("at fails (tests.iki:16)"), std::string::npos) << fails.error->text;

    const auto& divides = report.results[2];
    EXPECT_EQ(divides.outcome, TestResult::Outcome::Error);
    EXPECT_EQ(divides.error->code, "E0500");

    const auto& returned = report.results[3];
    EXPECT_EQ(returned.outcome, TestResult::Outcome::Error);
    EXPECT_EQ(returned.error->message, "the test returned an error: not ready");
    EXPECT_NE(returned.error->text.find("NOTREADY"), std::string::npos) << returned.error->text;

    EXPECT_EQ(report.results[4].outcome, TestResult::Outcome::Passed);

    const auto& failed = report.results[5];
    EXPECT_EQ(failed.outcome, TestResult::Outcome::Failed);
    EXPECT_EQ(failed.error->message, "after 2 runs");

    ASSERT_EQ(events.size(), 12u);
    EXPECT_EQ(events[0], "start adds the numbers");
    EXPECT_EQ(events[1], "end adds the numbers");
    EXPECT_EQ(events[11], "end parsing::empty");
}

// U14: the runtime errors that the host says are failed assertions, by their codes.
TEST_F(TestRunnerTests, failureCodesOfTheHost)
{
    const std::string source = "var zero = 0;\n#[test] fun divides() { const _ = 1 / zero; }\n";
    auto report = run(source);
    ASSERT_EQ(report.results.size(), 1u);
    EXPECT_EQ(report.results[0].outcome, TestResult::Outcome::Error);
    TestOptions options;
    options.failureCodes = {report.results[0].error->code};
    report = run(source, options);
    ASSERT_EQ(report.results.size(), 1u);
    EXPECT_EQ(report.results[0].outcome, TestResult::Outcome::Failed);
}

TEST_F(TestRunnerTests, filter)
{
    TestOptions options;
    options.filter = [](const TestCase& test) {
        return test.name.starts_with("returns");
    };
    const auto report = run(OUTCOMES, options);
    ASSERT_EQ(report.results.size(), 2u);
    EXPECT_EQ(report.skipped, 4u);
    EXPECT_EQ(report.results[0].test.name, "returnsError");
    EXPECT_EQ(report.results[1].test.name, "returnsNone");
}

TEST_F(TestRunnerTests, topLevelThatFails)
{
    const auto report =
        run("#[test]\nfun never() {\n}\nfun zero() : int {\n    return 0;\n}\nconst _x = 1 / zero();\n");
    ASSERT_TRUE(report.error);
    EXPECT_EQ(report.error->code, "E0500");
    EXPECT_TRUE(report.results.empty());
    EXPECT_FALSE(report.passed());
}

TEST_F(TestRunnerTests, noTests)
{
    const auto report = run("const _x = 1;\n");
    EXPECT_FALSE(report.error);
    EXPECT_TRUE(report.results.empty());
    EXPECT_TRUE(report.passed());
}

TEST_F(TestRunnerTests, snapshotsNeedAPlace)
{
    // Compiled from a string, without a directory.
    const auto report = run("import test;\n#[test]\nfun s() {\n    test::snapshot(\"value\", 1);\n}\n");
    ASSERT_EQ(report.results.size(), 1u);
    EXPECT_EQ(report.results[0].outcome, TestResult::Outcome::Error);
    EXPECT_EQ(report.results[0].error->code, "E0528");
}

TEST_F(TestRunnerTests, snapshotsInADirectoryGiven)
{
    TestOptions options;
    options.snapshotDirectory = m_root / "kept";
    options.updateSnapshots = true;
    const auto report = run("import test;\n#[test]\nfun s() {\n    test::snapshot(\"value\", 1.5);\n}\n", options);
    ASSERT_EQ(report.results.size(), 1u);
    EXPECT_EQ(report.results[0].outcome, TestResult::Outcome::Passed);
    EXPECT_EQ(readFile(m_root / "kept" / "value.txt"), "1.5\n");
}

constexpr const char* SNAPSHOTS = R"(import test;

#[derive(printable)]
class Point {
    var x : int;
    var y : int;
    fun init(x : int, y : int) {
        this.x = x;
        this.y = y;
    }
}

var y = 2;

#[test]
fun point() {
    test::snapshot("point", Point(1, y));
}

#[test]
fun lines() {
    test::snapshot("lines", $"first\nsecond {y}\nthird");
}
)";

TEST_F(TestRunnerTests, snapshotsNewThenWrittenThenMatched)
{
    // New: the test fails with the value, nothing is written.
    auto report = runFile(SNAPSHOTS);
    ASSERT_EQ(report.results.size(), 2u);
    EXPECT_EQ(report.results[0].outcome, TestResult::Outcome::Failed);
    EXPECT_EQ(report.results[0].error->code, "E0527");
    EXPECT_EQ(report.results[0].error->message,
              "the snapshot `point` is new (" + shown("point") +
                  "): check the value, then write it with `ikizama-dev test --bless`\n  + Point(x: 1, y: 2)");
    EXPECT_FALSE(fs::exists(m_root / "math.snapshots"));

    // Written.
    report = runFile(SNAPSHOTS, true);
    EXPECT_TRUE(report.passed());
    EXPECT_EQ(report.results[0].writtenSnapshots, std::vector<std::string>{"point"});
    EXPECT_EQ(report.results[1].writtenSnapshots, std::vector<std::string>{"lines"});
    EXPECT_EQ(readFile(m_root / "math.snapshots" / "point.txt"), "Point(x: 1, y: 2)\n");
    EXPECT_EQ(readFile(m_root / "math.snapshots" / "lines.txt"), "first\nsecond 2\nthird\n");

    // Matched, also with the line breaks of Windows.
    writeFile(m_root / "math.snapshots" / "lines.txt", "first\r\nsecond 2\r\nthird\r\n");
    report = runFile(SNAPSHOTS);
    EXPECT_TRUE(report.passed());
    EXPECT_TRUE(report.results[0].writtenSnapshots.empty());
    EXPECT_TRUE(report.unusedSnapshots.empty());
}

TEST_F(TestRunnerTests, snapshotsDifferentThenRewritten)
{
    fs::create_directories(m_root / "math.snapshots");
    writeFile(m_root / "math.snapshots" / "point.txt", "Point(x: 1, y: 2)\n");
    writeFile(m_root / "math.snapshots" / "lines.txt", "first\nsecond 1\nthird\n");
    writeFile(m_root / "math.snapshots" / "old.txt", "obsolete\n");

    auto report = runFile(SNAPSHOTS);
    ASSERT_EQ(report.results.size(), 2u);
    EXPECT_EQ(report.results[0].outcome, TestResult::Outcome::Passed);
    EXPECT_EQ(report.results[1].outcome, TestResult::Outcome::Failed);
    EXPECT_EQ(report.results[1].error->message,
              "the snapshot `lines` differs from " + shown("lines") +
                  " (- saved, + now)\n"
                  "    first\n"
                  "  - second 1\n"
                  "  + second 2\n"
                  "    third");
    EXPECT_EQ(report.unusedSnapshots, std::vector<std::string>{"old"});

    report = runFile(SNAPSHOTS, true);
    EXPECT_TRUE(report.passed());
    EXPECT_TRUE(report.results[0].writtenSnapshots.empty());
    EXPECT_EQ(report.results[1].writtenSnapshots, std::vector<std::string>{"lines"});
    EXPECT_EQ(readFile(m_root / "math.snapshots" / "lines.txt"), "first\nsecond 2\nthird\n");
    // An unused snapshot is reported, never deleted.
    EXPECT_TRUE(fs::exists(m_root / "math.snapshots" / "old.txt"));
}

TEST_F(TestRunnerTests, snapshotComparedTwice)
{
    const auto report = runFile(
        "import test;\n#[test]\nfun a() {\n    test::snapshot(\"same\", 1);\n}\n#[test]\nfun b() {\n"
        "    test::snapshot(\"same\", 1);\n}\n",
        true);
    ASSERT_EQ(report.results.size(), 2u);
    EXPECT_EQ(report.results[0].outcome, TestResult::Outcome::Passed);
    EXPECT_EQ(report.results[1].outcome, TestResult::Outcome::Error);
    EXPECT_EQ(report.results[1].error->code, "E0528");
}

TEST_F(TestRunnerTests, snapshotsIgnoreThePermissionsOfTheProgram)
{
    // No permission at all (the default): the snapshots belong to the test.
    const auto report = runFile("import test;\n#[test]\nfun a() {\n    test::snapshot(\"x\", \"text\");\n}\n", true);
    EXPECT_TRUE(report.passed());
    EXPECT_EQ(readFile(m_root / "math.snapshots" / "x.txt"), "text\n");
}

TEST_F(TestRunnerTests, aFailedAssertionCanBeCaught)
{
    const auto report = run(R"(import io;
#[test]
fun caught() {
    try {
        assert(false, "inside");
    } catch (e) {
        io::println(e.code);
    }
}
)");
    EXPECT_TRUE(report.passed());
    EXPECT_EQ(m_output, "E0527\n");
}
