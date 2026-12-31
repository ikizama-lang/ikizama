#pragma once

// U08: what the layouts read of an item (docs/layout.md): its anchors, the properties it has as the child of a
// layout (fill, preferred, minimum and maximum sizes, stretch, cell and spans, alignment, margins), the default
// constraints of its type, and the answer of a layout to "where would an item dropped here go" (DU15). Plain data:
// the items (items/item.h) hold them and tell their parent when they change.
#include "reactive/observable.h"
#include "render/geometry.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>

namespace ikizama::gui {

class Item;
struct ItemDescription;

inline constexpr float Unlimited = std::numeric_limits<float>::infinity();

// The direction of the rows of a layout: right to left mirrors the rows, the columns of a grid, the alignments and
// the horizontal anchors (QML's LayoutMirroring). An item inherits the direction of its parent unless it sets one;
// the root of a scene is left to right.
enum class LayoutDirection : std::uint8_t {
    Inherit,
    LeftToRight,
    RightToLeft,
};

// Where an item goes along an axis of the space it is given; Start is the left (the right when mirrored) or the top.
// Auto: the default of the layout (the start, vertically centered in a RowLayout or a GridLayout).
enum class Alignment : std::uint8_t {
    Auto,
    Start,
    Center,
    End,
};

// The space between the edges of a positioner or a layout and its children.
struct Padding
{
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;

    friend bool operator==(const Padding&, const Padding&) = default;

    [[nodiscard]] static constexpr Padding all(float padding)
    {
        return {padding, padding, padding, padding};
    }
};

// U14: the keys of the padding of a positioner or a layout for the reactive graph: its four sides, and `padding` when
// any of them changes (the module ui shows them all).
struct PaddingProperties
{
    static constexpr PropertyKey padding{"padding"};
    static constexpr PropertyKey paddingLeft{"paddingLeft"};
    static constexpr PropertyKey paddingTop{"paddingTop"};
    static constexpr PropertyKey paddingRight{"paddingRight"};
    static constexpr PropertyKey paddingBottom{"paddingBottom"};
};

// U14: a setter of the padding tells the graph of the sides it writes and changes.
void paddingWritten(Observable& owner, const Padding& before, const Padding& after);

// The anchors (QML's rules). An anchor line is an edge of the parent or of a sibling; an anchor to any other item is
// ignored. The rectangles are the geometries of the items (x, y, width, height), their transforms left out.
enum class AnchorEdge : std::uint8_t {
    None,
    Left,
    HorizontalCenter,
    Right,
    Top,
    VerticalCenter,
    Bottom,
    // The baseline of the first line of a Text (its top for the other items).
    Baseline,
};

struct AnchorLine
{
    // A sibling, or the parent; not held.
    std::weak_ptr<Item> item;
    // The parent, whichever it is (the anchor follows the item when it moves to another parent).
    bool parent = false;
    AnchorEdge edge = AnchorEdge::None;

    [[nodiscard]] static AnchorLine ofParent(AnchorEdge edge)
    {
        return {{}, true, edge};
    }
    [[nodiscard]] static AnchorLine of(const std::shared_ptr<Item>& item, AnchorEdge edge)
    {
        return {item, false, edge};
    }
    [[nodiscard]] bool isSet() const
    {
        return edge != AnchorEdge::None;
    }
};

struct Anchors
{
    // Each to an edge of the same axis: left, horizontalCenter and right to a vertical line; top, verticalCenter,
    // bottom and baseline to a horizontal line. Two lines of an axis (left and right, or an edge and the center) set
    // the size too. The baseline counts only without top, verticalCenter and bottom.
    AnchorLine left;
    AnchorLine horizontalCenter;
    AnchorLine right;
    AnchorLine top;
    AnchorLine verticalCenter;
    AnchorLine bottom;
    AnchorLine baseline;
    // The margin of each edge when its own is not set.
    float margins = 0;
    std::optional<float> leftMargin;
    std::optional<float> topMargin;
    std::optional<float> rightMargin;
    std::optional<float> bottomMargin;
    float horizontalCenterOffset = 0;
    float verticalCenterOffset = 0;
    float baselineOffset = 0;

    // The four edges on those of the item (the parent: nullptr).
    [[nodiscard]] static Anchors fill(const std::shared_ptr<Item>& item = nullptr, float margins = 0);
    // The centers on those of the item (the parent: nullptr).
    [[nodiscard]] static Anchors centerIn(const std::shared_ptr<Item>& item = nullptr);

