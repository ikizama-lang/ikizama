// The events given to the handlers of the items of the module ui.
#include "items/keynames.h"
#include "items/text.h"
#include "module/classes.h"

namespace ikizama::gui::module {

namespace {

// The modifier keys of an event, as properties of its class.
template <typename V>
void addModifiers(NativeClass& klass)
{
    const auto modifier = [&klass](const char* name, Modifiers bit, const char* documentation) {
        klass.property(
            name,
            BOOL,
            [bit](NativeContext&, Args args) { return boolean((valueOf<V>(args[0]).event.modifiers & bit) != 0); },
            {},
            documentation);
    };
    modifier("shift", modifiers::Shift, "Shift was held.");
    modifier("control", modifiers::Control, "Control was held.");
    modifier("alt", modifiers::Alt, "Alt (Option on macOS) was held.");
    modifier("meta", modifiers::Super, "The Windows key (Command on macOS) was held.");
}

template <typename V, typename Get>
void eventReal(NativeClass& klass, const char* name, Get get, const char* documentation)
{
    klass.property(
        name,
        REAL,
        [get](NativeContext&, Args args) { return module::real(double(get(valueOf<V>(args[0]).event))); },
        {},
        documentation);
}

} // namespace

void addEvents(NativeModule& ui, UiModule::Classes& classes)
{
    auto& pointer = ui.addClass("PointerEvent");
    classes.pointerEvent = &pointer;
    eventReal<PointerEventValue>(pointer, "x", [](const PointerEvent& e) { return e.position.x; }, "In the item.");
    eventReal<PointerEventValue>(pointer, "y", [](const PointerEvent& e) { return e.position.y; }, "In the item.");
    eventReal<PointerEventValue>(
        pointer, "sceneX", [](const PointerEvent& e) { return e.scenePosition.x; }, "In the window.");
    eventReal<PointerEventValue>(
        pointer, "sceneY", [](const PointerEvent& e) { return e.scenePosition.y; }, "In the window.");
    pointer
        .property(
            "button",
            classes.mouseButton->type(),
            [&classes](NativeContext& context, Args args) {
                return context.makeEnum(*classes.mouseButton, valueOf<PointerEventValue>(args[0]).event.button);
            },
            {},
            "The button pressed or released (`None` for a move).")
        .property(
            "clicks",
            INT,
            [](NativeContext&, Args args) { return integer(valueOf<PointerEventValue>(args[0]).event.clicks); },
            {},
            "The presses in a row: 2 for the second press of a double click.");
    addModifiers<PointerEventValue>(pointer);
    pointer.document({}, "A press, a release, a click or a move of a pointer (mouse, finger, pen).");

    auto& wheel = ui.addClass("WheelEvent");
    classes.wheelEvent = &wheel;
    eventReal<WheelEventValue>(wheel, "x", [](const WheelEvent& e) { return e.position.x; }, "In the item.");
    eventReal<WheelEventValue>(wheel, "y", [](const WheelEvent& e) { return e.position.y; }, "In the item.");
    eventReal<WheelEventValue>(
        wheel, "deltaX", [](const WheelEvent& e) { return e.delta.x; }, "Steps of the wheel to the right.");
    eventReal<WheelEventValue>(
        wheel, "deltaY", [](const WheelEvent& e) { return e.delta.y; }, "Steps of the wheel away from the user (up).");
    wheel.property(
        "precise",
        BOOL,
        [](NativeContext&, Args args) { return boolean(valueOf<WheelEventValue>(args[0]).event.precise); },
        {},
        "A trackpad or a smooth wheel (fractional steps).");
    addModifiers<WheelEventValue>(wheel);
    wheel.document({}, "A turn of the wheel of the mouse, or a scroll on a trackpad.");

    auto& pinch = ui.addClass("PinchEvent");
    classes.pinchEvent = &pinch;
    eventReal<PinchEventValue>(
        pinch, "scale", [](const PinchEvent& e) { return e.scale; }, "The change since the last.");
    eventReal<PinchEventValue>(pinch, "x", [](const PinchEvent& e) { return e.position.x; }, "In the item.");
    eventReal<PinchEventValue>(pinch, "y", [](const PinchEvent& e) { return e.position.y; }, "In the item.");
    pinch.document({}, "A pinch of a trackpad: `scale` above 1 zooms in.");

    auto& key = ui.addClass("KeyEvent");
    classes.keyEvent = &key;
    key.property(
           "key",
           INT,
           [](NativeContext&, Args args) { return integer(valueOf<KeyEventValue>(args[0]).event.key); },
           {},
           "The key, in the layout of the keyboard: a constant of `ui::Key`, or `ui::Key::of(\"a\")`.")
        .property(
            "scancode",
            INT,
            [](NativeContext&, Args args) { return integer(valueOf<KeyEventValue>(args[0]).event.scancode); },
            {},
            "The physical key, whatever the layout.")
        .property(
            "repeat",
            BOOL,
            [](NativeContext&, Args args) { return boolean(valueOf<KeyEventValue>(args[0]).event.repeat); },
            {},
            "Repeated by the system while the key is held.")
        .property(
            "accepted",
            BOOL,
            [](NativeContext&, Args args) { return boolean(valueOf<KeyEventValue>(args[0]).accepted); },
            {},
            "The handler takes the key (true unless it called `ignore()`).")
        .method("ignore", fn({}, NONE), [](NativeContext&, Args args) {
            valueOf<KeyEventValue>(args[0]).accepted = false;
            return none();
        });
    addModifiers<KeyEventValue>(key);
    key.document({}, "A key pressed or released while the item has the keyboard focus.");
    key.document("ignore", "Lets the key go to the parent of the item.");

    // U25: ui::ContextMenuEvent.
    auto& menu = ui.addClass("ContextMenuEvent");
    classes.contextMenuEvent = &menu;
    eventReal<ContextMenuEventValue>(
        menu, "x", [](const ContextMenuEvent& e) { return e.position.x; }, "Where, in the units of the item.");
    eventReal<ContextMenuEventValue>(
        menu, "y", [](const ContextMenuEvent& e) { return e.position.y; }, "Where, in the units of the item.");
    eventReal<ContextMenuEventValue>(
        menu, "sceneX", [](const ContextMenuEvent& e) { return e.scenePosition.x; }, "Where, in the window.");
    eventReal<ContextMenuEventValue>(
        menu, "sceneY", [](const ContextMenuEvent& e) { return e.scenePosition.y; }, "Where, in the window.");
    menu.property(
            "keyboard",
            BOOL,
            [](NativeContext&, Args args) { return boolean(valueOf<ContextMenuEventValue>(args[0]).event.keyboard); },
            {},
            "Asked with the keys (the key Menu, Shift+F10): at the item with the focus, in its middle.")
        .method("ignore", fn({}, NONE), [](NativeContext&, Args args) {
            valueOf<ContextMenuEventValue>(args[0]).accepted = false;
            return none();
        });
    addModifiers<ContextMenuEventValue>(menu);
    menu.document(
        {},
        "The user asks for the menu of an item: a press of the right button that nothing took, the key Menu or "
        "Shift+F10.");
    menu.document("ignore", "Lets the request go to the parent of the item.");

    // ui::Key: the codes of the keys that have no character.
    auto& keys = ui.addClass("Key");
    classes.key = &keys;

    for (const auto& [name, code] : NamedKeys) {
        keys.constant(name, Variant(ikiint64_t(code)));
    }

    for (int index = 1; index <= 12; ++index) {
        keys.constant("F" + std::to_string(index), Variant(ikiint64_t(keys::F1 + Key(index - 1))));
    }

    keys.staticFunction("of",
                        fn({STRING}, INT),
                        [](NativeContext&, Args args) {
                            // The first character, lower case for the letters of ASCII (the codes of SDL).
                            const auto& text = asString(args[0]);

                            if (text.empty()) {
                                invalidArgument("ui::Key::of() takes a character");
                            }

                            const auto first = static_cast<unsigned char>(text[0]);
                            std::uint32_t code = first;
                            std::size_t length = 1;

                            if (first >= 0xf0) {
                                code = first & 0x07;
                                length = 4;
                            }
                            else if (first >= 0xe0) {
                                code = first & 0x0f;
                                length = 3;
                            }
                            else if (first >= 0xc0) {
                                code = first & 0x1f;
                                length = 2;
                            }

                            for (std::size_t index = 1; index < length && index < text.size(); ++index) {
                                code = (code << 6) | (static_cast<unsigned char>(text[index]) & 0x3f);
                            }

                            if (code >= 'A' && code <= 'Z') {
                                code += 'a' - 'A';
                            }

                            return integer(code);
                        },
                        {"character"});
    keys.pure();
    keys.document({},
                  "The codes of the keys (`ui::KeyEvent::key`): constants for the keys without a character, "
                  "`ui::Key::of(\"a\")` for the others.");
}

} // namespace ikizama::gui::module
