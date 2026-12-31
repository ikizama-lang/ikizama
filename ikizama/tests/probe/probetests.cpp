// T86: the debugger driven by options (ikizama/probe/probe.h): the points and their conditions, the values, the calls, the
// error, the limits of what is written, the options that do not fit the program.

#include <ikizama/probe/probe.h>

#include <ikizama/core/common/json.h>

#include <gtest/gtest.h>

#include <chrono>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ::ikizama;
using probe::Options;
using probe::parseBreak;
using probe::parsePrint;

namespace {

struct Outcome
{
    // What the program printed and what was written about it, in their order.
    std::string text;
    std::vector<std::string> problems;
    std::optional<embed::Error> error;
};

Outcome run(const std::string& source, const Options& options)
{
    Outcome result;
    embed::Options vmOptions;
    vmOptions.onOutput = [&](std::string_view text) {
        result.text += text;
    };
    embed::Vm vm(vmOptions);
    const auto program = vm.compile(source, "main.iki");

    if (!program) {
        ADD_FAILURE() << program.error().text;
        return result;
    }

    probe::Probe debugger(vm, program.value(), options, [&](std::string_view text) { result.text += text; });
    result.problems = debugger.problems();

    if (!result.problems.empty()) {
        return result;
    }

    if (const auto ran = vm.run(program.value()); !ran) {
        result.error = ran.error();
    }

    debugger.finish();
    return result;
}

Options points(std::vector<probe::Point> list)
{
    Options options;
    options.points = std::move(list);
    return options;
}

Options calls(std::vector<std::string> functions = {})
{
    Options options;
    options.calls = true;
    options.functions = std::move(functions);
    return options;
}

std::vector<std::string> linesOf(const std::string& text)
{
    std::vector<std::string> lines;

    for (std::size_t start = 0; start < text.size();) {
        const auto end = text.find('\n', start);
        lines.push_back(text.substr(start, end - start));
        start = end == std::string::npos ? text.size() : end + 1;
    }

    return lines;
}

const char* const LOOP = R"(import io;
var total = 0;

for (i in range(0, 5)) {
    total += i;
    io::println($"{total}");
}
)";

const char* const CALLS = R"(class Point {
    public var x : int;
    fun init(x : int) { this.x = x; }
    fun scaled(by : int, plus : int = 1) : Point { return Point(this.x * by + plus); }
}

fun fib(n : int) : int {
    if (n < 2) {
        return n;
    }

    return fib(n - 1) + fib(n - 2);
}

fun risky(xs : list<int>, i : int) : int {
    const wanted = i * 2;
    return xs[wanted];
}

fun nothing() { }

fun gen() : generator<int> { yield fib(1); }
)";

} // namespace

TEST(ProbeTests, ThePlacesAreRead)
{
    auto point = parseBreak("12");
    EXPECT_EQ(point.file, "");
    EXPECT_EQ(point.line, 12);
    EXPECT_EQ(point.expression, "");

    point = parseBreak("src/a.iki:12:x == 1 || s == \"a:3\"");
    EXPECT_EQ(point.file, "src/a.iki");
    EXPECT_EQ(point.line, 12);
    EXPECT_EQ(point.expression, "x == 1 || s == \"a:3\"");

    // The drive of a path of Windows; a condition without a file.
    point = parseBreak("C:\\src\\a.iki:7");
    EXPECT_EQ(point.file, "C:\\src\\a.iki");
    EXPECT_EQ(point.line, 7);
    point = parseBreak("7:n > 3");
    EXPECT_EQ(point.file, "");
    EXPECT_EQ(point.line, 7);
    EXPECT_EQ(point.expression, "n > 3");

    point = parsePrint("a.iki:3=x == 2");
    EXPECT_EQ(point.kind, probe::Point::Kind::Print);
    EXPECT_EQ(point.file, "a.iki");
    EXPECT_EQ(point.line, 3);
    EXPECT_EQ(point.expression, "x == 2");

    for (const auto* text : {"", "a.iki", "a.iki:", "0", "a.iki:0", "12:", "12: ", "-3", "12x", "99999999999"}) {
        EXPECT_THROW(std::ignore = parseBreak(text), std::invalid_argument) << text;
    }

    for (const auto* text : {"", "3", "3=", "3= ", "a.iki:3", "x=3", "0=x"}) {
        EXPECT_THROW(std::ignore = parsePrint(text), std::invalid_argument) << text;
    }
}

TEST(ProbeTests, BreakpointInALoopWithACondition)
{
    EXPECT_EQ(run(LOOP, points({parseBreak("5:i % 2 == 1")})).text,
              "0\n"
              "[break] main.iki:5 (hit 1): total += i;\n"
              "  total: int = 0\n"
              "  i: int = 1\n"
              "  at main.iki:5:5 in <script>\n"
              "1\n3\n"
              "[break] main.iki:5 (hit 2): total += i;\n"
              "  total: int = 3\n"
              "  i: int = 3\n"
              "  at main.iki:5:5 in <script>\n"
              "6\n10\n");
}

