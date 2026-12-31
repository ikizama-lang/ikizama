// The rectangles and the texts of the module ui: ui::Rectangle, ui::Text.
#include "items/rectangle.h"
#include "items/text.h"
#include "module/classes.h"
#include "module/itemclass.h"

#include <utility>

namespace ikizama::gui::module {

void addShapes(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item)
{
    auto& itemClass = *classes.item;
    // ui::Rectangle.
    auto& rectangleClass = ui.addClass("Rectangle");
    classes.rectangle = &rectangleClass;
    classes.itemClasses["Rectangle"] = &rectangleClass;
    rectangleClass.base(itemClass);
    ItemClass rectangle(ui, module, classes, rectangleClass, &item);
    rectangle
        .color<Rectangle>(
            "color",
            &RectangleProperties::color,
            classes,
            [](const Rectangle& r) { return r.color(); },
            [](Rectangle& r, const Color& c) { r.setColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The fill (white by default).")
        .real<Rectangle>(
            "radius",
            &RectangleProperties::radii,
            [](const Rectangle& r) { return r.radii().topLeft; },
            [](Rectangle& r, float v) { r.setRadius(std::max(v, 0.0f)); },
            {"Appearance", Variant(ikireal64_t{0}), 0.0},
            "The radius of the corners.")
        .real<Rectangle>(
            "borderWidth",
            &RectangleProperties::borderWidths,
            [](const Rectangle& r) { return r.borderWidths().left; },
            [](Rectangle& r, float v) { r.setBorderWidths(BorderWidths::all(std::max(v, 0.0f))); },
            {"Appearance", Variant(ikireal64_t{0}), 0.0},
            "The width of the border, inside the rectangle.")
        .color<Rectangle>(
            "borderColor",
            &RectangleProperties::borderColor,
            classes,
            [](const Rectangle& r) { return r.borderColor(); },
            [](Rectangle& r, const Color& c) { r.setBorderColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The color of the border (black by default).")
        .property<Rectangle>(
            "shadows",
            &RectangleProperties::shadows,
            Type::list(classes.shadow->type()),
            [&classes](NativeContext& context, Rectangle& r) {
                std::vector<Constant> shadows;

                for (const BoxShadow& shadow : r.shadows()) {
                    shadows.push_back(
                        context.makeInstance(*classes.shadow, std::make_shared<ShadowValue>(ShadowValue{shadow})));
                }

                return context.makeList(std::move(shadows));
            },
            [](NativeContext&, Rectangle& r, const Constant& value) {
                std::vector<BoxShadow> shadows;

                for (const Constant& shadow : asList(value)) {
                    shadows.push_back(valueOf<ShadowValue>(shadow).shadow);
                }

                r.setShadows(std::move(shadows));
            },
            {"Appearance"},
            "Its shadows (`ui::Shadow`), as CSS's box-shadow: the outer ones under it, the inset ones over its fill.");
    rectangleClass.document({}, "A rectangle with rounded corners, a fill, a border and shadows.");
    addConstructor<Rectangle>(module, classes, rectangle, "A rectangle (white, without border).");
    classes.rectangleClass = std::make_shared<const ItemClass>(rectangle);

    // ui::Text.
    auto& textClass = ui.addClass("Text");
    classes.text = &textClass;
    classes.itemClasses["Text"] = &textClass;
    textClass.base(itemClass);
    ItemClass text(ui, module, classes, textClass, &item);
    text.text<Text>(
        "text",
        &TextProperties::text,
        [](const Text& t) { return t.writtenText(); },
        [](Text& t, std::string v) { t.setText(std::move(v)); },
        {"Text", Variant(RawString()), std::nullopt, std::nullopt, std::nullopt, "multiline"},
        "The text (UTF-8; a line feed starts a paragraph).");
    text.choice<Text, MnemonicMode>(
        "mnemonic",
        &TextProperties::mnemonic,
        *classes.mnemonic,
        [](const Text& t) { return t.mnemonic(); },
        [](Text& t, MnemonicMode v) { t.setMnemonic(v); },
        {"Text", Variant(ikiint64_t(MnemonicMode::None))},
        "U25: the text marks the key of a menu with `&` (`\"&File\"`): the mark is not shown; `Shown` underlines the "
        "character marked.");
    addTextStyle<Text>(text, classes, TextWrap::None);
    text.choice<Text, TextElide>(
            "elide",
            &TextProperties::elide,
            *classes.textElide,
            [](const Text& t) { return t.style().elide; },
            [](Text& t, TextElide v) { t.setElide(v); },
            {"Text", Variant(ikiint64_t(TextElide::None))},
            "Where a text that does not fit is cut, with an ellipsis.")
        .whole<Text>(
            "maxLines",
            &TextProperties::maxLines,
            [](const Text& t) { return t.style().maxLines; },
            [](Text& t, std::int64_t v) { t.setMaxLines(int(std::clamp<std::int64_t>(v, 0, 100000))); },
            {"Text", Variant(ikiint64_t{0}), 0.0},
            "The most lines shown (0: no limit).");
    addTextSpacing<Text>(text);
    text.flag<Text>(
        "elided",
        &TextProperties::elided,
        [](const Text& t) {
            settle(t);
            return t.isElided();
        },
        nullptr,
        {},
        "Part of the text is not shown.");
    textClass.document({},
                       "A text in one style. Without a width it takes its natural width and does not wrap; with "
                       "one (set, or given by a layout) it wraps when `wrap` is `Word`, is aligned and elided.");
    addConstructor<Text>(module, classes, text, "A text.");
}

} // namespace ikizama::gui::module
