#pragma once

// U24: what opens over the other items (docs/windows.md): ui::Popup, a small one next to an item (a drop-down list, a
// menu, a tooltip), and ui::Overlay, over the whole window (a dialog, a drawer).
//
// The item is written where it belongs (inside the button it is about) and takes no room there: it is never shown. What
// is written in it goes in its content, an item of its own that has a parent only while the popup is open:
// - in the window, the last child of the root of the scene, over the others (its corners and its shadow are drawn as
//   those of any item);
// - or, when a Popup does not fit in the window, the root item of a window of its own (SceneHost::openPopupWindow()),
//   which goes out of the edges of the window around it (transparent where nothing is drawn: it looks the same).
//
// The scene knows its open popups (Scene::popups()): it places them after each layout, next to their anchor; a press
// outside of them and Escape close them; while one that takes the focus is open the keys go to it, and Tab stays in it.
#include "items/item.h"
#include "items/signal.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace ikizama::gui {

class PopupBase;
class Scene;

// What a popup shows: the parent of the items written in it.
class PopupContent : public Item
{
public:
    PopupContent();

    // The one of the popup (`Dialog`, `ToolTip`), whose place it has in the textual tree.
    [[nodiscard]] std::string shownType() const override
    {
        return m_type;
    }
    // U28: what its popup is (a menu, a dialog, a tooltip): it is the node of the popup in the accessibility tree.
    void accessible(AccessibleInfo& info) const override;
    // The popup, nullptr when it is gone (the program holds its content).
    [[nodiscard]] PopupBase* owner() const
    {
        return m_owner;
    }

protected:
    friend class PopupBase;

    // It takes what the items in it leave: nothing goes through to what is under it.
    void pointerPressed(PointerEvent& event) override;
    // U25: the keys that nothing in it took go to its popup first (a menu).
    void keyPressed(KeyEvent& event) override;
    void wheel(WheelEvent& event) override;

    PopupBase* m_owner = nullptr;
    std::string m_type = "Popup";
};

class PopupBase : public Item
{
public:
    ~PopupBase() override;

    // Its pieces are in its content: the tree shows that one, where it is.
    [[nodiscard]] bool isSilent() const override
    {
        return true;
    }
    // U28: a group over the window (a dialog when it is modal), told by its content (PopupContent::accessible()).
    void accessible(AccessibleInfo& info) const override;

    [[nodiscard]] bool isOpened() const
    {
        return m_opened;
    }
    // Out of a window it opens when it enters one.
    void setOpened(bool opened);
    // The user closes it (Escape, a press outside): dismissed, then closed.
    void dismiss();

    [[nodiscard]] PopupContent& content() const
    {
        return *m_content;
    }
    [[nodiscard]] const std::shared_ptr<PopupContent>& contentPointer() const
    {
        return m_content;
    }

    // While it is open the keys go to what is in it.
    [[nodiscard]] virtual bool takesFocus() const
    {
        return m_takesFocus;
    }
    void setTakesFocus(bool takes);
    [[nodiscard]] bool closesOnEscape() const
    {
        return m_closesOnEscape;
    }
    void setClosesOnEscape(bool closes);
    [[nodiscard]] bool closesOnPressOutside() const
    {
        return m_closesOnPressOutside;
    }
    void setClosesOnPressOutside(bool closes);

    // The window of its own it is in, nullptr when it is in the window of its item (or closed).
    [[nodiscard]] Scene* ownWindow() const
    {
        return m_ownScene;
    }
    // What is under it cannot be used while it is open.
    [[nodiscard]] virtual bool isModal() const
    {
        return false;
    }

    Signal<> opened;
    Signal<> closed;
    // The user closed it: before closed.
    Signal<> dismissed;

    // Called by the scene.
    // After a layout: puts the content in its place; true when that changed something (another layout is needed).
    virtual bool place() = 0;
    // A press of the window that is not in the popup (nor in one opened after it).
    virtual void pressedOutside(Point position);
    // The system has no window of its own for it (or closed it): it goes back in the window of its item.
    virtual void ownWindowLost()
    {
    }
    // U25: a key that nothing in it took: true takes it.
    virtual bool contentKeyPressed(KeyEvent& /*event*/)
    {
        return false;
    }

protected:
    explicit PopupBase(std::shared_ptr<PopupContent> content);

    void sceneChanged() override;
    void populate() override;

    // The content comes in the scene, and goes.
    virtual void show();
    virtual void hide();
    // The focus goes in the content, once it is placed.
    void giveFocus();
    void giveFocusBack();
    // The focus of the window is in it.
    [[nodiscard]] bool hasFocusInside() const;

    // The scene whose popups it is among, and the scene of the window of its own.
    Scene* m_shownIn = nullptr;
    Scene* m_ownScene = nullptr;

private:
    void open();
    void close();

    std::shared_ptr<PopupContent> m_content;
    std::weak_ptr<Item> m_focusBefore;
    bool m_focusVisibleBefore = false;
    bool m_opened = false;
    bool m_takesFocus = true;
    bool m_closesOnEscape = true;
    bool m_closesOnPressOutside = true;
};

// Where a popup goes around its anchor; Before and After follow the direction of the layout.
enum class PopupSide : std::uint8_t {
    Below,
    Above,
    Before,
    After,
};

// Automatic: in the window when it fits there, else in one of its own.
enum class PopupPlace : std::uint8_t {
    Automatic,
    InWindow,
    OwnWindow,
};

// U24: where a rectangle of the size goes next to the anchor, inside the bounds: on the side asked, or on the other one
// when it only fits there (or there is more room); then moved along the side, and cut when nothing else is left.
struct PopupPlacement
{
    Rect area;
    PopupSide side = PopupSide::Below;
    // It is whole, without having been cut.
    bool fits = false;
};
[[nodiscard]] PopupPlacement placePopup(
    const Rect& anchor, Size size, PopupSide side, Alignment alignment, float gap, const Rect& bounds, bool mirrored);

