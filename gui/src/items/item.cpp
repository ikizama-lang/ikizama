#include "items/item.h"

#include "items/drag.h"

#include "items/action.h"
#include "items/anchors.h"
#include "items/scene.h"
#include "items/scenehost.h"
#include "items/treedump.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

Item::Item() = default;

Item::~Item()
{
    // A scene holds its items through the tree: an item destroyed in a scene is the root of a scene being destroyed,
    // which takes it out first.
    for (const std::shared_ptr<Item>& child : m_children) {
        child->m_parent = nullptr;
        child->propertyChanged(ItemProperties::parent);
    }
}

void Item::setName(std::string name)
{
    assignProperty(ItemProperties::name, m_name, std::move(name));
}

std::string Item::observableName() const
{
    if (!m_name.empty()) {
        return m_name;
    }

    std::string name = shownType();

    if (m_reference != 0) {
        name += "@" + std::to_string(m_reference);
    }

    return name;
}

std::string Item::shownType() const
{
    std::string name = m_attachment != nullptr ? m_attachment->className() : std::string();
    return name.empty() ? std::string(typeName()) : name;
}

bool Item::appendChild(std::shared_ptr<Item> child)
{
    return insertChild(m_children.size(), std::move(child));
}

bool Item::insertChild(std::size_t index, std::shared_ptr<Item> child)
{
    if (!child || child.get() == this || child->isAncestorOf(*this)) {
        return false;
    }

    // The root of a scene stays its root.
    if (child->m_scene != nullptr && child->m_scene->rootItem() == child) {
        return false;
    }

    if (child->m_parent == this) {
        // A move among the children.
        const std::size_t from = child->indexInParent();
        m_children.erase(m_children.begin() + std::ptrdiff_t(from));
        index = std::min(index > from ? index - 1 : index, m_children.size());
        Item& item = *child;
        m_children.insert(m_children.begin() + std::ptrdiff_t(index), std::move(child));
        markDirty(DirtyChildren);
        childChanged(item, ChildChange::Moved);
        propertyChanged(ItemProperties::children);
        return true;
    }

    const LayoutDirection direction = child->effectiveLayoutDirection();

    if (child->m_parent != nullptr) {
        child->m_parent->removeChild(*child);
    }

    index = std::min(index, m_children.size());
    Item& item = *child;
    m_children.insert(m_children.begin() + std::ptrdiff_t(index), std::move(child));
    attach(item, index);

    if (item.effectiveLayoutDirection() != direction) {
        item.directionChanged();
    }

    return true;
}

void Item::attach(Item& child, std::size_t /*index*/)
{
    child.m_parent = this;

    if (child.hasAnchors()) {
        ++m_anchoredChildren;
    }

    markDirty(DirtyChildren);

    if (m_scene != nullptr) {
        m_scene->enter(child);
    }

    childChanged(child, ChildChange::Added);
    child.propertyChanged(ItemProperties::parent);

    // U20: it follows the state of its new parent (without one it was enabled, if it is itself).
    if (child.m_enabled && !isEffectivelyEnabled()) {
        child.effectiveEnabledChanged();
    }

    propertyChanged(ItemProperties::children);
}

std::shared_ptr<Item> Item::removeChild(Item& child)
{
    if (child.m_parent != this) {
        return nullptr;
    }

    const auto position = m_children.begin() + std::ptrdiff_t(child.indexInParent());
    const LayoutDirection direction = child.effectiveLayoutDirection();
    std::shared_ptr<Item> held = std::move(*position);
    m_children.erase(position);
    child.m_parent = nullptr;

    if (child.hasAnchors()) {
        --m_anchoredChildren;
    }

    if (child.m_scene != nullptr) {
        child.m_scene->leave(child);
    }

    markDirty(DirtyChildren);
    // The size its layout or its anchors gave it was for this parent.
    child.clearAssignedWidth();
    child.clearAssignedHeight();

    if (child.effectiveLayoutDirection() != direction) {
        child.directionChanged();
    }

    childChanged(child, ChildChange::Removed);
    child.propertyChanged(ItemProperties::parent);

    if (child.m_enabled && !isEffectivelyEnabled()) {
        child.effectiveEnabledChanged();
    }

    propertyChanged(ItemProperties::children);
    return held;
}

