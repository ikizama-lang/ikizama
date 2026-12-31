// T94: the profile of the memory (ProfileOptions::memoryInterval): who allocates, what is in use at the peak and at the
// end, the points in the time, the files.

#include <ikizama/embed.h>

#include <ikizama/core/common/json.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <vector>

using namespace ::ikizama::embed;
using namespace std::chrono_literals;
namespace json = ::ikizama::core::common::json;

namespace {

ProfileOptions memoryOnly(std::uint64_t interval = 4096)
{
    ProfileOptions options;
    options.time = false;
    options.memoryInterval = interval;
    return options;
}

struct Recorded
{
    Profile profile;
    MemorySummary summary;
    std::string error;

    // 1-based, of the main file.
    [[nodiscard]] MemorySummary::Bytes line(int number) const
    {
        for (const auto& bytes : summary.lines) {
            if (bytes.file == 0 && bytes.line == number - 1) {
                return bytes;
            }
        }

        return {};
    }

    [[nodiscard]] MemorySummary::Bytes function(const std::string& name) const
    {
        for (const auto& bytes : summary.functions) {
            if (profile.functions[bytes.function].name == name) {
                return bytes;
            }
        }

        return {};
    }

    [[nodiscard]] MemorySummary::Bytes type(const std::string& name) const
    {
        for (const auto& bytes : summary.types) {
            if (profile.memory.types[bytes.type] == name) {
                return bytes;
            }
        }

        return {};
    }

    [[nodiscard]] double share(std::uint64_t bytes) const
    {
        return static_cast<double>(bytes) / static_cast<double>(std::max<std::uint64_t>(profile.memory.allocated, 1));
    }
};

// What is true of every profile, and of its file.
void check(const Recorded& recorded)
{
    const auto& profile = recorded.profile;
    const auto& memory = profile.memory;
    std::uint64_t sampled = 0;
    auto before = 0us;

    for (const auto& allocation : memory.allocations) {
        ASSERT_LT(allocation.node, profile.nodes.size());
        ASSERT_LT(allocation.type, memory.types.size());
        EXPECT_GE(allocation.time, before);
        EXPECT_LE(allocation.time, memory.duration);
        EXPECT_TRUE(allocation.freed == MemoryProfile::NEVER || allocation.freed >= allocation.time);
        before = allocation.time;
        sampled += allocation.bytes;
    }

    // The samples cover everything but what was allocated after the last one.
    EXPECT_LE(sampled, memory.allocated);
    std::uint64_t inPoints = 0;
    before = -1us;

    for (const auto& point : memory.points) {
        EXPECT_GT(point.time, before);
        EXPECT_LE(point.bytes, point.most);
        EXPECT_LE(point.most, memory.peak);
        before = point.time;
        inPoints += point.allocated;
    }

    EXPECT_EQ(inPoints, memory.allocated);
    EXPECT_LE(memory.end, memory.peak);
    EXPECT_LE(memory.peakTime, memory.duration);
    EXPECT_LE(memory.pause, memory.collector);

    const auto file = json::parse(heapProfile(profile));
    std::set<std::int64_t> ids;
    std::int64_t selfSize = 0;
    std::vector<const json::Value*> nodes{&file["head"]};

    while (!nodes.empty()) {
        const auto& node = *nodes.back();
        nodes.pop_back();
        EXPECT_TRUE(ids.insert(node["id"].asInteger()).second);
        EXPECT_TRUE(node["callFrame"]["functionName"].isString());
        selfSize += node["selfSize"].asInteger();

        for (const auto& child : node["children"].asArray()) {
            nodes.push_back(&child);
        }
    }

    EXPECT_EQ(selfSize, static_cast<std::int64_t>(sampled));

    for (const auto& sample : file["samples"].asArray()) {
        EXPECT_TRUE(ids.contains(sample["nodeId"].asInteger()));
    }

    const auto& own = file["ikizama"];
    EXPECT_EQ(own["mode"].asString(), "memory");
    EXPECT_EQ(own["points"]["time"].asArray().size(), memory.points.size());
    EXPECT_EQ(own["allocations"]["freed"].asArray().size(), memory.allocations.size());
    EXPECT_EQ(own["nodes"]["parent"].asArray().size(), profile.nodes.size());
}

Recorded finish(Vm& vm, std::string error = {})
{
    Recorded result;
    result.profile = vm.stopProfile();
    result.summary = summarizeMemory(result.profile);
    result.error = std::move(error);
    check(result);
    return result;
}

Recorded run(const std::string& source, const ProfileOptions& options = memoryOnly(), Options settings = {})
{
    settings.onOutput = [](std::string_view) {
    };
    Vm vm(settings);
    const auto program = vm.compile(source, "main.iki");
    EXPECT_TRUE(program.ok()) << program.error().text;

    if (!program.ok()) {
        return {};
    }

    vm.startProfile(options);
    const auto ran = vm.run(program.value());
    return finish(vm, ran.ok() ? "" : ran.error().text);
}

} // namespace

