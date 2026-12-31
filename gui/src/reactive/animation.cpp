#include "reactive/animation.h"

#include "items/item.h"
#include "reactive/graph.h"
#include "render/colormath.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

namespace {

// Two start times of the render thread closer than this are the same (the sums of the steps round differently).
constexpr double SameTime = 1e-6;
// A frame never runs more loops of an animation than this (a loop that takes no time).
constexpr int MaximumLoopsPerStep = 1000;

} // namespace

AnimationValue interpolate(const AnimationValue& from, const AnimationValue& to, double progress)
{
    if (const auto* a = std::get_if<double>(&from)) {
        if (const auto* b = std::get_if<double>(&to)) {
            return *a + (*b - *a) * progress;
        }
    }

    if (const auto* a = std::get_if<Color>(&from)) {
        if (const auto* b = std::get_if<Color>(&to)) {
            // A color does not overshoot (out of its gamut).
            return mixColors(*a, *b, progress);
        }
    }

    return to;
}

// Animation.

Animation::Animation(Animator& animator) : m_animator(&animator), m_animatorAlive(animator.m_alive)
{
}

Animation::~Animation() = default;

bool Animation::start()
{
    if (m_group != nullptr) {
        return false;
    }

    if (m_state != State::Stopped) {
        return true;
    }

    m_lastTime.reset();
    m_animator->add(*this);
    beginRun();
    return true;
}

void Animation::stop()
{
    if (leftAlone() || m_state == State::Stopped || m_group != nullptr) {
        return;
    }

    const auto keep = shared_from_this();
    catchUp();

    if (m_state == State::Stopped) {
        return;
    }

    halt();
    finishRun(false);
}

bool Animation::leftAlone()
{
    if (!m_animatorAlive.expired()) {
        return false;
    }

    m_state = State::Stopped;
    return true;
}

void Animation::pause()
{
    if (m_state != State::Running || m_group != nullptr) {
        return;
    }

    const auto keep = shared_from_this();
    catchUp();

    if (m_state != State::Running) {
        return;
    }

    halt();
    setState(State::Paused);
}

void Animation::resume()
{
    if (m_state != State::Paused || m_group != nullptr) {
        return;
    }

    m_lastTime.reset();
    setState(State::Running);
    m_animator->add(*this);
}

void Animation::complete()
{
    if (m_state == State::Stopped || m_group != nullptr) {
        return;
    }

    const auto keep = shared_from_this();
    endLoop();

    if (m_loops != Forever) {
        m_currentLoop = std::max(m_currentLoop, m_loops - 1);
    }

    finishRun(true);
}

void Animation::abandon()
{
    if (leftAlone() || m_state == State::Stopped) {
        return;
    }

    const auto keep = shared_from_this();
    started = {};
    stopped = {};
    finished = {};
    onStateChanged = nullptr;
    forget();
    m_state = State::Stopped;

    if (m_group == nullptr) {
        m_animator->remove(*this);
    }
}

bool Animation::restart()
{
    stop();
    return start();
}

void Animation::beginRun()
{
    m_currentLoop = 0;
    setState(State::Running);
    begin();
    beginLoop();
    started.emit();
}

double Animation::advance(double delta)
{
    if (m_loops != Forever && m_currentLoop >= m_loops) {
        return delta;
    }

    for (int guard = 0; guard < MaximumLoopsPerStep; ++guard) {
        const double left = stepLoop(delta);

        if (left < 0) {
            return -1;
        }

        ++m_currentLoop;

        if (m_loops != Forever && m_currentLoop >= m_loops) {
            return left;
        }

        beginLoop();

        if (left <= 0) {
            return -1;
        }

        delta = left;
    }

    return -1;
}

void Animation::finishRun(bool reachedEnd)
{
    const auto keep = shared_from_this();
    end();
    setState(State::Stopped);

    if (m_group == nullptr) {
        m_animator->remove(*this);
    }

    if (reachedEnd) {
        finished.emit();
    }

    stopped.emit();
}

void Animation::setState(State state)
{
    if (m_state == state) {
        return;
    }

    m_state = state;

    if (onStateChanged) {
        onStateChanged();
    }
}

void Animation::catchUp()
{
    if (m_group != nullptr || m_state != State::Running || !m_lastTime) {
        return;
    }

    const double now = m_animator->now();
    const double delta = now - *m_lastTime;

    if (delta <= 0 || waiting() || !m_animator->enabled()) {
        return;
    }

    m_lastTime = now;

    if (advance(delta) >= 0) {
        finishRun(true);
    }
}

