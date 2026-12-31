#include <ikizama/core/common/formatting.h>

#include <charconv>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::common::formatting;

namespace {

// The UTF-8 bytes of a code point.
std::string utf8(char32_t c)
{
    std::string out;

    if (c < 0x80) {
        out += static_cast<char>(c);
    }
    else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
    else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
    else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }

    return out;
}

// The code point that starts at text[i] and its length in bytes (the text is valid UTF-8: the strings of the VM are).
std::pair<char32_t, std::size_t> decode(std::string_view text, std::size_t i)
{
    const auto b = static_cast<unsigned char>(text[i]);
    std::size_t length = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;

    if (i + length > text.size()) {
        length = text.size() - i;
    }

    char32_t c = length == 1 ? b : length == 2 ? (b & 0x1F) : length == 3 ? (b & 0x0F) : (b & 0x07);

    for (std::size_t k = 1; k < length; ++k) {
        c = (c << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
    }

    return {c, length};
}

bool isNumber(ValueKind kind)
{
    return kind == ValueKind::Int || kind == ValueKind::Real;
}

[[noreturn]] void notFor(std::string_view part, std::string_view what, std::string_view text, ValueKind kind)
{
    const auto where = part == text ? std::string() : " in the format specification `" + std::string(text) + "`";
    throw FormatError("`" + std::string(part) + "` (" + std::string(what) + ")" + where +
                      " does not apply to a value of type `" + kindName(kind) + "`");
}

std::string toChars(ikireal64_t value, std::chars_format format, std::optional<int> precision)
{
    if (std::isnan(value)) {
        return "nan"; // without the sign of the hardware (see ikireal64_to_chars)
    }

    // Fixed notation of the largest double: 309 digits, plus the decimals.
    std::vector<char> buffer(400 + static_cast<std::size_t>(precision.value_or(0)));
    const auto [end, error] =
        precision ? std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, format, *precision)
                  : std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, format);
    if (error != std::errc()) {
        throw FormatError("cannot format the real " + ikireal64_to_chars(value));
    }

    return std::string(buffer.data(), end);
}

// The digits of an int in a base, with a minus sign when it is negative.
std::string intText(ikiint64_t value, int base, bool upper)
{
    // The magnitude in unsigned arithmetic: the minimum int has no positive counterpart.
    const auto magnitude =
        value < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
    char buffer[72];
    const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), magnitude, base);
    std::string digits(buffer, end);

    if (upper) {
        for (auto& c : digits) {
            if (c >= 'a' && c <= 'z') {
                c = static_cast<char>(c - 'a' + 'A');
            }
        }
    }

    return value < 0 ? "-" + digits : digits;
}

} // namespace

ValueKind ikizama::core::common::formatting::kindOf(const Type& type)
{
    switch (type.kind()) {
        case VariableType::None:
            return ValueKind::None;
        case VariableType::Bool:
            return ValueKind::Bool;
        case VariableType::Int:
            return ValueKind::Int;
        case VariableType::Real:
            return ValueKind::Real;
        case VariableType::String:
            return ValueKind::String;
        default:
            return ValueKind::Other;
    }
}

ValueKind ikizama::core::common::formatting::kindOf(const Variant& value)
{
    return std::visit(
        [](const auto& arg) {
            using T = std::decay_t<decltype(arg)>;

            if constexpr (std::is_same_v<T, std::monostate>) {
                return ValueKind::None;
            }
            else if constexpr (std::is_same_v<T, ikibool_t>) {
                return ValueKind::Bool;
            }
            else if constexpr (std::is_same_v<T, ikiint64_t>) {
                return ValueKind::Int;
            }
            else if constexpr (std::is_same_v<T, ikireal64_t>) {
                return ValueKind::Real;
            }
            else {
                return ValueKind::String;
            }
        },
        value);
}

