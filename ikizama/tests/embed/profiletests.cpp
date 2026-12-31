// T93: the profile of the time (Vm::startProfile()): who has the time, not how much, which changes from run to run.

#include <ikizama/embed.h>

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/json.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace ::ikizama::embed;
using namespace std::chrono_literals;
namespace json = ::ikizama::core::common::json;

namespace {

ProfileOptions samples()
{
    return ProfileOptions{200us, false};
}

ProfileOptions everyCall()
{
    return ProfileOptions{ProfileOptions::DEFAULT_INTERVAL, true};
}

struct Profiled
{
    Profile profile;
    ProfileSummary summary;
    // Of the run; empty when it ended well.
    std::string error;

    [[nodiscard]] const ProfileSummary::FunctionTime* function(const std::string& name) const
    {
        const auto it = std::ranges::find_if(
            summary.functions, [&](const auto& time) { return profile.functions[time.function].name == name; });
        return it == summary.functions.end() ? nullptr : &*it;
    }

    [[nodiscard]] double self(const std::string& name) const
    {
        const auto* time = function(name);
        return time ? share(time->self) : 0;
    }

    [[nodiscard]] double total(const std::string& name) const
    {
        const auto* time = function(name);
        return time ? share(time->total) : 0;
    }

    [[nodiscard]] std::uint64_t calls(const std::string& name) const
    {
        const auto* time = function(name);
        return time ? time->calls : 0;
    }

    // 1-based, of the first file.
    [[nodiscard]] const ProfileSummary::LineTime* line(int number) const
    {
        const auto it = std::ranges::find_if(
            summary.lines, [&](const auto& time) { return time.file == 0 && time.line == number - 1; });
        return it == summary.lines.end() ? nullptr : &*it;
    }

    [[nodiscard]] double share(std::chrono::nanoseconds time) const
    {
        return static_cast<double>(time.count()) / static_cast<double>(std::max<std::int64_t>(summary.time.count(), 1));
    }

    [[nodiscard]] std::string text() const
    {
        return profileText(profile, 100);
    }

    // Whether a function was called by another one (directly).
    [[nodiscard]] bool called(const std::string& caller, const std::string& callee) const
    {
        return std::ranges::any_of(profile.nodes, [&](const auto& node) {
            return node.parent != Profile::NONE && profile.functions[node.function].name == callee &&
                   profile.functions[profile.nodes[node.parent].function].name == caller;
        });
    }
};

Profiled finish(Vm& vm, std::string error = {})
{
    Profiled result;
    result.profile = vm.stopProfile();
    result.summary = summarize(result.profile);
    result.error = std::move(error);
    return result;
}

Profiled run(const std::string& source, const ProfileOptions& options = samples(), Options settings = {})
{
    std::string output;
    settings.onOutput = [&output](std::string_view text) {
        output += text;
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

// The invariants of every profile and of its file.
void check(const Profiled& profiled)
{
    const auto& profile = profiled.profile;
    std::chrono::nanoseconds self{};

    for (std::size_t i = 0; i < profile.nodes.size(); ++i) {
        const auto& node = profile.nodes[i];
        ASSERT_LT(node.function, profile.functions.size());
        ASSERT_TRUE(node.parent == Profile::NONE || node.parent < i);
        ASSERT_GE(node.self.count(), 0);
        self += node.self;
    }

    for (const auto& time : profiled.summary.functions) {
        EXPECT_LE(time.self, time.total) << profile.functions[time.function].name;
        EXPECT_LE(time.total, profiled.summary.time) << profile.functions[time.function].name;
    }

    for (const auto& time : profiled.summary.lines) {
        EXPECT_LE(time.self, time.total) << time.line + 1;
        EXPECT_LE(time.total, profiled.summary.time) << time.line + 1;
    }

    const auto file = json::parse(cpuProfile(profile));
    std::set<std::int64_t> ids;
    std::set<std::int64_t> children;

    for (const auto& node : file["nodes"].asArray()) {
        EXPECT_TRUE(ids.insert(node["id"].asInteger()).second);
        EXPECT_TRUE(node["callFrame"]["functionName"].isString());
        EXPECT_TRUE(node["callFrame"]["lineNumber"].isNumber());

        for (const auto& child : node["children"].asArray()) {
            EXPECT_TRUE(children.insert(child.asInteger()).second) << "two parents";
        }
    }

    // A tree: every node but the root is the child of one node.
    EXPECT_EQ(children.size() + 1, ids.size());
    EXPECT_FALSE(children.contains(1));
    EXPECT_TRUE(std::ranges::includes(ids, children));
    const auto& all = file["samples"].asArray();
    const auto& deltas = file["timeDeltas"].asArray();
    ASSERT_EQ(all.size(), deltas.size());
    std::int64_t before = 0;

    for (std::size_t i = 0; i < all.size(); ++i) {
        EXPECT_TRUE(ids.contains(all[i].asInteger()));
        EXPECT_GE(deltas[i].asInteger(), 0);
        before += deltas[i].asInteger();
    }

    const auto end = file["endTime"].asInteger();
    EXPECT_LE(before, end);
    const auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(self).count();
    // Rounded once per node when every call is measured.
    EXPECT_NEAR(static_cast<double>(end), static_cast<double>(microseconds), static_cast<double>(profile.nodes.size()));
    EXPECT_EQ(file["ikizama"]["functions"].asArray().size(), profiled.summary.functions.size());
}

const std::string LEAF = R"(fun leaf(x : int) : int {
    return (x * 3 + 7) % 11 + x % 5 + (x * x) % 13 + (x + 1) % 7 + (x * 5) % 17;
}

fun light() : int {
    var total = 0;
    for (var i = 0; i < 1000; i += 1) {
        total += i;
    }
    return total;
}

fun heavy() : int {
    var total = 0;
    for (var i = 0; i < 1500000; i += 1) {
        total += leaf(i);
    }
    return total;
}

light();
heavy();
)";

} // namespace

