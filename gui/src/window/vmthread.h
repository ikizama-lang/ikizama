#pragma once

// U02: the thread of the VM (DU5). It owns the VM of the scripts (made and destroyed on it: the pool of the objects is
// per thread, T45) and the logical side of the application, a Logic: a test or a demo for now. U07: each window has a
// scene, the tree of its items (items/scene.h); a frame sends the changes of the scenes to the main thread. It sleeps
// until the main thread sends an event; it answers every Tick with a frame or with nothing to draw.
#include "items/scene.h"
#include "items/scenehost.h"
#include "reactive/animation.h"
#include "reactive/graph.h"
#include "render/imageloading.h"
#include "render/image.h"
#include "text/fontcollection.h"
#include "window/appearance.h"
#include "window/commands.h"
#include "window/desktop.h"
#include "window/dialogs.h"
#include "window/eventqueue.h"
#include "window/events.h"
#include "window/frame.h"
#include "window/options.h"

#include <ikizama/embed.h>

#include <SDL3/SDL_thread.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace ikizama::gui {

class VmThread;

// What the VM thread knows of a window.
struct WindowState
{
    WindowId id = 0;
    std::string title;
    bool resizable = true;
    Size minimum;
    // U18: the main thread does not know the window yet: it is told when the VM thread is about to wait (or to give a
    // frame), so that what the program changes right after it opens the window is in its first size and title.
    bool untold = false;
    // The geometry the main thread told (the size asked, until it tells).
    WindowGeometry geometry;
    // The background and the version (the delta of a frame is written into the snapshot).
    WindowContent content;
    // U07: its items, the size of the window.
    std::unique_ptr<Scene> scene;
    // U15: minimized or hidden: its animations wait.
    bool hidden = false;
    // U24: the window it belongs to, whether it is modal; the window of a popup: where it is in its parent.
    WindowId parent = 0;
    bool modal = false;
    WindowOptions::Kind kind = WindowOptions::Kind::Normal;
    Rect area;
    // The part of the screen around it, in its units; none: not told (yet, or by this system).
    std::optional<Rect> screen;
    // U29: the name under which it keeps its place and size (empty: not remembered), and where the main thread says it is
    // (none headless: its geometry).
    std::string remember;
    std::optional<RememberedWindow> placement;
    // U27: the progress shown on its icon in the taskbar.
    TaskbarProgress progress = TaskbarProgress::None;
    float progressValue = 0;
    // U28: while a screen reader is there (VmThread::setAccessibilityActive()), the nodes of its accessibility tree sent
    // last, to send only what changes; nullptr while none is.
    struct Accessibility
    {
        bool full = true;
        std::unordered_map<std::uint64_t, AccessibleNode> nodes;
        std::uint64_t focus = 0;
    };
    std::unique_ptr<Accessibility> accessibility;

    [[nodiscard]] bool isPopup() const
    {
        return kind != WindowOptions::Kind::Normal;
    }
};

// The logical side of an application. Every function runs on the VM thread; an exception is logged and quits the
// application with the exit code 1.
class Logic
{
public:
    virtual ~Logic() = default;

    // After the VM is made, before any event.
    virtual void start(VmThread& /*thread*/)
    {
    }
    // Every event, after the thread has updated its state (a WindowChanged asks for a frame by itself).
    virtual void event(VmThread& /*thread*/, const Event& /*event*/)
    {
    }
    // U12b: an input of a window, before its router handles it (the recordings of `ikizama-gui --record`).
    virtual void beforeInput(VmThread& /*thread*/, WindowId /*window*/, const InputEvent& /*input*/)
    {
    }
    // U32: an input of a window that the logic takes instead of its router (the selection of the preview in design
    // mode): true, and the items never see it.
    virtual bool takeInput(VmThread& /*thread*/, WindowId /*window*/, const InputEvent& /*input*/)
    {
        return false;
    }
    // A frame asked with requestFrame(): update the content of the windows (VmThread::setBackground(), the items of
    // VmThread::scene()); a change of an item asks for a frame by itself. Asking for a frame again here (an animation) gets the next tick, at the pace of the
    // display.
    virtual void frame(VmThread& /*thread*/, const FrameTime& /*time*/)
    {
    }
    // The user wants to close the window: by default it is closed.
    virtual void closeRequested(VmThread& thread, WindowId window);
    // The user wants to quit: by default the application quits.
    virtual void quitRequested(VmThread& thread);
    // Before the VM is destroyed.
    virtual void stop(VmThread& /*thread*/)
    {
    }
};

