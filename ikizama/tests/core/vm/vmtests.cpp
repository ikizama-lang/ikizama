#include <ikizama/tests/global/runner.h>

#include <ikizama/core/common/function.h>
#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/vm/heap.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <functional>
#include <ostream>
#include <sstream>
#include <vector>
#include <string>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::tests;
using ::ikizama::core::vm::Heap;

namespace {

std::string toUtf8(const UnicodeString& str)
{
    std::string result;
    str.toUTF8String(result);
    return result;
}

} // namespace

// What a program cannot show: the height of the stack at the end, the instructions generated, the heap, the
// limits of the VM, bytecode that the compiler never writes, internal compiler errors. The behavior of the language
// is tested by the programs of tests/programs.

TEST(VmStackTests, callsInALoopDoNotGrowTheStack)
{
    const auto result =
        runSource(std::string("fun f(x : int) : int { return x + 1; }\n"
                              "var i : int = 0;\n"
                              "while (i < 100000) { f(i); i = i + 1; }\n"
                              "i;"));

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "100000");
    // Only the top-level locals are left: the slot of f and i.
    EXPECT_EQ(result.finalStackSize, 2u);
}

TEST(VmStackTests, theStackGrowsUnderDeepFrames)
{
    // T38: the stack starts with room for 1024 values and grows when a frame is entered: deep recursion with locals
    // moves the values of all the frames below, which must be found again where they were (slots, return values).
    const auto result =
        runSource(std::string("fun f(n : int) : int {\n"
                              "    if (n == 0) { return 0; }\n"
                              "    var a = n; var b = n; var c = n;\n"
                              "    return f(n - 1) + a + b + c - 2 * n;\n"
                              "}\n"
                              "f(5000);"));

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "12502500");
    EXPECT_EQ(result.finalStackSize, 1u);
}

TEST(VmStackTests, openUpvaluesSurviveTheGrowthOfTheStack)
{
    // T38: an open upvalue refers to a slot by its index: a growth of the stack between its capture and its use
    // changes nothing.
    const auto result =
        runSource(std::string("fun depth(n : int) : int { if (n == 0) { return 0; } var x = n; "
                              "return depth(n - 1) + 1; }\n"
                              "fun f() : int {\n"
                              "    var counter = 1;\n"
                              "    fun add(k : int) : int { counter = counter + k; return counter; }\n"
                              "    add(depth(4000));\n"
                              "    return add(depth(3000)) + counter;\n"
                              "}\n"
                              "f();"));

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "14002");
}

TEST(VmStackTests, breakAndContinueReleaseTheLocalsOfTheLoop)
{
    // T23: break and continue jump out of nested scopes; their locals must not stay on the stack.
    const auto result =
        runSource(std::string("var s : int = 0;\n"
                              "for (var i : int = 0; i < 100000; i = i + 1) {\n"
                              "    var a : int = i;\n"
                              "    { var b : int = a; if (b < 3) { var c : int = b; continue; } }\n"
                              "    { var d : int = a; while (true) { var e : int = d; break; } }\n"
                              "    s = s + 1;\n"
                              "    if (s == 10) { var f : int = s; break; }\n"
                              "}\n"
                              "s;"));

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "10");
    EXPECT_EQ(result.finalStackSize, 1u);
}

TEST(VmStackTests, labeledBreakAndContinueReleaseTheLocalsOfTheInnerLoops)
{
    // T37: break/continue to an outer loop leave the inner loops and their scopes.
    const auto result =
        runSource(std::string("var s : int = 0;\n"
                              "@outer: for (var i : int = 0; i < 1000; i = i + 1) {\n"
                              "    var a : int = i;\n"
                              "    for (var j : int = 0; j < 3; j = j + 1) {\n"
                              "        var b : int = j;\n"
                              "        while (true) { var c : int = b; if (a < 5) { continue @outer; } break; }\n"
                              "        s = s + 1;\n"
                              "        if (s == 20) { var d : int = s; break @outer; }\n"
                              "    }\n"
                              "}\n"
                              "s;"));

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "20");
    EXPECT_EQ(result.finalStackSize, 1u);
}

TEST(VmStackTests, scopesReleaseTheirLocals)
{
    const auto result =
        runSource(std::string("var s : int = 0;\n"
                              "{ var a : int = 1; var b : int = 2; s = a + b; }\n"
                              "for (var i : int = 0; i < 3; i = i + 1) { var t : int = i; }\n"
                              "if (true) { var c : int = 3; }\n"
                              "s;"));

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "3");
    EXPECT_EQ(result.finalStackSize, 1u);
}

