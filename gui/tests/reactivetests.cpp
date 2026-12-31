// U13: the reactive core without the scripts: properties, bindings (lazy, glitch-free, evaluated once), dynamic and
// given dependencies, loops, broken bindings, effects and batches, the lifetimes of the nodes, the memory of a write,
// and the properties of the items. ReactiveTests.Benchmark (IKIZAMA_GUI_BENCHMARK=1) measures a write with N
// dependents.
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "reactive/property.h"
#include "textfonts.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::tests {

namespace {

// The errors of a graph.
struct Errors
{
    explicit Errors(ReactiveGraph& graph)
    {
        graph.setOnError([this](const ReactiveError& error) { list.push_back(error); });
    }
    std::vector<ReactiveError> list;
};

} // namespace

TEST(ReactiveTests, PropertyWithoutGraph)
{
    Property<int> count(3);
    EXPECT_EQ(count.get(), 3);
    count.set(4);
    EXPECT_EQ(count.get(), 4);
    EXPECT_FALSE(count.isObserved());
    EXPECT_FALSE(count.hasBinding());

    // Read outside a binding, a property gets no node.
    ReactiveGraph graph;
    EXPECT_EQ(graph.read(count), 4);
    EXPECT_FALSE(count.isObserved());
    EXPECT_EQ(graph.statistics().nodes, 0u);
}

// U31: after a hot reload the bindings are evaluated again (their functions run new code); the effects are not run.
TEST(ReactiveTests, ReevaluateBindings)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<int> twice;
    int factor = 2;
    int evaluations = 0;
    graph.bind(twice, [&] {
        ++evaluations;
        return graph.read(a) * factor;
    });
    int effects = 0;
    Effect effect = graph.effect([&] {
        ++effects;
        (void)graph.read(twice);
    });
    graph.flush();
    EXPECT_EQ(twice.value(), 2);
    EXPECT_EQ(evaluations, 1);
    EXPECT_EQ(effects, 1);
    // The same value: nothing downstream runs.
    graph.reevaluateBindings();
    graph.flush();
    EXPECT_EQ(evaluations, 2);
    EXPECT_EQ(effects, 1);
    // Another value: the effect that follows it runs.
    factor = 3;
    graph.reevaluateBindings();
    graph.flush();
    EXPECT_EQ(twice.value(), 3);
    EXPECT_EQ(evaluations, 3);
    EXPECT_EQ(effects, 2);
}

TEST(ReactiveTests, BindingIsLazy)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<int> b(2);
    Property<int> sum;
    int evaluations = 0;
    graph.bind(sum, [&] {
        ++evaluations;
        return graph.read(a) + graph.read(b);
    });
    // Nothing is evaluated until it is read or updated.
    EXPECT_EQ(evaluations, 0);
    EXPECT_EQ(sum.value(), 0);
    EXPECT_TRUE(graph.hasPendingBindings());
    EXPECT_EQ(sum.get(), 3);
    EXPECT_EQ(evaluations, 1);
    EXPECT_FALSE(graph.hasPending());

    // Two writes, one evaluation.
    a.set(10);
    b.set(20);
    EXPECT_EQ(evaluations, 1);
    EXPECT_EQ(sum.value(), 3);
    graph.updateBindings();
    EXPECT_EQ(sum.value(), 30);
    EXPECT_EQ(evaluations, 2);

    // A write of the same value changes nothing.
    a.set(10);
    EXPECT_FALSE(graph.hasPending());
    graph.flush();
    EXPECT_EQ(evaluations, 2);
}

TEST(ReactiveTests, DiamondWithoutGlitch)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<int> left;
    Property<int> right;
    Property<int> bottom;
    graph.bind(left, [&] { return graph.read(a) + 1; });
    graph.bind(right, [&] { return graph.read(a) * 2; });
    std::vector<std::pair<int, int>> seen;
    graph.bind(bottom, [&] {
        const int l = graph.read(left);
        const int r = graph.read(right);
        seen.emplace_back(l, r);
        return l + r;
    });
    graph.flush();
    ASSERT_EQ(seen.size(), 1u);
    EXPECT_EQ(bottom.value(), 4);

    for (int value = 2; value < 6; ++value) {
        a.set(value);
        graph.flush();
        // Evaluated once per change, with both sides new.
        ASSERT_EQ(seen.size(), std::size_t(value));
        EXPECT_EQ(seen.back(), std::make_pair(value + 1, value * 2));
        EXPECT_EQ(bottom.value(), value + 1 + value * 2);
    }
}

