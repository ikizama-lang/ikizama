#pragma once

// U07: the items (L1, docs/items.md), on the VM thread. An item has a parent and children, a geometry in the units of
// its parent (x, y, width, height, the implicit size of its content), a z order among its siblings, visibility,
// enabled state, opacity, a transform (scale and rotation around an origin) and a clip. Items are shared objects: the
// tree holds its children, and so will the instances of the scripts (U10), so an item lives while a parent or a script
// holds it; a parent that goes away leaves its children without a parent.
//
// An item in the tree of a window (items/scene.h) is a node of the scene graph of the window (render/scenegraph.h):
// what changes marks the item dirty and the next frame sends only the dirty nodes to the render thread.
//
// U08: the layout (docs/layout.md) in two passes before each frame. polish() measures: an item sets its implicit size
// from its content or its children, bottom up (reading the implicit size of a child polishes it first). arrange()
// places the children, top down: the base Item resolves the anchors of its children, the positioners and the layouts
// place theirs. A size given by a layout or by anchors is the item's assigned size, which hides the size set by the
// program (the layouts read that one as the preferred size) without replacing it.
//
// U09: the input (docs/input.md). The router of the scene (items/inputrouter.h) finds the items under a pointer and
// calls their handlers (pointerPressed(), wheel(), keyPressed(), ...): an item receives what it accepts (the buttons of
// acceptedButtons(), the hover with acceptsHover(), ...), the keys when it has the active focus.
//
// U13: the reactive core (docs/reactive.md). An item is an Observable: the properties of ItemProperties (and of
// RectangleProperties, TextProperties) can be read by bindings and bound through the graph (reactive/graph.h). Their
// setters tell the graph of a write (propertyWritten(): a binding on the property breaks) and of a change
// (propertyChanged()), one test of a pointer while nothing observes the item.
#include "items/accessibility.h"
#include "items/dragdrop.h"
#include "items/input.h"
#include "items/layoutproperties.h"
#include "reactive/observable.h"
#include "render/geometry.h"
#include "render/renderlist.h"
#include "render/scenegraph.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ikizama::gui {

class Action;
class Scene;

// U09: the name of a cursor in the textual tree ("pointing-hand").
[[nodiscard]] std::string_view cursorShapeName(CursorShape shape);

// The point of the item that stays in place when it is scaled or rotated (QML's transformOrigin).
enum class TransformOrigin : std::uint8_t {
    TopLeft,
    Top,
    TopRight,
    Left,
    Center,
    Right,
    BottomLeft,
    Bottom,
    BottomRight,
};

// What an item tells of itself in the textual tree (items/treedump.h): its text, its states and the properties that
// are not their default.
struct ItemDescription
{
    std::string text;
    // U05: the text is what a person reads (false: the source of an image or an icon): the text of a control is the one
    // of its descendants that are read.
    bool readable = true;
    std::vector<std::string> states;
    std::vector<std::pair<std::string, std::string>> properties;
};

class Drag;
class Item;

// U10: what an owner outside the items attaches to an item (the module ui: the instance of the script, its handlers),
// destroyed with the item. The keys that the item does not take itself reach it.
class ItemAttachment
{
public:
    virtual ~ItemAttachment() = default;

    // U12: the name of the class the owner made the item with (a class of the script that extends an item: `Button`),
    // shown by the textual tree instead of the type of the item; empty: none of its own.
    [[nodiscard]] virtual std::string className() const
    {
        return {};
    }

    // U18: where the item is written in the components (`counter.ikui:12:5 Counter/Column/Text`: the place, then the
    // path of the object in the component), shown by the tools: where it is used first, then the root of its own
    // component, down to the innermost base.
    [[nodiscard]] virtual std::vector<std::string> sources() const
    {
        return {};
    }

    // U16: the name of the current state of the item (`states { ... }`), empty for none.
    [[nodiscard]] virtual std::string state() const
    {
        return {};
    }

    // A key pressed or released while the item has the active focus: true takes it, false lets it go to the parent.
    virtual bool keyPressed(Item& /*item*/, KeyEvent& /*event*/)
    {
        return false;
    }
    virtual bool keyReleased(Item& /*item*/, KeyEvent& /*event*/)
    {
        return false;
    }
    // U25: the user asks for the menu of the item: true takes it, false lets it go to the parent.
    virtual bool contextMenu(Item& /*item*/, ContextMenuEvent& /*event*/)
    {
        return false;
    }
};

