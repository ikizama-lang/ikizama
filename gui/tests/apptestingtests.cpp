// U12: the tests of the applications: selectors, keys, images compared, the runner with its artifacts. What the tests
// written in Ikizama do is tested by the ones of apps/ (CTest gui_app_tests).
#include "items/item.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "render/imagefile.h"
#include "testing/appdriver.h"
#include "testing/imagecompare.h"
#include "testing/selector.h"
#include "testing/testrunner.h"

#include <ikizama/core/common/json.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

using gui::apptest::ImageTolerance;
using gui::apptest::RunnerOptions;
using gui::apptest::SearchedWindow;
using gui::apptest::Selector;
using Outcome = embed::TestResult::Outcome;

// A window with two cards, each with a title and a button (a rectangle with a text), and a hidden one.
class SelectorTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        FontCollection::Options options;
        options.systemFonts = false;
        m_fonts = std::make_unique<FontCollection>(options);
        m_scene = std::make_unique<Scene>(m_fonts.get());
        m_scene->setSize({400, 300});
        float y = 0;

        for (const char* name : {"first", "second", "gone"}) {
            auto card = std::make_shared<Rectangle>();
            card->setName(name);
            card->setWidth(200);
            card->setHeight(80);
            card->setY(y);
            card->setVisible(std::string(name) != "gone");
            card->appendChild(text(std::string("Card ") + name));
            auto button = std::make_shared<Rectangle>();
            button->setWidth(80);
            button->setHeight(30);
            button->setY(40);
            button->appendChild(text("Open"));
            card->appendChild(button);
            m_scene->root().appendChild(card);
            y += 100;
        }

        m_scene->updateLayout();
    }

    static std::shared_ptr<Text> text(const std::string& value)
    {
        auto item = std::make_shared<Text>();
        item->setText(value);
        return item;
    }

    // The items found, as `<type> <name> <text>` separated by commas, or what is wrong with the selector.
    std::string find(const std::string& selector)
    {
        std::string error;
        const auto parsed = Selector::parse(selector, error);

        if (!parsed) {
            return "invalid: " + error;
        }

        std::string result;

        for (const auto& found : parsed->find(windows())) {
            result += result.empty() ? "" : ", ";
            result += found.item->typeName();
            result += found.item->name().empty() ? "" : " #" + found.item->name();
            result += " '" + gui::apptest::textOf(*found.item) + "'";
        }

        return result.empty() ? "nothing: " + parsed->explainNothing(windows()) : result;
    }

    std::vector<SearchedWindow> windows()
    {
        return {{1, "Cards", m_scene.get()}};
    }

    std::unique_ptr<FontCollection> m_fonts;
    std::unique_ptr<Scene> m_scene;
};

Image image(int width, int height, std::uint8_t value)
{
    Image result;
    result.width = width;
    result.height = height;
    result.pixels.assign(std::size_t(width) * std::size_t(height) * 4, value);
    return result;
}

// A folder of the tests, empty.
std::filesystem::path emptyFolder(const std::string& name)
{
    const auto folder = std::filesystem::path(IKIZAMA_GUI_TEST_DIR) / "apptesting" / name;
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    return folder;
}

std::string write(const std::filesystem::path& file, const std::string& text)
{
    std::ofstream(file, std::ios::binary) << text;
    const auto name = file.generic_u8string();
    return {name.begin(), name.end()};
}

std::string read(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

ikizama::testing::FileReport run(const std::string& file, RunnerOptions options = {})
{
    options.input = file;
    options.colors = false;
    return gui::apptest::testFile(file, options);
}

std::string messageOf(const ikizama::testing::TestRun& run)
{
    return run.result.error ? run.result.error->message : "";
}

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

} // namespace

TEST_F(SelectorTests, TypesNamesAndTexts)
{
    EXPECT_EQ(find("#second"), "Rectangle #second 'Card second Open'");
    EXPECT_EQ(find("\"Open\""), "Text 'Open', Text 'Open'");
    EXPECT_EQ(find("Rectangle \"Open\""), "Rectangle 'Open', Rectangle 'Open'");
    EXPECT_EQ(find("text \"Card first\""), "Text 'Card first'");
    EXPECT_EQ(find("~\"card\""), "Text 'Card first', Text 'Card second'");
    EXPECT_EQ(find("Rectangle#first"), "Rectangle #first 'Card first Open'");
}

