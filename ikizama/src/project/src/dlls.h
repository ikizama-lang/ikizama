#pragma once

// The DLLs that go with a packaged program on Windows: the ones of the VM. The folder of the VM can have others, of the
// tools beside it (ikizama-gui).

#include <cstddef>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace ikizama {
namespace project {

// Of the libraries of a folder, by the names of their files, the ones that an executable needs, also through each other: the
// tables of an executable have the names of its DLLs, as text that ends with a zero, in upper or lower case.
[[nodiscard]] std::vector<std::string> neededDlls(std::span<const std::byte> executable,
                                                  const std::map<std::string, std::vector<std::byte>>& libraries);

} // namespace project
} // namespace ikizama
