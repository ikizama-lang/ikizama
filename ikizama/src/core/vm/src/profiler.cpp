#include "profiler.h"

#include <ikizama/core/common/platform.h>

#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

using namespace ::ikizama::core::common;

namespace ikizama {
namespace core {
namespace vm {

namespace {

// The operations that the profile shows as functions: the ones whose time grows with the container, or that run code of
// the program. Their type when only one has them (`list.sort`), else the name alone (`contains`).
std::optional<std::string> containerName(ContainerOperation operation)
{
    using Op = ContainerOperation;
    const char* type = "";

    switch (operation) {
        case Op::Index:
        case Op::IndexSet:
        case Op::Length:
        case Op::Push:
        case Op::Pop:
        case Op::Version:
        case Op::CheckVersion:
        case Op::KeyAt:
        case Op::ValueAt:
        case Op::RangeLength:
        case Op::First:
        case Op::Last:
        case Op::Swap:
        case Op::GroupAdd:
            return std::nullopt;
        case Op::Range:
            return "range";
        case Op::SortWith:
        case Op::SortByKeys:
            return "list.sort";
        case Op::Insert:
        case Op::RemoveAt:
        case Op::IndexOf:
        case Op::Sort:
        case Op::Slice:
        case Op::LastIndexOf:
        case Op::BinarySearch:
        case Op::InsertionIndex:
        case Op::Fill:
        case Op::Zip:
        case Op::Flatten:
        case Op::Chunked:
        case Op::Windowed:
        case Op::ToMap:
            type = "list.";
            break;
        case Op::Get:
        case Op::Keys:
        case Op::Values:
        case Op::Items:
        case Op::GetOrInsert:
            type = "map.";
            break;
        case Op::Union:
        case Op::Intersection:
        case Op::Difference:
            type = "set.";
            break;
        default:
            break;
    }

    std::string name(magic_enum::enum_name(operation));
    name.front() = static_cast<char>(name.front() - 'A' + 'a');
    return type + name;
}

// Without the prefixes of the modules of a program (`$1::outer/<lambda>`): the file says which one it is.
std::string shownName(const std::string& id)
{
    std::string shown;

    for (std::size_t i = 0; i < id.size();) {
        if (id[i] == '$' && (i == 0 || id[i - 1] == '/')) {
            const auto digits = id.find_first_not_of("0123456789", i + 1);

            if (digits != std::string::npos && digits > i + 1 && id.compare(digits, 2, "::") == 0) {
                i = digits + 2;
                continue;
            }
        }

        // Nor the mark of a library (`%controls::Button::init`).
        if (id[i] == '%' && (i == 0 || id[i - 1] == '/')) {
            ++i;
            continue;
        }

        shown += id[i++];
    }

    return shown;
}

} // namespace

Profiler::Profiler(const ProfileOptions& options, std::atomic<bool>& due, Heap& heap)
    : m_options(options)
    , m_heap(heap)
    , m_last(Clock::now())
    , m_start(m_last)
    , m_lastProgress(m_last)
    , m_due(due)
{
    m_left = m_last;
    const auto interval = std::max(options.interval, std::chrono::microseconds(1));
    m_profile.time = options.time;
    m_profile.calls = options.time && options.calls;
    m_profile.interval = interval;
    m_due.store(false, std::memory_order_relaxed);

    if (recordsMemory()) {
        m_memoryInterval = options.memoryInterval;
        m_profile.memory.interval = options.memoryInterval;
        m_profile.memory.step = FIRST_STEP;
        m_allocatedBefore = m_heap.allocated();
        m_lastSampled = m_allocatedBefore;
        m_lastPoint = m_allocatedBefore;
        m_cyclesBefore = m_heap.statistics().cycles;
        m_heap.setWatch(this);
        m_heap.sampleAfter(nextSample());
        addPoint(0, {}, 0);
    }

    if (samplesTime()) {
        m_thread = std::thread([this, interval] { watch(interval); });
        common::platform::wakePromptly(m_thread);
        // On a busy computer the thread can start after some milliseconds: a short program would end without a sample.
        std::unique_lock lock(m_mutex);
        m_wake.wait(lock, [this] { return m_watching; });
        m_last = Clock::now();
        m_left = m_last;
    }
}

Profiler::~Profiler()
{
    stopThread();

    if (recordsMemory()) {
        // The objects outlive the profile.
        for (const auto& [object, samples] : m_alive) {
            const_cast<ikiobject*>(object)->m_watched = false;
        }

        m_heap.setWatch(nullptr);
    }

    m_due.store(false, std::memory_order_relaxed);
}

void Profiler::stopThread()
{
    if (m_thread.joinable()) {
        {
            const std::scoped_lock lock(m_mutex);
            m_ended = true;
        }

        m_wake.notify_all();
        m_thread.join();
    }
}

Profile Profiler::take()
{
    stopThread();

    // U37: the last short runs.
    if (m_lastNode != Profile::NONE && m_carried.count() > 0) {
        addOutside();
        addSample(m_lastNode, m_carried);
        m_last += m_carried;
        m_carried = {};
    }

    if (recordsMemory()) {
        auto& memory = m_profile.memory;
        memory.duration = now();
        memory.allocated = m_heap.allocated() - m_allocatedBefore;
        memory.end = m_heap.bytes();
        // What the end itself allocated.
        memory.peak = std::max(memory.peak, memory.end);
    }

    return m_profile;
}

void Profiler::watch(std::chrono::microseconds interval)
{
    std::unique_lock lock(m_mutex);
    m_watching = true;
    m_wake.notify_all();
    auto next = Clock::now() + interval;

    while (!common::platform::waitUntil(lock, m_wake, next, [this] { return m_ended; })) {
        m_due.store(true, std::memory_order_relaxed);

        if (auto* table = m_table.load(std::memory_order_acquire)) {
            table->store(m_samplingTable.data(), std::memory_order_relaxed);
        }

        // Late (a busy computer): the times of the samples say it, they are not made up for.
        next = std::max(next + interval, Clock::now());
    }
}

void Profiler::startProgram(std::vector<Profile::File> files)
{
    forget();
    auto& all = m_profile.files;
    const auto first = static_cast<std::size_t>(m_firstFile);

    // The same program again (the runs of a test).
    if (first + files.size() == all.size() && std::equal(files.begin(), files.end(), all.begin() + m_firstFile)) {
        return;
    }

    m_firstFile = static_cast<std::int32_t>(all.size());
    all.insert(all.end(), std::make_move_iterator(files.begin()), std::make_move_iterator(files.end()));
}

void Profiler::forget()
{
    m_functionAt.clear();
    m_lineAt.clear();
}

std::uint32_t Profiler::intern(Profile::Function function)
{
    const auto key = std::to_string(static_cast<int>(function.kind)) + ":" + std::to_string(function.file) + ":" +
                     std::to_string(function.line) + ":" + function.name;
    const auto [it, added] = m_functions.try_emplace(key, static_cast<std::uint32_t>(m_profile.functions.size()));

    if (added) {
        m_profile.functions.push_back(std::move(function));
    }

    return it->second;
}

namespace {

// The function, with its file among count ones and its line (from 0).
Profile::Function describe(const Function& function, std::int32_t firstFile, std::size_t count)
{
    Profile::Function described;
    const auto& debug = function.debugInfo();
    const auto& chunk = function.chunk();

    if (function.type() == Function::Type::Script) {
        described.kind = Profile::Function::Kind::Script;
        described.name = function.name() == "main" ? "<script>" : "<" + function.name() + ">";
    }
    else {
        // `outer/<lambda>`, `Point::length`.
        described.name = shownName(debug.id.empty() ? function.name() : debug.id);
    }

    // The file of the first instruction that has one; the line of the declaration, else the first one of the code.
    std::optional<Span> span = debug.declaration;

    if (!span && !debug.statements.empty()) {
        span = debug.statements.front().span;
    }

    if (span && span->fileId >= 0) {
        const auto file = firstFile + span->fileId;

        if (static_cast<std::size_t>(file) < count) {
            described.file = file;
        }
    }

    for (const auto& statement : debug.statements) {
        described.line = described.line < 0 ? statement.line : std::min(described.line, statement.line);
    }

    if (described.line < 0) {
        const auto line = chunk.line(static_cast<ikisize_t>(0));
        described.line = line ? static_cast<std::int32_t>(*line) : -1;
    }

    if (described.kind == Profile::Function::Kind::Script && described.line >= 0) {
        described.line = 0;
    }

    return described;
}

} // namespace

std::uint32_t Profiler::functionOf(const Function& function, std::int32_t fileOffset)
{
    if (const auto it = m_functionAt.find(&function); it != m_functionAt.end()) {
        return it->second;
    }

    const auto id = intern(describe(function, m_firstFile + fileOffset, m_profile.files.size()));
    m_functionAt.emplace(&function, id);
    return id;
}

FunctionPlace Profiler::placeOf(const Function& function,
                                std::int32_t fileOffset,
                                const std::vector<Profile::File>& files)
{
    auto described = describe(function, fileOffset, files.size());
    FunctionPlace place;
    place.name = std::move(described.name);
    place.line = described.line + 1;

    if (described.file >= 0) {
        place.file = files[static_cast<std::size_t>(described.file)].name;
        place.path = files[static_cast<std::size_t>(described.file)].path;
    }

    return place;
}

std::uint32_t Profiler::functionOf(const NativeFunction& function)
{
    if (const auto it = m_functionAt.find(&function); it != m_functionAt.end()) {
        return it->second;
    }

    Profile::Function described;
    described.name = function.qualifiedName();
    described.kind = Profile::Function::Kind::Native;
    described.waits = function.waits;
    const auto id = intern(std::move(described));
    m_functionAt.emplace(&function, id);
    return id;
}

std::uint32_t Profiler::functionOf(ContainerOperation operation)
{
    auto name = containerName(operation);

    if (!name) {
        return Profile::NONE;
    }

    Profile::Function described;
    described.name = std::move(*name);
    described.kind = Profile::Function::Kind::Container;
    return intern(std::move(described));
}

std::uint32_t Profiler::special(Profile::Function::Kind kind)
{
    Profile::Function described;
    described.kind = kind;
    described.waits = kind == Profile::Function::Kind::Host;
    described.name = kind == Profile::Function::Kind::Collector ? "(garbage collector)"
                     : kind == Profile::Function::Kind::Host    ? "(application)"
                                                                : "(...)";
    return intern(std::move(described));
}

std::int32_t Profiler::lineOf(const Chunk& chunk, const ikibyte_t* ip)
{
    const auto [it, added] = m_lineAt.try_emplace(ip, -1);

    if (added) {
        const auto line = chunk.line(static_cast<ikisize_t>(ip - chunk.code()));
        it->second = line ? static_cast<std::int32_t>(*line) : -1;
    }

    return it->second;
}

std::uint32_t Profiler::nodeOf(std::uint32_t parent, std::uint32_t function, std::int32_t line)
{
    const auto [it, added] =
        m_nodes.try_emplace(NodeKey{parent, function, line}, static_cast<std::uint32_t>(m_profile.nodes.size()));

    if (added) {
        Profile::Node node;
        node.function = function;
        node.parent = parent;
        node.line = line;
        m_profile.nodes.push_back(node);
    }

    return it->second;
}

std::uint32_t Profiler::nodeOf(std::span<const Place> stack)
{
    auto node = Profile::NONE;

    for (const auto& place : stack) {
        node = nodeOf(node, place.function, place.line);
    }

    return node;
}

void Profiler::sample(std::span<const Place> stack)
{
    if (stack.empty() || !m_options.time) {
        return;
    }

    addOutside();
    const auto now = Clock::now();
    m_lastNode = nodeOf(stack);
    addSample(m_lastNode, now - m_last);
    m_last = now;
    m_carried = {};
}

void Profiler::addSample(std::uint32_t node, std::chrono::nanoseconds time)
{
    m_profile.nodes[node].self += time;
    ++m_profile.nodes[node].count;
    m_rest += time;
    auto whole = m_rest.count() / 1000;
    m_rest -= std::chrono::nanoseconds(whole * 1000);
    constexpr std::int64_t MOST = std::numeric_limits<std::uint32_t>::max();

    // More than an hour in one place: as many samples as it takes.
    while (whole > MOST) {
        m_profile.samples.push_back({node, static_cast<std::uint32_t>(MOST)});
        whole -= MOST;
    }

    m_profile.samples.push_back({node, static_cast<std::uint32_t>(whole)});
}

void Profiler::addOutside()
{
    if (m_outside.count() == 0) {
        return;
    }

    addSample(nodeOf(Profile::NONE, special(Profile::Function::Kind::Host), -1), m_outside);
    m_last += m_outside;
    m_outside = {};
}

void Profiler::enter()
{
    m_outside += Clock::now() - m_left;
    // A sample that came due out of the program is not of the function that starts now.
    m_due.store(false, std::memory_order_relaxed);

    if (m_outside >= m_profile.interval) {
        addOutside();
    }
}

bool Profiler::endsWithSample() const
{
    return m_due.load(std::memory_order_relaxed) || m_lastNode == Profile::NONE ||
           Clock::now() - m_last - m_outside >= m_profile.interval;
}

void Profiler::leave()
{
    m_left = Clock::now();
    m_carried = m_left - m_last - m_outside;
}

void Profiler::skip(std::chrono::nanoseconds time)
{
    m_last += time;
    m_left += time;
}

void Profiler::start()
{
    m_open.clear();
    m_last = Clock::now();
}

void Profiler::end()
{
    account();
    m_open.clear();
}

void Profiler::account()
{
    const auto now = Clock::now();

    if (!m_open.empty()) {
        m_profile.nodes[m_open.back().node].self += now - m_last;
    }

    m_last = now;
}

void Profiler::open(std::uint32_t function, std::size_t level, const Function* running)
{
    // The calls of a very deep recursion share the nodes of the last level kept.
    const auto parent = m_open.empty() ? Profile::NONE : m_open[std::min(m_open.size(), MAX_DEPTH) - 1].node;
    const auto node = nodeOf(parent, function, -1);
    ++m_profile.nodes[node].count;
    m_open.push_back(Open{node, level, running});
}

// T94: the memory.

std::chrono::microseconds Profiler::now() const
{
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - m_start - m_paused);
}

void Profiler::pause()
{
    m_pausedAt = Clock::now();
}

void Profiler::unpause()
{
    const auto time = Clock::now() - m_pausedAt;
    m_paused += time;
    skip(time);
}

std::uint64_t Profiler::nextSample()
{
    // From half an interval to one and a half: a program that allocates the same objects again and again would otherwise be
    // seen always at the same one. The same at every run (xorshift).
    m_random ^= m_random << 13;
    m_random ^= m_random >> 7;
    m_random ^= m_random << 17;
    return m_memoryInterval / 2 + m_random % m_memoryInterval + 1;
}

void Profiler::addPoint(std::uint64_t allocated, std::chrono::nanoseconds pause, std::uint32_t cycles)
{
    auto& memory = m_profile.memory;
    const auto time = now();
    const std::uint64_t bytes = m_heap.bytes();

    if (bytes > memory.peak) {
        memory.peak = bytes;
        memory.peakTime = time;
    }

    const auto add = [&](std::vector<MemoryProfile::Point>& points, std::chrono::microseconds step) {
        const auto start = time / step * step;

        if (points.empty() || points.back().time != start) {
            points.push_back({.time = start});
        }

        auto& point = points.back();
        point.bytes = bytes;
        point.most = std::max(point.most, bytes);
        point.allocated += allocated;
        point.collector += pause;
        point.pause = std::max(point.pause, pause);
        point.cycles += cycles;
    };
    add(memory.points, memory.step);

    if (m_options.onProgress) {
        add(m_recent, RECENT_STEP);
    }

    if (memory.points.size() <= MAX_POINTS) {
        return;
    }

    memory.step *= 2;
    std::size_t count = 0;

    for (const auto& point : memory.points) {
        const auto start = point.time / memory.step * memory.step;

        if (count > 0 && memory.points[count - 1].time == start) {
            auto& other = memory.points[count - 1];
            other.bytes = point.bytes;
            other.most = std::max(other.most, point.most);
            other.allocated += point.allocated;
            other.collector += point.collector;
            other.pause = std::max(other.pause, point.pause);
            other.cycles += point.cycles;
        }
        else {
            auto kept = point;
            kept.time = start;
            memory.points[count++] = kept;
        }
    }

    memory.points.resize(count);
}

void Profiler::allocated(std::span<const Place> stack,
                         std::span<ikiobject* const> objects,
                         const std::function<std::string(const ikiobject*)>& typeOf)
{
    const auto all = m_heap.allocated();
    const auto bytes = all - m_lastSampled;
    m_lastSampled = all;
    const auto* last = m_heap.lastAllocated();

    if (!stack.empty() && last) {
        auto& memory = m_profile.memory;
        const auto node = nodeOf(stack);
        const auto time = now();
        const auto add = [&](const ikiobject* object, std::uint64_t part) {
            const auto [type, isNew] =
                m_types.try_emplace(typeOf(object), static_cast<std::uint32_t>(memory.types.size()));

            if (isNew) {
                memory.types.push_back(type->first);
            }

            const_cast<ikiobject*>(object)->m_watched = true;
            m_alive[object].push_back(static_cast<std::uint32_t>(memory.allocations.size()));
            memory.allocations.push_back({node, type->second, part, time});
        };
        // A native function may allocate many objects, and much more than an interval, in one call.
        constexpr std::uint64_t MOST = 64;
        const auto count = std::clamp<std::uint64_t>(bytes / m_memoryInterval, 1, MOST);

        if (count == 1 || objects.size() < 2) {
            add(last, bytes);
        }
        else {
            std::uint64_t size = 0;

            for (const auto* object : objects) {
                size += object->memorySize();
            }

            // The objects at the same distance, by their bytes.
            std::uint64_t before = 0;
            std::uint64_t taken = 0;
            std::uint64_t given = 0;

            for (const auto* object : objects) {
                before += object->memorySize();
                const auto due = std::min(count, before * count / std::max<std::uint64_t>(size, 1));

                if (due > taken) {
                    taken = due;
                    const auto part = bytes / count * due - given;
                    add(object, due == count ? bytes - given : part);
                    given += part;
                }
            }
        }

        if (memory.allocations.size() >
            MANY_ALLOCATIONS * (memory.interval > 0 ? m_memoryInterval / memory.interval : 1)) {
            m_memoryInterval *= 2;
        }
    }

    addPoint(all - m_lastPoint, {}, 0);
    m_lastPoint = all;
    m_heap.sampleAfter(nextSample());
}

void Profiler::freed(const ikiobject* object)
{
    if (const auto it = m_alive.find(object); it != m_alive.end()) {
        m_freed.insert(m_freed.end(), it->second.begin(), it->second.end());
        m_alive.erase(it);
    }
}

// The heap counts the bytes of the objects deleted when the sweep is over: their time is that one, or the samples in use
// at the peak would not be the bytes of the peak.
void Profiler::endFreed()
{
    const auto time = now();

    for (const auto index : m_freed) {
        m_profile.memory.allocations[index].freed = time;
    }

    m_freed.clear();
}

void Profiler::collected(std::chrono::nanoseconds pause)
{
    if (m_closing) {
        return;
    }

    auto& memory = m_profile.memory;
    const auto cycles = m_heap.statistics().cycles - m_cyclesBefore - memory.cycles;
    memory.cycles += cycles;
    memory.collector += pause;
    memory.pause = std::max(memory.pause, pause);

    if (cycles > 0) {
        endFreed();
    }

    const auto all = m_heap.allocated();
    addPoint(all - m_lastPoint, pause, static_cast<std::uint32_t>(cycles));
    m_lastPoint = all;
}

void Profiler::endMemory(const std::function<void()>& collect)
{
    if (!recordsMemory() || m_memoryEnded) {
        return;
    }

    const auto all = m_heap.allocated();
    addPoint(all - m_lastPoint, {}, 0);
    m_lastPoint = all;
    const auto cycles = m_heap.statistics().cycles;
    m_closing = true;
    collect();
    m_closing = false;
    endFreed();
    m_cyclesBefore += m_heap.statistics().cycles - cycles;
    m_memoryEnded = true;
}

void Profiler::progress(Progress state)
{
    if (!m_options.onProgress) {
        return;
    }

    const auto time = Clock::now();
    const auto interval = state == Progress::Working   ? m_options.progressInterval
                          : state == Progress::Waiting ? m_options.progressInterval / 5
                                                       : std::chrono::microseconds(0);

    if (time - m_lastProgress < interval) {
        return;
    }

    if (recordsMemory()) {
        m_profile.memory.duration = now();
        m_profile.memory.allocated = m_heap.allocated() - m_allocatedBefore;
    }

    m_options.onProgress(m_profile, m_recent);
    m_recent.clear();
    m_lastProgress = Clock::now();
    const auto spent = m_lastProgress - time;
    m_paused += spent;
    skip(spent);
}

} // namespace vm
} // namespace core
} // namespace ikizama
