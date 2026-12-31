#pragma once

#include <ikizama/core/common/string.h>
#include <ikizama/core/common/types.h>
#include <ikizama/core/common/variant.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace ikizama {
namespace core {
namespace common {
namespace formatting {

// T44a: the format specifications of the interpolated strings (`$"{x:>8.2}"`, checked by the compiler, applied by the
// Format instruction) and of `strings::format`. The grammar, after the `:` of a placeholder:
//
//     [[fill]align][+][0][width][.precision][kind]
//
// align `<` (left), `>` (right) or `^` (center), after an optional fill character (a space otherwise); `+` writes the
// sign of the positive numbers too; `0` pads a number with zeros after its sign; width and precision have at most 3
// digits; kind is `x`/`X` (hexadecimal), `b` (binary) for an int, `e` (scientific) or `f` (fixed) for a real. The
// precision is the number of decimals of a real (fixed) and the maximum number of characters of a string. Widths and
// lengths count characters (code points). Numbers are aligned on the right by default, the other values on the left.

// A specification that is not valid, or not valid for the type of the value: the message says why.
class FormatError : public std::runtime_error
{
public:
    explicit FormatError(const std::string& message) : std::runtime_error(message)
    {
    }
};

// The kinds of values that can be formatted; Other for the rest (functions, containers, instances).
enum class ValueKind {
    None,
    Bool,
    Int,
    Real,
    String,
    Other
};

[[nodiscard]] ValueKind kindOf(const Type& type);
[[nodiscard]] ValueKind kindOf(const Variant& value);
// "int", "string"...
[[nodiscard]] const char* kindName(ValueKind kind);

struct Spec
{
    // A code point.
    char32_t fill = U' ';
    // '<', '>', '^', or 0 for the default alignment.
    char align = 0;
    bool plus = false;
    bool zero = false;
    int width = 0;
    std::optional<int> precision;
    // 'x', 'X', 'b', 'e', 'f', or 0.
    char kind = 0;

    [[nodiscard]] bool empty() const
    {
        return fill == U' ' && align == 0 && !plus && !zero && width == 0 && !precision && kind == 0;
    }
};

// The specification written after the `:` (UTF-8). Throws FormatError.
[[nodiscard]] Spec parseSpec(std::string_view text);
// Throws FormatError when the specification does not apply to the values of this kind (e.g. a precision for an int).
void checkSpec(const Spec& spec, std::string_view text, ValueKind kind);
// The text of a value (none, bool, int, real or string) formatted with a specification (checked: FormatError).
[[nodiscard]] RawString formatValue(const Variant& value, const Spec& spec, std::string_view specText = {});

// strings::format: the template with its placeholders replaced. A placeholder is `{key}` or `{key:spec}`, with key
// the digits of an index or a name ([A-Za-z0-9_]); `{}` is the next index (0, 1, ... in the order of the empty
// placeholders); `{{` and `}}` are the braces. value(key) returns the value of a key (T33b: a none, bool, int, real or
// string, formatted with the specification of its type; the text of a value before) or throws FormatError. Throws
// FormatError for a template that is not valid.
[[nodiscard]] RawString formatTemplate(std::string_view text,
                                       const std::function<Variant(const std::string& key)>& value);

// The number of code points of a UTF-8 text.
[[nodiscard]] std::int64_t codePointCount(std::string_view text);

} // namespace formatting
} // namespace common
} // namespace core
} // namespace ikizama
