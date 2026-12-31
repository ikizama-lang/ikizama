// T19: the bytecode verifier. Every kind of invalid code, on functions built instruction by instruction; the code
// of the compiler is verified by the program tests (every program, see runner.cpp).

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/bytecodeverifier.h>
#include <ikizama/core/common/opwriter.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;

namespace {

std::shared_ptr<Function> makeScript()
{
    return std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
}

std::shared_ptr<Function> makeFunction(const std::string& name, ikisize_t arity)
{
    return std::make_shared<Function>(Function::Type::Function, name, Type(), arity);
}

// An instruction with an i32 operand, written without the checks of the writers.
void emit(Chunk& chunk, OpCode op, ikisize_t operand)
{
    chunk.write(op, 0);
    chunk.write(operand, 0);
}

void writeForRange(Chunk& chunk, ikisize_t stackIndex, ikisize_t pc)
{
    OpForRangeWriter(chunk, 1, stackIndex, pc).write();
}

void emit(Chunk& chunk, OpCode op)
{
    chunk.write(op, 0);
}

// An instruction with a byte operand.
void emitByte(Chunk& chunk, OpCode op, ikibyte_t operand)
{
    chunk.write(op, 0);
    chunk.write(operand, 0);
}

ikisize_t addInt(Chunk& chunk, ikiint64_t value)
{
    return chunk.writeConstant(createConstant(value, chunk.constantObjects()));
}

ikisize_t addFunction(Chunk& chunk, const std::shared_ptr<Function>& function)
{
    return chunk.writeConstant(
        createConstant(std::shared_ptr<Function>(function), chunk.constantObjects(), IkiObjectType::Function));
}

void expectValid(const Function& script)
{
    EXPECT_NO_THROW(BytecodeVerifier().verify(script));
}

// Expects an error at the given code offset whose message contains the text.
void expectInvalid(const Function& script,
                   const std::string& text,
                   std::size_t offset,
                   const std::string& function = "main")
{
    try {
        BytecodeVerifier().verify(script);
        ADD_FAILURE() << "no error, expected: " << text;
    } catch (const BytecodeVerificationException& e) {
        EXPECT_NE(e.message().find(text), std::string::npos) << e.what();
        EXPECT_EQ(e.codeOffset(), offset) << e.what();
        EXPECT_EQ(e.function()->name(), function) << e.what();
    }
}

} // namespace

TEST(BytecodeVerifierTests, validCode)
{
    auto script = makeScript();
    auto& c = script->chunk();
    emit(c, OpCode::Constant, addInt(c, 1)); // 0: [1]
    emit(c, OpCode::LocalVariable, 0);       // 5: [1 1]
    emit(c, OpCode::LocalVariableSet, 0);    // 10
    emitByte(c, OpCode::Binary, 9);          // 15: [2]
    emit(c, OpCode::Constant, addInt(c, 0)); // 17
    emit(c, OpCode::GotoIfFalse, 32);        // 22
    emit(c, OpCode::Goto, 17);               // 27: a loop with the same height
    emit(c, OpCode::StackPop, 0);            // 32
    emit(c, OpCode::Return);                 // 37
    expectValid(*script);
}

TEST(BytecodeVerifierTests, decoding)
{
    {
        auto script = makeScript();
        expectInvalid(*script, "empty code", 0);
    }
    {
        auto script = makeScript();
        script->chunk().write(static_cast<ikibyte_t>(200), 0);
        expectInvalid(*script, "unknown opcode 200", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Return);
        c.write(static_cast<ikibyte_t>(OpCode::Constant), 0);
        c.write(static_cast<ikibyte_t>(0), 0);
        expectInvalid(*script, "truncated instruction Constant", 1);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Pop);
        expectInvalid(*script, "does not end with Return", 5);
    }
    {
        // Unreachable code is decoded too.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Return);
        c.write(static_cast<ikibyte_t>(255), 0);
        emit(c, OpCode::Return);
        expectInvalid(*script, "unknown opcode 255", 1);
    }
}

