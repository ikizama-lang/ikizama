// T53: the debugger of the embedding API (ikizama/debugger.h): breakpoints (conditions, hit counts, logpoints), steps,
// pause, frames, scopes and variables, the evaluation in a frame, the errors.

#include <ikizama/debugger.h>

#include <gtest/gtest.h>

#include <functional>
#include <sstream>
#include <string>
#include <vector>

using namespace ::ikizama::embed;

namespace {

// A program run under a debugger whose onStop calls a function of the test, and the output of the program.
struct Session
{
    explicit Session(const std::string& source, const std::string& name = "main.iki")
        : vm(Options{nullptr,
                     nullptr,
                     [this](std::string_view text) {
                         output += text;
                     }})
        , debugger(vm)
    {
        auto compiled = vm.compile(source, name);
        EXPECT_TRUE(compiled.ok()) << (compiled.ok() ? "" : compiled.error().text);

        if (compiled.ok()) {
            program = compiled.value();
            debugger.setProgram(*program);
        }

        debugger.onLog = [this](std::string_view message) {
            logs += message;
        };
    }

    // Runs the program; at each stop, the description of the innermost frame ("name:line") and the next action.
    Result<Value> run(const std::function<Debugger::Resume(const Debugger::Stop&)>& atStop)
    {
        debugger.onStop = [&, atStop](const Debugger::Stop& stop) {
            const auto frames = debugger.frames();
            EXPECT_FALSE(frames.empty());
            stops.push_back(frames.empty() ? "?"
                                           : frames.front().name + ":" + std::to_string(frames.front().location.line));
            return atStop(stop);
        };
        return vm.run(*program);
    }

    // The variables of a scope of a frame, "name=value".
    std::vector<std::string> variablesOf(int frame, const std::string& scope)
    {
        std::vector<std::string> result;

        for (const auto& s : debugger.scopes(frame)) {
            if (s.name == scope) {
                for (const auto& variable : debugger.variables(s.reference)) {
                    result.push_back(variable.name + "=" + variable.value);
                }
            }
        }

        return result;
    }

    std::string output;
    std::string logs;
    Vm vm;
    Debugger debugger;
    std::optional<Program> program;
    std::vector<std::string> stops;
};

const char* const PROGRAM = R"(import io;
var total = 0;
fun add(a : int, b : int) : int {
    const c = a + b;
    total += c;
    return c;
}
fun twice(x : int) : int {
    const once = add(x, x);
    return once * 2;
}
for (var i = 0; i < 3; i += 1) {
    io::println(twice(i));
}
total;
)";

} // namespace

TEST(DebuggerTests, breakpointsAndContinue)
{
    Session session(PROGRAM);
    const auto set = session.debugger.setBreakpoints("main.iki", {{4}, {1}, {100}});
    ASSERT_EQ(set.size(), 3u);
    EXPECT_TRUE(set[0].verified);
    EXPECT_EQ(set[0].line, 4);
    // Moved to the first line with a statement.
    EXPECT_TRUE(set[1].verified);
    EXPECT_EQ(set[1].line, 2);
    EXPECT_FALSE(set[2].verified);
    std::vector<int> hit;
    const auto result = session.run([&](const Debugger::Stop& stop) {
        EXPECT_EQ(stop.reason, Debugger::StopReason::Breakpoint);
        hit.insert(hit.end(), stop.breakpoints.begin(), stop.breakpoints.end());
        return Debugger::Resume::Continue;
    });
    ASSERT_TRUE(result.ok());
    EXPECT_EQ(result.value().asInt(), 6);
    EXPECT_EQ(session.stops, (std::vector<std::string>{"<script>:2", "add:4", "add:4", "add:4"}));
    EXPECT_EQ(hit, (std::vector<int>{set[1].id, set[0].id, set[0].id, set[0].id}));
    EXPECT_EQ(session.output, "0\n4\n8\n");
}

TEST(DebuggerTests, stepsInOverAndOut)
{
    Session session(PROGRAM);
    const auto set = session.debugger.setBreakpoints("main.iki", {{13}});
    ASSERT_TRUE(set[0].verified);
    std::vector<Debugger::Resume> actions{Debugger::Resume::StepIn,   // into twice
                                          Debugger::Resume::StepIn,   // into add
                                          Debugger::Resume::StepOver, // add:5
                                          Debugger::Resume::StepOut,  // back in twice
                                          Debugger::Resume::StepOver, // the end of twice
                                          Debugger::Resume::StepOver, // to the loop
                                          Debugger::Resume::Continue};
    std::size_t next = 0;
    std::ignore = session.run([&](const Debugger::Stop&) {
        if (next < actions.size()) {
            return actions[next++];
        }

        return Debugger::Resume::Continue;
    });
    ASSERT_GE(session.stops.size(), 7u);
    EXPECT_EQ(
        std::vector<std::string>(session.stops.begin(), session.stops.begin() + 7),
        (std::vector<std::string>{"<script>:13", "twice:9", "add:4", "add:5", "twice:10", "twice:11", "<script>:13"}));
}

