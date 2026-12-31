#pragma once

// U07: the textual tree of the items (DU14, docs/testing.md): one line per item, indented by its depth, with its
// reference, type, name, text, rectangle in the window and states, and optionally its properties that are not their
// default. The first view of an application for its tests and for whoever drives it (U12, U12b), people and models
// alike: compact, stable, the same on every machine.
//
//     @1 Item [0,0 320x200]
//       @2 Rectangle #card [16,16 200x120]
//         @3 Text "Hello, world" [28,24 85x17]
//         @4 Text "A text that does not fit and is…" [28,48 176x17] elided
#include "render/color.h"
#include "render/geometry.h"

#include <cstddef>
#include <string>

namespace ikizama::gui {

class Item;

struct TreeDumpOptions
{
    // Leave out the items that are not visible (and their children) and those out of the window.
    bool onlyVisible = false;
    // Add the properties that are not their default (`color=#3366ff radius=8`).
    bool properties = false;
    // Texts longer than this (in characters) end with "…".
    std::size_t maximumText = 60;
    // U12: the references (`@12`): left out of the snapshots, where an item more would change those after it.
    bool references = true;
};

// The tree of the item and its descendants.
[[nodiscard]] std::string dumpTree(const Item& item, const TreeDumpOptions& options = {});

// U12: the line of the item alone, without its descendants nor the line break at the end (the messages of the selectors).
[[nodiscard]] std::string describeItem(const Item& item, const TreeDumpOptions& options = {});
// U12: what can be seen of the item: the bounding box of its rectangle in the window, cut by the window and by the clips
// of its ancestors (empty: offscreen).
[[nodiscard]] Rect visibleRect(const Item& item);
// U21b: visibleRect() without what is under the edges of the Flickables around the item that something over them covers
// (Flickable::scrollPadding(), along the axes they scroll: the arrows of a tab bar).
[[nodiscard]] Rect uncoveredRect(const Item& item);

// A number as the tree writes it: an integer without decimals, else at most two ("12", "0.5", "3.33").
[[nodiscard]] std::string formatNumber(float value);
// #rrggbb, or #rrggbbaa when it is not opaque.
[[nodiscard]] std::string formatColor(const Color& color);

} // namespace ikizama::gui
