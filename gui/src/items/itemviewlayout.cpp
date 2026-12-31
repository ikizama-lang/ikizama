// The places of the rows of an ItemView: measured or estimated, the anchor that keeps the view still, the scroll to an
// element.
#include "items/itemview.h"

#include "items/scene.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

namespace {

// Farther than this many views away, an animated scroll starts next to where it goes.
constexpr double LongScroll = 5;
// The position in the content from which the units of the content item start near the view (floats lose their fractions).
constexpr double FarPosition = 50000;
constexpr double OriginStep = 10000;

} // namespace

const std::string& ItemView::sectionOf(ViewRow& row)
{
    if (!row.m_sectionKnown && m_factory != nullptr && row.m_index != NoIndex) {
        row.m_sectionKnown = true;
        row.m_section = m_factory->section(row.m_index);
    }

    return row.m_section;
}

void ItemView::forgetSections()
{
    for (const auto& row : m_rows) {
        row->m_sectionKnown = false;
    }
}

void ItemView::forgetMeasures()
{
    for (const auto& row : m_rows) {
        row->m_measured = false;
        row->requestArrange();
    }
}

// The places.

void ItemView::measureStatics(double& before, double& after)
{
    bool above = m_marker->parent() != nullptr;

    for (const auto& child : contentItem().children()) {
        if (child == m_marker) {
            above = false;
            continue;
        }

        if (isOwnItem(*child) || !child->isVisible()) {
            continue;
        }

        if (child == m_header.lock()) {
            child->assignWidth(std::max(rowsWidth() + m_gutter, width()));
            before += double(child->height());
            continue;
        }

        if (!child->hasExplicitWidth()) {
            child->assignWidth(std::max(width() - m_gutter, 0.0f));
        }

        (above ? before : after) += double(child->height());
    }
}

void ItemView::placeAt(Item& item, double top) const
{
    item.setY(float(top - contentOrigin()));
}

void ItemView::placeStatics(double after)
{
    double y = headerHeight();

    for (const auto& child : contentItem().children()) {
        if (child == m_marker) {
            y = after;
            continue;
        }

        if (isOwnItem(*child) || !child->isVisible()) {
            continue;
        }

        if (child == m_header.lock()) {
            child->setX(0);
            placeAt(*child, contentPosition(1));
            continue;
        }

        child->setX(isMirrored() ? width() - child->width() : 0);
        placeAt(*child, y);
        y += double(child->height());
    }
}

void ItemView::moveItself(double y)
{
    m_movesItself = true;
    moveTo(y);
    m_movesItself = false;
}

void ItemView::arrange()
{
    double before = 0;
    double after = 0;
    measureStatics(before, after);
    m_rowsTop = before;
    measureRows();
    const double rows = m_count > 0 ? rowsHeight() : 0;
    setContentExtent(double(std::max(rowsWidth() + m_gutter, width())), before + rows + after);

    // What is above the first row in sight changed (rows came or went, were measured): it stays where it is.
    if (m_anchor != NoIndex && m_anchor < m_count) {
        const double top = m_rowsTop + rowTop(m_anchor);
        const double shift = top - m_anchorTop;

        if (shift != 0) {
            m_anchorTop = top;
            m_movesItself = true;
            shiftContent(1, shift);
            m_movesItself = false;

            for (const auto& row : m_rows) {
                if (row->m_from) {
                    row->m_from->top += shift;
                }
            }

            for (const auto& row : m_leaving) {
                row->m_place.top += shift;
            }
        }
    }

    if (m_followsEnd && m_atEnd && !isDragging() && contentPosition(1) != maximumPosition(1)) {
        if (m_motion.seconds > 0 && isShown() && !m_rows.empty()) {
            m_followScroll = true;

            if (!retargetScroll(maximumPosition(1))) {
                m_movesItself = true;
                scrollToY(maximumPosition(1));
                m_movesItself = false;
            }
        }
        else {
            moveItself(maximumPosition(1));
        }
    }

    followTarget();
    m_movesItself = true;
    const double unbounded = contentPosition(1);
    Flickable::arrange();
    m_movesItself = false;
    const double position = contentPosition(1);

    if (position != unbounded) {
        m_atEnd = maximumPosition(1) - position < 1;
    }

    if (std::abs(position - contentOrigin()) > FarPosition) {
        setContentOrigin(position > FarPosition ? std::floor(position / OriginStep) * OriginStep : 0);
    }

    placeStatics(m_rowsTop + rows);
    m_focusFrame->setSize({width(), height()});
    placeRows();
    rowsPlaced();
    updateAnchor();

    if (needsRows()) {
        requestPopulate();
    }
    else {
        m_changePlaced = true;
    }
}

ViewRow::Place ItemView::shownPlace(const ViewRow& row) const
{
    if (!row.m_from) {
        return row.m_place;
    }

    const float progress = changeProgress();
    return {row.m_from->top + (row.m_place.top - row.m_from->top) * double(progress),
            row.m_from->left + (row.m_place.left - row.m_from->left) * progress};
}

