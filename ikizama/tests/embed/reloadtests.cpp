// T53b: edit and continue from the embedding API (Vm::reload()): the functions that changed run their new code, the
// values of the program live on, the changes that they depend on are refused.

#include <ikizama/debugger.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/embed.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <functional>
#include <string>
#include <vector>

using namespace ::ikizama::embed;

namespace {

Program compiled(Vm& vm, const std::string& source)
{
    auto program = vm.compile(source, "main.iki");
    EXPECT_TRUE(program.ok()) << (program.ok() ? "" : program.error().text);
    return program.value();
}

std::int64_t callInt(Vm& vm, const std::string& name, std::vector<Value> arguments = {})
{
    auto result = vm.call(name, std::move(arguments));
    EXPECT_TRUE(result.ok()) << (result.ok() ? "" : result.error().text);
    return result.ok() ? result.value().asInt() : -1;
}

} // namespace

TEST(ReloadTests, changedFunctionsRunTheirNewCode)
{
    Vm vm;
    auto first = compiled(vm, R"(
var calls = 0;
export fun twice(x : int) : int { calls += 1; return x * 2; }
export fun count() : int { return calls; }
export const f = twice;
)");
    ASSERT_TRUE(vm.run(first).ok());
    EXPECT_EQ(callInt(vm, "twice", {Value(3)}), 6);
    // A value of the program held by the host.
    auto held = vm.get("f");
    ASSERT_TRUE(held.ok());

    auto second = compiled(vm, R"(
var calls = 0;
export fun twice(x : int) : int { calls += 10; return x * 3; }
export fun count() : int { return calls; }
export const f = twice;
)");
    auto reloaded = vm.reload(second);
    ASSERT_TRUE(reloaded.ok()) << reloaded.error().text;
    EXPECT_EQ(reloaded.value().changed, std::vector<std::string>{"twice"});
    EXPECT_EQ(reloaded.value().oldFrames, 0u);
    EXPECT_EQ(callInt(vm, "twice", {Value(3)}), 9);
    // The top-level variables keep their values; the held function runs the new code.
    EXPECT_EQ(callInt(vm, "count"), 11);
    auto result = vm.invoke(held.value(), {Value(5)});
    ASSERT_TRUE(result.ok());
    EXPECT_EQ(result.value().asInt(), 15);
    EXPECT_EQ(callInt(vm, "count"), 21);
}

namespace {

// The error of a reload that is refused: its diagnostics, "code message".
std::vector<std::string> refused(const std::string& before, const std::string& after)
{
    Vm vm;
    auto first = compiled(vm, before);
    EXPECT_TRUE(vm.run(first).ok());
    auto second = compiled(vm, after);
    auto reloaded = vm.reload(second);
    EXPECT_FALSE(reloaded.ok());
    std::vector<std::string> result;

    if (!reloaded.ok()) {
        EXPECT_EQ(reloaded.error().kind, Error::Kind::Reload);

        for (const auto& diagnostic : reloaded.error().diagnostics) {
            result.push_back(diagnostic.code + " " + diagnostic.message);
        }
    }

    return result;
}

} // namespace

