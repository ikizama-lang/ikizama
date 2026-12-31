#include "platform/processinfo.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// After windows.h.
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <time.h>
#else
#include <cstdio>
#include <time.h>
#include <unistd.h>
#endif

namespace ikizama::gui::platform {

std::chrono::nanoseconds processorTime()
{
#if defined(_WIN32)
    FILETIME creation{};
    FILETIME exit{};
    FILETIME kernel{};
    FILETIME user{};

    if (GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user) == 0) {
        return {};
    }

    const auto ticks = [](const FILETIME& time) {
        return (std::uint64_t(time.dwHighDateTime) << 32) | time.dwLowDateTime;
    };
    // In units of 100 ns.
    return std::chrono::nanoseconds((ticks(kernel) + ticks(user)) * 100);
#else
    timespec time{};

    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &time) != 0) {
        return {};
    }

    return std::chrono::seconds(time.tv_sec) + std::chrono::nanoseconds(time.tv_nsec);
#endif
}

std::uint64_t residentMemory()
{
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};

    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) == 0) {
        return 0;
    }

    return counters.WorkingSetSize;
#elif defined(__APPLE__)
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;

    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) !=
        KERN_SUCCESS) {
        return 0;
    }

    return info.resident_size;
#else
    // The second number of statm: the pages in RAM.
    std::FILE* file = std::fopen("/proc/self/statm", "r");

    if (file == nullptr) {
        return 0;
    }

    unsigned long long size = 0;
    unsigned long long resident = 0;
    const int read = std::fscanf(file, "%llu %llu", &size, &resident);
    std::fclose(file);

    if (read != 2) {
        return 0;
    }

    return resident * std::uint64_t(sysconf(_SC_PAGESIZE));
#endif
}

} // namespace ikizama::gui::platform
