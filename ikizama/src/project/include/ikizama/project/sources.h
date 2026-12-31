#pragma once

// T77c: the libraries of a project compiled in memory from their sources, for the language server: a change of a library
// is seen at once by the files that use it, and its names lead to their declarations in the sources.

#include <ikizama/project/builder.h>
#include <ikizama/project/project.h>

#include <ikizama/core/common/library.h>
#include <ikizama/core/compiler/pipeline.h>

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace ikizama {
namespace project {

// The path of a source of a target, absolute.
[[nodiscard]] std::filesystem::path sourcePath(const Target& target, std::size_t source);

// Not thread-safe.
class SourceLibraries
{
public:
    // Everything must outlive it; cache: nullptr for none.
    SourceLibraries(const Project& project,
                    const Environment& environment,
                    const core::compiler::ModuleLoader& loader,
                    core::compiler::ParseCache* cache);
    ~SourceLibraries();

    SourceLibraries(const SourceLibraries&) = delete;
    SourceLibraries& operator=(const SourceLibraries&) = delete;

    // The texts of the sources may have changed: a library is checked again when it is next used. cancel stops the
    // compilations (CompilationCancelled) until the next call.
    void refresh(const std::atomic<bool>* cancel = nullptr);

    // The libraries as a target sees them (the ones of the project that it does not use are an error, as in a build);
    // without a target, for a file that no target lists: all the ones of the project.
    [[nodiscard]] std::unique_ptr<core::common::LibraryLoader> forTarget(std::optional<std::size_t> target);

    // The last compilation of a library of the project, with its semantic model, also when it has errors; nullptr when
    // it was not used or is not of the project.
    [[nodiscard]] const core::compiler::Compilation* compilation(const std::string& name) const;
    // The files that the compilations of some libraries read (also the ones not found), as the loader identifies them.
    [[nodiscard]] std::set<std::filesystem::path> files(const std::vector<std::size_t>& libraries) const;

    [[nodiscard]] const Project& project() const
    {
        return m_project;
    }

private:
    class Loader;
    using Program = std::shared_ptr<const core::common::BytecodeReader::Program>;

    struct Library
    {
        // Checked since the last refresh().
        bool fresh = false;
        std::shared_ptr<const core::compiler::Compilation> compilation;
        // The last one without errors: while a library is being written the files that use it keep what it had.
        Program program;
        // Without a program, the first error.
        std::string problem;
        std::map<std::filesystem::path, std::optional<std::string>> texts;
        // The libraries of the project that it uses, as they were.
        std::vector<Program> uses;
    };

    // Throws LibraryLoadError when it has errors and never compiled.
    [[nodiscard]] Program load(std::size_t target);
    void compile(std::size_t target, Library& library, std::vector<Program> uses);

    const Project& m_project;
    const Environment& m_environment;
    const core::compiler::ModuleLoader& m_loader;
    core::compiler::ParseCache* m_cache;
    const std::atomic<bool>* m_cancel = nullptr;
    core::common::FileLibraryLoader m_others;
    std::map<std::size_t, Library> m_libraries;
};

} // namespace project
} // namespace ikizama