TEST(VmStackTests, logicalOperatorsLeaveOneValue)
{
    const auto result =
        runSource(std::string("var n : int = 0;\n"
                              "var i : int = 0;\n"
                              "while (i < 1000) {\n"
                              "  if (i > 10 and i < 20 or i == 500) n = n + 1;\n"
                              "  i = i + 1;\n"
                              "}\n"
                              "n;"));

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "10");
    EXPECT_EQ(result.finalStackSize, 2u);
}

namespace {

// Source lines of the Return instructions in a disassembly ("<offset> <line|'|'> <op> ...").
std::vector<int> returnLines(const std::string& disassembly)
{
    std::vector<int> lines;
    std::istringstream stream(disassembly);
    std::string row;
    int lastLine = -1;

    while (std::getline(stream, row)) {
        std::istringstream fields(row);
        std::string offset, line, op;
        fields >> offset >> line >> op;

        if (offset.empty() || offset.find_first_not_of("0123456789") != std::string::npos) {
            continue; // not an instruction row
        }

        if (!line.empty() && line.find_first_not_of("0123456789") == std::string::npos) {
            lastLine = std::stoi(line);
        }

        if (op == "Return") {
            lines.push_back(lastLine);
        }
    }

    return lines;
}

} // namespace

TEST(VmReturnTests, returnInstructionsCarryTheLineOfTheReturnKeyword)
{
    const auto result = runSource(std::string("var x : int = 1;\n"
                                              "if (x == 1) {\n"
                                              "  return;\n"
                                              "}\n"
                                              "return\n"
                                              "  x;\n"),
                                  RunOptions{.disassemble = true});

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    // Chunk lines are 0-based: `return;` is on line 3, `return x;` starts on line 5. The implicit return of the
    // script follows.
    const auto lines = returnLines(result.disassembly);
    ASSERT_GE(lines.size(), 2u) << result.disassembly;
    EXPECT_EQ(lines[0], 2) << result.disassembly;
    EXPECT_EQ(lines[1], 4) << result.disassembly;
}

namespace {

// A function f capturing `count` top-level variables.
std::string captureMany(int count)
{
    // One statement per variable: a single expression with hundreds of operands would only test the recursion
    // depth of the compiler.
    std::string code;
    std::string body = "var sum : int = 0;\n";

    for (int i = 0; i < count; ++i) {
        code += "var v" + std::to_string(i) + " : int = " + std::to_string(i) + ";\n";
        body += "sum = sum + v" + std::to_string(i) + ";\n";
    }

    return code + "fun f() : int {\n" + body + "return sum;\n}\nf();";
}

} // namespace

TEST(VmFunctionLimitsTests, upToMaxUpvaluesCaptures)
{
    const auto result = runSource(captureMany(255));

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), std::to_string(254 * 255 / 2));
}

TEST(VmFunctionLimitsTests, tooManyCaptures)
{
    const auto result = runSource(captureMany(256));

    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->stage, Stage::Compile);
    EXPECT_NE(result.error->message.find("function `f` captures more than 255 variables"), std::string::npos)
        << result.error->message;
}

TEST(VmFunctionLimitsTests, configurableCallDepth)
{
    const std::string depth = "fun depth(n : int) : int { if (n == 0) { return 0; } return 1 + depth(n - 1); }\n";

    // The script itself is not a call: 50 nested calls fit a limit of 50.
    auto result = runSource(depth + "depth(49);", RunOptions{.maxCallDepth = 50});
    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "49");

    result = runSource(depth + "depth(50);", RunOptions{.maxCallDepth = 50});
    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->stage, Stage::Runtime);
    EXPECT_NE(result.error->message.find("stack overflow: more than 50 nested calls (calling `depth`)"),
              std::string::npos)
        << result.error->message;
}

TEST(VmFunctionLimitsTests, arityIsCheckedAtRuntime)
{
    // Bytecode that the compiler would reject: a function of arity 0 called with one argument (as it could come
    // from a corrupted or hand-written .ikb file).
    auto callee = std::make_shared<Function>(Function::Type::Function, "f", Type(VariableType::None), 0);
    OpConstantWriter(callee->chunk(), 1, createConstant()).write();
    OpReturnWriter(callee->chunk(), 1).write();

    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    OpClosureWriter(chunk, 1, createConstant(callee, chunk.constantObjects(), IkiObjectType::Function)).write();
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{1}, chunk.constantObjects())).write();
    OpCallWriter(chunk, 1, 1).write();
    OpReturnWriter(chunk, 1).write();

    std::ostringstream out;
    ::ikizama::core::vm::VirtualMachine vm(out);

    try {
        std::ignore = vm.interpret(script);
        FAIL() << "expected an arity error";
    } catch (const ::ikizama::core::vm::VirtualMachineException& e) {
        EXPECT_EQ(e.code(), "E0503");
        EXPECT_FALSE(e.isCatchable());
        EXPECT_NE(toUtf8(e.message()).find("function `f` expects 0 argument(s) but got 1"), std::string::npos)
            << toUtf8(e.message());
    }
}

