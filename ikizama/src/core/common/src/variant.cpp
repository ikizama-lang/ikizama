#include <ikizama/core/common/variant.h>

#include <cassert>

using namespace ikizama::core::common;

RawString Variant::toString() const
{
    return std::visit(
        [](const auto& arg) {
            using T = std::decay_t<decltype(arg)>;

            if constexpr (std::is_same_v<T, std::monostate>) {
                return RawString("none");
            }
            else if constexpr (std::is_same_v<T, RawString>) {
                return arg;
            }
            else if constexpr (std::is_same_v<T, ikibool_t>) {
                return arg ? RawString("true") : RawString("false");
            }
            else if constexpr (std::is_same_v<T, ikiint64_t>) {
                return std::to_string(arg);
            }
            else if constexpr (std::is_same_v<T, ikireal64_t>) {
                return ikireal64_to_chars(arg);
            }
            else if constexpr (std::is_same_v<T, UnicodeString>) {
                RawString rawStr;
                arg.toUTF8String(rawStr);
                return rawStr;
            }
            else {
                assert(false);
                return RawString();
            }
        },
        *this);
}

UnicodeString Variant::toUnicodeString() const
{
    return std::visit(
        [](const auto& arg) {
            using T = std::decay_t<decltype(arg)>;

            if constexpr (std::is_same_v<T, std::monostate>) {
                return UnicodeString("none");
            }
            else if constexpr (std::is_same_v<T, RawString>) {
                return UnicodeString::fromUTF8(arg);
            }
            else if constexpr (std::is_same_v<T, ikibool_t>) {
                return arg ? UnicodeString("true") : UnicodeString("false");
            }
            else if constexpr (std::is_same_v<T, ikiint64_t>) {
                return UnicodeString(std::to_string(arg).data());
            }
            else if constexpr (std::is_same_v<T, ikireal64_t>) {
                return UnicodeString::fromUTF8(ikireal64_to_chars(arg));
            }
            else if constexpr (std::is_same_v<T, UnicodeString>) {
                return arg;
            }
            else {
                assert(false);
                return UnicodeString();
            }
        },
        *this);
}

ikibool_t Variant::toIkiBool() const
{
    return std::visit(
        [](const auto& arg) {
            using T = std::decay_t<decltype(arg)>;

            if constexpr (std::is_same_v<T, ikibool_t>) {
                return arg;
            }
            else {
                assert(false);
                return false;
            }
        },
        *this);
}

ikiint64_t Variant::toIkiInt64() const
{
    return std::visit(
        [](const auto& arg) {
            using T = std::decay_t<decltype(arg)>;

            if constexpr (std::is_same_v<T, ikiint64_t>) {
                return arg;
            }
            else {
                assert(false);
                return static_cast<ikiint64_t>(0);
            }
        },
        *this);
}

ikireal64_t Variant::toIkiReal64() const
{
    return std::visit(
        [](const auto& arg) {
            using T = std::decay_t<decltype(arg)>;

            if constexpr (std::is_same_v<T, ikireal64_t>) {
                return arg;
            }
            else {
                assert(false);
                return 0.0;
            }
        },
        *this);
}

VariableType Variant::variableType() const
{
    return std::visit(
        [](const auto& arg) {
            using T = std::decay_t<decltype(arg)>;

            if constexpr (std::is_same_v<T, std::monostate>) {
                return VariableType::None;
            }
            else if constexpr (std::is_same_v<T, RawString>) {
                return VariableType::String;
            }
            else if constexpr (std::is_same_v<T, UnicodeString>) {
                return VariableType::String;
            }
            else if constexpr (std::is_same_v<T, ikibool_t>) {
                return VariableType::Bool;
            }
            else if constexpr (std::is_same_v<T, ikiint64_t>) {
                return VariableType::Int;
            }
            else if constexpr (std::is_same_v<T, ikireal64_t>) {
                return VariableType::Real;
            }
        },
        *this);
}