TEST_F(SelectorTests, StepsPositionsAndStates)
{
    EXPECT_EQ(find("#second >> \"Open\""), "Text 'Open'");
    EXPECT_EQ(find("#second > Text"), "Text 'Card second'");
    EXPECT_EQ(find("#second >> Text"), "Text 'Card second', Text 'Open'");
    EXPECT_EQ(find("Text:nth(3)"), "Text 'Card second'");
    EXPECT_EQ(find("Text:first"), "Text 'Card first'");
    EXPECT_EQ(find("Text:last"), "Text 'Open'");
    EXPECT_EQ(find("#gone:hidden"), "Rectangle #gone 'Card gone Open'");
    EXPECT_EQ(find("window \"Cards\" >> #first"), "Rectangle #first 'Card first Open'");
    const auto reference = std::to_string(m_scene->root().children().front()->reference());
    EXPECT_EQ(find("@" + reference), "Rectangle #first 'Card first Open'");
}

TEST_F(SelectorTests, NothingFoundTellsTheCandidates)
{
    EXPECT_TRUE(contains(find("#gone"), "hidden")) << find("#gone");
    EXPECT_TRUE(contains(find("\"Opne\""), "Text \"Open\"")) << find("\"Opne\"");
    EXPECT_TRUE(contains(find("#frist"), "Rectangle #first")) << find("#frist");
    EXPECT_TRUE(contains(find("Text:nth(9)"), "only 4 match")) << find("Text:nth(9)");
    EXPECT_TRUE(contains(find("window \"Crads\" >> Text"), "Cards")) << find("window \"Crads\" >> Text");
}

TEST_F(SelectorTests, Invalid)
{
    for (const char* selector :
         {"", "  ", "Text >", ">> Text", "\"open", "#", "Text:nth(0)", "Text:nth(x)", "@", "Text Text"}) {
        EXPECT_TRUE(find(selector).starts_with("invalid: ")) << selector << ": " << find(selector);
    }
}

TEST(AppDriverTests, KeyChords)
{
    const auto save = gui::apptest::parseKeyChord("Ctrl+Shift+S");
    ASSERT_TRUE(save);
    EXPECT_EQ(save->key, Key('s'));
    EXPECT_EQ(save->modifiers, modifiers::Control | modifiers::Shift);
    EXPECT_EQ(gui::apptest::parseKeyChord("Return")->key, keys::Return);
    EXPECT_EQ(gui::apptest::parseKeyChord("Ctrl++")->key, Key('+'));
    EXPECT_EQ(gui::apptest::parseKeyChord("a")->modifiers, modifiers::None);

    for (const char* text : {"", "Ctrl+", "Hyper+A", "Retrun", "ab"}) {
        EXPECT_FALSE(gui::apptest::parseKeyChord(text)) << text;
    }

    EXPECT_EQ(gui::apptest::parseModifiers("Alt+Meta"), modifiers::Alt | modifiers::Super);
    EXPECT_EQ(gui::apptest::parseModifiers(""), modifiers::None);
    EXPECT_FALSE(gui::apptest::parseModifiers("A"));
}

TEST(ImageCompareTests, Tolerance)
{
    const Image expected = image(100, 100, 100);
    Image actual = expected;
    EXPECT_TRUE(gui::apptest::compareImages(expected, actual).same);
    // Every pixel by a little, some by much.
    std::fill(actual.pixels.begin(), actual.pixels.end(), std::uint8_t(110));
    EXPECT_TRUE(gui::apptest::compareImages(expected, actual).same);

    for (std::size_t pixel = 0; pixel < 3; ++pixel) {
        actual.pixels[pixel * 4] = 255;
    }

    EXPECT_TRUE(gui::apptest::compareImages(expected, actual).same);

    for (std::size_t pixel = 0; pixel < 50; ++pixel) {
        actual.pixels[pixel * 4] = 255;
    }

    const auto comparison = gui::apptest::compareImages(expected, actual);
    EXPECT_FALSE(comparison.same);
    EXPECT_EQ(comparison.differentPixels, 50u);
    EXPECT_EQ(comparison.largestDifference, 155);
    const Image difference = gui::apptest::differenceImage(expected, actual);
    EXPECT_GT(difference.pixels[0], 200);
    EXPECT_LT(difference.pixels[1], 100);
    const auto sizes = gui::apptest::compareImages(expected, image(100, 90, 100));
    EXPECT_FALSE(sizes.same);
    EXPECT_TRUE(sizes.sizesDiffer);
}

