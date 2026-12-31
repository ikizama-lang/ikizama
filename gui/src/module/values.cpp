// U10: the values and the enums of the module ui: ui::Color, ui::Point, ui::Size, ui::Rect, ui::Font, ui::Shadow. Values
// are immutable instances of classes of the host (a change makes another value), compared by their content and printed
// as text.
#include "items/treedump.h"
#include "module/classes.h"
#include "render/colormath.h"

#include <ikizama/core/common/containerobjects.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ikizama::gui::module {

namespace {

float clamp01(double value)
{
    return float(std::clamp(value, 0.0, 1.0));
}

Color fromBytes(std::int64_t red, std::int64_t green, std::int64_t blue, double alpha)
{
    const auto channel = [](std::int64_t value) {
        if (value < 0 || value > 255) {
            invalidArgument("a channel of a color is from 0 to 255, not " + std::to_string(value));
        }

        return float(value) / 255.0f;
    };
    return {channel(red), channel(green), channel(blue), clamp01(alpha)};
}

std::string pointText(Point point)
{
    return "(" + formatNumber(point.x) + ", " + formatNumber(point.y) + ")";
}

// A value class: immutable data, `equals` and `toString` (equatable, printable).
template <typename T, typename Equal, typename Text>
void valueClass(NativeClass& klass, Equal equal, Text text)
{
    klass
        .method("equals",
                fn({klass.type()}, BOOL),
                [equal](NativeContext&, Args args) { return boolean(equal(valueOf<T>(args[0]), valueOf<T>(args[1]))); })
        .method("toString", fn({}, STRING), [text](NativeContext& context, Args args) {
            return context.makeString(text(valueOf<T>(args[0])));
        });
    klass.implements(TypeConstraint::Equatable).implements(TypeConstraint::Printable);
    // Its methods, declared before or after, read nothing that changes.
    klass.immutable();
}

template <typename T, typename Get>
void realProperty(NativeClass& klass, const char* name, Get get, const char* documentation)
{
    klass.property(
        name, REAL, [get](NativeContext&, Args args) { return real(get(valueOf<T>(args[0]))); }, {}, documentation);
}

} // namespace

float asFinite(const Constant& c, const char* what)
{
    const double value = asReal(c);

    if (!std::isfinite(value)) {
        invalidArgument(std::string(what) + " must be a finite number");
    }

    return float(value);
}

const std::vector<Constant>& asList(const Constant& c)
{
    return static_cast<const ::ikizama::core::common::ListObject*>(c.p.data.as.ikiObject)->items();
}

void invalidArgument(const std::string& message)
{
    throw NativeError("E0505", message);
}

std::string colorText(const Color& color)
{
    return formatColor(color);
}

Constant makeColor(NativeContext& context, const UiModule::Classes& classes, const Color& color)
{
    return context.makeInstance(*classes.color, std::make_shared<ColorValue>(ColorValue{color}));
}

const Color& colorOf(const Constant& value)
{
    return valueOf<ColorValue>(value).color;
}

Constant makePoint(NativeContext& context, const UiModule::Classes& classes, Point point)
{
    return context.makeInstance(*classes.point, std::make_shared<PointValue>(PointValue{point}));
}

Constant makeRect(NativeContext& context, const UiModule::Classes& classes, const Rect& rect)
{
    return context.makeInstance(*classes.rect, std::make_shared<RectValue>(RectValue{rect}));
}

