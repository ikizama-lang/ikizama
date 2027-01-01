#pragma once

// T93: what records a Profile while the VM runs. The VM says which code is running (VirtualMachine::profileSample(), ...);
// this keeps the tree of the calls and the time.

#include <ikizama/core/vm/heap.h>
#include <ikizama/core/vm/profile.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/opcode.h>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace ikizama {
namespace core {
namespace vm {

class Profiler final : public HeapWatch
{
public:
    using Clock = std::chrono::steady_clock;

    // The stack recorded has at most so many functions: of a deeper one, the outermost half and the innermost one.
    static constexpr std::size_t MAX_DEPTH = 256;

    // A function of the stack and the line it is at (0-based, -1 unknown).
    struct Place
    {
        std::uint32_t function = 0;
        std::int32_t line = -1;
    };

    // A native function that is running, called by the function of the program at a level of the stack (0: the outermost).
    struct Native
    {
        const ::ikizama::core::common::NativeFunction* function = nullptr;
        std::size_t level = 0;
    };

    // Without ProfileOptions::calls, a thread sets due once every interval. T94: watches heap when the memory is recorded.
    Profiler(const ProfileOptions& options, std::atomic<bool>& due, Heap& heap);
    ~Profiler() override;
    Profiler(const Profiler&) = delete;
    Profiler& operator=(const Profiler&) = delete;

    [[nodiscard]] bool calls() const
    {
        return m_profile.calls;
    }

    // T94: whether there are samples of the time, and of the memory.
    [[nodiscard]] bool samplesTime() const
    {
        return m_options.time && !m_options.calls;
    }
    [[nodiscard]] bool recordsMemory() const
    {
        return m_options.memoryInterval != 0;
    }

    // The files of the program that starts now, by file id (paths may be shorter).
    void startProgram(std::vector<Profile::File> files);
    // The code of some functions changed: nothing known by its address holds any more.
    void forget();

    // The functions of the stacks.
    [[nodiscard]] std::uint32_t functionOf(const ::ikizama::core::common::Function& function, std::int32_t fileOffset);
    [[nodiscard]] std::uint32_t functionOf(const ::ikizama::core::common::NativeFunction& function);
    // NONE for an operation too small to have a name of its own (an index, the length).
    [[nodiscard]] std::uint32_t functionOf(::ikizama::core::common::ContainerOperation operation);
    [[nodiscard]] std::uint32_t special(Profile::Function::Kind kind);
    // The line of an instruction (its address), -1 when unknown.
    [[nodiscard]] std::int32_t lineOf(const ::ikizama::core::common::Chunk& chunk, const ikibyte_t* ip);

    // Samples: the time since the last one was spent in this stack, outermost first.
    void sample(std::span<const Place> stack);
    // U37: a run called by the application starts, and ends. An application may call thousands of functions of a few
    // microseconds between two samples (the bindings of a frame): such a run takes no sample of its own, only the time spent
    // out of the program is kept apart, and the time of the run goes into the next sample.
    void enter();
    // Whether the end of the run is worth a sample: one is due, or the runs since the last one took an
    // interval together, or there is none yet.
    [[nodiscard]] bool endsWithSample() const;
    void leave();

    // T94: a sample of the memory: the bytes allocated since the last one, by this stack; the objects among which they are
    // shared (allocated), else the last one allocated.
    void allocated(std::span<const Place> stack,
                   std::span<::ikizama::core::common::ikiobject* const> objects,
                   const std::function<std::string(const ::ikizama::core::common::ikiobject*)>& typeOf);
    void freed(const ::ikizama::core::common::ikiobject* object) override;
    void collected(std::chrono::nanoseconds pause) override;
    // The program has ended: what a whole collection (collect) leaves is in use at the end. Again after another run.
    void endMemory(const std::function<void()>& collect);
    [[nodiscard]] bool memoryEnded() const
    {
        return m_memoryEnded;
    }
    void reopenMemory()
    {
        m_memoryEnded = false;
    }

    // T94: calls ProfileOptions::onProgress when it is time to; sooner when the program is about to wait, which may take
    // long; always when it is stopped.
    enum class Progress {
        Working,
        Waiting,
        Stopped
    };
    void progress(Progress state = Progress::Working);
    // The time that passes in between is not of the program (it is stopped by a debugger).
    void pause();
    void unpause();

    // Every call. start() and end() of the runs: the time between them does not count.
    struct Open
    {
        std::uint32_t node = 0;
        // The level of the function in the stack of the calls; a native one, the level of the function that called it.
        std::size_t level = 0;
        // nullptr for a native function.
        const ::ikizama::core::common::Function* function = nullptr;
    };
    void start();
    void end();
    // The time up to now goes to the function that is running.
    void account();
    // The time goes on from now: the one of the measure itself does not count.
    void resume()
    {
        m_last = Clock::now();
    }
    void open(std::uint32_t function, std::size_t level, const ::ikizama::core::common::Function* running);
    [[nodiscard]] std::vector<Open>& opened()
    {
        return m_open;
    }

    // The table of handlers that takes the samples (IKIZAMA_DISPATCH in virtualmachine.cpp), as long as an ikibyte_t can
    // tell; put into the table of the loop, from now on, when a sample is due.
    using Table = std::array<const void*, 256>;
    [[nodiscard]] Table& samplingTable()
    {
        return m_samplingTable;
    }
    void sampleThrough(std::atomic<const void* const*>& table)
    {
        m_table.store(&table, std::memory_order_release);
    }

