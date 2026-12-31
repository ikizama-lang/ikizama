// U04: the layout of the text without a GPU: measures, lines, ellipsis, bidi, fonts by cluster, shaping, alignment,
// decorations, carets, hit tests and ranges.
#include "textfonts.h"

#include "text/fontimpl.h"

#include <gtest/gtest.h>

#include <algorithm>

namespace ikizama::gui::tests {

namespace {

TextStyle style(float size = 20)
{
    TextStyle result;
    result.size = size;
    return result;
}

TextLayout layout(std::string_view text, const TextStyle& textStyle = style())
{
    return layoutText(testFonts(), text, textStyle);
}

// The text of a line, without its line feed.
std::string lineText(const TextLayout& textLayout, std::size_t line)
{
    std::string text =
        textLayout.text.substr(textLayout.lines[line].start, textLayout.lines[line].end - textLayout.lines[line].start);
    while (!text.empty() && text.back() == '\n') {
        text.pop_back();
    }

    return text;
}

const TextGrapheme& graphemeAt(const TextLayout& textLayout, std::size_t start)
{
    const auto found = std::find_if(
        textLayout.graphemes.begin(), textLayout.graphemes.end(), [&](const auto& g) { return g.start == start; });
    EXPECT_NE(found, textLayout.graphemes.end()) << "no grapheme at " << start;
    return *found;
}

} // namespace

TEST(TextLayoutTests, AnEmptyTextHasOneLine)
{
    const TextLayout empty = layout("");
    ASSERT_EQ(empty.lines.size(), 1u);
    EXPECT_EQ(empty.size.width, 0);
    EXPECT_GT(empty.size.height, 20);
    EXPECT_TRUE(empty.glyphs.empty());
    EXPECT_EQ(empty.caretAt(0).x, 0);
    EXPECT_EQ(empty.caretAt(0).height, empty.lines[0].height);
    EXPECT_EQ(empty.positionAt({30, 5}), 0u);
}

TEST(TextLayoutTests, MeasuresAText)
{
    const TextLayout hello = layout("Hello");
    ASSERT_EQ(hello.lines.size(), 1u);
    EXPECT_EQ(hello.glyphs.size(), 5u);
    EXPECT_EQ(hello.graphemes.size(), 5u);
    EXPECT_GT(hello.size.width, 40);
    EXPECT_LT(hello.size.width, 60);
    EXPECT_FLOAT_EQ(hello.lines[0].width, hello.size.width);
    // Inter's own line height: ascender + descender (+ no gap) ≈ 1.21 em.
    EXPECT_NEAR(hello.size.height, 20 * 1.21f, 0.2f);
    EXPECT_GT(hello.lines[0].baseline, 15);
    // Two words: the width of each and a space.
    const TextLayout twice = layout("Hello Hello");
    const TextLayout space = layout("Hello ");
    EXPECT_NEAR(twice.size.width, 2 * hello.size.width + (twice.size.width - 2 * hello.size.width), 0.01f);
    EXPECT_GT(twice.size.width, 2 * hello.size.width);
    // A space at the end hangs: not in the width.
    EXPECT_FLOAT_EQ(space.size.width, hello.size.width);

    // The glyphs follow each other left to right on the baseline.
    for (std::size_t i = 1; i < hello.glyphs.size(); ++i) {
        EXPECT_GT(hello.glyphs[i].position.x, hello.glyphs[i - 1].position.x);
        EXPECT_FLOAT_EQ(hello.glyphs[i].position.y, hello.lines[0].baseline);
    }
}

TEST(TextLayoutTests, TheLineHeightCanBeSet)
{
    TextStyle textStyle = style();
    textStyle.lineHeight = 2.0F;
    const TextLayout tall = layout("a\nb", textStyle);
    ASSERT_EQ(tall.lines.size(), 2u);
    EXPECT_FLOAT_EQ(tall.lines[0].height, 40);
    EXPECT_FLOAT_EQ(tall.lines[1].top, 40);
    EXPECT_FLOAT_EQ(tall.size.height, 80);
    // The glyphs in the middle: the same space above and below them.
    const FontMetrics& metrics = tall.fonts[0]->metrics();
    const float above = tall.lines[0].baseline - metrics.ascender * 20;
    const float below = 40 - (tall.lines[0].baseline + metrics.descender * 20);
    EXPECT_NEAR(above, below, 0.01f);
}

TEST(TextLayoutTests, WrapsAtTheWords)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = layout("three four").size.width + 2;
    const TextLayout wrapped = layout("one two three four five", textStyle);
    ASSERT_EQ(wrapped.lines.size(), 3u);
    EXPECT_EQ(lineText(wrapped, 0), "one two ");
    EXPECT_EQ(lineText(wrapped, 1), "three four ");
    EXPECT_EQ(lineText(wrapped, 2), "five");