TEST(MemoryProfileTests, theLineThatAllocatesAlmostEverything)
{
    const auto recorded = run(R"(fun texts(n : int) : int {
    var length = 0;
    for (var i = 0; i < n; i += 1) {
        const text = "the number " + i.toString() + " of many, in a text that is long enough";
        length += text.length();
    }
    return length;
}
const small = [1, 2, 3];
texts(20000);
)");
    EXPECT_GT(recorded.share(recorded.line(4).allocated), 0.95) << memoryText(recorded.profile);
    EXPECT_GT(recorded.share(recorded.function("texts").allocated), 0.5) << memoryText(recorded.profile);
    EXPECT_GT(recorded.share(recorded.type("string").allocated), 0.95);
    // Nothing is left of them.
    EXPECT_EQ(recorded.line(4).end, 0u);
    // The samples in use at the peak are the bytes of the peak: the garbage that the sweep had not freed yet too. One
    // sample more or less: with a collection after every allocation (IKIZAMA_GC_STRESS) the peak is smaller than one.
    EXPECT_NEAR(static_cast<double>(recorded.type("string").peak),
                static_cast<double>(recorded.profile.memory.peak),
                static_cast<double>(recorded.profile.memory.peak) * 0.1 + 4096)
        << memoryText(recorded.profile);
    EXPECT_GT(recorded.profile.memory.peak, recorded.profile.memory.end);
    EXPECT_GT(recorded.profile.memory.collector.count(), 0);
}

TEST(MemoryProfileTests, whatIsKeptAndWhatIsFreed)
{
    const auto recorded = run(R"(class Point {
    public var x : int = 0;
    fun init(x : int) { this.x = x; }
}
fun wasted(n : int) {
    for (var i = 0; i < n; i += 1) {
        const p = Point(i);
    }
}
var kept : list<Point> = [];
fun keep(n : int) {
    for (var i = 0; i < n; i += 1) {
        kept.push(Point(i));
    }
}
wasted(30000);
keep(30000);
)");
    const auto wasted = recorded.line(7);
    const auto kept = recorded.line(13);
    EXPECT_GT(wasted.allocated, 1000000u);
    EXPECT_EQ(wasted.end, 0u);
    EXPECT_GT(kept.allocated, 1000000u);
    // All but the smaller blocks that the list left while it grew.
    EXPECT_GT(kept.end, kept.allocated * 8 / 10) << memoryText(recorded.profile);
    EXPECT_GT(recorded.type("Point").end, 0u);
    // The samples of the list are of its growth.
    EXPECT_GT(recorded.type("list<Point>").allocated, 0u) << memoryText(recorded.profile);
    EXPECT_NEAR(static_cast<double>(kept.end),
                static_cast<double>(recorded.profile.memory.end),
                static_cast<double>(recorded.profile.memory.end) * 0.2);
}

