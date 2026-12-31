#include <ikizama/core/common/bytes.h>

#include <cstdint>

using namespace ikizama::core::common;

namespace {

// The length of the well-formed UTF-8 sequence at the start of the text, or of its maximal invalid subpart (at least 1)
// when valid is false. The table of well-formed sequences: the Unicode standard, table 3-7.
std::size_t sequenceAt(std::string_view text, std::size_t at, bool& valid)
{
    const auto byte = [&](std::size_t i) {
        return static_cast<std::uint8_t>(text[i]);
    };
    const auto first = byte(at);
    valid = false;

    if (first < 0x80) {
        valid = true;
        return 1;
    }

    std::size_t length = 0;
    std::uint8_t low = 0x80;
    std::uint8_t high = 0xBF;

    if (first >= 0xC2 && first <= 0xDF) {
        length = 2;
    }
    else if (first >= 0xE0 && first <= 0xEF) {
        length = 3;
        low = first == 0xE0 ? 0xA0 : 0x80;
        high = first == 0xED ? 0x9F : 0xBF;
    }
    else if (first >= 0xF0 && first <= 0xF4) {
        length = 4;
        low = first == 0xF0 ? 0x90 : 0x80;
        high = first == 0xF4 ? 0x8F : 0xBF;
    }
    else {
        return 1;
    }

    for (std::size_t i = 1; i < length; ++i) {
        if (at + i >= text.size()) {
            return i;
        }

        const auto next = byte(at + i);
        const auto min = i == 1 ? low : std::uint8_t{0x80};
        const auto max = i == 1 ? high : std::uint8_t{0xBF};

        if (next < min || next > max) {
            return i;
        }
    }

    valid = true;
    return length;
}

} // namespace

RawString ikizama::core::common::bytesLiteral(std::string_view bytes)
{
    static constexpr char digits[] = "0123456789abcdef";
    RawString text = "b\"";
    text.reserve(bytes.size() + 3);

    for (const char c : bytes) {
        const auto byte = static_cast<std::uint8_t>(c);

        switch (byte) {
            case '"':
                text += "\\\"";
                break;
            case '\\':
                text += "\\\\";
                break;
            case '\n':
                text += "\\n";
                break;
            case '\r':
                text += "\\r";
                break;
            case '\t':
                text += "\\t";
                break;
            default:
                if (byte >= 0x20 && byte < 0x7F) {
                    text += c;
                }
                else {
                    text += "\\x";
                    text += digits[byte >> 4];
                    text += digits[byte & 0xF];
                }

                break;
        }
    }

    text += '"';
    return text;
}

RawString ikizama::core::common::stringLiteral(std::string_view text)
{
    static constexpr char digits[] = "0123456789abcdef";
    RawString literal = "\"";
    literal.reserve(text.size() + 2);

    for (const char c : text) {
        const auto byte = static_cast<std::uint8_t>(c);

        switch (c) {
            case '"':
                literal += "\\\"";
                break;
            case '\\':
                literal += "\\\\";
                break;
            case '\n':
                literal += "\\n";
                break;
            case '\r':
                literal += "\\r";
                break;
            case '\t':
                literal += "\\t";
                break;
            default:
                if (byte < 0x20 || byte == 0x7F) {
                    literal += "\\u{";
                    literal += digits[byte >> 4];
                    literal += digits[byte & 0xF];
                    literal += "}";
                }
                else {
                    literal += c;
                }

                break;
        }
    }

    literal += '"';
    return literal;
}

std::optional<std::size_t> ikizama::core::common::invalidUtf8(std::string_view bytes)
{
    std::size_t at = 0;

    while (at < bytes.size()) {
        bool valid = false;
        const auto length = sequenceAt(bytes, at, valid);

        if (!valid) {
            return at;
        }

        at += length;
    }

    return std::nullopt;
}

RawString ikizama::core::common::lossyUtf8(std::string_view bytes)
{
    RawString text;
    text.reserve(bytes.size());
    std::size_t at = 0;

    while (at < bytes.size()) {
        bool valid = false;
        const auto length = sequenceAt(bytes, at, valid);

        if (valid) {
            text.append(bytes.substr(at, length));
        }
        else {
            text += "\xEF\xBF\xBD";
        }

        at += length;
    }

    return text;
}
