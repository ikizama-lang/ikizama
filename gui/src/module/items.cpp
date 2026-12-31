// U10: the items of the module ui: ui::Item and its subclasses (the items of U07–U09), the views of their grouped
// properties (`item.anchors`, `item.layout`, `area.drag`), the events given to the handlers and ui::Key.
//
// Every writable property of an item class is a named argument of its constructor too, with none as its default value
// (left as it is): `ui::Text(text: "Hi", fontSize: 20.0)`; the properties of the class come first, then those of its
// bases, then `children`, so `ui::Text("Hi")` works positionally.
#include "items/flickable.h"
#include "items/layouts.h"
#include "items/text.h"
#include "module/classes.h"
#include "module/itemclass.h"
#include "module/itemviews.h"
#include "module/views.h"
#include "module/states.h"

#include <utility>

namespace ikizama::gui::module {

void addItems(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    // ui::Item first: the other classes and the views refer to its type.
    auto& itemClass = ui.addClass("Item");
    classes.item = &itemClass;
    classes.itemClasses["Item"] = &itemClass;
    const auto itemType = itemClass.type();
    // U14: ui::Property (the type of the members of the views of the properties) and ui::Signal (its owners are items).
    addReactive(ui, module, classes);
    addViews(ui, module, classes);
    addEvents(ui, classes);

    ItemClass item(ui, module, classes, itemClass, nullptr);
    const Meta geometry{"Geometry", std::nullopt, 0.0};
    item.text<Item>(
            "name",
            &ItemProperties::name,
            [](const Item& i) { return i.name(); },
            [](Item& i, std::string name) { i.setName(std::move(name)); },
            {"Item"},
            "Its name in the textual tree of the tools and their selectors.")
        .real<Item>(
            "x",
            &ItemProperties::x,
            [](const Item& i) {
                settle(i);
                return i.x();
            },
            [](Item& i, float v) { i.setX(v); },
            {"Geometry", Variant(ikireal64_t{0})},
            "In the units of its parent.")
        .real<Item>(
            "y",
            &ItemProperties::y,
            [](const Item& i) {
                settle(i);
                return i.y();
            },
            [](Item& i, float v) { i.setY(v); },
            {"Geometry", Variant(ikireal64_t{0})},
            "In the units of its parent.")
        .real<Item>(
            "width",
            &ItemProperties::width,
            [](const Item& i) {
                settle(i);
                return i.width();
            },
            [](Item& i, float v) { i.setWidth(v); },
            {"Geometry", std::nullopt, 0.0},
            "The width set (or given by its layout or anchors), else the implicit width of its content.")
        .real<Item>(
            "height",
            &ItemProperties::height,
            [](const Item& i) {
                settle(i);
                return i.height();
            },
            [](Item& i, float v) { i.setHeight(v); },
            {"Geometry", std::nullopt, 0.0},
            "The height set (or given by its layout or anchors), else the implicit height of its content.")
        .real<Item>(
            "z",
            &ItemProperties::z,
            [](const Item& i) { return i.z(); },
            [](Item& i, float v) { i.setZ(v); },
            {"Geometry", Variant(ikireal64_t{0})},
            "The order among its siblings: higher is drawn over.")
        .flag<Item>(
            "visible",
            &ItemProperties::visible,
            [](const Item& i) { return i.isVisible(); },
            [](Item& i, bool v) { i.setVisible(v); },
            {"Appearance", Variant(ikibool_t{true})},
            "Hidden items and their children are not drawn and take no input.")
        .real<Item>(
            "opacity",
            &ItemProperties::opacity,
            [](const Item& i) { return i.opacity(); },
            [](Item& i, float v) { i.setOpacity(v); },
            {"Appearance", Variant(ikireal64_t{1}), 0.0, 1.0, 0.05},
            "0–1, multiplied with the parent's.")
        .real<Item>(
            "scale",
            &ItemProperties::scale,
            [](const Item& i) { return i.scale(); },
            [](Item& i, float v) { i.setScale(v); },
            {"Appearance", Variant(ikireal64_t{1}), 0.0, std::nullopt, 0.1},
            "Around its transform origin.")
        .real<Item>(
            "rotation",
            &ItemProperties::rotation,
            [](const Item& i) { return i.rotation(); },
            [](Item& i, float v) { i.setRotation(v); },
            {"Appearance", Variant(ikireal64_t{0}), -360.0, 360.0, 1.0},
            "Degrees, clockwise, around its transform origin.")
        .choice<Item, TransformOrigin>(
            "transformOrigin",
            &ItemProperties::transformOrigin,
            *classes.transformOrigin,
            [](const Item& i) { return i.transformOrigin(); },
            [](Item& i, TransformOrigin v) { i.setTransformOrigin(v); },
            {"Appearance", Variant(ikiint64_t(TransformOrigin::Center))},
            "The point that stays in place when the item is scaled or rotated.")
        .flag<Item>(
            "clip",
            &ItemProperties::clip,
            [](const Item& i) { return i.clip(); },
            [](Item& i, bool v) { i.setClip(v); },
            {"Appearance", Variant(ikibool_t{false})},
            "Its children are drawn only inside it (its own drawing is not clipped).")
        .flag<Item>(
            "enabled",
            &ItemProperties::enabled,
            [](const Item& i) { return i.isEnabled(); },
            [](Item& i, bool v) { i.setEnabled(v); },
            {"Input", Variant(ikibool_t{true})},
            "Disabled items and their children take no input.")
        .choice<Item, CursorShape>(
            "cursor",
            &ItemProperties::cursor,
            *classes.cursor,
            [](const Item& i) { return i.cursor(); },
            [](Item& i, CursorShape v) { i.setCursor(v); },
            {"Input", Variant(ikiint64_t(CursorShape::Inherit))},
            "The mouse cursor over the item.")
        .choice<Item, FocusPolicy>(
            "focusPolicy",
            &ItemProperties::focusPolicy,
            *classes.focusPolicy,
            [](const Item& i) { return i.focusPolicy(); },
            [](Item& i, FocusPolicy v) { i.setFocusPolicy(v); },
            {"Input", Variant(ikiint64_t(FocusPolicy::None))},
            "How the item takes the keyboard focus.")
        .flag<Item>(
            "focusScope",
            &ItemProperties::focusScope,
            [](const Item& i) { return i.isFocusScope(); },
            [](Item& i, bool v) { i.setFocusScope(v); },
            {"Input", Variant(ikibool_t{false})},
            "Remembers which of its descendants had the focus.")
        .flag<Item>(
            "inputTransparent",
            &ItemProperties::inputTransparent,
            [](const Item& i) { return i.isInputTransparent(); },
            [](Item& i, bool v) { i.setInputTransparent(v); },
            {"Input", Variant(ikibool_t{false})},
            "The pointer goes through it and its children, and Tab passes them.")
        .choice<Item, LayoutDirection>(
            "layoutDirection",
            &ItemProperties::layoutDirection,
            *classes.layoutDirection,
            [](const Item& i) { return i.layoutDirection(); },
            [](Item& i, LayoutDirection v) { i.setLayoutDirection(v); },
            {"Layout", Variant(ikiint64_t(LayoutDirection::Inherit))},
            "Right to left mirrors the layouts inside it.")
        .real<Item>(
            "implicitWidth",
            &ItemProperties::implicitWidth,
            [](const Item& i) { return i.implicitWidth(); },
            [](Item& i, float v) { i.setImplicitWidth(v); },
            geometry,
            "The natural width of its content, the width of an item that has no other. Written, it is the one the "
            "program gives: a control gives the width of its label and its padding.")
        .real<Item>(
            "implicitHeight",
            &ItemProperties::implicitHeight,
            [](const Item& i) { return i.implicitHeight(); },
            [](Item& i, float v) { i.setImplicitHeight(v); },
            geometry,
            "The natural height of its content, the height of an item that has no other. Written, it is the one the "
            "program gives.")
        .text<Item>(
            "accessibleState",
            &ItemProperties::accessibleState,
            [](const Item& i) { return i.accessibleState(); },
            [](Item& i, std::string v) { i.setAccessibleState(std::move(v)); },
            {"Accessibility", Variant(RawString())},
            "The states of a control made of items, words separated by spaces (`checked`, `expanded`): the textual tree "
            "shows them, the selectors find them (`CheckBox:checked`).")
        .text<Item>(
            "accessibleValue",
            &ItemProperties::accessibleValue,
            [](const Item& i) { return i.accessibleValue(); },
            [](Item& i, std::string v) { i.setAccessibleValue(std::move(v)); },
            {"Accessibility", Variant(RawString())},
            "The value of a control as a text (`40`, `70%`): the textual tree shows it as `value=40`, a screen reader "
            "reads it.")
        .choice<Item, AccessibleRole>(
            "accessibleRole",
            &ItemProperties::accessibleRole,
            *classes.accessibleRole,
            [](const Item& i) { return i.accessibleRole(); },
            [](Item& i, AccessibleRole v) { i.setAccessibleRole(v); },
            {"Accessibility", Variant(ikiint64_t(AccessibleRole::Automatic))},
            "What it is for a screen reader (`ui::Role::Button`): `Automatic`, the role of its kind; `None`, nothing.")
        .text<Item>(
            "accessibleName",
            &ItemProperties::accessibleName,
            [](const Item& i) { return i.accessibleName(); },
            [](Item& i, std::string v) { i.setAccessibleName(std::move(v)); },
            {"Accessibility", Variant(RawString())},
            "What a screen reader calls it (`\"Close\"` for a button with an icon alone); empty: the texts inside it.")
        .text<Item>(
            "accessibleDescription",
            &ItemProperties::accessibleDescription,
            [](const Item& i) { return i.accessibleDescription(); },
            [](Item& i, std::string v) { i.setAccessibleDescription(std::move(v)); },
            {"Accessibility", Variant(RawString())},
            "What a screen reader says after its name: what it does, more than its name says.")
        .real<Item>(
            "accessibleMinimum",
            &ItemProperties::accessibleMinimum,
            [](const Item& i) { return i.accessibleMinimum(); },
            [](Item& i, float v) { i.setAccessibleMinimum(v); },
            {"Accessibility", Variant(ikireal64_t{0})},
            "The smallest value of a slider or a progress bar, for a screen reader (with `accessibleMaximum` above it).")
        .real<Item>(
            "accessibleMaximum",
            &ItemProperties::accessibleMaximum,
            [](const Item& i) { return i.accessibleMaximum(); },
            [](Item& i, float v) { i.setAccessibleMaximum(v); },
            {"Accessibility", Variant(ikireal64_t{0})},
            "The largest value of a slider or a progress bar, for a screen reader; not above `accessibleMinimum`: no "
            "range.")
        .text<Item>(
            "state",
            &StateGroup::stateKey,
            [](const Item& i) {
                const ScriptItem* script = scriptOf(i);
                return script != nullptr ? currentState(script->reactions) : std::string();
            },
            [&module](Item& i, const std::string& v) {
                chooseState(module, {&i, &scriptOf(module, i).reactions, i.shared_from_this()}, v);
            },
            {"State", Variant(RawString())},
            "The name of its current state (`states`), empty for none. Written, the state that it has while no condition "
            "of the others holds: `card.state = \"wide\"`, `card.state = \"\"` for none.")
        .flag<Item>(
            "focused",
            &ItemProperties::activeFocus,
            [](const Item& i) { return i.hasActiveFocus(); },
            nullptr,
            {},
            "It has the keyboard focus.")
        .flag<Item>(
            "visibleFocus",
            &ItemProperties::visibleFocus,
            [](const Item& i) { return i.hasVisibleFocus(); },
            nullptr,
            {},
            "It has the keyboard focus, taken with the keyboard: a control shows where the focus is (a click does not "
            "ask for it).")
        .flag<Item>(
            "disabled",
            &ItemProperties::disabled,
            [](const Item& i) { return !i.isEffectivelyEnabled(); },
            nullptr,
            {},
            "It takes no input: it is not `enabled`, or one of the items around it is not.")
        .flag<Item>(
            "mirrored",
            &ItemProperties::mirrored,
            [](const Item& i) { return i.isMirrored(); },
            nullptr,
            {},
            "Its content goes right to left (`layoutDirection`, its own or of the items around it): a position computed "
            "by hand looks at it.")
        .flag<Item>(
            "shown",
            &ItemProperties::shown,
            [](const Item& i) { return i.isShown(); },
            nullptr,
            {},
            "It is in a window, and neither it nor an item around it is hidden: what moves by itself with a timer stops "
            "when it is not.")
        .flag<Item>(
            "hovered",
            &ItemProperties::hovered,
            [](const Item& i) { return i.isHovered(); },
            nullptr,
            {},
            "A pointer is over it (for an item that follows the hover).");
    // Read-only properties whose values are instances.
    item.property<Item>(
            "parent",
            &ItemProperties::parent,
            optional(itemType),
            [&module](NativeContext& context, Item& i) {
                return i.parent() != nullptr ? module.instanceOf(context, i.parent()->shared_from_this()) : none();
            },
            nullptr,
            {},
            "Its parent, none when it has none.")
        .property<Item>(
            "children",
            &ItemProperties::children,
            Type::list(itemType),
            [&module](NativeContext& context, Item& i) {
                std::vector<Constant> children;
                // U18: the repeaters and the conditions of the components up to date.
                settle(i);

                for (const auto& child : i.children()) {
                    children.push_back(module.instanceOf(context, child));
                }

                return context.makeList(std::move(children));
            },
            nullptr,
            {},
            "Its children, in their order (a copy: `add()` and `remove()` change them).")
        .property<Item>(
            "geometry",
            nullptr,
            classes.rect->type(),
            [&classes, &module](NativeContext& context, Item& i) {
                settle(i);

                // U14: observed through its parts.
                for (const PropertyKey* key : {static_cast<const PropertyKey*>(&ItemProperties::x),
                                               static_cast<const PropertyKey*>(&ItemProperties::y),
                                               static_cast<const PropertyKey*>(&ItemProperties::width),
                                               static_cast<const PropertyKey*>(&ItemProperties::height)}) {
                    track(module, i, *key);
                }

                return makeRect(context, classes, i.geometry());
            },
            nullptr,
            {},
            "x, y, width and height.")
        .property<Item>(
            "anchors",
            nullptr,
            classes.anchors->type(),
            [&classes](NativeContext& context, Item& i) {
                return context.makeInstance(*classes.anchors,
                                            std::make_shared<AnchorsView>(AnchorsView{i.shared_from_this()}));
            },
            nullptr,
            {"Layout"},
            "Its anchors: `item.anchors.left = other.right`, `item.anchors.fillParent()`.")
        .property<Item>(
            "layout",
            nullptr,
            classes.layoutProperties->type(),
            [&classes](NativeContext& context, Item& i) {
                return context.makeInstance(*classes.layoutProperties,
                                            std::make_shared<LayoutView>(LayoutView{i.shared_from_this()}));
            },
            nullptr,
            {"Layout"},
            "Its properties in a layout: `item.layout.fillWidth = true`.");
    const auto anchorLine = [&](const char* name, AnchorEdge edge) {
        item.property<Item>(
            name,
            nullptr,
            classes.anchorLine->type(),
            [edge, &classes](NativeContext& context, Item& i) {
                return context.makeInstance(
                    *classes.anchorLine,
                    std::make_shared<AnchorLineValue>(AnchorLineValue{AnchorLine::of(i.shared_from_this(), edge)}));
            },
            nullptr,
            {},
            "A line of the item for the anchors of another.");
        itemClass.tracking(name, PropertyTracking::Constant);
    };
    anchorLine("left", AnchorEdge::Left);
    anchorLine("horizontalCenter", AnchorEdge::HorizontalCenter);
    anchorLine("right", AnchorEdge::Right);
    anchorLine("top", AnchorEdge::Top);
    anchorLine("verticalCenter", AnchorEdge::VerticalCenter);
    anchorLine("bottom", AnchorEdge::Bottom);
    anchorLine("baseline", AnchorEdge::Baseline);

    // The methods.
    itemClass
        .method("add",
                fn({itemType}, NONE),
                [](NativeContext&, Args args) {
                    appendTo(itemData<Item>(args[0]), args[1]);
                    return none();
                },
                {"child"})
        .method("insert",
                fn({INT, itemType}, NONE),
                [](NativeContext&, Args args) {
                    Item& parent = itemData<Item>(args[0]);
                    Item* child = UiModule::itemOf(args[2]);
                    const auto index = asInt(args[1]);

                    if (index < 0 || std::size_t(index) > parent.children().size()) {
                        invalidArgument("the index " + std::to_string(index) + " is not from 0 to " +
                                        std::to_string(parent.children().size()));
                    }

                    if (!parent.insertChild(std::size_t(index), child->shared_from_this())) {
                        invalidArgument("an item cannot be a child of itself or of its descendants");
                    }

                    return none();
                },
                {"index", "child"})
        .method("remove",
                fn({itemType}, BOOL),
                [](NativeContext&, Args args) {
                    return boolean(itemData<Item>(args[0]).removeChild(*UiModule::itemOf(args[1])) != nullptr);
                },
                {"child"})
        .method("removeFromParent",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    itemData<Item>(args[0]).removeFromParent();
                    return none();
                })
        .method("resetWidth",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    itemData<Item>(args[0]).resetWidth();
                    return none();
                })
        .method("resetHeight",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    itemData<Item>(args[0]).resetHeight();
                    return none();
                })
        .method("forceActiveFocus",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    itemData<Item>(args[0]).forceActiveFocus();
                    return none();
                })
        .method("reveal",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    const Item& item = itemData<Item>(args[0]);
                    settle(item);
                    item.revealInAncestors(item.boundingRect());
                    return none();
                })
        .method("mapToItem",
                fn({optional(itemType), classes.point->type()}, classes.point->type()),
                [&classes](NativeContext& context, Args args) {
                    const Item& from = itemData<Item>(args[0]);
                    settle(from);
                    const Item* to = isNone(args[1]) ? nullptr : UiModule::itemOf(args[1]);
                    return makePoint(context, classes, from.mapToItem(to, valueOf<PointValue>(args[2]).point));
                },
                {"item", "point"})
        .method("mapFromItem",
                fn({optional(itemType), classes.point->type()}, classes.point->type()),
                [&classes](NativeContext& context, Args args) {
                    const Item& to = itemData<Item>(args[0]);
                    settle(to);
                    const Item* from = isNone(args[1]) ? nullptr : UiModule::itemOf(args[1]);
                    return makePoint(context, classes, to.mapFromItem(from, valueOf<PointValue>(args[2]).point));
                },
                {"item", "point"});
    const auto keyHandler = fn({classes.keyEvent->type()}, NONE);
    itemClass
        .method("onKeyPressed",
                fn({keyHandler}, NONE),
                [&module, keyHandler](NativeContext& context, Args args) {
                    scriptOf(module, itemData<Item>(args[0])).onKeyPressed.set(context, args[1], keyHandler);
                    return none();
                },
                {"handler"})
        .method("onKeyReleased",
                fn({keyHandler}, NONE),
                [&module, keyHandler](NativeContext& context, Args args) {
                    scriptOf(module, itemData<Item>(args[0])).onKeyReleased.set(context, args[1], keyHandler);
                    return none();
                },
                {"handler"});
    const auto menuHandler = fn({classes.contextMenuEvent->type()}, NONE);
    itemClass
        .method("onContextMenu",
                fn({menuHandler}, NONE),
                [&module, menuHandler](NativeContext& context, Args args) {
                    scriptOf(module, itemData<Item>(args[0])).onContextMenu.set(context, args[1], menuHandler);
                    return none();
                },
                {"handler"})
        .method("addAction",
                fn({classes.action->type()}, NONE),
                [&module](NativeContext& context, Args args) {
                    Item& item = itemData<Item>(args[0]);
                    item.addAction(actionOf(module.classes(), args[1]));
                    (void)scriptOf(module, item).reactions.hold(context, args[1]);
                    return none();
                },
                {"action"});
    // T79: an item keeps alive the handlers of the script it holds and the instances of its children (through the
    // items without an instance: the content of a Flickable that the script never read).
    itemClass.trace([](const void* data, core::common::Tracer& tracer) {
        const auto& self = *static_cast<const Item*>(data);
        const auto traceHandlers = [&tracer](const Item& item) {
            if (const ScriptItem* script = scriptOf(item); script != nullptr) {
                for (const auto& handler : script->handlers) {
                    tracer(handler);
                }

                tracer(script->onKeyPressed);
                tracer(script->onKeyReleased);
                tracer(script->onContextMenu);
                tracer(script->action);
                script->reactions.trace(tracer);

                if (script->slots) {
                    script->slots->trace(tracer);
                }

                if (script->rows) {
                    script->rows->trace(tracer);
                }

                tracer(script->section);
                tracer(script->sectionHeader);

                for (const auto& column : script->columns) {
                    tracer(column);
                }
            }
        };
        const auto traceChildren = [&tracer, &traceHandlers](const Item& item, const auto& recurse) -> void {
            const auto traceChild = [&](const Item& child) {
                const ScriptItem* script = scriptOf(child);

                if (script != nullptr && !script->instance.empty()) {
                    tracer(script->instance);
                }
                else {
                    traceHandlers(child);
                    recurse(child, recurse);
                }
            };

            for (const auto& child : item.children()) {
                traceChild(*child);
            }

            // U24: what a popup shows is not among its children.
            if (const auto* popup = dynamic_cast<const PopupBase*>(&item); popup != nullptr) {
                traceChild(popup->content());
            }
        };
        traceHandlers(self);
        traceChildren(self, traceChildren);
    });
    itemClass.children("ui::Item");
    itemClass.document(
        {},
        "The base of the items: an invisible container with a geometry, children, anchors, visibility, opacity and "
        "transforms. Its properties are fields (`item.width = 100.0`); every writable one is also a named argument of "
        "the constructors (`ui::Item(width: 100.0, children: [...])`).");
    itemClass.document("add", "Adds the child at the end (drawn over the others); it leaves its old parent.");
    itemClass.document("insert", "Adds the child at the index of the children.");
    itemClass.document("remove", "Removes the child (false when it is not one); it lives on while held.");
    itemClass.document("removeFromParent", "Removes the item from its parent.");
    itemClass.document("resetWidth", "Back to the implicit width.");
    itemClass.document("resetHeight", "Back to the implicit height.");
    itemClass.document("forceActiveFocus", "Takes the keyboard focus, whatever its focus policy.");
    itemClass.document("reveal",
                       "Brings the item into view: the `Flickable`s around it scroll to it, animated (the innermost "
                       "first).");
    itemClass.document("mapToItem", "A point of the item in the units of another (none: the window).");
    itemClass.document("mapFromItem", "A point of another item (none: the window) in the units of this one.");
    itemClass.document("onKeyPressed",
                       "The keys pressed while the item has the focus (`focusPolicy`, `forceActiveFocus()`); the "
                       "handler calls `e.ignore()` to let one go to the parent.");
    itemClass.document("onKeyReleased", "The keys released while the item has the focus.");
    itemClass.document(
        "onContextMenu",
        "U25: the user asks for the menu of the item (the right button, the key Menu, Shift+F10): "
        "`menu.openAt(e.x, e.y)` with a `ui::Menu` written in the item; `e.ignore()` lets the parent have it.");
    itemClass.document(
        "addAction",
        "U25: the shortcut of the action works while the item is shown and enabled (an action written in "
        "a tree is the item's around it).");
    addConstructor<Item>(module, classes, item, "An empty item.");
    classes.itemClass = std::make_shared<const ItemClass>(item);

    addShapes(ui, module, classes, item);
    addLayouts(ui, module, classes, item);
    addInputItems(ui, module, classes, item);
    addTextEdit(ui, module, classes, *classes.flickableClass);
    addImages(ui, module, classes, item);
    addPopups(ui, module, classes, item);
    addMenus(ui, module, classes, item);
}

} // namespace ikizama::gui::module
