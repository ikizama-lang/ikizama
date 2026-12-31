#pragma once

#include <ikizama/core/common/string.h>
#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/types.h>

#include <variant>

namespace ikizama {
namespace core {
namespace common {

struct Variant : std::variant<std::monostate, ikibool_t, ikiint64_t, ikireal64_t, RawString, UnicodeString>
{
    using variant::variant;

    inline static Variant fromConstant(const Constant& c)
    {
        switch (c.p.data.type) {
            case ConstantType::IkiNone:
                return Variant();
            case ConstantType::IkiBool:
                return Variant(c.p.data.as.ikiBool);
            case ConstantType::IkiInt64:
                return Variant(c.p.data.as.ikiInt64);
            case ConstantType::IkiReal64:
                return Variant(c.p.data.as.ikiReal64);
            case ConstantType::IkiObject:
                if (c.p.data.as.ikiObject->type() == IkiObjectType::RawString) {
                    return Variant(*c.p.data.as.ikiObject->toRawStringPtr());
                }

                // T65: bytes by their literal, `b"\x00"` (the text of print).
                if (c.p.data.as.ikiObject->type() == IkiObjectType::Bytes) {
                    return Variant(bytesLiteral(*c.p.data.as.ikiObject->toRawStringPtr()));
                }
        }

        return Variant();
    }

    constexpr bool isValid() const
    {
        return std::visit(
            [](const auto& arg) {
                using T = std::decay_t<decltype(arg)>;

                if constexpr (std::is_same_v<T, std::monostate>) {
                    return false;
                }
                else {
                    return true;
                }
            },
            *this);
    }

    constexpr bool isTrue() const
    {
        return std::visit(
            [](const auto& arg) {
                using T = std::decay_t<decltype(arg)>;

                if constexpr (std::is_same_v<T, std::monostate>) {
                    return false;
                }
                else if constexpr (std::is_same_v<T, RawString>) {
                    return !arg.empty();
                }
                else if constexpr (std::is_same_v<T, UnicodeString>) {
                    return !arg.isEmpty();
                }
                else if constexpr (std::is_same_v<T, ikibool_t>) {
                    return !!arg;
                }
                else {
                    return !!arg;
                }
            },
            *this);
    }

    RawString toString() const;
    UnicodeString toUnicodeString() const;
    ikibool_t toIkiBool() const;
    ikiint64_t toIkiInt64() const;
    ikireal64_t toIkiReal64() const;

    VariableType variableType() const;

    constexpr Constant toConstant(GarbageObjectsListType& objects) const
    {
        return std::visit(
            [&objects](const auto& arg) {
                using T = std::decay_t<decltype(arg)>;

                if constexpr (std::is_same_v<T, std::monostate>) {
                    return createConstant();
                }
                else if constexpr (std::is_same_v<T, RawString>) {
                    return createConstant(arg, objects, IkiObjectType::RawString);
                }
                else if constexpr (std::is_same_v<T, UnicodeString>) {
                    RawString rawStr;
                    arg.toUTF8String(rawStr);
                    return createConstant(rawStr, objects, IkiObjectType::RawString);
                }
                else {
                    return createConstant(arg, objects);
                }
            },
            *this);
    }
};

} // namespace common
} // namespace core
} // namespace ikizama
