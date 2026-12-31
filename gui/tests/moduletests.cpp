// U10: the module ui and the applications written in Ikizama: scripts run headless by the application (ScriptLogic),
// their trees checked with the textual dump, the input posted as the windows of the system would, the timers in
// virtual time; the declarations of the module for the tools; the pixels of the example of the counter.
#include "gputest.h"
#include "scriptrun.h"
#include "items/scene.h"
#include "items/treedump.h"
#include "module/scriptlogic.h"
#include "window/application.h"

#include <ikizama/core/common/nativedeclarations.h>

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace ikizama::gui::tests {

// The scripts and their trees.

TEST(ModuleTests, ScriptBuildsItsTree)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;

const window = ui::Window(title: "Tree", width: 200.0, height: 100.0);
const label = ui::Text("Hello", name: "label", fontSize: 20.0);
const box = ui::Rectangle(name: "box", color: ui::color("tomato"), width: 40.0, height: 20.0, radius: 4.0);
window.content.add(ui::Column(name: "column", spacing: 8.0, padding: 10.0, children: [label, box]));
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_EQ(run.tree(),
              "@1 Item [0,0 200x100]\n"
              "  @2 Column #column [0,0 68.2x72.2] spacing=8 padding=10\n"
              "    @3 Text #label \"Hello\" [10,10 48.2x24.2] size=20\n"
              "    @4 Rectangle #box [10,42.2 40x20] color=#ff6347 radius=4\n");
}

TEST(ModuleTests, CounterExampleCountsTheClicks)
{
    ScriptOptions script;
    script.path = example("counter.iki");
    ScriptRun run(std::move(script));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_EQ(
        run.tree(),
        "@1 Item [0,0 360x240]\n"
        "  @2 Column [36,56.12 288x127.76] spacing=16 alignment=center anchors=centerIn:parent\n"
        "    @3 Text \"0\" [161.12,56.12 37.76x67.76] color=#111827 size=56 weight=700\n"
        "    @4 Row [36,139.88 288x44] spacing=12\n"
        "      @5 Rectangle [36,139.88 88x44] color=#4f46e5 radius=10\n"
        "        @6 Text \"−\" [72.6,148.57 14.8x26.62] color=#ffffff size=22 weight=600 anchors=centerIn:parent\n"
        "        @7 MouseArea [36,139.88 88x44] cursor=pointing-hand hoverEnabled=true anchors=fill:parent\n"
        "      @8 Rectangle [136,139.88 88x44] color=#4f46e5 radius=10\n"
        "        @9 Text \"Reset\" [150.03,148.57 59.94x26.62] color=#ffffff size=22 weight=600 "
        "anchors=centerIn:parent\n"
        "        @10 MouseArea [136,139.88 88x44] cursor=pointing-hand hoverEnabled=true anchors=fill:parent\n"
        "      @11 Rectangle [236,139.88 88x44] color=#4f46e5 radius=10\n"
        "        @12 Text \"+\" [272.6,148.57 14.8x26.62] color=#ffffff size=22 weight=600 anchors=centerIn:parent\n"
        "        @13 MouseArea [236,139.88 88x44] cursor=pointing-hand hoverEnabled=true anchors=fill:parent\n");
    // + three times, − five times: −2, in red.
    for (int click = 0; click < 3; ++click) {
        run.click(280, 160);
    }

    EXPECT_NE(run.tree().find("@3 Text \"3\""), std::string::npos) << run.tree();

    for (int click = 0; click < 5; ++click) {
        run.click(80, 160);
    }

    std::string tree = run.tree();
    EXPECT_NE(tree.find("@3 Text \"-2\""), std::string::npos) << tree;
    EXPECT_NE(tree.find("color=#dc2626"), std::string::npos) << tree;
    // The button under the mouse is darker.
    EXPECT_NE(tree.find("@5 Rectangle [36,139.88 88x44] color=#4338ca"), std::string::npos) << tree;
    EXPECT_NE(tree.find("@11 Rectangle [236,139.88 88x44] color=#4f46e5"), std::string::npos) << tree;
    run.click(180, 160);
    tree = run.tree();
    EXPECT_NE(tree.find("@3 Text \"0\""), std::string::npos) << tree;
    EXPECT_NE(tree.find("color=#111827"), std::string::npos) << tree;
    EXPECT_NE(tree.find("@5 Rectangle [36,139.88 88x44] color=#4f46e5"), std::string::npos) << tree;
    EXPECT_EQ(run.application().cursor(run.firstWindow()), CursorShape::PointingHand);
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(ModuleTests, ScriptClassesExtendTheItems)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

// A component written in Ikizama: a badge with its count.
class Badge : ui::Rectangle {
    var count : int = 0;
    fun init(start : int) {
        super.init(color: ui::color("gold"), width: 60.0, height: 24.0, radius: 12.0);
        this.count = start;
        const label = ui::Text($"{start}", name: "count");
        label.anchors.centerInParent();
        this.add(label);
    }
    fun bump() {
        this.count += 1;
        const label = this.children[0];
        if (label is ui::Text) {
            label.text = $"{this.count}";
        }
    }
}

const window = ui::Window(width: 100.0, height: 50.0);
const badge = Badge(41);
window.content.add(badge);
badge.bump();
const first = window.content.children[0];
io::println($"{first === badge} {first is Badge} {badge.parent === window.content} {badge.width}");
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_EQ(run.output(), "true true true 60\n");
    EXPECT_NE(run.tree().find("@2 Badge [0,0 60x24] color=#ffd700 radius=12\n    @3 Text #count \"42\""),
              std::string::npos)
        << run.tree();
}

