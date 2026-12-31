#pragma once

// T85: the limits of a run given on the command line (`--max-steps`, `--max-memory`, `--timeout`).

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace ikizama {
namespace core {
namespace driver {

// 0: no limit.
struct RunLimits
{
    // VirtualMachine::setStepLimit (E0504).
    std::uint64_t steps = 0;
    // VirtualMachine::setMemoryLimit, in bytes (E0506).
    std::size_t memory = 0;
    // Measured by a Watchdog (E0507).
    std::chrono::milliseconds time{0};
};

// For the usage texts.
inline constexpr const char* LIMIT_OPTIONS_USAGE =
    R"(Limits (none by default; a program that goes above one stops with a runtime error and the exit code 5):
  --max-steps <n>          the loop iterations and calls of the program
  --max-memory <size>      the memory of its objects: bytes, or with K, M or G (64M)
  --timeout <seconds>      how long it runs, in real time (also 0.5)
)";

// Reads args[index] when it is one of the options (index moves to its value when it is the next argument): false for
// another option; a wrong or missing value is a UsageError.
bool parseLimitOption(const std::vector<std::string>& args, std::size_t& index, RunLimits& limits);

// The value of each option into the limits; a UsageError when it is wrong.
void setMaxSteps(RunLimits& limits, const std::string& text);
void setMaxMemory(RunLimits& limits, const std::string& text);
void setTimeout(RunLimits& limits, const std::string& text);

// The thousandths of a decimal number written with digits and a point (`0.25` is 250; what is after them is dropped),
// nullopt for anything else. By hand: the conversions of the standard library also take `1e3`, `inf`, `0x10`.
[[nodiscard]] std::optional<std::int64_t> parseThousandths(const std::string& text);

// Whether the code of a runtime error is the one of a limit (E0504, E0506, E0507): the tools exit with
// EXIT_LIMIT_EXCEEDED.
[[nodiscard]] bool isLimitError(std::string_view code);

// Measures the time of a run on a thread of its own and tells when it is over. Without a limit it does nothing.
class Watchdog
{
public:
    // How long the run has to stop, after it was told to.
    static constexpr std::chrono::milliseconds GRACE{1000};

    // expired is called once when the time is over, stuck (when given) if the run has not stopped after GRACE more: the
    // program waits inside a native function, where an interruption does not reach it. Both on the thread of the watchdog,
    // never after stop() or pause() have returned.
    Watchdog(std::chrono::milliseconds limit, std::function<void()> expired, std::function<void()> stuck = {});
    ~Watchdog();
    Watchdog(const Watchdog&) = delete;
    Watchdog& operator=(const Watchdog&) = delete;

    // The time starts, from 0.
    void start();
    // The run has ended.
    void stop();
    // The time between them does not count (a program stopped by a debugger). Without effect when it is not running.
    void pause();
    void resume();

private:
    using Clock = std::chrono::steady_clock;

    enum class State {
        Stopped,
        Running,
        Paused
    };

    void watch();

    std::chrono::milliseconds m_limit;
    std::function<void()> m_expired;
    std::function<void()> m_stuck;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    State m_state = State::Stopped;
    // Whether expired was called for this run.
    bool m_told = false;
    bool m_ended = false;
    Clock::time_point m_deadline;
    // While it is paused.
    Clock::duration m_left{};
    std::thread m_thread;
};

// Ends the process (EXIT_LIMIT_EXCEEDED) with the error of the time limit on stderr: for Watchdog's stuck, when the
// program is in the hands of a native function that does not come back (the standard input that never ends).
[[noreturn]] void exitStuckProgram(std::chrono::milliseconds timeLimit, bool colors, bool jsonErrors = false);

} // namespace driver
} // namespace core
} // namespace ikizama