// T40: Concat joins strings and the texts of none, bool, int and real values, like Format with the empty specification.
TEST(VmStringTests, concatJoinsTheTextsOfItsValues)
{
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    auto& objects = chunk.constantObjects();
    OpConstantWriter(chunk, 1, createConstant(RawString("a"), objects, IkiObjectType::RawString)).write();
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{-9223372036854775807LL - 1}, objects)).write();
    OpConstantWriter(chunk, 1, createConstant(ikireal64_t{-2.2250738585072014e-308}, objects)).write();
    OpConstantWriter(chunk, 1, createConstant(ikireal64_t{0.1}, objects)).write();
    OpConstantWriter(chunk, 1, createConstant(ikibool_t{false}, objects)).write();
    OpConstantWriter(chunk, 1, createConstant()).write();
    OpConstantWriter(chunk, 1, createConstant(RawString("日本"), objects, IkiObjectType::RawString)).write();
    OpConcatWriter(chunk, 1, 7).write();
    OpReturnWriter(chunk, 1).write();

    std::ostringstream out;
    ::ikizama::core::vm::VirtualMachine vm(out);
    const auto result = vm.interpret(script);
    ASSERT_TRUE(std::holds_alternative<RawString>(result));
    EXPECT_EQ(std::get<RawString>(result), "a-9223372036854775808-2.2250738585072014e-3080.1falsenone日本");
}

TEST(VmStringTests, concatOfAValueWithoutTextIsACorruptedBinary)
{
    // Bytecode that the compiler would not write: a list joined to a string.
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    OpConstantWriter(chunk, 1, createConstant(RawString("a"), chunk.constantObjects(), IkiObjectType::RawString))
        .write();
    OpNewListWriter(chunk, 1, 0).write();
    OpConcatWriter(chunk, 1, 2).write();
    OpReturnWriter(chunk, 1).write();

    std::ostringstream out;
    ::ikizama::core::vm::VirtualMachine vm(out);
    EXPECT_THROW(std::ignore = vm.interpret(script), ::ikizama::core::vm::VirtualMachineCorruptedBinaryException);
}

// ForRange counts the values left, steps the value and pushes it as the variable of the next iteration.
TEST(VmLoopTests, forRangeStepsAndCounts)
{
    // value 10, count 3, step -4: the iterations see 10, 6 and 2; their sum is kept in the slot below.
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    auto& objects = chunk.constantObjects();
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{0}, objects)).write();  // 0: slot 0, the sum
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{10}, objects)).write(); // 5: slot 1, the value
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{3}, objects)).write();  // 10: slot 2, the count
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{-4}, objects)).write(); // 15: slot 3, the step
    OpLocalVariableWriter(chunk, 1, 1).write();                                  // 20: slot 4, the variable
    OpLocalVariableWriter(chunk, 1, 0).write();                                  // 25: the body: sum += variable
    OpLocalVariableWriter(chunk, 1, 4).write();                                  // 30
    OpBinaryWriter(chunk, 1, OpBinaryOperatorType::Plus).write();                // 35
    OpLocalVariableSetWriter(chunk, 1, 0).write();                               // 37
    OpPopWriter(chunk, 1).write();                                               // 42
    OpForRangeWriter(chunk, 1, 1, 25).write();                                   // 43
    OpLocalVariableWriter(chunk, 1, 0).write();
    OpReturnWriter(chunk, 1).write();

    std::ostringstream out;
    ::ikizama::core::vm::VirtualMachine vm(out);
    const auto result = vm.interpret(script);
    ASSERT_TRUE(std::holds_alternative<ikiint64_t>(result));
    EXPECT_EQ(std::get<ikiint64_t>(result), 18);
}

