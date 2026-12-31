#include "items/mousearea.h"

#include "items/drag.h"
#include "items/scene.h"
#include "items/scenehost.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

MouseArea::MouseArea()
{
    setAcceptedButtons(buttons::Left);
}

void MouseArea::setPreventStealing(bool prevent)
{
    assignProperty(MouseAreaProperties::preventStealing, m_preventStealing, prevent);
    setKeepsGrab(prevent || m_dragging);
}

void MouseArea::setDrag(DragOptions drag)
{
    propertyWritten(MouseAreaProperties::drag);
    m_drag = std::move(drag);
    propertyChanged(MouseAreaProperties::drag);
}

std::shared_ptr<Drag> MouseArea::startableDrag() const
{
    for (const Item* item : {static_cast<const Item*>(this), static_cast<const Item*>(parent())}) {
        if (item != nullptr && item->drag() != nullptr && item->drag()->isEnabled()) {
            return item->drag();
        }
    }

    return nullptr;
}

void MouseArea::click()
{
    if (!isEffectivelyEnabled()) {
        return;
    }

    // A handler may take the area out of its tree.
    const std::shared_ptr<Item> keep = shared_from_this();
    PointerEvent event;
    event.position = {width() / 2, height() / 2};
    event.scenePosition = mapToScene(event.position);
    event.button = buttons::Left;
    event.clicks = 1;
    clicked.emit(event);
}

void MouseArea::reportState()
{
    // U14: before the signals, so that their handlers read the bindings up to date. The state is remembered even while
    // nothing observes the area: a binding made later compares with what it read.
    const bool pressed = isPressed();
    const bool inside = containsPointer();
    const auto report = [this](auto& reported, auto value, const PropertyKey& key) {
        if (reported != value) {
            reported = value;
            propertyChanged(key);
        }
    };
    report(m_reported.pressed, pressed, MouseAreaProperties::pressed);
    report(m_reported.containsMouse, inside, MouseAreaProperties::containsMouse);
    report(m_reported.dragging, m_dragging, MouseAreaProperties::dragging);
    report(m_reported.x, m_position.x, MouseAreaProperties::mouseX);
    report(m_reported.y, m_position.y, MouseAreaProperties::mouseY);
}

bool MouseArea::containsPointer() const
{
    return isPressed() ? m_inside : isHovered();
}

void MouseArea::pointerPressed(PointerEvent& event)
{
    const bool before = isPressed();
    m_pressedButtons |= event.button;
    m_position = event.position;
    m_inside = contains(event.position);

    if (!before) {
        m_pressScene = event.scenePosition;

        if (const auto target = m_drag.target.lock(); target != nullptr) {
            m_dragStart = {target->x(), target->y()};
        }

        // U26: a Flickable around it does not take a press that may start a drag.
        if (event.button == buttons::Left && startableDrag() != nullptr) {
            setKeepsGrab(true);
        }
    }

    reportState();
    pressed.emit(event);

    if (!before) {
        stateChanged.emit();
    }
}

