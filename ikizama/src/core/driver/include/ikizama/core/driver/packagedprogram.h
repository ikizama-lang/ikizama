#pragma once

// T77b: a program in one file: the VM (`ikizama`) followed by the compiled program and the libraries it imports, made by
// `ikizama-build package`. The VM looks for them at the end of its own executable when it starts (docs/projects.md,
// "Packages").

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace driver {

struct PackagedProgram
{
    std::string name;
    std::string version;
    // The permissions granted by who made the package, as the options of the command line (`--allow-read=data`): a
    // relative path is of the folder where the program is run.
    std::vector<std::string> permissions;
    // The bytes of the `.ikb`, and of the `.ikl` files by name.
    std::vector<std::byte> program;
    std::map<std::string, std::vector<std::byte>> libraries;
};

// The bytes of the executable: the ones of the VM, then the program. Throws std::runtime_error when the VM already
// has a program.
[[nodiscard]] std::vector<std::byte> packProgram(std::span<const std::byte> vm, const PackagedProgram& program);

// The program at the end of an executable; empty when there is none (or the file cannot be read). Throws
// std::runtime_error when it is damaged.
[[nodiscard]] std::optional<PackagedProgram> readPackagedProgram(const std::filesystem::path& executable);

} // namespace driver
} // namespace core
} // namespace ikizama
