#include <ikizama/core/vm/profile.h>

#include <ikizama/core/common/fileuri.h>
#include <ikizama/core/common/json.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <map>
#include <tuple>
#include <utility>

using namespace ::ikizama::core::common;

namespace ikizama {
namespace core {
namespace vm {

namespace {

using Kind = Profile::Function::Kind;
using std::chrono::nanoseconds;

bool isProgram(const Profile::Function& function)
{
    return function.kind == Kind::Function || function.kind == Kind::Script;
}

// Whether the time of the node is a wait.
bool waits(const Profile& profile, const Profile::Node& node)
{
    return profile.functions[node.function].waits;
}

std::int64_t microseconds(nanoseconds time)
{
    return std::chrono::round<std::chrono::microseconds>(time).count();
}

std::string timeText(nanoseconds time)
{
    char buffer[32];
    const auto ms = std::chrono::duration<double, std::milli>(time).count();
    const int written = ms >= 10000 ? std::snprintf(buffer, sizeof(buffer), "%.2f s", ms / 1000)
                        : ms >= 100 ? std::snprintf(buffer, sizeof(buffer), "%.0f ms", ms)
                                    : std::snprintf(buffer, sizeof(buffer), "%.1f ms", ms);
    return std::string(buffer, static_cast<std::size_t>(std::max(written, 0)));
}

std::string shareText(nanoseconds time, nanoseconds all)
{
    char buffer[32];
    const auto share =
        all.count() > 0 ? 100.0 * static_cast<double>(time.count()) / static_cast<double>(all.count()) : 0.0;
    const int written = std::snprintf(buffer, sizeof(buffer), "%.1f%%", share);
    return std::string(buffer, static_cast<std::size_t>(std::max(written, 0)));
}

std::string right(const std::string& text, std::size_t width)
{
    return text.size() < width ? std::string(width - text.size(), ' ') + text : text;
}

std::string placeText(const Profile& profile, std::int32_t file, std::int32_t line)
{
    if (file < 0) {
        return {};
    }

    const auto& name = profile.files[static_cast<std::size_t>(file)].name;
    return line < 0 ? name : name + ":" + std::to_string(line + 1);
}

// Of the file of a function, for the viewers.
std::string urlOf(const Profile& profile, const Profile::Function& function)
{
    if (function.file < 0) {
        return {};
    }

    const auto& file = profile.files[static_cast<std::size_t>(function.file)];
    return file.path.empty() ? file.name
                             : fileUri(std::filesystem::path(std::u8string(file.path.begin(), file.path.end())));
}

// The nearest function of the program at or above a node, or NONE.
std::uint32_t programNode(const Profile& profile, std::uint32_t node)
{
    while (node != Profile::NONE && !isProgram(profile.functions[profile.nodes[node].function])) {
        node = profile.nodes[node].parent;
    }

    return node;
}

// T94: 512 B, 64.0 KB, 12.5 MB.
std::string bytesText(std::uint64_t bytes)
{
    if (bytes < 1024) {
        return std::to_string(bytes) + " B";
    }

    static constexpr const char* UNITS[] = {"KB", "MB", "GB", "TB"};
    auto value = static_cast<double>(bytes) / 1024;
    std::size_t unit = 0;

    while (value >= 1023.95 && unit + 1 < std::size(UNITS)) {
        value /= 1024;
        ++unit;
    }

    char buffer[32];
    const int written = std::snprintf(buffer, sizeof(buffer), "%.1f %s", value, UNITS[unit]);
    return std::string(buffer, static_cast<std::size_t>(std::max(written, 0)));
}

std::string shareText(std::uint64_t part, std::uint64_t all)
{
    return shareText(nanoseconds(static_cast<std::int64_t>(part)), nanoseconds(static_cast<std::int64_t>(all)));
}

json::Value filesValue(const Profile& profile)
{
    auto files = json::Value::makeArray();

    for (const auto& file : profile.files) {
        files.push(json::Value::makeObject({{"name", file.name}, {"path", file.path}}));
    }

    return files;
}

void setPlace(json::Value& entry, std::int32_t file, std::int32_t line)
{
    if (file >= 0) {
        entry.set("file", file);
    }

    if (line >= 0) {
        entry.set("line", line + 1);
    }
}

// The name, the kind and the place of a function.
json::Value functionValue(const Profile::Function& function)
{
    static constexpr const char* KINDS[] = {"script", "function", "native", "container", "collector", "host", "cut"};
    auto entry =
        json::Value::makeObject({{"name", function.name}, {"kind", KINDS[static_cast<std::size_t>(function.kind)]}});
    setPlace(entry, function.file, function.line);
    return entry;
}

// U37: an object of JSON with more members at its end.
std::string withMembers(std::string object, const std::string& members)
{
    if (!members.empty()) {
        object.pop_back();
        object += "," + members + "}";
    }

    return object;
}

json::Value summaryValue(const Profile& profile)
{
    const auto summary = summarize(profile);
    auto value = json::Value::makeObject({{"version", 1},
                                          {"mode", profile.calls ? "calls" : "samples"},
                                          {"time", microseconds(summary.time)},
                                          {"waiting", microseconds(summary.waiting)}});

    if (!profile.calls) {
        value.set("interval", static_cast<std::int64_t>(profile.interval.count()));
        value.set("samples", profile.samples.size());
    }

    value.set("files", filesValue(profile));
    auto functions = json::Value::makeArray();

    for (const auto& time : summary.functions) {
        auto entry = functionValue(profile.functions[time.function]);
        entry.set("self", microseconds(time.self));
        entry.set("total", microseconds(time.total));

        if (profile.calls) {
            entry.set("calls", static_cast<std::int64_t>(time.calls));
        }

        functions.push(std::move(entry));
    }

    value.set("functions", std::move(functions));
    auto lines = json::Value::makeArray();

    for (const auto& time : summary.lines) {
        auto entry = json::Value::makeObject();
        setPlace(entry, time.file, time.line);
        entry.set("self", microseconds(time.self));
        entry.set("total", microseconds(time.total));
        lines.push(std::move(entry));
    }

    value.set("lines", std::move(lines));
    auto waitsValue = json::Value::makeArray();

    for (const auto& wait : summary.waits) {
        auto entry = json::Value::makeObject({{"name", profile.functions[wait.function].name}});
        setPlace(entry, wait.file, wait.line);
        entry.set("time", microseconds(wait.time));
        waitsValue.push(std::move(entry));
    }

    value.set("waits", std::move(waitsValue));
    return value;
}

// The tree of a `.cpuprofile`: a node per function called from another one (whatever the lines), under `(root)`; the
// stacks that wait are under `(waiting)`, apart from the ones that work.
class CpuProfileWriter
{
public:
    explicit CpuProfileWriter(const Profile& profile) : m_profile(profile)
    {
        m_nodes.push_back(Node{"(root)", {}, -1, {}, {}, 0});
    }