// The function with most of the time, and one so short that a sample at the loops and at the calls would never see it.
TEST(ProfileTests, theFunctionThatHasTheTime)
{
    const auto p = run(LEAF);
    ASSERT_EQ(p.error, "");
    check(p);
    EXPECT_GT(p.total("heavy"), 0.8) << p.text();
    EXPECT_GT(p.self("leaf"), 0.2) << p.text();
    EXPECT_LT(p.total("light"), 0.2) << p.text();
    EXPECT_TRUE(p.called("heavy", "leaf"));
    EXPECT_FALSE(p.called("light", "leaf"));
    ASSERT_NE(p.line(2), nullptr) << p.text();
    EXPECT_GT(p.share(p.line(2)->self), 0.2) << p.text();
    ASSERT_NE(p.line(16), nullptr) << p.text();
    EXPECT_GT(p.line(16)->total, p.line(16)->self) << p.text();
    EXPECT_EQ(p.summary.waiting.count(), 0);
    const auto& leaf = p.profile.functions[p.function("leaf")->function];
    EXPECT_EQ(leaf.line, 1);
    EXPECT_EQ(p.profile.files[static_cast<std::size_t>(leaf.file)].name, "main.iki");
}

TEST(ProfileTests, theTimeOfARecursionIsCountedOnce)
{
    const auto p = run(R"(fun fib(n : int) : int {
    if (n < 2) {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}
fib(30);
)");
    check(p);
    EXPECT_GT(p.total("fib"), 0.8) << p.text();
    EXPECT_LE(p.total("fib"), 1.0) << p.text();
    ASSERT_NE(p.line(5), nullptr);
    EXPECT_LE(p.line(5)->total, p.summary.time);
}

// The stack kept is not the whole one, and says it.
TEST(ProfileTests, aVeryDeepRecursion)
{
    const auto source = [](int times) {
        return R"(fun down(n : int) : int {
    if (n == 0) {
        return 0;
    }
    return 1 + down(n - 1);
}
fun again() {
    for (var i = 0; i < )" +
               std::to_string(times) + R"(; i += 1) {
        down(5000);
    }
}
again();
)";
    };
    // A sample of so deep a stack takes more than the interval of the other tests in a build with the sanitizers.
    // Long enough for the first sample, which a busy computer gives late, to be a small part of the run.
    const auto p = run(source(800), ProfileOptions{1ms, false});
    check(p);
    EXPECT_GT(p.total("down"), 0.7) << p.text();
    EXPECT_NE(p.function("(...)"), nullptr) << p.text();
    std::vector<std::size_t> depth;

    for (const auto& node : p.profile.nodes) {
        depth.push_back(node.parent == Profile::NONE ? 1 : depth[node.parent] + 1);
        ASSERT_LE(depth.back(), 260u);
    }

    const auto exact = run(source(100), everyCall());
    check(exact);
    EXPECT_EQ(exact.calls("down"), 100u * 5001u);
    EXPECT_LT(exact.profile.nodes.size(), 1000u);
}