namespace {

const char* const RETURNS = R"(fun add(a : int, b : int) : int {
    const c = a + b;
    return c * 10;
}
fun log(x : int) {
    const y = x;
}
const inc = (x : int) => x + 1;
const r = add(1, 2) + inc(add(3, 4));
log(r);
r;
)";

} // namespace

TEST(DebuggerTests, returnValues)
{
    Session session(RETURNS);
    ASSERT_TRUE(session.debugger.setBreakpoints("main.iki", {{3}})[0].verified);
    std::vector<std::string> values;
    std::vector<std::string> locals;
    Debugger::Location end;
    std::string refused;
    std::size_t stops = 0;
    const auto result = session.run([&](const Debugger::Stop& stop) {
        ++stops;

        if (stop.returnValue) {
            values.push_back(session.stops.back() + " " + stop.returnValue->value + " : " + stop.returnValue->type);

            if (values.size() == 1) {
                end = session.debugger.frames().front().location;
                locals = session.variablesOf(0, "Locals");
                const auto scopes = session.debugger.scopes(0);
                refused = session.debugger.setVariable(scopes.front().reference, "(return value)", "1").error().message;
                // The frame still has its variables.
                EXPECT_EQ(session.debugger.evaluate("c + 1").value().value, "4");
            }
        }

        // Over to the end of add and on; at the end of the second add into the lambda, over to its end and out of it.
        return stops == 4 ? Debugger::Resume::StepIn : Debugger::Resume::StepOver;
    });
    ASSERT_TRUE(result.ok());
    EXPECT_EQ(result.value().asInt(), 101);
    EXPECT_EQ(session.stops,
              (std::vector<std::string>{
                  "add:3", "add:4", "add:3", "add:4", "<lambda>:8", "<lambda>:8", "<script>:10", "<script>:11"}));
    // Not at the end of log, which returns nothing.
    EXPECT_EQ(values, (std::vector<std::string>{"add:4 30 : int", "add:4 70 : int", "<lambda>:8 71 : int"}));
    EXPECT_EQ(locals, (std::vector<std::string>{"(return value)=30", "a=1", "b=2", "c=3"}));
    EXPECT_EQ(end.line, 4);
    EXPECT_EQ(end.column, 1);
    EXPECT_EQ(end.endColumn, 2);
    EXPECT_EQ(refused, "the return value cannot be changed");
}

TEST(DebuggerTests, stepOverFromTheEndOfAFunction)
{
    // From the end of a function the steps go on in the caller: over the other calls of its statement.
    for (const auto resume : {Debugger::Resume::StepOver, Debugger::Resume::StepOut}) {
        Session session(RETURNS);
        std::vector<Debugger::SourceBreakpoint> breakpoints(1);
        breakpoints[0].line = 3;
        breakpoints[0].condition = "a == 1";
        ASSERT_TRUE(session.debugger.setBreakpoints("main.iki", breakpoints)[0].verified);
        ASSERT_TRUE(
            session
                .run([&](const Debugger::Stop& stop) { return stop.returnValue ? resume : Debugger::Resume::StepOver; })
                .ok());
        EXPECT_EQ(session.stops, (std::vector<std::string>{"add:3", "add:4", "<script>:10", "<script>:11"}));
    }
}