TEST(ReloadTests, changesThatTheValuesDependOnAreRefused)
{
    // E0700: the signature of a function.
    EXPECT_EQ(refused("fun f(x : int) : int { return x; }\nf(1);", "fun f(x : real) : int { return 1; }\nf(1.0);"),
              (std::vector<std::string>{"E0700 the signature of `f` changed"}));
    EXPECT_EQ(refused("fun f(x : int) : int { return x; }\nf(1);", "fun f(x : int) : real { return 1.0; }\nf(1);"),
              (std::vector<std::string>{"E0700 the signature of `f` changed"}));
    // E0701: the variables that a function captures.
    EXPECT_EQ(refused("var a = 1;\nvar b = 2;\nfun f() : int { return a; }\nf();",
                      "var a = 1;\nvar b = 2;\nfun f() : int { return a + b; }\nf();"),
              (std::vector<std::string>{"E0701 `f` uses other variables of the code around it"}));
    EXPECT_EQ(refused("fun g() : () -> int {\n    var n = 1;\n    return () => n;\n}\ng();",
                      "fun g() : () -> int {\n    var n = \"one\";\n    return () => n.length();\n}\ng();"),
              (std::vector<std::string>{"E0701 the type of `n`, which `<lambda>` uses, changed"}));
    // E0702: the top level.
    EXPECT_EQ(refused("var a = 1;\na;", "var a = 1;\nvar b = 2;\na;"),
              (std::vector<std::string>{"E0702 the variable `b` is new at the top level"}));
    EXPECT_EQ(refused("var a = 1;\na;", "var a = \"one\";\na;"),
              (std::vector<std::string>{"E0702 the type of the top-level variable `a` changed (`int` to `string`)"}));
    EXPECT_EQ(
        refused("fun f() : int { return 1; }\nf();", "fun f() : int { return 1; }\nfun g() : int { return 2; }\nf();"),
        (std::vector<std::string>{"E0702 the function `g` is new at the top level"}));
    // E0703: the classes.
    EXPECT_EQ(refused("class P { var x : int; fun init() { this.x = 1; } }\nP();",
                      "class P { var x : int; var y : int; fun init() { this.x = 1; this.y = 2; } }\nP();"),
              (std::vector<std::string>{"E0703 the class `P` changed: its fields"}));
    EXPECT_EQ(refused("class P { var x : int; fun init() { this.x = 1; } }\nP();",
                      "class P { var x : int; fun init() { this.x = 1; } fun m() : int { return 1; } }\nP();"),
              (std::vector<std::string>{"E0703 the class `P` changed: its methods"}));
    // E0704: the enums.
    EXPECT_EQ(refused("enum Color { Red, Green }\nColor::Red;", "enum Color { Red, Green, Blue }\nColor::Red;"),
              (std::vector<std::string>{"E0704 the values of the enum `Color` changed"}));
    EXPECT_EQ(refused("enum Shape { Circle(real), Empty }\nShape::Empty;",
                      "enum Shape { Circle(int), Empty }\nShape::Empty;"),
              (std::vector<std::string>{"E0704 the values of the enum `Shape` changed"}));
}

TEST(ReloadTests, theImportedLibrariesCannotChange)
{
    ::ikizama::core::common::MemoryLibraryLoader libraries(&::ikizama::core::stdlib::standardLibrary());
    Vm vm(Options{.libraries = &libraries});
    auto library = vm.compileLibrary("export fun one() : int { return 1; }\nexport fun two() : int { return 2; }",
                                     "numbers",
                                     "1.0.0",
                                     "numbers.iki");
    ASSERT_TRUE(library.ok()) << library.error().text;
    libraries.add("numbers", library.value());
    auto first = compiled(vm, "import numbers;\nexport fun f() : int { return numbers::one(); }");
    ASSERT_TRUE(vm.run(first).ok());
    auto second = compiled(vm, "import numbers;\nexport fun f() : int { return numbers::one() + 10; }");
    ASSERT_TRUE(vm.reload(second).ok());
    EXPECT_EQ(callInt(vm, "f"), 11);
    auto third = compiled(vm, "import numbers;\nexport fun f() : int { return numbers::two(); }");
    const auto reloaded = vm.reload(third);
    ASSERT_FALSE(reloaded.ok());
    EXPECT_EQ(reloaded.error().code, "E0705");
    EXPECT_EQ(callInt(vm, "f"), 11);
}