TEST(BytecodeVerifierTests, jumps)
{
    for (const auto target : {-5, 1, 3, 100}) {
        for (const auto op : {OpCode::Goto, OpCode::GotoIfFalse, OpCode::GotoIfFalseNoPop}) {
            auto script = makeScript();
            auto& c = script->chunk();
            emit(c, OpCode::Constant, addInt(c, 1)); // 0
            emit(c, op, target);                     // 5
            emit(c, OpCode::Return);                 // 10
            expectInvalid(*script, "not the start of an instruction", 5);
        }
    }
}

TEST(BytecodeVerifierTests, operands)
{
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, 3);
        emit(c, OpCode::Return);
        expectInvalid(*script, "constant index 3 out of range (0 constants)", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, -1);
        emit(c, OpCode::Return);
        expectInvalid(*script, "constant index -1 out of range", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        auto f = makeFunction("f", 0);
        emit(f->chunk(), OpCode::Return);
        emit(c, OpCode::Constant, addFunction(c, f));
        emit(c, OpCode::Return);
        expectInvalid(*script, "Constant refers to a function", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Closure, addInt(c, 1));
        emit(c, OpCode::Return);
        expectInvalid(*script, "not a function", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitByte(c, OpCode::Unary, 3);
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid unary operator 3", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Constant, addInt(c, 1));
        emitByte(c, OpCode::Binary, 18);
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid binary operator 18", 10);
    }
    {
        // The script has no upvalues.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::UpvalueVariable, 0);
        emit(c, OpCode::Return);
        expectInvalid(*script, "upvalue index 0 out of range (0 upvalues)", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Call, -1);
        emit(c, OpCode::Return);
        expectInvalid(*script, "negative argument count", 5);
    }
    {
        // T40.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Concat, 0);
        emit(c, OpCode::Return);
        expectInvalid(*script, "Concat of less than one value", 0);
    }
    {
        // T39: the operators that each typed instruction has.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Constant, addInt(c, 1));
        OpTypedBinaryWriter(c, 1, OpCode::BinaryReal, OpBinaryOperatorType::Caret).write();
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid operator 13 of BinaryReal", 10);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Constant, addInt(c, 1));
        OpTypedBinaryWriter(c, 1, OpCode::BinaryInt, OpBinaryOperatorType::Identical).write();
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid operator 16 of BinaryInt", 10);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        OpTypedUnaryWriter(c, 1, OpCode::UnaryReal, OpUnaryOperatorType::Tilde).write();
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid operator 2 of UnaryReal", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Constant, addInt(c, 1));
        OpJumpIfNotWriter(c, 1, OpCode::JumpIfNotInt, OpBinaryOperatorType::Plus, 16).write();
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid comparison 9 of JumpIfNotInt", 10);
    }
    {
        // The constant of the right operand: a number of the type of the instruction.
        auto script = makeScript();
        auto& c = script->chunk();
        GarbageObjectsListType objects;
        emit(c, OpCode::Constant, addInt(c, 1));
        OpTypedBinaryConstantWriter(
            c, 1, OpCode::BinaryRealConstant, OpBinaryOperatorType::Plus, createConstant(ikiint64_t{2}, objects))
            .write();
        emit(c, OpCode::Return);
        expectInvalid(*script, "BinaryRealConstant refers to a constant that is not a number of its type", 5);
    }
}