TEST(TestRunnerTests, CommandLine)
{
    const auto parse = [](std::vector<const char*> arguments) {
        return gui::apptest::parseRunnerArguments(arguments);
    };
    const auto all = parse({"app.iki",
                            "--only",
                            "a::b",
                            "--only=c",
                            "--filter=x",
                            "--format",
                            "json",
                            "--bless",
                            "--scale=2",
                            "--no-gpu",
                            "--timeout",
                            "1.5",
                            "--lib-path=lib",
                            "--allow-env=HOME",
                            "--",
                            "one",
                            "--two"});
    EXPECT_EQ(all.error, "");
    EXPECT_EQ(all.options.input, "app.iki");
    EXPECT_EQ(all.options.selection.only, (std::vector<std::string>{"a::b", "c"}));
    EXPECT_EQ(all.options.selection.filter, "x");
    EXPECT_TRUE(all.options.json);
    EXPECT_TRUE(all.options.bless);
    EXPECT_FALSE(all.options.gpu);
    EXPECT_EQ(all.options.scale, 2.0f);
    EXPECT_EQ(all.options.timeout, std::chrono::milliseconds(1500));
    EXPECT_EQ(all.options.libraryPaths, std::vector<std::string>{"lib"});
    EXPECT_EQ(all.options.arguments, (std::vector<std::string>{"one", "--two"}));

    for (const auto& arguments : std::vector<std::vector<const char*>>{{},
                                                                       {"a", "b"},
                                                                       {"a", "--only"},
                                                                       {"a", "--only="},
                                                                       {"a", "--format=xml"},
                                                                       {"a", "--scale=100"},
                                                                       {"a", "--timeout=no"},
                                                                       {"a", "--frames=3"},
                                                                       {"a", "--allow-everything"},
                                                                       {"a", "--list=1"}}) {
        EXPECT_NE(parse(arguments).error, "");
    }
}

constexpr const char* App = R"(
import ui;
const window = ui::Window(title: "App", width: 120.0, height: 80.0);
const box = ui::Rectangle(name: "box", width: 60.0, height: 40.0, color: ui::color("COLOR"));
window.content.add(box);

#[test] fun picture() { ui::test::snapshot("box"); }
#[test] fun tree() { ui::test::snapshotTree("tree"); }
)";

std::string app(const std::string& color, const std::string& more = {})
{
    std::string text = App;
    text.replace(text.find("COLOR"), 5, color);
    return text + more;
}