class PopupItem : public PopupBase
{
public:
    PopupItem();
    ~PopupItem() override;

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Popup";
    }

    // The item it is next to: the one given, else its parent.
    [[nodiscard]] std::shared_ptr<Item> anchorItem() const
    {
        return m_anchor.lock();
    }
    void setAnchorItem(const std::shared_ptr<Item>& anchor);
    [[nodiscard]] Item* anchor() const;
    // Next to a point of its anchor (a context menu), until it closes.
    void openAt(Point point);

    [[nodiscard]] PopupSide side() const
    {
        return m_side;
    }
    void setSide(PopupSide side);
    // Along the side: Start and Auto align the starts of the two.
    [[nodiscard]] Alignment alignment() const
    {
        return m_alignment;
    }
    void setAlignment(Alignment alignment);
    [[nodiscard]] float gap() const
    {
        return m_gap;
    }
    void setGap(float gap);
    // At least as wide as its anchor (a drop-down list).
    [[nodiscard]] bool matchesWidth() const
    {
        return m_matchesWidth;
    }
    void setMatchesWidth(bool matches);
    [[nodiscard]] PopupPlace placement() const
    {
        return m_place;
    }
    void setPlacement(PopupPlace place);
    // A tooltip: it opens by itself when the pointer stays on the anchor (or the keyboard reaches it) for this long
    // (seconds), and closes when it leaves; it takes neither the pointer nor the focus. Negative: not one.
    [[nodiscard]] double hoverDelay() const
    {
        return m_hoverDelay;
    }
    void setHoverDelay(double seconds);
    [[nodiscard]] bool isTooltip() const
    {
        return m_hoverDelay >= 0;
    }
    [[nodiscard]] bool takesFocus() const override
    {
        return !isTooltip() && PopupBase::takesFocus();
    }
    // Where it was placed.
    [[nodiscard]] PopupSide placedSide() const
    {
        return m_placedSide;
    }
    // U25: in a window of its own: where that window is, in the units of the scene of its item.
    [[nodiscard]] const Rect& ownWindowArea() const
    {
        return m_ownArea;
    }

    bool place() override;
    void pressedOutside(Point position) override;

    // Called by the scene for the tooltips: the hover or the focus of its window changed; a press or a key.
    void hoverChangedInWindow();
    void inputInWindow();
    void ownWindowLost() override;

protected:
    void sceneChanged() override;
    void show() override;
    void hide() override;

private:
    void stopHoverTimer();
    void watchAnchor();
    [[nodiscard]] Rect anchorArea() const;
    void moveToOwnWindow(const Rect& area);
    // The room around the content in a window of its own, for the shadows of what is in it.
    [[nodiscard]] float shadowMargin() const;

    std::weak_ptr<Item> m_anchor;
    std::optional<Point> m_point;
    PopupSide m_side = PopupSide::Below;
    PopupSide m_placedSide = PopupSide::Below;
    Alignment m_alignment = Alignment::Start;
    PopupPlace m_place = PopupPlace::Automatic;
    float m_gap = 4;
    bool m_matchesWidth = false;
    // The system gave no window of its own.
    bool m_onlyInWindow = false;
    // The size it wanted the last time it was placed.
    Size m_wanted{-1, -1};
    Rect m_ownArea;
    double m_hoverDelay = -1;
    // The scene that tells it of the hover.
    Scene* m_watching = nullptr;
    std::uint64_t m_hoverTimer = 0;
    // The user did something with the anchor: not again until the pointer leaves it.
    bool m_hoverSpent = false;
};

class OverlayItem : public PopupBase
{
public:
    OverlayItem();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Overlay";
    }

    // Drawn over the window, under its content.
    [[nodiscard]] const Color& scrim() const
    {
        return m_scrim;
    }
    void setScrim(const Color& color);
    // How long the content stays, without input, once it is closed: for the animation that takes it away (seconds).
    [[nodiscard]] double exitTime() const
    {
        return m_exitTime;
    }
    void setExitTime(double seconds);

    [[nodiscard]] bool isModal() const override
    {
        return true;
    }
    bool place() override;
    void pressedOutside(Point position) override;

protected:
    void sceneChanged() override;
    void show() override;
    void hide() override;
    void animate(double seconds) override;

private:
    void remove();

    Color m_scrim = Color::rgb(0x000000).withAlpha(0.4f);
    double m_exitTime = 0;
    // Closed, its content still there: since when (negative: from the next frame).
    bool m_leaving = false;
    double m_leavingSince = -1;
};

// The properties for the reactive graph (U13): the module ui reads and writes them.
struct PopupProperties
{
    static constexpr PropertyKey opened{"opened"};
    static constexpr PropertyKey takesFocus{"takesFocus"};
    static constexpr PropertyKey closeOnEscape{"closeOnEscape"};
    static constexpr PropertyKey closeOnPressOutside{"closeOnPressOutside"};
    static constexpr PropertyKey anchor{"anchorItem"};
    static constexpr PropertyKey side{"side"};
    static constexpr PropertyKey placedSide{"placedSide"};
    static constexpr PropertyKey alignment{"alignment"};
    static constexpr PropertyKey gap{"gap"};
    static constexpr PropertyKey matchWidth{"matchWidth"};
    static constexpr PropertyKey placement{"placement"};
    static constexpr PropertyKey hoverDelay{"hoverDelay"};
    static constexpr PropertyKey scrimColor{"scrimColor"};
    static constexpr PropertyKey exitTime{"exitTime"};
};

} // namespace ikizama::gui
