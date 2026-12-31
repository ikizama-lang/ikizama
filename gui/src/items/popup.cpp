#include "items/popup.h"

#include "items/rectangle.h"
#include "items/scene.h"
#include "items/scenehost.h"
#include "items/treedump.h"
#include "reactive/graph.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ikizama::gui {

namespace {

// Over the items of the window; among the popups, the last opened is over the others (the order of the children).
constexpr float PopupZ = 1e6f;
// A popup does not touch the edges of the window or of the screen.
constexpr float EdgeMargin = 4;
// The most room left around the content in a window of its own.
constexpr float MaximumShadow = 64;

// The content of a ui::Popup: as large as the largest of the items in it needs, which all fill it.
class PanelContent final : public PopupContent
{
public:
    [[nodiscard]] bool positionsChildren() const override
    {
        return true;
    }

protected:
    void polish() override
    {
        Size size;

        for (const auto& child : children()) {
            if (child->isVisible()) {
                size.width =
                    std::max(size.width, child->hasExplicitWidth() ? child->explicitWidth() : child->implicitWidth());
                size.height = std::max(size.height,
                                       child->hasExplicitHeight() ? child->explicitHeight() : child->implicitHeight());
            }
        }

        setImplicitSize(size.width, size.height);
    }
    void arrange() override
    {
        for (const auto& child : children()) {
            child->setPosition({0, 0});
            child->assignWidth(width());
            child->assignHeight(height());
        }
    }
    void geometryChanged() override
    {
        requestArrange();
    }
    void childChanged(Item& child, ChildChange change) override
    {
        PopupContent::childChanged(child, change);
        requestPolish();
        requestArrange();
    }
};

// The content of a ui::Overlay: the window, darkened.
class OverlayContent final : public PopupContent
{
protected:
    void pointerPressed(PointerEvent& event) override
    {
        const bool inside = std::any_of(children().begin(), children().end(), [&](const auto& child) {
            return child->isVisible() && child->contains(child->mapFromScene(event.scenePosition));
        });

        if (!inside && owner() != nullptr) {
            owner()->pressedOutside(event.scenePosition);
        }
    }
    void paint(RenderList& list) const override
    {
        const auto* overlay = static_cast<const OverlayItem*>(owner());

        if (overlay != nullptr && overlay->scrim().alpha > 0) {
            Box box;
            box.rect = boundingRect();
            box.fill = overlay->scrim();
            list.drawBox(box);
        }
    }
    void geometryChanged() override
    {
        update();
    }

public:
    void repaint()
    {
        update();
    }
};

float clampedOffset(float start, float length, float low, float high)
{
    return std::max(low, std::min(start, high - length));
}

} // namespace

// The content.

PopupContent::PopupContent()
{
    setAcceptedButtons(buttons::All);
    setAcceptsHover(true);
    setAcceptsWheel(true);
    setCursor(CursorShape::Arrow);
    setFocusScope(true);
    setZ(PopupZ);
}

void PopupContent::accessible(AccessibleInfo& info) const
{
    if (m_owner != nullptr) {
        // Its owner is never in the tree (it is silent): its content is the node, with what the program says of it.
        info = accessibleInfo(*m_owner);
    }
}

void PopupContent::pointerPressed(PointerEvent& /*event*/)
{
}

void PopupContent::wheel(WheelEvent& /*event*/)
{
}

void PopupContent::keyPressed(KeyEvent& event)
{
    if (m_owner != nullptr && m_owner->contentKeyPressed(event)) {
        return;
    }

    Item::keyPressed(event);
}

// What the two have in common.

PopupBase::PopupBase(std::shared_ptr<PopupContent> content) : m_content(std::move(content))
{
    m_content->m_owner = this;
    setVisible(false);
}

void PopupBase::accessible(AccessibleInfo& info) const
{
    info.role = isModal() ? AccessibleRole::Dialog : AccessibleRole::Group;

    if (isModal()) {
        info.states |= accessible::Modal;
    }
}

PopupBase::~PopupBase()
{
    m_content->m_owner = nullptr;
    // It left its scene before (sceneChanged()), and its content with it.
    m_content->removeFromParent();
}

void PopupBase::setTakesFocus(bool takes)
{
    assignProperty(PopupProperties::takesFocus, m_takesFocus, takes);
}

void PopupBase::setClosesOnEscape(bool closes)
{
    assignProperty(PopupProperties::closeOnEscape, m_closesOnEscape, closes);
}

