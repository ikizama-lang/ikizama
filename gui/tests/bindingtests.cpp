// U14: properties, bindings and signals from Ikizama (docs/reactive.md, "From Ikizama"): scripts run headless whose
// bindings follow the properties they read (found at run time), the handlers of changes run at the end of the handler or
// of the frame that made them, ui::Signal with its connections, the errors of the bindings with their codes, the state
// of the input observed, the functions of the bindings and of the handlers kept by the collector while their item lives.
#include "scriptrun.h"

#include "reactive/graph.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <regex>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::tests {

namespace {

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

bool anyContains(const std::vector<std::string>& lines, const std::string& part)
{
    for (const auto& line : lines) {
        if (contains(line, part)) {
            return true;
        }
    }

    return false;
}

} // namespace

TEST(BindingTests, BindingsFollowWhatTheyRead)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const count = ui::Property(0, name: "count");
const label = ui::Text(name: "label");
label.properties.text.bind(() => $"Clicks: {count.get()}");
const bar = ui::Rectangle(name: "bar", height: 4.0);
// Through another binding: the label's width follows its text.
bar.properties.width.bind(() => label.width * 2.0);
const half = ui::Property(0.0);
half.bind(() => bar.width / 2.0);
window.content.add(label);
window.content.add(bar);
// A read brings the binding up to date at once.
println(label.text);
count.set(3);
println(label.text);
println($"{bar.width == label.width * 2.0} {half.get() == label.width}");
count.value += 1;
println($"{label.text} {count.bound} {label.properties.text.bound}");
ui::after(100, fun () { count.set(10); });
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(20);
    EXPECT_EQ(run.output(), "Clicks: 0\nClicks: 3\ntrue true\nClicks: 4 false true\n");
    const std::string tree = run.tree();
    EXPECT_TRUE(contains(tree, "@2 Text #label \"Clicks: 10\"")) << tree;
    EXPECT_TRUE(contains(tree, "bound=text")) << tree;
    EXPECT_TRUE(contains(tree, "@3 Rectangle #bar")) << tree;
    EXPECT_TRUE(contains(tree, "bound=width")) << tree;
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(BindingTests, WriteOfTheProgramBreaksTheBinding)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const source = ui::Rectangle(width: 5.0);
const target = ui::Rectangle();
target.properties.width.bind(() => source.width * 2.0);
println($"{target.width}");
target.width = 1.0;
source.width = 50.0;
println($"{target.width} {target.properties.width.bound}");
// Bound again, then unbound: the value stays.
target.properties.width.bind(() => source.width + 1.0);
println($"{target.width}");
target.properties.width.unbind();
source.width = 7.0;
println($"{target.width} {target.properties.width.bound}");
// A new binding replaces the old one.
const own = ui::Property(0);
own.bind(() => 1);
own.bind(() => 2);
println($"{own.get()}");
own.set(5);
println($"{own.get()} {own.bound}");
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    EXPECT_EQ(run.output(), "10\n1 false\n51\n51 false\n2\n5 false\n");
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(BindingTests, ChangesRunTheirHandlersAfterTheHandlerThatMadeThem)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

enum Mood { Calm, Angry }

const window = ui::Window(width: 200.0, height: 100.0);
const count = ui::Property(0);
const label = ui::Text();
label.properties.text.bind(() => $"{count.get()}");
label.properties.text.onChanged((text) => println($"text {text}"));
const connection = count.onChanged((value) => println($"count {value}"));
const area = ui::MouseArea(width: 200.0, height: 100.0);
area.onClicked(fun (_event) {
    count.set(count.get() + 1);
    count.set(count.get() + 1);
    println("clicked");
});
window.content.add(area);
// The value of an enum of the script keeps its enum.
const mood = ui::Property(Mood::Calm);
mood.onChanged((m) => println($"mood {m}"));
mood.set(Mood::Angry);
ui::after(500, fun () {
    connection.disconnect();
    println($"connected {connection.connected}");
    count.set(100);
});
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    run.click(100, 50);
    run.iterate(40);
    // The handlers of the changes run once, with the last value, when the click handler returns.
    EXPECT_EQ(run.output(), "mood Mood::Angry\nclicked\ncount 2\ntext 2\nconnected false\ntext 100\n");
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(BindingTests, SignalsCallTheirHandlersInOrder)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

