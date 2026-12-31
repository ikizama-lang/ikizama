// U08: how the layouts share a length among their segments (items/layoutsolver.h), without items.
#include "items/layoutsolver.h"

#include <gtest/gtest.h>

#include <vector>

namespace ikizama::gui::tests {

namespace {

std::vector<float> sizesOf(std::vector<LayoutSegment> segments, float length)
{
    for (LayoutSegment& segment : segments) {
        normalize(segment);
    }

    std::vector<float> sizes(segments.size());
    distribute(segments, length, sizes);
    return sizes;
}

LayoutSegment fixed(float preferred, float minimum = 0)
{
    return {minimum, preferred, Unlimited, 0, false};
}

LayoutSegment filling(float preferred, float stretch = 0, float maximum = Unlimited, float minimum = 0)
{
    return {minimum, preferred, maximum, stretch, true};
}

} // namespace

TEST(LayoutSolverTests, PreferredSizesWhenTheyFit)
{
    EXPECT_EQ(sizesOf({fixed(40), fixed(60)}, 100), (std::vector<float>{40, 60}));
    // Nothing fills: the space left stays at the end.
    EXPECT_EQ(sizesOf({fixed(40), fixed(60)}, 300), (std::vector<float>{40, 60}));
    EXPECT_EQ(sizesOf({}, 100), (std::vector<float>{}));
}

TEST(LayoutSolverTests, FillingSegmentsShareWhatIsLeftByStretch)
{
    EXPECT_EQ(sizesOf({fixed(40), filling(10), filling(10)}, 160), (std::vector<float>{40, 60, 60}));
    // Stretch 0 counts as 1.
    EXPECT_EQ(sizesOf({filling(0, 2), filling(0)}, 90), (std::vector<float>{60, 30}));
    EXPECT_EQ(sizesOf({filling(0, 1), filling(0, 3)}, 100), (std::vector<float>{25, 75}));
}

TEST(LayoutSolverTests, AMaximumLeavesTheRestToTheOthers)
{
    EXPECT_EQ(sizesOf({filling(0, 0, 20), filling(0), filling(0)}, 100), (std::vector<float>{20, 40, 40}));
    // All capped: the rest stays at the end.
    EXPECT_EQ(sizesOf({filling(10, 0, 20), filling(10, 0, 30)}, 100), (std::vector<float>{20, 30}));
}

TEST(LayoutSolverTests, ShortSpaceShrinksTowardTheMinimums)
{
    // Preferred 100 + 50, minimums 50 + 0: 100 is half the way from the minimums (50) to the preferred sizes (150).
    EXPECT_EQ(sizesOf({fixed(100, 50), fixed(50)}, 100), (std::vector<float>{75, 25}));
    // Those that fill give way first: a fixed sidebar keeps its width while the content can shrink.
    EXPECT_EQ(sizesOf({fixed(190), filling(1400)}, 900), (std::vector<float>{190, 710}));
    EXPECT_EQ(sizesOf({fixed(100), filling(300, 0, Unlimited, 100), filling(200)}, 400),
              (std::vector<float>{100, 200, 100}));
    // Once they are at their minimums, the others shrink.
    EXPECT_EQ(sizesOf({fixed(100, 20), filling(100, 0, Unlimited, 40)}, 100), (std::vector<float>{60, 40}));
    // Below the minimums: the minimums (the layout overflows).
    EXPECT_EQ(sizesOf({fixed(100, 50), fixed(50, 20)}, 10), (std::vector<float>{50, 20}));
}

TEST(LayoutSolverTests, NormalizeMakesTheSegmentsConsistent)
{
    // The minimum wins over the maximum, the preferred size is between them.
    LayoutSegment segment{80, 10, 50, 0, true};
    normalize(segment);
    EXPECT_EQ(segment, (LayoutSegment{80, 80, 80, 0, true}));
    // A segment that does not fill keeps its preferred size as its maximum.
    segment = {0, 30, Unlimited, 2, false};
    normalize(segment);
    EXPECT_EQ(segment, (LayoutSegment{0, 30, 30, 2, false}));
    // Negative sizes and stretches are 0.
    segment = {-5, -3, Unlimited, -1, true};
    normalize(segment);
    EXPECT_EQ(segment, (LayoutSegment{0, 0, Unlimited, 0, true}));
}

TEST(LayoutSolverTests, SumsWithTheSpacing)
{
    const std::vector<LayoutSegment> segments{{10, 20, 30, 0, true}, {5, 5, 5, 0, false}};
    EXPECT_EQ(sumSegments(segments, 4), (LayoutSegment{19, 29, 39, 0, true}));
    const std::vector<LayoutSegment> unlimited{{0, 0, Unlimited, 0, true}, {0, 0, 0, 0, false}};
    EXPECT_EQ(sumSegments(unlimited, 0).maximum, Unlimited);
    EXPECT_EQ(sumSegments({}, 4), (LayoutSegment{0, 0, 0, 0, false}));
}

} // namespace ikizama::gui::tests
