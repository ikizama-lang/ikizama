#include <ikizama/core/common/platform.h>

#include <ikizama/core/common/basetypes.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
// After windows.h.
#include <bcrypt.h>
#include <crtdbg.h>
#include <shellapi.h>
#include <intrin.h>
#else
#include <fcntl.h>
#include <pthread.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>

extern char** environ;
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <xlocale.h>
#endif
#ifdef __linux__
#include <sys/random.h>
#endif

namespace ikizama {
namespace core {
namespace common {
namespace platform {

namespace {

// The stack of a thread, which grows down from high to low; both 0 when they are not known.
struct StackBounds
{
    std::uintptr_t low = 0;
    std::uintptr_t high = 0;
};

StackBounds currentStackBounds()
{
    StackBounds bounds;
#if defined(_WIN32)
    ULONG_PTR low = 0;
    ULONG_PTR high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    bounds.low = low;
    bounds.high = high;
#elif defined(__APPLE__)
    bounds.high = reinterpret_cast<std::uintptr_t>(pthread_get_stackaddr_np(pthread_self()));
    bounds.low = bounds.high - pthread_get_stacksize_np(pthread_self());
#elif defined(__linux__)
    pthread_attr_t attributes;

    if (pthread_getattr_np(pthread_self(), &attributes) == 0) {
        void* address = nullptr;
        std::size_t size = 0;

        if (pthread_attr_getstack(&attributes, &address, &size) == 0) {
            bounds.low = reinterpret_cast<std::uintptr_t>(address);
            bounds.high = bounds.low + size;
        }

        pthread_attr_destroy(&attributes);
    }
#endif
    return bounds;
}

// What must be left: several times the frames of a nested run (about 5 KB in Debug, many more with ASan).
#if IKIZAMA_ADDRESS_SANITIZER
constexpr std::uintptr_t STACK_RESERVE = 256 * 1024;
#else
constexpr std::uintptr_t STACK_RESERVE = 128 * 1024;
#endif

} // namespace

bool stackNearlyExhausted()
{
    // Asked to the system once per thread.
    thread_local const auto bounds = currentStackBounds();
#if defined(_MSC_VER) && !defined(__clang__)
    const auto here = reinterpret_cast<std::uintptr_t>(_AddressOfReturnAddress());
#else
    const auto here = reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0));
#endif
    return here >= bounds.low && here < bounds.high && here - bounds.low < STACK_RESERVE;
}

void wakePromptly([[maybe_unused]] std::thread& thread) noexcept
{
#ifdef _WIN32
    SetThreadPriority(thread.native_handle(), THREAD_PRIORITY_HIGHEST);
#endif
}

bool waitUntil(std::unique_lock<std::mutex>& lock,
               std::condition_variable& wake,
               std::chrono::steady_clock::time_point time,
               const std::function<bool()>& ended)
{
#ifdef _WIN32
    using Clock = std::chrono::steady_clock;
    // More than a tick of the clock of the system.
    constexpr auto PRECISE = std::chrono::milliseconds(20);

    if (time - Clock::now() > PRECISE && wake.wait_until(lock, time - PRECISE, ended)) {
        return true;
    }

    // One per thread, closed with it; null before Windows 10 1803.
    struct Timer
    {
        HANDLE handle =
            CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        Timer() = default;
        Timer(const Timer&) = delete;
        Timer& operator=(const Timer&) = delete;
        ~Timer()
        {
            if (handle != nullptr) {
                CloseHandle(handle);
            }
        }
    };
    thread_local const Timer owned;
    const auto timer = owned.handle;

    if (timer != nullptr) {
        // The end is seen when the timer is over: at most PRECISE later.
        for (auto left = time - Clock::now(); !ended() && left.count() > 0; left = time - Clock::now()) {
            LARGE_INTEGER due;
            // In units of 100 ns, negative: from now.
            due.QuadPart = -std::max<LONGLONG>(left.count() / 100, 1);
            lock.unlock();

            if (!SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
                std::this_thread::yield();
            }
            else {
                WaitForSingleObject(timer, INFINITE);
            }

            lock.lock();
        }

        return ended();
    }
#endif
    return wake.wait_until(lock, time, ended);
}

std::optional<double> parseReal(const std::string& text)
{
#ifdef __APPLE__
    char* end = nullptr;
    const double value = strtod_l(text.c_str(), &end, LC_C_LOCALE);
    const bool whole = !text.empty() && end == text.c_str() + text.size();
#else
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    double value = 0;
    stream >> std::noskipws >> value;
    const bool whole = !stream.fail() && stream.peek() == std::char_traits<char>::eof();
#endif
    return whole && std::isfinite(value) ? std::optional(value) : std::nullopt;
}

bool isTerminal(OutputStream stream)
{
#ifdef _WIN32
    return _isatty(_fileno(stream == OutputStream::Out ? stdout : stderr)) != 0;
#else
    return isatty(fileno(stream == OutputStream::Out ? stdout : stderr)) != 0;
#endif
}

void prepareConsole()
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);

