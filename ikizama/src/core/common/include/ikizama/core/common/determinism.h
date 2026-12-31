#pragma once

// T71: the deterministic mode of a run: what a program can ask about the world outside the VM that changes from a run to
// another one (the time, the time zone, the random numbers of the system, the environment) is given, so that a mistake
// happens again as it was and a test does not depend on the day nor on the computer. docs/tools.md, "Deterministic runs".

#include <ikizama/core/common/deterministicoptions.h>
#include <ikizama/core/common/random.h>
#include <ikizama/core/common/uuid.h>

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace ikizama {
namespace core {
namespace common {

// The state of a deterministic run. The time does not come from a clock: it moves with the program, a microsecond for each
// step (a loop iteration or a call, as the step limit counts them), so a loop that waits for a time ends. A copy goes on by
// itself from the same state.
class Determinism
{
public:
    explicit Determinism(const DeterministicOptions& options = {})
        : m_start(std::chrono::milliseconds(options.now))
        , m_random(options.seed)
    {
    }

    void step()
    {
        ++m_elapsed;
    }

    // T82: the program waits (`time::sleep`). The waits stop at 100000 days, which every clock can tell.
    void wait(std::chrono::milliseconds duration)
    {
        constexpr std::chrono::milliseconds LONGEST = std::chrono::hours(24 * 100000);
        m_elapsed =
            std::max(m_elapsed, std::min<std::chrono::microseconds>(m_elapsed + std::min(duration, LONGEST), LONGEST));
    }

    // Since the start of the run: the monotonic clock.
    [[nodiscard]] std::chrono::microseconds elapsed() const
    {
        return m_elapsed;
    }

    // Since 1970: the clock of the system.
    [[nodiscard]] std::chrono::microseconds now() const
    {
        return m_start + m_elapsed;
    }

    // In the place of the random numbers of the system.
    [[nodiscard]] std::uint64_t random()
    {
        return m_random.next();
    }

    // The UUIDs made from the time: outside of this mode their state is of the process.
    UnixTimeUuids unixTimeUuids;
    GregorianTimeUuids gregorianTimeUuids;

private:
    std::chrono::microseconds m_start;
    std::chrono::microseconds m_elapsed{0};
    Xoshiro256 m_random;
};

} // namespace common
} // namespace core
} // namespace ikizama