bool Animation::waiting() const
{
    if (m_owned) {
        const auto owner = m_owner.lock();

        if (owner == nullptr || m_animator->isSuspended(*owner)) {
            return true;
        }
    }

    return suspendedState().value_or(false);
}

// PropertyAnimation.

PropertyAnimation::~PropertyAnimation()
{
    if (m_onRenderThread && m_target.alive() && m_target.item != nullptr && m_target.channel) {
        m_target.item->clearChannelAnimation(*m_target.channel);
    }
}

void PropertyAnimation::setTarget(AnimationTarget target)
{
    if (running()) {
        // What the old one was given back.
        leaveRenderThread();
        end();
        m_target = std::move(target);
        begin();
        return;
    }

    m_target = std::move(target);
}

void PropertyAnimation::retarget(const AnimationValue& to)
{
    if (state() != State::Running) {
        if (running()) {
            stop();
        }

        m_from.reset();
        m_to = to;
        start();
        return;
    }

    catchUp();

    if (state() != State::Running) {
        m_from.reset();
        m_to = to;
        start();
        return;
    }

    // From where it is, with the velocity it has (a spring).
    AnimationValue current = valueAt(m_elapsed);
    double velocity = 0;

    if (m_motion.kind == Motion::Kind::Spring && std::holds_alternative<double>(m_to)) {
        velocity = springAt(m_motion.asSpring(), m_springStart, m_elapsed).velocity;
    }

    m_start = current;
    m_to = to;
    m_elapsed = 0;
    m_springStart = {0, 0};
    m_springScale = 1;

    if (const auto* start = std::get_if<double>(&m_start)) {
        if (const auto* end = std::get_if<double>(&m_to)) {
            m_springStart = {*start - *end, velocity};
            m_springScale = std::max(std::abs(*start - *end), 1e-6);
        }
    }
    else {
        m_springStart = {-1, 0};
    }
}

void PropertyAnimation::begin()
{
    m_elapsed = 0;

    if (!m_target.alive()) {
        return;
    }

    m_start = m_from ? *m_from : m_target.read();

    if (m_target.item != nullptr && m_target.key != nullptr && m_announced == nullptr) {
        m_announced = m_target.item;
        m_target.item->animationStarted(*m_target.key);
    }
}

void PropertyAnimation::beginLoop()
{
    m_elapsed = 0;
    m_springScale = 1;
    const auto* start = std::get_if<double>(&m_start);
    const auto* end = std::get_if<double>(&m_to);

    if (start != nullptr && end != nullptr) {
        m_springStart = {*start - *end, 0};
        m_springScale = std::max(std::abs(*start - *end), 1e-6);
    }
    else {
        // A color: the spring moves the progress from 0 to 1.
        m_springStart = {-1, 0};
    }
}

AnimationValue PropertyAnimation::valueAt(double elapsed) const
{
    if (m_motion.kind == Motion::Kind::Spring) {
        const SpringState state = springAt(m_motion.asSpring(), m_springStart, elapsed);

        if (const auto* end = std::get_if<double>(&m_to); end != nullptr && std::holds_alternative<double>(m_start)) {
            return *end + state.displacement;
        }

        return interpolate(m_start, m_to, 1 + state.displacement);
    }

    if (!(m_motion.duration > 0) || elapsed >= m_motion.duration) {
        return m_to;
    }

    return interpolate(m_start, m_to, double(m_motion.easing(float(elapsed / m_motion.duration))));
}

double PropertyAnimation::stepLoop(double delta)
{
    m_elapsed += delta;

    if (!m_target.alive()) {
        // Its object is gone: it does nothing (one that loops forever waits to be stopped).
        return loops() == Forever ? -1 : delta;
    }

    if (m_motion.kind == Motion::Kind::Spring) {
        const SpringState state = springAt(m_motion.asSpring(), m_springStart, m_elapsed);

        if (springSettled(state, m_springScale)) {
            write(m_to);
            return 0;
        }

        write(valueAt(m_elapsed));
        return -1;
    }

    const double duration = std::max(m_motion.duration, 0.0);

    if (m_elapsed >= duration) {
        // The render thread draws the ends of the loops itself.
        if (!m_onRenderThread || lastLoop()) {
            write(m_to);
        }

        return m_elapsed - duration;
    }

    if (!m_onRenderThread) {
        write(valueAt(m_elapsed));
    }

    return -1;
}

void PropertyAnimation::endLoop()
{
    m_elapsed = m_motion.kind == Motion::Kind::Eased ? m_motion.duration : m_elapsed;

    if (m_target.alive()) {
        write(m_to);
    }
}