TEST(BytecodeVerifierTests, stackHeight)
{
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Pop);
        emit(c, OpCode::Return);
        expectInvalid(*script, "Pop needs 1 value(s) on the stack, there are 0", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitByte(c, OpCode::Binary, 9);
        emit(c, OpCode::Return);
        expectInvalid(*script, "Binary needs 2 value(s) on the stack, there are 1", 5);
    }
    {
        // The callee and its arguments.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Call, 1);
        emit(c, OpCode::Return);
        expectInvalid(*script, "Call needs 2 value(s)", 5);
    }
    {
        // T40.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Concat, 2);
        emit(c, OpCode::Return);
        expectInvalid(*script, "Concat needs 2 value(s)", 5);
    }
    {
        // ForRange: its three slots, below the slots of the iteration.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Constant, addInt(c, 1));
        writeForRange(c, 0, 10);
        emit(c, OpCode::Return);
        expectInvalid(*script, "ForRange slots from 0 out of range (stack height 2)", 10);
    }
    {
        // The loop goes on with the variable of the next iteration pushed: one more value than at its end.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 0)); // 0: value
        emit(c, OpCode::Constant, addInt(c, 3)); // 5: count
        emit(c, OpCode::Constant, addInt(c, 1)); // 10: step
        emit(c, OpCode::LocalVariable, 0);       // 15: the variable of the first iteration
        writeForRange(c, 0, 20);                 // 20: the body is empty
        emit(c, OpCode::Return);                 // 29
        expectValid(*script);
    }
    {
        // T39: LocalVariableStore pops the value into a slot below it.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::LocalVariableStore, 0);
        emit(c, OpCode::Return);
        expectInvalid(*script, "stack slot 0 out of range (stack height 0)", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        OpJumpIfNotWriter(c, 1, OpCode::JumpIfNotInt, OpBinaryOperatorType::Less, 11).write();
        emit(c, OpCode::Return);
        expectInvalid(*script, "JumpIfNotInt needs 2 value(s) on the stack, there are 1", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        OpIncrementLocalWriter(c, 1, 0, 1).write();
        emit(c, OpCode::Return);
        expectInvalid(*script, "stack slot 0 out of range (stack height 0)", 0);
    }
    {
        // The typed instructions in a valid sequence: a comparison as a jump, the stores.
        auto script = makeScript();
        auto& c = script->chunk();
        GarbageObjectsListType objects;
        emit(c, OpCode::Constant, addInt(c, 1)); // 0: slot 0
        emit(c, OpCode::LocalVariable, 0);       // 5
        OpTypedBinaryConstantWriter(
            c, 1, OpCode::BinaryIntConstant, OpBinaryOperatorType::Plus, createConstant(ikiint64_t{2}, objects))
            .write();                                                                          // 10
        OpTypedUnaryWriter(c, 1, OpCode::UnaryInt, OpUnaryOperatorType::Minus).write();        // 16
        emit(c, OpCode::LocalVariable, 0);                                                     // 18
        OpTypedBinaryWriter(c, 1, OpCode::BinaryInt, OpBinaryOperatorType::Star).write();      // 23
        emit(c, OpCode::LocalVariableStore, 0);                                                // 25
        OpIncrementLocalWriter(c, 1, 0, -3).write();                                           // 30
        emit(c, OpCode::LocalVariable, 0);                                                     // 39
        emit(c, OpCode::LocalVariable, 0);                                                     // 44
        OpJumpIfNotWriter(c, 1, OpCode::JumpIfNotInt, OpBinaryOperatorType::Less, 64).write(); // 49
        OpIncrementLocalWriter(c, 1, 0, 1).write();                                            // 55
        emit(c, OpCode::Return);                                                               // 64
        expectValid(*script);
    }
    {
        // T39: Generator ForNext leaves the value in place of the generator, or jumps without it.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 0));                          // 0: not a generator (not verified)
        OpGeneratorWriter(c, 1, GeneratorOperation::ForNext, 17).write(); // 5
        emit(c, OpCode::Pop);                                             // 11
        OpGotoWriter(c, 1, 0).write();                                    // 12
        emit(c, OpCode::Return);                                          // 17
        expectValid(*script);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 0));
        OpGeneratorWriter(c, 1, GeneratorOperation::ForNext, 11).write();
        emit(c, OpCode::Return); // 11: reached with 0 and 1 values
        expectInvalid(*script, "reached elsewhere with height", 5);
    }
    {
        // A target reached with another height.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 0));
        emit(c, OpCode::Constant, addInt(c, 3));
        emit(c, OpCode::Constant, addInt(c, 1));
        writeForRange(c, 0, 15);
        emit(c, OpCode::Return);
        expectInvalid(*script, "stack height 4 at offset 15, reached elsewhere with height 3", 15);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::LocalVariable, 0);
        emit(c, OpCode::Return);
        expectInvalid(*script, "stack slot 0 out of range (stack height 0)", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::LocalVariableSet, 1);
        emit(c, OpCode::Return);
        expectInvalid(*script, "stack slot 1 out of range", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::StackPop, 1);
        emit(c, OpCode::Return);
        expectInvalid(*script, "stack height 1 out of range (stack height 0)", 0);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::CloseUpvalues, -1);
        emit(c, OpCode::Return);
        expectInvalid(*script, "stack height -1 out of range", 0);
    }
}

