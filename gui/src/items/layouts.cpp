#include "items/layouts.h"

#include "items/positioners.h"
#include "items/treedump.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_set>

namespace ikizama::gui {

namespace {

constexpr float InsertionLine = 2;

float validLength(float length)
{
    return std::isfinite(length) ? std::max(0.0f, length) : 0.0f;
}

// What a layout reads of a child along an axis.
struct Hints
{
    // Without the margins, normalized.
    LayoutSegment segment;
    float marginStart = 0;
    float marginEnd = 0;
    Alignment alignment = Alignment::Auto;

    // With the margins: what the child takes of its column or row.
    [[nodiscard]] LayoutSegment outer() const
    {
        LayoutSegment result = segment;
        const float margins = marginStart + marginEnd;
        result.minimum += margins;
        result.preferred += margins;
        result.maximum += margins;
        return result;
    }
};

Hints hintsOf(const Item& item, bool horizontal)
{
    const LayoutProperties& properties = item.layoutProperties();
    const SizeConstraints constraints = item.sizeConstraints();
    Hints hints;
    LayoutSegment& segment = hints.segment;

    if (horizontal) {
        segment.minimum = properties.minimumWidth.value_or(constraints.minimum.width);
        segment.maximum = properties.maximumWidth.value_or(constraints.maximum.width);
        segment.preferred = properties.preferredWidth ? *properties.preferredWidth
                            : item.hasExplicitWidth() ? item.explicitWidth()
                                                      : item.implicitWidth();
        segment.fill = properties.fillWidth.value_or(constraints.fillWidth);
        segment.stretch = properties.horizontalStretch;
        hints.marginStart = validLength(properties.leftMargin.value_or(properties.margins));
        hints.marginEnd = validLength(properties.rightMargin.value_or(properties.margins));
        hints.alignment = properties.horizontalAlignment;
    }
    else {
        segment.minimum = properties.minimumHeight.value_or(constraints.minimum.height);
        segment.maximum = properties.maximumHeight.value_or(constraints.maximum.height);
        segment.preferred = properties.preferredHeight ? *properties.preferredHeight
                            : item.hasExplicitHeight() ? item.explicitHeight()
                                                       : item.implicitHeight();
        segment.fill = properties.fillHeight.value_or(constraints.fillHeight);
        segment.stretch = properties.verticalStretch;
        hints.marginStart = validLength(properties.topMargin.value_or(properties.margins));
        hints.marginEnd = validLength(properties.bottomMargin.value_or(properties.margins));
        hints.alignment = properties.verticalAlignment;
    }

    normalize(segment);
    return hints;
}

// The size of a child in the space of its cell (its margins taken out).
float sizeIn(const Hints& hints, float space)
{
    const LayoutSegment& segment = hints.segment;

    if (segment.fill) {
        return std::clamp(space, segment.minimum, segment.maximum);
    }

    return std::max(segment.minimum, std::min(segment.preferred, space));
}

} // namespace

void Layout::setPadding(const Padding& padding)
{
    const Padding valid{
        validLength(padding.left), validLength(padding.top), validLength(padding.right), validLength(padding.bottom)};
    if (m_padding != valid) {
        const Padding before = m_padding;
        m_padding = valid;
        paddingWritten(*this, before, valid);
        relayout();
    }
}

void Layout::relayout()
{
    requestPolish();
    requestArrange();
}

void Layout::childChanged(Item& /*child*/, ChildChange change)
{
    switch (change) {
        case ChildChange::Added:
        case ChildChange::Removed:
        case ChildChange::Moved:
        case ChildChange::Size:
        case ChildChange::ImplicitSize:
        case ChildChange::Visibility:
        case ChildChange::LayoutProperties:
            relayout();
            break;
        case ChildChange::Position:
            // Moved by someone else: back to its place.
            requestArrange();
            break;
        case ChildChange::Anchors:
            break;
    }
}

void Layout::geometryChanged()
{
    requestArrange();
}

SizeConstraints Layout::sizeConstraints() const
{
    // Measured with the implicit size.
    (void)implicitWidth();
    return m_constraints;
}

void Layout::place()
{
    m_cells.clear();
    m_rowCount = 0;
    m_columnCount = 0;
    const auto add = [&](Item& item, int row, int column, int rowSpan, int columnSpan) {
        m_cells.push_back({&item, row, column, rowSpan, columnSpan});
        m_rowCount = std::max(m_rowCount, row + rowSpan);
        m_columnCount = std::max(m_columnCount, column + columnSpan);
    };

    if (m_kind != Kind::Grid) {
        int index = 0;

        for (const auto& child : children()) {
            if (child->isVisible()) {
                if (m_kind == Kind::Row) {
                    add(*child, 0, index, 1, 1);
                }
                else {
                    add(*child, index, 0, 1, 1);
                }

                ++index;
            }
        }

        return;
    }

    // A grid: the cursor walks the cells along the flow ("major" across the lines, "minor" along them); the cells
    // taken are kept by their position.
    const int limit = m_topToBottom ? m_rowLimit : m_columnLimit;
    std::unordered_set<std::uint64_t> taken;
    const auto key = [](int major, int minor) {
        return (std::uint64_t(std::uint32_t(major)) << 32) | std::uint32_t(minor);
    };
    const auto fits = [&](int major, int minor, int majorSpan, int minorSpan) {
        if (limit > 0 && minor + minorSpan > limit) {
            return false;
        }

        for (int a = major; a < major + majorSpan; ++a) {
            for (int b = minor; b < minor + minorSpan; ++b) {
                if (taken.contains(key(a, b))) {
                    return false;
                }
            }
        }

        return true;
    };
    int cursorMajor = 0;
    int cursorMinor = 0;

    for (const auto& child : children()) {
        if (!child->isVisible()) {
            continue;
        }

        const LayoutProperties& properties = child->layoutProperties();
        int rowSpan = std::max(1, properties.rowSpan);
        int columnSpan = std::max(1, properties.columnSpan);
        int& minorSpan = m_topToBottom ? rowSpan : columnSpan;
        const int majorSpan = m_topToBottom ? columnSpan : rowSpan;

        if (limit > 0) {
            minorSpan = std::min(minorSpan, limit);
        }

        const int wantedMajor = m_topToBottom ? properties.column : properties.row;
        const int wantedMinor = m_topToBottom ? properties.row : properties.column;
        int major = cursorMajor;
        int minor = cursorMinor;

        if (wantedMajor >= 0 || wantedMinor >= 0) {
            // Placed by hand: its cell, even over another child.
            major = wantedMajor >= 0 ? wantedMajor : cursorMajor;
            minor = wantedMinor >= 0 ? wantedMinor : cursorMinor;

            if (limit > 0) {
                minor = std::min(minor, limit - minorSpan);
            }
        }
        else {
            while (!fits(major, minor, majorSpan, minorSpan)) {
                ++minor;

                if (limit > 0 && minor + minorSpan > limit) {
                    minor = 0;
                    ++major;
                }
            }
        }

        for (int a = major; a < major + majorSpan; ++a) {
            for (int b = minor; b < minor + minorSpan; ++b) {
                taken.insert(key(a, b));
            }
        }

        if (m_topToBottom) {
            add(*child, minor, major, rowSpan, columnSpan);
        }
        else {
            add(*child, major, minor, rowSpan, columnSpan);
        }

        cursorMajor = major;
        cursorMinor = minor + minorSpan;

        if (limit > 0 && cursorMinor >= limit) {
            cursorMinor = 0;
            ++cursorMajor;
        }
    }
}

void Layout::measure(bool horizontal, std::vector<LayoutSegment>& segments) const
{
    const int count = horizontal ? m_columnCount : m_rowCount;
    const float spacing = horizontal ? m_columnSpacing : m_rowSpacing;
    segments.assign(std::size_t(count), LayoutSegment{0, 0, 0, 0, false});
    std::vector<bool> used(static_cast<std::size_t>(count));

    // The children in one track first, then those that span several.
    for (const Cell& cell : m_cells) {
        if ((horizontal ? cell.columnSpan : cell.rowSpan) != 1) {
            continue;
        }

        const std::size_t index = std::size_t(horizontal ? cell.column : cell.row);
        const LayoutSegment child = hintsOf(*cell.item, horizontal).outer();
        LayoutSegment& track = segments[index];

        if (!used[index]) {
            track = child;
            used[index] = true;
        }
        else {
            track.minimum = std::max(track.minimum, child.minimum);
            track.preferred = std::max(track.preferred, child.preferred);
            track.maximum = std::max(track.maximum, child.maximum);
            track.fill = track.fill || child.fill;
            track.stretch = std::max(track.stretch, child.stretch);
        }
    }

    for (LayoutSegment& track : segments) {
        normalize(track);
    }

    for (const Cell& cell : m_cells) {
        const int span = horizontal ? cell.columnSpan : cell.rowSpan;

        if (span == 1) {
            continue;
        }

        const auto first = std::size_t(horizontal ? cell.column : cell.row);
        const std::span<LayoutSegment> tracks(segments.data() + first, std::size_t(span));
        const LayoutSegment child = hintsOf(*cell.item, horizontal).outer();
        const LayoutSegment total = sumSegments(tracks, spacing);
        // What the tracks lack for the child, in equal parts.
        const float minimum = std::max(0.0f, child.minimum - total.minimum) / float(span);
        const float preferred = std::max(0.0f, child.preferred - total.preferred) / float(span);

        for (LayoutSegment& track : tracks) {
            track.minimum += minimum;
            track.preferred += preferred;

            if (!track.fill) {
                // Its maximum is its preferred size: it grows with it.
                track.maximum = std::max(track.maximum, track.preferred);
            }

            if (child.fill && !total.fill) {
                track.fill = true;
                track.maximum = Unlimited;
            }

            normalize(track);
        }
    }
}

void Layout::updateImplicitSize()
{
    const LayoutSegment width = sumSegments(m_columnSegments, m_columnSpacing);
    const LayoutSegment height = sumSegments(m_rowSegments, m_rowSpacing);
    const float horizontal = m_padding.left + m_padding.right;
    const float vertical = m_padding.top + m_padding.bottom;
    const SizeConstraints constraints{{width.minimum + horizontal, height.minimum + vertical},
                                      {width.maximum + horizontal, height.maximum + vertical},
                                      true,
                                      true};
    const bool changed = constraints != m_constraints;
    m_constraints = constraints;
    setImplicitSize(width.preferred + horizontal, height.preferred + vertical);

    if (changed) {
        notifyParent(ChildChange::ImplicitSize);
    }
}

void Layout::polish()
{
    place();
    measure(true, m_columnSegments);
    measure(false, m_rowSegments);
    updateImplicitSize();
}

void Layout::layoutTracks(bool horizontal, std::vector<Track>& tracks) const
{
    const std::vector<LayoutSegment>& segments = horizontal ? m_columnSegments : m_rowSegments;
    const float spacing = horizontal ? m_columnSpacing : m_rowSpacing;
    const float start = horizontal ? m_padding.left : m_padding.top;
    const float content =
        horizontal ? width() - m_padding.left - m_padding.right : height() - m_padding.top - m_padding.bottom;
    std::vector<float> sizes(segments.size());
    const float gaps = segments.empty() ? 0 : spacing * float(segments.size() - 1);
    distribute(segments, content - gaps, sizes);

    // A single track is the whole length (the column of a ColumnLayout is its width: the children align in it); with
    // more, what no track takes stays at the end.
    if (sizes.size() == 1) {
        sizes[0] = std::max(sizes[0], content);
    }

    tracks.resize(segments.size());
    const bool mirror = horizontal && isMirrored();
    float position = start;

    for (std::size_t index = 0; index < segments.size(); ++index) {
        // Mirrored: the same tracks from the right of the content.
        tracks[index] = {mirror ? start + content - (position - start) - sizes[index] : position, sizes[index]};
        position += sizes[index] + spacing;
    }
}

void Layout::arrange()
{
    const bool mirror = isMirrored();
    const auto extent = [](const std::vector<Track>& tracks, int first, int span) {
        float low = Unlimited;
        float high = -Unlimited;

        for (int index = first; index < first + span && index < int(tracks.size()); ++index) {
            low = std::min(low, tracks[std::size_t(index)].start);
            high = std::max(high, tracks[std::size_t(index)].start + tracks[std::size_t(index)].size);
        }

        return low <= high ? Track{low, high - low} : Track{0, 0};
    };

    // The widths first: the heights of the children may follow them (a wrapped text).
    layoutTracks(true, m_columnTracks);

    for (const Cell& cell : m_cells) {
        const Hints hints = hintsOf(*cell.item, true);
        const Track column = extent(m_columnTracks, cell.column, cell.columnSpan);
        cell.item->assignWidth(sizeIn(hints, column.size - hints.marginStart - hints.marginEnd));
    }

    measure(false, m_rowSegments);
    updateImplicitSize();
    layoutTracks(false, m_rowTracks);

    for (const Cell& cell : m_cells) {
        Item& item = *cell.item;
        const Hints vertical = hintsOf(item, false);
        const Track row = extent(m_rowTracks, cell.row, cell.rowSpan);
        const float rowSpace = row.size - vertical.marginStart - vertical.marginEnd;
        item.assignHeight(sizeIn(vertical, rowSpace));
        const Hints horizontal = hintsOf(item, true);
        const Track column = extent(m_columnTracks, cell.column, cell.columnSpan);
        const float columnSpace = column.size - horizontal.marginStart - horizontal.marginEnd;
        const Alignment verticalAlignment =
            vertical.alignment == Alignment::Auto ? Alignment::Center : vertical.alignment;
        item.setPosition(
            {column.start + horizontal.marginStart +
                 alignedOffset(horizontal.alignment, columnSpace, item.width(), mirror),
             row.start + vertical.marginStart + alignedOffset(verticalAlignment, rowSpace, item.height())});
    }
}

Insertion Layout::insertionAt(Point point) const
{
    if (m_kind == Kind::Row) {
        return linearInsertion(*this, point, true, isMirrored(), m_padding);
    }

    if (m_kind == Kind::Column) {
        return linearInsertion(*this, point, false, false, m_padding);
    }

    // The track under the value (the half spacings around it included); past the last one, a new track when the grid
    // may grow that way.
    const auto trackAt = [](const std::vector<Track>& tracks,
                            float value,
                            float spacing,
                            bool reversed,
                            bool canGrow,
                            float origin,
                            int& index) -> Track {
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            const Track& track = tracks[i];

            if (value >= track.start - spacing / 2 && value < track.start + track.size + spacing / 2) {
                index = int(i);
                return track;
            }
        }

        if (tracks.empty()) {
            index = 0;
            return {reversed ? origin - InsertionLine : origin, InsertionLine};
        }

        const Track& first = tracks.front();
        const Track& last = tracks.back();
        const bool beforeFirst = reversed ? value >= first.start + first.size : value < first.start;

        if (beforeFirst) {
            index = 0;
            return first;
        }

        if (!canGrow) {
            index = int(tracks.size()) - 1;
            return last;
        }

        index = int(tracks.size());
        return {reversed ? last.start - spacing - InsertionLine : last.start + last.size + spacing, InsertionLine};
    };
    const bool mirror = isMirrored();
    const bool columnsGrow = m_topToBottom || m_columnLimit <= 0 || int(m_columnTracks.size()) < m_columnLimit;
    const bool rowsGrow = !m_topToBottom || m_rowLimit <= 0 || int(m_rowTracks.size()) < m_rowLimit;
    Insertion insertion;
    insertion.kind = Insertion::Kind::Cell;
    insertion.position = point;
    const Track column = trackAt(m_columnTracks,
                                 point.x,
                                 m_columnSpacing,
                                 mirror,
                                 columnsGrow,
                                 mirror ? width() - m_padding.right : m_padding.left,
                                 insertion.column);
    const Track row = trackAt(m_rowTracks, point.y, m_rowSpacing, false, rowsGrow, m_padding.top, insertion.row);
    insertion.highlight = {column.start, row.start, column.size, row.size};
    return insertion;
}

