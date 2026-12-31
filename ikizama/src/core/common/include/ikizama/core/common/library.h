#pragma once

#include <ikizama/core/common/bytecode.h>

#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

class NativeRegistry;

// T28: the file extension of the compiled libraries.
inline constexpr const char* LIBRARY_EXTENSION = ".ikl";

// T28: a valid name of a library: an identifier (letters, digits, `_`, not a digit first).
[[nodiscard]] bool isLibraryName(const std::string& name);

// A library that exists but cannot be used: the file cannot be read, is not a valid .ikl file, or is another library.
// The message names the file.
class LibraryLoadError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// T28: where the compiled libraries come from, by name: the compiler reads their interface (exports and classes),
// the VM links them to the programs. A loaded library is read once and shared.
class LibraryLoader
{
public:
    virtual ~LibraryLoader() = default;

    // The library with this name; nullptr when there is none. Throws LibraryLoadError for a file that is not a valid
    // library with this name.
    [[nodiscard]] virtual std::shared_ptr<const BytecodeReader::Program> load(const std::string& name) const = 0;

    // Where the libraries are looked for, for the messages ("looked in ..."); empty when there is nothing to say.
    [[nodiscard]] virtual std::string describe() const
    {
        return {};
    }
};

// Libraries read from .ikl files: `<directory>/<name>.ikl`, the directories in order (the first one that has the file
// wins). Thread-safe.
class FileLibraryLoader : public LibraryLoader
{
public:
    // natives: where the native functions that the libraries use are found (nullptr: the standard library is not
    // known here, so the caller must pass it); must outlive the loader and the programs.
    FileLibraryLoader(std::vector<std::filesystem::path> directories, const NativeRegistry* natives);

    [[nodiscard]] std::shared_ptr<const BytecodeReader::Program> load(const std::string& name) const override;
    [[nodiscard]] std::string describe() const override;

    [[nodiscard]] const std::vector<std::filesystem::path>& directories() const
    {
        return m_directories;
    }

private:
    std::vector<std::filesystem::path> m_directories;
    const NativeRegistry* m_natives;
    mutable std::mutex m_mutex;
    mutable std::map<std::string, std::shared_ptr<const BytecodeReader::Program>> m_loaded;
};

// Libraries in memory (tests, applications that keep their libraries elsewhere, e.g. in an archive). Thread-safe.
class MemoryLibraryLoader : public LibraryLoader
{
public:
    explicit MemoryLibraryLoader(const NativeRegistry* natives) : m_natives(natives)
    {
    }

    // The bytes of a .ikl file; read (and checked) when the library is first loaded.
    void add(const std::string& name, std::vector<std::byte> bytes);

    [[nodiscard]] std::shared_ptr<const BytecodeReader::Program> load(const std::string& name) const override;

private:
    const NativeRegistry* m_natives;
    mutable std::mutex m_mutex;
    std::map<std::string, std::vector<std::byte>> m_files;
    mutable std::map<std::string, std::shared_ptr<const BytecodeReader::Program>> m_loaded;
};

// T77: the fingerprint (hexadecimal) of the interface of a compiled library, what the compiler reads of it when a program
// imports it: its version, its exports, its classes and enums, not the bodies of its functions, their slots nor the
// documentation. A program compiled with a library does not need to be compiled again while it stays the same.
[[nodiscard]] std::string interfaceFingerprint(const Function& script, const LibraryInfo& library);

// Reads the bytes of a library: a valid .ikl file whose name is the expected one. Throws LibraryLoadError, with
// fileName in the message.
[[nodiscard]] std::shared_ptr<const BytecodeReader::Program> readLibrary(std::span<const std::byte> bytes,
                                                                         const std::string& expectedName,
                                                                         const std::string& fileName,
                                                                         const NativeRegistry* natives);

} // namespace common
} // namespace core
} // namespace ikizama
