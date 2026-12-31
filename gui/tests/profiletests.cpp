// U37: the profile of the frames (module/frames.h): the slow frames of an application, with the handler, the binding or the
// elements that made them slow and their place in the source; the functions that ran in them; the lines of a program that
// runs; what the reports look like. The slow functions of the tests sleep: how long they take does not depend on the
// machine (the other frames may be slow too, on a busy one: only the largest cause is looked at).
#include "scriptrun.h"

#include "module/frames.h"

#include <ikizama/core/common/json.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>

namespace ikizama::gui::tests {

namespace {

namespace json = core::common::json;
using std::chrono::milliseconds;

struct RecordedRun
{
    std::shared_ptr<FrameRecorder> frames = std::make_shared<FrameRecorder>();
    std::unique_ptr<ScriptRun> run;

    explicit RecordedRun(const std::string& source, ScriptOptions script = {}, const std::string& name = "slow.iki")
    {
        script.source = source;
        script.name = name;
        script.frames = frames;
        run = std::make_unique<ScriptRun>(
            std::move(script), false, 1.0f, [this](ApplicationOptions& options) { options.profile.watch = frames; });
    }
};

// The work that took the most, of all the slow frames.
const FrameWork* worst(const FrameReport& report, const FrameRecord** where = nullptr)
{
    const FrameWork* result = nullptr;

    for (const FrameRecord& frame : report.slow) {
        for (const FrameWork& work : frame.work) {
            if (result == nullptr || work.self > result->self) {
                result = &work;

                if (where != nullptr) {
                    *where = &frame;
                }
            }
        }
    }

    return result;
}

} // namespace

TEST(FrameProfileTests, ASlowHandlerIsTheCauseOfItsFrame)
{
    RecordedRun recorded(R"(import ui;
import time;
const window = ui::Window(title: "slow", width: 200.0, height: 100.0);
const area = ui::MouseArea(width: 100.0, height: 50.0);
const box = ui::Rectangle(width: 10.0, height: 10.0);
window.content.add(area);
window.content.add(box);
area.onClicked(fun (_event) {
    time::sleep(time::Duration::milliseconds(60));
    box.x = 40.0;
});
)");
    ASSERT_TRUE(recorded.run->start());
    recorded.run->iterate(5);
    recorded.run->click(20, 20);
    recorded.run->application().shutdown();
    ASSERT_TRUE(recorded.run->errors().empty()) << joined(recorded.run->errors());
    const FrameReport report = recorded.frames->report();
    ASSERT_GE(report.slowCount, 1u);
    const FrameRecord* frame = nullptr;
    const FrameWork* work = worst(report, &frame);
    ASSERT_NE(work, nullptr);
    EXPECT_EQ(work->kind, WorkKind::Handler);
    EXPECT_EQ(work->name, "MouseArea.onClicked");
    EXPECT_EQ(work->file, "slow.iki");
    EXPECT_EQ(work->line, 9);
    EXPECT_EQ(work->count, 1u);
    EXPECT_GE(work->self, milliseconds(60));
    // The frame that shows what the handler changed: the event is in its time.
    EXPECT_NE(frame->tick, 0u);
    EXPECT_GE(std::chrono::nanoseconds(frame->vm.events), milliseconds(60));
    EXPECT_LT(report.slowCount, report.frames.size());
}

TEST(FrameProfileTests, ASlowBindingAndTheElementsOfAFor)
{
    RecordedRun recorded(R"(import ui;
import time;

fun slowText(n : int) : string {
    if (n == 3) {
        time::sleep(time::Duration::milliseconds(250));
    }

    return $"{n}";
}

component Card : ui::Rectangle {
    property count : int = 0;

    ui::Text {
        text: slowText(count);
    }
}

export component Main : ui::Window {
    property total : int = 0;

    ui::Column {
        Card {
            count: total;
        }

        for (i in range(0, total)) {
            ui::Text {
                text: $"row {i}";

                onCompleted {
                    if (total == 5) {
                        time::sleep(time::Duration::milliseconds(20));
                    }
                }
            }
        }
    }

    onCompleted {
        ui::every(100, fun () {
            if (total < 5) {
                total = total + 1;
            }
        });
    }
}
)",
                         {},
                         "slow.ikui");
    ASSERT_TRUE(recorded.run->start());
    recorded.run->iterate(60);
    recorded.run->application().shutdown();
    ASSERT_TRUE(recorded.run->errors().empty()) << joined(recorded.run->errors());
    const FrameReport report = recorded.frames->report();
    // Much longer than the wait of onCompleted, which a busy computer can make several times as long.
    const FrameWork* work = worst(report);
    ASSERT_NE(work, nullptr);
    EXPECT_EQ(work->kind, WorkKind::Binding);
    EXPECT_EQ(work->name, "Text.text");
    EXPECT_EQ(work->file, "slow.ikui");
    EXPECT_EQ(work->line, 16);
    // What an element does when it is made is not the time of the element.
    const FrameWork* completed = nullptr;

