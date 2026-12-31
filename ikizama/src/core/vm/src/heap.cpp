#include <ikizama/core/vm/heap.h>

#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/platform.h>

#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <cassert>
#include <limits>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

namespace {

// T79: gives the traced values of the data of an instance of the host to a function.
template <typename F>
class FunctionTracer final : public Tracer
{
public:
    explicit FunctionTracer(F& f) : m_f(f)
    {
    }

protected:
    void mark(const Constant& value) override
    {
        m_f(value);
    }

private:
    F& m_f;
};

// Calls f with every value (Constant) and object (ikiobject*) that object refers to.
template <typename F>
void forEachReference(const ikiobject* object, F&& f)
{
    const auto objectValue = [](const ikiobject* o) {
        Constant c = createConstant();
        c.p.data.type = ConstantType::IkiObject;
        c.p.data.as.ikiObject = const_cast<ikiobject*>(o);
        return c;
    };

    switch (object->type()) {
        case IkiObjectType::Closure:
            for (const auto* upvalue : object->toClosure()->upvalues()) {
                f(objectValue(upvalue));
            }

            break;
        case IkiObjectType::Instance: {
            const auto* instance = static_cast<const Instance*>(object);
            // T34: the class object of the instance (its methods).
            f(objectValue(instance->classObject()));

            for (const auto& field : instance->fields()) {
                f(field);
            }

            break;
        }
        case IkiObjectType::ClassObject:
            for (const auto& method : static_cast<const ClassObject*>(object)->methods()) {
                f(method);
            }

            break;
        case IkiObjectType::List:
        case IkiObjectType::Heap:
            for (const auto& item : static_cast<const ListObject*>(object)->items()) {
                f(item);
            }

            break;
        case IkiObjectType::Deque:
            // T35.
            for (const auto& item : static_cast<const DequeObject*>(object)->items()) {
                f(item);
            }

            break;
        case IkiObjectType::Tuple:
            for (const auto& item : static_cast<const TupleObject*>(object)->items()) {
                f(item);
            }

            break;
        case IkiObjectType::Map:
        case IkiObjectType::Set:
            for (const auto& [key, value] : static_cast<const MapObject*>(object)->slots()) {
                f(key);
                f(value);
            }

            break;
        case IkiObjectType::BoundMethod: {
            const auto* bound = static_cast<const BoundMethod*>(object);
            f(bound->method());
            f(bound->receiver());
            break;
        }
        case IkiObjectType::Upvalue:
            // An open upvalue refers to a stack slot, which is a root by itself.
            if (const auto* upvalue = object->toUpvalue(); upvalue->isClosed()) {
                f(upvalue->closedValue());
            }
            else if (const auto* generator = upvalue->parkedIn()) {
                // T43: a parked upvalue refers to a slot of the frame saved in its generator.
                f(objectValue(generator));
            }

            break;
        case IkiObjectType::HostInstance: {
            // T79: the values of the scripts that the data holds.
            const auto* instance = static_cast<const HostInstance*>(object);

            if (instance->klass()->isTraced() && instance->data()) {
                FunctionTracer<F> tracer(f);
                instance->klass()->traceData(instance->data().get(), tracer);
            }

            break;
        }
        case IkiObjectType::Generator: {
            // T43.
            const auto* generator = static_cast<const GeneratorObject*>(object);
            f(generator->value);

            if (generator->closure) {
                f(objectValue(generator->closure));
            }

            for (const auto& slot : generator->frame) {
                f(slot);
            }

            for (const auto* upvalue : generator->parked) {
                f(objectValue(upvalue));
            }

            if (generator->source) {
                f(objectValue(generator->source));
            }

            f(generator->function);
            break;
        }
        default:
            // Strings, functions, native functions, class descriptors, errors: no references to the heap.
            break;
    }
}

// An instance of the host whose class lists the values that its data holds.
bool isTracedByHost(const ikiobject* object)
{
    return object->type() == IkiObjectType::HostInstance &&
           static_cast<const HostInstance*>(object)->klass()->isTraced();
}

} // namespace

// The steps run with collecting() true (nothing may be allocated nor run, not even by a finalizer), and with the
// handles of the host shading their values while a marking is in progress.
class Heap::Collecting
{
public:
    explicit Collecting(Heap& heap) : m_heap(heap), m_start(std::chrono::steady_clock::now())
    {
        m_heap.m_collecting = true;
        m_heap.m_grown = nullptr;
    }

