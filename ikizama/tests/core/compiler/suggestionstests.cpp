#include <ikizama/core/compiler/suggestions.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::compiler;

TEST(SuggestionsTests, editDistance)
{
    EXPECT_EQ(editDistance("", ""), 0u);
    EXPECT_EQ(editDistance("count", ""), 5u);
    EXPECT_EQ(editDistance("count", "count"), 0u);
    EXPECT_EQ(editDistance("cout", "count"), 1u);    // insertion
    EXPECT_EQ(editDistance("valeus", "values"), 1u); // U18: two neighbours swapped are one edit
    EXPECT_EQ(editDistance("kitten", "sitting"), 3u);
}

TEST(SuggestionsTests, closestName)
{
    const std::vector<std::string> names{"count", "total", "values", "average", "x"};

    EXPECT_EQ(closestName("cout", names), "count");
    EXPECT_EQ(closestName("valeus", names), "values");
    EXPECT_EQ(closestName("avrage", names), "average");
    // At most one edit every three characters (at least one).
    EXPECT_EQ(closestName("y", names), "x");
    EXPECT_EQ(closestName("cnt", names), std::nullopt);
    EXPECT_EQ(closestName("nothing", names), std::nullopt);
    // The name itself is not a suggestion; on a tie the first candidate wins.
    EXPECT_EQ(closestName("count", {"count"}), std::nullopt);
    EXPECT_EQ(closestName("ab", {"ac", "ad"}), "ac");
}

// T66: a suggestion is certain when nothing else can have been meant: its fix is applied without asking.
TEST(SuggestionsTests, certainSuggestions)
{
    const std::vector<std::string> names{"count", "total", "index1", "average", "x"};
    const auto certain = [&names](const std::string& name) {
        const auto suggestion = closestSuggestion(name, names);
        return suggestion && suggestion->certain;
    };

    EXPECT_TRUE(certain("cuont"));
    EXPECT_TRUE(certain("Count"));
    EXPECT_TRUE(certain("averge"));
    // Too short, two edits, another number.
    EXPECT_FALSE(certain("y"));
    EXPECT_FALSE(certain("avrege"));
    EXPECT_FALSE(certain("index2"));
    // Two names as close as each other.
    EXPECT_FALSE(closestSuggestion("lines", {"liner", "lined"})->certain);
}