// U10: a timer of the VM thread (VmThread::startTimer()); 0 is no timer.
using TimerId = std::uint64_t;

class VmThread
{
public:
    // firstWindowId: the id of the first window the logic opens (after the ones of the options). clockStart: the time
    // (SDL_GetTicksNS) of the clock of the frames at 0, the start of the application.
    VmThread(Logic& logic, ApplicationOptions options, WindowId firstWindowId, std::uint64_t clockStart = 0);
    ~VmThread();

    VmThread(const VmThread&) = delete;
    VmThread& operator=(const VmThread&) = delete;

    // Main thread: starts the thread (false on failure, error set); post() before start() is allowed. join() posts
    // Stop and waits for the end of the thread (Logic::stop(), the VM destroyed).
    bool start(std::string& error);
    void join();
    // Any thread: the one that made the VmThread (the main thread) through the ring of the queue, the others through its
    // shared list (EventQueue::pushShared()).
    void post(Event event)
    {
        if (std::this_thread::get_id() == m_producer) {
            m_events.push(std::move(event));
        }
        else {
            m_events.pushShared(std::move(event));
        }
    }
    [[nodiscard]] FrameExchange& exchange()
    {
        return m_exchange;
    }
    [[nodiscard]] CommandQueue& commands()
    {
        return m_commands;
    }
    // U22: main thread: the answer to commands::RequestClipboard.
    void postClipboardData(std::uint64_t id, MimeData data);
    // U26: main thread: the formats that the clipboard and the primary selection of the system hold now.
    void postClipboardFormats(std::vector<std::string> clipboard, std::vector<std::string> primary);
    // U26: any thread: keeps the data of a drop of another application until the DropInput with its id takes it.
    std::uint64_t offerDropData(MimeData data);
    // U32: any thread: the function runs on the VM thread between two events (also in an event loop that the logic
    // runs), in the order of the calls; dropped when the thread stops first.
    void postCall(std::function<void(VmThread&)> function);
    // Any thread: the frames built so far.
    [[nodiscard]] std::uint64_t framesBuilt() const
    {
        return m_framesBuilt.load(std::memory_order_relaxed);
    }

    // U12: what the main thread does for the VM thread while it waits for its frames, headless (capture(), resize()).
    // Set before start().
    struct MainServices
    {
        std::function<Image(WindowId)> capture;
        std::function<void(WindowId, float, float)> resize;
    };
    void setMainServices(MainServices services)
    {
        m_mainServices = std::move(services);
    }
    // U12: any thread: stops the script that runs (embed::Vm::interrupt()): the tests that take too long.
    void interrupt();

    // The functions below run on the VM thread (the logic).

    [[nodiscard]] embed::Vm& vm()
    {
        return *m_vm;
    }
    // The time of the frame being built, or of the last one.
    [[nodiscard]] const FrameTime& time() const
    {
        return m_time;
    }
    // Asks for a frame: Logic::frame() at the next tick.
    void requestFrame();
    // Opens a window (the main thread makes it; a WindowChanged tells its geometry) and returns its id.
    WindowId openWindow(const WindowOptions& options);
    // U18: changes an open window.
    void setTitle(WindowId window, const std::string& title);
    void setSize(WindowId window, float width, float height);
    void setResizable(WindowId window, bool resizable);
    // U22: the size the user does not go below (0: none).
    void setMinimumSize(WindowId window, float width, float height);
    // U24: the window it belongs to (0: none) and whether it is modal.
    void setParent(WindowId window, WindowId parent, bool modal);
    // U29: the name under which the window is remembered: read when the main thread is told of the window (its place and
    // size of the last time), written when it closes.
    void setRemember(WindowId window, std::string name);
    // U29: the folder of the data of the application (shared with the main thread).
    [[nodiscard]] const std::shared_ptr<DataFolder>& dataFolder() const
    {
        return m_dataFolder;
    }
    // U29: the program may read the files (and write them with `write`), and what is inside them when they are folders:
    // the user gave them (a dialog, a drop).
    void grantAccess(const std::vector<std::string>& paths, bool write);
    // U29: writes the place and size of a window remembered (when it closes, at the end).
    void rememberWindow(const WindowState& state);
    void raiseWindow(WindowId window);
    // U24: the window of the application that a popup belongs to, through the other popups; any other window is its own.
    [[nodiscard]] WindowId applicationWindow(WindowId window) const;
    // U24: the modal window that keeps the user from this one, 0 when none does.
    [[nodiscard]] WindowId blockedBy(WindowId window) const;
    // U24: called for each window of the application that closes, also with the one it belongs to.
    void setOnWindowClosed(std::function<void(WindowId)> onWindowClosed)
    {
        m_onWindowClosed = std::move(onWindowClosed);
    }

