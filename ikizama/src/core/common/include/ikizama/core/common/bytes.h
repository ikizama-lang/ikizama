#pragma once

#include <ikizama/core/common/string.h>

#include <cstddef>
#include <optional>
#include <string_view>

namespace ikizama {
namespace core {
namespace common {

// T65: helpers of the `bytes` values (a RawString holding any byte), shared by the VM, the tools and the library.

// The literal that writes the bytes, `b"GIF89a\x00\xff"`: the printable ASCII characters as they are (`\"` and `\\`
// escaped), `\n`, `\r`, `\t`, the other bytes as `\xNN` (lowercase hexadecimal). The text of print and `toString()`.
[[nodiscard]] RawString bytesLiteral(std::string_view bytes);

// T44h: the literal that writes a text, `"a \"b\""`: `\"`, `\\`, `\n`, `\r`, `\t` escaped, the other control characters
// as `\u{1b}`. The text of a string inside a value that is printed (a list, a tuple) or inspected.
[[nodiscard]] RawString stringLiteral(std::string_view text);

// The offset of the first byte of the text that does not belong to well-formed UTF-8 (an invalid byte, a truncated or
// overlong sequence, a surrogate, a code point above 10FFFF), or nullopt when the whole text is UTF-8.
[[nodiscard]] std::optional<std::size_t> invalidUtf8(std::string_view bytes);

// The text of the bytes, each maximal invalid subsequence replaced by U+FFFD (the practice of the Unicode standard,
// "U+FFFD substitution of maximal subparts", also followed by ICU and the WHATWG encoding standard).
[[nodiscard]] RawString lossyUtf8(std::string_view bytes);

} // namespace common
} // namespace core
} // namespace ikizama
