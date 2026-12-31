// U02: the queue of the events from the main thread to the VM thread; the other threads through its shared list.
#include "window/eventqueue.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

namespace ikizama::gui::tests {

TEST(EventQueueTests, FirstInFirstOut)
{
    EventQueue<int, 8> queue;
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(queue.pop());

    for (int value = 1; value <= 5; ++value) {
        queue.push(value);
    }

    EXPECT_FALSE(queue.empty());

    for (int value = 1; value <= 5; ++value) {
        EXPECT_EQ(queue.pop(), value);
    }

    EXPECT_TRUE(queue.empty());
}

TEST(EventQueueTests, OverflowKeepsTheOrder)
{
    // A ring of 4: the events beyond it go to the overflow, and those pushed while the consumer takes them stay after.
    EventQueue<int, 4> queue;
    int pushed = 0;
    int popped = 0;

    for (int round = 0; round < 50; ++round) {
        for (int index = 0; index < 1 + round % 11; ++index) {
            queue.push(pushed++);
        }

        for (int index = 0; index < 1 + round % 7; ++index) {
            if (auto value = queue.pop()) {
                EXPECT_EQ(*value, popped++);
            }
        }
    }

    while (auto value = queue.pop()) {
        EXPECT_EQ(*value, popped++);
    }

    EXPECT_EQ(popped, pushed);
}

TEST(EventQueueTests, TwoThreadsInOrder)
{
    // A small ring so that the overflow is used too; the consumer sleeps in wait() whenever it catches up.
    EventQueue<std::uint64_t, 16> queue;
    constexpr std::uint64_t Count = 200'000;
    std::uint64_t received = 0;
    bool ordered = true;
    std::thread consumer([&] {
        while (received < Count) {
            queue.wait();

            while (auto value = queue.pop()) {
                ordered = ordered && *value == received;
                ++received;
            }
        }
    });

    for (std::uint64_t value = 0; value < Count; ++value) {
        queue.push(value);

        if (value % 1000 == 0) {
            std::this_thread::yield();
        }
    }

    consumer.join();
    EXPECT_EQ(received, Count);
    EXPECT_TRUE(ordered);
}

// The producer and other threads at once (pushShared()): every event arrives, those of each thread in their order.
TEST(EventQueueTests, OtherThreadsPushToo)
{
    // Each value is its thread (high bits) and its number in the thread.
    EventQueue<std::uint64_t, 16> queue;
    constexpr std::uint64_t Threads = 4;
    constexpr std::uint64_t Count = 50'000;
    std::array<std::uint64_t, Threads + 1> next{};
    std::uint64_t received = 0;
    bool ordered = true;
    std::thread consumer([&] {
        while (received < (Threads + 1) * Count) {
            queue.wait();

            while (auto value = queue.pop()) {
                const std::uint64_t thread = *value >> 32;
                ordered = ordered && thread <= Threads && (*value & 0xffffffff) == next[thread];
                next[std::min(thread, Threads)] += 1;
                ++received;
            }
        }
    });
    std::vector<std::thread> others;

    for (std::uint64_t thread = 1; thread <= Threads; ++thread) {
        others.emplace_back([&queue, thread] {
            for (std::uint64_t value = 0; value < Count; ++value) {
                queue.pushShared((thread << 32) | value);
            }
        });
    }

    for (std::uint64_t value = 0; value < Count; ++value) {
        queue.push(value);
    }

    for (std::thread& other : others) {
        other.join();
    }

    consumer.join();
    EXPECT_EQ(received, (Threads + 1) * Count);
    EXPECT_TRUE(ordered);
}

TEST(EventQueueTests, WaitWakesUpForAnotherThread)
{
    EventQueue<int> queue;
    std::thread other([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        queue.pushShared(8);
    });
    queue.wait();
    EXPECT_EQ(queue.pop(), 8);
    other.join();
}

TEST(EventQueueTests, WaitWakesUp)
{
    EventQueue<int> queue;
    std::thread producer([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        queue.push(7);
    });
    queue.wait();
    EXPECT_EQ(queue.pop(), 7);
    producer.join();
}

} // namespace ikizama::gui::tests
