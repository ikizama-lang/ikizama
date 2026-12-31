#include <ikizama/project/sources.h>

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/driver/driver.h>

#include <algorithm>

namespace common = ::ikizama::core::common;
namespace compiler = ::ikizama::core::compiler;
namespace driver = ::ikizama::core::driver;
namespace fs = std::filesystem;

using namespace ::ikizama::project;

namespace {

// The modules of another loader, with the texts that the compiler got.
class RecordingLoader : public compiler::ModuleLoader
{
public:
    explicit RecordingLoader(const compiler::ModuleLoader& loader) : m_loader(loader)
    {
    }

    [[nodiscard]] fs::path identify(const fs::path& path) const override
    {
        return m_loader.identify(path);
    }

    [[nodiscard]] std::optional<std::string> read(const fs::path& path) const override
    {
        auto text = m_loader.read(path);
        texts[identify(path)] = text;
        return text;
    }

    mutable std::map<fs::path, std::optional<std::string>> texts;

private:
    const compiler::ModuleLoader& m_loader;
};

// `geometry/geometry.iki:3:5: undefined variable`, the path from the folder of the project.
std::string firstError(const compiler::Compilation& compilation, const fs::path& root)
{
    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        if (diagnostic.severity != common::Severity::Error) {
            continue;
        }

        if (!diagnostic.primary || !diagnostic.primary->span) {
            return diagnostic.message;
        }

        const auto& span = *diagnostic.primary->span;
        const auto& source = compilation.sources.at(static_cast<std::size_t>(span.fileId));
        const auto position = source.position(span.start);
        const auto path = compilation.paths.at(static_cast<std::size_t>(span.fileId)).lexically_relative(root);
        const auto text = path.generic_u8string();
        const auto shown =
            path.empty() || *path.begin() == ".." ? source.name() : std::string(text.begin(), text.end());
        return shown + ":" + std::to_string(position.line + 1) + ":" + std::to_string(position.column + 1) + ": " +
               diagnostic.message;
    }

    return "unknown error";
}

} // namespace

class SourceLibraries::Loader : public common::LibraryLoader
{
public:
    Loader(SourceLibraries& libraries, std::optional<std::size_t> target) : m_libraries(libraries), m_target(target)
    {
        if (target) {
            m_used = libraries.m_project.librariesOf(*target);
        }
    }

    [[nodiscard]] Program load(const std::string& name) const override
    {
        const auto& project = m_libraries.m_project;
        const auto library = project.find(name);

        if (!library || project.targets[*library].kind != Target::Kind::Library) {
            return m_libraries.m_others.load(name);
        }

        if (m_target && std::find(m_used.begin(), m_used.end(), *library) == m_used.end()) {
            throw notUsed(project, *m_target, name);
        }

        return m_libraries.load(*library);
    }

    [[nodiscard]] std::string describe() const override
    {
        return m_target ? describeLibraries(m_libraries.m_project, *m_target) : m_libraries.m_others.describe();
    }

private:
    SourceLibraries& m_libraries;
    std::optional<std::size_t> m_target;
    std::vector<std::size_t> m_used;
};

fs::path ikizama::project::sourcePath(const Target& target, std::size_t source)
{
    return target.root / driver::pathFromUtf8(target.sources.at(source));
}

SourceLibraries::SourceLibraries(const Project& project,
                                 const Environment& environment,
                                 const compiler::ModuleLoader& loader,
                                 compiler::ParseCache* cache)
    : m_project(project)
    , m_environment(environment)
    , m_loader(loader)
    , m_cache(cache)
    , m_others(environment.libraryDirectories, environment.natives)
{
}

SourceLibraries::~SourceLibraries() = default;

void SourceLibraries::refresh(const std::atomic<bool>* cancel)
{
    m_cancel = cancel;

    for (auto& [index, library] : m_libraries) {
        library.fresh = false;
    }
}

std::unique_ptr<common::LibraryLoader> SourceLibraries::forTarget(std::optional<std::size_t> target)
{
    return std::make_unique<Loader>(*this, target);
}

const compiler::Compilation* SourceLibraries::compilation(const std::string& name) const
{
    const auto target = m_project.find(name);
    const auto it = target ? m_libraries.find(*target) : m_libraries.end();
    return it == m_libraries.end() ? nullptr : it->second.compilation.get();
}

std::set<fs::path> SourceLibraries::files(const std::vector<std::size_t>& libraries) const
{
    std::set<fs::path> files;

    for (const auto index : libraries) {
        if (const auto it = m_libraries.find(index); it != m_libraries.end()) {
            for (const auto& [path, text] : it->second.texts) {
                files.insert(path);
            }
        }
    }

    return files;
}

SourceLibraries::Program SourceLibraries::load(std::size_t target)
{
    auto& library = m_libraries[target];

    if (!library.fresh) {
        // First the ones it uses: a new one compiles it again. One with errors gives none.
        std::vector<Program> uses;

        for (const auto used : m_project.librariesOf(target)) {
            try {
                uses.push_back(load(used));
            } catch (const common::LibraryLoadError&) {
                uses.push_back(nullptr);
            }
        }

        const auto unchanged = library.compilation && uses == library.uses &&
                               std::all_of(library.texts.begin(), library.texts.end(), [&](const auto& file) {
                                   return m_loader.read(file.first) == file.second;
                               });

        if (!unchanged) {
            compile(target, library, std::move(uses));
        }

        library.fresh = true;
    }

    if (!library.program) {
        throw common::LibraryLoadError("the library `" + m_project.targets[target].name +
                                       "` of the project has errors: " + library.problem);
    }

    return library.program;
}

void SourceLibraries::compile(std::size_t index, Library& library, std::vector<Program> uses)
{
    const auto& target = m_project.targets[index];
    const RecordingLoader loader(m_loader);
    const auto mainPath = sourcePath(target, 0);
    std::vector<compiler::CompilationOptions::LibraryFile> files;

    for (std::size_t i = 0; i < target.sources.size(); ++i) {
        const auto path = sourcePath(target, i);
        // A file that is gone leaves its place empty: the build says it.
        files.push_back({driver::pathToUtf8(path.lexically_relative(mainPath.parent_path())),
                         path,
                         loader.read(loader.identify(path)).value_or(std::string())});
    }

    const auto libraries = forTarget(index);
    compiler::CompilationOptions options;
    options.semanticModel = true;
    options.cache = m_cache;
    options.cancel = m_cancel;
    options.natives = m_environment.natives;
    options.libraries = libraries.get();
    options.libraryName = target.name;
    const auto main = std::move(files.front());
    files.erase(files.begin());
    options.libraryFiles = std::move(files);

    auto compilation = std::make_shared<compiler::Compilation>(
        compiler::compileProgram(main.name, mainPath, main.text, loader, options));
    std::string problem;
    Program program;

    if (compilation->succeeded()) {
        common::BytecodeWriter::Options writer;
        writer.sourceName = main.name;
        writer.library = common::LibraryInfo{target.name, target.version};

        for (std::size_t i = 1; i < compilation->sources.size(); ++i) {
            writer.otherSources.push_back(compilation->sources[i].name());
        }

        const auto bytes = common::BytecodeWriter(writer).write(*compilation->script);
        program = common::readLibrary(bytes, target.name, target.sources.front(), m_environment.natives);
    }
    else {
        problem = firstError(*compilation, m_project.root);
    }

    // Only now: a compilation that was cancelled changes nothing.
    library.compilation = std::move(compilation);
    library.texts = std::move(loader.texts);
    library.uses = std::move(uses);
    library.problem = std::move(problem);

    if (program) {
        library.program = std::move(program);
    }
}