TEST(VmLoopTests, forRangeOverOtherValuesDoesNotCrash)
{
    // Bytecode that the compiler would not write: a string as the value of a range. Its bits are read as an int and
    // replaced by an int (nothing is dereferenced).
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    auto& objects = chunk.constantObjects();
    OpConstantWriter(chunk, 1, createConstant(RawString("a"), objects, IkiObjectType::RawString)).write(); // 0
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{2}, objects)).write();                            // 5
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{1}, objects)).write();                            // 10
    OpLocalVariableWriter(chunk, 1, 0).write();                                                            // 15
    OpForRangeWriter(chunk, 1, 0, 20).write();                                                             // 20
    OpLocalVariableWriter(chunk, 1, 0).write();
    OpReturnWriter(chunk, 1).write();

    std::ostringstream out;
    ::ikizama::core::vm::VirtualMachine vm(out);
    const auto result = vm.interpret(script);
    EXPECT_TRUE(std::holds_alternative<ikiint64_t>(result));
}

// T39: the typed instructions do not test the types: with other values (a corrupted file) they read their bits as
// numbers and write numbers, never dereferencing them.
TEST(VmLoopTests, typedInstructionsOverOtherValuesDoNotCrash)
{
    const auto run = [](const std::function<void(Chunk&)>& write) {
        auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
        auto& chunk = script->chunk();
        auto& objects = chunk.constantObjects();
        OpConstantWriter(chunk, 1, createConstant(RawString("a"), objects, IkiObjectType::RawString)).write(); // 0
        OpConstantWriter(chunk, 1, createConstant(RawString("b"), objects, IkiObjectType::RawString)).write(); // 5
        write(chunk); // from 10
        OpReturnWriter(chunk, 1).write();
        std::ostringstream out;
        ::ikizama::core::vm::VirtualMachine vm(out);

        try {
            std::ignore = vm.interpret(script);
        } catch (const ::ikizama::core::vm::VirtualMachineException&) {
            // An error of the general operation (an overflow of the bits read as ints): reported, no crash.
        }
    };

    for (const auto oper : {OpBinaryOperatorType::Plus,
                            OpBinaryOperatorType::Star,
                            OpBinaryOperatorType::Slash,
                            OpBinaryOperatorType::ShiftLeft,
                            OpBinaryOperatorType::Less}) {
        run([oper](Chunk& c) { OpTypedBinaryWriter(c, 1, OpCode::BinaryInt, oper).write(); });
        run([oper](Chunk& c) {
            OpLocalVariableWriter(c, 1, 0).write();
            OpTypedBinaryConstantWriter(
                c, 1, OpCode::BinaryIntConstant, oper, createConstant(ikiint64_t{3}, c.constantObjects()))
                .write();
        });
    }

    run([](Chunk& c) { OpTypedBinaryWriter(c, 1, OpCode::BinaryReal, OpBinaryOperatorType::Percent).write(); });
    run([](Chunk& c) { OpTypedUnaryWriter(c, 1, OpCode::UnaryInt, OpUnaryOperatorType::Minus).write(); });
    run([](Chunk& c) { OpTypedUnaryWriter(c, 1, OpCode::UnaryReal, OpUnaryOperatorType::Minus).write(); });
    run([](Chunk& c) {
        OpJumpIfNotWriter(c, 1, OpCode::JumpIfNotInt, OpBinaryOperatorType::Less, 16).write(); // 10
        OpConstantWriter(c, 1, createConstant()).write();                                      // 16
    });
    run([](Chunk& c) { OpIncrementLocalWriter(c, 1, 0, 1).write(); });
    run([](Chunk& c) { OpIncrementLocalWriter(c, 1, 1, -5).write(); });
}

