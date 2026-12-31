#include "text/linebreak.h"

#include <unicode/brkiter.h>
#include <unicode/utf16.h>

#include <map>
#include <memory>

namespace ikizama::gui {

namespace {

// JIS X 4051 (行頭禁則和字 and the usual additions of Japanese typesetting): closing brackets and punctuation,
// iteration marks and the long vowel, small kana, hyphens, wave dash, marks, middle dot, colons.
constexpr std::u32string_view NoLineStart =
    U"、。，．,.)）]］｝}〕〉》」』】〙〗〟’”｠»"
    U"ヽヾゝゞ々〻ー"
    U"ぁぃぅぇぉっゃゅょゎゕゖァィゥェォッャュョヮヵヶㇰㇱㇲㇳㇴㇵㇶㇷㇸㇹㇺㇻㇼㇽㇾㇿ"
    U"‐゠–〜～?!？！‼⁇⁈⁉・:;：；";
// 行末禁則和字.
constexpr std::u32string_view NoLineEnd = U"(（[［{｛〔〈《「『【〘〖〝‘“｟«";

// ICU's line break iterator for a locale and its strictness: one per thread and kind (creating one loads the rules).
icu::BreakIterator* breakIterator(const std::string& locale, bool strict)
{
    thread_local std::map<std::pair<std::string, bool>, std::unique_ptr<icu::BreakIterator>> iterators;
    auto& slot = iterators[{locale, strict}];

    if (!slot) {
        UErrorCode status = U_ZERO_ERROR;
        icu::Locale icuLocale = icu::Locale::forLanguageTag(locale.empty() ? "und" : locale, status);

        if (U_FAILURE(status)) {
            status = U_ZERO_ERROR;
            icuLocale = icu::Locale::getRoot();
        }

        if (strict) {
            icuLocale.setKeywordValue("lb", "strict", status);
            status = U_ZERO_ERROR;
        }

        slot.reset(icu::BreakIterator::createLineInstance(icuLocale, status));

        if (U_FAILURE(status)) {
            slot.reset();
        }
    }

    return slot.get();
}

char32_t codePointAt(std::u16string_view text, std::size_t offset)
{
    UChar32 c = 0;
    U16_GET(text.data(), 0, offset, text.size(), c);
    return char32_t(c);
}

char32_t codePointBefore(std::u16string_view text, std::size_t offset)
{
    UChar32 c = 0;
    U16_PREV(text.data(), 0, offset, c);
    return char32_t(c);
}

} // namespace

bool isNoLineStart(char32_t character)
{
    return NoLineStart.find(character) != std::u32string_view::npos;
}

bool isNoLineEnd(char32_t character)
{
    return NoLineEnd.find(character) != std::u32string_view::npos;
}

bool isLineFeed(char32_t c)
{
    return c == U'\n' || c == U'\r' || c == 0x2028 || c == 0x2029 || c == 0x85 || c == 0x0b || c == 0x0c;
}

std::vector<LineBreak> lineBreaks(std::u16string_view text, const std::string& locale, bool strict)
{
    std::vector<LineBreak> result;

    if (text.empty()) {
        result.push_back({0, false});
        return result;
    }

    icu::BreakIterator* iterator = breakIterator(locale, strict);

    if (iterator == nullptr) {
        // No ICU data: only the line feeds and the end.
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (isLineFeed(text[i]) && !(text[i] == u'\r' && i + 1 < text.size() && text[i + 1] == u'\n')) {
                result.push_back({i + 1, i + 1 < text.size()});
            }
        }

        if (result.empty() || result.back().offset != text.size()) {
            result.push_back({text.size(), false});
        }

        result.back().mandatory = false;
        return result;
    }

    UErrorCode status = U_ZERO_ERROR;
    UText* utext = utext_openUChars(nullptr, text.data(), int64_t(text.size()), &status);
    iterator->setText(utext, status);

    for (int32_t position = iterator->next(); position != icu::BreakIterator::DONE; position = iterator->next()) {
        const auto offset = std::size_t(position);
        const bool hard = offset < text.size() && iterator->getRuleStatus() >= UBRK_LINE_HARD &&
                          iterator->getRuleStatus() < UBRK_LINE_HARD_LIMIT;
        if (strict && offset < text.size() && !hard) {
            if (isNoLineStart(codePointAt(text, offset)) || isNoLineEnd(codePointBefore(text, offset))) {
                continue;
            }
        }

        // A hard break of ICU is after the line feed; the end of the text is never mandatory.
        result.push_back({offset, hard || (offset < text.size() && isLineFeed(codePointBefore(text, offset)))});
    }

    utext_close(utext);
    iterator->setText(icu::UnicodeString());

    if (result.empty() || result.back().offset != text.size()) {
        result.push_back({text.size(), false});
    }

    return result;
}

} // namespace ikizama::gui
