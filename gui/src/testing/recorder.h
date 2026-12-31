#pragma once

// U12b: `ikizama-gui --record <file> app.iki` (docs/testing.md "Recording a session"): the real use of an application, in
// its windows, written as commands of `ikizama-gui drive` with selectors that name the items as a person would (the
// clicks, the drags, the wheel, the keys, the text typed, the windows resized), not with positions; `ikizama-gui drive
// app.iki --script <file>` plays it again, `--to-test` makes a test of it. The user shows a bug once, and whoever has
// to fix it (a person, an assistant) has it in a file.
//
// The recorder sees each input on the VM thread before the router of the window, so the item a press is for is found
// in the state the user saw. The time between two actions becomes an `advance` only when the application had something
// that waits for the time (a timer, an animation).
#include "render/geometry.h"
#include "window/events.h"

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui {

class Item;
class VmThread;

namespace apptest {

class InputRecorder
{
public:
    // program: written in the comments at the start, as the command line that plays the recording again.
    explicit InputRecorder(std::string program, std::string file);

    // VM thread: an input of a window, before the router handles it; an event of the thread (a window resized).
    void input(VmThread& thread, WindowId window, const InputEvent& input);
    void event(VmThread& thread, const Event& event);

    // The commands recorded, with the actions not finished yet (any thread, once the VM thread has stopped).
    [[nodiscard]] std::string text();

private:
    struct Press
    {
        WindowId window = 0;
        MouseButtons button = buttons::None;
        Modifiers modifiers = modifiers::None;
        Point position;
        std::string selector;
        std::optional<Point> at;
        std::uint8_t clicks = 1;
        bool dragging = false;
    };

    void pointer(VmThread& thread, WindowId window, const PointerInput& input);
    void wheel(VmThread& thread, WindowId window, const WheelInput& input);
    void key(VmThread& thread, WindowId window, const KeyInput& input);
    // Before an action: the time that passed since the last one, and the text and the keys waiting.
    void beginAction(VmThread& thread, bool typing = false);
    // Whether the application waits for the time now (or still, with keep).
    void updateWaiting(VmThread& thread, bool keep);
    // The item a press on nothing that takes it gives the focus to, as a selector; empty: none.
    [[nodiscard]] std::string focusTargetOf(VmThread& thread, WindowId window, Point point) const;
    void flushTyping();
    void add(std::string line);
    // The item a press at the point is for, as a selector (with `--at` when its center would hit another item).
    [[nodiscard]] std::string targetOf(
        VmThread& thread, WindowId window, Point point, MouseButtons button, std::optional<Point>& at) const;

    std::string m_program;
    std::string m_file;
    std::mutex m_mutex;
    std::vector<std::string> m_lines;
    std::optional<Press> m_press;
    // The wheel turned over an item, not written yet.
    std::string m_scrollSelector;
    Point m_scroll;
    std::string m_typed;
    std::string m_keys;
    // The time (seconds of the clock of the frames) of the last action, and whether the application waited for the time
    // then.
    double m_lastAction = -1;
    bool m_waiting = false;
    // The logical sizes of the windows, to see them resized.
    std::vector<std::pair<WindowId, Size>> m_sizes;
};

// The key as the commands write it: `Ctrl+Shift+S`, `Return`, `F5`, `a`.
[[nodiscard]] std::string formatKeyChord(Key key, Modifiers modifiers);

} // namespace apptest
} // namespace ikizama::gui