    std::string write(const std::string& members)
    {
        std::vector<std::uint32_t> nodes;
        nodes.reserve(m_profile.nodes.size());

        for (std::uint32_t i = 0; i < m_profile.nodes.size(); ++i) {
            nodes.push_back(waits(m_profile, m_profile.nodes[i]) ? stackNode(i, m_waiting, true)
                                                                 : stackNode(i, m_working, false));
        }

        // The time of a sample is the difference between the times of the next one and its own.
        std::string samples;
        std::string deltas = "0";
        std::int64_t total = 0;
        const auto add = [&](std::uint32_t node, std::int64_t time, std::uint64_t ticks) {
            const auto written = nodes[node];
            samples += (samples.empty() ? "" : ",") + std::to_string(written + 1);
            deltas += "," + std::to_string(time);
            total += time;
            m_nodes[written].hits += ticks;

            if (const auto line = m_profile.nodes[node].line; line >= 0) {
                m_nodes[written].lines[line] += ticks;
            }
        };

        if (m_profile.calls) {
            for (std::uint32_t i = 0; i < m_profile.nodes.size(); ++i) {
                add(i, microseconds(m_profile.nodes[i].self), 1);
            }
        }
        else {
            for (const auto& sample : m_profile.samples) {
                add(sample.node, sample.microseconds, 1);
            }
        }

        // One difference per sample: the time of the last one is what is left up to endTime.
        if (const auto last = deltas.rfind(','); last != std::string::npos) {
            deltas.erase(last);
        }
        else {
            deltas.clear();
        }

        std::string out = "{\"nodes\":[";

        for (std::size_t i = 0; i < m_nodes.size(); ++i) {
            out += (i > 0 ? ",\n" : "\n") + nodeText(i);
        }

        out += "\n],\n\"startTime\":0,\"endTime\":" + std::to_string(total) + ",\n\"samples\":[" + samples +
               "],\n\"timeDeltas\":[" + deltas +
               "],\n\"ikizama\":" + withMembers(summaryValue(m_profile).dump(), members) + "}\n";
        return out;
    }

private:
    struct Node
    {
        std::string name;
        std::string url;
        std::int32_t line = -1;
        std::vector<std::size_t> children;
        std::map<std::int32_t, std::uint64_t> lines;
        std::uint64_t hits = 0;
    };

