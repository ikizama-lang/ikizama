// The items of the module ui that take the input of the user: ui::MouseArea, ui::Flickable, ui::ScrollBar.
#include "items/flickable.h"
#include "items/mousearea.h"
#include "module/classes.h"
#include "module/itemclass.h"
#include "module/itemviews.h"

#include <utility>

namespace ikizama::gui::module {

namespace {

// Of a handler without parameters.
std::vector<embed::Value> noArguments(UiModule& /*module*/)
{
    return {};
}

void addMouseArea(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item)
{
    auto& itemClass = *classes.item;
    // ui::MouseArea.
    auto& areaClass = ui.addClass("MouseArea");
    classes.mouseArea = &areaClass;
    classes.itemClasses["MouseArea"] = &areaClass;
    areaClass.base(itemClass);
    ItemClass area(ui, module, classes, areaClass, &item);
    area.flag<MouseArea>(
            "hoverEnabled",
            &ItemProperties::hoverEnabled,
            [](const MouseArea& a) { return a.hoverEnabled(); },
            [](MouseArea& a, bool v) { a.setHoverEnabled(v); },
            {"Input", Variant(ikibool_t{false})},
            "Follows the pointer over it without a press (`onEntered`, `containsMouse`).")
        .flag<MouseArea>(
            "wheelEnabled",
            &ItemProperties::wheelEnabled,
            [](const MouseArea& a) { return a.acceptsWheel(); },
            [](MouseArea& a, bool v) { a.setWheelEnabled(v); },
            {"Input", Variant(ikibool_t{false})},
            "Takes the wheel (`onWheel`).")
        .flag<MouseArea>(
            "pinchEnabled",
            &ItemProperties::pinchEnabled,
            [](const MouseArea& a) { return a.acceptsPinch(); },
            [](MouseArea& a, bool v) { a.setPinchEnabled(v); },
            {"Input", Variant(ikibool_t{false})},
            "Takes the pinch of a trackpad (`onPinch`).")
        .flag<MouseArea>(
            "preventStealing",
            &MouseAreaProperties::preventStealing,
            [](const MouseArea& a) { return a.preventStealing(); },
            [](MouseArea& a, bool v) { a.setPreventStealing(v); },
            {"Input", Variant(ikibool_t{false})},
            "A `ui::Flickable` around it never takes its presses.")
        .property<MouseArea>(
            "acceptedButtons",
            &ItemProperties::acceptedButtons,
            Type::list(classes.mouseButton->type()),
            [&classes](NativeContext& context, MouseArea& a) {
                std::vector<Constant> buttons;

                for (MouseButtons bit = 1; bit <= buttons::Forward; bit = MouseButtons(bit << 1)) {
                    if ((a.acceptedButtons() & bit) != 0) {
                        buttons.push_back(context.makeEnum(*classes.mouseButton, bit));
                    }
                }

                return context.makeList(std::move(buttons));
            },
            [](NativeContext&, MouseArea& a, const Constant& value) {
                MouseButtons buttons = buttons::None;

                for (const Constant& button : asList(value)) {
                    buttons = MouseButtons(buttons | (asInt(button) & buttons::All));
                }

                a.setAcceptedButtons(buttons);
            },
            {"Input"},
            "The buttons whose presses it takes (`[ui::MouseButton::Left]` by default).")
        .flag<MouseArea>(
            "pressed",
            &MouseAreaProperties::pressed,
            [](const MouseArea& a) { return a.isPressed(); },
            nullptr,
            {},
            "A button is held.")
        .flag<MouseArea>(
            "containsMouse",
            &MouseAreaProperties::containsMouse,
            [](const MouseArea& a) { return a.containsPointer(); },
            nullptr,
            {},
            "The pointer is over it (with the hover on, or while pressed).")
        .flag<MouseArea>(
            "dragging",
            &MouseAreaProperties::dragging,
            [](const MouseArea& a) { return a.isDragging(); },
            nullptr,
            {},
            "It drags its target.")
        .real<MouseArea>(
            "mouseX",
            &MouseAreaProperties::mouseX,
            [](const MouseArea& a) { return a.pointerPosition().x; },
            nullptr,
            {},
            "Where the pointer was last.")
        .real<MouseArea>(
            "mouseY",
            &MouseAreaProperties::mouseY,
            [](const MouseArea& a) { return a.pointerPosition().y; },
            nullptr,
            {},
            "Where the pointer was last.")
        .property<MouseArea>(
            "drag",
            nullptr,
            classes.drag->type(),
            [&classes](NativeContext& context, MouseArea& a) {
                return context.makeInstance(
                    *classes.drag,
                    std::make_shared<DragView>(DragView{std::static_pointer_cast<MouseArea>(a.shared_from_this())}));
            },
            nullptr,
            {"Input"},
            "What it drags: `area.drag.target = card`.");
    const auto pointerHandler = fn({classes.pointerEvent->type()}, NONE);
    const auto simpleHandler = fn({}, NONE);
    const auto pointerArguments = [&classes](UiModule& m, const PointerEvent& event) {
        return std::vector<embed::Value>{
            m.vm()->newInstance(*classes.pointerEvent, std::make_shared<PointerEventValue>(PointerEventValue{event}))};
    };
    addHandler(areaClass,
               module,
               "onPressed",
               &MouseArea::pressed,
               pointerHandler,
               pointerArguments,
               "A button of `acceptedButtons` pressed in the area.");
    addHandler(areaClass, module, "onReleased", &MouseArea::released, pointerHandler, pointerArguments, "The release.");
    areaClass.method("click", fn({}, NONE), [](NativeContext&, Args args) {
        itemData<MouseArea>(args[0]).click();
        return none();
    });
    areaClass.document(
        "click",
        "Clicks it from the program, at its center (its `onClicked` runs), as a control does for the key "
        "Space; nothing when it is disabled.");
    addHandler(areaClass,
               module,
               "onClicked",
               &MouseArea::clicked,
               pointerHandler,
               pointerArguments,
               "A press and a release in the area without a drag (`fun (_e) { ... }` when the event is not used).");
    addHandler(areaClass,
               module,
               "onDoubleClicked",
               &MouseArea::doubleClicked,
               pointerHandler,
               pointerArguments,
               "The second click of a double click (after its `onClicked`).");
    addHandler(areaClass,
               module,
               "onPositionChanged",
               &MouseArea::positionChanged,
               pointerHandler,
               pointerArguments,
               "The pointer moved while pressed, or over the area with the hover on.");
    addHandler(areaClass, module, "onEntered", &MouseArea::entered, simpleHandler, noArguments, "The pointer entered.");
    addHandler(areaClass, module, "onExited", &MouseArea::exited, simpleHandler, noArguments, "The pointer left.");
    addHandler(areaClass,
               module,
               "onCanceled",
               &MouseArea::canceled,
               simpleHandler,
               noArguments,
               "The press was taken away (a `ui::Flickable` started to scroll): no click.");
    addHandler(areaClass, module, "onDragStarted", &MouseArea::dragStarted, simpleHandler, noArguments, "");
    addHandler(areaClass, module, "onDragFinished", &MouseArea::dragFinished, simpleHandler, noArguments, "");
    addHandler(
        areaClass,
        module,
        "onWheel",
        &MouseArea::wheelMoved,
        fn({classes.wheelEvent->type()}, NONE),
        [&classes](UiModule& m, const WheelEvent& event) {
            return std::vector<embed::Value>{
                m.vm()->newInstance(*classes.wheelEvent, std::make_shared<WheelEventValue>(WheelEventValue{event}))};
        },
        "The wheel turned over the area (with `wheelEnabled`).");
    addHandler(
        areaClass,
        module,
        "onPinch",
        &MouseArea::pinched,
        fn({classes.pinchEvent->type()}, NONE),
        [&classes](UiModule& m, const PinchEvent& event) {
            return std::vector<embed::Value>{
                m.vm()->newInstance(*classes.pinchEvent, std::make_shared<PinchEventValue>(PinchEventValue{event}))};
        },
        "A pinch of a trackpad over the area (with `pinchEnabled`).");
    areaClass.document({},
                       "An invisible area that takes the presses of the mouse (or of a finger or a pen): clicks, "
                       "double clicks, hover, wheel, pinch, a cursor, and drags an item.");
    addConstructor<MouseArea>(module, classes, area, "A mouse area.");
    // U25: the base of the items of the menus, declared with the popups.
    classes.mouseAreaClass = std::make_shared<const ItemClass>(area);
}

void addFlickable(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item)
{
    auto& itemClass = *classes.item;
    // ui::Flickable.
    auto& flickableClass = ui.addClass("Flickable");
    classes.flickable = &flickableClass;
    classes.itemClasses["Flickable"] = &flickableClass;
    flickableClass.base(itemClass);
    const auto simpleHandler = fn({}, NONE);
    ItemClass flickable(ui, module, classes, flickableClass, &item);
    flickable
        .real<Flickable>(
            "contentWidth",
            &FlickableProperties::contentWidth,
            [](const Flickable& f) {
                settle(f);
                return f.contentWidth();
            },
            [](Flickable& f, float v) { f.setContentWidth(v); },
            {"Geometry", std::nullopt, 0.0},
            "The width of the content: set, else the extent of its children.")
        .real<Flickable>(
            "contentHeight",
            &FlickableProperties::contentHeight,
            [](const Flickable& f) {
                settle(f);
                return f.contentHeight();
            },
            [](Flickable& f, float v) { f.setContentHeight(v); },
            {"Geometry", std::nullopt, 0.0},
            "The height of the content: set, else the extent of its children.")
        .real<Flickable>(
            "contentX",
            &FlickableProperties::contentX,
            [](const Flickable& f) { return f.contentX(); },
            [](Flickable& f, float v) { f.setContentPosition({v, f.contentY()}); },
            {"Geometry", Variant(ikireal64_t{0})},
            "Where the view is in the content (set: moves it at once).")
        .real<Flickable>(
            "contentY",
            &FlickableProperties::contentY,
            [](const Flickable& f) { return f.contentY(); },
            [](Flickable& f, float v) { f.setContentPosition({f.contentX(), v}); },
            {"Geometry", Variant(ikireal64_t{0})},
            "Where the view is in the content (set: moves it at once).")
        .choice<Flickable, FlickDirection>(
            "direction",
            &FlickableProperties::direction,
            *classes.flickDirection,
            [](const Flickable& f) { return f.direction(); },
            [](Flickable& f, FlickDirection v) { f.setDirection(v); },
            {"Input", Variant(ikiint64_t(FlickDirection::Auto))},
            "The axes along which it scrolls.")
        .choice<Flickable, BoundsBehavior>(
            "boundsBehavior",
            &FlickableProperties::boundsBehavior,
            *classes.boundsBehavior,
            [](const Flickable& f) { return f.boundsBehavior(); },
            [](Flickable& f, BoundsBehavior v) { f.setBoundsBehavior(v); },
            {"Input", Variant(ikiint64_t(BoundsBehavior::DragAndOvershootBounds))},
            "Whether the content goes past its edges.")
        .flag<Flickable>(
            "interactive",
            &FlickableProperties::interactive,
            [](const Flickable& f) { return f.isInteractive(); },
            [](Flickable& f, bool v) { f.setInteractive(v); },
            {"Input", Variant(ikibool_t{true})},
            "Dragged and flicked by the pointer (the wheel and the program scroll anyway).")
        .real<Flickable>(
            "maximumFlickVelocity",
            &FlickableProperties::maximumFlickVelocity,
            [](const Flickable& f) { return f.maximumFlickVelocity(); },
            [](Flickable& f, float v) { f.setMaximumFlickVelocity(std::max(v, 0.0f)); },
            {"Input", std::nullopt, 0.0},
            "Logical units per second.")
        .real<Flickable>(
            "wheelStep",
            &FlickableProperties::wheelStep,
            [](const Flickable& f) { return f.wheelStep(); },
            [](Flickable& f, float v) { f.setWheelStep(std::max(v, 0.0f)); },
            {"Input", std::nullopt, 0.0},
            "How far a step of the wheel scrolls.")
        .real<Flickable>(
            "scrollPadding",
            &FlickableProperties::scrollPadding,
            [](const Flickable& f) { return f.scrollPadding(); },
            [](Flickable& f, float v) { f.setScrollPadding(std::max(v, 0.0f)); },
            {"Input", Variant(ikireal64_t{0}), 0.0},
            "The room at the edges of the view that something over it covers (the arrows of a tab bar): what is "
            "brought into view is placed inside it.")
        .flag<Flickable>(
            "dragging",
            &FlickableProperties::dragging,
            [](const Flickable& f) { return f.isDragging(); },
            nullptr,
            {},
            "")
        .flag<Flickable>(
            "flicking",
            &FlickableProperties::flicking,
            [](const Flickable& f) { return f.isFlicking(); },
            nullptr,
            {},
            "A motion runs (a flick, a spring back, an animated scroll).")
        .flag<Flickable>(
            "moving",
            &FlickableProperties::moving,
            [](const Flickable& f) { return f.isMoving(); },
            nullptr,
            {},
            "Dragged or flicking.")
        .property<Flickable>(
            "contentItem",
            nullptr,
            itemClass.type(),
            [&module](NativeContext& context, Flickable& f) {
                return module.instanceOf(context, f.contentItemPointer());
            },
            nullptr,
            {},
            "The parent of the content (`add()` puts the children there).");
    flickableClass
        .method("scrollTo",
                fn({REAL, REAL}, NONE),
                [](NativeContext&, Args args) {
                    itemData<Flickable>(args[0]).scrollTo({asFinite(args[1], "x"), asFinite(args[2], "y")});
                    return none();
                },
                {"x", "y"})
        .method("scrollBy",
                fn({REAL, REAL}, NONE),
                [](NativeContext&, Args args) {
                    itemData<Flickable>(args[0]).scrollBy(
                        {asFinite(args[1], "the distance"), asFinite(args[2], "the distance")});
                    return none();
                },
                {"dx", "dy"})
        .method("flick",
                fn({REAL, REAL}, NONE),
                [](NativeContext&, Args args) {
                    itemData<Flickable>(args[0]).flick(
                        {asFinite(args[1], "the velocity"), asFinite(args[2], "the velocity")});
                    return none();
                },
                {"velocityX", "velocityY"})
        .method("stop",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    itemData<Flickable>(args[0]).stop();
                    return none();
                })
        .method("resetContentSize", fn({}, NONE), [](NativeContext&, Args args) {
            auto& f = itemData<Flickable>(args[0]);
            f.resetContentWidth();
            f.resetContentHeight();
            return none();
        });
    addHandler(flickableClass,
               module,
               "onContentMoved",
               &Flickable::contentMoved,
               simpleHandler,
               noArguments,
               "contentX or contentY changed.");
    addHandler(flickableClass,
               module,
               "onContentResized",
               &Flickable::contentResized,
               simpleHandler,
               noArguments,
               "The size of the content or of the view changed.");
    addHandler(flickableClass,
               module,
               "onMovingChanged",
               &Flickable::movingChanged,
               simpleHandler,
               noArguments,
               "`moving` changed.");
    // U18: the objects written in it in a component.
    flickableClass.tracking("contentItem", PropertyTracking::Constant);
    flickableClass.container("contentItem");
    flickableClass.document("scrollTo",
                            "Scrolls to the position (inside the bounds), animated; at once when the user asks for "
                            "less motion (`ui::appearance().reducedMotion`).");
    flickableClass.document("scrollBy",
                            "Scrolls by the distance from where the view is going (a scroll that runs goes on from its "
                            "end), as `scrollTo()`.");
    flickableClass.document("flick", "Starts a flick at the velocity (logical units per second).");
    flickableClass.document("stop", "Stops the motions where they are.");
    flickableClass.document("resetContentSize", "The size of the content follows its children again.");
    flickableClass.document({},
                            "A view on a content larger than itself, scrolled by dragging (with inertia and elastic "
                            "edges), by the wheel and by the program. Its children go into `contentItem`; it clips "
                            "them.");
    addConstructor<Flickable>(module, classes, flickable, "A flickable.");