TEST(ReactiveTests, UnchangedIntermediateStopsThePush)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<bool> positive;
    Property<std::string> label;
    int labels = 0;
    graph.bind(positive, [&] { return graph.read(a) > 0; });
    graph.bind(label, [&] {
        ++labels;
        return std::string(graph.read(positive) ? "positive" : "negative");
    });
    graph.flush();
    EXPECT_EQ(label.value(), "positive");
    EXPECT_EQ(labels, 1);
    // positive is checked, stays true: label is not evaluated again.
    a.set(5);
    graph.flush();
    EXPECT_EQ(labels, 1);
    a.set(-1);
    graph.flush();
    EXPECT_EQ(labels, 2);
    EXPECT_EQ(label.value(), "negative");
}

TEST(ReactiveTests, LongChain)
{
    // Ten thousand bindings one after the other: no recursion as deep as the chain, from either end.
    constexpr int Length = 10000;
    ReactiveGraph graph;
    Property<int> head(0);
    std::vector<std::unique_ptr<Property<int>>> chain;

    for (int index = 0; index < Length; ++index) {
        chain.push_back(std::make_unique<Property<int>>());
        const Property<int>& previous = index == 0 ? head : *chain[std::size_t(index) - 1];
        graph.bind(*chain.back(), [&graph, &previous] { return graph.read(previous) + 1; });
    }

    graph.flush();
    EXPECT_EQ(chain.back()->value(), Length);
    head.set(100);
    graph.flush();
    EXPECT_EQ(chain.back()->value(), Length + 100);
    // Pulled from the end, outside an update.
    head.set(200);
    EXPECT_EQ(chain.back()->get(), Length + 200);
    EXPECT_EQ(chain.front()->value(), 201);
    EXPECT_FALSE(graph.hasPending());
}

TEST(ReactiveTests, DynamicDependencies)
{
    ReactiveGraph graph;
    Property<bool> useFirst(true);
    Property<int> first(1);
    Property<int> second(2);
    Property<int> chosen;
    int evaluations = 0;
    graph.bind(chosen, [&] {
        ++evaluations;
        return graph.read(useFirst) ? graph.read(first) : graph.read(second);
    });
    graph.flush();
    EXPECT_EQ(chosen.value(), 1);
    EXPECT_EQ(graph.statistics().links, 2u);
    // Not read: not a dependency.
    second.set(20);
    graph.flush();
    EXPECT_EQ(evaluations, 1);
    useFirst.set(false);
    graph.flush();
    EXPECT_EQ(chosen.value(), 20);
    EXPECT_EQ(graph.statistics().links, 2u);
    // first is no longer read.
    first.set(10);
    graph.flush();
    EXPECT_EQ(evaluations, 2);
    second.set(30);
    graph.flush();
    EXPECT_EQ(chosen.value(), 30);
}

TEST(ReactiveTests, ReadTwiceIsOneDependency)
{
    ReactiveGraph graph;
    Property<int> a(2);
    Property<int> square;
    graph.bind(square, [&] { return graph.read(a) * graph.read(a); });
    graph.flush();
    EXPECT_EQ(square.value(), 4);
    EXPECT_EQ(graph.statistics().links, 1u);
}

