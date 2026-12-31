#pragma once

// U02: what the VM thread asks the main thread (DU5): to open and close windows, a frame, to quit. Rare (a few per
// frame at most), so a vector under a mutex; the main thread is woken by an event of SDL (Application).
#include "items/menu.h"
#include "items/scenehost.h"
#include "window/desktop.h"
#include "window/dialogs.h"
#include "window/events.h"
#include "window/options.h"

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace ikizama::gui {

namespace commands {

struct OpenWindow
{
    WindowId window = 0;
    WindowOptions options;
};

// U18: what changes of an open window (nothing: as it is).
struct UpdateWindow
{
    WindowId window = 0;
    std::optional<std::string> title;
    // The logical size.
    std::optional<std::pair<float, float>> size;
    std::optional<bool> resizable;
    // U22: the logical size the window does not go below.
    std::optional<std::pair<float, float>> minimum;
    // U24: of a popup, where it goes in its parent.
    std::optional<Rect> area;
    // U24: the window it belongs to and whether it is modal.
    std::optional<std::pair<WindowId, bool>> parent;
    // U27: the progress shown on its icon in the taskbar (0 to 1).
    std::optional<std::pair<TaskbarProgress, float>> progress;
};

// U24: brings the window to the front, with the keyboard.
struct RaiseWindow
{
    WindowId window = 0;
};

// U24: a dialog of the system.
struct ShowDialog
{
    std::uint64_t id = 0;
    std::shared_ptr<const DialogRequest> request;
};

struct CloseWindow
{
    WindowId window = 0;
};

// The logic wants a frame: the main thread sends a Tick as soon as no other waits for its answer.
struct RequestFrame
{
};

struct Quit
{
    int exitCode = 0;
};

// U09: the cursor of the mouse over the window.
struct SetCursor
{
    WindowId window = 0;
    CursorShape cursor = CursorShape::Arrow;
};

// U09: the text input of the window (the input method): on while its focus item accepts text. U22: on when it was on
// already, it starts again: what was being composed is dropped.
struct SetTextInput
{
    WindowId window = 0;
    TextInputState state;
};

// U22: where the text goes (logical units): the window of the input method opens next to it.
struct SetTextInputArea
{
    WindowId window = 0;
    Rect area;
};

// U22: the clipboard of the system (the main thread has it): data for it (U26: in several formats; empty: nothing), and
// its data asked for (answered by events::ClipboardData with the same id; no formats: all of them).
struct SetClipboard
{
    ClipboardKind kind = ClipboardKind::Clipboard;
    MimeData data;
};
struct RequestClipboard
{
    ClipboardKind kind = ClipboardKind::Clipboard;
    std::uint64_t id = 0;
    std::vector<std::string> formats;
};

// U26: a drag of the system from the window, to other applications (platform/dragout.h): answered by
// events::SystemDragFinished.
struct StartDrag
{
    WindowId window = 0;
    std::shared_ptr<const MimeData> data;
    DropActions actions = dropActions::Copy;
    DropAction proposed = DropAction::Copy;
};

// U05: images decoded by the loader of the VM thread wait for it (any thread pushes it): the main thread sends
// events::ImagesLoaded.
struct DeliverImages
{
};

// U25: the menus of the bar of a window, for the bar of the system (macOS); empty: none any more.
struct SetMenuBar
{
    WindowId window = 0;
    std::shared_ptr<const std::vector<SystemMenuEntry>> menus;
};

// U27: a tray icon shown or changed (all of it: the data is small); data nullptr: removed.
struct SetTray
{
    TrayId tray = 0;
    std::shared_ptr<const TrayData> data;
};

// U27: a notification of the system (answered by events::NotificationAnswered with the same id, when the user clicks it
// and when it goes), and one that the program takes back.
struct ShowNotification
{
    std::uint64_t id = 0;
    std::shared_ptr<const NotificationRequest> request;
};
struct CloseNotification
{
    std::uint64_t id = 0;
};

// U27: the number on the icon of the application (taskbar, dock); 0: none.
struct SetBadge
{
    int count = 0;
};

// U10: the VM thread has a timer due at this time (seconds on the clock of the frames): the main thread sends a Tick
// then, even with no frame asked. A later WakeAt replaces it; a negative time cancels it.
struct WakeAt
{
    double seconds = -1;
};

} // namespace commands

using Command = std::variant<commands::OpenWindow,
                             commands::UpdateWindow,
                             commands::CloseWindow,
                             commands::RaiseWindow,
                             commands::ShowDialog,
                             commands::RequestFrame,
                             commands::Quit,
                             commands::SetCursor,
                             commands::SetTextInput,
                             commands::SetTextInputArea,
                             commands::SetClipboard,
                             commands::RequestClipboard,
                             commands::WakeAt,
                             commands::DeliverImages,
                             commands::SetMenuBar,
                             commands::StartDrag,
                             commands::SetTray,
                             commands::ShowNotification,
                             commands::CloseNotification,
                             commands::SetBadge>;

class CommandQueue
{
public:
    // Any thread.
    void push(Command command)
    {
        {
            std::lock_guard lock(m_mutex);
            m_commands.push_back(std::move(command));
        }

        if (m_onPush) {
            m_onPush();
        }
    }

    // Main thread: the commands pushed so far, in order, moved into the vector given (emptied first).
    void takeAll(std::vector<Command>& into)
    {
        into.clear();
        std::lock_guard lock(m_mutex);
        into.swap(m_commands);
    }

    // Called after each push (the application wakes the main thread). Set before the threads start.
    void setOnPush(std::function<void()> onPush)
    {
        m_onPush = std::move(onPush);
    }

private:
    std::mutex m_mutex;
    std::vector<Command> m_commands;
    std::function<void()> m_onPush;
};

} // namespace ikizama::gui
