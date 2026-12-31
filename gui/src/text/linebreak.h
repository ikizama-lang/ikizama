#pragma once

// U04: the line break opportunities of a text (UAX #14 through ICU), with the locale and the
// Japanese kinsoku as an option.
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

struct LineBreak
{
    // A line can start at this offset (UTF-16 code units).
    std::size_t offset = 0;
    // A line feed before it: the line must break here.
    bool mandatory = false;
};

// The opportunities in order, the end of the text last (never mandatory). Strict: ICU's strict rules for the locale
// and the kinsoku of JIS X 4051 (no line starts with small kana, iteration marks, the long vowel, closing brackets or
// punctuation; no line ends with an opening bracket).
[[nodiscard]] std::vector<LineBreak> lineBreaks(std::u16string_view text, const std::string& locale, bool strict);

[[nodiscard]] bool isNoLineStart(char32_t character);
[[nodiscard]] bool isNoLineEnd(char32_t character);
// The characters that end a line (a hard break of UAX #14 and the paragraph separators of UAX #9).
[[nodiscard]] bool isLineFeed(char32_t character);

} // namespace ikizama::gui