// The time of a function of the host, and of an operation of a container, with its name and at the line that calls it.
TEST(ProfileTests, theTimeOfTheNativeFunctions)
{
    const auto p = run(R"(import strings;
fun split() : int {
    const text = strings::repeat("ab,", 100000);
    var total = 0;
    for (var i = 0; i < 20; i += 1) {
        total += strings::split(text, ",").length();
    }
    return total;
}
fun sort() {
    const xs : list<int> = [];
    for (var i = 0; i < 30000; i += 1) {
        xs.push((i * 7919) % 10007);
    }
    for (var i = 0; i < 4; i += 1) {
        const ys = xs.copy();
        ys.sort((a, b) => a - b);
    }
}
split();
sort();
)");
    ASSERT_EQ(p.error, "");
    check(p);
    EXPECT_GT(p.self("strings::split"), 0.03) << p.text();
    EXPECT_TRUE(p.called("split", "strings::split")) << p.text();
    ASSERT_NE(p.line(6), nullptr);
    // The line has the time of the function that it calls as its own.
    EXPECT_GE(p.share(p.line(6)->self), p.self("strings::split")) << p.text();
    EXPECT_GT(p.total("list.sort"), 0.05) << p.text();
    EXPECT_TRUE(p.called("sort", "list.sort")) << p.text();
    EXPECT_TRUE(p.called("list.sort", "sort/<lambda>")) << p.text();
}

TEST(ProfileTests, theGarbageCollector)
{
    const auto p = run(R"(class Node { var next : Node | none; fun init(next : Node | none) { this.next = next; } }
fun make() {
    var last : Node | none = none;
    for (var i = 0; i < 3000000; i += 1) {
        last = Node(if (i % 100000 == 0) none else last);
    }
}
make();
)");
    ASSERT_EQ(p.error, "");
    check(p);
    EXPECT_GT(p.self("(garbage collector)"), 0) << p.text();
    EXPECT_TRUE(p.called("make", "(garbage collector)")) << p.text();
}

// A wait does not hide the function that works.
TEST(ProfileTests, theWaitsAreApart)
{
    const auto p = run(R"(import time;
fun wait() {
    time::sleep(time::Duration::milliseconds(80));
}
fun work() : int {
    var total = 0;
    for (var i = 0; i < 3000000; i += 1) {
        total += i % 7;
    }
    return total;
}
work();
wait();
work();
)");
    ASSERT_EQ(p.error, "");
    check(p);
    EXPECT_GE(p.summary.waiting, 75ms);
    ASSERT_EQ(p.summary.waits.size(), 1u);
    EXPECT_EQ(p.profile.functions[p.summary.waits[0].function].name, "time::sleep");
    EXPECT_EQ(p.summary.waits[0].line, 2);
    EXPECT_EQ(p.function("time::sleep"), nullptr);
    EXPECT_GT(p.self("work"), 0.5) << p.text();
    EXPECT_LT(p.total("wait"), 0.3) << p.text();
    EXPECT_NE(p.text().find("waiting"), std::string::npos);

    // In the file the stack that waits is under a node of its own.
    const auto file = json::parse(cpuProfile(p.profile));
    const auto& nodes = file["nodes"].asArray();
    const auto root = nodes[0]["children"].asArray();
    EXPECT_TRUE(std::ranges::any_of(root, [&](const auto& child) {
        return nodes[static_cast<std::size_t>(child.asInteger() - 1)]["callFrame"]["functionName"].asString() ==
               "(waiting)";
    }));

    const auto exact = run("import time;\ntime::sleep(time::Duration::milliseconds(30));\n", everyCall());
    check(exact);
    EXPECT_GE(exact.summary.waiting, 25ms);
    EXPECT_LT(exact.summary.time, 25ms);
}

