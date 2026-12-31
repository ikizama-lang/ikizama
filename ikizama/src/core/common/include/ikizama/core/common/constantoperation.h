#pragma once

#include <cstdint>

#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/string.h>
#include <ikizama/core/common/opcode.h>

#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <string>

namespace ikizama {
namespace core {
namespace common {
namespace constantoperation {

// Checked 64-bit integer arithmetic (T12): an overflow is a runtime error, never undefined behaviour. The checks are
// done before the operation, in portable C++.
namespace checked {

constexpr ikiint64_t MIN = std::numeric_limits<ikiint64_t>::min();
constexpr ikiint64_t MAX = std::numeric_limits<ikiint64_t>::max();

constexpr std::optional<ikiint64_t> add(ikiint64_t a, ikiint64_t b)
{
    if ((b > 0 && a > MAX - b) || (b < 0 && a < MIN - b)) {
        return std::nullopt;
    }

    return a + b;
}

constexpr std::optional<ikiint64_t> subtract(ikiint64_t a, ikiint64_t b)
{
    if ((b < 0 && a > MAX + b) || (b > 0 && a < MIN + b)) {
        return std::nullopt;
    }

    return a - b;
}

constexpr std::optional<ikiint64_t> multiply(ikiint64_t a, ikiint64_t b)
{
    if (a > 0) {
        if ((b > 0 && a > MAX / b) || (b < 0 && b < MIN / a)) {
            return std::nullopt;
        }
    }
    else if (a < 0) {
        if ((b > 0 && a < MIN / b) || (b < 0 && a < MAX / b)) {
            return std::nullopt;
        }
    }

    return a * b;
}

// The caller checks b != 0.
constexpr std::optional<ikiint64_t> divide(ikiint64_t a, ikiint64_t b)
{
    if (a == MIN && b == -1) {
        return std::nullopt;
    }

    return a / b;
}

// The caller checks b != 0. The sign of the dividend, as `/` truncates (T41): a == (a / b) * b + a % b.
constexpr ikiint64_t remainder(ikiint64_t a, ikiint64_t b)
{
    return b == -1 ? 0 : a % b; // MIN % -1 would overflow in C++
}

constexpr std::optional<ikiint64_t> negate(ikiint64_t a)
{
    if (a == MIN) {
        return std::nullopt;
    }

    return -a;
}

// T39: the same as add, subtract, multiply and negate, the result in r, false for an overflow: no std::optional, which
// the hot paths of the VM would build in memory.
inline bool add(ikiint64_t a, ikiint64_t b, ikiint64_t& r)
{
#if defined(__GNUC__) || defined(__clang__)
    return !__builtin_add_overflow(a, b, &r);
#else
    if ((b > 0 && a > MAX - b) || (b < 0 && a < MIN - b)) {
        return false;
    }

    r = a + b;
    return true;
#endif
}

inline bool subtract(ikiint64_t a, ikiint64_t b, ikiint64_t& r)
{
#if defined(__GNUC__) || defined(__clang__)
    return !__builtin_sub_overflow(a, b, &r);
#else
    if ((b < 0 && a > MAX + b) || (b > 0 && a < MIN + b)) {
        return false;
    }

    r = a - b;
    return true;
#endif
}

inline bool multiply(ikiint64_t a, ikiint64_t b, ikiint64_t& r)
{
#if defined(__GNUC__) || defined(__clang__)
    return !__builtin_mul_overflow(a, b, &r);
#else
    if (a > 0 ? (b > 0 ? a > MAX / b : b < MIN / a) : a < 0 && (b > 0 ? a < MIN / b : b < 0 && a < MAX / b)) {
        return false;
    }

    r = a * b;
    return true;
#endif
}

inline ::ikizama::core::common::RawString overflow(ikiint64_t a, const char* op, ikiint64_t b)
{
    return "integer overflow: " + std::to_string(a) + " " + op + " " + std::to_string(b) + " does not fit in `int`";
}

} // namespace checked

// The catalog code of an error of the operations (docs/errors.md): E0501 integer overflow, E0512 shift out of range,
// else E0500 division by zero.
inline const char* errorCode(const ::ikizama::core::common::RawString& error)
{
    if (error.starts_with("integer overflow")) {
        return "E0501";
    }

    if (error.starts_with("shift")) {
        return "E0512";
    }

    return "E0500";
}

// T41: `%`: the remainder of the division of ints (the sign of the dividend) and of reals (fmod).
static inline void binaryOperatorPercent(::ikizama::core::common::Constant& result,
                                         const ::ikizama::core::common::Constant& a,
                                         const ::ikizama::core::common::Constant& b,
                                         ::ikizama::core::common::GarbageObjectsListType& objects,
                                         ::ikizama::core::common::RawString& error)
{
    if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64 &&
        b.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64) {
        if (b.p.data.as.ikiInt64 == 0) {
            error = "integer remainder of a division by 0";
            return;
        }

        result = ::ikizama::core::common::createConstant(checked::remainder(a.p.data.as.ikiInt64, b.p.data.as.ikiInt64),
                                                         objects);
    }
    else if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64 &&
             b.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64) {
        if (b.p.data.as.ikiReal64 == 0.0) {
            error = "floating point remainder of a division by 0.0";
            return;
        }

        result =
            ::ikizama::core::common::createConstant(std::fmod(a.p.data.as.ikiReal64, b.p.data.as.ikiReal64), objects);
    }
    else
        result = ::ikizama::core::common::createConstant();
}

// T41: `&`, `|`, `^`, `<<`, `>>` of ints. A shift by a count outside of 0-63 is an error (E0512); `<<` drops the bits
// that go out on the left, `>>` keeps the sign.
static inline void binaryOperatorBits(::ikizama::core::common::Constant& result,
                                      const ::ikizama::core::common::Constant& a,
                                      const ::ikizama::core::common::Constant& b,
                                      ::ikizama::core::common::OpBinaryOperatorType oper,
                                      ::ikizama::core::common::GarbageObjectsListType& objects,
                                      ::ikizama::core::common::RawString& error)
{
    using Op = ::ikizama::core::common::OpBinaryOperatorType;

    if (a.p.data.type != ::ikizama::core::common::ConstantType::IkiInt64 ||
        b.p.data.type != ::ikizama::core::common::ConstantType::IkiInt64) {
        result = ::ikizama::core::common::createConstant();
        return;
    }

    const auto x = a.p.data.as.ikiInt64;
    const auto y = b.p.data.as.ikiInt64;
    ikiint64_t value = 0;

    switch (oper) {
        case Op::Ampersand:
            value = x & y;
            break;
        case Op::Pipe:
            value = x | y;
            break;
        case Op::Caret:
            value = x ^ y;
            break;
        case Op::ShiftLeft:
        case Op::ShiftRight:
            if (y < 0 || y > 63) {
                error = "shift by " + std::to_string(y) + " bits: the count must be between 0 and 63";
                return;
            }

            // Through unsigned for `<<` (no overflow), arithmetic for `>>` (defined since C++20).
            value = oper == Op::ShiftLeft ? static_cast<ikiint64_t>(static_cast<std::uint64_t>(x) << y) : x >> y;
            break;
        default:
            break;
    }

    result = ::ikizama::core::common::createConstant(value, objects);
}

template <typename C>
static inline void binaryOperatorComparison(::ikizama::core::common::Constant& result,
                                            const ::ikizama::core::common::Constant& a,
                                            const ::ikizama::core::common::Constant& b,
                                            ::ikizama::core::common::GarbageObjectsListType& objects,
                                            C cmp)
{
    switch (a.p.data.type) {
        case ::ikizama::core::common::ConstantType::IkiNone:
            // none has a single value: two none values compare as equal.
            if (b.p.data.type == ::ikizama::core::common::ConstantType::IkiNone)
                result = ::ikizama::core::common::createConstant(cmp(ikiint64_t{0}, ikiint64_t{0}), objects);
            else
                result = ::ikizama::core::common::createConstant();
            break;
        case ::ikizama::core::common::ConstantType::IkiBool:
            if (b.p.data.type == ::ikizama::core::common::ConstantType::IkiBool)
                result =
                    ::ikizama::core::common::createConstant(cmp(a.p.data.as.ikiBool, b.p.data.as.ikiBool), objects);
            else
                result = ::ikizama::core::common::createConstant();
            break;
        case ::ikizama::core::common::ConstantType::IkiInt64:
            if (b.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64)
                result =
                    ::ikizama::core::common::createConstant(cmp(a.p.data.as.ikiInt64, b.p.data.as.ikiInt64), objects);
            else
                result = ::ikizama::core::common::createConstant();
            break;
        case ::ikizama::core::common::ConstantType::IkiReal64:
            if (b.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64)
                result =
                    ::ikizama::core::common::createConstant(cmp(a.p.data.as.ikiReal64, b.p.data.as.ikiReal64), objects);
            else
                result = ::ikizama::core::common::createConstant();
            break;
        case ::ikizama::core::common::ConstantType::IkiObject:
            if (b.p.data.type == ::ikizama::core::common::ConstantType::IkiObject) {
                // T65: bytes like strings (std::string compares its chars as unsigned: byte by byte).
                const auto isText = [](IkiObjectType type) {
                    return type == IkiObjectType::RawString || type == IkiObjectType::Bytes;
                };

                if (isText(a.p.data.as.ikiObject->type())) {
                    if (b.p.data.as.ikiObject->type() == a.p.data.as.ikiObject->type()) {
                        result = ::ikizama::core::common::createConstant(
                            cmp(*a.p.data.as.ikiObject->toRawStringPtr(), *b.p.data.as.ikiObject->toRawStringPtr()),
                            objects);
                    }
                    else {
                        result = ::ikizama::core::common::createConstant();
                    }
                }
                else if (!isText(b.p.data.as.ikiObject->type())) {
                    // Instances of classes (T34a): compared by identity (the compiler allows only `==` and `!=`).
                    result = ::ikizama::core::common::createConstant(
                        cmp(reinterpret_cast<std::uintptr_t>(a.p.data.as.ikiObject),
                            reinterpret_cast<std::uintptr_t>(b.p.data.as.ikiObject)),
                        objects);
                }
                else {
                    result = ::ikizama::core::common::createConstant();
                }
            }
            else {
                result = ::ikizama::core::common::createConstant();
            }

            break;
    }
}

static inline void binaryOperatorMinus(::ikizama::core::common::Constant& result,
                                       const ::ikizama::core::common::Constant& a,
                                       const ::ikizama::core::common::Constant& b,
                                       ::ikizama::core::common::GarbageObjectsListType& objects,
                                       ::ikizama::core::common::RawString& error)
{
    if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64 &&
        b.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64) {
        const auto value = checked::subtract(a.p.data.as.ikiInt64, b.p.data.as.ikiInt64);

        if (!value) {
            error = checked::overflow(a.p.data.as.ikiInt64, "-", b.p.data.as.ikiInt64);
            return;
        }

        result = ::ikizama::core::common::createConstant(*value, objects);
    }
    else if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64 &&
             b.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64)
        result = ::ikizama::core::common::createConstant(a.p.data.as.ikiReal64 - b.p.data.as.ikiReal64, objects);
    else
        result = ::ikizama::core::common::createConstant();
}

