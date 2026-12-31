#include <ikizama/core/common/opmapper.h>
#include <ikizama/core/common/opwriter.h>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;

// T18: the layout of the instructions is the layout of the code in a .ikb file (docs/bytecode-format.md): an
// opcode byte and its operands, without padding, little-endian.
TEST(OpMapperTest, instructionSizesMatchTheSpecification)
{
    const std::pair<OpCode, int> sizes[] = {
        {OpCode::Return, 1},
        {OpCode::Constant, 5},
        {OpCode::Unary, 2},
        {OpCode::Binary, 2},
        {OpCode::LocalVariable, 5},
        {OpCode::LocalVariableSet, 5},
        {OpCode::StackPop, 5},
        {OpCode::Goto, 5},
        {OpCode::GotoIfFalse, 5},
        {OpCode::Call, 5},
        {OpCode::Closure, 5},
        {OpCode::UpvalueVariable, 5},
        {OpCode::UpvalueVariableSet, 5},
        {OpCode::Pop, 1},
        {OpCode::GotoIfFalseNoPop, 5},
        {OpCode::CloseUpvalues, 5},
        {OpCode::NewInstance, 1},
        {OpCode::GetField, 5},
        {OpCode::SetField, 5},
        {OpCode::BindMethod, 1},
        {OpCode::NewList, 5},
        {OpCode::NewMap, 5},
        {OpCode::Container, 2},
        {OpCode::Format, 5},
        {OpCode::Enum, 6},
        {OpCode::TypeTest, 6},
        {OpCode::TryBegin, 5},
        {OpCode::TryEnd, 1},
        {OpCode::Error, 2},
        {OpCode::NewClass, 5},
        {OpCode::Method, 5},
        {OpCode::CallWithDefaults, 9},
        {OpCode::GotoIfArgument, 9},
        {OpCode::Tuple, 6},
        {OpCode::Variant, 10},
        {OpCode::Derive, 6},
        {OpCode::Generator, 6},
        {OpCode::Concat, 5},
        {OpCode::ForRange, 9},
        {OpCode::BinaryInt, 2},
        {OpCode::BinaryReal, 2},
        {OpCode::BinaryIntConstant, 6},
        {OpCode::BinaryRealConstant, 6},
        {OpCode::UnaryInt, 2},
        {OpCode::UnaryReal, 2},
        {OpCode::JumpIfNotInt, 6},
        {OpCode::JumpIfNotReal, 6},
        {OpCode::LocalVariableStore, 5},
        {OpCode::IncrementLocal, 9},
    };
    ASSERT_EQ(std::size(sizes), static_cast<std::size_t>(OP_CODE_ENUM_SIZE));

    for (const auto& [op, size] : sizes) {
        EXPECT_EQ(OP_CODE_SIZE[static_cast<int>(op)], size) << magic_enum::enum_name(op);
    }
}

TEST(OpMapperTest, operandsAreLittleEndian)
{
    Chunk chunk;
    OpStackPopWriter(chunk, 1, 0x01020304).write();

    const auto& code = chunk.codeAsStdVector();
    ASSERT_EQ(code.size(), 5u);
    EXPECT_EQ(code[0], static_cast<ikibyte_t>(OpCode::StackPop));
    EXPECT_EQ(code[1], 0x04);
    EXPECT_EQ(code[2], 0x03);
    EXPECT_EQ(code[3], 0x02);
    EXPECT_EQ(code[4], 0x01);
}

TEST(OpMapperTest, readInstructionDecodesByValue)
{
    Chunk chunk;
    OpUnaryWriter(chunk, 1, OpUnaryOperatorType::Bang).write();
    OpBinaryWriter(chunk, 1, OpBinaryOperatorType::Less).write();
    OpConstantWriter(chunk, 1, createConstant(42, chunk.constantObjects())).write();
    OpGotoWriter(chunk, 1, -7).write();

    // Every instruction starts at an odd or even offset: decoding never relies on alignment.
    const auto* ip = chunk.code();
    const auto unary = readInstruction<OpUnaryMapper>(ip);
    EXPECT_EQ(unary.data.op, OpCode::Unary);
    EXPECT_EQ(unary.data.oper, OpUnaryOperatorType::Bang);
    ip += sizeof(OpUnaryMapper);

    const auto binary = readInstruction<OpBinaryMapper>(ip);
    EXPECT_EQ(binary.data.op, OpCode::Binary);
    EXPECT_EQ(binary.data.oper, OpBinaryOperatorType::Less);
    ip += sizeof(OpBinaryMapper);

    const auto constant = readInstruction<OpConstantMapper>(ip);
    EXPECT_EQ(constant.data.op, OpCode::Constant);
    // Copied first: gtest takes its arguments by reference, and a reference to an operand of a packed instruction
    // is misaligned (undefined behaviour, reported by UBSan).
    const ikisize_t index = constant.data.index;
    EXPECT_EQ(index, 0);
    ip += sizeof(OpConstantMapper);

    const auto jump = readInstruction<OpGotoMapper>(ip);
    EXPECT_EQ(jump.data.op, OpCode::Goto);
    const ikisize_t pc = jump.data.pc;
    EXPECT_EQ(pc, -7);
}
