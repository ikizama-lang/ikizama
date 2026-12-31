// T71: the deterministic mode of a VM (Options::deterministic): the time, the zone, the random numbers and the environment
// that a program sees are the ones of the options.

#include <ikizama/embed.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <string>

using namespace ::ikizama::embed;

namespace {

constexpr const char* WORLD = R"(import io;
import time;
import uuid;

export fun world() : string {
    return $"{time::now()} {time::clock()} {time::localZone()} {uuid::v4()} {uuid::v7()} {uuid::v1()} {uuid::v6()}";
}

io::println(world());
for (_i in range(0, 1000)) {
}
io::println(world());
)";

Options deterministic(std::string& output, DeterministicOptions start = {})
{
    Options options;
    options.deterministic = start;
    options.onOutput = [&output](std::string_view text) {
        output += text;
    };
    return options;
}

std::string outputOf(const std::string& source, const Options& options, std::string& output)
{
    output.clear();
    Vm vm(options);
    const auto program = vm.compile(source, "world.iki");
    EXPECT_TRUE(program.ok()) << program.error().text;

    if (program.ok()) {
        const auto ran = vm.run(program.value());
        EXPECT_TRUE(ran.ok()) << ran.error().text;
    }

    return output;
}

} // namespace

TEST(DeterministicTests, theSameOutputEveryTime)
{
    std::string output;
    const auto first = outputOf(WORLD, deterministic(output), output);
    EXPECT_TRUE(first.starts_with("1767225600000 ")) << first;
    EXPECT_EQ(first, outputOf(WORLD, deterministic(output), output));
    EXPECT_NE(first, outputOf(WORLD, deterministic(output, {DeterministicOptions::DEFAULT_NOW, 1}), output));
    EXPECT_TRUE(outputOf(WORLD, deterministic(output, {5000, 0}), output).starts_with("5000 ")) << output;
}

TEST(DeterministicTests, everyRunOfAVmStartsAgain)
{
    std::string output;
    Vm vm(deterministic(output));
    const auto program = vm.compile(WORLD, "world.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;
    ASSERT_TRUE(vm.run(program.value()).ok());
    const auto first = output;
    output.clear();
    ASSERT_TRUE(vm.run(program.value()).ok());
    EXPECT_EQ(first, output);

    // The calls of the host go on from there.
    const auto one = vm.call("world");
    const auto two = vm.call("world");
    ASSERT_TRUE(one.ok() && two.ok());
    EXPECT_NE(one.value().asString(), two.value().asString());
}

TEST(DeterministicTests, theTimeMovesWithTheProgram)
{
    std::string output;
    // Each turn is a step for the loop and one for the call of `now`: 2 microseconds.
    EXPECT_EQ(outputOf(R"(import io;
import time;
const start = time::now();
var turns = 0;
while (time::now() < start + 10) {
    turns = turns + 1;
}
io::println(turns > 1000 and turns <= 10000);
io::println(time::measure(() => 1) > 0.0);
)",
                       deterministic(output),
                       output),
              "true\ntrue\n");
}

// T82: a wait moves the time and does not take any; the longest one stops far away, never back.
TEST(DeterministicTests, sleepMovesTheTime)
{
    std::string output;
    const auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(outputOf(R"(import io;
import time;
const longest = time::Duration::milliseconds(9223372036854775807);
const start = time::DateTime::now();
time::sleep(time::Duration::hours(30));
io::println(time::DateTime::now() - start);
io::println(time::DateTime::now());
time::sleep(time::Duration::hours(-5));
io::println(time::DateTime::now());
time::sleep(longest);
const far = time::clock();
time::sleep(longest);
io::println(far > 8000000000.0 and time::clock() >= far);
)",
                       deterministic(output),
                       output),
              "1d 6h\n2026-01-02T06:00:00Z\n2026-01-02T06:00:00Z\ntrue\n");
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::hours(1));
}

// After 2262, where the nanoseconds since 1970 do not fit in 64 bits.
TEST(DeterministicTests, aFarStart)
{
    std::string output;
    constexpr std::int64_t YEAR_3000 = 32503680000000;
    EXPECT_EQ(outputOf(R"(import io;
import time;
import uuid;
io::println(time::DateTime::now());
io::println(uuid::v7().timestamp);
io::println(uuid::v1().timestamp);
)",
                       deterministic(output, {YEAR_3000, 0}),
                       output),
              "3000-01-01T00:00:00Z\n32503680000000\n32503680000000\n");
}

// The steps are counted for the time and for the limit, each by itself.
TEST(DeterministicTests, withAStepLimit)
{
    std::string output;
    auto options = deterministic(output);
    options.stepLimit = 100;
    Vm vm(options);
    const auto program = vm.compile("while (true) {\n}\n", "loop.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;
    const auto ran = vm.run(program.value());
    ASSERT_FALSE(ran.ok());
    EXPECT_EQ(ran.error().code, "E0504");
}

TEST(DeterministicTests, onlyTheVariablesNamed)
{
#ifdef _WIN32
    _putenv_s("IKIZAMA_TEST_T71", "here");
#else
    setenv("IKIZAMA_TEST_T71", "here", 1);
#endif
    const std::string source = R"(import io;
import os;
const value = os::env("IKIZAMA_TEST_T71");
if (value is string) {
    io::println(value);
} else {
    io::println(value is none);
}
)";
    std::string output;
    auto options = deterministic(output);
    // Not granted: the error, as in an ordinary run.
    EXPECT_EQ(outputOf(source, options, output), "false\n");
    options.permissions = Permissions::all();
    EXPECT_EQ(outputOf(source, options, output), "true\n");
    options.permissions.allow(PermissionKind::Env, "IKIZAMA_TEST_T71");
    EXPECT_EQ(outputOf(source, options, output), "here\n");
    options.deterministic.reset();
    options.permissions = Permissions::all();
    EXPECT_EQ(outputOf(source, options, output), "here\n");
}

// A test sees the same time and random numbers whatever ran before it.
TEST(DeterministicTests, theTestsDoNotDependOnEachOther)
{
    const std::string source = std::string(WORLD) + R"(
#[test]
fun first() {
    io::println(world());
}

#[test]
fun second() {
    io::println(world());
}
)";
    std::string output;
    Vm vm(deterministic(output));
    const auto program = vm.compile(source, "world.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;
    TestOptions options;
    std::vector<std::string> outputs;
    options.onStart = [&](const TestCase&) {
        output.clear();
    };
    options.onResult = [&](const TestResult& result) {
        EXPECT_EQ(result.outcome, TestResult::Outcome::Passed);
        outputs.push_back(output);
    };
    ASSERT_TRUE(vm.runTests(program.value(), options).ok());
    options.filter = [](const TestCase& test) {
        return test.function == "second";
    };
    ASSERT_TRUE(vm.runTests(program.value(), options).ok());
    ASSERT_EQ(outputs.size(), 3);
    EXPECT_FALSE(outputs[0].empty());
    EXPECT_EQ(outputs[0], outputs[1]);
    EXPECT_EQ(outputs[1], outputs[2]);
}
