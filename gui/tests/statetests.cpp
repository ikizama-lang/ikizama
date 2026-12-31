// U16: the states and the transitions (module/states.cpp, docs/states.md), headless at virtual time (a frame every 1/60 s):
// from a program and in the components: the values of a state and the ones that come back (values, bindings, the size of
// the content), the conditions and the state the program chooses, the transitions and their interruption, the states of a
// repeater that goes, the errors.
#include "scriptrun.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>

namespace ikizama::gui::tests {

namespace {

ScriptOptions component(std::string text)
{
    ScriptOptions options;
    options.source = std::move(text);
    options.name = "test.ikui";
    return options;
}

void expectNoErrors(ScriptRun& run)
{
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

} // namespace

TEST(StateTests, StatesOfAProgram)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle(x: 10.0, width: 20.0, height: 20.0);
const label = ui::Text(text: "hello");
window.content.add(box);
window.content.add(label);
const size = ui::Property(50.0);
const on = ui::Property(false);
label.properties.opacity.bind(() => size.value / 100.0);
const natural = label.width;
box.states = [
    ui::State("on", [
        ui::change(box.properties.x, 100.0),
        ui::change(label.properties.opacity, 1.0),
        ui::change(label.properties.width, () => size.value * 2.0),
    ], when: () => on.value),
    ui::State("wide", [ui::change(box.properties.width, 80.0), ui::change(label.properties.text, "wide")]),
];
box.properties.state.onChanged((name) => println($"-> '{name}'"));
fun show() { println($"{box.state}: {box.x} {box.width} {label.text} {label.opacity:.2} {label.width == natural}"); }
show();
// The state that the program chooses is there at once.
box.state = "wide";
show();
box.state = "";
show();
box.state = "wide";
on.value = true;
ui::after(20, fun () {
    show();
    // The binding of the state follows; the one of the item waits.
    size.value = 60.0;
});
ui::after(60, fun () { println($"{label.width} {label.opacity}"); on.value = false; });
ui::after(100, fun () {
    // The one chosen is still there under the condition.
    show();
    box.state = "";
    show();
    println(box.states.length());
});
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(12);
    EXPECT_EQ(run.output(),
              ": 10 20 hello 0.50 true\n"
              "wide: 10 80 wide 0.50 false\n"
              ": 10 20 hello 0.50 true\n"
              "-> 'on'\n"
              "on: 100 20 hello 1.00 false\n"
              "120 1\n"
              "-> 'wide'\n"
              "wide: 10 80 wide 0.60 false\n"
              ": 10 20 hello 0.60 true\n"
              "2\n"
              "-> ''\n");
    expectNoErrors(run);
    // The width of the text is again the one of its content, not a value.
    EXPECT_EQ(run.tree().find("width="), std::string::npos) << run.tree();
}

TEST(StateTests, TransitionsAndTheirInterruption)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle(x: 10.0, y: 5.0, width: 20.0, height: 20.0);
window.content.add(box);
box.states = [
    ui::State("a", [ui::change(box.properties.x, 110.0), ui::change(box.properties.y, 50.0)]),
    ui::State("b", [ui::change(box.properties.x, 210.0)]),
];
const slow = ui::Ease(200, "linear");
box.transitions = [
    ui::Transition("*", "*", [ui::animate(box.properties.x, slow)]),
    // The more precise one.
    ui::Transition("b", "a", [ui::animate(box.properties.x, ui::Ease(100, "linear"))]),
];
// Not animated: from the states given now.
fun show(what : string) { println($"{what}: '{box.state}' {box.x:.1} {box.y}"); }
ui::after(100, fun () { box.state = "a"; });
ui::after(200, fun () { show("half"); box.state = ""; });
ui::after(300, fun () { show("back"); box.state = "a"; });
ui::after(600, fun () { show("a"); box.state = ""; });
// From where it is, back again: its own value is still 10.
ui::after(900, fun () { show("own"); box.state = "b"; });
ui::after(1200, fun () { show("b"); box.state = "a"; });
ui::after(1250, fun () { show("quick"); });
ui::after(1400, fun () { show("a"); });
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(100);
    EXPECT_EQ(run.output(),
              "half: 'a' 60.0 50\n"
              "back: '' 35.0 5\n"
              "a: 'a' 110.0 50\n"
              "own: '' 10.0 5\n"
              "b: 'b' 210.0 5\n"
              "quick: 'a' 160.0 50\n"
              "a: 'a' 110.0 50\n");
    expectNoErrors(run);
}