static inline void binaryOperatorSlash(::ikizama::core::common::Constant& result,
                                       const ::ikizama::core::common::Constant& a,
                                       const ::ikizama::core::common::Constant& b,
                                       ::ikizama::core::common::GarbageObjectsListType& objects,
                                       ::ikizama::core::common::RawString& error)
{
    if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64 &&
        b.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64) {
        if (b.p.data.as.ikiInt64 == 0) {
            error = "integer division by 0";
            return;
        }

        const auto value = checked::divide(a.p.data.as.ikiInt64, b.p.data.as.ikiInt64);

        if (!value) {
            error = checked::overflow(a.p.data.as.ikiInt64, "/", b.p.data.as.ikiInt64);
            return;
        }

        result = ::ikizama::core::common::createConstant(*value, objects);
    }
    else if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64 &&
             b.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64) {
        if (b.p.data.as.ikiReal64 == 0.0) {
            error = "floating point division by 0.0";
        }

        result = ::ikizama::core::common::createConstant(a.p.data.as.ikiReal64 / b.p.data.as.ikiReal64, objects);
    }
    else
        result = ::ikizama::core::common::createConstant();
}

static inline void binaryOperatorStar(::ikizama::core::common::Constant& result,
                                      const ::ikizama::core::common::Constant& a,
                                      const ::ikizama::core::common::Constant& b,
                                      ::ikizama::core::common::GarbageObjectsListType& objects,
                                      ::ikizama::core::common::RawString& error)
{
    if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64 &&
        b.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64) {
        const auto value = checked::multiply(a.p.data.as.ikiInt64, b.p.data.as.ikiInt64);

        if (!value) {
            error = checked::overflow(a.p.data.as.ikiInt64, "*", b.p.data.as.ikiInt64);
            return;
        }

        result = ::ikizama::core::common::createConstant(*value, objects);
    }
    else if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64 &&
             b.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64)
        result = ::ikizama::core::common::createConstant(a.p.data.as.ikiReal64 * b.p.data.as.ikiReal64, objects);
    else
        result = ::ikizama::core::common::createConstant();
}

