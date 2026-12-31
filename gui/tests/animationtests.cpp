// U15: the animations without the scripts, at virtual time (docs/animations.md): the curves and the springs, a property
// animation at its middle and its end, loops, start between frames, stop, pause and resume, complete, the groups, the
// behaviors, the bindings kept, the animations off (reduced motion), the hidden windows, and the ones run by the render
// thread (the channel of the node, the frames not asked, the wake at the end, back on the VM thread when observed); the
// render thread's side: the values of a node at a time.
#include "items/item.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "reactive/animation.h"
#include "reactive/graph.h"
#include "reactive/property.h"
#include "render/colormath.h"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

// A number to animate, with the writes counted.
struct Value
{
    double value = 0;
    int writes = 0;
    std::shared_ptr<int> life = std::make_shared<int>(0);

    [[nodiscard]] AnimationTarget target()
    {
        AnimationTarget target;
        target.read = [this] {
            return AnimationValue(value);
        };
        target.write = [this](const AnimationValue& v) {
            value = std::get<double>(v);
            ++writes;
        };
        target.life = life;
        return target;
    }
};

std::shared_ptr<PropertyAnimation> linear(Animator& animator, Value& value, double from, double to, double seconds)
{
    auto animation = std::make_shared<PropertyAnimation>(animator);
    animation->setTarget(value.target());
    animation->setFrom(from);
    animation->setTo(to);
    animation->setMotion(Motion::eased(seconds, Ease::Linear));
    return animation;
}

// The events of an animation, in order.
struct Events
{
    explicit Events(Animation& animation)
    {
        animation.started.connect([this] { list.push_back("started"); });
        animation.finished.connect([this] { list.push_back("finished"); });
        animation.stopped.connect([this] { list.push_back("stopped"); });
    }
    std::vector<std::string> list;
};

// The opacity of an item as a target.
AnimationTarget opacityOf(Item& item)
{
    AnimationTarget target;
    target.read = [&item] {
        return AnimationValue(double(item.opacity()));
    };
    target.write = [&item](const AnimationValue& v) {
        item.setOpacity(float(std::get<double>(v)));
    };
    target.owner = &item;
    target.key = &ItemProperties::opacity;
    target.item = &item;
    target.channel = NodeChannel::Opacity;
    target.life = item.shared_from_this();
    return target;
}

} // namespace

TEST(AnimationTests, Curves)
{
    for (const auto name : easingNames()) {
        const auto easing = parseEasing(name);
        ASSERT_TRUE(easing) << name;
        EXPECT_EQ(easingName(*easing), name);
        EXPECT_FLOAT_EQ((*easing)(0), 0);
        EXPECT_FLOAT_EQ((*easing)(1), 1);
    }

    EXPECT_FLOAT_EQ((*parseEasing("linear"))(0.25f), 0.25f);
    EXPECT_GT((*parseEasing("out-cubic"))(0.5f), 0.5f);
    EXPECT_LT((*parseEasing("in-cubic"))(0.5f), 0.5f);
    const auto bezier = parseEasing("cubic-bezier(0.2, 0, 0, 1)");
    ASSERT_TRUE(bezier);
    EXPECT_EQ(easingName(*bezier), "cubic-bezier(0.2, 0, 0, 1)");
    EXPECT_GT((*bezier)(0.5f), 0.8f);
    // CSS's keyword is a Bézier, named back.
    EXPECT_EQ(easingName(*parseEasing("ease-in-out")), "ease-in-out");
    EXPECT_FALSE(parseEasing("out-cubik"));
    EXPECT_FALSE(parseEasing("cubic-bezier(1.5, 0, 0, 1)"));
    EXPECT_FALSE(parseEasing("cubic-bezier(0, 0, 1)"));
}

TEST(AnimationTests, Springs)
{
    // Without bounce it never overshoots; with one it does; both come to rest near the target.
    for (const double bounce : {0.0, 0.4, -0.5}) {
        const Spring spring{0.5, bounce};
        double lowest = 0;
        SpringState state;

        for (int frame = 1; frame <= 180; ++frame) {
            state = springAt(spring, {-100, 0}, frame / 60.0);
            lowest = std::max(lowest, state.displacement);
        }

        EXPECT_TRUE(springSettled(state, 100)) << bounce;

        if (bounce > 0) {
            EXPECT_GT(lowest, 1) << bounce;
        }
        else {
            EXPECT_LE(lowest, 1e-9) << bounce;
        }
    }

    // The state is exact at any time: two half steps are one step.
    const Spring spring{0.4, 0.3};
    const SpringState half = springAt(spring, {-1, 2}, 0.1);
    const SpringState twice = springAt(spring, half, 0.1);
    const SpringState once = springAt(spring, {-1, 2}, 0.2);
    EXPECT_NEAR(twice.displacement, once.displacement, 1e-9);
    EXPECT_NEAR(twice.velocity, once.velocity, 1e-9);
}