TEST(MemoryProfileTests, nativeFunctionsAndContainers)
{
    const auto recorded = run(R"(import strings;
fun words() : int {
    var line = "a";
    for (var i = 0; i < 12; i += 1) {
        line = line + " " + line;
    }
    var n = 0;
    for (var i = 0; i < 20; i += 1) {
        n += strings::split(line, " ").length();
    }
    return n;
}
fun numbers() : int {
    var n = 0;
    for (var i = 0; i < 50; i += 1) {
        n += range(0, 10000).length();
    }
    return n;
}
words();
numbers();
)");
    EXPECT_GT(recorded.share(recorded.function("strings::split").allocated), 0.2) << memoryText(recorded.profile);
    EXPECT_GT(recorded.line(9).allocated, recorded.line(5).allocated);
    EXPECT_GT(recorded.share(recorded.line(16).allocated), 0.2) << memoryText(recorded.profile);
    EXPECT_GT(recorded.function("range").allocated, 0u) << memoryText(recorded.profile);
    EXPECT_GT(recorded.type("list<int>").allocated, 1000000u);
}

TEST(MemoryProfileTests, whatIsInUseAtAnError)
{
    const std::string source = R"(fun grow() {
    var all : list<string> = [];
    var i = 0;
    while (true) {
        all.push("text number " + i.toString() + " that is kept in the list");
        i += 1;
        if (i == 40000) {
            panic("stopped");
        }
    }
}
grow();
)";
    const auto stopped = run(source);
    EXPECT_NE(stopped.error.find("stopped"), std::string::npos);
    // The list was still there.
    EXPECT_GT(stopped.line(5).end, 1000000u) << memoryText(stopped.profile);

    Options limited;
    limited.memoryLimit = 2 * 1024 * 1024;
    const auto full = run(source, memoryOnly(), limited);
    EXPECT_NE(full.error.find("E0506"), std::string::npos);
    EXPECT_GT(full.line(5).end, 1000000u) << memoryText(full.profile);
}

TEST(MemoryProfileTests, withTheTime)
{
    for (const bool calls : {false, true}) {
        auto options = memoryOnly();
        options.time = true;
        options.calls = calls;
        options.interval = 200us;
        const auto recorded = run(R"(import strings;
fun make() : int {
    var n = 0;
    for (var i = 0; i < 60000; i += 1) {
        n += strings::repeat("ab", 40).length();
    }
    return n;
}
make();
)",
                                  options);
        EXPECT_GT(recorded.share(recorded.function("strings::repeat").allocated), 0.8) << memoryText(recorded.profile);
        const auto times = summarize(recorded.profile);
        const auto text = profileText(recorded.profile);
        EXPECT_GT(times.time.count(), 0);
        EXPECT_NE(text.find("make"), std::string::npos) << text;
    }
}

TEST(MemoryProfileTests, manyPointsAndSamplesAreJoined)
{
    // An interval of a few bytes: a sample at almost every allocation.
    const auto recorded = run(R"(var n = 0;
for (var i = 0; i < 400000; i += 1) {
    const pair = (i, i + 1);
    n += pair.0;
}
)",
                              memoryOnly(16));
    EXPECT_LE(recorded.profile.memory.points.size(), 2048u);
    // The objects are larger, and more of them are sampled, where the standard library has its checks (MSVC in Debug).
    EXPECT_LT(recorded.profile.memory.allocations.size(), 390000u);
    EXPECT_GT(recorded.share(recorded.line(3).allocated), 0.95);
}

TEST(MemoryProfileTests, progressWhileItRuns)
{
    std::vector<json::Value> lines;
    auto options = memoryOnly();
    options.time = true;
    options.progressInterval = 5ms;
    options.onProgress = [&](const Profile& profile, std::span<const MemoryProfile::Point> recent) {
        lines.push_back(json::parse(progressLine(profile, recent)));
    };
    const auto recorded = run(R"(fun work() : int {
    var n = 0;
    for (var i = 0; i < 300000; i += 1) {
        n += ("number " + i.toString()).length();
    }
    return n;
}
work();
)",
                              options);
    ASSERT_GE(lines.size(), 2u);
    std::int64_t before = -1;
    std::int64_t allocated = 0;

    for (const auto& line : lines) {
        for (const auto& time : line["points"]["time"].asArray()) {
            // The point of the last call may go on.
            EXPECT_GE(time.asInteger(), before);
            before = time.asInteger();
        }

        for (const auto& bytes : line["points"]["allocated"].asArray()) {
            allocated += bytes.asInteger();
        }

        EXPECT_LE(allocated, line["memory"]["allocated"].asInteger());
    }

    EXPECT_GT(allocated, 0);
    EXPECT_EQ(lines.back()["time"]["functions"].asArray().front()["name"].asString().empty(), false);
    EXPECT_EQ(lines.back()["memory"]["lines"].asArray().front()["line"].asInteger(), 4);
    EXPECT_GT(recorded.profile.memory.duration, 0us);
}

