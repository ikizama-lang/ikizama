#pragma once

#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/hostreference.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ikizama {
namespace core {
namespace vm {

// The objects allocated while a program runs (strings built at run time, closures, upvalues, instances, containers).
// They are owned by the heap, which belongs to the VM, and are freed by the garbage collector or when the heap is
// destroyed. The objects of the constant pools are owned by their chunks and are never collected.
//
// T47: the collector is incremental (tri-color marking, as in Lua 5.1+): a cycle is spread over small steps that run
// while the program allocates, so the pauses are short whatever the size of the heap.
// - Idle: the cycle starts when the bytes of the objects reach PAUSE percent of the bytes alive after the last one.
// - Propagate: the roots are marked gray, then each step traces some gray objects (their references become gray, they
//   become black). The program goes on between the steps: a write of a reference into a black object goes through
//   barrier(), which makes the object gray again (it is traced again at the end): so a black object never refers to a
//   white one. The value stack is not a heap object and has no barrier: the roots are marked again at the end.
// - Atomic (in one step, at the end of the marking): the roots again, the objects made gray again, the handles of the
//   host to the white objects emptied.
// - Sweep: each step deletes some white objects and makes the black ones white again; the objects allocated meanwhile
//   are not visited (they are white, alive until the next cycle).
// A step does STEP_MULTIPLIER percent of the bytes allocated since the last one as work (tracing an object costs its
// bytes, sweeping one SWEEP_COST), so a cycle ends before the heap grows much.
//
// The VM drives it: step() and collect() take the function that marks its roots (mark(value) / mark(object)).
// T94: what follows the memory of a program (the profiler).
class HeapWatch
{
public:
    virtual ~HeapWatch() = default;
    // An object with m_watched is about to be deleted.
    virtual void freed(const ::ikizama::core::common::ikiobject* object) = 0;
    // The collector has worked, for so long: the program was paused.
    virtual void collected(std::chrono::nanoseconds pause) = 0;
};

class Heap
{
public:
    enum class Phase : unsigned char {
        Idle,
        Propagate,
        Sweep
    };

    // The stress modes of the tests (IKIZAMA_GC_STRESS): a step of the incremental collector after every allocating
    // instruction (with the colors checked in Debug builds), or a whole collection.
    enum class Stress : unsigned char {
        Off,
        Incremental,
        Full
    };

    // The mode asked by the environment variable IKIZAMA_GC_STRESS (`1` or `full`), read once: a new machine starts with
    // it, whatever makes it (T91: also the tools and the applications of the GUI).
    [[nodiscard]] static Stress stressOfEnvironment();

    // Bytes that start the first cycle.
    static constexpr std::size_t INITIAL_THRESHOLD = std::size_t(1) << 20;
    // A cycle starts when the bytes reach PAUSE percent of the bytes alive after the last one.
    static constexpr std::size_t PAUSE = 200;
    // Bytes allocated between two steps of a cycle.
    static constexpr std::size_t STEP_SIZE = std::size_t(1) << 14;
    // The work of a step, in percent of the bytes allocated since the last one.
    static constexpr std::size_t STEP_MULTIPLIER = 400;
    // The work of sweeping an object (tracing one costs its bytes).
    static constexpr std::size_t SWEEP_COST = 32;
    // The work of a step in the stress mode Incremental: a few objects.
    static constexpr std::size_t STRESS_WORK = 64;

    // What the collector did (T47: `ikizama-dev run --gc-stats`, the benchmarks of the pauses).
    struct Statistics
    {
        std::uint64_t cycles = 0;
        std::uint64_t steps = 0;
        std::uint64_t freed = 0;
        // The time spent in the steps, the longest step (a pause of the program).
        std::chrono::nanoseconds total{};
        std::chrono::nanoseconds longestStep{};
        // The most bytes in use when a step ran.
        std::size_t peakBytes = 0;
    };

    using RootMarker = std::function<void()>;

    Heap() = default;
    // T79: the handles of the host become empty before the objects go (their finalizers see them empty).
    ~Heap();
    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    template <typename T, typename... Args>
    T* allocate(Args&&... args)
    {
        auto* object = new T(std::forward<Args>(args)...);
        m_objects.push_back(object);
        return object;
    }