// The reads that move (an element removed from the list a binding walks) and the ones read again after an evaluation
// inside the binding read them too: one dependency each, those not read go.
TEST(ReactiveTests, ReadsThatMoveAndReadsInside)
{
    ReactiveGraph graph;
    std::vector<std::unique_ptr<Property<int>>> values;

    for (int value = 1; value <= 5; ++value) {
        values.push_back(std::make_unique<Property<int>>(value));
    }

    std::vector<std::size_t> walked{0, 1, 2, 3, 4};
    Property<int> sum;
    int evaluations = 0;
    graph.bind(sum, [&] {
        ++evaluations;
        int total = 0;

        for (const std::size_t index : walked) {
            total += graph.read(*values[index]);
        }

        return total;
    });
    graph.flush();
    EXPECT_EQ(sum.value(), 15);
    EXPECT_EQ(graph.statistics().links, 5u);
    walked = {1, 2, 4};
    values[3]->set(40);
    graph.flush();
    EXPECT_EQ(sum.value(), 2 + 3 + 5);
    EXPECT_EQ(graph.statistics().links, 3u);
    values[0]->set(10);
    values[3]->set(41);
    graph.flush();
    EXPECT_EQ(evaluations, 2);

    // `outer` reads a, then `inner` (evaluated inside it, reading a and b), then a again and b.
    Property<int> a(1);
    Property<int> b(2);
    Property<int> inner;
    Property<int> outer;
    graph.bind(outer, [&] { return graph.read(a) + graph.read(inner) + graph.read(a) + graph.read(b); });
    graph.bind(inner, [&] { return graph.read(a) * graph.read(b); });
    graph.flush();
    EXPECT_EQ(outer.value(), 1 + 2 + 1 + 2);
    EXPECT_EQ(graph.statistics().links, 3u + 3u + 2u);
    b.set(3);
    graph.flush();
    EXPECT_EQ(outer.value(), 1 + 3 + 1 + 3);
    EXPECT_EQ(graph.statistics().links, 3u + 3u + 2u);
}

TEST(ReactiveTests, GivenDependencies)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<int> b(10);
    Property<int> sum;
    int evaluations = 0;
    // U18: the compiler gives the dependencies; what the function reads is not recorded.
    graph.bind(sum, {graph.dependency(a)}, [&] {
        ++evaluations;
        return graph.read(a) + graph.read(b);
    });
    graph.flush();
    EXPECT_EQ(sum.value(), 11);
    b.set(20);
    graph.flush();
    EXPECT_EQ(evaluations, 1);
    a.set(2);
    graph.flush();
    EXPECT_EQ(sum.value(), 22);
    EXPECT_EQ(graph.statistics().links, 1u);

    // A given dependency computed by a binding that does not change: not evaluated again.
    Property<bool> positive;
    Property<std::string> sign;
    int signs = 0;
    graph.bind(positive, [&] { return graph.read(a) > 0; });
    graph.bind(sign, {graph.dependency(positive)}, [&] {
        ++signs;
        return std::string(positive.get() ? "+" : "-");
    });
    graph.flush();
    EXPECT_EQ(sign.value(), "+");
    a.set(3);
    graph.flush();
    a.set(4);
    graph.flush();
    EXPECT_EQ(signs, 1);
    a.set(-4);
    EXPECT_EQ(sign.get(), "-");
    EXPECT_EQ(signs, 2);
}

TEST(ReactiveTests, BindingLoop)
{
    ReactiveGraph graph;
    Errors errors(graph);
    Property<int> a;
    Property<int> b;
    Property<int> source(1);
    graph.setName(a, "a");
    graph.setName(b, "b");
    graph.bind(a, [&] { return graph.read(b) + graph.read(source); });
    graph.bind(b, [&] { return graph.read(a) + 1; });
    graph.flush();
    ASSERT_EQ(errors.list.size(), 1u);
    EXPECT_EQ(errors.list[0].kind, ReactiveError::Kind::Loop);
    EXPECT_EQ(errors.list[0].message, "binding loop: a -> b -> a");
    EXPECT_EQ(errors.list[0].properties, (std::vector<std::string>{"a", "b", "a"}));
    EXPECT_FALSE(graph.hasPending());
    const int a1 = a.value();
    // Reported again at the next change, the values finite.
    source.set(2);
    graph.flush();
    EXPECT_EQ(errors.list.size(), 2u);
    EXPECT_LT(a.value(), a1 + 10);
    EXPECT_FALSE(graph.hasPending());
}