    // The node of a function under another one.
    std::uint32_t child(std::uint32_t parent, std::uint32_t profileNode)
    {
        const auto function = m_profile.nodes[profileNode].function;
        const auto [it, added] = m_children.try_emplace({parent, function}, static_cast<std::uint32_t>(m_nodes.size()));

        if (added) {
            const auto& f = m_profile.functions[function];
            Node node;
            node.name = f.name;
            node.line = f.line;
            node.url = urlOf(m_profile, f);

            m_nodes[parent].children.push_back(m_nodes.size());
            m_nodes.push_back(std::move(node));
        }

        return it->second;
    }

    // The node of a whole stack, under `(root)` or under `(waiting)`: what works may have been called by a function that
    // waits (a handler, by the loop of the events).
    std::uint32_t stackNode(std::uint32_t profileNode, std::map<std::uint32_t, std::uint32_t>& known, bool waiting)
    {
        if (const auto it = known.find(profileNode); it != known.end()) {
            return it->second;
        }

        const auto parent = m_profile.nodes[profileNode].parent;
        const auto above = parent != Profile::NONE ? stackNode(parent, known, waiting) : waiting ? waitingRoot() : 0;
        const auto node = child(above, profileNode);
        known[profileNode] = node;
        return node;
    }

    std::uint32_t waitingRoot()
    {
        if (m_waitingRoot == 0) {
            m_waitingRoot = static_cast<std::uint32_t>(m_nodes.size());
            m_nodes[0].children.push_back(m_nodes.size());
            m_nodes.push_back(Node{"(waiting)", {}, -1, {}, {}, 0});
        }

        return m_waitingRoot;
    }

    [[nodiscard]] std::string nodeText(std::size_t index) const
    {
        const auto& node = m_nodes[index];
        std::string out =
            "{\"id\":" + std::to_string(index + 1) + ",\"callFrame\":{\"functionName\":" + json::quote(node.name) +
            ",\"scriptId\":\"0\",\"url\":" + json::quote(node.url) + ",\"lineNumber\":" + std::to_string(node.line) +
            ",\"columnNumber\":" + (node.line < 0 ? "-1" : "0") + "},\"hitCount\":" + std::to_string(node.hits);

        if (!node.children.empty()) {
            out += ",\"children\":[";

            for (std::size_t i = 0; i < node.children.size(); ++i) {
                out += (i > 0 ? "," : "") + std::to_string(node.children[i] + 1);
            }

            out += "]";
        }

        if (!node.lines.empty()) {
            out += ",\"positionTicks\":[";
            bool first = true;

            for (const auto& [line, ticks] : node.lines) {
                out += std::string(first ? "" : ",") + "{\"line\":" + std::to_string(line + 1) +
                       ",\"ticks\":" + std::to_string(ticks) + "}";
                first = false;
            }

            out += "]";
        }

        return out + "}";
    }

