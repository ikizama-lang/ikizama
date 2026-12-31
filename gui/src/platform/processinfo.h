#pragma once

// U06: what the process uses, for the benchmark: the time of the processor of all its threads and the memory it holds.
#include <chrono>
#include <cstdint>

namespace ikizama::gui::platform {

// The processor time of the process (user and system, all threads) since it started.
[[nodiscard]] std::chrono::nanoseconds processorTime();
// The memory of the process in RAM now (resident set, working set), in bytes; 0 when it cannot be read.
[[nodiscard]] std::uint64_t residentMemory();

} // namespace ikizama::gui::platform
