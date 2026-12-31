#pragma once

// U09: the Flickable item (QML's): a viewport on a content larger than itself, scrolled by dragging (with inertia when
// released, an elastic edge past its bounds and a spring back), by the wheel (animated steps, or at once for a
// trackpad) and by the program. The content goes into contentItem(); the scroll bars are separate items (ScrollBar)
// that follow a Flickable. The motions are computed from the time of the frames (Scene::advance()): headless, in
// virtual time, two runs give the same positions.
#include "items/item.h"
#include "items/signal.h"

#include <array>
#include <cstdint>
#include <memory>

namespace ikizama::gui {

class FlickableContent;
class ScrollBar;

enum class FlickDirection : std::uint8_t {
    // Along the axes where the content is larger than the view.
    Auto,
    Horizontal,
    Vertical,
    Both,
};

enum class BoundsBehavior : std::uint8_t {
    // The content never goes past its edges.
    StopAtBounds,
    // A drag pulls it past them (elastic), a flick stops at them.
    DragOverBounds,
    // A flick goes past them and springs back, a drag stops at them.
    OvershootBounds,
    // Both (the default, as QML).
    DragAndOvershootBounds,
};

class Flickable : public Item
{
public:
    Flickable();
    ~Flickable() override;

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Flickable";
    }

    // The parent of the content: it moves by -contentX, -contentY.
    [[nodiscard]] Item& contentItem();
    [[nodiscard]] std::shared_ptr<Item> contentItemPointer() const;

    // The size of the content: the one set, else the extent of the children of the content item (from its origin);
    // along an axis the Flickable does not scroll (setDirection()), the size of the view when not set.
    [[nodiscard]] float contentWidth() const;
    [[nodiscard]] float contentHeight() const;
    void setContentWidth(float width);
    void setContentHeight(float height);
    void resetContentWidth();
    void resetContentHeight();

    // The position of the view in the content (0 at the start, past the bounds while it overshoots).
    [[nodiscard]] float contentX() const
    {
        return float(m_axes[0].position);
    }
    [[nodiscard]] float contentY() const
    {
        return float(m_axes[1].position);
    }
    // Moves the view at once (inside the bounds); stops the motions.
    void setContentPosition(Point position);
    // Moves the view inside the bounds, animated with a spring (at once when the user asks for less motion,
    // SceneHost::reducedMotion()).
    void scrollTo(Point position);
    // U21b: scrollTo() by the distance from where the view is going (a scroll that runs goes on from its target).
    void scrollBy(Point distance);
    // Starts a flick at the velocity (logical units per second of the content), as a released drag.
    void flick(Point velocity);
    // Stops the motions where they are (inside the bounds).
    void stop();
    [[nodiscard]] float maximumContentX() const;
    [[nodiscard]] float maximumContentY() const;

    [[nodiscard]] FlickDirection direction() const
    {
        return m_direction;
    }
    void setDirection(FlickDirection direction);
    [[nodiscard]] BoundsBehavior boundsBehavior() const
    {
        return m_boundsBehavior;
    }
    void setBoundsBehavior(BoundsBehavior behavior);
    // Dragging and flicking by the pointer (the wheel and the program scroll anyway).
    [[nodiscard]] bool isInteractive() const
    {
        return m_interactive;
    }
    void setInteractive(bool interactive);
    // Logical units per second.
    [[nodiscard]] float maximumFlickVelocity() const
    {
        return m_maximumFlickVelocity;
    }
    void setMaximumFlickVelocity(float velocity);
    // How far a step of the wheel scrolls (logical units).
    [[nodiscard]] float wheelStep() const
    {
        return m_wheelStep;
    }
    void setWheelStep(float step);
    // U21b: the room at the edges of the view that something over it covers (the arrows of a tab bar, CSS's
    // `scroll-padding`): an item brought into view (revealDescendant()) is placed inside it.
    [[nodiscard]] float scrollPadding() const
    {
        return m_scrollPadding;
    }
    void setScrollPadding(float padding);

    // U23: the bar scrolls this Flickable, over its content, at its right edge (the left one, right to left) or at its bottom
    // when it is horizontal; the margins of its anchors stay.
    void takeScrollBar(const std::shared_ptr<ScrollBar>& bar);

    // The view can scroll along the axis (its direction allows it and the content is larger).
    [[nodiscard]] bool scrollsHorizontally() const;
    [[nodiscard]] bool scrollsVertically() const;
    [[nodiscard]] bool isDragging() const
    {
        return m_dragging;
    }
    // A motion runs (a flick, a spring back, an animated scroll).
    [[nodiscard]] bool isFlicking() const;
    [[nodiscard]] bool isMoving() const
    {
        return m_dragging || isFlicking();
    }
    [[nodiscard]] Point velocity() const;