    const Profile& m_profile;
    std::vector<Node> m_nodes;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> m_children;
    std::map<std::uint32_t, std::uint32_t> m_working;
    std::map<std::uint32_t, std::uint32_t> m_waiting;
    std::uint32_t m_waitingRoot = 0;
};

} // namespace

void Profile::add(const Profile& other)
{
    std::vector<std::int32_t> fileOf;

    for (const auto& file : other.files) {
        const auto it = std::ranges::find(files, file);
        fileOf.push_back(static_cast<std::int32_t>(it - files.begin()));

        if (it == files.end()) {
            files.push_back(file);
        }
    }

    std::vector<std::uint32_t> functionOf;

    for (auto function : other.functions) {
        if (function.file >= 0) {
            function.file = fileOf[static_cast<std::size_t>(function.file)];
        }

        const auto it = std::ranges::find(functions, function);
        functionOf.push_back(static_cast<std::uint32_t>(it - functions.begin()));

        if (it == functions.end()) {
            functions.push_back(std::move(function));
        }
    }

    std::map<std::tuple<std::uint32_t, std::uint32_t, std::int32_t>, std::uint32_t> known;

    for (std::uint32_t i = 0; i < nodes.size(); ++i) {
        known.emplace(std::tuple(nodes[i].parent, nodes[i].function, nodes[i].line), i);
    }

    std::vector<std::uint32_t> nodeOf;

    for (auto node : other.nodes) {
        node.function = functionOf[node.function];

        if (node.parent != NONE) {
            node.parent = nodeOf[node.parent];
        }

        const auto [it, added] = known.try_emplace(std::tuple(node.parent, node.function, node.line),
                                                   static_cast<std::uint32_t>(nodes.size()));
        nodeOf.push_back(it->second);

        if (added) {
            nodes.push_back(node);
        }
        else {
            nodes[it->second].self += node.self;
            nodes[it->second].count += node.count;
        }
    }

    for (auto sample : other.samples) {
        sample.node = nodeOf[sample.node];
        samples.push_back(sample);
    }

    calls = calls || other.calls;
    time = other.time;
    interval = std::max(interval, other.interval);

    // T94: after what there is: the other program ran later, and its objects went with it.
    std::vector<std::uint32_t> typeOf;

    for (const auto& type : other.memory.types) {
        const auto it = std::ranges::find(memory.types, type);
        typeOf.push_back(static_cast<std::uint32_t>(it - memory.types.begin()));

        if (it == memory.types.end()) {
            memory.types.push_back(type);
        }
    }

    const auto start = memory.duration;

    for (auto& allocation : memory.allocations) {
        allocation.freed = allocation.freed == MemoryProfile::NEVER ? start : allocation.freed;
    }

    for (auto allocation : other.memory.allocations) {
        allocation.node = nodeOf[allocation.node];
        allocation.type = typeOf[allocation.type];
        allocation.time += start;

        if (allocation.freed != MemoryProfile::NEVER) {
            allocation.freed += start;
        }

        memory.allocations.push_back(allocation);
    }

    for (auto point : other.memory.points) {
        point.time += start;
        memory.points.push_back(point);
    }

    if (other.memory.peak > memory.peak) {
        memory.peak = other.memory.peak;
        memory.peakTime = start + other.memory.peakTime;
    }

    memory.interval = std::max(memory.interval, other.memory.interval);
    memory.step = std::max(memory.step, other.memory.step);
    memory.duration += other.memory.duration;
    memory.allocated += other.memory.allocated;
    memory.end = other.memory.end;
    memory.collector += other.memory.collector;
    memory.pause = std::max(memory.pause, other.memory.pause);
    memory.cycles += other.memory.cycles;
}

MemorySummary summarizeMemory(const Profile& profile)
{
    const auto& memory = profile.memory;
    std::map<std::uint32_t, MemorySummary::FunctionBytes> functions;
    std::map<std::pair<std::int32_t, std::int32_t>, MemorySummary::LineBytes> lines;
    std::vector<MemorySummary::TypeBytes> types(memory.types.size());

    for (const auto& allocation : memory.allocations) {
        const bool atEnd = allocation.freed == MemoryProfile::NEVER;
        const bool atPeak = allocation.time <= memory.peakTime && (atEnd || allocation.freed > memory.peakTime);
        const auto add = [&](MemorySummary::Bytes& bytes) {
            bytes.allocated += allocation.bytes;
            bytes.peak += atPeak ? allocation.bytes : 0;
            bytes.end += atEnd ? allocation.bytes : 0;
        };
        const auto function = profile.nodes[allocation.node].function;
        add(functions[function]);
        functions[function].function = function;
        add(types[allocation.type]);
        types[allocation.type].type = allocation.type;

        if (const auto node = programNode(profile, allocation.node); node != Profile::NONE) {
            const auto file = profile.functions[profile.nodes[node].function].file;
            const auto line = profile.nodes[node].line;

            if (file >= 0 && line >= 0) {
                auto& bytes = lines[{file, line}];
                add(bytes);
                bytes.file = file;
                bytes.line = line;
            }
        }
    }

    MemorySummary summary;

    for (const auto& [function, bytes] : functions) {
        summary.functions.push_back(bytes);
    }

    for (const auto& [line, bytes] : lines) {
        summary.lines.push_back(bytes);
    }

    summary.types = std::move(types);
    const auto most = [](const auto& a, const auto& b) {
        return a.allocated != b.allocated ? a.allocated > b.allocated : a.peak > b.peak;
    };
    std::ranges::stable_sort(summary.functions, most);
    std::ranges::stable_sort(summary.lines, most);
    std::ranges::stable_sort(summary.types, most);
    return summary;
}

ProfileSummary summarize(const Profile& profile)
{
    ProfileSummary summary;
    const auto& nodes = profile.nodes;
    // The time of each node with its descendants, without the waits: a parent comes before its children.
    std::vector<nanoseconds> total(nodes.size());

    for (std::size_t i = nodes.size(); i-- > 0;) {
        if (waits(profile, nodes[i])) {
            // The time of the application is not of the program, not even as a wait.
            if (profile.functions[nodes[i].function].kind != Kind::Host) {
                summary.waiting += nodes[i].self;
            }
        }
        else {
            total[i] += nodes[i].self;
            summary.time += nodes[i].self;
        }

        if (nodes[i].parent != Profile::NONE) {
            total[nodes[i].parent] += total[i];
        }
    }

    // The total of a function (or of a line) is the one of its outermost nodes: a walk of the tree counts the ones open.
    std::vector<std::vector<std::uint32_t>> children(nodes.size());
    std::vector<std::uint32_t> roots;

    for (std::uint32_t i = 0; i < nodes.size(); ++i) {
        (nodes[i].parent == Profile::NONE ? roots : children[nodes[i].parent]).push_back(i);
    }

    using Line = std::pair<std::int32_t, std::int32_t>;
    std::vector<ProfileSummary::FunctionTime> functions(profile.functions.size());
    std::vector<std::size_t> openFunctions(profile.functions.size());
    std::map<Line, ProfileSummary::LineTime> lines;
    std::map<Line, std::size_t> openLines;
    std::map<std::tuple<std::uint32_t, std::int32_t, std::int32_t>, nanoseconds> waiting;
    const auto lineOf = [&](std::uint32_t node) {
        const auto& function = profile.functions[nodes[node].function];
        return isProgram(function) && function.file >= 0 && nodes[node].line >= 0
                   ? Line(function.file, nodes[node].line)
                   : Line(-1, -1);
    };

    struct Step
    {
        std::uint32_t node;
        bool leaving;
    };
    std::vector<Step> steps;

    for (const auto root : roots) {
        steps.push_back({root, false});
    }

    while (!steps.empty()) {
        const auto [index, leaving] = steps.back();
        steps.pop_back();
        const auto& node = nodes[index];
        const auto line = lineOf(index);

        if (leaving) {
            --openFunctions[node.function];

            if (line.first >= 0) {
                --openLines[line];
            }

            continue;
        }

        const bool isWait = waits(profile, node);
        auto& function = functions[node.function];
        function.function = node.function;
        function.calls += profile.calls ? node.count : 0;
        function.self += isWait ? nanoseconds(0) : node.self;

        if (openFunctions[node.function]++ == 0) {
            function.total += total[index];
        }

        if (line.first >= 0 && openLines[line]++ == 0) {
            lines[line].total += total[index];
        }

        const auto program = programNode(profile, index);
        const auto programLine = program == Profile::NONE ? Line(-1, -1) : lineOf(program);

        if (isWait && profile.functions[node.function].kind != Kind::Host) {
            waiting[{node.function, programLine.first, programLine.second}] += node.self;
        }
        else if (!isWait && programLine.first >= 0) {
            lines[programLine].self += node.self;
        }

        steps.push_back({index, true});

        for (const auto child : children[index]) {
            steps.push_back({child, false});
        }
    }

    for (std::size_t i = 0; i < functions.size(); ++i) {
        // What only waits is in the waits.
        if (!profile.functions[i].waits && (functions[i].total.count() > 0 || functions[i].calls > 0)) {
            summary.functions.push_back(functions[i]);
        }
    }

    for (auto& [line, time] : lines) {
        if (time.total.count() > 0) {
            time.file = line.first;
            time.line = line.second;
            summary.lines.push_back(time);
        }
    }

    for (const auto& [key, time] : waiting) {
        if (time.count() > 0) {
            summary.waits.push_back({std::get<0>(key), std::get<1>(key), std::get<2>(key), time});
        }
    }

    const auto expensive = [](const auto& a, const auto& b) {
        return a.self != b.self ? a.self > b.self : a.total > b.total;
    };
    std::ranges::stable_sort(summary.functions, expensive);
    std::ranges::stable_sort(summary.lines, expensive);
    std::ranges::stable_sort(summary.waits, [](const auto& a, const auto& b) { return a.time > b.time; });
    return summary;
}

std::string profileText(const Profile& profile, std::size_t count)
{
    const auto summary = summarize(profile);
    std::string text = "profile: " + timeText(summary.time) + " at work";

    if (summary.waiting.count() > 0) {
        text += ", " + timeText(summary.waiting) + " waiting";
    }

    if (profile.calls) {
        text += "; every call measured, which slows down the small functions most of all\n";
    }
    else {
        const auto samples = profile.samples.size();
        text += ", " + std::to_string(samples) + (samples == 1 ? " sample\n" : " samples\n");
    }

    if (summary.functions.empty() && summary.waits.empty()) {
        return text;
    }

    const auto times = [&](nanoseconds self, nanoseconds total) {
        return right(timeText(self), 10) + right(shareText(self, summary.time), 7) + right(timeText(total), 11) +
               right(shareText(total, summary.time), 7);
    };
    const auto more = [&](std::size_t all, const char* what) {
        if (all > count) {
            text += "      ... and " + std::to_string(all - count) + " more " + what + "\n";
        }
    };

    if (!summary.functions.empty()) {
        text += "\n      self             total         " + std::string(profile.calls ? "       calls" : "") +
                "  function\n";

        for (std::size_t i = 0; i < std::min(count, summary.functions.size()); ++i) {
            const auto& time = summary.functions[i];
            const auto& function = profile.functions[time.function];
            const auto place = placeText(profile, function.file, function.line);
            text += times(time.self, time.total) + (profile.calls ? right(std::to_string(time.calls), 12) : "") + "  " +
                    function.name + (place.empty() ? "" : "  " + place) + "\n";
        }

        more(summary.functions.size(), "functions");
    }

    if (!summary.lines.empty()) {
        text += "\n      self             total           line\n";

        for (std::size_t i = 0; i < std::min(count, summary.lines.size()); ++i) {
            const auto& time = summary.lines[i];
            text += times(time.self, time.total) + "  " + placeText(profile, time.file, time.line) + "\n";
        }

        more(summary.lines.size(), "lines");
    }

    if (!summary.waits.empty()) {
        text += "\n   waiting  function\n";

        for (std::size_t i = 0; i < std::min(count, summary.waits.size()); ++i) {
            const auto& wait = summary.waits[i];
            const auto place = placeText(profile, wait.file, wait.line);
            text += right(timeText(wait.time), 10) + "  " + profile.functions[wait.function].name +
                    (place.empty() ? "" : "  " + place) + "\n";
        }

        more(summary.waits.size(), "waits");
    }

    return text;
}

std::string cpuProfile(const Profile& profile, const std::string& members)
{
    return CpuProfileWriter(profile).write(members);
}

// T94: the memory.

std::string memoryText(const Profile& profile, std::size_t count)
{
    const auto& memory = profile.memory;
    const auto summary = summarizeMemory(profile);
    std::string text = "memory: " + bytesText(memory.peak) + " at most (after " + timeText(memory.peakTime) + "), " +
                       bytesText(memory.end) + " at the end, " + bytesText(memory.allocated) + " allocated in " +
                       timeText(memory.duration) + "\n";

    if (memory.collector.count() > 0) {
        text += "garbage collector: " + timeText(memory.collector) + " in " + std::to_string(memory.cycles) +
                (memory.cycles == 1 ? " cycle" : " cycles") + ", the longest pause " + timeText(memory.pause) + "\n";
    }

    if (memory.allocations.empty()) {
        return text;
    }

    const auto table = [&](const char* title, const auto& rows, const char* what, const auto& nameOf) {
        if (rows.empty()) {
            return;
        }

        text += "\n   allocated          at the peak  at the end  " + std::string(title) + "\n";

        for (std::size_t i = 0; i < std::min(count, rows.size()); ++i) {
            const auto& row = rows[i];
            text += right(bytesText(row.allocated), 12) + right(shareText(row.allocated, memory.allocated), 7) +
                    right(bytesText(row.peak), 13) + right(bytesText(row.end), 12) + "  " + nameOf(row) + "\n";
        }

        if (rows.size() > count) {
            text += "      ... and " + std::to_string(rows.size() - count) + " more " + what + "\n";
        }
    };
    table("line", summary.lines, "lines", [&](const auto& row) { return placeText(profile, row.file, row.line); });
    table("function", summary.functions, "functions", [&](const auto& row) {
        const auto& function = profile.functions[row.function];
        const auto place = placeText(profile, function.file, function.line);
        return function.name + (place.empty() ? "" : "  " + place);
    });
    table("type", summary.types, "types", [&](const auto& row) { return memory.types[row.type]; });
    return text;
}

namespace {

// {"time":[...],"bytes":[...]}: a table by columns, much shorter than an object per row.
class Columns
{
public:
    template <typename Rows, typename F>
    Columns& add(const char* name, const Rows& rows, const F& valueOf)
    {
        m_text += (m_text.empty() ? "{" : ",") + std::string("\"") + name + "\":[";
        bool first = true;

        for (const auto& row : rows) {
            m_text += (first ? "" : ",") + std::to_string(valueOf(row));
            first = false;
        }

        m_text += "]";
        return *this;
    }