// The time of a generator is of who asks for its values.
TEST(ProfileTests, generators)
{
    const std::string source = R"(fun numbers(n : int) : generator<int> {
    for (var i = 0; i < n; i += 1) {
        yield (i * 7) % 5 + (i * 3) % 11;
    }
}
fun sum() : int {
    var total = 0;
    for (x in numbers(600000)) {
        total += x;
    }
    return total;
}
sum();
)";
    const auto p = run(source);
    ASSERT_EQ(p.error, "");
    check(p);
    // Its own time: how much of the whole depends on the processor.
    EXPECT_GT(p.self("numbers"), 0.05) << p.text();
    EXPECT_TRUE(p.called("sum", "numbers")) << p.text();
    const auto exact = run(source, everyCall());
    check(exact);
    // Each time it goes on, up to its end.
    EXPECT_GE(exact.calls("numbers"), 600000u);
    EXPECT_LE(exact.calls("numbers"), 600002u);
}

TEST(ProfileTests, everyCallIsCounted)
{
    const auto p = run(R"(import strings;
fun fib(n : int) : int {
    if (n < 2) {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}
class Point {
    var x : int;
    fun init(x : int) { this.x = x; }
    fun moved() : int { const f = (a : int) => a + this.x; return f(1) + f(2); }
}
fun fails(n : int) : int {
    if (n == 0) {
        panic("stop");
    }
    return fails(n - 1);
}
fib(15);
for (i in range(0, 10)) {
    Point(i).moved();
    strings::toUpper("a");
    try {
        fails(4);
    } catch (e) {
        fib(1);
    }
}
[3, 1, 2].sorted((a, b) => a - b);
)",
                       everyCall());
    ASSERT_EQ(p.error, "");
    check(p);
    EXPECT_EQ(p.calls("fib"), 1973u + 10u) << p.text();
    EXPECT_EQ(p.calls("Point::init"), 10u) << p.text();
    EXPECT_EQ(p.calls("Point::moved"), 10u) << p.text();
    EXPECT_EQ(p.calls("Point::moved/<lambda>"), 20u) << p.text();
    EXPECT_EQ(p.calls("fails"), 50u) << p.text();
    EXPECT_EQ(p.calls("strings::toUpper"), 10u) << p.text();
    EXPECT_GE(p.calls("<lambda>"), 2u) << p.text();
    EXPECT_EQ(p.calls("<script>"), 1u) << p.text();
    EXPECT_TRUE(p.profile.samples.empty());
    EXPECT_NE(p.text().find("calls"), std::string::npos);
    EXPECT_NE(p.text().find("every call measured"), std::string::npos);
}

// What was recorded before an error, a limit and os::exit is there.
TEST(ProfileTests, aProgramThatStops)
{
    const std::string work = R"(import os;
fun work() : int {
    var total = 0;
    for (var i = 0; i < 3000000; i += 1) {
        total += i % 7;
    }
    return total;
}
work();
)";

    for (const auto& options : {samples(), everyCall()}) {
        for (const std::string end : {"panic(\"no\");", "os::exit(3);", "for (;;) { work(); }"}) {
            Options settings;
            settings.stepLimit = 9000000;
            const auto p = run(work + end, options, settings);
            // os::exit has no message.
            EXPECT_EQ(p.error.empty(), end == "os::exit(3);") << end;
            check(p);
            EXPECT_GT(p.total("work"), 0.5) << end << "\n" << p.text();
        }
    }
}

TEST(ProfileTests, theCodeOfALibrary)
{
    ::ikizama::core::common::MemoryLibraryLoader libraries(&::ikizama::core::stdlib::standardLibrary());
    Vm vm(Options{.libraries = &libraries});
    auto library = vm.compileLibrary(R"(export fun work(n : int) : int {
    var total = 0;
    for (var i = 0; i < n; i += 1) {
        total += i % 7;
    }
    return total;
}
)",
                                     "works",
                                     "1.0.0",
                                     "works.iki");
    ASSERT_TRUE(library.ok()) << library.error().text;
    libraries.add("works", library.value());
    const auto program = vm.compile("import works;\nworks::work(5000000);\n", "main.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;
    vm.startProfile(samples());
    ASSERT_TRUE(vm.run(program.value()).ok());
    const auto p = finish(vm);
    check(p);
    EXPECT_GT(p.self("work"), 0.5) << p.text();
    const auto& work = p.profile.functions[p.function("work")->function];
    EXPECT_EQ(p.profile.files[static_cast<std::size_t>(work.file)].name, "works.iki");
    EXPECT_EQ(work.line, 1);
}