    for (const FrameRecord& frame : report.slow) {
        for (const FrameWork& one : frame.work) {
            if (one.name == "onCompleted" && one.self >= milliseconds(20)) {
                completed = &one;
            }
        }
    }

    ASSERT_NE(completed, nullptr);
    EXPECT_EQ(completed->kind, WorkKind::Handler);
    EXPECT_EQ(completed->file, "slow.ikui");
}

TEST(FrameProfileTests, TheStartOfTheProgram)
{
    RecordedRun recorded(R"(import ui;
import time;
time::sleep(time::Duration::milliseconds(50));
const window = ui::Window(title: "slow", width: 200.0, height: 100.0);
)");
    ASSERT_TRUE(recorded.run->start());
    recorded.run->iterate(5);
    recorded.run->application().shutdown();
    const FrameReport report = recorded.frames->report();
    const FrameWork* work = worst(report);
    ASSERT_NE(work, nullptr);
    EXPECT_EQ(work->kind, WorkKind::Start);
    EXPECT_GE(work->self, milliseconds(50));
}

TEST(FrameProfileTests, TheFunctionsThatRanInAFrameAndTheProfileOfTheTime)
{
    ScriptOptions script;
    script.profile = embed::ProfileOptions{};
    embed::Profile profile;
    script.onProfile = [&profile](const embed::Profile& recorded) {
        profile = recorded;
    };
    RecordedRun recorded(R"(import ui;

fun busy() : int {
    var sum = 0;

    for (i in range(0, 3000000)) {
        sum = (sum + i) % 1000;
    }

    return sum;
}

const window = ui::Window(title: "slow", width: 200.0, height: 100.0);
const box = ui::Rectangle(width: 10.0, height: 10.0);
window.content.add(box);
ui::after(100, fun () {
    box.width = busy().toReal();
});
ui::run();
)",
                         std::move(script));
    ASSERT_TRUE(recorded.run->start());
    recorded.run->iterate(20);
    recorded.run->application().shutdown();
    ASSERT_TRUE(recorded.run->errors().empty()) << joined(recorded.run->errors());
    const FrameReport report = recorded.frames->report();
    const FrameRecord* frame = nullptr;
    const FrameWork* work = worst(report, &frame);
    ASSERT_NE(work, nullptr);
    EXPECT_EQ(work->kind, WorkKind::Timer);
    EXPECT_EQ(work->line, 17);
    // The timer called busy(): without the script and `ui::run()` around them.
    ASSERT_FALSE(frame->calls.empty());
    const FrameCall& timer = frame->calls.front();
    EXPECT_EQ(timer.name, "<lambda>");
    ASSERT_FALSE(timer.calls.empty());
    EXPECT_EQ(timer.calls.front().name, "busy");
    EXPECT_EQ(timer.calls.front().file, "slow.iki");
    EXPECT_EQ(timer.calls.front().line, 4);
    EXPECT_GE(timer.total, timer.calls.front().total);

    // The wait for the events is a wait, the work inside `ui::run()` is not.
    const auto summary = embed::summarize(profile);
    const auto time = [&](std::string_view name) {
        for (const auto& one : summary.functions) {
            if (profile.functions[one.function].name == name) {
                return one.self;
            }
        }

        return std::chrono::nanoseconds(0);
    };
    EXPECT_GT(time("busy"), std::chrono::nanoseconds(0));
    EXPECT_GE(time("busy"), summary.time / 2);
}

