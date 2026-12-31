#pragma once

// U08: how a RowLayout, a ColumnLayout and the rows and columns of a GridLayout share a length (docs/layout.md). Each
// segment (a child, a column) has a minimum, a preferred and a maximum size, and fills or not:
//
// - with more than the preferred sizes, every segment has its preferred size and the segments that fill share what is
//   left in proportion to their stretch (1 when 0), each up to its maximum (what one cannot take goes to the others);
//   nothing fills: the space stays at the end;
// - with less, the segments that fill shrink first, from their preferred sizes toward their minimums by the same
//   fraction of the way (they reach their minimums together); when they are all at their minimums, the others shrink
//   the same way (a sidebar of fixed width keeps it while the content that fills can give way);
// - with less than the minimums, every segment has its minimum (and the layout overflows).
//
// The CSS flexbox maps onto it: flex-basis is the preferred size, flex-grow the stretch of a segment that fills,
// flex-shrink the way to the minimum (first those that fill, then the others).
#include "items/layoutproperties.h"

#include <span>

namespace ikizama::gui {

struct LayoutSegment
{
    float minimum = 0;
    float preferred = 0;
    float maximum = Unlimited;
    float stretch = 0;
    bool fill = false;

    friend bool operator==(const LayoutSegment&, const LayoutSegment&) = default;
};

// The size of each segment in the length (the spacing between them already taken out). sizes has one entry per
// segment. The segments must be consistent: minimum <= preferred <= maximum.
void distribute(std::span<const LayoutSegment> segments, float length, std::span<float> sizes);

// The minimum, preferred and maximum sizes of segments put one after the other with the spacing between them.
[[nodiscard]] LayoutSegment sumSegments(std::span<const LayoutSegment> segments, float spacing);

// Makes the sizes of a segment consistent: the maximum at least the minimum (the minimum wins), the preferred between
// them; a segment that does not fill has its preferred size as its maximum.
void normalize(LayoutSegment& segment);

} // namespace ikizama::gui