TEST(DebuggerTests, framesScopesAndVariables)
{
    Session session(PROGRAM);
    std::ignore = session.debugger.setBreakpoints("main.iki", {{6}});
    bool checked = false;
    std::ignore = session.run([&](const Debugger::Stop&) {
        if (checked) {
            return Debugger::Resume::Continue;
        }

        checked = true;
        const auto frames = session.debugger.frames();
        EXPECT_EQ(frames.size(), 3u);
        EXPECT_EQ(frames[0].name, "add");
        EXPECT_EQ(frames[0].location.file, "main.iki");
        EXPECT_EQ(frames[0].location.line, 6);
        EXPECT_EQ(frames[0].location.column, 5);
        EXPECT_EQ(frames[1].name, "twice");
        EXPECT_EQ(frames[1].location.line, 9);
        EXPECT_EQ(frames[2].name, "<script>");
        EXPECT_EQ(frames[2].location.line, 13);
        EXPECT_EQ(session.variablesOf(0, "Locals"), (std::vector<std::string>{"a=0", "b=0", "c=0"}));
        EXPECT_EQ(session.variablesOf(0, "Captured"), (std::vector<std::string>{"total=0"}));
        EXPECT_EQ(session.variablesOf(1, "Locals"), (std::vector<std::string>{"x=0"}));
        // The functions declared are not variables.
        EXPECT_EQ(session.variablesOf(2, "Globals"), (std::vector<std::string>{"total=0", "i=0"}));
        return Debugger::Resume::Continue;
    });
    EXPECT_TRUE(checked);
}

TEST(DebuggerTests, structuredValues)
{
    Session session(R"(import io;
class Point {
    public var x : int;
    public var y : int;
    fun init(x : int, y : int) { this.x = x; this.y = y; }
}
const p = Point(1, 2);
const xs = [10, 20];
const m = {"a": 1};
const t = (1, "two");
io::println(p.x + xs[0] + m["a"] + t.0);
)");
    std::ignore = session.debugger.setBreakpoints("main.iki", {{11}});
    bool checked = false;
    std::ignore = session.run([&](const Debugger::Stop&) {
        checked = true;

        for (const auto& scope : session.debugger.scopes(0)) {
            for (const auto& variable : session.debugger.variables(scope.reference)) {
                std::vector<std::string> children;

                for (const auto& child : session.debugger.variables(variable.reference)) {
                    children.push_back(child.name + "=" + child.value);
                }

                if (variable.name == "p") {
                    EXPECT_EQ(variable.type, "Point");
                    EXPECT_EQ(children, (std::vector<std::string>{"x=1", "y=2"}));
                }

                if (variable.name == "xs") {
                    EXPECT_EQ(variable.type, "list<int>");
                    EXPECT_EQ(variable.count, 2);
                    EXPECT_EQ(children, (std::vector<std::string>{"[0]=10", "[1]=20"}));
                }

                if (variable.name == "m") {
                    EXPECT_EQ(children, (std::vector<std::string>{"[\"a\"]=1"}));
                }

                if (variable.name == "t") {
                    EXPECT_EQ(children, (std::vector<std::string>{"0=1", "1=\"two\""}));
                }
            }
        }

        return Debugger::Resume::Continue;
    });
    EXPECT_TRUE(checked);
}

TEST(DebuggerTests, evaluation)
{
    Session session(PROGRAM);
    std::ignore = session.debugger.setBreakpoints("main.iki", {{6}});
    std::vector<std::string> results;
    bool done = false;
    std::ignore = session.run([&](const Debugger::Stop&) {
        if (done) {
            return Debugger::Resume::Continue;
        }

        done = true;
        const auto evaluate = [&](const std::string& expression, int frame) {
            const auto result = session.debugger.evaluate(expression, frame);
            results.push_back(result.ok() ? result.value().value + " : " + result.value().type
                                          : "error " + result.error().code + " " + result.error().message);
        };
        evaluate("a + b + c", 0);
        evaluate("total", 0);
        // A function of the program (it runs: total grows by 10).
        evaluate("twice(5)", 0);
        evaluate("$\"{c} and {total}\"", 0);
        // In the frames below.
        evaluate("x * 100", 1);
        evaluate("i", 2);
        // An assignment changes the variable.
        evaluate("total = 100", 0);
        evaluate("total", 0);
        // Errors: a name not visible here, a runtime error, a constant.
        evaluate("i", 0);
        evaluate("1 / (a - a)", 0);
        evaluate("c = 1", 0);
        return Debugger::Resume::Continue;
    });
    ASSERT_EQ(results.size(), 11u);
    EXPECT_EQ(results[0], "0 : int");
    EXPECT_EQ(results[1], "0 : int");
    EXPECT_EQ(results[2], "20 : int");
    EXPECT_EQ(results[3], "\"0 and 10\" : string");
    EXPECT_EQ(results[4], "0 : int");
    EXPECT_EQ(results[5], "0 : int");
    EXPECT_EQ(results[6], "100 : int");
    EXPECT_EQ(results[7], "100 : int");
    EXPECT_TRUE(results[8].starts_with("error E0200")) << results[8];
    EXPECT_TRUE(results[9].starts_with("error E0500")) << results[9];
    EXPECT_TRUE(results[10].starts_with("error E0206")) << results[10];
    EXPECT_EQ(session.output, "0\n4\n8\n");
}

