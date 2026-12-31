#pragma once

#include <string>
#include <string_view>

namespace ikizama {
namespace core {
namespace common {

// The MD5 digest (RFC 1321) of some bytes: 16 bytes. Only for what asks for it (T83: the UUIDs of version 3): it does not
// protect from who looks for two texts with the same digest.
[[nodiscard]] std::string md5(std::string_view data);

} // namespace common
} // namespace core
} // namespace ikizama
