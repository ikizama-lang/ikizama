#include <gtest/gtest.h>

#include <ikizama/core/common/string.h>

using namespace ::testing;
using namespace ::ikizama::core::common;

class StringTests : public Test
{
};

TEST_F(StringTests, stringFormatOneArg)
{
    UnicodeString result0 =
        stringFormat("いろはにほへとちりぬるを {0} Kæmi ný öxi hér ykist þjófum nú bæði víl og ádrepa", {"42"});
    UnicodeString result1 =
        stringFormat("いろはにほへとちりぬるを {0} Kæmi ný öxi hér ykist þjófum nú bæði víl og ádrepa", {42});

    EXPECT_EQ(result0, "いろはにほへとちりぬるを 42 Kæmi ný öxi hér ykist þjófum nú bæði víl og ádrepa");
    EXPECT_EQ(result1, "いろはにほへとちりぬるを 42 Kæmi ný öxi hér ykist þjófum nú bæði víl og ádrepa");
}

TEST_F(StringTests, stringFormatMultiArgs)
{
    UnicodeString result = stringFormat(
        "イロハニホヘト チリヌルヲ ワカヨタレソ ツネナラム {0} чащах юга жил бы цитрус? Да, но фальшивый экземпляр! {1,number,#} Pijamalı hasta, yağız şoföre çabucak güvendi {2}",
        {"42", 43, 44.45});

    EXPECT_EQ(
        result,
        "イロハニホヘト チリヌルヲ ワカヨタレソ ツネナラム 42 чащах юга жил бы цитрус? Да, но фальшивый экземпляр! 43 Pijamalı hasta, yağız şoföre çabucak güvendi 44.45");
}