void Item::removeFromParent()
{
    if (m_parent != nullptr) {
        // Keeps the item alive until it is out (the parent may hold the last reference).
        const std::shared_ptr<Item> held = m_parent->removeChild(*this);
    }
}

std::size_t Item::indexInParent() const
{
    if (m_parent == nullptr) {
        return 0;
    }

    const auto& siblings = m_parent->m_children;

    for (std::size_t index = 0; index < siblings.size(); ++index) {
        if (siblings[index].get() == this) {
            return index;
        }
    }

    return 0;
}

bool Item::isAncestorOf(const Item& item) const
{
    for (const Item* parent = item.m_parent; parent != nullptr; parent = parent->m_parent) {
        if (parent == this) {
            return true;
        }
    }

    return false;
}

void Item::setZ(float z)
{
    propertyWritten(ItemProperties::z);

    if (m_z != z) {
        m_z = z;

        if (m_parent != nullptr) {
            m_parent->markDirty(DirtyChildren);
        }

        propertyChanged(ItemProperties::z);
    }
}

void Item::setVisible(bool visible)
{
    propertyWritten(ItemProperties::visible);

    if (m_visible != visible) {
        m_visible = visible;
        markDirty(DirtyProperties);
        notifyParent(ChildChange::Visibility);

        // U09: the grabs, the hover and the focus inside it go.
        if (!visible && m_scene != nullptr) {
            m_scene->input().itemLost(*this);
        }

        propertyChanged(ItemProperties::visible);

        if (m_scene != nullptr && (m_parent == nullptr || m_parent->isEffectivelyVisible())) {
            shownChanged();
        }
    }
}

bool Item::isEffectivelyVisible() const
{
    for (const Item* item = this; item != nullptr; item = item->m_parent) {
        if (!item->m_visible) {
            return false;
        }
    }

    return true;
}

void Item::setEnabled(bool enabled)
{
    // Nothing to draw: the input and the textual tree read it.
    propertyWritten(ItemProperties::enabled);

    if (m_enabled == enabled) {
        return;
    }

    m_enabled = enabled;
    propertyChanged(ItemProperties::enabled);

    if (m_parent == nullptr || m_parent->isEffectivelyEnabled()) {
        effectiveEnabledChanged();
    }

    if (m_scene != nullptr) {
        if (!enabled) {
            m_scene->input().itemLost(*this);
        }
        else {
            // The hover comes back at the next frame.
            m_scene->changed();
        }
    }
}

void Item::effectiveEnabledChanged()
{
    propertyChanged(ItemProperties::disabled);

    for (const std::shared_ptr<Item>& child : m_children) {
        if (child->m_enabled) {
            child->effectiveEnabledChanged();
        }
    }
}

bool Item::isEffectivelyEnabled() const
{
    for (const Item* item = this; item != nullptr; item = item->m_parent) {
        if (!item->m_enabled) {
            return false;
        }
    }

    return true;
}

void Item::setOpacity(float opacity)
{
    propertyWritten(ItemProperties::opacity);

    if (std::isnan(opacity)) {
        return;
    }

    opacity = std::clamp(opacity, 0.0f, 1.0f);

    if (m_opacity != opacity) {
        m_opacity = opacity;
        markDirty(DirtyProperties);
        propertyChanged(ItemProperties::opacity);
    }
}

float Item::effectiveOpacity() const
{
    float opacity = 1;

    for (const Item* item = this; item != nullptr; item = item->m_parent) {
        opacity *= item->m_opacity;
    }

    return opacity;
}

void Item::setClip(bool clip)
{
    propertyWritten(ItemProperties::clip);

    if (m_clip != clip) {
        m_clip = clip;
        markDirty(DirtyProperties);
        propertyChanged(ItemProperties::clip);
    }
}

float Item::shownValue(NodeChannel channel, float value) const
{
    if (!m_animations || m_scene == nullptr) {
        return value;
    }

    for (const ChannelAnimation& animation : m_animations->channels) {
        if (animation.channel == channel) {
            return animation.valueAt(m_scene->host().now().value_or(m_scene->time()));
        }
    }

    return value;
}

