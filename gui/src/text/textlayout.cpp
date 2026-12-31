#include "text/textlayout.h"

#include "text/fontcollection.h"
#include "text/fontimpl.h"
#include "text/linebreak.h"

#include <unicode/brkiter.h>
#include <unicode/ubidi.h>
#include <unicode/uchar.h>
#include <unicode/uscript.h>
#include <unicode/utf8.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>

namespace ikizama::gui {

namespace {

constexpr float Unlimited = std::numeric_limits<float>::infinity();

// The text of the spans in UTF-16 (for ICU and HarfBuzz), with the byte offset in the UTF-8 of every code unit.
struct Source
{
    std::u16string units;
    // byteOf[unit], and the length of the text in bytes at the end.
    std::vector<std::size_t> byteOf;
    std::vector<std::uint32_t> spanOf;
};

Source readSpans(std::span<const TextSpan> spans, std::string& text)
{
    Source source;

    for (std::size_t s = 0; s < spans.size(); ++s) {
        const std::string& piece = spans[s].text;
        const std::size_t base = text.size();
        text += piece;
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(piece.data());
        const auto length = std::int32_t(piece.size());
        std::int32_t i = 0;

        while (i < length) {
            const std::int32_t start = i;
            UChar32 c = 0;
            U8_NEXT(bytes, i, length, c);

            if (c < 0) {
                c = 0xfffd;
            }

            const auto append = [&](char16_t unit) {
                source.units.push_back(unit);
                source.byteOf.push_back(base + std::size_t(start));
                source.spanOf.push_back(std::uint32_t(s));
            };

            if (c > 0xffff) {
                append(char16_t(U16_LEAD(c)));
                append(char16_t(U16_TRAIL(c)));
            }
            else {
                append(char16_t(c));
            }
        }
    }

    source.byteOf.push_back(text.size());
    return source;
}

char32_t codePointAt(const std::u16string& units, std::size_t offset)
{
    UChar32 c = 0;
    U16_GET(units.data(), 0, offset, units.size(), c);
    return char32_t(c);
}

std::u32string codePoints(const std::u16string& units, std::size_t start, std::size_t end)
{
    std::u32string result;

    for (std::size_t i = start; i < end;) {
        UChar32 c = 0;
        U16_NEXT(units.data(), i, end, c);
        result.push_back(char32_t(c));
    }

    return result;
}

// The boundaries of the grapheme clusters (extended, UAX #29) in code units; the length of the text last.
std::vector<std::size_t> graphemeBoundaries(const std::u16string& units)
{
    std::vector<std::size_t> starts{0};

    if (units.empty()) {
        return starts;
    }

    thread_local std::unique_ptr<icu::BreakIterator> iterator = [] {
        UErrorCode status = U_ZERO_ERROR;
        std::unique_ptr<icu::BreakIterator> created(
            icu::BreakIterator::createCharacterInstance(icu::Locale::getRoot(), status));
        return U_SUCCESS(status) ? std::move(created) : nullptr;
    }();

    if (iterator != nullptr) {
        UErrorCode status = U_ZERO_ERROR;
        UText* text = utext_openUChars(nullptr, units.data(), int64_t(units.size()), &status);
        iterator->setText(text, status);

        for (int32_t p = iterator->next(); p != icu::BreakIterator::DONE; p = iterator->next()) {
            starts.push_back(std::size_t(p));
        }

        utext_close(text);
        iterator->setText(icu::UnicodeString());
    }
    else {
        for (std::size_t i = 0; i < units.size();) {
            U16_FWD_1(units.data(), i, units.size());
            starts.push_back(i);
        }
    }

    if (starts.back() != units.size()) {
        starts.push_back(units.size());
    }

    return starts;
}

UScriptCode scriptOf(char32_t c)
{
    UErrorCode status = U_ZERO_ERROR;
    const UScriptCode script = uscript_getScript(UChar32(c), &status);
    return U_SUCCESS(status) ? script : USCRIPT_COMMON;
}

struct Grapheme
{
    std::size_t start = 0;
    std::size_t end = 0;
    std::uint32_t span = 0;
    std::uint8_t level = 0;
    bool lineFeed = false;
    bool tab = false;
    bool space = false;
    std::uint16_t font = 0;
    // The style of its span: an index in the stacks.
    std::uint16_t stack = 0;
    UScriptCode script = USCRIPT_COMMON;
    std::uint32_t paragraph = 0;
};

struct ShapedGlyph
{
    std::uint32_t glyph = 0;
    std::uint16_t font = 0;
    std::uint32_t grapheme = 0;
    // From the left of its unit, y down.
    float x = 0;
    float y = 0;
};

// The pieces that lines are made of: a grapheme, or the graphemes of a ligature (a cluster of the shaping), or an
// ellipsis.
struct Unit
{
    std::uint32_t firstGrapheme = 0;
    std::uint32_t endGrapheme = 0;
    std::uint32_t firstGlyph = 0;
    std::uint32_t glyphCount = 0;
    float advance = 0;
    std::uint8_t level = 0;
    bool space = false;
    bool lineFeed = false;
    bool ellipsis = false;
    // The span of an ellipsis (the others take the spans of their graphemes).
    std::uint32_t span = 0;
};

struct Line
{
    std::vector<std::uint32_t> units;
    std::uint32_t firstGrapheme = 0;
    std::uint32_t endGrapheme = 0;
    // The last line of its paragraph (justified lines are the others).
    bool endsParagraph = false;
    bool rightToLeft = false;
    bool elided = false;
};

class Layouter
{
public:
    Layouter(FontCollection& collection, std::span<const TextSpan> spans, const TextStyle& style)
        : m_collection(collection)
        , m_spans(spans)
        , m_style(style)
    {
    }

    TextLayout run()
    {
        m_layout.fontSize = m_style.size;
        m_source = readSpans(m_spans, m_layout.text);
        m_baseStack = stackFor(m_style.weight, m_style.italic);
        readGraphemes();
        resolveBidi();
        chooseFonts();
        shape();
        breakLines();
        limitLines();
        place();
        return std::move(m_layout);
    }

private:
    // The stack of a weight and a style (an index in m_stacks).
    std::uint16_t stackFor(float weight, bool italic)
    {
        for (std::size_t i = 0; i < m_stackKeys.size(); ++i) {
            if (m_stackKeys[i] == std::pair{weight, italic}) {
                return std::uint16_t(i);
            }
        }

        m_stackKeys.emplace_back(weight, italic);
        m_stacks.push_back(m_collection.stack(m_style.families, weight, italic));
        return std::uint16_t(m_stacks.size() - 1);
    }

