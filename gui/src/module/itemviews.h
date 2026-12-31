#pragma once

// The views of the grouped properties of the items, as values of the module ui (itemviews.cpp).
#include "items/item.h"
#include "items/layoutproperties.h"
#include "items/mousearea.h"

#include <memory>

namespace ikizama::gui::module {

// The view of the anchors of an item: reads and writes them (`item.anchors.left = other.right`).
struct AnchorsView
{
    std::shared_ptr<Item> item;
};
// A line of an item to anchor to (`other.right`).
struct AnchorLineValue
{
    AnchorLine line;
};
// The view of the properties of an item in a layout (`item.layout.fillWidth = true`).
struct LayoutView
{
    std::shared_ptr<Item> item;
};
// The view of the drag of a MouseArea (`area.drag.target = card`).
struct DragView
{
    std::shared_ptr<MouseArea> area;
};

} // namespace ikizama::gui::module