    // An object made by the caller (T40: Instance::create()), owned by the heap from now on.
    template <typename T>
    T* adopt(T* object)
    {
        m_objects.push_back(object);
        return object;
    }

    // The list that receives the objects allocated by the constant operations (e.g. string concatenation). T47: not
    // to be iterated while a sweep is in progress (finishSweep() first).
    [[nodiscard]] ::ikizama::core::common::GarbageObjectsListType& objects()
    {
        return m_objects;
    }

    [[nodiscard]] std::size_t size() const
    {
        return m_objects.size();
    }

    // Approximate bytes of the objects (T45; T47: also the growth of the containers, counted by grew()). During a sweep
    // it still counts the garbage not deleted yet.
    [[nodiscard]] std::size_t bytes() const
    {
        return m_objects.bytes();
    }

    // T47: a container grew by bytes (items added): counted for the pace of the collector and the memory limit.
    void grew(std::size_t bytes, ::ikizama::core::common::ikiobject* container = nullptr)
    {
        m_objects.grew(bytes);
        m_grown = container;
        m_sizeAtGrowth = m_objects.size();
    }

    // T94: a watch, or nullptr. sampleDue() is true, and the VM comes to collectIfNeeded(), once as many bytes as asked by
    // sampleAfter() have been allocated.
    void setWatch(HeapWatch* watch)
    {
        m_watch = watch;
        m_sampleAt = NEVER;
        updateTrigger();
    }

    void sampleAfter(std::uint64_t bytes)
    {
        m_sampleAt = allocated() + bytes;
        updateTrigger();
    }

    [[nodiscard]] bool sampleDue() const
    {
        return m_sampleAt != NEVER && allocated() >= m_sampleAt;
    }

    // All the bytes allocated so far, also of what is gone.
    [[nodiscard]] std::uint64_t allocated() const
    {
        return m_dropped + m_objects.bytes();
    }

    // The container that grew, when nothing was allocated since, else the last object allocated; nullptr when the
    // collector has worked since.
    [[nodiscard]] ::ikizama::core::common::ikiobject* lastAllocated() const
    {
        if (m_grown && m_sizeAtGrowth == m_objects.size()) {
            return m_grown;
        }

        const auto all = m_objects.since(0);
        return all.empty() ? nullptr : all.back();
    }

    // T45: with a memory limit, a step runs as soon as the objects exceed it (0: no limit); the VM then collects
    // everything and checks the limit.
    void setByteLimit(std::size_t bytes)
    {
        m_byteLimit = bytes;
        updateTrigger();
    }

    void setStressMode(Stress mode)
    {
        m_stress = mode;
        updateTrigger();
    }

    [[nodiscard]] Stress stressMode() const
    {
        return m_stress;
    }

    // Whether the VM should call step(): enough was allocated since the last step (in stress mode: anything), or the
    // memory limit is exceeded.
    [[nodiscard]] bool shouldStep() const
    {
        return m_objects.bytes() >= m_trigger;
    }

    // T94: the same without the samples of a watch, which also make shouldStep() true.
    [[nodiscard]] bool stepDue() const
    {
        return m_objects.bytes() >= m_stepTrigger;
    }

    [[nodiscard]] Phase phase() const
    {
        return m_phase;
    }

    // T47: the write barrier. Called after a reference was written into object (a field, an item, an upvalue, the
    // frame of a generator), before anything can run a step: a black object becomes gray again, traced again at the
    // end of the marking.
    void barrier(::ikizama::core::common::ikiobject* object)
    {
        if (object->mark() == ::ikizama::core::common::GarbageMarkType::BLACK && m_phase == Phase::Propagate)
            [[unlikely]] {
            grayAgain(object);
        }
    }

    // T79: the handles of the host (TracedValue, WeakValue) to the objects of the heap.
    [[nodiscard]] ::ikizama::core::common::HostReferences& references()
    {
        return m_references;
    }

    // T79: while the collector works (also while the finalizers of the objects it frees run): nothing may be allocated
    // nor run.
    [[nodiscard]] bool collecting() const
    {
        return m_collecting;
    }

    // One step of the incremental collector (a whole collection in the stress mode Full). markRoots marks the roots
    // with mark(); it is called when a cycle starts and at its end.
    void step(const RootMarker& markRoots);