    for (const auto handleId : {STD_OUTPUT_HANDLE, STD_ERROR_HANDLE}) {
        const auto handle = GetStdHandle(handleId);
        DWORD mode = 0;

        if (handle != INVALID_HANDLE_VALUE && GetConsoleMode(handle, &mode)) {
            SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
#endif
}

void setBinaryStdio()
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
}

struct Thread::State
{
    std::function<void()> function;
#ifdef _WIN32
    std::thread thread;
#else
    pthread_t thread{};
    bool joinable = false;
#endif
};

#ifndef _WIN32
namespace {

constexpr std::size_t THREAD_STACK_SIZE = std::size_t{8} * 1024 * 1024;

extern "C" void* runThread(void* function)
{
    (*static_cast<std::function<void()>*>(function))();
    return nullptr;
}

} // namespace
#endif

Thread::Thread(std::function<void()> function) : m_state(std::make_unique<State>())
{
    m_state->function = std::move(function);
#ifdef _WIN32
    // The stack of the main thread: both come from the executable.
    m_state->thread = std::thread(m_state->function);
#else
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, THREAD_STACK_SIZE);
    const auto error = pthread_create(&m_state->thread, &attributes, runThread, &m_state->function);
    pthread_attr_destroy(&attributes);

    if (error != 0) {
        throw std::system_error(error, std::generic_category(), "cannot start a thread");
    }

    m_state->joinable = true;
#endif
}

Thread::Thread(Thread&&) noexcept = default;

Thread::~Thread()
{
    join();
}

void Thread::join()
{
    if (!m_state) {
        return;
    }

#ifdef _WIN32
    if (m_state->thread.joinable()) {
        m_state->thread.join();
    }
#else
    if (std::exchange(m_state->joinable, false)) {
        pthread_join(m_state->thread, nullptr);
    }
#endif
}

std::vector<std::string> commandLineArguments(int argc, char* argv[])
{
#ifdef _WIN32
#ifdef _DEBUG
    // The first call of every tool: a failed check of the debug library is told on stderr, not in a dialog that waits.
    _set_error_mode(_OUT_TO_STDERR);

    for (const auto type : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(type, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
        _CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
    }
#endif
    int count = 0;
    LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &count);

    if (wide != nullptr) {
        std::vector<std::string> arguments;

        for (int i = 0; i < count; ++i) {
            const auto size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
            std::string argument(size > 0 ? static_cast<std::size_t>(size - 1) : 0, '\0');

            if (size > 1) {
                WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, argument.data(), size, nullptr, nullptr);
            }

            arguments.push_back(std::move(argument));
        }

        LocalFree(wide);
        return arguments;
    }
#endif
    return std::vector<std::string>(argv, argv + argc);
}