TEST(ProbeTests, ValuesAreWrittenAndTheProgramGoesOn)
{
    EXPECT_EQ(run(LOOP, points({parsePrint("main.iki:6=total * 10")})).text,
              "[print] main.iki:6: total * 10 = 0\n0\n"
              "[print] main.iki:6: total * 10 = 10\n1\n"
              "[print] main.iki:6: total * 10 = 30\n3\n"
              "[print] main.iki:6: total * 10 = 60\n6\n"
              "[print] main.iki:6: total * 10 = 100\n10\n");

    // An expression that fails does not stop the program.
    const auto failing = run(LOOP, points({parsePrint("5=10 / i")}));
    EXPECT_FALSE(failing.error);
    EXPECT_NE(failing.text.find("[print] main.iki:5: 10 / i failed: integer division by 0\n0\n"), std::string::npos)
        << failing.text;
    EXPECT_NE(failing.text.find("[print] main.iki:5: 10 / i = 10\n1\n"), std::string::npos) << failing.text;
}

TEST(ProbeTests, APointIsWrittenAFewTimes)
{
    auto options = points({parsePrint("5=i"), parseBreak("5:i > 10")});
    options.limit = 2;
    EXPECT_EQ(run(LOOP, options).text,
              "[print] main.iki:5: i = 0\n0\n"
              "[print] main.iki:5: i = 1\n1\n3\n6\n10\n"
              "[print] main.iki:5 was reached 5 times: only the first 2 are written (--debug-limit)\n"
              "[break] main.iki:5 was never reached with `i > 10`\n");
}

TEST(ProbeTests, AConditionIsCompiledOnce)
{
    // Compiled again at each of the 20000 hits, it took minutes.
    const auto start = std::chrono::steady_clock::now();
    const auto result =
        run("var n = 0;\n\nwhile (n < 20000) {\n    n += 1;\n}\n", points({parseBreak("4:n == 19999")}));
    EXPECT_NE(result.text.find("(hit 1)"), std::string::npos) << result.text;
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(30));
}

TEST(ProbeTests, TheCallsWithTheirArgumentsAndValues)
{
    EXPECT_EQ(run(std::string(CALLS) + "fib(3);\n", calls({"fib"})).text,
              "[call] fib(n: 3) from main.iki:23:1\n"
              "[call]   fib(n: 2) from main.iki:12:12\n"
              "[call]     fib(n: 1) from main.iki:12:12\n"
              "[return]     fib = 1\n"
              "[call]     fib(n: 0) from main.iki:12:25\n"
              "[return]     fib = 0\n"
              "[return]   fib = 1\n"
              "[call]   fib(n: 1) from main.iki:12:25\n"
              "[return]   fib = 1\n"
              "[return] fib = 2\n");

    // The methods, with the default values and without the method that computes them; a function without a value.
    EXPECT_EQ(run(std::string(CALLS) + "Point(3).scaled(2);\nnothing();\n", calls()).text,
              "[call] Point::init(x: 3) from main.iki:23:1\n"
              "[return] Point::init\n"
              "[call] Point::scaled(this: Point {x: 3}, by: 2, plus: 1) from main.iki:23:1\n"
              "[call]   Point::init(x: 7) from main.iki:4:59\n"
              "[return]   Point::init\n"
              "[return] Point::scaled = Point {x: 7}\n"
              "[call] nothing() from main.iki:24:1\n"
              "[return] nothing\n");
}

TEST(ProbeTests, TheDepthAndTheNumberOfTheCalls)
{
    auto options = calls({"fib"});
    options.callDepth = 2;
    EXPECT_EQ(run(std::string(CALLS) + "fib(3);\n", options).text,
              "[call] fib(n: 3) from main.iki:23:1\n"
              "[call]   fib(n: 2) from main.iki:12:12\n"
              "[return]   fib = 1\n"
              "[call]   fib(n: 1) from main.iki:12:25\n"
              "[return]   fib = 1\n"
              "[return] fib = 2\n"
              "[call] 2 calls inside more than 2 others not written (--trace-depth)\n");

    options = calls({"fib"});
    options.limit = 1;
    EXPECT_EQ(run(std::string(CALLS) + "fib(3);\n", options).text,
              "[call] fib(n: 3) from main.iki:23:1\n"
              "[return] fib = 2\n"
              "[call] fib was called 5 times: at most the first 1 are written (--debug-limit)\n");

    EXPECT_EQ(run(CALLS, calls()).text, "[call] no call\n");
}

TEST(ProbeTests, ACallEndedByAnError)
{
    // Caught, also with nothing in the catch; the calls after it have the right depth.
    EXPECT_EQ(run(std::string(CALLS) + "try { risky([1], 1); } catch (_e) { }\nfib(1);\n", calls()).text,
              "[call] risky(xs: [1], i: 1) from main.iki:23:7\n"
              "[return] risky ended by an error\n"
              "[call] fib(n: 1) from main.iki:24:1\n"
              "[return] fib = 1\n");

    // The functions called by a generator, but not the generator.
    EXPECT_EQ(run(std::string(CALLS) + "for (v in gen()) { nothing(); }\n", calls()).text,
              "[call] fib(n: 1) from main.iki:22:36\n"
              "[return] fib = 1\n"
              "[call] nothing() from main.iki:23:20\n"
              "[return] nothing\n");
}

