#include "items/positioners.h"

#include "items/treedump.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ikizama::gui {

namespace {

// The thickness of the line that shows where an item would be inserted.
constexpr float InsertionLine = 2;

float validLength(float length)
{
    return std::isfinite(length) ? std::max(0.0f, length) : 0.0f;
}

Padding validPadding(const Padding& padding)
{
    return {
        validLength(padding.left), validLength(padding.top), validLength(padding.right), validLength(padding.bottom)};
}

} // namespace

float alignedOffset(Alignment alignment, float space, float length, bool reversed)
{
    switch (alignment) {
        case Alignment::Center:
            return (space - length) / 2;
        case Alignment::End:
            return reversed ? 0 : space - length;
        case Alignment::Auto:
        case Alignment::Start:
            break;
    }

    return reversed ? space - length : 0;
}

Insertion linearInsertion(const Item& container, Point point, bool horizontal, bool reversed, const Padding& padding)
{
    Insertion insertion;
    insertion.kind = Insertion::Kind::Index;
    insertion.position = point;
    const float along = horizontal ? point.x : point.y;
    const auto children = container.children();
    insertion.index = children.size();
    // The gap before the child inserted before, or after the last one.
    const Item* previous = nullptr;
    const Item* next = nullptr;

    for (std::size_t index = 0; index < children.size(); ++index) {
        const Item& child = *children[index];

        if (!child.isVisible()) {
            continue;
        }

        const Rect rect = child.geometry();
        const float middle = horizontal ? rect.x + rect.width / 2 : rect.y + rect.height / 2;

        if (reversed ? along > middle : along < middle) {
            insertion.index = index;
            next = &child;
            break;
        }

        previous = &child;
    }

    const auto start = [&](const Item& item) {
        const Rect rect = item.geometry();

        if (horizontal) {
            return reversed ? rect.right() : rect.x;
        }

        return rect.y;
    };
    const auto end = [&](const Item& item) {
        const Rect rect = item.geometry();

        if (horizontal) {
            return reversed ? rect.x : rect.right();
        }

        return rect.bottom();
    };
    // In the middle of the gap; at the edge of the first or the last child.
    float line = 0;

    if (previous != nullptr && next != nullptr) {
        line = (end(*previous) + start(*next)) / 2;
    }
    else if (next != nullptr) {
        line = start(*next);
    }
    else if (previous != nullptr) {
        line = end(*previous);
    }
    else if (horizontal) {
        line = reversed ? container.width() - padding.right : padding.left;
    }
    else {
        line = padding.top;
    }

    if (horizontal) {
        insertion.highlight = {line - InsertionLine / 2,
                               padding.top,
                               InsertionLine,
                               std::max(0.0f, container.height() - padding.top - padding.bottom)};
    }
    else {
        insertion.highlight = {padding.left,
                               line - InsertionLine / 2,
                               std::max(0.0f, container.width() - padding.left - padding.right),
                               InsertionLine};
    }

    return insertion;
}

// Positioner.

void Positioner::setSpacing(float spacing)
{
    if (assignProperty(PositionerProperties::spacing, m_spacing, validLength(spacing))) {
        relayout();
    }
}

void Positioner::setPadding(const Padding& padding)
{
    const Padding valid = validPadding(padding);

    if (m_padding != valid) {
        const Padding before = m_padding;
        m_padding = valid;
        paddingWritten(*this, before, valid);
        relayout();
    }
}

void Positioner::relayout()
{
    requestPolish();
    requestArrange();
}

void Positioner::childChanged(Item& /*child*/, ChildChange change)
{
    switch (change) {
        case ChildChange::Added:
        case ChildChange::Removed:
        case ChildChange::Moved:
        case ChildChange::Size:
        case ChildChange::Visibility:
            relayout();
            break;
        case ChildChange::Position:
            // Moved by someone else: back to its place.
            requestArrange();
            break;
        case ChildChange::ImplicitSize:
        case ChildChange::LayoutProperties:
        case ChildChange::Anchors:
            // A positioner reads only the sizes of its children.
            break;
    }
}

void Positioner::geometryChanged()
{
    // The alignments and the mirrored rows follow the size.
    requestArrange();
}

void Positioner::describe(ItemDescription& description) const
{
    Item::describe(description);

    if (m_spacing != 0) {
        description.properties.emplace_back("spacing", formatNumber(m_spacing));
    }

    if (m_padding != Padding{}) {
        description.properties.emplace_back("padding", formatPadding(m_padding));
    }
}

// Row.

void Row::setAlignment(Alignment alignment)
{
    if (assignProperty(PositionerProperties::alignment, m_alignment, alignment)) {
        requestArrange();
    }
}

