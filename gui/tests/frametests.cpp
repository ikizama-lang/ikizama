// U02: the exchange of the frames between the VM thread and the main thread.
#include "window/frame.h"

#include <gtest/gtest.h>

#include <thread>

namespace ikizama::gui::tests {

namespace {

void fill(FrameExchange& exchange, std::uint64_t frame, float red)
{
    FrameSnapshot& snapshot = exchange.back();
    snapshot.time = FrameTime{frame, double(frame) / 60, 0};
    snapshot.windows.clear();
    snapshot.windows.push_back(WindowContent{1, frame, Color{red, 0, 0, 1}});
}

} // namespace

TEST(FrameExchangeTests, TakesTheLatest)
{
    FrameExchange exchange;
    EXPECT_EQ(exchange.take(), nullptr);
    fill(exchange, 1, 0.1f);
    exchange.publish();
    fill(exchange, 2, 0.2f);
    exchange.publish();
    const FrameSnapshot* snapshot = exchange.take();
    ASSERT_NE(snapshot, nullptr);
    EXPECT_EQ(snapshot->time.frame, 2u);
    ASSERT_NE(snapshot->find(1), nullptr);
    EXPECT_EQ(snapshot->find(1)->background.red, 0.2f);
    EXPECT_EQ(snapshot->find(2), nullptr);
    EXPECT_EQ(exchange.take(), nullptr);
    EXPECT_EQ(exchange.answeredTick(), 2u);
}

TEST(FrameExchangeTests, SnapshotsAreReused)
{
    // Three snapshots go round: after a few frames no vector allocates again.
    FrameExchange exchange;

    for (std::uint64_t frame = 1; frame <= 3; ++frame) {
        fill(exchange, frame, 0);
        exchange.publish();
        (void)exchange.take();
    }

    std::vector<const WindowContent*> buffers;

    for (std::uint64_t frame = 4; frame <= 9; ++frame) {
        fill(exchange, frame, 0);
        exchange.publish();
        buffers.push_back(exchange.take()->windows.data());
    }

    for (std::size_t index = 3; index < buffers.size(); ++index) {
        EXPECT_EQ(buffers[index], buffers[index - 3]);
    }
}

TEST(FrameExchangeTests, AcknowledgeAndWait)
{
    FrameExchange exchange;
    int answers = 0;
    exchange.setOnAnswer([&] { ++answers; });
    EXPECT_FALSE(exchange.waitForTick(1, std::chrono::milliseconds(1)));
    std::thread vm([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        exchange.acknowledge(1);
    });
    EXPECT_TRUE(exchange.waitForTick(1, std::chrono::seconds(10)));
    vm.join();
    EXPECT_EQ(answers, 1);
    EXPECT_EQ(exchange.take(), nullptr);
    // An older answer does not move the tick back.
    exchange.acknowledge(0);
    EXPECT_EQ(exchange.answeredTick(), 1u);
}

// U12: the VM thread has the main thread run a function while it waits for a frame.
TEST(FrameExchangeTests, CallsOnTheMainThread)
{
    FrameExchange exchange;
    const auto main = std::this_thread::get_id();
    std::thread::id caller;
    bool called = false;
    bool calledAfterClose = true;
    std::thread vm([&] {
        called = exchange.callMain([&] { caller = std::this_thread::get_id(); });
        exchange.acknowledge(1);
    });
    EXPECT_TRUE(exchange.waitForTick(1, std::chrono::seconds(10)));
    vm.join();
    // The main thread waits no more.
    exchange.close();
    vm = std::thread([&] { calledAfterClose = exchange.callMain([] {}); });
    vm.join();
    EXPECT_TRUE(called);
    EXPECT_EQ(caller, main);
    EXPECT_FALSE(calledAfterClose);
}

} // namespace ikizama::gui::tests
