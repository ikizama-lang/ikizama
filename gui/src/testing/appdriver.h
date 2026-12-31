#pragma once

// U12: the engine that uses an application without a person (DU14, docs/testing.md): it finds items with selectors,
// simulates the input where the input of the system enters (the router of the window), advances the virtual time one
// frame after the other and reads the tree and the pixels. The tests written in Ikizama (`ui::test`,
// module/testing.cpp) and whoever drives an application from outside (U12b) use it. On the VM thread, headless.
//
// Each action gives its events to the window one at a time, a frame (1/60 s) after each, as a quick person would: the
// handlers, the hover and the layout of one event are done when the next comes.
#include "items/accessibility.h"
#include "items/dragdrop.h"
#include "items/input.h"
#include "items/shortcut.h"
#include "render/geometry.h"
#include "render/image.h"
#include "testing/selector.h"
#include "window/events.h"
#include "window/options.h"

#include <ikizama/embed.h>

#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

class VmThread;

namespace apptest {

// The profile of the tests (DU14): the same trees and pixels on every machine and in every run. Headless (virtual time),
// only the embedded fonts, the scale given, the application goes on after its last window closes, the GPU only when the
// pixels are asked.
void applyTestProfile(ApplicationOptions& options, float scale = 1);

// An action that cannot be done.
class DriveError : public std::runtime_error
{
public:
    enum class Kind {
        // The application is not as the caller expects: no such item, an item covered, a wait that expired.
        Failure,
        // The call is wrong: a selector that is not valid, a key without a meaning.
        Usage,
        // A runtime error of a handler or of a timer of the application; code() is the one of the error.
        Application,
        // The application is ending.
        Stopped,
    };
    DriveError(Kind kind, const std::string& message, std::string code = {})
        : std::runtime_error(message)
        , m_kind(kind)
        , m_code(std::move(code))
    {
    }
    [[nodiscard]] Kind kind() const
    {
        return m_kind;
    }
    [[nodiscard]] const std::string& code() const
    {
        return m_code;
    }

private:
    Kind m_kind;
    std::string m_code;
};

// U25: in items/shortcut.h, shared with the shortcuts of the actions.
using gui::KeyChord;
using gui::parseKeyChord;
using gui::parseModifiers;

struct PointerOptions
{
    MouseButtons button = buttons::Left;
    Modifiers modifiers = modifiers::None;
    // Where in the item (its units); by default the center of what is visible of it.
    std::optional<Point> at;
};

// U12b: what keeps a press (button None: the pointer only) at the point of the window from reaching the item or one of
// its descendants: nullopt when nothing does; `by` the item over it, nullptr when nothing there takes a press.
struct Obstruction
{
    const Item* by = nullptr;
};
[[nodiscard]] std::optional<Obstruction> obstructionAt(Scene& scene,
                                                       const Item& item,
                                                       Point point,
                                                       MouseButtons button);

// U24: the windows of the application, with those of its popups.
[[nodiscard]] std::vector<SearchedWindow> searchedWindows(const VmThread& thread);

// U24: the pixels of a window with the popups that have windows of their own over it, as on the screen: the image is
// larger than the window where they go out of it.
struct WindowShot
{
    Image image;
    // Where the image starts, in the units of the window (0, or less).
    Point origin;
};

class AppDriver
{
public:
    explicit AppDriver(VmThread& thread);

    // The first frames, after the program made its windows: every window has its geometry.
    void start();

    // Time.
    // A frame: 1/60 s of virtual time, the timers due, the frame built when something changed.
    void frame();
    // The frames of at least these seconds.
    void advance(double seconds);
    // Frames until nothing is left to do: no change to draw, no animation, no `ui::after()` waiting. A repeating timer
    // is not waited for, but the frames it changes are; U15: nor an animation that loops forever. Past the limit (virtual seconds) an error that says what goes on.
    static constexpr double DefaultLimit = 5;
    void settle(double limit = DefaultLimit);
    // U15: frames until the animations that end have ended (not the timers; those that loop forever are not waited for).
    void finishAnimations(double limit = DefaultLimit);
    // Frames until the condition is true; `what` completes "... did not happen in 5000 ms" (called at the limit).
    void waitUntil(const std::function<bool()>& condition, double limit, const std::function<std::string()>& what);

    // Items. The layout is brought up to date before.
    [[nodiscard]] std::vector<Found> findAll(std::string_view selector);
    // Exactly one; none or several is an error that shows the candidates.
    [[nodiscard]] Found find(std::string_view selector);
    // An item the caller has.
    [[nodiscard]] Found found(Item& item);
    // Until exactly one item matches and is in the state (of statesOf()); `gone`: until none matches.
    void waitFor(std::string_view selector, const std::string& state, double limit);
    void updateLayout();
    [[nodiscard]] std::vector<SearchedWindow> windows();
    // The textual tree of every window, or of the item.
    [[nodiscard]] std::string tree(bool references = true);
    // U28: the accessibility tree of every window (items/accessibility.h), or of the item and its nodes.
    [[nodiscard]] std::string accessibilityTree(const Item* item = nullptr, const AccessibleTreeOptions& options = {});

