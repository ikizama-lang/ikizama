#pragma once

// T93: where a program spends its time: what VirtualMachine::startProfile() records, as plain data, and its two forms, a
// `.cpuprofile` (the format of Chrome, which VS Code opens by itself) and a summary. T94: the same for its memory, with a
// `.heapprofile`.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace vm {

struct Profile;

// T94: the memory of a program, in Profile::memory: who allocated, by samples, and how much was in use in the time.
// The times are from the start of the profile.
struct MemoryProfile
{
    // A sample: about every interval bytes allocated, the last object allocated stands for them all.
    struct Allocation
    {
        // Who allocated, in Profile::nodes.
        std::uint32_t node = 0;
        // Of the object, in types.
        std::uint32_t type = 0;
        std::uint64_t bytes = 0;
        std::chrono::microseconds time{};
        // When the collector freed the object, NEVER when it was still in use at the end.
        std::chrono::microseconds freed = NEVER;
    };
    static constexpr std::chrono::microseconds NEVER{-1};

    // What happened in a short while that starts at time (the ones where nothing did are left out).
    struct Point
    {
        std::chrono::microseconds time{};
        // The memory of the objects at the end of it, and the most there was. The garbage not freed yet is in it.
        std::uint64_t bytes = 0;
        std::uint64_t most = 0;
        std::uint64_t allocated = 0;
        // The garbage collector: its time, its longest pause, the cycles that ended.
        std::chrono::nanoseconds collector{};
        std::chrono::nanoseconds pause{};
        std::uint32_t cycles = 0;
    };

    // 0: the memory was not recorded.
    std::uint64_t interval = 0;
    std::vector<std::string> types;
    std::vector<Allocation> allocations;
    std::vector<Point> points;
    // How long a point lasts.
    std::chrono::microseconds step{};
    std::chrono::microseconds duration{};
    std::uint64_t allocated = 0;
    std::uint64_t peak = 0;
    std::chrono::microseconds peakTime{};
    // Of the objects still in use at the end, without the garbage.
    std::uint64_t end = 0;
    std::chrono::nanoseconds collector{};
    std::chrono::nanoseconds pause{};
    std::uint64_t cycles = 0;
};

struct ProfileOptions
{
    static constexpr std::chrono::microseconds DEFAULT_INTERVAL{1000};
    static constexpr std::uint64_t DEFAULT_MEMORY_INTERVAL = std::uint64_t(1) << 16;

    // How often the stack of the program is recorded.
    std::chrono::microseconds interval = DEFAULT_INTERVAL;
    // Every call measured, at its start and at its end, instead of the samples: exact counts, but the measure slows the
    // program down, and the small functions most of all.
    bool calls = false;
    // T94: false: only the memory.
    bool time = true;
    // T94: the bytes allocated between two samples of the memory; 0: the memory is not recorded.
    std::uint64_t memoryInterval = 0;
    // T94: called on the thread of the program at most every progressInterval while it works, with what was recorded so far
    // and the points of the memory since the call before: who shows a program that runs. Its time is not in the profile.
    std::function<void(const Profile& profile, std::span<const MemoryProfile::Point> recent)> onProgress;
    std::chrono::microseconds progressInterval{500000};
};

// The tree of the calls. A node is a function at a line, called from its parent (the function that called it, at the line
// of the call): the same function called from two places has two nodes.
struct Profile
{
    static constexpr std::uint32_t NONE = 0xFFFFFFFF;

    struct File
    {
        // As in the diagnostics, and where it is (empty when unknown).
        std::string name;
        std::string path;

        bool operator==(const File&) const = default;
    };

    struct Function
    {
        enum class Kind : std::uint8_t {
            // The top level of the program (`<script>`) or of a compiled library (`<geometry>`).
            Script,
            Function,
            // A function of the host (`strings::split`), an operation of the containers (`list.sort`).
            Native,
            Container,
            Collector,
            // No code of the program was running: the time between two calls of the application.
            Host,
            // The calls left out of a very deep stack.
            Cut
        };

        std::string name;
        Kind kind = Kind::Function;
        // Its time is a wait, not work (`time::sleep`, `io::readLine`): kept apart from the time of the program.
        bool waits = false;
        // Where it is declared, or its first line (0-based; -1: unknown), in files.
        std::int32_t file = -1;
        std::int32_t line = -1;

        bool operator==(const Function&) const = default;
    };

    struct Node
    {
        std::uint32_t function = 0;
        // NONE for the first function of a stack. A parent comes before its children.
        std::uint32_t parent = NONE;
        // The line that was running (0-based; -1: unknown, and always with ProfileOptions::calls).
        std::int32_t line = -1;
        // The time in the function itself, at this line.
        std::chrono::nanoseconds self{};
        // The samples taken here; with ProfileOptions::calls, the calls.
        std::uint64_t count = 0;
    };

