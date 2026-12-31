#pragma once

// U02: the options of an application and of its windows.
#include "text/fontcollection.h"
#include "window/appearance.h"
#include "window/datafolder.h"
#include "window/profile.h"

#include <ikizama/embed.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

struct WindowOptions
{
    std::string title = "Ikizama";
    // The size in logical units (WindowGeometry).
    float width = 800;
    float height = 600;
    bool resizable = true;
    // U22: the user does not make it smaller than this (0: as the system allows).
    float minimumWidth = 0;
    float minimumHeight = 0;
    // U24: the window it belongs to (0: none): over it, closed with it.
    std::uint32_t parent = 0;
    // The parent (without one, every other window) cannot be used while this one is open.
    bool modal = false;
    // The window of a popup: no frame, its position in its parent, transparent where nothing is drawn; a tooltip lets the
    // pointer through.
    enum class Kind : std::uint8_t {
        Normal,
        Popup,
        ToolTip,
    };
    Kind kind = Kind::Normal;
    float x = 0;
    float y = 0;
    // U29: of a normal window, where the system puts it (its top left corner on the screen; none: where the system
    // wants), and whether it opens maximized (the place and size of a window remembered, DataFolder).
    std::optional<Point> position;
    bool maximized = false;
    // U29: the name under which it is remembered (`ui::Window.remember`): the main thread tells the VM thread where it is
    // (events::WindowPlacement), which writes it when the window closes. Empty: not remembered.
    std::string remember;
};

enum class LogLevel {
    Info,
    Warning,
    Error
};

struct ApplicationOptions
{
    // No window of the system: each window draws into an offscreen target of its size and the time is virtual, one
    // frame per iteration (Application::iterate()) at 60 frames per second. The base of the tests.
    bool headless = false;
    // Quit after this number of frames: headless the iterations (each one a tick), else the frames drawn.
    std::optional<std::uint64_t> frames;
    // Headless: the scale of the windows (2 draws a window of 800×600 logical units into 1600×1200 pixels).
    float headlessScale = 1;
    // Headless: draw with the GPU when there is a device. Without one (or false) everything works but the pixels.
    bool gpu = true;
    // U12: headless: the device is made when the pixels of a window are first asked (VmThread::capture()), so that the
    // applications that never ask do not pay for it.
    bool gpuOnDemand = false;
    // Headless: how long a frame may take (in real time) before the application gives up; 0: no limit (U12b: an
    // application driven from outside waits for its next command as long as it comes).
    std::chrono::milliseconds headlessFrameTimeout{60000};
    // U12b: headless, called on the main thread every 50 ms while it waits for a frame (the windows that mirror the
    // headless ones, `ikizama-gui drive --window`, handle their events there).
    std::function<void()> headlessWaiting;
    // U12b: headless, each window is shown in a window of the system too, which follows its frames (`ikizama-gui drive
    // --window`): the time stays virtual, the input of the user is not taken. Needs the GPU (made at the start).
    bool headlessMirror = false;
    // U12b: the user closed one of those windows (main thread).
    std::function<void()> onMirrorClosed;
    // U28: the windows of the system are seen by the screen readers (platform/accessibility.h; not headless, nor with the
    // video drivers of the tests, `offscreen` and `dummy`).
    bool accessibility = true;
    // U24: headless, the dialogs of the system wait for the answer of the driver (VmThread::answerDialog()); else they are
    // cancelled at once.
    bool dialogsWait = false;
    // U24: headless, the size of the screen, with the first window in its center.
    float headlessScreenWidth = 1920;
    float headlessScreenHeight = 1080;
    // The windows opened at the start, with the ids 1, 2, ... (the logic opens the others).
    std::vector<WindowOptions> windows;
    // The application quits when its last window is closed.
    bool quitOnLastWindowClosed = true;
    // U07: the fonts of the texts (the profile of the tests turns the system fonts off, DU14).
    FontCollection::Options fonts;
    // U29: the folder of the data of the application (DataFolder): ui::applicationFolder(), the windows remembered.
    DataFolderOptions data;
    // U20: how it looks at the start. Not headless, the application asks the system whether it is dark.
    AppearanceOptions appearance;
    // The options of the VM of the scripts, made on the VM thread (its natives must outlive the application).
    embed::Options vm;
    // Where the messages go (the errors of the GPU, of the logic); by default the log of SDL.
    std::function<void(LogLevel, std::string_view)> log;
    // U06: the costs of the frames, for the benchmark.
    ProfileOptions profile;
};

} // namespace ikizama::gui
