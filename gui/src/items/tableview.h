#pragma once

// U23: a table (docs/lists.md): a ListView whose rows are cells in columns, the first item of a row in the first column and
// so on. The columns have the width they are given or share what is left by their stretch; the table scrolls sideways
// when they are wider than it. Over a tree (U23b) the arrows and the levels of the rows are in the first column. The header is not here (controls::TableView draws one that follows the columns): the table
// keeps what it needs, the places of the columns and the column the rows are sorted by.
#include "items/itemview.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui {

class TableColumn
{
public:
    struct Data
    {
        std::string title;
        float width = 120;
        float minimumWidth = 32;
        // The part of the width left that it takes, with those of the others (0: its width).
        float stretch = 0;
        // Of the cells narrower than it (Auto: they are as wide as it).
        Alignment alignment = Alignment::Auto;
        bool visible = true;
        bool resizable = true;
        bool sortable = false;

        friend bool operator==(const Data&, const Data&) = default;
    };

    [[nodiscard]] const Data& data() const
    {
        return m_data;
    }
    void setData(Data data);
    // Where the table put it, in its content (0 before).
    [[nodiscard]] float x() const
    {
        return m_x;
    }
    [[nodiscard]] float actualWidth() const
    {
        return m_actualWidth;
    }

    // setData() changed something.
    Signal<> changed;
    // x() or actualWidth() changed.
    Signal<> placed;

private:
    friend class TableView;

    Data m_data;
    float m_x = 0;
    float m_actualWidth = 0;
};

class TableView final : public ListView
{
public:
    TableView();
    ~TableView() override;

    [[nodiscard]] std::string_view typeName() const override
    {
        return "TableView";
    }
    [[nodiscard]] std::string_view rowTypeName() const override
    {
        return "TableRow";
    }

    [[nodiscard]] const std::vector<std::shared_ptr<TableColumn>>& columns() const
    {
        return m_columns;
    }
    void setColumns(std::vector<std::shared_ptr<TableColumn>> columns);
    void addColumn(std::shared_ptr<TableColumn> column);
    // The room at the sides of a cell, and above and below it.
    [[nodiscard]] float cellPadding() const
    {
        return m_cellPadding;
    }
    void setCellPadding(float padding);
    [[nodiscard]] float rowPadding() const
    {
        return m_rowPadding;
    }
    void setRowPadding(float padding);

    // The column that the rows are sorted by (NoIndex: none), said by the header; who has the model sorts it.
    [[nodiscard]] std::size_t sortColumn() const
    {
        return m_sortColumn;
    }
    [[nodiscard]] bool sortsDescending() const
    {
        return m_sortDescending;
    }
    void setSortColumn(std::size_t column);
    void setSortDescending(bool descending);
    // What a click on the title of a column does: sorted by it, then the other way around.
    void toggleSort(std::size_t column);
    // sortColumn() or sortsDescending() changed.
    Signal<> sortChanged;

    void describe(ItemDescription& description) const override;
    // U28: a table of rows, with its columns.
    void accessible(AccessibleInfo& info) const override;
    [[nodiscard]] AccessibleRole rowRole() const override
    {
        return AccessibleRole::Row;
    }

protected:
    void arrange() override;
    void arrangeRow(ViewRow& row) override;
    [[nodiscard]] float rowsWidth() const override;
    void keyPressed(KeyEvent& event) override;
    [[nodiscard]] float levelStart() const override;

private:
    void placeColumns();
    void columnsChanged();

    std::vector<std::shared_ptr<TableColumn>> m_columns;
    std::vector<Signal<>::Connection> m_connections;
    float m_total = 0;
    float m_cellPadding = 8;
    float m_rowPadding = 4;
    std::size_t m_sortColumn = NoIndex;
    bool m_sortDescending = false;
};

struct TableViewProperties : ListViewProperties
{
    static constexpr PropertyKey columns{"columns"};
    static constexpr PropertyKey cellPadding{"cellPadding"};
    static constexpr PropertyKey rowPadding{"rowPadding"};
    static constexpr PropertyKey sortColumn{"sortColumn"};
    static constexpr PropertyKey sortDescending{"sortDescending"};
};

} // namespace ikizama::gui
