// libFuzzer target (T91, preset linux-clang-fuzz): the text of a `project.iki` (docs/projects.md). It gives a project or
// diagnostics, never a crash or a sanitizer report. Nothing is downloaded.

#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/project/project.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

using namespace ::ikizama;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    // An empty folder: the sources that a project names are not there.
    static const auto folder = [] {
        const auto path = std::filesystem::temp_directory_path() / "ikizama-project-fuzzer";
        std::filesystem::create_directories(path / "cache");
        return path;
    }();

    const auto file = folder / "project.iki";
    core::compiler::MemoryModuleLoader loader;
    loader.add(file, std::string(reinterpret_cast<const char*>(data), size));
    project::LoadOptions options;
    options.cache = folder / "cache";
    options.offline = true;
    options.loader = &loader;
    std::ignore = project::loadProject(file, options);
    return 0;
}