TEST(ReactiveTests, SelfLoop)
{
    ReactiveGraph graph;
    Errors errors(graph);
    Property<int> x(1);
    graph.setName(x, "x");
    graph.bind(x, [&] { return graph.read(x) + 1; });
    graph.flush();
    ASSERT_EQ(errors.list.size(), 1u);
    EXPECT_EQ(errors.list[0].message, "binding loop: x -> x");
    EXPECT_EQ(x.value(), 2);
    graph.flush();
    EXPECT_EQ(errors.list.size(), 1u);
    EXPECT_EQ(x.value(), 2);
}

TEST(ReactiveTests, WriteBreaksTheBinding)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<int> doubled;
    graph.bind(doubled, [&] { return graph.read(a) * 2; });
    graph.flush();
    EXPECT_EQ(doubled.value(), 2);
    EXPECT_TRUE(doubled.hasBinding());
    // The binding's own writes keep it; a write of the program breaks it (QML, Qt 6).
    doubled.set(7);
    EXPECT_FALSE(doubled.hasBinding());
    a.set(5);
    graph.flush();
    EXPECT_EQ(doubled.value(), 7);
    EXPECT_EQ(graph.statistics().bindings, 0u);
    EXPECT_EQ(graph.statistics().links, 0u);
    // Bound again.
    graph.bind(doubled, [&] { return graph.read(a) * 3; });
    EXPECT_EQ(doubled.get(), 15);
    graph.unbind(doubled);
    a.set(6);
    graph.flush();
    EXPECT_EQ(doubled.value(), 15);
}

TEST(ReactiveTests, BindingWritingAnotherPropertyBreaksItsBinding)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<int> b;
    Property<int> c;
    graph.bind(b, [&] { return graph.read(a); });
    graph.bind(c, [&] {
        // A side effect: a write of another bound property, by the program.
        b.set(100);
        return graph.read(a) + 1;
    });
    graph.flush();
    EXPECT_FALSE(b.hasBinding());
    EXPECT_EQ(b.value(), 100);
    EXPECT_EQ(c.value(), 2);
}

TEST(ReactiveTests, Effects)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<int> b(2);
    Property<int> sum;
    graph.bind(sum, [&] { return graph.read(a) + graph.read(b); });
    std::vector<int> seen;
    Effect effect = graph.effect([&] { seen.push_back(graph.read(sum)); });
    // At the next flush.
    EXPECT_TRUE(seen.empty());
    graph.flush();
    EXPECT_EQ(seen, std::vector<int>{3});
    // The bindings only: the effects wait for flush().
    a.set(10);
    graph.updateBindings();
    EXPECT_EQ(sum.value(), 12);
    EXPECT_EQ(seen.size(), 1u);
    graph.flush();
    EXPECT_EQ(seen, (std::vector<int>{3, 12}));
    // A batch runs them once, at its end; a flush inside it only updates the bindings.
    graph.batch([&] {
        a.set(20);
        graph.flush();
        EXPECT_EQ(sum.value(), 22);
        b.set(30);
    });
    EXPECT_EQ(seen, (std::vector<int>{3, 12, 50}));
    graph.batch([&] { graph.batch([&] { a.set(1); }); });
    EXPECT_EQ(seen, (std::vector<int>{3, 12, 50, 31}));
    // Without its handle the effect is gone.
    effect.reset();
    a.set(2);
    graph.flush();
    EXPECT_EQ(seen.size(), 4u);
    EXPECT_EQ(graph.statistics().bindings, 1u);
}

TEST(ReactiveTests, EffectThatDoesNotSettle)
{
    ReactiveGraph graph;
    Errors errors(graph);
    Property<int> counter(0);
    Effect effect = graph.effect([&] { counter.set(graph.read(counter) + 1); });
    graph.flush();
    ASSERT_EQ(errors.list.size(), 1u);
    EXPECT_EQ(errors.list[0].kind, ReactiveError::Kind::NotSettling);
    EXPECT_NE(errors.list[0].message.find("an effect does not settle"), std::string::npos);
    EXPECT_EQ(counter.value(), int(ReactiveGraph::MaximumEvaluations));
    EXPECT_FALSE(graph.hasPending());
}

