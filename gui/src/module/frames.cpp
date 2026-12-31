#include "module/frames.h"

#include "module/uimodule.h"
#include "reactive/observable.h"

#include <ikizama/core/common/function.h>
#include <ikizama/core/common/json.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <tuple>
#include <utility>

namespace ikizama::gui {

namespace {

namespace json = core::common::json;
using core::vm::Profile;
using std::chrono::microseconds;
using std::chrono::nanoseconds;
using Clock = std::chrono::steady_clock;

std::string timeText(nanoseconds time)
{
    std::array<char, 32> text{};
    const double value = std::chrono::duration<double, std::milli>(time).count();
    std::snprintf(text.data(), text.size(), value >= 100 ? "%.0f ms" : "%.1f ms", value);
    return text.data();
}

std::string right(const std::string& text, std::size_t width)
{
    return text.size() < width ? std::string(width - text.size(), ' ') + text : text;
}

// The parts of a frame that took some time, by thread.
struct Part
{
    const char* name;
    std::uint64_t time;
};

std::array<Part, 6> partsOf(const VmFrameProfile& vm)
{
    return {{{"events", vm.events},
             {"timers", vm.timers},
             {"animations", vm.animations},
             {"bindings", vm.bindings},
             {"layout", vm.layout},
             {"scene", vm.scene}}};
}

std::array<Part, 5> partsOf(const MainFrameProfile& main)
{
    return {{{"receive", main.receive},
             {"flatten", main.flatten},
             {"prepare", main.prepare},
             {"record", main.record},
             {"submit", main.submit}}};
}

template <std::size_t Count>
std::string partsText(std::array<Part, Count> parts)
{
    std::ranges::stable_sort(parts, std::greater{}, &Part::time);
    std::string text;

    for (const Part& part : parts) {
        if (part.time >= 100000) {
            text += (text.empty() ? "" : ", ") + std::string(part.name) + " " + timeText(nanoseconds(part.time));
        }
    }

    return text;
}

std::string placeText(const std::string& file, std::int32_t line)
{
    return file.empty() ? std::string() : line > 0 ? file + ":" + std::to_string(line) : file;
}

std::int64_t wholeMicroseconds(nanoseconds time)
{
    return std::chrono::duration_cast<microseconds>(time).count();
}

json::Value callValue(const FrameCall& call)
{
    auto value = json::Value::makeObject(
        {{"name", call.name}, {"self", wholeMicroseconds(call.self)}, {"total", wholeMicroseconds(call.total)}});

    if (!call.file.empty()) {
        value.set("file", call.file);
        value.set("path", call.path);
        value.set("line", std::int64_t(call.line));
    }

    if (!call.calls.empty()) {
        auto calls = json::Value::makeArray();

        for (const FrameCall& inside : call.calls) {
            calls.push(callValue(inside));
        }

        value.set("calls", std::move(calls));
    }

    return value;
}

template <std::size_t Count>
json::Value partsValue(const std::array<Part, Count>& parts)
{
    auto value = json::Value::makeObject();

    for (const Part& part : parts) {
        value.set(part.name, wholeMicroseconds(nanoseconds(part.time)));
    }

    return value;
}

} // namespace

std::string_view nameOf(WorkKind kind)
{
    switch (kind) {
        case WorkKind::Start:
            return "start";
        case WorkKind::Handler:
            return "handler";
        case WorkKind::Change:
            return "change";
        case WorkKind::Timer:
            return "timer";
        case WorkKind::Binding:
            return "binding";
        case WorkKind::Element:
            return "elements";
        case WorkKind::State:
            return "state";
    }

    return "";
}

nanoseconds FrameRecord::cost() const
{
    return nanoseconds(std::max(vm.total(), main.total()));
}

std::string framesText(const FrameReport& report, std::size_t count)
{
    const auto drawn =
        std::size_t(std::ranges::count_if(report.frames, [](const FrameCost& frame) { return frame.drawn; }));
    std::string text = "frames: " + std::to_string(drawn) + ", " +
                       (report.slowCount == 0 ? std::string("none") : std::to_string(report.slowCount)) +
                       " slower than " + timeText(report.budget) + "\n";
    std::vector<const FrameRecord*> slowest;

    for (const FrameRecord& frame : report.slow) {
        slowest.push_back(&frame);
    }

    std::ranges::stable_sort(slowest, std::greater{}, [](const FrameRecord* frame) { return frame->cost(); });

    for (std::size_t index = 0; index < std::min(count, slowest.size()); ++index) {
        const FrameRecord& frame = *slowest[index];
        const bool drawing = frame.main.total() > frame.vm.total();
        const std::string parts = drawing ? partsText(partsOf(frame.main)) : partsText(partsOf(frame.vm));
        text += "\n" + right(timeText(frame.cost()), 9) + "  after " + timeText(frame.time) +
                (drawing ? ", drawing" : "") + (frame.tick == 0 ? ", nothing to draw" : "") +
                (parts.empty() ? "" : ": " + parts) + "\n";
        constexpr std::size_t MostWork = 6;

        for (std::size_t i = 0; !drawing && i < std::min(MostWork, frame.work.size()); ++i) {
            const FrameWork& work = frame.work[i];
            const std::string place = placeText(work.file, work.line);
            text += "    " + right(timeText(work.self), 9) + "  " + std::string(nameOf(work.kind)) +
                    (work.name.empty() ? "" : " " + work.name) +
                    (work.count > 1 ? " (" + std::to_string(work.count) + " times)" : "") +
                    (place.empty() ? "" : "  " + place) + "\n";
        }
    }

    if (slowest.size() > count) {
        text += "\n  ... and " + std::to_string(report.slowCount - count) + " more slow frames\n";
    }

    return text;
}

std::string framesJson(const FrameReport& report)
{
    auto slow = json::Value::makeArray();

    for (const FrameRecord& frame : report.slow) {
        auto work = json::Value::makeArray();

        for (const FrameWork& one : frame.work) {
            auto value = json::Value::makeObject({{"kind", std::string(nameOf(one.kind))},
                                                  {"name", one.name},
                                                  {"count", std::int64_t(one.count)},
                                                  {"self", wholeMicroseconds(one.self)},
                                                  {"total", wholeMicroseconds(one.total)}});

            if (!one.file.empty()) {
                value.set("file", one.file);
                value.set("path", one.path);
                value.set("line", std::int64_t(one.line));
            }

            work.push(std::move(value));
        }

        auto calls = json::Value::makeArray();

        for (const FrameCall& call : frame.calls) {
            calls.push(callValue(call));
        }

        slow.push(json::Value::makeObject({{"time", std::int64_t(frame.time.count())},
                                           {"drawn", frame.tick != 0},
                                           {"vm", wholeMicroseconds(nanoseconds(frame.vm.total()))},
                                           {"main", wholeMicroseconds(nanoseconds(frame.main.total()))},
                                           {"vmParts", partsValue(partsOf(frame.vm))},
                                           {"mainParts", partsValue(partsOf(frame.main))},
                                           {"work", std::move(work)},
                                           {"calls", std::move(calls)}}));
    }

    std::string text = "{\"budget\":" + std::to_string(wholeMicroseconds(report.budget)) +
                       ",\"slowCount\":" + std::to_string(report.slowCount);
    const auto column = [&](const char* name, const auto& valueOf) {
        text += std::string(",\"") + name + "\":[";
        bool first = true;

        for (const FrameCost& frame : report.frames) {
            text += (first ? "" : ",") + std::to_string(valueOf(frame));
            first = false;
        }

        text += "]";
    };
    column("time", [](const FrameCost& frame) { return std::int64_t(frame.time.count()); });
    column("vm", [](const FrameCost& frame) { return std::int64_t(frame.vm.count()); });
    column("main", [](const FrameCost& frame) { return std::int64_t(frame.main.count()); });
    column("drawn", [](const FrameCost& frame) { return frame.drawn ? 1 : 0; });
    return text + ",\"slow\":" + slow.dump() + "}";
}

std::size_t FrameRecorder::Hash::operator()(const Key& key) const noexcept
{
    const std::hash<const void*> hash;
    return hash(key.function) * 31 + hash(key.name) * 7 + std::size_t(key.kind);
}

FrameRecorder::FrameRecorder(nanoseconds budget) : m_budget(budget), m_origin(Clock::now())
{
}

void FrameRecorder::attach(embed::Vm* vm)
{
    m_vm = vm;
}

void FrameRecorder::setOnProgress(std::function<void()> progress, std::chrono::milliseconds interval)
{
    m_onProgress = std::move(progress);
    m_interval = interval;
}

void FrameRecorder::waiting()
{
    programStarted();

    if (m_vm != nullptr) {
        m_vm->profileApplication(false);
    }

    settle(false);

    if (m_onProgress && m_new && Clock::now() - m_lastProgress >= m_interval) {
        m_new = false;
        m_onProgress();
        m_lastProgress = Clock::now();
    }
}

void FrameRecorder::woken()
{
    if (m_vm != nullptr) {
        m_vm->profileApplication(true);
    }
}

void FrameRecorder::programStarts()
{
    forget();
    begin(WorkKind::Start, core::common::createConstant(), nullptr, nullptr, "");
    m_starting = true;
}

void FrameRecorder::programStarted()
{
    if (m_starting) {
        m_starting = false;
        end();
    }
}

void FrameRecorder::forget()
{
    // Their functions may be at the same addresses as others from now on; the work of the frame keeps its names.
    m_known.clear();
}

void FrameRecorder::push(std::size_t cause)
{
    if (!m_causes[cause].active) {
        m_causes[cause].active = true;
        m_active.push_back(cause);
    }

    ++m_causes[cause].work.count;
    m_open.push_back({cause, Clock::now(), {}});
}

void FrameRecorder::begin(WorkKind kind,
                          const core::common::Constant& function,
                          const Observable* owner,
                          const PropertyKey* key,
                          const char* name)
{
    const void* called = core::vm::VirtualMachine::functionOf(function);
    const Key known{called, key != nullptr ? static_cast<const void*>(key) : static_cast<const void*>(name), kind};
    push(causeOf(known, function, owner, key, name));
}

std::size_t FrameRecorder::causeOf(const Key& key,
                                   const core::common::Constant& function,
                                   const Observable* owner,
                                   const PropertyKey* property,
                                   const char* name)
{
    if (const auto found = m_known.find(key); found != m_known.end()) {
        return found->second;
    }

    Cause cause;
    FrameWork& work = cause.work;
    work.kind = key.kind;

    if (m_vm != nullptr) {
        if (const auto place = m_vm->placeOf(function)) {
            // `Main::init/<lambda>`: its place says more.
            work.name = place->name.ends_with("<lambda>") && !place->file.empty() ? std::string() : place->name;
            work.file = place->file;
            work.path = place->path;
            work.line = place->line;
        }
    }

    if (owner != nullptr || name != nullptr) {
        // `Card@12` in the textual tree: without the reference.
        std::string subject = owner != nullptr ? owner->observableName() : std::string();
        subject.resize(std::min(subject.size(), subject.find('@')));
        const std::string_view member = property != nullptr ? property->name : std::string_view(name ? name : "");
        // The value of a ui::Property has the name of the property.
        const bool own = property != nullptr && member == "value";
        work.name = subject.empty()         ? std::string(member)
                    : member.empty() || own ? subject
                                            : subject + "." + std::string(member);
    }

    const std::size_t id = m_causes.size();
    m_causes.push_back(std::move(cause));
    m_known.emplace(key, id);
    return id;
}

void FrameRecorder::end()
{
    if (m_open.empty()) {
        return;
    }

    const Open open = m_open.back();
    m_open.pop_back();
    const nanoseconds time = Clock::now() - open.start;
    FrameWork& work = m_causes[open.cause].work;
    // Of a recursive one the outermost counts.
    const bool nested = std::ranges::any_of(m_open, [&](const Open& other) { return other.cause == open.cause; });
    work.total += nested ? nanoseconds(0) : time;
    work.self += std::max(time - open.inside, nanoseconds(0));

    if (!m_open.empty()) {
        m_open.back().inside += time;
    }
}

void FrameRecorder::built(std::uint64_t tick, Clock::time_point start, const VmFrameProfile& profile)
{
    const nanoseconds ago = Clock::now() - start;
    const nanoseconds now =
        m_vm != nullptr && m_vm->profile() != nullptr ? nanoseconds(m_vm->profileTime()) : Clock::now() - m_origin;
    FrameRecord record;
    record.tick = tick;
    record.time = std::chrono::duration_cast<microseconds>(std::max(now - ago, nanoseconds(0)));
    record.vm = profile;

    if (nanoseconds(profile.total()) > m_budget) {
        for (const std::size_t cause : m_active) {
            record.work.push_back(m_causes[cause].work);
        }

        std::ranges::stable_sort(record.work, std::greater{}, &FrameWork::self);
        record.work.resize(std::min(record.work.size(), MAX_WORK));
        record.calls = callsSince(m_sample);
    }

    // The next frame.
    for (const std::size_t cause : m_active) {
        m_causes[cause].active = false;
        m_causes[cause].work.count = 0;
        m_causes[cause].work.total = {};
        m_causes[cause].work.self = {};
    }

    m_active.clear();

    if (m_vm != nullptr && m_vm->profile() != nullptr) {
        m_sample = m_vm->profile()->samples.size();
    }

    if (tick != 0 || nanoseconds(profile.total()) > m_budget) {
        m_pending.push_back(std::move(record));
    }
}

void FrameRecorder::drawn(const FrameProfile& profile)
{
    const std::lock_guard lock(m_mutex);
    m_drawn.push_back(profile);
}

// The functions of the program that ran since a sample, as a tree; the calls that every frame is in (the script,
// `ui::run()`) are left out, and so are the waits.
std::vector<FrameCall> FrameRecorder::callsSince(std::size_t sample) const
{
    const Profile* profile = m_vm != nullptr ? m_vm->profile() : nullptr;

    if (profile == nullptr || sample >= profile->samples.size()) {
        return {};
    }

    std::map<std::uint32_t, nanoseconds> self;

    for (std::size_t index = sample; index < profile->samples.size(); ++index) {
        const auto& one = profile->samples[index];

        if (!profile->functions[profile->nodes[one.node].function].waits) {
            self[one.node] += microseconds(one.microseconds);
        }
    }

    // With the callers: a caller comes before what it calls.
    std::map<std::uint32_t, std::vector<std::uint32_t>> inside;
    std::vector<std::uint32_t> roots;
    std::map<std::uint32_t, bool> seen;

    for (const auto& [node, time] : self) {
        for (std::uint32_t at = node; !std::exchange(seen[at], true);) {
            const std::uint32_t parent = profile->nodes[at].parent;

            if (parent == Profile::NONE) {
                roots.push_back(at);
                break;
            }

            inside[parent].push_back(at);
            at = parent;
        }
    }

    // The nodes of a function that differ by the line are one.
    const auto make = [&](const auto& make, const std::vector<std::uint32_t>& nodes) -> std::vector<FrameCall> {
        std::map<std::uint32_t, std::vector<std::uint32_t>> byFunction;

        for (const std::uint32_t node : nodes) {
            byFunction[profile->nodes[node].function].push_back(node);
        }

        std::vector<FrameCall> calls;

        for (const auto& [id, same] : byFunction) {
            const auto& function = profile->functions[id];
            FrameCall call;
            call.name = function.name;

            if (function.file >= 0) {
                call.file = profile->files[std::size_t(function.file)].name;
                call.path = profile->files[std::size_t(function.file)].path;
                call.line = function.line + 1;
            }

            std::vector<std::uint32_t> below;

            for (const std::uint32_t node : same) {
                if (const auto time = self.find(node); time != self.end()) {
                    call.self += time->second;
                }

                if (const auto children = inside.find(node); children != inside.end()) {
                    below.insert(below.end(), children->second.begin(), children->second.end());
                }
            }

            call.calls = make(make, below);
            call.total = call.self;

            for (const FrameCall& child : call.calls) {
                call.total += child.total;
            }

            calls.push_back(std::move(call));
        }

        std::ranges::stable_sort(calls, std::greater{}, &FrameCall::total);
        return calls;
    };
    auto calls = make(make, roots);

    while (calls.size() == 1 && (calls.front().name == "<script>" || calls.front().name == "ui::run") &&
           !calls.front().calls.empty()) {
        auto below = std::move(calls.front().calls);
        calls = std::move(below);
    }

    return calls;
}

// The frames whose drawing is known (all: also the others).
void FrameRecorder::settle(bool all)
{
    std::vector<FrameProfile> drawn;
    {
        const std::lock_guard lock(m_mutex);
        drawn.swap(m_drawn);
    }

    std::uint64_t last = 0;

    for (const FrameProfile& profile : drawn) {
        if (!profile.built) {
            // The animations of the render thread: only what is slow is told.
            if (nanoseconds(profile.main.total()) > m_budget && !m_frames.empty()) {
                FrameRecord record;
                record.tick = profile.tick;
                record.time = m_frames.back().time;
                record.main = profile.main;
                keep(std::move(record));
            }

            continue;
        }

        last = std::max(last, profile.tick);

        for (FrameRecord& record : m_pending) {
            if (record.tick == profile.tick) {
                record.main = profile.main;
            }
        }
    }

    // The ones before it were not taken by the main thread: they are in it.
    std::size_t count = 0;

    for (FrameRecord& record : m_pending) {
        if (all || record.tick <= last || record.tick == 0) {
            keep(std::move(record));
        }
        else {
            // Never onto itself.
            if (&m_pending[count] != &record) {
                m_pending[count] = std::move(record);
            }

            ++count;
        }
    }

    m_pending.resize(count);
}

void FrameRecorder::keep(FrameRecord record)
{
    m_new = true;
    const bool slow = record.cost() > m_budget;
    m_frames.push_back({record.tick != 0,
                        record.time,
                        std::chrono::duration_cast<microseconds>(nanoseconds(record.vm.total())),
                        std::chrono::duration_cast<microseconds>(nanoseconds(record.main.total()))});

    if (!slow) {
        return;
    }

    ++m_slowCount;
    m_slow.push_back(std::move(record));

    if (m_slow.size() > MAX_DETAILS) {
        m_slow.erase(std::ranges::min_element(m_slow, {}, &FrameRecord::cost));
    }
}

FrameReport FrameRecorder::take(bool all)
{
    settle(all);
    FrameReport report;
    report.budget = m_budget;
    report.frames.assign(m_frames.begin() + std::ptrdiff_t(m_taken), m_frames.end());
    report.slowCount = m_slowCount - m_slowTaken;

    if (report.slowCount > 0) {
        // The last ones, but for those left out.
        const std::size_t count = std::min(report.slowCount, m_slow.size());
        const microseconds from = report.frames.front().time;

        for (std::size_t index = m_slow.size() - count; index < m_slow.size(); ++index) {
            if (m_slow[index].time >= from) {
                report.slow.push_back(m_slow[index]);
            }
        }
    }

    m_taken = m_frames.size();
    m_slowTaken = m_slowCount;
    return report;
}

FrameReport FrameRecorder::report()
{
    settle(true);
    return {m_budget, m_frames, m_slow, m_slowCount};
}

namespace module {

Work::Work(UiModule& module,
           WorkKind kind,
           const core::common::Constant& function,
           const Observable* owner,
           const PropertyKey* key,
           const char* name)
    : m_frames(module.frames())
{
    if (m_frames != nullptr) {
        m_frames->begin(kind, function, owner, key, name);
    }
}

} // namespace module

} // namespace ikizama::gui