bool randomBytes(void* bytes, std::size_t size)
{
#if defined(_WIN32)
    // The system refuses a null pointer, also for no bytes.
    return size == 0 ||
           BCryptGenRandom(
               nullptr, static_cast<PUCHAR>(bytes), static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#elif defined(__APPLE__)
    arc4random_buf(bytes, size);
    return true;
#elif defined(__linux__)
    auto* next = static_cast<char*>(bytes);

    while (size > 0) {
        const auto count = getrandom(next, size, 0);

        if (count > 0) {
            next += count;
            size -= static_cast<std::size_t>(count);
        }
        else if (count == 0 || errno != EINTR) {
            return false;
        }
    }

    return true;
#else
    // The other systems of the kind of Unix.
    const int file = open("/dev/urandom", O_RDONLY | O_CLOEXEC);

    if (file < 0) {
        return false;
    }

    const auto count = read(file, bytes, size);
    close(file);
    return count == static_cast<ssize_t>(size);
#endif
}

std::optional<std::string> environmentVariableUtf8(const std::string& name)
{
    if (name.empty() || name.find('=') != std::string::npos || name.find('\0') != std::string::npos) {
        return std::nullopt;
    }
#ifdef _WIN32
    const auto wideSize = MultiByteToWideChar(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), nullptr, 0);

    if (wideSize <= 0) {
        return std::nullopt;
    }

    std::wstring wideName(static_cast<std::size_t>(wideSize), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), wideName.data(), wideSize);
    wchar_t* buffer = nullptr;
    std::size_t size = 0;

    if (_wdupenv_s(&buffer, &size, wideName.c_str()) != 0 || buffer == nullptr) {
        return std::nullopt;
    }

    const std::wstring value(buffer);
    std::free(buffer);
    const auto length =
        WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    std::string result(length > 0 ? static_cast<std::size_t>(length) : 0, '\0');

    if (length > 0) {
        WideCharToMultiByte(
            CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length, nullptr, nullptr);
    }

    return result;
#else
    return environmentVariable(name.c_str());
#endif
}

std::vector<std::filesystem::path> environmentPaths(const char* name)
{
    std::vector<std::filesystem::path> paths;
#ifdef _WIN32
    const std::wstring wideName(name, name + std::char_traits<char>::length(name));
    wchar_t* buffer = nullptr;
    std::size_t size = 0;

    if (_wdupenv_s(&buffer, &size, wideName.c_str()) != 0 || buffer == nullptr) {
        return paths;
    }

    const std::wstring value(buffer);
    std::free(buffer);
    constexpr wchar_t separator = L';';
#else
    const auto variable = environmentVariable(name);

    if (!variable) {
        return paths;
    }

    const std::string& value = *variable;
    constexpr char separator = ':';
#endif
    std::size_t start = 0;

    while (start <= value.size()) {
        auto end = value.find(separator, start);

        if (end == value.npos) {
            end = value.size();
        }

        if (end > start) {
            paths.emplace_back(value.substr(start, end - start));
        }

        start = end + 1;
    }

    return paths;
}

std::filesystem::path executablePath()
{
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');

    for (;;) {
        const auto length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));

        if (length == 0) {
            return {};
        }

        if (length < buffer.size()) {
            buffer.resize(length);
            return std::filesystem::path(buffer);
        }

        buffer.resize(buffer.size() * 2);
    }
#elif defined(__APPLE__)
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buffer(size, '\0');

    if (_NSGetExecutablePath(buffer.data(), &size) != 0) {
        return {};
    }

    buffer.resize(std::char_traits<char>::length(buffer.c_str()));
    std::error_code error;
    const auto canonical = std::filesystem::weakly_canonical(buffer, error);
    return error ? std::filesystem::path(buffer) : canonical;
#else
    std::error_code error;
    auto path = std::filesystem::read_symlink("/proc/self/exe", error);
    return error ? std::filesystem::path() : path;
#endif
}

std::filesystem::path cacheFolder()
{
    const auto folder = [](const char* variable) {
        const auto value = environmentVariableUtf8(variable).value_or("");
        std::filesystem::path path(std::u8string(value.begin(), value.end()));
        // A relative one is not valid (XDG).
        return path.is_absolute() ? path : std::filesystem::path();
    };
#if defined(_WIN32)
    const auto local = folder("LOCALAPPDATA");
    return local.empty() ? local : local / "Ikizama" / "cache";
#elif defined(__APPLE__)
    const auto home = folder("HOME");
    return home.empty() ? home : home / "Library" / "Caches" / "Ikizama";
#else
    if (const auto cache = folder("XDG_CACHE_HOME"); !cache.empty()) {
        return cache / "ikizama";
    }

    const auto home = folder("HOME");
    return home.empty() ? home : home / ".cache" / "ikizama";
#endif
}

std::filesystem::path homeFolder()
{
#ifdef _WIN32
    const auto value = environmentVariableUtf8("USERPROFILE").value_or("");
#else
    const auto value = environmentVariableUtf8("HOME").value_or("");
#endif
    std::filesystem::path path(std::u8string(value.begin(), value.end()));
    return path.is_absolute() ? path : std::filesystem::path();
}

