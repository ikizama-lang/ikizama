#pragma once

#include <ikizama/core/compiler/pipeline.h>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <string>

namespace ikizama {
namespace core {
namespace compiler {

// T66: the texts (UTF-8) of files already changed and not written yet, by identity (Compilation::paths).
using ChangedFiles = std::map<std::filesystem::path, std::string>;

// The files of another loader, but for the changed ones. Both must outlive it.
class ChangedModuleLoader : public ModuleLoader
{
public:
    ChangedModuleLoader(const ModuleLoader& files, const ChangedFiles& changed) : m_files(files), m_changed(changed)
    {
    }

    [[nodiscard]] std::filesystem::path identify(const std::filesystem::path& path) const override
    {
        return m_files.identify(path);
    }
    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& path) const override
    {
        const auto it = m_changed.find(m_files.identify(path));
        return it != m_changed.end() ? std::optional(it->second) : m_files.read(path);
    }

private:
    const ModuleLoader& m_files;
    const ChangedFiles& m_changed;
};

struct FixOptions
{
    // Also the fixes to review.
    bool unsafe = false;
    // Only the fixes of this file (by identity); empty: of every file of the program.
    std::filesystem::path onlyFile;
};

struct FixedProgram
{
    // Of the files as they are after the fixes: what is left.
    Compilation compilation;
    ChangedFiles files;
    // How many problems were fixed.
    std::size_t count = 0;
};

// T66: applies the fixes of the diagnostics of a program and compiles it again, while there is something to fix (a fix can
// show the next problem, and two that touch the same place are applied one after the other). compile: the program with
// the files changed so far. Nothing is written.
[[nodiscard]] FixedProgram fixProgram(const std::function<Compilation(const ChangedFiles&)>& compile,
                                      const FixOptions& options = {});

} // namespace compiler
} // namespace core
} // namespace ikizama