// Without debug information there are the names and no lines.
TEST(ProfileTests, withoutDebugInformation)
{
    const auto compiled =
        ::ikizama::core::compiler::compileSource(::ikizama::core::common::UnicodeString::fromUTF8(LEAF));
    ASSERT_TRUE(compiled.succeeded());
    ::ikizama::core::common::BytecodeWriter::Options written;
    written.debugInfo = false;
    Vm vm;
    const auto loaded = vm.load(::ikizama::core::common::BytecodeWriter(written).write(*compiled.script), "main.ikb");
    ASSERT_TRUE(loaded.ok()) << loaded.error().text;
    vm.startProfile(samples());
    ASSERT_TRUE(vm.run(loaded.value()).ok());
    const auto p = finish(vm);
    check(p);
    EXPECT_GT(p.total("heavy"), 0.8) << p.text();
    EXPECT_TRUE(p.summary.lines.empty());
}

// The application that calls the program: its own time is not the program's; a function of the program that calls the
// host, which calls the program back.
TEST(ProfileTests, theCallsOfTheApplication)
{
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    Vm* running = nullptr;
    Library app(registry, "app");
    const auto action = Type::function({}, Type());
    app.module().add("twice", Type::function({action}, Type()), [&](NativeContext&, std::span<const Constant> args) {
        const auto f = Value::fromConstant(*running, args[0], action);
        std::ignore = running->invoke(f);
        std::ignore = running->invoke(f);
        return createConstant();
    });
    Vm vm(Options{.natives = &registry});
    running = &vm;
    const auto program = vm.compile(R"(import app;
export fun work() {
    var total = 0;
    for (var i = 0; i < 300000; i += 1) {
        total += i % 7;
    }
}
export fun both() {
    app::twice(work);
}
)",
                                    "main.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;

    for (const auto& options : {samples(), everyCall()}) {
        vm.startProfile(options);
        ASSERT_TRUE(vm.run(program.value()).ok());

        for (int i = 0; i < 3; ++i) {
            std::this_thread::sleep_for(20ms);
            ASSERT_TRUE(vm.call("both").ok());
        }

        const auto p = finish(vm);
        check(p);
        EXPECT_GT(p.self("work"), 0.5) << p.text();
        EXPECT_TRUE(p.called("both", "app::twice")) << p.text();
        EXPECT_TRUE(p.called("app::twice", "work")) << p.text();
        EXPECT_EQ(p.summary.waiting.count(), 0) << p.text();
        EXPECT_EQ(p.function("(application)"), nullptr);

        if (options.calls) {
            EXPECT_EQ(p.calls("work"), 6u);
            EXPECT_EQ(p.calls("both"), 3u);
        }
    }

    // Of a program that has already run: with the places of its functions.
    vm.startProfile(everyCall());
    ASSERT_TRUE(vm.call("both").ok());
    const auto later = finish(vm);
    ASSERT_NE(later.function("work"), nullptr) << later.text();
    EXPECT_EQ(later.profile.functions[later.function("work")->function].file, 0);

    // Off again: nothing is recorded.
    ASSERT_TRUE(vm.call("both").ok());
    EXPECT_TRUE(vm.stopProfile().nodes.empty());
}

// U37: thousands of short calls of the application (the bindings of a frame) between two samples: they take no sample each,
// their time is all there and goes to the functions that had it, the one of the application stays apart.
TEST(ProfileTests, manyShortCallsOfTheApplication)
{
    Vm vm;
    const auto program = vm.compile(R"(
export fun small() {
    var total = 0;
    for (var i = 0; i < 20; i += 1) {
        total += i % 7;
    }
}
export fun large() {
    var total = 0;
    for (var i = 0; i < 400; i += 1) {
        total += i % 7;
    }
}
)",
                                    "main.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;
    vm.startProfile(ProfileOptions{1ms, false});
    ASSERT_TRUE(vm.run(program.value()).ok());
    const auto start = std::chrono::steady_clock::now();
    std::chrono::nanoseconds slept{};

    while (std::chrono::steady_clock::now() - start < 300ms) {
        for (int i = 0; i < 200; ++i) {
            ASSERT_TRUE(vm.call("small").ok());
            ASSERT_TRUE(vm.call("large").ok());
        }

        const auto before = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(5ms);
        slept += std::chrono::steady_clock::now() - before;
    }

    const std::chrono::nanoseconds whole = std::chrono::steady_clock::now() - start;
    const auto p = finish(vm);
    check(p);
    // At most two for an interval of the program: its sample and the one of the application.
    EXPECT_LT(p.profile.samples.size(), static_cast<std::size_t>(whole / 1ms) * 4 + 20) << p.text();
    EXPECT_GT(p.self("large"), 0.6) << p.text();
    EXPECT_GT(p.summary.time, (whole - slept) / 4) << p.text();
    EXPECT_LE(p.summary.time, whole - slept + 5ms) << p.text();
}