TEST(ReloadTests, usage)
{
    Vm vm;
    auto first = compiled(vm, "export fun f() : int { return 1; }");
    EXPECT_EQ(vm.reload(first).error().kind, Error::Kind::Usage);
    ASSERT_TRUE(vm.run(first).ok());
    // Nothing applied when the program is refused.
    auto refusedProgram = compiled(vm, "export fun f() : real { return 2.0; }");
    EXPECT_EQ(vm.reload(refusedProgram).error().kind, Error::Kind::Reload);
    EXPECT_EQ(callInt(vm, "f"), 1);
    // A program from a .ikb file has no layout of its declarations.
    auto loaded = vm.load(compiled(vm, "export fun f() : int { return 2; }").bytecode());
    ASSERT_TRUE(loaded.ok());
    EXPECT_EQ(vm.reload(loaded.value()).error().kind, Error::Kind::Usage);
    // The same program twice.
    EXPECT_EQ(vm.reload(first).error().kind, Error::Kind::Usage);
}

TEST(ReloadTests, closuresMethodsAndNestedFunctions)
{
    for (const bool stress : {false, true}) {
        Vm vm;
        vm.machine().setGcStressMode(stress);
        auto first = compiled(vm, R"(
class Counter {
    var n : int;
    fun init() { this.n = 0; }
    fun step() : int { this.n += 1; return this.n; }
}
const counter = Counter();
fun adder(k : int) : (int) -> int {
    fun add(x : int) : int { return x + k; }
    return add;
}
const handlers = [adder(1), (x : int) => x * 2];
export fun run(x : int) : int { return handlers[0](x) + handlers[1](x) + counter.step(); }
)");
        ASSERT_TRUE(vm.run(first).ok());
        EXPECT_EQ(callInt(vm, "run", {Value(10)}), 11 + 20 + 1);
        auto second = compiled(vm, R"(
class Counter {
    var n : int;
    fun init() { this.n = 0; }
    fun step() : int { this.n += 100; return this.n; }
}
const counter = Counter();
fun adder(k : int) : (int) -> int {
    fun add(x : int) : int { return x - k; }
    return add;
}
const handlers = [adder(1), (x : int) => x * 3];
export fun run(x : int) : int { return handlers[0](x) + handlers[1](x) + counter.step(); }
)");
        auto reloaded = vm.reload(second);
        ASSERT_TRUE(reloaded.ok()) << reloaded.error().text;
        auto changed = reloaded.value().changed;
        std::sort(changed.begin(), changed.end());
        EXPECT_EQ(changed, (std::vector<std::string>{"<lambda>", "Counter::step", "add"}));
        // The closures made by the old code (the list of the top level) call the new code, with what they captured.
        EXPECT_EQ(callInt(vm, "run", {Value(10)}), 9 + 30 + 101);
        vm.collectGarbage();
        EXPECT_EQ(callInt(vm, "run", {Value(10)}), 9 + 30 + 201);
    }
}

TEST(ReloadTests, startedGeneratorsGoOnWithTheOldCode)
{
    Vm vm;
    auto first = compiled(vm, R"(
fun numbers() : generator<int> {
    yield 1;
    yield 2;
    yield 3;
}
var g = numbers();
export fun take() : int { return g.next(); }
export fun fresh() : int {
    g = numbers();
    return g.next();
}
)");
    ASSERT_TRUE(vm.run(first).ok());
    EXPECT_EQ(callInt(vm, "take"), 1);
    auto second = compiled(vm, R"(
fun numbers() : generator<int> {
    yield 10;
    yield 20;
    yield 30;
}
var g = numbers();
export fun take() : int { return g.next(); }
export fun fresh() : int {
    g = numbers();
    return g.next();
}
)");
    ASSERT_TRUE(vm.reload(second).ok());
    vm.collectGarbage();
    EXPECT_EQ(callInt(vm, "take"), 2);
    EXPECT_EQ(callInt(vm, "take"), 3);
    EXPECT_EQ(callInt(vm, "fresh"), 10);
    EXPECT_EQ(callInt(vm, "take"), 20);
}

TEST(ReloadTests, movedCodeKeepsItsFunctions)
{
    Vm vm;
    auto first = compiled(vm, "export fun f() : int { return 1; }\nexport fun g() : int { return 2; }");
    ASSERT_TRUE(vm.run(first).ok());
    // Only the lines moved: nothing changed.
    auto second = compiled(vm, "\n\nexport fun f() : int { return 1; }\nexport fun g() : int { return 2; }");
    auto reloaded = vm.reload(second);
    ASSERT_TRUE(reloaded.ok()) << reloaded.error().text;
    EXPECT_TRUE(reloaded.value().changed.empty());
    EXPECT_EQ(callInt(vm, "g"), 2);
}

