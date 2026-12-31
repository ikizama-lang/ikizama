#pragma once

// T77b: the packages of a project (docs/projects.md, "Packages"): an executable as one file to run, with its libraries and
// the VM; the sources of the project, for who uses its libraries. Both are archives in `build/package`.

#include <ikizama/project/builder.h>
#include <ikizama/project/project.h>

#include <cstddef>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace ikizama {
namespace project {

// A package that cannot be made; the exit code of the tools for the reason (driver/exitcodes.h).
class PackageError : public std::runtime_error
{
public:
    PackageError(int exitCode, const std::string& message) : std::runtime_error(message), m_exitCode(exitCode)
    {
    }

    [[nodiscard]] int exitCode() const
    {
        return m_exitCode;
    }

private:
    int m_exitCode;
};

struct PackageOptions
{
    // The VM to put the program in: the executable `ikizama` of this version; empty: the one beside this tool.
    std::filesystem::path runtime;
    // What the program may access, as the options of the command line (`--allow-read=data`).
    std::vector<std::string> permissions;
};

// The package of an executable (an index of Project::targets), already built: returns its path, relative to the root.
// Throws PackageError.
std::string packageExecutable(const Project& project,
                              std::size_t target,
                              const Environment& environment,
                              const PackageOptions& options);

// The package of the sources: the project file, the sources of all the targets with the files they import, the projects
// in its folder that it uses. Throws PackageError.
std::string packageSources(const Project& project, const Environment& environment, const LoadOptions& options);

} // namespace project
} // namespace ikizama