TEST(MemoryProfileTests, anApplicationThatCallsItsScript)
{
    Vm vm;
    const auto program = vm.compile(R"(var all : list<list<int>> = [];
export fun update(n : int) {
    all.push(range(0, n));
}
)",
                                    "main.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;
    ASSERT_TRUE(vm.run(program.value()).ok());
    vm.startProfile(memoryOnly());

    for (int i = 0; i < 100; ++i) {
        ASSERT_TRUE(vm.call("update", {1000}).ok());
    }

    const auto recorded = finish(vm);
    EXPECT_GT(recorded.line(3).end, 1000000u) << memoryText(recorded.profile);
    // Another profile starts from here, and the objects of the first one are not followed any more.
    vm.startProfile(memoryOnly());
    ASSERT_TRUE(vm.call("update", {1000}).ok());
    const auto second = finish(vm);
    EXPECT_LT(second.profile.memory.allocated, 100000u);
    vm.collectGarbage();

    const auto types = vm.memoryByType();
    ASSERT_FALSE(types.empty());
    EXPECT_EQ(types.front().type, "list<int>");
    EXPECT_EQ(types.front().objects, 101u);
}

TEST(MemoryProfileTests, theProfilesOfSeveralPrograms)
{
    Profile all;
    const auto first = run("var a = range(0, 100000);\n");
    const auto second = run("var b = range(0, 100000);\nvar c = b.reversed();\n");
    all.add(first.profile);
    all.add(second.profile);
    EXPECT_EQ(all.memory.allocated, first.profile.memory.allocated + second.profile.memory.allocated);
    EXPECT_EQ(all.memory.peak, second.profile.memory.peak);
    EXPECT_EQ(all.memory.duration, first.profile.memory.duration + second.profile.memory.duration);
    Recorded recorded;
    recorded.profile = all;
    recorded.summary = summarizeMemory(all);
    check(recorded);
}

TEST(MemoryProfileTests, withoutMemoryNothingIsRecorded)
{
    ProfileOptions options;
    const auto recorded = run("var a = range(0, 100000);\n", options);
    EXPECT_EQ(recorded.profile.memory.interval, 0u);
    EXPECT_TRUE(recorded.profile.memory.points.empty());
}

// A step of the collector, or a whole collection, after every allocation: the objects followed come and go all the time.
TEST(MemoryProfileTests, underTheStressOfTheCollector)
{
    using Stress = ::ikizama::core::vm::Heap::Stress;

    for (const auto stress : {Stress::Incremental, Stress::Full}) {
        Vm vm;
        vm.machine().setGcStressMode(stress);
        const auto program = vm.compile(R"(import strings;
class Node {
    public var next : Node | none = none;
    fun init(next : Node | none) { this.next = next; }
}
var last : Node | none = none;
for (var i = 0; i < 200; i += 1) {
    last = Node(last);
    const words = strings::split("a b c d", " ").map((w) => w + "!").sorted();
}
)",
                                        "main.iki");
        ASSERT_TRUE(program.ok()) << program.error().text;
        vm.startProfile(memoryOnly(64));
        const auto ran = vm.run(program.value());
        ASSERT_TRUE(ran.ok()) << ran.error().text;
        const auto recorded = finish(vm);
        EXPECT_GT(recorded.type("Node").end, 0u);
        EXPECT_EQ(recorded.line(9).end, 0u) << memoryText(recorded.profile);
    }
}
