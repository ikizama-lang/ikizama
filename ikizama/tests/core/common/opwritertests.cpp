#include <gtest/gtest.h>

#include <ikizama/core/common/opwriter.h>

#include <ikizama/tests/global/printer.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::common;

class OpWriterTests : public Test
{
public:
    GarbageObjectsListType objects;

    void TearDown() override
    {
        clearGargabeObjectsList(objects);
    }
};

TEST_F(OpWriterTests, writeReturn)
{
    Chunk c;
    OpReturnWriter(c, 42).write();
    OpReturnWriter(c, 43).write();

    CodeBytes code = {static_cast<ikibyte_t>(OpCode::Return), static_cast<ikibyte_t>(OpCode::Return)};
    std::vector<ikisize_t> lines = {1, 42, 1, 43};

    EXPECT_EQ(c.codeAsStdVector(), code);
    EXPECT_EQ(c.linesAsStdVector(), lines);
    EXPECT_EQ(c.constantsSize(), 0);
}

TEST_F(OpWriterTests, writeConstant)
{
    Chunk c;
    Constant constant0 = Variant(static_cast<ikiint64_t>(7893498)).toConstant(objects);
    Constant constant1 = Variant(static_cast<ikiint64_t>(908345290842309)).toConstant(objects);
    OpConstantWriter(c, 42, constant0).write();
    OpConstantWriter(c, 43, constant1).write();

    CodeBytes code = {static_cast<ikibyte_t>(OpCode::Constant),
                      0x00,
                      0x00,
                      0x00,
                      0x00,
                      static_cast<ikibyte_t>(OpCode::Constant),
                      0x01,
                      0x00,
                      0x00,
                      0x00};
    std::vector<ikisize_t> lines = {5, 42, 5, 43};
    std::vector<Constant> constants = {constant0, constant1};

    EXPECT_EQ(c.codeAsStdVector(), code);
    EXPECT_EQ(c.linesAsStdVector(), lines);
    EXPECT_EQ(c.constantsAsStdVector(), constants);
}