void PropertyAnimation::halt()
{
    if (m_onRenderThread) {
        // The VM thread did not write while the render thread drew: the value of now.
        leaveRenderThread();

        if (m_target.alive()) {
            write(valueAt(m_elapsed));
        }
    }
}

void PropertyAnimation::end()
{
    leaveRenderThread();

    if (m_announced != nullptr) {
        if (m_target.alive() && m_target.item == m_announced) {
            m_announced->animationEnded(*m_target.key);
        }

        m_announced = nullptr;
    }
}

void PropertyAnimation::forget()
{
    end();
}

void PropertyAnimation::schedule(AnimationSchedule& schedule, double now) const
{
    if (state() != State::Running || !m_target.alive()) {
        return;
    }

    if (!m_onRenderThread) {
        schedule.frames = true;
        return;
    }

    if (loops() == Forever) {
        return;
    }

    const double duration = std::max(m_motion.duration, 0.0);
    const double done = currentLoop() * duration + m_elapsed;
    schedule.wakeAt(now + std::max(loops() * duration - done, 0.0));
}

bool PropertyAnimation::renderable() const
{
    if (!animator().renderThread() || m_motion.kind != Motion::Kind::Eased || !(m_motion.duration > 0) ||
        !m_target.channel || m_target.item == nullptr || !m_target.alive() || m_target.item->scene() == nullptr) {
        return false;
    }

    if (!std::holds_alternative<double>(m_start) || !std::holds_alternative<double>(m_to)) {
        return false;
    }

    return !animator().observed(m_target);
}

ChannelAnimation PropertyAnimation::channelAnimation(double now) const
{
    ChannelAnimation channel;
    channel.channel = *m_target.channel;
    channel.from = float(std::get<double>(m_start));
    channel.to = float(std::get<double>(m_to));
    channel.easing = m_motion.easing;
    channel.duration = m_motion.duration;
    channel.loops = loops();
    channel.start = now - (currentLoop() * m_motion.duration + m_elapsed);
    return channel;
}

void PropertyAnimation::place(double now)
{
    if (state() != State::Running) {
        return;
    }

    if (renderable()) {
        ChannelAnimation channel = channelAnimation(now);

        // The same start, rounded differently, is not a change (it would ask for a frame).
        for (const ChannelAnimation& sent : m_target.item->channelAnimations()) {
            if (sent.channel == channel.channel && std::abs(sent.start - channel.start) < SameTime) {
                channel.start = sent.start;
            }
        }

        m_target.item->setChannelAnimation(channel);
        m_onRenderThread = true;
    }
    else if (m_onRenderThread) {
        leaveRenderThread();

        if (m_target.alive()) {
            write(valueAt(m_elapsed));
        }
    }
}

void PropertyAnimation::leaveRenderThread()
{
    if (!m_onRenderThread) {
        return;
    }

    m_onRenderThread = false;

    if (m_target.alive() && m_target.item != nullptr && m_target.channel) {
        m_target.item->clearChannelAnimation(*m_target.channel);
    }
}

std::optional<bool> PropertyAnimation::suspendedState() const
{
    if (m_target.item == nullptr || !m_target.alive()) {
        return std::nullopt;
    }

    return animator().isSuspended(*m_target.item);
}

void PropertyAnimation::write(const AnimationValue& value)
{
    animator().write(m_target, value);
}

// PauseAnimation.

double PauseAnimation::stepLoop(double delta)
{
    m_elapsed += delta;
    return m_elapsed >= m_duration ? m_elapsed - m_duration : -1;
}

void PauseAnimation::schedule(AnimationSchedule& schedule, double now) const
{
    if (state() != State::Running || loops() == Forever) {
        return;
    }

    const double following = double(std::max(loops() - currentLoop() - 1, 0)) * m_duration;
    schedule.wakeAt(now + std::max(m_duration - m_elapsed, 0.0) + following);
}

// GroupAnimation.

GroupAnimation::~GroupAnimation()
{
    for (const auto& animation : m_animations) {
        animation->m_group = nullptr;
    }
}

bool GroupAnimation::add(const std::shared_ptr<Animation>& animation)
{
    if (animation == nullptr || animation.get() == this || animation->m_group != nullptr || animation->running() ||
        running()) {
        return false;
    }

    // Not one of the groups this one is in.
    for (const GroupAnimation* group = m_group; group != nullptr; group = group->m_group) {
        if (group == animation.get()) {
            return false;
        }
    }

    animation->m_group = this;
    m_animations.push_back(animation);
    return true;
}

