#pragma once

// The only place for platform-specific APIs (Windows / Linux / macOS).

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#elif defined(__ARM_NEON) || defined(_M_ARM64)
#include <arm_neon.h>
#endif

namespace ikizama {
namespace core {
namespace common {
namespace platform {

// T39: writes 16 bytes, two 64-bit words (low first), with one 16-byte store where the CPU has one: a 16-byte load of
// them right after (a value of the VM copied on its stack) is then forwarded from the store, while from several smaller
// stores it waits for them to reach the cache (a stall of more than ten cycles).
inline void storeWords(void* target, std::uint64_t low, std::uint64_t high)
{
#if defined(__SSE2__) || defined(_M_X64)
    _mm_storeu_si128(static_cast<__m128i*>(target),
                     _mm_set_epi64x(static_cast<long long>(high), static_cast<long long>(low)));
#elif defined(__ARM_NEON) || defined(_M_ARM64)
    vst1q_u64(static_cast<std::uint64_t*>(target), vcombine_u64(vcreate_u64(low), vcreate_u64(high)));
#else
    std::memcpy(target, &low, sizeof(low));
    std::memcpy(static_cast<char*>(target) + sizeof(low), &high, sizeof(high));
#endif
}

// Whether the stack of this thread is about to end: what is left is less than what a runtime error, a native function or
// one more nested run of the interpreter needs. The VM asks it where its C++ code calls itself (the values compared, the
// functions of the program called by a native function), to stop the program with an error instead of crashing the
// process, whatever the size of the stack that the thread of the host has. False when the limits of the stack are not
// known (a fiber of the host).
[[nodiscard]] bool stackNearlyExhausted();

// For a thread that only waits and then does something short at its time (the samples of the profiler): it runs as soon as
// it wakes. On Windows, with every processor busy, it would wait for the end of a turn of another thread (15 ms, 180 on a
// server). Called by who starts it: its first turn would wait too.
void wakePromptly(std::thread& thread) noexcept;
// wake.wait_until(), as precise as an interval of less than a millisecond needs: Windows wakes a thread that waits on a
// condition variable at the next tick of its clock, up to 16 ms later. The result is the one of ended().
bool waitUntil(std::unique_lock<std::mutex>& lock,
               std::condition_variable& wake,
               std::chrono::steady_clock::time_point time,
               const std::function<bool()>& ended);

// The real number written in the whole text, whatever the locale; none when it is something else or is too large for a
// double. (std::from_chars of the reals is missing in the libc++ of Apple, whose streams refuse the smallest numbers.)
[[nodiscard]] std::optional<double> parseReal(const std::string& text);

// T69: whether the names of the environment variables ignore the case (Windows: `Path` and `PATH` are one variable).
#ifdef _WIN32
inline constexpr bool ENVIRONMENT_NAMES_IGNORE_CASE = true;
#else
inline constexpr bool ENVIRONMENT_NAMES_IGNORE_CASE = false;
#endif

// T44b: whether the paths are the ones of Windows: `\` separates their elements as well as `/`, and they can start
// with a drive (`C:`) or a server (`\\server\share`).
#ifdef _WIN32
inline constexpr bool WINDOWS_PATHS = true;
#else
inline constexpr bool WINDOWS_PATHS = false;
#endif

// T44b: the name of the platform: "windows", "macos", "linux" or "other" (os::platform()).
#if defined(_WIN32)
inline constexpr const char* PLATFORM_NAME = "windows";
#elif defined(__APPLE__)
inline constexpr const char* PLATFORM_NAME = "macos";
#elif defined(__linux__)
inline constexpr const char* PLATFORM_NAME = "linux";
#else
inline constexpr const char* PLATFORM_NAME = "other";
#endif

// T77b: the architecture of the processor the tools were built for, in the names of the packages: "x64", "arm64" or
// "other".
#if defined(__x86_64__) || defined(_M_X64)
inline constexpr const char* ARCHITECTURE_NAME = "x64";
#elif defined(__aarch64__) || defined(_M_ARM64)
inline constexpr const char* ARCHITECTURE_NAME = "arm64";
#else
inline constexpr const char* ARCHITECTURE_NAME = "other";
#endif

// T77b: the extension of the executables, with its dot.
#ifdef _WIN32
inline constexpr const char* EXECUTABLE_EXTENSION = ".exe";
#else
inline constexpr const char* EXECUTABLE_EXTENSION = "";
#endif

// T83: fills size bytes with random numbers of the system that nobody can guess (`getrandom`, `arc4random_buf`,
// `BCryptGenRandom`); false when the system does not give them.
[[nodiscard]] bool randomBytes(void* bytes, std::size_t size);

// T44b: the value of an environment variable in UTF-8 (on Windows through the wide API, whatever the code page), empty
// when it is not set; an empty name or one with `=` or a NUL is never set.
std::optional<std::string> environmentVariableUtf8(const std::string& name);

// Value of an environment variable, empty when it is not set.
inline std::optional<std::string> environmentVariable(const char* name)
{
#ifdef _MSC_VER
    char* buffer = nullptr;
    std::size_t size = 0;

    if (_dupenv_s(&buffer, &size, name) != 0 || buffer == nullptr) {
        return std::nullopt;
    }

    std::string value(buffer);
    std::free(buffer);
    return value;
#else
    if (const char* value = std::getenv(name)) {
        return std::string(value);
    }

    return std::nullopt;
#endif
}

enum class OutputStream {
    Out,
    Err
};

// True when the stream is an interactive terminal (isatty / _isatty).
bool isTerminal(OutputStream stream);

// Prepares the console for diagnostics: on Windows sets the UTF-8 output code page and enables ANSI escape
// sequences (virtual terminal processing); nothing to do elsewhere.
void prepareConsole();

// The command line arguments in UTF-8, the program name included (T20). On Windows argv is in the ANSI code page,
// which cannot represent every path: the arguments are read again with GetCommandLineW.
std::vector<std::string> commandLineArguments(int argc, char* argv[]);

// T51: stdin and stdout without any translation of the line ends (Windows translates "\n" in text mode), for the
// protocols that count bytes (the language server).
void setBinaryStdio();

// T28: the paths listed in an environment variable (IKIZAMA_PATH), separated by `;` on Windows and `:` elsewhere
// (read as UTF-16 on Windows, so that every path can be represented); empty parts are skipped.
std::vector<std::filesystem::path> environmentPaths(const char* name);
#ifdef _WIN32
inline constexpr char PATH_SEPARATOR = ';';
#else
inline constexpr char PATH_SEPARATOR = ':';
#endif

// T28: the path of the running executable; empty when it cannot be found.
std::filesystem::path executablePath();

// T77b: the folder of the user for what can be made again (`~/.cache/ikizama`, `~/Library/Caches/Ikizama`,
// `%LOCALAPPDATA%\Ikizama\cache`), not made; empty when the environment does not tell it.
std::filesystem::path cacheFolder();

// T82: the folder of the user (`HOME`, `USERPROFILE` on Windows); empty when the environment does not tell it.
std::filesystem::path homeFolder();

// T82: the names of the environment variables in UTF-8, sorted.
std::vector<std::string> environmentNames();

// T82: when a file or a folder was changed, in milliseconds since 1970; empty with the error when it cannot be read.
std::optional<std::int64_t> modifiedAt(const std::filesystem::path& path, std::error_code& error);

// T82: makes an empty file, or a folder, that only the user can read and that was not there: file_exists when something
// has that name (nobody can put a file or a link there in the meantime).
[[nodiscard]] std::error_code createNewFile(const std::filesystem::path& path);
[[nodiscard]] std::error_code createNewFolder(const std::filesystem::path& path);

// T77b: runs another program and waits for its end: the program is looked for in the folders of PATH (never in the current
// one), without a shell. Its output and its errors are written into the two files. Returns its exit code (-1 when a signal
// ended it), empty when it cannot be started.
struct ProcessOptions
{
    // The file read as its input; empty: an empty input.
    std::filesystem::path input;
    // The variables of the environment that are not given to it, and the ones that it has besides (UTF-8).
    std::vector<std::string> withoutVariables;
    std::vector<std::pair<std::string, std::string>> variables;
    // T87: asked many times a second while the program runs: when it is true the program is ended at once.
    std::function<bool()> stop;
};
std::optional<int> runProcess(const std::vector<std::string>& arguments,
                              const std::filesystem::path& output,
                              const std::filesystem::path& errors,
                              const ProcessOptions& options = {});

// T77: a thread that runs compilations: with a stack at least as large as the one of the main thread (macOS gives 512 KB
// to the other threads, less than the recursion limits of the parser and of the compiler need). The function must not
// throw. Joined by the destructor.
class Thread
{
public:
    explicit Thread(std::function<void()> function);
    ~Thread();
    Thread(Thread&&) noexcept;
    Thread& operator=(Thread&&) = delete;
    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;

    void join();

private:
    struct State;
    std::unique_ptr<State> m_state;
};

// Colors for diagnostics: the stream is a terminal and NO_COLOR (https://no-color.org) is not set.
inline bool useColors(OutputStream stream)
{
    return isTerminal(stream) && !environmentVariable("NO_COLOR").has_value();
}

} // namespace platform
} // namespace common
} // namespace core
} // namespace ikizama