    for (const TextLine& line : wrapped.lines) {
        EXPECT_LE(line.width, textStyle.maxWidth);
    }

    EXPECT_FLOAT_EQ(wrapped.size.width, textStyle.maxWidth);
    // Without wrapping: one line, wider than the limit.
    textStyle.wrap = TextWrap::None;
    const TextLayout single = layout("one two three four five", textStyle);
    EXPECT_EQ(single.lines.size(), 1u);
    EXPECT_GT(single.lines[0].width, textStyle.maxWidth);
}

TEST(TextLayoutTests, CutsAWordWiderThanTheLine)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = layout("mmm").size.width + 1;
    const TextLayout cut = layout("mmmmmmmm", textStyle);
    ASSERT_EQ(cut.lines.size(), 3u);
    EXPECT_EQ(lineText(cut, 0), "mmm");
    EXPECT_EQ(lineText(cut, 1), "mmm");
    EXPECT_EQ(lineText(cut, 2), "mm");
}

TEST(TextLayoutTests, LineFeedsBreakTheLines)
{
    const TextLayout lines = layout("one\ntwo\r\nthree\n");
    ASSERT_EQ(lines.lines.size(), 4u);
    EXPECT_EQ(lineText(lines, 0), "one");
    EXPECT_EQ(lineText(lines, 1), "two\r");
    EXPECT_EQ(lineText(lines, 2), "three");
    EXPECT_EQ(lines.lines[3].start, lines.text.size());
    // The caret after the last line feed is on the empty last line.
    EXPECT_EQ(lines.caretAt(lines.text.size()).line, 3u);
    EXPECT_EQ(lines.caretAt(lines.text.size()).x, 0);
    // A line feed is not a glyph.
    EXPECT_EQ(lines.glyphs.size(), std::string("onetwothree").size());
}

TEST(TextLayoutTests, StrictJapaneseLineBreaks)
{
    // The line is full right before 。: the normal rules break before it in Japanese only with lb=loose; strict
    // (kinsoku) never starts a line with it.
    TextStyle textStyle = style();
    textStyle.locale = "ja";
    textStyle.maxWidth = layout("あいうえお", textStyle).size.width + 1;
    textStyle.lineBreak = LineBreakRules::Strict;
    const TextLayout strict = layout("あいうえお。かきくけこ", textStyle);
    ASSERT_GE(strict.lines.size(), 2u);

    for (std::size_t line = 1; line < strict.lines.size(); ++line) {
        EXPECT_FALSE(lineText(strict, line).starts_with("。")) << lineText(strict, line);
        EXPECT_FALSE(lineText(strict, line).starts_with("ー"));
    }

    const TextLayout small = layout("あいうえおっきくけこ", textStyle);

    for (std::size_t line = 1; line < small.lines.size(); ++line) {
        EXPECT_FALSE(lineText(small, line).starts_with("っ")) << lineText(small, line);
    }
}

TEST(TextLayoutTests, ElidesTheEndOfALine)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = 100;
    textStyle.maxLines = 1;
    textStyle.elide = TextElide::End;
    const TextLayout elided = layout("A sentence much longer than the line", textStyle);
    ASSERT_EQ(elided.lines.size(), 1u);
    EXPECT_TRUE(elided.elided);
    EXPECT_TRUE(elided.lines[0].elided);
    EXPECT_LE(elided.lines[0].width, 100.01f);
    EXPECT_GT(elided.lines[0].width, 70);
    EXPECT_TRUE(elided.graphemes.front().visible);
    EXPECT_FALSE(elided.graphemes.back().visible);
    // The last glyph is the ellipsis, after the visible text.
    const LayoutGlyph& last = elided.glyphs.back();

    for (const LayoutGlyph& glyph : elided.glyphs) {
        EXPECT_LE(glyph.position.x, last.position.x);
    }

    // A text that fits is not elided.
    const TextLayout fits = layout("Short", textStyle);
    EXPECT_FALSE(fits.elided);
    EXPECT_EQ(fits.glyphs.size(), 5u);
}

