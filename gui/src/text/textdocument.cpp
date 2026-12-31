#include "text/textdocument.h"

#include "text/textsegments.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace ikizama::gui {

namespace {

constexpr std::size_t BlockSize = 256;
constexpr std::size_t LargestBlock = 2 * BlockSize;

TextParagraph makeParagraph(std::string_view text)
{
    TextParagraph paragraph;
    paragraph.text = std::string(text);
    paragraph.characters = countCharacters(text);
    return paragraph;
}

} // namespace

struct TextDocument::Block
{
    std::vector<TextParagraph> paragraphs;
    // The totals of its paragraphs (the line feeds not counted).
    std::size_t bytes = 0;
    std::size_t characters = 0;
    double height = 0;
    float width = 0;
};

TextDocument::TextDocument()
{
    m_blocks.push_back(std::make_unique<Block>());
    m_blocks.front()->paragraphs.emplace_back();
    recountAll();
}

TextDocument::~TextDocument() = default;

void TextDocument::recount(Block& block)
{
    block.bytes = 0;
    block.characters = 0;
    block.height = 0;
    block.width = 0;

    for (const TextParagraph& paragraph : block.paragraphs) {
        block.bytes += paragraph.text.size();
        block.characters += paragraph.characters;
        block.height += double(paragraph.m_height);
        block.width = std::max(block.width, paragraph.m_width);
    }
}

void TextDocument::recountAll()
{
    m_paragraphs = 0;
    m_bytes = 0;
    m_characters = 0;
    m_height = 0;

    for (const auto& block : m_blocks) {
        recount(*block);
        m_paragraphs += block->paragraphs.size();
        m_bytes += block->bytes;
        m_characters += block->characters;
        m_height += block->height;
    }
}

std::size_t TextDocument::blockOf(std::size_t paragraph, std::size_t& first) const
{
    first = 0;
    std::size_t index = 0;

    while (index + 1 < m_blocks.size() && paragraph >= first + m_blocks[index]->paragraphs.size()) {
        first += m_blocks[index]->paragraphs.size();
        ++index;
    }

    return index;
}

const TextParagraph& TextDocument::paragraph(std::size_t index) const
{
    std::size_t first = 0;
    const Block& block = *m_blocks[blockOf(index, first)];
    return block.paragraphs[std::min(index - first, block.paragraphs.size() - 1)];
}

TextParagraph& TextDocument::paragraph(std::size_t index)
{
    return const_cast<TextParagraph&>(std::as_const(*this).paragraph(index));
}

TextDocument::Place TextDocument::placeOf(std::size_t position) const
{
    position = std::min(position, size());
    std::size_t paragraph = 0;

    for (const auto& block : m_blocks) {
        const std::size_t length = block->bytes + block->paragraphs.size();

        if (position < length) {
            for (const TextParagraph& candidate : block->paragraphs) {
                if (position <= candidate.text.size()) {
                    return {paragraph, position};
                }

                position -= candidate.text.size() + 1;
                ++paragraph;
            }
        }

        position -= length;
        paragraph += block->paragraphs.size();
    }

    return {m_paragraphs - 1, m_blocks.back()->paragraphs.back().text.size()};
}

std::size_t TextDocument::positionOf(Place place) const
{
    std::size_t position = 0;
    std::size_t first = 0;

    for (const auto& block : m_blocks) {
        if (place.paragraph < first + block->paragraphs.size()) {
            for (std::size_t index = 0; index < place.paragraph - first; ++index) {
                position += block->paragraphs[index].text.size() + 1;
            }

            return position + std::min(place.offset, block->paragraphs[place.paragraph - first].text.size());
        }

        position += block->bytes + block->paragraphs.size();
        first += block->paragraphs.size();
    }

    return size();
}

std::size_t TextDocument::characterOf(std::size_t position) const
{
    const Place place = placeOf(position);
    std::size_t characters = 0;
    std::size_t first = 0;

    for (const auto& block : m_blocks) {
        if (place.paragraph < first + block->paragraphs.size()) {
            for (std::size_t index = 0; index < place.paragraph - first; ++index) {
                characters += block->paragraphs[index].characters + 1;
            }

            const std::string_view text = block->paragraphs[place.paragraph - first].text;
            return characters + countCharacters(text.substr(0, place.offset));
        }

        characters += block->characters + block->paragraphs.size();
        first += block->paragraphs.size();
    }

    return characters;
}

std::size_t TextDocument::positionOfCharacter(std::size_t character) const
{
    if (character >= characters()) {
        return size();
    }

    std::size_t position = 0;

    for (const auto& block : m_blocks) {
        const std::size_t length = block->characters + block->paragraphs.size();

        if (character < length) {
            for (const TextParagraph& paragraph : block->paragraphs) {
                if (character <= paragraph.characters) {
                    return position + offsetOfCharacter(paragraph.text, character);
                }

                character -= paragraph.characters + 1;
                position += paragraph.text.size() + 1;
            }
        }

        character -= length;
        position += block->bytes + block->paragraphs.size();
    }

    return size();
}