TEST(ReactiveTests, Scheduled)
{
    ReactiveGraph graph;
    int scheduled = 0;
    graph.setOnScheduled([&] { ++scheduled; });
    Property<int> a(1);
    Property<int> b;
    graph.bind(b, [&] { return graph.read(a); });
    EXPECT_EQ(scheduled, 1);
    graph.flush();
    a.set(2);
    a.set(3);
    EXPECT_EQ(scheduled, 2);
    graph.flush();
    EXPECT_EQ(scheduled, 2);
    // An effect made dirty by updateBindings() asks for its own update.
    Effect effect = graph.effect([&] { (void)graph.read(b); });
    graph.flush();
    EXPECT_EQ(scheduled, 3);
    a.set(4);
    EXPECT_EQ(scheduled, 4);
    graph.updateBindings();
    EXPECT_EQ(scheduled, 5);
    EXPECT_TRUE(graph.hasPending());
}

TEST(ReactiveTests, Lifetimes)
{
    ReactiveGraph graph;
    Property<int> result;
    {
        // A dependency that goes: the binding keeps its value.
        auto source = std::make_unique<Property<int>>(5);
        graph.bind(result, [&graph, &source] { return source ? graph.read(*source) : -1; });
        graph.flush();
        EXPECT_EQ(result.value(), 5);
        source.reset();
        EXPECT_EQ(graph.statistics().nodes, 1u);
        graph.flush();
        EXPECT_EQ(result.value(), 5);
    }
    {
        // A target that goes: its binding goes, the links too.
        Property<int> a(1);
        auto target = std::make_unique<Property<int>>();
        graph.bind(*target, [&] { return graph.read(a); });
        graph.flush();
        target.reset();
        a.set(2);
        graph.flush();
        EXPECT_EQ(graph.statistics().bindings, 1u);
    }
    // A binding that unbinds itself while it is evaluated.
    Property<int> a(1);
    Property<int> self;
    graph.bind(self, [&] {
        graph.unbind(self);
        return graph.read(a);
    });
    graph.flush();
    EXPECT_FALSE(self.hasBinding());
    EXPECT_EQ(self.value(), 0);
}

TEST(ReactiveTests, GraphGoesFirst)
{
    Property<int> a(1);
    Property<int> b;
    Effect effect;
    {
        ReactiveGraph graph;
        graph.bind(b, [&] { return graph.read(a) + 1; });
        effect = graph.effect([] {});
        graph.flush();
        EXPECT_TRUE(a.isObserved());
    }
    // The properties and the handle forget the graph.
    EXPECT_FALSE(a.isObserved());
    EXPECT_FALSE(b.hasBinding());
    EXPECT_FALSE(effect.active());
    a.set(3);
    EXPECT_EQ(b.get(), 2);
}

TEST(ReactiveTests, ErrorInABinding)
{
    ReactiveGraph graph;
    Property<int> a(1);
    Property<int> b;
    Property<int> c;
    graph.bind(b, [&] {
        if (graph.read(a) == 2) {
            throw std::runtime_error("two");
        }

        return graph.read(a);
    });
    graph.bind(c, [&] { return graph.read(b) * 10; });
    graph.flush();
    EXPECT_EQ(c.value(), 10);
    a.set(2);
    EXPECT_THROW(graph.flush(), std::runtime_error);
    EXPECT_FALSE(graph.isUpdating());
    // The graph goes on.
    a.set(3);
    graph.flush();
    EXPECT_EQ(c.value(), 30);
    EXPECT_FALSE(graph.hasPending());
}

