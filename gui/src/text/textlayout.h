#pragma once

// U04: the layout of a text (docs/text.md): spans of UTF-8 with their styles → glyphs placed in lines, in logical
// units, without a GPU. Graphemes, bidi (UAX #9, ICU ubidi), line breaks (UAX #14, ICU, with the Japanese kinsoku
// as an option), fonts by grapheme cluster (FontStack), shaping by HarfBuzz, alignment, justification, a
// maximum of lines and the ellipsis. A layout also answers the questions of the items, of the layout of U08 and of the
// text field of U22: its size, the caret of a position, the position under a point, the rectangles of a range.
//
// Positions in a text are byte offsets in its UTF-8, always on the boundaries of the graphemes.
#include "render/color.h"
#include "render/geometry.h"
#include "text/font.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

class FontCollection;

enum class TextDirection : std::uint8_t {
    // Each paragraph from its first strong character (UAX #9, P2–P3), left to right without one.
    Auto,
    LeftToRight,
    RightToLeft,
};

enum class TextAlignment : std::uint8_t {
    // The side where the paragraph starts: left for a paragraph left to right, right for one right to left.
    Start,
    End,
    Left,
    Right,
    Center,
    // Every line but the last of a paragraph fills the width (the spaces between the words grow); the last one starts.
    Justify,
};

enum class TextWrap : std::uint8_t {
    // Only the line feeds break the lines.
    None,
    // At the break opportunities, when a maximum width is set; a word wider than the line is cut between graphemes.
    Word,
};

enum class TextElide : std::uint8_t {
    None,
    // The end of the text is replaced by an ellipsis "…" (the only one that applies to more lines: the last line
    // kept).
    End,
    // The start, or the middle, of a text on one line (maxLines 1, or without wrapping each line on its own).
    Start,
    Middle,
};

enum class LineBreakRules : std::uint8_t {
    // The rules of UAX #14 for the locale.
    Normal,
    // Strict Japanese line breaking (kinsoku): no line starts with small kana, the long vowel mark, closing brackets
    // or punctuation, and no line ends with an opening bracket.
    Strict,
};

struct TextStyle
{
    // The families in order of preference; the default family follows them.
    std::vector<std::string> families;
    // In logical units.
    float size = 14;
    float weight = 400;
    bool italic = false;
    Color color{0, 0, 0, 1};
    // The height of a line as a multiple of the size; without it the font's own (ascender, descender and line gap of
    // the primary font). The extra space is shared above and below the glyphs (the half-leading of CSS).
    std::optional<float> lineHeight;
    // Added after every grapheme (CSS letter-spacing); with it the optional ligatures are off.
    float letterSpacing = 0;
    TextAlignment alignment = TextAlignment::Start;
    TextDirection direction = TextDirection::Auto;
    TextWrap wrap = TextWrap::Word;
    // The width of the lines (0: no limit: nothing wraps, nothing is elided for width).
    float maxWidth = 0;
    // The most lines (0: no limit); the lines beyond it are dropped, elided at the end of the last one when elide is
    // set.
    int maxLines = 0;
    TextElide elide = TextElide::None;
    // A BCP 47 tag ("ja", "ar-EG"): the line breaks and the glyph variants of the shaping (e.g. Chinese or Japanese
    // forms in a CJK font). Empty: the rules of the root locale and no language for the shaping.
    std::string locale;
    LineBreakRules lineBreak = LineBreakRules::Normal;
    // The width of a tab in spaces of the primary font (a tab is a fixed space, no tab stops).
    float tabSize = 4;
};

// A piece of a text with its own style; what is not set comes from the TextStyle.
struct TextSpan
{
    std::string text;
    std::optional<float> weight;
    std::optional<bool> italic;
    std::optional<Color> color;
    bool underline = false;
    bool strikethrough = false;
    // A link: found by TextLayout::spanAt(); its look is its color and underline.
    std::string link;
};

// A glyph placed by the layout: its pen on the baseline, in the units of the layout (top left of the layout at 0, 0).
struct LayoutGlyph
{
    std::uint32_t glyph = 0;
    // In TextLayout::fonts.
    std::uint16_t font = 0;
    Point position;
    Color color;
    std::uint32_t span = 0;
};