// T39: the instructions written for a statement: the fused ones, and the general ones where the types are not numbers.
TEST(VmLoopTests, typedInstructionsAreWrittenForNumbers)
{
    const auto code = [](const std::string& source) {
        const auto result = runSource(source, RunOptions{.disassemble = true});
        EXPECT_FALSE(result.error.has_value()) << source;
        return result.disassembly;
    };
    const auto loop = code("var n = 10;\nvar i = 0;\nwhile (i < n) {\n    i = i + 1;\n}\nn = i;\nn;\n");
    EXPECT_NE(loop.find("JumpIfNotInt        Less"), std::string::npos) << loop;
    EXPECT_NE(loop.find("IncrementLocal      1 1"), std::string::npos) << loop;
    EXPECT_NE(loop.find("LocalVariableStore  0"), std::string::npos) << loop;
    EXPECT_EQ(loop.find("GotoIfFalse"), std::string::npos) << loop;

    const auto reals = code("var x = 1.5;\nif (x >= 0.5) {\n    x = -x * 2.0;\n}\nx -= 1.0;\n");
    EXPECT_NE(reals.find("JumpIfNotReal       GreaterEqual"), std::string::npos) << reals;
    EXPECT_NE(reals.find("UnaryReal           Minus"), std::string::npos) << reals;
    EXPECT_NE(reals.find("BinaryRealConstant  Star"), std::string::npos) << reals;
    EXPECT_NE(reals.find("BinaryRealConstant  Minus"), std::string::npos) << reals;

    // Strings, a union narrowed in the condition, a decrement by a variable, an increment of another variable.
    const auto other = code(
        "var s = \"a\";\nif (s < \"b\") {\n    s = s + \"c\";\n}\nvar k = 2;\nvar j = 0;\nj = j - k;\nk = j + 1;\n");
    EXPECT_NE(other.find("Binary              Less"), std::string::npos) << other;
    EXPECT_NE(other.find("GotoIfFalse"), std::string::npos) << other;
    EXPECT_NE(other.find("BinaryInt           Minus"), std::string::npos) << other;
    EXPECT_NE(other.find("BinaryIntConstant   Plus"), std::string::npos) << other;
    EXPECT_EQ(other.find("IncrementLocal"), std::string::npos) << other;

    // A `for` over a generator: ForNext with one variable, HasNext and Next with the position too.
    const auto generators = code(
        "fun g() : generator<int> {\n    yield 1;\n}\nvar t = 0;\nfor (x in g()) {\n    t += x;\n}\n"
        "for (i, x in g()) {\n    t += i + x;\n}\nt;\n");
    EXPECT_NE(generators.find("Generator           ForNext"), std::string::npos) << generators;
    EXPECT_NE(generators.find("Generator           HasNext"), std::string::npos) << generators;
}

TEST(VmFunctionLimitsTests, callingANonFunctionValueIsAnError)
{
    // Bytecode that the compiler would reject: an int called as a function.
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    OpConstantWriter(chunk, 1, createConstant(ikiint64_t{42}, chunk.constantObjects())).write();
    OpCallWriter(chunk, 1, 0).write();
    OpReturnWriter(chunk, 1).write();

    std::ostringstream out;
    ::ikizama::core::vm::VirtualMachine vm(out);

    try {
        std::ignore = vm.interpret(script);
        FAIL() << "expected an invalid call";
    } catch (const ::ikizama::core::vm::VirtualMachineException& e) {
        EXPECT_EQ(e.code(), "E0503");
        EXPECT_EQ(toUtf8(e.message()), "attempt to call a non-function value");
    }
}

TEST(VmFunctionLimitsTests, loopVariableIsClosedOnlyWhenCaptured)
{
    const auto plain =
        runSource(std::string("for (var i : int = 0; i < 2; i = i + 1) { i; }"), RunOptions{.disassemble = true});
    ASSERT_FALSE(plain.error.has_value()) << toString(*plain.error);
    EXPECT_EQ(plain.disassembly.find("CloseUpvalues"), std::string::npos) << plain.disassembly;

    const auto captured = runSource(
        std::string(
            "import io; for (var i : int = 0; i < 2; i = i + 1) { fun f() : int { return i; } io::print(f()); }"),
        RunOptions{.disassemble = true});
    ASSERT_FALSE(captured.error.has_value()) << toString(*captured.error);
    EXPECT_EQ(captured.output, "01");
    EXPECT_NE(captured.disassembly.find("CloseUpvalues"), std::string::npos) << captured.disassembly;
}

// T11: the VM owns the heap; garbage is collected, live objects survive.
TEST(VmGcTests, garbageIsCollected)
{
    // 200 000 strings built at run time, only the last one alive at the end.
    const auto result =
        runSource(std::string("var s : string = ''; for (var i : int = 0; i < 200000; i = i + 1) { s = 'x' + i; } s;"),
                  RunOptions{.gcStress = false});

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "\"x199999\"");
    // T47: the threshold is in bytes (a string is more than 32 bytes).
    EXPECT_LT(result.finalHeapSize, 2u * ::ikizama::core::vm::Heap::INITIAL_THRESHOLD / 32);
}

TEST(VmGcTests, stressModeCollectsAfterEveryAllocation)
{
    const auto result =
        runSource(std::string("var s : string = ''; for (var i : int = 0; i < 100; i = i + 1) { s = 'x' + i; } s;"),
                  RunOptions{.gcStressMode = Heap::Stress::Full});

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "\"x99\"");
    // The last string (plus at most the one allocated by the final instructions) survives.
    EXPECT_LE(result.finalHeapSize, 2u);
}

