#include "items/tableview.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ikizama::gui {

void TableColumn::setData(Data data)
{
    if (data != m_data) {
        m_data = std::move(data);
        changed.emit();
    }
}

TableView::TableView()
{
    // Sideways too, when the columns are wider than the view.
    setDirection(FlickDirection::Auto);
    showLevels();
}

TableView::~TableView()
{
    for (std::size_t index = 0; index < m_columns.size(); ++index) {
        m_columns[index]->changed.disconnect(m_connections[index]);
    }
}

void TableView::setColumns(std::vector<std::shared_ptr<TableColumn>> columns)
{
    propertyWritten(TableViewProperties::columns);
    std::erase(columns, nullptr);

    if (columns == m_columns) {
        return;
    }

    for (std::size_t index = 0; index < m_columns.size(); ++index) {
        m_columns[index]->changed.disconnect(m_connections[index]);
    }

    m_columns = std::move(columns);
    m_connections.clear();

    for (const auto& column : m_columns) {
        m_connections.push_back(column->changed.connect([this] { columnsChanged(); }));
    }

    columnsChanged();
    propertyChanged(TableViewProperties::columns);
}

void TableView::addColumn(std::shared_ptr<TableColumn> column)
{
    auto columns = m_columns;
    columns.push_back(std::move(column));
    setColumns(std::move(columns));
}

void TableView::columnsChanged()
{
    requestArrange();
    forgetMeasures();
}

void TableView::setCellPadding(float padding)
{
    if (assignProperty(TableViewProperties::cellPadding, m_cellPadding, std::max(padding, 0.0f))) {
        columnsChanged();
    }
}

void TableView::setRowPadding(float padding)
{
    if (assignProperty(TableViewProperties::rowPadding, m_rowPadding, std::max(padding, 0.0f))) {
        columnsChanged();
    }
}

void TableView::setSortColumn(std::size_t column)
{
    if (assignProperty(TableViewProperties::sortColumn, m_sortColumn, column)) {
        sortChanged.emit();
    }
}

void TableView::setSortDescending(bool descending)
{
    if (assignProperty(TableViewProperties::sortDescending, m_sortDescending, descending)) {
        sortChanged.emit();
    }
}

void TableView::toggleSort(std::size_t column)
{
    if (column >= m_columns.size()) {
        return;
    }

    // What the user chose: a binding given to the properties stays.
    const bool same = column == m_sortColumn;
    const bool descending = same && !m_sortDescending;
    const bool turned = descending != m_sortDescending;
    m_sortColumn = column;
    m_sortDescending = descending;

    if (!same) {
        propertyChanged(TableViewProperties::sortColumn);
    }

    if (turned) {
        propertyChanged(TableViewProperties::sortDescending);
    }

    sortChanged.emit();
}

float TableView::rowsWidth() const
{
    return std::max(width() - gutter(), m_total);
}

void TableView::placeColumns()
{
    // The columns of a width, then the others share what is left.
    float fixed = 0;
    float stretches = 0;

    for (const auto& column : m_columns) {
        const TableColumn::Data& data = column->data();

        if (!data.visible) {
            continue;
        }

        if (data.stretch > 0) {
            stretches += data.stretch;
        }
        else {
            fixed += std::max(data.width, data.minimumWidth);
        }
    }

    std::vector<float> widths(m_columns.size(), 0);
    std::vector<bool> settled(m_columns.size(), false);
    float left = std::max(width() - gutter() - fixed, 0.0f);

    // One that would be narrower than its minimum has it, and the others share the rest.
    for (bool again = true; again;) {
        again = false;

        for (std::size_t index = 0; index < m_columns.size(); ++index) {
            const TableColumn::Data& data = m_columns[index]->data();

            if (!data.visible || settled[index]) {
                continue;
            }

            if (data.stretch <= 0) {
                widths[index] = std::max(data.width, data.minimumWidth);
                continue;
            }

            const float share = stretches > 0 ? left * data.stretch / stretches : 0;
            widths[index] = share;

            if (share < data.minimumWidth) {
                widths[index] = data.minimumWidth;
                settled[index] = true;
                left = std::max(left - data.minimumWidth, 0.0f);
                stretches -= data.stretch;
                again = true;
                break;
            }
        }
    }

    m_total = 0;

    for (const float width : widths) {
        m_total += width;
    }

    const float whole = rowsWidth();
    float x = 0;

    for (std::size_t index = 0; index < m_columns.size(); ++index) {
        TableColumn& column = *m_columns[index];
        // In the content: beside the gutter, right to left.
        const float place = isMirrored() ? gutter() + whole - x - widths[index] : x;
        x += widths[index];

        if (place != column.m_x || widths[index] != column.m_actualWidth) {
            column.m_x = place;
            column.m_actualWidth = widths[index];
            forgetMeasures();
            column.placed.emit();
        }
    }
}