void addEnums(NativeModule& ui, UiModule::Classes& classes)
{
    classes.alignment = &ui.addEnum("Alignment", {"Auto", "Start", "Center", "End"});
    ui.document("Alignment",
                "Where an item goes in the space a positioner or a layout gives it: `Start` is the left (the right "
                "when mirrored) or the top; `Auto` the default of the container.");
    classes.textAlign = &ui.addEnum("TextAlign", {"Start", "End", "Left", "Right", "Center", "Justify"});
    ui.document("TextAlign",
                "How the lines of a text are aligned in its width (`Start`: the side its paragraph starts).");
    classes.verticalAlign = &ui.addEnum("VerticalAlign", {"Top", "Center", "Bottom"});
    ui.document("VerticalAlign", "Where the lines of a text go when the item is taller than them.");
    classes.textWrap = &ui.addEnum("TextWrap", {"None", "Word"});
    ui.document("TextWrap", "Whether a text wraps at the width of its item.");
    classes.textElide = &ui.addEnum("TextElide", {"None", "End", "Start", "Middle"});
    ui.document("TextElide", "Where a text that does not fit is cut, with an ellipsis.");
    classes.mnemonic = &ui.addEnum("Mnemonic", {"None", "Hidden", "Shown"});
    ui.document(
        "Mnemonic",
        "A text that marks the key of a menu with `&` (`\"&File\"`: Alt+F; `&&` is an `&`): `Hidden` leaves out "
        "the mark, `Shown` underlines the character marked too (while Alt is held, or a menu is opened by the "
        "keys).");
    classes.textPurpose = &ui.addEnum("TextPurpose", {"Text", "Number"});
    ui.document("TextPurpose",
                "What is written in a `ui::TextEdit`: an input method and a keyboard on the screen follow it.");
    classes.transformOrigin =
        &ui.addEnum("TransformOrigin",
                    {"TopLeft", "Top", "TopRight", "Left", "Center", "Right", "BottomLeft", "Bottom", "BottomRight"});
    ui.document("TransformOrigin", "The point of an item that stays in place when it is scaled or rotated.");
    classes.layoutDirection = &ui.addEnum("LayoutDirection", {"Inherit", "LeftToRight", "RightToLeft"});
    ui.document("LayoutDirection",
                "The direction of the rows of the layouts: right to left mirrors them (and the horizontal anchors).");
    classes.flowDirection = &ui.addEnum("FlowDirection", {"LeftToRight", "TopToBottom"});
    ui.document("FlowDirection", "How a `ui::Flow` or a `ui::GridLayout` fills its lines.");
    classes.cursor = &ui.addEnum("Cursor",
                                 {"Inherit",
                                  "Arrow",
                                  "IBeam",
                                  "Wait",
                                  "Crosshair",
                                  "Progress",
                                  "PointingHand",
                                  "OpenHand",
                                  "ClosedHand",
                                  "Move",
                                  "NotAllowed",
                                  "ResizeHorizontal",
                                  "ResizeVertical",
                                  "ResizeDiagonal",
                                  "ResizeAntiDiagonal"});
    ui.document("Cursor", "The shape of the mouse cursor over an item (`Inherit`: its parent's).");
    classes.focusPolicy = &ui.addEnum("FocusPolicy", {"None", "Tab", "Click", "Strong"});
    ui.document("FocusPolicy",
                "How an item takes the keyboard focus: only from the program, also by Tab, also by a click, or both.");
    classes.flickDirection = &ui.addEnum("FlickDirection", {"Auto", "Horizontal", "Vertical", "Both"});
    ui.document("FlickDirection",
                "The axes along which a `ui::Flickable` scrolls (`Auto`: where its content is larger).");
    classes.boundsBehavior =
        &ui.addEnum("BoundsBehavior", {"StopAtBounds", "DragOverBounds", "OvershootBounds", "DragAndOvershootBounds"});
    ui.document("BoundsBehavior", "Whether the content of a `ui::Flickable` goes past its edges, and springs back.");
    classes.dragAxis = &ui.addEnum("DragAxis", {"X", "Y", "XY"});
    ui.document("DragAxis", "The axes along which a `ui::MouseArea` drags its target.");
    classes.mouseButton =
        &ui.addEnum("MouseButton",
                    std::vector<std::pair<RawString, ikiint64_t>>{
                        {"None", 0}, {"Left", 1}, {"Right", 2}, {"Middle", 4}, {"Back", 8}, {"Forward", 16}});
    ui.document("MouseButton", "A button of the mouse (the tip of a pen and a finger are `Left`).");
    classes.orientation = &ui.addEnum("Orientation", {"Horizontal", "Vertical"});
    ui.document("Orientation", "The direction of a `ui::ScrollBar`.");
    // U28: in the order of AccessibleRole.
    std::vector<std::pair<RawString, ikiint64_t>> roles;

    for (const std::string_view role : accessibleRoleNames()) {
        roles.emplace_back(RawString(std::string(role)), ikiint64_t(roles.size()));
    }

    classes.accessibleRole = &ui.addEnum("Role", std::move(roles));
    ui.document(
        "Role",
        "What an item is for a person who does not see it, as the screen readers tell it (docs/accessibility.md): "
        "`Automatic` is the one of its kind (a `ui::Text` is a `Label`, a `ui::TextEdit` a `TextInput`, an item "
        "`None`), `None` nothing (what is inside it belongs to the item around it).");
}

