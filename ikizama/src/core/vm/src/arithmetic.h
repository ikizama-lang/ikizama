#pragma once

// The operators on ints, reals and bools for the hot instructions of the loop (T38, T39: virtualmachine.cpp), and the numbers
// written in one store.
#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/constantoperation.h>
#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/platform.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace ikizama::core::vm {

using namespace common;

// T38: the results of the fast paths, written in place of an operand (the payload zeroed first, as createConstant()
// does: operator== compares all its bits; no enum tag). T39: in one store of the whole value (the type and its tag,
// then the payload): the next instruction often copies it.
// T39: the helpers of the hot instructions, inlined in their handlers whatever their size (a call would spill the
// registers of the loop).
#if defined(__GNUC__) || defined(__clang__)
#define IKIZAMA_ALWAYS_INLINE [[gnu::always_inline]] inline
#elif defined(_MSC_VER)
#define IKIZAMA_ALWAYS_INLINE __forceinline
#else
#define IKIZAMA_ALWAYS_INLINE inline
#endif

static_assert(offsetof(Constant::_p_::_data_, tag) == 4 && offsetof(Constant::_p_::_data_, as) == 8 &&
              sizeof(Constant) == 16);

inline void setInt(Constant& value, ikiint64_t v)
{
    platform::storeWords(&value, static_cast<std::uint64_t>(ConstantType::IkiInt64), static_cast<std::uint64_t>(v));
}

inline Constant intValue(ikiint64_t v)
{
    Constant value = createConstant();
    setInt(value, v);
    return value;
}

inline void setReal(Constant& value, ikireal64_t v)
{
    platform::storeWords(&value, static_cast<std::uint64_t>(ConstantType::IkiReal64), std::bit_cast<std::uint64_t>(v));
}

inline void setBool(Constant& value, bool v)
{
    platform::storeWords(&value, static_cast<std::uint64_t>(ConstantType::IkiBool), v ? 1 : 0);
}

// T38: the common operators of two ints or two reals, the result in place of a: false for the other values and
// operators, and for an error (an overflow, a division by zero), which the general path reports. The same results as
// constantoperation::binaryOperator().
IKIZAMA_ALWAYS_INLINE bool fastBinary(Constant& a, const Constant& b, OpBinaryOperatorType oper)
{
    using Op = OpBinaryOperatorType;

    if (a.p.data.type == ConstantType::IkiInt64 && b.p.data.type == ConstantType::IkiInt64) {
        const auto x = a.p.data.as.ikiInt64;
        const auto y = b.p.data.as.ikiInt64;

        switch (oper) {
            case Op::Plus:
                if (ikiint64_t r; constantoperation::checked::add(x, y, r)) {
                    setInt(a, r);
                    return true;
                }

                return false;
            case Op::Minus:
                if (ikiint64_t r; constantoperation::checked::subtract(x, y, r)) {
                    setInt(a, r);
                    return true;
                }

                return false;
            case Op::Star:
                if (ikiint64_t r; constantoperation::checked::multiply(x, y, r)) {
                    setInt(a, r);
                    return true;
                }

                return false;
            case Op::Less:
                setBool(a, x < y);
                return true;
            case Op::LessEqual:
                setBool(a, x <= y);
                return true;
            case Op::Greater:
                setBool(a, x > y);
                return true;
            case Op::GreaterEqual:
                setBool(a, x >= y);
                return true;
            case Op::EqualEqual:
                // T32b: the values of different enums (or an int and the value of an enum) are different.
                setBool(a, x == y && a.p.data.tag == b.p.data.tag);
                return true;
            case Op::BangEqual:
                setBool(a, x != y || a.p.data.tag != b.p.data.tag);
                return true;
            default:
                return false;
        }
    }

    if (a.p.data.type == ConstantType::IkiReal64 && b.p.data.type == ConstantType::IkiReal64) {
        const auto x = a.p.data.as.ikiReal64;
        const auto y = b.p.data.as.ikiReal64;

        switch (oper) {
            case Op::Plus:
                setReal(a, x + y);
                return true;
            case Op::Minus:
                setReal(a, x - y);
                return true;
            case Op::Star:
                setReal(a, x * y);
                return true;
            case Op::Slash:
                if (y == 0.0) {
                    return false;
                }

                setReal(a, x / y);
                return true;
            case Op::Less:
                setBool(a, x < y);
                return true;
            case Op::LessEqual:
                setBool(a, x <= y);
                return true;
            case Op::Greater:
                setBool(a, x > y);
                return true;
            case Op::GreaterEqual:
                setBool(a, x >= y);
                return true;
            case Op::EqualEqual:
                setBool(a, x == y);
                return true;
            case Op::BangEqual:
                setBool(a, x != y);
                return true;
            default:
                return false;
        }
    }

    return false;
}