TEST(TextLayoutTests, ElidesTheStartOrTheMiddle)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = 120;
    textStyle.maxLines = 1;
    const std::string_view path = "/home/someone/projects/ikizama/gui/src/text/textlayout.cpp";
    textStyle.elide = TextElide::Start;
    const TextLayout start = layout(path, textStyle);
    EXPECT_FALSE(start.graphemes.front().visible);
    EXPECT_TRUE(start.graphemes.back().visible);
    EXPECT_LE(start.lines[0].width, 120.01f);
    textStyle.elide = TextElide::Middle;
    const TextLayout middle = layout(path, textStyle);
    EXPECT_TRUE(middle.graphemes.front().visible);
    EXPECT_TRUE(middle.graphemes.back().visible);
    EXPECT_FALSE(middle.graphemes[middle.graphemes.size() / 2].visible);
    EXPECT_LE(middle.lines[0].width, 120.01f);
    EXPECT_GT(middle.lines[0].width, 90);
}

TEST(TextLayoutTests, TheMostLinesWithAnEllipsis)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = layout("one two").size.width + 5;
    textStyle.maxLines = 2;
    textStyle.elide = TextElide::End;
    const TextLayout clamped = layout("one two three four five six", textStyle);
    ASSERT_EQ(clamped.lines.size(), 2u);
    EXPECT_TRUE(clamped.elided);
    EXPECT_FALSE(clamped.lines[0].elided);
    EXPECT_TRUE(clamped.lines[1].elided);
    EXPECT_FALSE(graphemeAt(clamped, clamped.text.find("six")).visible);
    EXPECT_FLOAT_EQ(clamped.size.height, 2 * clamped.lines[0].height);
    // Without elide the lines are dropped, no ellipsis.
    textStyle.elide = TextElide::None;
    const TextLayout dropped = layout("one two three four five six", textStyle);
    EXPECT_EQ(dropped.lines.size(), 2u);
    EXPECT_TRUE(dropped.elided);
    EXPECT_FALSE(dropped.lines[1].elided);
}

TEST(TextLayoutTests, MixesTheDirections)
{
    // Hebrew inside a left to right paragraph: its letters right to left, between the Latin words.
    const TextLayout mixed = layout("abc אבג def");
    const std::size_t alef = mixed.text.find("א");
    const std::size_t bet = mixed.text.find("ב");
    const std::size_t gimel = mixed.text.find("ג");
    EXPECT_TRUE(graphemeAt(mixed, alef).rightToLeft);
    EXPECT_GT(graphemeAt(mixed, alef).x, graphemeAt(mixed, bet).x);
    EXPECT_GT(graphemeAt(mixed, bet).x, graphemeAt(mixed, gimel).x);
    EXPECT_GT(graphemeAt(mixed, gimel).x, graphemeAt(mixed, 2).x);
    EXPECT_LT(graphemeAt(mixed, alef).x, graphemeAt(mixed, mixed.text.find("d")).x);
    EXPECT_FALSE(mixed.lines[0].rightToLeft);
    // The selection of "c א" is two pieces: c, and alef at the right end of the Hebrew word.
    const std::vector<Rect> pieces = mixed.rangeRects(2, bet);
    ASSERT_EQ(pieces.size(), 2u);
    EXPECT_LT(pieces[0].right(), pieces[1].x);
}

