// VirtualMachine: the profiles of the time (T93) and of the memory (T94).
#include <ikizama/core/vm/virtualmachine.h>

#include "profiler.h"

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/opmapper.h>

#include <algorithm>
#include <cstddef>
#include <span>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

// T93: the profiler.

void VirtualMachine::startProfile(const ProfileOptions& options)
{
    m_profiler.reset();
    m_profileTable.store(m_ordinaryTable, std::memory_order_relaxed);
    m_profiler = std::make_unique<Profiler>(options, m_sampleDue, m_heap);
    m_profiler->startProgram(m_profileFiles);
    m_profileCalls = options.time && options.calls;
    m_profiledFrames = 0;
    m_profiledFunction = nullptr;
    ++m_profileNumber;
}

Profile VirtualMachine::stopProfile()
{
    if (!m_profiler) {
        return {};
    }

    if (m_profileCalls) {
        m_profiler->end();
    }

    // T94: not while the program runs: a native function that stops the profile may hold values that nothing marks.
    if (m_runDepth == 0) {
        profileMemoryEnd();
    }

    auto profile = m_profiler->take();
    m_profiler.reset();
    // The loop may be running (a native function that stops the profile).
    m_profileTable.store(m_ordinaryTable, std::memory_order_relaxed);
    m_profileCalls = false;
    ++m_profileNumber;
    return profile;
}

void VirtualMachine::profileStack(bool inside, std::uint32_t extra, bool back)
{
    auto& profiler = *m_profiler;
    auto& stack = profiler.stack();
    stack.clear();
    const auto top = m_callFrames.size();
    const auto addLevel = [&](std::size_t level) {
        const Function* function = m_function;
        const Chunk* chunk = m_chunk;
        // The last byte of the instruction before.
        const ikibyte_t* ip = back && m_chunk && m_ip > m_chunk->code() ? m_ip - 1 : m_ip;

        if (level < top) {
            // As the stack traces (error()): a caller, at the instruction that called the frame above it.
            const auto& frame = m_callFrames[level];
            function = frame.function;
            chunk = frame.chunk;
            ip = frame.returnIp ? frame.returnIp - frame.callSize : frame.hostCallIp;
        }

        // Nothing of the program below a call of the host.
        if (ip && function && chunk && !(level == top && m_onlyNative)) {
            const auto offset = m_fileOffsets.find(chunk);
            stack.push_back({profiler.functionOf(*function, offset != m_fileOffsets.end() ? offset->second : 0),
                             profiler.lineOf(*chunk, ip)});

            // The operation of a container that is running, or that called the function above (`xs.sort(f)`).
            if ((level < top || (inside && !back)) && static_cast<OpCode>(*ip) == OpCode::Container) {
                const auto operation = profiler.functionOf(IKIZAMA_OPERAND(OpContainerMapper, operation, ip));

                if (operation != Profile::NONE) {
                    stack.push_back({operation, -1});
                }
            }
        }

        for (const auto& native : profiler.natives()) {
            if (native.level == level) {
                stack.push_back({profiler.functionOf(*native.function), -1});
            }
        }
    };

    if (top < Profiler::MAX_DEPTH) {
        for (std::size_t level = 0; level <= top; ++level) {
            addLevel(level);
        }
    }
    else {
        for (std::size_t level = 0; level < Profiler::MAX_DEPTH / 2; ++level) {
            addLevel(level);
        }

        stack.push_back({profiler.special(Profile::Function::Kind::Cut), -1});

        for (std::size_t level = top + 1 - Profiler::MAX_DEPTH / 2; level <= top; ++level) {
            addLevel(level);
        }
    }

    if (extra != Profile::NONE) {
        stack.push_back({extra, -1});
    }
}

void VirtualMachine::profileSample()
{
    m_sampleDue.store(false, std::memory_order_relaxed);

    if (m_profiler) {
        profileStack(false, Profile::NONE);
        m_profiler->sample(m_profiler->stack());
        m_profiler->progress();
    }
}

void VirtualMachine::profileContainer()
{
    m_sampleDue.store(false, std::memory_order_relaxed);

    if (m_profiler) {
        profileStack(true, Profile::NONE);
        m_profiler->sample(m_profiler->stack());
    }
}

// T94: the profile of the memory.

const Profile* VirtualMachine::profile() const
{
    return m_profiler ? &m_profiler->profile() : nullptr;
}

void VirtualMachine::pauseProfile()
{
    if (m_profiler) {
        m_profiler->progress(Profiler::Progress::Stopped);
        m_profiler->pause();
    }
}