TEST(TestRunnerTests, SnapshotsAndArtifacts)
{
    const auto folder = emptyFolder("snapshots");
    const auto failures = folder / "app.failures";
    const std::string file = write(folder / "app.iki", app("#ff0000"));

    // New snapshots fail, with what was drawn.
    auto report = run(file);
    ASSERT_EQ(report.runs.size(), 2u);

    if (!report.runs[0].notes.empty()) {
        GTEST_SKIP() << "no GPU device: " << report.runs[0].notes[0];
    }

    EXPECT_EQ(report.runs[0].result.outcome, Outcome::Failed);
    EXPECT_TRUE(contains(messageOf(report.runs[0]), "is new"));
    EXPECT_TRUE(contains(messageOf(report.runs[1]), "`ikizama-gui test --bless`"));
    EXPECT_TRUE(std::filesystem::exists(failures / "picture" / "box.actual.png"));

    // Written, then compared: the files of the failures go.
    RunnerOptions bless;
    bless.bless = true;
    report = run(file, bless);
    EXPECT_EQ(report.runs[0].result.writtenSnapshots, std::vector<std::string>{"box.png"});
    EXPECT_EQ(report.runs[1].result.writtenSnapshots, std::vector<std::string>{"tree"});
    EXPECT_FALSE(std::filesystem::exists(failures));
    report = run(file);
    EXPECT_EQ(report.runs[0].result.outcome, Outcome::Passed) << messageOf(report.runs[0]);
    EXPECT_EQ(report.runs[1].result.outcome, Outcome::Passed) << messageOf(report.runs[1]);
    EXPECT_TRUE(report.unusedSnapshots.empty());

    // Another color: the image differs, the tree does not.
    write(folder / "app.iki", app("#0000ff"));
    report = run(file);
    EXPECT_EQ(report.runs[0].result.outcome, Outcome::Failed);
    EXPECT_TRUE(contains(messageOf(report.runs[0]), "2400 pixels differ (by up to 255 of 255)"))
        << messageOf(report.runs[0]);
    EXPECT_EQ(report.runs[1].result.outcome, Outcome::Passed);

    for (const char* name : {"box.actual.png", "box.difference.png", "screenshot.png", "tree.txt"}) {
        const std::string shown = (failures / "picture" / name).generic_string();
        EXPECT_TRUE(std::filesystem::exists(shown)) << shown;
        EXPECT_NE(std::find(report.runs[0].artifacts.begin(), report.runs[0].artifacts.end(), shown),
                  report.runs[0].artifacts.end())
            << shown;
    }

    std::string error;
    const auto difference = readPng((failures / "picture" / "box.difference.png").string(), error);
    ASSERT_TRUE(difference) << error;
    EXPECT_EQ(difference->width, 120);
    EXPECT_GT(difference->pixels[0], 200);
    EXPECT_LT(difference->pixels[2], 100);

    // Another tree, with the lines that differ; a snapshot no test compares.
    write(folder / "app.iki", app("#ff0000", "box.width = 70.0;\n"));
    write(folder / "app.snapshots" / "old.png", "");
    report = run(file);
    EXPECT_TRUE(contains(messageOf(report.runs[1]), "- ") && contains(messageOf(report.runs[1]), "70x40"))
        << messageOf(report.runs[1]);
    EXPECT_EQ(report.unusedSnapshots, std::vector<std::string>{"old.png"});

    // At another scale the image has another size.
    write(folder / "app.iki", app("#ff0000"));
    RunnerOptions twice;
    twice.scale = 2;
    report = run(file, twice);
    EXPECT_TRUE(contains(messageOf(report.runs[0]), "240x160 pixels, not 120x80")) << messageOf(report.runs[0]);
}

// Everything but the pixels without a GPU.
TEST(TestRunnerTests, WithoutGpu)
{
    const auto folder = emptyFolder("nogpu");
    const std::string file = write(folder / "app.iki", app("#ff0000"));
    RunnerOptions options;
    options.gpu = false;
    options.bless = true;
    const auto report = run(file, options);
    ASSERT_EQ(report.runs.size(), 2u);
    EXPECT_EQ(report.runs[0].result.outcome, Outcome::Passed);
    ASSERT_EQ(report.runs[0].notes.size(), 1u);
    EXPECT_TRUE(contains(report.runs[0].notes[0], "not compared"));
    EXPECT_FALSE(std::filesystem::exists(folder / "app.snapshots" / "box.png"));
    EXPECT_EQ(read(folder / "app.snapshots" / "tree.txt"), "Item [0,0 120x80]\n  Rectangle #box [0,0 60x40]\n");
}