// An underline or a strikethrough.
struct TextDecoration
{
    enum class Kind : std::uint8_t {
        Underline,
        Strikethrough,
    };
    Kind kind = Kind::Underline;
    Rect rect;
    Color color;
};

struct TextLine
{
    float top = 0;
    float height = 0;
    float baseline = 0;
    // The ink of the line on the x axis, the hanging white space at its end left out.
    float left = 0;
    float width = 0;
    // Its text: [start, end) in bytes, its white space and line feed at the end included.
    std::size_t start = 0;
    std::size_t end = 0;
    // The direction of its paragraph.
    bool rightToLeft = false;
    // An ellipsis replaces part of its text.
    bool elided = false;
};

// A grapheme placed by the layout, in logical order.
struct TextGrapheme
{
    // [start, end) in bytes.
    std::size_t start = 0;
    std::size_t end = 0;
    std::uint32_t line = 0;
    float x = 0;
    float width = 0;
    std::uint32_t span = 0;
    // Its direction (the parity of its bidi level).
    bool rightToLeft = false;
    // False when an ellipsis or the maximum of lines took it away.
    bool visible = true;
};

// The caret before a position: a vertical bar.
struct TextCaret
{
    float x = 0;
    float top = 0;
    float height = 0;
    std::uint32_t line = 0;
};

class TextLayout
{
public:
    // The UTF-8 text (the spans one after the other).
    std::string text;
    // The fonts of the glyphs (LayoutGlyph::font).
    std::vector<std::shared_ptr<Font>> fonts;
    std::vector<LayoutGlyph> glyphs;
    std::vector<TextDecoration> decorations;
    std::vector<TextLine> lines;
    std::vector<TextGrapheme> graphemes;
    // The size of the glyphs (logical units).
    float fontSize = 0;
    // The width is the maxWidth of the style when it has one, the widest line otherwise.
    Size size;
    // Part of the text is not shown (an ellipsis or lines beyond the maximum).
    bool elided = false;

    // The nearest position to a point (the hit test of a click): on the nearest line, before or after the grapheme
    // under the point by its half (the direction of the grapheme decides which half is before).
    [[nodiscard]] std::size_t positionAt(Point point) const;
    // U22: the same for a click of an editor: past the end of a line wrapped without a space (Japanese, a word cut) the
    // position is the start of the next line, and `upstream` tells that the caret stays on this one (caretAt()).
    struct Hit
    {
        std::size_t position = 0;
        bool upstream = false;
    };
    [[nodiscard]] Hit hitAt(Point point) const;
    // The caret of a position (it goes before the grapheme starting there; at the end of a line, after its last one).
    // U22: upstream: of a position where a wrapped line starts, the end of the line before it.
    [[nodiscard]] TextCaret caretAt(std::size_t position, bool upstream = false) const;
    // U22: the end of a line, where the key End goes: before its line feed or the space it wraps at.
    [[nodiscard]] Hit lineEnd(std::uint32_t line) const;
    // The rectangles of the graphemes in [start, end), one per piece in visual order (a selection; the pieces of a
    // line of mixed directions may be apart), each the height of its line.
    [[nodiscard]] std::vector<Rect> rangeRects(std::size_t start, std::size_t end) const;
    // The span of the grapheme under a point, if any.
    [[nodiscard]] std::optional<std::uint32_t> spanAt(Point point) const;
    // The grapheme boundary after or before a position (the end or the start of the text at the ends).
    [[nodiscard]] std::size_t nextPosition(std::size_t position) const;
    [[nodiscard]] std::size_t previousPosition(std::size_t position) const;
    // The line of a position.
    [[nodiscard]] std::uint32_t lineOf(std::size_t position) const;

private:
    [[nodiscard]] std::uint32_t lineAtY(float y) const;
};

// Lays out the spans with the fonts of the collection. The fonts of the stacks are looked up (and the system scanned)
// here: the layout can run on any thread.
[[nodiscard]] TextLayout layoutText(FontCollection& fonts, std::span<const TextSpan> spans, const TextStyle& style);
[[nodiscard]] TextLayout layoutText(FontCollection& fonts, std::string_view text, const TextStyle& style);

} // namespace ikizama::gui
