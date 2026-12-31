#include <ikizama/project/package.h>

#include "archive.h"
#include "dlls.h"

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/driver/packagedprogram.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <system_error>
#include <tuple>
#include <utility>

namespace common = ::ikizama::core::common;
namespace compiler = ::ikizama::core::compiler;
namespace driver = ::ikizama::core::driver;
namespace platform = ::ikizama::core::common::platform;
namespace fs = std::filesystem;

using namespace ::ikizama::project;

namespace {

std::vector<std::byte> read(const fs::path& path, const std::string& shown)
{
    try {
        return common::readBytecodeFile(path);
    } catch (const std::runtime_error& e) {
        throw PackageError(driver::EXIT_NO_INPUT, "cannot read '" + shown + "': " + e.what());
    }
}

// A name or a version, written freely in the project file, as a part of the name of a file.
std::string fileName(const std::string& text)
{
    std::string name;

    for (const auto c : text) {
        const auto valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                           c == '-' || c == '+' || static_cast<unsigned char>(c) >= 0x80 || (c == '.' && !name.empty());
        name += valid ? c : '-';
    }

    // The name of a folder of Windows does not end with a dot.
    for (auto it = name.rbegin(); it != name.rend() && *it == '.'; ++it) {
        *it = '-';
    }

    return name;
}

// The files that every package has: the ones the project declares, and at its root the license and the like.
std::set<std::string> commonFiles(const Project& project)
{
    std::set<std::string> files(project.files.begin(), project.files.end());
    std::error_code error;

    for (fs::directory_iterator it(project.root, error), end; !error && it != end; it.increment(error)) {
        const auto name = driver::pathToUtf8(it->path().filename());
        std::error_code ignored;

        for (const auto* start : {"README", "LICENSE", "NOTICE"}) {
            if (name.starts_with(start) && it->is_regular_file(ignored)) {
                files.insert(name);
            }
        }
    }

    return files;
}

std::string write(const Project& project, const std::string& name, std::vector<ArchiveFile> files)
{
    // Everything in one folder.
    for (auto& file : files) {
        file.path = name + "/" + file.path;
    }

    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
    const auto file = name + (platform::WINDOWS_PATHS ? ".zip" : ".tar.gz");
    const auto shown = std::string(OUTPUT_FOLDER) + "/" + PACKAGE_FOLDER + "/" + file;
    const auto path = project.root / driver::pathFromUtf8(shown);

    try {
        const auto bytes = platform::WINDOWS_PATHS ? zip(files) : tarGz(files);
        std::error_code error;
        fs::create_directories(path.parent_path(), error);
        common::writeBytecodeFile(path, bytes);
    } catch (const std::runtime_error& e) {
        throw PackageError(driver::EXIT_CANNOT_CREATE, "cannot write '" + shown + "': " + e.what());
    }

    recordPackage(project.root, file);
    return shown;
}

// The VM, checked: another version would refuse the program, or be another program.
fs::path findRuntime(const Project& project, const fs::path& given)
{
    std::error_code error;
    const auto path = given.empty() ? platform::executablePath().parent_path() /
                                          (std::string("ikizama") + platform::EXECUTABLE_EXTENSION)
                                    : fs::absolute(given, error);
    const auto shown = driver::pathToUtf8(path);

    if (!fs::is_regular_file(path, error)) {
        throw PackageError(driver::EXIT_NO_INPUT,
                           "no virtual machine '" + shown + "': --runtime tells where the executable `ikizama` is");
    }

    const auto folder = project.root / OUTPUT_FOLDER / PACKAGE_FOLDER;
    fs::create_directories(folder, error);
    const auto output = folder / ".version";
    const auto errors = folder / ".errors";
    const auto code = platform::runProcess({shown, "--version"}, output, errors);
    std::string text;

    if (code == 0) {
        try {
            text = driver::readTextFile(output);
        } catch (const std::runtime_error&) {
            text.clear();
        }
    }

    fs::remove(output, error);
    fs::remove(errors, error);
    const auto expected = driver::versionText("ikizama");

    if (text.substr(0, text.find_first_of("\r\n")) != expected) {
        throw PackageError(driver::EXIT_NO_INPUT,
                           "'" + shown + "' is not the virtual machine of this version: " + expected);
    }

    return path;
}

// Relative to the root, with `/`; empty outside it.
std::string inside(const fs::path& root, const fs::path& path)
{
    const auto relative = path.lexically_relative(root);

    if (relative.empty() || *relative.begin() == "..") {
        return {};
    }

    const auto text = relative.generic_u8string();
    return std::string(text.begin(), text.end());
}

// Remembers the files that the compiler reads.
class FilesLoader : public compiler::ModuleLoader
{
public:
    [[nodiscard]] fs::path identify(const fs::path& path) const override
    {
        return m_files.identify(path);
    }