// A real that is not a number.
[[nodiscard]] inline bool isNaN(const ::ikizama::core::common::Constant& value)
{
    return value.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64 &&
           std::isnan(value.p.data.as.ikiReal64);
}

// T40: the values that `+` and Concat join to a string: strings, and none, bool, int and real by their text.
[[nodiscard]] inline bool isString(const ::ikizama::core::common::Constant& value)
{
    return value.p.data.type == ::ikizama::core::common::ConstantType::IkiObject &&
           value.p.data.as.ikiObject->type() == IkiObjectType::RawString;
}

// T65: a `bytes` value.
[[nodiscard]] inline bool isBytes(const ::ikizama::core::common::Constant& value)
{
    return value.p.data.type == ::ikizama::core::common::ConstantType::IkiObject &&
           value.p.data.as.ikiObject->type() == IkiObjectType::Bytes;
}

[[nodiscard]] inline bool isTextPiece(const ::ikizama::core::common::Constant& value)
{
    return value.p.data.type != ::ikizama::core::common::ConstantType::IkiObject || isString(value);
}

// The most bytes that appendText() writes for the value (a text piece).
[[nodiscard]] inline std::size_t maxTextLength(const ::ikizama::core::common::Constant& value)
{
    switch (value.p.data.type) {
        case ::ikizama::core::common::ConstantType::IkiNone:
            return 4;
        case ::ikizama::core::common::ConstantType::IkiBool:
            return 5;
        case ::ikizama::core::common::ConstantType::IkiInt64:
            return 20; // -9223372036854775808
        case ::ikizama::core::common::ConstantType::IkiReal64:
            return 24; // -2.2250738585072014e-308
        case ::ikizama::core::common::ConstantType::IkiObject:
            return value.p.data.as.ikiObject->toRawStringPtr()->size();
    }

    return 0;
}