class Item
    : public Observable
    , public std::enable_shared_from_this<Item>
{
public:
    Item();
    ~Item() override;

    Item(const Item&) = delete;
    Item& operator=(const Item&) = delete;

    // The name of its type in the textual tree ("Item", "Rectangle", "Text").
    [[nodiscard]] virtual std::string_view typeName() const
    {
        return "Item";
    }
    // U12: the type shown by the textual tree and found by the selectors: the class of the script it is an instance of
    // (ItemAttachment::className()), else typeName().
    [[nodiscard]] virtual std::string shownType() const;
    // Its name (the `id` of a component, U18), shown in the textual tree and found by the selectors (U12).
    [[nodiscard]] const std::string& name() const
    {
        return m_name;
    }
    void setName(std::string name);
    // U13: the item in the messages of the reactive graph: its name, else its type and reference (`Rectangle@3`).
    [[nodiscard]] std::string observableName() const override;

    // The tree.

    [[nodiscard]] Item* parent() const
    {
        return m_parent;
    }
    [[nodiscard]] std::span<const std::shared_ptr<Item>> children() const
    {
        return m_children;
    }
    // Adds the child at the end (drawn over the others of its z), or at the index; a child with another parent leaves
    // it first. An ancestor of the item (or the item itself) is refused: false.
    bool appendChild(std::shared_ptr<Item> child);
    bool insertChild(std::size_t index, std::shared_ptr<Item> child);
    // Removes the child and returns it (nullptr when it is not a child).
    std::shared_ptr<Item> removeChild(Item& child);
    // Removes the item from its parent; it lives on if someone else holds it.
    void removeFromParent();
    // The index of the item among the children of its parent.
    [[nodiscard]] std::size_t indexInParent() const;
    [[nodiscard]] bool isAncestorOf(const Item& item) const;
    // The scene of the window the item is in, nullptr outside one.
    [[nodiscard]] Scene* scene() const
    {
        return m_scene;
    }
    // The node of the item in the scene graph of its window (NoNode outside a scene).
    [[nodiscard]] NodeId node() const
    {
        return m_node;
    }
    // The reference of the item in the textual tree (`@12`): unique in its scene, never reused there; 0 outside one.
    [[nodiscard]] std::uint64_t reference() const
    {
        return m_reference;
    }

    // The geometry, in the units of the parent.

    [[nodiscard]] float x() const
    {
        return m_x;
    }
    [[nodiscard]] float y() const
    {
        return m_y;
    }
    void setX(float x);
    void setY(float y);
    void setPosition(Point position);
    // The width set, or the implicit width when none is (QML).
    [[nodiscard]] float width() const;
    [[nodiscard]] float height() const;
    void setWidth(float width);
    void setHeight(float height);
    void setSize(Size size);
    // Back to the implicit size.
    void resetWidth();
    void resetHeight();
    // A width or a height set by the program (setWidth()), and its value.
    [[nodiscard]] bool hasExplicitWidth() const
    {
        return m_explicitWidth;
    }
    [[nodiscard]] bool hasExplicitHeight() const
    {
        return m_explicitHeight;
    }
    [[nodiscard]] float explicitWidth() const
    {
        return m_width;
    }
    [[nodiscard]] float explicitHeight() const
    {
        return m_height;
    }
    // U08: the size given by the layout or the anchors that place the item: it wins over the explicit and the
    // implicit size until it is cleared (by its layout, or when the item leaves its parent).
    void assignWidth(float width);
    void assignHeight(float height);
    void clearAssignedWidth();
    void clearAssignedHeight();
    [[nodiscard]] bool hasAssignedWidth() const
    {
        return m_assignedWidth;
    }
    [[nodiscard]] bool hasAssignedHeight() const
    {
        return m_assignedHeight;
    }
    // The width comes from outside the content (set or assigned): a Text wraps in it.
    [[nodiscard]] bool hasDefiniteWidth() const
    {
        return m_explicitWidth || m_assignedWidth;
    }
    [[nodiscard]] bool hasDefiniteHeight() const
    {
        return m_explicitHeight || m_assignedHeight;
    }
    // The natural size of the content (the text of a Text), 0 for an Item; the layouts of U08 read it.
    [[nodiscard]] float implicitWidth() const;
    [[nodiscard]] float implicitHeight() const;
    // U20: the program gives the implicit size of an item it composes (a control: its label and its padding), which wins
    // over the one of its content from then on.
    void setImplicitWidth(float width);
    void setImplicitHeight(float height);
    // U16: back to the implicit size of the content (what it was, until the content says it again).
    void resetImplicitWidth(float width);
    void resetImplicitHeight(float height);
    [[nodiscard]] bool hasGivenImplicitWidth() const
    {
        return m_givenImplicitWidth;
    }
    [[nodiscard]] bool hasGivenImplicitHeight() const
    {
        return m_givenImplicitHeight;
    }
    // Where the first line of text of the item is, from its top (the baseline of a Text; 0 for an Item): the
    // baseline anchors align it.
    [[nodiscard]] virtual float baselineOffset() const
    {
        return 0;
    }
    // x, y, width, height.
    [[nodiscard]] Rect geometry() const;
    // 0, 0, width, height: the item in its own units.
    [[nodiscard]] Rect boundingRect() const;

    // The order among its siblings: higher is drawn later (over), the order of the children for the same z.
    [[nodiscard]] float z() const
    {
        return m_z;
    }
    void setZ(float z);
    // Its own visibility; isEffectivelyVisible() with its ancestors'.
    [[nodiscard]] bool isVisible() const
    {
        return m_visible;
    }
    void setVisible(bool visible);
    [[nodiscard]] bool isEffectivelyVisible() const;
    // Its own enabled state (input, U09); isEffectivelyEnabled() with its ancestors'.
    [[nodiscard]] bool isEnabled() const
    {
        return m_enabled;
    }
    void setEnabled(bool enabled);
    [[nodiscard]] bool isEffectivelyEnabled() const;
    // 0–1, multiplied with the ancestors' (effectiveOpacity()).
    [[nodiscard]] float opacity() const
    {
        return m_opacity;
    }
    void setOpacity(float opacity);
    [[nodiscard]] float effectiveOpacity() const;
    [[nodiscard]] float scale() const
    {
        return m_scale;
    }
    void setScale(float scale);
    // Degrees, clockwise.
    [[nodiscard]] float rotation() const
    {
        return m_rotation;
    }
    void setRotation(float degrees);
    [[nodiscard]] TransformOrigin transformOrigin() const
    {
        return m_transformOrigin;
    }
    void setTransformOrigin(TransformOrigin origin);
    // The children are drawn only inside the item (its clip shape: a Rectangle clips to its rounded corners); the
    // item's own paint is not clipped (a shadow stays, as CSS's overflow: hidden).
    [[nodiscard]] bool clip() const
    {
        return m_clip;
    }
    void setClip(bool clip);

    // The coordinates.

    // From the units of the item to those of its parent: the position, then the scale and the rotation around the
    // origin.
    [[nodiscard]] Transform itemTransform() const;
    // U15: what that transform is made of.
    [[nodiscard]] TransformParts transformParts() const;

    // U15: the animations of the properties (reactive/animation.h). The ones of its opacity and of the parts of its
    // transform that the render thread runs by itself (nothing in the script observes the property): sent with the node
    // (NodeProperties::animation), one per part.
    void setChannelAnimation(const ChannelAnimation& animation);
    void clearChannelAnimation(NodeChannel channel);
    [[nodiscard]] std::span<const ChannelAnimation> channelAnimations() const;
    // The properties of the item being animated, in the order they started (the textual tree: `animating=opacity`).
    void animationStarted(const PropertyKey& key);
    void animationEnded(const PropertyKey& key);
    [[nodiscard]] std::vector<std::string_view> animatedProperties() const;
    // The value of a part of the node now, as the render thread draws it (the value given when it does not animate it).
    [[nodiscard]] float shownValue(NodeChannel channel, float value) const;
    // From the units of the item to those of its scene (the window), or of its root outside a scene.
    [[nodiscard]] Transform sceneTransform() const;
    [[nodiscard]] Point mapToScene(Point point) const;
    [[nodiscard]] Point mapFromScene(Point point) const;
    // To and from the units of another item (nullptr: the scene).
    [[nodiscard]] Point mapToItem(const Item* item, Point point) const;
    [[nodiscard]] Point mapFromItem(const Item* item, Point point) const;
    // The bounding box of the rectangle in the scene.
    [[nodiscard]] Rect mapRectToScene(const Rect& rect) const;

    // U08: the layout.

    // The anchors of the item in its parent (a positioner or a layout places its children itself: their anchors are
    // ignored).
    [[nodiscard]] const Anchors& anchors() const;
    void setAnchors(Anchors anchors);
    [[nodiscard]] bool hasAnchors() const
    {
        return m_anchors != nullptr && m_anchors->any();
    }
    // The properties of the item as the child of a RowLayout, ColumnLayout or GridLayout.
    [[nodiscard]] const LayoutProperties& layoutProperties() const;
    void setLayoutProperties(LayoutProperties properties);
    // What a layout assumes of the item where its LayoutProperties leave it unset.
    [[nodiscard]] virtual SizeConstraints sizeConstraints() const
    {
        return {};
    }
    // Its own direction, and the one it follows (its own, else its parent's; left to right at the root).
    [[nodiscard]] LayoutDirection layoutDirection() const
    {
        return m_layoutDirection;
    }
    void setLayoutDirection(LayoutDirection direction);
    [[nodiscard]] LayoutDirection effectiveLayoutDirection() const;
    [[nodiscard]] bool isMirrored() const
    {
        return effectiveLayoutDirection() == LayoutDirection::RightToLeft;
    }
    // U21: it is in a window and neither it nor an ancestor is hidden: what moves by itself (a BusyIndicator) stops
    // when it is not.
    [[nodiscard]] bool isShown() const
    {
        return m_scene != nullptr && isEffectivelyVisible();
    }
    // The item places its children itself (a positioner or a layout): their anchors are ignored.
    [[nodiscard]] virtual bool positionsChildren() const
    {
        return false;
    }
    // Where an item dropped at the point (in the units of this item) would go among its children (DU15).
    [[nodiscard]] virtual Insertion insertionAt(Point point) const;

    // U09: the input.

    // The point (in the units of the item) is in its shape: its rectangle, rounded for a Rectangle. The hit test and
    // the picking use it.
    [[nodiscard]] virtual bool contains(Point point) const;
    // The rectangle (in the units of the item) holding its shape and those of its visible children, of theirs, ... (only
    // its own when it clips): the hit test leaves out the items whose bounds miss the point. Cached, found again after
    // a change of the geometry, the visibility or the children of the item or of one inside it.
    [[nodiscard]] Rect subtreeBounds() const;
    // The buttons whose presses the item receives (pointerPressed()); none by default: the presses go to the items
    // under it.
    [[nodiscard]] MouseButtons acceptedButtons() const
    {
        return m_acceptedButtons;
    }
    void setAcceptedButtons(MouseButtons buttons);
    // The item is told when a pointer enters, moves over and leaves it (hoverEntered(), ...) and isHovered() follows.
    [[nodiscard]] bool acceptsHover() const
    {
        return m_acceptsHover;
    }
    void setAcceptsHover(bool accepts);
    [[nodiscard]] bool acceptsWheel() const
    {
        return m_acceptsWheel;
    }
    void setAcceptsWheel(bool accepts);
    [[nodiscard]] bool acceptsPinch() const
    {
        return m_acceptsPinch;
    }
    void setAcceptsPinch(bool accepts);
    // A pointer over the item (or over a child of it): the item accepts the hover and is the topmost item under the
    // pointer that takes input, or an ancestor of it (CSS's :hover).
    [[nodiscard]] bool isHovered() const
    {
        return m_hovered;
    }
    // U26: the node of another item that the item shows (the image of a drag, items/drag.cpp); none by default.
    [[nodiscard]] virtual NodeMirror mirror() const
    {
        return {};
    }

    // U26: the drag written in the item (ui::Drag, items/drag.h): the item is what it drags; nullptr: none.
    [[nodiscard]] const std::shared_ptr<Drag>& drag() const
    {
        return m_drag;
    }

    void setDrag(std::shared_ptr<Drag> drag);

    // U26: a drag goes to the item (dragEnter(), ...) when it is the topmost item under the pointer that accepts drops
    // (and is enabled, not transparent to the input).
    [[nodiscard]] bool acceptsDrops() const
    {
        return m_acceptsDrops;
    }
    void setAcceptsDrops(bool accepts);
    // The item and its children receive no input from a pointer (CSS's pointer-events: none); the picking of the
    // tools still sees them.
    [[nodiscard]] bool isInputTransparent() const
    {
        return m_inputTransparent;
    }
    void setInputTransparent(bool transparent);
    // The cursor of the mouse over the item; Inherit (the default) takes its parent's, an arrow at the root.
    [[nodiscard]] CursorShape cursor() const
    {
        return m_cursor;
    }
    void setCursor(CursorShape cursor);

    // The keyboard focus. One item of a window has the focus; it has the active focus while the window is active.
    [[nodiscard]] FocusPolicy focusPolicy() const
    {
        return m_focusPolicy;
    }
    void setFocusPolicy(FocusPolicy policy);
    [[nodiscard]] bool hasFocus() const;
    [[nodiscard]] bool hasActiveFocus() const;
    // The focus came from the keyboard (Tab): the item shows it (CSS's :focus-visible); after a click it does not.
    [[nodiscard]] bool hasVisibleFocus() const;
    // The item takes the focus (whatever its policy), if it is in a scene, visible and enabled; a focus scope gives
    // it to the item that last had it inside it (else to the first item of its chain of Tab, else takes it).
    void forceActiveFocus(FocusReason reason = FocusReason::Program);
    // U21: brings the rectangle of the item (its units) into view: the ancestors scroll to it (revealDescendant()), the
    // innermost first.
    void revealInAncestors(const Rect& rect) const;
    // A focus scope remembers which of its descendants had the focus and gives it back when it gets the focus again.
    [[nodiscard]] bool isFocusScope() const
    {
        return m_focusScope;
    }
    void setFocusScope(bool scope);
    // The item that has the focus inside this scope (nullptr when none).
    [[nodiscard]] Item* scopedFocusItem() const;
    // The item after this one in the chain of Tab, instead of the next in the order of the tree (nullptr: that order).
    [[nodiscard]] Item* tabNext() const
    {
        return m_tabNext.lock().get();
    }
    void setTabNext(const std::shared_ptr<Item>& next)
    {
        m_tabNext = next;
    }
    // The item accepts text typed (TextInput): the window turns the input method on while it has the focus (U22).
    [[nodiscard]] virtual bool acceptsTextInput() const
    {
        return false;
    }
    [[nodiscard]] virtual TextInputPurpose textInputPurpose() const
    {
        return TextInputPurpose::Text;
    }
    // U22: where the text goes (its units): the input method opens its window next to it.
    [[nodiscard]] virtual Rect textInputArea() const
    {
        return boundingRect();
    }

    // U21: what a control made of items says of its state, for the textual tree, the selectors and the accessibility
    // (U28): words separated by spaces (`checked`, `expanded`), and its value as a text (`40`, shown `value=40`).
    [[nodiscard]] const std::string& accessibleState() const;
    void setAccessibleState(std::string state);
    [[nodiscard]] const std::string& accessibleValue() const;
    void setAccessibleValue(std::string value);
    // U28: what the program says of the item to the screen readers (items/accessibility.h): its role (Automatic: the one of
    // its kind), its name (empty: deduced from its texts), its description, and the range of its value (none while the maximum is
    // not above the minimum).
    [[nodiscard]] AccessibleRole accessibleRole() const;
    void setAccessibleRole(AccessibleRole role);
    [[nodiscard]] const std::string& accessibleName() const;
    void setAccessibleName(std::string name);
    [[nodiscard]] const std::string& accessibleDescription() const;
    void setAccessibleDescription(std::string description);
    [[nodiscard]] float accessibleMinimum() const;
    void setAccessibleMinimum(float minimum);
    [[nodiscard]] float accessibleMaximum() const;
    void setAccessibleMaximum(float maximum);
    // U28: what the item is for the accessibility tree, for its kind: its role, states, actions, value; a subclass adds to
    // the base's (accessibleInfo() adds what the program wrote and the name deduced). The base says nothing (None).
    virtual void accessible(AccessibleInfo& info) const;
    // U28: a screen reader asks the item to do an action that it says it takes (AccessibleInfo::actions) and that the
    // window does not do itself as a user would (window/vmthread.cpp): true when done.
    virtual bool accessibleAction(const AccessibleActionRequest& /*request*/)
    {
        return false;
    }

    // U22: the item is a piece of its parent that says nothing while it has no children (the content of a text field): the
    // textual tree leaves it out, with what it holds (U23: a row of a view kept to be used again).
    [[nodiscard]] virtual bool isSilent() const
    {
        return false;
    }
    // What the item says of itself in the textual tree; a subclass adds to the base's.
    virtual void describe(ItemDescription& description) const;

    // U25: the actions written in the item (items/action.h): their shortcuts work while it is shown and enabled. An action
    // is in an item once.
    void addAction(std::shared_ptr<Action> action);
    bool removeAction(const Action& action);
    [[nodiscard]] const std::vector<std::shared_ptr<Action>>& actions() const;
    // U25: the action that the item shows (a menu item), whose shortcut works where the item is; nullptr for none.
    [[nodiscard]] virtual Action* usedAction() const
    {
        return nullptr;
    }

    // U10: the attachment of the item (nullptr when none).
    [[nodiscard]] ItemAttachment* attachment() const
    {
        return m_attachment.get();
    }
    void setAttachment(std::unique_ptr<ItemAttachment> attachment)
    {
        m_attachment = std::move(attachment);
    }

protected:
    // Draws the content of the item in its units, under its children (the paint of its node). Called by the scene
    // when the item asked for it with update().
    virtual void paint(RenderList& list) const;
    // Prepares the content before it is measured or painted (the layout of a Text): called once after
    // requestPolish(), before the next frame or when the implicit size is read.
    virtual void polish()
    {
    }
    // The width or the height changed.
    virtual void geometryChanged()
    {
    }
    // U21b: isMirrored() changed (the direction of the item or of an ancestor).
    virtual void mirroredChanged()
    {
    }
    // The item entered a scene or left it (scene() tells which).
    virtual void sceneChanged()
    {
    }
    // The rounded corners of the clip, in the units of the item.
    [[nodiscard]] virtual CornerRadii clipRadii() const
    {
        return {};
    }
    // U05: the item draws itself and its children into a layer with these effects (items/layeritem.h); nullptr: not.
    [[nodiscard]] virtual std::shared_ptr<const LayerEffect> layerEffect() const
    {
        return nullptr;
    }
    // U05: with a layer, the child that masks it (nullptr: none).
    [[nodiscard]] virtual const Item* layerMask() const
    {
        return nullptr;
    }

    // U05: layerEffect() or layerMask() changed.
    void layerChanged()
    {
        markDirty(DirtyProperties);
    }
    // U08: places the children, after the item is polished: the size of the item is known, the implicit sizes of
    // its children too. Called once after requestArrange(), before the next frame, parents before their children;
    // the changes of the children it makes are not told back to it (childChanged()). The base resolves the anchors.
    virtual void arrange();
    // Something changed in a child (its geometry, implicit size, visibility, layout properties or anchors, or the
    // child came, went or moved): a layout measures and arranges again. Not called while the item arranges.
    virtual void childChanged(Item& child, ChildChange change);

    // Paint again (the content changed).
    void update();
    // The shape of the clip changed (clipRadii()).
    void clipChanged()
    {
        markDirty(DirtyProperties);
    }
    void requestPolish();
    void setImplicitSize(float width, float height);
    // U08: arrange() before the next frame.
    void requestArrange();
    // U23: populate() before the next frame, between two rounds of the layout: where an item makes and removes children as
    // it needs them (the rows of a view that come into sight), which may run code of the program.
    void requestPopulate();
    virtual void populate()
    {
    }
    [[nodiscard]] bool isArranging() const
    {
        return m_arranging;
    }
    // Tells the parent (childChanged()), unless it is arranging: a layout whose SizeConstraints changed without its
    // implicit size tells it ChildChange::ImplicitSize.
    void notifyParent(ChildChange change);

    // U09: the handlers of the input. The event is accepted when the handler is called: ignore() lets it go on (a
    // press to the item under this one, a key to the parent).

    // A press of a button of acceptedButtons(); accepted, the item grabs the pointer: the moves and the release go to
    // it, wherever the pointer goes, until the release (or a cancel).
    virtual void pointerPressed(PointerEvent& event)
    {
        event.ignore();
    }
    virtual void pointerMoved(PointerEvent& /*event*/)
    {
    }
    virtual void pointerReleased(PointerEvent& /*event*/)
    {
    }
    // The grab was taken away (by an ancestor that filters, the item hidden or disabled, the window inactive): forget
    // the press, no click.
    virtual void pointerCancelled()
    {
    }
    // The hover (acceptsHover()): isHovered() changed, or the pointer moved over the item.
    virtual void hoverChanged()
    {
    }
    virtual void hoverMoved(PointerEvent& /*event*/)
    {
    }
    virtual void wheel(WheelEvent& event)
    {
        event.ignore();
    }
    virtual void pinch(PinchEvent& event)
    {
        event.ignore();
    }
    // By default the attachment takes them (U10: the handlers of a script), else the parent.
    virtual void keyPressed(KeyEvent& event)
    {
        if (m_attachment == nullptr || !m_attachment->keyPressed(*this, event)) {
            event.ignore();
        }
    }
    virtual void keyReleased(KeyEvent& event)
    {
        if (m_attachment == nullptr || !m_attachment->keyReleased(*this, event)) {
            event.ignore();
        }
    }
    virtual void textInput(TextEvent& event)
    {
        event.ignore();
    }
    // U25: the user asks for the menu of the item (a press of the right button that nothing took, the key Menu or
    // Shift+F10 while it has the focus); by default the attachment takes it, else the parent.
    virtual void contextMenu(ContextMenuEvent& event)
    {
        if (m_attachment == nullptr || !m_attachment->contextMenu(*this, event)) {
            event.ignore();
        }
    }
    // U22: the input method composes a text (an empty one: not any more).
    virtual void textComposition(CompositionEvent& /*event*/)
    {
    }
    // U26: a drag (items/dragdrop.h) entered the item (acceptsDrops()): ignored, the router offers it to the item under
    // this one; accepted, the moves, the release and the leave come to this item until it leaves it. A move ignored
    // refuses the drop there (the item keeps the drag). The drop: accepted with the action done, or ignored (refused).
    virtual void dragEnter(DragEvent& event)
    {
        event.ignore();
    }
    virtual void dragMove(DragEvent& /*event*/)
    {
    }
    virtual void dragLeave()
    {
    }
    virtual void dragDrop(DragEvent& event)
    {
        event.ignore();
    }
    // hasFocus(), hasActiveFocus() or hasVisibleFocus() changed.
    virtual void focusChanged(FocusReason /*reason*/)
    {
    }
    // An item that filters (setFiltersChildPointerEvents()) sees the events of the pointer of its descendants before
    // them (the target is the item that would receive the event, the event in the units of this item): true takes the
    // grab of the pointer from the target (cancelled), and this item receives the next events itself. A Flickable takes
    // a press on a button inside it when the pointer starts to drag.
    virtual bool filterChildPointerEvent(Item& /*target*/, PointerInput::Kind /*kind*/, PointerEvent& /*event*/)
    {
        return false;
    }
    // U21: a descendant took the focus from the keyboard: a Flickable scrolls to it. U22: to the part of it in the rectangle
    // (the units of the descendant): the caret of a text field.
    virtual void revealDescendant(const Item& /*descendant*/, const Rect& /*rect*/)
    {
    }
    void setFiltersChildPointerEvents(bool filters)
    {
        m_filtersChildren = filters;
    }
    [[nodiscard]] bool filtersChildPointerEvents() const
    {
        return m_filtersChildren;
    }
    // While true the ancestors do not filter the events of the pointer grabbed by the item (QML's keepMouseGrab).
    void setKeepsGrab(bool keeps)
    {
        m_keepsGrab = keeps;
    }
    [[nodiscard]] bool keepsGrab() const
    {
        return m_keepsGrab;
    }

    // An animation: animate() is called at the start of the next frame, with its time (seconds, FrameTime::seconds);
    // ask again in it to be called at the next one.
    void requestAnimation();
    virtual void animate(double /*seconds*/)
    {
    }

private:
    friend class Scene;
    friend class InputRouter;
    friend class HitWalker;

    enum Dirty : std::uint8_t {
        DirtyProperties = 1,
        DirtyPaint = 2,
        DirtyChildren = 4,
        DirtyAll = 7,
    };

    void markDirty(std::uint8_t flags);
    void ensurePolished() const;
    void changeImplicitSize(float width, float height);
    // U20: the item was enabled or disabled by itself or by an ancestor: those of its subtree that follow it too.
    void effectiveEnabledChanged();
    // U21: isShown() changed for the item and for those of its subtree that follow it.
    void shownChanged();
    // The width, the height or both changed.
    void sizeChanged(bool width, bool height);
    // The direction followed by the subtree changed: what it places is placed again.
    void directionChanged();
    void arrangeAnchors();
    void visitAnchors(Item& child);
    void attach(Item& child, std::size_t index);
    [[nodiscard]] Point originPoint() const;

    std::string m_name;
    // U10: declared first, destroyed last (after the children it may refer to are released).
    std::unique_ptr<ItemAttachment> m_attachment;
    Item* m_parent = nullptr;
    std::vector<std::shared_ptr<Item>> m_children;
    float m_x = 0;
    float m_y = 0;
    float m_width = 0;
    float m_height = 0;
    float m_implicitWidth = 0;
    float m_implicitHeight = 0;
    float m_z = 0;
    float m_opacity = 1;
    float m_scale = 1;
    float m_rotation = 0;
    TransformOrigin m_transformOrigin = TransformOrigin::Center;
    bool m_explicitWidth = false;
    bool m_explicitHeight = false;
    // The implicit size given by the program.
    bool m_givenImplicitWidth = false;
    bool m_givenImplicitHeight = false;
    bool m_visible = true;
    bool m_enabled = true;
    bool m_clip = false;

    // U08: the layout. The anchors and the layout properties only when set.
    std::unique_ptr<Anchors> m_anchors;
    // U21: only when the item says something.
    struct Semantics
    {
        std::string state;
        std::string value;
        // U28.
        std::string name;
        std::string description;
        float minimum = 0;
        float maximum = 0;
        AccessibleRole role = AccessibleRole::Automatic;
    };
    Semantics& semantics();
    std::unique_ptr<Semantics> m_semantics;
    // U25: only when the item has actions.
    std::unique_ptr<std::vector<std::shared_ptr<Action>>> m_actions;
    std::unique_ptr<LayoutProperties> m_layoutProperties;
    float m_assignedWidthValue = 0;
    float m_assignedHeightValue = 0;
    std::uint32_t m_anchoredChildren = 0;
    LayoutDirection m_layoutDirection = LayoutDirection::Inherit;
    bool m_assignedWidth = false;
    bool m_assignedHeight = false;
    bool m_arrangeRequested = false;
    bool m_arranging = false;
    // While the anchors of the siblings are resolved: 1 being resolved, 2 done.
    std::uint8_t m_anchorVisit = 0;

    // U09: the input.
    std::weak_ptr<Item> m_tabNext;
    std::weak_ptr<Item> m_scopeFocus;
    MouseButtons m_acceptedButtons = buttons::None;
    CursorShape m_cursor = CursorShape::Inherit;
    FocusPolicy m_focusPolicy = FocusPolicy::None;
    bool m_acceptsHover = false;
    bool m_acceptsWheel = false;
    bool m_acceptsPinch = false;
    bool m_acceptsDrops = false;
    std::shared_ptr<Drag> m_drag;
    bool m_inputTransparent = false;
    bool m_focusScope = false;
    bool m_filtersChildren = false;
    bool m_keepsGrab = false;
    bool m_hovered = false;
    bool m_animationRequested = false;
    std::int32_t m_animationIndex = -1;
    // U15: only while something animates the item.
    struct Animations
    {
        std::vector<ChannelAnimation> channels;
        std::vector<const PropertyKey*> properties;
    };
    std::unique_ptr<Animations> m_animations;

    // The scene (items/scene.h).
    Scene* m_scene = nullptr;
    NodeId m_node = NoNode;
    std::uint64_t m_reference = 0;
    std::uint8_t m_dirty = 0;
    bool m_polishRequested = false;
    // subtreeBounds(); when it is not valid, neither is the parent's.
    mutable bool m_subtreeBoundsValid = false;
    mutable Rect m_subtreeBounds;
    // In the lists of the scene, or -1.
    std::int32_t m_dirtyIndex = -1;
    std::int32_t m_polishIndex = -1;
    std::int32_t m_arrangeIndex = -1;
    bool m_populateRequested = false;
};