// Stopped, and started, by a function that the program calls.
TEST(ProfileTests, stoppedWhileTheProgramRuns)
{
    for (const auto& options : {samples(), everyCall()}) {
        NativeRegistry registry;
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        Vm* running = nullptr;
        std::vector<Profile> profiles;
        Library app(registry, "app");
        app.function("stop", [&] { profiles.push_back(running->stopProfile()); });
        app.function("start", [&] { running->startProfile(options); });
        Vm vm(Options{.natives = &registry});
        running = &vm;
        const auto program = vm.compile(R"(import app;
fun work() {
    var total = 0;
    for (var i = 0; i < 3000000; i += 1) {
        total += i % 7;
    }
}
work();
app::stop();
work();
app::start();
work();
[2, 1].sorted(fun (a, b) { work(); return a - b; });
app::stop();
app::start();
)",
                                        "main.iki");
        ASSERT_TRUE(program.ok()) << program.error().text;
        vm.startProfile(options);
        ASSERT_TRUE(vm.run(program.value()).ok());
        ASSERT_EQ(profiles.size(), 2u);
        Profiled first{profiles[0], summarize(profiles[0]), {}};
        check(first);
        EXPECT_GT(first.total("work"), 0.5) << first.text();
        check(Profiled{profiles[1], summarize(profiles[1]), {}});
        check(finish(vm));
    }
}

TEST(ProfileTests, twoProfilesTogether)
{
    auto p = run(LEAF);
    const auto other =
        run("fun other() : int {\n    var t = 0;\n    for (var i = 0; i < 1000000; i += 1) {\n        t += i;\n"
            "    }\n    return t;\n}\nother();\n");
    const auto time = p.summary.time + other.summary.time;
    const auto count = p.profile.samples.size() + other.profile.samples.size();
    const auto nodes = p.profile.nodes.size();
    p.profile.add(other.profile);
    p.summary = summarize(p.profile);
    check(p);
    EXPECT_EQ(p.summary.time, time);
    EXPECT_EQ(p.profile.samples.size(), count);
    EXPECT_NE(p.function("other"), nullptr);
    EXPECT_NE(p.function("heavy"), nullptr);
    // The files have the same name: the same file.
    EXPECT_EQ(p.profile.files.size(), 1u);

    // Its own again: no new node.
    const auto before = p.profile.nodes.size();
    EXPECT_GT(before, nodes);
    p.profile.add(Profile(p.profile));
    EXPECT_EQ(p.profile.nodes.size(), before);
    EXPECT_EQ(summarize(p.profile).time, time * 2);

    Profile empty;
    empty.add(p.profile);
    EXPECT_EQ(summarize(empty).time, time * 2);
}

TEST(ProfileTests, theFileNamesTheSourcesByTheirPlace)
{
    Vm vm;
    const auto path = std::filesystem::temp_directory_path() / "a folder" / "main.iki";
    const auto program = vm.compile(LEAF, "main.iki", path, ::ikizama::core::compiler::MemoryModuleLoader());
    ASSERT_TRUE(program.ok()) << program.error().text;
    vm.startProfile(samples());
    ASSERT_TRUE(vm.run(program.value()).ok());
    const auto profile = vm.stopProfile();
    ASSERT_EQ(profile.files.size(), 1u);
    EXPECT_EQ(profile.files[0].name, "main.iki");
    EXPECT_EQ(std::filesystem::path(profile.files[0].path), path);
    const auto file = json::parse(cpuProfile(profile));
    const auto& nodes = file["nodes"].asArray();
    EXPECT_TRUE(std::ranges::any_of(nodes, [](const auto& node) {
        const auto& url = node["callFrame"]["url"].asString();
        return url.starts_with("file:///") && url.ends_with("/a%20folder/main.iki");
    }));
}

TEST(ProfileTests, nothingRecorded)
{
    Vm vm;
    const auto profile = vm.stopProfile();
    EXPECT_TRUE(profile.nodes.empty());
    EXPECT_EQ(summarize(profile).time.count(), 0);
    EXPECT_NE(profileText(profile), "");
    check(Profiled{profile, summarize(profile), {}});
}
