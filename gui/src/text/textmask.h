#pragma once

// U22: the mask of a text field: the shape of what is typed in it, as `##/##/####`. `#` is a digit, `A` a letter, `N` a
// letter or a digit, `*` any character; `\` before one of them makes it a sign; everything else is a sign, written by the
// field itself when the text reaches it.
#include <cstddef>
#include <string>
#include <string_view>

namespace ikizama::gui {

struct MaskedText
{
    std::string text;
    // Where the caret goes (bytes).
    std::size_t caret = 0;
};

// The text typed (the one of the field after an edit) in the shape of the mask: the characters that a place does not take
// are dropped, and the signs are added. The caret stays after the character it was after; `adding`: the text grew, so the
// signs that follow what was typed are written and passed over; after a deletion they are not (the sign deleted would come
// back at once).
[[nodiscard]] MaskedText applyMask(std::string_view mask, std::string_view text, std::size_t caret, bool adding);
// Every place of the mask is filled.
[[nodiscard]] bool maskComplete(std::string_view mask, std::string_view text);

} // namespace ikizama::gui
