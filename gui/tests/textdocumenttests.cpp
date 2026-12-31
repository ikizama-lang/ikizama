// U22: the text under the field: the segments of a text (graphemes, words), the document in paragraphs against a plain
// string, the masks.
#include "text/textdocument.h"
#include "text/textmask.h"
#include "text/textsegments.h"
#include "textfonts.h"

#include <gtest/gtest.h>

#include <cmath>
#include <random>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

TEST(TextSegmentsTests, Graphemes)
{
    const std::string family = "👨‍👩‍👧";
    const std::string text = "a" + family + "é";
    EXPECT_EQ(nextGrapheme(text, 0), 1u);
    EXPECT_EQ(nextGrapheme(text, 1), 1 + family.size());
    EXPECT_EQ(previousGrapheme(text, 1 + family.size()), 1u);
    EXPECT_EQ(nextGrapheme(text, text.size()), text.size());
    EXPECT_EQ(previousGrapheme(text, 0), 0u);
    // Inside a grapheme: its start.
    EXPECT_EQ(graphemeAt(text, 5), 1u);
    EXPECT_EQ(graphemeAt("e\xCC\x81", 1), 0u);
    EXPECT_EQ(nextGrapheme("", 0), 0u);
}

TEST(TextSegmentsTests, Words)
{
    const std::string text = "The quick, brown  fox";
    EXPECT_EQ(nextWordStart(text, 0), 4u);
    EXPECT_EQ(nextWordStart(text, 4), 11u);
    EXPECT_EQ(nextWordStart(text, 18), text.size());
    EXPECT_EQ(nextWordEnd(text, 0), 3u);
    EXPECT_EQ(nextWordEnd(text, 3), 9u);
    EXPECT_EQ(previousWordStart(text, text.size()), 18u);
    EXPECT_EQ(previousWordStart(text, 11), 4u);
    EXPECT_EQ(previousWordStart(text, 2), 0u);
    EXPECT_EQ(wordAt(text, 5), (std::pair<std::size_t, std::size_t>{4, 9}));
    EXPECT_EQ(wordAt(text, 9), (std::pair<std::size_t, std::size_t>{9, 10}));
    EXPECT_EQ(wordAt(text, 17), (std::pair<std::size_t, std::size_t>{16, 18}));
    EXPECT_EQ(wordAt(text, text.size()), (std::pair<std::size_t, std::size_t>{18, 21}));
    EXPECT_EQ(wordAt("", 0), (std::pair<std::size_t, std::size_t>{0, 0}));
    // An apostrophe is inside its word.
    EXPECT_EQ(wordAt("don't", 1), (std::pair<std::size_t, std::size_t>{0, 5}));
}

TEST(TextSegmentsTests, CleanText)
{
    EXPECT_EQ(cleanText("a\r\nb\rc\nd", false), "a\nb\nc\nd");
    EXPECT_EQ(cleanText("a\r\nb\tc", true), "a b c");
    EXPECT_EQ(cleanText(std::string("a\0b\x1b[0m\x7f", 8), false), "ab[0m");
    EXPECT_EQ(cleanText("a\xFFz", false), "a\xEF\xBF\xBDz");
    EXPECT_EQ(countCharacters("日本x"), 3u);
    EXPECT_EQ(offsetOfCharacter("日本x", 2), 6u);
    EXPECT_EQ(offsetOfCharacter("日本x", 9), 7u);
}

TEST(TextDocumentTests, RandomEditsAgainstAString)
{
    std::mt19937 random(7);
    const auto upTo = [&](std::size_t maximum) {
        return std::size_t(random() % (maximum + 1));
    };
    TextDocument document;
    std::string text;
    const std::vector<std::string> pieces{"", "a", "\n", "è", "日本\n語", "one two\nthree\n\nfour", "\n\n\n"};
    std::string many;

    for (int line = 0; line < 700; ++line) {
        many += "line " + std::to_string(line) + "\n";
    }

    const auto boundary = [&](std::size_t at) {
        while (at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) {
            ++at;
        }

        return at;
    };

    for (int turn = 0; turn < 1500; ++turn) {
        std::size_t start = boundary(upTo(text.size()));
        std::size_t end = boundary(std::min(text.size(), start + upTo(turn % 50 == 0 ? 6000 : 12)));
        const std::string& piece = turn % 100 == 3 ? many : pieces[upTo(pieces.size() - 1)];
        document.replace(start, end, piece);
        text.replace(start, end - start, piece);
        ASSERT_EQ(document.size(), text.size());
        ASSERT_EQ(document.characters(), countCharacters(text));
        const std::size_t position = boundary(upTo(text.size()));
        const TextDocument::Place place = document.placeOf(position);
        ASSERT_EQ(place.paragraph,
                  std::size_t(std::count(text.begin(), text.begin() + std::ptrdiff_t(position), '\n')));
        ASSERT_EQ(document.positionOf(place), position);
        const std::size_t character = countCharacters(std::string_view(text).substr(0, position));
        ASSERT_EQ(document.characterOf(position), character);
        ASSERT_EQ(document.positionOfCharacter(character), position);
        const std::size_t to = boundary(std::min(text.size(), position + upTo(3000)));
        ASSERT_EQ(document.text(position, to), text.substr(position, to - position));

        if (turn % 50 == 0) {
            ASSERT_EQ(document.text(), text);
            ASSERT_TRUE(document.equals(text));
            ASSERT_FALSE(document.equals(text + "x"));
        }
    }
}

