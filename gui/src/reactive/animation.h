#pragma once

// U15: the animations (L2, docs/animations.md), on the VM thread, without the scripts. An animation moves a property of an
// observable object (an item, a Property) from a value to another, along a curve in a time (Motion::eased) or as a spring
// (Motion::spring); the groups run their animations one after the other (SequentialAnimation) or together
// (ParallelAnimation), a PauseAnimation waits. Every animation has loops, and is started, stopped, paused, resumed and
// completed; its signals say when it starts, stops and reaches its end.
//
// The clock is the Animator's: one per VM thread, advanced at the start of each frame with the time of the frame (virtual
// when headless). An animation started now begins at the next frame, from the value the property has now. Its writes keep
// the binding of the property (ReactiveGraph::keepingBindings()): the binding writes again when what it reads changes.
//
// On the render thread (DU5). A property animation of the opacity or of a part of the transform of an item (x, y, scale,
// rotation) whose property nothing observes (no binding reads it, no handler follows it) runs on the render thread: the
// node of the item carries it (Item::setChannelAnimation(), NodeProperties::animation) and the window is drawn at each
// frame without the VM thread, which wakes up only when the animation ends, to write the value of the end; so the
// animation goes on while the script is busy. As soon as something observes the property, the animation comes back to
// the VM thread, which writes the value at each frame.
//
// A Behavior animates every change of a property (QML's Behavior): a write starts an animation from where the value is to
// the value written, a write while it runs moves its end (a spring keeps its velocity).
#include "reactive/easing.h"
#include "reactive/observable.h"
#include "render/color.h"
#include "render/scenegraph.h"
#include "items/signal.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace ikizama::gui {

class Animator;
class GroupAnimation;
class Item;
class ReactiveGraph;

// A value an animation moves: a number (an int is moved as a real, which its writer rounds) or a color (mixed in OKLab).
using AnimationValue = std::variant<double, Color>;

// The value at progress (0 the first, 1 the second; beyond them for the curves that overshoot). A number and a color are
// never mixed: the second is the answer.
[[nodiscard]] AnimationValue interpolate(const AnimationValue& from, const AnimationValue& to, double progress);

// How a change goes from a value to another: along a curve in a time, or as a spring.
struct Motion
{
    enum class Kind : std::uint8_t {
        Eased,
        Spring,
    };
    Kind kind = Kind::Eased;
    // Seconds: the time of an eased motion, about the time of a spring (Spring::duration).
    double duration = 0.25;
    Easing easing = Ease::CubicOut;
    double bounce = 0;

    [[nodiscard]] static Motion eased(double seconds, Easing easing = Ease::CubicOut)
    {
        return {Kind::Eased, seconds, easing, 0};
    }
    [[nodiscard]] static Motion spring(const Spring& spring)
    {
        return {Kind::Spring, spring.duration, Ease::Linear, spring.bounce};
    }
    [[nodiscard]] Spring asSpring() const
    {
        return {duration, bounce};
    }

    friend bool operator==(const Motion&, const Motion&) = default;
};

// What an animation writes: a property of an observable object, how it is read and written.
struct AnimationTarget
{
    std::function<AnimationValue()> read;
    // Writes the value as the owner's setter does (the animator keeps the binding around it).
    std::function<void(const AnimationValue&)> write;
    Observable* owner = nullptr;
    const PropertyKey* key = nullptr;
    // The item of the property (the render thread, a hidden window, the textual tree), nullptr for another object.
    Item* item = nullptr;
    // The part of the node of the item that the render thread can animate (its opacity, x, y, scale, rotation).
    std::optional<NodeChannel> channel;
    // The owner lives while this does (an animation of an owner gone does nothing).
    std::weak_ptr<const void> life;

    [[nodiscard]] bool alive() const
    {
        return bool(read) && !life.expired();
    }
};

// What the frames of the VM thread must do for the running animations.
struct AnimationSchedule
{
    // One needs the next frame (it writes its property at each frame).
    bool frames = false;
    // The time one ends or changes on its own (a part of a group runs on the render thread, a pause waits).
    double wake = std::numeric_limits<double>::infinity();

