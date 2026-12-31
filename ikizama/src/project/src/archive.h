#pragma once

// T77b: the archives of the packages, written without external libraries: `.zip` on Windows, `.tar.gz` elsewhere. The
// same files give the same bytes: the dates are always 1980-01-01.

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace ikizama {
namespace project {

struct ArchiveFile
{
    // UTF-8, with `/`.
    std::string path;
    std::vector<std::byte> bytes;
    bool executable = false;
};

// Compressed data (RFC 1951): one block with the fixed codes.
[[nodiscard]] std::vector<std::byte> deflate(std::span<const std::byte> data);

[[nodiscard]] std::vector<std::byte> tarGz(const std::vector<ArchiveFile>& files);
// Throws std::runtime_error above the 4 GB of the format.
[[nodiscard]] std::vector<std::byte> zip(const std::vector<ArchiveFile>& files);

} // namespace project
} // namespace ikizama