// T39: the operators of BinaryInt (the types known by the compiler: the bits of the operands are read as ints), the
// result in place of a; false for an error (an overflow, a division by zero, a shift out of range), which the general
// path reports. The same results as constantoperation::binaryOperator().
IKIZAMA_ALWAYS_INLINE bool intBinary(Constant& a, const Constant& b, OpBinaryOperatorType oper)
{
    using Op = OpBinaryOperatorType;
    namespace checked = constantoperation::checked;
    const auto x = a.p.data.as.ikiInt64;
    const auto y = b.p.data.as.ikiInt64;
    ikiint64_t r = 0;

    switch (oper) {
        case Op::Plus:
            if (!checked::add(x, y, r)) {
                return false;
            }

            break;
        case Op::Minus:
            if (!checked::subtract(x, y, r)) {
                return false;
            }

            break;
        case Op::Star:
            if (!checked::multiply(x, y, r)) {
                return false;
            }

            break;
        case Op::Slash:
            if (y == 0 || (x == checked::MIN && y == -1)) {
                return false;
            }

            r = x / y;
            break;
        case Op::Percent:
            if (y == 0) {
                return false;
            }

            r = checked::remainder(x, y);
            break;
        case Op::Ampersand:
            r = x & y;
            break;
        case Op::Pipe:
            r = x | y;
            break;
        case Op::Caret:
            r = x ^ y;
            break;
        case Op::ShiftLeft:
            if (y < 0 || y > 63) {
                return false;
            }

            r = static_cast<ikiint64_t>(static_cast<std::uint64_t>(x) << y);
            break;
        case Op::ShiftRight:
            if (y < 0 || y > 63) {
                return false;
            }

            r = x >> y;
            break;
        case Op::Less:
            setBool(a, x < y);
            return true;
        case Op::LessEqual:
            setBool(a, x <= y);
            return true;
        case Op::Greater:
            setBool(a, x > y);
            return true;
        case Op::GreaterEqual:
            setBool(a, x >= y);
            return true;
        case Op::EqualEqual:
            setBool(a, x == y && a.p.data.tag == b.p.data.tag);
            return true;
        case Op::BangEqual:
            setBool(a, x != y || a.p.data.tag != b.p.data.tag);
            return true;
        default:
            return false;
    }

    setInt(a, r);
    return true;
}

// T39: the operators of BinaryReal, like intBinary().
IKIZAMA_ALWAYS_INLINE bool realBinary(Constant& a, const Constant& b, OpBinaryOperatorType oper)
{
    using Op = OpBinaryOperatorType;
    const auto x = a.p.data.as.ikiReal64;
    const auto y = b.p.data.as.ikiReal64;

    switch (oper) {
        case Op::Plus:
            setReal(a, x + y);
            return true;
        case Op::Minus:
            setReal(a, x - y);
            return true;
        case Op::Star:
            setReal(a, x * y);
            return true;
        case Op::Slash:
            if (y == 0.0) {
                return false;
            }

            setReal(a, x / y);
            return true;
        case Op::Percent:
            if (y == 0.0) {
                return false;
            }

            setReal(a, std::fmod(x, y));
            return true;
        case Op::Less:
            setBool(a, x < y);
            return true;
        case Op::LessEqual:
            setBool(a, x <= y);
            return true;
        case Op::Greater:
            setBool(a, x > y);
            return true;
        case Op::GreaterEqual:
            setBool(a, x >= y);
            return true;
        case Op::EqualEqual:
            setBool(a, x == y);
            return true;
        case Op::BangEqual:
            setBool(a, x != y);
            return true;
        default:
            return false;
    }
}

// T39: the comparison of JumpIfNotInt / JumpIfNotReal (the verifier checked that the operator is one of the first six,
// the comparisons), without a branch: the relation of the operands (0 less, 1 equal, 2 greater, 3 unordered: a NaN)
// selects a bit of the mask of the operator.
static_assert(static_cast<int>(OpBinaryOperatorType::BangEqual) == 0 &&
              static_cast<int>(OpBinaryOperatorType::EqualEqual) == 1 &&
              static_cast<int>(OpBinaryOperatorType::Greater) == 2 &&
              static_cast<int>(OpBinaryOperatorType::GreaterEqual) == 3 &&
              static_cast<int>(OpBinaryOperatorType::Less) == 4 &&
              static_cast<int>(OpBinaryOperatorType::LessEqual) == 5);
constexpr std::uint32_t COMPARISON_MASKS =
    (0b1101u << 0) | (0b0010u << 4) | (0b0100u << 8) | (0b0110u << 12) | (0b0001u << 16) | (0b0011u << 20);

IKIZAMA_ALWAYS_INLINE bool compareInts(ikiint64_t x, ikiint64_t y, OpBinaryOperatorType oper)
{
    const auto relation = static_cast<unsigned>(x >= y) + static_cast<unsigned>(x > y);
    return ((COMPARISON_MASKS >> (static_cast<unsigned>(oper) * 4 + relation)) & 1u) != 0;
}

IKIZAMA_ALWAYS_INLINE bool compareReals(ikireal64_t x, ikireal64_t y, OpBinaryOperatorType oper)
{
    const auto relation = static_cast<unsigned>(x >= y) + static_cast<unsigned>(x > y) +
                          3u * static_cast<unsigned>(std::isunordered(x, y));
    return ((COMPARISON_MASKS >> (static_cast<unsigned>(oper) * 4 + relation)) & 1u) != 0;
}

// T38: `!` of a bool, `-` of an int or a real, `~` of an int, in place.
IKIZAMA_ALWAYS_INLINE bool fastUnary(Constant& value, OpUnaryOperatorType oper)
{
    switch (oper) {
        case OpUnaryOperatorType::Bang:
            if (value.p.data.type == ConstantType::IkiBool) {
                setBool(value, !value.p.data.as.ikiBool);
                return true;
            }

            return false;
        case OpUnaryOperatorType::Minus:
            if (value.p.data.type == ConstantType::IkiInt64) {
                if (value.p.data.as.ikiInt64 == constantoperation::checked::MIN) {
                    return false;
                }

                setInt(value, -value.p.data.as.ikiInt64);
                return true;
            }

            if (value.p.data.type == ConstantType::IkiReal64) {
                setReal(value, -value.p.data.as.ikiReal64);
                return true;
            }

            return false;
        case OpUnaryOperatorType::Tilde:
            if (value.p.data.type == ConstantType::IkiInt64) {
                setInt(value, ~value.p.data.as.ikiInt64);
                return true;
            }

            return false;
    }

    return false;
}

} // namespace ikizama::core::vm
