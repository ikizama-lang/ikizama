#include <ikizama/core/common/chunk.h>
#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/opmapper.h>
#include <ikizama/core/common/opwriter.h>

#include <functional>
#include <set>
#include <string>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;

// The VM dispatch table (computed goto) and OP_CODE_SIZE are indexed by the opcode value: values must be
// contiguous and start from 0.
TEST(OpCodeTests, valuesAreContiguousFromZero)
{
    const auto values = magic_enum::enum_values<OpCode>();
    ASSERT_EQ(values.size(), OP_CODE_ENUM_SIZE);

    for (size_t i = 0; i < values.size(); ++i) {
        EXPECT_EQ(static_cast<size_t>(values[i]), i) << magic_enum::enum_name(values[i]);
    }
}

TEST(OpCodeTests, sizeTableMatchesMappers)
{
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Return)], sizeof(OpReturnMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Constant)], sizeof(OpConstantMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Unary)], sizeof(OpUnaryMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Binary)], sizeof(OpBinaryMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::LocalVariable)], sizeof(OpLocalVariableMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::LocalVariableSet)], sizeof(OpLocalVariableSetMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::StackPop)], sizeof(OpStackPopMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Goto)], sizeof(OpGotoMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::GotoIfFalse)], sizeof(OpGotoIfFalseMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Call)], sizeof(OpCallMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Closure)], sizeof(OpClosureMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::UpvalueVariable)], sizeof(OpUpvalueVariableMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::UpvalueVariableSet)], sizeof(OpUpvalueVariableSetMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Pop)], sizeof(OpPopMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::GotoIfFalseNoPop)], sizeof(OpGotoIfFalseNoPopMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::CloseUpvalues)], sizeof(OpCloseUpvaluesMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::NewInstance)], sizeof(OpNewInstanceMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::GetField)], sizeof(OpGetFieldMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::SetField)], sizeof(OpSetFieldMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::BindMethod)], sizeof(OpBindMethodMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::NewList)], sizeof(OpNewListMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::NewMap)], sizeof(OpNewMapMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Container)], sizeof(OpContainerMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Format)], sizeof(OpFormatMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Enum)], sizeof(OpEnumMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::TypeTest)], sizeof(OpTypeTestMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::CallWithDefaults)], sizeof(OpCallWithDefaultsMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::GotoIfArgument)], sizeof(OpGotoIfArgumentMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Tuple)], sizeof(OpTupleMapper));
    EXPECT_EQ(OP_CODE_SIZE[static_cast<size_t>(OpCode::Variant)], sizeof(OpVariantMapper));
}

TEST(OpCodeTests, everyInstructionStartsWithTheOpCodeByte)
{
    EXPECT_EQ(sizeof(OpCode), 1u);

    for (auto op : magic_enum::enum_values<OpCode>()) {
        EXPECT_GE(OP_CODE_SIZE[static_cast<size_t>(op)], 1u) << magic_enum::enum_name(op);
    }
}

