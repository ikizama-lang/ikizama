// U02: the application, its two threads and the frame loop: headless (virtual time, without and with the GPU) and
// with windows of the offscreen video driver of SDL (a real swapchain without a display).
#include "items/popup.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "items/textedit.h"
#include "items/treedump.h"
#include "reactive/animation.h"
#include "window/application.h"
#include "window/vmthread.h"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_timer.h>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace ikizama::gui::tests {

namespace {

// A logic made of functions, called on the VM thread.
class TestLogic : public Logic
{
public:
    std::function<void(VmThread&)> onStart;
    std::function<void(VmThread&, const Event&)> onEvent;
    std::function<void(VmThread&, const FrameTime&)> onFrame;
    std::function<void(VmThread&)> onStop;

    void start(VmThread& thread) override
    {
        if (onStart) {
            onStart(thread);
        }
    }
    void event(VmThread& thread, const Event& event) override
    {
        if (onEvent) {
            onEvent(thread, event);
        }
    }
    void frame(VmThread& thread, const FrameTime& time) override
    {
        if (onFrame) {
            onFrame(thread, time);
        }
    }
    void stop(VmThread& thread) override
    {
        if (onStop) {
            onStop(thread);
        }
    }
};

ApplicationOptions headlessOptions(int windows = 1, bool gpu = false)
{
    ApplicationOptions options;
    options.headless = true;
    options.gpu = gpu;
    // The profile of the tests: no fonts of the system.
    options.fonts.systemFonts = false;

    for (int index = 0; index < windows; ++index) {
        options.windows.push_back(WindowOptions{"test", 64, 32, true});
    }

    return options;
}

struct Messages
{
    std::mutex mutex;
    std::vector<std::string> errors;

    std::function<void(LogLevel, std::string_view)> sink()
    {
        return [this](LogLevel level, std::string_view message) {
            if (level == LogLevel::Error) {
                std::lock_guard lock(mutex);
                errors.emplace_back(message);
            }
        };
    }
};

} // namespace

