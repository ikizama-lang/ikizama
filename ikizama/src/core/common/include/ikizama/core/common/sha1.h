#pragma once

#include <string>
#include <string_view>

namespace ikizama {
namespace core {
namespace common {

// The SHA-1 digest (FIPS 180-4) of some bytes: 20 bytes. Only for what asks for it (T83: the UUIDs of version 5): it does
// not protect from who looks for two texts with the same digest.
[[nodiscard]] std::string sha1(std::string_view data);

} // namespace common
} // namespace core
} // namespace ikizama