    std::uint16_t fontIndex(const std::shared_ptr<Font>& font)
    {
        for (std::size_t i = 0; i < m_layout.fonts.size(); ++i) {
            if (m_layout.fonts[i] == font) {
                return std::uint16_t(i);
            }
        }

        m_layout.fonts.push_back(font);
        return std::uint16_t(m_layout.fonts.size() - 1);
    }

    [[nodiscard]] const Font* primary() const
    {
        const FontStack& stack = *m_stacks[m_baseStack];
        return stack.fonts().empty() ? nullptr : stack.primary().get();
    }

    // The scale from the units of a font to logical units.
    [[nodiscard]] float unitScale(const Font& font) const
    {
        return m_style.size / float(font.face().impl().unitsPerEm);
    }

    void readGraphemes()
    {
        const std::vector<std::size_t> boundaries = graphemeBoundaries(m_source.units);

        for (std::size_t g = 0; g + 1 < boundaries.size(); ++g) {
            Grapheme grapheme;
            grapheme.start = boundaries[g];
            grapheme.end = boundaries[g + 1];
            grapheme.span = m_source.spanOf[grapheme.start];
            const char32_t first = codePointAt(m_source.units, grapheme.start);
            grapheme.lineFeed = isLineFeed(first);
            grapheme.tab = first == U'\t';
            grapheme.space = grapheme.lineFeed || u_isUWhiteSpace(UChar32(first)) != 0;
            const TextSpan& span = m_spans[grapheme.span];
            grapheme.stack = stackFor(span.weight.value_or(m_style.weight), span.italic.value_or(m_style.italic));
            grapheme.script = scriptOf(first);
            m_graphemes.push_back(grapheme);
        }
    }

    void resolveBidi()
    {
        if (m_source.units.empty()) {
            return;
        }

        UErrorCode status = U_ZERO_ERROR;
        UBiDi* bidi = ubidi_open();
        const UBiDiLevel paragraphLevel = m_style.direction == TextDirection::LeftToRight   ? 0
                                          : m_style.direction == TextDirection::RightToLeft ? 1
                                                                                            : UBIDI_DEFAULT_LTR;
        ubidi_setPara(bidi,
                      reinterpret_cast<const UChar*>(m_source.units.data()),
                      int32_t(m_source.units.size()),
                      paragraphLevel,
                      nullptr,
                      &status);
        const UBiDiLevel* levels = U_SUCCESS(status) ? ubidi_getLevels(bidi, &status) : nullptr;

        if (U_SUCCESS(status) && levels != nullptr) {
            const int32_t count = ubidi_countParagraphs(bidi);

            for (int32_t p = 0; p < count; ++p) {
                int32_t start = 0;
                int32_t limit = 0;
                UBiDiLevel level = 0;
                ubidi_getParagraphByIndex(bidi, p, &start, &limit, &level, &status);
                m_paragraphRtl.push_back((level & 1) != 0);
            }

            std::uint32_t paragraph = 0;

            for (Grapheme& grapheme : m_graphemes) {
                grapheme.level = levels[grapheme.start];
                grapheme.paragraph = paragraph;

                // The separator ends its paragraph.
                if (grapheme.lineFeed && paragraph + 1 < m_paragraphRtl.size()) {
                    ++paragraph;
                }
            }
        }

        ubidi_close(bidi);
    }

    void chooseFonts()
    {
        if (primary() == nullptr) {
            return;
        }

        for (Grapheme& grapheme : m_graphemes) {
            const std::u32string cluster = codePoints(m_source.units, grapheme.start, grapheme.end);
            grapheme.font = fontIndex(m_stacks[grapheme.stack]->select(cluster));
        }

        // The common characters (punctuation, spaces, digits) and the combining ones take the script before them (or
        // after them at the start): a run is not cut by them.
        UScriptCode previous = USCRIPT_COMMON;

        for (Grapheme& grapheme : m_graphemes) {
            if (grapheme.script == USCRIPT_COMMON || grapheme.script == USCRIPT_INHERITED) {
                grapheme.script = previous;
            }
            else {
                previous = grapheme.script;
            }
        }

        UScriptCode next = USCRIPT_COMMON;

        for (std::size_t g = m_graphemes.size(); g-- > 0;) {
            if (m_graphemes[g].script == USCRIPT_COMMON) {
                m_graphemes[g].script = next;
            }
            else {
                next = m_graphemes[g].script;
            }
        }
    }

    [[nodiscard]] float spaceAdvance() const
    {
        const Font* font = primary();
        auto* harfbuzz = static_cast<hb_font_t*>(font->harfbuzz());
        hb_codepoint_t glyph = 0;

        if (hb_font_get_nominal_glyph(harfbuzz, U' ', &glyph) == 0) {
            return m_style.size / 4;
        }

        return float(hb_font_get_glyph_h_advance(harfbuzz, glyph)) * unitScale(*font);
    }

