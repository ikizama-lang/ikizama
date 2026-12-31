#include "text/textsegments.h"

#include <unicode/brkiter.h>
#include <unicode/ubrk.h>
#include <unicode/uchar.h>
#include <unicode/utext.h>
#include <unicode/utf8.h>

#include <algorithm>
#include <cstdint>
#include <memory>

namespace ikizama::gui {

namespace {

enum class Kind {
    Grapheme,
    Word,
};

// The iterator of ICU over a text in UTF-8, whose offsets are bytes. One per thread and kind (making one loads its rules),
// pointed to the text while this lives.
class Segments
{
public:
    Segments(std::string_view text, Kind kind) : m_iterator(iterator(kind)), m_size(text.size())
    {
        UErrorCode status = U_ZERO_ERROR;
        m_text = utext_openUTF8(nullptr, text.data() != nullptr ? text.data() : "", std::int64_t(text.size()), &status);

        if (m_iterator != nullptr && U_SUCCESS(status)) {
            m_iterator->setText(m_text, status);
        }

        m_valid = m_iterator != nullptr && U_SUCCESS(status);
    }
    ~Segments()
    {
        if (m_iterator != nullptr) {
            m_iterator->setText(icu::UnicodeString());
        }

        utext_close(m_text);
    }
    Segments(const Segments&) = delete;
    Segments& operator=(const Segments&) = delete;

    [[nodiscard]] std::size_t following(std::size_t position)
    {
        if (!m_valid || position >= m_size) {
            return m_size;
        }

        const std::int32_t found = m_iterator->following(std::int32_t(position));
        return found == icu::BreakIterator::DONE ? m_size : std::size_t(found);
    }
    [[nodiscard]] std::size_t preceding(std::size_t position)
    {
        if (!m_valid || position == 0) {
            return 0;
        }

        const std::int32_t found = m_iterator->preceding(std::int32_t(std::min(position, m_size)));
        return found == icu::BreakIterator::DONE ? 0 : std::size_t(found);
    }
    [[nodiscard]] bool isBoundary(std::size_t position)
    {
        return !m_valid || position == 0 || position >= m_size || m_iterator->isBoundary(std::int32_t(position)) != 0;
    }
    // The segment that ends where the last following() stopped is a word (letters, digits, ideographs).
    [[nodiscard]] bool isWord() const
    {
        return m_valid && m_iterator->getRuleStatus() >= UBRK_WORD_NONE_LIMIT;
    }

private:
    static icu::BreakIterator* iterator(Kind kind)
    {
        const auto make = [](Kind made) {
            UErrorCode status = U_ZERO_ERROR;
            const icu::Locale& root = icu::Locale::getRoot();
            std::unique_ptr<icu::BreakIterator> created(made == Kind::Grapheme
                                                            ? icu::BreakIterator::createCharacterInstance(root, status)
                                                            : icu::BreakIterator::createWordInstance(root, status));
            return U_SUCCESS(status) ? std::move(created) : nullptr;
        };
        thread_local const std::unique_ptr<icu::BreakIterator> graphemes = make(Kind::Grapheme);
        thread_local const std::unique_ptr<icu::BreakIterator> words = make(Kind::Word);
        return kind == Kind::Grapheme ? graphemes.get() : words.get();
    }