    [[nodiscard]] std::vector<Native>& natives()
    {
        return m_natives;
    }
    // The room for a stack, reused.
    [[nodiscard]] std::vector<Place>& stack()
    {
        return m_stack;
    }

    // What was recorded so far.
    [[nodiscard]] const Profile& profile() const
    {
        return m_profile;
    }
    // The end: nothing is recorded any more.
    [[nodiscard]] Profile take();
    // T94: since the start, without the pauses.
    [[nodiscard]] std::chrono::microseconds now() const;
    // U37: files are the ones of the program, from the first one.
    [[nodiscard]] static FunctionPlace placeOf(const ::ikizama::core::common::Function& function,
                                               std::int32_t fileOffset,
                                               const std::vector<Profile::File>& files);

private:
    [[nodiscard]] std::uint32_t intern(Profile::Function function);
    [[nodiscard]] std::uint32_t nodeOf(std::uint32_t parent, std::uint32_t function, std::int32_t line);
    void watch(std::chrono::microseconds interval);
    void stopThread();
    [[nodiscard]] std::uint32_t nodeOf(std::span<const Place> stack);
    [[nodiscard]] std::uint64_t nextSample();
    // The point of the present, in the history and in the recent ones.
    void endFreed();
    // U37: a sample with its time.
    void addSample(std::uint32_t node, std::chrono::nanoseconds time);
    void addOutside();
    // Time that is not of the profile.
    void skip(std::chrono::nanoseconds time);
    void addPoint(std::uint64_t allocated, std::chrono::nanoseconds pause, std::uint32_t cycles);

    struct NodeKey
    {
        std::uint32_t parent;
        std::uint32_t function;
        std::int32_t line;
        bool operator==(const NodeKey&) const = default;
    };
    struct NodeHash
    {
        std::size_t operator()(const NodeKey& key) const
        {
            auto hash = (static_cast<std::uint64_t>(key.parent) << 32 | key.function) * 0x9E3779B97F4A7C15u;
            hash ^= hash >> 32;
            hash = (hash + static_cast<std::uint32_t>(key.line)) * 0xD6E8FEB86659FD93u;
            return static_cast<std::size_t>(hash ^ hash >> 32);
        }
    };

    // The points of the memory kept: with more, every two become one that lasts twice as long.
    static constexpr std::size_t MAX_POINTS = 2048;
    static constexpr std::chrono::microseconds FIRST_STEP{1000};
    static constexpr std::chrono::microseconds RECENT_STEP{25000};
    // The samples of the memory after which they become rarer, so that a program that runs for hours does not fill it.
    static constexpr std::size_t MANY_ALLOCATIONS = std::size_t(1) << 16;

    ProfileOptions m_options;
    Heap& m_heap;
    Profile m_profile;
    std::unordered_map<NodeKey, std::uint32_t, NodeHash> m_nodes;
    // By name, kind and place; then by address, for the code that is running.
    std::unordered_map<std::string, std::uint32_t> m_functions;
    std::unordered_map<const void*, std::uint32_t> m_functionAt;
    std::unordered_map<const ikibyte_t*, std::int32_t> m_lineAt;
    // The first file of the running program in Profile::files.
    std::int32_t m_firstFile = 0;
    std::vector<Native> m_natives;
    std::vector<Place> m_stack;
    std::vector<Open> m_open;
    Clock::time_point m_last;
    // U37: the end of the last run; since the last sample, the time out of the program, and the one
    // of the runs that have ended.
    Clock::time_point m_left;
    std::chrono::nanoseconds m_outside{};
    std::chrono::nanoseconds m_carried{};
    // The place of the last sample of the program.
    std::uint32_t m_lastNode = Profile::NONE;
    // The part of a microsecond left out of the samples so far.
    std::chrono::nanoseconds m_rest{};

    // T94.
    Clock::time_point m_start;
    Clock::time_point m_pausedAt;
    std::chrono::nanoseconds m_paused{};
    std::uint64_t m_allocatedBefore = 0;
    std::uint64_t m_lastSampled = 0;
    std::uint64_t m_lastPoint = 0;
    std::uint64_t m_cyclesBefore = 0;
    std::uint64_t m_memoryInterval = 0;
    std::uint64_t m_random = 0x9E3779B97F4A7C15u;
    // The samples of the objects in use, by object.
    std::unordered_map<const ::ikizama::core::common::ikiobject*, std::vector<std::uint32_t>> m_alive;
    // The samples of the ones deleted by a sweep that is not over.
    std::vector<std::uint32_t> m_freed;
    std::unordered_map<std::string, std::uint32_t> m_types;
    std::vector<MemoryProfile::Point> m_recent;
    bool m_memoryEnded = false;
    // The collection at the end is of the profile, not of the program.
    bool m_closing = false;
    Clock::time_point m_lastProgress;

    std::atomic<bool>& m_due;
    Table m_samplingTable{};
    std::atomic<std::atomic<const void* const*>*> m_table{nullptr};
    std::mutex m_mutex;
    std::condition_variable m_wake;
    // The thread runs, the thread must end.
    bool m_watching = false;
    bool m_ended = false;
    std::thread m_thread;
};

} // namespace vm
} // namespace core
} // namespace ikizama