std::string TextDocument::text(std::size_t start, std::size_t end) const
{
    end = std::min(end, size());
    std::string result;

    if (start >= end) {
        return result;
    }

    result.reserve(end - start);
    const Place from = placeOf(start);
    std::size_t first = 0;
    std::size_t offset = from.offset;

    for (std::size_t block = blockOf(from.paragraph, first), index = from.paragraph - first; block < m_blocks.size();
         ++block, index = 0) {
        for (; index < m_blocks[block]->paragraphs.size(); ++index) {
            const std::string& text = m_blocks[block]->paragraphs[index].text;
            const std::size_t wanted = end - start - result.size();
            result.append(text, offset, wanted);
            offset = 0;

            if (result.size() == end - start) {
                return result;
            }

            result += '\n';

            if (result.size() == end - start) {
                return result;
            }
        }
    }

    return result;
}

bool TextDocument::equals(std::string_view text) const
{
    if (text.size() != size()) {
        return false;
    }

    bool first = true;

    for (const auto& block : m_blocks) {
        for (const TextParagraph& paragraph : block->paragraphs) {
            if (!first) {
                if (text.front() != '\n') {
                    return false;
                }

                text.remove_prefix(1);
            }

            first = false;

            if (!text.starts_with(paragraph.text)) {
                return false;
            }

            text.remove_prefix(paragraph.text.size());
        }
    }

    return true;
}

void TextDocument::balance(std::size_t index)
{
    std::vector<TextParagraph>& paragraphs = m_blocks[index]->paragraphs;

    if (paragraphs.empty() && m_blocks.size() > 1) {
        m_blocks.erase(m_blocks.begin() + std::ptrdiff_t(index));
        return;
    }

    if (paragraphs.size() <= LargestBlock) {
        recount(*m_blocks[index]);
        return;
    }

    std::vector<std::unique_ptr<Block>> pieces;

    for (std::size_t start = 0; start < paragraphs.size(); start += BlockSize) {
        auto piece = std::make_unique<Block>();
        const auto from = paragraphs.begin() + std::ptrdiff_t(start);
        const auto to = paragraphs.begin() + std::ptrdiff_t(std::min(start + BlockSize, paragraphs.size()));
        piece->paragraphs.assign(std::make_move_iterator(from), std::make_move_iterator(to));
        recount(*piece);
        pieces.push_back(std::move(piece));
    }

    const auto at = m_blocks.erase(m_blocks.begin() + std::ptrdiff_t(index));
    m_blocks.insert(at, std::make_move_iterator(pieces.begin()), std::make_move_iterator(pieces.end()));
}

void TextDocument::replace(std::size_t start, std::size_t end, std::string_view text)
{
    end = std::min(end, size());
    start = std::min(start, end);
    const Place from = placeOf(start);
    const Place to = placeOf(end);
    std::size_t firstOfBlock = 0;
    const std::size_t blockIndex = blockOf(from.paragraph, firstOfBlock);
    Block& block = *m_blocks[blockIndex];
    TextParagraph& head = block.paragraphs[from.paragraph - firstOfBlock];
    const float estimatedWidth = head.m_width;
    const float estimatedHeight = head.m_height;

    // The paragraphs that take the place of [from, to].
    const std::string tail = paragraph(to.paragraph).text.substr(to.offset);
    // U29: the marks before the change and after it.
    std::vector<TextMark> before;
    std::vector<TextMark> after;

    for (const TextMark& mark : head.marks) {
        if (mark.start < from.offset) {
            before.push_back({mark.start, std::min(mark.end, std::uint32_t(from.offset)), mark.style});
        }
    }

    for (const TextMark& mark : paragraph(to.paragraph).marks) {
        if (mark.end > to.offset) {
            after.push_back({std::uint32_t(std::max<std::size_t>(mark.start, to.offset) - to.offset),
                             std::uint32_t(mark.end - to.offset),
                             mark.style});
        }
    }

    std::vector<TextParagraph> added;
    std::string current = head.text.substr(0, from.offset);

    for (;;) {
        const std::size_t feed = text.find('\n');
        current += text.substr(0, feed);

        if (feed == std::string_view::npos) {
            break;
        }

        added.push_back(makeParagraph(current));
        current.clear();
        text.remove_prefix(feed + 1);
    }

    added.push_back(makeParagraph(current + tail));
    added.front().marks = std::move(before);
    const auto shift = std::uint32_t(added.back().text.size() - tail.size());

    for (TextMark mark : after) {
        mark.start += shift;
        mark.end += shift;
        added.back().marks.push_back(mark);
    }

    for (TextParagraph& paragraph : added) {
        paragraph.m_width = estimatedWidth;
        paragraph.m_height = estimatedHeight;
    }

    // The old ones go: the first in its place, those after it from their blocks.
    const std::size_t removed = to.paragraph - from.paragraph + 1;
    const std::size_t at = from.paragraph - firstOfBlock;
    const std::size_t here = std::min(removed, block.paragraphs.size() - at);
    block.paragraphs.erase(block.paragraphs.begin() + std::ptrdiff_t(at),
                           block.paragraphs.begin() + std::ptrdiff_t(at + here));
    std::size_t left = removed - here;

    while (left > 0) {
        Block& next = *m_blocks[blockIndex + 1];
        const std::size_t count = std::min(left, next.paragraphs.size());
        next.paragraphs.erase(next.paragraphs.begin(), next.paragraphs.begin() + std::ptrdiff_t(count));
        left -= count;

        if (next.paragraphs.empty()) {
            m_blocks.erase(m_blocks.begin() + std::ptrdiff_t(blockIndex + 1));
        }
        else {
            recount(next);
        }
    }

    block.paragraphs.insert(block.paragraphs.begin() + std::ptrdiff_t(at),
                            std::make_move_iterator(added.begin()),
                            std::make_move_iterator(added.end()));
    balance(blockIndex);

    m_paragraphs = 0;
    m_bytes = 0;
    m_characters = 0;
    m_height = 0;

    for (const auto& each : m_blocks) {
        m_paragraphs += each->paragraphs.size();
        m_bytes += each->bytes;
        m_characters += each->characters;
        m_height += each->height;
    }
}