TEST(ProbeTests, TheVariablesAtTheError)
{
    Options options;
    options.errors = true;
    const auto program = std::string(CALLS) + "const data = [1, 2];\nrisky(data, 4);\n";
    const auto result = run(program, options);
    EXPECT_EQ(result.text,
              "[error] E0509: index 8 out of range for a list of length 2\n"
              "  at main.iki:17:12 in risky\n"
              "    xs: list<int> = [1, 2]\n"
              "    i: int = 4\n"
              "    wanted: int = 8\n"
              "  at main.iki:24:1 in <script>\n"
              "    data: list<int> = [1, 2]\n");
    ASSERT_TRUE(result.error);
    EXPECT_EQ(result.error->code, "E0509");

    // Not one that the program handles.
    EXPECT_EQ(run(std::string(CALLS) + "try { risky([1], 1); } catch (_e) { }\n", options).text, "");
}

TEST(ProbeTests, ADeepStackIsCut)
{
    const auto text =
        run("fun deep(n : int) : int {\n    if (n == 0) {\n        return 0;\n    }\n\n    return deep(n - 1);\n}\n\n"
            "deep(50);\n",
            points({parseBreak("3")}))
            .text;
    EXPECT_NE(text.find("  ... 42 more frames\n  at main.iki:6:12 in deep\n  at main.iki:9:1 in <script>\n"),
              std::string::npos)
        << text;
    EXPECT_EQ(linesOf(text).size(), 1u + 1u + 8u + 1u + 2u) << text;
}

TEST(ProbeTests, TheEventsAsJson)
{
    auto options = points({parseBreak("16"), parsePrint("17=wanted + 1")});
    options.json = true;
    options.calls = true;
    options.functions = {"risky"};
    options.errors = true;
    const auto lines = linesOf(run(std::string(CALLS) + "risky([1], 2);\n", options).text);
    std::vector<std::string> events;

    for (const auto& line : lines) {
        const auto value = core::common::json::parse(line);
        events.push_back(value["event"].asString());
    }

    EXPECT_EQ(events, (std::vector<std::string>{"call", "break", "print", "error", "end"}));
    ASSERT_EQ(lines.size(), 5u);
    EXPECT_EQ(
        lines[1],
        R"({"event":"break","point":"main.iki:16","hit":1,"variables":[{"name":"xs","type":"list<int>","value":"[1]"},)"
        R"({"name":"i","type":"int","value":"2"}],"trace":[{"function":"risky","file":"main.iki","range":)"
        R"({"start":{"line":15,"character":4},"end":{"line":15,"character":25}}},{"function":"<script>",)"
        R"("file":"main.iki","range":{"start":{"line":22,"character":0},"end":{"line":22,"character":13}}}]})");
    EXPECT_EQ(
        lines[2],
        R"({"event":"print","point":"main.iki:17","hit":1,"file":"main.iki","range":{"start":{"line":16,)"
        R"("character":4},"end":{"line":16,"character":22}},"expression":"wanted + 1","type":"int","value":"5"})");
    EXPECT_EQ(lines[4],
              R"({"event":"end","points":[{"point":"main.iki:16","hits":1,"written":1},)"
              R"({"point":"main.iki:17","hits":1,"written":1}],"functions":[{"function":"risky","calls":1}]})");
}

TEST(ProbeTests, WhatDoesNotFitTheProgramIsSaidBeforeRunningIt)
{
    const auto problems = [](const Options& options) {
        const auto result = run(LOOP, options);
        EXPECT_EQ(result.text, "");
        return result.problems;
    };
    using Problems = std::vector<std::string>;

    EXPECT_EQ(problems(points({parseBreak("3")})),
              Problems{"main.iki:3: no statement starts at this line; the next one is at line 4"});
    EXPECT_EQ(problems(points({parseBreak("90")})), Problems{"main.iki:90: no code at this line or after it"});
    EXPECT_EQ(problems(points({parseBreak("other.iki:5")})),
              Problems{"`other.iki` is not a file of the program: `main.iki`"});
    EXPECT_EQ(problems(points({parseBreak("5:totl > 1")})),
              Problems{"main.iki:5: the condition `totl > 1`: undefined variable `totl`"});
    EXPECT_EQ(problems(points({parseBreak("5:total")})),
              Problems{"main.iki:5: the condition `total`: a condition is a `bool`, not `int`"});
    EXPECT_EQ(problems(points({parsePrint("5=total +")})).size(), 1u);
    // Every problem at once.
    EXPECT_EQ(problems(points({parseBreak("90"), parsePrint("5=x")})).size(), 2u);

    const auto functions = run(CALLS, calls({"fibb", "Point::scaled", "gen"})).problems;
    EXPECT_EQ(functions,
              (Problems{"no function `fibb` in the program: did you mean `fib`?",
                        "no function `gen` in the program whose calls are traced (not the generators)"}));
}