// U13: the properties of an Item for the reactive graph: graph.read(item, ItemProperties::width), graph.bind(item,
// ItemProperties::x, ...). The read-only ones (hovered, activeFocus, visibleFocus, disabled) cannot be bound.
struct ItemProperties
{
    static constexpr ObservableProperty<Item, float> x{{"x"},
                                                       [](const Item& item) { return item.x(); },
                                                       [](Item& item, float value) {
                                                           item.setX(value);
                                                       }};
    static constexpr ObservableProperty<Item, float> y{{"y"},
                                                       [](const Item& item) { return item.y(); },
                                                       [](Item& item, float value) {
                                                           item.setY(value);
                                                       }};
    static constexpr ObservableProperty<Item, float> width{{"width"},
                                                           [](const Item& item) { return item.width(); },
                                                           [](Item& item, float value) {
                                                               item.setWidth(value);
                                                           }};
    static constexpr ObservableProperty<Item, float> height{{"height"},
                                                            [](const Item& item) { return item.height(); },
                                                            [](Item& item, float value) {
                                                                item.setHeight(value);
                                                            }};
    static constexpr ObservableProperty<Item, float> implicitWidth{
        {"implicitWidth"},
        [](const Item& item) { return item.implicitWidth(); },
        [](Item& item, float value) {
            item.setImplicitWidth(value);
        }};
    static constexpr ObservableProperty<Item, float> implicitHeight{
        {"implicitHeight"},
        [](const Item& item) { return item.implicitHeight(); },
        [](Item& item, float value) {
            item.setImplicitHeight(value);
        }};
    static constexpr ObservableProperty<Item, float> z{{"z"},
                                                       [](const Item& item) { return item.z(); },
                                                       [](Item& item, float value) {
                                                           item.setZ(value);
                                                       }};
    static constexpr ObservableProperty<Item, bool> visible{{"visible"},
                                                            [](const Item& item) { return item.isVisible(); },
                                                            [](Item& item, bool value) {
                                                                item.setVisible(value);
                                                            }};
    static constexpr ObservableProperty<Item, bool> enabled{{"enabled"},
                                                            [](const Item& item) { return item.isEnabled(); },
                                                            [](Item& item, bool value) {
                                                                item.setEnabled(value);
                                                            }};
    static constexpr ObservableProperty<Item, float> opacity{{"opacity"},
                                                             [](const Item& item) { return item.opacity(); },
                                                             [](Item& item, float value) {
                                                                 item.setOpacity(value);
                                                             }};
    static constexpr ObservableProperty<Item, float> scale{{"scale"},
                                                           [](const Item& item) { return item.scale(); },
                                                           [](Item& item, float value) {
                                                               item.setScale(value);
                                                           }};
    static constexpr ObservableProperty<Item, float> rotation{{"rotation"},
                                                              [](const Item& item) { return item.rotation(); },
                                                              [](Item& item, float value) {
                                                                  item.setRotation(value);
                                                              }};
    static constexpr ObservableProperty<Item, TransformOrigin> transformOrigin{
        {"transformOrigin"},
        [](const Item& item) { return item.transformOrigin(); },
        [](Item& item, TransformOrigin value) {
            item.setTransformOrigin(value);
        }};
    static constexpr ObservableProperty<Item, bool> clip{{"clip"},
                                                         [](const Item& item) { return item.clip(); },
                                                         [](Item& item, bool value) {
                                                             item.setClip(value);
                                                         }};
    static constexpr ObservableProperty<Item, bool> hovered{
        {"hovered"}, [](const Item& item) { return item.isHovered(); }, nullptr};
    static constexpr ObservableProperty<Item, bool> activeFocus{
        {"activeFocus"}, [](const Item& item) { return item.hasActiveFocus(); }, nullptr};
    static constexpr ObservableProperty<Item, bool> visibleFocus{
        {"visibleFocus"}, [](const Item& item) { return item.hasVisibleFocus(); }, nullptr};
    static constexpr ObservableProperty<Item, bool> disabled{
        {"disabled"}, [](const Item& item) { return !item.isEffectivelyEnabled(); }, nullptr};
    static constexpr ObservableProperty<Item, bool> mirrored{
        {"mirrored"}, [](const Item& item) { return item.isMirrored(); }, nullptr};
    static constexpr ObservableProperty<Item, bool> shown{
        {"shown"}, [](const Item& item) { return item.isShown(); }, nullptr};