TransformParts Item::transformParts() const
{
    // The origin also when the item is neither scaled nor rotated: the render thread may animate them (U15).
    return {m_x, m_y, m_scale, m_rotation, originPoint()};
}

void Item::setChannelAnimation(const ChannelAnimation& animation)
{
    if (!m_animations) {
        m_animations = std::make_unique<Animations>();
    }

    auto& channels = m_animations->channels;
    const auto found = std::find_if(channels.begin(), channels.end(), [&](const ChannelAnimation& channel) {
        return channel.channel == animation.channel;
    });

    if (found != channels.end()) {
        if (*found == animation) {
            return;
        }

        *found = animation;
    }
    else {
        channels.push_back(animation);
    }

    markDirty(DirtyProperties);
}

void Item::clearChannelAnimation(NodeChannel channel)
{
    if (!m_animations) {
        return;
    }

    if (std::erase_if(m_animations->channels, [&](const ChannelAnimation& c) { return c.channel == channel; }) > 0) {
        markDirty(DirtyProperties);

        if (m_animations->channels.empty() && m_animations->properties.empty()) {
            m_animations.reset();
        }
    }
}

std::span<const ChannelAnimation> Item::channelAnimations() const
{
    return m_animations ? std::span<const ChannelAnimation>(m_animations->channels)
                        : std::span<const ChannelAnimation>();
}

void Item::animationStarted(const PropertyKey& key)
{
    if (!m_animations) {
        m_animations = std::make_unique<Animations>();
    }

    m_animations->properties.push_back(&key);
}

void Item::animationEnded(const PropertyKey& key)
{
    if (!m_animations) {
        return;
    }

    auto& properties = m_animations->properties;

    if (const auto found = std::find(properties.begin(), properties.end(), &key); found != properties.end()) {
        properties.erase(found);
    }

    if (m_animations->channels.empty() && properties.empty()) {
        m_animations.reset();
    }
}

std::vector<std::string_view> Item::animatedProperties() const
{
    std::vector<std::string_view> names;

    if (m_animations) {
        for (const PropertyKey* key : m_animations->properties) {
            if (std::find(names.begin(), names.end(), key->name) == names.end()) {
                names.push_back(key->name);
            }
        }
    }

    return names;
}

const Anchors& Item::anchors() const
{
    static const Anchors none;
    return m_anchors ? *m_anchors : none;
}

void Item::setAnchors(Anchors anchors)
{
    // The anchors change as a whole (one key; a view of the module ui writes them all).
    propertyWritten(ItemProperties::anchors);
    propertyChanged(ItemProperties::anchors);
    const bool before = hasAnchors();

    if (!m_anchors) {
        m_anchors = std::make_unique<Anchors>();
    }

    *m_anchors = std::move(anchors);
    const bool after = hasAnchors();

    if (!after) {
        m_anchors.reset();
    }

    if (m_parent == nullptr) {
        return;
    }

    if (before != after) {
        m_parent->m_anchoredChildren += after ? 1 : std::uint32_t(-1);
    }

    if (!m_parent->positionsChildren()) {
        if (!after) {
            // The sizes came from the anchors.
            clearAssignedWidth();
            clearAssignedHeight();
        }

        m_parent->requestArrange();
    }

    notifyParent(ChildChange::Anchors);
}

const LayoutProperties& Item::layoutProperties() const
{
    static const LayoutProperties defaults;
    return m_layoutProperties ? *m_layoutProperties : defaults;
}

void Item::setLayoutProperties(LayoutProperties properties)
{
    propertyWritten(ItemProperties::layout);

    if (properties == layoutProperties()) {
        return;
    }

    propertyChanged(ItemProperties::layout);

    if (properties == LayoutProperties{}) {
        m_layoutProperties.reset();
    }
    else if (!m_layoutProperties) {
        m_layoutProperties = std::make_unique<LayoutProperties>(std::move(properties));
    }
    else {
        *m_layoutProperties = std::move(properties);
    }

    notifyParent(ChildChange::LayoutProperties);
}

void Item::setLayoutDirection(LayoutDirection direction)
{
    const LayoutDirection before = effectiveLayoutDirection();

    if (!assignProperty(ItemProperties::layoutDirection, m_layoutDirection, direction)) {
        return;
    }

    if (effectiveLayoutDirection() != before) {
        directionChanged();
    }
}