TEST(AnimationTests, PropertyAnimationAtItsMiddleAndEnd)
{
    Animator animator;
    Value value;
    auto animation = linear(animator, value, 10, 20, 1);
    Events events(*animation);
    animator.advance(5);
    EXPECT_TRUE(animation->start());
    EXPECT_TRUE(animation->running());
    // The first frame after the start is its first.
    EXPECT_TRUE(animator.schedule().frames);
    animator.advance(5.1);
    EXPECT_DOUBLE_EQ(value.value, 10);
    animator.advance(5.6);
    EXPECT_NEAR(value.value, 15, 1e-5);
    animator.advance(6.0);
    EXPECT_NEAR(value.value, 19, 1e-5);
    animator.advance(6.2);
    EXPECT_DOUBLE_EQ(value.value, 20);
    EXPECT_FALSE(animation->running());
    EXPECT_FALSE(animator.active());
    EXPECT_EQ(events.list, (std::vector<std::string>{"started", "finished", "stopped"}));
    // Nothing more after the end.
    const int writes = value.writes;
    animator.advance(7);
    EXPECT_EQ(value.writes, writes);

    // Without a start value, the one of the property when it starts.
    value.value = 0;
    animation->setFrom(std::nullopt);
    animation->start();
    value.value = 4;
    animator.advance(8);
    EXPECT_DOUBLE_EQ(value.value, 0);
    animator.advance(8.5);
    EXPECT_NEAR(value.value, 10, 1e-5);
}

TEST(AnimationTests, Loops)
{
    Animator animator;
    Value value;
    auto animation = linear(animator, value, 0, 1, 1);
    animation->setLoops(3);
    Events events(*animation);
    animation->start();
    animator.advance(0);
    animator.advance(1.25);
    EXPECT_NEAR(value.value, 0.25, 1e-5);
    EXPECT_EQ(animation->currentLoop(), 1);
    // A frame over two loops.
    animator.advance(2.5);
    EXPECT_NEAR(value.value, 0.5, 1e-5);
    EXPECT_EQ(animation->currentLoop(), 2);
    animator.advance(3.5);
    EXPECT_DOUBLE_EQ(value.value, 1);
    EXPECT_FALSE(animation->running());
    EXPECT_EQ(events.list, (std::vector<std::string>{"started", "finished", "stopped"}));

    // Forever: until stopped, never ending.
    animation->setLoops(Animation::Forever);
    EXPECT_TRUE(animation->endless());
    animation->start();
    animator.advance(10);
    animator.advance(110.75);
    EXPECT_NEAR(value.value, 0.75, 1e-6);
    EXPECT_TRUE(animation->running());
    EXPECT_FALSE(animator.hasEnding());
    animation->stop();
    EXPECT_NEAR(value.value, 0.75, 1e-6);
    EXPECT_FALSE(animation->running());
}

TEST(AnimationTests, StopPauseResumeComplete)
{
    Animator animator;
    double now = 0;
    animator.setClock([&now] { return now; });
    Value value;
    auto animation = linear(animator, value, 0, 100, 1);
    Events events(*animation);
    animation->start();
    animator.advance(0);
    animator.advance(0.25);
    EXPECT_NEAR(value.value, 25, 1e-5);
    // Paused between two frames: at the value of then; the time paused does not count.
    now = 0.3;
    animation->pause();
    EXPECT_NEAR(value.value, 30, 1e-5);
    EXPECT_TRUE(animation->paused());
    EXPECT_TRUE(animation->running());
    animator.advance(5);
    EXPECT_NEAR(value.value, 30, 1e-5);
    now = 5;
    animation->resume();
    animator.advance(5.1);
    EXPECT_NEAR(value.value, 30, 1e-5);
    animator.advance(5.2);
    EXPECT_NEAR(value.value, 40, 1e-5);
    // Stopped: where it is, stopped but not finished.
    now = 5.25;
    animation->stop();
    EXPECT_NEAR(value.value, 45, 1e-5);
    EXPECT_EQ(events.list, (std::vector<std::string>{"started", "stopped"}));
    // Completed: at its end, finished.
    events.list.clear();
    animation->start();
    animation->complete();
    EXPECT_DOUBLE_EQ(value.value, 100);
    EXPECT_EQ(events.list, (std::vector<std::string>{"started", "finished", "stopped"}));
    // restart() runs it again from the start.
    animation->setLoops(Animation::Forever);
    animation->start();
    animator.advance(6);
    animator.advance(6.5);
    animation->restart();
    animator.advance(6.6);
    EXPECT_DOUBLE_EQ(value.value, 0);
    animation->stop();
}