TEST(VmGcTests, liveClosuresAndUpvaluesSurviveCollections)
{
    const auto result =
        runSource(std::string("fun make(n : int) : () -> string { var s : string = 'v' + n; fun get() : string { "
                              "return s; } return get; }\n"
                              "var a : () -> string = make(1); var b : () -> string = make(2);\n"
                              "var junk : string = ''; for (var i : int = 0; i < 50; i = i + 1) { junk = 'j' + i; }\n"
                              "a() + b();"),
                  RunOptions{.gcStress = true});

    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(toLiteral(*result.value), "\"v1v2\"");
}

// T12: runtime errors carry a stack trace.
TEST(VmRuntimeErrorTests, stackTraceText)
{
    const auto result =
        runSource(std::string("fun divide(a : int, b : int) : int {\n"
                              "  return a / b;\n"
                              "}\n"
                              "fun average(total : int, count : int) : int {\n"
                              "  return divide(total, count);\n"
                              "}\n"
                              "average(10, 0);\n"));

    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->stage, Stage::Runtime);
    EXPECT_EQ(result.error->message, "integer division by 0");
    EXPECT_EQ(result.error->stackTrace, (std::vector<std::string>{"divide:2", "average:5", "<script>:7"}));
    EXPECT_EQ(result.error->details,
              "runtime error: integer division by 0\n"
              "  at divide (<input>:2)\n"
              "  at average (<input>:5)\n"
              "  at <script> (<input>:7)");
}

TEST(VmRuntimeErrorTests, repeatedFramesAreCollapsed)
{
    const auto result =
        runSource(std::string("fun down(n : int) : int {\n"
                              "  return 10 / n + down(n - 1);\n"
                              "}\n"
                              "down(3);\n"));

    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->stackTrace,
              (std::vector<std::string>{"down:2", "down:2", "down:2", "down:2", "<script>:4"}));
    EXPECT_EQ(result.error->details,
              "runtime error: integer division by 0\n"
              "  at down (<input>:2)\n"
              "  [previous frame repeated 3 more times]\n"
              "  at <script> (<input>:4)");
}

// The frames of a mutual recursion are written once.
TEST(VmStackTraceTests, repeatedGroupsAreCollapsed)
{
    const auto result =
        runSource(UnicodeString(u"fun even(n : int) : int { return odd(n - 1); }\n"
                                u"fun odd(n : int) : int {\n"
                                u"    if (n < 0) { return 1 / (n + 1); }\n"
                                u"    return even(n - 1);\n"
                                u"}\n"
                                u"even(8);"));
    ASSERT_TRUE(result.error.has_value());
    EXPECT_NE(result.diagnostics.find("at odd (<input>:3)\n"
                                      "            at even (<input>:1)\n"
                                      "            at odd (<input>:4)\n"
                                      "            [previous 2 frames repeated 3 more times]\n"
                                      "            at even (<input>:1)\n"
                                      "            at <script> (<input>:6)"),
              std::string::npos)
        << result.diagnostics;
}

// T15: nesting limits. Deeper programs are rejected with E0104 instead of crashing the process (the parser and
// the compiler are recursive; limits measured on MSVC Debug, the smallest stack, see docs/PLAN.md). Chains of
// operators are not nesting (T16b, VmChainTests); chained assignments `a = b = c` are.
namespace {

std::string nestedParentheses(int depth)
{
    return "var x : int = " + std::string(depth, '(') + "1" + std::string(depth, ')') + "; x;";
}

std::string nestedCalls(int depth)
{
    std::string code = "fun f(a : int) : int { return a; } var x : int = ";

    for (int i = 0; i < depth; ++i) {
        code += "f(";
    }

    return code + "1" + std::string(depth, ')') + "; x;";
}

std::string nestedBlocks(int depth)
{
    std::string code = "var x : int = 1; ";

    for (int i = 0; i < depth; ++i) {
        code += "{ ";
    }

    code += "x = x + 1; ";

    for (int i = 0; i < depth; ++i) {
        code += "} ";
    }

    return code + "x;";
}

std::string nestedNamespaces(int depth)
{
    std::string code;

    for (int i = 0; i < depth; ++i) {
        code += "namespace a { ";
    }

    code += "const x = 1; ";

    for (int i = 0; i < depth; ++i) {
        code += "} ";
    }

    return code + "1;";
}

std::string nestedAssignments(int depth)
{
    std::string code = "var x : int = 0; x";

    for (int i = 0; i < depth; ++i) {
        code += " = x";
    }

    return code + " = 1; x;";
}

} // namespace

