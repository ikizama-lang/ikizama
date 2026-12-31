#pragma once

// U09: the input of a window on the VM thread (docs/input.md): one router per scene. Every input of the window enters
// here, from SDL and from the tests alike (DU14). The router
// - finds the items under a pointer: the stack of the visible items whose shape contains the point, from the topmost,
//   inside the clips of their ancestors, without the disabled and the input-transparent ones (and their children);
// - delivers a press to the first item of the stack that accepts the button and does not ignore it, which grabs the
//   pointer until the release; the ancestors that filter see the events first and may take the grab (a Flickable);
// - keeps the hover (the topmost item that takes input and its ancestors), the cursor, the clicks in a row;
// - delivers the wheel and the pinch down the stack until an item accepts them, the keys and the text to the focus item
//   and up to its ancestors; an unaccepted Tab moves the focus along the chain of Tab;
// - keeps the focus of the window: the focus item, the focus scopes, the active window, the visible focus.
//
// The picking of the tools (DU15) is separate: pick() gives every item under a point, disabled or transparent too.
#include "items/dragdrop.h"
#include "items/input.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace ikizama::gui {

class DragSession;
class Item;
class Scene;

struct PickOptions
{
    // Also the items hidden (and their children); never those out of the clips of their ancestors.
    bool hidden = false;
    // Only the items for which it is true (all when empty); the children of an item left out are still picked.
    std::function<bool(const Item&)> filter;
};

class InputRouter
{
public:
    explicit InputRouter(Scene& scene);

    InputRouter(const InputRouter&) = delete;
    InputRouter& operator=(const InputRouter&) = delete;

    // An input of the window.
    void dispatch(const InputEvent& input);

    // The items under the point (window units) that take input, from the topmost.
    [[nodiscard]] std::vector<Item*> itemsAt(Point point);
    // DU15: every item under the point, from the topmost (the root last), whatever its input.
    [[nodiscard]] std::vector<Item*> pick(Point point, const PickOptions& options = {});

    // The focus.
    [[nodiscard]] Item* focusItem() const
    {
        return m_focus;
    }
    // Gives the focus to the item (nullptr: none), which must be in the scene, visible and enabled; a focus scope
    // passes it on (Item::forceActiveFocus()). False when the item cannot take it.
    bool setFocus(Item* item, FocusReason reason);
    // Moves the focus to the next (or previous) item of the chain of Tab; false when there is none.
    bool focusNext(bool backward = false);
    // The items of the chain of Tab, in order.
    [[nodiscard]] std::vector<Item*> tabChain() const;
    [[nodiscard]] bool isWindowActive() const
    {
        return m_windowActive;
    }
    [[nodiscard]] bool isFocusVisible() const
    {
        return m_focusVisible;
    }
    // U25: the last input was a key (not a pointer).
    [[nodiscard]] bool lastInputFromKeyboard() const
    {
        return m_lastInputKeyboard;
    }
    // U25: the mouse, pressed and grabbed by nobody, is grabbed by the item (a menu opened by the press): the moves and the
    // release go to it. False when it is not pressed, or grabbed already.
    bool takeMouseGrab(Item& item);

    // The pointers.
    // The item that grabs the pointer (the mouse: type Mouse, id 0), nullptr when none.
    [[nodiscard]] Item* grabber(PointerType type = PointerType::Mouse, std::uint64_t id = 0) const;
    // Where the mouse is in the window, if it is in it.
    [[nodiscard]] bool hasPointer() const
    {
        return m_mouseInside;
    }
    [[nodiscard]] Point pointerPosition() const
    {
        return m_mousePosition;
    }
    // U25: where the mouse is, also while it is pressed and before the hover follows it.
    [[nodiscard]] Point mousePosition() const;
    [[nodiscard]] CursorShape cursor() const
    {
        return m_cursor;
    }

    // U26: a drag over the window (items/dragdrop.h): of the system or of the application, at the point (window units).
    // It goes to the topmost item under the point that accepts drops and takes it (the one that took it keeps it while it
    // is under the point); the action that the target would do (None: refused there).
    DropAction dragOver(const DragInfo& drag, Point position);
    // The drag left the window, or was cancelled.
    void dragLeave();
    // The drag is released at the point: the target receives the drop; the action it did (None: refused, nothing done).
    DropAction dragDrop(const DragInfo& drag, Point position);
    // U26: the cursor while a drag of the application that started in the window runs (nullopt: the one of the items).
    void setDragCursor(std::optional<CursorShape> cursor);
    // A drag of the application starts from the window: nothing is hovered until it ends.
    void dragStarted();
    // The item that takes the drag over the window (nullptr: none), and its action.
    [[nodiscard]] Item* dropTarget() const
    {
        return m_dropTarget;
    }
    [[nodiscard]] DropAction dropAction() const
    {
        return m_dropAction;
    }
    // The action of the last drop on the window (None: refused).
    [[nodiscard]] DropAction lastDropAction() const
    {
        return m_lastDrop;
    }