TEST(ReactiveTests, StableWriteAllocatesNothing)
{
    ReactiveGraph graph;
    Property<int> source(0);
    std::vector<std::unique_ptr<Property<int>>> dependents;

    for (int index = 0; index < 500; ++index) {
        dependents.push_back(std::make_unique<Property<int>>());
        graph.bind(*dependents.back(), [&graph, &source, index] { return graph.read(source) + index; });
    }

    std::vector<int> seen;
    seen.reserve(2000);
    Effect effect = graph.effect([&] { seen.push_back(graph.read(*dependents.back())); });
    graph.flush();
    source.set(1);
    graph.flush();
    const ReactiveGraph::Statistics before = graph.statistics();

    for (int value = 2; value < 1000; ++value) {
        source.set(value);
        graph.flush();
    }

    const ReactiveGraph::Statistics after = graph.statistics();
    EXPECT_EQ(dependents.back()->value(), 999 + 499);
    EXPECT_EQ(after.nodes, before.nodes);
    EXPECT_EQ(after.links, before.links);
    EXPECT_EQ(after.blocks, before.blocks);
    EXPECT_EQ(after.listCapacity, before.listCapacity);
    EXPECT_EQ(after.evaluations - before.evaluations, 998u * 501);
}

// The items.

TEST(ReactiveTests, ItemProperties)
{
    ReactiveGraph graph;
    auto a = std::make_shared<Rectangle>();
    auto b = std::make_shared<Rectangle>();
    a->setWidth(10);
    EXPECT_FALSE(a->isObserved());
    graph.bind(*b, ItemProperties::width, [&] { return graph.read(*a, ItemProperties::width) * 2; });
    graph.bind(*b, RectangleProperties::color, [&] {
        return graph.read(*a, ItemProperties::width) > 15 ? Color{1, 0, 0, 1} : Color{0, 0, 1, 1};
    });
    EXPECT_TRUE(graph.hasBinding(*b, ItemProperties::width));
    // Observed once the binding read it.
    EXPECT_FALSE(a->isObserved());
    graph.flush();
    EXPECT_TRUE(a->isObserved());
    EXPECT_EQ(b->width(), 20);
    EXPECT_EQ(b->color(), (Color{0, 0, 1, 1}));
    a->setWidth(30);
    graph.flush();
    EXPECT_EQ(b->width(), 60);
    EXPECT_EQ(b->color(), (Color{1, 0, 0, 1}));
    // Pulled when read through the graph.
    a->setWidth(1);
    EXPECT_EQ(graph.read(*b, ItemProperties::width), 2);
    // A write breaks the binding; the color's stays.
    b->setWidth(5);
    EXPECT_FALSE(graph.hasBinding(*b, ItemProperties::width));
    EXPECT_TRUE(graph.hasBinding(*b, RectangleProperties::color));
    a->setWidth(100);
    graph.flush();
    EXPECT_EQ(b->width(), 5);
    EXPECT_EQ(b->color(), (Color{1, 0, 0, 1}));
    // An item that goes releases its nodes.
    b.reset();
    EXPECT_EQ(graph.statistics().bindings, 0u);
    a.reset();
    EXPECT_EQ(graph.statistics().nodes, 0u);
}

TEST(ReactiveTests, ReadOnlyItemProperty)
{
    ReactiveGraph graph;
    Rectangle item;
    EXPECT_THROW(graph.bind(item, ItemProperties::hovered, [] { return true; }), std::logic_error);
}

TEST(ReactiveTests, ItemSizeFollowsTheLayout)
{
    // The width of an item given by its anchors (not written): a binding that reads it follows, the layout and the
    // bindings settle together.
    ReactiveGraph graph;
    Scene scene;
    scene.setGraph(&graph);
    scene.setSize({400, 300});
    auto panel = std::make_shared<Rectangle>();
    panel->setAnchors(Anchors::fill());
    scene.root().appendChild(panel);
    auto bar = std::make_shared<Rectangle>();
    bar->setHeight(10);
    scene.root().appendChild(bar);
    graph.bind(*bar, ItemProperties::width, [&] { return graph.read(*panel, ItemProperties::width) / 2; });
    graph.bind(*bar, ItemProperties::y, [&] { return graph.read(*panel, ItemProperties::height) - 10; });
    scene.updateLayout();
    EXPECT_EQ(bar->width(), 200);
    EXPECT_EQ(bar->y(), 290);
    scene.setSize({600, 100});
    scene.updateLayout();
    EXPECT_EQ(bar->width(), 300);
    EXPECT_EQ(bar->y(), 90);
    EXPECT_FALSE(graph.hasPending());
}

