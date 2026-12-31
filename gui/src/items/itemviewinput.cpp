// The input of an ItemView: the pointer and the keys, the current row, the selection.

#include "items/itemview.h"

#include "items/rowarrow.h"
#include "items/scene.h"

#include <algorithm>

namespace ikizama::gui {

bool ItemView::commandPressed(Modifiers modifiers) const
{
    const bool mac = scene() != nullptr && scene()->host().conventions().mac;
    return (modifiers & (mac ? modifiers::Super : modifiers::Control)) != 0;
}

void ItemView::pointerPressed(PointerEvent& event)
{
    m_followScroll = false;
    m_target.reset();

    // U26: a press on a row that may drag it.
    m_pressedRow = NoIndex;

    if (m_reorderable && event.type == PointerType::Mouse && event.button == buttons::Left) {
        m_pressedRow = indexAt(event.position);
        m_pressScene = event.scenePosition;
    }

    m_pressedHere = !isInteractive();

    if (isInteractive()) {
        Flickable::pointerPressed(event);
    }
}

void ItemView::pointerMoved(PointerEvent& event)
{
    // U26: the drag of a row follows the pointer, the view does not scroll.
    if (m_draggedRow != NoIndex) {
        return;
    }

    if (m_pressedRow != NoIndex && startRowDrag(event)) {
        return;
    }

    Flickable::pointerMoved(event);
}

void ItemView::pointerCancelled()
{
    m_pressedRow = NoIndex;
    Flickable::pointerCancelled();
}

bool ItemView::filterChildPointerEvent(Item& target, PointerInput::Kind kind, PointerEvent& event)
{
    // U26: a press on what a row holds may drag the row (not on the arrow of a tree).
    if (m_reorderable && event.type == PointerType::Mouse) {
        if (kind == PointerInput::Kind::Press && event.button == buttons::Left) {
            m_pressedRow = NoIndex;

            for (Item* item = &target; item != nullptr && item != this; item = item->parent()) {
                const auto* row = dynamic_cast<const ViewRow*>(item);

                if (row != nullptr && row->view() == this) {
                    const bool arrow = row->m_arrow != nullptr &&
                                       (&target == row->m_arrow.get() || row->m_arrow->isAncestorOf(target));
                    m_pressedRow = arrow ? NoIndex : row->index();
                    break;
                }
            }

            m_pressScene = event.scenePosition;
        }
        else if (kind == PointerInput::Kind::Move && m_pressedRow != NoIndex && startRowDrag(event)) {
            return true;
        }
        else if (kind == PointerInput::Kind::Release || kind == PointerInput::Kind::Cancel) {
            m_pressedRow = NoIndex;
        }
    }

    return Flickable::filterChildPointerEvent(target, kind, event);
}

void ItemView::pointerReleased(PointerEvent& event)
{
    m_pressedRow = NoIndex;

    // U26: the end of the drag of a row (the drop was before), not a click.
    if (m_draggedRow != NoIndex) {
        Flickable::pointerCancelled();
        return;
    }

    const auto keep = shared_from_this();

    // A view that is not dragged takes the clicks all the same.
    if (std::exchange(m_pressedHere, false)) {
        contentClicked(event);
        return;
    }

    Flickable::pointerReleased(event);
}

void ItemView::wheel(WheelEvent& event)
{
    m_followScroll = false;
    m_target.reset();
    Flickable::wheel(event);
}

void ItemView::contentClicked(const PointerEvent& event)
{
    const auto keep = shared_from_this();
    const std::size_t index = indexAt(event.position);
    const bool command = commandPressed(event.modifiers);
    const bool shift = (event.modifiers & modifiers::Shift) != 0;

    if (index == NoIndex) {
        if (m_selectionMode == SelectionMode::Multiple && !command && !shift) {
            clearSelection();
        }

        return;
    }

    if (m_selectionMode == SelectionMode::Multiple && command && !shift) {
        IndexRanges selection = m_selection;

        if (selection.contains(index)) {
            selection.remove(index, index + 1);
        }
        else {
            selection.add(index, index + 1);
        }

        m_selectionStart = index;
        changeCurrent(index);
        changeSelection(std::move(selection));
    }
    else {
        moveCurrent(index, shift, false);
    }

    if (m_activatesOnClick || event.clicks == 2) {
        activated.emit(index);
    }
}

std::size_t ItemView::rowAfterKey(Key key, std::size_t from) const
{
    const std::size_t last = m_count - 1;

    switch (key) {
        case keys::Up:
            return from > 0 ? from - 1 : 0;
        case keys::Down:
            return std::min(from + 1, last);
        case keys::Home:
            return 0;
        case keys::End:
            return last;
        case keys::PageUp: {
            const double y = rowTop(from) + rowHeight(from) - double(height());
            const std::size_t index = y <= 0 ? 0 : rowsIn(y, y).begin;
            return from > 0 ? std::min(index, from - 1) : 0;
        }
        case keys::PageDown: {
            const double y = rowTop(from) + double(height());
            const std::size_t index = y >= rowsHeight() ? last : rowsIn(y, y).begin;
            return std::min(std::max(index, from + 1), last);
        }
        default:
            return NoIndex;
    }
}

void ItemView::keyPressed(KeyEvent& event)
{
    const auto keep = shared_from_this();
    // The handlers of the program first.
    Flickable::keyPressed(event);

    if (event.accepted || m_count == 0 || (event.modifiers & modifiers::Alt) != 0) {
        return;
    }

    const bool command = commandPressed(event.modifiers);
    const bool shift = (event.modifiers & modifiers::Shift) != 0;

    if (m_selectionMode == SelectionMode::None) {
        const float page = height() * 0.9f;
        float distance = 0;

        switch (event.key) {
            case keys::Up:
                distance = -wheelStep();
                break;
            case keys::Down:
                distance = wheelStep();
                break;
            case keys::PageUp:
                distance = -page;
                break;
            case keys::PageDown:
                distance = page;
                break;
            case keys::Home:
            case keys::End:
                break;
            default:
                return;
        }

        if (maximumPosition(1) <= 0) {
            return;
        }

        m_followScroll = false;
        m_target.reset();
        scrollToY(event.key == keys::Home  ? 0
                  : event.key == keys::End ? maximumPosition(1)
                                           : contentDestination(1) + double(distance));
        event.accepted = true;
        return;
    }

    if (event.key == keys::Return || event.key == keys::KeypadEnter) {
        if (m_current != NoIndex && m_current < m_count) {
            event.accepted = true;
            activated.emit(m_current);
        }

        return;
    }

    if (m_selectionMode == SelectionMode::Multiple) {
        if (event.key == keys::character(U'a') && command && !shift) {
            event.accepted = true;
            selectAll();
            return;
        }

        if (event.key == keys::Space && m_current != NoIndex && m_current < m_count) {
            event.accepted = true;

            if (command && m_selection.contains(m_current)) {
                deselect(m_current, m_current + 1);
            }
            else {
                select(m_current, m_current + 1);
            }

            m_selectionStart = m_current;
            return;
        }
    }

    std::size_t index = NoIndex;

    if (m_current == NoIndex || m_current >= m_count) {
        // The first key goes to a row in sight.
        const bool known = rowAfterKey(event.key, 0) != NoIndex;
        index = !known                                            ? NoIndex
                : event.key == keys::End || event.key == keys::Up ? rowAfterKey(keys::End, 0)
                : event.key == keys::Home                         ? 0
                                                                  : visibleRange().begin;
    }
    else {
        index = rowAfterKey(event.key, m_current);
    }

    if (index == NoIndex) {
        return;
    }

    event.accepted = true;
    moveCurrent(index, shift, command);
}

void ItemView::focusChanged(FocusReason reason)
{
    Flickable::focusChanged(reason);

    if (ViewRow* row = m_current != NoIndex ? rowOf(m_current) : nullptr) {
        row->update();
    }

    updateFocusFrame();
}

void ItemView::updateFocusFrame()
{
    m_focusFrame->setVisible(hasVisibleFocus() && (m_current == NoIndex || m_selectionMode == SelectionMode::None));
}

// The selection.

void ItemView::updateRowState(ViewRow& row)
{
    const bool selected = m_selection.contains(row.m_index);
    const bool current = row.m_index == m_current;

    if (selected != row.m_selected || current != row.m_current) {
        row.m_selected = selected;
        row.m_current = current;
        row.update();
    }
}

void ItemView::updateRowStates()
{
    for (const auto& row : m_rows) {
        updateRowState(*row);
    }
}

void ItemView::changeCurrent(std::size_t index)
{
    if (index == m_current) {
        return;
    }

    m_current = index;
    updateRowStates();
    updateFocusFrame();
    propertyChanged(ItemViewProperties::currentIndex);
    currentChanged.emit();
}

void ItemView::changeSelection(IndexRanges selection)
{
    if (selection == m_selection) {
        return;
    }

    m_selection = std::move(selection);
    updateRowStates();
    propertyChanged(ItemViewProperties::selection);
    selectionChanged.emit();
}

void ItemView::moveCurrent(std::size_t index, bool extend, bool keep)
{
    if (m_selectionMode == SelectionMode::None) {
        return;
    }

    const auto alive = shared_from_this();
    const std::size_t from = m_current != NoIndex ? m_current : index;
    scrollToIndex(index);
    IndexRanges selection;

    if (m_selectionMode == SelectionMode::Multiple && extend) {
        if (m_selectionStart == NoIndex) {
            m_selectionStart = from;
        }

        selection.add(std::min(m_selectionStart, index), std::max(m_selectionStart, index) + 1);
    }
    else if (m_selectionMode == SelectionMode::Multiple && keep) {
        selection = m_selection;
    }
    else {
        selection.add(index, index + 1);
        m_selectionStart = index;
    }

    changeCurrent(index);
    changeSelection(std::move(selection));
}

void ItemView::setCurrentIndex(std::size_t index)
{
    propertyWritten(ItemViewProperties::currentIndex);

    if (index != NoIndex && m_count > 0 && index >= m_count) {
        index = NoIndex;
    }

    if (index == m_current) {
        return;
    }

    if (index != NoIndex) {
        scrollToIndex(index);
    }

    m_selectionStart = index;
    changeCurrent(index);

    if (m_selectionMode == SelectionMode::Single) {
        IndexRanges selection;

        if (index != NoIndex && index < m_count) {
            selection.add(index, index + 1);
        }

        changeSelection(std::move(selection));
    }
}

void ItemView::setSelectionMode(SelectionMode mode)
{
    if (!assignProperty(ItemViewProperties::selectionMode, m_selectionMode, mode)) {
        return;
    }

    IndexRanges selection;

    if (mode != SelectionMode::None && m_current != NoIndex && m_current < m_count) {
        selection.add(m_current, m_current + 1);
    }

    changeSelection(std::move(selection));
}

void ItemView::select(std::size_t begin, std::size_t end)
{
    end = std::min(end, m_count);

    if (m_selectionMode == SelectionMode::None || begin >= end) {
        return;
    }

    if (m_selectionMode == SelectionMode::Single) {
        // The one selected is the current one.
        propertyWritten(ItemViewProperties::currentIndex);
        IndexRanges selection;
        selection.add(begin, begin + 1);
        changeCurrent(begin);
        changeSelection(std::move(selection));
        return;
    }

    IndexRanges selection = m_selection;
    selection.add(begin, end);
    changeSelection(std::move(selection));
}

void ItemView::deselect(std::size_t begin, std::size_t end)
{
    IndexRanges selection = m_selection;
    selection.remove(begin, end);

    if (selection == m_selection) {
        return;
    }

    if (m_selectionMode == SelectionMode::Single) {
        propertyWritten(ItemViewProperties::currentIndex);
        changeCurrent(NoIndex);
    }

    changeSelection(std::move(selection));
}

void ItemView::selectAll()
{
    if (m_selectionMode == SelectionMode::Multiple) {
        select(0, m_count);
    }
}

void ItemView::clearSelection()
{
    deselect(0, NoIndex);
}

// The properties.

void ItemView::setActivatesOnClick(bool activates)
{
    assignProperty(ItemViewProperties::activateOnClick, m_activatesOnClick, activates);
}

} // namespace ikizama::gui
