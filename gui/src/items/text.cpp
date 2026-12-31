#include "items/text.h"

#include "items/scene.h"
#include "items/shortcut.h"
#include "items/treedump.h"

#include <span>
#include <utility>

namespace ikizama::gui {

Text::Text()
{
    m_style.wrap = TextWrap::None;
}

void Text::textChanged()
{
    m_textDirty = true;
    requestPolish();
}

void Text::setText(std::string text)
{
    propertyWritten(TextProperties::text);

    if (m_mnemonic != MnemonicMode::None) {
        if (m_written != text) {
            m_written = std::move(text);
            showMnemonic();
        }

        return;
    }

    if (m_spans.empty() && m_text == text) {
        return;
    }

    show(std::move(text), {});
}

void Text::setSpans(std::vector<TextSpan> spans)
{
    propertyWritten(TextProperties::text);
    std::string text;

    for (const TextSpan& span : spans) {
        text += span.text;
    }

    m_written = text;
    show(std::move(text), std::move(spans));
}

void Text::show(std::string text, std::vector<TextSpan> spans)
{
    const bool changed = m_text != text;
    m_spans = std::move(spans);
    m_text = std::move(text);
    textChanged();

    if (changed) {
        propertyChanged(TextProperties::text);
    }
}

void Text::setMnemonic(MnemonicMode mode)
{
    propertyWritten(TextProperties::mnemonic);

    if (m_mnemonic == mode) {
        return;
    }

    const MnemonicMode before = std::exchange(m_mnemonic, mode);

    if (before == MnemonicMode::None) {
        m_written = m_text;
    }

    propertyChanged(TextProperties::mnemonic);

    if (mode == MnemonicMode::None) {
        show(m_written, {});
        return;
    }

    showMnemonic();
}

void Text::showMnemonic()
{
    Mnemonic parsed = parseMnemonic(m_written);

    if (m_mnemonic != MnemonicMode::Shown || !parsed.position) {
        show(std::move(parsed.text), {});
        return;
    }

    // The character marked: its bytes in UTF-8.
    const std::size_t at = *parsed.position;
    std::size_t end = at + 1;

    while (end < parsed.text.size() && (static_cast<unsigned char>(parsed.text[end]) & 0xC0) == 0x80) {
        ++end;
    }

    std::vector<TextSpan> spans;

    if (at > 0) {
        spans.push_back({parsed.text.substr(0, at)});
    }

    TextSpan marked{parsed.text.substr(at, end - at)};
    marked.underline = true;
    spans.push_back(std::move(marked));

    if (end < parsed.text.size()) {
        spans.push_back({parsed.text.substr(end)});
    }

    show(std::move(parsed.text), std::move(spans));
}

void Text::setStyle(TextStyle style)
{
    changeStyle(std::move(style), nullptr);
}

void Text::changeStyle(TextStyle style, const PropertyKey* written)
{
    // U13: the program writes the property of the setter; a style set whole writes the properties it changes (a
    // binding on the color stays when the size is set).
    if (written != nullptr) {
        propertyWritten(*written);
    }

    style.maxWidth = 0;
    const TextStyle before = std::move(m_style);
    m_style = std::move(style);
    const bool any = forEachTextStyleChange(before, m_style, [&](const PropertyKey& key) {
        if (written == nullptr) {
            propertyWritten(key);
        }

        propertyChanged(key);
    });

    if (any) {
        textChanged();
    }
}

template <typename T>
void Text::changeStyle(T TextStyle::* field, T value, const PropertyKey& key)
{
    TextStyle style = m_style;
    style.*field = std::move(value);
    changeStyle(std::move(style), &key);
}

void Text::setColor(const Color& color)
{
    changeStyle(&TextStyle::color, color, TextProperties::color);
}

void Text::setFontFamilies(std::vector<std::string> families)
{
    changeStyle(&TextStyle::families, std::move(families), TextProperties::fontFamily);
}

void Text::setFontSize(float size)
{
    if (size > 0) {
        changeStyle(&TextStyle::size, size, TextProperties::fontSize);
    }
    else {
        propertyWritten(TextProperties::fontSize);
    }
}

void Text::setFontWeight(float weight)
{
    changeStyle(&TextStyle::weight, weight, TextProperties::fontWeight);
}

void Text::setItalic(bool italic)
{
    changeStyle(&TextStyle::italic, italic, TextProperties::italic);
}

void Text::setAlignment(TextAlignment alignment)
{
    changeStyle(&TextStyle::alignment, alignment, TextProperties::alignment);
}

void Text::setWrap(TextWrap wrap)
{
    changeStyle(&TextStyle::wrap, wrap, TextProperties::wrap);
}

void Text::setElide(TextElide elide)
{
    changeStyle(&TextStyle::elide, elide, TextProperties::elide);
}

void Text::setMaxLines(int lines)
{
    changeStyle(&TextStyle::maxLines, std::max(0, lines), TextProperties::maxLines);
}

void Text::setVerticalAlignment(VerticalAlignment alignment)
{
    if (assignProperty(TextProperties::verticalAlignment, m_verticalAlignment, alignment)) {
        update();
    }
}

const TextLayout& Text::layout() const
{
    // Through the implicit size: polished if needed.
    (void)implicitWidth();
    return m_layout;
}

void Text::polish()
{
    FontCollection* fonts = scene() != nullptr ? scene()->fonts() : nullptr;

    if (fonts == nullptr) {
        // Laid out when the item enters a scene (sceneChanged()).
        return;
    }

    const auto lay = [&](float maxWidth) {
        TextStyle style = m_style;
        style.maxWidth = maxWidth;
        return m_spans.empty() ? layoutText(*fonts, m_text, style)
                               : layoutText(*fonts, std::span<const TextSpan>(m_spans), style);
    };
    const float lineWidth = hasDefiniteWidth() ? width() : 0;

    if (m_textDirty) {
        m_textDirty = false;
        TextLayout natural = lay(0);
        m_naturalWidth = natural.size.width;

        if (lineWidth == 0) {
            m_layout = std::move(natural);
            m_layoutWidth = 0;
            m_laidOut = true;
        }
        else {
            m_laidOut = false;
        }
    }

    if (!m_laidOut || m_layoutWidth != lineWidth) {
        m_layout = lay(lineWidth);
        m_layoutWidth = lineWidth;
        m_laidOut = true;
    }

    if (m_layout.elided != m_elided) {
        m_elided = m_layout.elided;
        propertyChanged(TextProperties::elided);
    }

    setImplicitSize(m_naturalWidth, m_layout.size.height);
    update();
}

void Text::geometryChanged()
{
    // A new width wraps the lines again (the natural size stays).
    const float lineWidth = hasDefiniteWidth() ? width() : 0;

    if (lineWidth != m_layoutWidth) {
        requestPolish();
    }
}

void Text::sceneChanged()
{
    if (scene() != nullptr) {
        // The fonts of the scene.
        m_textDirty = true;
        requestPolish();
    }
}

float Text::linesTop() const
{
    const float extra = height() - m_layout.size.height;

    if (m_verticalAlignment == VerticalAlignment::Center) {
        return extra / 2;
    }

    if (m_verticalAlignment == VerticalAlignment::Bottom) {
        return extra;
    }

    return 0;
}

float Text::baselineOffset() const
{
    const TextLayout& lines = layout();

    if (lines.lines.empty()) {
        return 0;
    }

    return linesTop() + lines.lines.front().baseline;
}

void Text::paint(RenderList& list) const
{
    if (!m_laidOut) {
        return;
    }

    list.drawText(m_layout, {0, linesTop()});
}

void Text::accessible(AccessibleInfo& info) const
{
    info.role = AccessibleRole::Label;
    info.name = m_text;
}

void Text::describe(ItemDescription& description) const
{
    Item::describe(description);
    description.text = m_text;

    if (m_laidOut && m_layout.elided) {
        description.states.emplace_back("elided");
    }

    auto& properties = description.properties;
    const TextStyle defaults;

    if (m_style.color != defaults.color) {
        properties.emplace_back("color", formatColor(m_style.color));
    }

    if (m_style.size != defaults.size) {
        properties.emplace_back("size", formatNumber(m_style.size));
    }

    if (m_style.weight != defaults.weight) {
        properties.emplace_back("weight", formatNumber(m_style.weight));
    }

    if (m_style.italic) {
        properties.emplace_back("italic", "true");
    }

    if (m_style.wrap == TextWrap::Word) {
        properties.emplace_back("wrap", "word");
    }

    if (m_style.maxLines != 0) {
        properties.emplace_back("maxLines", std::to_string(m_style.maxLines));
    }

    static constexpr const char* Elides[] = {"none", "end", "start", "middle"};

    if (m_style.elide != TextElide::None) {
        properties.emplace_back("elide", Elides[int(m_style.elide)]);
    }

    static constexpr const char* Alignments[] = {"start", "end", "left", "right", "center", "justify"};

    if (m_style.alignment != TextAlignment::Start) {
        properties.emplace_back("align", Alignments[int(m_style.alignment)]);
    }
}

} // namespace ikizama::gui