TEST(ReactiveTests, TextImplicitSize)
{
    ReactiveGraph graph;
    Scene scene(&testFonts());
    scene.setGraph(&graph);
    scene.setSize({400, 300});
    auto label = std::make_shared<Text>();
    label->setText("Hi");
    auto underline = std::make_shared<Rectangle>();
    scene.root().appendChild(label);
    scene.root().appendChild(underline);
    graph.bind(*underline, ItemProperties::width, [&] { return graph.read(*label, ItemProperties::implicitWidth); });
    Property<int> count(1);
    graph.bind(*label, TextProperties::text, [&] { return "Clicks: " + std::to_string(graph.read(count)); });
    scene.updateLayout();
    const float before = underline->width();
    EXPECT_GT(before, 0);
    EXPECT_EQ(before, label->implicitWidth());
    count.set(1000);
    scene.updateLayout();
    EXPECT_EQ(label->text(), "Clicks: 1000");
    EXPECT_GT(underline->width(), before);
    EXPECT_EQ(underline->width(), label->implicitWidth());
    // setStyle() writes only what it changes.
    graph.bind(*label, TextProperties::color, [] { return Color{1, 0, 0, 1}; });
    TextStyle style = label->style();
    style.size = 30;
    label->setStyle(style);
    EXPECT_TRUE(graph.hasBinding(*label, TextProperties::color));
    EXPECT_FALSE(graph.hasBinding(*label, TextProperties::fontSize));
    scene.updateLayout();
    EXPECT_EQ(underline->width(), label->implicitWidth());
}

TEST(ReactiveTests, ItemStates)
{
    ReactiveGraph graph;
    Scene scene;
    scene.setGraph(&graph);
    scene.setSize({200, 200});
    auto button = std::make_shared<Rectangle>();
    button->setSize({100, 100});
    button->setAcceptsHover(true);
    button->setFocusPolicy(FocusPolicy::Strong);
    scene.root().appendChild(button);
    graph.bind(*button, RectangleProperties::color, [&] {
        if (graph.read(*button, ItemProperties::activeFocus)) {
            return Color{0, 0, 1, 1};
        }

        return graph.read(*button, ItemProperties::hovered) ? Color{0.5f, 0.5f, 0.5f, 1} : Color{1, 1, 1, 1};
    });
    scene.input().dispatch(WindowFocusInput{true});
    scene.updateLayout();
    EXPECT_EQ(button->color(), (Color{1, 1, 1, 1}));
    PointerInput move;
    move.kind = PointerInput::Kind::Move;
    move.position = {50, 50};
    scene.input().dispatch(move);
    scene.updateLayout();
    EXPECT_TRUE(button->isHovered());
    EXPECT_EQ(button->color(), (Color{0.5f, 0.5f, 0.5f, 1}));
    button->forceActiveFocus();
    scene.updateLayout();
    EXPECT_EQ(button->color(), (Color{0, 0, 1, 1}));
}

// U16: a binding taken off its property for a while (a state gives another value) and given back.
TEST(ReactiveTests, SuspendedBindingComesBack)
{
    ReactiveGraph graph;
    Rectangle a;
    Rectangle b;
    int evaluations = 0;
    a.setWidth(10);
    graph.bind(b, ItemProperties::width, [&] {
        ++evaluations;
        return graph.read(a, ItemProperties::width) * 2;
    });
    graph.flush();
    EXPECT_EQ(b.width(), 20);

    Effect suspended = graph.suspend(b, ItemProperties::width);
    EXPECT_TRUE(suspended.active());
    EXPECT_FALSE(graph.hasBinding(b, ItemProperties::width));
    // The property has another binding meanwhile; the suspended one is not evaluated, whatever changes.
    graph.bind(b, ItemProperties::width, [&] { return graph.read(a, ItemProperties::width) + 1; });
    a.setWidth(30);
    graph.flush();
    EXPECT_EQ(b.width(), 31);
    EXPECT_EQ(evaluations, 1);

    graph.resume(std::move(suspended), b, ItemProperties::width);
    graph.flush();
    EXPECT_EQ(b.width(), 60);
    a.setWidth(40);
    graph.flush();
    EXPECT_EQ(b.width(), 80);
    EXPECT_EQ(evaluations, 3);
    EXPECT_EQ(graph.statistics().bindings, 1u);

    // One given up goes with its handle; a property without a binding has none to suspend.
    EXPECT_TRUE(graph.suspend(b, ItemProperties::width).active());
    EXPECT_EQ(graph.statistics().bindings, 0u);
    EXPECT_FALSE(graph.suspend(b, ItemProperties::width).active());
    a.setWidth(50);
    graph.flush();
    EXPECT_EQ(b.width(), 80);
}