TEST(VmNestingTests, withinTheLimitsCompilesAndRuns)
{
    for (const auto& [code, expected] : std::vector<std::pair<std::string, std::string>>{
             {nestedParentheses(95), "1"},
             {nestedCalls(95), "1"},
             {nestedBlocks(95), "2"},
             {nestedAssignments(95), "1"},
             {nestedNamespaces(95), "1"},
         }) {
        const auto result = runSource(code);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
        EXPECT_EQ(toLiteral(*result.value), expected);
    }
}

TEST(VmNestingTests, beyondTheLimitsIsAnError)
{
    for (const auto& code : {nestedParentheses(150),
                             nestedParentheses(5000),
                             nestedCalls(150),
                             nestedBlocks(150),
                             nestedBlocks(5000),
                             nestedAssignments(150),
                             nestedAssignments(10000),
                             nestedNamespaces(150),
                             nestedNamespaces(20000)}) {
        const auto result = runSource(code);
        ASSERT_TRUE(result.error.has_value());
        EXPECT_EQ(result.error->stage, Stage::Parse);
        EXPECT_EQ(result.error->code, "E0104") << toString(*result.error);
    }
}

// T16b: chains of binary and logical operators have no practical length limit (they are walked with a loop).
namespace {

// `<declarations> var x : <type> = <first> <op> <operand> <op> <operand> ...; x;` with `terms` operands.
std::string chain(const std::string& declarations,
                  const std::string& type,
                  const std::string& first,
                  const std::string& op,
                  const std::string& operand,
                  int terms)
{
    std::string code = declarations + " var x : " + type + " = " + first;

    for (int i = 1; i < terms; ++i) {
        code += " " + op + " " + operand;
    }

    return code + "; x;";
}

} // namespace

TEST(VmChainTests, longChainsCompileAndRun)
{
    const std::string counter = "var n : int = 0; fun t() : bool { n = n + 1; return true; }";
    std::string abs; // 9999 times "ab"

    for (int i = 1; i < 10000; ++i) {
        abs += "ab";
    }

    for (const auto& [code, expected] : std::vector<std::pair<std::string, std::string>>{
             {chain("var v : int = 1;", "int", "v", "+", "v", 10000), "10000"},
             {chain("var v : int = 3;", "int", "v", "*", "v / v", 10000), "3"},
             {chain("", "int", "1", "+", "1", 10000), "10000"}, // folded to one constant
             {chain("var v : int = 1;", "int", "1", "+", "1 + v", 5000), "9999"},
             {chain("var v : string = 'ab';", "string", "''", "+", "v", 10000), "\"" + abs + "\""},
             {chain("var v : bool = true;", "bool", "v", "and", "v", 10000), "true"},
             {chain("var v : bool = false;", "bool", "v", "or", "v", 10000), "false"},
             {chain("var v : bool = true;", "bool", "v", "and", "v or v", 5000), "true"},
             {chain("var v : int = 1;", "bool", "v == 1", "and", "v < 2", 10000), "true"},
             // Short-circuit along the chain: n counts the calls of t().
             {chain(counter, "bool", "t()", "and", "t()", 10000) + " n;", "10000"},
             {chain(counter, "bool", "false", "and", "t()", 10000) + " n;", "0"},
             {chain(counter, "bool", "t()", "or", "t()", 10000) + " n;", "1"},
         }) {
        const auto result = runSource(code);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
        EXPECT_EQ(toLiteral(*result.value), expected) << code.substr(0, 120);
    }
}

TEST(VmChainTests, errorsInLongChains)
{
    // The error is positioned on the operator, deep in the chain.
    auto code = chain("var v : int = 1;", "int", "v", "+", "v", 10000);
    code.replace(code.rfind("+ v"), 3, "+ true");
    const auto result = runSource(code);
    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->stage, Stage::Compile);
    EXPECT_EQ(result.error->code, "E0302");
    EXPECT_EQ(result.error->column, static_cast<int>(code.rfind("+ true")) + 1);

    // Run-time error in the middle of a chain.
    auto overflow = chain("var v : int = 4611686018427387904;", "int", "v", "-", "v", 10000);
    overflow.replace(overflow.find("- v"), 3, "+ v + v");
    const auto runtime = runSource(overflow);
    ASSERT_TRUE(runtime.error.has_value());
    EXPECT_EQ(runtime.error->stage, Stage::Runtime);
    EXPECT_EQ(runtime.error->code, "E0501");
}