LayoutDirection Item::effectiveLayoutDirection() const
{
    for (const Item* item = this; item != nullptr; item = item->m_parent) {
        if (item->m_layoutDirection != LayoutDirection::Inherit) {
            return item->m_layoutDirection;
        }
    }

    return LayoutDirection::LeftToRight;
}

void Item::shownChanged()
{
    propertyChanged(ItemProperties::shown);

    for (const std::shared_ptr<Item>& child : m_children) {
        if (child->m_visible) {
            child->shownChanged();
        }
    }
}

namespace {

const std::string NoText;

} // namespace

Item::Semantics& Item::semantics()
{
    if (m_semantics == nullptr) {
        m_semantics = std::make_unique<Semantics>();
    }

    return *m_semantics;
}

const std::string& Item::accessibleState() const
{
    return m_semantics != nullptr ? m_semantics->state : NoText;
}

void Item::setAccessibleState(std::string state)
{
    if (assignProperty(ItemProperties::accessibleState, semantics().state, std::move(state)) && m_scene != nullptr) {
        m_scene->changed();
    }
}

const std::string& Item::accessibleValue() const
{
    return m_semantics != nullptr ? m_semantics->value : NoText;
}

void Item::setAccessibleValue(std::string value)
{
    if (assignProperty(ItemProperties::accessibleValue, semantics().value, std::move(value)) && m_scene != nullptr) {
        m_scene->changed();
    }
}

AccessibleRole Item::accessibleRole() const
{
    return m_semantics != nullptr ? m_semantics->role : AccessibleRole::Automatic;
}

void Item::setAccessibleRole(AccessibleRole role)
{
    if (assignProperty(ItemProperties::accessibleRole, semantics().role, role) && m_scene != nullptr) {
        m_scene->changed();
    }
}

const std::string& Item::accessibleName() const
{
    return m_semantics != nullptr ? m_semantics->name : NoText;
}

void Item::setAccessibleName(std::string name)
{
    if (assignProperty(ItemProperties::accessibleName, semantics().name, std::move(name)) && m_scene != nullptr) {
        m_scene->changed();
    }
}

const std::string& Item::accessibleDescription() const
{
    return m_semantics != nullptr ? m_semantics->description : NoText;
}

void Item::setAccessibleDescription(std::string description)
{
    if (assignProperty(ItemProperties::accessibleDescription, semantics().description, std::move(description)) &&
        m_scene != nullptr) {
        m_scene->changed();
    }
}

float Item::accessibleMinimum() const
{
    return m_semantics != nullptr ? m_semantics->minimum : 0.0f;
}

void Item::setAccessibleMinimum(float minimum)
{
    if (assignProperty(ItemProperties::accessibleMinimum, semantics().minimum, minimum) && m_scene != nullptr) {
        m_scene->changed();
    }
}

float Item::accessibleMaximum() const
{
    return m_semantics != nullptr ? m_semantics->maximum : 0.0f;
}

void Item::setAccessibleMaximum(float maximum)
{
    if (assignProperty(ItemProperties::accessibleMaximum, semantics().maximum, maximum) && m_scene != nullptr) {
        m_scene->changed();
    }
}

void Item::accessible(AccessibleInfo& /*info*/) const
{
}

void Item::addAction(std::shared_ptr<Action> action)
{
    if (action == nullptr) {
        return;
    }

    if (m_actions == nullptr) {
        m_actions = std::make_unique<std::vector<std::shared_ptr<Action>>>();
    }

    if (std::find(m_actions->begin(), m_actions->end(), action) == m_actions->end()) {
        m_actions->push_back(std::move(action));
    }
}

bool Item::removeAction(const Action& action)
{
    if (m_actions == nullptr) {
        return false;
    }

    const auto found = std::find_if(m_actions->begin(), m_actions->end(), [&](const std::shared_ptr<Action>& held) {
        return held.get() == &action;
    });

    if (found == m_actions->end()) {
        return false;
    }

    m_actions->erase(found);
    return true;
}