    [[nodiscard]] std::optional<std::string> read(const fs::path& path) const override
    {
        found.insert(path);
        return m_files.read(path);
    }

    mutable std::set<fs::path> found;

private:
    compiler::FileModuleLoader m_files;
};

// The files of a project that its project file and its targets need, by path in the package.
void addSources(const Project& project,
                const fs::path& top,
                const Environment& environment,
                const LoadOptions& options,
                std::set<fs::path>& done,
                std::set<std::string>& files)
{
    std::error_code error;
    const auto root = fs::weakly_canonical(project.root, error);

    if (!done.insert(root).second) {
        return;
    }

    const auto add = [&](const fs::path& path) {
        const auto name = inside(top, path);

        if (inside(root, path).empty()) {
            throw PackageError(driver::EXIT_COMPILE_ERROR,
                               "the project uses the file '" + driver::pathToUtf8(path) +
                                   "', which is outside its folder: a package cannot have it");
        }

        files.insert(name);
    };

    for (const auto& file : project.projectFiles) {
        add((root / driver::pathFromUtf8(file)).lexically_normal());
    }

    for (const auto& file : commonFiles(project)) {
        add(root / driver::pathFromUtf8(file));
    }

    if (fs::is_regular_file(lockPath(root), error)) {
        add(lockPath(root));
    }

    const FilesLoader loader;

    for (const auto& target : project.targets) {
        if (target.dependency) {
            continue;
        }

        for (const auto& source : target.sources) {
            const auto path = loader.identify(root / driver::pathFromUtf8(source));

            if (const auto text = loader.read(path)) {
                // Only to find what it imports: without the libraries it has errors, which do not matter.
                compiler::CompilationOptions compilation;
                compilation.natives = environment.natives;
                std::ignore = compiler::compileProgram(source, path, *text, loader, compilation);
            }
        }
    }

    for (const auto& path : loader.found) {
        add(path);
    }

    for (const auto& dependency : project.dependencies) {
        if (!dependency.url.empty() || dependency.remote) {
            continue;
        }

        if (inside(root, dependency.root).empty()) {
            // One that a dependency uses is told by it.
            throw PackageError(
                driver::EXIT_COMPILE_ERROR,
                "the project uses the project '" + dependency.source +
                    "', which is outside its folder: a package can only use the projects inside it and the "
                    "ones of `build::git()`");
        }

        const auto loaded = loadProject(dependency.root / PROJECT_FILE, options);

        if (!loaded) {
            throw PackageError(driver::EXIT_COMPILE_ERROR, loaded.error().message);
        }

        addSources(loaded.value(), top, environment, options, done, files);
    }
}

} // namespace

