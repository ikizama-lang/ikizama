// U27: the desktop outside the windows without a system to show it (headless): the tray icons and their menus as the tests
// see them, an application that lives in the tray, the notifications and their answers, the progress and the badge.
#include "scriptrun.h"
#include "window/desktop.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::tests {

namespace {

SystemMenuEntry entry(std::string text, std::uint64_t id)
{
    SystemMenuEntry line;
    line.text = std::move(text);
    line.id = id;
    return line;
}

} // namespace

TEST(DesktopTests, TheLinesOfATray)
{
    TrayData tray;
    tray.toolTip = "Timer";
    tray.iconSource = "timer.png";
    SystemMenuEntry more = entry("More", 0);
    more.kind = SystemMenuEntry::Kind::Menu;
    more.entries = {entry("Settings", 3), entry("Start", 4)};
    SystemMenuEntry sound = entry("Sound", 2);
    sound.checkable = true;
    sound.checked = true;
    SystemMenuEntry stop = entry("Stop", 5);
    stop.enabled = false;
    SystemMenuEntry separator;
    separator.kind = SystemMenuEntry::Kind::Separator;
    tray.menu = {entry("Start", 1), sound, more, separator, stop};
    EXPECT_EQ(describeTray(tray),
              (std::vector<std::string>{"tray \"Timer\" (timer.png)",
                                        "  Start",
                                        "  [x] Sound",
                                        "  More >",
                                        "    Settings",
                                        "    Start",
                                        "  ---",
                                        "  (disabled) Stop"}));
    bool ambiguous = false;
    const SystemMenuEntry* found = findTrayEntry(tray, "Settings", ambiguous);
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->id, 3U);
    // Two entries have the text: the path names one.
    EXPECT_EQ(findTrayEntry(tray, "Start", ambiguous), nullptr);
    EXPECT_TRUE(ambiguous);
    found = findTrayEntry(tray, "More > Start", ambiguous);
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->id, 4U);
    EXPECT_FALSE(ambiguous);
    EXPECT_EQ(findTrayEntry(tray, "Nothing", ambiguous), nullptr);
    EXPECT_FALSE(ambiguous);
    NotificationRequest request{"Done", "The export finished", {}, {"Open", "Later"}};
    EXPECT_EQ(describeNotification(request), "\"Done\" \"The export finished\" [Open, Later]");
}

// Without windows an application with a tray icon goes on; it quits when its last tray icon goes.
TEST(DesktopTests, AnApplicationInTheTray)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const tray = ui::TrayIcon(icon: "bell", toolTip: "Tray", menu: ui::Menu(children: [ui::MenuItem(text: "&Hello")]));
io::println($"{tray.shown}");
ui::after(500, fun () { io::println("still here"); tray.remove(); io::println($"{tray.shown}"); });
ui::after(1000, () => io::println("never"));
)ikizama"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 0) << joined(run.errors());
    EXPECT_EQ(run.output(), "true\nstill here\nfalse\n");
}

// A notification answered by the system: once, with what happened; one the system did not show is U0018 and closed.
TEST(DesktopTests, TheAnswersOfTheNotifications)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

ui::Window();
println($"{ui::Notification::supported()}");
const first = ui::Notification(title: "First", actions: ["Open", "Later"]);
first.onAction((name) => println($"action {name}"));
first.onClosed(() => println("first closed"));
const second = ui::Notification(title: "Second", body: "Text");
second.onClosed(() => println("second closed"));
second.onClicked(() => println("clicked"));
first.show();
second.show();
println($"{first.shown} {second.shown}");
ui::after(200, fun () { println($"{first.shown} {second.shown}"); ui::quit(); });
)ikizama"));
    run.logic().onFrame = [answered = false](VmThread& thread) mutable {
        if (!answered && thread.notifications().size() == 2) {
            answered = true;
            const auto first = thread.notifications()[0].id;
            const auto second = thread.notifications()[1].id;
            thread.answerNotification(first, {NotificationAnswer::Kind::Action, 1, {}});
            // Answered already: nothing.
            thread.answerNotification(first, {NotificationAnswer::Kind::Closed, -1, {}});
            thread.answerNotification(second, {NotificationAnswer::Kind::Failed, -1, "no server"});
        }
    };
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 0) << joined(run.errors());
    EXPECT_EQ(run.output(), "true\ntrue true\naction Later\nsecond closed\nfalse false\n");
    EXPECT_EQ(run.handlerCodes(), std::vector<std::string>{"U0018"});
    EXPECT_NE(joined(run.handlerErrors()).find("\"Second\": no server"), std::string::npos);
}

// The progress of a window in the taskbar and the badge, kept by the VM thread (the system shows them).
TEST(DesktopTests, TheProgressAndTheBadge)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;

const window = ui::Window();
window.taskbarProgress = 0.4;
ui::setBadge(7);
// A change of the window: a frame, where the test looks.
ui::after(100, fun () { window.taskbarProgressState = ui::ProgressState::Paused; window.color = ui::color("#000000"); });
ui::after(200, () => ui::quit());
)ikizama"));
    std::vector<std::pair<TaskbarProgress, float>> states;
    int badge = 0;
    run.logic().onFrame = [&](VmThread& thread) {
        badge = thread.badge();

        for (const WindowState& window : thread.windows()) {
            if (states.empty() || states.back() != std::pair(window.progress, window.progressValue)) {
                states.emplace_back(window.progress, window.progressValue);
            }
        }
    };
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 0) << joined(run.errors());
    EXPECT_EQ(badge, 7);
    EXPECT_EQ(states,
              (std::vector<std::pair<TaskbarProgress, float>>{{TaskbarProgress::Normal, 0.4f},
                                                              {TaskbarProgress::Paused, 0.4f}}));
}

// U29: the folder of the data of the application, and the error when it cannot be made (U0019).
TEST(DesktopTests, TheFolderOfTheApplication)
{
    const auto base = std::filesystem::path(::testing::TempDir()) / "ikizama-desktop-folder";
    std::filesystem::remove_all(base);
    std::filesystem::create_directories(base);
    std::ofstream(base / "file") << "not a folder";
    const auto script = R"ikizama(
import ui;
import io;
import fs;
import path;

try {
    const folder = ui::applicationFolder();
    io::println(path::basename(folder));
    io::println($"{fs::writeFile(path::join(folder, "a.txt"), "x") is none}");
}
catch (e) {
    io::println(e.code);
}
ui::quit();
)ikizama";
    {
        ScriptRun run(ScriptRun::source(script), false, 1, [&](ApplicationOptions& options) {
            options.data.folder = base / "app";
        });
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.runToEnd(), 0) << joined(run.errors());
        EXPECT_EQ(run.output(), "app\ntrue\n");
        EXPECT_TRUE(std::filesystem::exists(base / "app" / "a.txt"));
    }
    {
        // Below a file: no folder there.
        ScriptRun run(ScriptRun::source(script), false, 1, [&](ApplicationOptions& options) {
            options.data.folder = base / "file" / "app";
        });
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.runToEnd(), 0) << joined(run.errors());
        EXPECT_EQ(run.output(), "U0019\n");
    }
    std::filesystem::remove_all(base);
}

} // namespace ikizama::gui::tests
