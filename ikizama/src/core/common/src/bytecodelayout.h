#pragma once

// What the writer and the reader of the bytecode files share (docs/bytecode-format.md).
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace ikizama::core::common {

// Layout of the header (docs/bytecode-format.md).
constexpr std::array<std::byte, 4> MAGIC{std::byte{'I'}, std::byte{'K'}, std::byte{'B'}, std::byte{'C'}};
constexpr std::size_t HEADER_SIZE = 20;
constexpr std::uint32_t FLAG_DEBUG_INFO = 1u << 0;
// T28: a library (.ikl), with its name and version.
constexpr std::uint32_t FLAG_LIBRARY = 1u << 1;
constexpr std::uint32_t KNOWN_FLAGS = FLAG_DEBUG_INFO | FLAG_LIBRARY;

// Tags of the constants.
enum class ConstantTag : std::uint8_t {
    None = 0,
    Bool = 1,
    Int = 2,
    Real = 3,
    String = 4,
    Function = 5,
    // A native function (T27), by qualified name and signature: resolved by the reader in its NativeRegistry.
    Native = 6,
    // A class (T34a): unique name, name, names of the fields.
    Class = 7,
    // T65 (4.22): a `bytes` value: its bytes, like a string.
    Bytes = 8
};

// Functions nested deeper than this are rejected (the parser allows far fewer levels): reading is recursive.
constexpr int MAX_FUNCTION_DEPTH = 256;

static_assert(std::endian::native == std::endian::little, "the bytecode layout requires a little-endian host");

} // namespace ikizama::core::common