void VirtualMachine::unpauseProfile()
{
    if (m_profiler) {
        m_profiler->unpause();
    }
}

// U37.

void VirtualMachine::profileApplication(bool waited)
{
    // Between two runs the time is not of the program; with every call measured there are no samples.
    if (!m_profiler || !m_profiler->samplesTime() || m_profileCalls || m_runDepth == 0) {
        return;
    }

    profileStack(true, waited ? Profile::NONE : m_profiler->special(Profile::Function::Kind::Host));
    m_profiler->sample(m_profiler->stack());
}

std::chrono::microseconds VirtualMachine::profileTime() const
{
    return m_profiler ? m_profiler->now() : std::chrono::microseconds(0);
}

void VirtualMachine::profileProgress()
{
    if (m_profiler) {
        m_profiler->progress(Profiler::Progress::Stopped);
    }
}

const Function* VirtualMachine::functionOf(const Constant& value)
{
    const auto& data = value.p.data;

    if (data.type != ConstantType::IkiObject || !data.as.ikiObject ||
        data.as.ikiObject->type() != IkiObjectType::Closure) {
        return nullptr;
    }

    return data.as.ikiObject->toClosure()->function().get();
}

std::optional<FunctionPlace> VirtualMachine::placeOf(const Constant& value) const
{
    const auto* function = functionOf(value);

    if (!function) {
        return std::nullopt;
    }

    const auto offset = m_fileOffsets.find(&function->chunk());
    return Profiler::placeOf(*function, offset != m_fileOffsets.end() ? offset->second : 0, m_profileFiles);
}

void VirtualMachine::profileMemory(bool inside, bool back, std::span<ikiobject* const> objects)
{
    profileStack(inside, Profile::NONE, back);
    m_profiler->allocated(
        m_profiler->stack(), objects, [this](const ikiobject* object) { return memoryTypeOf(object); });
    m_profiler->progress();
}

void VirtualMachine::profileMemoryEnd()
{
    if (m_profiler) {
        m_profiler->endMemory([this] { std::ignore = m_heap.collect([this] { markRoots(); }); });
    }
}

std::string VirtualMachine::memoryTypeOf(const ikiobject* object) const
{
    // Of an element: without the elements of its own.
    const auto kindOf = [](const ikiobject* o) -> std::string {
        switch (o->type()) {
            case IkiObjectType::RawString:
            case IkiObjectType::UnicodeString:
                return "string";
            case IkiObjectType::Bytes:
                return "bytes";
            case IkiObjectType::List:
                return "list";
            case IkiObjectType::Map:
                return "map";
            case IkiObjectType::Set:
                return "set";
            case IkiObjectType::Deque:
                return "deque";
            case IkiObjectType::Heap:
                return "heap";
            case IkiObjectType::Tuple:
                return static_cast<const TupleObject*>(o)->isVariant() ? "enum with data" : "tuple";
            case IkiObjectType::Instance:
                return Type::shownClassName(static_cast<const Instance*>(o)->klass()->id());
            case IkiObjectType::HostInstance:
                return static_cast<const HostInstance*>(o)->klass()->qualifiedName();
            case IkiObjectType::Error:
                return "error";
            case IkiObjectType::Generator:
                return "generator";
            case IkiObjectType::Closure:
            case IkiObjectType::Function:
            case IkiObjectType::NativeFunction:
            case IkiObjectType::BoundMethod:
                return "function";
            case IkiObjectType::Upvalue:
                return "captured variable";
            case IkiObjectType::Class:
            case IkiObjectType::ClassObject:
                return "class";
            default:
                return "object";
        }
    };
    const auto typeOf = [&](const Constant& value) -> std::string {
        switch (value.p.data.type) {
            case ConstantType::IkiNone:
                return "none";
            case ConstantType::IkiBool:
                return "bool";
            case ConstantType::IkiInt64:
                return "int";
            case ConstantType::IkiReal64:
                return "real";
            case ConstantType::IkiObject:
                break;
        }

        return value.p.data.as.ikiObject ? kindOf(value.p.data.as.ikiObject) : "none";
    };
    // The type of the elements when the first ones have the same; the types are not in the containers at run time.
    const auto common = [&](const auto& items, const auto& valueOf) -> std::string {
        std::string type;
        std::size_t seen = 0;

        for (const auto& item : items) {
            const auto next = typeOf(valueOf(item));

            if (!type.empty() && next != type) {
                return {};
            }

            type = next;

            if (++seen == 4) {
                break;
            }
        }

        return type;
    };
    const auto itself = [](const Constant& item) {
        return item;
    };
    const auto withElements = [&](const std::string& elements) {
        const auto kind = kindOf(object);
        return elements.empty() ? kind : kind + "<" + elements + ">";
    };

    switch (object->type()) {
        case IkiObjectType::List:
        case IkiObjectType::Heap:
            return withElements(common(static_cast<const ListObject*>(object)->items(), itself));
        case IkiObjectType::Deque:
            return withElements(common(static_cast<const DequeObject*>(object)->items(), itself));
        case IkiObjectType::Set:
            return withElements(common(static_cast<const MapObject*>(object)->entries(),
                                       [](const auto& entry) { return entry.first; }));
        case IkiObjectType::Map: {
            const auto& entries = static_cast<const MapObject*>(object)->entries();
            const auto keys = common(entries, [](const auto& entry) { return entry.first; });
            const auto values = common(entries, [](const auto& entry) { return entry.second; });
            return withElements(keys.empty() || values.empty() ? "" : keys + ", " + values);
        }
        default:
            return kindOf(object);
    }
}