TEST(AnimationTests, Groups)
{
    Animator animator;
    Value a;
    Value b;
    auto first = linear(animator, a, 0, 10, 1);
    auto pause = std::make_shared<PauseAnimation>(animator);
    pause->setDuration(0.5);
    auto second = linear(animator, b, 0, 10, 1);
    auto sequence = std::make_shared<SequentialAnimation>(animator);
    EXPECT_TRUE(sequence->add(first));
    EXPECT_TRUE(sequence->add(pause));
    EXPECT_TRUE(sequence->add(second));
    // A part is in one group, and is run by it.
    auto other = std::make_shared<ParallelAnimation>(animator);
    EXPECT_FALSE(other->add(first));
    EXPECT_FALSE(first->start());
    EXPECT_FALSE(sequence->add(sequence));

    Events events(*sequence);
    Events firstEvents(*first);
    sequence->start();
    animator.advance(0);
    animator.advance(0.5);
    EXPECT_NEAR(a.value, 5, 1e-5);
    EXPECT_DOUBLE_EQ(b.value, 0);
    // The pause waits: no frames, a wake at its end.
    animator.advance(1.2);
    EXPECT_DOUBLE_EQ(a.value, 10);
    const AnimationSchedule waiting = animator.schedule();
    EXPECT_FALSE(waiting.frames);
    EXPECT_NEAR(waiting.wake, 1.5, 1e-9);
    // A frame over the end of the pause: the second part has its time.
    animator.advance(1.75);
    EXPECT_NEAR(b.value, 2.5, 1e-5);
    animator.advance(3);
    EXPECT_DOUBLE_EQ(b.value, 10);
    EXPECT_FALSE(sequence->running());
    EXPECT_EQ(events.list, (std::vector<std::string>{"started", "finished", "stopped"}));
    EXPECT_EQ(firstEvents.list, (std::vector<std::string>{"started", "finished", "stopped"}));

    // Together: it ends with the longest.
    auto together = std::make_shared<ParallelAnimation>(animator);
    Value c;
    Value d;
    together->add(linear(animator, c, 0, 1, 1));
    together->add(linear(animator, d, 0, 1, 2));
    together->start();
    animator.advance(10);
    animator.advance(11.5);
    EXPECT_DOUBLE_EQ(c.value, 1);
    EXPECT_NEAR(d.value, 0.75, 1e-5);
    EXPECT_TRUE(together->running());
    animator.advance(12);
    EXPECT_FALSE(together->running());

    // A group that loops forever; stopped, its parts stop where they are.
    sequence->setLoops(Animation::Forever);
    sequence->start();
    animator.advance(20);
    animator.advance(20.5);
    EXPECT_TRUE(first->running());
    sequence->stop();
    EXPECT_FALSE(first->running());
    EXPECT_NEAR(a.value, 5, 1e-5);
    // Completed: every part at its end.
    sequence->start();
    animator.advance(21);
    sequence->complete();
    EXPECT_DOUBLE_EQ(a.value, 10);
    EXPECT_DOUBLE_EQ(b.value, 10);
}