    // What the window does about the input (the commands of the VM thread to the main thread).
    void setOnCursor(std::function<void(CursorShape)> onCursor)
    {
        m_onCursor = std::move(onCursor);
    }
    // U22: the text input of the window follows the focus item. The same state told again: it starts again, what the input
    // method was composing is dropped (the focus went from a field to another one, restartTextInput()).
    void setOnTextInput(std::function<void(const TextInputState&)> onTextInput)
    {
        m_onTextInput = std::move(onTextInput);
    }
    // U22: where the text goes in the window (Item::textInputArea()).
    void setOnTextInputArea(std::function<void(const Rect&)> onTextInputArea)
    {
        m_onTextInputArea = std::move(onTextInputArea);
    }

    // U24: the window of a popup opened from another: the focus is shown as in that one.
    void continueFrom(const InputRouter& other)
    {
        m_lastInputKeyboard = other.m_lastInputKeyboard;
        m_modifiers = other.m_modifiers;
    }
    // U24: says again what the text input of the window is (setOnTextInput()): it had been given to a popup, or is.
    void tellTextInput();

    // Called by the scene and the items.
    // The item leaves the scene (before its children are out of the tree): what the router holds of it goes.
    void itemLeaving(Item& item);
    // The item was hidden, disabled or made transparent: the grabs, the hover and the focus inside it go.
    void itemLost(Item& item);
    // After the layout of a frame: the items under a still mouse may have moved (the hover follows them).
    void refreshHover();
    // The cursor of an item changed.
    void cursorChanged();
    // U22: what the item says of the text it takes changed (acceptsTextInput(), textInputPurpose()).
    void textInputChanged(const Item& item);
    // U22: the item took the text being composed for itself: the input method starts again with nothing.
    void restartTextInput(const Item& item);
    // U22: after the layout of a frame: where the text goes.
    void refreshTextInputArea();

private:
    struct Pointer
    {
        PointerType type = PointerType::Mouse;
        std::uint64_t id = 0;
        Item* grabber = nullptr;
        Point position;
        MouseButtons buttons = buttons::None;
        // Where and when the last press was, and its clicks, to count the next one.
        Point pressPosition;
        double pressTime = -1e9;
        MouseButtons pressButton = buttons::None;
        std::uint8_t clicks = 0;
    };

    void dispatchPointer(const PointerInput& input);
    void dispatchWheel(const WheelInput& input);
    void dispatchPinch(const PinchInput& input);
    void dispatchKey(const KeyInput& input);
    void dispatchText(const TextInput& input);
    void dispatchComposition(const CompositionInput& input);
    void windowFocus(bool active);
    void dispatchDrop(const DropInput& input);
    // U25: the item and its parents, until one takes the event.
    bool requestContextMenu(Item* item, Point scenePosition, bool keyboard, Modifiers modifiers);

    Pointer& pointer(PointerType type, std::uint64_t id);
    void releasePointer(PointerType type, std::uint64_t id);
    void press(Pointer& pointer, const PointerInput& input);
    // Delivers a move or a release to the grabber through the ancestors that filter; false when the grab is gone.
    void deliverGrabbed(Pointer& pointer, const PointerInput& input);
    // The ancestors of the target that filter, outermost first: true when one took the grab.
    bool filter(Pointer& pointer, Item& target, const PointerInput& input);
    void cancelGrab(Pointer& pointer);
    void updateHover(Point position, bool inside, const PointerInput* input);
    void setHovered(std::vector<Item*> items, const PointerInput* input);
    void updateCursor();
    void clickFocus(Item* target);
    void notifyFocus(Item* item, FocusReason reason);
    void setFocusItem(Item* item, FocusReason reason);
    void updateTextInput();
    [[nodiscard]] PointerEvent pointerEvent(const Item& item, const PointerInput& input, const Pointer& pointer) const;
    [[nodiscard]] double timeOf(double time) const;
    [[nodiscard]] Item* hitTarget(Point point);

    Scene& m_scene;
    std::vector<Pointer> m_pointers;
    // The hover, from the topmost, and the topmost item under the mouse that takes input.
    std::vector<Item*> m_hovered;
    Item* m_target = nullptr;
    bool m_mouseInside = false;
    Point m_mousePosition;
    Modifiers m_modifiers = modifiers::None;
    CursorShape m_cursor = CursorShape::Arrow;
    Item* m_focus = nullptr;
    bool m_windowActive = true;
    bool m_focusVisible = false;
    bool m_lastInputKeyboard = false;
    // U25: Alt is held, and nothing else was pressed since.
    bool m_altAlone = false;
    TextInputState m_textInput;
    // The item the text input was started for.
    Item* m_textInputItem = nullptr;
    Rect m_textInputArea;
    // The pieces of a composition that came.
    std::string m_composition;
    std::function<void(CursorShape)> m_onCursor;
    std::function<void(const TextInputState&)> m_onTextInput;
    std::function<void(const Rect&)> m_onTextInputArea;
    // U26: the drag of another application over the window.
    std::optional<DragInfo> m_externalDrag;
    Item* m_dropTarget = nullptr;
    DropAction m_dropAction = DropAction::None;
    DropAction m_lastDrop = DropAction::None;
    std::optional<CursorShape> m_dragCursor;
    // The drag of the application that follows a pointer of this window, nullptr when none.
    [[nodiscard]] DragSession* followingDrag(PointerType type, std::uint64_t id) const;
    // Scratch.
    std::vector<Item*> m_stack;
};

} // namespace ikizama::gui