TEST(ModuleTests, ValuesEnumsAndViews)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;

// Colors.
const red = ui::color("red");
assert(red == ui::rgb(255, 0, 0), "a name");
assert(ui::color("#f00") == red, "the short form");
assert(ui::rgb(16711680) == red, "one integer");
assert(ui::hsl(0.0, 1.0, 0.5) == red, "hsl");
const translucent = ui::color("#ff000080");
assert(translucent.alpha > 0.5 && translucent.alpha < 0.51, "the alpha of #rrggbbaa");
assert(red.withAlpha(0.5) != red, "withAlpha");
assert(ui::color("transparent").alpha == 0.0, "transparent");
const tomato = ui::color("Tomato");
assert($"{tomato} {ui::oklch(1.0, 0.0, 0.0)} {ui::rgba(0, 0, 255, 0.5)}" == "#ff6347 #ffffff #0000ff80", $"{tomato}");

// Geometry.
assert(ui::Point(1.0, 2.0) == ui::Point(1.0, 2.0), "points");
assert(ui::Rect(0.0, 0.0, 10.0, 10.0).contains(ui::Point(5.0, 5.0)), "contains");
assert(!ui::Rect(0.0, 0.0, 10.0, 10.0).contains(ui::Point(10.0, 5.0)), "the right edge is out");
assert($"{ui::Rect(1.0, 2.0, 3.0, 4.5)} {ui::Size(3.0, 4.0)} {ui::Point(0.5, 1.0)}" == "1,2 3x4.5 3x4 (0.5, 1)", "printed");

// Items, their properties and their enums.
const window = ui::Window(width: 200.0, height: 100.0);
const a = ui::Rectangle(width: 50.0, height: 20.0);
const b = ui::Rectangle(width: 30.0, height: 30.0);
window.content.add(a);
window.content.add(b);
b.anchors.left = a.right;
b.anchors.leftMargin = 5.0;
assert(b.x == 55.0, $"anchored: {b.x}");
assert(b.anchors.left != none, "the anchor reads back");
b.anchors.clear();
b.anchors.fillParent(margins: 10.0);
assert(b.width == 180.0 && b.height == 80.0, $"filled: {b.width}x{b.height}");
assert(b.mapToItem(none, ui::Point(1.0, 1.0)) == ui::Point(11.0, 11.0), "mapped");
const text = ui::Text("x", font: ui::Font(size: 20.0, weight: 700));
assert(text.fontSize == 20.0 && text.fontWeight == 700, "the font");
text.alignment = ui::TextAlign::Center;
assert(text.alignment == ui::TextAlign::Center, "an enum");
window.content.remove(a);
assert(window.content.children.length() == 1 && a.parent == none, "removed");

