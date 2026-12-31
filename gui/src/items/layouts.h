#pragma once

// U08: the layouts that size their children (docs/layout.md): RowLayout, ColumnLayout and GridLayout, QML's Qt Quick
// Layouts. Each child has a minimum, a preferred and a maximum size and fills or not (its LayoutProperties, else the
// defaults of the item: Item::sizeConstraints() and its preferred size, the width set or else the implicit width), and
// a cell, spans, an alignment and margins. The rows and the columns share the size of the layout by
// items/layoutsolver.h; then every child gets its size in its cell (assigned: Item::assignWidth()) and its place by
// its alignment (Start, else vertically centered). A layout's implicit size is the sum of the preferred sizes, its
// SizeConstraints the sums of the minimums and maximums; as the child of a layout it fills by default. Mirrored
// (right to left), the columns go from the right and the horizontal alignments too. The anchors of their children are
// ignored, and so are invisible children.
//
// No FlexBox (the plan left it open): flex-grow is fill with a stretch, flex-basis the preferred size, flex-shrink the
// way to the minimum, flex-wrap a Flow; a second model for the same layouts would split the controls, the editor
// (DU15) and the guide in two.
#include "items/item.h"
#include "items/layoutsolver.h"

#include <vector>

namespace ikizama::gui {

class Layout : public Item
{
public:
    [[nodiscard]] const Padding& padding() const
    {
        return m_padding;
    }
    void setPadding(const Padding& padding);

    [[nodiscard]] bool positionsChildren() const override
    {
        return true;
    }
    [[nodiscard]] SizeConstraints sizeConstraints() const override;
    [[nodiscard]] Insertion insertionAt(Point point) const override;
    void describe(ItemDescription& description) const override;

    // The rows and the columns of the last arrangement (in the units of the layout, from the left even when
    // mirrored): where their cells are.
    struct Track
    {
        float start;
        float size;
    };
    [[nodiscard]] const std::vector<Track>& columns() const
    {
        return m_columnTracks;
    }
    [[nodiscard]] const std::vector<Track>& rows() const
    {
        return m_rowTracks;
    }

protected:
    enum class Kind : std::uint8_t {
        Row,
        Column,
        Grid,
    };
    explicit Layout(Kind kind) : m_kind(kind)
    {
    }

    void polish() override;
    void arrange() override;
    void childChanged(Item& child, ChildChange change) override;
    void geometryChanged() override;
    void relayout();

    // The configuration, set by the subclasses.
    Kind m_kind;
    // The columns of a grid filled left to right (<= 0: no limit, one row) and its rows filled top to bottom.
    int m_columnLimit = 0;
    int m_rowLimit = 0;
    bool m_topToBottom = false;
    float m_columnSpacing = 0;
    float m_rowSpacing = 0;

private:
    struct Cell
    {
        Item* item;
        int row;
        int column;
        int rowSpan;
        int columnSpan;
    };
    // The cells of the visible children.
    void place();
    // The segments of the columns (or the rows) from the children.
    void measure(bool horizontal, std::vector<LayoutSegment>& segments) const;
    void updateImplicitSize();
    void layoutTracks(bool horizontal, std::vector<Track>& tracks) const;

