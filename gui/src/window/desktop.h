#pragma once

// U27: what an application shows of itself outside its windows (docs/desktop.md): icons in the tray of the system (the
// area of notification of the taskbar, the right of the bar of the menus of macOS) each with its menu, the notifications
// of the system, the badge and the progress of the icon of the application in the taskbar or the dock. Plain data: the VM
// thread describes them (VmThread::setTray(), showNotification(), setBadge(), setProgress()), the main thread shows them
// (SDL's tray, platform/notifications.h, platform/taskbar.h). Headless nothing is shown: the VM thread keeps them for the
// tests and `ikizama-gui drive`, which choose in the menus and click the notifications (DU14).
#include "items/menu.h"
#include "render/image.h"
#include "window/events.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui {

struct TrayData
{
    // Straight RGBA, nullptr: none (the system shows its own).
    std::shared_ptr<const Image> icon;
    // Where the icon comes from (a file, a built-in icon): what the tests show of it.
    std::string iconSource;
    std::string toolTip;
    // Its menu: entries, separators and submenus (SystemMenuEntry, items/menu.h); the ids are those of the tray (1, 2, ...).
    std::vector<SystemMenuEntry> menu;

    friend bool operator==(const TrayData&, const TrayData&) = default;
};

struct NotificationRequest
{
    std::string title;
    std::string body;
    // The path of an image file (PNG) shown with it, empty for none.
    std::string icon;
    // The buttons, in order: the answer of a click on one is its index.
    std::vector<std::string> actions;
};

struct NotificationAnswer
{
    enum class Kind : std::uint8_t {
        // The user clicked the notification itself.
        Clicked,
        // A button: action is its index.
        Action,
        // It went away: dismissed by the user, expired, or closed by the program.
        Closed,
        // The system did not show it (error: why).
        Failed,
    };
    Kind kind = Kind::Closed;
    int action = -1;
    std::string error;
};

// What the taskbar shows of the progress of a window (SDL_ProgressState).
enum class TaskbarProgress : std::uint8_t {
    None,
    Indeterminate,
    Normal,
    Paused,
    Error,
};

// `"Done" "The export finished" [Open, Later]`: the messages of the tests and of `drive`.
[[nodiscard]] std::string describeNotification(const NotificationRequest& request);
// The lines of a tray icon and its menu for the tests and `drive`: `tray "Timer" (timer.png)`, then a line per entry,
// indented by its depth: `  Start`, `  [x] Sound`, `  ---`, `  More >`, `    Settings`, `  (disabled) Stop`.
[[nodiscard]] std::vector<std::string> describeTray(const TrayData& tray);
// The entry of the menu of a tray named by its text, or by the texts of its menus and its own, joined by " > ": nullptr
// when none is (or when several are: ambiguous then says so).
[[nodiscard]] const SystemMenuEntry* findTrayEntry(const TrayData& tray, const std::string& path, bool& ambiguous);

} // namespace ikizama::gui