TEST(AnimationTests, SpringAnimation)
{
    Animator animator;
    Value value;
    auto animation = std::make_shared<PropertyAnimation>(animator);
    animation->setTarget(value.target());
    animation->setFrom(0.0);
    animation->setTo(100.0);
    animation->setMotion(Motion::spring({0.4, 0}));
    animation->start();
    double time = 0;
    animator.advance(time);
    double previous = 0;

    while (animation->running() && time < 5) {
        time += 1.0 / 60;
        animator.advance(time);
        // Without bounce: never back, never beyond.
        EXPECT_GE(value.value, previous - 1e-9);
        EXPECT_LE(value.value, 100 + 1e-9);
        previous = value.value;
    }

    EXPECT_FALSE(animation->running());
    EXPECT_DOUBLE_EQ(value.value, 100);
    EXPECT_LT(time, 1.5);

    // Moved while it runs: from where it is, with its velocity (no jump, no stop).
    animation->setFrom(std::nullopt);
    animation->setTo(0.0);
    animation->start();
    animator.advance(10);
    animator.advance(10.1);
    const double before = value.value;
    animation->retarget(50.0);
    animator.advance(10.1 + 1.0 / 60);
    EXPECT_LT(value.value, before);
    EXPECT_GT(value.value, before - 15);
}

TEST(AnimationTests, Colors)
{
    Animator animator;
    Color color{1, 0, 0, 1};
    auto life = std::make_shared<int>();
    AnimationTarget target;
    target.read = [&] {
        return AnimationValue(color);
    };
    target.write = [&](const AnimationValue& v) {
        color = std::get<Color>(v);
    };
    target.life = life;
    auto animation = std::make_shared<PropertyAnimation>(animator);
    animation->setTarget(target);
    animation->setTo(Color{0, 0, 1, 1});
    animation->setMotion(Motion::eased(1, Ease::Linear));
    animation->start();
    animator.advance(0);
    animator.advance(0.5);
    // Mixed in OKLab.
    EXPECT_EQ(color, mixColors({1, 0, 0, 1}, {0, 0, 1, 1}, 0.5));
    animator.advance(1);
    EXPECT_EQ(color, (Color{0, 0, 1, 1}));
}

TEST(AnimationTests, WritesKeepTheBindings)
{
    ReactiveGraph graph;
    Animator animator;
    animator.setGraph(&graph);
    Property<double> width(0);
    Property<double> source(5);
    graph.bind(width, [&] { return graph.read(source) * 2; });
    EXPECT_DOUBLE_EQ(width.get(), 10);
    auto life = std::make_shared<int>();
    AnimationTarget target;
    target.read = [&] {
        return AnimationValue(width.get());
    };
    target.write = [&](const AnimationValue& v) {
        width.set(std::get<double>(v));
    };
    target.life = life;
    auto animation = std::make_shared<PropertyAnimation>(animator);
    animation->setTarget(target);
    animation->setTo(0.0);
    animation->setMotion(Motion::eased(1, Ease::Linear));
    animation->start();
    animator.advance(0);
    animator.advance(0.5);
    EXPECT_DOUBLE_EQ(width.get(), 5);
    EXPECT_TRUE(width.hasBinding());
    // The binding writes again when what it reads changes.
    animation->stop();
    source.set(7);
    EXPECT_DOUBLE_EQ(width.get(), 14);
}

TEST(AnimationTests, Behaviors)
{
    Animator animator;
    Value value;
    Behavior behavior(animator, value.target(), Motion::eased(1, Ease::Linear));
    // Not before the end of the first frame after it was made: the first values are written at once.
    EXPECT_FALSE(behavior.write(5.0));
    animator.endFrame();
    EXPECT_TRUE(behavior.write(10.0));
    EXPECT_TRUE(behavior.animating());
    animator.advance(0);
    animator.advance(0.5);
    EXPECT_NEAR(value.value, 5, 1e-5);
    // The same end changes nothing; a new end goes on from where it is.
    EXPECT_TRUE(behavior.write(10.0));
    EXPECT_TRUE(behavior.write(0.0));
    animator.advance(0.75);
    EXPECT_NEAR(value.value, 3.75, 1e-5);
    animator.advance(2);
    EXPECT_DOUBLE_EQ(value.value, 0);
    EXPECT_FALSE(behavior.animating());
    // The value it has: nothing to animate.
    EXPECT_FALSE(behavior.write(0.0));
    // Without a motion, or with the animations off, the writes are done at once.
    animator.setEnabled(false);
    EXPECT_FALSE(behavior.write(3.0));
    animator.setEnabled(true);
    behavior.setMotion(std::nullopt);
    EXPECT_FALSE(behavior.write(3.0));
}

