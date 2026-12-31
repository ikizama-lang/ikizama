#include <ikizama/core/compiler/compileroptions.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::compiler;

TEST(CompilerOptionsTests, defaults)
{
    // T17: every warning is on (W0007 since T36).
    const CompilerOptions options;
    EXPECT_TRUE(options.isWarningEnabled("W0001"));
    EXPECT_TRUE(options.isWarningEnabled("W0006"));
    EXPECT_TRUE(options.isWarningEnabled("W0007"));
    EXPECT_FALSE(options.warningsAsErrors);
}

TEST(CompilerOptionsTests, flags)
{
    CompilerOptions options;
    EXPECT_TRUE(options.applyFlag("-A", "W0001"));
    EXPECT_FALSE(options.isWarningEnabled("W0001"));
    EXPECT_TRUE(options.applyFlag("-W", "W0001")); // the last flag wins
    EXPECT_TRUE(options.isWarningEnabled("W0001"));
    EXPECT_TRUE(options.applyFlag("-A", "W0007"));
    EXPECT_FALSE(options.isWarningEnabled("W0007"));
    EXPECT_TRUE(options.applyFlag("-W", "error"));
    EXPECT_TRUE(options.warningsAsErrors);

    EXPECT_FALSE(options.applyFlag("-W", "E0200"));
    EXPECT_FALSE(options.applyFlag("-X", "W0001"));
    EXPECT_FALSE(options.applyFlag("-A", "error"));
}