    void shape()
    {
        if (primary() == nullptr) {
            // No font at all: every grapheme an empty unit.
            for (std::uint32_t g = 0; g < m_graphemes.size(); ++g) {
                Unit unit;
                unit.firstGrapheme = g;
                unit.endGrapheme = g + 1;
                unit.level = m_graphemes[g].level;
                unit.space = m_graphemes[g].space;
                unit.lineFeed = m_graphemes[g].lineFeed;
                m_units.push_back(unit);
            }

            return;
        }

        hb_buffer_t* buffer = hb_buffer_create();
        const hb_language_t language =
            m_style.locale.empty() ? HB_LANGUAGE_INVALID : hb_language_from_string(m_style.locale.c_str(), -1);
        std::vector<hb_feature_t> features;

        if (m_style.letterSpacing != 0) {
            for (const char* tag : {"liga", "clig", "dlig", "hlig"}) {
                hb_feature_t feature{};
                hb_feature_from_string(tag, -1, &feature);
                feature.value = 0;
                features.push_back(feature);
            }
        }

        const auto count = std::uint32_t(m_graphemes.size());

        for (std::uint32_t g = 0; g < count;) {
            const Grapheme& first = m_graphemes[g];

            if (first.lineFeed || first.tab) {
                Unit unit;
                unit.firstGrapheme = g;
                unit.endGrapheme = g + 1;
                unit.level = first.level;
                unit.space = true;
                unit.lineFeed = first.lineFeed;
                unit.advance = first.tab ? spaceAdvance() * m_style.tabSize : 0;
                m_units.push_back(unit);
                ++g;
                continue;
            }

            std::uint32_t end = g + 1;

            while (end < count && !m_graphemes[end].lineFeed && !m_graphemes[end].tab &&
                   m_graphemes[end].font == first.font && m_graphemes[end].script == first.script &&
                   m_graphemes[end].level == first.level && m_graphemes[end].paragraph == first.paragraph) {
                ++end;
            }

            shapeRun(buffer, language, features, g, end);
            g = end;
        }

        hb_buffer_destroy(buffer);
    }

