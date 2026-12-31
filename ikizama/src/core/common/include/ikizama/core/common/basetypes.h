#pragma once

#include <array>
#include <cmath>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

// 1 in a build with AddressSanitizer (GCC and MSVC define the macro, Clang has the feature).
#if defined(__SANITIZE_ADDRESS__)
#define IKIZAMA_ADDRESS_SANITIZER 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define IKIZAMA_ADDRESS_SANITIZER 1
#endif
#endif
#ifndef IKIZAMA_ADDRESS_SANITIZER
#define IKIZAMA_ADDRESS_SANITIZER 0
#endif

typedef bool ikibool_t;
typedef int32_t ikiint32_t;
typedef int64_t ikiint64_t;
typedef double ikireal64_t;
typedef uint8_t ikiuint8_t;
typedef uint32_t ikiuint32_t;
typedef ikiuint8_t ikibyte_t;
typedef ikiuint8_t ikibyte8_t;
typedef ikiint32_t ikisize_t;

// Shortest representation that round-trips to the same ikireal64_t value. A NaN is always `nan`: its sign bit
// depends on the hardware (`inf - inf` is negative on x86) and its text on the C++ library (`-nan(ind)` with MSVC).
[[nodiscard]] inline std::string ikireal64_to_chars(ikireal64_t v)
{
    if (std::isnan(v)) {
        return "nan";
    }

    std::array<char, 32> buf{};

    const auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), v);

    if (ec != std::errc{}) {
        throw std::runtime_error("ikireal64_to_chars: conversion failed");
    }

    return std::string(buf.data(), ptr);
}