void PopupBase::setClosesOnPressOutside(bool closes)
{
    assignProperty(PopupProperties::closeOnPressOutside, m_closesOnPressOutside, closes);
}

void PopupBase::setOpened(bool wanted)
{
    if (m_opened == wanted) {
        return;
    }

    const auto keep = shared_from_this();
    m_opened = wanted;
    propertyChanged(PopupProperties::opened);

    if (scene() == nullptr) {
        return;
    }

    if (scene()->graph() != nullptr && scene()->graph()->isUpdating()) {
        // From a binding: the tree changes between two rounds of the layout.
        requestPopulate();
    }
    else if (m_opened) {
        open();
    }
    else {
        close();
    }
}

void PopupBase::populate()
{
    if (m_opened && m_shownIn == nullptr) {
        open();
    }
    else if (!m_opened && m_shownIn != nullptr) {
        close();
    }
}

void PopupBase::dismiss()
{
    if (!m_opened) {
        return;
    }

    const auto keep = shared_from_this();
    dismissed.emit();
    setOpened(false);
}

void PopupBase::pressedOutside(Point /*position*/)
{
    if (m_closesOnPressOutside) {
        dismiss();
    }
}

void PopupBase::open()
{
    const auto keep = shared_from_this();
    m_shownIn = scene();
    InputRouter& input = m_shownIn->input();
    m_focusBefore = input.focusItem() != nullptr ? input.focusItem()->weak_from_this() : std::weak_ptr<Item>();
    m_focusVisibleBefore = input.isFocusVisible();
    m_content->m_type = shownType();
    m_content->setName(name());
    m_content->setLayoutDirection(effectiveLayoutDirection());
    // The first item of the chain of Tab has the focus, not the one that had it the last time.
    m_content->setFocusScope(false);
    m_content->setFocusScope(true);
    m_shownIn->addPopup(*this);
    show();
    // Placed (and its items made) before anybody looks at it.
    m_shownIn->updateLayout();

    if (!m_opened || m_shownIn == nullptr) {
        return;
    }

    if (takesFocus()) {
        giveFocus();
    }

    opened.emit();
}

void PopupBase::close()
{
    const auto keep = shared_from_this();
    m_shownIn->removePopup(*this);
    giveFocusBack();
    hide();
    m_shownIn = nullptr;
    closed.emit();
}

void PopupBase::show()
{
    m_shownIn->root().appendChild(m_content);
}

void PopupBase::hide()
{
    m_content->removeFromParent();

    if (m_ownScene != nullptr) {
        Scene* own = std::exchange(m_ownScene, nullptr);
        m_shownIn->host().closePopupWindow(*own);
    }
}

void PopupBase::giveFocus()
{
    InputRouter& input = (m_ownScene != nullptr ? m_ownScene : m_shownIn)->input();

    if (m_ownScene != nullptr) {
        input.continueFrom(m_shownIn->input());
    }

    input.setFocus(m_content.get(), FocusReason::Program);

    if (m_ownScene != nullptr) {
        // The text typed goes to the window around it, which gives it to this one.
        input.tellTextInput();
    }
}

bool PopupBase::hasFocusInside() const
{
    const Item* focus = m_shownIn->input().focusItem();
    return focus != nullptr && (focus == m_content.get() || m_content->isAncestorOf(*focus));
}

void PopupBase::giveFocusBack()
{
    if (!takesFocus()) {
        return;
    }

    InputRouter& input = m_shownIn->input();

    if (m_ownScene != nullptr) {
        input.tellTextInput();
        return;
    }

    const Item* focus = input.focusItem();

    if (focus != nullptr && focus != m_content.get() && !m_content->isAncestorOf(*focus)) {
        // The program gave it to another item.
        return;
    }

    if (const auto before = m_focusBefore.lock();
        before == nullptr ||
        !input.setFocus(before.get(), m_focusVisibleBefore ? FocusReason::Tab : FocusReason::Pointer)) {
        input.setFocus(nullptr, FocusReason::Program);
    }
}

void PopupBase::sceneChanged()
{
    if (scene() != nullptr) {
        if (m_opened && m_shownIn == nullptr) {
            requestPopulate();
        }

        return;
    }

    if (m_shownIn == nullptr) {
        return;
    }

    if (m_shownIn->destroying()) {
        // Its window goes, with everything in it.
        m_ownScene = nullptr;
        m_shownIn = nullptr;
        m_opened = false;
        return;
    }

    // It was taken out of the tree: it closes with no handler (what it was for is not there any more).
    m_shownIn->removePopup(*this);
    giveFocusBack();
    hide();
    m_shownIn = nullptr;
    m_opened = false;
    propertyChanged(PopupProperties::opened);
}