const std::vector<std::shared_ptr<Action>>& Item::actions() const
{
    static const std::vector<std::shared_ptr<Action>> None;
    return m_actions != nullptr ? *m_actions : None;
}

void Item::directionChanged()
{
    propertyChanged(ItemProperties::mirrored);
    mirroredChanged();

    // The item places its children by the direction, and its parent places it by the item's (the mirrored anchors).
    if (positionsChildren() || m_anchoredChildren > 0) {
        requestArrange();
    }

    if (hasAnchors() && m_parent != nullptr && !m_parent->positionsChildren()) {
        m_parent->requestArrange();
    }

    for (const auto& child : m_children) {
        if (child->m_layoutDirection == LayoutDirection::Inherit) {
            child->directionChanged();
        }
    }
}

Insertion Item::insertionAt(Point point) const
{
    Insertion insertion;
    insertion.kind = Insertion::Kind::Position;
    insertion.position = point;
    insertion.highlight = {point.x, point.y, 0, 0};
    return insertion;
}

void Item::arrange()
{
    arrangeAnchors();
}

void Item::childChanged(Item& /*child*/, ChildChange change)
{
    switch (change) {
        case ChildChange::Anchors:
        case ChildChange::LayoutProperties:
        case ChildChange::ImplicitSize:
        case ChildChange::Visibility:
            // The anchors changed asked for it; the others do not move what is anchored.
            break;
        case ChildChange::Added:
        case ChildChange::Removed:
        case ChildChange::Moved:
        case ChildChange::Position:
        case ChildChange::Size:
            // An anchored child may follow a sibling, or be moved away from its anchors.
            if (m_anchoredChildren > 0) {
                requestArrange();
            }

            break;
    }
}

void Item::arrangeAnchors()
{
    if (m_anchoredChildren == 0) {
        return;
    }

    // A child anchored to a sibling is placed after it.
    for (const auto& child : m_children) {
        if (child->hasAnchors()) {
            visitAnchors(*child);
        }
    }

    for (const auto& child : m_children) {
        child->m_anchorVisit = 0;
    }
}

void Item::visitAnchors(Item& child)
{
    if (child.m_anchorVisit == 2) {
        return;
    }

    if (child.m_anchorVisit == 1) {
        if (m_scene != nullptr) {
            m_scene->warn("anchor loop: an item is anchored, through its siblings, to itself");
        }

        return;
    }

    child.m_anchorVisit = 1;
    forEachAnchorSibling(child, [&](Item& sibling) {
        if (sibling.hasAnchors()) {
            visitAnchors(sibling);
        }
    });
    resolveAnchors(child);
    child.m_anchorVisit = 2;
}

void Item::requestArrange()
{
    m_arrangeRequested = true;

    if (m_scene != nullptr) {
        m_scene->scheduleArrange(*this);
    }
}

void Item::requestPopulate()
{
    if (!m_populateRequested) {
        m_populateRequested = true;

        if (m_scene != nullptr) {
            m_scene->schedulePopulate(*this);
        }
    }
}

