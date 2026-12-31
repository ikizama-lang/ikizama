// GridView: rows of cells of the same size.
#include "items/itemview.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

GridView::GridView() = default;

void GridView::setCellWidth(float width)
{
    if (assignProperty(GridViewProperties::cellWidth, m_cellWidth, std::max(width, 1.0f))) {
        relayoutRows();
    }
}

void GridView::setCellHeight(float height)
{
    if (assignProperty(GridViewProperties::cellHeight, m_cellHeight, std::max(height, 1.0f))) {
        relayoutRows();
    }
}

void GridView::setFillsWidth(bool fills)
{
    if (assignProperty(GridViewProperties::fillWidth, m_fillsWidth, fills)) {
        relayoutRows();
    }
}

std::size_t GridView::columns() const
{
    return std::size_t(std::max(1.0f, std::floor((width() - gutter() + spacing()) / (m_cellWidth + spacing()))));
}

double GridView::rowsHeight() const
{
    const std::size_t lines = (count() + columns() - 1) / columns();
    return lines == 0 ? 0 : double(lines) * (double(m_cellHeight) + spacing()) - spacing();
}

double GridView::rowTop(std::size_t index) const
{
    return double(index / columns()) * (double(m_cellHeight) + spacing());
}

double GridView::rowHeight(std::size_t) const
{
    return m_cellHeight;
}

IndexRange GridView::rowsIn(double from, double to) const
{
    if (count() == 0) {
        return {};
    }

    const std::size_t lines = (count() + columns() - 1) / columns();
    const auto lineAt = [&](double y) {
        const double line = std::floor(std::max(y, 0.0) / (double(m_cellHeight) + spacing()));
        return std::min(std::size_t(line), lines - 1);
    };
    return {lineAt(from) * columns(), std::min((lineAt(to) + 1) * columns(), count())};
}

void GridView::rowsChanged(const ModelChange&)
{
}

float GridView::sizeRow(ViewRow& row)
{
    const std::size_t columns = this->columns();
    const float cell = m_fillsWidth
                           ? std::max((width() - gutter() - spacing() * float(columns - 1)) / float(columns), 1.0f)
                           : m_cellWidth;
    row.assignWidth(cell);
    row.assignHeight(m_cellHeight);
    const float x = float(row.index() % columns) * (cell + spacing());
    return isMirrored() ? width() - x - cell : x;
}

void GridView::arrangeRow(ViewRow& row)
{
    for (const auto& child : row.children()) {
        if (!child->hasExplicitWidth()) {
            child->assignWidth(row.width());
        }

        if (!child->hasExplicitHeight()) {
            child->assignHeight(row.height());
        }

        child->setPosition({(row.width() - child->width()) / 2, (row.height() - child->height()) / 2});
    }
}

std::size_t GridView::rowAfterKey(Key key, std::size_t from) const
{
    const std::size_t last = count() - 1;
    const std::size_t columns = this->columns();
    const auto back = [&](std::size_t distance) {
        return from >= distance ? from - distance : from;
    };
    const auto forward = [&](std::size_t distance) {
        if (from + distance <= last) {
            return from + distance;
        }

        // To the last line, when it is shorter.
        return from / columns < last / columns ? last : from;
    };
    const std::size_t page = columns * std::size_t(std::max(1.0f, std::floor(height() / (m_cellHeight + spacing()))));

    switch (key) {
        case keys::Left:
        case keys::Right:
            return (key == keys::Left) != isMirrored() ? back(1) : std::min(from + 1, last);
        case keys::Up:
            return back(columns);
        case keys::Down:
            return forward(columns);
        case keys::PageUp:
            return from >= page ? from - page : from % columns;
        case keys::PageDown:
            return std::min(from + page, last);
        default:
            return ItemView::rowAfterKey(key, from);
    }
}

} // namespace ikizama::gui
