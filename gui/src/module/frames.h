#pragma once

// U37: the profile of the frames (docs/tools.md, "The profile of an application"): why a window is not smooth. Each frame
// has the time of its parts on the two threads (window/profile.h); a frame slower than the screen also has what the VM
// thread did for it: the handlers, the timers, the bindings evaluated and the elements made, each with its place in the
// source, and the functions of the program that ran, when the profile of the time is recorded (vm/profile.h).
//
// One FrameRecorder is the ProfileOptions::watch of the application; the module tells it what it calls
// (UiModule::setFrames(), Work around every call). Without one a Work is a test of a pointer.
//
//     auto frames = std::make_shared<FrameRecorder>();
//     options.profile.watch = frames;
//     script.frames = frames;
#include "window/profile.h"

#include <ikizama/core/common/constant.h>
#include <ikizama/embed.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ikizama::gui {

class UiModule;
class Observable;
struct PropertyKey;

enum class WorkKind : std::uint8_t {
    // The top level of the program.
    Start,
    // A handler of a signal or of a key; of the changes of a property; the function of a timer.
    Handler,
    Change,
    Timer,
    // The value of a property, the elements of a `for`, the condition of an `if`.
    Binding,
    // What a `for`, an `if` or the rows of a view make.
    Element,
    // A condition, a value or a transition of the states.
    State,
};
[[nodiscard]] std::string_view nameOf(WorkKind kind);

// Something that the VM thread did for a frame, one or more times.
struct FrameWork
{
    WorkKind kind = WorkKind::Handler;
    // `Card.opacity`, `Button.onClicked`; the name of the function when nothing better is known.
    std::string name;
    // Where its function is: the file as in the messages and its path (empty when not known), the line from 1 (0: unknown).
    std::string file;
    std::string path;
    std::int32_t line = 0;
    std::uint32_t count = 0;
    // With and without the other work inside it (an element with its bindings).
    std::chrono::nanoseconds total{};
    std::chrono::nanoseconds self{};
};

// A function that ran in a frame, with the ones it called.
struct FrameCall
{
    std::string name;
    std::string file;
    std::string path;
    std::int32_t line = 0;
    std::chrono::nanoseconds self{};
    std::chrono::nanoseconds total{};
    std::vector<FrameCall> calls;
};

struct FrameRecord
{
    // 0: it changed nothing to draw.
    std::uint64_t tick = 0;
    // When its work began, on the clock of the profile of the time (else since the recorder was made).
    std::chrono::microseconds time{};
    VmFrameProfile vm;
    MainFrameProfile main;
    // The slowest thread: the two work at the same time, on two frames.
    [[nodiscard]] std::chrono::nanoseconds cost() const;
    // Of the slow ones: the largest `self` first, at most MAX_WORK.
    std::vector<FrameWork> work;
    std::vector<FrameCall> calls;
};

// What is kept of every frame.
struct FrameCost
{
    bool drawn = true;
    std::chrono::microseconds time{};
    std::chrono::microseconds vm{};
    std::chrono::microseconds main{};
};

struct FrameReport
{
    std::chrono::nanoseconds budget{};
    // All of them, and the slow ones with their details (the slowest MAX_DETAILS), both by time.
    std::vector<FrameCost> frames;
    std::vector<FrameRecord> slow;
    std::size_t slowCount = 0;
};

// A few lines: how many frames and how many slow, then the slowest ones with their work.
[[nodiscard]] std::string framesText(const FrameReport& report, std::size_t count = 5);
// The member `frames` of the `.cpuprofile` and of the lines of a running program (docs/tools.md).
[[nodiscard]] std::string framesJson(const FrameReport& report);

class FrameRecorder final : public FrameWatch
{
public:
    static constexpr std::size_t MAX_WORK = 24;
    static constexpr std::size_t MAX_DETAILS = 300;
    // A frame of a screen of 60 Hz.
    static constexpr std::chrono::nanoseconds DEFAULT_BUDGET{16666667};

    explicit FrameRecorder(std::chrono::nanoseconds budget = DEFAULT_BUDGET);

    // The VM whose program is followed; nullptr before it goes. On the VM thread, as all but drawn().
    void attach(embed::Vm* vm);
    // Called before the thread waits (its time is not in a frame), at most every interval, when something is new.
    void setOnProgress(std::function<void()> progress, std::chrono::milliseconds interval);

    void waiting() override;
    void woken() override;
    void built(std::uint64_t tick, std::chrono::steady_clock::time_point start, const VmFrameProfile& profile) override;
    void drawn(const FrameProfile& profile) override;

    // The frames since the last take(), or since the start: complete ones only, unless all.
    [[nodiscard]] FrameReport take(bool all = false);
    // Those since the start, whatever was taken.
    [[nodiscard]] FrameReport report();

    // A call of the program, by who made it (Work).
    void begin(WorkKind kind,
               const core::common::Constant& function,
               const Observable* owner,
               const PropertyKey* key,
               const char* name);
    void end();
    // The top level starts (the functions known go), until the end or the first wait for an event (`ui::run()`).
    void programStarts();
    void programStarted();
    // The functions known go (the hot reload).
    void forget();

private:
    struct Key
    {
        const void* function = nullptr;
        const void* name = nullptr;
        WorkKind kind = WorkKind::Handler;
        bool operator==(const Key&) const = default;
    };
    struct Hash
    {
        std::size_t operator()(const Key& key) const noexcept;
    };
    // What is known of a cause, and its work in the frame being built.
    struct Cause
    {
        FrameWork work;
        bool active = false;
    };
    struct Open
    {
        std::size_t cause = 0;
        std::chrono::steady_clock::time_point start;
        std::chrono::nanoseconds inside{};
    };

    void push(std::size_t cause);
    std::size_t causeOf(const Key& key,
                        const core::common::Constant& function,
                        const Observable* owner,
                        const PropertyKey* property,
                        const char* name);
    [[nodiscard]] std::vector<FrameCall> callsSince(std::size_t sample) const;
    void settle(bool all);
    void keep(FrameRecord record);

    std::chrono::nanoseconds m_budget;
    embed::Vm* m_vm = nullptr;
    std::chrono::steady_clock::time_point m_origin;
    std::function<void()> m_onProgress;
    std::chrono::milliseconds m_interval{};
    std::chrono::steady_clock::time_point m_lastProgress;
    bool m_new = false;

    std::unordered_map<Key, std::size_t, Hash> m_known;
    std::vector<Cause> m_causes;
    // Those of the frame being built, the calls that run.
    std::vector<std::size_t> m_active;
    std::vector<Open> m_open;
    bool m_starting = false;
    std::size_t m_sample = 0;

    // Built, waiting for the main thread; what the main thread did.
    std::vector<FrameRecord> m_pending;
    std::mutex m_mutex;
    std::vector<FrameProfile> m_drawn;

    std::vector<FrameCost> m_frames;
    std::vector<FrameRecord> m_slow;
    std::size_t m_slowCount = 0;
    // What take() has given.
    std::size_t m_taken = 0;
    std::size_t m_slowTaken = 0;
};

namespace module {

// Around a call of a function of the program: what it is for.
class Work
{
public:
    Work(UiModule& module,
         WorkKind kind,
         const core::common::Constant& function,
         const Observable* owner = nullptr,
         const PropertyKey* key = nullptr,
         const char* name = nullptr);
    ~Work()
    {
        if (m_frames != nullptr) {
            m_frames->end();
        }
    }
    Work(const Work&) = delete;
    Work& operator=(const Work&) = delete;

private:
    FrameRecorder* m_frames;
};

} // namespace module

} // namespace ikizama::gui