namespace {

// A program run under a debugger: at each stop, "reason name:line" of the innermost frame (with `old` when it runs old
// code), and the next action from the test.
struct Debugged
{
    explicit Debugged(const std::string& source)
        : vm(Options{nullptr,
                     nullptr,
                     [this](std::string_view text) {
                         output += text;
                     }})
        , debugger(vm)
        , program(compiled(vm, source))
    {
        debugger.setProgram(program);
    }

    static const char* reasonName(Debugger::StopReason reason)
    {
        switch (reason) {
            case Debugger::StopReason::Breakpoint:
                return "breakpoint";
            case Debugger::StopReason::Restart:
                return "restart";
            case Debugger::StopReason::Error:
                return "error";
            default:
                return "step";
        }
    }

    Result<Value> run(const std::function<Debugger::Resume(const Debugger::Stop&)>& atStop)
    {
        debugger.onStop = [&, atStop](const Debugger::Stop& stop) {
            const auto frames = debugger.frames();
            std::string text = reasonName(stop.reason);

            if (!frames.empty()) {
                text += " " + frames.front().name + ":" + std::to_string(frames.front().location.line) +
                        (frames.front().oldCode ? " old" : "");
            }

            stops.push_back(text);
            return atStop(stop);
        };
        return vm.run(program);
    }

    // The program compiled again from `source` replaces the running one.
    void reload(const std::string& source)
    {
        auto changed = compiled(vm, source);
        auto reloaded = vm.reload(changed);
        ASSERT_TRUE(reloaded.ok()) << reloaded.error().text;
    }

    std::string output;
    Vm vm;
    Debugger debugger;
    Program program;
    std::vector<std::string> stops;
};

const char* const LOOP = R"(import io;
var calls = 0;
fun add(a : int, b : int) : int {
    calls += 1;
    return a + b;
}
fun twice(x : int) : int {
    return add(x, x) * 2;
}
for (var i = 1; i < 4; i += 1) {
    io::println(twice(i));
}
calls;
)";

std::string changedLoop(const std::string& body)
{
    auto source = std::string(LOOP);
    const std::string old = "return a + b;";
    source.replace(source.find(old), old.size(), body);
    return source;
}

} // namespace

TEST(ReloadTests, theStoppedFrameGoesOnWithTheOldCode)
{
    Debugged d(LOOP);
    d.debugger.setBreakpoints("main.iki", {{5}});
    const auto result = d.run([&](const Debugger::Stop&) {
        if (d.stops.size() > 1) {
            return Debugger::Resume::Continue;
        }

        d.reload(changedLoop("return (a + b) * 100;"));
        const auto frames = d.debugger.frames();
        EXPECT_TRUE(frames.at(0).oldCode);
        EXPECT_FALSE(frames.at(1).oldCode);
        EXPECT_TRUE(frames.at(0).canRestart);
        EXPECT_TRUE(frames.at(1).canRestart);
        EXPECT_FALSE(frames.back().canRestart); // the script
        // Nothing is evaluated in old code; the variables are there.
        EXPECT_FALSE(d.debugger.evaluate("a", 0).ok());
        EXPECT_TRUE(d.debugger.evaluate("x", 1).ok());
        return Debugger::Resume::Continue;
    });
    ASSERT_TRUE(result.ok());
    // The breakpoint is in the new code: the first call ends with the old code.
    EXPECT_EQ(d.stops, (std::vector<std::string>{"breakpoint add:5", "breakpoint add:5", "breakpoint add:5"}));
    EXPECT_EQ(d.output, "4\n800\n1200\n");
    EXPECT_EQ(result.value().asInt(), 3);
}

