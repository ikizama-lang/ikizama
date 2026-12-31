// The rows of an ItemView dragged, to another place of the list or somewhere else, and what is dropped on them.

#include "items/itemview.h"

#include "items/drag.h"
#include "items/rectangle.h"
#include "items/rowarrow.h"
#include "items/scene.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

void ItemView::setReorderable(bool reorderable)
{
    assignProperty(ItemViewProperties::reorderable, m_reorderable, reorderable);
    setAcceptsDrops(m_reorderable || !m_dropKeys.empty());
}

void ItemView::setDropKeys(std::vector<std::string> keys)
{
    propertyWritten(ItemViewProperties::dropKeys);

    if (keys != m_dropKeys) {
        m_dropKeys = std::move(keys);
        propertyChanged(ItemViewProperties::dropKeys);
    }

    setAcceptsDrops(m_reorderable || !m_dropKeys.empty());
}

bool ItemView::startRowDrag(const PointerEvent& event)
{
    const float distance = std::hypot(event.scenePosition.x - m_pressScene.x, event.scenePosition.y - m_pressScene.y);

    if (distance < DragThreshold || scene() == nullptr) {
        return false;
    }

    const std::size_t index = std::exchange(m_pressedRow, NoIndex);
    ViewRow* row = rowOf(index);

    if (row == nullptr) {
        return false;
    }

    // What it holds is what is dragged: the source of the drops (`e.source is BookRow`).
    std::shared_ptr<Item> source = row->shared_from_this();

    for (const auto& child : row->children()) {
        if (child != row->m_arrow) {
            source = child;
            break;
        }
    }

    if (!m_rowDrag) {
        m_rowDrag = std::make_shared<Drag>();
        const std::weak_ptr<Item> weak = weak_from_this();
        m_rowDrag->finished.connect([weak](DropAction action) {
            if (const auto view = weak.lock(); view != nullptr) {
                static_cast<ItemView&>(*view).rowDragFinishedAt(action);
            }
        });
    }

    MimeData data;
    data.set(formats::Row, std::to_string(index));
    m_rowDrag->setData(std::move(data));
    m_rowDrag->setSource(source);
    m_draggedRow = index;
    m_droppedHere = false;

    if (!scene()->host().dragSession().start(
            m_rowDrag, *scene(), event.type, event.id, event.scenePosition, m_pressScene)) {
        m_draggedRow = NoIndex;
        return false;
    }

    // The press is not a scroll any more.
    Flickable::pointerCancelled();

    if (m_draggedRow != NoIndex) {
        if (ViewRow* dragged = rowOf(m_draggedRow); dragged != nullptr) {
            dragged->setOpacity(stacksRows() ? 0.0f : 0.4f);
        }

        propertyChanged(ItemViewProperties::draggedIndex);
        dragStateChanged.emit();
    }

    return true;
}

void ItemView::rowDragFinishedAt(DropAction action)
{
    const std::size_t index = std::exchange(m_draggedRow, NoIndex);
    const bool here = std::exchange(m_droppedHere, false);
    setDropIndex(NoIndex);
    // The rows go back to their places (a change of the model told now starts from where they are).
    updateShifts();

    if (index == NoIndex) {
        return;
    }

    if (ViewRow* row = rowOf(index); row != nullptr) {
        row->setOpacity(1);
    }

    propertyChanged(ItemViewProperties::draggedIndex);
    dragStateChanged.emit();

    if (!here) {
        rowDragFinished.emit(index, action);
    }
}

bool ItemView::ownDrag(const DragEvent& event) const
{
    return m_rowDrag != nullptr && m_draggedRow != NoIndex && event.drag != nullptr &&
           event.drag->source.lock() == m_rowDrag->source();
}

bool ItemView::takesDrag(const DragEvent& event) const
{
    if (ownDrag(event)) {
        return m_reorderable;
    }

    return std::any_of(
        m_dropKeys.begin(), m_dropKeys.end(), [&](const std::string& key) { return event.drag->mayHave(key); });
}

std::size_t ItemView::dropIndexAt(Point point, bool own) const
{
    if (m_count == 0) {
        return 0;
    }

    if (!stacksRows()) {
        const std::size_t index = indexAt(point);

        if (index == NoIndex) {
            return m_count;
        }

        if (own && m_draggedRow != NoIndex) {
            return index > m_draggedRow ? index + 1 : index;
        }

        const ViewRow* row = rowOf(index);
        const bool after = row != nullptr && row->mapFromScene(mapToScene(point)).x > row->width() / 2;
        return after ? index + 1 : index;
    }

    const double y = contentPosition(1) + double(point.y) - m_rowsTop;

    if (y < 0) {
        return 0;
    }

    const IndexRange range = rowsIn(y, y);

    if (range.begin >= range.end) {
        return m_count;
    }

    const std::size_t index = range.begin;

    if (own && m_draggedRow != NoIndex) {
        return index > m_draggedRow ? index + 1 : index;
    }

    return y >= rowTop(index) + rowHeight(index) / 2 ? index + 1 : index;
}