// Appends the text of a text piece, the same as Variant::toString(): the numbers through std::to_chars, without a
// temporary string.
inline void appendText(::ikizama::core::common::RawString& out, const ::ikizama::core::common::Constant& value)
{
    switch (value.p.data.type) {
        case ::ikizama::core::common::ConstantType::IkiNone:
            out += "none";
            break;
        case ::ikizama::core::common::ConstantType::IkiBool:
            out += value.p.data.as.ikiBool ? "true" : "false";
            break;
        case ::ikizama::core::common::ConstantType::IkiInt64: {
            char buffer[24];
            const auto end = std::to_chars(buffer, buffer + sizeof(buffer), value.p.data.as.ikiInt64).ptr;
            out.append(buffer, end);
            break;
        }
        case ::ikizama::core::common::ConstantType::IkiReal64: {
            if (std::isnan(value.p.data.as.ikiReal64)) {
                out += "nan"; // see ikireal64_to_chars()
                break;
            }

            char buffer[32];
            const auto end = std::to_chars(buffer, buffer + sizeof(buffer), value.p.data.as.ikiReal64).ptr;
            out.append(buffer, end);
            break;
        }
        case ::ikizama::core::common::ConstantType::IkiObject:
            out += *value.p.data.as.ikiObject->toRawStringPtr();
            break;
    }
}