TEST(ReloadTests, restartFrame)
{
    Debugged d(LOOP);
    d.debugger.setBreakpoints("main.iki", {{5}});
    int stop = 0;
    const auto result = d.run([&](const Debugger::Stop& s) {
        ++stop;

        if (stop == 1) {
            d.reload(changedLoop("return (a + b) * 100;"));
            // The script cannot be restarted.
            EXPECT_TRUE(d.debugger.restartFrame(2).has_value());
            EXPECT_FALSE(d.debugger.restartFrame(0).has_value());
            // The frames of the restarted program.
            EXPECT_FALSE(d.debugger.frames().at(0).oldCode);
            return Debugger::Resume::StepOver;
        }

        if (stop == 2) {
            EXPECT_EQ(s.reason, Debugger::StopReason::Restart);
            // twice, from its start: add again.
            EXPECT_FALSE(d.debugger.restartFrame(1).has_value());
            return Debugger::Resume::Continue;
        }

        if (stop == 4) {
            d.debugger.setBreakpoints("main.iki", {});
        }

        return Debugger::Resume::Continue;
    });
    ASSERT_TRUE(result.ok());
    EXPECT_EQ(d.stops,
              (std::vector<std::string>{"breakpoint add:5", "restart add:4", "restart twice:8", "breakpoint add:5"}));
    EXPECT_EQ(d.output, "400\n800\n1200\n");
    // add counted its first call, then the frame of twice started again (add was stopped before counting).
    EXPECT_EQ(result.value().asInt(), 4);
}

TEST(ReloadTests, restartAfterAnError)
{
    Debugged d(R"(fun ratio(a : int, b : int) : int {
    return a / b;
}
ratio(10, 0) + ratio(9, 3);
)");
    const auto result = d.run([&](const Debugger::Stop& s) {
        if (s.reason == Debugger::StopReason::Error) {
            d.reload(R"(fun ratio(a : int, b : int) : int {
    if (b == 0) {
        return -1;
    }
    return a / b;
}
ratio(10, 0) + ratio(9, 3);
)");
            EXPECT_FALSE(d.debugger.restartFrame(0).has_value());
        }

        return Debugger::Resume::Continue;
    });
    ASSERT_TRUE(result.ok()) << result.error().text;
    EXPECT_EQ(d.stops, (std::vector<std::string>{"error ratio:2", "restart ratio:2"}));
    EXPECT_EQ(result.value().asInt(), 2);
}

TEST(ReloadTests, restartFromTheEndOfAFunctionAndInLoops)
{
    Debugged d(R"(import io;
fun sum(n : int) : int {
    var total = 0;
    for (var i = 0; i < n; i += 1) {
        total += i;
    }
    return total;
}
io::println(sum(4));
)");
    d.debugger.setBreakpoints("main.iki", {{5}});
    int stop = 0;
    const auto result = d.run([&](const Debugger::Stop&) {
        ++stop;

        if (stop == 3) {
            // In the third iteration: the loop starts again.
            d.debugger.setBreakpoints("main.iki", {{8}});
            EXPECT_FALSE(d.debugger.restartFrame(0).has_value());
        }

        if (stop == 5) {
            // At the closing brace, returning: again from the start.
            d.debugger.setBreakpoints("main.iki", {});
            EXPECT_FALSE(d.debugger.restartFrame(0).has_value());
        }

        return Debugger::Resume::Continue;
    });
    ASSERT_TRUE(result.ok());
    EXPECT_EQ(d.stops,
              (std::vector<std::string>{"breakpoint sum:5",
                                        "breakpoint sum:5",
                                        "breakpoint sum:5",
                                        "restart sum:3",
                                        "breakpoint sum:8",
                                        "restart sum:3"}));
    EXPECT_EQ(d.output, "6\n");
}

