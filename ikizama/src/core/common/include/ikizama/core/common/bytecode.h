#pragma once

#include <ikizama/core/common/function.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// The .ikb format (T18, decision D4): a compiled program, loadable on every platform. Specification in
// docs/bytecode-format.md.
inline constexpr std::uint16_t BYTECODE_FORMAT_MAJOR = 4;
inline constexpr std::uint16_t BYTECODE_FORMAT_MINOR = 28;

// A .ikb file that cannot be loaded: truncated, wrong magic or version, checksum mismatch, invalid content.
// offset is the position in the file where the problem was found.
class BytecodeFormatException : public std::exception
{
public:
    BytecodeFormatException(std::string message, std::size_t offset)
        : m_message(std::move(message))
        , m_offset(offset)
        , m_what(m_message + " (at byte " + std::to_string(offset) + ")")
    {
    }

    [[nodiscard]] const char* what() const noexcept override
    {
        return m_what.c_str();
    }

    [[nodiscard]] const std::string& message() const
    {
        return m_message;
    }

    [[nodiscard]] std::size_t offset() const
    {
        return m_offset;
    }

private:
    std::string m_message;
    std::size_t m_offset;
    std::string m_what;
};

// T28: the name and the version of a compiled library (a .ikl file); a program has none.
struct LibraryInfo
{
    std::string name;
    std::string version;
};

// Writes a compiled script (the Function of type Script returned by the compiler) in the .ikb format.
class BytecodeWriter
{
public:
    struct Options
    {
        // Lines and source spans of the instructions and the name of the source file, used by the run-time
        // errors and stack traces; without them errors have no position.
        bool debugInfo = true;
        // The main source file (file id 0 of the spans).
        std::string sourceName;
        // The other source files of the program, the modules (T26): file ids 1, 2, ...
        std::vector<std::string> otherSources;
        // T28: a library (.ikl) instead of a program.
        std::optional<LibraryInfo> library;
        // With debug information (4.18): the directory of the main source file when it was compiled, relative to the
        // directory of the file written (`geometry` for geometry/geometry.iki compiled into geometry.ikl), absolute when
        // it cannot be relative; empty: unknown. The main file is there with the file name of sourceName, the others
        // with their names: the debugger finds the sources of a library with it (FileLibraryLoader makes it absolute).
        std::string sourceRoot;
    };

    explicit BytecodeWriter(Options options) : m_options(std::move(options))
    {
    }

    [[nodiscard]] std::vector<std::byte> write(const Function& script) const;

private:
    Options m_options;
};

// Reads a .ikb file; throws BytecodeFormatException when the file is not valid. The structure is checked (sizes,
// tags, versions, checksum), then the code with BytecodeVerifier (T19): a program returned by read() is safe to run.
class NativeRegistry;

class BytecodeReader
{
public:
    // natives: where the native functions the program uses are found (T27, the standard library for the executables);
    // a file that uses one that is not there is not valid. Must outlive the programs read.
    explicit BytecodeReader(const NativeRegistry* natives = nullptr) : m_natives(natives)
    {
    }

    struct Program
    {
        std::shared_ptr<Function> script;
        // Version of Ikizama that wrote the file.
        std::string compilerVersion;
        bool hasDebugInfo = false;
        // Empty without debug info.
        std::string sourceName;
        // All the source files, by file id (sourceName first); empty without debug info (T26).
        std::vector<std::string> sourceNames;
        // T28: set for a library (.ikl).
        std::optional<LibraryInfo> library;
        // 4.18: BytecodeWriter::Options::sourceRoot (empty without debug info or when unknown; absolute in a library
        // loaded by FileLibraryLoader).
        std::string sourceRoot;
    };

    [[nodiscard]] Program read(std::span<const std::byte> bytes) const;

private:
    const NativeRegistry* m_natives;
};

// CRC-32 (IEEE 802.3, the one of zip and PNG) of the payload, stored in the header.
[[nodiscard]] std::uint32_t crc32(std::span<const std::byte> bytes);

// Files (paths with std::filesystem, D7). Throw std::runtime_error with the reason (without the path) when the file
// cannot be read or written.
void writeBytecodeFile(const std::filesystem::path& path, std::span<const std::byte> bytes);
[[nodiscard]] std::vector<std::byte> readBytecodeFile(const std::filesystem::path& path);

} // namespace common
} // namespace core
} // namespace ikizama
