#include "items/droparea.h"

#include <algorithm>

namespace ikizama::gui {

DropArea::DropArea()
{
    setAcceptsDrops(true);
}

void DropArea::setKeys(std::vector<std::string> keys)
{
    propertyWritten(DropAreaProperties::keys);

    if (keys != m_keys) {
        m_keys = std::move(keys);
        propertyChanged(DropAreaProperties::keys);
    }
}

void DropArea::setAcceptedActions(DropActions actions)
{
    assignProperty(DropAreaProperties::acceptedActions, m_acceptedActions, DropActions(actions & dropActions::All));
}

void DropArea::setActive(bool active)
{
    propertyWritten(DropAreaProperties::active);

    if (active != acceptsDrops()) {
        if (!active && m_containsDrag) {
            dragLeave();
        }

        setAcceptsDrops(active);
        propertyChanged(DropAreaProperties::active);
    }
}

bool DropArea::takes(const DragInfo& drag) const
{
    if ((drag.actions & m_acceptedActions) == 0) {
        return false;
    }

    return m_keys.empty() ||
           std::any_of(m_keys.begin(), m_keys.end(), [&](const std::string& key) { return drag.mayHave(key); });
}

void DropArea::chooseAction(DragEvent& event) const
{
    const DragInfo& drag = *event.drag;
    const DropActions taken = DropActions(drag.actions & m_acceptedActions);
    DropAction action = DropAction::None;

    if ((taken & actionBit(drag.proposed)) != 0) {
        action = drag.proposed;
    }
    else {
        for (const DropAction candidate : {DropAction::Move, DropAction::Copy, DropAction::Link}) {
            if ((taken & actionBit(candidate)) != 0) {
                action = candidate;
                break;
            }
        }
    }

    event.accept(action);
}

void DropArea::dragEnter(DragEvent& event)
{
    if (!takes(*event.drag)) {
        event.ignore();
        return;
    }

    chooseAction(event);
    // A handler may take the area out of its tree.
    const std::shared_ptr<Item> keep = shared_from_this();
    setState(true, event.position, event.action(), event.drag);
    entered.emit(event);

    if (!event.accepted()) {
        setState(false, {}, DropAction::None, nullptr);
        return;
    }

    setState(true, event.position, event.action(), event.drag);
}

void DropArea::dragMove(DragEvent& event)
{
    if (!takes(*event.drag)) {
        event.ignore();
        setState(true, event.position, DropAction::None, event.drag);
        return;
    }

    chooseAction(event);
    const std::shared_ptr<Item> keep = shared_from_this();
    setState(true, event.position, event.action(), event.drag);
    moved.emit(event);
    setState(true, event.position, event.accepted() ? event.action() : DropAction::None, event.drag);
}

void DropArea::dragLeave()
{
    if (!m_containsDrag) {
        return;
    }

    const std::shared_ptr<Item> keep = shared_from_this();
    setState(false, {}, DropAction::None, nullptr);
    exited.emit();
}

void DropArea::dragDrop(DragEvent& event)
{
    const std::shared_ptr<Item> keep = shared_from_this();

    if (!takes(*event.drag)) {
        event.ignore();
        setState(false, {}, DropAction::None, nullptr);
        exited.emit();
        return;
    }

    chooseAction(event);
    setState(true, event.position, event.action(), event.drag);
    dropped.emit(event);
    setState(false, {}, DropAction::None, nullptr);
}

void DropArea::setState(bool contains, Point position, DropAction action, const DragInfo* drag)
{
    const bool changed = contains != m_containsDrag || position != m_dragPosition || action != m_dragAction;
    m_containsDrag = contains;
    m_dragPosition = position;
    m_dragAction = action;
    m_drag = drag;
    reportState();

    if (changed) {
        stateChanged.emit();
    }
}

void DropArea::reportState()
{
    const auto report = [this](auto& reported, auto value, const PropertyKey& key) {
        if (reported != value) {
            reported = value;
            propertyChanged(key);
        }
    };
    report(m_reported.containsDrag, m_containsDrag, DropAreaProperties::containsDrag);
    report(m_reported.x, m_dragPosition.x, DropAreaProperties::dragX);
    report(m_reported.y, m_dragPosition.y, DropAreaProperties::dragY);
    report(m_reported.action, m_dragAction, DropAreaProperties::dragAction);
}

void DropArea::describe(ItemDescription& description) const
{
    Item::describe(description);

    if (m_containsDrag) {
        description.states.emplace_back("dragged-over");

        if (m_dragAction != DropAction::None) {
            description.properties.emplace_back("dropAction", dropActionName(m_dragAction));
        }
    }

    if (!acceptsDrops()) {
        description.states.emplace_back("inactive");
    }

    if (!m_keys.empty()) {
        std::string keys;

        for (const std::string& key : m_keys) {
            keys += (keys.empty() ? "" : ",") + key;
        }

        description.properties.emplace_back("keys", keys);
    }
}

} // namespace ikizama::gui