// Every program compiled again without a change: nothing to apply (the code, the constants and the positions are the
// same), and nothing refused.
TEST(ReloadTests, theSameProgramChangesNothing)
{
    namespace fs = std::filesystem;
    int checked = 0;

    for (const auto& entry : fs::recursive_directory_iterator(fs::path(IKIZAMA_PROGRAMS_DIR))) {
        if (entry.path().extension() != ".iki" ||
            entry.path().generic_string().find("/modules/") != std::string::npos) {
            continue;
        }

        std::ifstream in(entry.path(), std::ios::binary);
        const std::string source((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

        if (source.find("expect-error: compile") != std::string::npos ||
            source.find("io::readLine") != std::string::npos) {
            continue;
        }

        Vm vm(Options{nullptr, nullptr, [](std::string_view) {
                      }});
        vm.machine().setStepLimit(10'000'000);
        auto first = vm.compile(source, entry.path().filename().string());
        auto second = vm.compile(source, entry.path().filename().string());

        if (!first.ok() || !second.ok()) {
            continue;
        }

        static_cast<void>(vm.run(first.value()));
        auto reloaded = vm.reload(second.value());
        ASSERT_TRUE(reloaded.ok()) << entry.path().filename().string() << ": " << reloaded.error().text;
        EXPECT_TRUE(reloaded.value().changed.empty())
            << entry.path().filename().string() << ": " << reloaded.value().changed.front();
        ++checked;
    }

    EXPECT_GT(checked, 100);
}

// Restarted frames of a method, of a function of a module and of an anonymous function, changed meanwhile.
TEST(ReloadTests, restartMethodsModulesAndLambdas)
{
    const std::string util = R"(export fun scale(x : int) : int {
    return x * 2;
}
)";
    const std::string main = R"(import io;
import "util.iki";
class Box {
    var v : int;
    fun init(v : int) { this.v = v; }
    fun get() : int {
        return util::scale(this.v);
    }
}
const f = (b : Box) => b.get() + 1;
io::println(f(Box(5)));
)";
    ::ikizama::core::compiler::MemoryModuleLoader loader;
    loader.add("util.iki", util);
    std::string output;
    Vm vm(Options{nullptr, nullptr, [&](std::string_view text) {
                      output += text;
                  }});
    Debugger debugger(vm);
    auto program = vm.compile(main, "main.iki", "main.iki", loader);
    ASSERT_TRUE(program.ok()) << program.error().text;
    debugger.setBreakpoints("util.iki", {{2}});
    std::vector<std::string> stops;
    int stop = 0;
    debugger.onStop = [&](const Debugger::Stop&) {
        ++stop;
        std::string names;

        for (const auto& frame : debugger.frames()) {
            names += frame.name + (frame.oldCode ? "*" : "") + (frame.canRestart ? "" : "!") + " ";
        }

        stops.push_back(names);

        if (stop == 1) {
            loader.add("util.iki", "export fun scale(x : int) : int {\n    return x * 3;\n}\n");
            std::string changedMain = main;
            changedMain.replace(changedMain.find("b.get() + 1"), 11, "b.get() + 100");
            changedMain.replace(
                changedMain.find("return util::scale(this.v);"), 27, "return util::scale(this.v) * 10;");
            auto changed = vm.compile(changedMain, "main.iki", "main.iki", loader);
            EXPECT_TRUE(changed.ok());
            auto reloaded = vm.reload(changed.value());
            EXPECT_TRUE(reloaded.ok()) << reloaded.error().text;
            std::string names;

            for (const auto& frame : debugger.frames()) {
                names += frame.name + (frame.oldCode ? "*" : "") + " ";
            }

            stops.push_back(names);
            // The lambda again: Box::get and scale run their new code.
            EXPECT_FALSE(debugger.restartFrame(2).has_value());
        }

        if (stop == 3) {
            debugger.setBreakpoints("util.iki", {});
        }

        return Debugger::Resume::Continue;
    };
    const auto result = vm.run(program.value());
    ASSERT_TRUE(result.ok()) << result.error().text;
    EXPECT_EQ(stops,
              (std::vector<std::string>{"scale Box::get <lambda> <script>! ",
                                        "scale* Box::get* <lambda>* <script> ",
                                        "<lambda> <script>! ",
                                        "scale Box::get <lambda> <script>! "}));
    EXPECT_EQ(output, "250\n");
}