    void wakeAt(double time)
    {
        wake = std::min(wake, time);
    }
};

class Animation : public std::enable_shared_from_this<Animation>
{
public:
    enum class State : std::uint8_t {
        Stopped,
        Running,
        Paused,
    };
    // loops: forever.
    static constexpr int Forever = -1;

    explicit Animation(Animator& animator);
    virtual ~Animation();

    Animation(const Animation&) = delete;
    Animation& operator=(const Animation&) = delete;

    // Starts it from its start: the first frame after now is its first (nothing while it runs, or when it is a part of a
    // group: the group runs it). False when it is in a group.
    bool start();
    // Stops it where it is.
    void stop();
    void pause();
    void resume();
    // To its end at once (the last loop): it finishes.
    void complete();
    // stop() then start().
    bool restart();
    // Its owner is gone (the object of a program collected): it stops without writing, without its signals, without
    // the VM (a finalizer).
    void abandon();
    // The item that keeps it (an animation of the tree of a component): it waits while that item is in no window, or in
    // a hidden one, whatever it animates.
    void setOwner(std::weak_ptr<Item> owner)
    {
        m_owner = std::move(owner);
        m_owned = true;
    }

    [[nodiscard]] State state() const
    {
        return m_state;
    }
    // Running or paused.
    [[nodiscard]] bool running() const
    {
        return m_state != State::Stopped;
    }
    [[nodiscard]] bool paused() const
    {
        return m_state == State::Paused;
    }
    // How many times it runs (Forever: until stopped); 1 by default. A change while it runs counts from now.
    [[nodiscard]] int loops() const
    {
        return m_loops;
    }
    void setLoops(int loops)
    {
        m_loops = loops < 0 ? Forever : loops;
    }
    // The loop being run (0 for the first).
    [[nodiscard]] int currentLoop() const
    {
        return m_currentLoop;
    }
    // The group it is a part of, nullptr when none.
    [[nodiscard]] GroupAnimation* group() const
    {
        return m_group;
    }
    // It never ends by itself (it loops forever, or a part of it does).
    [[nodiscard]] bool endless() const
    {
        return m_loops == Forever || loopEndless();
    }
    [[nodiscard]] Animator& animator() const
    {
        return *m_animator;
    }

    // It began a run (start(), or its group started it).
    Signal<> started;
    // It stopped running: stopped, or at its end.
    Signal<> stopped;
    // It reached its end (by itself, or complete()), before `stopped`.
    Signal<> finished;
    // The state changed (running, paused), before the signals: the module tells the reactive graph.
    std::function<void()> onStateChanged;

protected:
    // A run begins: the property animations take their start value.
    virtual void begin()
    {
    }
    // A loop begins (after begin() for the first).
    virtual void beginLoop()
    {
    }
    // Moves the loop on by delta seconds: the seconds left after it ended in them (>= 0), or -1 while it goes on.
    virtual double stepLoop(double delta) = 0;
    // To the end of the loop at once.
    virtual void endLoop() = 0;
    // Stopped or paused where it is: what the render thread runs comes back (the value of now written).
    virtual void halt()
    {
    }
    // The run ended (by itself, completed or stopped): what it took is given back.
    virtual void end()
    {
    }
    // Abandoned: what it took is given back, without writing (abandon()).
    virtual void forget()
    {
    }
    // A loop never ends by itself (a group with a part that loops forever).
    [[nodiscard]] virtual bool loopEndless() const
    {
        return false;
    }
    // What it needs from the frames, at the time of the last frame.
    virtual void schedule(AnimationSchedule& schedule, double now) const = 0;
    // After a step: the parts that can run on the render thread go there, the others come back.
    virtual void place(double /*now*/)
    {
    }
    // Every item it animates is in a hidden window (nullopt: it animates no item).
    [[nodiscard]] virtual std::optional<bool> suspendedState() const
    {
        return std::nullopt;
    }
    // This is its last loop.
    [[nodiscard]] bool lastLoop() const
    {
        return m_loops != Forever && m_currentLoop + 1 >= m_loops;
    }
    // Moves a running top-level animation to the time of now (before it is paused, stopped or retargeted between two
    // frames).
    void catchUp();
    // It waits: its owner, or every item it animates, is in no window or in a hidden one.
    [[nodiscard]] bool waiting() const;

private:
    friend class Animator;
    friend class GroupAnimation;
    friend class SequentialAnimation;
    friend class ParallelAnimation;

