#include "items/anchors.h"

#include <optional>

namespace ikizama::gui {

namespace {

bool isHorizontal(AnchorEdge edge)
{
    return edge == AnchorEdge::Left || edge == AnchorEdge::HorizontalCenter || edge == AnchorEdge::Right;
}

AnchorEdge mirrored(AnchorEdge edge)
{
    if (edge == AnchorEdge::Left) {
        return AnchorEdge::Right;
    }

    if (edge == AnchorEdge::Right) {
        return AnchorEdge::Left;
    }

    return edge;
}

// Where the line is in the units of the parent of the item; nothing when it is not set, not on the axis, or not an
// edge of the parent or of a sibling.
std::optional<float> lineValue(const Item& item, const AnchorLine& line, bool horizontal, bool mirror)
{
    const Item* parent = item.parent();

    if (!line.isSet() || parent == nullptr) {
        return std::nullopt;
    }

    std::shared_ptr<Item> held;
    const Item* target = parent;

    if (!line.parent) {
        held = line.item.lock();
        target = held.get();

        if (target == nullptr || target == &item || (target != parent && target->parent() != parent)) {
            return std::nullopt;
        }
    }

    const AnchorEdge edge = mirror ? mirrored(line.edge) : line.edge;

    if (isHorizontal(edge) != horizontal) {
        return std::nullopt;
    }

    const Rect rect = target == parent ? parent->boundingRect() : target->geometry();

    switch (edge) {
        case AnchorEdge::Left:
            return rect.x;
        case AnchorEdge::HorizontalCenter:
            return rect.x + rect.width / 2;
        case AnchorEdge::Right:
            return rect.right();
        case AnchorEdge::Top:
            return rect.y;
        case AnchorEdge::VerticalCenter:
            return rect.y + rect.height / 2;
        case AnchorEdge::Bottom:
            return rect.bottom();
        case AnchorEdge::Baseline:
            return rect.y + target->baselineOffset();
        case AnchorEdge::None:
            break;
    }

    return std::nullopt;
}

} // namespace

void resolveAnchors(Item& item)
{
    const Anchors& anchors = item.anchors();
    // Mirrored, the left anchor is the right one with its margin and the other way round (QML's LayoutMirroring).
    const bool mirror = item.isMirrored();
    const auto left = lineValue(item, mirror ? anchors.right : anchors.left, true, mirror);
    const auto right = lineValue(item, mirror ? anchors.left : anchors.right, true, mirror);
    const auto center = lineValue(item, anchors.horizontalCenter, true, mirror);
    const float leftMargin = mirror ? anchors.rightMarginValue() : anchors.leftMarginValue();
    const float rightMargin = mirror ? anchors.leftMarginValue() : anchors.rightMarginValue();
    const float centerOffset = mirror ? -anchors.horizontalCenterOffset : anchors.horizontalCenterOffset;

    if (left && right) {
        const float x = *left + leftMargin;
        item.assignWidth(*right - rightMargin - x);
        item.setX(x);
    }
    else if (left && center) {
        const float x = *left + leftMargin;
        item.assignWidth(2 * (*center + centerOffset - x));
        item.setX(x);
    }
    else if (right && center) {
        const float end = *right - rightMargin;
        item.assignWidth(2 * (end - (*center + centerOffset)));
        item.setX(end - item.width());
    }
    else {
        item.clearAssignedWidth();

        if (left) {
            item.setX(*left + leftMargin);
        }
        else if (right) {
            item.setX(*right - rightMargin - item.width());
        }
        else if (center) {
            item.setX(*center + centerOffset - item.width() / 2);
        }
    }

    const auto top = lineValue(item, anchors.top, false, false);
    const auto bottom = lineValue(item, anchors.bottom, false, false);
    const auto middle = lineValue(item, anchors.verticalCenter, false, false);
    const float topMargin = anchors.topMarginValue();
    const float bottomMargin = anchors.bottomMarginValue();

    if (top && bottom) {
        const float y = *top + topMargin;
        item.assignHeight(*bottom - bottomMargin - y);
        item.setY(y);
    }
    else if (top && middle) {
        const float y = *top + topMargin;
        item.assignHeight(2 * (*middle + anchors.verticalCenterOffset - y));
        item.setY(y);
    }
    else if (bottom && middle) {
        const float end = *bottom - bottomMargin;
        item.assignHeight(2 * (end - (*middle + anchors.verticalCenterOffset)));
        item.setY(end - item.height());
    }
    else {
        item.clearAssignedHeight();

        if (top) {
            item.setY(*top + topMargin);
        }
        else if (bottom) {
            item.setY(*bottom - bottomMargin - item.height());
        }
        else if (middle) {
            item.setY(*middle + anchors.verticalCenterOffset - item.height() / 2);
        }
        else if (const auto baseline = lineValue(item, anchors.baseline, false, false)) {
            item.setY(*baseline + anchors.baselineOffset - item.baselineOffset());
        }
    }
}

} // namespace ikizama::gui