    Padding m_padding;
    std::vector<Cell> m_cells;
    int m_rowCount = 0;
    int m_columnCount = 0;
    std::vector<LayoutSegment> m_columnSegments;
    std::vector<LayoutSegment> m_rowSegments;
    SizeConstraints m_constraints{{}, {}, true, true};
    std::vector<Track> m_columnTracks;
    std::vector<Track> m_rowTracks;
};

// The children side by side, each in a column of its own.
class RowLayout : public Layout
{
public:
    RowLayout() : Layout(Kind::Row)
    {
    }
    [[nodiscard]] std::string_view typeName() const override
    {
        return "RowLayout";
    }
    [[nodiscard]] float spacing() const
    {
        return m_columnSpacing;
    }
    void setSpacing(float spacing);
};

// The children one under the other, each in a row of its own.
class ColumnLayout : public Layout
{
public:
    ColumnLayout() : Layout(Kind::Column)
    {
    }
    [[nodiscard]] std::string_view typeName() const override
    {
        return "ColumnLayout";
    }
    [[nodiscard]] float spacing() const
    {
        return m_rowSpacing;
    }
    void setSpacing(float spacing);
};

enum class GridFlow : std::uint8_t {
    // The cells fill a row of `columns`, then the next row.
    LeftToRight,
    // The cells fill a column of `rows`, then the next column.
    TopToBottom,
};

// The children in the cells of a grid, in the order of the children (GridFlow) or where their LayoutProperties put
// them (row, column, spans); a child placed by hand takes its cell, the next ones go on after it.
class GridLayout : public Layout
{
public:
    GridLayout() : Layout(Kind::Grid)
    {
    }
    [[nodiscard]] std::string_view typeName() const override
    {
        return "GridLayout";
    }
    // The columns of a grid filled left to right (0: no limit), the rows of one filled top to bottom.
    [[nodiscard]] int columnLimit() const
    {
        return m_columnLimit;
    }
    void setColumns(int columns);
    [[nodiscard]] int rowLimit() const
    {
        return m_rowLimit;
    }
    void setRows(int rows);
    [[nodiscard]] GridFlow flow() const
    {
        return m_topToBottom ? GridFlow::TopToBottom : GridFlow::LeftToRight;
    }
    void setFlow(GridFlow flow);
    [[nodiscard]] float rowSpacing() const
    {
        return m_rowSpacing;
    }
    void setRowSpacing(float spacing);
    [[nodiscard]] float columnSpacing() const
    {
        return m_columnSpacing;
    }
    void setColumnSpacing(float spacing);

    void describe(ItemDescription& description) const override;
};

// U21: the children on top of each other, each filling it, and only one shown: the pages of a TabBar. It shows and hides
// its children by itself (their `visible`, as QML's StackLayout). Its implicit size is the one of its largest child, so
// it does not change with the page.
class StackLayout : public Item
{
public:
    [[nodiscard]] std::string_view typeName() const override
    {
        return "StackLayout";
    }
    // The child shown; none when there is no such child.
    [[nodiscard]] int currentIndex() const
    {
        return m_currentIndex;
    }
    void setCurrentIndex(int index);
    [[nodiscard]] bool positionsChildren() const override
    {
        return true;
    }
    [[nodiscard]] SizeConstraints sizeConstraints() const override
    {
        SizeConstraints constraints;
        constraints.fillWidth = true;
        constraints.fillHeight = true;
        return constraints;
    }
    void describe(ItemDescription& description) const override;

protected:
    void polish() override;
    void arrange() override;
    void childChanged(Item& child, ChildChange change) override;
    void geometryChanged() override;

private:
    void showCurrent();

    int m_currentIndex = 0;
    bool m_showing = false;
};

// U14: the properties of the layouts for the reactive graph, by their keys (the module ui reads and writes them). Not
// LayoutProperties: those are the properties of a child in a layout (ItemProperties::layout).
struct LayoutItemProperties
    : ItemProperties
    , PaddingProperties
{
    // Of a RowLayout and a ColumnLayout.
    static constexpr PropertyKey spacing{"spacing"};
    // Of a GridLayout.
    static constexpr PropertyKey columns{"columns"};
    static constexpr PropertyKey rows{"rows"};
    static constexpr PropertyKey flow{"flow"};
    static constexpr PropertyKey rowSpacing{"rowSpacing"};
    static constexpr PropertyKey columnSpacing{"columnSpacing"};
    // U21: of a StackLayout.
    static constexpr PropertyKey currentIndex{"currentIndex"};
};

} // namespace ikizama::gui