void ItemView::setDropIndex(std::size_t index)
{
    if (index == m_dropIndex) {
        return;
    }

    m_dropIndex = index;
    updateShifts();
    updateDropMark();
    propertyChanged(ItemViewProperties::dropIndex);
    dragStateChanged.emit();
}

void ItemView::updateShifts()
{
    if (!stacksRows()) {
        return;
    }

    const bool own = m_draggedRow != NoIndex && m_reorderable;
    double room = 0;

    if (own && m_draggedRow < m_count) {
        room = rowHeight(m_draggedRow) + double(m_spacing);
    }
    else if (m_dropIndex != NoIndex && m_count > 0) {
        room = rowsHeight() / double(m_count);
    }

    const bool atOnce = scene() == nullptr || scene()->host().reducedMotion();

    for (const auto& row : m_rows) {
        const std::size_t index = row->m_index;
        double shift = 0;

        if (own) {
            // Its room closes, and opens where it would go.
            const std::size_t to = m_dropIndex == NoIndex ? m_draggedRow : m_dropIndex;
            shift = (index > m_draggedRow ? -room : 0) + (index >= to && index != m_draggedRow ? room : 0);
        }
        else if (m_dropIndex != NoIndex && index >= m_dropIndex) {
            shift = room;
        }

        row->m_shiftTarget = float(shift);

        if (atOnce) {
            row->m_shift = row->m_shiftTarget;
            showRow(*row, changeProgress());
        }
    }

    if (!atOnce && !m_shiftTime) {
        m_shiftTime = scene()->time();
        requestAnimation();
    }
}

void ItemView::updateDropMark()
{
    if (stacksRows()) {
        return;
    }

    if (m_dropIndex == NoIndex || m_count == 0) {
        if (m_dropMark) {
            m_dropMark->setVisible(false);
        }

        return;
    }

    if (!m_dropMark) {
        auto mark = std::make_shared<Rectangle>();
        mark->setInputTransparent(true);
        mark->setZ(1000);
        m_dropMark = mark;
        contentItem().appendChild(m_dropMark);
    }

    const std::size_t index = std::min(m_dropIndex, m_count - 1);
    const ViewRow* row = rowOf(index);

    if (row == nullptr) {
        m_dropMark->setVisible(false);
        return;
    }

    static_cast<Rectangle&>(*m_dropMark).setColor(m_focusColor);
    const float x = m_dropIndex < m_count ? row->x() - 1.5f : row->x() + row->width() - 1.5f;
    m_dropMark->setPosition({x, row->y()});
    m_dropMark->setSize({3, row->height()});
    m_dropMark->setVisible(true);
}

void ItemView::dragEnter(DragEvent& event)
{
    if (!takesDrag(event)) {
        event.ignore();
        return;
    }

    if (ownDrag(event)) {
        event.accept(DropAction::Move);
    }

    setDropIndex(dropIndexAt(event.position, ownDrag(event)));
}

void ItemView::dragMove(DragEvent& event)
{
    dragEnter(event);
}

void ItemView::dragLeave()
{
    setDropIndex(NoIndex);
}

void ItemView::dragDrop(DragEvent& event)
{
    const auto keep = shared_from_this();

    if (!takesDrag(event)) {
        event.ignore();
        setDropIndex(NoIndex);
        return;
    }

    const std::size_t index = dropIndexAt(event.position, ownDrag(event));

    if (!ownDrag(event)) {
        dropped.emit(event, index);
        setDropIndex(NoIndex);
        return;
    }

    event.accept(DropAction::Move);
    m_droppedHere = true;
    const std::size_t from = m_draggedRow;
    const std::size_t to = index > from ? index - 1 : index;

    if (to == from) {
        setDropIndex(NoIndex);
        return;
    }

    // The model moves it (or the program, in its handler): the rows go from where they make room to their places.
    m_applyingMove = true;

    if (m_model != nullptr) {
        (void)m_model->moveElement(from, to);
    }

    reordered.emit(from, to);
    m_applyingMove = false;

    if (ViewRow* moved = rowOf(to); moved != nullptr) {
        moved->setOpacity(1);
        moved->m_from.reset();
    }

    m_draggedRow = to;

    for (const auto& row : m_rows) {
        row->m_shift = 0;
        row->m_shiftTarget = 0;
    }

    setDropIndex(NoIndex);
}

} // namespace ikizama::gui
