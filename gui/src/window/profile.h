#pragma once

// U06: what a frame cost, for the benchmark (benchmarks/, docs/performance.md). The application measures its frames
// only when it is asked (ApplicationOptions::profile): the VM thread times the parts of a frame it builds and sends them
// with the snapshot, the main thread times its part and calls ProfileOptions::onFrame after it has drawn the frame.
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>

namespace ikizama::gui {

// The time of the parts of a frame on the VM thread (nanoseconds).
struct VmFrameProfile
{
    // U37: the events handled since the frame before (the handlers of the input: the script).
    std::uint64_t events = 0;
    // The timers due (their functions: the script), the animations of the items and Logic::frame().
    std::uint64_t timers = 0;
    std::uint64_t animations = 0;
    // The reactive graph flushed (the bindings, the effects) and the layouts it changed.
    std::uint64_t bindings = 0;
    std::uint64_t layout = 0;
    // The scenes updated into the deltas of the snapshot (with what is left of their layout).
    std::uint64_t scene = 0;
    // The allocations of the thread while building (ProfileOptions::allocations).
    std::uint64_t allocations = 0;

    [[nodiscard]] std::uint64_t total() const
    {
        return events + timers + animations + bindings + layout + scene;
    }
    // Two frames merged (the main thread did not take the first one).
    void add(const VmFrameProfile& other)
    {
        events += other.events;
        timers += other.timers;
        animations += other.animations;
        bindings += other.bindings;
        layout += other.layout;
        scene += other.scene;
        allocations += other.allocations;
    }
};

// The time of the parts of a frame on the main thread (nanoseconds), the windows drawn added up.
struct MainFrameProfile
{
    // The deltas of the snapshot applied to the scene graphs of the windows.
    std::uint64_t receive = 0;
    // The scene graphs flattened into the render lists (only those that changed).
    std::uint64_t flatten = 0;
    // The render lists made into instances and batches (batcher.h): the glyphs and the images rasterized.
    std::uint64_t prepare = 0;
    // The textures and the instances uploaded, the passes recorded.
    std::uint64_t record = 0;
    // U37: the wait for the swapchain textures, until the screen has shown an earlier frame.
    std::uint64_t wait = 0;
    // The commands submitted to the GPU.
    std::uint64_t submit = 0;
    // The wait for the GPU to finish the frame (ProfileOptions::waitForGpu; 0 otherwise).
    std::uint64_t gpu = 0;
    std::uint64_t allocations = 0;

    // The time of the processor (without the waits for the screen and for the GPU).
    [[nodiscard]] std::uint64_t total() const
    {
        return receive + flatten + prepare + record + submit;
    }
};

// What the renderer did, the windows drawn added up.
struct RenderFrameProfile
{
    std::uint32_t windows = 0;
    std::uint32_t instances = 0;
    // Draw calls.
    std::uint32_t batches = 0;
    std::uint32_t steps = 0;
    std::uint32_t targets = 0;
    // The bytes of the glyph atlas uploaded, and the images uploaded.
    std::uint32_t atlasBytes = 0;
    std::uint32_t imageUploads = 0;
};

struct FrameProfile
{
    // The tick the frame answers.
    std::uint64_t tick = 0;
    // U37: false: the main thread drew alone (the animations of the render thread), nothing came from the VM thread.
    bool built = true;
    VmFrameProfile vm;
    MainFrameProfile main;
    RenderFrameProfile render;
};

// U37: who follows the work of the two threads frame by frame, to say why one was slow (module/frames.h).
class FrameWatch
{
public:
    virtual ~FrameWatch() = default;

    // VM thread, before it waits for an event and after: what is between is no work.
    virtual void waiting() = 0;
    virtual void woken() = 0;
    // VM thread: a frame was built for the tick; tick 0: what it did since start (events, timers) changed nothing to draw.
    virtual void built(std::uint64_t tick,
                       std::chrono::steady_clock::time_point start,
                       const VmFrameProfile& profile) = 0;
    // Main thread, as ProfileOptions::onFrame.
    virtual void drawn(const FrameProfile& profile) = 0;
};

struct ProfileOptions
{
    // Main thread, after each frame built by the VM thread has been drawn (or received, without a GPU). Nothing is
    // measured without it.
    std::function<void(const FrameProfile&)> onFrame;
    // The allocations of the calling thread so far (a counter of the program, benchmarks/allocationcounter.h): called
    // on both threads. Optional.
    std::uint64_t (*allocations)() = nullptr;
    // Each frame waits for the GPU to finish it (MainFrameProfile::gpu): the time of the GPU, without the overlap of two
    // frames.
    bool waitForGpu = false;
    // U37: measured too when there is one.
    std::shared_ptr<FrameWatch> watch;

    [[nodiscard]] bool enabled() const
    {
        return bool(onFrame) || watch != nullptr;
    }
};

// The nanoseconds since a point (a steady clock).
class Stopwatch
{
public:
    Stopwatch() : m_start(std::chrono::steady_clock::now())
    {
    }
    // The nanoseconds since the start or the last lap, and a new lap.
    std::uint64_t lap()
    {
        const auto now = std::chrono::steady_clock::now();
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(now - m_start).count();
        m_start = now;
        return std::uint64_t(elapsed);
    }

private:
    std::chrono::steady_clock::time_point m_start;
};

} // namespace ikizama::gui