TEST(DebuggerTests, evaluationResult)
{
    Session session(PROGRAM);
    std::ignore = session.debugger.setBreakpoints("main.iki", {{6}});
    bool done = false;
    const auto result = session.run([&](const Debugger::Stop&) {
        if (!done) {
            done = true;
            std::ignore = session.debugger.evaluate("total = 100", 0);
        }

        return Debugger::Resume::Continue;
    });
    ASSERT_TRUE(result.ok());
    EXPECT_EQ(result.value().asInt(), 106);
}

TEST(DebuggerTests, conditionsHitCountsAndLogpoints)
{
    Session session(PROGRAM);
    Debugger::SourceBreakpoint conditional{4};
    conditional.condition = "a == 2";
    Debugger::SourceBreakpoint counted{9};
    counted.hitCondition = "2";
    Debugger::SourceBreakpoint logpoint{10};
    logpoint.logMessage = "once is {once}";
    const auto set = session.debugger.setBreakpoints("main.iki", {conditional, counted, logpoint});
    ASSERT_EQ(set.size(), 3u);
    std::ignore = session.run([&](const Debugger::Stop&) { return Debugger::Resume::Continue; });
    EXPECT_EQ(session.stops, (std::vector<std::string>{"twice:9", "add:4"}));
    EXPECT_EQ(session.logs, "once is 0\nonce is 2\nonce is 4\n");
}

TEST(DebuggerTests, pauseErrorsAndEntry)
{
    Session session(R"(fun divide(a : int, b : int) : int {
    return a / b;
}
try {
    divide(1, 0);
} catch (_e) {
}
divide(2, 0);
)");
    // Entry: paused before the run.
    session.debugger.pause();
    std::vector<std::string> reasons;
    const auto result = session.run([&](const Debugger::Stop& stop) {
        switch (stop.reason) {
            case Debugger::StopReason::Entry:
                reasons.push_back("entry");
                break;
            case Debugger::StopReason::Error:
                reasons.push_back(std::string(stop.caught ? "caught " : "uncaught ") + stop.error->code);
                // The frames are still there.
                EXPECT_EQ(session.debugger.frames().front().name, "divide");
                EXPECT_EQ(session.variablesOf(0, "Locals"), (std::vector<std::string>{"a=2", "b=0"}));
                break;
            default:
                reasons.push_back("other");
        }

        return Debugger::Resume::Continue;
    });
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(reasons, (std::vector<std::string>{"entry", "uncaught E0500"}));

    // All the errors.
    Session all(R"(fun f(z : int) : int { return 1 / z; }
try { f(0); } catch (_e) { }
)");
    all.debugger.setErrorFilter(Debugger::ErrorFilter::All);
    std::vector<bool> caught;
    std::ignore = all.run([&](const Debugger::Stop& stop) {
        caught.push_back(stop.caught);
        return Debugger::Resume::Continue;
    });
    EXPECT_EQ(caught, (std::vector<bool>{true}));
}

TEST(DebuggerTests, modules)
{
    // Breakpoints in a module, its frames named by its file.
    Vm vm;
    Debugger debugger(vm);
    ::ikizama::core::compiler::MemoryModuleLoader loader;
    loader.add("lib/geo.iki", "export fun area(w : int) : int {\n    const a = w * w;\n    return a;\n}\n");
    auto compiled = vm.compile("import \"lib/geo.iki\" as geo;\ngeo::area(3);\n", "main.iki", "main.iki", loader);
    ASSERT_TRUE(compiled.ok()) << compiled.error().text;
    debugger.setProgram(compiled.value());
    const auto set = debugger.setBreakpoints("lib/geo.iki", {{3}});
    ASSERT_TRUE(set[0].verified) << set[0].message;
    std::vector<std::string> seen;
    debugger.onStop = [&](const Debugger::Stop&) {
        const auto frames = debugger.frames();
        seen.push_back(frames[0].name + "@" + frames[0].location.file + ":" + std::to_string(frames[0].location.line));
        const auto value = debugger.evaluate("a + w", 0);
        seen.push_back(value.ok() ? value.value().value : value.error().message);
        return Debugger::Resume::Continue;
    };
    ASSERT_TRUE(vm.run(compiled.value()).ok());
    EXPECT_EQ(seen, (std::vector<std::string>{"area@lib/geo.iki:3", "12"}));
}

