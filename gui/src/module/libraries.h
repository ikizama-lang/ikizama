#pragma once

// U20: the compiled libraries that come with the GUI (the controls, gui/lib: `import controls;`), embedded in the
// programs that link the library, and how the programs of the applications find them: the files first, as `ikizama`
// does (the directory of the program, `--lib-path`, IKIZAMA_PATH, lib/ikizama of the installation), then the embedded
// ones, so that ikizama-gui alone has the controls and a program can be tried with other versions of them.
#include <ikizama/core/common/library.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

struct EmbeddedLibrary
{
    std::string_view name;
    // The bytes of its .ikl file.
    std::span<const std::byte> bytes;
};

// Written by the build (gui/lib/CMakeLists.txt).
[[nodiscard]] std::span<const EmbeddedLibrary> embeddedLibraries();

class GuiLibraryLoader final : public core::common::LibraryLoader
{
public:
    // natives: with the module ui; it must outlive the loader and the programs.
    GuiLibraryLoader(std::vector<std::filesystem::path> directories, const core::common::NativeRegistry* natives);

    [[nodiscard]] std::shared_ptr<const core::common::BytecodeReader::Program> load(
        const std::string& name) const override;
    [[nodiscard]] std::string describe() const override
    {
        return m_files.describe();
    }

private:
    core::common::FileLibraryLoader m_files;
    core::common::MemoryLibraryLoader m_embedded;
};

} // namespace ikizama::gui