// The placement.

PopupPlacement placePopup(
    const Rect& anchor, Size size, PopupSide side, Alignment alignment, float gap, const Rect& bounds, bool mirrored)
{
    const bool vertical = side == PopupSide::Below || side == PopupSide::Above;
    // Toward the greater coordinates.
    const bool ahead = side == PopupSide::Below || side == (mirrored ? PopupSide::Before : PopupSide::After);
    const float length = vertical ? size.height : size.width;
    const float before = (vertical ? anchor.y - bounds.y : anchor.x - bounds.x) - gap;
    const float after = (vertical ? bounds.bottom() - anchor.bottom() : bounds.right() - anchor.right()) - gap;
    const float room = ahead ? after : before;
    const float other = ahead ? before : after;
    const bool flipped = length > room && other > room;
    const bool placedAhead = flipped != ahead;
    const float available = std::max(0.0f, placedAhead ? after : before);
    const float cut = std::min(length, available);

    PopupPlacement result;
    result.fits = length <= available && (vertical ? size.width <= bounds.width : size.height <= bounds.height);
    result.side = vertical ? (placedAhead ? PopupSide::Below : PopupSide::Above)
                           : (placedAhead != mirrored ? PopupSide::After : PopupSide::Before);
    // Along the side; a row starts on the right when it is mirrored.
    const float across = std::min(vertical ? size.width : size.height, vertical ? bounds.width : bounds.height);
    const float anchorStart = vertical ? anchor.x : anchor.y;
    const float anchorLength = vertical ? anchor.width : anchor.height;
    float along = anchorStart;

    if (alignment == Alignment::Center) {
        along = anchorStart + (anchorLength - across) / 2;
    }
    else if ((alignment == Alignment::End) != (vertical && mirrored)) {
        along = anchorStart + anchorLength - across;
    }

    if (vertical) {
        along = clampedOffset(along, across, bounds.x, bounds.right());
        result.area = {along, placedAhead ? anchor.bottom() + gap : anchor.y - gap - cut, across, cut};
    }
    else {
        along = clampedOffset(along, across, bounds.y, bounds.bottom());
        result.area = {placedAhead ? anchor.right() + gap : anchor.x - gap - cut, along, cut, across};
    }

    // Whole units: the pixels of its edges and of its texts are sharp.
    result.area.x = std::round(result.area.x);
    result.area.y = std::round(result.area.y);
    return result;
}

PopupItem::PopupItem() : PopupBase(std::make_shared<PanelContent>())
{
}

PopupItem::~PopupItem() = default;

void PopupItem::setAnchorItem(const std::shared_ptr<Item>& anchor)
{
    propertyWritten(PopupProperties::anchor);

    if (m_anchor.lock() != anchor) {
        m_anchor = anchor;
        watchAnchor();
        propertyChanged(PopupProperties::anchor);
    }
}

Item* PopupItem::anchor() const
{
    const auto given = m_anchor.lock();
    return given != nullptr ? given.get() : parent();
}

void PopupItem::openAt(Point point)
{
    m_point = point;

    if (isOpened()) {
        if (Scene* shown = m_shownIn; shown != nullptr) {
            shown->updateLayout();
        }

        return;
    }

    setOpened(true);
}

void PopupItem::setSide(PopupSide side)
{
    assignProperty(PopupProperties::side, m_side, side);
}

void PopupItem::setAlignment(Alignment alignment)
{
    assignProperty(PopupProperties::alignment, m_alignment, alignment);
}

void PopupItem::setGap(float gap)
{
    assignProperty(PopupProperties::gap, m_gap, gap);
}

void PopupItem::setMatchesWidth(bool matches)
{
    assignProperty(PopupProperties::matchWidth, m_matchesWidth, matches);
}

void PopupItem::setPlacement(PopupPlace place)
{
    assignProperty(PopupProperties::placement, m_place, place);
}

Rect PopupItem::anchorArea() const
{
    const Item* item = anchor();

    if (m_point) {
        const Point at = item->mapToScene(*m_point);
        return {at.x, at.y, 0, 0};
    }

    return item->mapRectToScene(item->boundingRect());
}

void PopupItem::show()
{
    m_wanted = {-1, -1};
    content().setInputTransparent(isTooltip());
    PopupBase::show();
}

void PopupItem::hide()
{
    PopupBase::hide();
    m_point.reset();
}