TEST(BytecodeVerifierTests, theMaximumHeightOfEveryFunction)
{
    // T38: the room that the VM gives a frame, recorded in each function by the verifier.
    auto script = makeScript();
    auto& c = script->chunk();
    auto f = makeFunction("f", 3);
    emit(f->chunk(), OpCode::LocalVariable, 0);
    emit(f->chunk(), OpCode::Return);
    emit(c, OpCode::Constant, addInt(c, 1));
    emit(c, OpCode::Constant, addInt(c, 2));
    emitByte(c, OpCode::Binary, static_cast<ikibyte_t>(OpBinaryOperatorType::Plus));
    emit(c, OpCode::Closure, addFunction(c, f));
    emit(c, OpCode::Pop);
    emit(c, OpCode::Return);
    EXPECT_EQ(script->maxStackHeight(), Function::UNKNOWN_STACK_HEIGHT);
    EXPECT_EQ(f->maxStackHeight(), Function::UNKNOWN_STACK_HEIGHT);

    expectValid(*script);
    EXPECT_EQ(script->maxStackHeight(), 2);
    // Its parameters and the value read.
    EXPECT_EQ(f->maxStackHeight(), 4);
}

TEST(BytecodeVerifierTests, theHeightMustBeTheSameOnEveryPath)
{
    {
        // if without else that leaves a value on one path only.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1)); // 0
        emit(c, OpCode::GotoIfFalse, 15);        // 5: height 0 at 15
        emit(c, OpCode::Constant, addInt(c, 2)); // 10: height 1 at 15
        emit(c, OpCode::Return);                 // 15
        expectInvalid(*script, "stack height 1 at offset 15, reached elsewhere with height 0", 10);
    }
    {
        // A loop that pushes a value at every iteration.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1)); // 0
        emit(c, OpCode::Goto, 0);                // 5
        emit(c, OpCode::Return);                 // 10
        expectInvalid(*script, "stack height 1 at offset 0, reached elsewhere with height 0", 5);
    }
    {
        // Unreachable code is not interpreted: a Pop on an empty stack after a Return is fine.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Return);
        emit(c, OpCode::Pop);
        emit(c, OpCode::Return);
        expectValid(*script);
    }
}

TEST(BytecodeVerifierTests, functionsAndUpvalues)
{
    {
        // The parameters are the first slots of a function.
        auto script = makeScript();
        auto& c = script->chunk();
        auto f = makeFunction("f", 2);
        emit(f->chunk(), OpCode::LocalVariable, 1);
        emit(f->chunk(), OpCode::Return);
        emit(c, OpCode::Closure, addFunction(c, f));
        emit(c, OpCode::Pop);
        emit(c, OpCode::Return);
        expectValid(*script);

        emit(f->chunk(), OpCode::LocalVariable, 2);
        emit(f->chunk(), OpCode::Return);
        expectValid(*script); // after the first Return: unreachable

        auto g = makeFunction("g", 2);
        emit(g->chunk(), OpCode::LocalVariable, 2);
        emit(g->chunk(), OpCode::Return);
        auto script2 = makeScript();
        emit(script2->chunk(), OpCode::Closure, addFunction(script2->chunk(), g));
        emit(script2->chunk(), OpCode::Return);
        expectInvalid(*script2, "stack slot 2 out of range (stack height 2)", 0, "g");
    }
    {
        // A local captured by Closure must be on the stack.
        auto script = makeScript();
        auto& c = script->chunk();
        auto f = makeFunction("f", 0);
        std::ignore = f->addUpvalue(true, 1);
        emit(f->chunk(), OpCode::UpvalueVariable, 0);
        emit(f->chunk(), OpCode::Return);
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Closure, addFunction(c, f));
        emit(c, OpCode::Return);
        expectInvalid(*script, "the function 'f' captures the stack slot 1 (stack height 1)", 5);
    }
    {
        // An upvalue of the enclosing function: the script has none.
        auto script = makeScript();
        auto& c = script->chunk();
        auto f = makeFunction("f", 0);
        std::ignore = f->addUpvalue(false, 0);
        emit(f->chunk(), OpCode::Return);
        emit(c, OpCode::Closure, addFunction(c, f));
        emit(c, OpCode::Return);
        expectInvalid(*script, "the function 'f' captures the upvalue 0 (0 upvalues)", 0);
    }
    {
        // Every nested function is verified, called or not.
        auto script = makeScript();
        auto& c = script->chunk();
        auto f = makeFunction("f", 0);
        auto g = makeFunction("g", 0);
        emit(g->chunk(), OpCode::Pop);
        emit(g->chunk(), OpCode::Return);
        emit(f->chunk(), OpCode::Return);
        std::ignore = addFunction(f->chunk(), g);
        std::ignore = addFunction(c, f);
        emit(c, OpCode::Return);
        expectInvalid(*script, "Pop needs 1 value(s)", 0, "g");
    }
    {
        auto notAScript = makeFunction("main", 0);
        emit(notAScript->chunk(), OpCode::Return);
        expectInvalid(*notAScript, "the program is not a script", 0);
    }
}