static inline void binaryOperatorPlus(::ikizama::core::common::Constant& result,
                                      const ::ikizama::core::common::Constant& a,
                                      const ::ikizama::core::common::Constant& b,
                                      ::ikizama::core::common::GarbageObjectsListType& objects,
                                      ::ikizama::core::common::RawString& error)
{
    // A string and a string or the text of a value, in one allocation (T40).
    if ((isString(a) && isTextPiece(b)) || (isString(b) && isTextPiece(a))) {
        ::ikizama::core::common::RawString text;
        text.reserve(maxTextLength(a) + maxTextLength(b));
        appendText(text, a);
        appendText(text, b);
        result = ::ikizama::core::common::createConstant(std::move(text), objects, IkiObjectType::RawString);
        return;
    }

    // T65: two bytes values joined.
    if (isBytes(a) && isBytes(b)) {
        const auto& left = *a.p.data.as.ikiObject->toRawStringPtr();
        const auto& right = *b.p.data.as.ikiObject->toRawStringPtr();
        ::ikizama::core::common::RawString joined;
        joined.reserve(left.size() + right.size());
        joined += left;
        joined += right;
        result = ::ikizama::core::common::createConstant(std::move(joined), objects, IkiObjectType::Bytes);
        return;
    }

    if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64 &&
        b.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64) {
        const auto value = checked::add(a.p.data.as.ikiInt64, b.p.data.as.ikiInt64);

        if (!value) {
            error = checked::overflow(a.p.data.as.ikiInt64, "+", b.p.data.as.ikiInt64);
            return;
        }

        result = ::ikizama::core::common::createConstant(*value, objects);
    }
    else if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64 &&
             b.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64) {
        result = ::ikizama::core::common::createConstant(a.p.data.as.ikiReal64 + b.p.data.as.ikiReal64, objects);
    }
    else {
        result = ::ikizama::core::common::createConstant();
    }
}

