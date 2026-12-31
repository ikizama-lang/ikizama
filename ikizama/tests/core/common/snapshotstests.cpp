// T44f: the names of the snapshots and the difference of two texts shown when a snapshot differs.

#include <ikizama/core/common/snapshots.h>

#include <gtest/gtest.h>

#include <string>

using namespace ikizama::core::common;

TEST(SnapshotsTests, names)
{
    EXPECT_TRUE(isValidSnapshotName("report"));
    EXPECT_TRUE(isValidSnapshotName("total_2024-01.v2"));
    EXPECT_FALSE(isValidSnapshotName(""));
    EXPECT_FALSE(isValidSnapshotName(".hidden"));
    EXPECT_FALSE(isValidSnapshotName("-option"));
    EXPECT_FALSE(isValidSnapshotName("a/b"));
    EXPECT_FALSE(isValidSnapshotName("..\\up"));
    EXPECT_FALSE(isValidSnapshotName("with space"));
    EXPECT_FALSE(isValidSnapshotName("日本"));
    EXPECT_TRUE(isValidSnapshotName(std::string(100, 'a')));
    EXPECT_FALSE(isValidSnapshotName(std::string(101, 'a')));
}

TEST(SnapshotsTests, equalTextsHaveNoDifference)
{
    EXPECT_EQ(lineDifference("", ""), "");
    EXPECT_EQ(lineDifference("a\nb", "a\nb"), "");
}

TEST(SnapshotsTests, changedLineWithContext)
{
    EXPECT_EQ(lineDifference("a\nb\nc\nd\ne\nf\ng", "a\nb\nc\nD\ne\nf\ng"),
              "  ...\n"
              "  b\n"
              "  c\n"
              "- d\n"
              "+ D\n"
              "  e\n"
              "  f\n"
              "  ...\n");
}

TEST(SnapshotsTests, addedAndRemovedLines)
{
    EXPECT_EQ(lineDifference("one\ntwo", "one\ntwo\nthree"), "  one\n  two\n+ three\n");
    EXPECT_EQ(lineDifference("one\ntwo\nthree", "two"), "- one\n  two\n- three\n");
    EXPECT_EQ(lineDifference("", "new"), "+ new\n");
    EXPECT_EQ(lineDifference("x\ny\nz", "y\nz\nx"), "- x\n  y\n  z\n+ x\n");
}

TEST(SnapshotsTests, twoChangesFarApart)
{
    std::string before;
    std::string after;

    for (int i = 0; i < 10; ++i) {
        before += std::to_string(i) + "\n";
        after += (i == 1 || i == 8 ? "changed " : "") + std::to_string(i) + "\n";
    }

    EXPECT_EQ(lineDifference(before, after),
              "  0\n- 1\n+ changed 1\n  2\n  3\n  ...\n  6\n  7\n- 8\n+ changed 8\n  9\n");
}

TEST(SnapshotsTests, onlyTheLastLineBreak)
{
    EXPECT_EQ(lineDifference("a\n", "a"), "- (a line break at the end)\n");
    EXPECT_EQ(lineDifference("a", "a\n"), "+ (a line break at the end)\n");
}