TEST(BytecodeVerifierTests, theReaderReportsTheOffsetInTheFile)
{
    auto script = makeScript();
    auto& c = script->chunk();
    emit(c, OpCode::Constant, addInt(c, 1));
    emit(c, OpCode::Pop);
    emit(c, OpCode::Pop);
    emit(c, OpCode::Return);
    const auto file = BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script);

    // The code is the only place of the file with these bytes.
    const std::vector<std::byte> code(reinterpret_cast<const std::byte*>(c.code()),
                                      reinterpret_cast<const std::byte*>(c.code()) + c.codeSize());
    const auto codeStart =
        static_cast<std::size_t>(std::search(file.begin(), file.end(), code.begin(), code.end()) - file.begin());

    try {
        std::ignore = BytecodeReader().read(file);
        ADD_FAILURE() << "no error";
    } catch (const BytecodeFormatException& e) {
        EXPECT_EQ(e.message(), "invalid code in function 'main': Pop needs 1 value(s) on the stack, there are 0");
        EXPECT_EQ(e.offset(), codeStart + 6);
    }
}

// T44a: the format specification of a Format instruction is a string constant, valid.
TEST(BytecodeVerifierTests, format)
{
    const auto addString = [](Chunk& chunk, const RawString& text) {
        return chunk.writeConstant(createConstant(text, chunk.constantObjects(), IkiObjectType::RawString));
    };
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));     // 0: [1]
        emit(c, OpCode::Format, addString(c, ">8")); // 5: ["       1"]
        emit(c, OpCode::Return);                     // 10
        expectValid(*script);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Format, addInt(c, 8));
        emit(c, OpCode::Return);
        expectInvalid(*script, "Format refers to a constant that is not a string", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Format, addString(c, "zz"));
        emit(c, OpCode::Return);
        expectInvalid(*script, "Format: unexpected `z`", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Format, addString(c, ""));
        emit(c, OpCode::Return);
        expectInvalid(*script, "Format needs 1 value(s) on the stack", 0);
    }
}

// T31: the descriptor of an Enum instruction is a string constant with a valid descriptor.
TEST(BytecodeVerifierTests, enumOperations)
{
    const auto addString = [](Chunk& chunk, const RawString& text) {
        return chunk.writeConstant(createConstant(text, chunk.constantObjects(), IkiObjectType::RawString));
    };
    const auto emitEnum = [](Chunk& chunk, ikibyte_t operation, ikisize_t index) {
        chunk.write(OpCode::Enum, 0);
        chunk.write(operation, 0);
        chunk.write(index, 0);
    };
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));               // 0
        emitEnum(c, 0, addString(c, "Color\nRed=0\nGreen=1")); // 5
        emit(c, OpCode::Return);                               // 11
        expectValid(*script);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitEnum(c, 0, addString(c, "Color\nRed=0\nGreen=0"));
        emit(c, OpCode::Return);
        expectInvalid(*script, "Enum refers to a constant that is not an enum descriptor", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitEnum(c, 7, addString(c, "Color\nRed=0"));
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid enum operation 7", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emitEnum(c, 1, addString(c, "Color\nRed=0"));
        emit(c, OpCode::Return);
        expectInvalid(*script, "Enum needs 1 value(s) on the stack", 0);
    }
}

