// The geometry of an Item: its position and its size (given, assigned by a layout, implicit), its transforms, the points
// mapped between items.
#include "items/item.h"

#include "items/scene.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

void Item::setX(float x)
{
    propertyWritten(ItemProperties::x);

    if (m_x != x) {
        m_x = x;
        markDirty(DirtyProperties);
        notifyParent(ChildChange::Position);
        propertyChanged(ItemProperties::x);
    }
}

void Item::setY(float y)
{
    propertyWritten(ItemProperties::y);

    if (m_y != y) {
        m_y = y;
        markDirty(DirtyProperties);
        notifyParent(ChildChange::Position);
        propertyChanged(ItemProperties::y);
    }
}

void Item::setPosition(Point position)
{
    setX(position.x);
    setY(position.y);
}

float Item::width() const
{
    if (m_assignedWidth) {
        return m_assignedWidthValue;
    }

    return m_explicitWidth ? m_width : implicitWidth();
}

float Item::height() const
{
    if (m_assignedHeight) {
        return m_assignedHeightValue;
    }

    return m_explicitHeight ? m_height : implicitHeight();
}

namespace {

float validSize(float size)
{
    return std::isfinite(size) ? std::max(0.0f, size) : 0.0f;
}

} // namespace

void Item::setWidth(float width)
{
    propertyWritten(ItemProperties::width);
    width = validSize(width);

    if (m_explicitWidth && m_width == width) {
        return;
    }

    const float before = this->width();
    m_explicitWidth = true;
    m_width = width;

    if (before != this->width()) {
        sizeChanged(true, false);
    }
    else {
        // Hidden by an assigned width, it is still the preferred width of its layout.
        notifyParent(ChildChange::ImplicitSize);
    }
}

void Item::setHeight(float height)
{
    propertyWritten(ItemProperties::height);
    height = validSize(height);

    if (m_explicitHeight && m_height == height) {
        return;
    }

    const float before = this->height();
    m_explicitHeight = true;
    m_height = height;

    if (before != this->height()) {
        sizeChanged(false, true);
    }
    else {
        notifyParent(ChildChange::ImplicitSize);
    }
}

void Item::assignWidth(float width)
{
    width = validSize(width);

    if (m_assignedWidth && m_assignedWidthValue == width) {
        return;
    }

    const float before = this->width();
    m_assignedWidth = true;
    m_assignedWidthValue = width;

    if (before != width) {
        sizeChanged(true, false);
    }
}

void Item::assignHeight(float height)
{
    height = validSize(height);

    if (m_assignedHeight && m_assignedHeightValue == height) {
        return;
    }

    const float before = this->height();
    m_assignedHeight = true;
    m_assignedHeightValue = height;

    if (before != height) {
        sizeChanged(false, true);
    }
}

void Item::clearAssignedWidth()
{
    if (!m_assignedWidth) {
        return;
    }

    m_assignedWidth = false;

    if (width() != m_assignedWidthValue) {
        sizeChanged(true, false);
    }
}

void Item::clearAssignedHeight()
{
    if (!m_assignedHeight) {
        return;
    }

    m_assignedHeight = false;

    if (height() != m_assignedHeightValue) {
        sizeChanged(false, true);
    }
}

void Item::setSize(Size size)
{
    setWidth(size.width);
    setHeight(size.height);
}

void Item::resetWidth()
{
    propertyWritten(ItemProperties::width);

    if (!m_explicitWidth) {
        return;
    }

    const float before = width();
    m_explicitWidth = false;

    if (width() != before) {
        sizeChanged(true, false);
    }
    else {
        notifyParent(ChildChange::ImplicitSize);
    }
}

void Item::resetHeight()
{
    propertyWritten(ItemProperties::height);

    if (!m_explicitHeight) {
        return;
    }

    const float before = height();
    m_explicitHeight = false;

    if (height() != before) {
        sizeChanged(false, true);
    }
    else {
        notifyParent(ChildChange::ImplicitSize);
    }
}

float Item::implicitWidth() const
{
    ensurePolished();
    return m_implicitWidth;
}

float Item::implicitHeight() const
{
    ensurePolished();
    return m_implicitHeight;
}

void Item::setImplicitWidth(float width)
{
    propertyWritten(ItemProperties::implicitWidth);
    m_givenImplicitWidth = true;
    changeImplicitSize(validSize(width), m_implicitHeight);
}

void Item::setImplicitHeight(float height)
{
    propertyWritten(ItemProperties::implicitHeight);
    m_givenImplicitHeight = true;
    changeImplicitSize(m_implicitWidth, validSize(height));
}

void Item::resetImplicitWidth(float width)
{
    propertyWritten(ItemProperties::implicitWidth);
    m_givenImplicitWidth = false;
    changeImplicitSize(validSize(width), m_implicitHeight);
    requestPolish();
}