void addValues(NativeModule& ui, UiModule::Classes& classes)
{
    // ui::Color.
    auto& color = ui.addClass("Color");
    classes.color = &color;
    const auto colorType = color.type();
    valueClass<ColorValue>(
        color,
        [](const ColorValue& a, const ColorValue& b) { return a.color == b.color; },
        [](const ColorValue& value) { return colorText(value.color); });
    realProperty<ColorValue>(
        color, "red", [](const ColorValue& v) { return v.color.red; }, "The red channel, 0–1 (sRGB).");
    realProperty<ColorValue>(
        color, "green", [](const ColorValue& v) { return v.color.green; }, "The green channel, 0–1 (sRGB).");
    realProperty<ColorValue>(
        color, "blue", [](const ColorValue& v) { return v.color.blue; }, "The blue channel, 0–1 (sRGB).");
    realProperty<ColorValue>(color, "alpha", [](const ColorValue& v) { return v.color.alpha; }, "The opacity, 0–1.");
    color.method("withAlpha",
                 fn({REAL}, colorType),
                 [&classes](NativeContext& context, Args args) {
                     return makeColor(context, classes, colorOf(args[0]).withAlpha(clamp01(asReal(args[1]))));
                 },
                 {"alpha"});
    color.method("mix",
                 fn({colorType, REAL}, colorType),
                 [&classes](NativeContext& context, Args args) {
                     return makeColor(
                         context, classes, mixColors(colorOf(args[0]), colorOf(args[1]), clamp01(asReal(args[2]))));
                 },
                 {"other", "amount"});
    color.method("contrast",
                 fn({colorType}, REAL),
                 [](NativeContext&, Args args) { return real(contrastRatio(colorOf(args[0]), colorOf(args[1]))); },
                 {"other"});
    color.document({},
                   "A color: red, green, blue and alpha from 0 to 1 (sRGB, not premultiplied). Made by `ui::rgb()`, "
                   "`ui::rgba()`, `ui::hsl()`, `ui::oklch()` or `ui::color()`; compared by value, printed as "
                   "`#rrggbb`.");
    color.document("withAlpha", "The same color with another opacity (0–1).");
    color.document(
        "mix",
        "A color between this one and the other, the amount (0–1) of the other: as even as it looks (OKLab), "
        "with no grey in the middle.");
    color.document(
        "contrast",
        "The contrast with the other color, from 1 (the same) to 21 (black and white), as WCAG measures it: a "
        "text needs 4.5 with what is behind it, a large text or a border 3. The opacities are not counted.");

    ui.add("rgb",
           fn({INT}, colorType),
           [&classes](NativeContext& context, Args args) {
               const auto value = asInt(args[0]);

               if (value < 0 || value > 0xffffff) {
                   invalidArgument("ui::rgb() takes an integer RRGGBB, from 0 to 16777215 (0xffffff)");
               }

               return makeColor(context, classes, Color::rgb(unsigned(value)));
           })
        .add("rgb",
             fn({INT, INT, INT}, colorType),
             [&classes](NativeContext& context, Args args) {
                 return makeColor(context, classes, fromBytes(asInt(args[0]), asInt(args[1]), asInt(args[2]), 1));
             })
        .add("rgba",
             fn({INT, INT, INT, REAL}, colorType),
             [&classes](NativeContext& context, Args args) {
                 return makeColor(
                     context, classes, fromBytes(asInt(args[0]), asInt(args[1]), asInt(args[2]), asReal(args[3])));
             })
        .add("hsl",
             fn({REAL, REAL, REAL, REAL}, colorType),
             [&classes](NativeContext& context, Args args) {
                 return makeColor(
                     context, classes, hslColor(asReal(args[0]), asReal(args[1]), asReal(args[2]), asReal(args[3])));
             })
        .add("oklch",
             fn({REAL, REAL, REAL, REAL}, colorType),
             [&classes](NativeContext& context, Args args) {
                 return makeColor(
                     context, classes, oklchColor(asReal(args[0]), asReal(args[1]), asReal(args[2]), asReal(args[3])));
             })
        .add("color", fn({STRING}, colorType), [&classes](NativeContext& context, Args args) {
            const auto& text = asString(args[0]);
            const auto parsed = parseColor(text);

            if (!parsed) {
                invalidArgument("`" + text + "` is not a color: `#rrggbb`, `#rgb`, `#rrggbbaa` or a name of CSS");
            }

            return makeColor(context, classes, *parsed);
        });
    ui.parameters("rgb", {"red", "green", "blue"})
        .parameters("rgba", {"red", "green", "blue", "alpha"})
        .parameters("hsl", {"hue", "saturation", "lightness", {"alpha", Variant(ikireal64_t{1})}})
        .parameters("oklch", {"lightness", "chroma", "hue", {"alpha", Variant(ikireal64_t{1})}})
        .parameters("color", {"text"});
    ui.document("rgb",
                "An opaque color from its channels, 0 to 255 (`ui::rgb(51, 102, 255)`), or from one integer RRGGBB "
                "(`ui::rgb(0x3366ff)`).")
        .document("rgba", "A color from its channels (0–255) and its opacity (0–1).")
        .document("hsl", "A color from its hue (degrees), saturation and lightness (0–1), as CSS's `hsl()`.")
        .document("oklch",
                  "A color in OKLCh: perceived lightness (0–1), chroma (0 to about 0.4) and hue (degrees), as CSS's "
                  "`oklch()`; the colors out of sRGB are clipped.")
        .document("color",
                  "A color as CSS writes it: `#rgb`, `#rrggbb`, `#rrggbbaa`, a name (`tomato`), `transparent`.");

    // ui::Point, ui::Size, ui::Rect.
    auto& point = ui.addClass("Point");
    classes.point = &point;
    valueClass<PointValue>(
        point,
        [](const PointValue& a, const PointValue& b) { return a.point.x == b.point.x && a.point.y == b.point.y; },
        [](const PointValue& value) { return pointText(value.point); });
    point.constructor(
        {REAL, REAL},
        [&point](NativeContext& context, Args args) {
            return context.makeInstance(
                point, std::make_shared<PointValue>(PointValue{{asFinite(args[0], "x"), asFinite(args[1], "y")}}));
        },
        {"x", "y"});
    realProperty<PointValue>(point, "x", [](const PointValue& v) { return v.point.x; }, "");
    realProperty<PointValue>(point, "y", [](const PointValue& v) { return v.point.y; }, "");
    point.document({}, "A point, in logical units.");

    auto& size = ui.addClass("Size");
    classes.size = &size;
    valueClass<SizeValue>(
        size,
        [](const SizeValue& a, const SizeValue& b) { return a.size == b.size; },
        [](const SizeValue& value) { return formatNumber(value.size.width) + "x" + formatNumber(value.size.height); });
    size.constructor(
        {REAL, REAL},
        [&size](NativeContext& context, Args args) {
            return context.makeInstance(
                size,
                std::make_shared<SizeValue>(SizeValue{{asFinite(args[0], "width"), asFinite(args[1], "height")}}));
        },
        {"width", "height"});
    realProperty<SizeValue>(size, "width", [](const SizeValue& v) { return v.size.width; }, "");
    realProperty<SizeValue>(size, "height", [](const SizeValue& v) { return v.size.height; }, "");
    size.document({}, "A size, in logical units.");

    auto& rect = ui.addClass("Rect");
    classes.rect = &rect;
    valueClass<RectValue>(
        rect,
        [](const RectValue& a, const RectValue& b) { return a.rect == b.rect; },
        [](const RectValue& value) {
            return formatNumber(value.rect.x) + "," + formatNumber(value.rect.y) + " " +
                   formatNumber(value.rect.width) + "x" + formatNumber(value.rect.height);
        });
    rect.constructor({REAL, REAL, REAL, REAL},
                     [&rect](NativeContext& context, Args args) {
                         return context.makeInstance(
                             rect,
                             std::make_shared<RectValue>(RectValue{{asFinite(args[0], "x"),
                                                                    asFinite(args[1], "y"),
                                                                    asFinite(args[2], "width"),
                                                                    asFinite(args[3], "height")}}));
                     },
                     {"x", "y", "width", "height"});
    realProperty<RectValue>(rect, "x", [](const RectValue& v) { return v.rect.x; }, "");
    realProperty<RectValue>(rect, "y", [](const RectValue& v) { return v.rect.y; }, "");
    realProperty<RectValue>(rect, "width", [](const RectValue& v) { return v.rect.width; }, "");
    realProperty<RectValue>(rect, "height", [](const RectValue& v) { return v.rect.height; }, "");
    rect.method("contains",
                fn({point.type()}, BOOL),
                [](NativeContext&, Args args) {
                    const Rect& r = valueOf<RectValue>(args[0]).rect;
                    const Point p = valueOf<PointValue>(args[1]).point;
                    return boolean(p.x >= r.x && p.y >= r.y && p.x < r.right() && p.y < r.bottom());
                },
                {"point"});
    rect.document({}, "A rectangle: its top left corner and its size, in logical units.");

    // ui::Font.
    auto& font = ui.addClass("Font");
    classes.font = &font;
    valueClass<FontValue>(
        font,
        [](const FontValue& a, const FontValue& b) {
            return a.family == b.family && a.size == b.size && a.weight == b.weight && a.italic == b.italic;
        },
        [](const FontValue& value) {
            return (value.family.empty() ? std::string("default") : value.family) + " " + formatNumber(value.size) +
                   " " + std::to_string(value.weight) + (value.italic ? " italic" : "");
        });
    font.constructor(
        {STRING, REAL, INT, BOOL},
        [&font](NativeContext& context, Args args) {
            FontValue value{asString(args[0]), asFinite(args[1], "the size"), asInt(args[2]), asBool(args[3])};

            if (value.size <= 0) {
                invalidArgument("the size of a font is more than 0");
            }

            if (value.weight < 1 || value.weight > 1000) {
                invalidArgument("the weight of a font is from 1 to 1000, not " + std::to_string(value.weight));
            }

            return context.makeInstance(font, std::make_shared<FontValue>(std::move(value)));
        },
        {{"family", Variant(RawString())},
         {"size", Variant(ikireal64_t{14})},
         {"weight", Variant(ikiint64_t{400})},
         {"italic", Variant(ikibool_t{false})}});
    font.property(
            "family",
            STRING,
            [](NativeContext& context, Args args) { return context.makeString(valueOf<FontValue>(args[0]).family); },
            {},
            "The family (empty: the default one, Inter).")
        .property(
            "size",
            REAL,
            [](NativeContext&, Args args) { return real(valueOf<FontValue>(args[0]).size); },
            {},
            "In logical units.")
        .property(
            "weight",
            INT,
            [](NativeContext&, Args args) { return integer(valueOf<FontValue>(args[0]).weight); },
            {},
            "100 (thin) to 900 (black); 400 is regular, 700 bold.")
        .property(
            "italic", BOOL, [](NativeContext&, Args args) { return boolean(valueOf<FontValue>(args[0]).italic); });
    font.document({}, "A font of a text: its family, size, weight and style.");

    // ui::Shadow.
    auto& shadow = ui.addClass("Shadow");
    classes.shadow = &shadow;
    valueClass<ShadowValue>(
        shadow,
        [](const ShadowValue& a, const ShadowValue& b) { return a.shadow == b.shadow; },
        [](const ShadowValue& value) {
            const auto& s = value.shadow;
            return std::string(s.inset ? "inset " : "") + formatNumber(s.offset.x) + " " + formatNumber(s.offset.y) +
                   " " + formatNumber(s.blur) + " " + formatNumber(s.spread) + " " + colorText(s.color);
        });
    shadow.constructor({optional(colorType), REAL, REAL, REAL, REAL, BOOL},
                       [&shadow](NativeContext& context, Args args) {
                           BoxShadow value;

                           if (!isNone(args[0])) {
                               value.color = colorOf(args[0]);
                           }

                           value.offset = {asFinite(args[1], "x"), asFinite(args[2], "y")};
                           value.blur = std::max(0.0f, asFinite(args[3], "the blur"));
                           value.spread = asFinite(args[4], "the spread");
                           value.inset = asBool(args[5]);
                           return context.makeInstance(shadow, std::make_shared<ShadowValue>(ShadowValue{value}));
                       },
                       {{"color", Variant()},
                        {"x", Variant(ikireal64_t{0})},
                        {"y", Variant(ikireal64_t{0})},
                        {"blur", Variant(ikireal64_t{0})},
                        {"spread", Variant(ikireal64_t{0})},
                        {"inset", Variant(ikibool_t{false})}});
    shadow.document({},
                    "A shadow of a `ui::Rectangle`, as CSS's box-shadow: its color (black at 25% by default), "
                    "offset, blur and spread; `inset` draws it inside.");
}

} // namespace ikizama::gui::module