TEST(ApplicationTests, IdleLogicBuildsOnlyTheFirstFrame)
{
    auto logic = std::make_unique<TestLogic>();
    std::vector<FrameTime> frames;
    logic->onFrame = [&](VmThread&, const FrameTime& time) {
        frames.push_back(time);
    };
    Application application(headlessOptions(), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;

    for (int index = 0; index < 10; ++index) {
        ASSERT_TRUE(application.iterate());
    }

    const auto statistics = application.statistics();
    EXPECT_EQ(statistics.ticks, 10u);
    EXPECT_EQ(statistics.framesBuilt, 1u);
    // The first window told its geometry: one frame, at the first tick.
    ASSERT_EQ(frames.size(), 1u);
    EXPECT_EQ(frames[0].frame, 1u);
    EXPECT_EQ(frames[0].seconds, 0.0);
}

TEST(ApplicationTests, AnimationGetsEveryFrameInVirtualTime)
{
    auto logic = std::make_unique<TestLogic>();
    std::vector<FrameTime> frames;
    logic->onFrame = [&](VmThread& thread, const FrameTime& time) {
        frames.push_back(time);
        thread.requestFrame();
    };
    ApplicationOptions options = headlessOptions();
    options.frames = 30;
    Application application(std::move(options), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    int iterations = 1;

    while (application.iterate()) {
        ++iterations;
    }

    EXPECT_EQ(iterations, 30);
    EXPECT_EQ(application.exitCode(), 0);
    ASSERT_EQ(frames.size(), 30u);

    for (std::size_t index = 0; index < frames.size(); ++index) {
        EXPECT_EQ(frames[index].frame, index + 1);
        EXPECT_DOUBLE_EQ(frames[index].seconds, double(index) / 60);
        EXPECT_NEAR(frames[index].delta, index == 0 ? 0.0 : 1.0 / 60, 1e-12);
    }
}

TEST(ApplicationTests, LogicAndVmLiveOnTheVmThread)
{
    auto logic = std::make_unique<TestLogic>();
    std::vector<SDL_ThreadID> threads;
    std::int64_t result = 0;
    logic->onStart = [&](VmThread& thread) {
        threads.push_back(SDL_GetCurrentThreadID());
        auto program = thread.vm().compile("export fun answer() : int { return 6 * 7; }");
        ASSERT_TRUE(program) << program.error().text;
        ASSERT_TRUE(thread.vm().run(program.value()));
        result = thread.vm().call("answer", {}).value().asInt();
    };
    logic->onFrame = [&](VmThread&, const FrameTime&) {
        threads.push_back(SDL_GetCurrentThreadID());
    };
    logic->onStop = [&](VmThread&) {
        threads.push_back(SDL_GetCurrentThreadID());
    };
    Application application(headlessOptions(), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    ASSERT_TRUE(application.iterate());
    application.shutdown();
    EXPECT_EQ(result, 42);
    ASSERT_EQ(threads.size(), 3u);
    EXPECT_NE(threads[0], SDL_GetCurrentThreadID());
    EXPECT_EQ(threads[1], threads[0]);
    EXPECT_EQ(threads[2], threads[0]);
}

TEST(ApplicationTests, WindowsOfTheOptionsAndOfTheLogic)
{
    auto logic = std::make_unique<TestLogic>();
    WindowId opened = 0;
    std::vector<WindowGeometry> geometries;
    logic->onStart = [&](VmThread& thread) {
        opened = thread.openWindow(WindowOptions{"third", 100, 50, true});
    };
    logic->onFrame = [&](VmThread& thread, const FrameTime&) {
        geometries.clear();

        for (const WindowState& state : thread.windows()) {
            geometries.push_back(state.geometry);
        }
    };
    ApplicationOptions options = headlessOptions(2);
    options.headlessScale = 1.5f;
    Application application(std::move(options), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    ASSERT_TRUE(application.iterate());
    EXPECT_EQ(opened, 3u);
    EXPECT_EQ(application.windowIds(), (std::vector<WindowId>{1, 2, 3}));
    // The third window was made during the first tick: its geometry arrives for the second frame.
    ASSERT_TRUE(application.iterate());
    ASSERT_EQ(geometries.size(), 3u);
    EXPECT_EQ(geometries[0], WindowGeometry::fromLogical(64, 32, 1.5f));
    EXPECT_EQ(geometries[0].pixelWidth, 96);
    EXPECT_EQ(geometries[0].pixelHeight, 48);
    EXPECT_EQ(geometries[2].pixelWidth, 150);
    EXPECT_EQ(geometries[2].pixelHeight, 75);
}

TEST(ApplicationTests, ClosingTheLastWindowQuits)
{
    auto logic = std::make_unique<TestLogic>();
    logic->onFrame = [&](VmThread& thread, const FrameTime& time) {
        thread.requestFrame();

        if (time.frame == 2) {
            thread.closeWindow(1);
        }

        if (time.frame == 4) {
            thread.closeWindow(2);
        }
    };
    Application application(headlessOptions(2), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    ASSERT_TRUE(application.iterate());
    ASSERT_TRUE(application.iterate());
    EXPECT_EQ(application.windowIds(), (std::vector<WindowId>{2}));
    ASSERT_TRUE(application.iterate());
    EXPECT_FALSE(application.iterate());
    EXPECT_TRUE(application.windowIds().empty());
    EXPECT_EQ(application.exitCode(), 0);
}

// What the main thread tells of a window that the system cannot open: without any the application would never end.
TEST(ApplicationTests, WithoutAWindowThatOpensItEnds)
{
    auto logic = std::make_unique<TestLogic>();
    logic->onFrame = [&](VmThread& thread, const FrameTime& time) {
        thread.requestFrame();

        if (time.frame == 1) {
            thread.post(events::WindowClosed{1});
        }

        if (time.frame == 5) {
            thread.post(events::WindowClosed{2});
        }
    };
    Application application(headlessOptions(2), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;

    for (int turn = 1; turn < 5; ++turn) {
        // One is left.
        ASSERT_TRUE(application.iterate());
    }

    // The end comes in the turn of the second one or in the next: the thread handles what it is told when it can.
    for (int turn = 0; turn < 10 && application.iterate(); ++turn) {
    }

    EXPECT_TRUE(application.done());
    EXPECT_EQ(application.exitCode(), 1);
}

TEST(ApplicationTests, QuitWithAnExitCode)
{
    auto logic = std::make_unique<TestLogic>();
    logic->onFrame = [&](VmThread& thread, const FrameTime& time) {
        thread.requestFrame();

        if (time.frame == 3) {
            thread.quit(3);
        }
    };
    Application application(headlessOptions(), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    ASSERT_TRUE(application.iterate());
    ASSERT_TRUE(application.iterate());
    EXPECT_FALSE(application.iterate());
    EXPECT_TRUE(application.done());
    EXPECT_EQ(application.exitCode(), 3);
    EXPECT_FALSE(application.iterate());
}

TEST(ApplicationTests, FailureOfTheLogicIsReported)
{
    auto logic = std::make_unique<TestLogic>();
    logic->onFrame = [&](VmThread& thread, const FrameTime& time) {
        thread.requestFrame();

        if (time.frame == 2) {
            throw std::runtime_error("broken");
        }
    };
    Messages messages;
    ApplicationOptions options = headlessOptions();
    options.log = messages.sink();
    Application application(std::move(options), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    ASSERT_TRUE(application.iterate());
    EXPECT_FALSE(application.iterate());
    EXPECT_EQ(application.exitCode(), 1);
    application.shutdown();
    EXPECT_EQ(messages.errors, (std::vector<std::string>{"the logic of the application failed: broken"}));
}

TEST(ApplicationTests, ResizeAsksForAFrame)
{
    auto logic = std::make_unique<TestLogic>();
    std::vector<float> widths;
    logic->onFrame = [&](VmThread& thread, const FrameTime&) {
        widths.push_back(thread.window(1)->geometry.logicalWidth);
    };
    Application application(headlessOptions(), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    ASSERT_TRUE(application.iterate());
    ASSERT_TRUE(application.iterate());
    application.resizeHeadless(1, 200, 100);
    ASSERT_TRUE(application.iterate());
    ASSERT_TRUE(application.iterate());
    EXPECT_EQ(widths, (std::vector<float>{64, 200}));
}

TEST(ApplicationTests, ScenesReachTheRenderThread)
{
    // U07: each window has a scene the size of the window; its items reach the copy of the main thread as nodes,
    // without a GPU; a change of one item sends one node; a closed window takes its items with it.
    auto logic = std::make_unique<TestLogic>();
    std::shared_ptr<Text> label;
    std::string tree;
    logic->onFrame = [&](VmThread& thread, const FrameTime& time) {
        Scene* scene = thread.scene(1);
        ASSERT_NE(scene, nullptr);

        if (time.frame == 1) {
            auto panel = std::make_shared<Rectangle>();
            panel->setName("panel");
            panel->setPosition({4, 4});
            panel->setSize({40, 20});
            label = std::make_shared<Text>();
            label->setText("Hi");
            panel->appendChild(label);
            scene->root().appendChild(panel);
        }
        else if (time.frame == 2) {
            label->setText("Hello");
        }

        tree = dumpTree(scene->root());
    };
    Application application(headlessOptions(), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    ASSERT_TRUE(application.iterate());
    const SceneGraph& graph = application.window(1)->sceneGraph();
    EXPECT_EQ(graph.nodeCount(), 3u);
    ASSERT_NE(graph.node(graph.root()), nullptr);
    EXPECT_EQ(graph.node(graph.root())->children.size(), 1u);
    EXPECT_EQ(tree,
              "@1 Item [0,0 64x32]\n"
              "  @2 Rectangle #panel [4,4 40x20]\n"
              "    @3 Text \"Hi\" [4,4 13.79x16.94]\n");
    application.resizeHeadless(1, 100, 50);
    ASSERT_TRUE(application.iterate());
    EXPECT_EQ(tree.substr(0, tree.find('\n')), "@1 Item [0,0 100x50]");
    EXPECT_EQ(graph.nodeCount(), 3u);
    application.shutdown();
}

// With the GPU (skipped without a device): the pixels of headless windows.

class HeadlessGpuTests : public testing::Test
{
protected:
    void SetUp() override
    {
        auto logic = std::make_unique<TestLogic>();
        m_logic = logic.get();
        m_logic->onFrame = [this](VmThread& thread, const FrameTime& time) {
            if (m_onFrame) {
                m_onFrame(thread, time);
            }
        };
        ApplicationOptions options = headlessOptions(2, true);
        options.headlessScale = 2;
        m_application = std::make_unique<Application>(std::move(options), std::move(logic));
        std::string error;
        ASSERT_TRUE(m_application->start(error)) << error;

        if (!m_application->hasGpu()) {
            GTEST_SKIP() << "no GPU device";
        }
    }

    TestLogic* m_logic = nullptr;
    std::function<void(VmThread&, const FrameTime&)> m_onFrame;
    std::unique_ptr<Application> m_application;
};

TEST_F(HeadlessGpuTests, WindowsAreDrawnAtTheirScale)
{
    m_onFrame = [](VmThread& thread, const FrameTime&) {
        thread.setBackground(1, Color{1, 0, 0, 1});
        thread.setBackground(2, Color{0, 0, 1, 0.5f});
    };
    ASSERT_TRUE(m_application->iterate());
    const Image first = m_application->readPixels(1);
    ASSERT_EQ(first.width, 128);
    ASSERT_EQ(first.height, 64);
    EXPECT_EQ(first.at(0, 0)[0], 255);
    EXPECT_EQ(first.at(127, 63)[2], 0);
    const Image second = m_application->readPixels(2);
    ASSERT_EQ(second.width, 128);
    // Premultiplied alpha.
    EXPECT_NEAR(second.at(5, 5)[2], 128, 1);
    EXPECT_NEAR(second.at(5, 5)[3], 128, 1);
}

TEST_F(HeadlessGpuTests, OnlyChangedWindowsAreDrawn)
{
    m_onFrame = [](VmThread& thread, const FrameTime& time) {
        if (time.frame == 3) {
            thread.setBackground(2, Color{0, 1, 0, 1});
        }

        if (time.frame < 3) {
            thread.requestFrame();
        }
    };

    for (int index = 0; index < 6; ++index) {
        ASSERT_TRUE(m_application->iterate());
    }

    const auto statistics = m_application->statistics();
    EXPECT_EQ(statistics.framesBuilt, 3u);
    // Frame 1 draws both windows, frame 2 nothing changed, frame 3 only the second one.
    EXPECT_EQ(statistics.framesDrawn, 2u);
    EXPECT_EQ(statistics.windowsDrawn, 3u);
    EXPECT_EQ(m_application->readPixels(2).at(0, 0)[1], 255);
}

TEST_F(HeadlessGpuTests, ItemsAreDrawn)
{
    // U07: the items of the scene of a window, in logical units; the renderer draws them at the scale (2). Moving the
    // item sends one node.
    std::shared_ptr<Rectangle> box;
    m_onFrame = [&box](VmThread& thread, const FrameTime& time) {
        Scene* scene = thread.scene(1);
        ASSERT_NE(scene, nullptr);
        EXPECT_EQ(thread.scene(99), nullptr);

        if (time.frame == 1) {
            thread.setBackground(1, Color{0, 0, 0, 1});
            box = std::make_shared<Rectangle>();
            box->setColor({1, 0, 0, 1});
            box->setPosition({8, 8});
            box->setSize({16, 8});
            scene->root().appendChild(box);
            thread.requestFrame();
        }
        else {
            box->setX(40);
        }
    };
    ASSERT_TRUE(m_application->iterate());
    const Image first = m_application->readPixels(1);
    ASSERT_EQ(first.width, 128);
    EXPECT_EQ(first.at(16, 16)[0], 255);
    EXPECT_EQ(first.at(47, 31)[0], 255);
    EXPECT_EQ(first.at(48, 31)[0], 0);
    EXPECT_EQ(first.at(15, 16)[0], 0);
    ASSERT_EQ(m_application->window(1)->sceneGraph().nodeCount(), 2u);
    ASSERT_TRUE(m_application->iterate());
    const Image second = m_application->readPixels(1);
    EXPECT_EQ(second.at(16, 16)[0], 0);
    EXPECT_EQ(second.at(80, 16)[0], 255);
    ASSERT_NE(m_application->renderer(), nullptr);
    // The root (white, the default color of an Item is none: only the rectangle).
    EXPECT_EQ(m_application->renderer()->statistics().instances, 1u);
}

TEST_F(HeadlessGpuTests, ResizedTargetHasTheNewSize)
{
    ASSERT_TRUE(m_application->iterate());
    m_application->resizeHeadless(1, 10, 20);
    ASSERT_TRUE(m_application->iterate());
    const Image image = m_application->readPixels(1);
    EXPECT_EQ(image.width, 20);
    EXPECT_EQ(image.height, 40);
}

// Windows of the system on the offscreen video driver of SDL: a real swapchain, real time, no display.

class WindowedTests : public testing::Test
{
protected:
    void SetUp() override
    {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    }
    void TearDown() override
    {
        m_application.reset();
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    }

    // Starts the application; false (and the test skipped) when the GPU cannot draw into a window here.
    bool start(std::function<void(VmThread&, const FrameTime&)> onFrame, ApplicationOptions options = {})
    {
        auto logic = std::make_unique<TestLogic>();
        logic->onFrame = std::move(onFrame);

        if (options.windows.empty()) {
            options.windows.push_back(WindowOptions{"test", 64, 48, true});
        }

        options.log = m_messages.sink();
        m_application = std::make_unique<Application>(std::move(options), std::move(logic));
        std::string error;

        if (!m_application->start(error)) {
            m_application.reset();
            return false;
        }

        return true;
    }

    // The loop of the main callbacks, for a while (until the application is done).
    void run(std::chrono::milliseconds duration)
    {
        const auto end = std::chrono::steady_clock::now() + duration;

        while (std::chrono::steady_clock::now() < end && !m_application->done()) {
            SDL_Event event;

            if (SDL_WaitEventTimeout(&event, 5)) {
                m_application->handleEvent(event);

                while (SDL_PollEvent(&event)) {
                    m_application->handleEvent(event);
                }
            }

            m_application->iterate();
        }
    }

    // Runs until the frames drawn reach the count; false after five seconds.
    bool runUntilDrawn(std::uint64_t frames)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);

        while (m_application->statistics().framesDrawn < frames && std::chrono::steady_clock::now() < end) {
            run(std::chrono::milliseconds(5));
        }

        return m_application->statistics().framesDrawn >= frames;
    }

    Messages m_messages;
    std::unique_ptr<Application> m_application;
};

#define START_OR_SKIP(...)                                               \
    if (!start(__VA_ARGS__)) {                                           \
        GTEST_SKIP() << "no window with a GPU here: " << SDL_GetError(); \
    }

TEST_F(WindowedTests, IdleWindowDrawsNothing)
{
    START_OR_SKIP([](VmThread& thread, const FrameTime&) { thread.setBackground(1, Color{0.2f, 0.4f, 0.8f, 1}); })
    ASSERT_TRUE(runUntilDrawn(1));
    run(std::chrono::milliseconds(300));
    const auto before = m_application->statistics();
    run(std::chrono::seconds(1));
    const auto after = m_application->statistics();
    EXPECT_EQ(after.framesDrawn, before.framesDrawn);
    EXPECT_EQ(after.ticks, before.ticks);
    EXPECT_EQ(after.framesBuilt, before.framesBuilt);
    EXPECT_TRUE(m_messages.errors.empty());
}

// A button of an inactive window needs one click, not two: SDL must not drop the click that activates the window (no
// window manager here to activate one, so the test looks at the hint).
TEST_F(WindowedTests, ClickThatActivatesAWindowIsKept)
{
    SDL_ResetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH);
    START_OR_SKIP([](VmThread&, const FrameTime&) {})
    EXPECT_TRUE(SDL_GetHintBoolean(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, false));
}

TEST_F(WindowedTests, AnimationDrawsContinuously)
{
    START_OR_SKIP([](VmThread& thread, const FrameTime& time) {
        thread.setBackground(1, Color{float(time.frame % 2), 0, 0, 1});
        thread.requestFrame();
    })
    // One drawing may be the expose of the window, before its first frame.
    EXPECT_TRUE(runUntilDrawn(11));
    EXPECT_GE(m_application->statistics().framesBuilt, 10u);
}

// U24: the offscreen driver has no windows for popups: a popup that needs one goes back in the window of its item.
TEST_F(WindowedTests, PopupWithoutItsWindowStaysInside)
{
    struct State
    {
        std::shared_ptr<PopupItem> popup = std::make_shared<PopupItem>();
        std::atomic<bool> asked = false;
        std::atomic<bool> inside = false;
    };
    const auto state = std::make_shared<State>();
    START_OR_SKIP([state](VmThread& thread, const FrameTime& time) {
        if (time.frame == 1) {
            const auto anchor = std::make_shared<Rectangle>();
            anchor->setSize({20, 10});
            thread.scene(1)->root().appendChild(anchor);
            const auto panel = std::make_shared<Rectangle>();
            panel->setSize({30, 100});
            state->popup->content().appendChild(panel);
            anchor->appendChild(state->popup);
            state->popup->setOpened(true);
            state->asked = state->popup->ownWindow() != nullptr;
        }

        state->inside =
            state->popup->ownWindow() == nullptr && state->popup->content().parent() == &thread.scene(1)->root();
        thread.requestFrame();
    })
    ASSERT_TRUE(runUntilDrawn(3));
    run(std::chrono::milliseconds(200));
    EXPECT_TRUE(state->asked);
    EXPECT_TRUE(state->inside);
    EXPECT_TRUE(m_messages.errors.empty());
}

// U15 (DU5): an animation of the opacity that nothing in the logic observes runs on the render thread: the window is drawn
// at every frame while the VM thread is busy and builds none.
TEST_F(WindowedTests, RenderThreadAnimatesWhileTheVmThreadIsBlocked)
{
    struct State
    {
        std::shared_ptr<Rectangle> box = std::make_shared<Rectangle>();
        std::shared_ptr<PropertyAnimation> fade;
        bool sent = false;
        std::atomic<bool> blocking = false;
        std::atomic<bool> released = false;
    };
    const auto state = std::make_shared<State>();
    // The VM thread is let go whatever happens (TearDown() waits for it).
    struct Release
    {
        State& state;
        ~Release()
        {
            state.released = true;
        }
    } release{*state};
    START_OR_SKIP([state](VmThread& thread, const FrameTime& time) {
        if (time.frame == 1) {
            state->box->setSize({40, 40});
            state->box->setColor(Color{1, 0, 0, 1});
            thread.scene(1)->root().appendChild(state->box);
            state->fade = std::make_shared<PropertyAnimation>(thread.animator());
            AnimationTarget target;
            Item* item = state->box.get();
            target.read = [item] {
                return AnimationValue(double(item->opacity()));
            };
            target.write = [item](const AnimationValue& value) {
                item->setOpacity(float(std::get<double>(value)));
            };
            target.owner = item;
            target.key = &ItemProperties::opacity;
            target.item = item;
            target.channel = NodeChannel::Opacity;
            target.life = state->box;
            state->fade->setTarget(target);
            state->fade->setFrom(1.0);
            state->fade->setTo(0.0);
            state->fade->setMotion(Motion::eased(0.5, Ease::Linear));
            state->fade->setLoops(Animation::Forever);
            state->fade->start();
        }
        else if (state->fade && state->fade->onRenderThread() && !state->sent) {
            // The node with its animation goes to the render thread with this frame: the next one blocks.
            state->sent = true;
            thread.requestFrame();
        }
        else if (state->sent && !state->released) {
            // A script that does not return for a while.
            state->blocking = true;

            while (!state->released) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
    })
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);

    while (!state->blocking && std::chrono::steady_clock::now() < end) {
        run(std::chrono::milliseconds(5));
    }

    ASSERT_TRUE(state->blocking);
    run(std::chrono::milliseconds(50));
    const auto before = m_application->statistics();
    run(std::chrono::milliseconds(400));
    const auto during = m_application->statistics();
    state->released = true;
    EXPECT_EQ(during.framesBuilt, before.framesBuilt);
    EXPECT_GE(during.framesDrawn, before.framesDrawn + 5);
    const SceneGraph& graph = m_application->window(1)->sceneGraph();
    EXPECT_TRUE(graph.hasAnimations());
    EXPECT_TRUE(m_application->window(1)->animating());
    run(std::chrono::milliseconds(50));
    EXPECT_TRUE(m_messages.errors.empty());
}

TEST_F(WindowedTests, FramesOptionQuits)
{
    ApplicationOptions options;
    options.frames = 3;
    START_OR_SKIP(
        [](VmThread& thread, const FrameTime& time) {
            thread.setBackground(1, Color{float(time.frame % 2), 0, 0, 1});
            thread.requestFrame();
        },
        std::move(options))
    run(std::chrono::seconds(5));
    EXPECT_TRUE(m_application->done());
    EXPECT_EQ(m_application->statistics().framesDrawn, 3u);
}

TEST_F(WindowedTests, CloseRequestClosesTheWindowAndQuits)
{
    START_OR_SKIP([](VmThread&, const FrameTime&) {})
    ASSERT_TRUE(runUntilDrawn(1));
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    event.window.windowID = m_application->window(1)->sdlId();
    m_application->handleEvent(event);
    run(std::chrono::seconds(5));
    EXPECT_TRUE(m_application->done());
    EXPECT_EQ(m_application->exitCode(), 0);
    EXPECT_TRUE(m_application->windowIds().empty());
}

TEST_F(WindowedTests, LiveResizeDrawsAtOnce)
{
    // Held by the logic too: it may run after the test (until TearDown()).
    const auto width = std::make_shared<std::atomic<float>>(0.0f);
    START_OR_SKIP([width](VmThread& thread, const FrameTime&) { *width = thread.window(1)->geometry.logicalWidth; })
    ASSERT_TRUE(runUntilDrawn(1));
    const auto before = m_application->statistics().framesDrawn;
    Window* window = m_application->window(1);
    ASSERT_TRUE(SDL_SetWindowSize(SDL_GetWindowFromID(window->sdlId()), 120, 90));
    SDL_SyncWindow(SDL_GetWindowFromID(window->sdlId()));
    // The expose of a live resize, as Windows and macOS send it from inside their loop: no iterate() needed.
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_EXPOSED;
    event.window.windowID = window->sdlId();
    event.window.data1 = 1;
    m_application->handleEvent(event);
    EXPECT_EQ(m_application->statistics().framesDrawn, before + 1);
    EXPECT_EQ(window->geometry().pixelWidth, 120);
    EXPECT_EQ(width->load(), 120.0f);
}

TEST_F(WindowedTests, LogicOpensAWindow)
{
    // Held by the logic too: it may run after the test (until TearDown()).
    const auto second = std::make_shared<std::atomic<WindowId>>(0);
    START_OR_SKIP([second](VmThread& thread, const FrameTime&) {
        if (*second == 0) {
            *second = thread.openWindow(WindowOptions{"second", 32, 32, false});
        }

        for (const WindowState& state : thread.windows()) {
            thread.setBackground(state.id, Color{0, 1, 0, 1});
        }
    })
    ASSERT_TRUE(runUntilDrawn(1));
    run(std::chrono::milliseconds(200));
    EXPECT_EQ(second->load(), 2u);
    EXPECT_EQ(m_application->windowIds(), (std::vector<WindowId>{1, 2}));
    // The second window is made by the main thread before it draws the frame that opened it: both are drawn.
    EXPECT_GE(m_application->statistics().windowsDrawn, 2u);
}

// U22: the window does not get smaller than its minimum, also when it is given later.
TEST_F(WindowedTests, MinimumSize)
{
    ApplicationOptions options;
    options.windows.push_back(WindowOptions{"test", 200, 150, true, 120, 90});
    // Held by the logic too: it asks for frames until TearDown(), after the test.
    const auto larger = std::make_shared<std::atomic<bool>>(false);
    const auto told = std::make_shared<std::atomic<bool>>(false);
    START_OR_SKIP(
        [larger, told](VmThread& thread, const FrameTime&) {
            if (*larger && !*told) {
                *told = true;
                thread.setMinimumSize(1, 300, 0);
            }

            thread.requestFrame();
        },
        std::move(options))
    ASSERT_TRUE(runUntilDrawn(1));
    SDL_Window* window = SDL_GetWindowFromID(m_application->window(1)->sdlId());
    int width = 0;
    int height = 0;
    SDL_GetWindowMinimumSize(window, &width, &height);
    EXPECT_EQ(width, 120);
    EXPECT_EQ(height, 90);
    *larger = true;

    for (int turn = 0; turn < 100 && width != 300; ++turn) {
        run(std::chrono::milliseconds(10));
        SDL_GetWindowMinimumSize(window, &width, &height);
    }

    EXPECT_EQ(width, 300);
    EXPECT_EQ(height, 0);
    // One smaller than it grows.
    run(std::chrono::milliseconds(50));
    SDL_GetWindowSize(window, &width, &height);
    EXPECT_EQ(width, 300);
}

// U22: a field in a window of the system: the events of the keyboard and of the input method, the clipboard of SDL through
// the main thread, the caret that blinks.
TEST_F(WindowedTests, TextFieldUsesTheClipboardAndTheInputMethod)
{
    SDL_ResetHint(SDL_HINT_IME_IMPLEMENTED_UI);
    std::mutex mutex;
    std::string text;
    std::string composition;
    const auto shown = [&] {
        const std::lock_guard lock(mutex);
        return text + "|" + composition;
    };
    std::shared_ptr<TextEdit> field;
    // The first character that the embedded font has not reads all the fonts of the system, which may take seconds.
    ApplicationOptions options;
    options.fonts.systemFonts = false;
    START_OR_SKIP(
        [&](VmThread& thread, const FrameTime&) {
            if (!field) {
                field = std::make_shared<TextEdit>();
                field->setWidth(60);
                thread.scene(1)->root().appendChild(field);
                field->forceActiveFocus();
            }

            const std::lock_guard lock(mutex);
            text = field->text();
            composition = field->composition();
        },
        std::move(options))
    ASSERT_TRUE(runUntilDrawn(1));
    // What the user composes is shown by the field, the candidates by the system.
    EXPECT_STREQ(SDL_GetHint(SDL_HINT_IME_IMPLEMENTED_UI), "composition");
    SDL_Window* window = SDL_GetWindowFromID(m_application->window(1)->sdlId());
    run(std::chrono::milliseconds(100));
    EXPECT_TRUE(m_application->textInputEnabled(1));
    EXPECT_TRUE(SDL_TextInputActive(window));
    const auto send = [&](SDL_Event event) {
        event.key.windowID = SDL_GetWindowID(window);
        m_application->handleEvent(event);
    };
    const auto shortcut = [&](SDL_Keycode key) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.down = true;
        event.key.key = key;
#if defined(SDL_PLATFORM_APPLE)
        event.key.mod = SDL_KMOD_LGUI;
#else
        event.key.mod = SDL_KMOD_LCTRL;
#endif
        send(event);
    };
    const auto waitFor = [&](const std::string& expected) {
        for (int turn = 0; turn < 1000 && shown() != expected; ++turn) {
            run(std::chrono::milliseconds(10));
        }

        EXPECT_EQ(shown(), expected);
    };
    SDL_Event typed{};
    typed.type = SDL_EVENT_TEXT_INPUT;
    typed.text.windowID = SDL_GetWindowID(window);
    typed.text.text = "ab";
    m_application->handleEvent(typed);
    waitFor("ab|");
    SDL_Event composed{};
    composed.type = SDL_EVENT_TEXT_EDITING;
    composed.edit.windowID = SDL_GetWindowID(window);
    composed.edit.text = "かな";
    composed.edit.start = 2;
    composed.edit.length = 0;
    m_application->handleEvent(composed);
    waitFor("ab|かな");
    composed.edit.text = "";
    m_application->handleEvent(composed);
    waitFor("ab|");
    // The clipboard is asked to the main thread, and what is typed meanwhile comes after it.
    ASSERT_TRUE(SDL_SetClipboardText("日本語\r\n"));
    shortcut(SDLK_V);
    typed.text.text = "!";
    m_application->handleEvent(typed);
    waitFor("ab日本語\n!|");
    shortcut(SDLK_A);
    shortcut(SDLK_X);
    waitFor("|");
    char* clipboard = SDL_GetClipboardText();
    EXPECT_STREQ(clipboard, "ab日本語\n!");
    SDL_free(clipboard);
    // The caret blinks: a frame each half a second, nothing else.
    const auto before = m_application->statistics().framesDrawn;
    run(std::chrono::milliseconds(1700));
    const auto blinks = m_application->statistics().framesDrawn - before;
    EXPECT_GE(blinks, 2u);
    EXPECT_LE(blinks, 5u);
    // The field goes with its thread.
    m_application.reset();
    field.reset();
}

// U29: the folder of the data of an application.
TEST(DataFolderTests, TemporaryFolderIsMadeWhenUsedAndRemovedAtTheEnd)
{
    std::filesystem::path made;
    {
        DataFolderOptions options;
        options.temporary = true;
        DataFolder folder(options);
        EXPECT_FALSE(folder.made());
        // Reading a window remembered makes nothing.
        EXPECT_FALSE(folder.window("main").has_value());
        EXPECT_FALSE(folder.made());
        made = folder.path();
        ASSERT_FALSE(made.empty());
        EXPECT_TRUE(std::filesystem::is_directory(made));
        EXPECT_EQ(folder.path(), made);
    }
    EXPECT_FALSE(std::filesystem::exists(made));
}

TEST(DataFolderTests, WindowsAreRememberedInAFile)
{
    const auto base = std::filesystem::path(::testing::TempDir()) / "ikizama-datafolder-windows";
    std::filesystem::remove_all(base);
    DataFolderOptions options;
    options.folder = base / "app";
    {
        DataFolder folder(options);
        EXPECT_FALSE(folder.window("main").has_value());
        // A folder given that is not there is not made by a read either.
        EXPECT_FALSE(std::filesystem::exists(options.folder));
        folder.rememberWindow("main", RememberedWindow{640, 480, Point{20, 30}, false});
        folder.rememberWindow("tools", RememberedWindow{200, 600, std::nullopt, true});
    }
    {
        DataFolder folder(options);
        const auto main = folder.window("main");
        ASSERT_TRUE(main.has_value());
        EXPECT_EQ(*main, (RememberedWindow{640, 480, Point{20, 30}, false}));
        EXPECT_EQ(folder.window("tools"), (RememberedWindow{200, 600, std::nullopt, true}));
        EXPECT_FALSE(folder.window("other").has_value());
    }
    // A broken file is forgotten, and a size that is not one.
    {
        std::ofstream(options.folder / "windows.json") << "{\"main\": {\"width\": -3, \"height\": 10}, \"x\": [";
        DataFolder folder(options);
        EXPECT_FALSE(folder.window("main").has_value());
        folder.rememberWindow("main", RememberedWindow{300, 200, std::nullopt, false});
        EXPECT_EQ(folder.window("main"), (RememberedWindow{300, 200, std::nullopt, false}));
    }
    std::filesystem::remove_all(base);
}

// U29: a window remembered opens where it was, with its size, in the next run of the application.
TEST_F(WindowedTests, RememberedWindowComesBack)
{
    const auto base = std::filesystem::path(::testing::TempDir()) / "ikizama-remembered-window";
    std::filesystem::remove_all(base);
    const auto open = [](VmThread& thread) {
        WindowOptions options;
        options.title = "remembered";
        options.width = 300;
        options.height = 200;
        const WindowId id = thread.openWindow(options);
        thread.setRemember(id, "editor");
        thread.requestFrame();
    };
    ApplicationOptions options;
    options.data.folder = base;
    auto logic = [&] {
        return [open, opened = std::make_shared<bool>(false)](VmThread& thread, const FrameTime&) {
            if (!std::exchange(*opened, true)) {
                open(thread);
            }
        };
    };
    START_OR_SKIP(logic(), options)

    const auto opened = [this] {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);

        while (m_application->window(2) == nullptr && std::chrono::steady_clock::now() < end) {
            run(std::chrono::milliseconds(10));
        }

        return m_application->window(2);
    };
    Window* window = opened();
    ASSERT_NE(window, nullptr);
    SDL_SetWindowSize(window->sdlWindow(), 320, 220);
    run(std::chrono::milliseconds(200));
    m_application->shutdown();
    std::ifstream file(base / "windows.json");
    ASSERT_TRUE(file.good());
    const std::string remembered((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    // Where it is too (the offscreen driver of SDL does not move its windows: its place is not checked below).
    EXPECT_NE(remembered.find("\"editor\":{\"width\":320.0,\"height\":220.0,\"x\":"), std::string::npos) << remembered;

    m_application.reset();
    START_OR_SKIP(logic(), options)
    window = opened();
    ASSERT_NE(window, nullptr);
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window->sdlWindow(), &width, &height);
    EXPECT_EQ(width, 320);
    EXPECT_EQ(height, 220);
    m_application.reset();
    std::filesystem::remove_all(base);
}

} // namespace ikizama::gui::tests