// U16: a binding suspended by what its own function runs does not write its value.
TEST(ReactiveTests, BindingSuspendedWhileItRuns)
{
    ReactiveGraph graph;
    Rectangle a;
    Rectangle b;
    Effect suspended;
    a.setWidth(1);
    graph.bind(b, ItemProperties::width, [&] {
        const float value = graph.read(a, ItemProperties::width);

        if (value > 5) {
            suspended = graph.suspend(b, ItemProperties::width);
        }

        return value;
    });
    graph.flush();
    EXPECT_EQ(b.width(), 1);
    a.setWidth(9);
    graph.flush();
    EXPECT_EQ(b.width(), 1);
    EXPECT_TRUE(suspended.active());
    EXPECT_FALSE(graph.hasPending());
}

TEST(ReactiveTests, LoopOfItems)
{
    ReactiveGraph graph;
    Errors errors(graph);
    Scene scene;
    scene.setGraph(&graph);
    auto a = std::make_shared<Rectangle>();
    auto b = std::make_shared<Rectangle>();
    a->setName("a");
    scene.root().appendChild(a);
    scene.root().appendChild(b);
    graph.bind(*a, ItemProperties::width, [&] { return graph.read(*b, ItemProperties::width) + 1; });
    graph.bind(*b, ItemProperties::width, [&] { return graph.read(*a, ItemProperties::width) + 1; });
    scene.updateLayout();
    ASSERT_EQ(errors.list.size(), 1u);
    EXPECT_EQ(errors.list[0].message,
              "binding loop: a.width -> Rectangle@" + std::to_string(b->reference()) + ".width -> a.width");
}

TEST(ReactiveTests, Benchmark)
{
    if (std::getenv("IKIZAMA_GUI_BENCHMARK") == nullptr) {
        GTEST_SKIP() << "IKIZAMA_GUI_BENCHMARK=1 runs it";
    }

    using Clock = std::chrono::steady_clock;

    for (const int count : {1, 10, 100, 1000, 10000}) {
        ReactiveGraph graph;
        Property<int> source(0);
        std::vector<std::unique_ptr<Property<int>>> dependents;

        for (int index = 0; index < count; ++index) {
            dependents.push_back(std::make_unique<Property<int>>());
            graph.bind(*dependents.back(), [&graph, &source] { return graph.read(source) + 1; });
        }

        graph.flush();
        const int writes = std::max(100, 1000000 / count);
        auto start = Clock::now();

        for (int value = 1; value <= writes; ++value) {
            source.set(value);
            graph.flush();
        }

        const double total = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / writes;
        // The push alone (the marks), then one update for all.
        start = Clock::now();

        for (int value = 1; value <= writes; ++value) {
            source.set(-value);
        }

        const double push = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / writes;
        graph.flush();
        std::printf("%6d dependents: write + update %10.1f ns (%6.2f ns per dependent), write alone %7.1f ns\n",
                    count,
                    total,
                    total / count,
                    push);
    }

    // A property of an item that nothing observes: the cost of the tests in its setter.
    Rectangle item;
    const int writes = 10000000;
    auto start = Clock::now();

    for (int value = 0; value < writes; ++value) {
        item.setX(float(value & 1023));
    }

    const double unobserved = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / writes;
    std::printf("Item::setX unobserved: %.2f ns\n", unobserved);
}

} // namespace ikizama::gui::tests