void Item::describe(ItemDescription& description) const
{
    // U26: its drag runs.
    if (m_drag != nullptr && m_drag->isActive()) {
        description.states.emplace_back("dragged");
    }

    auto& properties = description.properties;

    if (m_z != 0) {
        properties.emplace_back("z", formatNumber(m_z));
    }

    // U15: as they are drawn now.
    if (const float opacity = shownValue(NodeChannel::Opacity, m_opacity); opacity != 1) {
        properties.emplace_back("opacity", formatNumber(opacity));
    }

    if (const float scale = shownValue(NodeChannel::Scale, m_scale); scale != 1) {
        properties.emplace_back("scale", formatNumber(scale));
    }

    if (const float rotation = shownValue(NodeChannel::Rotation, m_rotation); rotation != 0) {
        properties.emplace_back("rotation", formatNumber(rotation));
    }

    if ((m_scale != 1 || m_rotation != 0) && m_transformOrigin != TransformOrigin::Center) {
        static constexpr const char* Origins[] = {
            "top-left", "top", "top-right", "left", "center", "right", "bottom-left", "bottom", "bottom-right"};
        properties.emplace_back("origin", Origins[int(m_transformOrigin)]);
    }

    if (m_clip) {
        properties.emplace_back("clip", "true");
    }

    if (m_layoutDirection != LayoutDirection::Inherit) {
        properties.emplace_back("layoutDirection", m_layoutDirection == LayoutDirection::LeftToRight ? "ltr" : "rtl");
    }

    // U15: the properties being animated.
    if (const auto animated = animatedProperties(); !animated.empty()) {
        std::string names;

        for (const std::string_view name : animated) {
            names += (names.empty() ? "" : ",") + std::string(name);
        }

        properties.emplace_back("animating", std::move(names));
    }

    // U16.
    if (m_attachment) {
        if (const auto state = m_attachment->state(); !state.empty()) {
            description.states.emplace_back("state=" + state);
        }
    }

    // U09: the states of the input.
    if (hasActiveFocus()) {
        description.states.emplace_back("focused");

        if (hasVisibleFocus()) {
            description.states.emplace_back("visible-focus");
        }
    }

    if (m_hovered) {
        description.states.emplace_back("hovered");
    }

    // U21: those of a control.
    if (m_semantics != nullptr) {
        std::size_t start = 0;
        const std::string& words = m_semantics->state;

        while (start < words.size()) {
            const std::size_t end = std::min(words.find(' ', start), words.size());

            if (end > start) {
                description.states.push_back(words.substr(start, end - start));
            }

            start = end + 1;
        }

        if (!m_semantics->value.empty()) {
            description.states.push_back("value=" + m_semantics->value);
        }
    }

    if (m_cursor != CursorShape::Inherit) {
        properties.emplace_back("cursor", cursorShapeName(m_cursor));
    }

    if (m_focusPolicy != FocusPolicy::None) {
        static constexpr const char* Policies[] = {"none", "tab", "click", "strong"};
        properties.emplace_back("focusPolicy", Policies[int(m_focusPolicy)]);
    }

    if (m_focusScope) {
        properties.emplace_back("focusScope", "true");
    }

    if (m_inputTransparent) {
        properties.emplace_back("inputTransparent", "true");
    }
}

std::string_view cursorShapeName(CursorShape shape)
{
    static constexpr std::string_view Names[] = {"inherit",
                                                 "arrow",
                                                 "ibeam",
                                                 "wait",
                                                 "crosshair",
                                                 "progress",
                                                 "pointing-hand",
                                                 "open-hand",
                                                 "closed-hand",
                                                 "move",
                                                 "not-allowed",
                                                 "resize-horizontal",
                                                 "resize-vertical",
                                                 "resize-diagonal",
                                                 "resize-anti-diagonal"};
    return Names[std::size_t(shape)];
}

void Item::paint(RenderList& /*list*/) const
{
}

bool Item::contains(Point point) const
{
    return boundingRect().contains(point);
}

Rect Item::subtreeBounds() const
{
    if (m_subtreeBoundsValid) {
        return m_subtreeBounds;
    }

    const Rect own = boundingRect();
    float left = std::min(own.x, own.right());
    float top = std::min(own.y, own.bottom());
    float right = std::max(own.x, own.right());
    float bottom = std::max(own.y, own.bottom());

    if (!m_clip) {
        for (const auto& child : m_children) {
            // Found for the hidden ones too: the bounds of an item are valid only when its children's are (a change
            // inside stops going up at the first that is not).
            const Rect bounds = child->subtreeBounds();

            if (!child->m_visible) {
                continue;
            }

            const Transform transform = child->itemTransform();
            const Point corners[] = {transform.apply({bounds.x, bounds.y}),
                                     transform.apply({bounds.right(), bounds.y}),
                                     transform.apply({bounds.x, bounds.bottom()}),
                                     transform.apply({bounds.right(), bounds.bottom()})};
            for (const Point corner : corners) {
                left = std::min(left, corner.x);
                top = std::min(top, corner.y);
                right = std::max(right, corner.x);
                bottom = std::max(bottom, corner.y);
            }
        }
    }

    m_subtreeBounds = {left, top, right - left, bottom - top};
    m_subtreeBoundsValid = true;
    return m_subtreeBounds;
}

void Item::setAcceptedButtons(MouseButtons buttons)
{
    assignProperty(ItemProperties::acceptedButtons, m_acceptedButtons, buttons);
}

