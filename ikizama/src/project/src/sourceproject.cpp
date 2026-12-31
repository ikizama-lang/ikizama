#include <ikizama/project/sourceproject.h>

#include <ikizama/core/driver/driver.h>

#include <stdexcept>

namespace compiler = ::ikizama::core::compiler;
namespace driver = ::ikizama::core::driver;

using namespace ::ikizama::project;
using ::ikizama::core::common::Span;
using SymbolKind = compiler::SemanticModel::SymbolInfo::Kind;

SourceProject::SourceProject(std::filesystem::path file,
                             Environment environment,
                             const compiler::ModuleLoader& loader,
                             compiler::ParseCache* cache)
    : m_file(std::move(file))
    , m_environment(std::move(environment))
    , m_loader(loader)
    , m_cache(cache)
    , m_files{m_file}
{
}

void SourceProject::evaluate()
{
    m_error.reset();
    LoadOptions options;
    // Reading a file never downloads anything.
    options.offline = true;
    options.loader = &m_loader;

    try {
        auto loaded = loadProject(m_file, options);

        if (loaded) {
            // What refers to the old project goes first.
            m_libraries.reset();
            m_project = std::make_unique<const Project>(std::move(loaded).value());
        }
        else {
            m_error = loaded.error();
        }
    } catch (const std::runtime_error& error) {
        // The lock file.
        m_error.emplace();
        m_error->message = error.what();
    }

    if (m_error) {
        return;
    }

    m_libraries = std::make_unique<SourceLibraries>(*m_project, m_environment, m_loader, m_cache);
    m_files = {m_file};
    m_sources.clear();

    for (const auto& file : m_project->projectFiles) {
        m_files.insert(m_loader.identify(m_project->root / driver::pathFromUtf8(file)));
    }

    for (const auto& dependency : m_project->dependencies) {
        m_files.insert(m_loader.identify(dependency.root / PROJECT_FILE));
    }

    for (std::size_t target = 0; target < m_project->targets.size(); ++target) {
        for (std::size_t source = 0; source < m_project->targets[target].sources.size(); ++source) {
            m_sources.emplace(m_loader.identify(sourcePath(m_project->targets[target], source)),
                              std::pair(target, source));
        }
    }
}

std::optional<std::pair<std::size_t, std::size_t>> SourceProject::sourceOf(const std::filesystem::path& file) const
{
    const auto it = m_sources.find(file);
    return it == m_sources.end() ? std::nullopt : std::optional(it->second);
}

SourceProject::Program SourceProject::programOf(const std::filesystem::path& file,
                                                std::string name,
                                                std::filesystem::path path,
                                                std::string text,
                                                compiler::CompilationOptions options,
                                                const std::atomic<bool>* cancel)
{
    Program program{std::move(name), std::move(path), std::move(text), std::move(options), 0, nullptr, {}};
    const auto& targets = m_project->targets;
    const auto source = sourceOf(file);
    const auto target = source ? std::optional(source->first) : std::nullopt;
    m_libraries->refresh(cancel);
    program.libraries = m_libraries->forTarget(target);
    program.options.libraries = program.libraries.get();

    if (target) {
        program.used = m_project->librariesOf(*target);
    }
    else {
        for (std::size_t i = 0; i < targets.size(); ++i) {
            if (targets[i].kind == Target::Kind::Library) {
                program.used.push_back(i);
            }
        }
    }

    if (!target || targets[*target].kind != Target::Kind::Library) {
        return program;
    }

    // All the files of the library are one module, whichever of them is asked for.
    const auto& library = targets[*target];
    const auto folder = sourcePath(library, 0).parent_path();
    std::vector<compiler::CompilationOptions::LibraryFile> files;

    for (std::size_t i = 0; i < library.sources.size(); ++i) {
        const auto other = sourcePath(library, i);
        files.push_back({driver::pathToUtf8(other.lexically_relative(folder)),
                         other,
                         i == source->second ? program.text : m_loader.read(other).value_or(std::string())});
    }

    program.name = files.front().name;
    program.path = files.front().path;
    program.text = std::move(files.front().text);
    files.erase(files.begin());
    program.options.libraryFiles = std::move(files);
    program.options.libraryName = library.name;
    program.file = static_cast<std::int32_t>(source->second);
    return program;
}

std::optional<SourceProject::Declaration> SourceProject::declarationOf(
    const compiler::SemanticModel::SymbolInfo& symbol) const
{
    const auto name = symbol.kind == SymbolKind::Library ? symbol.qualifiedName : symbol.library;
    const auto* compilation = m_libraries ? m_libraries->compilation(name) : nullptr;

    if (!compilation || !compilation->model) {
        return std::nullopt;
    }

    if (symbol.kind == SymbolKind::Library) {
        // The library is its first file.
        return Declaration{compilation, Span{0, 0, 0}};
    }

    // The same name without the one of the library, declared in its files (not in the modules that they import).
    const auto prefix = name + "::";
    const auto wanted =
        symbol.qualifiedName.starts_with(prefix) ? symbol.qualifiedName.substr(prefix.size()) : symbol.qualifiedName;

    for (const auto& candidate : compilation->model->symbols()) {
        if (candidate.declaration && candidate.library.empty() && candidate.qualifiedName == wanted) {
            return Declaration{compilation, *candidate.declaration};
        }
    }

    return std::nullopt;
}