    // A whole collection: the cycle in progress is finished, then a new one runs from start to end (everything
    // unreachable now is freed); returns the number of freed objects.
    std::size_t collect(const RootMarker& markRoots);

    // The cycle in progress, if it is sweeping, finishes its sweep (then the objects can be iterated).
    void finishSweep();

    // Marks a root, or an object reached by the host (gray: its references are traced later).
    void mark(const ::ikizama::core::common::Constant& value)
    {
        if (value.p.data.type == ::ikizama::core::common::ConstantType::IkiObject) {
            mark(value.p.data.as.ikiObject);
        }
    }

    void mark(::ikizama::core::common::ikiobject* object)
    {
        // Gray and black objects are already reached; the objects of the constant pools are always black (they do not
        // refer to the objects of the heap).
        if (object && object->mark() == ::ikizama::core::common::GarbageMarkType::WHITE) {
            object->markAs(::ikizama::core::common::GarbageMarkType::GRAY);
            m_gray.push_back(object);
        }
    }

    // T47: the invariant of the colors while marking: no black object refers to a white one, but the instances of the
    // host, traced again at its end. The first violation found, described (checked in the stress mode Incremental of the
    // Debug builds: at every step of a small heap, now and then in a large one).
    [[nodiscard]] std::optional<std::string> checkColors() const;

    [[nodiscard]] const Statistics& statistics() const
    {
        return m_statistics;
    }

private:
    class Collecting;

    void grayAgain(::ikizama::core::common::ikiobject* object);
    void startCycle(const RootMarker& markRoots);
    // Traces gray objects while there is work; returns the work left.
    std::ptrdiff_t propagate(std::ptrdiff_t work);
    std::size_t trace(::ikizama::core::common::ikiobject* object);
    void atomic(const RootMarker& markRoots);
    // Sweeps while there is work; at the end of the sweep the cycle ends.
    void sweep(std::ptrdiff_t work);
    void finishCycle();
    // Runs the cycle in progress to its end.
    void completeCycle(const RootMarker& markRoots);
    void updateTrigger();

    ::ikizama::core::common::GarbageObjectsListType m_objects;
    // After the objects: destroyed first (~Heap() empties them before).
    ::ikizama::core::common::HostReferences m_references;
    // Marked objects whose references have not been traced yet.
    std::vector<::ikizama::core::common::ikiobject*> m_gray;
    // Black objects written during the marking (barrier()), traced again by the atomic phase.
    std::vector<::ikizama::core::common::ikiobject*> m_grayAgain;
    // T91: the instances of the host traced by the cycle in progress whose class has a trace function: traced again by the
    // atomic phase. The host changes what the function lists also without writing a handle (a vector of its data moves, a
    // child enters a tree), where there is no barrier.
    std::vector<::ikizama::core::common::ikiobject*> m_hosts;
    // The steps since the colors were checked (stress mode of the Debug builds).
    [[maybe_unused]] std::size_t m_unchecked = 0;
    Phase m_phase = Phase::Idle;
    Stress m_stress = Stress::Off;
    bool m_collecting = false;
    // Bytes that start the next cycle.
    std::size_t m_threshold = INITIAL_THRESHOLD;
    // Bytes that make shouldStep() true, and stepDue().
    std::size_t m_trigger = INITIAL_THRESHOLD;
    std::size_t m_stepTrigger = INITIAL_THRESHOLD;
    // The bytes after the last step (the work of a step is proportional to what was allocated since).
    std::size_t m_bytesAfterStep = 0;
    // The bytes of the objects traced by the cycle in progress.
    std::size_t m_markedBytes = 0;
    std::size_t m_byteLimit = 0;
    Statistics m_statistics;
    // T94. The bytes that the sweeps took away from the count of the objects; the value of allocated() of the next sample.
    static constexpr std::uint64_t NEVER = ~std::uint64_t(0);
    HeapWatch* m_watch = nullptr;
    std::uint64_t m_dropped = 0;
    std::uint64_t m_sampleAt = NEVER;
    ::ikizama::core::common::ikiobject* m_grown = nullptr;
    std::size_t m_sizeAtGrowth = 0;
};

} // namespace vm
} // namespace core
} // namespace ikizama
