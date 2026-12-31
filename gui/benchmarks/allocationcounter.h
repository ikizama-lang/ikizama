#pragma once

// U06: a counter of the allocations of each thread, for the benchmark and the tests (ProfileOptions::allocations). The
// program that links the target gui-allocation-counter replaces the global operator new: every allocation through it
// (the containers of the library, the objects of the VM made with new) is counted on the thread that makes it. What C
// libraries allocate with malloc (SDL, the drivers of the GPU) is not counted.
#include <cstdint>

namespace ikizama::gui::benchmarks {

// The allocations of the calling thread so far.
[[nodiscard]] std::uint64_t threadAllocations();

} // namespace ikizama::gui::benchmarks