TEST(AnimationTests, AnimationsOff)
{
    Animator animator;
    animator.setEnabled(false);
    Value value;
    auto animation = linear(animator, value, 0, 10, 1);
    Events events(*animation);
    animation->start();
    animator.advance(0);
    EXPECT_DOUBLE_EQ(value.value, 10);
    EXPECT_EQ(events.list, (std::vector<std::string>{"started", "finished", "stopped"}));
    // One that loops forever stays at its start, without frames.
    Value other;
    auto forever = linear(animator, other, 3, 10, 1);
    forever->setLoops(Animation::Forever);
    forever->start();
    animator.advance(1);
    animator.advance(1.5);
    EXPECT_DOUBLE_EQ(other.value, 0);
    EXPECT_TRUE(forever->running());
    EXPECT_FALSE(animator.schedule().frames);
    forever->stop();
}

// T91: the objects of a program go after the animator of its thread.
TEST(AnimationTests, OutliveTheAnimator)
{
    auto animator = std::make_unique<Animator>();
    Value value;
    const auto running = linear(*animator, value, 0, 1, 1);
    const auto paused = linear(*animator, value, 0, 1, 1);
    const auto stopped = linear(*animator, value, 0, 1, 1);
    running->start();
    paused->start();
    stopped->start();
    animator->advance(0.1);
    paused->pause();
    stopped->pause();
    animator->advance(0.2);
    animator.reset();
    running->abandon();
    paused->abandon();
    stopped->stop();
    EXPECT_EQ(running->state(), Animation::State::Stopped);
    EXPECT_EQ(paused->state(), Animation::State::Stopped);
    EXPECT_EQ(stopped->state(), Animation::State::Stopped);
}

TEST(AnimationTests, HiddenWindowsWait)
{
    Animator animator;
    bool hidden = false;
    animator.setSuspended([&hidden](const Item&) { return hidden; });
    auto item = std::make_shared<Item>();
    auto animation = std::make_shared<PropertyAnimation>(animator);
    animation->setTarget(opacityOf(*item));
    animation->setFrom(0.0);
    animation->setTo(1.0);
    animation->setMotion(Motion::eased(1, Ease::Linear));
    animation->start();
    animator.advance(0);
    animator.advance(0.25);
    EXPECT_FLOAT_EQ(item->opacity(), 0.25f);
    EXPECT_EQ(item->animatedProperties(), std::vector<std::string_view>{"opacity"});
    hidden = true;
    animator.advance(5);
    EXPECT_FLOAT_EQ(item->opacity(), 0.25f);
    EXPECT_FALSE(animator.schedule().frames);
    EXPECT_FALSE(animator.hasEnding());
    hidden = false;
    animator.advance(5.25);
    EXPECT_FLOAT_EQ(item->opacity(), 0.5f);
    animator.advance(6);
    EXPECT_FALSE(animation->running());
    EXPECT_TRUE(item->animatedProperties().empty());
}

