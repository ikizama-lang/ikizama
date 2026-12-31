#pragma once

#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/string.h>

#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// T31: what the VM knows of an enum (its values are ints): its name and its members, for the Enum instruction. Stored
// in the constant pool as a string, its text(): the name, then a line `Member=value` per member, in the order of the
// declaration ("Color\nRed=0\nGreen=5"), so that the .ikb format needs no new kind of constant.
//
// T64: an enum with data has variants instead of members, one line per variant: its name alone without fields (`Empty`),
// with the number of its fields when they are written by position (`Circle(1)`), with their names when they are written
// by name (`Rect{width,height}`): "Shape\n@Shape\nEmpty\nCircle(1)\nRect{width,height}".
struct EnumDescriptor
{
    struct Variant
    {
        RawString name;
        // The number of fields; their names when the variant is written by name (empty otherwise).
        std::size_t fieldCount = 0;
        std::vector<RawString> fieldNames;
    };

    // The name shown (`geo::Color`).
    RawString name;
    std::vector<std::pair<RawString, ikiint64_t>> members;
    // T32b: the unique name of the enum (Type::classId()), told apart from the enums with the same name shown; written
    // as a line `@id` after the name, empty when absent.
    RawString id;
    // T64: the variants of an enum with data (then there are no members), in the order of the declaration.
    std::vector<Variant> variants;

    [[nodiscard]] bool hasData() const
    {
        return !variants.empty();
    }

    [[nodiscard]] RawString text() const;
    // Empty when the text is not a valid descriptor (a name, at least one member, distinct names and values; T64: or at
    // least one variant, distinct names of the variants and of the fields of each one, no members).
    [[nodiscard]] static std::optional<EnumDescriptor> parse(std::string_view text);

    // The member with this value, or nullptr.
    [[nodiscard]] const RawString* memberOf(ikiint64_t value) const;
    // "Red", or "Color(7)" for a value that is not a member (it cannot be made by a verified program).
    [[nodiscard]] RawString memberName(ikiint64_t value) const;
    // "Color::Red".
    [[nodiscard]] RawString qualifiedName(ikiint64_t value) const;
};

} // namespace common
} // namespace core
} // namespace ikizama