    classes.flickableClass = std::make_shared<const ItemClass>(flickable);
}

void addScrollBar(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item)
{
    auto& itemClass = *classes.item;
    // ui::ScrollBar.
    auto& barClass = ui.addClass("ScrollBar");
    classes.scrollBar = &barClass;
    classes.itemClasses["ScrollBar"] = &barClass;
    barClass.base(itemClass);
    ItemClass bar(ui, module, classes, barClass, &item);
    bar.property<ScrollBar>(
           "flickable",
           &ScrollBarProperties::flickable,
           optional(classes.flickable->type()),
           [&module](NativeContext& context, ScrollBar& b) {
               const auto target = b.flickable();
               return target ? module.instanceOf(context, target) : none();
           },
           [](NativeContext&, ScrollBar& b, const Constant& value) {
               Item* target = isNone(value) ? nullptr : UiModule::itemOf(value);
               b.setFlickable(target != nullptr ? std::static_pointer_cast<Flickable>(target->shared_from_this())
                                                : std::shared_ptr<Flickable>());
           },
           {"Input"},
           "The `ui::Flickable` it follows and scrolls.")
        .choice<ScrollBar, Orientation>(
            "orientation",
            &ScrollBarProperties::orientation,
            *classes.orientation,
            [](const ScrollBar& b) { return b.orientation(); },
            [](ScrollBar& b, Orientation v) { b.setOrientation(v); },
            {"Appearance", Variant(ikiint64_t(Orientation::Vertical))},
            "")
        .flag<ScrollBar>(
            "dragging",
            &ScrollBarProperties::dragging,
            [](const ScrollBar& b) { return b.isDragging(); },
            nullptr,
            {},
            "");
    barClass.document({},
                      "A scroll bar that follows a `ui::Flickable`: its thumb can be dragged, a click on its track "
                      "scrolls a page; visible only while the flickable can scroll.");
    bar.color<ScrollBar>(
        "color",
        &ScrollBarProperties::color,
        classes,
        [](const ScrollBar& b) { return b.color(); },
        [](ScrollBar& b, const Color& v) { b.setColor(v); },
        {"Appearance"},
        "The color of the thumb (black by default), drawn fainter at rest; the track under the pointer is fainter "
        "still.");
    addConstructor<ScrollBar>(module, classes, bar, "A scroll bar.");
}

} // namespace

void addInputItems(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item)
{
    addMouseArea(ui, module, classes, item);
    addFlickable(ui, module, classes, item);
    addScrollBar(ui, module, classes, item);
}

} // namespace ikizama::gui::module