const char* ikizama::core::common::formatting::kindName(ValueKind kind)
{
    switch (kind) {
        case ValueKind::None:
            return "none";
        case ValueKind::Bool:
            return "bool";
        case ValueKind::Int:
            return "int";
        case ValueKind::Real:
            return "real";
        case ValueKind::String:
            return "string";
        case ValueKind::Other:
            break;
    }

    return "?";
}

std::int64_t ikizama::core::common::formatting::codePointCount(std::string_view text)
{
    std::int64_t count = 0;

    for (const auto c : text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
            ++count;
        }
    }

    return count;
}

Spec ikizama::core::common::formatting::parseSpec(std::string_view text)
{
    Spec spec;
    std::size_t i = 0;
    const auto isAlign = [](char32_t c) {
        return c == U'<' || c == U'>' || c == U'^';
    };

    if (!text.empty()) {
        const auto [first, firstLength] = decode(text, 0);

        if (firstLength < text.size() && isAlign(decode(text, firstLength).first)) {
            spec.fill = first;
            spec.align = text[firstLength];
            i = firstLength + 1;
        }
        else if (isAlign(first)) {
            spec.align = text[0];
            i = 1;
        }
    }

    if (i < text.size() && text[i] == '+') {
        spec.plus = true;
        ++i;
    }

    if (i < text.size() && text[i] == '0') {
        spec.zero = true;
        ++i;
    }

    const auto digits = [&](const char* what) {
        int value = 0;
        int count = 0;

        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            if (++count > 3) {
                throw FormatError(std::string("the ") + what + " in the format specification `" + std::string(text) +
                                  "` is too large (at most 999)");
            }

            value = value * 10 + (text[i] - '0');
            ++i;
        }

        return std::make_pair(value, count);
    };
    spec.width = digits("width").first;

    if (i < text.size() && text[i] == '.') {
        ++i;
        const auto [precision, count] = digits("precision");

        if (count == 0) {
            throw FormatError("the format specification `" + std::string(text) +
                              "` has a `.` without the digits of the precision");
        }

        spec.precision = precision;
    }

    if (i < text.size() && std::string_view("xXboef").find(text[i]) != std::string_view::npos) {
        spec.kind = text[i];
        ++i;
    }

    if (i < text.size()) {
        const auto [c, length] = decode(text, i);
        std::ignore = length;
        throw FormatError("unexpected `" + utf8(c) + "` in the format specification `" + std::string(text) +
                          "` (the form is [[fill]align][+][0][width][.precision][kind])");
    }

    if (spec.zero && spec.align != 0) {
        throw FormatError("the format specification `" + std::string(text) +
                          "` has both an alignment and `0` (zeros after the sign): write one of them");
    }

    return spec;
}

void ikizama::core::common::formatting::checkSpec(const Spec& spec, std::string_view text, ValueKind kind)
{
    if (kind == ValueKind::Other) {
        throw FormatError("a value of this type cannot be formatted");
    }

    if (spec.plus && !isNumber(kind)) {
        notFor("+", "the sign of the positive numbers", text, kind);
    }

    if (spec.zero && !isNumber(kind)) {
        notFor("0", "zeros after the sign", text, kind);
    }

    if (spec.precision && kind != ValueKind::Real && kind != ValueKind::String) {
        notFor("." + std::to_string(*spec.precision), "the precision", text, kind);
    }

    if ((spec.kind == 'x' || spec.kind == 'X' || spec.kind == 'b' || spec.kind == 'o') && kind != ValueKind::Int) {
        notFor(std::string(1, spec.kind), "a base of the integers", text, kind);
    }

    if ((spec.kind == 'e' || spec.kind == 'f') && kind != ValueKind::Real) {
        notFor(std::string(1, spec.kind), "a notation of the reals", text, kind);
    }
}

