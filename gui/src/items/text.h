#pragma once

// U07: the Text item: a text laid out by U04 (text/textlayout.h) with the fonts of its scene. Its implicit size is the
// size of the text: the natural width (each paragraph on one line) and the height of the lines; with a width set or
// given by a layout (U08), the text wraps (TextWrap::Word), is aligned and elided in it. A Text outside a scene has no fonts: its implicit size is
// 0 until it enters one.
#include "items/item.h"
#include "text/textlayout.h"

#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui {

enum class VerticalAlignment : std::uint8_t {
    Top,
    Center,
    Bottom,
};

// U25: the text marks a mnemonic (`&File`, items/shortcut.h): the mark is never shown; the character marked is underlined
// while it is Shown (Alt held, a menu opened by the keys).
enum class MnemonicMode : std::uint8_t {
    None,
    Hidden,
    Shown,
};

class Text : public Item
{
public:
    Text();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Text";
    }

    // The whole text (the spans one after the other).
    [[nodiscard]] const std::string& text() const
    {
        return m_text;
    }
    // A plain text in the style of the item.
    void setText(std::string text);
    // A text in pieces with their own styles.
    void setSpans(std::vector<TextSpan> spans);
    // U25: the text as it was given (with the mark of its mnemonic).
    [[nodiscard]] const std::string& writtenText() const
    {
        return m_mnemonic != MnemonicMode::None ? m_written : m_text;
    }
    [[nodiscard]] MnemonicMode mnemonic() const
    {
        return m_mnemonic;
    }
    void setMnemonic(MnemonicMode mode);
    [[nodiscard]] const std::vector<TextSpan>& spans() const
    {
        return m_spans;
    }

    // The style (its maxWidth is ignored: the width of the item is the width of the lines). By default the text does
    // not wrap (TextWrap::None, as QML).
    [[nodiscard]] const TextStyle& style() const
    {
        return m_style;
    }
    void setStyle(TextStyle style);
    void setColor(const Color& color);
    void setFontFamilies(std::vector<std::string> families);
    void setFontSize(float size);
    void setFontWeight(float weight);
    void setItalic(bool italic);
    void setAlignment(TextAlignment alignment);
    void setWrap(TextWrap wrap);
    void setElide(TextElide elide);
    void setMaxLines(int lines);
    [[nodiscard]] VerticalAlignment verticalAlignment() const
    {
        return m_verticalAlignment;
    }
    // Where the lines go when the item is taller than them.
    void setVerticalAlignment(VerticalAlignment alignment);

    // The layout shown (laid out if needed).
    [[nodiscard]] const TextLayout& layout() const;
    // Part of the text is not shown (an ellipsis, or lines beyond the maximum).
    [[nodiscard]] bool isElided() const
    {
        return layout().elided;
    }

    // The baseline of the first line (U08: the baseline anchors).
    [[nodiscard]] float baselineOffset() const override;

    void describe(ItemDescription& description) const override;
    // U28: a label, named by its text.
    void accessible(AccessibleInfo& info) const override;

protected:
    void paint(RenderList& list) const override;
    void polish() override;
    void geometryChanged() override;
    void sceneChanged() override;

private:
    void textChanged();
    // The text shown, and its spans (empty: in the style of the item).
    void show(std::string text, std::vector<TextSpan> spans);
    void showMnemonic();
    // Where the lines start, by the vertical alignment.
    [[nodiscard]] float linesTop() const;

    std::string m_text;
    // Empty: m_text in the style of the item.
    // U14: the style changes, and what it tells the graph (written: the property of a setter, nullptr: setStyle()).
    void changeStyle(TextStyle style, const PropertyKey* written);
    template <typename T>
    void changeStyle(T TextStyle::* field, T value, const PropertyKey& key);

    std::vector<TextSpan> m_spans;
    std::string m_written;
    MnemonicMode m_mnemonic = MnemonicMode::None;
    TextStyle m_style;
    VerticalAlignment m_verticalAlignment = VerticalAlignment::Top;
    TextLayout m_layout;
    // The text or the style changed: the natural size and the layout are made again.
    bool m_textDirty = true;
    bool m_laidOut = false;
    // The last elided state told to the graph.
    bool m_elided = false;
    // The width of the lines of m_layout (0: natural).
    float m_layoutWidth = 0;
    float m_naturalWidth = 0;
};

