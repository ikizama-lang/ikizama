// U02: the command line of the executables of the GUI.
#include "window/commandline.h"

#include <gtest/gtest.h>

#include <vector>

namespace ikizama::gui::tests {

namespace {

CommandLineResult parse(std::vector<const char*> arguments)
{
    return parseCommandLine(arguments);
}

} // namespace

TEST(CommandLineTests, Options)
{
    const auto result =
        parse({"--headless", "--frames", "3", "--scale", "1.5", "--size", "640x480", "--windows", "2", "--animate"});
    ASSERT_EQ(result.error, "");
    EXPECT_TRUE(result.options.headless);
    EXPECT_EQ(result.options.frames, 3u);
    EXPECT_EQ(result.options.scale, 1.5f);
    EXPECT_EQ(result.options.width, 640.0f);
    EXPECT_EQ(result.options.height, 480.0f);
    EXPECT_EQ(result.options.windows, 2);
    EXPECT_TRUE(result.options.animate);
    EXPECT_TRUE(result.options.arguments.empty());
}

TEST(CommandLineTests, Appearance)
{
    const auto result = parse({"--appearance", "dark compact #e11d48", "app.iki"});
    ASSERT_EQ(result.error, "");
    EXPECT_EQ(appearanceText(result.options.appearance), "dark compact #e11d48");
    EXPECT_EQ(parse({"--appearance=touch"}).options.appearance.density, Density::Touch);
    EXPECT_NE(parse({"--appearance", "darker"}).error.find("--appearance: `darker` is not an appearance"),
              std::string::npos);
    EXPECT_EQ(parse({"--appearance"}).error, "--appearance needs a value");
}

TEST(CommandLineTests, Demos)
{
    auto result = parse({});
    EXPECT_EQ(result.options.demo, "cards");
    EXPECT_FALSE(result.options.rightToLeft);
    result = parse({"--demo", "layout", "--rtl"});
    ASSERT_EQ(result.error, "");
    EXPECT_EQ(result.options.demo, "layout");
    EXPECT_TRUE(result.options.rightToLeft);
    EXPECT_EQ(parse({"--demo", "input"}).options.demo, "input");
    EXPECT_EQ(parse({"--demo", "other"}).error, "--demo needs cards, layout or input");
}

TEST(CommandLineTests, Arguments)
{
    auto result = parse({"--headless", "app.iki", "--frames", "x"});
    ASSERT_EQ(result.error, "");
    EXPECT_EQ(result.options.arguments, (std::vector<std::string>{"app.iki", "--frames", "x"}));
    // U21: the fonts of the system, only when they are asked.
    EXPECT_FALSE(parse({"--headless", "app.iki"}).options.systemFonts);
    EXPECT_TRUE(parse({"--headless", "--system-fonts", "app.iki"}).options.systemFonts);
    result = parse({"--", "--headless"});
    ASSERT_EQ(result.error, "");
    EXPECT_FALSE(result.options.headless);
    EXPECT_EQ(result.options.arguments, (std::vector<std::string>{"--headless"}));
}

// U11: the options of the runner.
TEST(CommandLineTests, RunnerOptions)
{
    auto result = parse({"--headless",
                         "--screenshot",
                         "shot.png",
                         "--dump-tree=properties",
                         "--lib-path=libs",
                         "--lib-path",
                         "more",
                         "--allow-read=data",
                         "--error-window",
                         "never",
                         "app.ikb",
                         "a"});
    ASSERT_EQ(result.error, "");
    EXPECT_EQ(result.options.screenshot, "shot.png");
    EXPECT_TRUE(result.options.dumpTree);
    EXPECT_TRUE(result.options.dumpTreeProperties);
    EXPECT_EQ(result.options.libraryPaths, (std::vector<std::string>{"libs", "more"}));
    EXPECT_FALSE(result.options.permissions.empty());
    EXPECT_EQ(result.options.errorWindow, CommandLine::ErrorWindow::Never);
    EXPECT_EQ(result.options.arguments, (std::vector<std::string>{"app.ikb", "a"}));
    result = parse({"--dump-tree", "--dap", "--version", "-h", "--write-natives", "ui.json", "--frames=2"});
    ASSERT_EQ(result.error, "");
    EXPECT_TRUE(result.options.dumpTree);
    EXPECT_FALSE(result.options.dumpTreeProperties);
    EXPECT_TRUE(result.options.dap);
    EXPECT_TRUE(result.options.version);
    EXPECT_TRUE(result.options.help);
    EXPECT_EQ(result.options.writeNatives, "ui.json");
    EXPECT_EQ(result.options.frames, 2u);
    EXPECT_TRUE(parse({}).options.permissions.empty());
}

// U37: the options of the profile, those of the VM.
TEST(CommandLineTests, ProfileOptions)
{
    auto result =
        parse({"--profile", "a.cpuprofile", "--profile-memory=a.heapprofile", "--profile-live", "a.live", "a.iki"});
    ASSERT_EQ(result.error, "");
    EXPECT_EQ(result.options.profile.file, "a.cpuprofile");
    EXPECT_EQ(result.options.profile.memoryFile, "a.heapprofile");
    EXPECT_EQ(result.options.profile.liveFile, "a.live");
    EXPECT_EQ(result.options.arguments, (std::vector<std::string>{"a.iki"}));
    EXPECT_FALSE(parse({"a.iki", "--profile", "a"}).options.profile.enabled());
    EXPECT_EQ(parse({"--profile"}).error, "missing value after --profile");
    EXPECT_EQ(parse({"--profile-calls", "a.iki"}).error, "the option --profile-calls needs --profile");
    EXPECT_EQ(parse({"--profile-all", "a.iki"}).error, "unknown option --profile-all");
    EXPECT_EQ(parse({"--profile", "a.cpuprofile", "--dap"}).error,
              "--profile records the run of a program: a program, without --dap or --preview");
}

TEST(CommandLineTests, Errors)
{
    EXPECT_EQ(parse({"--frames"}).error, "--frames needs a value");
    EXPECT_EQ(parse({"--frames", "0"}).error, "--frames needs a number of frames greater than 0");
    EXPECT_EQ(parse({"--frames", "2x"}).error, "--frames needs a number of frames greater than 0");
    EXPECT_EQ(parse({"--scale", "0.1"}).error, "--scale needs a number from 0.25 to 8");
    EXPECT_EQ(parse({"--size", "640"}).error, "--size needs a size like 800x600");
    EXPECT_EQ(parse({"--size", "0x10"}).error, "--size needs a size like 800x600");
    EXPECT_EQ(parse({"--windows", "17"}).error, "--windows needs a number from 1 to 16");
    EXPECT_EQ(parse({"--fullscreen"}).error, "unknown option --fullscreen");
    EXPECT_EQ(parse({"--screenshot", "a.png"}).error,
              "--screenshot needs --headless (the pixels of a window of the system are not read back)");
    EXPECT_EQ(parse({"--dump-tree=all"}).error, "--dump-tree takes only =properties");
    EXPECT_EQ(parse({"--error-window", "sometimes"}).error, "--error-window needs auto, always or never");
    EXPECT_EQ(parse({"--lib-path="}).error, "--lib-path needs a value");
    EXPECT_TRUE(parse({"--allow-everything"}).error.starts_with("unknown option --allow-everything"));
}

} // namespace ikizama::gui::tests