    [[nodiscard]] bool any() const
    {
        return left.isSet() || horizontalCenter.isSet() || right.isSet() || top.isSet() || verticalCenter.isSet() ||
               bottom.isSet() || baseline.isSet();
    }
    [[nodiscard]] float leftMarginValue() const
    {
        return leftMargin.value_or(margins);
    }
    [[nodiscard]] float topMarginValue() const
    {
        return topMargin.value_or(margins);
    }
    [[nodiscard]] float rightMarginValue() const
    {
        return rightMargin.value_or(margins);
    }
    [[nodiscard]] float bottomMarginValue() const
    {
        return bottomMargin.value_or(margins);
    }
};

// The properties of an item as the child of a RowLayout, a ColumnLayout or a GridLayout (QML's attached Layout.*);
// the positioners (Row, Column, Flow) read none of them. Unset values take the defaults of the item: its
// SizeConstraints and its preferred size (the width set, else the implicit width).
struct LayoutProperties
{
    // The item takes the space left (in proportion to its stretch), up to its maximum; else it keeps its preferred
    // size (it shrinks to its minimum when the space is short).
    std::optional<bool> fillWidth;
    std::optional<bool> fillHeight;
    std::optional<float> minimumWidth;
    std::optional<float> minimumHeight;
    std::optional<float> preferredWidth;
    std::optional<float> preferredHeight;
    std::optional<float> maximumWidth;
    std::optional<float> maximumHeight;
    // The share of the space left among the items that fill (0: 1, the same for all).
    float horizontalStretch = 0;
    float verticalStretch = 0;
    // The cell of a GridLayout (-1: the next free one) and how many it takes.
    int row = -1;
    int column = -1;
    int rowSpan = 1;
    int columnSpan = 1;
    Alignment horizontalAlignment = Alignment::Auto;
    Alignment verticalAlignment = Alignment::Auto;
    // Around the item, inside its cell.
    float margins = 0;
    std::optional<float> leftMargin;
    std::optional<float> topMargin;
    std::optional<float> rightMargin;
    std::optional<float> bottomMargin;

    friend bool operator==(const LayoutProperties&, const LayoutProperties&) = default;
};

// What a layout assumes of a child whose LayoutProperties leave them unset: its minimum and maximum sizes and whether
// it fills. An Item: 0, unlimited, no fill; a layout: its children's, and it fills (QML).
struct SizeConstraints
{
    Size minimum;
    Size maximum{Unlimited, Unlimited};
    bool fillWidth = false;
    bool fillHeight = false;

    friend bool operator==(const SizeConstraints&, const SizeConstraints&) = default;
};

// What changed in a child, told to its parent (Item::childChanged()).
enum class ChildChange : std::uint8_t {
    Added,
    Removed,
    Moved,
    Position,
    Size,
    ImplicitSize,
    Visibility,
    LayoutProperties,
    Anchors,
};

// Where an item dropped at a point of a layout would go (DU15: the visual editor asks it while dragging), with the
// rectangle to highlight, in the units of the layout.
struct Insertion
{
    enum class Kind : std::uint8_t {
        // Free placement (an Item: the item goes at the point, or is anchored there).
        Position,
        // Before the child at `index` of children() (children().size(): at the end): Row, Column, Flow, RowLayout,
        // ColumnLayout.
        Index,
        // In the cell (row, column) of a GridLayout.
        Cell,
    };
    Kind kind = Kind::Position;
    Point position;
    std::size_t index = 0;
    int row = 0;
    int column = 0;
    Rect highlight;
};

// The anchors (`anchors=fill:parent anchors.margins=8`) and the layout properties (`layout.fillWidth=true`) of the item
// that are not their default, for the textual tree.
void describeAnchors(const Item& item, ItemDescription& description);
void describeLayoutProperties(const Item& item, ItemDescription& description);
// The name of an alignment in the textual tree ("auto", "start", "center", "end").
[[nodiscard]] const char* alignmentName(Alignment alignment);
// The padding in the textual tree: "8" when the four sides are equal, else "left,top,right,bottom".
[[nodiscard]] std::string formatPadding(const Padding& padding);

} // namespace ikizama::gui