// U13: the properties of a Text for the reactive graph (reactive/graph.h), with those of an Item. The text is the whole
// text (spans too); setStyle() writes the properties of the style whose value it changes.
struct TextProperties : ItemProperties
{
    static constexpr ObservableProperty<Text, std::string> text{{"text"},
                                                                [](const Text& item) { return item.writtenText(); },
                                                                [](Text& item, std::string value) {
                                                                    item.setText(std::move(value));
                                                                }};
    static constexpr ObservableProperty<Text, Color> color{{"color"},
                                                           [](const Text& item) { return item.style().color; },
                                                           [](Text& item, Color value) {
                                                               item.setColor(value);
                                                           }};
    static constexpr ObservableProperty<Text, float> fontSize{{"fontSize"},
                                                              [](const Text& item) { return item.style().size; },
                                                              [](Text& item, float value) {
                                                                  item.setFontSize(value);
                                                              }};
    static constexpr ObservableProperty<Text, float> fontWeight{{"fontWeight"},
                                                                [](const Text& item) { return item.style().weight; },
                                                                [](Text& item, float value) {
                                                                    item.setFontWeight(value);
                                                                }};
    static constexpr ObservableProperty<Text, bool> italic{{"italic"},
                                                           [](const Text& item) { return item.style().italic; },
                                                           [](Text& item, bool value) {
                                                               item.setItalic(value);
                                                           }};
    // U14: the other properties that the module ui shows, by their keys. The font changes with its family, size, weight
    // or style; elided after the text is laid out.
    static constexpr PropertyKey font{"font"};
    static constexpr PropertyKey fontFamily{"fontFamily"};
    static constexpr PropertyKey alignment{"alignment"};
    static constexpr PropertyKey verticalAlignment{"verticalAlignment"};
    static constexpr PropertyKey wrap{"wrap"};
    static constexpr PropertyKey elide{"elide"};
    static constexpr PropertyKey maxLines{"maxLines"};
    static constexpr PropertyKey lineHeight{"lineHeight"};
    static constexpr PropertyKey letterSpacing{"letterSpacing"};
    static constexpr PropertyKey elided{"elided"};
    static constexpr PropertyKey mnemonic{"mnemonic"};
};

// U22: calls `changed` with the key of each property that differs between the two styles (`font` with any of its parts);
// true when something differs, also what has no property.
template <typename Changed>
bool forEachTextStyleChange(const TextStyle& before, const TextStyle& after, Changed changed)
{
    bool any = false;
    const auto compare = [&](bool differs, const PropertyKey& key) {
        if (differs) {
            any = true;
            changed(key);
        }
    };
    const bool font = after.families != before.families || after.size != before.size || after.weight != before.weight ||
                      after.italic != before.italic;
    compare(after.color != before.color, TextProperties::color);
    compare(after.families != before.families, TextProperties::fontFamily);
    compare(after.size != before.size, TextProperties::fontSize);
    compare(after.weight != before.weight, TextProperties::fontWeight);
    compare(after.italic != before.italic, TextProperties::italic);
    compare(font, TextProperties::font);
    compare(after.alignment != before.alignment, TextProperties::alignment);
    compare(after.wrap != before.wrap, TextProperties::wrap);
    compare(after.elide != before.elide, TextProperties::elide);
    compare(after.maxLines != before.maxLines, TextProperties::maxLines);
    compare(after.lineHeight != before.lineHeight, TextProperties::lineHeight);
    compare(after.letterSpacing != before.letterSpacing, TextProperties::letterSpacing);
    return any || after.direction != before.direction || after.locale != before.locale ||
           after.lineBreak != before.lineBreak || after.tabSize != before.tabSize;
}

} // namespace ikizama::gui