void Row::polish()
{
    float width = 0;
    float height = 0;
    std::size_t count = 0;

    for (const auto& child : children()) {
        if (child->isVisible()) {
            width += child->width();
            height = std::max(height, child->height());
            ++count;
        }
    }

    if (count > 1) {
        width += spacing() * float(count - 1);
    }

    setImplicitSize(width + padding().left + padding().right, height + padding().top + padding().bottom);
}

void Row::arrange()
{
    const bool mirror = isMirrored();
    const float contentHeight = height() - padding().top - padding().bottom;
    float offset = 0;

    for (const auto& child : children()) {
        if (!child->isVisible()) {
            continue;
        }

        const float childWidth = child->width();
        const float x = mirror ? width() - padding().right - offset - childWidth : padding().left + offset;
        child->setPosition({x, padding().top + alignedOffset(m_alignment, contentHeight, child->height())});
        offset += childWidth + spacing();
    }
}

Insertion Row::insertionAt(Point point) const
{
    return linearInsertion(*this, point, true, isMirrored(), padding());
}

void Row::describe(ItemDescription& description) const
{
    Positioner::describe(description);

    if (m_alignment != Alignment::Auto) {
        description.properties.emplace_back("alignment", alignmentName(m_alignment));
    }
}

// Column.

void Column::setAlignment(Alignment alignment)
{
    if (assignProperty(PositionerProperties::alignment, m_alignment, alignment)) {
        requestArrange();
    }
}

void Column::polish()
{
    float width = 0;
    float height = 0;
    std::size_t count = 0;

    for (const auto& child : children()) {
        if (child->isVisible()) {
            width = std::max(width, child->width());
            height += child->height();
            ++count;
        }
    }

    if (count > 1) {
        height += spacing() * float(count - 1);
    }

    setImplicitSize(width + padding().left + padding().right, height + padding().top + padding().bottom);
}

void Column::arrange()
{
    const bool mirror = isMirrored();
    const float contentWidth = width() - padding().left - padding().right;
    float y = padding().top;

    for (const auto& child : children()) {
        if (!child->isVisible()) {
            continue;
        }

        child->setPosition({padding().left + alignedOffset(m_alignment, contentWidth, child->width(), mirror), y});
        y += child->height() + spacing();
    }
}

Insertion Column::insertionAt(Point point) const
{
    return linearInsertion(*this, point, false, false, padding());
}

void Column::describe(ItemDescription& description) const
{
    Positioner::describe(description);

    if (m_alignment != Alignment::Auto) {
        description.properties.emplace_back("alignment", alignmentName(m_alignment));
    }
}

// Flow.

void Flow::setFlow(FlowDirection flow)
{
    if (assignProperty(PositionerProperties::flow, m_flow, flow)) {
        relayout();
    }
}

void Flow::geometryChanged()
{
    // The lines are wrapped again in the new size (the implicit size across them follows).
    relayout();
}

float Flow::place(float length, std::vector<Placement>* placements) const
{
    const bool rows = m_flow == FlowDirection::LeftToRight;
    float along = 0;
    float across = 0;
    float lineThickness = 0;
    bool lineEmpty = true;

    for (const auto& child : children()) {
        if (!child->isVisible()) {
            continue;
        }

        const float size = rows ? child->width() : child->height();
        const float thickness = rows ? child->height() : child->width();

        if (!lineEmpty && along + spacing() + size > length) {
            across += lineThickness + spacing();
            along = 0;
            lineThickness = 0;
            lineEmpty = true;
        }

        if (!lineEmpty) {
            along += spacing();
        }

        if (placements != nullptr) {
            placements->push_back({child.get(), along, across});
        }

        along += size;
        lineThickness = std::max(lineThickness, thickness);
        lineEmpty = false;
    }

    return lineEmpty && across == 0 ? 0 : across + lineThickness;
}

void Flow::polish()
{
    const Padding& pad = padding();
    const bool rows = m_flow == FlowDirection::LeftToRight;
    // Along the lines: one line (never the size given: the implicit size does not follow the size it gives).
    float line = 0;
    std::size_t count = 0;

    for (const auto& child : children()) {
        if (child->isVisible()) {
            line += rows ? child->width() : child->height();
            ++count;
        }
    }

    if (count > 1) {
        line += spacing() * float(count - 1);
    }

    // Across: the lines wrapped in the size the flow has, set or given (else one line).
    const bool definite = rows ? hasDefiniteWidth() : hasDefiniteHeight();
    const float length = definite ? (rows ? width() - pad.left - pad.right : height() - pad.top - pad.bottom) : line;
    const float across = place(length, nullptr);

    if (rows) {
        setImplicitSize(line + pad.left + pad.right, across + pad.top + pad.bottom);
    }
    else {
        setImplicitSize(across + pad.left + pad.right, line + pad.top + pad.bottom);
    }
}

