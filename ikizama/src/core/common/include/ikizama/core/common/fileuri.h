#pragma once

#include <filesystem>
#include <string>

namespace ikizama {
namespace core {
namespace common {

// The `file:` URI of an absolute path (`c:/x` is `file:///c:/x`), percent-encoded.
[[nodiscard]] std::string fileUri(const std::filesystem::path& path);

} // namespace common
} // namespace core
} // namespace ikizama
