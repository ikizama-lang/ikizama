// U15: the animations from Ikizama (module/animations.cpp), headless at virtual time (a frame every 1/60 s): an animation of a
// property of an item and its events, the value read while the render thread runs it, the groups, a color, a spring, the
// behaviors, the running property followed by a binding, the animations off (reduced motion) and the errors.
#include "scriptrun.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

std::string joinedLines(const std::vector<std::string>& lines)
{
    std::string text;

    for (const auto& line : lines) {
        text += line + "\n";
    }

    return text;
}

} // namespace

TEST(AnimationScriptTests, AnimationOfAProperty)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle(width: 20.0, height: 20.0);
window.content.add(box);
const slide = ui::NumberAnimation(target: box.properties.x, to: 100.0, duration: 500, curve: "linear");
slide.onStarted(() => println("started"));
slide.onFinished(() => println($"finished at {box.x}"));
slide.onStopped(() => println("stopped"));
println($"{slide.running} {slide.duration} {slide.curve} {slide.from}");
slide.start();
// Read while the render thread draws it: the value of now.
ui::after(250, fun () { println($"at 250: {box.x} {slide.running}"); });
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(45);
    EXPECT_EQ(run.output(), "false 500 linear none\nstarted\nat 250: 50 true\nfinished at 100\nstopped\n");
    EXPECT_TRUE(run.errors().empty()) << joinedLines(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joinedLines(run.handlerErrors());
}

TEST(AnimationScriptTests, GroupsColorsAndSprings)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle(width: 20.0, height: 20.0, color: ui::color("#000000"));
window.content.add(box);
const together : list<ui::Animation> = [
    ui::ColorAnimation(target: box.properties.color, to: ui::color("#ffffff"), duration: 100),
    ui::SpringAnimation(target: box.properties.height, to: 60.0, duration: 200, bounce: 0.2),
];
const parts : list<ui::Animation> = [
    ui::NumberAnimation(target: box.properties.width, to: 40.0, duration: 100),
    ui::PauseAnimation(duration: 100),
    ui::ParallelAnimation(animations: together),
];
const steps = ui::SequentialAnimation(animations: parts);
println($"{steps.animations.length()}");
steps.onFinished(() => println($"{box.width} {box.color} {box.height}"));
steps.start();
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(120);
    EXPECT_EQ(run.output(), "3\n40 #ffffff 60\n");
    EXPECT_TRUE(run.errors().empty()) << joinedLines(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joinedLines(run.handlerErrors());
    EXPECT_EQ(joinedLines(run.errors()), "");
}

TEST(AnimationScriptTests, BehaviorsAndBindings)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle(width: 20.0, height: 20.0);
window.content.add(box);
ui::behavior(box.properties.opacity, ui::Ease(200, "linear"));
const fade = ui::NumberAnimation(target: box.properties.x, to: 10.0, duration: 50);
const shown = ui::Property("");
// A binding that reads the state of an animation follows it.
shown.bind(() => if (fade.running) "running" else "stopped");
shown.onChanged((value) => println(value));
// The first frame is not animated; then a write animates.
ui::after(50, fun () { box.opacity = 0.0; fade.start(); });
ui::after(150, fun () { println($"{box.opacity}"); });
ui::after(400, fun () { println($"{box.opacity}"); });
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(20);
    EXPECT_EQ(run.output(), "running\nstopped\n0.5\n");
    run.iterate(20);
    EXPECT_EQ(run.output(), "running\nstopped\n0.5\n0\n");
    EXPECT_TRUE(run.errors().empty()) << joinedLines(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joinedLines(run.handlerErrors());
}

TEST(AnimationScriptTests, ReducedMotionEndsThemAtOnce)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle(width: 20.0, height: 20.0);
window.content.add(box);
ui::appearance().motion = ui::MotionPreference::Reduced;
println($"{ui::appearance().reducedMotion}");
ui::behavior(box.properties.x, ui::Spring());
const slide = ui::NumberAnimation(target: box.properties.y, to: 100.0, duration: 5000);
slide.onFinished(() => println($"finished at {box.y}"));
slide.start();
const turn = ui::NumberAnimation(target: box.properties.rotation, from: 10.0, to: 100.0, loops: ui::Animation::forever);
turn.start();
ui::after(50, fun () { box.x = 70.0; println($"{box.x} {turn.running} {box.rotation}"); });
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(10);
    EXPECT_EQ(run.output(), "true\nfinished at 100\n70 true 0\n");
    EXPECT_TRUE(run.handlerErrors().empty()) << joinedLines(run.handlerErrors());
}

TEST(AnimationScriptTests, Errors)
{
    ScriptRun curve(ScriptRun::source(R"ikizama(
import ui;
const motion = ui::Ease(100, "out-cubik");
)ikizama"));
    ASSERT_TRUE(curve.start());
    curve.runToEnd();
    EXPECT_NE(joinedLines(curve.errors())
                  .find("error[U0011]: no curve is named \"out-cubik\": did you mean "
                        "\"out-cubic\"?"),
              std::string::npos)
        << joinedLines(curve.errors());

    ScriptRun part(ScriptRun::source(R"ikizama(
import ui;
const window = ui::Window(width: 300.0, height: 200.0);
const box = ui::Rectangle();
window.content.add(box);
const first = ui::NumberAnimation(target: box.properties.x, to: 1.0);
const parts : list<ui::Animation> = [first];
const steps = ui::SequentialAnimation(animations: parts);
ui::after(10, fun () { first.start(); steps.stop(); });
)ikizama"));
    ASSERT_TRUE(part.start());
    part.iterate(5);
    EXPECT_EQ(part.handlerCodes(), std::vector<std::string>{"U0012"})
        << joinedLines(part.handlerErrors()) << joinedLines(part.errors());
}

// U24: the first value of the property is a binding, which has not run when the behavior is made.
TEST(AnimationScriptTests, BehaviorOfAPropertyThatStartsBound)
{
    ScriptOptions script = ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

component Main : ui::Window {
    property on : bool = false;
    property part : real = if (on) 1.0 else 0.0;
    behavior part: ui::Ease(100, "linear");
    onCompleted {
        ui::after(100, () => (on = true));
        ui::after(150, () => println(part > 0.0 && part < 1.0));
        ui::after(300, () => println(part));
    }
}
)ikizama");
    script.name = "test.ikui";
    ScriptRun run(std::move(script));
    ASSERT_TRUE(run.start());
    run.iterate(30);
    EXPECT_EQ(run.output(), "true\n1\n") << joinedLines(run.errors());
}

} // namespace ikizama::gui::tests