void Layout::describe(ItemDescription& description) const
{
    Item::describe(description);
    auto& properties = description.properties;

    if (m_kind == Kind::Row && m_columnSpacing != 0) {
        properties.emplace_back("spacing", formatNumber(m_columnSpacing));
    }

    if (m_kind == Kind::Column && m_rowSpacing != 0) {
        properties.emplace_back("spacing", formatNumber(m_rowSpacing));
    }

    if (m_padding != Padding{}) {
        properties.emplace_back("padding", formatPadding(m_padding));
    }
}

void RowLayout::setSpacing(float spacing)
{
    if (assignProperty(LayoutItemProperties::spacing, m_columnSpacing, validLength(spacing))) {
        relayout();
    }
}

void ColumnLayout::setSpacing(float spacing)
{
    if (assignProperty(LayoutItemProperties::spacing, m_rowSpacing, validLength(spacing))) {
        relayout();
    }
}

void GridLayout::setColumns(int columns)
{
    if (assignProperty(LayoutItemProperties::columns, m_columnLimit, std::max(0, columns))) {
        relayout();
    }
}

void GridLayout::setRows(int rows)
{
    if (assignProperty(LayoutItemProperties::rows, m_rowLimit, std::max(0, rows))) {
        relayout();
    }
}

void GridLayout::setFlow(GridFlow flow)
{
    if (assignProperty(LayoutItemProperties::flow, m_topToBottom, flow == GridFlow::TopToBottom)) {
        relayout();
    }
}

