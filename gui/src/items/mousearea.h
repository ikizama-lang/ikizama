#pragma once

// U09: the MouseArea item (QML's): an invisible area that takes the presses of its buttons, tells the clicks and the
// double clicks, follows the hover, takes the wheel and the pinch when asked, sets a cursor and drags an item. The one
// input item of the library for the pointer: QML's handlers (TapHandler, DragHandler, HoverHandler) would be a second
// way to do the same things (docs/input.md).
#include "items/item.h"
#include "items/signal.h"

#include <limits>
#include <memory>

namespace ikizama::gui {

enum class DragAxis : std::uint8_t {
    X,
    Y,
    XY,
};

// What the MouseArea drags: the target moves with the pointer, inside the bounds (in the units of its parent).
struct DragOptions
{
    std::weak_ptr<Item> target;
    DragAxis axis = DragAxis::XY;
    float minimumX = -std::numeric_limits<float>::infinity();
    float maximumX = std::numeric_limits<float>::infinity();
    float minimumY = -std::numeric_limits<float>::infinity();
    float maximumY = std::numeric_limits<float>::infinity();
    // How far the pointer moves before the drag starts.
    float threshold = DragThreshold;
};

class MouseArea : public Item
{
public:
    MouseArea();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "MouseArea";
    }

    // The buttons it takes (Item::setAcceptedButtons(), Left by default); hover, wheel and pinch are off by default.
    void setHoverEnabled(bool enabled)
    {
        setAcceptsHover(enabled);
    }
    [[nodiscard]] bool hoverEnabled() const
    {
        return acceptsHover();
    }
    void setWheelEnabled(bool enabled)
    {
        setAcceptsWheel(enabled);
    }
    void setPinchEnabled(bool enabled)
    {
        setAcceptsPinch(enabled);
    }
    // A Flickable around it never takes its presses (QML's preventStealing).
    void setPreventStealing(bool prevent);
    [[nodiscard]] bool preventStealing() const
    {
        return m_preventStealing;
    }

    // A button is held (pressed in the area, until released or cancelled).
    [[nodiscard]] bool isPressed() const
    {
        return m_pressedButtons != buttons::None;
    }
    [[nodiscard]] MouseButtons pressedButtons() const
    {
        return m_pressedButtons;
    }
    // The pointer is in the area: hovered (with the hover on), or pressed and still inside.
    [[nodiscard]] bool containsPointer() const;
    // Where the pointer was last, in the units of the area.
    [[nodiscard]] Point pointerPosition() const
    {
        return m_position;
    }

    [[nodiscard]] const DragOptions& drag() const
    {
        return m_drag;
    }
    void setDrag(DragOptions drag);
    [[nodiscard]] bool isDragging() const
    {
        return m_dragging;
    }

    // U26: the drag that a press moved past the threshold starts: the one written in the area, else in its parent (the item
    // it covers); nullptr when none is enabled.
    [[nodiscard]] std::shared_ptr<Drag> startableDrag() const;

    // U20: a click of its left button at its center, as the keyboard clicks a control (nothing when it is disabled).
    void click();

    // The signals.
    Signal<const PointerEvent&> pressed;
    Signal<const PointerEvent&> released;
    // A press and a release of the same button in the area, without a drag. Every click: the second one of a double
    // click too (its event has clicks 2), then doubleClicked.
    Signal<const PointerEvent&> clicked;
    Signal<const PointerEvent&> doubleClicked;
    // The pointer moved while pressed, or over the area with the hover on.
    Signal<const PointerEvent&> positionChanged;
    Signal<> entered;
    Signal<> exited;
    // The press was taken away (a Flickable started to scroll, the area was hidden): no click.
    Signal<> canceled;
    Signal<> dragStarted;
    Signal<> dragFinished;
    Signal<const WheelEvent&> wheelMoved;
    Signal<const PinchEvent&> pinched;
    // pressed, containsPointer or dragging changed (the module ui of U10 turns it into its properties).
    Signal<> stateChanged;

    void describe(ItemDescription& description) const override;

protected:
    void pointerPressed(PointerEvent& event) override;
    void pointerMoved(PointerEvent& event) override;
    void pointerReleased(PointerEvent& event) override;
    void pointerCancelled() override;
    void hoverChanged() override;
    void hoverMoved(PointerEvent& event) override;
    void wheel(WheelEvent& event) override;
    void pinch(PinchEvent& event) override;

private:
    void finish(bool cancelled);
    // U14: tells the graph of the changes of pressed, containsPointer(), dragging and the position.
    void reportState();

    // The state last told to the graph.
    struct Reported
    {
        bool pressed = false;
        bool containsMouse = false;
        bool dragging = false;
        float x = 0;
        float y = 0;
    } m_reported;

    MouseButtons m_pressedButtons = buttons::None;
    Point m_position;
    Point m_pressScene;
    Point m_dragStart;
    bool m_inside = false;
    bool m_dragging = false;
    bool m_preventStealing = false;
    // U26: the press started a drag of the application (dragging until the release).
    bool m_dropDrag = false;
    DragOptions m_drag;
};

// U14: the properties of a MouseArea for the reactive graph, by their keys (the module ui reads and writes them), with
// those of an Item (hoverEnabled, wheelEnabled, pinchEnabled, acceptedButtons). The state follows the input.
struct MouseAreaProperties : ItemProperties
{
    static constexpr PropertyKey preventStealing{"preventStealing"};
    static constexpr PropertyKey drag{"drag"};
    static constexpr PropertyKey pressed{"pressed"};
    static constexpr PropertyKey containsMouse{"containsMouse"};
    static constexpr PropertyKey dragging{"dragging"};
    static constexpr PropertyKey mouseX{"mouseX"};
    static constexpr PropertyKey mouseY{"mouseY"};
};

} // namespace ikizama::gui