    // U24: shows a dialog of the system; the function is called with the answer in a later event. Its id, for
    // forgetDialog(): nobody waits for the answer any more.
    std::uint64_t showDialog(DialogRequest request, std::function<void(const DialogAnswer&)> function);
    void forgetDialog(std::uint64_t id);
    struct PendingDialog
    {
        std::uint64_t id = 0;
        DialogRequest request;
        std::function<void(const DialogAnswer&)> function;
    };
    [[nodiscard]] const std::vector<PendingDialog>& dialogs() const
    {
        return m_dialogs;
    }
    // Headless: the answer to the dialog that waits (the oldest), or to the next one shown.
    void answerDialog(DialogAnswer answer);
    // U24: headless, the user asks to close the window (its button).
    void requestClose(WindowId window);
    // Main thread: the answer to commands::ShowDialog.
    void postDialogAnswer(std::uint64_t id, DialogAnswer answer);

    // U27: the desktop outside the windows (window/desktop.h). Headless nothing is shown: what the program shows is kept
    // here, and the tests answer for the user (chooseInTray(), answerNotification()).
    // Shows a tray icon (tray 0: a new one) or changes it; chosen is called with the id of an entry of its menu that the
    // user chose. Returns its id. While a tray icon is shown the application does not quit when its last window closes.
    TrayId setTray(TrayId tray, TrayData data, std::function<void(std::uint64_t)> chosen);
    // Removes it; the last one, without windows, quits the application (ApplicationOptions::quitOnLastWindowClosed).
    void removeTray(TrayId tray);
    struct TrayState
    {
        TrayId id = 0;
        TrayData data;
        std::function<void(std::uint64_t)> chosen;
    };
    [[nodiscard]] const std::vector<TrayState>& trays() const
    {
        return m_trays;
    }
    // An entry of the menu of the tray chosen, as by the user (the tests; events::TrayChosen).
    void chooseInTray(TrayId tray, std::uint64_t entry);
    // Shows a notification; the function is called once, in a later event, with what happened to it (clicked, a button,
    // closed, or failed). Its id, for closeNotification(): taken back (the function is not called).
    std::uint64_t showNotification(NotificationRequest request,
                                   std::function<void(const NotificationAnswer&)> function);
    void closeNotification(std::uint64_t id);
    struct ShownNotification
    {
        std::uint64_t id = 0;
        NotificationRequest request;
        std::function<void(const NotificationAnswer&)> function;
    };
    // The notifications shown and not answered yet, in order.
    [[nodiscard]] const std::vector<ShownNotification>& notifications() const
    {
        return m_notifications;
    }
    // What happened to a notification shown (the tests, and the main thread through postNotificationAnswer()).
    void answerNotification(std::uint64_t id, const NotificationAnswer& answer);
    // Any thread: the answer of the system.
    void postNotificationAnswer(std::uint64_t id, NotificationAnswer answer);
    // The system can show notifications: headless always (the tests see them), else platform::notificationsSupported().
    [[nodiscard]] bool notificationsSupported() const;
    // The number on the icon of the application (0: none).
    void setBadge(int count);
    [[nodiscard]] int badge() const
    {
        return m_badge;
    }
    // The progress shown on the icon of the window in the taskbar (value from 0 to 1).
    void setProgress(WindowId window, TaskbarProgress state, float value);