void GridLayout::setRowSpacing(float spacing)
{
    if (assignProperty(LayoutItemProperties::rowSpacing, m_rowSpacing, validLength(spacing))) {
        relayout();
    }
}

void GridLayout::setColumnSpacing(float spacing)
{
    if (assignProperty(LayoutItemProperties::columnSpacing, m_columnSpacing, validLength(spacing))) {
        relayout();
    }
}

void GridLayout::describe(ItemDescription& description) const
{
    Layout::describe(description);
    auto& properties = description.properties;

    if (m_columnLimit > 0) {
        properties.emplace_back("columns", std::to_string(m_columnLimit));
    }

    if (m_rowLimit > 0) {
        properties.emplace_back("rows", std::to_string(m_rowLimit));
    }

    if (m_topToBottom) {
        properties.emplace_back("flow", "topToBottom");
    }

    if (m_rowSpacing != 0) {
        properties.emplace_back("rowSpacing", formatNumber(m_rowSpacing));
    }

    if (m_columnSpacing != 0) {
        properties.emplace_back("columnSpacing", formatNumber(m_columnSpacing));
    }
}

// U21: the stack.

void StackLayout::setCurrentIndex(int index)
{
    if (assignProperty(LayoutItemProperties::currentIndex, m_currentIndex, index)) {
        showCurrent();
        requestArrange();
    }
}