TEST(StateTests, ASizeGoesBackToTheContentInATransition)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const label = ui::Text(text: "hello");
window.content.add(label);
const natural = label.width;
label.states = [ui::State("wide", [ui::change(label.properties.width, 200.0)])];
label.transitions = [ui::Transition("*", "*", [ui::animate(label.properties.width, ui::Ease(100, "linear"))])];
label.state = "wide";
ui::after(200, fun () { println(label.width); label.state = ""; });
ui::after(250, fun () { println(label.width > natural and label.width < 200.0); });
ui::after(400, fun () { println(label.width == natural); label.text = "a longer text"; println(label.width > natural); });
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(40);
    EXPECT_EQ(run.output(), "200\ntrue\ntrue\ntrue\n");
    expectNoErrors(run);
}

TEST(StateTests, StatesOfAComponent)
{
    ScriptRun run(component(R"ikizama(
import io;
import ui;
use io::println;

component Card : ui::Rectangle {
    property active : bool = false;
    property accent : ui::Color = ui::color("teal");
    property level : int = 1;

    width: 100.0;
    height: 40.0;
    color: ui::color("gray");
    opacity: if (active) 0.9 else 0.8;
    behavior opacity: ui::Ease(200, "linear");

    ui::Text { id: label; text: "card"; opacity: 0.5; }

    states {
        active when (active) {
            width: 200.0;
            color: accent;
            level: 2;
            label.text: $"level {level}";
            label.opacity: self.opacity;
        }
        wide { width: 300.0; }
    }
    transitions {
        * -> active { width: ui::Ease(100, "linear"); }
    }
    onStateChanged(name) { println($"state '{name}'"); }
}

export component Main : ui::Window {
    width: 400.0;
    height: 200.0;

    Card {
        id: card;
        states { mine when (narrow) { width: 50.0; } }
    }
    onCompleted {
        ui::after(100, fun () { card.active = true; });
        ui::after(150, fun () { println($"{card.width:.0} {card.level}"); card.accent = ui::color("red"); });
        ui::after(400, fun () { println($"{card.width} {card.color} {card.opacity:.2}"); card.width = 7.0; });
        ui::after(420, fun () { println($"{card.state} {card.width}"); narrow = true; });
        ui::after(440, fun () { println($"{card.state} {card.width} {card.color}"); narrow = false; });
        ui::after(460, fun () { card.active = false; });
        ui::after(480, fun () { println($"'{card.state}' {card.width} {card.level}"); });
    }
    property narrow : bool = false;
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(20);
    EXPECT_NE(run.tree().find("Card #card [0,0 200x40] state=active"), std::string::npos) << run.tree();
    EXPECT_NE(run.tree().find("#label \"level 2\""), std::string::npos) << run.tree();
    run.iterate(12);
    // A write of the program in the state holds until it leaves; the states of the instance come before.
    EXPECT_EQ(run.output(),
              "state 'active'\n133 2\n200 #ff0000 0.90\nactive 7\nstate 'mine'\nmine 50 #808080\nstate "
              "'active'\nstate ''\n'' 100 1\n")
        << run.tree();
    expectNoErrors(run);
}

TEST(StateTests, TheFirstStateIsNotAnimated)
{
    ScriptRun run(component(R"ikizama(
import ui;
export component Main : ui::Window {
    width: 200.0;
    height: 100.0;
    states { night when (this.width > 100.0) { color: ui::color("navy"); title: "Night"; } }
    ui::Rectangle {
        width: 10.0;
        height: 10.0;
        state: "far";
        states { far { x: 100.0; } }
        transitions { * -> * { x: ui::Ease(1000); } }
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    // The tree is the one at the start of the frame, before its bindings.
    run.iterate(2);
    EXPECT_NE(run.tree().find("Rectangle [100,0 10x10] state=far"), std::string::npos) << run.tree();
    expectNoErrors(run);
}

TEST(StateTests, StatesOfARepeaterGoWithItsObjects)
{
    ScriptRun run(component(R"ikizama(
import io;
import ui;

export component Main : ui::Window {
    property names : list<string> = ["a", "b"];
    property on : bool = true;

    width: 200.0;
    height: 100.0;
    ui::Text { id: heading; text: "title"; }
    ui::Column {
        for (name in names) ui::Text {
            id: row;
            text: name;
            opacity: if (on) 0.5 else 0.4;
            states {
                lit when (on) { row.opacity: 1.0; heading.text: name; }
            }
        }
    }
    onCompleted {
        ui::after(50, fun () { io::println(heading.text); names = ["a"]; });
        ui::after(100, fun () { io::println(heading.text); names = []; });
        ui::after(150, fun () { io::println(heading.text); names = ["c"]; });
        ui::after(200, fun () { io::println(heading.text); on = false; });
        ui::after(250, fun () { io::println(heading.text); });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(20);
    // Two groups change the title: the last one that entered shows, then the other, then its own value.
    EXPECT_EQ(run.output(), "b\na\ntitle\nc\ntitle\n");
    EXPECT_NE(run.tree().find("\"c\""), std::string::npos) << run.tree();
    EXPECT_NE(run.tree().find("opacity=0.4"), std::string::npos) << run.tree();
    expectNoErrors(run);
}

TEST(StateTests, ReducedMotion)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle(width: 20.0, height: 20.0);
window.content.add(box);
ui::appearance().motion = ui::MotionPreference::Reduced;
box.states = [ui::State("a", [ui::change(box.properties.x, 110.0)])];
box.transitions = [ui::Transition("*", "*", [ui::animate(box.properties.x, ui::Spring(500))])];
ui::after(50, fun () { box.state = "a"; io::println(box.x); box.state = ""; io::println(box.x); });
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(8);
    EXPECT_EQ(run.output(), "110\n0\n");
    expectNoErrors(run);
}

// A grouped property changes in a state, without a motion.
TEST(StateTests, GroupedPropertiesAndColors)
{
    ScriptRun run(component(R"ikizama(
import io;
import ui;
export component Main : ui::Window {
    property on : bool = false;
    property n : int = 0;
    width: 300.0;
    height: 200.0;
    ui::Rectangle {
        id: box;
        width: 50.0;
        height: 50.0;
        anchors.left: parent.left;
        anchors.leftMargin: 10.0;
        color: if (n > 0) ui::color("red") else ui::color("blue");
        states {
            a when (on) { anchors.leftMargin: 40.0; color: ui::color("lime"); radius: self.width / 5.0; }
        }
        transitions { * -> * { color: ui::Spring(200); } }
    }
    onCompleted {
        ui::after(50, fun () { on = true; });
        ui::after(100, fun () { io::println($"{box.color.toString() != "#00ff00"} {box.x}"); n = 1; });
        ui::after(600, fun () { io::println($"{box.color} {box.x} {box.radius}"); on = false; });
        ui::after(1200, fun () { io::println($"{box.color} {box.x} {box.radius}"); });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(80);
    EXPECT_EQ(run.output(), "true 40\n#00ff00 40 10\n#ff0000 10 0\n");
    expectNoErrors(run);
}

// A state that undoes its own condition is reported, not looped on.
TEST(StateTests, AStateThatDoesNotSettle)
{
    ScriptRun run(component(R"ikizama(
import ui;
export component Main : ui::Window {
    ui::Rectangle { id: box; width: 50.0; states { a when (self.width < 100.0) { width: 200.0; } } }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    ASSERT_FALSE(run.handlerErrors().empty());
    EXPECT_EQ(run.handlerCodes().front(), "U0002");
    EXPECT_NE(run.handlerErrors().front().find("box.state does not settle"), std::string::npos)
        << run.handlerErrors().front();
}

TEST(StateTests, Errors)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle();
window.content.add(box);
box.states = [
    ui::State("wide", [ui::change(box.properties.width, 80.0)]),
    ui::State("broken", [ui::change(box.properties.height, 9.0)], when: () => [true][1]),
];
box.transitions = [ui::Transition("*", "*", [ui::animate(box.properties.name, ui::Ease(1))])];
ui::after(20, fun () { box.state = "wdie"; });
ui::after(40, fun () { box.state = "wide"; });
// Before the first frame: when the states are entered.
const other = ui::Rectangle();
window.content.add(other);
other.state = "a";
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(8);
    const std::string codes = joined(run.handlerCodes());
    EXPECT_NE(codes.find("U0013"), std::string::npos) << codes;
    const std::string messages = joined(run.handlerErrors());
    EXPECT_NE(messages.find("no state is named \"wdie\": did you mean \"wide\"?"), std::string::npos) << messages;
    EXPECT_NE(messages.find("no state is named \"a\": `Rectangle"), std::string::npos) << messages;
    // The rest of the change of state goes on.
    EXPECT_NE(run.tree().find("80x0] state=wide"), std::string::npos) << run.tree();
}

} // namespace ikizama::gui::tests
