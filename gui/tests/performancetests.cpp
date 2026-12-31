// U06: the costs of the frames. A stable frame (the same items, their properties changing) allocates nothing: on the
// render thread (the scene graph applied and flattened, the batcher, the renderer) nor on the VM thread (a timer of the
// script, its property writes and bindings, the deltas). The allocations are counted by the counter of the benchmark
// (gui/benchmarks/allocationcounter.h), which this executable links. Also the profile of the frames
// (ApplicationOptions::profile) that the benchmark reads.
#include "allocationcounter.h"
#include "textfonts.h"

#include "items/layeritem.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "module/libraries.h"
#include "module/scriptlogic.h"
#include "render/batcher.h"
#include "render/glyphatlas.h"
#include "render/rastercache.h"
#include "render/scenegraph.h"
#include "window/application.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

using benchmarks::threadAllocations;

namespace {

// The frames of a script, headless (with the GPU when there is a device), measured.
struct ProfiledRun
{
    std::vector<FrameProfile> frames;
    std::vector<std::uint64_t> mainAllocations;
    std::vector<std::string> errors;
    bool gpu = false;
    int exitCode = 0;
};

ProfiledRun runProfiled(const std::string& source, int frames)
{
    ProfiledRun run;
    ScriptOptions script;
    script.source = source;
    script.name = "frames.iki";
    script.onError = [&run](const embed::Error& error) {
        run.errors.push_back(error.text);
    };
    auto logic = std::make_unique<ScriptLogic>(std::move(script));
    ApplicationOptions options;
    options.headless = true;
    options.fonts.systemFonts = false;
    options.vm.natives = &logic->natives();
    options.frames = std::uint64_t(frames);
    options.log = [&run](LogLevel level, std::string_view message) {
        if (level == LogLevel::Error) {
            run.errors.emplace_back(message);
        }
    };
    options.profile.onFrame = [&run](const FrameProfile& profile) {
        run.frames.push_back(profile);
    };
    options.profile.allocations = &threadAllocations;
    options.profile.waitForGpu = true;
    run.frames.reserve(std::size_t(frames) + 1);
    run.mainAllocations.reserve(std::size_t(frames) + 1);
    Application application(std::move(options), std::move(logic));
    std::string error;

    if (!application.start(error)) {
        run.errors.push_back(error);
        return run;
    }

    run.gpu = application.hasGpu();

    for (;;) {
        // The whole iteration of the main thread: the commands, the frame received, drawn and submitted.
        const std::uint64_t before = threadAllocations();
        const bool going = application.iterate();
        run.mainAllocations.push_back(threadAllocations() - before);

        if (!going) {
            break;
        }
    }

    application.shutdown();
    run.exitCode = application.exitCode();
    return run;
}

// Boxes, a text, an icon, a clip and a layer with effects, moved every frame by a timer and by a binding.
constexpr const char* MovingScene = R"(import ui;

const window = ui::Window(title: "frames", width: 320.0, height: 200.0, color: ui::color("#f8fafc"));
const box = ui::Rectangle(width: 40.0, height: 20.0, radius: 4.0, borderWidth: 1.0, color: ui::color("#3366ff"));
const label = ui::Text("Ikizama", x: 10.0, y: 40.0);
const icon = ui::Icon(source: "save", x: 80.0, y: 40.0);
const panel = ui::Rectangle(x: 120.0, y: 10.0, width: 60.0, height: 60.0, clip: true, radius: 8.0);
panel.add(ui::Rectangle(x: 20.0, y: 20.0, width: 80.0, height: 20.0, color: ui::color("#16a34a")));
const layer = ui::Layer(x: 200.0, y: 40.0, width: 100.0, height: 60.0, radius: 8.0, opacity: 0.8, blur: 2.0);
layer.add(ui::Rectangle(width: 50.0, height: 30.0, color: ui::color("#ff6600")));
window.content.add(box);
window.content.add(label);
window.content.add(icon);
window.content.add(panel);
window.content.add(layer);

const phase = ui::Property(0.0);
icon.properties.y.bind(() => 40.0 + phase.value);
var frame = 0;
ui::every(0, fun () {
    frame += 1;
    box.x = (frame % 100).toReal();
    label.opacity = if (frame % 2 == 0) 1.0 else 0.5;
    layer.y = 40.0 + (frame % 10).toReal();
    phase.value = (frame % 7).toReal();
});
)";

} // namespace

// The containers of the debug library of MSVC allocate a proxy each for the checks of their iterators, also when they stay
// empty: the allocations there say nothing of the program.
#if defined(_ITERATOR_DEBUG_LEVEL) && _ITERATOR_DEBUG_LEVEL > 0
#define SKIP_WITH_CHECKED_ITERATORS() GTEST_SKIP() << "the containers allocate for the checks of their iterators"
#else
#define SKIP_WITH_CHECKED_ITERATORS() static_cast<void>(0)
#endif