    void shapeRun(hb_buffer_t* buffer,
                  hb_language_t language,
                  const std::vector<hb_feature_t>& features,
                  std::uint32_t first,
                  std::uint32_t end)
    {
        const Grapheme& head = m_graphemes[first];
        const Font& font = *m_layout.fonts[head.font];
        const float scale = unitScale(font);
        const bool rtl = (head.level & 1) != 0;
        const std::size_t start = head.start;
        const std::size_t stop = m_graphemes[end - 1].end;

        hb_buffer_clear_contents(buffer);
        // The whole text is the context of the run (the joining of Arabic across a change of font).
        hb_buffer_add_utf16(buffer,
                            reinterpret_cast<const uint16_t*>(m_source.units.data()),
                            int(m_source.units.size()),
                            unsigned(start),
                            int(stop - start));
        hb_buffer_set_direction(buffer, rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
        hb_buffer_set_script(buffer, hb_script_from_string(uscript_getShortName(head.script), -1));

        if (language != HB_LANGUAGE_INVALID) {
            hb_buffer_set_language(buffer, language);
        }

        hb_shape(static_cast<hb_font_t*>(font.harfbuzz()), buffer, features.data(), unsigned(features.size()));
        unsigned int glyphCount = 0;
        const hb_glyph_info_t* infos = hb_buffer_get_glyph_infos(buffer, &glyphCount);
        const hb_glyph_position_t* positions = hb_buffer_get_glyph_positions(buffer, nullptr);

        // The grapheme of every glyph; a grapheme without glyphs belongs to the unit before it (a ligature).
        std::vector<std::uint32_t> graphemeOfGlyph(glyphCount);
        std::vector<bool> hasGlyph(end - first, false);

        for (unsigned int i = 0; i < glyphCount; ++i) {
            std::uint32_t g = first;
            // The graphemes of the run are few on average: a binary search.
            std::uint32_t low = first;
            std::uint32_t high = end;

            while (low + 1 < high) {
                const std::uint32_t middle = (low + high) / 2;

                if (m_graphemes[middle].start <= infos[i].cluster) {
                    low = middle;
                }
                else {
                    high = middle;
                }
            }

            g = low;
            graphemeOfGlyph[i] = g;
            hasGlyph[g - first] = true;
        }

        const auto firstUnit = std::uint32_t(m_units.size());
        std::vector<std::uint32_t> unitOf(end - first);

        for (std::uint32_t g = first; g < end; ++g) {
            if (g == first || hasGlyph[g - first]) {
                Unit unit;
                unit.firstGrapheme = g;
                unit.level = head.level;
                unit.space = true;
                m_units.push_back(unit);
            }

            Unit& unit = m_units.back();
            unit.endGrapheme = g + 1;
            unit.space = unit.space && m_graphemes[g].space;
            unit.advance += m_style.letterSpacing;
            unitOf[g - first] = std::uint32_t(m_units.size() - 1);
        }

        // The glyphs of a unit follow each other in the output (visual order): their pen from the left of the unit.
        for (unsigned int i = 0; i < glyphCount; ++i) {
            Unit& unit = m_units[unitOf[graphemeOfGlyph[i] - first]];

            if (unit.glyphCount == 0) {
                unit.firstGlyph = std::uint32_t(m_glyphs.size());
            }

            const float advance = float(positions[i].x_advance) * scale;
            ShapedGlyph glyph;
            glyph.glyph = infos[i].codepoint;
            glyph.font = head.font;
            glyph.grapheme = graphemeOfGlyph[i];
            glyph.x = (unit.advance - m_style.letterSpacing * float(unit.endGrapheme - unit.firstGrapheme)) +
                      float(positions[i].x_offset) * scale;
            glyph.y = -float(positions[i].y_offset) * scale;
            // The pen of the unit so far (letter spacing left out) is in advance until the end.
            unit.advance += advance;
            ++unit.glyphCount;
            m_glyphs.push_back(glyph);
        }

        // The glyphs start at the left of their unit; the letter spacing goes on the side the text goes to: after the
        // glyphs left to right, before them (on their left) right to left.
        if (rtl && m_style.letterSpacing != 0) {
            for (std::uint32_t u = firstUnit; u < m_units.size(); ++u) {
                const Unit& unit = m_units[u];
                const float spacing = m_style.letterSpacing * float(unit.endGrapheme - unit.firstGrapheme);

                for (std::uint32_t i = unit.firstGlyph; i < unit.firstGlyph + unit.glyphCount; ++i) {
                    m_glyphs[i].x += spacing;
                }
            }
        }
    }

    // The width of units [first, end) with the white space at their end left out.
    [[nodiscard]] float contentWidth(const std::vector<std::uint32_t>& units, std::size_t first, std::size_t end) const
    {
        while (end > first && m_units[units[end - 1]].space) {
            --end;
        }

        float width = 0;

        for (std::size_t i = first; i < end; ++i) {
            width += m_units[units[i]].advance;
        }

        return width;
    }

    [[nodiscard]] float contentWidth(std::uint32_t first, std::uint32_t end) const
    {
        while (end > first && m_units[end - 1].space) {
            --end;
        }

        return m_prefix[end] - m_prefix[first];
    }

    [[nodiscard]] bool singleLineElision() const
    {
        return m_style.elide != TextElide::None && m_style.maxLines == 1;
    }

    void breakLines()
    {
        const auto unitCount = std::uint32_t(m_units.size());
        m_prefix.assign(unitCount + 1, 0);

        for (std::uint32_t u = 0; u < unitCount; ++u) {
            m_prefix[u + 1] = m_prefix[u] + m_units[u].advance;
        }

        // The unit starting at every code unit.
        std::vector<std::int32_t> unitAt(m_source.units.size() + 1, -1);

        for (std::uint32_t u = 0; u < unitCount; ++u) {
            unitAt[m_graphemes[m_units[u].firstGrapheme].start] = std::int32_t(u);
        }

        unitAt[m_source.units.size()] = std::int32_t(unitCount);
        struct Break
        {
            std::uint32_t unit;
            bool mandatory;
        };
        std::vector<Break> breaks;

        for (const LineBreak& lineBreak :
             lineBreaks(m_source.units, m_style.locale, m_style.lineBreak == LineBreakRules::Strict)) {
            if (const std::int32_t unit = unitAt[lineBreak.offset]; unit >= 0) {
                breaks.push_back({std::uint32_t(unit), lineBreak.mandatory});
            }
        }

        const bool wrapping = m_style.wrap == TextWrap::Word && m_style.maxWidth > 0 && !singleLineElision();
        const float limit = wrapping ? m_style.maxWidth * (1 + 1e-5f) : Unlimited;

        std::vector<std::pair<std::uint32_t, std::uint32_t>> ranges;
        std::uint32_t start = 0;
        std::optional<std::uint32_t> fit;

        for (std::size_t b = 0; b < breaks.size();) {
            const Break current = breaks[b];

            if (current.unit <= start) {
                ++b;
                continue;
            }

            if (contentWidth(start, current.unit) > limit) {
                if (fit) {
                    ranges.emplace_back(start, *fit);
                    start = *fit;
                    fit.reset();
                    continue;
                }

                // A piece without opportunities wider than the line: cut between units, one at least.
                std::uint32_t cut = start + 1;

                while (cut < current.unit && contentWidth(start, cut + 1) <= limit) {
                    ++cut;
                }

                ranges.emplace_back(start, cut);
                start = cut;
                continue;
            }

            fit = current.unit;

            if (current.mandatory) {
                ranges.emplace_back(start, current.unit);
                start = current.unit;
                fit.reset();
            }

            ++b;
        }

        if (start < unitCount || ranges.empty()) {
            ranges.emplace_back(start, unitCount);
        }

        // After a final line feed, an empty line (where the caret goes).
        if (unitCount > 0 && m_units.back().lineFeed && ranges.back().second == unitCount &&
            ranges.back().first < unitCount) {
            ranges.emplace_back(unitCount, unitCount);
        }

        for (std::size_t r = 0; r < ranges.size(); ++r) {
            const auto [first, end] = ranges[r];
            Line line;

            for (std::uint32_t u = first; u < end; ++u) {
                line.units.push_back(u);
            }

            const auto graphemeCount = std::uint32_t(m_graphemes.size());
            line.firstGrapheme = first < unitCount ? m_units[first].firstGrapheme : graphemeCount;
            line.endGrapheme = end < unitCount ? m_units[end].firstGrapheme : graphemeCount;
            line.endsParagraph = r + 1 == ranges.size() || (end > first && m_units[end - 1].lineFeed);

            if (line.firstGrapheme < graphemeCount) {
                line.rightToLeft = m_paragraphRtl[m_graphemes[line.firstGrapheme].paragraph];
            }
            else if (!m_paragraphRtl.empty()) {
                line.rightToLeft = m_paragraphRtl.back();
            }
            else {
                line.rightToLeft = m_style.direction == TextDirection::RightToLeft;
            }

            m_lines.push_back(std::move(line));
        }
    }

    // A unit with the ellipsis, in the style of a span and the direction of a paragraph.
    std::uint32_t ellipsisUnit(std::uint32_t span, bool rightToLeft)
    {
        Unit unit;
        unit.ellipsis = true;
        unit.span = span;
        unit.level = rightToLeft ? 1 : 0;
        unit.firstGrapheme = unit.endGrapheme = 0;
        const TextSpan& textSpan = m_spans[span];
        const FontStack& stack =
            *m_stacks[stackFor(textSpan.weight.value_or(m_style.weight), textSpan.italic.value_or(m_style.italic))];
        std::shared_ptr<Font> font = stack.fonts().empty() ? nullptr : stack.select(U"…");

        if (font) {
            const bool hasEllipsis = font->hasCharacter(U'…');
            hb_buffer_t* buffer = hb_buffer_create();
            hb_buffer_add_utf8(buffer, hasEllipsis ? "…" : "...", -1, 0, -1);
            hb_buffer_set_direction(buffer, HB_DIRECTION_LTR);
            hb_buffer_set_script(buffer, HB_SCRIPT_COMMON);
            hb_shape(static_cast<hb_font_t*>(font->harfbuzz()), buffer, nullptr, 0);
            unsigned int count = 0;
            const hb_glyph_info_t* infos = hb_buffer_get_glyph_infos(buffer, &count);
            const hb_glyph_position_t* positions = hb_buffer_get_glyph_positions(buffer, nullptr);
            const std::uint16_t index = fontIndex(font);
            const float scale = unitScale(*font);
            unit.firstGlyph = std::uint32_t(m_glyphs.size());

            for (unsigned int i = 0; i < count; ++i) {
                ShapedGlyph glyph;
                glyph.glyph = infos[i].codepoint;
                glyph.font = index;
                glyph.grapheme = std::numeric_limits<std::uint32_t>::max();
                glyph.x = unit.advance + float(positions[i].x_offset) * scale;
                glyph.y = -float(positions[i].y_offset) * scale;
                unit.advance += float(positions[i].x_advance) * scale;
                m_glyphs.push_back(glyph);
            }

            unit.glyphCount = count;
            hb_buffer_destroy(buffer);
        }

        m_units.push_back(unit);
        return std::uint32_t(m_units.size() - 1);
    }

    [[nodiscard]] std::uint32_t spanOfUnit(std::uint32_t unit) const
    {
        const Unit& u = m_units[unit];
        return u.ellipsis ? u.span : m_graphemes[u.firstGrapheme].span;
    }

    // Replaces part of a line by an ellipsis so that it fits the limit (forced: even when it fits, the text goes on
    // after it).
    void elide(Line& line, TextElide mode, float limit, bool forced)
    {
        std::vector<std::uint32_t>& units = line.units;
        // The line feed at its end is kept out.
        std::vector<std::uint32_t> tail;

        while (!units.empty() && m_units[units.back()].lineFeed) {
            tail.insert(tail.begin(), units.back());
            units.pop_back();
        }

        const float width = contentWidth(units, 0, units.size());

        if (!forced && width <= limit * (1 + 1e-5f)) {
            units.insert(units.end(), tail.begin(), tail.end());
            return;
        }

        if (units.empty() && !forced) {
            return;
        }

        if (mode == TextElide::None) {
            mode = TextElide::End;
        }

        const std::uint32_t spanAtCut =
            units.empty() ? 0 : spanOfUnit(mode == TextElide::Start ? units.front() : units.back());
        const std::uint32_t ellipsis = ellipsisUnit(spanAtCut, line.rightToLeft);
        const float room = std::max(0.0f, limit - m_units[ellipsis].advance);
        std::vector<std::uint32_t> kept;
        auto trimEnd = [&](std::vector<std::uint32_t>& list) {
            while (!list.empty() && m_units[list.back()].space) {
                list.pop_back();
            }
        };

        if (mode == TextElide::End) {
            float used = 0;

            for (const std::uint32_t unit : units) {
                if (used + m_units[unit].advance > room * (1 + 1e-5f)) {
                    break;
                }

                used += m_units[unit].advance;
                kept.push_back(unit);
            }

            trimEnd(kept);
            kept.push_back(ellipsis);
        }
        else if (mode == TextElide::Start) {
            float used = 0;
            std::vector<std::uint32_t> suffix;

            for (std::size_t i = units.size(); i-- > 0;) {
                if (used + m_units[units[i]].advance > room * (1 + 1e-5f)) {
                    break;
                }

                used += m_units[units[i]].advance;
                suffix.push_back(units[i]);
            }

            while (!suffix.empty() && m_units[suffix.back()].space) {
                suffix.pop_back();
            }

            kept.push_back(ellipsis);
            kept.insert(kept.end(), suffix.rbegin(), suffix.rend());
        }
        else {
            float used = 0;
            std::size_t left = 0;

            while (left < units.size() && used + m_units[units[left]].advance <= room / 2 * (1 + 1e-5f)) {
                used += m_units[units[left]].advance;
                ++left;
            }

            std::size_t right = units.size();

            while (right > left && used + m_units[units[right - 1]].advance <= room * (1 + 1e-5f)) {
                used += m_units[units[right - 1]].advance;
                --right;
            }

            kept.assign(units.begin(), units.begin() + std::ptrdiff_t(left));
            trimEnd(kept);
            kept.push_back(ellipsis);
            std::size_t from = right;

            while (from < units.size() && m_units[units[from]].space) {
                ++from;
            }

            kept.insert(kept.end(), units.begin() + std::ptrdiff_t(from), units.end());
        }

        // The graphemes left out are hidden.
        for (const std::uint32_t unit : units) {
            if (std::find(kept.begin(), kept.end(), unit) == kept.end()) {
                for (std::uint32_t g = m_units[unit].firstGrapheme; g < m_units[unit].endGrapheme; ++g) {
                    m_hidden[g] = true;
                }
            }
        }

        kept.insert(kept.end(), tail.begin(), tail.end());
        units = std::move(kept);
        line.elided = true;
        m_layout.elided = true;
    }

    void limitLines()
    {
        m_hidden.assign(m_graphemes.size(), false);
        const float limit = m_style.maxWidth > 0 ? m_style.maxWidth : Unlimited;

        if (m_style.maxLines > 0 && m_lines.size() > std::size_t(m_style.maxLines)) {
            const std::size_t keep = std::size_t(m_style.maxLines);

            for (std::size_t l = keep; l < m_lines.size(); ++l) {
                for (std::uint32_t g = m_lines[l].firstGrapheme; g < m_lines[l].endGrapheme; ++g) {
                    m_hidden[g] = true;
                }
            }

            m_lines.resize(keep);
            m_layout.elided = true;
            Line& last = m_lines.back();

            if (m_style.elide != TextElide::None) {
                elide(last, singleLineElision() ? m_style.elide : TextElide::End, limit, true);
            }

            // The graphemes of the dropped lines belong to the last line, hidden.
            last.endGrapheme = std::uint32_t(m_graphemes.size());
            last.endsParagraph = true;
        }

        if (m_style.elide != TextElide::None && limit < Unlimited) {
            const bool wrapping = m_style.wrap == TextWrap::Word && !singleLineElision();

            for (Line& line : m_lines) {
                if (!line.elided && !wrapping) {
                    elide(line, m_style.elide, limit, false);
                }
            }
        }
    }

    [[nodiscard]] Color colorOf(std::uint32_t span) const
    {
        return span < m_spans.size() && m_spans[span].color ? *m_spans[span].color : m_style.color;
    }

    void place()
    {
        const Font* font = primary();
        const FontMetrics metrics = font != nullptr ? font->metrics() : FontMetrics{0.8f, 0.2f, 0, 0.1f, 0.05f, 0.3f};
        const float size = m_style.size;
        const float glyphHeight = (metrics.ascender + metrics.descender) * size;
        const float lineHeight = m_style.lineHeight ? *m_style.lineHeight * size
                                                    : (metrics.ascender + metrics.descender + metrics.lineGap) * size;

        // The units of every line in visual order, at their x from the left of the line.
        struct Placed
        {
            std::vector<std::uint32_t> visual;
            std::vector<float> x;
            std::vector<float> width;
            float left = 0;
            float right = 0;
            // The number of units at the end of the line (logical) that hang: white space.
            std::size_t hanging = 0;
        };
        std::vector<Placed> placed(m_lines.size());
        float widest = 0;

        for (std::size_t l = 0; l < m_lines.size(); ++l) {
            const Line& line = m_lines[l];
            Placed& p = placed[l];
            const std::size_t count = line.units.size();
            std::vector<UBiDiLevel> levels(count);
            const UBiDiLevel paragraphLevel = line.rightToLeft ? 1 : 0;

            for (std::size_t i = 0; i < count; ++i) {
                levels[i] = m_units[line.units[i]].level;
            }

            // UAX #9 L1: the white space at the end of a line takes the level of the paragraph.
            for (std::size_t i = count; i-- > 0 && m_units[line.units[i]].space;) {
                levels[i] = paragraphLevel;
                ++p.hanging;
            }

            for (std::size_t i = 0; i < count; ++i) {
                if (m_units[line.units[i]].ellipsis) {
                    levels[i] = paragraphLevel;
                }
            }

            std::vector<int32_t> order(count);

            if (count > 0) {
                ubidi_reorderVisual(levels.data(), int32_t(count), order.data());
            }

            p.visual.resize(count);
            p.x.resize(count);
            p.width.resize(count);
            float x = 0;
            bool any = false;
            p.left = p.right = 0;

            for (std::size_t v = 0; v < count; ++v) {
                const auto logical = std::size_t(order[v]);
                const std::uint32_t unit = line.units[logical];
                p.visual[v] = std::uint32_t(logical);
                p.x[v] = x;
                p.width[v] = m_units[unit].advance;

                if (logical < count - p.hanging) {
                    p.left = any ? std::min(p.left, x) : x;
                    p.right = any ? std::max(p.right, x + p.width[v]) : x + p.width[v];
                    any = true;
                }

                x += p.width[v];
            }

            if (!any) {
                // Only white space: the ink is empty where the line starts.
                p.left = p.right = line.rightToLeft ? x : 0;
            }

            widest = std::max(widest, p.right - p.left);
        }

        const float layoutWidth = m_style.maxWidth > 0 ? m_style.maxWidth : widest;
        m_layout.size = {layoutWidth, lineHeight * float(m_lines.size())};

        m_layout.graphemes.resize(m_graphemes.size());

        for (std::size_t g = 0; g < m_graphemes.size(); ++g) {
            TextGrapheme& out = m_layout.graphemes[g];
            out.start = m_source.byteOf[m_graphemes[g].start];
            out.end = m_source.byteOf[m_graphemes[g].end];
            out.span = m_graphemes[g].span;
            out.rightToLeft = (m_graphemes[g].level & 1) != 0;
            out.visible = !m_hidden[g];
        }

        for (std::size_t l = 0; l < m_lines.size(); ++l) {
            const Line& line = m_lines[l];
            Placed& p = placed[l];
            const std::size_t count = line.units.size();
            TextAlignment alignment = m_style.alignment;

            if (alignment == TextAlignment::Justify && (line.endsParagraph || line.elided)) {
                alignment = TextAlignment::Start;
            }

            if (alignment == TextAlignment::Start) {
                alignment = line.rightToLeft ? TextAlignment::Right : TextAlignment::Left;
            }
            else if (alignment == TextAlignment::End) {
                alignment = line.rightToLeft ? TextAlignment::Left : TextAlignment::Right;
            }

            if (alignment == TextAlignment::Justify) {
                // The spaces between the words (not the hanging ones) share what is left of the width.
                std::size_t spaces = 0;

                for (std::size_t v = 0; v < count; ++v) {
                    const std::size_t logical = p.visual[v];

                    if (logical < count - p.hanging && m_units[line.units[logical]].space) {
                        ++spaces;
                    }
                }

                const float extra = layoutWidth - (p.right - p.left);

                if (spaces > 0 && extra > 0) {
                    const float share = extra / float(spaces);
                    float x = 0;

                    for (std::size_t v = 0; v < count; ++v) {
                        const std::size_t logical = p.visual[v];

                        if (logical < count - p.hanging && m_units[line.units[logical]].space) {
                            p.width[v] += share;
                        }

                        p.x[v] = x;
                        x += p.width[v];
                    }

                    p.left = count - p.hanging > 0 ? std::numeric_limits<float>::max() : 0;
                    p.right = 0;

                    for (std::size_t v = 0; v < count; ++v) {
                        if (p.visual[v] < count - p.hanging) {
                            p.left = std::min(p.left, p.x[v]);
                            p.right = std::max(p.right, p.x[v] + p.width[v]);
                        }
                    }
                }

                alignment = line.rightToLeft ? TextAlignment::Right : TextAlignment::Left;
            }

            float shift = 0;

            switch (alignment) {
                case TextAlignment::Right:
                    shift = layoutWidth - p.right;
                    break;
                case TextAlignment::Center:
                    shift = (layoutWidth - (p.right - p.left)) / 2 - p.left;
                    break;
                default:
                    shift = -p.left;
                    break;
            }

            TextLine out;
            out.top = lineHeight * float(l);
            out.height = lineHeight;
            out.baseline = out.top + (lineHeight - glyphHeight) / 2 + metrics.ascender * size;
            out.left = p.left + shift;
            out.width = p.right - p.left;
            out.rightToLeft = line.rightToLeft;
            out.elided = line.elided;
            const std::size_t textEnd = m_source.byteOf.back();
            out.start = line.firstGrapheme < m_graphemes.size() ? m_source.byteOf[m_graphemes[line.firstGrapheme].start]
                                                                : textEnd;
            out.end =
                line.endGrapheme < m_graphemes.size() ? m_source.byteOf[m_graphemes[line.endGrapheme].start] : textEnd;

            // The graphemes of the line: hidden ones at the start of the line.
            for (std::uint32_t g = line.firstGrapheme; g < line.endGrapheme && g < m_graphemes.size(); ++g) {
                m_layout.graphemes[g].line = std::uint32_t(l);
                m_layout.graphemes[g].x = out.left;
                m_layout.graphemes[g].width = 0;
            }

            for (std::size_t v = 0; v < count; ++v) {
                const std::uint32_t unitIndex = line.units[p.visual[v]];
                const Unit& unit = m_units[unitIndex];
                const float unitX = p.x[v] + shift;
                const float unitWidth = p.width[v];
                const bool rtl = (unit.level & 1) != 0;

                if (!unit.ellipsis) {
                    const std::uint32_t graphemes = unit.endGrapheme - unit.firstGrapheme;
                    const float share = unitWidth / float(std::max<std::uint32_t>(graphemes, 1));

                    for (std::uint32_t i = 0; i < graphemes; ++i) {
                        TextGrapheme& grapheme = m_layout.graphemes[unit.firstGrapheme + i];
                        grapheme.x = rtl ? unitX + unitWidth - float(i + 1) * share : unitX + float(i) * share;
                        grapheme.width = share;
                    }
                }

                const std::uint32_t unitSpan = spanOfUnit(unitIndex);

                for (std::uint32_t i = unit.firstGlyph; i < unit.firstGlyph + unit.glyphCount; ++i) {
                    const ShapedGlyph& shaped = m_glyphs[i];
                    LayoutGlyph glyph;
                    glyph.glyph = shaped.glyph;
                    glyph.font = shaped.font;
                    glyph.position = {unitX + shaped.x, out.baseline + shaped.y};
                    glyph.span = shaped.grapheme < m_graphemes.size() ? m_graphemes[shaped.grapheme].span : unitSpan;
                    glyph.color = colorOf(glyph.span);
                    m_layout.glyphs.push_back(glyph);
                }
            }

            decorate(line, p.visual, p.x, p.width, p.hanging, shift, out.baseline);
            m_layout.lines.push_back(out);
        }

        if (m_lines.empty()) {
            TextLine out;
            out.height = lineHeight;
            out.baseline = (lineHeight - glyphHeight) / 2 + metrics.ascender * size;
            m_layout.lines.push_back(out);
            m_layout.size.height = lineHeight;
        }
    }

    // The underlines and strikethroughs of a line: one rectangle per run of units of a decorated span, in visual order
    // (the hanging white space left out).
    void decorate(const Line& line,
                  const std::vector<std::uint32_t>& visual,
                  const std::vector<float>& x,
                  const std::vector<float>& width,
                  std::size_t hanging,
                  float shift,
                  float baseline)
    {
        const std::size_t count = line.units.size();

        for (const TextDecoration::Kind kind : {TextDecoration::Kind::Underline, TextDecoration::Kind::Strikethrough}) {
            std::optional<std::uint32_t> openSpan;
            float start = 0;
            float end = 0;
            auto flush = [&] {
                if (!openSpan) {
                    return;
                }

                const TextSpan& span = m_spans[*openSpan];
                const FontStack& stack =
                    *m_stacks[stackFor(span.weight.value_or(m_style.weight), span.italic.value_or(m_style.italic))];
                const FontMetrics metrics = stack.fonts().empty() ? FontMetrics{} : stack.primary()->metrics();
                TextDecoration decoration;
                decoration.kind = kind;
                decoration.color = colorOf(*openSpan);

                if (kind == TextDecoration::Kind::Underline) {
                    decoration.rect = {start,
                                       baseline + metrics.underlinePosition * m_style.size,
                                       end - start,
                                       std::max(metrics.underlineThickness * m_style.size, 0.5f)};
                }
                else {
                    const float thickness = std::max(metrics.strikeoutThickness * m_style.size, 0.5f);
                    decoration.rect = {start,
                                       baseline - metrics.strikeoutPosition * m_style.size - thickness / 2,
                                       end - start,
                                       thickness};
                }

                m_layout.decorations.push_back(decoration);
                openSpan.reset();
            };

            for (std::size_t v = 0; v < count; ++v) {
                const std::size_t logical = visual[v];
                const std::uint32_t span = spanOfUnit(line.units[logical]);
                const bool decorated =
                    logical < count - hanging && span < m_spans.size() &&
                    (kind == TextDecoration::Kind::Underline ? m_spans[span].underline : m_spans[span].strikethrough);
                if (!decorated || openSpan != span) {
                    flush();
                }

                if (decorated) {
                    if (!openSpan) {
                        openSpan = span;
                        start = x[v] + shift;
                    }

                    end = x[v] + shift + width[v];
                }
            }

            flush();
        }
    }

    FontCollection& m_collection;
    std::span<const TextSpan> m_spans;
    const TextStyle& m_style;
    TextLayout m_layout;
    Source m_source;
    std::vector<std::pair<float, bool>> m_stackKeys;
    std::vector<std::shared_ptr<const FontStack>> m_stacks;
    std::uint16_t m_baseStack = 0;
    std::vector<Grapheme> m_graphemes;
    std::vector<bool> m_paragraphRtl;
    std::vector<ShapedGlyph> m_glyphs;
    std::vector<Unit> m_units;
    std::vector<float> m_prefix;
    std::vector<Line> m_lines;
    std::vector<bool> m_hidden;
};

} // namespace

TextLayout layoutText(FontCollection& fonts, std::span<const TextSpan> spans, const TextStyle& style)
{
    return Layouter(fonts, spans, style).run();
}

TextLayout layoutText(FontCollection& fonts, std::string_view text, const TextStyle& style)
{
    const TextSpan span{std::string(text), {}, {}, {}, false, false, {}};
    return layoutText(fonts, std::span<const TextSpan>(&span, 1), style);
}

std::uint32_t TextLayout::lineAtY(float y) const
{
    for (std::uint32_t l = 0; l < lines.size(); ++l) {
        if (y < lines[l].top + lines[l].height) {
            return l;
        }
    }

    return lines.empty() ? 0 : std::uint32_t(lines.size() - 1);
}

std::size_t TextLayout::positionAt(Point point) const
{
    const Hit hit = hitAt(point);
    return hit.upstream ? previousPosition(hit.position) : hit.position;
}

TextLayout::Hit TextLayout::lineEnd(std::uint32_t line) const
{
    if (line + 1 >= lines.size()) {
        return {text.size(), false};
    }

    const std::size_t end = lines[line].end;
    const std::size_t last = previousPosition(end);
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    std::size_t at = last;
    UChar32 c = 0;
    U8_NEXT(bytes, at, end, c);

    if (c >= 0 && (u_isUWhiteSpace(c) || isLineFeed(char32_t(c)))) {
        return {last, false};
    }

    return {end, true};
}

TextLayout::Hit TextLayout::hitAt(Point point) const
{
    if (lines.empty()) {
        return {};
    }

    const std::uint32_t line = lineAtY(point.y);
    const TextGrapheme* leftmost = nullptr;
    const TextGrapheme* rightmost = nullptr;
    std::optional<std::size_t> result;

    for (const TextGrapheme& grapheme : graphemes) {
        if (grapheme.line != line || !grapheme.visible || grapheme.width <= 0) {
            continue;
        }

        if (point.x >= grapheme.x && point.x < grapheme.x + grapheme.width) {
            const bool leftHalf = point.x < grapheme.x + grapheme.width / 2;
            result = leftHalf != grapheme.rightToLeft ? grapheme.start : grapheme.end;
            break;
        }

        if (leftmost == nullptr || grapheme.x < leftmost->x) {
            leftmost = &grapheme;
        }

        if (rightmost == nullptr || grapheme.x + grapheme.width > rightmost->x + rightmost->width) {
            rightmost = &grapheme;
        }
    }

    if (!result) {
        if (leftmost == nullptr) {
            return {lines[line].start, false};
        }

        if (point.x < leftmost->x) {
            result = leftmost->rightToLeft ? leftmost->end : leftmost->start;
        }
        else {
            result = rightmost->rightToLeft ? rightmost->start : rightmost->end;
        }
    }

    // The end of a line that is not the last: before its line feed or its last space (the position after them is
    // the start of the next line).
    if (*result >= lines[line].end && line + 1 < lines.size()) {
        return lineEnd(line);
    }

    return {*result, false};
}

TextCaret TextLayout::caretAt(std::size_t position, bool upstream) const
{
    TextCaret caret;

    if (lines.empty()) {
        return caret;
    }

    if (upstream && position > 0) {
        const auto after = std::lower_bound(
            graphemes.begin(), graphemes.end(), position, [](const TextGrapheme& grapheme, std::size_t value) {
                return grapheme.start < value;
            });
        if (after != graphemes.begin() && (after == graphemes.end() || after->line != std::prev(after)->line)) {
            const TextGrapheme& last = *std::prev(after);

            if (last.end == position && last.visible) {
                const TextLine& line = lines[last.line];
                return {last.rightToLeft ? last.x : last.x + last.width, line.top, line.height, last.line};
            }
        }
    }

    const auto found = std::lower_bound(
        graphemes.begin(), graphemes.end(), position, [](const TextGrapheme& grapheme, std::size_t value) {
            return grapheme.start < value;
        });
    auto onLine = [&](std::uint32_t line, float x) {
        caret.line = line;
        caret.x = x;
        caret.top = lines[line].top;
        caret.height = lines[line].height;
        return caret;
    };

    if (found != graphemes.end() && found->start == position) {
        if (!found->visible) {
            return onLine(found->line, found->x);
        }

        return onLine(found->line, found->rightToLeft ? found->x + found->width : found->x);
    }

    if (graphemes.empty()) {
        const TextLine& line = lines.front();
        return onLine(0, line.left);
    }

    // After the last grapheme (or inside one: its start).
    const TextGrapheme& previous = found == graphemes.begin() ? *found : *std::prev(found);

    if (position < graphemes.back().end && found != graphemes.begin()) {
        return caretAt(previous.start);
    }

    const TextGrapheme& last = graphemes.back();

    if (last.end <= position && lines.back().start == text.size() && lines.size() > 1) {
        // After a final line feed: the empty last line.
        return onLine(std::uint32_t(lines.size() - 1), lines.back().left);
    }

    if (!last.visible) {
        return onLine(last.line, last.x);
    }

    return onLine(last.line, last.rightToLeft ? last.x : last.x + last.width);
}

std::vector<Rect> TextLayout::rangeRects(std::size_t start, std::size_t end) const
{
    std::vector<Rect> pieces;
    std::vector<std::uint32_t> pieceLines;

    for (const TextGrapheme& grapheme : graphemes) {
        if (grapheme.start < start || grapheme.end > end || !grapheme.visible || grapheme.width <= 0) {
            continue;
        }

        const TextLine& line = lines[grapheme.line];
        pieces.push_back({grapheme.x, line.top, grapheme.width, line.height});
        pieceLines.push_back(grapheme.line);
    }

    std::vector<std::size_t> order(pieces.size());

    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }

    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return std::pair{pieceLines[a], pieces[a].x} < std::pair{pieceLines[b], pieces[b].x};
    });
    std::vector<Rect> result;
    std::optional<std::uint32_t> lastLine;

    for (const std::size_t i : order) {
        const Rect& piece = pieces[i];

        if (!result.empty() && lastLine == pieceLines[i] && std::abs(result.back().right() - piece.x) < 0.01f) {
            result.back().width = piece.right() - result.back().x;
        }
        else {
            result.push_back(piece);
        }

        lastLine = pieceLines[i];
    }

    return result;
}