    ~Collecting()
    {
        m_heap.m_references.setMarking(m_heap.m_phase == Phase::Propagate ? &m_heap.m_gray : nullptr);
        m_heap.m_bytesAfterStep = m_heap.m_objects.bytes();
        m_heap.updateTrigger();
        m_heap.m_collecting = false;
        auto& statistics = m_heap.m_statistics;
        const auto elapsed = std::chrono::steady_clock::now() - m_start;
        ++statistics.steps;
        statistics.total += elapsed;
        statistics.longestStep = std::max<std::chrono::nanoseconds>(statistics.longestStep, elapsed);

        if (m_heap.m_watch) {
            m_heap.m_watch->collected(elapsed);
        }
    }

    Collecting(const Collecting&) = delete;
    Collecting& operator=(const Collecting&) = delete;

private:
    Heap& m_heap;
    std::chrono::steady_clock::time_point m_start;
};

Heap::Stress Heap::stressOfEnvironment()
{
    static const auto mode = [] {
        const auto value = common::platform::environmentVariable("IKIZAMA_GC_STRESS").value_or("0");
        return value == "1" ? Stress::Incremental : value == "full" ? Stress::Full : Stress::Off;
    }();
    return mode;
}

Heap::~Heap()
{
    m_collecting = true;
    m_references.setMarking(nullptr);
    m_references.detachAll();
}

void Heap::grayAgain(ikiobject* object)
{
    object->markAs(GarbageMarkType::GRAY);
    m_grayAgain.push_back(object);
}

void Heap::step(const RootMarker& markRoots)
{
    if (m_collecting) {
        return;
    }

    m_statistics.peakBytes = std::max(m_statistics.peakBytes, m_objects.bytes());

    if (m_stress == Stress::Full) {
        std::ignore = collect(markRoots);
        return;
    }

#ifndef NDEBUG
    // The program ran since the last step: its writes must have kept the colors (before the atomic phase, which would
    // hide a missing barrier by freeing the object, maybe never read again).
    constexpr std::size_t CHECKED_PER_STEP = 512;

    if (m_stress == Stress::Incremental && ++m_unchecked * CHECKED_PER_STEP >= m_objects.size()) {
        m_unchecked = 0;

        if (const auto violation = checkColors()) {
            throw std::logic_error("garbage collector: " + *violation);
        }
    }
#endif

    Collecting collecting(*this);
    auto work = static_cast<std::ptrdiff_t>(STRESS_WORK);

    if (m_stress == Stress::Off) {
        // The bytes allocated since the last step of the cycle (the first step of a cycle: STEP_SIZE).
        const auto allocated =
            m_phase != Phase::Idle && m_objects.bytes() > m_bytesAfterStep ? m_objects.bytes() - m_bytesAfterStep : 0;
        work = static_cast<std::ptrdiff_t>(std::max(allocated, STEP_SIZE) / 100 * STEP_MULTIPLIER);
    }

    if (m_phase == Phase::Idle) {
        startCycle(markRoots);
    }

    if (m_phase == Phase::Propagate) {
        work = propagate(work);

        if (m_gray.empty()) {
            atomic(markRoots);
        }
    }

    if (m_phase == Phase::Sweep && work > 0) {
        sweep(work);
    }
}

std::size_t Heap::collect(const RootMarker& markRoots)
{
    if (m_collecting) {
        return 0;
    }

    std::size_t freed = 0;
    {
        Collecting collecting(*this);

        if (m_phase != Phase::Idle) {
            const auto before = m_statistics.freed;
            completeCycle(markRoots);
            freed += m_statistics.freed - before;
        }

        const auto before = m_statistics.freed;
        startCycle(markRoots);
        completeCycle(markRoots);
        freed += m_statistics.freed - before;
    }
    return freed;
}

void Heap::finishSweep()
{
    if (m_phase != Phase::Sweep || m_collecting) {
        return;
    }

    Collecting collecting(*this);
    sweep(std::numeric_limits<std::ptrdiff_t>::max());
}

void Heap::startCycle(const RootMarker& markRoots)
{
    // T40: every object of the heap is white here: new objects are made white and the sweep of the last cycle made the
    // survivors white again (no pass over all the objects before marking).
    m_gray.clear();
    m_grayAgain.clear();
    m_hosts.clear();
    m_markedBytes = 0;
    m_phase = Phase::Propagate;
    markRoots();
}

