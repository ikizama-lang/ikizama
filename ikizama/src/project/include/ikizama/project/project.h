#pragma once

// T77: the projects of Ikizama (docs/projects.md): a file `project.iki`, written in Ikizama, declares the targets of a
// project (libraries, executables, tests) with the module `build`; this library evaluates it into plain data.

#include <ikizama/embed.h>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {
class ModuleLoader;
} // namespace compiler
} // namespace core

namespace project {

// The name of the project file, at the root of the project.
inline constexpr const char* PROJECT_FILE = "project.iki";
// T77b: the versions chosen of the projects downloaded, beside the project file.
inline constexpr const char* LOCK_FILE = "project.lock";
// The folder of the outputs, below the root.
inline constexpr const char* OUTPUT_FOLDER = "build";

struct Target
{
    enum class Kind {
        // Compiled into a `.ikl` file.
        Library,
        // Compiled into a `.ikb` file.
        Executable,
        // The `#[test]` functions of its files (each one a program), run from their sources.
        Test
    };

    Kind kind = Kind::Library;
    std::string name;
    // Of a library.
    std::string version;
    // T77b: the folder of the project it belongs to: Project::root, or the one of a dependency.
    std::filesystem::path root;
    // Relative to its root, with `/`. A library: its files (one module), the main one first; an executable: its main
    // file; a test: its files.
    std::vector<std::string> sources;
    // The libraries of the project it uses: indexes in Project::targets, all before its own.
    std::vector<std::size_t> libraries;
    // T77b: the index in Project::dependencies of the project it comes from; empty for the targets of the project.
    std::optional<std::size_t> dependency;
};

// T77b: another project whose libraries are used, by the project or by one of its dependencies.
struct Dependency
{
    std::string name;
    std::string version;
    // Its folder, absolute; in the cache for one downloaded.
    std::filesystem::path root;
    // As it is declared: the path, or the URL of the repository.
    std::string source;
    // Of a git repository, else empty: the URL, what was chosen ("tag v1.2.0", "branch main", "commit ...") and its commit.
    std::string url;
    std::string reference;
    std::string commit;
    // Downloaded, also a project inside a repository downloaded: its warnings are not of who builds.
    bool remote = false;
};

// T77b: a line of the lock file: the commit of a repository and the fingerprint of its files.
struct LockedDependency
{
    std::string name;
    std::string url;
    std::string reference;
    std::string commit;
    std::string sha256;

    bool operator==(const LockedDependency& other) const = default;
};

// "library", "executable", "test".
[[nodiscard]] const char* kindName(Target::Kind kind);

struct Project
{
    std::string name;
    std::string version;
    // The folder of the project file, absolute.
    std::filesystem::path root;
    // Each one after the libraries it uses (the ones used but not listed by build::project() included).
    std::vector<Target> targets;
    // T77b: the projects it uses, each one after the ones that it uses itself.
    std::vector<Dependency> dependencies;
    // T77b: what the lock file must have (writeLock()), by URL.
    std::vector<LockedDependency> lock;
    // T77b: the files put in the packages besides the ones of the targets, relative to the root.
    std::vector<std::string> files;
    // T77b: the project file and the files it imports, relative to the root.
    std::vector<std::string> projectFiles;
    // The warnings of the project file, rendered.
    std::string warnings;

    // The index of the target with this name.
    [[nodiscard]] std::optional<std::size_t> find(const std::string& target) const;
    // The libraries that a target uses, directly or through other libraries, in the order of targets.
    [[nodiscard]] std::vector<std::size_t> librariesOf(std::size_t target) const;
    // The file a target is compiled into, relative to the root (`build/lib/geometry.ikl`); empty for a test.
    [[nodiscard]] static std::string outputOf(const Target& target);
};

// The project file of a folder: its own or the one of the nearest folder above it; empty when there is none.
[[nodiscard]] std::filesystem::path findProjectFile(const std::filesystem::path& folder);

struct LoadOptions
{
    bool colors = false;
    // T77b: where the projects downloaded are kept; empty: IKIZAMA_CACHE, else the folder of the user.
    std::filesystem::path cache;
    // T77b: choose again the versions of these dependencies (by name), of all of them when empty, whatever the lock file
    // says.
    std::optional<std::vector<std::string>> update;
    // T77b: called before something is downloaded, with what is done.
    std::function<void(const std::string&)> onDownload;
    // T77c: nothing is downloaded: a project of a git repository that is not in the cache is an error (E0806). For the
    // tools that read a project without being asked to (the language server).
    bool offline = false;
    // T77c: where the project files are read from (the documents of an editor); nullptr: the disk.
    const core::compiler::ModuleLoader* loader = nullptr;
};

// T77c: the native modules that a project file can import (`build`, `math`, `strings`), for the tools that analyze it:
// the functions of `build` must not be called.
[[nodiscard]] const core::common::NativeRegistry& projectFileNatives();

// Evaluates a project file. It runs in a VM of its own whose only modules are `build`, `math` and `strings`, without
// permissions and with limits of steps and memory: its result depends only on the file (and the files it imports) and
// on the names of the files of the project. An error of the compilation or of the evaluation is returned with its
// rendered text. T77b: the projects it uses are evaluated in the same way; the ones of git repositories are downloaded
// into the cache when they are not there, at the commits of the lock file. The lock file is not written. Throws
// std::runtime_error when the lock file is not valid.
[[nodiscard]] embed::Result<Project> loadProject(const std::filesystem::path& file, const LoadOptions& options = {});

// T77b: the lock file of a project: its path; its content, empty when there is none (std::runtime_error when it is not
// valid); writes it when it is different, removes it when nothing is locked: whether it changed.
[[nodiscard]] std::filesystem::path lockPath(const std::filesystem::path& root);
[[nodiscard]] std::vector<LockedDependency> readLock(const std::filesystem::path& root);
bool writeLock(const Project& project);

} // namespace project
} // namespace ikizama