void Item::resetImplicitHeight(float height)
{
    propertyWritten(ItemProperties::implicitHeight);
    m_givenImplicitHeight = false;
    changeImplicitSize(m_implicitWidth, validSize(height));
    requestPolish();
}

void Item::setImplicitSize(float width, float height)
{
    changeImplicitSize(m_givenImplicitWidth ? m_implicitWidth : validSize(width),
                       m_givenImplicitHeight ? m_implicitHeight : validSize(height));
}

void Item::changeImplicitSize(float width, float height)
{
    if (m_implicitWidth == width && m_implicitHeight == height) {
        return;
    }

    const bool widthChanges = !m_explicitWidth && !m_assignedWidth && m_implicitWidth != width;
    const bool heightChanges = !m_explicitHeight && !m_assignedHeight && m_implicitHeight != height;
    const bool implicitWidthChanges = m_implicitWidth != width;
    const bool implicitHeightChanges = m_implicitHeight != height;
    m_implicitWidth = width;
    m_implicitHeight = height;

    if (widthChanges || heightChanges) {
        sizeChanged(widthChanges, heightChanges);
    }

    if (implicitWidthChanges) {
        propertyChanged(ItemProperties::implicitWidth);
    }

    if (implicitHeightChanges) {
        propertyChanged(ItemProperties::implicitHeight);
    }

    // The layouts read it even when the size of the item hides it.
    notifyParent(ChildChange::ImplicitSize);
}

void Item::sizeChanged(bool width, bool height)
{
    // The origin of the transform and the clip follow the size; the paint fills it.
    markDirty(DirtyProperties | DirtyPaint);

    if (m_anchoredChildren > 0) {
        requestArrange();
    }

    geometryChanged();
    notifyParent(ChildChange::Size);

    if (width) {
        propertyChanged(ItemProperties::width);
    }

    if (height) {
        propertyChanged(ItemProperties::height);
    }
}

void Item::notifyParent(ChildChange change)
{
    if (m_parent != nullptr && !m_parent->m_arranging) {
        m_parent->childChanged(*this, change);
    }
}

Rect Item::geometry() const
{
    return {m_x, m_y, width(), height()};
}

Rect Item::boundingRect() const
{
    return {0, 0, width(), height()};
}

void Item::setScale(float scale)
{
    propertyWritten(ItemProperties::scale);

    if (std::isfinite(scale) && m_scale != scale) {
        m_scale = scale;
        markDirty(DirtyProperties);
        propertyChanged(ItemProperties::scale);
    }
}

void Item::setRotation(float degrees)
{
    propertyWritten(ItemProperties::rotation);

    if (std::isfinite(degrees) && m_rotation != degrees) {
        m_rotation = degrees;
        markDirty(DirtyProperties);
        propertyChanged(ItemProperties::rotation);
    }
}

void Item::setTransformOrigin(TransformOrigin origin)
{
    propertyWritten(ItemProperties::transformOrigin);

    if (m_transformOrigin != origin) {
        m_transformOrigin = origin;
        markDirty(DirtyProperties);
        propertyChanged(ItemProperties::transformOrigin);
    }
}

Point Item::originPoint() const
{
    const auto index = int(m_transformOrigin);
    const float fractions[] = {0, 0.5f, 1};
    return {width() * fractions[index % 3], height() * fractions[index / 3]};
}

Transform Item::itemTransform() const
{
    // U15: as the render thread draws it now (the input finds the item where it is seen).
    if (m_animations && !m_animations->channels.empty()) {
        TransformParts parts{shownValue(NodeChannel::X, m_x),
                             shownValue(NodeChannel::Y, m_y),
                             shownValue(NodeChannel::Scale, m_scale),
                             shownValue(NodeChannel::Rotation, m_rotation),
                             originPoint()};
        return parts.transform();
    }

    return transformParts().transform();
}

Transform Item::sceneTransform() const
{
    Transform transform = itemTransform();

    for (const Item* parent = m_parent; parent != nullptr; parent = parent->m_parent) {
        transform = parent->itemTransform() * transform;
    }

    return transform;
}

Point Item::mapToScene(Point point) const
{
    return sceneTransform().apply(point);
}

Point Item::mapFromScene(Point point) const
{
    return sceneTransform().inverted().apply(point);
}

Point Item::mapToItem(const Item* item, Point point) const
{
    const Point scene = mapToScene(point);
    return item != nullptr ? item->mapFromScene(scene) : scene;
}

Point Item::mapFromItem(const Item* item, Point point) const
{
    return mapFromScene(item != nullptr ? item->mapToScene(point) : point);
}

Rect Item::mapRectToScene(const Rect& rect) const
{
    return sceneTransform().bounds(rect);
}

} // namespace ikizama::gui
