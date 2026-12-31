#pragma once

// U22: the graphemes and the words of a text in UTF-8 (UAX #29 through ICU, with its dictionaries for the scripts without
// spaces), for the caret of the text field: from a position to the next one, without reading the whole text. Positions are
// byte offsets; the ones inside a character or a grapheme go to its edge.
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace ikizama::gui {

// The grapheme boundary after or before the position (the ends of the text there).
[[nodiscard]] std::size_t nextGrapheme(std::string_view text, std::size_t position);
[[nodiscard]] std::size_t previousGrapheme(std::string_view text, std::size_t position);
// The position itself when it is a boundary, else the one before it.
[[nodiscard]] std::size_t graphemeAt(std::string_view text, std::size_t position);

// The end of the word at or after the position (Option+Right on macOS, the deletion of the next word).
[[nodiscard]] std::size_t nextWordEnd(std::string_view text, std::size_t position);
// The start of the word after the one at the position, the spaces and the punctuation between them passed over (Ctrl+Right).
[[nodiscard]] std::size_t nextWordStart(std::string_view text, std::size_t position);
// The start of the word at or before the position (Ctrl+Left).
[[nodiscard]] std::size_t previousWordStart(std::string_view text, std::size_t position);
// What a double click selects: the word at the position, or the run of spaces, or the sign.
[[nodiscard]] std::pair<std::size_t, std::size_t> wordAt(std::string_view text, std::size_t position);

// The characters (code points) of a text, as the strings of Ikizama count them, and the byte offset of one.
[[nodiscard]] std::size_t countCharacters(std::string_view text);
[[nodiscard]] std::size_t offsetOfCharacter(std::string_view text, std::size_t character);

// The text with its line ends as `\n` (`\r\n` and `\r` too), without the control characters but the tab, its broken UTF-8
// replaced by U+FFFD; singleLine: the line feeds and the tabs are spaces.
[[nodiscard]] std::string cleanText(std::string_view text, bool singleLine);

} // namespace ikizama::gui