void MouseArea::pointerMoved(PointerEvent& event)
{
    m_position = event.position;
    const bool inside = contains(event.position);
    const bool insideChanged = inside != m_inside;
    m_inside = inside;

    // U26: a drag of the application, from the place of the press.
    if (!m_dropDrag && (m_pressedButtons & buttons::Left) != 0 && scene() != nullptr) {
        const float distance =
            std::hypot(event.scenePosition.x - m_pressScene.x, event.scenePosition.y - m_pressScene.y);

        if (distance >= m_drag.threshold) {
            if (const std::shared_ptr<Drag> drop = startableDrag(); drop != nullptr) {
                DragSession& session = scene()->host().dragSession();

                if (session.start(drop, *scene(), event.type, event.id, event.scenePosition, m_pressScene)) {
                    m_dropDrag = true;

                    if (!m_dragging) {
                        m_dragging = true;
                        setKeepsGrab(true);
                        reportState();
                        dragStarted.emit();
                        stateChanged.emit();
                    }
                }
            }
        }
    }

    // The drag: from the start of the press, in the units of the parent of the target.
    if (const auto target = m_drag.target.lock(); target != nullptr && isPressed()) {
        const Item* parent = target->parent();
        const Point start = parent != nullptr ? parent->mapFromScene(m_pressScene) : m_pressScene;
        const Point now = parent != nullptr ? parent->mapFromScene(event.scenePosition) : event.scenePosition;
        float dx = m_drag.axis == DragAxis::Y ? 0 : now.x - start.x;
        float dy = m_drag.axis == DragAxis::X ? 0 : now.y - start.y;

        if (!m_dragging && std::hypot(dx, dy) >= m_drag.threshold) {
            m_dragging = true;
            setKeepsGrab(true);
            // From where the threshold was crossed: no jump.
            m_pressScene = event.scenePosition;
            m_dragStart = {target->x(), target->y()};
            dx = 0;
            dy = 0;
            reportState();
            dragStarted.emit();
            stateChanged.emit();
        }

        if (m_dragging) {
            target->setPosition(
                {std::clamp(m_dragStart.x + dx, m_drag.minimumX, std::max(m_drag.minimumX, m_drag.maximumX)),
                 std::clamp(m_dragStart.y + dy, m_drag.minimumY, std::max(m_drag.minimumY, m_drag.maximumY))});
        }
    }

    reportState();
    positionChanged.emit(event);

    if (insideChanged) {
        stateChanged.emit();
    }
}

void MouseArea::pointerReleased(PointerEvent& event)
{
    if ((m_pressedButtons & event.button) == 0) {
        return;
    }

    m_position = event.position;
    m_inside = contains(event.position);
    m_pressedButtons &= MouseButtons(~event.button);
    const bool dragged = m_dragging;
    reportState();
    released.emit(event);

    if (!dragged && m_inside) {
        clicked.emit(event);

        if (event.clicks == 2) {
            doubleClicked.emit(event);
        }
    }

    if (!isPressed()) {
        finish(false);
    }
}

void MouseArea::pointerCancelled()
{
    if (!isPressed()) {
        return;
    }

    m_pressedButtons = buttons::None;
    reportState();
    canceled.emit();
    finish(true);
}

void MouseArea::finish(bool /*cancelled*/)
{
    const bool dragged = m_dragging;
    m_dragging = false;
    m_dropDrag = false;
    setKeepsGrab(m_preventStealing);
    m_inside = isHovered();
    reportState();

    if (dragged) {
        setKeepsGrab(m_preventStealing);
        dragFinished.emit();
    }

    stateChanged.emit();
}

void MouseArea::hoverChanged()
{
    reportState();

    if (isHovered()) {
        entered.emit();
    }
    else {
        exited.emit();
    }

    if (!isPressed()) {
        stateChanged.emit();
    }
}

void MouseArea::hoverMoved(PointerEvent& event)
{
    // While pressed the moves come through pointerMoved().
    if (!isPressed()) {
        m_position = event.position;
        reportState();
        positionChanged.emit(event);
    }
}

void MouseArea::wheel(WheelEvent& event)
{
    if (!wheelMoved.connected()) {
        event.ignore();
        return;
    }

    wheelMoved.emit(event);
}

void MouseArea::pinch(PinchEvent& event)
{
    if (!pinched.connected()) {
        event.ignore();
        return;
    }

    pinched.emit(event);
}

void MouseArea::describe(ItemDescription& description) const
{
    Item::describe(description);

    if (isPressed()) {
        description.states.emplace_back("pressed");
    }

    if (m_dragging) {
        description.states.emplace_back("dragging");
    }

    if (acceptedButtons() != buttons::Left) {
        std::string names;
        static constexpr const char* Names[] = {"left", "right", "middle", "back", "forward"};

        for (int bit = 0; bit < 5; ++bit) {
            if ((acceptedButtons() & (1 << bit)) != 0) {
                names += names.empty() ? "" : "|";
                names += Names[bit];
            }
        }

        description.properties.emplace_back("acceptedButtons", names.empty() ? "none" : names);
    }

    if (hoverEnabled()) {
        description.properties.emplace_back("hoverEnabled", "true");
    }
}

} // namespace ikizama::gui