    // The samples in the order of the time: the node that was running, and for how long. None with ProfileOptions::calls.
    struct Sample
    {
        std::uint32_t node = 0;
        std::uint32_t microseconds = 0;
    };

    bool calls = false;
    std::chrono::microseconds interval{};
    std::vector<File> files;
    std::vector<Function> functions;
    std::vector<Node> nodes;
    std::vector<Sample> samples;
    // T94.
    bool time = true;
    MemoryProfile memory;

    // Adds the time of another profile, taken with the same options (the programs of several files of tests).
    void add(const Profile& other);
};

// The time of the functions and of the lines: self, in the function or line itself; total, also in what it called (once,
// for a function that calls itself). The waits are not in them.
struct ProfileSummary
{
    struct FunctionTime
    {
        // Index in Profile::functions.
        std::uint32_t function = 0;
        std::chrono::nanoseconds self{};
        std::chrono::nanoseconds total{};
        // 0 without ProfileOptions::calls.
        std::uint64_t calls = 0;
    };

    // self is also the time of the native functions and of the operations of the containers called by the line.
    struct LineTime
    {
        std::int32_t file = 0;
        std::int32_t line = 0;
        std::chrono::nanoseconds self{};
        std::chrono::nanoseconds total{};
    };

    // A function that waited, called at a line of the program (file and line -1 when unknown).
    struct Wait
    {
        std::uint32_t function = 0;
        std::int32_t file = -1;
        std::int32_t line = -1;
        std::chrono::nanoseconds time{};
    };

    // The time at work, and waiting.
    std::chrono::nanoseconds time{};
    std::chrono::nanoseconds waiting{};
    // The most expensive first: by self, then by total.
    std::vector<FunctionTime> functions;
    std::vector<LineTime> lines;
    std::vector<Wait> waits;
};

[[nodiscard]] ProfileSummary summarize(const Profile& profile);

// T94: who allocated the memory.
struct MemorySummary
{
    struct Bytes
    {
        // All of it, what was in use at the peak (Profile::memory.peakTime), and at the end.
        std::uint64_t allocated = 0;
        std::uint64_t peak = 0;
        std::uint64_t end = 0;
    };

    // The function that allocated, not the ones that called it.
    struct FunctionBytes : Bytes
    {
        std::uint32_t function = 0;
    };

    struct LineBytes : Bytes
    {
        std::int32_t file = 0;
        std::int32_t line = 0;
    };

    struct TypeBytes : Bytes
    {
        std::uint32_t type = 0;
    };

    // The ones that allocated the most first.
    std::vector<FunctionBytes> functions;
    std::vector<LineBytes> lines;
    std::vector<TypeBytes> types;
};

[[nodiscard]] MemorySummary summarizeMemory(const Profile& profile);

// T94: the objects of a type that are in use (VirtualMachine::memoryByType()).
struct TypeMemory
{
    std::string type;
    std::uint64_t objects = 0;
    std::uint64_t bytes = 0;
};

// The summary for a person: at most count functions and lines; of the time, then of the memory.
[[nodiscard]] std::string profileText(const Profile& profile, std::size_t count = 10);
[[nodiscard]] std::string memoryText(const Profile& profile, std::size_t count = 10);

// U37: where a function of the program is (VirtualMachine::placeOf()): its name as in Profile, the file as in the
// diagnostics and its path (empty when unknown), the line from 1 (0: unknown).
struct FunctionPlace
{
    std::string name;
    std::string file;
    std::string path;
    std::int32_t line = 0;
};

// A `.cpuprofile`, whose member `ikizama` is the whole summary (docs/tools.md, "The profile of the time"). U37: members is
// what the application adds to it, as JSON without braces (`"frames":{...}`).
[[nodiscard]] std::string cpuProfile(const Profile& profile, const std::string& members = {});

// T94: a `.heapprofile`, the bytes allocated by the calls; its member `ikizama` has the memory in the time and the samples
// (docs/tools.md, "The profile of the memory").
[[nodiscard]] std::string heapProfile(const Profile& profile);
// That member alone, a JSON object.
[[nodiscard]] std::string memoryJson(const Profile& profile);

// T94: a line of JSON for who shows a program that runs (ProfileOptions::onProgress): the summary with at most count
// functions and lines, and the recent points.
[[nodiscard]] std::string progressLine(const Profile& profile,
                                       std::span<const MemoryProfile::Point> recent,
                                       std::size_t count = 30,
                                       const std::string& members = {});

} // namespace vm
} // namespace core
} // namespace ikizama