    icu::BreakIterator* m_iterator;
    UText* m_text = nullptr;
    std::size_t m_size;
    bool m_valid = false;
};

// The white space at the position, if any: [start, end).
std::pair<std::size_t, std::size_t> spacesAt(std::string_view text, std::size_t position)
{
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    const auto length = std::int32_t(text.size());
    auto start = std::int32_t(position);
    auto end = std::int32_t(position);

    while (end < length) {
        std::int32_t next = end;
        UChar32 c = 0;
        U8_NEXT(bytes, next, length, c);

        if (c < 0 || !u_isUWhiteSpace(c)) {
            break;
        }

        end = next;
    }

    while (start > 0) {
        std::int32_t previous = start;
        UChar32 c = 0;
        U8_PREV(bytes, 0, previous, c);

        if (c < 0 || !u_isUWhiteSpace(c)) {
            break;
        }

        start = previous;
    }

    return {std::size_t(start), std::size_t(end)};
}

} // namespace

std::size_t nextGrapheme(std::string_view text, std::size_t position)
{
    return Segments(text, Kind::Grapheme).following(position);
}

std::size_t previousGrapheme(std::string_view text, std::size_t position)
{
    return Segments(text, Kind::Grapheme).preceding(position);
}

std::size_t graphemeAt(std::string_view text, std::size_t position)
{
    position = std::min(position, text.size());
    Segments segments(text, Kind::Grapheme);
    return segments.isBoundary(position) ? position : segments.preceding(position);
}

std::size_t nextWordEnd(std::string_view text, std::size_t position)
{
    Segments segments(text, Kind::Word);
    std::size_t at = position;

    while (at < text.size()) {
        at = segments.following(at);

        if (segments.isWord()) {
            break;
        }
    }

    return std::min(at, text.size());
}

std::size_t nextWordStart(std::string_view text, std::size_t position)
{
    Segments segments(text, Kind::Word);
    // The segment at the position goes whatever it is; then the first one that is a word.
    std::size_t start = segments.following(position);

    while (start < text.size()) {
        const std::size_t end = segments.following(start);

        if (segments.isWord()) {
            return start;
        }

        start = end;
    }

    return text.size();
}

std::size_t previousWordStart(std::string_view text, std::size_t position)
{
    Segments segments(text, Kind::Word);
    std::size_t start = std::min(position, text.size());

    while (start > 0) {
        start = segments.preceding(start);
        (void)segments.following(start);

        if (segments.isWord()) {
            break;
        }
    }

    return start;
}

std::pair<std::size_t, std::size_t> wordAt(std::string_view text, std::size_t position)
{
    if (text.empty()) {
        return {0, 0};
    }

    Segments segments(text, Kind::Word);
    // After the last character: the word that ends there.
    const std::size_t at = position >= text.size() ? segments.preceding(text.size()) : position;
    const std::size_t end = segments.following(at);
    const bool word = segments.isWord();
    const std::size_t start = segments.preceding(end);

    if (!word) {
        // ICU may give the spaces one by one.
        if (const auto spaces = spacesAt(text, start); spaces.second > start) {
            return spaces;
        }
    }

    return {start, end};
}

std::size_t countCharacters(std::string_view text)
{
    return std::size_t(std::count_if(
        text.begin(), text.end(), [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }));
}

std::size_t offsetOfCharacter(std::string_view text, std::size_t character)
{
    for (std::size_t offset = 0; offset < text.size(); ++offset) {
        if ((static_cast<unsigned char>(text[offset]) & 0xC0) != 0x80 && character-- == 0) {
            return offset;
        }
    }

    return text.size();
}

std::string cleanText(std::string_view text, bool singleLine)
{
    std::string result;
    result.reserve(text.size());
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    const auto length = std::int32_t(text.size());

    for (std::int32_t at = 0; at < length;) {
        const std::int32_t start = at;
        UChar32 c = 0;
        U8_NEXT(bytes, at, length, c);

        if (c < 0) {
            result += "\xEF\xBF\xBD";
        }
        else if (c == '\r' || c == '\n') {
            if (c == '\r' && at < length && bytes[at] == '\n') {
                ++at;
            }

            result += singleLine ? ' ' : '\n';
        }
        else if (c == '\t') {
            result += singleLine ? ' ' : '\t';
        }
        else if (c >= 0x20 && c != 0x7f) {
            result.append(text, std::size_t(start), std::size_t(at - start));
        }
    }

    return result;
}

} // namespace ikizama::gui