// T32: the type of a TypeTest instruction is a string constant with a valid signature.
TEST(BytecodeVerifierTests, typeTests)
{
    const auto addString = [](Chunk& chunk, const RawString& text) {
        return chunk.writeConstant(createConstant(text, chunk.constantObjects(), IkiObjectType::RawString));
    };
    const auto emitTest = [](Chunk& chunk, ikibyte_t operation, ikisize_t index) {
        chunk.write(OpCode::TypeTest, 0);
        chunk.write(operation, 0);
        chunk.write(index, 0);
    };
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));         // 0
        emitTest(c, 1, addString(c, "int|string|none")); // 5
        emit(c, OpCode::Return);                         // 11
        expectValid(*script);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitTest(c, 0, addString(c, "int|"));
        emit(c, OpCode::Return);
        expectInvalid(*script, "TypeTest refers to a constant that is not a type", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitTest(c, 9, addString(c, "int"));
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid type test operation 9", 5);
    }
}

// T42: the handlers of runtime errors, registered by TryBegin and removed by TryEnd, are part of the state of every
// instruction like the stack height.
TEST(BytecodeVerifierTests, handlersOfRuntimeErrors)
{
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::TryBegin, 11); // 0: the handler at 11, with the error on the stack
        emit(c, OpCode::TryEnd);       // 5
        emit(c, OpCode::Goto, 12);     // 6
        emit(c, OpCode::Pop);          // 11
        emit(c, OpCode::Return);       // 12
        expectValid(*script);
    }
    {
        // A function returns with its handlers removed.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::TryBegin, 6); // 0
        emit(c, OpCode::Return);      // 5
        emit(c, OpCode::Pop);         // 6
        emit(c, OpCode::Return);      // 7
        expectInvalid(*script, "Return with a handler of runtime errors still registered", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::TryEnd);
        emit(c, OpCode::Return);
        expectInvalid(*script, "TryEnd without a handler of runtime errors", 0);
    }
    {
        // The values below the height of TryBegin stay while the handler is registered.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1)); // 0
        emit(c, OpCode::TryBegin, 12);           // 5
        emit(c, OpCode::Pop);                    // 10
        emit(c, OpCode::TryEnd);                 // 11
        emit(c, OpCode::Return);                 // 12
        expectInvalid(*script, "stack height 0 below the height 1 of the handler of runtime errors", 10);
    }
    {
        // A StackPop below it too.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1)); // 0
        emit(c, OpCode::TryBegin, 16);           // 5
        emit(c, OpCode::StackPop, 0);            // 10
        emit(c, OpCode::TryEnd);                 // 15
        emit(c, OpCode::Return);                 // 16
        expectInvalid(*script, "below the height 1 of the handler", 10);
    }
    {
        // The handlers must be the same on every path.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1)); // 0
        emit(c, OpCode::GotoIfFalse, 15);        // 5: no handler at 15
        emit(c, OpCode::TryBegin, 17);           // 10: one handler at 15
        emit(c, OpCode::TryEnd);                 // 15
        emit(c, OpCode::Return);                 // 16
        emit(c, OpCode::Pop);                    // 17
        emit(c, OpCode::Return);                 // 18
        expectInvalid(*script, "1 handler(s) of runtime errors at offset 15, reached elsewhere with 0", 10);
    }
    {
        // The handler starts at the height of TryBegin plus the error, without the handler itself.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::TryBegin, 6); // 0
        emit(c, OpCode::TryEnd);      // 5
        emit(c, OpCode::TryEnd);      // 6: reached with height 1 (the handler) and 0 (from 5)
        emit(c, OpCode::Return);      // 7
        expectInvalid(*script, "stack height 0 at offset 6, reached elsewhere with height 1", 5);
    }
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::TryBegin, 3);
        emit(c, OpCode::TryEnd);
        emit(c, OpCode::Return);
        expectInvalid(*script, "jump to 3, not the start of an instruction", 0);
    }
}