    // Closes the window; the last one quits the application (ApplicationOptions::quitOnLastWindowClosed).
    void closeWindow(WindowId window);
    [[nodiscard]] const WindowState* window(WindowId window) const;
    [[nodiscard]] const std::vector<WindowState>& windows() const
    {
        return m_windows;
    }
    // The background of the window; a change asks for a frame (outside Logic::frame(), whose changes are in the frame
    // being built).
    void setBackground(WindowId window, const Color& color);
    // U07: the items of the window (valid until the window closes), nullptr for a window that is not open. A change
    // of an item asks for a frame.
    [[nodiscard]] Scene* scene(WindowId window);
    // The fonts of the texts of the scenes (made at the first window, ApplicationOptions::fonts).
    [[nodiscard]] FontCollection& fonts();
    // U13: the reactive graph of the items (docs/reactive.md): its bindings are updated before the layout of each scene,
    // its effects before each frame; something waiting asks for a frame, its errors go to the log.
    [[nodiscard]] ReactiveGraph& graph()
    {
        return *m_graph;
    }
    // U15: the clock of the animations (docs/animations.md): advanced at the start of each frame; a running animation asks
    // for the next frame, or for a wake at its end when the render thread runs it; those of a hidden window wait.
    [[nodiscard]] Animator& animator()
    {
        return *m_animator;
    }
    // U12: the frame asked is only for animations that loop forever (the tests do not wait for them).
    [[nodiscard]] bool onlyEndlessAnimations() const;
    // U22: the clipboard, the timers and the conventions of the platform for the items (items/scenehost.h).
    [[nodiscard]] SceneHost& host()
    {
        return *m_host;
    }
    // U20: how the application looks: what the program, the tools and the system ask.
    [[nodiscard]] Appearance& appearance()
    {
        return m_appearance;
    }
    // Quits the application.
    void quit(int exitCode = 0);
    void log(LogLevel level, std::string_view message) const;
    [[nodiscard]] const ApplicationOptions& options() const
    {
        return m_options;
    }

    // U10: the clock of the frames now (seconds since the start; headless the virtual time of the last tick).
    [[nodiscard]] double now() const;
    // U10: calls the function once, at the first tick at or after the delay (seconds, on the clock of the frames:
    // virtual headless, so two runs fire the same timers in the same frames), before the frame of that tick is built.
    // Timers due at the same tick fire in the order of their times, then of their start. The function may start and
    // stop timers; a timer it starts counts its delay from when the firing one was due (a cadence that does not drift).
    // repeating: it fires every delay until it is stopped (U06: started again with the same id, just before its
    // function runs; told to the tests, timers()).
    // U22: background: nothing waits for it, it only decorates (the caret that blinks): not in timers().
    TimerId startTimer(double delay, std::function<void()> function, bool repeating = false, bool background = false);
    void stopTimer(TimerId timer);
    [[nodiscard]] bool hasTimer(TimerId timer) const;
    // U10: handles the events until the thread stops (an event loop inside the logic: `ui::run()` of a script, which
    // runs in Logic::start()); then the thread stops when the logic returns. Nothing when it stopped already.
    void runEventLoop();
    // U37: around what the logic does by itself, outside of the events, for the next frame (the start of the program): the
    // profile of the frames counts it, until the thread waits.
    class Work
    {
    public:
        explicit Work(VmThread& thread) : m_thread(thread)
        {
            m_thread.workStarts();
        }
        ~Work()
        {
            m_thread.workEnds();
        }
        Work(const Work&) = delete;
        Work& operator=(const Work&) = delete;

    private:
        VmThread& m_thread;
    };
    // U31: the event loops that run return after the event being handled (the thread does not stop): the logic does
    // something between two of them (the hot reload runs the program again).
    void leaveEventLoop()
    {
        m_leaving = m_loopDepth > 0;
    }

    // U12: the logic drives the frames itself, one at a time, headless (the tests of the applications, testing/): a step
    // handles the events up to the next tick and builds its frame, then waits for the tick after it, so that between two
    // steps the main thread has drawn the frame, done what it was asked and sleeps: the runs are the same every time. The
    // first step only waits for the first tick. False when the application is ending. The tick that waits is answered by
    // the event loop.
    bool step();
    // U12: an input simulated by the logic, handled at once as one that came through the queue.
    void dispatchInput(WindowId window, const InputEvent& input);
    // U28: what a screen reader asks of a node of the accessibility tree of the window (items/accessibility.h), done as a
    // user would: a click is the click of the control (or one at its center), an increment the key Up with the focus on
    // it, opening a row of a tree the key Right; the item does the others itself (Item::accessibleAction(): the value of a
    // text box). False, with why, when the node is gone or does not take the action.
    bool performAccessibleAction(WindowId window, const AccessibleActionRequest& request, std::string& error);
    // U28: a screen reader came to the window (its main thread was asked by AccessKit) or went: while one is there each
    // frame sends the changes of the accessibility tree (WindowContent::accessibility), the whole tree first.
    void setAccessibilityActive(WindowId window, bool active);
    // U12: headless, the main thread waiting: the pixels of the window in its last frame (empty without a GPU device),
    // and a new size of the window (told with the next step).
    [[nodiscard]] Image capture(WindowId window);
    void resize(WindowId window, float logicalWidth, float logicalHeight);
    // U12: a frame was asked and not built yet.
    [[nodiscard]] bool frameRequested() const
    {
        return m_frameRequested;
    }
    // U12: the timers that wait, by due time.
    struct TimerState
    {
        double due = 0;
        double delay = 0;
        // Started again each time it fires.
        bool repeating = false;
    };
    [[nodiscard]] std::vector<TimerState> timers() const;

