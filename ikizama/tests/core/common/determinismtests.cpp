// T71: the state of a deterministic run and the instants of `--now`.

#include <ikizama/core/common/determinism.h>

#include <gtest/gtest.h>

#include <string>

using namespace ::ikizama::core::common;

TEST(DeterminismTests, instants)
{
    EXPECT_EQ(parseInstant("1970-01-01"), 0);
    EXPECT_EQ(parseInstant("2026-01-01T00:00:00Z"), DeterministicOptions::DEFAULT_NOW);
    EXPECT_EQ(parseInstant("1970-01-01T00:01Z"), 60'000);
    EXPECT_EQ(parseInstant("1970-01-01T00:00:01.250Z"), 1250);
    EXPECT_EQ(parseInstant("1970-01-01T02:00:00+02:00"), 0);
    EXPECT_EQ(parseInstant("1969-12-31T18:30:00-05:30"), 0);
    EXPECT_EQ(parseInstant("1969-12-31T23:59:59.999Z"), -1);
    EXPECT_EQ(parseInstant("2024-02-29"), 1'709'164'800'000);
    EXPECT_TRUE(parseInstant("0001-01-01").has_value());
    EXPECT_TRUE(parseInstant("9999-12-31T23:59:59.999Z").has_value());
}

TEST(DeterminismTests, textsThatAreNotInstants)
{
    for (const std::string text : {"",
                                   "now",
                                   "2026",
                                   "2026-1-1",
                                   "2026-02-29",
                                   "2026-13-01",
                                   "0000-01-01",
                                   "2026-01-01T",
                                   "2026-01-01T10",
                                   "2026-01-01T10:00",
                                   "2026-01-01T24:00Z",
                                   "2026-01-01T10:60Z",
                                   "2026-01-01T10:00:60Z",
                                   "2026-01-01T10:00:00.5Z",
                                   "2026-01-01 10:00:00Z",
                                   "2026-01-01T10:00:00Zx",
                                   "2026-01-01T10:00:00+1:00",
                                   "0001-01-01T00:00+01:00",
                                   "9999-12-31T23:30-01:00"}) {
        EXPECT_FALSE(parseInstant(text).has_value()) << text;
    }
}

TEST(DeterminismTests, timeMovesWithTheSteps)
{
    Determinism state({1000, 0});
    EXPECT_EQ(state.now(), std::chrono::seconds(1));
    EXPECT_EQ(state.elapsed(), std::chrono::seconds(0));

    for (int i = 0; i < 500; ++i) {
        state.step();
    }

    EXPECT_EQ(state.elapsed(), std::chrono::microseconds(500));
    EXPECT_EQ(state.now(), std::chrono::microseconds(1'000'500));
}

TEST(DeterminismTests, randomNumbersFromTheSeed)
{
    Determinism first({0, 7});
    Determinism second({0, 7});
    Determinism other({0, 8});
    const auto value = first.random();
    EXPECT_EQ(value, second.random());
    EXPECT_NE(value, other.random());

    // A copy goes on by itself.
    auto copy = first;
    EXPECT_EQ(first.random(), copy.random());
}