TEST(BytecodeVerifierTests, errorOperations)
{
    {
        auto script = makeScript();
        auto& c = script->chunk();
        emitByte(c, OpCode::Error, 9);
        emit(c, OpCode::Return);
        expectInvalid(*script, "invalid error operation 9", 0);
    }
    {
        // New takes a message and a code.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitByte(c, OpCode::Error, static_cast<ikibyte_t>(ErrorOperation::New));
        emit(c, OpCode::Return);
        expectInvalid(*script, "Error needs 2 value(s) on the stack, there are 1", 5);
    }
    {
        // Check keeps the value and pushes a bool.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitByte(c, OpCode::Error, static_cast<ikibyte_t>(ErrorOperation::Check));
        emit(c, OpCode::Pop);
        emit(c, OpCode::Pop);
        emit(c, OpCode::Return);
        expectValid(*script);
    }
    {
        // Nothing follows a Panic: the code after it is not interpreted.
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 1));
        emitByte(c, OpCode::Error, static_cast<ikibyte_t>(ErrorOperation::Panic));
        emit(c, OpCode::Pop);
        emit(c, OpCode::Return);
        expectValid(*script);
    }
}

// T63: the calls that leave out arguments, and the prologue of the default values.
TEST(BytecodeVerifierTests, defaultValues)
{
    {
        // f(a, b = 2): `GotoIfArgument 1 end; Constant 2; LocalVariableSet 1; Pop; end: LocalVariable 1; Return`,
        // called as `f(1)`.
        auto script = makeScript();
        auto& c = script->chunk();
        auto f = makeFunction("f", 2);
        auto& fc = f->chunk();
        fc.write(OpCode::GotoIfArgument, 0);
        fc.write(static_cast<ikisize_t>(1), 0);
        fc.write(static_cast<ikisize_t>(20), 0);
        emit(fc, OpCode::Constant, addInt(fc, 2));
        emit(fc, OpCode::LocalVariableSet, 1);
        emit(fc, OpCode::Pop);
        emit(fc, OpCode::LocalVariable, 1);
        emit(fc, OpCode::Return);
        emit(c, OpCode::Closure, addFunction(c, f));
        emit(c, OpCode::Constant, addInt(c, 1));
        emit(c, OpCode::Constant, addInt(c, 0));
        c.write(OpCode::CallWithDefaults, 0);
        c.write(static_cast<ikisize_t>(2), 0);
        c.write(static_cast<ikisize_t>(0b10), 0);
        emit(c, OpCode::Return);
        expectValid(*script);
    }
    const auto call = [](ikisize_t argCount, ikisize_t defaults) {
        auto script = makeScript();
        auto& c = script->chunk();
        emit(c, OpCode::Constant, addInt(c, 0));

        for (ikisize_t i = 0; i < argCount; ++i) {
            emit(c, OpCode::Constant, addInt(c, 0));
        }

        c.write(OpCode::CallWithDefaults, 0);
        c.write(argCount, 0);
        c.write(defaults, 0);
        emit(c, OpCode::Return);
        return script;
    };
    expectInvalid(*call(2, 0), "invalid default values 0 for 2 argument(s)", 15);
    expectInvalid(*call(2, 0b100), "invalid default values 4 for 2 argument(s)", 15);
    expectInvalid(*call(-1, 1), "negative argument count", 5);
    const auto prologue = [](Function::Type type, ikisize_t arity, ikisize_t parameter) {
        auto function = std::make_shared<Function>(type, "main", Type(), arity);
        auto& c = function->chunk();
        c.write(OpCode::GotoIfArgument, 0);
        c.write(parameter, 0);
        c.write(static_cast<ikisize_t>(9), 0);
        emit(c, OpCode::Return);
        return function;
    };
    // Only in a function, for one of its first 32 parameters.
    expectInvalid(*prologue(Function::Type::Script, 0, 0), "invalid parameter 0", 0);
    auto script = makeScript();
    auto f = prologue(Function::Type::Function, 2, 2);
    std::ignore = addFunction(script->chunk(), f);
    emit(script->chunk(), OpCode::Return);
    expectInvalid(*script, "invalid parameter 2", 0, "main");
}