TEST(PerformanceTests, StableFramesAllocateNothing)
{
    SKIP_WITH_CHECKED_ITERATORS();
    constexpr int Frames = 40;
    constexpr int Warmup = 10;
    const ProfiledRun run = runProfiled(MovingScene, Frames);
    ASSERT_TRUE(run.errors.empty()) << run.errors.front();
    // Every iteration built a frame (the timer asks for one each time).
    ASSERT_GE(run.frames.size(), std::size_t(Frames - 1));

    for (std::size_t index = Warmup; index < run.frames.size(); ++index) {
        const FrameProfile& frame = run.frames[index];
        EXPECT_EQ(frame.vm.allocations, 0u) << "the VM thread allocated in the frame " << frame.tick;
        EXPECT_EQ(frame.main.allocations, 0u) << "the main thread allocated drawing the frame " << frame.tick;

        if (run.gpu) {
            EXPECT_EQ(frame.render.windows, 1u);
            // The layer and its blur: offscreen targets.
            EXPECT_GT(frame.render.targets, 0u);
        }
    }

    for (std::size_t index = Warmup; index < run.mainAllocations.size(); ++index) {
        EXPECT_EQ(run.mainAllocations[index], 0u) << "the main thread allocated in the iteration " << index;
    }
}

TEST(PerformanceTests, ProfileOfTheFrames)
{
    const ProfiledRun run = runProfiled(MovingScene, 5);
    ASSERT_TRUE(run.errors.empty()) << run.errors.front();
    ASSERT_GE(run.frames.size(), 4u);
    std::uint64_t tick = 0;

    for (const FrameProfile& frame : run.frames) {
        // One profile per frame, in order.
        EXPECT_GT(frame.tick, tick);
        tick = frame.tick;
    }

    const FrameProfile& frame = run.frames.back();
    // The timer of the script ran, the changes reached the main thread.
    EXPECT_GT(frame.vm.timers, 0u);
    EXPECT_GT(frame.vm.total(), 0u);
    EXPECT_GT(frame.main.receive, 0u);

    if (run.gpu) {
        EXPECT_EQ(frame.render.windows, 1u);
        EXPECT_GT(frame.render.instances, 0u);
        EXPECT_GT(frame.render.batches, 0u);
        EXPECT_GT(frame.main.flatten, 0u);
        EXPECT_GT(frame.main.prepare, 0u);
        EXPECT_GT(frame.main.gpu, 0u);
    }
}

TEST(PerformanceTests, PreparingAStableFrameAllocatesNothing)
{
    SKIP_WITH_CHECKED_ITERATORS();
    // Without the GPU: the side of the VM (the scene updated into a delta) and the side of the render thread (the delta
    // applied, the graph flattened, the frame prepared, its glyphs and images in the caches).
    Scene scene(&testFonts());
    scene.setSize({400, 300});
    std::vector<std::shared_ptr<Rectangle>> boxes;
    std::vector<std::shared_ptr<Text>> texts;

    for (int index = 0; index < 50; ++index) {
        auto box = std::make_shared<Rectangle>();
        box->setPosition({float(index % 10) * 40, float(index / 10) * 30});
        box->setSize({36, 26});
        box->setRadius(4);
        scene.root().appendChild(box);
        boxes.push_back(box);
        auto text = std::make_shared<Text>();
        text->setText("Item " + std::to_string(index));
        text->setPosition({2, 2});
        box->appendChild(text);
        texts.push_back(text);
    }

    auto clip = std::make_shared<Rectangle>();
    clip->setSize({100, 100});
    clip->setClip(true);
    scene.root().appendChild(clip);
    auto layer = std::make_shared<LayerItem>();
    layer->setSize({80, 60});
    layer->setRadius(6);
    layer->setBlur(2);
    clip->appendChild(layer);
    auto inside = std::make_shared<Rectangle>();
    inside->setSize({40, 30});
    layer->appendChild(inside);

    SceneDelta delta;
    SceneGraph graph;
    RenderList list;
    GlyphAtlas atlas;
    RasterCache rasters;
    PreparedFrame frame;
    std::uint64_t vmAllocations = 0;
    std::uint64_t renderAllocations = 0;

    for (int index = 0; index < 30; ++index) {
        // Positions, colors and opacities change; nothing is made or removed.
        boxes[std::size_t(index * 7 % 50)]->setColor({float(index % 2), 0.5f, 0.5f, 1});
        texts[std::size_t(index * 3 % 50)]->setOpacity(index % 2 == 0 ? 1.0f : 0.5f);
        clip->setPosition({float(index % 20), 200});
        inside->setX(float(index % 5));
        std::uint64_t before = threadAllocations();
        delta.clear();
        scene.update(delta);

        if (index >= 5) {
            vmAllocations += threadAllocations() - before;
        }

        before = threadAllocations();
        graph.apply(delta);
        graph.render(list);
        atlas.beginFrame();
        rasters.beginFrame();
        prepareFrame(list, {400, 300, 1, true}, frame, &atlas, &rasters);

        if (index >= 5) {
            renderAllocations += threadAllocations() - before;
        }
    }

    EXPECT_GT(frame.instances.size(), 100u);
    EXPECT_FALSE(frame.targets.empty());
    EXPECT_EQ(vmAllocations, 0u);
    EXPECT_EQ(renderAllocations, 0u);
}