    [[nodiscard]] bool stopped() const
    {
        return m_stopped;
    }
    // The events are being handled (inside runEventLoop(), or after Logic::start()): runEventLoop() would nest.
    [[nodiscard]] bool handlingEvents() const
    {
        return m_loopDepth > 0;
    }

private:
    static int SDLCALL entry(void* self);
    void run();
    // Runs a function of the logic: an exception is logged and quits the application with 1 (m_failed).
    template <typename Function>
    void guard(Function&& function);
    // Waits for the events and handles them until Stop (m_stopped).
    void processEvents();
    // An event of the queue; false at Stop (m_stopped).
    bool processEvent(const Event& event);
    // Handles the events until a tick, which waits (m_waitingTick); false at Stop.
    bool waitForNextTick();
    void fireTimers(double seconds);
    // Tells the main thread when the next timer is due (commands::WakeAt), when that changed.
    void scheduleWake();
    // False after Stop.
    bool handle(const Event& event);
    void onTick(const events::Tick& tick);
    WindowState* findWindow(WindowId window);
    void addWindow(WindowId id, const WindowGeometry& geometry);
    void forgetWindow(WindowId window);
    void tellWindows();
    // U24: of an open window, its popups and the windows that belong to it, before it.
    void closeChildren(WindowId window);
    // An input that a modal window keeps from the window.
    [[nodiscard]] bool blocks(WindowId window, const InputEvent& input) const;
    // The text input of a popup is the one of the window of the application, the area in its units.
    [[nodiscard]] Point popupOffset(WindowId window) const;
    void deliverDialog(std::uint64_t id, const DialogAnswer& answer);
    void sceneChanged();
    // U13: the effects and the bindings of the graph, and the layouts they change, before the frame is built.
    void settleGraph();
    // U24: the layouts, the hover and the popups of every window, before the changes of the frame are written.
    void prepareScenes();

    Logic& m_logic;
    ApplicationOptions m_options;
    WindowId m_nextWindowId;
    SDL_Thread* m_thread = nullptr;
    EventQueue<Event> m_events;
    // The thread that made it, the one producer of the ring of m_events.
    std::thread::id m_producer = std::this_thread::get_id();
    FrameExchange m_exchange;
    CommandQueue m_commands;
    std::atomic<std::uint64_t> m_framesBuilt{0};

    MainServices m_mainServices;
    // Guards m_vm for interrupt().
    std::mutex m_vmMutex;