enum Mood { Calm, Angry }

const moved = ui::Signal<(real, real)>();
moved.connect((p) => println($"first {p.0} {p.1}"));
const second = moved.connect((p) => println($"second {p.0 + p.1}"));
moved.emit((1.0, 2.0));
second.disconnect();
moved.emit((3.0, 4.0));
println($"{moved.connections} {second.connected}");

const done = ui::Signal<none>();
// A handler that disconnects the one after it: that one does not run.
var later : ui::Connection? = none;
done.connect(fun (_) {
    println("done");
    later?.disconnect();
});
later = done.connect((_) => println("never"));
done.emit(none);

const moods = ui::Signal<Mood>();
moods.connect((m) => println($"{m}"));
moods.emit(Mood::Angry);

// A failing handler is reported; the others run.
const failing = ui::Signal<int>();
failing.connect((n) => println($"{10 / n}"));
failing.connect((n) => println($"after {n}"));
failing.emit(0);
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    EXPECT_EQ(run.output(), "first 1 2\nsecond 3\nfirst 3 4\n1 false\ndone\nMood::Angry\nafter 0\n");
    ASSERT_EQ(run.handlerErrors().size(), 1u) << joined(run.handlerErrors());
    EXPECT_TRUE(contains(run.handlerErrors()[0], "division by 0")) << run.handlerErrors()[0];
}

TEST(BindingTests, ErrorsOfTheBindingsHaveTheirCodes)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 300.0, height: 200.0);
const a = ui::Rectangle(name: "a");
const b = ui::Rectangle(name: "b");
window.content.add(a);
window.content.add(b);
a.properties.width.bind(() => b.width + 1.0);
b.properties.width.bind(() => a.width + 1.0);
println($"{a.width + b.width}");

// A handler of changes that changes what it follows, again and again.
const count = ui::Property(0, name: "count");
count.onChanged((c) => count.set(c + 1));
count.set(1);

// The function of a binding fails: reported, the value stays.
const zero = ui::Property(0);
const label = ui::Text(text: "before");
label.properties.text.bind(() => $"{10 / zero.get()}");
println(label.text);

// A read-only property is followed, not bound nor written.
const text = ui::Text();
ui::after(50, fun () { text.properties.disabled.bind(() => true); });
ui::after(100, fun () { text.properties.hovered.set(true); });
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(20);
    EXPECT_EQ(run.output(), "3\nbefore\n");
    const auto errors = run.handlerErrors();
    EXPECT_TRUE(anyContains(errors, "binding loop: a.width -> b.width -> a.width")) << joined(errors);
    EXPECT_TRUE(anyContains(errors, "does not settle")) << joined(errors);
    EXPECT_TRUE(anyContains(errors, "division by 0")) << joined(errors);
    EXPECT_TRUE(anyContains(errors, "the property `disabled` of `ui::Item` is read-only: it cannot be bound"))
        << joined(errors);
    EXPECT_TRUE(anyContains(errors, "the property `hovered` of `ui::Item` is read-only: it cannot be written"))
        << joined(errors);
}

TEST(BindingTests, ErrorCodesOfTheGui)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;

const a = ui::Rectangle(name: "a");
const b = ui::Rectangle(name: "b");
a.properties.width.bind(() => b.width + 1.0);
b.properties.width.bind(() => a.width + 1.0);
const count = ui::Property(0, name: "count");
count.onChanged((c) => count.set(c + 1));
const window = ui::Window(width: 100.0, height: 100.0);
ui::after(10, fun () { ui::run(); });
ui::after(20, fun () { a.properties.disabled.bind(() => true); });
ui::after(30, fun () { ui::test::click("a"); });
ui::after(40, fun () {
    count.set(1);
    window.content.add(a);
});
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(10);
    auto codes = run.handlerCodes();
    std::sort(codes.begin(), codes.end());
    codes.erase(std::unique(codes.begin(), codes.end()), codes.end());
    EXPECT_EQ(codes, (std::vector<std::string>{"U0001", "U0002", "U0003", "U0004", "U0005"}))
        << joined(run.handlerErrors());
}