static inline void binaryOperator(::ikizama::core::common::Constant& result,
                                  const ::ikizama::core::common::Constant& a,
                                  const ::ikizama::core::common::Constant& b,
                                  ::ikizama::core::common::OpBinaryOperatorType oper,
                                  ::ikizama::core::common::GarbageObjectsListType& objects,
                                  ::ikizama::core::common::RawString& error)
{
    // T34c: `===` and `!==`: the same object, or two `none`.
    if (oper == ::ikizama::core::common::OpBinaryOperatorType::Identical ||
        oper == ::ikizama::core::common::OpBinaryOperatorType::NotIdentical) {
        const bool same =
            a.p.data.type == b.p.data.type && (a.p.data.type == ::ikizama::core::common::ConstantType::IkiNone ||
                                               (a.p.data.type == ::ikizama::core::common::ConstantType::IkiObject &&
                                                a.p.data.as.ikiObject == b.p.data.as.ikiObject));
        result = ::ikizama::core::common::createConstant(
            static_cast<ikibool_t>(same == (oper == ::ikizama::core::common::OpBinaryOperatorType::Identical)),
            objects);
        return;
    }

    // T62: two tuples, element by element: equal when all their elements are; ordered by their first different element.
    if (a.p.data.type == ::ikizama::core::common::ConstantType::IkiObject &&
        b.p.data.type == ::ikizama::core::common::ConstantType::IkiObject && a.p.data.as.ikiObject &&
        b.p.data.as.ikiObject && a.p.data.as.ikiObject->type() == ::ikizama::core::common::IkiObjectType::Tuple &&
        b.p.data.as.ikiObject->type() == ::ikizama::core::common::IkiObjectType::Tuple) {
        using Op = ::ikizama::core::common::OpBinaryOperatorType;
        const auto* at = static_cast<const ::ikizama::core::common::TupleObject*>(a.p.data.as.ikiObject);
        const auto* bt = static_cast<const ::ikizama::core::common::TupleObject*>(b.p.data.as.ikiObject);
        const auto& as = at->items();
        const auto& bs = bt->items();
        const bool equality = oper == Op::EqualEqual || oper == Op::BangEqual;

        // T64: the values of an enum with data are equal when they are of the same variant, field by field (only `==`
        // and `!=`: the compiler allows no order).
        if (equality && (at->enumTag() != bt->enumTag() || at->variant() != bt->variant())) {
            result = ::ikizama::core::common::createConstant(static_cast<ikibool_t>(oper == Op::BangEqual), objects);
            return;
        }

        if (equality || oper == Op::Less || oper == Op::LessEqual || oper == Op::Greater || oper == Op::GreaterEqual) {
            std::size_t differs = as.size() == bs.size() ? as.size() : 0;
            bool sameSize = as.size() == bs.size();

            for (std::size_t i = 0; sameSize && i < as.size(); ++i) {
                auto same = ::ikizama::core::common::createConstant();
                binaryOperator(same, as[i], bs[i], Op::EqualEqual, objects, error);

                if (!same.p.data.as.ikiBool) {
                    differs = i;
                    break;
                }
            }

            if (equality) {
                const bool equal = sameSize && differs == as.size();
                result = ::ikizama::core::common::createConstant(
                    static_cast<ikibool_t>(oper == Op::EqualEqual ? equal : !equal), objects);
            }
            else if (sameSize && differs == as.size()) {
                result = ::ikizama::core::common::createConstant(
                    static_cast<ikibool_t>(oper == Op::LessEqual || oper == Op::GreaterEqual), objects);
            }
            else if (sameSize) {
                binaryOperator(result, as[differs], bs[differs], oper, objects, error);
            }
            else {
                result = ::ikizama::core::common::createConstant();
            }

            return;
        }
    }

    // T32b: an int and the value of an enum, or the values of two enums (members of a union), are different.
    if ((oper == ::ikizama::core::common::OpBinaryOperatorType::EqualEqual ||
         oper == ::ikizama::core::common::OpBinaryOperatorType::BangEqual) &&
        a.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64 &&
        b.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64 && a.p.data.tag != b.p.data.tag) {
        result = ::ikizama::core::common::createConstant(
            static_cast<ikibool_t>(oper == ::ikizama::core::common::OpBinaryOperatorType::BangEqual), objects);
        return;
    }

    switch (oper) {
        case ::ikizama::core::common::OpBinaryOperatorType::BangEqual:
            binaryOperatorComparison(result, a, b, objects, std::not_equal_to<>{});

            // T32: values of different kinds (the members of a union) are different.
            if (result.p.data.type == ::ikizama::core::common::ConstantType::IkiNone) {
                result = ::ikizama::core::common::createConstant(static_cast<ikibool_t>(true), objects);
            }

            break;
        case ::ikizama::core::common::OpBinaryOperatorType::EqualEqual:
            binaryOperatorComparison(result, a, b, objects, std::equal_to<>{});

            if (result.p.data.type == ::ikizama::core::common::ConstantType::IkiNone) {
                result = ::ikizama::core::common::createConstant(static_cast<ikibool_t>(false), objects);
            }

            break;
        case ::ikizama::core::common::OpBinaryOperatorType::Greater:
            binaryOperatorComparison(result, a, b, objects, std::greater<>{});
            break;
        case ::ikizama::core::common::OpBinaryOperatorType::GreaterEqual:
            binaryOperatorComparison(result, a, b, objects, std::greater_equal<>{});
            break;
        case ::ikizama::core::common::OpBinaryOperatorType::Less:
            binaryOperatorComparison(result, a, b, objects, std::less<>{});
            break;
        case ::ikizama::core::common::OpBinaryOperatorType::LessEqual:
            binaryOperatorComparison(result, a, b, objects, std::less_equal<>{});
            break;
        case ::ikizama::core::common::OpBinaryOperatorType::Minus:
            binaryOperatorMinus(result, a, b, objects, error);
            break;
        case ::ikizama::core::common::OpBinaryOperatorType::Slash: {
            binaryOperatorSlash(result, a, b, objects, error);
            break;
        }
        case ::ikizama::core::common::OpBinaryOperatorType::Star:
            binaryOperatorStar(result, a, b, objects, error);
            break;
        case ::ikizama::core::common::OpBinaryOperatorType::Plus:
            binaryOperatorPlus(result, a, b, objects, error);
            break;
        case ::ikizama::core::common::OpBinaryOperatorType::Percent:
            binaryOperatorPercent(result, a, b, objects, error);
            break;
        case ::ikizama::core::common::OpBinaryOperatorType::Ampersand:
        case ::ikizama::core::common::OpBinaryOperatorType::Pipe:
        case ::ikizama::core::common::OpBinaryOperatorType::Caret:
        case ::ikizama::core::common::OpBinaryOperatorType::ShiftLeft:
        case ::ikizama::core::common::OpBinaryOperatorType::ShiftRight:
            binaryOperatorBits(result, a, b, oper, objects, error);
            break;
        default:
            assert(false);
    }
}