std::vector<std::string> environmentNames()
{
    std::vector<std::string> names;
#ifdef _WIN32
    auto* block = GetEnvironmentStringsW();

    if (!block) {
        return names;
    }

    for (const auto* entry = block; *entry != L'\0'; entry += std::char_traits<wchar_t>::length(entry) + 1) {
        const std::wstring_view text(entry);
        const auto end = text.find(L'=');

        // `=C:=C:\folder`: the current folders of the drives, not variables.
        if (end == 0 || end == std::wstring_view::npos) {
            continue;
        }

        const auto size = WideCharToMultiByte(CP_UTF8, 0, entry, static_cast<int>(end), nullptr, 0, nullptr, nullptr);
        std::string name(static_cast<std::size_t>(std::max(size, 0)), '\0');
        WideCharToMultiByte(CP_UTF8, 0, entry, static_cast<int>(end), name.data(), size, nullptr, nullptr);
        names.push_back(std::move(name));
    }

    FreeEnvironmentStringsW(block);
#else
    for (char** entry = environ; entry && *entry; ++entry) {
        const std::string_view text(*entry);
        const auto end = text.find('=');

        if (end != 0 && end != std::string_view::npos) {
            names.emplace_back(text.substr(0, end));
        }
    }
#endif
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

std::optional<std::int64_t> modifiedAt(const std::filesystem::path& path, std::error_code& error)
{
    const auto time = std::filesystem::last_write_time(path, error);

    if (error) {
        return std::nullopt;
    }

#ifdef _MSC_VER
    const auto system = std::chrono::clock_cast<std::chrono::system_clock>(time);
#else
    const auto system = std::chrono::file_clock::to_sys(time);
#endif
    return std::chrono::floor<std::chrono::milliseconds>(system.time_since_epoch()).count();
}

std::error_code createNewFile(const std::filesystem::path& path)
{
#ifdef _WIN32
    // The files of the temporary folder of the user are of the user only.
    const auto handle =
        CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        return std::error_code(static_cast<int>(GetLastError()), std::system_category());
    }

    CloseHandle(handle);
#else
    const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);

    if (file < 0) {
        return std::error_code(errno, std::generic_category());
    }

    close(file);
#endif
    return {};
}

std::error_code createNewFolder(const std::filesystem::path& path)
{
#ifdef _WIN32
    if (!CreateDirectoryW(path.c_str(), nullptr)) {
        return std::error_code(static_cast<int>(GetLastError()), std::system_category());
    }
#else
    if (mkdir(path.c_str(), 0700) != 0) {
        return std::error_code(errno, std::generic_category());
    }
#endif
    return {};
}

