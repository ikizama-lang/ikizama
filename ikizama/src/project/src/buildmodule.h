#pragma once

// T77: the native module `build` of the project files (docs/projects.md).

#include <ikizama/project/project.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace project {

class Dependencies;

// The data of a `build::Target`: a value that never changes, so a target can only use the libraries declared before it
// and a cycle cannot be written.
struct TargetData
{
    Target target;
    std::vector<std::shared_ptr<TargetData>> libraries;
};

// What a project file declares while it is evaluated.
struct Evaluation
{
    std::filesystem::path root;
    // T77b: the name of its project file in the diagnostics; for a project downloaded, the folder it cannot leave.
    std::string file;
    std::filesystem::path gitRoot;
    // T77b: the projects it uses.
    Dependencies* dependencies = nullptr;
    // T77b: the rendered errors of the project files of its dependencies.
    std::string dependencyErrors;
    // Set by build::project(), with the data of its targets.
    std::optional<Project> project;
    std::vector<std::shared_ptr<TargetData>> targets;
};

// Adds the module to a registry; the evaluation must outlive it.
void addBuildModule(embed::NativeRegistry& registry, Evaluation& evaluation);

// T77b: runs a project file; the result is evaluation.project. The error of the evaluation, if any.
[[nodiscard]] std::optional<embed::Error> evaluate(const std::filesystem::path& file,
                                                   Evaluation& evaluation,
                                                   const LoadOptions& options);

} // namespace project
} // namespace ikizama
