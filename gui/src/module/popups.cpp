// U24: ui::PopupBase, ui::Popup and ui::Overlay (docs/windows.md), the items of items/popup.h.
#include "items/popup.h"
#include "module/itemclass.h"

#include <cmath>

namespace ikizama::gui::module {

void addPopups(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item)
{
    const auto handler = fn({}, NONE);
    const auto noArguments = [](UiModule&) {
        return std::vector<embed::Value>{};
    };

    classes.popupSide = &ui.addEnum("PopupSide", {"Below", "Above", "Before", "After"});
    ui.document(
        "PopupSide",
        "Where a `ui::Popup` opens around its item; `Before` is the left, the right when mirrored. It goes on the "
        "other side when there is no room.");
    classes.popupPlace = &ui.addEnum("PopupPlace", {"Automatic", "InWindow", "OwnWindow"});
    ui.document(
        "PopupPlace",
        "`Automatic`: a `ui::Popup` is in the window when it fits there, else in a window of its own, which goes out "
        "of the edges of the first.");

    // ui::PopupBase.
    auto& baseClass = ui.addClass("PopupBase");
    baseClass.base(*classes.item);
    ItemClass base(ui, module, classes, baseClass, &item);
    base.flag<PopupBase>(
            "opened",
            &PopupProperties::opened,
            [](const PopupBase& p) { return p.isOpened(); },
            [](PopupBase& p, bool v) { p.setOpened(v); },
            {"State", Variant(ikibool_t{false})},
            "It is shown. The user closes it too (Escape, a press outside): a binding given to it stays, and `onClosed` "
            "tells.")
        .flag<PopupBase>(
            "takesFocus",
            &PopupProperties::takesFocus,
            [](const PopupBase& p) { return p.takesFocus(); },
            [](PopupBase& p, bool v) { p.setTakesFocus(v); },
            {"Input", Variant(ikibool_t{true})},
            "The keys go to what is in it while it is open: its first item in the chain of Tab has the focus, which goes "
            "back where it was when it closes.")
        .flag<PopupBase>(
            "closeOnEscape",
            &PopupProperties::closeOnEscape,
            [](const PopupBase& p) { return p.closesOnEscape(); },
            [](PopupBase& p, bool v) { p.setClosesOnEscape(v); },
            {"Input", Variant(ikibool_t{true})},
            "Escape closes it, when nothing in it takes the key.")
        .flag<PopupBase>(
            "closeOnPressOutside",
            &PopupProperties::closeOnPressOutside,
            [](const PopupBase& p) { return p.closesOnPressOutside(); },
            [](PopupBase& p, bool v) { p.setClosesOnPressOutside(v); },
            {"Input", Variant(ikibool_t{true})},
            "A press outside of it closes it.")
        .property<PopupBase>(
            "content",
            nullptr,
            classes.item->type(),
            [&module](NativeContext& context, PopupBase& p) { return module.instanceOf(context, p.contentPointer()); },
            nullptr,
            {},
            "The parent of what it shows (`add()` puts the children there), in a window only while it is open.");
    baseClass.tracking("content", PropertyTracking::Constant).container("content");
    baseClass
        .method("open",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    auto& popup = itemData<PopupBase>(args[0]);
                    popup.propertyWritten(PopupProperties::opened);
                    popup.setOpened(true);
                    return none();
                })
        .method("close", fn({}, NONE), [](NativeContext&, Args args) {
            auto& popup = itemData<PopupBase>(args[0]);
            popup.propertyWritten(PopupProperties::opened);
            popup.setOpened(false);
            return none();
        });
    baseClass.document("open", "Shows it (`opened = true`).");
    baseClass.document("close", "Closes it (`opened = false`).");
    addHandler(baseClass,
               module,
               "onOpened",
               &PopupBase::opened,
               handler,
               noArguments,
               "It opened: what is in it is in its place and has the focus.");
    addHandler(
        baseClass, module, "onClosed", &PopupBase::closed, handler, noArguments, "It closed, whoever closed it.");
    addHandler(baseClass,
               module,
               "onDismissed",
               &PopupBase::dismissed,
               handler,
               noArguments,
               "The user closed it without choosing (Escape, a press outside), before `onClosed`.");
    baseClass.document({},
                       "The base of `ui::Popup` and `ui::Overlay`: an item that takes no room where it is written and "
                       "shows its content over the others while it is `opened`.");

