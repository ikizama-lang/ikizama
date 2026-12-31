#include <ikizama/core/driver/limits.h>

#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/vm/virtualmachine.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <future>
#include <iostream>
#include <limits>
#include <optional>
#include <utility>

namespace ikizama {
namespace core {
namespace driver {

namespace common = ::ikizama::core::common;
using ::ikizama::core::vm::VirtualMachine;

namespace {

// The digits of a positive integer, at most the largest ikiint64_t; empty when the text is something else.
std::optional<std::uint64_t> positiveInteger(std::string_view text)
{
    constexpr auto MAX = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    std::uint64_t value = 0;

    for (const char c : text) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }

        const auto digit = static_cast<std::uint64_t>(c - '0');

        if (value > (MAX - digit) / 10) {
            return std::nullopt;
        }

        value = value * 10 + digit;
    }

    return value > 0 ? std::optional(value) : std::nullopt;
}

} // namespace

void setMaxSteps(RunLimits& limits, const std::string& text)
{
    const auto steps = positiveInteger(text);

    if (!steps) {
        throw UsageError("invalid value '" + text + "' for --max-steps: a number from 1");
    }

    limits.steps = *steps;
}

void setMaxMemory(RunLimits& limits, const std::string& text)
{
    auto digits = std::string_view(text);
    std::uint64_t unit = 1;

    if (!digits.empty()) {
        const auto position = std::string_view("KMGkmg").find(digits.back());

        if (position != std::string_view::npos) {
            unit = std::uint64_t{1} << (10 * (position % 3 + 1));
            digits.remove_suffix(1);
        }
    }

    const auto number = positiveInteger(digits);
    constexpr auto MAX = std::min<std::uint64_t>(std::numeric_limits<std::size_t>::max(),
                                                 static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()));

    if (!number || *number > MAX / unit) {
        throw UsageError("invalid value '" + text +
                         "' for --max-memory: a number of bytes from 1, or with K, M or G (64M, 1G)");
    }

    limits.memory = static_cast<std::size_t>(*number * unit);
}

std::optional<std::int64_t> parseThousandths(const std::string& text)
{
    const auto point = text.find('.');
    const auto whole = text.substr(0, point);
    auto fraction = point == std::string::npos ? std::string() : text.substr(point + 1);
    constexpr auto DIGITS = "0123456789";

    if (whole.empty() || whole.size() > 9 || whole.find_first_not_of(DIGITS) != std::string::npos ||
        fraction.find_first_not_of(DIGITS) != std::string::npos || (point != std::string::npos && fraction.empty())) {
        return std::nullopt;
    }

    fraction.resize(3, '0');
    return std::stoll(whole) * 1000 + std::stoll(fraction);
}

void setTimeout(RunLimits& limits, const std::string& text)
{
    const auto milliseconds = parseThousandths(text).value_or(0);

    if (milliseconds == 0) {
        throw UsageError("invalid value '" + text + "' for --timeout: a number of seconds from 0.001 to 999999999");
    }

    limits.time = std::chrono::milliseconds(milliseconds);
}

bool parseLimitOption(const std::vector<std::string>& args, std::size_t& index, RunLimits& limits)
{
    using Setter = void (*)(RunLimits&, const std::string&);
    static constexpr std::array<std::pair<std::string_view, Setter>, 3> OPTIONS{
        {{"--max-steps", setMaxSteps}, {"--max-memory", setMaxMemory}, {"--timeout", setTimeout}}};
    const auto& arg = args[index];

    for (const auto& [name, set] : OPTIONS) {
        if (arg == name) {
            if (index + 1 >= args.size()) {
                throw UsageError("missing value after " + arg);
            }

            set(limits, args[++index]);
            return true;
        }

        if (arg.size() > name.size() && arg.starts_with(name) && arg[name.size()] == '=') {
            set(limits, arg.substr(name.size() + 1));
            return true;
        }
    }

    return false;
}

bool isLimitError(std::string_view code)
{
    return code == "E0504" || code == "E0506" || code == "E0507";
}

Watchdog::Watchdog(std::chrono::milliseconds limit, std::function<void()> expired, std::function<void()> stuck)
    : m_limit(limit)
    , m_expired(std::move(expired))
    , m_stuck(std::move(stuck))
{
    if (m_limit.count() > 0) {
        m_thread = std::thread([this] { watch(); });
    }
}

Watchdog::~Watchdog()
{
    {
        const std::lock_guard lock(m_mutex);
        m_ended = true;
    }
    m_changed.notify_all();

    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void Watchdog::start()
{
    {
        const std::lock_guard lock(m_mutex);
        m_state = State::Running;
        m_told = false;
        m_deadline = Clock::now() + m_limit;
    }
    m_changed.notify_all();
}

void Watchdog::stop()
{
    const std::lock_guard lock(m_mutex);
    m_state = State::Stopped;
}

void Watchdog::pause()
{
    const std::lock_guard lock(m_mutex);

    if (m_state == State::Running) {
        m_state = State::Paused;
        m_left = m_deadline - Clock::now();
    }
}

void Watchdog::resume()
{
    {
        const std::lock_guard lock(m_mutex);

        if (m_state != State::Paused) {
            return;
        }

        m_state = State::Running;
        m_deadline = Clock::now() + m_left;
    }
    m_changed.notify_all();
}

void Watchdog::watch()
{
    std::unique_lock lock(m_mutex);

    while (!m_ended) {
        if (m_state != State::Running) {
            m_changed.wait(lock);
            continue;
        }

        if (Clock::now() < m_deadline) {
            m_changed.wait_until(lock, m_deadline);
            continue;
        }

        // The callbacks run with the lock: stop() waits for them.
        if (m_told) {
            m_state = State::Stopped;
            m_stuck();
            continue;
        }

        m_told = true;
        m_expired();

        if (m_stuck) {
            m_deadline = Clock::now() + GRACE;
        }
        else {
            m_state = State::Stopped;
        }
    }
}

void exitStuckProgram(std::chrono::milliseconds timeLimit, bool colors, bool jsonErrors)
{
    // On another thread: when nobody reads stderr the process ends anyway. What the program printed is already written
    // (io::print does not keep it).
    std::promise<void> written;
    auto done = written.get_future();
    std::thread([&] {
        auto diagnostic = common::Diagnostic::error("E0507", VirtualMachine::timeLimitMessage(timeLimit));
        diagnostic.withNote(
            "it did not stop: it was inside a function of the library, which may wait for the standard "
            "input; the place in the program is not known");
        const common::SourceFile none("<input>", common::UnicodeString());
        std::cerr << (jsonErrors ? common::diagnosticsToJsonLine(
                                       {common::diagnosticToJson(diagnostic, {}, {{}, "\"trace\":[]"})})
                                 : common::DiagnosticRenderer({&none}, common::DiagnosticRenderer::Options{colors})
                                       .render(diagnostic))
                  << std::flush;
        written.set_value();
    }).detach();
    done.wait_for(Watchdog::GRACE);
    // Without the destructors: the thread of the program is still running.
    std::_Exit(EXIT_LIMIT_EXCEEDED);
}

} // namespace driver
} // namespace core
} // namespace ikizama
