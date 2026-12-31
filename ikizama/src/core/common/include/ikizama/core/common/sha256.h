#pragma once

#include <string>
#include <string_view>

namespace ikizama {
namespace core {
namespace common {

// The SHA-256 digest (FIPS 180-4) of some bytes: 32 bytes (hash::sha256 of the standard library; T77: the fingerprints of
// the incremental builds).
[[nodiscard]] std::string sha256(std::string_view data);
// The same as 64 hexadecimal digits.
[[nodiscard]] std::string sha256Hex(std::string_view data);

} // namespace common
} // namespace core
} // namespace ikizama