RawString ikizama::core::common::formatting::formatValue(const Variant& value,
                                                         const Spec& spec,
                                                         std::string_view specText)
{
    const auto kind = kindOf(value);
    checkSpec(spec, specText, kind);

    std::string body;

    if (kind == ValueKind::Int) {
        const auto number = std::get<ikiint64_t>(value);
        const int base = spec.kind == 'x' || spec.kind == 'X' ? 16 : spec.kind == 'b' ? 2 : spec.kind == 'o' ? 8 : 10;
        body = intText(number, base, spec.kind == 'X');

        if (spec.plus && number >= 0) {
            body = "+" + body;
        }
    }
    else if (kind == ValueKind::Real) {
        const auto number = std::get<ikireal64_t>(value);

        if (spec.kind == 'e') {
            body = toChars(number, std::chars_format::scientific, spec.precision);
        }
        else if (spec.precision || spec.kind == 'f') {
            body = toChars(number, std::chars_format::fixed, spec.precision);
        }
        else {
            body = value.toString();
        }

        if (spec.plus && !std::signbit(number) && !std::isnan(number)) {
            body = "+" + body;
        }
    }
    else {
        body = value.toString();

        if (kind == ValueKind::String && spec.precision && codePointCount(body) > *spec.precision) {
            // The first `precision` characters.
            std::size_t end = 0;

            for (int count = 0; count < *spec.precision; ++count) {
                end += decode(body, end).second;
            }

            body.resize(end);
        }
    }

    const auto length = codePointCount(body);

    if (length >= spec.width) {
        return body;
    }

    const auto padding = static_cast<std::size_t>(spec.width - length);

    if (spec.zero) {
        const std::size_t signLength = !body.empty() && (body[0] == '-' || body[0] == '+') ? 1 : 0;
        return body.substr(0, signLength) + std::string(padding, '0') + body.substr(signLength);
    }

    const auto align = spec.align != 0 ? spec.align : isNumber(kind) ? '>' : '<';
    const auto fill = utf8(spec.fill);
    const auto repeat = [&](std::size_t count) {
        std::string out;

        for (std::size_t k = 0; k < count; ++k) {
            out += fill;
        }

        return out;
    };

    if (align == '<') {
        return body + repeat(padding);
    }

    if (align == '>') {
        return repeat(padding) + body;
    }

    return repeat(padding / 2) + body + repeat(padding - padding / 2);
}

RawString ikizama::core::common::formatting::formatTemplate(std::string_view text,
                                                            const std::function<Variant(const std::string& key)>& value)
{
    std::string out;
    std::size_t next = 0;
    std::size_t i = 0;

    while (i < text.size()) {
        const char c = text[i];

        if (c == '}') {
            if (i + 1 < text.size() && text[i + 1] == '}') {
                out += '}';
                i += 2;
                continue;
            }

            throw FormatError("a `}` without its `{` at byte " + std::to_string(i) + " of the template (write `}}`)");
        }

        if (c != '{') {
            out += c;
            ++i;
            continue;
        }

        if (i + 1 < text.size() && text[i + 1] == '{') {
            out += '{';
            i += 2;
            continue;
        }

        const auto close = text.find('}', i);

        if (close == std::string_view::npos) {
            throw FormatError("a `{` without its `}` at byte " + std::to_string(i) + " of the template (write `{{`)");
        }

        const auto placeholder = text.substr(i + 1, close - i - 1);
        const auto colon = placeholder.find(':');
        auto key = std::string(placeholder.substr(0, colon));

        for (const auto k : key) {
            if (!((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9') || k == '_')) {
                throw FormatError("the placeholder `{" + std::string(placeholder) +
                                  "}` of the template is not valid: a placeholder is `{index}`, `{name}` or `{}`, "
                                  "with an optional `:` and a format specification");
            }
        }

        if (key.empty()) {
            key = std::to_string(next++);
        }

        const auto specText = colon == std::string_view::npos ? std::string_view() : placeholder.substr(colon + 1);
        const auto spec = parseSpec(specText);
        out += formatValue(value(key), spec, specText);
        i = close + 1;
    }

    return out;
}