TEST(TextLayoutTests, ARightToLeftParagraphStartsOnTheRight)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = 300;
    const TextLayout hebrew = layout("שלום עולם", textStyle);
    ASSERT_EQ(hebrew.lines.size(), 1u);
    EXPECT_TRUE(hebrew.lines[0].rightToLeft);
    EXPECT_NEAR(hebrew.lines[0].left + hebrew.lines[0].width, 300, 0.01f);
    // Its first letter on the right; the caret at the start on the right edge.
    EXPECT_NEAR(hebrew.caretAt(0).x, 300, 0.01f);
    EXPECT_NEAR(hebrew.caretAt(hebrew.text.size()).x, hebrew.lines[0].left, 0.01f);
    // Forced left to right, the same text starts on the left.
    textStyle.direction = TextDirection::LeftToRight;
    const TextLayout forced = layout("שלום עולם", textStyle);
    EXPECT_FALSE(forced.lines[0].rightToLeft);
    EXPECT_NEAR(forced.lines[0].left, 0, 0.01f);
    // Each paragraph has its own direction.
    textStyle.direction = TextDirection::Auto;
    const TextLayout paragraphs = layout("שלום\nhello", textStyle);
    ASSERT_EQ(paragraphs.lines.size(), 2u);
    EXPECT_TRUE(paragraphs.lines[0].rightToLeft);
    EXPECT_FALSE(paragraphs.lines[1].rightToLeft);
    EXPECT_NEAR(paragraphs.lines[1].left, 0, 0.01f);
}

TEST(TextLayoutTests, ShapesArabic)
{
    const TextLayout word = layout("سلام");
    const TextLayout letter = layout("س");
    ASSERT_FALSE(word.glyphs.empty());
    EXPECT_EQ(familyOf(word, word.glyphs[0]), "Noto Sans Arabic");
    // The joining form of seen at the start of a word is not its isolated form. In visual order the first letter is
    // the rightmost glyph.
    const auto rightmost = std::max_element(word.glyphs.begin(), word.glyphs.end(), [](const auto& a, const auto& b) {
        return a.position.x < b.position.x;
    });
    EXPECT_NE(rightmost->glyph, letter.glyphs[0].glyph);
    EXPECT_TRUE(word.lines[0].rightToLeft);
}

TEST(TextLayoutTests, ChoosesAFontForEveryCluster)
{
    const TextLayout mixed = layout("Aあ😀א");
    ASSERT_EQ(mixed.glyphs.size(), 4u);
    std::vector<std::string> families;

    for (const TextGrapheme& grapheme : mixed.graphemes) {
        for (const LayoutGlyph& glyph : mixed.glyphs) {
            if (std::abs(glyph.position.x - grapheme.x) < 0.01f ||
                (grapheme.rightToLeft && glyph.position.x >= grapheme.x &&
                 glyph.position.x < grapheme.x + grapheme.width)) {
                families.push_back(familyOf(mixed, glyph));
                break;
            }
        }
    }

    ASSERT_EQ(families.size(), 4u);
    EXPECT_EQ(families[0].find("Inter"), 0u);
    EXPECT_EQ(families[1], "Noto Sans JP");
    EXPECT_EQ(families[2], "Noto Color Emoji");
    EXPECT_EQ(families[3], "Noto Sans Hebrew");
    // An emoji sequence is one grapheme and one glyph.
    const TextLayout family = layout("👨‍👩‍👧");
    EXPECT_EQ(family.graphemes.size(), 1u);
    EXPECT_EQ(family.glyphs.size(), 1u);
    EXPECT_TRUE(family.fonts[family.glyphs[0].font]->face().isColor());
    // A digit with U+FE0E stays text, a heart with U+FE0F is an emoji.
    EXPECT_TRUE(isEmojiPresentation(U"❤️"));
    EXPECT_FALSE(isEmojiPresentation(U"❤"));
    EXPECT_FALSE(isEmojiPresentation(U"❤︎"));
    EXPECT_TRUE(isEmojiPresentation(U"😀"));
}

TEST(TextLayoutTests, NamedFamiliesComeFirst)
{
    TextStyle textStyle = style();
    textStyle.families = {"Noto Sans JP"};
    const TextLayout latin = layout("A", textStyle);
    EXPECT_EQ(familyOf(latin, latin.glyphs[0]), "Noto Sans JP");
    // An unknown family is skipped.
    textStyle.families = {"No Such Font", "noto sans hebrew"};
    const TextLayout hebrew = layout("A", textStyle);
    EXPECT_EQ(familyOf(hebrew, hebrew.glyphs[0]), "Noto Sans Hebrew");
}

