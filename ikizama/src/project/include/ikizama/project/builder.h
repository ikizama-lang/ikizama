#pragma once

// T77: the build of the targets of a project: in the order of their libraries, in parallel, and only the ones whose
// inputs changed (docs/projects.md, "What is compiled again").

#include <ikizama/project/project.h>

#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/compiler/compileroptions.h>

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace ikizama {
namespace project {

// What the targets are compiled with besides their sources.
struct Environment
{
    // The native modules that the programs can import; must outlive the build. nativesFingerprint tells apart the ones
    // that are not the standard library (their declarations).
    const core::common::NativeRegistry* natives = nullptr;
    std::string nativesFingerprint;
    // Where the compiled libraries that are not of the project are looked for.
    std::vector<std::filesystem::path> libraryDirectories;
    // T77c: how a host that has libraries of its own finds the ones that are not of the project (the controls of
    // `ikizama-gui`), given libraryDirectories; empty: the files of the directories.
    std::function<std::unique_ptr<core::common::LibraryLoader>(std::vector<std::filesystem::path>)> libraries;
};

// T77c: the messages for a library of the project that a target imports and does not use, and for the ones it can import.
[[nodiscard]] core::common::LibraryLoadError notUsed(const Project& project,
                                                     std::size_t target,
                                                     const std::string& library);
[[nodiscard]] std::string describeLibraries(const Project& project, std::size_t target);

// The compiled libraries as a target sees them: the ones of the project that it uses (its `libraries` and the ones they
// use), then the ones of the environment. A library of the project that the target does not use is an error
// (LibraryLoadError), wherever another file with its name is. Thread-safe.
class TargetLibraries : public core::common::LibraryLoader
{
public:
    // The project must outlive it.
    TargetLibraries(const Project& project, std::size_t target, const Environment& environment);

    [[nodiscard]] std::shared_ptr<const core::common::BytecodeReader::Program> load(
        const std::string& name) const override;
    [[nodiscard]] std::string describe() const override;
    // T77b: the file of a library; empty when there is none.
    [[nodiscard]] std::filesystem::path find(const std::string& name) const;

    // The names asked for so far, also the ones not found: true for a library of the project.
    [[nodiscard]] std::map<std::string, bool> loaded() const;

private:
    const Project& m_project;
    std::size_t m_target;
    std::vector<std::size_t> m_used;
    core::common::FileLibraryLoader m_own;
    std::vector<std::filesystem::path> m_directories;
    std::unique_ptr<core::common::LibraryLoader> m_others;
    mutable std::mutex m_mutex;
    mutable std::map<std::string, bool> m_names;
};

struct BuildOptions
{
    core::compiler::CompilerOptions compilerOptions;
    // Lines, source positions and the information of the debugger in the outputs.
    bool debugInfo = true;
    // How many targets are compiled at the same time; 0: as many as the processors.
    unsigned jobs = 0;
    // The colors of the diagnostics.
    bool colors = false;
};

struct TargetResult
{
    enum class Status {
        // Nothing changed (a test, which has no output, is always so).
        UpToDate,
        Built,
        Failed,
        // Not compiled: a library it uses failed.
        Skipped
    };

    std::size_t target = 0;
    Status status = Status::UpToDate;
    // Errors and warnings, rendered; the warnings of a target that is up to date are the ones of its compilation.
    std::string diagnostics;
    // Failed: the exit code of the tools for the reason (driver/exitcodes.h).
    int exitCode = 0;
};

// Builds some targets (indexes) and the libraries they use. onResult is called on this thread, once per target and in
// the order of Project::targets, whatever the number of jobs. Returns the exit code: 0, or the one of the first failure.
int build(const Project& project,
          const std::vector<std::size_t>& targets,
          const Environment& environment,
          const BuildOptions& options,
          const std::function<void(const TargetResult&)>& onResult);

// T77b: the folder of the packages, below the one of the outputs.
inline constexpr const char* PACKAGE_FOLDER = "package";

// T77b: remembers a file written in the folder of the packages, for clean().
void recordPackage(const std::filesystem::path& root, const std::string& file);

// Removes the outputs of the earlier builds and the folders left empty; the other files of the output folder stay.
// Returns the files removed, relative to the root. Throws std::runtime_error when a file cannot be removed.
std::vector<std::string> clean(const std::filesystem::path& root);

} // namespace project
} // namespace ikizama
