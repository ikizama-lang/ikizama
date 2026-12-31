#pragma once

// U08: the anchors of an item resolved in its parent (QML's rules, docs/layout.md). Called by Item::arrange() for the
// anchored children, siblings first when a child is anchored to them.
#include "items/item.h"

namespace ikizama::gui {

// Places the item (and sizes it, when two lines of an axis are anchored) by its anchors in its parent.
void resolveAnchors(Item& item);

// The siblings the anchors of the item refer to.
template <typename Function>
void forEachAnchorSibling(const Item& item, Function&& function)
{
    const Anchors& anchors = item.anchors();

    for (const AnchorLine* line : {&anchors.left,
                                   &anchors.horizontalCenter,
                                   &anchors.right,
                                   &anchors.top,
                                   &anchors.verticalCenter,
                                   &anchors.bottom,
                                   &anchors.baseline}) {
        if (!line->isSet() || line->parent) {
            continue;
        }

        const std::shared_ptr<Item> target = line->item.lock();

        if (target && target.get() != &item && target->parent() == item.parent()) {
            function(*target);
        }
    }
}

} // namespace ikizama::gui