    [[nodiscard]] std::string text() const
    {
        return m_text + "}";
    }

private:
    std::string m_text;
};

std::string pointsText(std::span<const MemoryProfile::Point> points)
{
    using Point = MemoryProfile::Point;
    return Columns()
        .add("time", points, [](const Point& p) { return p.time.count(); })
        .add("bytes", points, [](const Point& p) { return p.bytes; })
        .add("most", points, [](const Point& p) { return p.most; })
        .add("allocated", points, [](const Point& p) { return p.allocated; })
        .add("collector", points, [](const Point& p) { return microseconds(p.collector); })
        .add("pause", points, [](const Point& p) { return microseconds(p.pause); })
        .add("cycles", points, [](const Point& p) { return p.cycles; })
        .text();
}

void setBytes(json::Value& entry, const MemorySummary::Bytes& bytes)
{
    entry.set("allocated", static_cast<std::int64_t>(bytes.allocated));
    entry.set("peak", static_cast<std::int64_t>(bytes.peak));
    entry.set("end", static_cast<std::int64_t>(bytes.end));
}

json::Value linesValue(const MemorySummary& summary, std::size_t count)
{
    auto lines = json::Value::makeArray();

    for (std::size_t i = 0; i < std::min(count, summary.lines.size()); ++i) {
        const auto& line = summary.lines[i];
        auto entry = json::Value::makeObject();
        setPlace(entry, line.file, line.line);
        setBytes(entry, line);
        lines.push(std::move(entry));
    }

    return lines;
}

json::Value typesValue(const Profile& profile, const MemorySummary& summary, std::size_t count)
{
    auto types = json::Value::makeArray();

    for (std::size_t i = 0; i < std::min(count, summary.types.size()); ++i) {
        const auto& type = summary.types[i];
        auto entry = json::Value::makeObject({{"type", profile.memory.types[type.type]}});
        setBytes(entry, type);
        types.push(std::move(entry));
    }

    return types;
}

} // namespace

std::string memoryJson(const Profile& profile)
{
    const auto& memory = profile.memory;
    const auto summary = summarizeMemory(profile);
    auto functions = json::Value::makeArray();

    for (const auto& function : profile.functions) {
        functions.push(functionValue(function));
    }

    auto types = json::Value::makeArray();

    for (const auto& type : memory.types) {
        types.push(type);
    }

    auto byFunction = json::Value::makeArray();

    for (const auto& bytes : summary.functions) {
        auto entry = json::Value::makeObject({{"function", static_cast<std::int64_t>(bytes.function)}});
        setBytes(entry, bytes);
        byFunction.push(std::move(entry));
    }

    const auto all = std::size_t(-1);
    auto value =
        json::Value::makeObject({{"version", 1},
                                 {"mode", "memory"},
                                 {"interval", static_cast<std::int64_t>(memory.interval)},
                                 {"duration", static_cast<std::int64_t>(memory.duration.count())},
                                 {"allocated", static_cast<std::int64_t>(memory.allocated)},
                                 {"peak",
                                  json::Value::makeObject({{"time", static_cast<std::int64_t>(memory.peakTime.count())},
                                                           {"bytes", static_cast<std::int64_t>(memory.peak)}})},
                                 {"end", static_cast<std::int64_t>(memory.end)},
                                 {"collector",
                                  json::Value::makeObject({{"time", microseconds(memory.collector)},
                                                           {"pause", microseconds(memory.pause)},
                                                           {"cycles", static_cast<std::int64_t>(memory.cycles)}})},
                                 {"files", filesValue(profile)},
                                 {"functions", std::move(functions)},
                                 {"types", std::move(types)},
                                 {"byLine", linesValue(summary, all)},
                                 {"byFunction", std::move(byFunction)},
                                 {"byType", typesValue(profile, summary, all)},
                                 {"step", static_cast<std::int64_t>(memory.step.count())}});
    auto text = value.dump();
    text.pop_back();
    using Node = Profile::Node;
    using Allocation = MemoryProfile::Allocation;
    const auto idOf = [](std::uint32_t id) {
        return id == Profile::NONE ? std::int64_t(-1) : std::int64_t(id);
    };
    return text + ",\n\"points\":" + pointsText(memory.points) + ",\n\"nodes\":" +
           Columns()
               .add("function", profile.nodes, [](const Node& n) { return n.function; })
               .add("parent", profile.nodes, [&](const Node& n) { return idOf(n.parent); })
               .add("line", profile.nodes, [](const Node& n) { return n.line + 1; })
               .text() +
           ",\n\"allocations\":" +
           Columns()
               .add("time", memory.allocations, [](const Allocation& a) { return a.time.count(); })
               .add("freed", memory.allocations, [](const Allocation& a) { return a.freed.count(); })
               .add("node", memory.allocations, [](const Allocation& a) { return a.node; })
               .add("type", memory.allocations, [](const Allocation& a) { return a.type; })
               .add("bytes", memory.allocations, [](const Allocation& a) { return a.bytes; })
               .text() +
           "}";
}

std::string heapProfile(const Profile& profile)
{
    // As the calls of cpuProfile(): the nodes of a function that differ by the line are one.
    struct Node
    {
        std::uint32_t function = Profile::NONE;
        std::uint64_t bytes = 0;
        std::vector<std::size_t> children;
    };
    std::vector<Node> nodes(1);
    std::map<std::pair<std::size_t, std::uint32_t>, std::size_t> known;
    std::vector<std::size_t> nodeOf;
    // Only the stacks that allocated.
    std::vector<bool> used(profile.nodes.size());

    for (const auto& allocation : profile.memory.allocations) {
        used[allocation.node] = true;
    }

    for (std::size_t i = profile.nodes.size(); i-- > 0;) {
        if (used[i] && profile.nodes[i].parent != Profile::NONE) {
            used[profile.nodes[i].parent] = true;
        }
    }

    for (std::size_t i = 0; i < profile.nodes.size(); ++i) {
        const auto& node = profile.nodes[i];

        if (!used[i]) {
            nodeOf.push_back(0);
            continue;
        }

        const auto parent = node.parent == Profile::NONE ? 0 : nodeOf[node.parent];
        const auto [it, added] = known.try_emplace({parent, node.function}, nodes.size());
        nodeOf.push_back(it->second);

        if (added) {
            nodes[parent].children.push_back(nodes.size());
            nodes.push_back(Node{node.function, 0, {}});
        }
    }

    std::string samples;

    for (std::size_t i = 0; i < profile.memory.allocations.size(); ++i) {
        const auto& allocation = profile.memory.allocations[i];
        nodes[nodeOf[allocation.node]].bytes += allocation.bytes;
        samples += (i > 0 ? "," : "") + std::string("{\"size\":") + std::to_string(allocation.bytes) +
                   ",\"nodeId\":" + std::to_string(nodeOf[allocation.node] + 1) +
                   ",\"ordinal\":" + std::to_string(i + 1) + "}";
    }

    // The nodes are inside each other, as deep as the recorded stacks (Profiler::MAX_DEPTH and the native functions):
    // written with a stack of ours.
    std::string out = "{\"head\":";
    struct Step
    {
        std::size_t node;
        std::size_t child;
    };
    const auto open = [&](std::size_t index) {
        const auto& node = nodes[index];
        std::string name = "(root)";
        std::string url;
        std::int32_t line = -1;

        if (node.function != Profile::NONE) {
            const auto& function = profile.functions[node.function];
            name = function.name;
            line = function.line;
            url = urlOf(profile, function);
        }

        out += "{\"callFrame\":{\"functionName\":" + json::quote(name) +
               ",\"scriptId\":\"0\",\"url\":" + json::quote(url) + ",\"lineNumber\":" + std::to_string(line) +
               ",\"columnNumber\":" + (line < 0 ? "-1" : "0") + "},\"selfSize\":" + std::to_string(node.bytes) +
               ",\"id\":" + std::to_string(index + 1) + ",\"children\":[";
    };
    std::vector<Step> steps{{0, 0}};
    open(0);

    while (!steps.empty()) {
        auto& [index, child] = steps.back();

        if (child == nodes[index].children.size()) {
            out += "]}";
            steps.pop_back();
            continue;
        }

        const auto next = nodes[index].children[child++];
        out += child > 1 ? ",\n" : "\n";
        open(next);
        steps.push_back({next, 0});
    }

    return out + ",\n\"samples\":[" + samples + "],\n\"ikizama\":" + memoryJson(profile) + "}\n";
}

std::string progressLine(const Profile& profile,
                         std::span<const MemoryProfile::Point> recent,
                         std::size_t count,
                         const std::string& members)
{
    auto value = json::Value::makeObject({{"version", 1}, {"files", filesValue(profile)}});

    if (profile.time) {
        const auto summary = summarize(profile);
        auto functions = json::Value::makeArray();
        auto lines = json::Value::makeArray();

        for (std::size_t i = 0; i < std::min(count, summary.functions.size()); ++i) {
            const auto& time = summary.functions[i];
            auto entry = functionValue(profile.functions[time.function]);
            entry.set("self", microseconds(time.self));
            entry.set("total", microseconds(time.total));
            functions.push(std::move(entry));
        }

        for (std::size_t i = 0; i < std::min(count, summary.lines.size()); ++i) {
            const auto& time = summary.lines[i];
            auto entry = json::Value::makeObject();
            setPlace(entry, time.file, time.line);
            entry.set("self", microseconds(time.self));
            entry.set("total", microseconds(time.total));
            lines.push(std::move(entry));
        }

        value.set("time",
                  json::Value::makeObject({{"time", microseconds(summary.time)},
                                           {"waiting", microseconds(summary.waiting)},
                                           {"functions", std::move(functions)},
                                           {"lines", std::move(lines)}}));
    }

    if (profile.memory.interval == 0) {
        return withMembers(value.dump(), members);
    }

    const auto& memory = profile.memory;
    const auto summary = summarizeMemory(profile);
    value.set("memory",
              json::Value::makeObject({{"duration", static_cast<std::int64_t>(memory.duration.count())},
                                       {"allocated", static_cast<std::int64_t>(memory.allocated)},
                                       {"peak", static_cast<std::int64_t>(memory.peak)},
                                       {"lines", linesValue(summary, count)},
                                       {"types", typesValue(profile, summary, count)}}));
    auto text = value.dump();
    text.pop_back();
    return withMembers(text + ",\"points\":" + pointsText(recent) + "}", members);
}

} // namespace vm
} // namespace core
} // namespace ikizama