void TextDocument::setSize(std::size_t index, float width, float height, bool measured)
{
    std::size_t first = 0;
    Block& block = *m_blocks[blockOf(index, first)];
    TextParagraph& paragraph = block.paragraphs[index - first];
    paragraph.measured = measured;
    const float widthBefore = std::exchange(paragraph.m_width, width);
    const float heightBefore = std::exchange(paragraph.m_height, height);
    block.height += double(height) - double(heightBefore);
    m_height += double(height) - double(heightBefore);

    if (width >= block.width) {
        block.width = width;
    }
    else if (widthBefore == block.width) {
        block.width = 0;

        for (const TextParagraph& each : block.paragraphs) {
            block.width = std::max(block.width, each.m_width);
        }
    }
}

void TextDocument::resetSizes(const std::function<Size(const TextParagraph&)>& estimate)
{
    for (const auto& block : m_blocks) {
        for (TextParagraph& paragraph : block->paragraphs) {
            const Size size = estimate(paragraph);
            paragraph.m_width = size.width;
            paragraph.m_height = size.height;
            paragraph.measured = false;
            paragraph.layout.reset();
        }
    }

    recountAll();
}

float TextDocument::width() const
{
    float width = 0;

    for (const auto& block : m_blocks) {
        width = std::max(width, block->width);
    }

    return width;
}

double TextDocument::topOf(std::size_t index) const
{
    double top = 0;
    std::size_t first = 0;

    for (const auto& block : m_blocks) {
        if (index < first + block->paragraphs.size()) {
            for (std::size_t each = 0; each < index - first; ++each) {
                top += double(block->paragraphs[each].m_height);
            }

            return top;
        }

        top += block->height;
        first += block->paragraphs.size();
    }

    return top;
}

std::size_t TextDocument::paragraphAt(double y) const
{
    std::size_t index = 0;

    for (const auto& block : m_blocks) {
        if (y < block->height) {
            for (const TextParagraph& paragraph : block->paragraphs) {
                if (y < double(paragraph.m_height)) {
                    return index;
                }

                y -= double(paragraph.m_height);
                ++index;
            }

            // Less than the rounding of the total.
            return index - 1;
        }

        y -= block->height;
        index += block->paragraphs.size();
    }

    return m_paragraphs - 1;
}

void TextDocument::forEachParagraph(std::size_t first,
                                    std::size_t last,
                                    const std::function<bool(std::size_t, TextParagraph&)>& function)
{
    if (first > last || first >= m_paragraphs) {
        return;
    }

    std::size_t start = 0;
    std::size_t index = first;

    for (std::size_t block = blockOf(first, start); block < m_blocks.size() && index <= last; ++block) {
        auto& paragraphs = m_blocks[block]->paragraphs;

        for (std::size_t at = index - start; at < paragraphs.size() && index <= last; ++at, ++index) {
            if (!function(index, paragraphs[at])) {
                return;
            }
        }

        start += paragraphs.size();
    }
}

void TextDocument::dropLayouts(std::size_t first, std::size_t last)
{
    std::size_t index = 0;

    for (const auto& block : m_blocks) {
        for (TextParagraph& paragraph : block->paragraphs) {
            if (index < first || index > last) {
                paragraph.layout.reset();
            }

            ++index;
        }
    }
}

} // namespace ikizama::gui
