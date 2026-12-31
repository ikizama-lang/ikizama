#pragma once

// T67: a project as the tools that analyze its files read it (the language server, `ikizama-dev query`): its project file
// evaluated without downloading anything, its libraries compiled in memory from their sources, and how each of its files
// is compiled.

#include <ikizama/project/builder.h>
#include <ikizama/project/project.h>
#include <ikizama/project/sources.h>

#include <ikizama/core/common/library.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/compiler/semanticmodel.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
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

// Not thread-safe. The paths are the identities of the files for the loader (ModuleLoader::identify()).
class SourceProject
{
public:
    // file: the project file. loader and cache (nullptr: none) must outlive it. Nothing is read before evaluate().
    SourceProject(std::filesystem::path file,
                  Environment environment,
                  const core::compiler::ModuleLoader& loader,
                  core::compiler::ParseCache* cache);

    // Reads the project file (again): with an error the project stays as it was.
    void evaluate();

    [[nodiscard]] const std::filesystem::path& file() const
    {
        return m_file;
    }

    // The last evaluation without errors; nullptr before the first one.
    [[nodiscard]] const Project* project() const
    {
        return m_project.get();
    }

    // Of the last evaluation, when it failed.
    [[nodiscard]] const std::optional<embed::Error>& error() const
    {
        return m_error;
    }

    // Its libraries; nullptr without a project.
    [[nodiscard]] SourceLibraries* libraries() const
    {
        return m_libraries.get();
    }

    // The project files: its own, the ones it imports, the ones of the projects it uses.
    [[nodiscard]] const std::set<std::filesystem::path>& files() const
    {
        return m_files;
    }

    // The first target that lists a source, and its place there.
    [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> sourceOf(const std::filesystem::path& file) const;

    // How a file is compiled: as the program of its target, or with all the files of its library (which are one module,
    // whichever of them is asked for); a file that no target lists sees every library of the project.
    struct Program
    {
        std::string name;
        std::filesystem::path path;
        std::string text;
        core::compiler::CompilationOptions options;
        // The file id of the file: not the first one for the other files of a library.
        std::int32_t file = 0;
        // Used by the options.
        std::unique_ptr<core::common::LibraryLoader> libraries;
        // The libraries of the project that it can use: indexes in Project::targets.
        std::vector<std::size_t> used;
    };
    // name and options: for a file on its own; their libraries are given here. cancel: SourceLibraries::refresh().
    // project() must not be nullptr.
    [[nodiscard]] Program programOf(const std::filesystem::path& file,
                                    std::string name,
                                    std::filesystem::path path,
                                    std::string text,
                                    core::compiler::CompilationOptions options,
                                    const std::atomic<bool>* cancel = nullptr);

    // The declaration, in its source, of a name of a library of the project or of the library itself (the beginning of
    // its first file); empty for the other names. Only for the libraries that a program compiled before has used.
    struct Declaration
    {
        const core::compiler::Compilation* compilation = nullptr;
        core::common::Span span;
    };
    [[nodiscard]] std::optional<Declaration> declarationOf(
        const core::compiler::SemanticModel::SymbolInfo& symbol) const;

private:
    std::filesystem::path m_file;
    Environment m_environment;
    const core::compiler::ModuleLoader& m_loader;
    core::compiler::ParseCache* m_cache;
    std::unique_ptr<const Project> m_project;
    std::unique_ptr<SourceLibraries> m_libraries;
    std::optional<embed::Error> m_error;
    std::set<std::filesystem::path> m_files;
    std::map<std::filesystem::path, std::pair<std::size_t, std::size_t>> m_sources;
};

} // namespace project
} // namespace ikizama