std::vector<TypeMemory> VirtualMachine::memoryByType()
{
    std::ignore = m_heap.collect([this] { markRoots(); });
    std::unordered_map<std::string, TypeMemory> types;

    for (const auto* object : m_heap.objects()) {
        auto& type = types[memoryTypeOf(object)];
        ++type.objects;
        type.bytes += object->memorySize();
    }

    std::vector<TypeMemory> result;

    for (auto& [name, type] : types) {
        type.type = name;
        result.push_back(std::move(type));
    }

    std::ranges::sort(
        result, [](const auto& a, const auto& b) { return a.bytes != b.bytes ? a.bytes > b.bytes : a.type < b.type; });
    return result;
}

bool VirtualMachine::profileWaiting() const
{
    const auto& natives = m_profiler->natives();
    return !natives.empty() && natives.back().function->waits;
}

void VirtualMachine::profileEnd()
{
    if (!m_profiler || !m_profiler->samplesTime()) {
        return;
    }

    if (profileWaiting() || (m_runDepth == 1 && m_profiler->endsWithSample())) {
        profileSample();
    }

    if (m_runDepth == 1) {
        m_profiler->leave();
    }
}

void VirtualMachine::profileStart()
{
    if (!m_profiler || m_runDepth != 0) {
        return;
    }

    // T94.
    m_profiler->reopenMemory();

    // What came before is not of the program.
    if (m_profileCalls) {
        m_profiler->natives().clear();
        m_profiler->start();
        m_profiledFrames = 0;
        m_profiledFunction = nullptr;
    }
    else {
        m_profiler->natives().clear();
        m_profiler->enter();
    }
}

void VirtualMachine::profileStop()
{
    if (m_profiler && m_profileCalls && m_runDepth == 0) {
        m_profiler->end();
    }
}

void VirtualMachine::profileCallStart(bool fromHost)
{
    if (fromHost) {
        profileStart();
    }
    else if (!m_profileCalls && (m_sampleDue.load(std::memory_order_relaxed) || profileWaiting())) {
        // The time up to here is of the native function, or of the instruction, that calls.
        profileContainer();
    }
}

void VirtualMachine::profileCallEnd(bool fromHost)
{
    if (fromHost) {
        profileStop();
    }
    else if (m_profileCalls) {
        profileCalls();
    }
}

void VirtualMachine::profileCalls()
{
    auto& profiler = *m_profiler;
    auto& opened = profiler.opened();
    const auto top = m_callFrames.size();
    profiler.account();

    while (!opened.empty() && opened.back().function &&
           (opened.back().level > top || (opened.back().level == top && opened.back().function != m_function))) {
        opened.pop_back();
    }

    for (auto level = opened.empty() ? 0 : opened.back().level + 1; level <= top; ++level) {
        const auto* frame = level < top ? &m_callFrames[level] : nullptr;
        const auto* function = frame ? frame->function : m_function;
        const auto* chunk = frame ? frame->chunk : m_chunk;

        // Nothing of the program below a call of the host.
        if (!function || !chunk || (frame && !frame->returnIp && !frame->hostCallIp)) {
            continue;
        }

        const auto offset = m_fileOffsets.find(chunk);
        profiler.open(
            profiler.functionOf(*function, offset != m_fileOffsets.end() ? offset->second : 0), level, function);
    }

    m_profiledFrames = top;
    m_profiledFunction = m_function;
    profiler.resume();
}