TEST(FrameProfileTests, TakenAPartAtATime)
{
    RecordedRun recorded(R"(import ui;
import time;
const window = ui::Window(title: "slow", width: 200.0, height: 100.0);
const box = ui::Rectangle(width: 10.0, height: 10.0);
window.content.add(box);
var frame = 0;
ui::every(0, fun () {
    frame += 1;
    box.x = frame.toReal();
    if (frame == 20) {
        time::sleep(time::Duration::milliseconds(60));
    }
});
)");
    std::vector<FrameReport> parts;
    recorded.run->logic().onFrame = [&](VmThread& /*thread*/) {
        if (parts.size() < 6) {
            parts.push_back(recorded.frames->take());
        }
    };
    ASSERT_TRUE(recorded.run->start());
    recorded.run->iterate(40);
    recorded.run->application().shutdown();
    parts.push_back(recorded.frames->take(true));
    const FrameReport all = recorded.frames->report();
    std::size_t frames = 0;
    std::size_t slow = 0;

    for (const FrameReport& part : parts) {
        frames += part.frames.size();
        slow += part.slowCount;
        EXPECT_EQ(part.slow.size(), part.slowCount);
    }

    // Each frame once.
    EXPECT_EQ(frames, all.frames.size());
    EXPECT_EQ(slow, all.slowCount);
    EXPECT_GE(slow, 1u);
    EXPECT_TRUE(std::ranges::is_sorted(all.frames, {}, &FrameCost::time));
}

TEST(FrameProfileTests, TheReports)
{
    FrameReport report;
    report.budget = FrameRecorder::DEFAULT_BUDGET;
    report.frames = {
        {true, std::chrono::microseconds(1000), std::chrono::microseconds(900), std::chrono::microseconds(400)},
        {true, std::chrono::microseconds(18000), std::chrono::microseconds(45000), std::chrono::microseconds(500)},
        {true, std::chrono::microseconds(70000), std::chrono::microseconds(300), std::chrono::microseconds(21000)}};
    FrameRecord bindings;
    bindings.tick = 2;
    bindings.time = std::chrono::microseconds(18000);
    bindings.vm.bindings = 41000000;
    bindings.vm.layout = 4000000;
    bindings.work.push_back(
        {WorkKind::Binding, "Text.text", "app.ikui", "/app.ikui", 12, 3, milliseconds(40), milliseconds(40)});
    bindings.calls.push_back({"busy", "app.ikui", "/app.ikui", 4, milliseconds(39), milliseconds(39), {}});
    FrameRecord drawing;
    drawing.tick = 3;
    drawing.time = std::chrono::microseconds(70000);
    drawing.vm.scene = 300000;
    drawing.main.prepare = 21000000;
    report.slow = {bindings, drawing};
    report.slowCount = 2;
    EXPECT_EQ(framesText(report),
              "frames: 3, 2 slower than 16.7 ms\n"
              "\n"
              "  45.0 ms  after 18.0 ms: bindings 41.0 ms, layout 4.0 ms\n"
              "      40.0 ms  binding Text.text (3 times)  app.ikui:12\n"
              "\n"
              "  21.0 ms  after 70.0 ms, drawing: prepare 21.0 ms\n");
    const json::Value value = json::parse(framesJson(report));
    EXPECT_EQ(value["budget"].asInteger(), 16666);
    EXPECT_EQ(value["vm"].dump(), "[900,45000,300]");
    EXPECT_EQ(value["slow"][0]["work"].dump(),
              R"([{"kind":"binding","name":"Text.text","count":3,"self":40000,"total":40000,"file":"app.ikui",)"
              R"("path":"/app.ikui","line":12}])");
    EXPECT_EQ(value["slow"][0]["calls"][0]["name"].asString(), "busy");
    EXPECT_EQ(value["slow"][1]["mainParts"]["prepare"].asInteger(), 21000);
    EXPECT_EQ(framesText({FrameRecorder::DEFAULT_BUDGET, {}, {}, 0}), "frames: 0, none slower than 16.7 ms\n");
}

} // namespace ikizama::gui::tests