void GroupAnimation::remove(Animation& animation)
{
    if (running() || animation.m_group != this) {
        return;
    }

    animation.m_group = nullptr;
    std::erase_if(m_animations, [&](const std::shared_ptr<Animation>& part) { return part.get() == &animation; });
}

void GroupAnimation::clear()
{
    if (running()) {
        return;
    }

    for (const auto& animation : m_animations) {
        animation->m_group = nullptr;
    }

    m_animations.clear();
}

void GroupAnimation::halt()
{
    for (const auto& animation : m_animations) {
        if (animation->state() == State::Running) {
            animation->halt();
        }
    }
}

void GroupAnimation::end()
{
    stopParts();
}

void GroupAnimation::forget()
{
    for (const auto& animation : m_animations) {
        if (animation->running()) {
            animation->forget();
            animation->m_state = State::Stopped;
        }
    }
}

void GroupAnimation::stopParts()
{
    for (const auto& animation : m_animations) {
        if (animation->running()) {
            animation->halt();
            animation->finishRun(false);
        }
    }
}

bool GroupAnimation::loopEndless() const
{
    return std::any_of(m_animations.begin(), m_animations.end(), [](const auto& part) { return part->endless(); });
}

void GroupAnimation::place(double now)
{
    for (const auto& animation : m_animations) {
        if (animation->state() == State::Running) {
            animation->place(now);
        }
    }
}

std::optional<bool> GroupAnimation::suspendedState() const
{
    std::optional<bool> state;

    for (const auto& animation : m_animations) {
        if (const auto part = animation->suspendedState()) {
            if (!*part) {
                return false;
            }

            state = true;
        }
    }

    return state;
}

// SequentialAnimation.

void SequentialAnimation::beginLoop()
{
    stopParts();
    m_index = 0;

    if (!m_animations.empty()) {
        m_animations.front()->beginRun();
    }
}

double SequentialAnimation::stepLoop(double delta)
{
    while (m_index < m_animations.size()) {
        Animation& part = *m_animations[m_index];

        if (part.state() == State::Stopped) {
            part.beginRun();
        }

        const double left = part.advance(delta);

        if (left < 0) {
            return -1;
        }

        part.finishRun(true);
        ++m_index;

        if (m_index < m_animations.size()) {
            m_animations[m_index]->beginRun();
        }

        delta = left;
    }

    return delta;
}

void SequentialAnimation::endLoop()
{
    for (; m_index < m_animations.size(); ++m_index) {
        Animation& part = *m_animations[m_index];

        if (part.state() == State::Stopped) {
            part.beginRun();
        }

        part.endLoop();
        part.finishRun(true);
    }
}

void SequentialAnimation::schedule(AnimationSchedule& schedule, double now) const
{
    if (m_index < m_animations.size()) {
        m_animations[m_index]->schedule(schedule, now);
    }
}

// ParallelAnimation.

void ParallelAnimation::beginLoop()
{
    stopParts();

    for (const auto& animation : m_animations) {
        animation->beginRun();
    }
}

double ParallelAnimation::stepLoop(double delta)
{
    bool going = false;
    double left = delta;
    bool ended = false;

    for (const auto& animation : m_animations) {
        if (animation->state() == State::Stopped) {
            continue;
        }

        const double partLeft = animation->advance(delta);

        if (partLeft < 0) {
            going = true;
            continue;
        }

        animation->finishRun(true);
        left = ended ? std::min(left, partLeft) : partLeft;
        ended = true;
    }

    return going ? -1 : left;
}

void ParallelAnimation::endLoop()
{
    for (const auto& animation : m_animations) {
        if (animation->state() != State::Stopped) {
            animation->endLoop();
            animation->finishRun(true);
        }
    }
}

void ParallelAnimation::schedule(AnimationSchedule& schedule, double now) const
{
    for (const auto& animation : m_animations) {
        animation->schedule(schedule, now);
    }
}

// Behavior.

Behavior::Behavior(Animator& animator, AnimationTarget target, std::optional<Motion> motion)
    : m_animator(animator)
    , m_target(std::move(target))
    , m_motion(motion)
    , m_madeAt(animator.framesEnded())
{
}

Behavior::~Behavior()
{
    if (m_animation) {
        m_animation->onStateChanged = nullptr;
        m_animation->stop();
    }
}

void Behavior::setMotion(std::optional<Motion> motion)
{
    m_motion = motion;

    if (!m_motion && animating()) {
        m_animation->complete();
    }
}