    // A run as a part of a group (or by start()).
    void beginRun();
    // Moves the run on: the seconds left after it ended (>= 0), or -1.
    double advance(double delta);
    // The run ended by itself (finished), or was stopped.
    void finishRun(bool reachedEnd);
    void setState(State state);
    // The animator has gone (the objects of a program may go after it): the animation is stopped, silently.
    bool leftAlone();

    Animator* m_animator;
    std::weak_ptr<const bool> m_animatorAlive;
    GroupAnimation* m_group = nullptr;
    State m_state = State::Stopped;
    int m_loops = 1;
    int m_currentLoop = 0;
    // A top-level animation: the time of its last step (nullopt: it starts at the next frame).
    std::optional<double> m_lastTime;
    std::weak_ptr<Item> m_owner;
    bool m_owned = false;
};

// Moves a property from a value (its value at the start, when none is given) to another.
class PropertyAnimation final : public Animation
{
public:
    explicit PropertyAnimation(Animator& animator) : Animation(animator)
    {
    }
    ~PropertyAnimation() override;

    // Taken at the next start.
    void setTarget(AnimationTarget target);
    [[nodiscard]] const AnimationTarget& target() const
    {
        return m_target;
    }
    void setFrom(std::optional<AnimationValue> from)
    {
        m_from = std::move(from);
    }
    [[nodiscard]] const std::optional<AnimationValue>& from() const
    {
        return m_from;
    }
    void setTo(AnimationValue to)
    {
        m_to = std::move(to);
    }
    [[nodiscard]] const AnimationValue& to() const
    {
        return m_to;
    }
    void setMotion(const Motion& motion)
    {
        m_motion = motion;
    }
    [[nodiscard]] const Motion& motion() const
    {
        return m_motion;
    }
    // For a behavior: a new end, from where the value is now (a spring keeps its velocity); started when it does not run.
    void retarget(const AnimationValue& to);
    // The animation of the render thread runs it (tests).
    [[nodiscard]] bool onRenderThread() const
    {
        return m_onRenderThread;
    }

protected:
    void begin() override;
    void beginLoop() override;
    double stepLoop(double delta) override;
    void endLoop() override;
    void halt() override;
    void end() override;
    void forget() override;
    void schedule(AnimationSchedule& schedule, double now) const override;
    void place(double now) override;
    [[nodiscard]] std::optional<bool> suspendedState() const override;

private:
    void write(const AnimationValue& value);
    // The value at the time in the loop.
    [[nodiscard]] AnimationValue valueAt(double elapsed) const;
    // The render thread can run it now.
    [[nodiscard]] bool renderable() const;
    void leaveRenderThread();
    [[nodiscard]] ChannelAnimation channelAnimation(double now) const;

    AnimationTarget m_target;
    std::optional<AnimationValue> m_from;
    AnimationValue m_to = 0.0;
    Motion m_motion;
    // The run: where it started, the time in the loop.
    AnimationValue m_start = 0.0;
    double m_elapsed = 0;
    // A spring: its state at the start of the loop (the displacement in units of the change for a color).
    SpringState m_springStart;
    double m_springScale = 1;
    // Its item knows it is animated.
    Item* m_announced = nullptr;
    bool m_onRenderThread = false;
};