TEST(BindingTests, InputStateIsObserved)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 200.0, height: 100.0);
const area = ui::MouseArea(name: "area", width: 200.0, height: 50.0, hoverEnabled: true);
const state = ui::Text(name: "state", y: 60.0);
state.properties.text.bind(() => $"{if (area.pressed) "down" else "up"} {area.containsMouse} {area.mouseX}");
area.onPressed(fun (_event) { println($"pressed: {state.text}"); });
area.properties.pressed.onChanged((p) => println($"changed {p}"));
window.content.add(area);
window.content.add(state);
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    const WindowId window = run.firstWindow();
    PointerInput input;
    input.position = {40, 20};
    run.application().postInput(window, input);
    run.iterate(2);
    EXPECT_TRUE(contains(run.tree(), "Text #state \"up true 40\"")) << run.tree();
    input.kind = PointerInput::Kind::Press;
    input.button = buttons::Left;
    input.buttons = buttons::Left;
    run.application().postInput(window, input);
    run.iterate(2);
    EXPECT_TRUE(contains(run.tree(), "Text #state \"down true 40\"")) << run.tree();
    input.kind = PointerInput::Kind::Release;
    input.buttons = buttons::None;
    run.application().postInput(window, input);
    run.iterate(2);
    EXPECT_TRUE(contains(run.tree(), "Text #state \"up true 40\"")) << run.tree();
    // The handler of the press reads the binding up to date.
    EXPECT_EQ(run.output(), "pressed: down true 40\nchanged true\nchanged false\n");
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(BindingTests, FunctionsLiveWithTheirItems)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const window = ui::Window(width: 200.0, height: 100.0);
const count = ui::Property(0);
const changed = ui::Signal<int>();
// Items without names in the script: their bindings, handlers and connections live with them.
fun addLabel() {
    const label = ui::Text(name: "label");
    const area = ui::MouseArea(width: 200.0, height: 100.0);
    label.properties.text.bind(() => $"{count.get()} {area.width}");
    label.properties.text.onChanged((text) => changed.emit(text.length()));
    changed.connect(fun (n) { label.name = $"label{n}"; }, owner: label);
    label.add(area);
    window.content.add(label);
}
addLabel();
ui::every(20, fun () { count.set(count.get() + 1); });
ui::after(300, fun () {
    println($"connections {changed.connections}");
    window.content.children[0].removeFromParent();
});
ui::after(600, fun () { println($"connections {changed.connections}"); });
)ikizama"));
    std::mutex mutex;
    std::weak_ptr<Item> label;
    run.logic().onFrame = [&](VmThread& thread) {
        // A full collection at every frame: what is reachable only through the items stays.
        thread.vm().collectGarbage();
        Scene* scene = thread.scene(run.logic().module().windows().front());
        std::lock_guard lock(mutex);

        if (label.expired() && !scene->root().children().empty()) {
            label = scene->root().children()[0];
        }
    };
    ASSERT_TRUE(run.start());
    run.iterate(12);
    const std::string tree = run.tree();
    // The binding and the handlers ran through the collections: the name follows the length of the text.
    std::smatch match;
    ASSERT_TRUE(std::regex_search(tree, match, std::regex("Text #label([0-9]+) \"([0-9]+) 200\""))) << tree;
    EXPECT_GT(std::stoi(match[2].str()), 0) << tree;
    EXPECT_EQ(std::stoul(match[1].str()), match[2].str().size() + 4) << tree;
    {
        std::lock_guard lock(mutex);
        EXPECT_FALSE(label.expired());
    }
    run.iterate(30);
    {
        std::lock_guard lock(mutex);
        EXPECT_TRUE(label.expired());
    }
    EXPECT_EQ(run.output(), "connections 1\nconnections 0\n");
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