// Each writer must emit exactly OP_CODE_SIZE bytes, starting with its opcode: the VM, the disassembler and
// the serializer all rely on it to advance the instruction pointer.
TEST(OpCodeTests, writersEmitOpCodeAndExactSize)
{
    using Writer = std::function<void(Chunk&)>;
    const std::vector<std::pair<OpCode, Writer>> writers = {
        {OpCode::Return,
         [](Chunk& c) {
             OpReturnWriter(c, 1).write();
         }},
        {OpCode::Constant,
         [](Chunk& c) {
             OpConstantWriter(c, 1, createConstant(42, c.constantObjects())).write();
         }},
        {OpCode::Unary,
         [](Chunk& c) {
             OpUnaryWriter(c, 1, OpUnaryOperatorType::Minus).write();
         }},
        {OpCode::Binary,
         [](Chunk& c) {
             OpBinaryWriter(c, 1, OpBinaryOperatorType::Plus).write();
         }},
        {OpCode::LocalVariable,
         [](Chunk& c) {
             OpLocalVariableWriter(c, 1, 3).write();
         }},
        {OpCode::LocalVariableSet,
         [](Chunk& c) {
             OpLocalVariableSetWriter(c, 1, 3).write();
         }},
        {OpCode::StackPop,
         [](Chunk& c) {
             OpStackPopWriter(c, 1, 2).write();
         }},
        {OpCode::Goto,
         [](Chunk& c) {
             OpGotoWriter(c, 1, 10).write();
         }},
        {OpCode::GotoIfFalse,
         [](Chunk& c) {
             OpGotoIfFalseWriter(c, 1, 10).write();
         }},
        {OpCode::Call,
         [](Chunk& c) {
             OpCallWriter(c, 1, 2).write();
         }},
        {OpCode::Closure,
         [](Chunk& c) {
             OpClosureWriter(c, 1, createConstant(42, c.constantObjects())).write();
         }},
        {OpCode::UpvalueVariable,
         [](Chunk& c) {
             OpUpvalueVariableWriter(c, 1, 0).write();
         }},
        {OpCode::UpvalueVariableSet,
         [](Chunk& c) {
             OpUpvalueVariableSetWriter(c, 1, 0).write();
         }},
        {OpCode::Pop,
         [](Chunk& c) {
             OpPopWriter(c, 1).write();
         }},
        {OpCode::GotoIfFalseNoPop,
         [](Chunk& c) {
             OpGotoIfFalseNoPopWriter(c, 1, 10).write();
         }},
        {OpCode::CloseUpvalues,
         [](Chunk& c) {
             OpCloseUpvaluesWriter(c, 1, 2).write();
         }},
        {OpCode::NewInstance,
         [](Chunk& c) {
             OpNewInstanceWriter(c, 1).write();
         }},
        {OpCode::NewClass,
         [](Chunk& c) {
             OpNewClassWriter(c, 1, createConstant()).write();
         }},
        {OpCode::Method,
         [](Chunk& c) {
             OpMethodWriter(c, 1, 2).write();
         }},
        {OpCode::GetField,
         [](Chunk& c) {
             OpGetFieldWriter(c, 1, 3).write();
         }},
        {OpCode::SetField,
         [](Chunk& c) {
             OpSetFieldWriter(c, 1, 3).write();
         }},
        {OpCode::BindMethod,
         [](Chunk& c) {
             OpBindMethodWriter(c, 1).write();
         }},
        {OpCode::NewList,
         [](Chunk& c) {
             OpNewListWriter(c, 1, 3).write();
         }},
        {OpCode::NewMap,
         [](Chunk& c) {
             OpNewMapWriter(c, 1, 3).write();
         }},
        {OpCode::Container,
         [](Chunk& c) {
             OpContainerWriter(c, 1, ContainerOperation::Push).write();
         }},
        {OpCode::Format,
         [](Chunk& c) {
             OpFormatWriter(c, 1, Variant(RawString(">8")).toConstant(c.constantObjects())).write();
         }},
        {OpCode::Enum,
         [](Chunk& c) {
             OpEnumWriter(c, 1, EnumOperation::Name, Variant(RawString("Color\nRed=0")).toConstant(c.constantObjects()))
                 .write();
         }},
        {OpCode::TypeTest,
         [](Chunk& c) {
             OpTypeTestWriter(c, 1, TypeTestOperation::Is, Variant(RawString("int")).toConstant(c.constantObjects()))
                 .write();
         }},
        {OpCode::TryBegin,
         [](Chunk& c) {
             OpTryBeginWriter(c, 1, 10).write();
         }},
        {OpCode::TryEnd,
         [](Chunk& c) {
             OpTryEndWriter(c, 1).write();
         }},
        {OpCode::Error,
         [](Chunk& c) {
             OpErrorWriter(c, 1, ErrorOperation::Check).write();
         }},
        {OpCode::CallWithDefaults,
         [](Chunk& c) {
             OpCallWithDefaultsWriter(c, 1, 3, 0b100).write();
         }},
        {OpCode::GotoIfArgument,
         [](Chunk& c) {
             OpGotoIfArgumentWriter(c, 1, 2, 10).write();
         }},
        {OpCode::Tuple,
         [](Chunk& c) {
             OpTupleWriter(c, 1, TupleOperation::New, 2).write();
         }},
        {OpCode::Variant,
         [](Chunk& c) {
             GarbageObjectsListType objects;
             OpVariantWriter(
                 c, 1, VariantOperation::New, 1, Variant(RawString("Shape\nEmpty\nCircle(1)")).toConstant(objects))
                 .write();
         }},
        {OpCode::Derive,
         [](Chunk& c) {
             OpDeriveWriter(c, 1, DeriveOperation::Equals, 2).write();
         }},
        {OpCode::Generator,
         [](Chunk& c) {
             OpGeneratorWriter(c, 1, GeneratorOperation::Yield, 7).write();
         }},
        {OpCode::Concat,
         [](Chunk& c) {
             OpConcatWriter(c, 1, 3).write();
         }},
        {OpCode::ForRange,
         [](Chunk& c) {
             OpForRangeWriter(c, 1, 2, 10).write();
         }},
        {OpCode::BinaryInt,
         [](Chunk& c) {
             OpTypedBinaryWriter(c, 1, OpCode::BinaryInt, OpBinaryOperatorType::Plus).write();
         }},
        {OpCode::BinaryReal,
         [](Chunk& c) {
             OpTypedBinaryWriter(c, 1, OpCode::BinaryReal, OpBinaryOperatorType::Slash).write();
         }},
        {OpCode::BinaryIntConstant,
         [](Chunk& c) {
             GarbageObjectsListType objects;
             OpTypedBinaryConstantWriter(
                 c, 1, OpCode::BinaryIntConstant, OpBinaryOperatorType::Star, createConstant(ikiint64_t{3}, objects))
                 .write();
         }},
        {OpCode::BinaryRealConstant,
         [](Chunk& c) {
             GarbageObjectsListType objects;
             OpTypedBinaryConstantWriter(c,
                                         1,
                                         OpCode::BinaryRealConstant,
                                         OpBinaryOperatorType::Minus,
                                         createConstant(ikireal64_t{0.5}, objects))
                 .write();
         }},
        {OpCode::UnaryInt,
         [](Chunk& c) {
             OpTypedUnaryWriter(c, 1, OpCode::UnaryInt, OpUnaryOperatorType::Tilde).write();
         }},
        {OpCode::UnaryReal,
         [](Chunk& c) {
             OpTypedUnaryWriter(c, 1, OpCode::UnaryReal, OpUnaryOperatorType::Minus).write();
         }},
        {OpCode::JumpIfNotInt,
         [](Chunk& c) {
             OpJumpIfNotWriter(c, 1, OpCode::JumpIfNotInt, OpBinaryOperatorType::Less, 10).write();
         }},
        {OpCode::JumpIfNotReal,
         [](Chunk& c) {
             OpJumpIfNotWriter(c, 1, OpCode::JumpIfNotReal, OpBinaryOperatorType::GreaterEqual, 10).write();
         }},
        {OpCode::LocalVariableStore,
         [](Chunk& c) {
             OpLocalVariableStoreWriter(c, 1, 2).write();
         }},
        {OpCode::IncrementLocal,
         [](Chunk& c) {
             OpIncrementLocalWriter(c, 1, 2, -1).write();
         }},
    };

    ASSERT_EQ(writers.size(), OP_CODE_ENUM_SIZE) << "a writer is missing from this test";

    for (const auto& [op, write] : writers) {
        Chunk chunk;
        write(chunk);
        ASSERT_GE(chunk.codeSize(), 1) << magic_enum::enum_name(op);
        EXPECT_EQ(chunk.code()[0], static_cast<ikibyte_t>(op)) << magic_enum::enum_name(op);
        EXPECT_EQ(chunk.codeSize(), OP_CODE_SIZE[static_cast<size_t>(op)]) << magic_enum::enum_name(op);
        EXPECT_EQ(chunk.linesSize() > 0, true) << magic_enum::enum_name(op);
    }
}

TEST(OpCodeTests, operatorNamesAreUniqueAndNotEmpty)
{
    std::set<std::string> unary;

    for (auto op : magic_enum::enum_values<OpUnaryOperatorType>()) {
        const std::string name = toString(op);
        EXPECT_FALSE(name.empty()) << magic_enum::enum_name(op);
        EXPECT_TRUE(unary.insert(name).second) << "duplicate unary operator name " << name;
    }

    std::set<std::string> binary;

    for (auto op : magic_enum::enum_values<OpBinaryOperatorType>()) {
        const std::string name = toString(op);
        EXPECT_FALSE(name.empty()) << magic_enum::enum_name(op);
        EXPECT_TRUE(binary.insert(name).second) << "duplicate binary operator name " << name;
    }
}