void Flow::arrange()
{
    const Padding& pad = padding();
    const bool rows = m_flow == FlowDirection::LeftToRight;
    const bool mirror = isMirrored();
    const float length = rows ? width() - pad.left - pad.right : height() - pad.top - pad.bottom;
    std::vector<Placement> placements;
    place(length, &placements);

    for (const Placement& placement : placements) {
        Item& child = *placement.item;
        float x = rows ? placement.along : placement.across;
        const float y = rows ? placement.across : placement.along;

        if (mirror) {
            // From the right: the rows fill from it, the columns start at it.
            x = width() - pad.left - pad.right - x - child.width();
        }

        child.setPosition({pad.left + x, pad.top + y});
    }
}

Insertion Flow::insertionAt(Point point) const
{
    const Padding& pad = padding();
    const bool rows = m_flow == FlowDirection::LeftToRight;
    const bool mirror = isMirrored();
    // The lines as the children are placed.
    struct Line
    {
        std::size_t first;
        std::size_t end;
        float start;
        float finish;
    };
    std::vector<Line> lines;
    const auto items = children();
    float lastAcross = -Unlimited;

    for (std::size_t index = 0; index < items.size(); ++index) {
        const Item& child = *items[index];

        if (!child.isVisible()) {
            continue;
        }

        const Rect rect = child.geometry();
        // The children of a line share their top (a row) or their side toward the start (a column).
        const float across = rows ? rect.y : (mirror ? rect.right() : rect.x);
        const bool sameLine = !lines.empty() && std::abs(across - lastAcross) < 0.01f;

        if (!sameLine) {
            lines.push_back({index, index + 1, rows ? rect.y : rect.x, rows ? rect.bottom() : rect.right()});
        }
        else {
            Line& line = lines.back();
            line.end = index + 1;
            line.start = std::min(line.start, rows ? rect.y : rect.x);
            line.finish = std::max(line.finish, rows ? rect.bottom() : rect.right());
        }

        lastAcross = across;
    }

    if (lines.empty()) {
        return linearInsertion(*this, point, rows, rows && mirror, pad);
    }

    // The line under the point, else the nearest.
    const float across = rows ? point.y : point.x;
    const Line* chosen = &lines.front();
    float distance = Unlimited;

    for (const Line& line : lines) {
        const float d = across < line.start ? line.start - across : (across > line.finish ? across - line.finish : 0);

        if (d < distance) {
            distance = d;
            chosen = &line;
        }
    }

    // Inside the line, as in a row (or a column) of its children.
    Insertion insertion;
    insertion.kind = Insertion::Kind::Index;
    insertion.position = point;
    insertion.index = chosen->end;
    const float along = rows ? point.x : point.y;
    const Item* previous = nullptr;
    const Item* next = nullptr;

    for (std::size_t index = chosen->first; index < chosen->end; ++index) {
        const Item& child = *items[index];

        if (!child.isVisible()) {
            continue;
        }

        const Rect rect = child.geometry();
        const float middle = rows ? rect.x + rect.width / 2 : rect.y + rect.height / 2;

        if (rows && mirror ? along > middle : along < middle) {
            insertion.index = index;
            next = &child;
            break;
        }

        previous = &child;
    }

    const bool reversed = rows && mirror;
    const auto startOf = [&](const Item& item) {
        const Rect rect = item.geometry();
        return rows ? (reversed ? rect.right() : rect.x) : rect.y;
    };
    const auto endOf = [&](const Item& item) {
        const Rect rect = item.geometry();
        return rows ? (reversed ? rect.x : rect.right()) : rect.bottom();
    };
    float line = 0;

    if (previous != nullptr && next != nullptr) {
        line = (endOf(*previous) + startOf(*next)) / 2;
    }
    else if (next != nullptr) {
        line = startOf(*next);
    }
    else {
        line = endOf(*previous);
    }

    const float thickness = chosen->finish - chosen->start;
    insertion.highlight = rows ? Rect{line - InsertionLine / 2, chosen->start, InsertionLine, thickness}
                               : Rect{chosen->start, line - InsertionLine / 2, thickness, InsertionLine};
    return insertion;
}

void Flow::describe(ItemDescription& description) const
{
    Positioner::describe(description);

    if (m_flow == FlowDirection::TopToBottom) {
        description.properties.emplace_back("flow", "topToBottom");
    }
}

} // namespace ikizama::gui