void Item::setAcceptsHover(bool accepts)
{
    if (assignProperty(ItemProperties::hoverEnabled, m_acceptsHover, accepts)) {
        if (m_scene != nullptr) {
            // The hover is found again at the next frame.
            m_scene->changed();
        }
    }
}

void Item::setAcceptsWheel(bool accepts)
{
    assignProperty(ItemProperties::wheelEnabled, m_acceptsWheel, accepts);
}

void Item::setAcceptsPinch(bool accepts)
{
    assignProperty(ItemProperties::pinchEnabled, m_acceptsPinch, accepts);
}

void Item::setDrag(std::shared_ptr<Drag> drag)
{
    if (m_drag != nullptr && m_drag != drag && m_drag->source().get() == this) {
        m_drag->m_source.reset();
    }

    m_drag = std::move(drag);

    if (m_drag != nullptr) {
        m_drag->m_source = weak_from_this();
    }
}

void Item::setAcceptsDrops(bool accepts)
{
    if (m_acceptsDrops != accepts) {
        m_acceptsDrops = accepts;

        if (!accepts && m_scene != nullptr) {
            m_scene->input().itemLost(*this);
        }
    }
}

void Item::setInputTransparent(bool transparent)
{
    if (assignProperty(ItemProperties::inputTransparent, m_inputTransparent, transparent)) {
        if (m_scene != nullptr) {
            if (transparent) {
                m_scene->input().itemLost(*this);
            }
            else {
                m_scene->changed();
            }
        }
    }
}

void Item::setCursor(CursorShape cursor)
{
    if (assignProperty(ItemProperties::cursor, m_cursor, cursor)) {
        if (m_scene != nullptr) {
            m_scene->input().cursorChanged();
        }
    }
}

void Item::setFocusPolicy(FocusPolicy policy)
{
    assignProperty(ItemProperties::focusPolicy, m_focusPolicy, policy);
}

bool Item::hasFocus() const
{
    return m_scene != nullptr && m_scene->input().focusItem() == this;
}

bool Item::hasActiveFocus() const
{
    return hasFocus() && m_scene->input().isWindowActive();
}

bool Item::hasVisibleFocus() const
{
    return hasActiveFocus() && m_scene->input().isFocusVisible();
}

void Item::forceActiveFocus(FocusReason reason)
{
    if (m_scene != nullptr) {
        m_scene->input().setFocus(this, reason);
    }
}

void Item::setFocusScope(bool scope)
{
    assignProperty(ItemProperties::focusScope, m_focusScope, scope);

    if (!scope) {
        m_scopeFocus.reset();
    }
}

Item* Item::scopedFocusItem() const
{
    Item* item = m_scopeFocus.lock().get();

    if (item == nullptr || item->m_scene != m_scene || !isAncestorOf(*item)) {
        return nullptr;
    }

    return item;
}

void Item::requestAnimation()
{
    m_animationRequested = true;

    if (m_scene != nullptr) {
        m_scene->scheduleAnimation(*this);
    }
}

void Item::update()
{
    markDirty(DirtyPaint);
}

void Item::requestPolish()
{
    m_polishRequested = true;

    if (m_scene != nullptr) {
        m_scene->schedulePolish(*this);
    }
}

void Item::ensurePolished() const
{
    if (!m_polishRequested) {
        return;
    }

    auto& self = const_cast<Item&>(*this);
    self.m_polishRequested = false;

    if (m_scene != nullptr) {
        m_scene->unschedulePolish(self);
    }

    self.polish();
}

void Item::markDirty(std::uint8_t flags)
{
    if ((flags & (DirtyProperties | DirtyChildren)) != 0) {
        for (const Item* item = this; item != nullptr && item->m_subtreeBoundsValid; item = item->m_parent) {
            item->m_subtreeBoundsValid = false;
        }
    }

    m_dirty |= flags;

    if (m_scene != nullptr) {
        m_scene->markDirty(*this);
    }
}

void Item::revealInAncestors(const Rect& rect) const
{
    for (Item* parent = m_parent; parent != nullptr; parent = parent->m_parent) {
        parent->revealDescendant(*this, rect);
    }
}

} // namespace ikizama::gui