    // The state of the VM thread.
    std::unique_ptr<embed::Vm> m_vm;
    std::shared_ptr<DataFolder> m_dataFolder;
    // U31: leaveEventLoop().
    bool m_leaving = false;
    // U12: step().
    std::optional<events::Tick> m_waitingTick;
    // U13: gone at the end of the thread, after the scenes: the functions of its bindings hold values of the VM, which
    // belong to this thread (an item that outlives it forgets its nodes).
    std::unique_ptr<ReactiveGraph> m_graph = std::make_unique<ReactiveGraph>();
    // U15: after the graph (its writes keep the bindings), gone before it.
    std::unique_ptr<Animator> m_animator = std::make_unique<Animator>();
    Appearance m_appearance;
    // U22: the host of the scenes, and the texts of the clipboard that arrived (under the mutex), with who asked for them.
    class Host;
    std::unique_ptr<SceneHost> m_host;
    std::mutex m_clipboardMutex;
    std::vector<std::pair<std::uint64_t, MimeData>> m_clipboardAnswers;
    // U26: the data of the drops (under the mutex).
    std::vector<std::pair<std::uint64_t, MimeData>> m_drops;
    std::uint64_t m_nextDrop = 1;
    // U26: the formats last told by the main thread (under the mutex).
    std::optional<std::pair<std::vector<std::string>, std::vector<std::string>>> m_clipboardFormats;
    // U32.
    std::mutex m_callsMutex;
    std::deque<std::function<void(VmThread&)>> m_calls;
    std::vector<std::pair<std::uint64_t, std::function<void(const MimeData&)>>> m_clipboardRequests;
    std::uint64_t m_nextClipboardRequest = 1;
    // U24: the dialogs of the system shown; the answers that came (under the mutex of the clipboard), those given before
    // their dialog.
    std::vector<PendingDialog> m_dialogs;
    std::vector<std::pair<std::uint64_t, DialogAnswer>> m_dialogAnswers;
    std::vector<DialogAnswer> m_nextAnswers;
    std::uint64_t m_nextDialog = 1;
    std::function<void(WindowId)> m_onWindowClosed;
    // U27: the tray icons and the notifications shown, the answers that came (under the mutex of the clipboard).
    std::vector<TrayState> m_trays;
    TrayId m_nextTray = 1;
    std::vector<ShownNotification> m_notifications;
    std::vector<std::pair<std::uint64_t, NotificationAnswer>> m_notificationAnswers;
    std::uint64_t m_nextNotification = 1;
    int m_badge = 0;
    void deliverNotification(std::uint64_t id, const NotificationAnswer& answer);
    // The windows opened and closed so far.
    std::uint64_t m_windowChanges = 0;
    // U24: the references of the items, one count for every window.
    std::shared_ptr<std::uint64_t> m_references = std::make_shared<std::uint64_t>(0);
    // U05: decodes the images of the windows (not headless), its results delivered by events::ImagesLoaded.
    std::unique_ptr<ImageLoader> m_loader;
    std::unique_ptr<FontCollection> m_fonts;
    std::vector<WindowState> m_windows;
    // U12: the scenes of the windows closed while an event is handled: the one that closes its own window (a button) is
    // still used by the dispatch of the event. They go at its end.
    std::vector<std::unique_ptr<Scene>> m_closedScenes;
    int m_eventDepth = 0;
    FrameTime m_time;
    double m_lastFrameSeconds = -1;
    bool m_frameRequested = false;
    bool m_requestPosted = false;
    // Inside Logic::frame().
    bool m_building = false;
    bool m_quitting = false;
    // The logic threw: the thread only answers the ticks until Stop.
    bool m_failed = false;
    // U10: Stop arrived.
    bool m_stopped = false;
    std::uint64_t m_clockStart = 0;
    struct Timer
    {
        TimerId id;
        double due;
        double delay;
        bool repeating;
        bool background;
        std::function<void()> function;
    };
    // The due time of a timer started now (from the one firing, if any).
    [[nodiscard]] double nextDue(double delay) const;
    // Into m_timers, in order.
    void scheduleTimer(Timer timer);
    // By due time, then id; those due in the tick being handled.
    std::vector<Timer> m_timers;
    std::vector<Timer> m_due;
    double m_tickSeconds = 0;
    int m_loopDepth = 0;
    TimerId m_nextTimer = 1;
    // The time told to the main thread (commands::WakeAt), negative: none.
    double m_wakeAt = -1;
    bool m_firingTimers = false;
    // The due time of the timer firing (the start of the timers it starts).
    double m_firingDue = 0;
    // U06: the frames are timed (ApplicationOptions::profile); the one being built.
    const bool m_profiling;
    VmFrameProfile m_profile;
    // U37: what was done since the last frame (the events, the ticks without a frame), from its first start to its last
    // end, while one runs (m_working).
    void workStarts();
    void workEnds();
    void beginWork();
    void endWork(bool events);
    void waitForEvents();
    VmFrameProfile m_work;
    std::optional<std::chrono::steady_clock::time_point> m_workStart;
    std::chrono::steady_clock::time_point m_workBegin;
    std::chrono::steady_clock::time_point m_workEnd;
    bool m_working = false;
    [[nodiscard]] std::uint64_t allocations() const
    {
        return m_options.profile.allocations != nullptr ? m_options.profile.allocations() : 0;
    }
};

} // namespace ikizama::gui