    // U14: the other properties that the module ui shows, by their keys (the module reads and writes them). The anchors
    // and the layout properties change as a whole: one key each.
    static constexpr PropertyKey name{"name"};
    static constexpr PropertyKey parent{"parent"};
    static constexpr PropertyKey children{"children"};
    static constexpr PropertyKey anchors{"anchors"};
    static constexpr PropertyKey layout{"layout"};
    static constexpr PropertyKey layoutDirection{"layoutDirection"};
    static constexpr PropertyKey acceptedButtons{"acceptedButtons"};
    static constexpr PropertyKey hoverEnabled{"hoverEnabled"};
    static constexpr PropertyKey wheelEnabled{"wheelEnabled"};
    static constexpr PropertyKey pinchEnabled{"pinchEnabled"};
    static constexpr PropertyKey inputTransparent{"inputTransparent"};
    static constexpr PropertyKey cursor{"cursor"};
    static constexpr PropertyKey focusPolicy{"focusPolicy"};
    static constexpr PropertyKey focusScope{"focusScope"};
    static constexpr PropertyKey accessibleState{"accessibleState"};
    static constexpr PropertyKey accessibleValue{"accessibleValue"};
    // U28.
    static constexpr PropertyKey accessibleRole{"accessibleRole"};
    static constexpr PropertyKey accessibleName{"accessibleName"};
    static constexpr PropertyKey accessibleDescription{"accessibleDescription"};
    static constexpr PropertyKey accessibleMinimum{"accessibleMinimum"};
    static constexpr PropertyKey accessibleMaximum{"accessibleMaximum"};
};

} // namespace ikizama::gui