bool Behavior::animating() const
{
    return m_animation && m_animation->running();
}

void Behavior::stop()
{
    if (animating()) {
        m_animation->stop();
    }
}

bool Behavior::write(const AnimationValue& value)
{
    const bool animates = m_motion && m_animator.enabled() && (m_armed || m_animator.framesEnded() > m_madeAt) &&
                          m_target.alive() &&
                          (m_target.item == nullptr || (m_target.item->scene() != nullptr && m_target.item->isShown()));
    if (!animates) {
        if (animating()) {
            m_animation->stop();
        }

        return false;
    }

    if (animating()) {
        if (m_animation->to() == value) {
            return true;
        }

        m_animation->setMotion(*m_motion);
        m_animation->retarget(value);
        return true;
    }

    if (m_target.read() == value) {
        return false;
    }

    if (!m_animation) {
        m_animation = std::make_shared<PropertyAnimation>(m_animator);
        m_animation->setTarget(m_target);
    }

    m_animation->setMotion(*m_motion);
    m_animation->setFrom(std::nullopt);
    m_animation->setTo(value);
    m_animation->start();
    return true;
}

// Animator.

Animator::~Animator()
{
    // The animations may outlive it (held by the objects of a program that goes after it): they stop, silently. See
    // also Animation::leftAlone().
    for (const auto& animation : m_running) {
        animation->m_state = Animation::State::Stopped;
    }
}

void Animator::add(Animation& animation)
{
    const auto found = std::find_if(
        m_running.begin(), m_running.end(), [&](const auto& running) { return running.get() == &animation; });
    if (found == m_running.end()) {
        m_running.push_back(animation.shared_from_this());
    }

    if (m_onScheduled) {
        m_onScheduled();
    }
}

void Animator::remove(Animation& animation)
{
    std::erase_if(m_running, [&](const auto& running) { return running.get() == &animation; });
}

void Animator::later(std::function<void()> function)
{
    m_later.push_back(std::move(function));

    if (m_onScheduled) {
        m_onScheduled();
    }
}

void Animator::advance(double seconds)
{
    m_time = seconds;

    if (!m_later.empty()) {
        const auto functions = std::exchange(m_later, {});

        for (const auto& function : functions) {
            function();
        }
    }

    if (m_running.empty()) {
        return;
    }

    const bool enabled = this->enabled();
    m_stepping.assign(m_running.begin(), m_running.end());

    for (const auto& running : m_stepping) {
        Animation& animation = *running;

        if (animation.m_state != Animation::State::Running || animation.m_group != nullptr) {
            continue;
        }

        const double delta = animation.m_lastTime ? std::max(seconds - *animation.m_lastTime, 0.0) : 0.0;
        animation.m_lastTime = seconds;

        if (animation.waiting()) {
            continue;
        }

        if (!enabled) {
            // One that loops forever stays where it is.
            if (!animation.endless()) {
                animation.complete();
            }

            continue;
        }

        if (animation.advance(delta) >= 0) {
            animation.finishRun(true);
            continue;
        }

        animation.place(seconds);
    }

    m_stepping.clear();
}

AnimationSchedule Animator::schedule() const
{
    AnimationSchedule schedule;
    schedule.frames = !m_later.empty();

    for (const auto& running : m_running) {
        const Animation& animation = *running;

        if (animation.m_state != Animation::State::Running || animation.m_group != nullptr || animation.waiting()) {
            continue;
        }

        if (!enabled()) {
            schedule.frames = schedule.frames || !animation.endless();
            continue;
        }

        if (!animation.m_lastTime) {
            // It starts at the next frame.
            schedule.frames = true;
            continue;
        }

        animation.schedule(schedule, *animation.m_lastTime);
    }

    return schedule;
}

bool Animator::hasEnding() const
{
    return !m_later.empty() || std::any_of(m_running.begin(), m_running.end(), [](const auto& animation) {
        return animation->m_state == Animation::State::Running && animation->m_group == nullptr &&
               !animation->endless() && !animation->waiting();
    });
}

void Animator::write(const AnimationTarget& target, const AnimationValue& value) const
{
    if (!target.alive() || !target.write) {
        return;
    }

    if (m_graph != nullptr) {
        m_graph->keepingBindings([&] { target.write(value); });
    }
    else {
        target.write(value);
    }
}

bool Animator::observed(const AnimationTarget& target) const
{
    return m_graph != nullptr && target.owner != nullptr && target.key != nullptr &&
           m_graph->hasObservers(*target.owner, *target.key);
}

} // namespace ikizama::gui
