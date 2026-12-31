#include <ikizama/project/project.h>

#include "buildmodule.h"
#include "dependencies.h"

#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/testing/testreport.h>

#include <algorithm>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace common = ::ikizama::core::common;
namespace compiler = ::ikizama::core::compiler;
namespace driver = ::ikizama::core::driver;
namespace fs = std::filesystem;

using namespace ::ikizama::project;

namespace {

// A project file declares some targets: these are far away, and stop an endless loop at once.
constexpr std::uint64_t STEP_LIMIT = 20'000'000;
constexpr std::size_t MEMORY_LIMIT = std::size_t{256} * 1024 * 1024;

void addProjectModules(common::NativeRegistry& natives, Evaluation& evaluation)
{
    ::ikizama::core::stdlib::addStandardLibrary(natives, {"math", "strings"});
    addBuildModule(natives, evaluation);
}

} // namespace

const char* ikizama::project::kindName(Target::Kind kind)
{
    switch (kind) {
        case Target::Kind::Library:
            return "library";
        case Target::Kind::Executable:
            return "executable";
        case Target::Kind::Test:
            break;
    }

    return "test";
}

std::optional<std::size_t> Project::find(const std::string& target) const
{
    for (std::size_t i = 0; i < targets.size(); ++i) {
        if (targets[i].name == target) {
            return i;
        }
    }

    return std::nullopt;
}

std::vector<std::size_t> Project::librariesOf(std::size_t target) const
{
    std::vector<bool> used(targets.size(), false);

    for (const auto library : targets.at(target).libraries) {
        used[library] = true;
    }

    // A library comes after the ones it uses.
    for (auto i = target; i-- > 0;) {
        if (used[i]) {
            for (const auto library : targets[i].libraries) {
                used[library] = true;
            }
        }
    }

    std::vector<std::size_t> result;

    for (std::size_t i = 0; i < target; ++i) {
        if (used[i]) {
            result.push_back(i);
        }
    }

    return result;
}

std::string Project::outputOf(const Target& target)
{
    switch (target.kind) {
        case Target::Kind::Library:
            return std::string(OUTPUT_FOLDER) + "/lib/" + target.name + common::LIBRARY_EXTENSION;
        case Target::Kind::Executable:
            return std::string(OUTPUT_FOLDER) + "/bin/" + target.name + ".ikb";
        case Target::Kind::Test:
            break;
    }

    return {};
}

const common::NativeRegistry& ikizama::project::projectFileNatives()
{
    static const auto natives = [] {
        static Evaluation evaluation;
        auto registry = std::make_unique<common::NativeRegistry>();
        addProjectModules(*registry, evaluation);
        return registry;
    }();
    return *natives;
}

fs::path ikizama::project::findProjectFile(const fs::path& folder)
{
    std::error_code error;
    auto current = fs::absolute(folder, error).lexically_normal();

    while (!error && !current.empty()) {
        const auto file = current / PROJECT_FILE;
        std::error_code ignored;

        if (fs::is_regular_file(file, ignored)) {
            return file;
        }

        const auto parent = current.parent_path();

        if (parent == current) {
            break;
        }

        current = parent;
    }

    return {};
}

std::optional<ikizama::embed::Error> ikizama::project::evaluate(const fs::path& file,
                                                                Evaluation& evaluation,
                                                                const LoadOptions& options)
{
    const auto colors = options.colors;
    const compiler::FileModuleLoader files;
    // T77c.
    const compiler::ModuleLoader& loader = options.loader ? *options.loader : files;
    const auto& name = evaluation.file;
    std::string source;

    try {
        // T77c: a file that the loader cannot read has the error of the disk.
        auto text = options.loader ? options.loader->read(file) : std::nullopt;
        source = text ? std::move(*text) : driver::readTextFile(file);
    } catch (const std::runtime_error& e) {
        embed::Error error;
        error.message = "cannot read '" + driver::pathToUtf8(file) + "': " + e.what();
        error.text = "error: " + error.message + "\n";
        return error;
    }

    common::NativeRegistry natives;
    addProjectModules(natives, evaluation);

    embed::Options settings;
    settings.natives = &natives;
    settings.stepLimit = STEP_LIMIT;
    settings.memoryLimit = MEMORY_LIMIT;
    embed::Vm vm(settings);
    auto program = vm.compile(source, name, evaluation.root / file.filename(), loader);

    if (!program) {
        auto error = program.error();

        if (std::any_of(error.diagnostics.begin(), error.diagnostics.end(), [](const auto& diagnostic) {
                return diagnostic.code == "E0214";
            })) {
            error.text += "note: a project file can import only `build`, `math` and `strings`\n";
        }

        return error;
    }

    const testing::ProgramDiagnostics diagnostics(program.value(), colors);

    if (auto ran = vm.run(program.value()); !ran) {
        auto error = ran.error();
        // T77b: first the errors of the project files that it uses.
        error.text = evaluation.dependencyErrors + diagnostics.render(error);
        return error;
    }

    if (!evaluation.project) {
        auto diagnostic = common::Diagnostic::error("E0803", "`" + name + "` does not declare a project");
        diagnostic.help.push_back("call `build::project(name: \"...\", targets: [...]);` at the end of the file");
        embed::Error error;
        error.kind = embed::Error::Kind::Runtime;
        error.code = diagnostic.code;
        error.message = diagnostic.message;
        error.text = common::DiagnosticRenderer({&program.value().sources().front()},
                                                common::DiagnosticRenderer::Options{colors})
                         .render(diagnostic);
        error.diagnostics.push_back(std::move(diagnostic));
        return error;
    }

    evaluation.project->warnings = diagnostics.warnings();

    for (const auto& path : program.value().paths()) {
        std::error_code error;
        const auto relative = path.lexically_relative(fs::weakly_canonical(evaluation.root, error)).generic_u8string();
        evaluation.project->projectFiles.emplace_back(relative.begin(), relative.end());
    }

    return std::nullopt;
}

ikizama::embed::Result<Project> ikizama::project::loadProject(const fs::path& file, const LoadOptions& options)
{
    const auto root = driver::programDirectory(file);
    Dependencies dependencies(root, options);

    for (;;) {
        Evaluation evaluation;
        evaluation.root = root;
        evaluation.file = driver::pathToUtf8(file.filename());
        evaluation.dependencies = &dependencies;
        auto error = evaluate(file, evaluation, options);

        // T77b: another version of a dependency was chosen.
        if (dependencies.takeRestart()) {
            continue;
        }

        if (error) {
            return std::move(*error);
        }

        evaluation.project->dependencies = dependencies.dependencies();
        evaluation.project->lock = dependencies.locked();
        return std::move(*evaluation.project);
    }
}
