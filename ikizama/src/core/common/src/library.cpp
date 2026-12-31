#include <ikizama/core/common/library.h>

#include <ikizama/core/common/sha256.h>

#include <algorithm>
#include <cctype>
#include <system_error>

using namespace ikizama::core::common;

bool ikizama::core::common::isLibraryName(const std::string& name)
{
    if (name.empty() || std::isdigit(static_cast<unsigned char>(name.front()))) {
        return false;
    }

    return std::all_of(name.begin(), name.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || static_cast<unsigned char>(c) >= 0x80;
    });
}

std::string ikizama::core::common::interfaceFingerprint(const Function& script, const LibraryInfo& library)
{
    // The .ikl file of a library with the same interface and without code. The slots are the ones of the library: the
    // programs are linked by name.
    Function stripped(Function::Type::Script, {}, Type(VariableType::None), 0);
    auto exports = script.exports();
    auto classes = script.classes();

    for (auto& e : exports) {
        e.slot = 0;
    }

    for (auto& c : classes) {
        c.classSlot = 0;

        for (auto& method : c.methods) {
            method.slot = 0;
        }
    }

    stripped.setExports(std::move(exports));
    stripped.setClasses(std::move(classes));
    stripped.setEnums(script.enums());
    stripped.hostTypes() = script.hostTypes();

    BytecodeWriter::Options options;
    options.debugInfo = false;
    options.library = library;
    const auto bytes = BytecodeWriter(options).write(stripped);
    return sha256Hex(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

std::shared_ptr<const BytecodeReader::Program> ikizama::core::common::readLibrary(std::span<const std::byte> bytes,
                                                                                  const std::string& expectedName,
                                                                                  const std::string& fileName,
                                                                                  const NativeRegistry* natives)
{
    BytecodeReader::Program program;

    try {
        program = BytecodeReader(natives).read(bytes);
    } catch (const BytecodeFormatException& e) {
        throw LibraryLoadError("`" + fileName + "` is not a valid library: " + e.what());
    }

    if (!program.library) {
        throw LibraryLoadError("`" + fileName + "` is a program, not a library");
    }

    if (program.library->name != expectedName) {
        throw LibraryLoadError("`" + fileName + "` is the library `" + program.library->name + "`, not `" +
                               expectedName + "`");
    }

    return std::make_shared<const BytecodeReader::Program>(std::move(program));
}

FileLibraryLoader::FileLibraryLoader(std::vector<std::filesystem::path> directories, const NativeRegistry* natives)
    : m_directories(std::move(directories))
    , m_natives(natives)
{
}

std::shared_ptr<const BytecodeReader::Program> FileLibraryLoader::load(const std::string& name) const
{
    const std::lock_guard lock(m_mutex);

    if (const auto it = m_loaded.find(name); it != m_loaded.end()) {
        return it->second;
    }

    const auto fileName = std::filesystem::path(std::u8string(name.begin(), name.end()) + u8".ikl");

    for (const auto& directory : m_directories) {
        const auto path = directory / fileName;
        std::error_code error;

        if (!std::filesystem::is_regular_file(path, error)) {
            continue;
        }

        const auto shownPath = path.generic_u8string();
        const std::string shown(shownPath.begin(), shownPath.end());
        std::vector<std::byte> bytes;

        try {
            bytes = readBytecodeFile(path);
        } catch (const std::runtime_error& e) {
            throw LibraryLoadError("cannot read `" + shown + "`: " + e.what());
        }

        auto library = readLibrary(bytes, name, shown, m_natives);

        // 4.18: a source root relative to the directory of the library becomes absolute.
        if (!library->sourceRoot.empty()) {
            const auto root =
                std::filesystem::path(std::u8string(library->sourceRoot.begin(), library->sourceRoot.end()));
            if (root.is_relative()) {
                auto resolved = std::make_shared<BytecodeReader::Program>(*library);
                std::error_code ignored;
                const auto absolute = std::filesystem::absolute(path.parent_path() / root, ignored).lexically_normal();
                const auto text = absolute.generic_u8string();
                resolved->sourceRoot = std::string(text.begin(), text.end());
                library = resolved;
            }
        }

        m_loaded.emplace(name, library);
        return library;
    }

    return nullptr;
}

std::string FileLibraryLoader::describe() const
{
    if (m_directories.empty()) {
        return "no library directories are set";
    }

    std::string text = "looked for `<name>.ikl` in ";

    for (std::size_t i = 0; i < m_directories.size(); ++i) {
        const auto directory = m_directories[i].generic_u8string();
        text += (i == 0 ? "`" : ", `") + std::string(directory.begin(), directory.end()) + "`";
    }

    return text;
}

void MemoryLibraryLoader::add(const std::string& name, std::vector<std::byte> bytes)
{
    const std::lock_guard lock(m_mutex);
    m_files[name] = std::move(bytes);
    m_loaded.erase(name);
}

std::shared_ptr<const BytecodeReader::Program> MemoryLibraryLoader::load(const std::string& name) const
{
    const std::lock_guard lock(m_mutex);

    if (const auto it = m_loaded.find(name); it != m_loaded.end()) {
        return it->second;
    }

    const auto file = m_files.find(name);

    if (file == m_files.end()) {
        return nullptr;
    }

    auto library = readLibrary(file->second, name, name + LIBRARY_EXTENSION, m_natives);
    m_loaded.emplace(name, library);
    return library;
}