    // contentX or contentY changed.
    Signal<> contentMoved;
    // contentWidth or contentHeight, or the size of the view, changed.
    Signal<> contentResized;
    // isMoving() changed.
    Signal<> movingChanged;

    void describe(ItemDescription& description) const override;

protected:
    void arrange() override;
    void geometryChanged() override;
    void pointerPressed(PointerEvent& event) override;
    void pointerMoved(PointerEvent& event) override;
    void pointerReleased(PointerEvent& event) override;
    void pointerCancelled() override;
    bool filterChildPointerEvent(Item& target, PointerInput::Kind kind, PointerEvent& event) override;
    void wheel(WheelEvent& event) override;
    void animate(double seconds) override;
    void revealDescendant(const Item& descendant, const Rect& rect) override;
    void mirroredChanged() override;

    // U22: a content that the item draws itself (TextEdit) instead of items: its size, at once and without a word to the
    // bindings of the program.
    void setContentExtent(Size size);
    // The content before the view grew by the distance (what was estimated is measured): the view stays on what it shows,
    // also while it moves.
    void shiftContent(int axis, double distance);
    // U23: the content of a view of rows (ItemView): its size and its position without the rounding of a float (the
    // position of a row among a million), and where the content item starts in the content: the children are placed from
    // there (the origin of the units of the content item), so that their positions stay small.
    void setContentExtent(double width, double height);
    [[nodiscard]] double contentPosition(int axis) const
    {
        return m_axes[std::size_t(axis)].position;
    }
    [[nodiscard]] double contentLength(int axis) const
    {
        return m_axes[std::size_t(axis)].size;
    }
    void setContentOrigin(double y);
    [[nodiscard]] double contentOrigin() const
    {
        return m_origin;
    }
    // Moves the view at once (inside the bounds), or animated: setContentPosition() and scrollTo() of a position along the
    // vertical axis.
    void moveTo(double y);
    void scrollToY(double y);
    // The animated scroll that runs goes to another place (what is on its way was measured); false: none runs.
    bool retargetScroll(double y);
    // A child of the content item changed, came or went.
    virtual void contentChildChanged(Item& child, ChildChange change);
    // The view moved on its content.
    virtual void contentPositionChanged()
    {
    }
    // A press and its release on the Flickable itself (not on an item that took them), without a drag nor a motion that
    // it stopped: a click.
    virtual void contentClicked(const PointerEvent& /*event*/)
    {
    }
    [[nodiscard]] double maximumPosition(int axis) const
    {
        return maximum(axis);
    }
    // Where the view is going: the end of an animated scroll, else where it is.
    [[nodiscard]] double contentDestination(int axis) const
    {
        return destination(axis);
    }

    // What the dump of the tree says of the content item without children (Item::isSilent()).
    [[nodiscard]] virtual bool drawsContent() const
    {
        return false;
    }

private:
    friend class FlickableContent;

    // A motion of one axis, computed from its start (exact at any time).
    struct Motion
    {
        enum class Kind : std::uint8_t {
            None,
            // Decaying velocity (a released drag).
            Flick,
            // A critically damped spring towards the target (back to the edge, an animated scroll).
            Spring,
        };
        Kind kind = Kind::None;
        double start = 0;
        double from = 0;
        float velocity = 0;
        double target = 0;
        float stiffness = 0;
    };
    struct Axis
    {
        double position = 0;
        double explicitSize = -1;
        double size = 0;
        Motion motion;
        // The last velocity of the motion (for velocity()).
        float velocity = 0;
    };

    void placeContent();
    [[nodiscard]] double maximum(int axis) const;
    [[nodiscard]] bool scrolls(int axis) const;
    [[nodiscard]] bool allowedAxis(int axis) const;
    // U21b: mirrored, the content starts at its right: the view keeps its distance from the right end when the sizes
    // change, and starts there (not for a content that the item draws itself).
    [[nodiscard]] bool fromRight() const;
    // Where an axis is going: the target of its spring, else where it is.
    [[nodiscard]] double destination(int axis) const;
    [[nodiscard]] bool reducedMotion() const;
    void setAxisPosition(int axis, double position);
    void startMotion(int axis, Motion motion);
    void stopMotions();
    void movingMaybeChanged();
    // U14: tells the graph of the changes of the position, the size of the content, dragging, flicking and moving.
    void reportState();
    // The pointer.
    void beginPress(Point position, double time);
    // True when the drag starts with this move.
    bool movePointer(Point position, double time);
    void releasePointer(double time);
    void cancelPointer();