// Layouts.
const left = ui::Rectangle(width: 20.0, height: 10.0);
const right = ui::Rectangle(width: 30.0, height: 10.0);
left.layout.fillWidth = true;
const row = ui::RowLayout(width: 200.0, spacing: 0.0, children: [left, right]);
window.content.add(row);
assert(left.width == 170.0, $"the layout: {left.width}");
ui::quit(7);
)ikizama"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 7) << joined(run.errors());
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
}

// The events, the handlers and their errors.

TEST(ModuleTests, ErrorOfAHandlerIsReportedAndTheApplicationGoesOn)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const window = ui::Window(width: 100.0, height: 100.0);
var clicks = 0;
const area = ui::MouseArea(width: 100.0, height: 100.0);
area.onClicked(fun (event) {
    clicks += 1;
    if (clicks == 1) {
        panic("the first click");
    }
    io::println($"click {clicks} at {event.x},{event.y}");
});
window.content.add(area);
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    run.click(10, 20);
    run.click(30, 40);
    EXPECT_TRUE(run.iterate());
    EXPECT_EQ(run.handlerErrors(), std::vector<std::string>{"the first click"});
    EXPECT_EQ(run.output(), "click 2 at 30,40\n");
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
}

TEST(ModuleTests, KeysGoToTheFocusItem)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const window = ui::Window(width: 100.0, height: 100.0);
const box = ui::Rectangle(width: 100.0, height: 100.0, focusPolicy: ui::FocusPolicy::Strong);
box.onKeyPressed(fun (event) {
    io::println($"{event.key == ui::Key::Return} {event.key == ui::Key::of("A")} {event.shift}");
});
window.content.add(box);
box.forceActiveFocus();
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    KeyInput key;
    key.key = keys::Return;
    run.application().postInput(run.firstWindow(), key);
    key.key = 'a';
    key.modifiers = modifiers::Shift;
    run.application().postInput(run.firstWindow(), key);
    run.iterate(3);
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_EQ(run.output(), "true false false\nfalse true true\n");
}

TEST(ModuleTests, TimersRunInVirtualTime)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const window = ui::Window(width: 10.0, height: 10.0);
var ticks = 0;
const every = ui::every(100, fun () {
    ticks += 1;
    io::println($"every {ticks}");
});
ui::after(250, fun () { io::println($"after: {every.running} {every.interval}"); });
ui::after(450, fun () {
    every.stop();
    io::println($"stopped: {every.running}");
});
ui::after(1000, fun () { ui::quit(ticks); });
)ikizama"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 4) << joined(run.errors());
    EXPECT_EQ(run.output(), "every 1\nevery 2\nafter: true 100\nevery 3\nevery 4\nstopped: false\n");
}

TEST(ModuleTests, RunHandlesTheEventsUntilQuit)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const window = ui::Window(width: 10.0, height: 10.0);
ui::after(100, fun () {
    io::println("timer");
    ui::quit(3);
});
ui::run();
io::println("after run");
)ikizama"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 3) << joined(run.errors());
    // The rest of the top level runs while the application ends.
    run.application().shutdown();
    EXPECT_EQ(run.output(), "timer\nafter run\n");
}

TEST(ModuleTests, ClosingTheLastWindowQuits)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const window = ui::Window(width: 10.0, height: 10.0);
ui::after(50, fun () {
    window.close();
    io::println($"open: {window.open}");
});
)ikizama"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 0) << joined(run.errors());
    EXPECT_EQ(run.output(), "open: false\n");
}