void StackLayout::showCurrent()
{
    if (m_showing) {
        return;
    }

    m_showing = true;

    for (std::size_t index = 0; index < children().size(); ++index) {
        Item& child = *children()[index];

        if (const bool current = std::ptrdiff_t(index) == m_currentIndex; child.isVisible() != current) {
            child.setVisible(current);
        }
    }

    m_showing = false;
}

void StackLayout::polish()
{
    float width = 0;
    float height = 0;

    for (const auto& child : children()) {
        width = std::max(width, child->hasExplicitWidth() ? child->explicitWidth() : child->implicitWidth());
        height = std::max(height, child->hasExplicitHeight() ? child->explicitHeight() : child->implicitHeight());
    }

    setImplicitSize(width, height);
}

void StackLayout::arrange()
{
    if (m_currentIndex < 0 || std::size_t(m_currentIndex) >= children().size()) {
        return;
    }

    Item& child = *children()[std::size_t(m_currentIndex)];
    child.setPosition({0, 0});
    child.assignWidth(width());
    child.assignHeight(height());
}

void StackLayout::childChanged(Item& /*child*/, ChildChange change)
{
    if (change == ChildChange::Added || change == ChildChange::Removed || change == ChildChange::Moved) {
        showCurrent();
    }

    requestPolish();
    requestArrange();
}

void StackLayout::geometryChanged()
{
    requestArrange();
}

void StackLayout::describe(ItemDescription& description) const
{
    Item::describe(description);
    description.properties.emplace_back("currentIndex", std::to_string(m_currentIndex));
}

} // namespace ikizama::gui