std::string ikizama::project::packageExecutable(const Project& project,
                                                std::size_t index,
                                                const Environment& environment,
                                                const PackageOptions& options)
{
    const auto& target = project.targets.at(index);
    const auto output = Project::outputOf(target);
    driver::PackagedProgram packaged;
    packaged.name = target.name;
    packaged.version = project.version;
    packaged.permissions = options.permissions;
    packaged.program = read(project.root / driver::pathFromUtf8(output), output);

    // The VM of the package has only the standard library.
    const common::BytecodeReader reader(&core::stdlib::standardLibrary());
    const TargetLibraries libraries(project, index, environment);
    std::vector<std::pair<std::string, std::vector<std::byte>>> waiting{{output, packaged.program}};

    while (!waiting.empty()) {
        const auto [name, bytes] = std::move(waiting.back());
        waiting.pop_back();

        try {
            const auto program = reader.read(bytes);

            for (const auto& library : program.script->imports().libraries) {
                if (packaged.libraries.contains(library.name)) {
                    continue;
                }

                const auto file = libraries.find(library.name);

                if (file.empty()) {
                    throw PackageError(driver::EXIT_LINK_ERROR, "the library `" + library.name + "` was not found");
                }

                packaged.libraries[library.name] = read(file, driver::pathToUtf8(file));
                waiting.emplace_back(library.name, packaged.libraries[library.name]);
            }
        } catch (const common::BytecodeFormatException& e) {
            throw PackageError(driver::EXIT_INVALID_BYTECODE,
                               "'" + name + "' cannot run in the virtual machine `ikizama`: " + e.what());
        }
    }

    const auto runtime = findRuntime(project, options.runtime);
    const auto runtimeBytes = read(runtime, driver::pathToUtf8(runtime));
    std::vector<ArchiveFile> files;

    try {
        files.push_back(
            {target.name + platform::EXECUTABLE_EXTENSION, driver::packProgram(runtimeBytes, packaged), true});
    } catch (const std::runtime_error& e) {
        throw PackageError(driver::EXIT_NO_INPUT, "cannot use '" + driver::pathToUtf8(runtime) + "': " + e.what());
    }

    if (platform::WINDOWS_PATHS) {
        // The libraries of the VM (ICU) are DLLs beside it, with those of the other tools.
        std::map<std::string, std::vector<std::byte>> libraries;
        std::error_code error;

        for (fs::directory_iterator it(runtime.parent_path(), error), end; !error && it != end; it.increment(error)) {
            if (it->path().extension() == ".dll") {
                libraries[driver::pathToUtf8(it->path().filename())] = read(it->path(), driver::pathToUtf8(it->path()));
            }
        }

        for (const auto& name : neededDlls(runtimeBytes, libraries)) {
            files.push_back({name, std::move(libraries.at(name)), false});
        }
    }

    // The licenses of the VM and of its libraries go with every copy; there are none beside a VM that is not installed.
    const auto licenses = runtime.parent_path().parent_path() / "share" / "ikizama" / "licenses";
    std::error_code error;

    for (fs::recursive_directory_iterator it(licenses, error), end; !error && it != end; it.increment(error)) {
        if (std::error_code ignored; it->is_regular_file(ignored)) {
            files.push_back(
                {"licenses/" + inside(licenses, it->path()), read(it->path(), driver::pathToUtf8(it->path())), false});
        }
    }

    for (const auto& file : commonFiles(project)) {
        files.push_back({file, read(project.root / driver::pathFromUtf8(file), file), false});
    }

    return write(project,
                 fileName(target.name) + "-" + fileName(project.version) + "-" + platform::PLATFORM_NAME + "-" +
                     platform::ARCHITECTURE_NAME,
                 std::move(files));
}

std::string ikizama::project::packageSources(const Project& project,
                                             const Environment& environment,
                                             const LoadOptions& options)
{
    std::error_code error;
    const auto root = fs::weakly_canonical(project.root, error);
    std::set<fs::path> done;
    std::set<std::string> names;
    addSources(project, root, environment, options, done, names);
    std::vector<ArchiveFile> files;

    for (const auto& name : names) {
        files.push_back({name, read(root / driver::pathFromUtf8(name), name), false});
    }

    return write(project, fileName(project.name) + "-" + fileName(project.version), std::move(files));
}