void TableView::arrange()
{
    placeColumns();
    ListView::arrange();
}

void TableView::arrangeRow(ViewRow& row)
{
    // The cells, in the order of the columns.
    std::vector<std::shared_ptr<Item>> cells;

    for (const auto& child : row.children()) {
        if (!isArrow(row, *child)) {
            cells.push_back(child);
        }
    }

    float height = 0;

    for (const auto& cell : cells) {
        if (cell->isVisible()) {
            height = std::max(height, cell->height());
        }
    }

    const float whole = std::max(row.height(), height + 2 * m_rowPadding);
    // The levels of a tree take their room from the first column shown.
    float inset = levelInset(row);

    for (std::size_t index = 0; index < cells.size(); ++index) {
        Item& cell = *cells[index];
        const bool shown = index < m_columns.size() && m_columns[index]->data().visible;

        if (!shown) {
            // No column for it: out of sight.
            cell.setPosition({-cell.width() - rowsWidth() - gutter(), 0});
            continue;
        }

        const TableColumn& column = *m_columns[index];
        const float level = std::min(std::exchange(inset, 0.0f), column.actualWidth());
        // The arrow is the padding before the cell.
        const float before = level > 0 ? level : m_cellPadding;
        const float room = std::max(column.actualWidth() - before - m_cellPadding, 0.0f);
        const Alignment alignment = column.data().alignment;

        if (!cell.hasExplicitWidth()) {
            if (alignment == Alignment::Auto || cell.implicitWidth() > room) {
                cell.assignWidth(room);
            }
            else {
                cell.clearAssignedWidth();
            }
        }

        const float spare = room - cell.width();
        const bool mirror = isMirrored();
        const float offset = alignment == Alignment::Center            ? spare / 2
                             : (alignment == Alignment::End) != mirror ? spare
                                                                       : 0;
        const float start = isMirrored() ? gutter() : 0;
        cell.setPosition(
            {column.x() - start + (mirror ? m_cellPadding : before) + offset, (whole - cell.height()) / 2});
    }

    setRowHeight(row, height + 2 * m_rowPadding);
    placeArrow(row);
}

float TableView::levelStart() const
{
    // From the side where the rows start.
    for (const auto& column : m_columns) {
        if (column->data().visible) {
            return isMirrored() ? gutter() + rowsWidth() - column->x() - column->actualWidth() : column->x();
        }
    }

    return 0;
}

void TableView::keyPressed(KeyEvent& event)
{
    ListView::keyPressed(event);

    if (!event.accepted && maximumPosition(0) > 0 && (event.key == keys::Left || event.key == keys::Right)) {
        event.accepted = true;
        scrollBy({event.key == keys::Left ? -wheelStep() : wheelStep(), 0});
    }
}

void TableView::accessible(AccessibleInfo& info) const
{
    ListView::accessible(info);
    info.columnCount = int(m_columns.size());
}

void TableView::describe(ItemDescription& description) const
{
    ListView::describe(description);
    description.properties.emplace_back("columns", std::to_string(m_columns.size()));

    if (m_sortColumn != NoIndex) {
        description.properties.emplace_back("sorted",
                                            std::to_string(m_sortColumn) + (m_sortDescending ? " descending" : ""));
    }
}

} // namespace ikizama::gui