    std::shared_ptr<FlickableContent> m_content;
    std::array<Axis, 2> m_axes;
    FlickDirection m_direction = FlickDirection::Auto;
    BoundsBehavior m_boundsBehavior = BoundsBehavior::DragAndOvershootBounds;
    bool m_interactive = true;
    float m_maximumFlickVelocity = 4000;
    float m_wheelStep = 48;
    float m_scrollPadding = 0;

    // The pointer that drags.
    bool m_pressed = false;
    bool m_dragging = false;
    // The press stopped a motion: it is not a click for the item under it.
    bool m_caughtMotion = false;
    bool m_wasMoving = false;
    Point m_pressPosition;
    std::array<double, 2> m_startContent{};
    struct Sample
    {
        double time;
        Point position;
    };
    std::array<Sample, 8> m_samples{};
    std::size_t m_sampleCount = 0;
    double m_lastTime = 0;
    // The horizontal maximum at the end of the last arrangement (fromRight()).
    double m_arrangedMaximumX = 0;
    // U23: where the content item starts in the content, along the vertical axis.
    double m_origin = 0;
    // The state last told to the graph.
    struct Reported
    {
        float contentX = 0;
        float contentY = 0;
        float contentWidth = 0;
        float contentHeight = 0;
        bool dragging = false;
        bool flicking = false;
        bool moving = false;
    } m_reported;
};

enum class Orientation : std::uint8_t {
    Horizontal,
    Vertical,
};

// A scroll bar of a Flickable: a thumb the size of the view in the content, dragged to scroll; a press on the track
// scrolls by a page. Visible only while its Flickable scrolls along its axis. Placed by the program (anchors to an edge
// of the Flickable, as a sibling or a child of it).
class ScrollBar : public Item
{
public:
    explicit ScrollBar(Orientation orientation = Orientation::Vertical);
    ~ScrollBar() override;

    [[nodiscard]] std::string_view typeName() const override
    {
        return "ScrollBar";
    }
    [[nodiscard]] Orientation orientation() const
    {
        return m_orientation;
    }
    // U10: the module ui makes its items first and sets their properties after.
    void setOrientation(Orientation orientation);
    void setFlickable(const std::shared_ptr<Flickable>& flickable);
    [[nodiscard]] std::shared_ptr<Flickable> flickable() const
    {
        return m_flickable.lock();
    }
    // U21: the color of the thumb, drawn fainter at rest, and of the track under the pointer, fainter still (black).
    [[nodiscard]] const Color& color() const
    {
        return m_color;
    }
    void setColor(const Color& color);
    // The thumb, in the units of the bar (empty without a Flickable).
    [[nodiscard]] Rect thumbRect() const;
    [[nodiscard]] bool isDragging() const
    {
        return m_dragging;
    }

    void describe(ItemDescription& description) const override;

protected:
    void paint(RenderList& list) const override;
    void pointerPressed(PointerEvent& event) override;
    void pointerMoved(PointerEvent& event) override;
    void pointerReleased(PointerEvent& event) override;
    void pointerCancelled() override;
    void hoverChanged() override;

private:
    void setDragging(bool dragging);
    void disconnect();
    void flickableChanged();
    void applyOrientation();

    Orientation m_orientation;
    std::weak_ptr<Flickable> m_flickable;
    Signal<>::Connection m_moved = 0;
    Signal<>::Connection m_resized = 0;
    bool m_dragging = false;
    float m_grabOffset = 0;
    Color m_color{0, 0, 0, 1};
};

// U14: the properties of a Flickable and of a ScrollBar for the reactive graph, by their keys (the module ui reads and
// writes them). The position, the size of the content and the motion follow the input and the layout.
struct FlickableProperties : ItemProperties
{
    static constexpr PropertyKey contentX{"contentX"};
    static constexpr PropertyKey contentY{"contentY"};
    static constexpr PropertyKey contentWidth{"contentWidth"};
    static constexpr PropertyKey contentHeight{"contentHeight"};
    static constexpr PropertyKey direction{"direction"};
    static constexpr PropertyKey boundsBehavior{"boundsBehavior"};
    static constexpr PropertyKey interactive{"interactive"};
    static constexpr PropertyKey maximumFlickVelocity{"maximumFlickVelocity"};
    static constexpr PropertyKey wheelStep{"wheelStep"};
    static constexpr PropertyKey scrollPadding{"scrollPadding"};
    static constexpr PropertyKey dragging{"dragging"};
    static constexpr PropertyKey flicking{"flicking"};
    static constexpr PropertyKey moving{"moving"};
};

struct ScrollBarProperties : ItemProperties
{
    static constexpr PropertyKey flickable{"flickable"};
    static constexpr PropertyKey orientation{"orientation"};
    static constexpr PropertyKey color{"color"};
    static constexpr PropertyKey dragging{"dragging"};
};

} // namespace ikizama::gui
