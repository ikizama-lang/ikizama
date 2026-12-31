// T53: the debug hooks of the virtual machine (debughooks.h): a hook at every statement, in every construct, and at
// the runtime errors before they unwind, at the returns of the functions; the frames, slots and upvalues read in a hook; a function called in a frame.

#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/vm/virtualmachine.h>

#include <gtest/gtest.h>

#include <functional>
#include <sstream>
#include <string>
#include <vector>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;
using namespace ::ikizama::core::vm;

namespace {

std::shared_ptr<Function> compile(const std::string& source)
{
    auto compilation = compileSource(UnicodeString::fromUTF8(source));
    EXPECT_TRUE(compilation.succeeded());
    return compilation.script;
}

// The 1-based line of the statement where a frame is.
ikisize_t lineOf(const VirtualMachine::DebugFrame& frame)
{
    const auto& statements = frame.function->debugInfo().statements;
    ikisize_t line = -1;

    for (const auto& statement : statements) {
        if (statement.offset <= frame.offset) {
            line = statement.line + 1;
        }
    }

    return line;
}

std::string nameOf(const Function& function)
{
    return function.type() == Function::Type::Script ? "<script>" : function.name();
}

// Records "function:line" at every statement, and the errors.
class Recorder : public DebugHooks
{
public:
    std::vector<std::string> events;
    std::function<void(VirtualMachine&)> atStatement;
    // Records the returns too ("return function value").
    bool returns = false;

    void onStatement(VirtualMachine& vm) override
    {
        const auto frames = vm.debugFrames();
        EXPECT_FALSE(frames.empty());
        // The depth of the frames: one per call frame and the script.
        EXPECT_EQ(frames.size(), vm.callDepth() + 1);
        events.push_back(nameOf(*frames.front().function) + ":" + std::to_string(lineOf(frames.front())));

        if (atStatement) {
            atStatement(vm);
        }
    }

    void onError(VirtualMachine& vm, const VirtualMachineException& error, bool caught) override
    {
        const auto frames = vm.debugFrames();
        events.push_back(std::string(caught ? "caught " : "error ") + error.code() + " at " +
                         nameOf(*frames.front().function) + ":" + std::to_string(lineOf(frames.front())));
    }

    void onReturn(VirtualMachine& vm, const Constant& value) override
    {
        if (returns) {
            // The frame of the function is still there.
            const auto frames = vm.debugFrames();
            events.push_back("return " + nameOf(*frames.front().function) + " " +
                             Variant::fromConstant(value).toString());
        }
    }
};

std::vector<std::string> run(const std::string& source, Recorder& recorder)
{
    const auto script = compile(source);

    if (!script) {
        return {};
    }

    std::ostringstream out;
    VirtualMachine vm(out);
    vm.setDebugHooks(&recorder);

    try {
        std::ignore = vm.interpret(script);
    } catch (const VirtualMachineException& e) {
        recorder.events.push_back(std::string("stopped ") + e.code());
    }

    return recorder.events;
}

std::vector<std::string> run(const std::string& source)
{
    Recorder recorder;
    return run(source, recorder);
}

} // namespace

TEST(DebugHooksTests, statementsOfLoopsAndCalls)
{
    EXPECT_EQ(
        run(R"(var total = 0;
fun add(a : int, b : int) : int {
    const c = a + b;
    return c;
}
for (var i = 0; i < 2; i += 1) {
    total += add(i, 1);
}
total;
)"),
        (std::vector<std::string>{
            "<script>:1", "<script>:6", "<script>:7", "add:3", "add:4", "<script>:7", "add:3", "add:4", "<script>:9"}));
}

TEST(DebugHooksTests, closuresGeneratorsAndNativeCallbacks)
{
    EXPECT_EQ(run(R"(fun numbers() : generator<int> {
    yield 1;
    yield 2;
}
var sum = 0;
for (n in numbers()) {
    sum += n;
}
const twice = (x : int) => x * 2;
const xs = [1, 2].map(twice);
sum + xs[0];
)"),
              (std::vector<std::string>{"<script>:5",
                                        "<script>:6",
                                        "numbers:2",
                                        "<script>:7",
                                        "numbers:3",
                                        "<script>:7",
                                        "<script>:9",
                                        "<script>:10",
                                        "<lambda>:9",
                                        "<lambda>:9",
                                        "<script>:11"}));
}

TEST(DebugHooksTests, returnsOfTheFunctions)
{
    Recorder recorder;
    recorder.returns = true;
    // Not the script, nor a generator that ends; a closure, a method and a function called by a native one.
    EXPECT_EQ(run(R"(class Box {
    var v : int = 0;
    fun get() : int { return this.v; }
}
fun numbers() : generator<int> {
    yield 1;
}
fun add(a : int, b : int) : int {
    return a + b;
}
const twice = (x : int) => x * 2;
var total = add(1, 2) + twice(5) + Box().get();
for (n in numbers()) {
    total += n;
}
const sorted = [3, 1, 2].sortedBy((x : int) => -x);
total;
)",
                  recorder),
              (std::vector<std::string>{"<script>:11", "<script>:12",        "add:9",       "return add 3",
                                        "<lambda>:11", "return <lambda> 10", "init:2",      "return init none",
                                        "get:3",       "return get 0",       "<script>:13", "numbers:6",
                                        "<script>:14", "<script>:16",        "<lambda>:16", "return <lambda> -3",
                                        "<lambda>:16", "return <lambda> -1", "<lambda>:16", "return <lambda> -2",
                                        "<script>:17"}));
}

