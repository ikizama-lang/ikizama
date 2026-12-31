#pragma once

// U02: an application of the GUI on the main thread (DU5). The main thread is the render thread: it makes the windows,
// receives the events of SDL, acquires the swapchains and draws; the VM thread (VmThread) runs the logic. Driven by
// the main callbacks of SDL (apps/ikizama-gui) or by a test:
//
//     Application application(options, std::make_unique<MyLogic>());
//     if (!application.start(error)) ...
//     SDL_AppEvent    → application.handleEvent(event)
//     SDL_AppIterate  → application.iterate()            (false: done, exitCode())
//
// The frames are drawn on demand: with nothing to do the main thread sleeps in the wait for the events of SDL
// (SDL_HINT_MAIN_CALLBACK_RATE "waitevent", set by start()) and draws nothing. The logic asks for a frame
// (VmThread::requestFrame()), the main thread sends a Tick, the VM thread answers with a snapshot, the main thread
// draws the windows whose content changed and presents them with vsync; an animation asks for a frame again in each
// frame, so it runs at the pace of the display. At most one Tick waits for its answer.
//
// Headless (ApplicationOptions::headless) there are no windows of the system: each window draws into an offscreen
// target, every iterate() is a frame of virtual time (frame n at (n - 1) / 60 s) and waits for the VM's answer, so two
// runs give the same frames.
#include "render/image.h"
#include "window/commands.h"
#include "window/events.h"
#include "window/options.h"
#include "window/sdlinput.h"
#include "window/vmthread.h"
#include "window/window.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_tray.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

namespace platform {
class DesktopServices;
}

class Application
{
public:
    struct Statistics
    {
        // Ticks sent to the VM thread, frames it built (answers with a snapshot).
        std::uint64_t ticks = 0;
        std::uint64_t framesBuilt = 0;
        // Iterations that drew at least one window, and the windows drawn.
        std::uint64_t framesDrawn = 0;
        std::uint64_t windowsDrawn = 0;
    };

    Application(ApplicationOptions options, std::unique_ptr<Logic> logic);
    // shutdown().
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // Initializes the video of SDL, makes the GPU device and the windows of the options, starts the VM thread. Headless
    // without a device the application goes on without pixels. False on failure (error set).
    bool start(std::string& error);
    // One turn of the main loop: the commands of the VM thread, the frame to draw, the next tick. False when the
    // application is done (exitCode()).
    bool iterate();
    // An event of SDL (main thread; the events pushed by other threads are ignored).
    void handleEvent(const SDL_Event& event);
    // The VM thread stops (Logic::stop(), the VM destroyed), then the windows and the GPU go. Idempotent.
    void shutdown();

    [[nodiscard]] bool done() const
    {
        return m_done;
    }
    [[nodiscard]] int exitCode() const
    {
        return m_exitCode;
    }
    [[nodiscard]] Statistics statistics() const;
    [[nodiscard]] bool hasGpu() const
    {
        return m_device != nullptr;
    }
    // U06: the driver and the name of the GPU device ("vulkan, Intel(R) Iris(R) Xe Graphics"), empty without one.
    [[nodiscard]] std::string gpuDescription() const;
    // nullptr without a GPU device.
    [[nodiscard]] const Renderer* renderer() const
    {
        return m_renderer.get();
    }
    [[nodiscard]] Window* window(WindowId id) const;
    [[nodiscard]] std::vector<WindowId> windowIds() const;

    // Headless (tests): the pixels of a window, and a new logical size (as if the user resized it).
    [[nodiscard]] Image readPixels(WindowId id);
    void resizeHeadless(WindowId id, float logicalWidth, float logicalHeight);

    // U09: input simulated for a window (the tests, the drivers of U12b): it goes the way of the input of SDL, through
    // the queue of the VM thread to the router of the window (DU14).
    void postInput(WindowId id, InputEvent input);
    // U20: the system asks for dark or light colors (an event of SDL; simulated by the tests).
    void postSystemScheme(bool dark);
    // U26: tells the VM thread what the clipboards of the system hold.
    void tellClipboard();
    // The cursor the items of the window ask for, and whether its text input is on (headless too).
    [[nodiscard]] CursorShape cursor(WindowId id) const;
    [[nodiscard]] bool textInputEnabled(WindowId id) const;

    // U11: any thread: the application quits as if the user asked (Logic::quitRequested(), at the next iterate()); the
    // debug adapter stops the program with it.
    void requestQuit();
    // U12: any thread: stops the script that runs (VmThread::interrupt()).
    void interrupt();
    // U30: once started, any thread: the function runs on the VM thread, between two events (VmThread::postCall()).
    void postCall(std::function<void(VmThread&)> function);

