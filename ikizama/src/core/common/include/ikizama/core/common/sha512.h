#pragma once

#include <string>
#include <string_view>

namespace ikizama {
namespace core {
namespace common {

// The SHA-512 digest (FIPS 180-4) of some bytes: 64 bytes (T82: hash::sha512 of the standard library).
[[nodiscard]] std::string sha512(std::string_view data);

} // namespace common
} // namespace core
} // namespace ikizama
