#pragma once

// U22: the text of an editor: its paragraphs (the pieces between the line feeds), in blocks of a few hundred with their
// totals, so that a document of hundreds of thousands of lines is edited and measured a paragraph at a time: to find the
// paragraph of a position or of a height is a walk over the totals of the blocks, to change one moves only its block.
// Each paragraph keeps what its editor knows of it: its layout (while it is near the view), its size, whether that was
// measured or is an estimate.
//
// Positions are byte offsets in the UTF-8 of the whole text, where a line feed is one byte between two paragraphs.
#include "text/syntax.h"
#include "text/textlayout.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

// U29: a style over a piece of a text (TextEdit::mark(), the colors of the syntax); what it does not set is the style
// of the text.
struct TextMarkStyle
{
    std::optional<Color> color;
    // Drawn behind the piece (under the selection).
    std::optional<Color> background;
    std::optional<float> weight;
    std::optional<bool> italic;
    bool underline = false;
    bool strikethrough = false;

    friend bool operator==(const TextMarkStyle&, const TextMarkStyle&) = default;
};

// A piece of a paragraph (its bytes) with a style of its editor (an index in its table).
struct TextMark
{
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    std::uint16_t style = 0;

    friend bool operator==(const TextMark&, const TextMark&) = default;
};

struct TextParagraph
{
    std::string text;
    // Its characters (code points).
    std::size_t characters = 0;
    // Laid out by the editor, nullptr when it is not (any more).
    std::unique_ptr<TextLayout> layout;
    // The first x of the layout where something is (the spaces at the end of a line right to left are before 0).
    float left = 0;
    bool measured = false;
    // U29: the pieces marked by the program, in the order they were marked (a later one over an earlier one); they move
    // with the text, a piece deleted loses its mark, a text written in it has none.
    std::vector<TextMark> marks;
    // U29: the colors of the syntax, valid when `highlighted` for the state `syntaxEntry` at its start.
    std::vector<SyntaxRun> syntax;
    SyntaxState syntaxEntry = 0;
    SyntaxState syntaxExit = 0;
    bool highlighted = false;

    [[nodiscard]] float width() const
    {
        return m_width;
    }
    [[nodiscard]] float height() const
    {
        return m_height;
    }

private:
    friend class TextDocument;
    float m_width = 0;
    float m_height = 0;
};

class TextDocument
{
public:
    // A position as a paragraph and an offset in its text.
    struct Place
    {
        std::size_t paragraph = 0;
        std::size_t offset = 0;

        friend bool operator==(const Place&, const Place&) = default;
    };

    // One empty paragraph.
    TextDocument();
    ~TextDocument();
    TextDocument(const TextDocument&) = delete;
    TextDocument& operator=(const TextDocument&) = delete;

    // The bytes and the characters (code points) of the text, the line feeds too.
    [[nodiscard]] std::size_t size() const
    {
        return m_bytes + m_paragraphs - 1;
    }
    [[nodiscard]] std::size_t characters() const
    {
        return m_characters + m_paragraphs - 1;
    }
    [[nodiscard]] std::size_t paragraphCount() const
    {
        return m_paragraphs;
    }
    [[nodiscard]] std::string text() const
    {
        return text(0, size());
    }
    [[nodiscard]] std::string text(std::size_t start, std::size_t end) const;
    // The text is this one (no copy of the document).
    [[nodiscard]] bool equals(std::string_view text) const;

    // Replaces [start, end) with the text (line ends as `\n`: cleanText()). The paragraphs it touches are to be measured
    // again, with the size they had as an estimate, and highlighted again; their marks before and after the change stay.
    void replace(std::size_t start, std::size_t end, std::string_view text);

    [[nodiscard]] const TextParagraph& paragraph(std::size_t index) const;
    [[nodiscard]] TextParagraph& paragraph(std::size_t index);
    [[nodiscard]] Place placeOf(std::size_t position) const;
    [[nodiscard]] std::size_t positionOf(Place place) const;
    // Between positions and characters.
    [[nodiscard]] std::size_t characterOf(std::size_t position) const;
    [[nodiscard]] std::size_t positionOfCharacter(std::size_t character) const;

    // The sizes.
    void setSize(std::size_t index, float width, float height, bool measured);
    // Nothing is measured any more (another width, another font): each paragraph has the size of the estimate.
    void resetSizes(const std::function<Size(const TextParagraph&)>& estimate);
    [[nodiscard]] double height() const
    {
        return m_height;
    }
    // The widest paragraph measured.
    [[nodiscard]] float width() const;
    [[nodiscard]] double topOf(std::size_t index) const;
    // The paragraph at the height (the first or the last one out of the text).
    [[nodiscard]] std::size_t paragraphAt(double y) const;
    // Drops the layouts of the paragraphs out of [first, last] (their sizes stay).
    void dropLayouts(std::size_t first, std::size_t last);
    // U29: the function on the paragraphs from `first` to `last` (included), in order, with their indexes: a walk of the
    // blocks (paragraph() looks for the block of each one); false from the function stops it.
    void forEachParagraph(std::size_t first,
                          std::size_t last,
                          const std::function<bool(std::size_t, TextParagraph&)>& function);

private:
    struct Block;

    // The block of a paragraph and the index of its first one.
    [[nodiscard]] std::size_t blockOf(std::size_t paragraph, std::size_t& first) const;
    void recount(Block& block);
    void recountAll();
    // Cuts a block that grew too much, removes an empty one.
    void balance(std::size_t block);

    std::vector<std::unique_ptr<Block>> m_blocks;
    std::size_t m_paragraphs = 0;
    std::size_t m_bytes = 0;
    std::size_t m_characters = 0;
    double m_height = 0;
};

} // namespace ikizama::gui
