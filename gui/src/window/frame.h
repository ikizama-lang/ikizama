#pragma once

// U02: what the VM thread gives the main thread for each frame (DU5), and the exchange of the two. The VM thread builds
// a FrameSnapshot of every open window; the main thread draws the windows whose content changed. The content of a
// window is its background color and the changes of its scene graph since the frame before (U07: a SceneDelta, which
// the main thread applies to its copy of the nodes, render/scenegraph.h).
#include "items/accessibility.h"
#include "render/color.h"
#include "render/scenegraph.h"
#include "window/events.h"
#include "window/profile.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <utility>
#include <vector>

namespace ikizama::gui {

// U28: the changes of the accessibility tree of a window (items/accessibility.h) for the screen readers, sent only while
// one is there (VmThread::setAccessibilityActive()): the nodes new or changed since the frame before, or all of them.
struct AccessibilityUpdate
{
    // The whole tree (the first after a screen reader came, a window opened): a node not in it is gone.
    bool full = false;
    // Something changed: these nodes, or the focus.
    bool changed = false;
    std::vector<AccessibleNode> nodes;
    std::uint64_t root = 0;
    std::uint64_t focus = 0;

    [[nodiscard]] bool empty() const
    {
        return !changed;
    }
    void clear()
    {
        full = false;
        changed = false;
        nodes.clear();
    }
    // This update follows an older one that the main thread never took: the older nodes go first (a node in both is
    // the newer one, the screen reader takes the last).
    void follow(AccessibilityUpdate& older);
};

struct WindowContent
{
    WindowId window = 0;
    // Changes whenever the content changes: the main thread draws a window again only when its version is not the one
    // it drew (or the system asks, an expose or a new size).
    std::uint64_t version = 0;
    Color background;
    // The changes of the scene graph of the window (drawn over the background, in logical units); empty when nothing
    // changed. Consumed by the main thread (SceneGraph::apply()).
    SceneDelta delta;
    // U28: consumed by the main thread (Window::receive()).
    AccessibilityUpdate accessibility;
};

struct FrameSnapshot
{
    // The tick this frame answers and its time.
    FrameTime time;
    // The open windows (a window the VM closed is not here). Filled by assignment, so that the render lists keep their
    // memory from frame to frame.
    std::vector<WindowContent> windows;
    // U06: what building it cost (ApplicationOptions::profile).
    VmFrameProfile profile;

    [[nodiscard]] const WindowContent* find(WindowId window) const
    {
        for (const WindowContent& content : windows) {
            if (content.window == window) {
                return &content;
            }
        }

        return nullptr;
    }
    [[nodiscard]] WindowContent* find(WindowId window)
    {
        return const_cast<WindowContent*>(std::as_const(*this).find(window));
    }
    // U07: this snapshot follows an older one that the main thread never took: the older deltas go before these ones,
    // so that no change is lost.
    void follow(FrameSnapshot& older);
};

// The double buffer between the two threads: the VM thread fills its snapshot (back()) and publishes it, the main
// thread takes the latest one published. publish() and take() swap snapshots under a mutex held for the swap only: one
// point of synchronization per frame on each side, neither thread waits for the other's work, and the snapshots are
// reused (their vectors keep their capacity: no allocation per frame once the sizes are reached).
//
// Every Tick gets an answer, publish() or acknowledge() (nothing to draw), so that the main thread knows when it can
// send the next one; headless it waits for it (waitForTick()), which makes the runs deterministic.
class FrameExchange
{
public:
    // The VM thread's snapshot, to fill before publish().
    [[nodiscard]] FrameSnapshot& back()
    {
        return m_back;
    }
    // VM thread: back() becomes the latest snapshot, the answer to its tick.
    void publish();
    // VM thread: the answer to the tick, without a new snapshot.
    void acknowledge(std::uint64_t tick);

    // Main thread: the latest snapshot published since the previous take(), or nullptr. Valid until the next take();
    // its deltas are the main thread's to consume. Two snapshots published without a take() between them are merged
    // (FrameSnapshot::follow()): every delta reaches the main thread.
    [[nodiscard]] FrameSnapshot* take();
    // Main thread: the last tick answered.
    [[nodiscard]] std::uint64_t answeredTick() const;
    // Main thread: waits until the tick is answered; false after the timeout. Meanwhile it runs the functions of
    // callMain().
    bool waitForTick(std::uint64_t tick, std::chrono::nanoseconds timeout);

    // U12: VM thread, headless: runs the function on the main thread, which waits (or is about to) for the answer to a
    // tick in waitForTick(), and returns when it has run: the pixels of a window, a new size. False when the main thread
    // is not going to wait any more (close()).
    bool callMain(std::function<void()> function);
    // Main thread: no more waitForTick(): a callMain() waiting returns.
    void close();

    // Called by publish() and acknowledge() on the VM thread, after the answer is visible (the application wakes the
    // main thread with an event of SDL). Set before the threads start.
    void setOnAnswer(std::function<void()> onAnswer)
    {
        m_onAnswer = std::move(onAnswer);
    }

private:
    void answered(std::uint64_t tick);

    mutable std::mutex m_mutex;
    std::condition_variable m_answered;
    FrameSnapshot m_back;
    FrameSnapshot m_middle;
    FrameSnapshot m_front;
    bool m_fresh = false;
    std::uint64_t m_answeredTick = 0;
    // U12: callMain().
    std::function<void()> m_call;
    std::condition_variable m_called;
    bool m_calling = false;
    bool m_closed = false;
    std::function<void()> m_onAnswer;
};

} // namespace ikizama::gui
