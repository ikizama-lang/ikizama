#include "items/textedit.h"

#include "items/scene.h"
#include "items/treedump.h"
#include "text/textsegments.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <utility>

namespace ikizama::gui {

namespace {

// A text up to this size is measured whole; a larger one where it is seen.
constexpr std::size_t SmallText = std::size_t{64} * 1024;
// More layouts kept than this: those far from the view go.
constexpr std::size_t MaximumLayouts = 600;
constexpr std::size_t LayoutsAround = 100;
// A glyph may go out of its place by a little (an italic, a script of another font): the edge of the text does not cut it.
constexpr float Overhang = 3;
// What is drawn for each character of a password: U+2022.
constexpr std::string_view Dot = "\xE2\x80\xA2";

} // namespace

TextEdit::TextEdit()
{
    setAcceptedButtons(buttons::Left | buttons::Middle);
    setBoundsBehavior(BoundsBehavior::StopAtBounds);
    setFocusPolicy(FocusPolicy::Strong);
    setCursor(CursorShape::IBeam);
    // U26: the texts dragged onto it.
    setAcceptsDrops(true);
    // Where the view goes, the paragraphs are laid out and painted.
    contentMoved.connect([this] {
        requestArrange();
        update();
    });
}

TextEdit::~TextEdit() = default;

// The properties.

void TextEdit::setText(std::string_view text)
{
    propertyWritten(TextEditProperties::text);
    const std::string cleaned = cleanText(text, !m_multiline);

    if (m_document.equals(cleaned)) {
        return;
    }

    dropComposition();
    const std::string before = m_document.text();
    const auto continues = [](std::string_view bytes, std::size_t at) {
        return at < bytes.size() && (static_cast<unsigned char>(bytes[at]) & 0xC0) == 0x80;
    };
    const std::size_t shorter = std::min(before.size(), cleaned.size());
    std::size_t prefix = 0;

    while (prefix < shorter && before[prefix] == cleaned[prefix]) {
        ++prefix;
    }

    while (prefix > 0 && (continues(before, prefix) || continues(cleaned, prefix))) {
        --prefix;
    }

    std::size_t suffix = 0;

    while (suffix < shorter - prefix && before[before.size() - 1 - suffix] == cleaned[cleaned.size() - 1 - suffix]) {
        ++suffix;
    }

    while (suffix > 0 && (continues(before, before.size() - suffix) || continues(cleaned, cleaned.size() - suffix))) {
        --suffix;
    }

    const std::size_t end = before.size() - suffix;
    const std::size_t newEnd = cleaned.size() - suffix;
    // A text given to a field that nobody uses yet: the caret at the start of a page, at the end of a line.
    const bool fresh = before.empty() && !hasFocus() && m_multiline;
    const auto moved = [&](std::size_t position) {
        if (fresh) {
            return std::size_t{0};
        }

        if (position >= end) {
            return position - end + newEnd;
        }

        return position <= prefix ? position : std::min(position, newEnd);
    };
    const std::size_t anchor = moved(m_anchor);
    const std::size_t caret = moved(m_caret);
    apply(prefix, end, std::string_view(cleaned).substr(prefix, newEnd - prefix));
    m_caret = snapped(caret);
    m_anchor = anchor == caret ? m_caret : snapped(anchor);
    m_upstream = false;
    m_column.reset();
    m_history.clear();
    m_undone = 0;
    m_historyBytes = 0;
    m_break = true;

    if (hasFocus()) {
        follow();
    }
    else if (!m_multiline) {
        showStart();
    }

    propertyChanged(TextEditProperties::text);
    // Its line may be another one, at the same place.
    propertyChanged(TextEditProperties::cursorPosition);
    reportEdit();
}

void TextEdit::setStyle(TextStyle style)
{
    style.maxWidth = 0;
    style.maxLines = 0;
    style.elide = TextElide::None;
    const TextStyle before = std::move(m_style);
    m_style = std::move(style);

    if (forEachTextStyleChange(before, m_style, [this](const PropertyKey& key) {
            propertyWritten(key);
            propertyChanged(key);
        })) {
        layoutChanged();
    }
}

void TextEdit::setVerticalAlignment(VerticalAlignment alignment)
{
    if (assignProperty(TextProperties::verticalAlignment, m_verticalAlignment, alignment)) {
        update();
    }
}

void TextEdit::setMultiline(bool multiline)
{
    if (!assignProperty(TextEditProperties::multiline, m_multiline, multiline)) {
        return;
    }

    setDirection(multiline ? FlickDirection::Auto : FlickDirection::Horizontal);
    // The wheel over a field of one line scrolls the page it is in.
    setAcceptsWheel(multiline);

    if (!multiline && m_document.paragraphCount() > 1) {
        const std::string text = cleanText(m_document.text(), true);
        apply(0, m_document.size(), text);
        m_history.clear();
        m_undone = 0;
        m_historyBytes = 0;
        propertyChanged(TextEditProperties::text);
        reportEdit();
    }

    layoutChanged();
}

void TextEdit::setReadOnly(bool readOnly)
{
    if (assignProperty(TextEditProperties::readOnly, m_readOnly, readOnly)) {
        setAcceptsDrops(!readOnly);

        if (readOnly) {
            commitComposition();
        }

        if (scene() != nullptr) {
            scene()->input().textInputChanged(*this);
        }

        update();
    }
}

void TextEdit::setPassword(bool password)
{
    if (assignProperty(TextEditProperties::password, m_password, password)) {
        dropComposition();

        if (scene() != nullptr) {
            scene()->input().textInputChanged(*this);
        }

        layoutChanged();
    }
}

void TextEdit::setMaximumLength(std::size_t length)
{
    assignProperty(TextEditProperties::maximumLength, m_maximumLength, length);
}

void TextEdit::setMask(std::string mask)
{
    assignProperty(TextEditProperties::mask, m_mask, std::move(mask));
}

void TextEdit::setPurpose(TextInputPurpose purpose)
{
    if (assignProperty(TextEditProperties::purpose, m_purpose, purpose) && scene() != nullptr) {
        scene()->input().textInputChanged(*this);
    }
}

void TextEdit::setTabInserts(bool inserts)
{
    assignProperty(TextEditProperties::tabInserts, m_tabInserts, inserts);
}

void TextEdit::setPlaceholder(std::string text)
{
    if (assignProperty(TextEditProperties::placeholder, m_placeholder, cleanText(text, true))) {
        m_placeholderLayout.reset();
        update();
    }
}

void TextEdit::setPlaceholderColor(const Color& color)
{
    if (assignProperty(TextEditProperties::placeholderColor, m_placeholderColor, color)) {
        m_placeholderLayout.reset();
        update();
    }
}

void TextEdit::setSelectionColor(const Color& color)
{
    if (assignProperty(TextEditProperties::selectionColor, m_selectionColor, color)) {
        update();
    }
}

void TextEdit::setCursorColor(const std::optional<Color>& color)
{
    if (assignProperty(TextEditProperties::cursorColor, m_cursorColor, color)) {
        update();
    }
}

void TextEdit::setCursorWidth(float width)
{
    if (assignProperty(TextEditProperties::cursorWidth, m_cursorWidth, std::max(width, 0.0f))) {
        layoutChanged();
    }
}

// The layout.

FontCollection* TextEdit::fonts() const
{
    return scene() != nullptr ? scene()->fonts() : nullptr;
}

float TextEdit::wrapWidth() const
{
    if (!m_multiline || m_style.wrap == TextWrap::None || !hasDefiniteWidth()) {
        return 0;
    }

    return std::max(1.0f, width() - m_cursorWidth);
}

TextStyle TextEdit::paragraphStyle() const
{
    TextStyle style = m_style;
    style.maxWidth = m_wrapWidth;

    if (m_wrapWidth == 0) {
        // One line as wide as its text: the item aligns it.
        style.wrap = TextWrap::None;
        style.alignment = TextAlignment::Left;
    }

    return style;
}

void TextEdit::layoutChanged()
{
    m_stale = true;
    m_placeholderLayout.reset();
    requestPolish();
    requestArrange();
    update();
}

void TextEdit::refreshLayout() const
{
    const float wrap = wrapWidth();

    if (!m_stale && wrap == m_wrapWidth) {
        return;
    }

    FontCollection* collection = fonts();

    if (collection == nullptr) {
        return;
    }

    if (m_stale) {
        constexpr std::string_view Sample = "abcdefghijklmnopqrstuvwxyz ";
        TextStyle style = m_style;
        style.maxWidth = 0;
        const TextLayout sample = layoutText(*collection, Sample, style);
        m_lineHeight = sample.size.height;
        m_baseline = sample.lines.front().baseline;
        float advance = 0;

        for (const TextGrapheme& grapheme : sample.graphemes) {
            advance += grapheme.width;
        }

        m_characterWidth = advance / float(Sample.size());
    }

    m_stale = false;
    m_wrapWidth = wrap;
    m_layouts = 0;
    m_document.resetSizes([this](const TextParagraph& paragraph) {
        float lines = 1;

        if (m_wrapWidth > 0) {
            lines = std::max(1.0f, std::ceil(float(paragraph.characters) * m_characterWidth / m_wrapWidth));
        }

        return Size{0, lines * m_lineHeight};
    });
}

const TextLayout& TextEdit::layoutOf(std::size_t index) const
{
    static const TextLayout Nothing;
    FontCollection* collection = fonts();

    if (collection == nullptr) {
        return Nothing;
    }

    refreshLayout();
    TextParagraph& paragraph = m_document.paragraph(index);

    if (paragraph.layout != nullptr && paragraph.measured) {
        return *paragraph.layout;
    }

    std::string text = paragraph.text;

    if (m_password) {
        text.clear();

        for (std::size_t at = 0; at < paragraph.text.size(); at = nextGrapheme(paragraph.text, at)) {
            text += Dot;
        }
    }

    const TextStyle style = paragraphStyle();

    if (isComposing() && m_document.placeOf(m_caret).paragraph == index) {
        const Place caret = m_document.placeOf(m_caret);
        const std::size_t at = toDisplay(caret);
        std::array<TextSpan, 3> spans;
        spans[0].text = text.substr(0, at);
        spans[1].text = m_composition;
        spans[1].underline = true;
        spans[2].text = text.substr(at);
        paragraph.layout =
            std::make_unique<TextLayout>(layoutText(*collection, std::span<const TextSpan>(spans), style));
    }
    else if (!m_password && (m_syntax != nullptr || !paragraph.marks.empty())) {
        // U29: the colors of the syntax and the marks.
        highlightUpTo(index);
        const std::vector<TextSpan> spans = styledSpans(paragraph);
        paragraph.layout =
            std::make_unique<TextLayout>(layoutText(*collection, std::span<const TextSpan>(spans), style));
    }
    else {
        paragraph.layout = std::make_unique<TextLayout>(layoutText(*collection, text, style));
    }

    const TextLayout& layout = *paragraph.layout;
    // The width on one line, also when it wraps: the natural width does not follow the one given. The spaces at the end are
    // in it (not in the one of the layout): the caret goes after them.
    float left = 0;
    float natural = 0;

    for (const TextGrapheme& grapheme : layout.graphemes) {
        left = std::min(left, grapheme.x);
        natural += grapheme.width;
    }

    paragraph.left = m_wrapWidth > 0 ? 0 : left;
    ++m_layouts;
    m_document.setSize(index, natural, layout.size.height, true);
    return layout;
}

void TextEdit::measureAll() const
{
    for (std::size_t index = 0; index < m_document.paragraphCount(); ++index) {
        if (!m_document.paragraph(index).measured) {
            (void)layoutOf(index);
        }
    }
}

void TextEdit::polish()
{
    if (fonts() == nullptr) {
        // Laid out when the item enters a scene.
        return;
    }

    refreshLayout();

    if (m_document.size() <= SmallText) {
        measureAll();
    }

    setImplicitSize(m_document.width() + m_cursorWidth, float(m_document.height()));
    requestArrange();
    update();
}

void TextEdit::geometryChanged()
{
    Flickable::geometryChanged();

    if (wrapWidth() != m_wrapWidth) {
        requestPolish();
    }

    update();
}

void TextEdit::sceneChanged()
{
    if (scene() != nullptr) {
        // The fonts of the scene.
        layoutChanged();
    }
}

void TextEdit::layoutVisible()
{
    const double view = height();
    std::size_t first = 0;
    std::size_t last = 0;

    // U29: the colors of the syntax of what is seen before its layouts (a change of a line before may change them).
    if (m_syntax != nullptr) {
        highlightUpTo(m_document.paragraphAt(std::max(0.0, double(contentY()) - double(contentTop())) + view));
    }

    // What is laid out may be higher than its estimate, or lower: then others come into view.
    for (int turn = 0; turn < 100; ++turn) {
        const double top = std::max(0.0, double(contentY()) - double(contentTop()));
        first = m_document.paragraphAt(top);
        // What the view stays on: the first paragraph measured in it (the one read so far, when it scrolls back into
        // paragraphs not measured yet); at the start of the text, its start.
        std::size_t anchor = first;
        double y = m_document.topOf(first);

        if (top > 0) {
            for (std::size_t index = first; index < m_document.paragraphCount() && y < top + view; ++index) {
                if (m_document.paragraph(index).measured) {
                    anchor = index;
                    break;
                }

                y += double(m_document.paragraph(index).height());
            }
        }

        const double anchorTop = m_document.topOf(anchor);
        y = m_document.topOf(first);
        last = first;

        for (std::size_t index = first; index < m_document.paragraphCount() && y < top + view; ++index) {
            (void)layoutOf(index);
            y += double(m_document.paragraph(index).height());
            last = index;
        }

        const double distance = m_document.topOf(anchor) - anchorTop;

        if (distance == 0) {
            break;
        }

        updateExtent();
        shiftContent(1, float(distance));
    }

    if (m_layouts > MaximumLayouts) {
        m_document.dropLayouts(first > LayoutsAround ? first - LayoutsAround : 0, last + LayoutsAround);
        m_layouts = last - first + 1;
    }
}

void TextEdit::updateExtent()
{
    setContentExtent({m_wrapWidth > 0 ? width() : m_document.width() + m_cursorWidth, float(m_document.height())});
}

void TextEdit::arrange()
{
    if (fonts() != nullptr) {
        refreshLayout();

        // The paragraphs around the caret are measured when the view gets there: it moves again by what they differ.
        for (int turn = 0; turn < 20; ++turn) {
            layoutVisible();
            updateExtent();

            if (!m_reveal || !revealCaret()) {
                break;
            }
        }

        setImplicitSize(m_document.width() + m_cursorWidth, float(m_document.height()));

        if (std::exchange(m_reveal, false) && hasFocus()) {
            revealInAncestors(cursorRect());
        }
    }

    Flickable::arrange();
}

bool TextEdit::revealCaret()
{
    const CaretPlace caret = caretPlace();
    // The paragraph of the caret may have been measured for it.
    updateExtent();
    const auto position = [](double from, double to, double at, double view) {
        // The end first: of a line higher than the view the start is seen.
        return std::min(std::max(at, to - view), from);
    };
    const double top = double(contentTop());
    const Point target{float(position(double(caret.x), double(caret.x + m_cursorWidth), contentX(), width())),
                       float(position(caret.top + top, caret.top + top + double(caret.height), contentY(), height()))};
    const Point before{contentX(), contentY()};

    if (target.x != before.x || target.y != before.y) {
        setContentPosition(target);
    }

    return before.x != contentX() || before.y != contentY();
}

void TextEdit::showStart()
{
    if (!hasDefiniteWidth()) {
        return;
    }

    (void)implicitWidth();
    updateExtent();
    setContentPosition({isRightToLeft() ? maximumContentX() : 0, 0});
}

float TextEdit::contentTop() const
{
    const float extra = height() - float(m_document.height());

    if (extra <= 0 || m_verticalAlignment == VerticalAlignment::Top) {
        return 0;
    }

    return m_verticalAlignment == VerticalAlignment::Center ? extra / 2 : extra;
}

float TextEdit::paragraphLeft(const TextParagraph& paragraph) const
{
    if (m_wrapWidth > 0) {
        return 0;
    }

    const float extra = std::max(width() - m_cursorWidth, m_document.width()) - paragraph.width();
    const bool rightToLeft =
        paragraph.layout != nullptr && !paragraph.layout->lines.empty() && paragraph.layout->lines.front().rightToLeft;
    float offset = 0;

    switch (m_style.alignment) {
        case TextAlignment::Start:
        case TextAlignment::Justify:
            offset = rightToLeft ? extra : 0;
            break;
        case TextAlignment::End:
            offset = rightToLeft ? 0 : extra;
            break;
        case TextAlignment::Left:
            break;
        case TextAlignment::Right:
            offset = extra;
            break;
        case TextAlignment::Center:
            offset = extra / 2;
            break;
    }

    return offset - paragraph.left;
}

std::size_t TextEdit::toDisplay(const Place& place) const
{
    std::size_t offset = place.offset;

    if (m_password) {
        const std::string& text = m_document.paragraph(place.paragraph).text;
        std::size_t dots = 0;

        for (std::size_t at = 0; at < place.offset && at < text.size(); at = nextGrapheme(text, at)) {
            ++dots;
        }

        offset = dots * Dot.size();
    }

    if (isComposing()) {
        const Place caret = m_document.placeOf(m_caret);

        if (caret.paragraph == place.paragraph && place.offset > caret.offset) {
            offset += m_composition.size();
        }
    }

    return offset;
}

std::size_t TextEdit::fromDisplay(std::size_t paragraph, std::size_t offset) const
{
    const std::string& text = m_document.paragraph(paragraph).text;

    if (isComposing()) {
        const Place caret = m_document.placeOf(m_caret);

        if (caret.paragraph == paragraph) {
            const std::size_t start = toDisplay(caret);

            if (offset > start) {
                offset = std::max(start, offset - std::min(offset, m_composition.size()));
            }
        }
    }

    if (m_password) {
        std::size_t at = 0;

        for (std::size_t dots = offset / Dot.size(); dots > 0; --dots) {
            at = nextGrapheme(text, at);
        }

        return at;
    }

    return std::min(offset, text.size());
}

TextEdit::CaretPlace TextEdit::caretPlace(std::size_t position, bool upstream) const
{
    const Place place = m_document.placeOf(position);
    const TextLayout& layout = layoutOf(place.paragraph);
    std::size_t offset = toDisplay(place);

    if (isComposing() && position == m_caret) {
        offset += m_compositionEnd;
    }

    const TextCaret caret = layout.caretAt(offset, upstream);
    CaretPlace result;
    result.paragraph = place.paragraph;
    result.line = caret.line;
    result.x = caret.x + paragraphLeft(m_document.paragraph(place.paragraph));
    // After the spaces at the end of a full line the caret stays at its edge.
    const float content = m_wrapWidth > 0 ? width() : std::max(width(), m_document.width() + m_cursorWidth);
    result.x = std::clamp(result.x, 0.0f, std::max(0.0f, content - m_cursorWidth));
    result.top = m_document.topOf(place.paragraph) + double(caret.top);
    result.height = caret.height;
    return result;
}

TextEdit::CaretPlace TextEdit::caretPlace() const
{
    return caretPlace(m_caret, m_upstream);
}

Rect TextEdit::cursorRect() const
{
    (void)implicitWidth();
    const CaretPlace caret = caretPlace();
    return {caret.x - contentX(), float(caret.top - double(contentY())) + contentTop(), m_cursorWidth, caret.height};
}

Rect TextEdit::rectOf(std::size_t position) const
{
    (void)implicitWidth();
    const CaretPlace caret = caretPlace(std::min(position, m_document.size()), false);
    return {caret.x - contentX(), float(caret.top - double(contentY())) + contentTop(), m_cursorWidth, caret.height};
}

Rect TextEdit::textInputArea() const
{
    Rect area = cursorRect();

    if (isComposing()) {
        // From the start of what is composed: the candidates do not move while it grows.
        const Place place = m_document.placeOf(m_caret);
        const TextLayout& layout = layoutOf(place.paragraph);
        const std::size_t start = toDisplay(place);
        const TextCaret from = layout.caretAt(start);
        const TextCaret to = layout.caretAt(start + m_compositionEnd);

        if (from.line == to.line) {
            area.width += std::abs(to.x - from.x);
            area.x -= std::max(0.0f, to.x - from.x);
        }
    }

    return area.intersected(boundingRect());
}

float TextEdit::baselineOffset() const
{
    (void)implicitWidth();
    return contentTop() + m_baseline;
}

TextEdit::ContentHit TextEdit::hitParagraph(std::size_t index, Point point) const
{
    const TextLayout& layout = layoutOf(index);
    const TextLayout::Hit found = layout.hitAt({point.x - paragraphLeft(m_document.paragraph(index)), point.y});
    return {m_document.positionOf({index, fromDisplay(index, found.position)}), found.upstream};
}

TextEdit::ContentHit TextEdit::hit(Point point) const
{
    (void)implicitWidth();
    const double y = std::clamp(
        double(point.y) + double(contentY()) - double(contentTop()), 0.0, std::max(0.0, m_document.height() - 0.01));
    const std::size_t index = m_document.paragraphAt(y);
    return hitParagraph(index, {point.x + contentX(), float(y - m_document.topOf(index))});
}

std::size_t TextEdit::positionAt(Point point) const
{
    return hit(point).position;
}

// The drawing.

void TextEdit::paint(RenderList& list) const
{
    if (fonts() == nullptr) {
        return;
    }

    Rect clip = boundingRect();
    // Nothing is scrolled away on that side: the glyphs that go a little out of their place are not cut.
    const auto grow = [](float& start, float& length, bool before, bool after) {
        start -= before ? Overhang : 0;
        length += (before ? Overhang : 0) + (after ? Overhang : 0);
    };
    grow(clip.x, clip.width, contentX() <= 0, contentX() >= maximumContentX());
    grow(clip.y, clip.height, contentY() <= 0, contentY() >= maximumContentY());
    list.pushClip(clip);

    const float top = contentTop() - contentY();

    if (!m_placeholder.empty() && m_document.size() == 0 && !isComposing()) {
        if (m_placeholderLayout == nullptr || m_placeholderLayout->size.width != width()) {
            TextStyle style = m_style;
            style.color = m_placeholderColor;
            style.maxWidth = width();
            style.maxLines = 1;
            style.elide = TextElide::End;
            m_placeholderLayout = std::make_unique<TextLayout>(layoutText(*fonts(), m_placeholder, style));
        }

        list.drawText(*m_placeholderLayout, {0, top});
    }

    const double viewTop = std::max(0.0, double(contentY()) - double(contentTop()));
    std::size_t index = m_document.paragraphAt(viewTop);
    double y = m_document.topOf(index);
    const bool selection = hasSelection() && hasFocus() && !isComposing();
    const Color selectionColor =
        hasActiveFocus()
            ? m_selectionColor
            : Color{m_selectionColor.red, m_selectionColor.green, m_selectionColor.blue, m_selectionColor.alpha / 2};
    std::size_t start = selection ? m_document.positionOf({index, 0}) : 0;

    if (m_syntax != nullptr) {
        highlightUpTo(m_document.paragraphAt(viewTop + double(height())));
    }

    for (; index < m_document.paragraphCount() && y < viewTop + double(height()); ++index) {
        const TextLayout& layout = layoutOf(index);
        const TextParagraph& paragraph = m_document.paragraph(index);
        const Point origin{paragraphLeft(paragraph) - contentX(), float(y) + top};

        // U29: behind the marks that have a background.
        for (const TextMark& mark : paragraph.marks) {
            if (const auto& background = m_markStyles[mark.style].background; background && !m_password) {
                for (const Rect& rect :
                     layout.rangeRects(toDisplay({index, mark.start}), toDisplay({index, mark.end}))) {
                    Box box;
                    box.rect = {rect.x + origin.x, rect.y + origin.y, rect.width, rect.height};
                    box.fill = *background;
                    list.drawBox(box);
                }
            }
        }

        if (selection) {
            const std::size_t end = start + paragraph.text.size();

            if (selectionStart() <= end && selectionEnd() > start) {
                const std::size_t from = std::max(selectionStart(), start) - start;
                const std::size_t to = std::min(selectionEnd(), end) - start;

                for (const Rect& rect : layout.rangeRects(toDisplay({index, from}), toDisplay({index, to}))) {
                    Box box;
                    box.rect = {rect.x + origin.x, rect.y + origin.y, rect.width, rect.height};
                    box.fill = selectionColor;
                    list.drawBox(box);
                }

                if (selectionEnd() > end) {
                    // The line feed is selected too.
                    const TextCaret after = layout.caretAt(toDisplay({index, paragraph.text.size()}));
                    const bool rightToLeft = layout.lines.back().rightToLeft;
                    Box box;
                    box.rect = {after.x + origin.x - (rightToLeft ? m_characterWidth : 0),
                                after.top + origin.y,
                                m_characterWidth,
                                after.height};
                    box.fill = selectionColor;
                    list.drawBox(box);
                }
            }

            start = end + 1;
        }

        list.drawText(layout, origin);

        if (isComposing() && m_compositionEnd > m_compositionStart) {
            // The part being converted: a thicker line under it.
            if (const Place caret = m_document.placeOf(m_caret); caret.paragraph == index) {
                const std::size_t at = toDisplay(caret);

                for (const Rect& rect : layout.rangeRects(at + m_compositionStart, at + m_compositionEnd)) {
                    Box box;
                    box.rect = {rect.x + origin.x, rect.bottom() + origin.y - 2, rect.width, 2};
                    box.fill = m_style.color;
                    list.drawBox(box);
                }
            }
        }

        y += double(paragraph.height());
    }

    // U26: where a text dragged over it would go.
    if (m_dropCaret && *m_dropCaret <= m_document.size()) {
        const CaretPlace caret = caretPlace(*m_dropCaret, false);
        Box box;
        box.rect = {caret.x - contentX(), float(caret.top) + top, std::max(m_cursorWidth, 1.5f), caret.height};
        box.fill = m_cursorColor.value_or(m_style.color);
        list.drawBox(box);
    }

    if (m_caretShown && hasActiveFocus() && m_cursorWidth > 0) {
        const CaretPlace caret = caretPlace();
        Box box;
        box.rect = {caret.x - contentX(), float(caret.top) + top, m_cursorWidth, caret.height};
        box.fill = m_cursorColor.value_or(m_style.color);
        list.drawBox(box);
    }

    list.popClip();
}

void TextEdit::accessible(AccessibleInfo& info) const
{
    Flickable::accessible(info);
    info.role = AccessibleRole::TextInput;

    if (m_password) {
        info.states |= accessible::Password;

        for (std::size_t at = 0; at < m_document.size(); at = next(at)) {
            info.value += Dot;
        }
    }
    else {
        info.value = text();
    }

    info.placeholder = m_placeholder;

    if (m_multiline) {
        info.states |= accessible::Multiline;
    }

    if (m_readOnly) {
        info.states |= accessible::ReadOnly;
    }
    else {
        info.add(AccessibleAction::SetValue);
        info.add(AccessibleAction::ReplaceSelection);
    }
}

bool TextEdit::accessibleAction(const AccessibleActionRequest& request)
{
    if (m_readOnly) {
        return false;
    }

    switch (request.action) {
        case AccessibleAction::SetValue:
            selectAll();
            insert(request.value);
            return true;
        case AccessibleAction::ReplaceSelection:
            insert(request.value);
            return true;
        default:
            return false;
    }
}

void TextEdit::describe(ItemDescription& description) const
{
    Flickable::describe(description);

    if (m_password) {
        for (std::size_t at = 0; at < m_document.size(); at = next(at)) {
            description.text += Dot;
        }
    }
    else {
        description.text = text();
    }

    if (hasFocus()) {
        const std::string start = std::to_string(m_document.characterOf(selectionStart()));
        description.states.push_back(hasSelection() ? "selection=" + start + "-" +
                                                          std::to_string(m_document.characterOf(selectionEnd()))
                                                    : "cursor=" + start);
    }

    if (isComposing()) {
        description.states.push_back("composing=" + m_composition);
    }

    if (m_readOnly) {
        description.states.emplace_back("read-only");
    }

    if (m_password) {
        description.states.emplace_back("password");
    }

    auto& properties = description.properties;

    if (!m_multiline) {
        properties.emplace_back("multiline", "false");
    }

    if (!m_placeholder.empty()) {
        properties.emplace_back("placeholder", "\"" + m_placeholder + "\"");
    }

    if (m_maximumLength != 0) {
        properties.emplace_back("maximumLength", std::to_string(m_maximumLength));
    }

    if (!m_mask.empty()) {
        properties.emplace_back("mask", m_mask);
    }

    const TextStyle defaults;

    if (m_style.color != defaults.color) {
        properties.emplace_back("color", formatColor(m_style.color));
    }

    if (m_style.size != defaults.size) {
        properties.emplace_back("size", formatNumber(m_style.size));
    }

    if (m_style.wrap == TextWrap::None && m_multiline) {
        properties.emplace_back("wrap", "none");
    }
}
} // namespace ikizama::gui
