#pragma once

#include <bit>
#include <concepts>
#include <cstdint>

namespace ikizama {
namespace core {
namespace common {

// Portable replacements for the glibc/BSD htole*/le*toh helpers.

template <std::unsigned_integral T>
constexpr T byteSwap(T value) noexcept
{
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202110L
    return std::byteswap(value);
#else
    if constexpr (sizeof(T) == 1) {
        return value;
    }
    else {
        T result = 0;

        for (std::size_t i = 0; i < sizeof(T); ++i) {
            result = static_cast<T>((result << 8) | (value & 0xFF));
            value = static_cast<T>(value >> 8);
        }

        return result;
    }
#endif
}

template <std::unsigned_integral T>
constexpr T toLittleEndian(T value) noexcept
{
    static_assert(std::endian::native == std::endian::little || std::endian::native == std::endian::big,
                  "Mixed-endian platforms are not supported");
    if constexpr (std::endian::native == std::endian::little) {
        return value;
    }
    else {
        return byteSwap(value);
    }
}

template <std::unsigned_integral T>
constexpr T fromLittleEndian(T value) noexcept
{
    return toLittleEndian(value);
}

} // namespace common
} // namespace core
} // namespace ikizama