// A method that an instruction calls (`==` calls equals) runs in a run of its own: the frames below it cannot be
// restarted, it can.
TEST(ReloadTests, framesBelowAnInstructionCall)
{
    Debugged d(R"(#[implements(equatable)]
class Id {
    var n : int;
    fun init(n : int) { this.n = n; }
    fun equals(other : Id) : bool {
        return this.n == other.n;
    }
}
fun same(a : Id, b : Id) : bool {
    return a == b;
}
same(Id(1), Id(2));
)");
    d.debugger.setBreakpoints("main.iki", {{6}});
    int stop = 0;
    const auto result = d.run([&](const Debugger::Stop&) {
        ++stop;

        if (stop == 1) {
            const auto frames = d.debugger.frames();
            EXPECT_TRUE(frames.at(0).canRestart);
            EXPECT_FALSE(frames.at(1).canRestart);
            EXPECT_TRUE(d.debugger.restartFrame(1).has_value());
            EXPECT_FALSE(d.debugger.restartFrame(0).has_value());
        }
        else {
            d.debugger.setBreakpoints("main.iki", {});
        }

        return Debugger::Resume::Continue;
    });
    ASSERT_TRUE(result.ok()) << result.error().text;
    EXPECT_EQ(d.stops, (std::vector<std::string>{"breakpoint Id::equals:6", "restart Id::equals:6"}));
    EXPECT_FALSE(result.value().asBool());
}

// U31: the hot reload of the GUI rebuilds the application when the top-level code changed (it does not run again): the
// reload tells it; a change of the functions only does not.
TEST(ReloadTests, theChangedTopLevelIsTold)
{
    Vm vm;
    auto first = compiled(vm, "var total = 1;\nexport fun f() : int { return total; }\ntotal = 2;\n");
    ASSERT_TRUE(vm.run(first).ok());
    auto second = compiled(vm, "var total = 1;\nexport fun f() : int { return total + 1; }\ntotal = 2;\n");
    auto reloaded = vm.reload(second);
    ASSERT_TRUE(reloaded.ok()) << reloaded.error().text;
    EXPECT_FALSE(reloaded.value().topLevel);
    EXPECT_EQ(callInt(vm, "f"), 3);

    auto third = compiled(vm, "var total = 1;\nexport fun f() : int { return total + 1; }\ntotal = 5;\n");
    reloaded = vm.reload(third);
    ASSERT_TRUE(reloaded.ok()) << reloaded.error().text;
    EXPECT_TRUE(reloaded.value().topLevel);
    EXPECT_TRUE(reloaded.value().changed.empty());
    // It did not run again.
    EXPECT_EQ(callInt(vm, "f"), 3);
}

// U31: the files of a program compiled from its sources, and the VM as the context of the natives for the host.
TEST(ReloadTests, pathsAndContext)
{
    ::ikizama::core::compiler::MemoryModuleLoader loader;
    loader.add("app/util.iki", "export fun twice(x : int) : int { return x * 2; }\n");
    Vm vm;
    auto program = vm.compile("import \"util.iki\" as util;\nexport const text = \"a\";\nutil::twice(1);\n",
                              "main.iki",
                              "app/main.iki",
                              loader);
    ASSERT_TRUE(program.ok()) << program.error().text;
    ASSERT_EQ(program.value().paths().size(), 2u);
    EXPECT_EQ(program.value().paths()[0], std::filesystem::path("app/main.iki"));
    EXPECT_EQ(program.value().paths()[1], std::filesystem::path("app/util.iki"));
    ASSERT_TRUE(vm.run(program.value()).ok());
    const auto made = vm.context().makeString("made by the host");
    const auto value =
        Value::fromConstant(vm, made, ::ikizama::core::common::Type(::ikizama::core::common::VariableType::String));
    EXPECT_EQ(value.asString(), "made by the host");
}
