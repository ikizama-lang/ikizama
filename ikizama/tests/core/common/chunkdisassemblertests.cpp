#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/chunk.h>
#include <ikizama/core/common/chunkdisassembler.h>
#include <ikizama/core/common/opwriter.h>
#include <ikizama/tests/global/printer.h>

#include <gtest/gtest.h>

#include <limits>

using namespace ::testing;
using namespace ::ikizama::core::common;

class ChunkDisassemblerTests : public Test
{
public:
    GarbageObjectsListType objects;

    void TearDown() override
    {
        clearGargabeObjectsList(objects);
    }
};

TEST_F(ChunkDisassemblerTests, writeOffsetAndLine)
{
    Chunk c;
    OpReturnWriter(c, 42).write();
    OpReturnWriter(c, 42).write();
    OpReturnWriter(c, 42).write();
    OpReturnWriter(c, 43).write();

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000     42 Return\n";
    expected += "000001      | Return\n";
    expected += "000002      | Return\n";
    expected += "000003     43 Return\n";

    if (out != expected) {
        std::cout << out << std::endl;
        std::cout << expected << std::endl;
    }

    EXPECT_EQ(out, expected);
}

TEST_F(ChunkDisassemblerTests, writeOpConstant)
{
    Chunk c;
    OpConstantWriter(c, 40, Variant(static_cast<ikiint64_t>(1122335566)).toConstant(objects)).write();
    OpConstantWriter(
        c, 41, Variant(static_cast<ikiint64_t>(std::numeric_limits<ikiint64_t>::max())).toConstant(objects))
        .write();
    OpReturnWriter(c, 42).write();

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000     40 Constant            0 (1122335566)\n";
    expected += "000005     41 Constant            1 (9223372036854775807)\n";
    expected += "000010     42 Return\n";
    expected += "CONSTANTS:\n";
    expected += "000000  1122335566\n";
    expected += "000001  9223372036854775807\n";

    if (out != expected) {
        std::cout << out << std::endl;
        std::cout << expected << std::endl;
    }

    EXPECT_EQ(out, expected);
}

TEST_F(ChunkDisassemblerTests, writeOpUnary)
{
    Chunk c;
    OpConstantWriter(c, 40, Variant(static_cast<ikiint64_t>(1122335566)).toConstant(objects)).write();
    OpUnaryWriter(c, 40, OpUnaryOperatorType::Minus).write();
    OpReturnWriter(c, 41).write();

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000     40 Constant            0 (1122335566)\n";
    expected += "000005      | Unary               Minus\n";
    expected += "000007     41 Return\n";
    expected += "CONSTANTS:\n";
    expected += "000000  1122335566\n";

    if (out != expected) {
        std::cout << out << std::endl;
        std::cout << expected << std::endl;
    }

    EXPECT_EQ(out, expected);
}

TEST_F(ChunkDisassemblerTests, writeOpBinary)
{
    Chunk c;
    OpConstantWriter(c, 40, Variant(static_cast<ikiint64_t>(1122335566)).toConstant(objects)).write();
    OpBinaryWriter(c, 40, OpBinaryOperatorType::Plus).write();
    OpReturnWriter(c, 41).write();

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000     40 Constant            0 (1122335566)\n";
    expected += "000005      | Binary              Plus\n";
    expected += "000007     41 Return\n";
    expected += "CONSTANTS:\n";
    expected += "000000  1122335566\n";

    if (out != expected) {
        std::cout << out << std::endl;
        std::cout << expected << std::endl;
    }

    EXPECT_EQ(out, expected);
}

TEST_F(ChunkDisassemblerTests, writeOpLocalVariable)
{
    Chunk c;
    OpLocalVariableWriter(c, 40, 42).write();
    OpReturnWriter(c, 41).write();

    c.write(OpCode::LocalVariable, 42);
    c.write(static_cast<ikisize_t>(0), 42);

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000     40 LocalVariable       42\n";
    expected += "000005     41 Return\n";
    expected += "000006     42 LocalVariable       0\n";

    if (out != expected) {
        std::cout << out << std::endl;
        std::cout << expected << std::endl;
    }

    EXPECT_EQ(out, expected);
}

TEST_F(ChunkDisassemblerTests, writeOpLocalVariableSet)
{
    Chunk c;
    OpLocalVariableSetWriter(c, 40, 42).write();
    OpReturnWriter(c, 41).write();

    c.write(OpCode::LocalVariable, 42);
    c.write(static_cast<ikisize_t>(0), 42);

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000     40 LocalVariableSet    42\n";
    expected += "000005     41 Return\n";
    expected += "000006     42 LocalVariable       0\n";

    if (out != expected) {
        std::cout << out << std::endl;
        std::cout << expected << std::endl;
    }

    EXPECT_EQ(out, expected);
}

// T62.
TEST_F(ChunkDisassemblerTests, writeOpTuple)
{
    Chunk c;
    OpTupleWriter(c, 7, TupleOperation::New, 3).write();
    OpTupleWriter(c, 7, TupleOperation::Get, 1).write();

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000      7 Tuple               New 3\n";
    expected += "000006      | Tuple               Get 1\n";

    EXPECT_EQ(out, expected);
}

// T40.
TEST_F(ChunkDisassemblerTests, writeOpConcat)
{
    Chunk c;
    OpConcatWriter(c, 7, 4).write();

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    EXPECT_EQ(out, "000000      7 Concat              4\n");
}

// T64.
TEST_F(ChunkDisassemblerTests, writeOpVariant)
{
    Chunk c;
    const auto descriptor = Variant(RawString("geo::Shape\nEmpty\nCircle(1)")).toConstant(c.constantObjects());
    OpVariantWriter(c, 7, VariantOperation::New, 1, descriptor).write();
    OpVariantWriter(c, 7, VariantOperation::Name, 0, descriptor).write();

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000      7 Variant             New 1 0 (enum geo::Shape)\n";
    expected += "000010      | Variant             Name 0 1 (enum geo::Shape)\n";
    expected += "CONSTANTS:\n";
    expected += "000000  object@string@'geo::Shape\nEmpty\nCircle(1)'\n";
    expected += "000001  object@string@'geo::Shape\nEmpty\nCircle(1)'\n";

    EXPECT_EQ(out, expected);
}

// T63.
TEST_F(ChunkDisassemblerTests, writeOpCallWithDefaultsAndGotoIfArgument)
{
    Chunk c;
    OpCallWithDefaultsWriter(c, 40, 3, 0b1010).write();
    OpGotoIfArgumentWriter(c, 41, 2, 18).write();

    ChunkDisassembler d;
    auto out = d.visit(c).toString();

    RawString expected;
    expected += "000000     40 CallWithDefaults    args 3 defaults [1, 3]\n";
    expected += "000009     41 GotoIfArgument      parameter 2 18\n";

    EXPECT_EQ(out, expected);
}