    // Input. The item must be visible, enabled and not covered by another one where the pointer goes.
    void move(const Found& target, const PointerOptions& options = {});
    void press(const Found& target, const PointerOptions& options = {});
    // Releases the button held, where the pointer is.
    void release();
    void click(const Found& target, const PointerOptions& options = {});
    void doubleClick(const Found& target, const PointerOptions& options = {});
    // A drag with the left button: by a distance or onto another item, in small steps; it stops before the release, so
    // that nothing is thrown.
    void drag(const Found& target, Point distance, const PointerOptions& options = {});
    void drag(const Found& target, const Found& destination, const PointerOptions& options = {});
    // U26: data of another application (files, a text) dragged over the window from its top edge onto the item (at the
    // point of options.at, else the center of what is visible of it) and released there; the action of the item that
    // took the drop, None when nothing did.
    DropAction drop(const Found& target, MimeData data, const PointerOptions& options = {});
    // The wheel over the item: its content moves by the distance (right and down), at once.
    void scroll(const Found& target, Point distance);
    void pressKey(const KeyChord& chord);
    // The text typed at the keyboard, a key after the other, into the item with the focus.
    void typeText(std::string_view text);
    // U22: what an input method shows while it composes a text (a Japanese reading), at the caret of the item with the
    // focus; empty: it gave up. typeText() is its result.
    void compose(std::string_view text);
    // U22: the clipboard of the application, which is the one of the tests (in memory, items/scenehost.h).
    [[nodiscard]] std::string clipboardText();
    void setClipboardText(std::string_view text);
    void focus(const Found& target);
    // U28: what a screen reader asks of the node of the item (`click`, `increment`, `set-value` with its value), done
    // through the window as the reader does it (VmThread::performAccessibleAction()).
    void act(const Found& target, AccessibleAction action, const std::string& value = {});
    void resize(WindowId window, float width, float height);

    // U24: the answer to the dialog of the system that waits, or to the next one: the paths chosen, or the button; empty:
    // closed.
    void answerDialog(std::vector<std::string> values);
    // The dialogs that wait (describeDialog()).
    [[nodiscard]] std::vector<std::string> dialogs() const;
    // The user asks to close the window.
    void closeWindow(WindowId window);

    // U27: the desktop outside the windows, which a test does not show: the lines of the tray icons and their menus
    // (describeTray()); an entry of a menu chosen by the user, by its text or its path (`More > Settings`), in the tray
    // icon with the tool tip (empty: the only one); the notifications shown and not answered (describeNotification());
    // what the user does with the oldest one with the title: clicks it, clicks a button (action), or dismisses it; the
    // number of the badge.
    // tray() runs the effects of the graph first (the menus follow the program through one).
    [[nodiscard]] std::vector<std::string> tray();
    void chooseInTray(const std::string& entry, const std::string& toolTip);
    [[nodiscard]] std::vector<std::string> notifications() const;
    void answerNotification(const std::string& title, const std::string& action, bool dismiss);
    [[nodiscard]] int badge() const;

    [[nodiscard]] WindowShot shoot(WindowId window);
    // The pixels of a window, of the last frame; empty without a GPU device.
    [[nodiscard]] Image capture(WindowId window);
    [[nodiscard]] Image capture(const Found& target);

    // The module ui tells the engine what the program does.
    // A runtime error of a handler or of a timer: the action that ran it fails.
    void reportError(const embed::Error& error);
    // The errors reported that no action has told yet (they are told once).
    [[nodiscard]] std::optional<DriveError> takeError();
    // The program asked to quit (`ui::quit()`): remembered, the application goes on.
    void quit(int exitCode);
    // The exit code of the application if it has quit: asked by the program, or its last window closed (0).
    [[nodiscard]] std::optional<int> quitCode() const;

private:
    // A frame, or an event: the handlers it runs cannot use the engine to run others (m_running).
    void step();
    void send(WindowId window, const InputEvent& input);
    void throwPending();
    // Where the pointer goes on the item, after checking that it can. U21b: an item that a Flickable shows only in part
    // (or the point asked, not at all) is scrolled into view first, as a user would (`reveal`).
    [[nodiscard]] Point pointOn(const Found& target, const PointerOptions& options, bool press, bool reveal = true);
    void revealInFlickables(const Item& item, const PointerOptions& options);
    void checkUncovered(const Found& target, Point point, MouseButtons button);
    void moveTo(WindowId window, Point point, Modifiers modifiers);
    void pressAt(WindowId window, Point point, const PointerOptions& options, std::uint8_t clicks);
    void dragTo(WindowId window, Point from, Point to, const PointerOptions& options);
    [[nodiscard]] std::string activity();
    [[nodiscard]] Scene& scene(const Found& target);
    // The window that receives the keys: the one of the last input.
    [[nodiscard]] WindowId keyWindow();
    // U24: the item that has the keys of the window: in its popup, when that one has them.
    [[nodiscard]] Item* focusedItem(WindowId window) const;
    void checkNotBlocked(const Found& target) const;

    VmThread& m_thread;
    std::vector<embed::Error> m_errors;
    std::optional<int> m_quitCode;
    bool m_hadWindow = false;
    bool m_running = false;
    // The pointer: its window and position, the button held.
    WindowId m_window = 0;
    // U24: the window of the application of the last input, which has the keyboard.
    WindowId m_keyWindow = 0;
    Point m_position;
    MouseButtons m_held = buttons::None;
    Modifiers m_modifiers = modifiers::None;
};

} // namespace apptest
} // namespace ikizama::gui