TEST(DebugHooksTests, errorsBeforeTheyUnwind)
{
    EXPECT_EQ(run(R"(fun divide(a : int, b : int) : int {
    return a / b;
}
try {
    divide(1, 0);
} catch (_e) {
}
divide(2, 0);
)"),
              (std::vector<std::string>{"<script>:4",
                                        "<script>:5",
                                        "divide:2",
                                        "caught E0500 at divide:2",
                                        "<script>:8",
                                        "divide:2",
                                        "error E0500 at divide:2",
                                        "stopped E0500"}));
}

TEST(DebugHooksTests, framesSlotsAndUpvalues)
{
    Recorder recorder;
    std::vector<std::string> seen;
    recorder.atStatement = [&](VirtualMachine& vm) {
        const auto frames = vm.debugFrames();
        const auto& top = frames.front();

        if (nameOf(*top.function) != "inner" || lineOf(top) != 4) {
            return;
        }

        // x, the parameter of inner, and the upvalue `base` of inner; the caller outer at its call.
        EXPECT_EQ(Variant::fromConstant(vm.debugSlot(top, 0)).toString(), "5");
        EXPECT_EQ(top.function->debugInfo().upvalueNames.at(0), "base");
        seen.push_back("base=" + Variant::fromConstant(vm.debugUpvalue(top, 0)).toString());
        ASSERT_EQ(frames.size(), 3u);
        EXPECT_EQ(nameOf(*frames[1].function), "outer");
        EXPECT_EQ(lineOf(frames[1]), 6);
        EXPECT_EQ(nameOf(*frames[2].function), "<script>");
        EXPECT_EQ(lineOf(frames[2]), 9);
        // The top-level variable of the script.
        EXPECT_EQ(Variant::fromConstant(vm.debugSlot(frames[2], 1)).toString(), "7");
        EXPECT_EQ(frames[2].base, vm.programBase());
        // The slot of a frame below can be changed.
        GarbageObjectsListType unused;
        vm.setDebugSlot(frames[2], 1, createConstant(ikiint64_t{8}, unused));
    };
    std::ignore = run(R"(fun outer(base : int) : int {
    fun inner(x : int) : int {
        const y = x + base;
        return y;
    }
    return inner(5);
}
const g = 7;
const result = outer(10) + g;
result;
)",
                      recorder);
    EXPECT_EQ(seen, (std::vector<std::string>{"base=10"}));
}

TEST(DebugHooksTests, aFunctionCalledInAFrame)
{
    // The script declares f; a function compiled separately reads the local `x` of the frame of `f` (slot 0) and
    // assigns it through its upvalue.
    const auto probe = compile(R"(var v = 0;
const get = fun () : int { v = v * 3; return v; };
get();
)");
    ASSERT_TRUE(probe);
    // The function `get`, whose upvalue 0 captures the slot 0 of its enclosing frame.
    const auto get = probe->chunk().functions().front();
    ASSERT_EQ(get->upvalues().size(), 1u);

    Recorder recorder;
    std::vector<std::string> results;
    recorder.atStatement = [&](VirtualMachine& vm) {
        const auto frames = vm.debugFrames();

        if (nameOf(*frames.front().function) != "f" || lineOf(frames.front()) != 3) {
            return;
        }

        const VirtualMachine::Capture capture{VirtualMachine::Capture::Kind::Slot, 0};
        results.push_back(Variant::fromConstant(vm.debugCall(frames.front(), get, {&capture, 1})).toString());
        // The hooks are not called during the call.
        EXPECT_EQ(recorder.events.back(), "f:3");
    };
    std::ostringstream out;
    const auto script = compile(R"(import io;
fun f(x : int) {
    io::println(x);
}
f(4);
)");
    VirtualMachine vm(out);
    vm.setDebugHooks(&recorder);
    std::ignore = vm.interpret(script);
    EXPECT_EQ(results, (std::vector<std::string>{"12"}));
    // The assignment went to the slot of the frame.
    EXPECT_EQ(out.str(), "12\n");
}

TEST(DebugHooksTests, noHooksNoChange)
{
    // Without hooks the program runs the usual loop; with hooks the result is the same.
    const auto script = compile("var s = 0;\nfor (var i = 0; i < 100; i += 1) { s += i; }\ns;\n");
    VirtualMachine plain;
    Recorder recorder;
    VirtualMachine debugged;
    debugged.setDebugHooks(&recorder);
    EXPECT_EQ(plain.interpret(script).toString(), "4950");
    EXPECT_EQ(debugged.interpret(script).toString(), "4950");
    EXPECT_EQ(recorder.events.size(), 1u + 1u + 100u + 1u);
}