// Waits.
class PauseAnimation final : public Animation
{
public:
    explicit PauseAnimation(Animator& animator) : Animation(animator)
    {
    }
    // Seconds.
    void setDuration(double duration)
    {
        m_duration = std::max(duration, 0.0);
    }
    [[nodiscard]] double duration() const
    {
        return m_duration;
    }

protected:
    void beginLoop() override
    {
        m_elapsed = 0;
    }
    double stepLoop(double delta) override;
    void endLoop() override
    {
        m_elapsed = m_duration;
    }
    void schedule(AnimationSchedule& schedule, double now) const override;

private:
    double m_duration = 0.25;
    double m_elapsed = 0;
};

// Animations run as one: a group holds its parts, which it starts and stops.
class GroupAnimation : public Animation
{
public:
    using Animation::Animation;
    ~GroupAnimation() override;

    // Adds a part (false: it runs, or is in a group, or is this one or contains it).
    bool add(const std::shared_ptr<Animation>& animation);
    void remove(Animation& animation);
    void clear();
    [[nodiscard]] const std::vector<std::shared_ptr<Animation>>& animations() const
    {
        return m_animations;
    }

protected:
    void halt() override;
    void end() override;
    void forget() override;
    [[nodiscard]] bool loopEndless() const override;
    void place(double now) override;
    [[nodiscard]] std::optional<bool> suspendedState() const override;
    // Ends the parts that run (stopped: not finished).
    void stopParts();

    std::vector<std::shared_ptr<Animation>> m_animations;
};

// Its parts one after the other.
class SequentialAnimation final : public GroupAnimation
{
public:
    using GroupAnimation::GroupAnimation;

protected:
    void beginLoop() override;
    double stepLoop(double delta) override;
    void endLoop() override;
    void schedule(AnimationSchedule& schedule, double now) const override;

private:
    std::size_t m_index = 0;
};

// Its parts together: it ends with the last.
class ParallelAnimation final : public GroupAnimation
{
public:
    using GroupAnimation::GroupAnimation;

protected:
    void beginLoop() override;
    double stepLoop(double delta) override;
    void endLoop() override;
    void schedule(AnimationSchedule& schedule, double now) const override;
};

// Animates every change of a property: a write is not done at once, an animation goes from where the value is to the
// value written. Not before the end of the first frame after it was made (the first value of a binding is not animated),
// nor while the animations are off or its item is not shown in a window.
class Behavior
{
public:
    Behavior(Animator& animator, AnimationTarget target, std::optional<Motion> motion);
    ~Behavior();

    Behavior(const Behavior&) = delete;
    Behavior& operator=(const Behavior&) = delete;

    // none: changes are no longer animated (one that runs ends where it goes).
    void setMotion(std::optional<Motion> motion);
    [[nodiscard]] const std::optional<Motion>& motion() const
    {
        return m_motion;
    }
    [[nodiscard]] const AnimationTarget& target() const
    {
        return m_target;
    }
    // A write of the property: true when the behavior animates it (the value is not written now); false: write it.
    [[nodiscard]] bool write(const AnimationValue& value);
    // The animation of a change runs.
    [[nodiscard]] bool animating() const;
    // U16: it animates from now on, not from the end of the next frame (a transition: the property has its value).
    void arm()
    {
        m_armed = true;
    }
    // U16: the animation stops where it is.
    void stop();
    [[nodiscard]] const std::shared_ptr<PropertyAnimation>& animation() const
    {
        return m_animation;
    }

private:
    Animator& m_animator;
    AnimationTarget m_target;
    std::optional<Motion> m_motion;
    std::shared_ptr<PropertyAnimation> m_animation;
    // The frames ended when it was made.
    std::uint64_t m_madeAt;
    bool m_armed = false;
};

// The clock of the animations of a VM thread, and the animations that run.
class Animator
{
public:
    Animator() = default;
    ~Animator();

    Animator(const Animator&) = delete;
    Animator& operator=(const Animator&) = delete;

    // The graph of the properties: the writes of the animations keep the bindings (nullptr: none).
    void setGraph(ReactiveGraph* graph)
    {
        m_graph = graph;
    }
    [[nodiscard]] ReactiveGraph* graph() const
    {
        return m_graph;
    }

