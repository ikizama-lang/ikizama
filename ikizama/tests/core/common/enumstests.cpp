// T31: the descriptors of the enums (the constant of the Enum instruction).

#include <ikizama/core/common/enums.h>

#include <gtest/gtest.h>

using namespace ikizama::core::common;

TEST(EnumDescriptorTests, roundTrip)
{
    const EnumDescriptor descriptor{"geo::Color", {{"Red", 0}, {"Green", 5}, {"Blue", -3}}};
    EXPECT_EQ(descriptor.text(), "geo::Color\nRed=0\nGreen=5\nBlue=-3");
    const auto parsed = EnumDescriptor::parse(descriptor.text());
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->name, "geo::Color");
    EXPECT_EQ(parsed->members, descriptor.members);
    EXPECT_EQ(parsed->qualifiedName(5), "geo::Color::Green");
    EXPECT_EQ(parsed->memberName(-3), "Blue");
    EXPECT_EQ(parsed->memberName(7), "geo::Color(7)");
    EXPECT_EQ(parsed->memberOf(7), nullptr);
}

TEST(EnumDescriptorTests, invalidTexts)
{
    for (const char* text : {"",
                             "Color",
                             "Color\n",
                             "Color\n=1",
                             "Color\nRed=x",
                             "Color\nRed=1\nRed=2",
                             "Color\nRed=1\nGreen=1",
                             "\nRed=1",
                             "Color\nRed=99999999999999999999",
                             // T64: variants.
                             "Shape\nEmpty\nCircle=1",
                             "Shape\nCircle=1\nEmpty",
                             "Shape\nEmpty\nEmpty",
                             "Shape\nCircle(0)",
                             "Shape\nCircle(x)",
                             "Shape\nCircle(1",
                             "Shape\nCircle()",
                             "Shape\nRect{}",
                             "Shape\nRect{a,a}",
                             "Shape\nRect{a,}",
                             "Shape\nRect{a)",
                             "Shape\n1Circle",
                             "Shape\nCircle(256)"}) {
        EXPECT_FALSE(EnumDescriptor::parse(text)) << text;
    }
}

// T64: an enum with data.
TEST(EnumDescriptorTests, variants)
{
    EnumDescriptor descriptor{"geo::Shape", {}, "$1::geo::Shape", {}};
    descriptor.variants = {{"Empty", 0, {}}, {"Circle", 1, {}}, {"Rect", 2, {"width", "height"}}};
    EXPECT_EQ(descriptor.text(), "geo::Shape\n@$1::geo::Shape\nEmpty\nCircle(1)\nRect{width,height}");
    const auto parsed = EnumDescriptor::parse(descriptor.text());
    ASSERT_TRUE(parsed);
    EXPECT_TRUE(parsed->hasData());
    EXPECT_TRUE(parsed->members.empty());
    ASSERT_EQ(parsed->variants.size(), 3u);
    EXPECT_EQ(parsed->variants[0].name, "Empty");
    EXPECT_EQ(parsed->variants[0].fieldCount, 0u);
    EXPECT_EQ(parsed->variants[1].fieldCount, 1u);
    EXPECT_TRUE(parsed->variants[1].fieldNames.empty());
    EXPECT_EQ(parsed->variants[2].fieldCount, 2u);
    EXPECT_EQ(parsed->variants[2].fieldNames, (std::vector<RawString>{"width", "height"}));
    EXPECT_EQ(parsed->text(), descriptor.text());
}