TEST(AnimationTests, RenderThread)
{
    ReactiveGraph graph;
    Animator animator;
    animator.setGraph(&graph);
    animator.setRenderThread(true);
    Scene scene;
    scene.setGraph(&graph);
    auto item = std::make_shared<Rectangle>();
    scene.root().appendChild(item);
    SceneDelta delta;
    scene.update(delta);

    auto animation = std::make_shared<PropertyAnimation>(animator);
    animation->setTarget(opacityOf(*item));
    animation->setFrom(1.0);
    animation->setTo(0.0);
    animation->setMotion(Motion::eased(2, Ease::QuadOut));
    animation->start();
    animator.advance(10);
    // Nothing observes the opacity: the node runs it, the VM thread waits for its end without frames.
    EXPECT_TRUE(animation->onRenderThread());
    ASSERT_EQ(item->channelAnimations().size(), 1u);
    const ChannelAnimation channel = item->channelAnimations().front();
    EXPECT_EQ(channel.channel, NodeChannel::Opacity);
    EXPECT_DOUBLE_EQ(channel.start, 10);
    EXPECT_FLOAT_EQ(channel.valueAt(11), 0.25f);
    AnimationSchedule schedule = animator.schedule();
    EXPECT_FALSE(schedule.frames);
    EXPECT_DOUBLE_EQ(schedule.wake, 12);
    delta.clear();
    scene.update(delta);
    ASSERT_EQ(delta.entries().size(), 1u);
    const NodeProperties& sent = delta.properties(delta.entries()[0]);
    ASSERT_NE(sent.animation, nullptr);
    EXPECT_FLOAT_EQ(sent.opacityAt(11), 0.25f);
    // The VM thread does not write while the render thread draws.
    animator.advance(11);
    EXPECT_FLOAT_EQ(item->opacity(), 1);
    delta.clear();
    scene.update(delta);
    EXPECT_TRUE(delta.empty());

    // Observed: back on the VM thread, which writes at each frame.
    Property<double> follower;
    graph.bind(follower, [&] { return double(graph.read(*item, ItemProperties::opacity)); });
    EXPECT_DOUBLE_EQ(follower.get(), 1);
    animator.advance(11);
    EXPECT_FALSE(animation->onRenderThread());
    EXPECT_TRUE(item->channelAnimations().empty());
    EXPECT_FLOAT_EQ(item->opacity(), 0.25f);
    EXPECT_TRUE(animator.schedule().frames);
    graph.unbind(follower);

    // At the end, the value of the end is written.
    animator.advance(11.5);
    EXPECT_TRUE(animation->onRenderThread());
    animator.advance(12);
    EXPECT_FALSE(animation->running());
    EXPECT_FLOAT_EQ(item->opacity(), 0);
    EXPECT_TRUE(item->channelAnimations().empty());

    // The parts of the transform come with the origin, also while the item is neither scaled nor rotated (a rotation
    // of the render thread turns around its center).
    item->setSize({40, 20});
    EXPECT_EQ(item->transformParts().origin, (Point{20, 10}));

    // Forever on the render thread: no frames, no wake.
    animation->setLoops(Animation::Forever);
    animation->start();
    animator.advance(20);
    schedule = animator.schedule();
    EXPECT_FALSE(schedule.frames);
    EXPECT_TRUE(std::isinf(schedule.wake));
    // Stopped: the value of now written, the node without it.
    animator.setClock([] { return 20.5; });
    animation->stop();
    // Out-quad at a quarter of the time: 1 - 0.75² of the way.
    EXPECT_NEAR(item->opacity(), 1 - (1 - 0.75 * 0.75), 1e-6);
    EXPECT_TRUE(item->channelAnimations().empty());

    // A spring stays on the VM thread.
    animation->setLoops(1);
    animation->setMotion(Motion::spring({0.3, 0}));
    animation->start();
    animator.advance(30);
    EXPECT_FALSE(animation->onRenderThread());
    animation->stop();
}

TEST(AnimationTests, NodesAnimatedByTheRenderThread)
{
    ChannelAnimation fade{NodeChannel::Opacity, 1, 0, Ease::Linear, 2, 1, 2};
    EXPECT_FLOAT_EQ(fade.valueAt(1), 1);
    EXPECT_FLOAT_EQ(fade.valueAt(2.5), 0.5f);
    // Its second loop, then its end.
    EXPECT_FLOAT_EQ(fade.valueAt(3.5), 0.5f);
    EXPECT_FLOAT_EQ(fade.valueAt(9), 0);
    EXPECT_FALSE(fade.endedAt(3.9));
    EXPECT_TRUE(fade.endedAt(4));

    auto animation = std::make_shared<NodeAnimation>();
    animation->parts = {10, 20, 1, 0, {5, 5}};
    animation->channels.push_back(fade);
    animation->channels.push_back({NodeChannel::Rotation, 0, 90, Ease::Linear, 0, 1, -1});
    NodeProperties properties;
    properties.animation = animation;
    EXPECT_FLOAT_EQ(properties.opacityAt(2.5), 0.5f);
    TransformParts turned = animation->parts;
    turned.rotation = 45;
    EXPECT_EQ(properties.transformAt(0.5), turned.transform());

    SceneDelta delta;
    delta.setRoot(1);
    delta.setProperties(1, properties);
    delta.paint(1).drawBox({{0, 0, 10, 10}, {}, {1, 0, 0, 1}});
    SceneGraph graph;
    graph.apply(delta);
    EXPECT_TRUE(graph.hasAnimations());
    EXPECT_TRUE(graph.animatingAt(100));
    RenderList list;
    graph.render(list, 2.5);
    ASSERT_EQ(list.boxes().size(), 1u);
    EXPECT_FLOAT_EQ(list.boxes()[0].fill.alpha, 0.5f);
    EXPECT_EQ(list.transforms()[list.commands()[0].transform], turned.transform());

    // Without its animation, the node is as it is.
    SceneDelta change;
    change.setProperties(1, {});
    graph.apply(change);
    EXPECT_FALSE(graph.hasAnimations());
    EXPECT_FALSE(graph.animatingAt(0));
}

} // namespace ikizama::gui::tests