    // The type of the event of SDL that wakes the main thread when the VM thread answers or asks.
    [[nodiscard]] static Uint32 wakeEventType();

private:
    // Makes the GPU device and its renderer; false without (headless: logged, no pixels; else error set): the video
    // of SDL (startVideo()), then the device (startDevice(), U06: after the VM thread has started).
    bool startGpu(std::string& error);
    bool startVideo(std::string& error);
    bool startDevice(std::string& error);
    // U12: for the VM thread, while this thread waits for it (VmThread::capture()): the pixels of the last frame.
    [[nodiscard]] Image capture(WindowId id);
    void processCommands();
    void openWindow(WindowId id, const WindowOptions& options);
    void updateWindow(const commands::UpdateWindow& update);
    // U24: with the windows that belong to it, before it (SDL destroys them with it).
    void closeWindow(WindowId id);
    void tellScreen(Window& window);
    void showDialog(std::uint64_t id, const std::shared_ptr<const DialogRequest>& request);
    // Draws the windows that need it, from the latest snapshot.
    void draw();
    void sendTick();
    // Headless: waits for the answer to the tick (ApplicationOptions::headlessFrameTimeout, headlessWaiting).
    bool waitHeadless();
    // U12b: the events of the windows that mirror the headless ones (ApplicationOptions::headlessMirror).
    void handleMirrorEvents();
    // Live resize (Windows, macOS: the loop of the events is blocked): a frame built and drawn at once.
    void drawSynchronously(std::chrono::nanoseconds timeout);
    void wake();
    // U10: the timer of SDL that wakes the main thread for m_wakeAt.
    void armWakeTimer();
    void log(LogLevel level, std::string_view message) const;
    [[nodiscard]] Window* windowOfSdl(SDL_WindowID id) const;
    void applyCursor(const Window& window);
    [[nodiscard]] double now() const;

    ApplicationOptions m_options;
    // U29: tells the VM thread where a window remembered is, when that changed.
    void notePlacement(Window& window);
    std::unique_ptr<Logic> m_logic;
    std::unique_ptr<VmThread> m_vmThread;
    SDL_GPUDevice* m_device = nullptr;
    std::unique_ptr<Renderer> m_renderer;
    bool m_videoInitialized = false;
    bool m_gpuStarted = false;
    std::vector<std::unique_ptr<Window>> m_windows;
    std::vector<Command> m_commands;
    // U24: where the answers of the dialogs of the system go, from any thread: shared with the ones still open, which may
    // be answered after the application ended (then nowhere).
    struct DialogSink;
    std::shared_ptr<DialogSink> m_dialogSink;
    std::vector<Window*> m_drawOrder;
    std::vector<Window*> m_popupsDrawn;
    // A window was not ready in the last draw().
    bool m_late = false;
    std::atomic<bool> m_wakePending{false};
    std::atomic<bool> m_quitRequested{false};
    std::uint64_t m_tick = 0;
    bool m_tickWaiting = false;
    bool m_frameRequested = false;
    std::uint64_t m_startTicks = 0;
    // U10: when the next timer of the VM thread is due (commands::WakeAt), negative: none.
    double m_wakeAt = -1;
    SDL_TimerID m_wakeTimer = 0;
    std::atomic<bool> m_wakeTimerFired{false};
    // U09.
    SdlInputTranslator m_input;
    // U26: the drop of another application being told by SDL (its files and texts come before its end).
    struct SystemDrop
    {
        WindowId window = 0;
        Point position;
        std::vector<std::string> files;
        std::string text;
    };
    std::optional<SystemDrop> m_systemDrop;
    // U27: the tray icons of SDL, each with what its entries tell when chosen.
    struct TrayChoice
    {
        Application* application = nullptr;
        TrayId tray = 0;
        std::uint64_t entry = 0;
    };
    struct SystemTray
    {
        TrayId id = 0;
        SDL_Tray* tray = nullptr;
        std::shared_ptr<const TrayData> data;
        std::vector<std::unique_ptr<TrayChoice>> choices;
    };
    std::vector<SystemTray> m_trays;
    void setTray(TrayId id, std::shared_ptr<const TrayData> data);
    void buildTrayMenu(SDL_TrayMenu* menu, const std::vector<SystemMenuEntry>& entries, SystemTray& tray);
    // U27: the notifications and the badge (platform/desktop.h), made at their first use; their answers come on any
    // thread and wait here for the next iterate().
    std::unique_ptr<platform::DesktopServices> m_desktop;
    platform::DesktopServices& desktop();
    std::mutex m_desktopMutex;
    std::vector<std::pair<std::uint64_t, NotificationAnswer>> m_desktopAnswers;
    // Some wait: the frames take no lock otherwise.
    std::atomic<bool> m_desktopAnswered{false};
    int m_badge = 0;
    void setBadge(int count);
    void systemDrop(const SDL_DropEvent& event);
    std::vector<InputEvent> m_inputs;
    std::vector<SDL_Cursor*> m_cursors;
    bool m_done = false;
    int m_exitCode = 0;
    Statistics m_statistics;
};

} // namespace ikizama::gui