float PopupItem::shadowMargin() const
{
    float margin = 0;

    for (const auto& child : content().children()) {
        if (const auto* rectangle = dynamic_cast<const Rectangle*>(child.get()); rectangle != nullptr) {
            for (const BoxShadow& shadow : rectangle->shadows()) {
                if (!shadow.inset) {
                    margin = std::max(
                        margin,
                        shadow.blur + shadow.spread + std::max(std::abs(shadow.offset.x), std::abs(shadow.offset.y)));
                }
            }
        }
    }

    return std::ceil(std::min(margin, MaximumShadow));
}

void PopupItem::moveToOwnWindow(const Rect& area)
{
    Scene* own = m_shownIn->host().openPopupWindow(*m_shownIn, *this, area, isTooltip());

    if (own == nullptr) {
        m_onlyInWindow = true;
        return;
    }

    // One that grew: the window around it has its focus again, as if it had never been there.
    const bool focused = hasFocusInside();

    if (focused) {
        giveFocusBack();
    }

    m_ownScene = own;
    own->setOwner(this);
    own->root().appendChild(contentPointer());

    if (focused) {
        giveFocus();
    }
}

void PopupItem::ownWindowLost()
{
    if (m_ownScene == nullptr || m_shownIn == nullptr) {
        return;
    }

    m_onlyInWindow = true;
    m_ownScene = nullptr;
    m_shownIn->root().appendChild(contentPointer());

    if (takesFocus()) {
        giveFocus();
    }
}

bool PopupItem::place()
{
    const Item* item = anchor();

    if (item == nullptr || item->scene() != m_shownIn || !item->isEffectivelyVisible() ||
        (visibleRect(*item).empty() && !item->boundingRect().empty())) {
        // What it is about went out of sight.
        setOpened(false);
        return true;
    }

    PopupContent& shown = content();
    const Rect anchored = anchorArea();
    Size size{hasExplicitWidth() ? explicitWidth() : shown.implicitWidth(), 0};

    if (m_matchesWidth) {
        size.width = std::max(size.width, anchored.width);
    }

    size.width = std::ceil(size.width);

    if (m_wanted.width != size.width) {
        // The height may follow it (a text that wraps).
        m_wanted = {size.width, -1};
        shown.setWidth(size.width);
        return true;
    }

    size.height = std::ceil(hasExplicitHeight() ? explicitHeight() : shown.implicitHeight());
    // What is in it is laid out at the size it wants, which may change it: the window it goes in is chosen when it is still.
    const bool still = m_wanted == size;
    m_wanted = size;

    const auto inside = [](Rect bounds) {
        return Rect{bounds.x + EdgeMargin,
                    bounds.y + EdgeMargin,
                    std::max(0.0f, bounds.width - 2 * EdgeMargin),
                    std::max(0.0f, bounds.height - 2 * EdgeMargin)};
    };
    const auto placed = [&](const Rect& bounds) {
        return placePopup(anchored, size, m_side, m_alignment, m_point ? 0 : m_gap, inside(bounds), isMirrored());
    };
    const Size window = m_shownIn->size();
    PopupPlacement target = placed({0, 0, window.width, window.height});
    bool changed = !still;

    // It leaves the window when it does not fit there any more; it never goes back while it is open.
    if (still && m_ownScene == nullptr && !m_onlyInWindow &&
        (m_place == PopupPlace::OwnWindow || (m_place == PopupPlace::Automatic && !target.fits))) {
        moveToOwnWindow(placed(m_shownIn->host().screenArea(*m_shownIn)).area);
        changed = true;
    }

    Point position{target.area.x, target.area.y};

    if (m_ownScene != nullptr) {
        target = placed(m_shownIn->host().screenArea(*m_shownIn));
        const float margin = shadowMargin();
        const Rect area{target.area.x - margin,
                        target.area.y - margin,
                        target.area.width + 2 * margin,
                        target.area.height + 2 * margin};
        changed = m_shownIn->host().placePopupWindow(*m_ownScene, area) || changed;
        m_ownArea = area;
        position = {margin, margin};
    }

    if (shown.x() != position.x || shown.y() != position.y || shown.width() != target.area.width ||
        shown.height() != target.area.height) {
        shown.setPosition(position);
        shown.setSize({target.area.width, target.area.height});
        changed = true;
    }

    if (target.side != m_placedSide) {
        m_placedSide = target.side;
        propertyChanged(PopupProperties::placedSide);
    }

    if (changed && m_ownScene != nullptr) {
        m_ownScene->updateLayout();
    }

    return changed;
}

