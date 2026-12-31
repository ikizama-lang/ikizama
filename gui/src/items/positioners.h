#pragma once

// U08: the positioners (docs/layout.md): Row, Column and Flow put their visible children one after the other, with a
// spacing between them and a padding around them, at the size the children have (they never size them; the layouts of
// items/layouts.h do). Their implicit size is the size of their children with the spacing and the padding. Right to
// left (Item::layoutDirection()), a Row starts at the right, a Flow fills its lines from the right, a Column aligns
// Start to the right. The anchors of their children are ignored.
#include "items/item.h"

namespace ikizama::gui {

class Positioner : public Item
{
public:
    [[nodiscard]] float spacing() const
    {
        return m_spacing;
    }
    void setSpacing(float spacing);
    [[nodiscard]] const Padding& padding() const
    {
        return m_padding;
    }
    void setPadding(const Padding& padding);

    [[nodiscard]] bool positionsChildren() const override
    {
        return true;
    }
    void describe(ItemDescription& description) const override;

protected:
    void childChanged(Item& child, ChildChange change) override;
    void geometryChanged() override;
    // Measure and arrange again.
    void relayout();

private:
    float m_spacing = 0;
    Padding m_padding;
};

// The children side by side, from the left (from the right when mirrored), aligned vertically in the height of the row
// (Start: the top).
class Row : public Positioner
{
public:
    [[nodiscard]] std::string_view typeName() const override
    {
        return "Row";
    }
    [[nodiscard]] Alignment alignment() const
    {
        return m_alignment;
    }
    void setAlignment(Alignment alignment);

    [[nodiscard]] Insertion insertionAt(Point point) const override;
    void describe(ItemDescription& description) const override;

protected:
    void polish() override;
    void arrange() override;

private:
    Alignment m_alignment = Alignment::Auto;
};

// The children one under the other, aligned horizontally in the width of the column (Start: the left, the right when
// mirrored).
class Column : public Positioner
{
public:
    [[nodiscard]] std::string_view typeName() const override
    {
        return "Column";
    }
    [[nodiscard]] Alignment alignment() const
    {
        return m_alignment;
    }
    void setAlignment(Alignment alignment);

    [[nodiscard]] Insertion insertionAt(Point point) const override;
    void describe(ItemDescription& description) const override;

protected:
    void polish() override;
    void arrange() override;

private:
    Alignment m_alignment = Alignment::Auto;
};

enum class FlowDirection : std::uint8_t {
    // In rows, wrapped at the width of the flow.
    LeftToRight,
    // In columns, wrapped at its height.
    TopToBottom,
};

// The children in rows wrapped at the width of the flow (in columns wrapped at its height). Without a width set or
// given by a layout, a flow is one row (its implicit width is that of one row); its implicit height is that of its
// rows in its width.
class Flow : public Positioner
{
public:
    [[nodiscard]] std::string_view typeName() const override
    {
        return "Flow";
    }
    [[nodiscard]] FlowDirection flow() const
    {
        return m_flow;
    }
    void setFlow(FlowDirection flow);

    [[nodiscard]] Insertion insertionAt(Point point) const override;
    void describe(ItemDescription& description) const override;

protected:
    void polish() override;
    void arrange() override;
    void geometryChanged() override;

private:
    struct Placement
    {
        Item* item;
        // Along the lines and across them, from the start of the content.
        float along;
        float across;
    };
    // Breaks the visible children into lines in the length; returns the size of the content across the lines.
    float place(float length, std::vector<Placement>* placements) const;

    FlowDirection m_flow = FlowDirection::LeftToRight;
};

// Where an item dropped at the point goes among children placed one after the other (by their geometry) along an
// axis: before the first visible child whose middle is past the point; the highlight is a line in the middle of the
// gap (at the edge of the first or the last child), across the content of the container (its padding left out).
// Reversed: the children go from the end of the axis (a mirrored row). Shared by the positioners and the linear
// layouts.
[[nodiscard]] Insertion linearInsertion(
    const Item& container, Point point, bool horizontal, bool reversed, const Padding& padding);

// Where an item of the length goes in the space: Start (or Auto), Center, End, the start being the end when reversed.
[[nodiscard]] float alignedOffset(Alignment alignment, float space, float length, bool reversed = false);

// U14: the properties of the positioners for the reactive graph, by their keys (the module ui reads and writes them).
struct PositionerProperties
    : ItemProperties
    , PaddingProperties
{
    static constexpr PropertyKey spacing{"spacing"};
    // Of a Row and a Column.
    static constexpr PropertyKey alignment{"alignment"};
    // Of a Flow.
    static constexpr PropertyKey flow{"flow"};
};

} // namespace ikizama::gui