#ifdef _WIN32
namespace {

std::wstring wide(const std::string& text)
{
    const auto size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring result(static_cast<std::size_t>(std::max(size, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size);
    return result;
}

// An argument as CommandLineToArgvW and the C runtime read it again.
std::wstring quoted(const std::wstring& argument)
{
    std::wstring result = L"\"";
    std::size_t backslashes = 0;

    for (const auto c : argument) {
        if (c == L'\\') {
            ++backslashes;
            continue;
        }

        // Before a quote the backslashes are doubled.
        result.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
        backslashes = 0;
        result += c;
    }

    return result.append(backslashes * 2, L'\\') + L"\"";
}

HANDLE openInherited(const wchar_t* path, bool write)
{
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    return CreateFileW(path,
                       write ? GENERIC_WRITE : GENERIC_READ,
                       FILE_SHARE_READ | FILE_SHARE_WRITE,
                       &attributes,
                       write ? CREATE_ALWAYS : OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL,
                       nullptr);
}

} // namespace
#endif

std::optional<int> runProcess(const std::vector<std::string>& arguments,
                              const std::filesystem::path& output,
                              const std::filesystem::path& errors,
                              const ProcessOptions& options)
{
    // How often the program that runs is looked at, when something can stop it.
    constexpr int PollMilliseconds = 5;
    // A variable given anew replaces the one of the environment.
    auto withoutVariables = options.withoutVariables;

    for (const auto& [name, value] : options.variables) {
        withoutVariables.push_back(name);
    }

#ifdef _WIN32
    auto program = std::filesystem::path(wide(arguments.at(0)));

    if (!program.is_absolute()) {
        // Not left to CreateProcess, which looks in the current folder before PATH.
        const auto folders = wide(environmentVariableUtf8("PATH").value_or(""));
        std::wstring buffer(32768, L'\0');
        const auto length = SearchPathW(
            folders.c_str(), program.c_str(), L".exe", static_cast<DWORD>(buffer.size()), buffer.data(), nullptr);

        if (length == 0 || length >= buffer.size()) {
            return std::nullopt;
        }

        buffer.resize(length);
        program = buffer;
    }

    std::wstring commandLine;

    for (const auto& argument : arguments) {
        commandLine += (commandLine.empty() ? L"" : L" ") + quoted(wide(argument));
    }

    // The variables, `NAME=value` one after the other, each ended by a NUL.
    std::wstring environment;

    if (auto* block = GetEnvironmentStringsW(); block != nullptr) {
        for (const wchar_t* entry = block; *entry != L'\0'; entry += std::wstring_view(entry).size() + 1) {
            const std::wstring_view text(entry);
            const auto name = text.substr(0, text.find(L'=', 1));

            if (std::none_of(withoutVariables.begin(), withoutVariables.end(), [&](const std::string& removed) {
                    return wide(removed) == name;
                })) {
                environment.append(text).push_back(L'\0');
            }
        }

        FreeEnvironmentStringsW(block);
    }

    for (const auto& [name, value] : options.variables) {
        environment.append(wide(name + "=" + value)).push_back(L'\0');
    }

    environment.push_back(L'\0');
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = openInherited(options.input.empty() ? L"NUL" : options.input.c_str(), false);
    startup.hStdOutput = openInherited(output.c_str(), true);
    startup.hStdError = openInherited(errors.c_str(), true);
    PROCESS_INFORMATION process{};
    const auto started = CreateProcessW(program.c_str(),
                                        commandLine.data(),
                                        nullptr,
                                        nullptr,
                                        TRUE,
                                        CREATE_UNICODE_ENVIRONMENT,
                                        environment.data(),
                                        nullptr,
                                        &startup,
                                        &process);

    for (const auto handle : {startup.hStdInput, startup.hStdOutput, startup.hStdError}) {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
    }

    if (!started) {
        return std::nullopt;
    }

    if (options.stop) {
        while (WaitForSingleObject(process.hProcess, PollMilliseconds) == WAIT_TIMEOUT) {
            if (options.stop()) {
                TerminateProcess(process.hProcess, static_cast<UINT>(-1));
                break;
            }
        }
    }

    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return static_cast<int>(code);
#else
    std::vector<char*> argv;

    for (const auto& argument : arguments) {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }

    argv.push_back(nullptr);
    std::vector<char*> environment;

    for (char** entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
        const std::string_view text(*entry);
        const auto name = text.substr(0, text.find('='));

        if (std::find(withoutVariables.begin(), withoutVariables.end(), name) == withoutVariables.end()) {
            environment.push_back(*entry);
        }
    }

    std::vector<std::string> added;
    added.reserve(options.variables.size());

    for (const auto& [name, value] : options.variables) {
        environment.push_back(added.emplace_back(name + "=" + value).data());
    }

    environment.push_back(nullptr);
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(
        &files, STDIN_FILENO, options.input.empty() ? "/dev/null" : options.input.c_str(), O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&files, STDOUT_FILENO, output.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    posix_spawn_file_actions_addopen(&files, STDERR_FILENO, errors.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    pid_t child = 0;
    const auto error = posix_spawnp(&child, argv.at(0), &files, nullptr, argv.data(), environment.data());
    posix_spawn_file_actions_destroy(&files);

    if (error != 0) {
        return std::nullopt;
    }

    int status = 0;
    bool stopped = false;

    for (;;) {
        const auto ended = waitpid(child, &status, options.stop && !stopped ? WNOHANG : 0);

        if (ended == child) {
            break;
        }

        if (ended < 0 && errno != EINTR) {
            return std::nullopt;
        }

        if (ended == 0) {
            if (options.stop()) {
                kill(child, SIGKILL);
                stopped = true;
            }
            else {
                std::this_thread::sleep_for(std::chrono::milliseconds(PollMilliseconds));
            }
        }
    }

    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

} // namespace platform
} // namespace common
} // namespace core
} // namespace ikizama