void PopupItem::pressedOutside(Point position)
{
    // A press on the anchor is for it: the button that opens the popup closes it.
    const Item* item = anchor();

    if (!m_point && item != nullptr && item->scene() != nullptr && item->contains(item->mapFromScene(position))) {
        return;
    }

    PopupBase::pressedOutside(position);
}

// The tooltips.

void PopupItem::setHoverDelay(double seconds)
{
    const bool tooltip = isTooltip();
    assignProperty(PopupProperties::hoverDelay, m_hoverDelay, seconds);

    if (tooltip != isTooltip()) {
        watchAnchor();
    }
}

void PopupItem::watchAnchor()
{
    stopHoverTimer();

    if (m_watching != nullptr) {
        m_watching->unwatchHover(*this);
        m_watching = nullptr;
    }

    if (!isTooltip() || scene() == nullptr) {
        return;
    }

    m_watching = scene();
    m_watching->watchHover(*this);

    if (Item* item = anchor(); item != nullptr) {
        item->setAcceptsHover(true);
    }
}

void PopupItem::sceneChanged()
{
    if (m_watching != nullptr && m_watching->destroying()) {
        m_watching = nullptr;
    }

    watchAnchor();
    PopupBase::sceneChanged();
}

void PopupItem::stopHoverTimer()
{
    if (m_hoverTimer != 0) {
        if (m_watching != nullptr) {
            m_watching->host().stopTimer(m_hoverTimer);
        }

        m_hoverTimer = 0;
    }
}

void PopupItem::hoverChangedInWindow()
{
    const Item* item = anchor();

    if (item == nullptr || !(item->isHovered() || item->hasVisibleFocus())) {
        m_hoverSpent = false;
        stopHoverTimer();
        setOpened(false);
        return;
    }

    if (m_hoverSpent || isOpened() || m_hoverTimer != 0 || m_watching == nullptr) {
        return;
    }

    const std::weak_ptr<Item> weak = weak_from_this();
    m_hoverTimer = m_watching->host().startTimer(m_hoverDelay, [weak] {
        if (const auto held = weak.lock(); held != nullptr) {
            auto& popup = static_cast<PopupItem&>(*held);
            popup.m_hoverTimer = 0;
            popup.setOpened(true);
        }
    });
}

void PopupItem::inputInWindow()
{
    if (isOpened() || m_hoverTimer != 0) {
        m_hoverSpent = true;
        stopHoverTimer();
        setOpened(false);
    }
}

// The overlay.

OverlayItem::OverlayItem() : PopupBase(std::make_shared<OverlayContent>())
{
}

void OverlayItem::setScrim(const Color& color)
{
    if (assignProperty(PopupProperties::scrimColor, m_scrim, color)) {
        static_cast<OverlayContent&>(content()).repaint();
    }
}

void OverlayItem::setExitTime(double seconds)
{
    assignProperty(PopupProperties::exitTime, m_exitTime, std::max(0.0, seconds));
}

void OverlayItem::show()
{
    m_leaving = false;
    content().setInputTransparent(false);
    PopupBase::show();
}

void OverlayItem::hide()
{
    if (m_exitTime <= 0 || scene() == nullptr || scene()->host().reducedMotion()) {
        remove();
        return;
    }

    m_leaving = true;
    m_leavingSince = -1;
    content().setInputTransparent(true);
    requestAnimation();
}

void OverlayItem::remove()
{
    m_leaving = false;
    content().removeFromParent();
}

void OverlayItem::animate(double seconds)
{
    if (!m_leaving) {
        return;
    }

    if (m_leavingSince < 0) {
        m_leavingSince = seconds;
    }

    if (seconds - m_leavingSince >= m_exitTime) {
        remove();
    }
    else {
        requestAnimation();
    }
}

void OverlayItem::sceneChanged()
{
    PopupBase::sceneChanged();

    if (scene() == nullptr && m_leaving) {
        m_leaving = false;

        // Not while the whole scene goes: its items are being visited.
        if (content().scene() != nullptr && !content().scene()->destroying()) {
            content().removeFromParent();
        }
    }
}

bool OverlayItem::place()
{
    const Size size = m_shownIn->size();

    if (content().width() == size.width && content().height() == size.height) {
        return false;
    }

    content().setSize(size);
    return true;
}

void OverlayItem::pressedOutside(Point position)
{
    // From its content: a press of the window is always inside it.
    PopupBase::pressedOutside(position);
}

} // namespace ikizama::gui
