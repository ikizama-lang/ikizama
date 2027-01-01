#include <ikizama/project/builder.h>

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/json.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/sha256.h>
#include <ikizama/core/common/version.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <exception>
#include <fstream>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <tuple>
#include <utility>

namespace common = ::ikizama::core::common;
namespace compiler = ::ikizama::core::compiler;
namespace driver = ::ikizama::core::driver;
namespace json = ::ikizama::core::common::json;
namespace fs = std::filesystem;

using namespace ::ikizama::project;

namespace {

using Status = TargetResult::Status;

// The state of the builds, in the output folder: what each output was made from.
constexpr const char* STATE_FILE = "ikizama-build.json";
constexpr int STATE_VERSION = 1;
// The fingerprint of a file that is not there.
const std::string MISSING = "missing";

struct Record
{
    Target::Kind kind = Target::Kind::Library;
    // The compiler, the options and the declaration of the target.
    std::string settings;
    // The bytes of the output.
    std::string output;
    // The interface of a library, seen by the targets that use it.
    std::string interface;
    // The source files read, by path.
    std::map<std::string, std::string> files;
    // The interfaces of the libraries of the project it imported.
    std::map<std::string, std::string> libraries;
    // The files of the other compiled libraries it looked for.
    std::map<std::string, std::string> otherLibraries;
    std::string warnings;
};

struct State
{
    // By name.
    std::map<std::string, Record> targets;
    // T77b: the names of the files in the folder of the packages.
    std::set<std::string> packages;
};

// Whether a name of the state, which becomes the path of a file to remove (clean()), is only a name.
bool isPlainName(const std::string& name)
{
    return !name.empty() && name.find_first_of("/\\:") == std::string::npos && !name.starts_with('.');
}

std::string fingerprint(const std::vector<std::byte>& bytes)
{
    return common::sha256Hex(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

std::string fileFingerprint(const fs::path& path)
{
    try {
        return fingerprint(common::readBytecodeFile(path));
    } catch (const std::runtime_error&) {
        return MISSING;
    }
}

fs::path statePath(const fs::path& root)
{
    return root / OUTPUT_FOLDER / STATE_FILE;
}

fs::path outputPath(const fs::path& root, const std::string& name, Target::Kind kind)
{
    Target target;
    target.name = name;
    target.kind = kind;
    return root / driver::pathFromUtf8(Project::outputOf(target));
}

json::Value toJson(const std::map<std::string, std::string>& values)
{
    auto object = json::Value::makeObject();

    for (const auto& [key, value] : values) {
        object.set(key, value);
    }

    return object;
}

std::map<std::string, std::string> fromJson(const json::Value& value)
{
    std::map<std::string, std::string> values;

    for (const auto& [key, text] : value.asObject()) {
        values[key] = text.asString();
    }

    return values;
}

// Empty when there is none or it is not valid (everything is compiled again).
State readState(const fs::path& root)
{
    State state;

    try {
        const auto document = json::parse(driver::readTextFile(statePath(root)));

        if (document["version"].asInteger() != STATE_VERSION) {
            return {};
        }

        for (const auto& [name, target] : document["targets"].asObject()) {
            if (!isPlainName(name)) {
                continue;
            }

            Record record;
            record.kind = target["kind"].asString() == kindName(Target::Kind::Library) ? Target::Kind::Library
                                                                                       : Target::Kind::Executable;
            record.settings = target["settings"].asString();
            record.output = target["output"].asString();
            record.interface = target["interface"].asString();
            record.files = fromJson(target["files"]);
            record.libraries = fromJson(target["libraries"]);
            record.otherLibraries = fromJson(target["otherLibraries"]);
            record.warnings = target["warnings"].asString();
            state.targets[name] = std::move(record);
        }

        for (const auto& package : document["packages"].asArray()) {
            if (isPlainName(package.asString())) {
                state.packages.insert(package.asString());
            }
        }
    } catch (const std::runtime_error&) {
        return {};
    }

    return state;
}

// Only when it changes, and never half written: another build of the same project (the editor's, one in a terminal) can
// read it at any moment, and would compile everything again. A state that cannot be written has the same consequence and
// no other.
void writeState(const fs::path& root, const State& state)
{
    auto targets = json::Value::makeObject();
    auto packages = json::Value::makeArray();

    for (const auto& package : state.packages) {
        packages.push(package);
    }

    for (const auto& [name, record] : state.targets) {
        targets.set(name,
                    json::Value::makeObject({{"kind", kindName(record.kind)},
                                             {"settings", record.settings},
                                             {"output", record.output},
                                             {"interface", record.interface},
                                             {"files", toJson(record.files)},
                                             {"libraries", toJson(record.libraries)},
                                             {"otherLibraries", toJson(record.otherLibraries)},
                                             {"warnings", record.warnings}}));
    }

    const auto text =
        json::Value::makeObject(
            {{"version", STATE_VERSION}, {"targets", std::move(targets)}, {"packages", std::move(packages)}})
            .dump() +
        "\n";
    const auto path = statePath(root);

    try {
        if (driver::readTextFile(path) == text) {
            return;
        }
    } catch (const std::runtime_error&) {
        // There is none yet.
    }

    auto partial = path;
    partial += ".partial-" + std::to_string(std::random_device{}());
    std::ofstream out(partial, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    std::error_code error;

    if (out) {
        fs::rename(partial, path, error);
    }

    if (!out || error) {
        fs::remove(partial, error);
    }
}

// The modules read from the disk, with the fingerprint of the text that the compiler got.
class RecordingLoader : public compiler::ModuleLoader
{
public:
    [[nodiscard]] fs::path identify(const fs::path& path) const override
    {
        return m_files.identify(path);
    }

    [[nodiscard]] std::optional<std::string> read(const fs::path& path) const override
    {
        auto text = m_files.read(path);
        fingerprints[path] = text ? common::sha256Hex(*text) : MISSING;
        return text;
    }

    mutable std::map<fs::path, std::string> fingerprints;

private:
    compiler::FileModuleLoader m_files;
};

// The path of a source in the state and in the diagnostics: relative to the root when it is below it; T77b: also when it
// is beside it, for a project of this machine (above).
std::string shownPath(const fs::path& root, const fs::path& path, bool above)
{
    std::error_code error;
    const auto resolved = fs::weakly_canonical(root, error);
    const auto relative = path.lexically_relative(error ? root : resolved);
    const auto below = !relative.empty() && (above || *relative.begin() != "..");
    const auto text = (below ? relative : path).generic_u8string();
    return std::string(text.begin(), text.end());
}

// The build of one project.
class Builder
{
public:
    Builder(const Project& project, const Environment& environment, const BuildOptions& options)
        : m_project(project)
        , m_environment(environment)
        , m_options(options)
        , m_state(readState(project.root))
        , m_settings(commonSettings())
    {
    }

    int run(const std::vector<std::size_t>& targets, const std::function<void(const TargetResult&)>& onResult);

private:
    // What changes every output.
    [[nodiscard]] std::string commonSettings() const
    {
        std::string text = std::string(common::IKIZAMA_VERSION) + "\n" + std::to_string(common::BYTECODE_FORMAT_MAJOR) +
                           "." + std::to_string(common::BYTECODE_FORMAT_MINOR) + "\n" +
                           m_environment.nativesFingerprint + (m_options.debugInfo ? "\ndebug" : "\nno debug") +
                           (m_options.compilerOptions.warningsAsErrors ? "\n-W error" : "");

        for (const auto& code : m_options.compilerOptions.enabledWarnings) {
            text += "\n-W " + code;
        }

        for (const auto& code : m_options.compilerOptions.disabledWarnings) {
            text += "\n-A " + code;
        }

        return text;
    }

    [[nodiscard]] std::string settingsOf(const Target& target) const
    {
        auto text = m_settings + "\n" + kindName(target.kind) + "\n" + target.name + "\n" + target.version;

        // T77b: another version of a dependency is in another folder.
        if (target.dependency) {
            text += "\nroot " + driver::pathToUtf8(target.root);
        }

        for (const auto& source : target.sources) {
            text += "\nsource " + source;
        }

        for (const auto library : target.libraries) {
            text += "\nlibrary " + m_project.targets[library].name;
        }

        return common::sha256Hex(text);
    }

    // The file that a name of a library not of the project means now.
    [[nodiscard]] std::string otherLibrary(const std::string& name) const
    {
        for (const auto& directory : m_environment.libraryDirectories) {
            const auto path = directory / driver::pathFromUtf8(name + common::LIBRARY_EXTENSION);
            std::error_code error;

            if (fs::is_regular_file(path, error)) {
                return fileFingerprint(path);
            }
        }

        return MISSING;
    }

    // The record of a library of the project, already built.
    [[nodiscard]] std::string interfaceOf(const std::string& library)
    {
        const std::lock_guard lock(m_mutex);
        const auto it = m_state.targets.find(library);
        return it == m_state.targets.end() ? MISSING : it->second.interface;
    }

    [[nodiscard]] bool isUpToDate(const Target& target, const Record& record);
    [[nodiscard]] TargetResult make(std::size_t index);
    [[nodiscard]] TargetResult compile(std::size_t index);
    void work();

    const Project& m_project;
    const Environment& m_environment;
    const BuildOptions& m_options;
    // Protects everything below but m_settings.
    std::mutex m_mutex;
    std::condition_variable m_changed;
    State m_state;
    const std::string m_settings;
    // The targets to do, in order; the results by target.
    std::deque<std::size_t> m_waiting;
    std::map<std::size_t, TargetResult> m_results;
};

bool Builder::isUpToDate(const Target& target, const Record& record)
{
    if (record.kind != target.kind || record.settings != settingsOf(target) ||
        fileFingerprint(outputPath(m_project.root, target.name, target.kind)) != record.output) {
        return false;
    }

    const RecordingLoader loader;

    for (const auto& [file, expected] : record.files) {
        // An absolute path stays as it is.
        const auto path = m_project.root / driver::pathFromUtf8(file);

        std::ignore = loader.read(path);

        if (loader.fingerprints[path] != expected) {
            return false;
        }
    }

    for (const auto& [name, expected] : record.libraries) {
        if (interfaceOf(name) != expected) {
            return false;
        }
    }

    return std::all_of(record.otherLibraries.begin(), record.otherLibraries.end(), [&](const auto& library) {
        return otherLibrary(library.first) == library.second;
    });
}

TargetResult Builder::make(std::size_t index)
{
    const auto& target = m_project.targets[index];
    TargetResult result;
    result.target = index;

    if (target.kind == Target::Kind::Test) {
        return result;
    }

    std::optional<Record> record;

    {
        const std::lock_guard lock(m_mutex);

        if (const auto it = m_state.targets.find(target.name); it != m_state.targets.end()) {
            record = it->second;
        }
    }

    if (record && isUpToDate(target, *record)) {
        result.diagnostics = record->warnings;
        return result;
    }

    try {
        return compile(index);
    } catch (const std::exception& e) {
        result.status = Status::Failed;
        result.exitCode = driver::EXIT_INTERNAL_ERROR;
        result.diagnostics = "error: cannot compile `" + target.name + "`: " + e.what() + "\n";
        return result;
    }
}

TargetResult Builder::compile(std::size_t index)
{
    const auto& target = m_project.targets[index];
    const auto isLibrary = target.kind == Target::Kind::Library;
    // T77b: a project downloaded is not changed by who builds: its warnings are not shown nor errors.
    const auto remote = target.dependency && m_project.dependencies[*target.dependency].remote;
    const auto shown = [&](const fs::path& path) {
        return shownPath(m_project.root, path, target.dependency && !remote);
    };
    TargetResult result;
    result.target = index;
    const auto fail = [&](int exitCode, const std::string& message) {
        result.status = Status::Failed;
        result.exitCode = exitCode;
        result.diagnostics += message;
        return result;
    };

    const RecordingLoader loader;
    std::vector<compiler::CompilationOptions::LibraryFile> files;
    const auto mainPath = target.root / driver::pathFromUtf8(target.sources.front());

    for (const auto& source : target.sources) {
        const auto path = target.root / driver::pathFromUtf8(source);
        auto text = loader.read(loader.identify(path));

        if (!text) {
            return fail(driver::EXIT_NO_INPUT, "error: cannot read '" + source + "'\n");
        }

        // The other files of a library are named relative to the first one, as the modules are.
        files.push_back({driver::pathToUtf8(path.lexically_relative(mainPath.parent_path())), path, std::move(*text)});
    }

    const TargetLibraries libraries(m_project, index, m_environment);
    compiler::CompilationOptions options;
    options.compilerOptions = m_options.compilerOptions;
    options.compilerOptions.componentSources = m_options.debugInfo;

    if (remote) {
        options.compilerOptions.warningsAsErrors = false;
    }

    options.natives = m_environment.natives;
    options.libraries = &libraries;
    const auto mainText = std::move(files.front().text);
    files.erase(files.begin());
    options.libraryFiles = std::move(files);

    if (isLibrary) {
        options.libraryName = target.name;
    }

    const auto compilation = compiler::compileProgram(target.sources.front(), mainPath, mainText, loader, options);

    // The warnings kept in the state are shown again later, maybe not on a terminal.
    std::string plainWarnings;

    if (!compilation.diagnostics.diagnostics().empty() && !(remote && compilation.succeeded())) {
        // Every file with its path in the project.
        std::vector<common::SourceFile> shownFiles;
        shownFiles.reserve(compilation.sources.size());
        std::vector<const common::SourceFile*> sources;

        for (std::size_t i = 0; i < compilation.sources.size(); ++i) {
            const auto name = i < compilation.paths.size() ? shown(loader.identify(compilation.paths[i]))
                                                           : compilation.sources[i].name();
            sources.push_back(&shownFiles.emplace_back(name, compilation.sources[i].text()));
        }

        const auto render = [&](bool colors) {
            return common::DiagnosticRenderer(sources, common::DiagnosticRenderer::Options{colors})
                .render(compilation.diagnostics);
        };
        plainWarnings = render(false);
        result.diagnostics = m_options.colors ? render(true) : plainWarnings;
    }

    if (!compilation.succeeded()) {
        return fail(compilation.failedStage == compiler::Compilation::Stage::Internal ? driver::EXIT_INTERNAL_ERROR
                                                                                      : driver::EXIT_COMPILE_ERROR,
                    "");
    }

    Record record;
    record.kind = target.kind;
    record.settings = settingsOf(target);
    record.warnings = std::move(plainWarnings);

    for (const auto& [path, text] : loader.fingerprints) {
        record.files[shown(path)] = text;
    }

    for (const auto& [name, own] : libraries.loaded()) {
        if (own) {
            record.libraries[name] = interfaceOf(name);
        }
        else {
            record.otherLibraries[name] = otherLibrary(name);
        }
    }

    const auto output = outputPath(m_project.root, target.name, target.kind);
    // As ikizamac: a library names its files relative to its main one, a program its main file as it was given.
    common::BytecodeWriter::Options writer;
    writer.debugInfo = m_options.debugInfo;
    writer.sourceName = isLibrary ? driver::pathToUtf8(mainPath.filename()) : target.sources.front();

    for (std::size_t i = 1; i < compilation.sources.size(); ++i) {
        writer.otherSources.push_back(compilation.sources[i].name());
    }

    if (m_options.debugInfo) {
        const auto folder = mainPath.parent_path();
        const auto relative = folder.lexically_relative(output.parent_path());
        // T77b: on another drive of Windows there is no relative path.
        const auto root = (relative.empty() ? folder : relative).generic_u8string();
        writer.sourceRoot = std::string(root.begin(), root.end());
    }

    if (isLibrary) {
        writer.library = common::LibraryInfo{target.name, target.version};
        record.interface = common::interfaceFingerprint(*compilation.script, *writer.library);
    }

    const auto bytes = common::BytecodeWriter(writer).write(*compilation.script);
    record.output = fingerprint(bytes);

    try {
        std::error_code error;
        fs::create_directories(output.parent_path(), error);
        common::writeBytecodeFile(output, bytes);
    } catch (const std::runtime_error& e) {
        return fail(driver::EXIT_CANNOT_CREATE,
                    "error: cannot write '" + Project::outputOf(target) + "': " + e.what() + "\n");
    }

    const std::lock_guard lock(m_mutex);
    m_state.targets[target.name] = std::move(record);
    result.status = Status::Built;
    return result;
}

// A thread: takes the first target whose libraries are done, until there is none left.
void Builder::work()
{
    std::unique_lock lock(m_mutex);

    while (!m_waiting.empty()) {
        const auto ready = std::find_if(m_waiting.begin(), m_waiting.end(), [&](std::size_t target) {
            const auto& libraries = m_project.targets[target].libraries;
            return std::all_of(
                libraries.begin(), libraries.end(), [&](std::size_t library) { return m_results.contains(library); });
        });

        if (ready == m_waiting.end()) {
            m_changed.wait(lock);
            continue;
        }

        const auto index = *ready;
        m_waiting.erase(ready);
        const auto& libraries = m_project.targets[index].libraries;
        const auto failed = std::find_if(libraries.begin(), libraries.end(), [&](std::size_t library) {
            const auto status = m_results.at(library).status;
            return status == Status::Failed || status == Status::Skipped;
        });
        TargetResult result;

        if (failed != libraries.end()) {
            result.target = index;
            result.status = Status::Skipped;
        }
        else {
            lock.unlock();
            result = make(index);
            lock.lock();
        }

        m_results.emplace(index, std::move(result));
        m_changed.notify_all();
    }
}

int Builder::run(const std::vector<std::size_t>& targets, const std::function<void(const TargetResult&)>& onResult)
{
    std::set<std::size_t> needed(targets.begin(), targets.end());

    for (const auto target : targets) {
        const auto libraries = m_project.librariesOf(target);
        needed.insert(libraries.begin(), libraries.end());
    }

    m_waiting.assign(needed.begin(), needed.end());

    // The outputs of the targets that the project no longer has.
    for (auto it = m_state.targets.begin(); it != m_state.targets.end();) {
        const auto target = m_project.find(it->first);

        if (!target || m_project.targets[*target].kind != it->second.kind) {
            std::error_code ignored;
            fs::remove(outputPath(m_project.root, it->first, it->second.kind), ignored);
            it = m_state.targets.erase(it);
        }
        else {
            ++it;
        }
    }

    auto jobs = m_options.jobs != 0 ? m_options.jobs : std::max(1u, std::thread::hardware_concurrency());
    jobs = static_cast<unsigned>(std::min<std::size_t>(jobs, needed.size()));
    int exitCode = driver::EXIT_OK;

    {
        std::vector<common::platform::Thread> threads;

        for (unsigned i = 0; i < jobs; ++i) {
            threads.emplace_back([this] { work(); });
        }

        for (const auto target : needed) {
            std::unique_lock lock(m_mutex);
            m_changed.wait(lock, [&] { return m_results.contains(target); });
            // The results are never changed nor moved.
            const auto& result = m_results.at(target);
            lock.unlock();

            if (exitCode == driver::EXIT_OK) {
                exitCode = result.exitCode;
            }

            onResult(result);
        }
    }

    std::error_code error;

    if (fs::is_directory(m_project.root / OUTPUT_FOLDER, error)) {
        writeState(m_project.root, m_state);
    }

    return exitCode;
}

} // namespace

common::LibraryLoadError ikizama::project::notUsed(const Project& project,
                                                   std::size_t target,
                                                   const std::string& library)
{
    return common::LibraryLoadError("`" + library + "` is a library of the project that `" +
                                    project.targets[target].name +
                                    "` does not use: add it to its `libraries` in the project file");
}

std::string ikizama::project::describeLibraries(const Project& project, std::size_t target)
{
    std::string names;

    for (const auto library : project.librariesOf(target)) {
        names += (names.empty() ? "`" : ", `") + project.targets[library].name + "`";
    }

    return "`" + project.targets[target].name + "` uses " + (names.empty() ? "no library" : names) + " of the project";
}

TargetLibraries::TargetLibraries(const Project& project, std::size_t target, const Environment& environment)
    : m_project(project)
    , m_target(target)
    , m_used(project.librariesOf(target))
    , m_own({project.root / OUTPUT_FOLDER / "lib"}, environment.natives)
    , m_directories(environment.libraryDirectories)
    , m_others(environment.libraries ? environment.libraries(m_directories)
                                     : std::make_unique<common::FileLibraryLoader>(m_directories, environment.natives))
{
}

std::shared_ptr<const common::BytecodeReader::Program> TargetLibraries::load(const std::string& name) const
{
    const auto library = m_project.find(name);
    const auto own = library && m_project.targets[*library].kind == Target::Kind::Library;

    {
        const std::lock_guard lock(m_mutex);
        m_names[name] = own;
    }

    if (!own) {
        return m_others->load(name);
    }

    if (std::find(m_used.begin(), m_used.end(), *library) == m_used.end()) {
        throw notUsed(m_project, m_target, name);
    }

    return m_own.load(name);
}

fs::path TargetLibraries::find(const std::string& name) const
{
    const auto file = driver::pathFromUtf8(name + common::LIBRARY_EXTENSION);
    const auto library = m_project.find(name);

    if (library && m_project.targets[*library].kind == Target::Kind::Library) {
        return m_project.root / OUTPUT_FOLDER / "lib" / file;
    }

    for (const auto& directory : m_directories) {
        std::error_code error;

        if (fs::is_regular_file(directory / file, error)) {
            return directory / file;
        }
    }

    return {};
}

std::string TargetLibraries::describe() const
{
    return describeLibraries(m_project, m_target);
}

std::map<std::string, bool> TargetLibraries::loaded() const
{
    const std::lock_guard lock(m_mutex);
    return m_names;
}

int ikizama::project::build(const Project& project,
                            const std::vector<std::size_t>& targets,
                            const Environment& environment,
                            const BuildOptions& options,
                            const std::function<void(const TargetResult&)>& onResult)
{
    return Builder(project, environment, options).run(targets, onResult);
}

void ikizama::project::recordPackage(const fs::path& root, const std::string& file)
{
    auto state = readState(root);
    state.packages.insert(file);
    writeState(root, state);
}

std::vector<std::string> ikizama::project::clean(const fs::path& root)
{
    std::vector<std::string> removed;
    const auto remove = [&](const fs::path& path) {
        std::error_code error;

        if (fs::remove(path, error)) {
            const auto shown = path.lexically_relative(root).generic_u8string();
            removed.emplace_back(shown.begin(), shown.end());
        }
        else if (error) {
            throw std::runtime_error("cannot remove '" + driver::pathToUtf8(path) + "': " + error.message());
        }
    };

    const auto state = readState(root);

    for (const auto& [name, record] : state.targets) {
        remove(outputPath(root, name, record.kind));
    }

    for (const auto& package : state.packages) {
        remove(root / OUTPUT_FOLDER / PACKAGE_FOLDER / driver::pathFromUtf8(package));
    }

    remove(statePath(root));

    for (const auto& folder : {root / OUTPUT_FOLDER / "lib",
                               root / OUTPUT_FOLDER / "bin",
                               root / OUTPUT_FOLDER / PACKAGE_FOLDER,
                               root / OUTPUT_FOLDER}) {
        std::error_code error;

        // Only when it is empty.
        if (fs::is_directory(folder, error) && fs::is_empty(folder, error)) {
            fs::remove(folder, error);
        }
    }

    return removed;
}
