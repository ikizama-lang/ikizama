// U07: the scene graph of the render thread without a GPU: the deltas applied and merged, the nodes flattened into a
// render list (transforms composed, opacity multiplied, invisible nodes left out, clips around the children), and
// RenderList::append().
#include "render/scenegraph.h"
#include "window/frame.h"

#include <gtest/gtest.h>

#include <array>

namespace ikizama::gui::tests {

namespace {

NodeProperties at(float x, float y, float opacity = 1)
{
    NodeProperties properties;
    properties.transform = Transform::translation(x, y);
    properties.opacity = opacity;
    return properties;
}

// A root (1) with two children (2, 3), each a box; 3 has a child (4).
void fill(SceneDelta& delta)
{
    delta.setRoot(1);
    delta.setProperties(1, {});
    delta.setProperties(2, at(10, 10, 0.5f));
    delta.paint(2).drawBox({{0, 0, 20, 20}, {}, {1, 0, 0, 1}});
    delta.setProperties(3, at(50, 0));
    delta.paint(3).drawBox({{0, 0, 5, 5}, {}, {0, 1, 0, 1}});
    delta.setProperties(4, at(1, 2));
    delta.paint(4).drawBox({{0, 0, 1, 1}, {}, {0, 0, 1, 1}});
    const std::array<NodeId, 2> children{2, 3};
    delta.setChildren(1, children);
    const std::array<NodeId, 1> grandchildren{4};
    delta.setChildren(3, grandchildren);
}

} // namespace

TEST(SceneGraphTests, NodesAreFlattened)
{
    SceneDelta delta;
    fill(delta);
    EXPECT_EQ(delta.nodesTouched(), 4u);
    SceneGraph graph;
    graph.apply(delta);
    EXPECT_EQ(graph.nodeCount(), 4u);
    RenderList list;
    graph.render(list);
    ASSERT_EQ(list.boxes().size(), 3u);
    // The opacity of a node multiplies the alpha of its paint.
    EXPECT_FLOAT_EQ(list.boxes()[0].fill.alpha, 0.5f);
    const auto& commands = list.commands();
    EXPECT_EQ(list.transforms()[commands[0].transform], Transform::translation(10, 10));
    // Composed with the parent's.
    EXPECT_EQ(list.transforms()[commands[2].transform], Transform::translation(51, 2));

    // Invisible: not drawn, nor its children; a clip goes around the children only.
    SceneDelta change;
    NodeProperties hidden = at(10, 10);
    hidden.visible = false;
    change.setProperties(2, hidden);
    NodeProperties clipped = at(50, 0);
    clipped.clip = true;
    clipped.clipRect = {0, 0, 5, 5};
    clipped.clipRadii = CornerRadii::all(2);
    change.setProperties(3, clipped);
    graph.apply(change);
    graph.render(list);
    ASSERT_EQ(list.commands().size(), 4u);
    EXPECT_EQ(list.commands()[0].type, RenderList::CommandType::Box);
    EXPECT_EQ(list.commands()[1].type, RenderList::CommandType::PushClip);
    EXPECT_EQ(list.commands()[2].type, RenderList::CommandType::Box);
    EXPECT_EQ(list.commands()[3].type, RenderList::CommandType::PopClip);
    EXPECT_EQ(list.clips()[0].radii, CornerRadii::all(2));

    // Destroyed: gone from its parent's drawing even before the parent's children change.
    SceneDelta destroy;
    destroy.destroy(4);
    graph.apply(destroy);
    EXPECT_EQ(graph.nodeCount(), 3u);
    EXPECT_EQ(graph.node(4), nullptr);
    graph.render(list);
    EXPECT_EQ(list.boxes().size(), 1u);
    destroy.clear();
    destroy.destroy(1);
    graph.apply(destroy);
    EXPECT_EQ(graph.root(), NoNode);
    graph.render(list);
    EXPECT_TRUE(list.empty());
}

TEST(SceneGraphTests, AppendedDeltasAreTheSameAsBoth)
{
    SceneDelta first;
    fill(first);
    SceneDelta second;
    second.setProperties(2, at(30, 30));
    second.paint(3).drawBox({{0, 0, 7, 7}, {}, {1, 1, 0, 1}});
    second.destroy(4);
    const std::array<NodeId, 1> children{3};
    second.setChildren(1, children);

    SceneGraph oneByOne;
    SceneDelta copy;
    copy.append(first);
    oneByOne.apply(copy);
    copy.clear();
    copy.append(second);
    oneByOne.apply(copy);

    first.append(second);
    SceneGraph merged;
    merged.apply(first);

    RenderList expected;
    oneByOne.render(expected);
    RenderList actual;
    merged.render(actual);
    ASSERT_EQ(actual.boxes().size(), 1u);
    ASSERT_EQ(expected.boxes().size(), 1u);
    EXPECT_EQ(actual.boxes()[0].rect, expected.boxes()[0].rect);
    EXPECT_EQ(actual.boxes()[0].rect.width, 7);
    EXPECT_EQ(merged.nodeCount(), oneByOne.nodeCount());
}

TEST(SceneGraphTests, UntakenFramesAreMerged)
{
    // Two frames published without a take(): the second carries the delta of both.
    FrameExchange exchange;
    FrameSnapshot& back = exchange.back();
    back.time.frame = 1;
    back.windows.resize(1);
    back.windows[0].window = 1;
    back.windows[0].delta.clear();
    fill(back.windows[0].delta);
    exchange.publish();

    FrameSnapshot& next = exchange.back();
    next.time.frame = 2;
    next.windows.resize(1);
    next.windows[0].window = 1;
    next.windows[0].delta.clear();
    next.windows[0].delta.destroy(4);
    exchange.publish();

    FrameSnapshot* taken = exchange.take();
    ASSERT_NE(taken, nullptr);
    EXPECT_EQ(taken->time.frame, 2u);
    SceneGraph graph;
    graph.apply(taken->windows[0].delta);
    EXPECT_EQ(graph.nodeCount(), 3u);
    EXPECT_EQ(graph.root(), 1u);
}

TEST(RenderListTests, AppendMapsTransformsGradientsAndClips)
{
    RenderList node;
    node.pushTransform(Transform::scaling(2, 2));
    const std::array stops{GradientStop{0, {1, 0, 0, 1}}, GradientStop{1, {0, 0, 1, 0.5f}}};
    const GradientId gradient = node.addGradient(Gradient::linear({0, 0}, {10, 0}), stops);
    node.drawBox({{0, 0, 10, 10}, {}, {}, gradient, BorderWidths::all(1), {0, 0, 0, 1}});
    node.popTransform();
    node.pushClip({0, 0, 4, 4});
    node.drawShadow({{0, 0, 4, 4}, {}, {0, 0, 0, 1}, {}, 2, 0});

    RenderList list;
    list.drawBox({{0, 0, 1, 1}});
    list.pushTransform(Transform::translation(5, 5));
    list.append(node, 0.5f);
    list.popTransform();

    ASSERT_EQ(list.boxes().size(), 2u);
    const Box& box = list.boxes()[1];
    EXPECT_EQ(box.gradient, 0u);
    ASSERT_EQ(list.gradients().size(), 1u);
    EXPECT_FLOAT_EQ(list.stops()[1].color.alpha, 0.25f);
    EXPECT_FLOAT_EQ(box.borderColor.alpha, 0.5f);
    EXPECT_EQ(list.transforms()[list.commands()[1].transform], Transform::translation(5, 5) * Transform::scaling(2, 2));
    EXPECT_FLOAT_EQ(list.shadows()[0].color.alpha, 0.5f);
    // The clip left open is closed.
    ASSERT_EQ(list.commands().size(), 5u);
    EXPECT_EQ(list.commands()[2].type, RenderList::CommandType::PushClip);
    EXPECT_EQ(list.commands()[4].type, RenderList::CommandType::PopClip);
    EXPECT_EQ(list.transforms()[list.commands()[2].transform], Transform::translation(5, 5));
}

} // namespace ikizama::gui::tests