// U29: the marks of the paragraphs through random changes, against the style of each byte (the last mark over it); a
// line feed has none.
TEST(TextDocumentTests, MarksThroughRandomEdits)
{
    std::mt19937 random(11);
    const auto upTo = [&](std::size_t maximum) {
        return std::size_t(random() % (maximum + 1));
    };
    TextDocument document;
    std::string text;
    std::vector<int> styles;
    const std::vector<std::string> pieces{"", "ab", "\n", "x\ny", "one\n\ntwo", "\n\n"};

    for (int turn = 0; turn < 3000; ++turn) {
        const std::size_t start = upTo(text.size());
        const std::size_t end = std::min(text.size(), start + upTo(8));

        if (turn % 3 == 0) {
            // A mark, as TextEdit::mark() splits it.
            const auto style = std::uint16_t(turn % 7);
            const auto from = document.placeOf(start);
            const auto to = document.placeOf(end);

            for (std::size_t paragraph = from.paragraph; paragraph <= to.paragraph; ++paragraph) {
                TextParagraph& marked = document.paragraph(paragraph);
                const std::size_t begin = paragraph == from.paragraph ? from.offset : 0;
                const std::size_t finish = paragraph == to.paragraph ? to.offset : marked.text.size();

                if (begin < finish) {
                    marked.marks.push_back({std::uint32_t(begin), std::uint32_t(finish), style});
                }
            }

            for (std::size_t at = start; at < end; ++at) {
                if (text[at] != '\n') {
                    styles[at] = style;
                }
            }
        }
        else {
            const std::string& piece = pieces[upTo(pieces.size() - 1)];
            document.replace(start, end, piece);
            text.replace(start, end - start, piece);
            styles.erase(styles.begin() + std::ptrdiff_t(start), styles.begin() + std::ptrdiff_t(end));
            styles.insert(styles.begin() + std::ptrdiff_t(start), piece.size(), -1);
        }

        // The style of each byte from the marks.
        std::vector<int> seen(text.size(), -1);
        std::size_t offset = 0;

        for (std::size_t paragraph = 0; paragraph < document.paragraphCount(); ++paragraph) {
            const TextParagraph& each = document.paragraph(paragraph);

            for (const TextMark& mark : each.marks) {
                ASSERT_LE(mark.start, mark.end);
                ASSERT_LE(mark.end, each.text.size());

                for (std::size_t at = mark.start; at < mark.end; ++at) {
                    seen[offset + at] = mark.style;
                }
            }

            offset += each.text.size() + 1;
        }

        ASSERT_EQ(seen, styles) << "turn " << turn;
    }
}

TEST(TextDocumentTests, Sizes)
{
    TextDocument document;
    std::string text;

    for (int line = 0; line < 2000; ++line) {
        text += (line > 0 ? "\n" : "") + std::to_string(line);
    }

    document.replace(0, 0, text);
    ASSERT_EQ(document.paragraphCount(), 2000u);
    document.resetSizes([](const TextParagraph&) { return Size{0, 10}; });
    EXPECT_EQ(document.height(), 20000);
    EXPECT_EQ(document.topOf(1500), 15000);
    EXPECT_EQ(document.paragraphAt(15009.9), 1500u);
    document.setSize(700, 80, 35, true);
    EXPECT_EQ(document.height(), 20025);
    EXPECT_EQ(document.topOf(700), 7000);
    EXPECT_EQ(document.topOf(701), 7035);
    EXPECT_EQ(document.paragraphAt(7034), 700u);
    EXPECT_EQ(document.width(), 80);
    document.setSize(700, 5, 10, true);
    EXPECT_EQ(document.width(), 5);
    EXPECT_EQ(document.paragraphAt(1e9), 1999u);
    EXPECT_EQ(document.paragraphAt(-5), 0u);
    // A change keeps the sizes of the others.
    document.setSize(1999, 0, 50, true);
    document.replace(0, document.positionOf({1000, 0}), "");
    EXPECT_EQ(document.paragraphCount(), 1000u);
    EXPECT_EQ(document.height(), 10040);
}

TEST(TextMaskTests, Shapes)
{
    const auto typed = [](std::string_view mask, std::string_view text) {
        return applyMask(mask, text, text.size(), true).text;
    };
    EXPECT_EQ(typed("##/##/####", "1"), "1");
    EXPECT_EQ(typed("##/##/####", "12"), "12/");
    EXPECT_EQ(typed("##/##/####", "12/"), "12/");
    EXPECT_EQ(typed("##/##/####", "25122026"), "25/12/2026");
    EXPECT_EQ(typed("##/##/####", "25/12/20269"), "25/12/2026");
    EXPECT_EQ(typed("##/##/####", "a1-2"), "12/");
    EXPECT_EQ(typed("+39 ###", "333"), "+39 333");
    EXPECT_EQ(typed("AA-##", "ab12"), "ab-12");
    EXPECT_EQ(typed("\\###", "7"), "#7");
    EXPECT_EQ(typed("N*", "é?"), "é?");
    // A deletion does not write the signs again.
    EXPECT_EQ(applyMask("##/##", "12", 2, false).text, "12");
    // From the middle the rest moves, the caret stays where the hand is.
    const MaskedText middle = applyMask("##/##/##", "19/2/34", 2, true);
    EXPECT_EQ(middle.text, "19/23/4");
    EXPECT_EQ(middle.caret, 2u);
    EXPECT_TRUE(maskComplete("##/##", "12/34"));
    EXPECT_FALSE(maskComplete("##/##", "12/3"));
    EXPECT_FALSE(maskComplete("##/##", ""));
}

} // namespace ikizama::gui::tests