// U11: with the exit codes of the tools: 2 a runtime error, 1 a compile error, the code of os::exit.
TEST(ModuleTests, ErrorsOfTheTopLevelQuitWithTheirExitCodes)
{
    {
        ScriptRun run(ScriptRun::source("import ui;\nconst window = ui::Window();\npanic(\"broken\");\n"));
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.runToEnd(), 2);
        ASSERT_EQ(run.errors().size(), 1u);
        EXPECT_NE(run.errors()[0].find("broken"), std::string::npos) << run.errors()[0];
    }
    {
        ScriptRun run(ScriptRun::source("import ui;\nconst color = ui::color(\"nope\");\n"));
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.runToEnd(), 2);
        ASSERT_EQ(run.errors().size(), 1u);
        EXPECT_NE(run.errors()[0].find("E0505"), std::string::npos) << run.errors()[0];
    }
    {
        ScriptRun run(ScriptRun::source("import ui;\nconst width : int = ui::Window().width;\n"));
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.runToEnd(), 1);
        ASSERT_EQ(run.errors().size(), 1u);
        EXPECT_NE(run.errors()[0].find("E0"), std::string::npos) << run.errors()[0];
    }
    {
        ScriptRun run(ScriptRun::source("import ui;\nconst window = ui::Window(title: 1);\n"));
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.runToEnd(), 1);
        ASSERT_EQ(run.errors().size(), 1u);
        EXPECT_NE(run.errors()[0].find("E0300"), std::string::npos) << run.errors()[0];
    }
    {
        ScriptRun run(ScriptRun::source("import ui;\nimport os;\nconst _window = ui::Window();\nos::exit(7);\n"));
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.runToEnd(), 7);
        EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    }
}

// The items of the scripts and the collector.

TEST(ModuleTests, ItemsLeftByTheScriptAreCollected)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;

const window = ui::Window(width: 100.0, height: 100.0);
// A cycle: the item holds the handler, the handler holds the item.
fun addBox() {
    const box = ui::Rectangle(width: 50.0, height: 50.0);
    const area = ui::MouseArea(width: 50.0, height: 50.0);
    area.onClicked(fun (_event) { box.color = ui::color("red"); });
    box.add(area);
    window.content.add(box);
}
addBox();
ui::after(100, fun () { window.content.children[0].removeFromParent(); });
)ikizama"));
    std::mutex mutex;
    std::weak_ptr<Item> box;
    std::weak_ptr<Item> area;
    run.logic().onFrame = [&](VmThread& thread) {
        Scene* scene = thread.scene(run.logic().module().windows().front());
        std::lock_guard lock(mutex);

        if (box.expired() && !scene->root().children().empty()) {
            box = scene->root().children()[0];
            area = scene->root().children()[0]->children()[0];
        }
        else if (scene->root().children().empty()) {
            thread.vm().collectGarbage();
        }
    };
    ASSERT_TRUE(run.start());
    run.iterate(2);
    {
        std::lock_guard lock(mutex);
        ASSERT_FALSE(box.expired());
    }
    // Kept by the tree, though the script has no name for them.
    run.iterate(3);
    {
        std::lock_guard lock(mutex);
        EXPECT_FALSE(box.expired());
        EXPECT_FALSE(area.expired());
    }
    run.iterate(10);
    std::lock_guard lock(mutex);
    EXPECT_TRUE(box.expired());
    EXPECT_TRUE(area.expired());
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
}

// For the tools.

TEST(ModuleTests, DeclarationsCarryTheMetadata)
{
    ScriptLogic logic(ScriptOptions{});
    const std::string json = core::common::writeNativeDeclarations(logic.natives(), {"ui"});

    for (const char* expected : {"\"name\": \"Rectangle\"",
                                 "\"base\": \"ui::Item\"",
                                 "\"children\": \"ui::Item\"",
                                 "\"group\": \"Appearance\"",
                                 "\"minimum\": 0",
                                 "\"maximum\": 1",
                                 "\"step\": 0.05",
                                 "\"name\": \"Alignment\""}) {
        EXPECT_NE(json.find(expected), std::string::npos) << expected;
    }

    // Read back, the module is the same.
    core::common::NativeRegistry registry;
    core::common::readNativeDeclarations(json, registry, "ui.json");
    EXPECT_EQ(core::common::writeNativeDeclarations(registry, {"ui"}), json);
}

// The pixels.

TEST(ModuleTests, CounterExampleIsDrawn)
{
    ScriptOptions script;
    script.path = example("counter.iki");
    ScriptRun run(std::move(script), true, 2);
    ASSERT_TRUE(run.start());

    if (!run.application().hasGpu()) {
        GTEST_SKIP() << "no GPU device";
    }

    run.iterate(3);
    run.click(280, 160);
    run.click(280, 160);
    const Image image = run.application().readPixels(run.firstWindow());
    EXPECT_EQ(image.width, 720);
    EXPECT_EQ(image.height, 480);
    expectReference(image, "module/counter");
}

} // namespace ikizama::gui::tests