std::ptrdiff_t Heap::propagate(std::ptrdiff_t work)
{
    // Iterative tracing: long chains of closures and upvalues must not exhaust the native stack.
    while (work > 0 && !m_gray.empty()) {
        auto* object = m_gray.back();
        m_gray.pop_back();
        work -= static_cast<std::ptrdiff_t>(trace(object));
    }

    return work;
}

std::size_t Heap::trace(ikiobject* object)
{
    object->markAs(GarbageMarkType::BLACK);
    forEachReference(object, [this](const Constant& value) { mark(value); });

    if (isTracedByHost(object)) {
        m_hosts.push_back(object);
    }

    const auto bytes = object->memorySize();
    m_markedBytes += bytes;
    return bytes;
}

void Heap::atomic(const RootMarker& markRoots)
{
    // The roots again (the stack has no barrier), the objects written since they were traced, the instances of the host
    // (the ones traced from here on see their data as it is), and what they reach.
    markRoots();
    m_gray.insert(m_gray.end(), m_grayAgain.begin(), m_grayAgain.end());
    m_grayAgain.clear();

    for (const auto* host : m_hosts) {
        forEachReference(host, [this](const Constant& value) { mark(value); });
    }

    m_hosts.clear();
    propagate(std::numeric_limits<std::ptrdiff_t>::max());

    // T79: before the finalizers (the deleters of the data of the host) run.
    m_references.setMarking(nullptr);
    m_references.clearUnmarked();

    m_objects.beginSweep();
    m_phase = Phase::Sweep;
}

void Heap::sweep(std::ptrdiff_t work)
{
    const auto count = static_cast<std::size_t>(work) / SWEEP_COST + 1;
    const auto isGarbage = [](ikiobject* object) {
        if (object->mark() == GarbageMarkType::WHITE) {
            return true;
        }

        object->markAs(GarbageMarkType::WHITE); // for the next cycle
        return false;
    };
    const auto before = m_objects.bytes();
    const bool done =
        !m_watch ? m_objects.sweepSome(count, isGarbage) : m_objects.sweepSome(count, [&](ikiobject* object) {
            const bool garbage = isGarbage(object);

            if (garbage && object->m_watched) {
                m_watch->freed(object);
            }

            return garbage;
        });

    if (done) {
        // The count of the bytes is right again: what it lost is not a new allocation.
        m_dropped += before - m_objects.bytes();
        finishCycle();
    }
}

void Heap::finishCycle()
{
    m_statistics.freed += m_objects.freed();
    ++m_statistics.cycles;
    m_threshold = std::max(INITIAL_THRESHOLD, m_objects.bytes() / 100 * PAUSE);
    m_phase = Phase::Idle;
}

void Heap::completeCycle(const RootMarker& markRoots)
{
    if (m_phase == Phase::Propagate) {
        propagate(std::numeric_limits<std::ptrdiff_t>::max());
        atomic(markRoots);
    }

    if (m_phase == Phase::Sweep) {
        sweep(std::numeric_limits<std::ptrdiff_t>::max());
    }
}

void Heap::updateTrigger()
{
    if (m_stress != Stress::Off) {
        // Any allocation.
        m_trigger = m_objects.bytes() + 1;
    }
    else if (m_phase == Phase::Idle) {
        m_trigger = m_threshold;
    }
    else {
        m_trigger = m_objects.bytes() + STEP_SIZE;
    }

    if (m_byteLimit != 0) {
        m_trigger = std::min(m_trigger, m_byteLimit + 1);
    }

    m_stepTrigger = m_trigger;

    if (m_sampleAt != NEVER) {
        const auto left = m_sampleAt > allocated() ? m_sampleAt - allocated() : 0;
        m_trigger = std::min(m_trigger, m_objects.bytes() + static_cast<std::size_t>(left));
    }
}

std::optional<std::string> Heap::checkColors() const
{
    if (m_phase != Phase::Propagate) {
        return std::nullopt;
    }

    for (const auto* object : m_objects) {
        if (object->mark() != GarbageMarkType::BLACK || isTracedByHost(object)) {
            continue;
        }

        std::optional<std::string> violation;
        forEachReference(object, [&](const Constant& value) {
            if (!violation && value.p.data.type == ConstantType::IkiObject && value.p.data.as.ikiObject &&
                value.p.data.as.ikiObject->mark() == GarbageMarkType::WHITE) {
                violation = "a black " + std::string(magic_enum::enum_name(object->type())) + " refers to a white " +
                            std::string(magic_enum::enum_name(value.p.data.as.ikiObject->type()));
            }
        });

        if (violation) {
            return violation;
        }
    }

    return std::nullopt;
}