// T16e: internal compiler errors (bugs of the implementation) are a stage of their own, never confused with the
// errors of the program. They are provoked here with trees that the parser never builds.
namespace {

using ::ikizama::core::compiler::BinaryExpr;
using ::ikizama::core::compiler::ExpressionStmt;
using ::ikizama::core::compiler::LogicalExpr;
using ::ikizama::core::compiler::LoopControlStmt;
using ::ikizama::core::compiler::Stmt;

// Replaces `left and right` (the expression of the statement with the given index) with a BinaryExpr whose
// operator is `and`, which is not a binary operator.
void binaryWithLogicalOperator(std::vector<std::shared_ptr<Stmt>>& statements, std::size_t index)
{
    const auto& logical =
        static_cast<const LogicalExpr&>(*std::static_pointer_cast<ExpressionStmt>(statements[index])->expr());
    statements[index] = std::make_shared<ExpressionStmt>(
        std::make_shared<BinaryExpr>(logical.leftExpr(), logical.rightExpr(), logical.operatorToken()));
}

} // namespace

TEST(VmInternalErrorTests, invalidTreeInTheAnalysis)
{
    const auto result =
        runSource(std::string("var x : int = 1;\ntrue and false;\n"), RunOptions{.beforeCompile = [](auto& statements) {
                      binaryWithLogicalOperator(statements, 1);
                  }});

    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->stage, Stage::Internal);
    EXPECT_EQ(result.error->code, "");
    EXPECT_EQ(result.error->message, "internal compiler error: invalid binary operator");
    EXPECT_EQ(result.error->line, 2);
    EXPECT_EQ(result.error->column, 6);
    EXPECT_EQ(result.diagnostics,
              "error: internal compiler error: invalid binary operator\n"
              " --> <input>:2:6\n"
              "  |\n"
              "2 | true and false;\n"
              "  |      ^^^ while compiling this\n"
              "  |\n"
              "  = note: this is a bug in the Ikizama compiler, not in the program: please report it\n"
              "  = note: phase: type checking\n"
              "\n"
              "error: could not compile `<input>` due to 1 previous error\n");
}

TEST(VmInternalErrorTests, invalidTreeInTheCodeGeneration)
{
    // A `break` outside of a loop is rejected by the parser (E0106): in the compiler it is a bug, not a user error.
    const auto result =
        runSource(std::string("var n : int = 0;\nn = n + 1;\n"), RunOptions{.beforeCompile = [](auto& statements) {
                      statements[1] = std::make_shared<LoopControlStmt>(Stmt::Type::Break);
                  }});

    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->stage, Stage::Internal);
    EXPECT_EQ(result.error->code, "");
    EXPECT_NE(result.error->message.find("internal compiler error: `break` outside of a loop"), std::string::npos);
    EXPECT_NE(result.diagnostics.find("= note: phase: code generation"), std::string::npos);
}

TEST(VmInternalErrorTests, userErrorsBeforeTheInternalErrorAreKept)
{
    // The compilation stops at the internal error; the errors of the program found before are still shown, but
    // the stage is Internal.
    const auto result = runSource(std::string("var x : int = true;\ntrue and false;\n"),
                                  RunOptions{.beforeCompile = [](auto& statements) {
                                      binaryWithLogicalOperator(statements, 1);
                                  }});

    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->stage, Stage::Internal);
    EXPECT_NE(result.diagnostics.find("error[E0300]: mismatched types"), std::string::npos);
    EXPECT_NE(result.diagnostics.find("error: internal compiler error: invalid binary operator"), std::string::npos);
}

// T36: a constant known at compile time is folded into its uses; one computed at run time is an immutable
// local, read from its slot.
TEST(VmConstantTests, compileTimeConstantsAreFoldedIntoTheirUses)
{
    const auto folded =
        runSource(std::string("const n = 2;\nconst m = n * 3;\nm + 1;"), RunOptions{.disassemble = true});
    ASSERT_FALSE(folded.error.has_value()) << toString(*folded.error);
    EXPECT_EQ(toLiteral(*folded.value), "7");
    EXPECT_EQ(folded.disassembly.find("LocalVariable "), std::string::npos) << folded.disassembly;
    EXPECT_EQ(folded.disassembly.find("Binary"), std::string::npos) << folded.disassembly;
    EXPECT_NE(folded.disassembly.find("(7)"), std::string::npos) << folded.disassembly;

    const auto runtime =
        runSource(std::string("fun f() : int { return 2; }\nconst r = f();\nr + 1;"), RunOptions{.disassemble = true});
    ASSERT_FALSE(runtime.error.has_value()) << toString(*runtime.error);
    EXPECT_EQ(toLiteral(*runtime.value), "3");
    EXPECT_NE(runtime.disassembly.find("LocalVariable "), std::string::npos) << runtime.disassembly;
}
