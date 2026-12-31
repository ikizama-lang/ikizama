#pragma once

#include <ikizama/core/compiler/pipeline.h>

#include <filesystem>
#include <string>

// T66: `ikizamac --fix`, `ikizama-dev run --fix`: a program compiled with the fixes of its diagnostics applied to its files.
struct FixRequest
{
    // As for compiler::compileProgram().
    const std::string& name;
    const std::filesystem::path& path;
    const std::string& text;
    const ikizama::core::compiler::ModuleLoader& files;
    const ikizama::core::compiler::CompilationOptions& options;
    // Also the fixes to review.
    bool unsafe = false;
};

struct FixOutcome
{
    // Of the files as they are now.
    ikizama::core::compiler::Compilation compilation;
    // False when a file could not be written (already reported).
    bool written = true;
};

// The files changed are written, and named on stderr.
[[nodiscard]] FixOutcome fixProgramFiles(const FixRequest& request, bool colors);