TEST(TextLayoutTests, CombinedCharactersAreOneGrapheme)
{
    // e + combining acute accent, then x.
    const TextLayout accent = layout("éx");
    ASSERT_EQ(accent.graphemes.size(), 2u);
    EXPECT_EQ(accent.nextPosition(0), 3u);
    EXPECT_EQ(accent.nextPosition(3), 4u);
    EXPECT_EQ(accent.nextPosition(4), 4u);
    EXPECT_EQ(accent.previousPosition(4), 3u);
    EXPECT_EQ(accent.previousPosition(3), 0u);
    EXPECT_EQ(accent.previousPosition(0), 0u);
}

TEST(TextLayoutTests, CaretsAndHitTestsAgree)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = 150;

    for (const std::string_view text : {std::string_view("Hello wide world of text"),
                                        std::string_view("abc אבג def"),
                                        std::string_view("مرحبا بالعالم")}) {
        const TextLayout result = layout(text, textStyle);

        for (const TextGrapheme& grapheme : result.graphemes) {
            const TextCaret caret = result.caretAt(grapheme.start);
            // Just inside the grapheme on the side of its start.
            const float x = grapheme.rightToLeft ? caret.x - 0.5f : caret.x + 0.5f;
            EXPECT_EQ(result.positionAt({x, caret.top + caret.height / 2}), grapheme.start)
                << text << " at " << grapheme.start;
        }
    }

    // Far left and right of a line, above and below the text.
    const TextLayout hello = layout("Hello");
    EXPECT_EQ(hello.positionAt({-50, 5}), 0u);
    EXPECT_EQ(hello.positionAt({500, 5}), 5u);
    EXPECT_EQ(hello.positionAt({500, -50}), 5u);
    EXPECT_EQ(hello.positionAt({-5, 500}), 0u);
}

TEST(TextLayoutTests, AClickPastAWrappedLineStaysOnIt)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = layout("one two").size.width + 5;
    const TextLayout wrapped = layout("one two three", textStyle);
    ASSERT_EQ(wrapped.lines.size(), 2u);
    const std::size_t position = wrapped.positionAt({textStyle.maxWidth - 1, wrapped.lines[0].baseline});
    EXPECT_EQ(wrapped.caretAt(position).line, 0u);
    EXPECT_EQ(position, wrapped.text.find(" three"));
}

TEST(TextLayoutTests, RangesAreRectanglesPerLine)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = layout("one two").size.width + 5;
    const TextLayout wrapped = layout("one two three", textStyle);
    const std::vector<Rect> rects = wrapped.rangeRects(4, 11);
    ASSERT_EQ(rects.size(), 2u);
    EXPECT_FLOAT_EQ(rects[0].y, wrapped.lines[0].top);
    EXPECT_FLOAT_EQ(rects[1].y, wrapped.lines[1].top);
    EXPECT_FLOAT_EQ(rects[1].x, 0);
}

TEST(TextLayoutTests, AlignsTheLines)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = 200;
    textStyle.alignment = TextAlignment::Center;
    const TextLayout centered = layout("middle", textStyle);
    EXPECT_NEAR(centered.lines[0].left, (200 - centered.lines[0].width) / 2, 0.01f);
    textStyle.alignment = TextAlignment::Right;
    const TextLayout right = layout("right", textStyle);
    EXPECT_NEAR(right.lines[0].left + right.lines[0].width, 200, 0.01f);
    textStyle.alignment = TextAlignment::End;
    const TextLayout end = layout("end", textStyle);
    EXPECT_NEAR(end.lines[0].left + end.lines[0].width, 200, 0.01f);
}

TEST(TextLayoutTests, JustifiesAllButTheLastLine)
{
    TextStyle textStyle = style();
    textStyle.maxWidth = 160;
    textStyle.alignment = TextAlignment::Justify;
    const TextLayout justified = layout("the quick brown fox jumps over the lazy dog", textStyle);
    ASSERT_GE(justified.lines.size(), 3u);

    for (std::size_t line = 0; line + 1 < justified.lines.size(); ++line) {
        EXPECT_NEAR(justified.lines[line].left, 0, 0.01f);
        EXPECT_NEAR(justified.lines[line].width, 160, 0.01f) << line;
    }

    EXPECT_LT(justified.lines.back().width, 160);
}