// Each test has its own application: what one does is not there in the next, alone or not.
TEST(TestRunnerTests, TestsAreIsolated)
{
    const auto folder = emptyFolder("isolated");
    const std::string file = write(folder / "app.iki", R"(
import ui;
import io;
var count = 0;
const window = ui::Window(title: "App", width: 120.0, height: 80.0);
io::println("top");
#[test] fun first() { count += 1; window.close(); assert(count == 1); }
#[test] fun second() { count += 1; assert(count == 1); io::println(ui::test::tree()); }
namespace more {
#[test] fun third() { assert(false, "no"); }
}
)");
    auto report = run(file);
    ASSERT_EQ(report.runs.size(), 3u);
    EXPECT_EQ(report.programOutput, "top\n");
    EXPECT_EQ(report.runs[0].result.outcome, Outcome::Passed) << messageOf(report.runs[0]);
    EXPECT_EQ(report.runs[1].result.outcome, Outcome::Passed) << messageOf(report.runs[1]);
    EXPECT_EQ(report.runs[1].output, "@1 Item [0,0 120x80]\n\n");
    EXPECT_TRUE(std::filesystem::exists(folder / "app.failures" / "more.third" / "tree.txt"));
    RunnerOptions only;
    only.selection.only = {"second"};
    report = run(file, only);
    ASSERT_EQ(report.runs.size(), 1u);
    EXPECT_EQ(report.skipped, 2u);
    EXPECT_EQ(report.runs[0].output, "@1 Item [0,0 120x80]\n\n");
}

TEST(TestRunnerTests, ProgramsThatFail)
{
    const auto folder = emptyFolder("failing");
    RunnerOptions options;
    options.timeout = std::chrono::milliseconds(300);
    // A test, a handler and a top level that never end.
    auto report =
        run(write(folder / "loop.iki", "#[test] fun loop() { while (true) {} }\n#[test] fun next() {}\n"), options);
    ASSERT_EQ(report.runs.size(), 2u);
    EXPECT_EQ(report.runs[0].result.outcome, Outcome::Error);
    EXPECT_TRUE(contains(messageOf(report.runs[0]), "did not finish in 0.3 s")) << messageOf(report.runs[0]);
    EXPECT_EQ(report.runs[1].result.outcome, Outcome::Passed);
    report = run(write(folder / "handler.iki", R"(
import ui;
const window = ui::Window();
ui::every(20, fun () { while (true) {} });
#[test] fun waits() { ui::test::advance(1000); }
)"),
                 options);
    ASSERT_EQ(report.runs.size(), 1u);
    EXPECT_TRUE(contains(messageOf(report.runs[0]), "did not finish in 0.3 s")) << messageOf(report.runs[0]);
    report = run(write(folder / "top.iki", "while (true) {}\n#[test] fun never() {}\n"), options);
    EXPECT_TRUE(report.runs.empty());
    ASSERT_TRUE(report.error);
    EXPECT_TRUE(contains(report.error->message, "did not finish in 0.3 s")) << report.error->message;

    // The top level that fails or does not compile, the program that ends by itself.
    report = run(write(folder / "error.iki", "const xs : list<int> = [];\nxs[1];\n#[test] fun never() {}\n"));
    EXPECT_TRUE(report.runs.empty());
    ASSERT_TRUE(report.error);
    EXPECT_EQ(report.error->code, "E0509");
    report = run(write(folder / "syntax.iki", "#[test] fun ( {}\n"));
    EXPECT_TRUE(report.compileFailed);
    report = run(write(folder / "exit.iki", R"(
import os;
import ui;
const window = ui::Window();
ui::after(50, fun () { os::exit(4); });
#[test] fun ends() { ui::test::advance(100); }
)"));
    ASSERT_EQ(report.runs.size(), 1u);
    EXPECT_TRUE(contains(messageOf(report.runs[0]), "os::exit(4)")) << messageOf(report.runs[0]);
    ASSERT_TRUE(report.runs[0].result.error);
    EXPECT_EQ(report.runs[0].result.error->code, "U0008");

    // Out of the tests, ui::test says where it works; and a handler cannot drive the application.
    report = run(write(folder / "nested.iki", R"(
import ui;
const window = ui::Window();
ui::after(20, fun () { ui::test::advance(100); });
#[test] fun nested() { ui::test::advance(100); }
)"));
    ASSERT_EQ(report.runs.size(), 1u);
    EXPECT_TRUE(contains(messageOf(report.runs[0]), "only in the test itself")) << messageOf(report.runs[0]);
}

} // namespace ikizama::gui::tests