    // At the start of each frame: the animations move to its time (seconds).
    void advance(double seconds);
    // Runs the function at the start of the next frame, before the animations move (an animation started by a value of
    // a tree, once the tree is complete); asks for that frame.
    void later(std::function<void()> function);
    // The time of the last frame.
    [[nodiscard]] double time() const
    {
        return m_time;
    }
    // The time now, between two frames too (a pause or a stop takes the value of now); the time of the last frame without
    // a clock.
    void setClock(std::function<double()> clock)
    {
        m_clock = std::move(clock);
    }
    [[nodiscard]] double now() const
    {
        return m_clock ? m_clock() : m_time;
    }
    // After the bindings and the layout of each frame: the behaviors made before animate from now on.
    void endFrame()
    {
        ++m_framesEnded;
    }
    [[nodiscard]] std::uint64_t framesEnded() const
    {
        return m_framesEnded;
    }

    // What the running animations need from the frames.
    [[nodiscard]] AnimationSchedule schedule() const;
    // An animation runs (or is paused).
    [[nodiscard]] bool active() const
    {
        return !m_running.empty();
    }
    // One that ends by itself runs (not paused, not in a hidden window).
    [[nodiscard]] bool hasEnding() const;
    // The animations that run, top-level.
    [[nodiscard]] const std::vector<std::shared_ptr<Animation>>& running() const
    {
        return m_running;
    }
    // Called when an animation starts after none ran (the VM thread asks for a frame).
    void setOnScheduled(std::function<void()> onScheduled)
    {
        m_onScheduled = std::move(onScheduled);
    }

    // DU5: the render thread runs the animations it can (a VM thread with windows); off, all of them run here.
    void setRenderThread(bool on)
    {
        m_renderThread = on;
    }
    [[nodiscard]] bool renderThread() const
    {
        return m_renderThread;
    }
    // Off (`ui::appearance().reducedMotion`): the animations end at once, one that loops forever stays at its start, and
    // the behaviors write at once.
    void setEnabled(bool enabled)
    {
        m_enabled = enabled;
    }
    // Or as the function says when asked (the appearance of the application).
    void setEnabled(std::function<bool()> enabled)
    {
        m_enabledSource = std::move(enabled);
    }
    [[nodiscard]] bool enabled() const
    {
        return m_enabledSource ? m_enabledSource() : m_enabled;
    }
    // The items in hidden windows (minimized): the time does not pass for the animations of those items only.
    void setSuspended(std::function<bool(const Item&)> suspended)
    {
        m_suspended = std::move(suspended);
    }
    [[nodiscard]] bool isSuspended(const Item& item) const
    {
        return m_suspended && m_suspended(item);
    }

    // Writes the value through the target, keeping the binding of the property.
    void write(const AnimationTarget& target, const AnimationValue& value) const;
    // Something observes the property (a binding reads it, a handler follows it): it is animated on the VM thread.
    [[nodiscard]] bool observed(const AnimationTarget& target) const;

private:
    friend class Animation;

    void add(Animation& animation);
    void remove(Animation& animation);

    // For the animations that outlive it: also the paused ones, which are in no list.
    std::shared_ptr<const bool> m_alive = std::make_shared<const bool>(true);
    ReactiveGraph* m_graph = nullptr;
    std::vector<std::shared_ptr<Animation>> m_running;
    // Scratch of advance(): the animations may start and stop others.
    std::vector<std::shared_ptr<Animation>> m_stepping;
    std::vector<std::function<void()>> m_later;
    std::function<double()> m_clock;
    std::function<void()> m_onScheduled;
    std::function<bool(const Item&)> m_suspended;
    std::function<bool()> m_enabledSource;
    double m_time = 0;
    std::uint64_t m_framesEnded = 0;
    bool m_renderThread = false;
    bool m_enabled = true;
};

} // namespace ikizama::gui