// The costs (IKIZAMA_GUI_BENCHMARK=1, in Release): a change with N bindings that depend on it among 10,000 that do not,
// and the longest frame while the collector works on 10,000 items with their bindings.
TEST(BindingTests, Benchmark)
{
    if (std::getenv("IKIZAMA_GUI_BENCHMARK") == nullptr) {
        GTEST_SKIP() << "IKIZAMA_GUI_BENCHMARK=1 runs it";
    }

    using Clock = std::chrono::steady_clock;
    const auto milliseconds = [](Clock::time_point start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };

    class BenchmarkLogic : public ScriptLogic
    {
    public:
        using ScriptLogic::ScriptLogic;
        std::function<void(VmThread&)> measure;

        void frame(VmThread& thread, const FrameTime& time) override
        {
            ScriptLogic::frame(thread, time);

            if (auto work = std::exchange(measure, nullptr)) {
                work(thread);
            }
        }
    };
    const auto run = [](const std::string& source, std::function<void(VmThread&)> measure) {
        auto logic = std::make_unique<BenchmarkLogic>(ScriptRun::source(source));
        logic->measure = std::move(measure);
        ApplicationOptions options;
        options.headless = true;
        options.gpu = false;
        options.fonts.systemFonts = false;
        options.vm.natives = &logic->natives();
        options.log = [](LogLevel, std::string_view message) {
            ADD_FAILURE() << message;
        };
        Application application(std::move(options), std::move(logic));
        std::string error;
        ASSERT_TRUE(application.start(error)) << error;
        application.iterate();
        application.iterate();
        application.shutdown();
    };
    const std::string program = R"ikizama(
import ui;

const window = ui::Window(width: 800.0, height: 600.0);
const count = ui::Property(0);
const other = ui::Property(0);
// Kept by the tree alone.
export fun add(items : int, dependent : bool) {
    for (i in range(0, items)) {
        const box = ui::Rectangle(y: i.toReal(), height: 1.0);
        const source = if (dependent) count else other;
        box.properties.width.bind(() => (source.get() % 100 + i % 7).toReal());
        window.content.add(box);
    }
}
export fun change() { count.set(count.get() + 1); }
// Garbage of the program itself: lists and strings.
export fun work() {
    const words : list<string> = [];
    for (i in range(0, 200)) {
        words.push($"word {i} {count.get()}");
    }
}
)ikizama";

    for (const std::int64_t dependents : {1, 10, 100, 1000}) {
        run(program, [&](VmThread& thread) {
            auto& vm = thread.vm();
            ASSERT_TRUE(vm.call("add", {dependents, true}).ok());
            ASSERT_TRUE(vm.call("add", {std::int64_t(10000), false}).ok());
            thread.graph().flush();
            const auto before = thread.graph().statistics().evaluations;
            const int changes = 200;
            const auto start = Clock::now();

            for (int index = 0; index < changes; ++index) {
                ASSERT_TRUE(vm.call("change").ok());
                thread.graph().flush();
            }

            const double total = milliseconds(start) * 1000 / changes;
            // Only the functions of the dependent bindings ran.
            EXPECT_EQ(thread.graph().statistics().evaluations - before, std::uint64_t(dependents * changes));
            std::printf("%5d dependents among 10000 other bindings: %8.2f us (%.3f us each)\n",
                        int(dependents),
                        total,
                        total / double(dependents));
        });
    }

    run(program, [&](VmThread& thread) {
        auto& vm = thread.vm();
        ASSERT_TRUE(vm.call("add", {std::int64_t(100), true}).ok());
        ASSERT_TRUE(vm.call("add", {std::int64_t(9900), false}).ok());
        thread.graph().flush();
        std::vector<double> frames;

        for (int frame = 0; frame < 5000; ++frame) {
            const auto start = Clock::now();
            ASSERT_TRUE(vm.call("change").ok());
            ASSERT_TRUE(vm.call("work").ok());
            thread.graph().flush();
            frames.push_back(milliseconds(start));
        }

        std::sort(frames.begin(), frames.end());
        const auto start = Clock::now();
        vm.collectGarbage();
        std::printf(
            "10000 items and bindings, 100 updated per frame: median %.3f ms, 99%% %.3f ms, longest %.3f ms; "
            "a full collection %.3f ms (%zu KiB)\n",
            frames[frames.size() / 2],
            frames[frames.size() * 99 / 100],
            frames.back(),
            milliseconds(start),
            vm.memoryInUse() / 1024);
    });
}

} // namespace ikizama::gui::tests