std::optional<std::uint32_t> TextLayout::spanAt(Point point) const
{
    for (const TextGrapheme& grapheme : graphemes) {
        if (!grapheme.visible || grapheme.width <= 0) {
            continue;
        }

        const TextLine& line = lines[grapheme.line];

        if (point.x >= grapheme.x && point.x < grapheme.x + grapheme.width && point.y >= line.top &&
            point.y < line.top + line.height) {
            return grapheme.span;
        }
    }

    return std::nullopt;
}

std::size_t TextLayout::nextPosition(std::size_t position) const
{
    const auto found = std::upper_bound(
        graphemes.begin(), graphemes.end(), position, [](std::size_t value, const TextGrapheme& grapheme) {
            return value < grapheme.start;
        });
    return found != graphemes.end() ? found->start : text.size();
}

std::size_t TextLayout::previousPosition(std::size_t position) const
{
    const auto found = std::lower_bound(
        graphemes.begin(), graphemes.end(), position, [](const TextGrapheme& grapheme, std::size_t value) {
            return grapheme.start < value;
        });
    return found != graphemes.begin() ? std::prev(found)->start : 0;
}

std::uint32_t TextLayout::lineOf(std::size_t position) const
{
    return caretAt(position).line;
}

} // namespace ikizama::gui