void ItemView::showRow(ViewRow& row, float progress)
{
    if (!row.m_placed) {
        return;
    }

    const ViewRow::Place place = progress >= 1 ? row.m_place : shownPlace(row);
    row.setX(place.left);
    placeAt(row, place.top + double(row.m_shift));

    if (row.m_fades) {
        row.setOpacity(*row.m_fades + (1 - *row.m_fades) * progress);
    }
}

void ItemView::placeRows()
{
    const float progress = changeProgress();

    for (const auto& row : m_rows) {
        const std::size_t index = row->m_index;
        row->m_place.left = sizeRow(*row);
        row->m_place.top = m_rowsTop + rowTop(index) + double(rowInset(index));

        if (!row->m_placed) {
            row->m_placed = true;

            if (m_changing && m_added.contains(index)) {
                row->m_fades = 0.0f;
            }
            else if (m_changing && m_slideFrom != NoIndex && index >= m_slideFrom && m_slide != 0) {
                row->m_from = {row->m_place.top + m_slide, row->m_place.left};
            }
        }

        showRow(*row, progress);
    }

    for (const auto& row : m_leaving) {
        placeAt(*row, row->m_place.top);
    }
}

void ItemView::updateAnchor()
{
    const double from = contentPosition(1) - m_rowsTop;

    if (m_count == 0 || from <= 0) {
        // At the start: what comes there is seen.
        m_anchor = NoIndex;
        return;
    }

    const IndexRange range = rowsIn(from, from);
    m_anchor = range.begin < range.end ? range.begin : NoIndex;

    if (m_anchor != NoIndex) {
        m_anchorTop = m_rowsTop + rowTop(m_anchor);
    }
}

double ItemView::targetPosition(const ScrollTarget& target) const
{
    const double view = height();
    // A row that starts its section is under its title already.
    const double covered = rowInset(target.index) > 0 ? double(headerHeight()) : double(coveredTop());
    const double top = m_rowsTop + rowTop(target.index);
    const double bottom = top + rowHeight(target.index);
    double y = contentDestination(1);

    switch (target.position) {
        case RowPosition::Start:
            y = top - covered;
            break;
        case RowPosition::Center:
            y = (top + bottom - view) / 2;
            break;
        case RowPosition::End:
            y = bottom - view;
            break;
        case RowPosition::Visible:
            // Of a row higher than the view the start is seen.
            y = std::min(std::max(y, bottom - view), top - covered);
            break;
    }

    return std::clamp(y, 0.0, maximumPosition(1));
}

void ItemView::followTarget()
{
    if (!m_target || m_count == 0 || height() <= 0) {
        return;
    }

    if (m_target->index >= m_count) {
        m_target.reset();
        return;
    }

    const double y = targetPosition(*m_target);
    // The rows around it too: what they measure moves it.
    const auto there = [this] {
        return rowOf(m_target->index) != nullptr && isSettled();
    };

    if (!m_target->animated) {
        moveItself(y);

        if (there()) {
            m_target.reset();
        }

        return;
    }

    if (!m_target->started) {
        m_target->started = true;
        const double distance = y - contentPosition(1);

        if (std::abs(distance) > LongScroll * double(height())) {
            moveItself(y - std::copysign(double(height()), distance));
        }

        scrollToY(y);
        return;
    }

    if (!retargetScroll(y) && there()) {
        // Where the measures of the last rows brought it.
        if (std::abs(contentPosition(1) - y) > 0.5) {
            moveItself(y);
        }

        m_target.reset();
    }
}

void ItemView::scrollToIndex(std::size_t index, RowPosition position, bool animated)
{
    m_target = ScrollTarget{index, position, animated && !m_rows.empty()};
    requestArrange();
}

std::size_t ItemView::indexAt(Point point) const
{
    if (point.x < 0 || point.y < headerHeight() || point.x >= width() || point.y >= height()) {
        return NoIndex;
    }

    const float x = point.x + contentX();
    const auto y = float(contentPosition(1) - contentOrigin() + double(point.y));

    for (const auto& row : m_rows) {
        const Rect rect = row->geometry();

        if (x >= rect.x && x < rect.right() && y >= rect.y && y < rect.bottom()) {
            return row->m_index;
        }
    }

    return NoIndex;
}

void ItemView::geometryChanged()
{
    Flickable::geometryChanged();
    requestArrange();
}

void ItemView::sceneChanged()
{
    Flickable::sceneChanged();

    if (scene() == nullptr) {
        endChange();
    }
    else {
        requestArrange();
    }
}

void ItemView::contentChildChanged(Item& child, ChildChange change)
{
    if (isOwnItem(child)) {
        if (change == ChildChange::ImplicitSize) {
            requestArrange();
        }

        return;
    }

    if (isArranging() && (change == ChildChange::Position || change == ChildChange::Size)) {
        return;
    }

    requestArrange();
}

void ItemView::contentPositionChanged()
{
    if (!m_movesItself && !(m_followScroll && isFlicking())) {
        m_atEnd = maximumPosition(1) - contentPosition(1) < 1;
    }

    if (!m_movesItself && !isFlicking()) {
        // The program or the user brought it somewhere else.
        m_target.reset();
    }

    requestArrange();
}

void ItemView::relayoutRows()
{
    requestArrange();
}

void ItemView::repaintRows()
{
    for (const auto& row : m_rows) {
        row->update();
    }
}

} // namespace ikizama::gui
