// T85: the limits of the command line (driver/limits.h): the values of the options and the watchdog of the time.

#include <ikizama/core/driver/driver.h>
#include <ikizama/core/driver/limits.h>
#include <ikizama/core/vm/virtualmachine.h>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace ::ikizama::core::driver;
using namespace std::chrono_literals;

namespace {

// Waits for a condition that another thread makes true, for much longer than it should take.
template <typename Condition>
bool eventually(Condition condition)
{
    const auto end = std::chrono::steady_clock::now() + 20s;

    while (!condition()) {
        if (std::chrono::steady_clock::now() > end) {
            return false;
        }

        std::this_thread::sleep_for(1ms);
    }

    return true;
}

} // namespace

TEST(LimitsTests, valuesOfTheOptions)
{
    RunLimits limits;
    setMaxSteps(limits, "1000000");
    EXPECT_EQ(limits.steps, 1000000u);
    setMaxSteps(limits, "9223372036854775807");
    EXPECT_EQ(limits.steps, 9223372036854775807u);

    const std::vector<std::pair<std::string, std::size_t>> sizes{
        {"1", 1}, {"4096", 4096}, {"3K", 3072}, {"64M", 64u << 20}, {"64m", 64u << 20}, {"1G", 1u << 30}};

    for (const auto& [text, bytes] : sizes) {
        setMaxMemory(limits, text);
        EXPECT_EQ(limits.memory, bytes) << text;
    }

    const std::vector<std::pair<std::string, std::chrono::milliseconds>> times{{"5", 5000ms},
                                                                               {"0.5", 500ms},
                                                                               {"0.001", 1ms},
                                                                               {"1.2345", 1234ms},
                                                                               {"007", 7000ms},
                                                                               {"999999999", 999999999000ms}};

    for (const auto& [text, time] : times) {
        setTimeout(limits, text);
        EXPECT_EQ(limits.time, time) << text;
    }
}

TEST(LimitsTests, wrongValues)
{
    RunLimits limits;

    for (const auto* text : {"", "0", "-1", "+1", "1.5", "ten", "1 ", "9223372036854775808", "99999999999999999999"}) {
        EXPECT_THROW(setMaxSteps(limits, text), UsageError) << text;
    }

    for (const auto* text : {"", "0", "M", "0M", "-1M", "1.5G", "64MB", "64 M", "1T", "9999999999999G"}) {
        EXPECT_THROW(setMaxMemory(limits, text), UsageError) << text;
    }

    for (const auto* text :
         {"", "0", "0.0", "0.0004", ".5", "1.", "-1", "1e3", "inf", "nan", "0x10", "5s", "1.2.3", "1000000000"}) {
        EXPECT_THROW(setTimeout(limits, text), UsageError) << text;
    }

    EXPECT_EQ(limits.steps, 0u);
    EXPECT_EQ(limits.memory, 0u);
    EXPECT_EQ(limits.time, 0ms);
}

TEST(LimitsTests, optionsOfACommandLine)
{
    const std::vector<std::string> args{
        "tool", "--max-steps", "7", "--max-memory=2K", "--timeout=1.5", "--timeouts=1", "main.iki"};
    RunLimits limits;
    std::size_t index = 1;
    EXPECT_TRUE(parseLimitOption(args, index, limits));
    EXPECT_EQ(index, 2u);
    EXPECT_TRUE(parseLimitOption(args, ++index, limits));
    EXPECT_TRUE(parseLimitOption(args, ++index, limits));
    EXPECT_EQ(index, 4u);
    EXPECT_FALSE(parseLimitOption(args, ++index, limits));
    EXPECT_FALSE(parseLimitOption(args, ++index, limits));
    EXPECT_EQ(limits.steps, 7u);
    EXPECT_EQ(limits.memory, 2048u);
    EXPECT_EQ(limits.time, 1500ms);

    index = 0;
    EXPECT_THROW(parseLimitOption({"--timeout"}, index, limits), UsageError);
}

TEST(LimitsTests, messageOfTheTimeLimit)
{
    using ::ikizama::core::vm::VirtualMachine;
    const std::string prefix = "time limit exceeded: the program ran for more than ";
    EXPECT_EQ(VirtualMachine::timeLimitMessage(1s), prefix + "1 second");
    EXPECT_EQ(VirtualMachine::timeLimitMessage(10s), prefix + "10 seconds");
    EXPECT_EQ(VirtualMachine::timeLimitMessage(1ms), prefix + "0.001 seconds");
    EXPECT_EQ(VirtualMachine::timeLimitMessage(1050ms), prefix + "1.05 seconds");
}

TEST(WatchdogTests, tellsOnceThenThatTheRunIsStuck)
{
    std::atomic<int> expired{0};
    std::atomic<int> stuck{0};
    Watchdog watchdog(20ms, [&] { ++expired; }, [&] { ++stuck; });
    watchdog.start();
    EXPECT_TRUE(eventually([&] { return expired == 1; }));
    EXPECT_EQ(stuck, 0);
    EXPECT_TRUE(eventually([&] { return stuck == 1; }));
    EXPECT_EQ(expired, 1);

    // Again for another run, which stops when it is told.
    watchdog.start();
    EXPECT_TRUE(eventually([&] { return expired == 2; }));
    watchdog.stop();
    std::this_thread::sleep_for(Watchdog::GRACE + 100ms);
    EXPECT_EQ(expired, 2);
    EXPECT_EQ(stuck, 1);
}

TEST(WatchdogTests, theTimeOfAPauseDoesNotCount)
{
    std::atomic<int> expired{0};
    Watchdog watchdog(200ms, [&] { ++expired; });
    // Not running: nothing to resume.
    watchdog.resume();
    watchdog.start();
    watchdog.pause();
    std::this_thread::sleep_for(400ms);
    EXPECT_EQ(expired, 0);
    watchdog.resume();
    EXPECT_TRUE(eventually([&] { return expired == 1; }));

    // Stopped while it is paused.
    watchdog.start();
    watchdog.pause();
    watchdog.stop();
    watchdog.resume();
    std::this_thread::sleep_for(300ms);
    EXPECT_EQ(expired, 1);
}

TEST(WatchdogTests, withoutALimit)
{
    int expired = 0;
    Watchdog watchdog(0ms, [&] { ++expired; });
    watchdog.start();
    std::this_thread::sleep_for(20ms);
    watchdog.stop();
    EXPECT_EQ(expired, 0);
}
