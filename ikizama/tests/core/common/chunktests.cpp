#include <gtest/gtest.h>

#include <ikizama/core/common/chunk.h>

#include <ikizama/tests/global/printer.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::common;

class ChunkTests : public Test
{
};

TEST_F(ChunkTests, writeChunk)
{
    Chunk c;
    c.write(static_cast<ikibyte_t>(1), 42);
    c.write(static_cast<ikibyte_t>(2), 42);
    c.write(static_cast<ikibyte_t>(3), 42);
    c.write(static_cast<ikibyte_t>(4), 43);

    CodeBytes expectedCode = {1, 2, 3, 4};

    EXPECT_EQ(c.codeAsStdVector(), expectedCode);
}

TEST_F(ChunkTests, canBeCleared)
{
    Chunk c;
    c.write(static_cast<ikibyte_t>(1), 42);
    c.write(static_cast<ikibyte_t>(2), 42);
    c.write(static_cast<ikibyte_t>(3), 42);
    c.write(static_cast<ikibyte_t>(4), 43);

    c.clear();

    EXPECT_EQ(c.codeSize(), 0);
    EXPECT_EQ(c.constantsSize(), 0);
    EXPECT_EQ(c.linesSize(), 0);
}

TEST_F(ChunkTests, writeChunkLineWithRunLengthEncoding)
{
    Chunk c;
    c.write(static_cast<ikibyte_t>(1), 42);
    c.write(static_cast<ikibyte_t>(2), 42);
    c.write(static_cast<ikibyte_t>(3), 42);
    c.write(static_cast<ikibyte_t>(4), 43);
    c.write(static_cast<ikibyte_t>(5), 44);
    c.write(static_cast<ikibyte_t>(6), 44);

    CodeBytes expectedCode = {1, 2, 3, 4, 5, 6};
    std::vector<ikisize_t> expectedLines = {3, 42, 1, 43, 2, 44};

    EXPECT_EQ(c.codeAsStdVector(), expectedCode);
    EXPECT_EQ(c.linesAsStdVector(), expectedLines);
}

TEST_F(ChunkTests, codeCanBeIterated)
{
    Chunk c;
    c.write(static_cast<ikibyte_t>(1), 42);
    c.write(static_cast<ikibyte_t>(2), 42);
    c.write(static_cast<ikibyte_t>(3), 42);
    c.write(static_cast<ikibyte_t>(4), 43);
    c.write(static_cast<ikibyte_t>(5), 44);
    c.write(static_cast<ikibyte_t>(6), 44);

    CodeBytes expectedCode = {1, 2, 3, 4, 5, 6};

    CodeBytes code;

    for (auto it = c.cbegin(); it != c.cend(); ++it) {
        code.push_back(it.byte());
    }

    EXPECT_EQ(code, expectedCode);
}

TEST_F(ChunkTests, codeCanBeIteratedWithLineInfo)
{
    Chunk c;
    c.write(static_cast<ikibyte_t>(1), 42);
    c.write(static_cast<ikibyte_t>(2), 42);
    c.write(static_cast<ikibyte_t>(3), 42);
    c.write(static_cast<ikibyte_t>(4), 43);
    c.write(static_cast<ikibyte_t>(5), 44);
    c.write(static_cast<ikibyte_t>(6), 44);

    CodeBytes expectedCode = {1, 2, 3, 4, 5, 6};
    std::vector<ikisize_t> expectedLines = {42, 42, 42, 43, 44, 44};

    CodeBytes code;
    std::vector<ikisize_t> lines;

    for (auto it = c.clbegin(); it != c.clend(); ++it) {
        code.push_back(*it.byte());
        lines.push_back(it.line());
    }

    EXPECT_EQ(code, expectedCode);
    EXPECT_EQ(lines, expectedLines);
}