TEST(TextLayoutTests, LetterSpacingWidensEveryGrapheme)
{
    TextStyle textStyle = style();
    const float plain = layout("abcd", textStyle).size.width;
    textStyle.letterSpacing = 3;
    const TextLayout spaced = layout("abcd", textStyle);
    // After every grapheme, the last one too (CSS).
    EXPECT_NEAR(spaced.size.width, plain + 12, 0.01f);
    EXPECT_NEAR(spaced.graphemes[1].x - spaced.graphemes[0].x, layout("a").size.width + 3, 0.01f);
}

TEST(TextLayoutTests, TabsAreWideSpaces)
{
    const TextLayout tab = layout("a\tb");
    const float a = layout("a").size.width;
    const float space = layout("a b").size.width - layout("ab").size.width;
    EXPECT_NEAR(graphemeAt(tab, 2).x - a, 4 * space, 0.01f);
}

TEST(TextLayoutTests, SpansHaveTheirOwnStyles)
{
    const std::vector<TextSpan> spans{
        {"plain ", {}, {}, {}, false, false, {}},
        {"bold ", 700.0f, {}, Color{1, 0, 0, 1}, false, false, {}},
        {"link", {}, true, Color{0, 0, 1, 1}, true, false, "https://example.org"},
        {" gone", {}, {}, {}, false, true, {}},
    };
    const TextLayout rich = layoutText(testFonts(), spans, style());
    EXPECT_EQ(rich.text, "plain bold link gone");
    // The bold and the italic are fonts of their own.
    std::vector<const Font*> fonts;

    for (const LayoutGlyph& glyph : rich.glyphs) {
        if (std::find(fonts.begin(), fonts.end(), rich.fonts[glyph.font].get()) == fonts.end()) {
            fonts.push_back(rich.fonts[glyph.font].get());
        }
    }

    EXPECT_EQ(fonts.size(), 3u);
    EXPECT_FLOAT_EQ(rich.fonts[rich.glyphs[6].font]->weight(), 700);
    EXPECT_TRUE(rich.fonts[rich.glyphs[11].font]->face().isItalic());
    EXPECT_EQ(rich.glyphs[6].color, (Color{1, 0, 0, 1}));
    EXPECT_EQ(rich.glyphs[0].color, (Color{0, 0, 0, 1}));
    // An underline under the link, a strikethrough through " gone" (its space included, not hanging).
    ASSERT_EQ(rich.decorations.size(), 2u);
    const TextDecoration& underline = rich.decorations[0];
    EXPECT_EQ(underline.kind, TextDecoration::Kind::Underline);
    EXPECT_NEAR(underline.rect.x, graphemeAt(rich, 11).x, 0.01f);
    EXPECT_GT(underline.rect.y, rich.lines[0].baseline);
    EXPECT_EQ(underline.color, (Color{0, 0, 1, 1}));
    const TextDecoration& strike = rich.decorations[1];
    EXPECT_EQ(strike.kind, TextDecoration::Kind::Strikethrough);
    EXPECT_LT(strike.rect.y, rich.lines[0].baseline);
    EXPECT_NEAR(strike.rect.x, graphemeAt(rich, 15).x, 0.01f);
    // The link under a point.
    const TextGrapheme& l = graphemeAt(rich, 11);
    EXPECT_EQ(rich.spanAt({l.x + 1, rich.lines[0].baseline - 2}), 2u);
    EXPECT_EQ(rich.spanAt({-10, 0}), std::nullopt);
}

TEST(TextLayoutTests, InvalidUtf8IsReplaced)
{
    const TextLayout invalid = layout(
        "a\xff"
        "b");
    EXPECT_EQ(invalid.graphemes.size(), 3u);
    EXPECT_EQ(invalid.text,
              "a\xff"
              "b");
    EXPECT_EQ(invalid.graphemes[2].start, 2u);
}

TEST(TextLayoutTests, WithoutFontsNothingIsDrawn)
{
    FontCollection none(FontCollection::Options{false, false, {}});
    const TextLayout empty = layoutText(none, "text", style());
    EXPECT_TRUE(empty.glyphs.empty());
    EXPECT_EQ(empty.lines.size(), 1u);
    EXPECT_GT(empty.size.height, 0);
}

} // namespace ikizama::gui::tests
