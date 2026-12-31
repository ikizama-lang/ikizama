#include "module/libraries.h"

#include <utility>

namespace ikizama::gui {

GuiLibraryLoader::GuiLibraryLoader(std::vector<std::filesystem::path> directories,
                                   const core::common::NativeRegistry* natives)
    : m_files(std::move(directories), natives)
    , m_embedded(natives)
{
    for (const EmbeddedLibrary& library : embeddedLibraries()) {
        m_embedded.add(std::string(library.name), {library.bytes.begin(), library.bytes.end()});
    }
}

std::shared_ptr<const core::common::BytecodeReader::Program> GuiLibraryLoader::load(const std::string& name) const
{
    if (auto found = m_files.load(name)) {
        return found;
    }

    return m_embedded.load(name);
}

} // namespace ikizama::gui