    // ui::Popup.
    auto& popupClass = ui.addClass("Popup");
    classes.popup = &popupClass;
    classes.itemClasses["Popup"] = &popupClass;
    popupClass.base(baseClass);
    ItemClass popup(ui, module, classes, popupClass, &base);
    popup
        .property<PopupItem>(
            "anchorItem",
            &PopupProperties::anchor,
            optional(classes.item->type()),
            [&module](NativeContext& context, PopupItem& p) {
                const auto anchor = p.anchorItem();
                return anchor != nullptr ? module.instanceOf(context, anchor) : none();
            },
            [](NativeContext&, PopupItem& p, const Constant& value) {
                Item* anchor = isNone(value) ? nullptr : UiModule::itemOf(value);
                p.setAnchorItem(anchor != nullptr ? anchor->shared_from_this() : nullptr);
            },
            {"Layout"},
            "The item it opens next to; none (the default): its parent.")
        .choice<PopupItem, PopupSide>(
            "side",
            &PopupProperties::side,
            *classes.popupSide,
            [](const PopupItem& p) { return p.side(); },
            [](PopupItem& p, PopupSide v) { p.setSide(v); },
            {"Layout", Variant(ikiint64_t(PopupSide::Below))},
            "The side of its item where it goes, when there is room.")
        .property<PopupItem>(
            "placedSide",
            &PopupProperties::placedSide,
            classes.popupSide->type(),
            [&classes](NativeContext& context, PopupItem& p) {
                return context.makeEnum(*classes.popupSide, ikiint64_t(p.placedSide()));
            },
            nullptr,
            {},
            "The side where it went the last time.")
        .choice<PopupItem, Alignment>(
            "alignment",
            &PopupProperties::alignment,
            *classes.alignment,
            [](const PopupItem& p) { return p.alignment(); },
            [](PopupItem& p, Alignment v) { p.setAlignment(v); },
            {"Layout", Variant(ikiint64_t(Alignment::Start))},
            "Along that side: with the start, the center or the end of its item.")
        .real<PopupItem>(
            "gap",
            &PopupProperties::gap,
            [](const PopupItem& p) { return p.gap(); },
            [](PopupItem& p, float v) { p.setGap(v); },
            {"Layout", Variant(ikireal64_t{4})},
            "The space between its item and it.")
        .flag<PopupItem>(
            "matchWidth",
            &PopupProperties::matchWidth,
            [](const PopupItem& p) { return p.matchesWidth(); },
            [](PopupItem& p, bool v) { p.setMatchesWidth(v); },
            {"Layout", Variant(ikibool_t{false})},
            "It is at least as wide as its item (a drop-down list).")
        .choice<PopupItem, PopupPlace>(
            "placement",
            &PopupProperties::placement,
            *classes.popupPlace,
            [](const PopupItem& p) { return p.placement(); },
            [](PopupItem& p, PopupPlace v) { p.setPlacement(v); },
            {"Layout", Variant(ikiint64_t(PopupPlace::Automatic))},
            "In the window of its item, or in one of its own.")
        .property<PopupItem>(
            "hoverDelay",
            &PopupProperties::hoverDelay,
            optional(INT),
            [](NativeContext&, PopupItem& p) {
                return p.isTooltip() ? integer(std::llround(p.hoverDelay() * 1000)) : none();
            },
            [](NativeContext&, PopupItem& p, const Constant& value) {
                if (!isNone(value) && asInt(value) < 0) {
                    invalidArgument("a delay is 0 or more milliseconds, not " + std::to_string(asInt(value)));
                }

                p.setHoverDelay(isNone(value) ? -1.0 : double(asInt(value)) / 1000.0);
            },
            {"Input"},
            "It is a tooltip: it opens when the pointer stays on its item, or Tab reaches it, for these milliseconds, and "
            "closes when it leaves, at a press or a key; it takes no input. None (the default): it is not one.");
    popupClass.method("openAt",
                      fn({REAL, REAL}, NONE),
                      [](NativeContext&, Args args) {
                          auto& p = itemData<PopupItem>(args[0]);
                          p.propertyWritten(PopupProperties::opened);
                          p.openAt({asFinite(args[1], "x"), asFinite(args[2], "y")});
                          return none();
                      },
                      {"x", "y"});
    popupClass.document(
        "openAt", "Shows it next to a point of its item (in the units of the item), as a menu where the pointer is.");
    popupClass.document(
        {},
        "What opens next to an item, over the others: a list, a menu, a tooltip. What is written in it fills "
        "it, and it is as large as that needs, or as its `width` and `height`; it goes out of the window "
        "when it does not fit (`placement`).");
    addConstructor<PopupItem>(module, classes, popup, "A popup, closed.");
    // U25: the base of ui::Menu.
    classes.popupClass = std::make_shared<const ItemClass>(popup);

    // ui::Overlay.
    auto& overlayClass = ui.addClass("Overlay");
    classes.overlay = &overlayClass;
    classes.itemClasses["Overlay"] = &overlayClass;
    overlayClass.base(baseClass);
    ItemClass overlay(ui, module, classes, overlayClass, &base);
    overlay
        .color<OverlayItem>(
            "scrimColor",
            &PopupProperties::scrimColor,
            classes,
            [](const OverlayItem& o) { return o.scrim(); },
            [](OverlayItem& o, const Color& c) { o.setScrim(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "Drawn over the window, under its content (a black that lets the window through).")
        .property<OverlayItem>(
            "exitTime",
            &PopupProperties::exitTime,
            INT,
            [](NativeContext&, OverlayItem& o) { return integer(std::llround(o.exitTime() * 1000)); },
            [](NativeContext&, OverlayItem& o, const Constant& value) { o.setExitTime(double(asInt(value)) / 1000.0); },
            {"Appearance", Variant(ikiint64_t{0}), 0.0},
            "How long its content stays, without input, once it is closed, in milliseconds: the time of the animation that "
            "takes it away (none when the user asks for less motion).");
    overlayClass.document(
        {},
        "Covers the window while it is open: nothing under it can be used. What is written in it is placed "
        "in the window with its anchors; a press where there is nothing is outside. The base of the "
        "dialogs and of the drawers.");
    addConstructor<OverlayItem>(module, classes, overlay, "An overlay, closed.");
}

} // namespace ikizama::gui::module
