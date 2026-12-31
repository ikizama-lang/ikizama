#pragma once

// U02: what the main thread tells the VM thread (DU5). The main thread owns the windows and the events of SDL; the VM
// thread owns the VM and the logical side (items, bindings, layout from U07). Everything it learns about the windows
// and the time arrives as an Event through the EventQueue, in order.
#include "items/dragdrop.h"
#include "items/input.h"
#include "window/datafolder.h"

#include <cmath>
#include <cstdint>
#include <type_traits>
#include <variant>

namespace ikizama::gui {

// A window as both threads name it: chosen by the side that asks for the window (the VM thread through
// VmThread::openWindow(), the options for the first ones), never reused. 0 is no window.
using WindowId = std::uint32_t;
// U27: a tray icon as both threads name it (window/desktop.h), never reused; 0 is none.
using TrayId = std::uint64_t;

// The size of a window. The unit of the items is the logical unit: pixels / scale, where the scale is the content scale
// of the display of the window (SDL_GetWindowDisplayScale: 2 on a Retina display, 1.5 on Windows at 150%), so that an
// interface has the same physical size on every screen. The pixels are those of the swapchain (or of the offscreen
// target of a headless window).
struct WindowGeometry
{
    float logicalWidth = 0;
    float logicalHeight = 0;
    int pixelWidth = 0;
    int pixelHeight = 0;
    float scale = 1;

    // A geometry of the size in pixels at the scale.
    static WindowGeometry fromPixels(int pixelWidth, int pixelHeight, float scale)
    {
        const float safeScale = scale > 0 ? scale : 1.0f;
        return {float(pixelWidth) / safeScale, float(pixelHeight) / safeScale, pixelWidth, pixelHeight, safeScale};
    }
    // A geometry of the logical size at the scale, the pixels rounded.
    static WindowGeometry fromLogical(float logicalWidth, float logicalHeight, float scale)
    {
        const float safeScale = scale > 0 ? scale : 1.0f;
        return {logicalWidth,
                logicalHeight,
                int(std::lround(logicalWidth * safeScale)),
                int(std::lround(logicalHeight * safeScale)),
                safeScale};
    }

    friend bool operator==(const WindowGeometry&, const WindowGeometry&) = default;
};

// The time of a frame: its number (from 1) and its time in seconds since the start of the application. Headless the
// time is virtual: frame n is at (n - 1) / 60 s, whatever the real time.
struct FrameTime
{
    std::uint64_t frame = 0;
    double seconds = 0;
    // Seconds since the previous frame built (0 for the first).
    double delta = 0;
};

namespace events {

// The main thread asks for a frame: the VM answers every Tick, with a new snapshot or with nothing to draw
// (FrameExchange). At most one Tick waits for its answer.
struct Tick
{
    FrameTime time;
};

// A window exists (the first event of each window), changed its size or its scale (moved to another display).
struct WindowChanged
{
    WindowId window = 0;
    WindowGeometry geometry;
};

// U15: a window was minimized or hidden (its animations wait), or shown again.
struct WindowVisibility
{
    WindowId window = 0;
    bool hidden = false;
};

// U24: the part of the screen around the window, in its units (from its top left corner): it moved, or its display changed.
struct WindowPlaced
{
    WindowId window = 0;
    Rect screen;
};

// U29: where a window remembered is (WindowOptions::remember), what it would remember now: sent when that changes.
struct WindowPlacement
{
    WindowId window = 0;
    RememberedWindow placement;
};

// U24: a dialog of the system was answered (VmThread::postDialogAnswer()).
struct DialogAnswered
{
    std::uint64_t id = 0;
};

// The user asked to close a window (its button, Alt+F4): the logic decides (VmThread::closeWindow()).
struct WindowCloseRequested
{
    WindowId window = 0;
};

// The window is gone (closed by the logic or by the system).
struct WindowClosed
{
    WindowId window = 0;
};

// The user asked to quit the application (the last window is not enough: SDL_EVENT_QUIT, Cmd+Q, a signal).
struct QuitRequested
{
};

// U09: the input of a window (items/input.h): from SDL (window/sdlinput.h) or simulated (Application::postInput()),
// the same way in.
struct Input
{
    WindowId window = 0;
    InputEvent input;
};

// U20: the color scheme of the system changed.
struct SystemScheme
{
    bool dark = false;
};

// U22: the data of the clipboard asked with commands::RequestClipboard arrived (VmThread::postClipboardData()).
struct ClipboardData
{
    std::uint64_t id = 0;
};

// U26: what the clipboards of the system hold changed (VmThread::postClipboardFormats()).
struct ClipboardChanged
{
};

// U05: images decoded by the loader of the VM thread wait (commands::DeliverImages).
struct ImagesLoaded
{
};

// U25: an item of a menu of the window chosen in the bar of the system (SystemMenuEntry::id).
struct MenuChosen
{
    WindowId window = 0;
    std::uint64_t id = 0;
};

// U26: the drag of the system (commands::StartDrag) ended with the action done by the other application (None: refused,
// cancelled, or it could not start).
struct SystemDragFinished
{
    DropAction action = DropAction::None;
};

// U27: an entry of the menu of a tray icon chosen (its id in TrayData::menu).
struct TrayChosen
{
    TrayId tray = 0;
    std::uint64_t entry = 0;
};

// U27: what happened to a notification of the system (VmThread::postNotificationAnswer()).
struct NotificationAnswered
{
    std::uint64_t id = 0;
};

// U32: functions posted by another thread wait (VmThread::postCall()).
struct Call
{
};

// The VM thread stops: the last event it receives.
struct Stop
{
};

} // namespace events

using Event = std::variant<events::Tick,
                           events::WindowChanged,
                           events::WindowVisibility,
                           events::WindowPlaced,
                           events::WindowPlacement,
                           events::DialogAnswered,
                           events::WindowCloseRequested,
                           events::WindowClosed,
                           events::QuitRequested,
                           events::Input,
                           events::SystemScheme,
                           events::ClipboardData,
                           events::ClipboardChanged,
                           events::ImagesLoaded,
                           events::MenuChosen,
                           events::Call,
                           events::SystemDragFinished,
                           events::TrayChosen,
                           events::NotificationAnswered,
                           events::Stop>;
// Plain data: the queue copies the events without allocating.
static_assert(std::is_trivially_copyable_v<Event>);

} // namespace ikizama::gui