TEST(PerformanceTests, RepeatingTimerKeepsItsIdAndCadence)
{
    // U06: a repeating timer is started again by the thread with its own function: the same id, every frame for an
    // interval of 0, and stopped by its own function.
    const ProfiledRun run = runProfiled(R"(import ui;
import io;

const window = ui::Window(title: "timers", width: 100.0, height: 100.0);
var ticks = 0;
var timer : ui::Timer? = none;
timer = ui::every(0, fun () {
    ticks += 1;
    if (ticks == 3) {
        timer?.stop();
        ui::after(100, fun () { ui::quit(ticks); });
    }
});
)",
                                        30);
    EXPECT_TRUE(run.errors.empty()) << (run.errors.empty() ? "" : run.errors.front());
    // Three times, one per frame, then stopped (the frames of the 100 ms: no tick more).
    EXPECT_EQ(run.exitCode, 3);
}

TEST(PerformanceTests, ApplicationAtRestDrawsNothing)
{
    // The gallery of the controls in a window (of the offscreen driver of SDL: a real swapchain, nothing on the screen),
    // driven as the main callbacks drive it: after its first frames nothing waits, so nothing is built nor drawn (a
    // control that left a timer or an animation running would).
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    ScriptOptions script;
    script.path = std::string(IKIZAMA_GUI_EXAMPLES_DIR) + "/gallery.ikui";
    std::vector<std::string> errors;
    script.onError = [&errors](const embed::Error& error) {
        errors.push_back(error.text);
    };
    auto logic = std::make_unique<ScriptLogic>(std::move(script));
    const GuiLibraryLoader libraries({}, &logic->natives());
    ApplicationOptions options;
    options.fonts.systemFonts = false;
    options.vm.natives = &logic->natives();
    options.vm.libraries = &libraries;
    options.log = [&errors](LogLevel level, std::string_view message) {
        if (level == LogLevel::Error) {
            errors.emplace_back(message);
        }
    };
    Application application(std::move(options), std::move(logic));
    std::string error;

    if (!application.start(error)) {
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        GTEST_SKIP() << "no window with a GPU here: " << error;
    }

    const auto run = [&application](std::chrono::milliseconds duration) {
        const auto end = std::chrono::steady_clock::now() + duration;

        while (std::chrono::steady_clock::now() < end && !application.done()) {
            SDL_Event event;

            if (SDL_WaitEventTimeout(&event, 5)) {
                application.handleEvent(event);

                while (SDL_PollEvent(&event)) {
                    application.handleEvent(event);
                }
            }

            application.iterate();
        }
    };
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(30);

    while (application.statistics().framesDrawn == 0 && errors.empty() && std::chrono::steady_clock::now() < limit) {
        run(std::chrono::milliseconds(10));
    }

    // The window is the program's: it is opened after the start (Windows: Direct3D has none of the offscreen driver).
    if (!errors.empty() && errors.front().starts_with("cannot use the window with the GPU device")) {
        application.shutdown();
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        GTEST_SKIP() << "no window with a GPU here: " << errors.front();
    }

    ASSERT_TRUE(errors.empty()) << errors.front();
    ASSERT_GT(application.statistics().framesDrawn, 0u);
    // The frames of the start may take long (sanitizers, a GPU made in software): at rest is when a whole pause passes with
    // nothing done, whenever it comes.
    auto before = application.statistics();
    auto after = before;

    do {
        before = application.statistics();
        run(std::chrono::milliseconds(700));
        after = application.statistics();
    } while ((after.ticks != before.ticks || after.framesBuilt != before.framesBuilt ||
              after.framesDrawn != before.framesDrawn) &&
             std::chrono::steady_clock::now() < limit);

    application.shutdown();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    EXPECT_TRUE(errors.empty()) << errors.front();
    EXPECT_EQ(after.ticks, before.ticks);
    EXPECT_EQ(after.framesBuilt, before.framesBuilt);
    EXPECT_EQ(after.framesDrawn, before.framesDrawn);
}

} // namespace ikizama::gui::tests