TEST(DebuggerTests, noReturnValueOfAnInitializer)
{
    Session session(R"(class Box {
    public var v : int = 0;
    fun init(v : int) {
        this.v = v;
    }
}
const b = Box(3);
b.v;
)");
    ASSERT_TRUE(session.debugger.setBreakpoints("main.iki", {{4}})[0].verified);
    bool returned = false;
    ASSERT_TRUE(session
                    .run([&](const Debugger::Stop& stop) {
                        returned = returned || stop.returnValue.has_value();
                        return Debugger::Resume::StepOver;
                    })
                    .ok());
    EXPECT_FALSE(returned);
    EXPECT_EQ(session.stops, (std::vector<std::string>{"Box::init:4", "<script>:8"}));
}

TEST(DebuggerTests, breakpointsAtTheEndOfAFunction)
{
    // At the closing brace of a function: it stops when the function returns (with the value, when it has one); a
    // line after the last function of the file has no code.
    Session session(RETURNS);
    const auto set = session.debugger.setBreakpoints("main.iki", {{4}, {7}, {12}});
    ASSERT_EQ(set.size(), 3u);
    EXPECT_TRUE(set[0].verified);
    EXPECT_EQ(set[0].line, 4);
    EXPECT_TRUE(set[1].verified);
    EXPECT_EQ(set[1].line, 7);
    EXPECT_FALSE(set[2].verified);
    std::vector<std::string> values;
    std::vector<std::string> locals;
    ASSERT_TRUE(session
                    .run([&](const Debugger::Stop& stop) {
                        EXPECT_EQ(stop.reason, Debugger::StopReason::Breakpoint);
                        values.push_back(stop.returnValue ? stop.returnValue->value : "-");
                        locals.push_back(std::to_string(session.variablesOf(0, "Locals").size()));
                        return Debugger::Resume::Continue;
                    })
                    .ok());
    EXPECT_EQ(session.stops, (std::vector<std::string>{"add:4", "add:4", "log:7"}));
    EXPECT_EQ(values, (std::vector<std::string>{"30", "70", "-"}));
    // add: the value, a, b, c; log: x, y.
    EXPECT_EQ(locals, (std::vector<std::string>{"4", "4", "2"}));
}

TEST(DebuggerTests, expressionsAreCheckedWithoutRunningThem)
{
    // T86.
    Session session(PROGRAM);
    const auto breakpoints = session.debugger.setBreakpoints("main.iki", {{4}, {9}});
    ASSERT_EQ(breakpoints.size(), 2u);
    EXPECT_FALSE(session.debugger.checkExpression(breakpoints[0].id, "a + b"));
    EXPECT_FALSE(session.debugger.checkExpression(breakpoints[0].id, "a > b", true));
    // A condition that is not one, a name of another function, no breakpoint.
    EXPECT_TRUE(session.debugger.checkExpression(breakpoints[0].id, "a + b", true));
    EXPECT_TRUE(session.debugger.checkExpression(breakpoints[0].id, "x"));
    EXPECT_FALSE(session.debugger.checkExpression(breakpoints[1].id, "x"));
    EXPECT_TRUE(session.debugger.checkExpression(-1, "1"));
    EXPECT_EQ(session.output, "");

    EXPECT_TRUE(session.debugger.hasFile("main.iki"));
    EXPECT_FALSE(session.debugger.hasFile("other.iki"));
    EXPECT_EQ(session.debugger.functions(), (std::vector<std::string>{"add", "twice"}));
}

TEST(DebuggerTests, theCallsAreTraced)
{
    // T86: without stopping, with breakpoints too.
    Session session(PROGRAM);
    std::string calls;
    session.debugger.traceCalls({"add"});
    session.debugger.onCall = [&](const Debugger::Call& call) {
        calls += call.name;

        for (const auto& argument : call.arguments) {
            calls += " " + argument.name + "=" + argument.value;
        }

        calls += " line " + std::to_string(call.location.line) + "\n";
    };
    session.debugger.onReturn = [&](const Debugger::Call& call) {
        calls += call.name + " -> " + (call.returnValue ? call.returnValue->value : "nothing") + "\n";
    };
    EXPECT_TRUE(session.run([](const auto&) { return Debugger::Resume::Continue; }).ok());
    EXPECT_EQ(calls, "add a=0 b=0 line 9\nadd -> 0\nadd a=1 b=1 line 9\nadd -> 2\nadd a=2 b=2 line 9\nadd -> 4\n");
    EXPECT_TRUE(session.stops.empty());
}