static inline void unaryOperator(::ikizama::core::common::Constant& result,
                                 const ::ikizama::core::common::Constant& value,
                                 ::ikizama::core::common::OpUnaryOperatorType oper,
                                 ::ikizama::core::common::GarbageObjectsListType& objects,
                                 ::ikizama::core::common::RawString& error)
{
    if (oper == ::ikizama::core::common::OpUnaryOperatorType::Minus) {
        if (value.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64) {
            const auto negated = checked::negate(value.p.data.as.ikiInt64);

            if (!negated) {
                error = "integer overflow: -(" + std::to_string(value.p.data.as.ikiInt64) + ") does not fit in `int`";
                return;
            }

            result = ::ikizama::core::common::createConstant(*negated, objects);
        }
        else if (value.p.data.type == ::ikizama::core::common::ConstantType::IkiReal64)
            result = ::ikizama::core::common::createConstant(-value.p.data.as.ikiReal64, objects);
        else
            result = ::ikizama::core::common::createConstant();
    }
    else if (oper == ::ikizama::core::common::OpUnaryOperatorType::Tilde) {
        if (value.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64)
            result =
                ::ikizama::core::common::createConstant(static_cast<ikiint64_t>(~value.p.data.as.ikiInt64), objects);
        else
            result = ::ikizama::core::common::createConstant();
    }
    else if (oper == ::ikizama::core::common::OpUnaryOperatorType::Bang) {
        if (value.p.data.type == ::ikizama::core::common::ConstantType::IkiBool)
            result = ::ikizama::core::common::createConstant(!value.p.data.as.ikiBool, objects);
        else
            result = ::ikizama::core::common::createConstant();
    }
}

} // namespace constantoperation
} // namespace common
} // namespace core
} // namespace ikizama
