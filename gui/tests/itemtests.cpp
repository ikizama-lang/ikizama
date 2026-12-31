// U07: the items without a GPU: the tree and its ownership, the geometry and the coordinates, the effective states,
// the scene and its deltas (only the changed nodes), the Text item and the textual tree (DU14).
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "items/treedump.h"
#include "textfonts.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

namespace ikizama::gui::tests {

namespace {

std::shared_ptr<Rectangle> rectangle(Rect geometry, std::string name = {})
{
    auto item = std::make_shared<Rectangle>();
    item->setPosition({geometry.x, geometry.y});
    item->setSize({geometry.width, geometry.height});
    item->setName(std::move(name));
    return item;
}

void expectPoint(Point actual, Point expected)
{
    EXPECT_NEAR(actual.x, expected.x, 1e-4f);
    EXPECT_NEAR(actual.y, expected.y, 1e-4f);
}

// The entries of a delta of one kind.
std::vector<SceneDelta::Entry> entriesOf(const SceneDelta& delta, SceneDelta::Kind kind)
{
    std::vector<SceneDelta::Entry> result;

    for (const SceneDelta::Entry& entry : delta.entries()) {
        if (entry.kind == kind) {
            result.push_back(entry);
        }
    }

    return result;
}

} // namespace

TEST(ItemTests, ChildrenAreOwnedByTheTree)
{
    auto parent = std::make_shared<Item>();
    auto first = std::make_shared<Item>();
    auto second = std::make_shared<Item>();
    EXPECT_TRUE(parent->appendChild(first));
    EXPECT_TRUE(parent->insertChild(0, second));
    ASSERT_EQ(parent->children().size(), 2u);
    EXPECT_EQ(parent->children()[0], second);
    EXPECT_EQ(first->parent(), parent.get());
    EXPECT_EQ(first->indexInParent(), 1u);
    EXPECT_TRUE(parent->isAncestorOf(*first));

    // A move among the children; a cycle is refused.
    EXPECT_TRUE(parent->appendChild(second));
    EXPECT_EQ(parent->children()[1], second);
    EXPECT_FALSE(first->appendChild(parent));
    EXPECT_FALSE(parent->appendChild(parent));
    EXPECT_FALSE(parent->appendChild(nullptr));

    // Another parent takes it from the first.
    auto other = std::make_shared<Item>();
    EXPECT_TRUE(other->appendChild(first));
    EXPECT_EQ(parent->children().size(), 1u);
    EXPECT_EQ(first->parent(), other.get());

    // Removed, it lives while someone holds it.
    std::weak_ptr<Item> watched = second;
    second.reset();
    EXPECT_FALSE(watched.expired());
    parent->children()[0]->removeFromParent();
    EXPECT_TRUE(watched.expired());

    // A parent that goes away leaves its children without one; those nobody else holds go with it.
    auto kept = std::make_shared<Item>();
    std::weak_ptr<Item> dropped;
    {
        auto child = std::make_shared<Item>();
        dropped = child;
        other->appendChild(kept);
        other->appendChild(std::move(child));
    }
    other.reset();
    EXPECT_EQ(kept->parent(), nullptr);
    EXPECT_EQ(first->parent(), nullptr);
    EXPECT_TRUE(dropped.expired());
}

TEST(ItemTests, ExplicitAndImplicitSizes)
{
    Item item;
    EXPECT_EQ(item.width(), 0);
    EXPECT_FALSE(item.hasExplicitWidth());
    item.setWidth(30);
    item.setHeight(-5);
    EXPECT_EQ(item.width(), 30);
    EXPECT_EQ(item.height(), 0);
    EXPECT_TRUE(item.hasExplicitHeight());
    item.resetWidth();
    EXPECT_EQ(item.width(), 0);
    item.setPosition({3, 4});
    EXPECT_EQ(item.geometry(), (Rect{3, 4, 0, 0}));
}

TEST(ItemTests, CoordinatesFollowTheTransforms)
{
    auto parent = rectangle({5, 5, 100, 100});
    auto child = rectangle({10, 20, 40, 20});
    parent->appendChild(child);
    expectPoint(child->mapToScene({0, 0}), {15, 25});
    expectPoint(child->mapFromScene({15, 25}), {0, 0});

    // A quarter turn around the top left corner: x goes down.
    child->setTransformOrigin(TransformOrigin::TopLeft);
    child->setRotation(90);
    expectPoint(child->mapToScene({10, 0}), {15, 35});
    const Transform turned = child->itemTransform();
    EXPECT_TRUE(turned.b == 1 && turned.c == -1 && turned.a == 0) << "whole quarter turns are exact";

    // Twice the size around the center: the center stays.
    child->setRotation(0);
    child->setTransformOrigin(TransformOrigin::Center);
    child->setScale(2);
    expectPoint(child->mapToScene({20, 10}), {35, 35});
    expectPoint(child->mapToScene({0, 0}), {-5, 15});
    expectPoint(child->mapFromScene(child->mapToScene({7, 3})), {7, 3});
    EXPECT_EQ(child->mapRectToScene(child->boundingRect()), (Rect{-5, 15, 80, 40}));

    // Between siblings.
    auto sibling = rectangle({50, 0, 10, 10});
    parent->appendChild(sibling);
    expectPoint(sibling->mapToItem(child.get(), {0, 0}), {(50 - (-10)) / 2.0f, (0 - 10) / 2.0f});
    expectPoint(child->mapFromItem(sibling.get(), {0, 0}), {30, -5});
    expectPoint(sibling->mapToItem(nullptr, {1, 1}), {56, 6});
}

TEST(ItemTests, StatesComeFromTheAncestors)
{
    auto parent = std::make_shared<Item>();
    auto child = std::make_shared<Item>();
    parent->appendChild(child);
    parent->setOpacity(0.5f);
    child->setOpacity(1.5f);
    EXPECT_EQ(child->opacity(), 1);
    EXPECT_FLOAT_EQ(child->effectiveOpacity(), 0.5f);
    parent->setVisible(false);
    EXPECT_TRUE(child->isVisible());
    EXPECT_FALSE(child->isEffectivelyVisible());
    parent->setEnabled(false);
    EXPECT_FALSE(child->isEffectivelyEnabled());
}

TEST(SceneTests, OnlyChangedNodesAreSent)
{
    Scene scene;
    scene.setSize({200, 100});
    int changes = 0;
    scene.setOnChange([&] { ++changes; });
    // A new scene has changes (its root) until its first update.
    EXPECT_TRUE(scene.hasChanges());
    SceneDelta empty;
    scene.update(empty);
    EXPECT_EQ(empty.nodesTouched(), 1u);
    auto card = rectangle({10, 10, 80, 40}, "card");
    auto inner = rectangle({4, 4, 10, 10});
    card->appendChild(inner);
    scene.root().appendChild(card);
    EXPECT_EQ(changes, 1);
    EXPECT_TRUE(scene.hasChanges());
    EXPECT_EQ(scene.itemCount(), 3u);
    EXPECT_NE(card->node(), NoNode);
    EXPECT_EQ(card->scene(), &scene);

    // The new nodes whole, and the children of the root.
    SceneDelta delta;
    scene.update(delta);
    EXPECT_EQ(delta.nodesTouched(), 3u);
    EXPECT_EQ(entriesOf(delta, SceneDelta::Kind::Root).size(), 0u);
    EXPECT_EQ(entriesOf(empty, SceneDelta::Kind::Root)[0].node, scene.root().node());
    EXPECT_EQ(entriesOf(delta, SceneDelta::Kind::Properties).size(), 2u);
    EXPECT_FALSE(scene.hasChanges());

    // Nothing changed: nothing sent.
    delta.clear();
    scene.update(delta);
    EXPECT_TRUE(delta.empty());

    // A color: the paint of one node.
    inner->setColor({1, 0, 0, 1});
    EXPECT_EQ(changes, 2);
    delta.clear();
    scene.update(delta);
    ASSERT_EQ(delta.entries().size(), 1u);
    EXPECT_EQ(delta.entries()[0].kind, SceneDelta::Kind::Paint);
    EXPECT_EQ(delta.entries()[0].node, inner->node());

    // A position: the properties of one node.
    card->setX(20);
    card->setX(30);
    delta.clear();
    scene.update(delta);
    ASSERT_EQ(delta.entries().size(), 1u);
    EXPECT_EQ(delta.entries()[0].kind, SceneDelta::Kind::Properties);
    EXPECT_EQ(delta.properties(delta.entries()[0]).transform, Transform::translation(30, 10));

    // A size: properties (the origin, the clip) and paint, of one node.
    card->setWidth(90);
    delta.clear();
    scene.update(delta);
    EXPECT_EQ(delta.nodesTouched(), 1u);
    EXPECT_EQ(delta.entries().size(), 2u);

    // A z: the order of the children of the parent.
    auto above = rectangle({0, 0, 5, 5});
    card->appendChild(above);
    delta.clear();
    scene.update(delta);
    inner->setZ(1);
    delta.clear();
    scene.update(delta);
    ASSERT_EQ(delta.entries().size(), 1u);
    ASSERT_EQ(delta.entries()[0].kind, SceneDelta::Kind::Children);
    EXPECT_EQ(delta.entries()[0].node, card->node());
    EXPECT_EQ(std::vector<NodeId>(delta.children(delta.entries()[0]).begin(), delta.children(delta.entries()[0]).end()),
              (std::vector<NodeId>{above->node(), inner->node()}));
}

TEST(SceneTests, RemovedItemsDestroyTheirNodes)
{
    Scene scene;
    auto card = rectangle({0, 0, 10, 10});
    auto inner = rectangle({0, 0, 5, 5});
    card->appendChild(inner);
    scene.root().appendChild(card);
    SceneDelta delta;
    scene.update(delta);
    const NodeId cardNode = card->node();
    const NodeId innerNode = inner->node();
    const std::uint64_t cardReference = card->reference();

    // A change before the removal is not sent.
    inner->setColor({0, 0, 1, 1});
    card->removeFromParent();
    EXPECT_EQ(card->scene(), nullptr);
    EXPECT_EQ(inner->scene(), nullptr);
    EXPECT_EQ(inner->node(), NoNode);
    EXPECT_EQ(scene.itemCount(), 1u);
    delta.clear();
    scene.update(delta);
    const auto destroyed = entriesOf(delta, SceneDelta::Kind::Destroy);
    ASSERT_EQ(destroyed.size(), 2u);
    EXPECT_EQ(destroyed[0].node, innerNode);
    EXPECT_EQ(destroyed[1].node, cardNode);
    EXPECT_EQ(entriesOf(delta, SceneDelta::Kind::Children).size(), 1u);
    EXPECT_EQ(entriesOf(delta, SceneDelta::Kind::Paint).size(), 0u);

    // Back in: the ids are reused (their Destroy was sent), the references are not.
    scene.root().appendChild(card);
    EXPECT_TRUE(card->node() == cardNode || card->node() == innerNode);
    EXPECT_GT(card->reference(), cardReference);
    EXPECT_EQ(scene.findReference(card->reference()), card.get());
    EXPECT_EQ(scene.findReference(cardReference), nullptr);

    // Into another scene: out of this one.
    Scene other;
    other.root().appendChild(card);
    EXPECT_EQ(card->scene(), &other);
    EXPECT_EQ(inner->scene(), &other);
    EXPECT_EQ(scene.itemCount(), 1u);
    EXPECT_FALSE(scene.root().appendChild(other.rootItem()));
}

TEST(SceneTests, DeltasRebuildTheTree)
{
    // The render thread's copy, fed by the deltas, matches the items.
    Scene scene;
    SceneGraph graph;
    auto card = rectangle({10, 10, 80, 40});
    auto inner = rectangle({4, 4, 10, 10});
    card->appendChild(inner);
    scene.root().appendChild(card);
    SceneDelta delta;
    scene.update(delta);
    graph.apply(delta);
    EXPECT_EQ(graph.nodeCount(), 3u);
    EXPECT_EQ(graph.root(), scene.root().node());
    const SceneGraph::Node* node = graph.node(card->node());
    ASSERT_NE(node, nullptr);
    EXPECT_EQ(node->children, (std::vector<NodeId>{inner->node()}));
    EXPECT_EQ(node->properties.transform, Transform::translation(10, 10));
    EXPECT_EQ(node->paint.boxes().size(), 1u);

    card->removeFromParent();
    delta.clear();
    scene.update(delta);
    graph.apply(delta);
    EXPECT_EQ(graph.nodeCount(), 1u);
    EXPECT_TRUE(graph.node(graph.root())->children.empty());
}

TEST(TextItemTests, TheTextGivesTheImplicitSize)
{
    auto text = std::make_shared<Text>();
    text->setText("Hello, world");
    // Outside a scene: no fonts, no size.
    EXPECT_EQ(text->implicitWidth(), 0);

    Scene scene(&testFonts());
    scene.root().appendChild(text);
    const float natural = text->implicitWidth();
    EXPECT_GT(natural, 40);
    EXPECT_GT(text->height(), 10);
    EXPECT_EQ(text->width(), natural);
    EXPECT_FALSE(text->isElided());

    // A narrower width wraps (implicit height grows) or elides.
    const float lineHeight = text->height();
    text->setWrap(TextWrap::Word);
    text->setWidth(natural / 2);
    EXPECT_EQ(text->implicitWidth(), natural);
    EXPECT_GT(text->height(), lineHeight * 1.5f);
    text->setWrap(TextWrap::None);
    text->setElide(TextElide::End);
    EXPECT_TRUE(text->isElided());
    EXPECT_EQ(text->height(), lineHeight);

    // A change of the text is laid out before the frame, and painted.
    SceneDelta delta;
    scene.update(delta);
    text->setText("Hi");
    delta.clear();
    scene.update(delta);
    ASSERT_EQ(entriesOf(delta, SceneDelta::Kind::Paint).size(), 1u);
    EXPECT_FALSE(delta.paint(entriesOf(delta, SceneDelta::Kind::Paint)[0]).glyphs().empty());
    EXPECT_FALSE(text->isElided());
}

TEST(TextItemTests, VerticalAlignmentMovesTheLines)
{
    Scene scene(&testFonts());
    auto text = std::make_shared<Text>();
    text->setText("A");
    text->setHeight(100);
    text->setVerticalAlignment(VerticalAlignment::Bottom);
    scene.root().appendChild(text);
    SceneDelta delta;
    scene.update(delta);
    const auto paints = entriesOf(delta, SceneDelta::Kind::Paint);
    float baseline = 0;

    for (const auto& entry : paints) {
        if (entry.node == text->node()) {
            baseline = delta.paint(entry).glyphs()[0].position.y;
        }
    }

    EXPECT_GT(baseline, 90);
    EXPECT_LE(baseline, 100);
}

TEST(TreeDumpTests, OneLinePerItem)
{
    Scene scene(&testFonts());
    scene.setSize({320, 200});
    auto card = rectangle({16, 16, 200, 120}, "card");
    card->setRadius(8);
    card->setClip(true);
    card->setColor(Color::rgb(0x3366ff));
    auto title = std::make_shared<Text>();
    title->setText("Say \"hi\"\non two lines");
    title->setPosition({12, 8});
    card->appendChild(title);
    auto elided = std::make_shared<Text>();
    elided->setText("A text that does not fit in the card and is elided at its end");
    elided->setElide(TextElide::End);
    elided->setPosition({12, 60});
    elided->setWidth(100);
    card->appendChild(elided);
    auto hidden = rectangle({0, 0, 10, 10}, "hidden");
    hidden->setVisible(false);
    hidden->appendChild(rectangle({1, 1, 2, 2}));
    card->appendChild(hidden);
    auto clipped = rectangle({300, 0, 10, 10}, "clipped");
    clipped->setEnabled(false);
    card->appendChild(clipped);
    auto turned = rectangle({240, 40, 20, 10}, "turned");
    turned->setRotation(90);
    turned->setOpacity(0.5f);
    turned->setZ(2);
    scene.root().appendChild(card);
    scene.root().appendChild(turned);

    EXPECT_EQ(dumpTree(scene.root()),
              "@1 Item [0,0 320x200]\n"
              "  @2 Rectangle #card [16,16 200x120]\n"
              "    @3 Text \"Say \\\"hi\\\"\\non two lines\" [28,24 79.53x33.88]\n"
              "    @4 Text \"A text that does not fit in the card and is elided at its en…\" [28,76 100x16.94] elided\n"
              "    @5 Rectangle #hidden [16,16 10x10] hidden\n"
              "      @6 Rectangle [17,17 2x2] hidden\n"
              "    @7 Rectangle #clipped [316,16 10x10] disabled offscreen\n"
              "  @8 Rectangle #turned [245,35 10x20]\n");

    TreeDumpOptions options;
    options.onlyVisible = true;
    options.properties = true;
    options.maximumText = 10;
    EXPECT_EQ(dumpTree(scene.root(), options),
              "@1 Item [0,0 320x200]\n"
              "  @2 Rectangle #card [16,16 200x120] clip=true color=#3366ff radius=8\n"
              "    @3 Text \"Say \\\"hi\\\"\\no…\" [28,24 79.53x33.88]\n"
              "    @4 Text \"A text tha…\" [28,76 100x16.94] elided elide=end\n"
              "  @8 Rectangle #turned [245,35 10x20] z=2 opacity=0.5 rotation=90 color=#ffffff\n");

    // A subtree, and an item outside a scene (no reference).
    EXPECT_EQ(dumpTree(*turned), "@8 Rectangle #turned [245,35 10x20]\n");
    auto alone = rectangle({1, 2, 3, 4});
    EXPECT_EQ(dumpTree(*alone), "Rectangle [1,2 3x4]\n");
}

TEST(TreeDumpTests, NumbersAndColors)
{
    EXPECT_EQ(formatNumber(12), "12");
    EXPECT_EQ(formatNumber(-0.001f), "0");
    EXPECT_EQ(formatNumber(0.5f), "0.5");
    EXPECT_EQ(formatNumber(10.0f / 3), "3.33");
    EXPECT_EQ(formatNumber(-2.25f), "-2.25");
    EXPECT_EQ(formatColor(Color::rgb(0x3366ff)), "#3366ff");
    EXPECT_EQ(formatColor({1, 0, 0, 0.5f}), "#ff000080");
}

} // namespace ikizama::gui::tests

namespace ikizama::gui::tests {

TEST(SceneTests, Benchmark)
{
    // The cost of the frames of 10,000 items (IKIZAMA_GUI_BENCHMARK=1; numbers in the notes of U07): the first frame,
    // a frame where one item changed, and the render thread's side (the delta applied, the graph flattened).
    if (std::getenv("IKIZAMA_GUI_BENCHMARK") == nullptr) {
        GTEST_SKIP() << "IKIZAMA_GUI_BENCHMARK=1 runs it";
    }

    using Clock = std::chrono::steady_clock;
    const auto microseconds = [](Clock::duration duration) {
        return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
    };
    Scene scene(&testFonts());
    scene.setSize({1920, 1080});
    std::vector<std::shared_ptr<Rectangle>> items;
    auto start = Clock::now();

    for (int row = 0; row < 100; ++row) {
        auto line = std::make_shared<Item>();
        line->setY(float(row) * 10);

        for (int column = 0; column < 100; ++column) {
            auto item = rectangle({float(column) * 19, 0, 16, 8});
            item->setRadius(2);
            line->appendChild(item);
            items.push_back(std::move(item));
        }

        scene.root().appendChild(line);
    }

    const auto built = Clock::now() - start;
    SceneDelta delta;
    SceneGraph graph;
    RenderList list;
    start = Clock::now();
    scene.update(delta);
    const auto firstUpdate = Clock::now() - start;
    start = Clock::now();
    graph.apply(delta);
    graph.render(list);
    const auto firstRender = Clock::now() - start;

    constexpr int Frames = 100;
    start = Clock::now();

    for (int frame = 0; frame < Frames; ++frame) {
        items[std::size_t(frame * 37 % 10000)]->setColor({float(frame % 2), 0, 0, 1});
        delta.clear();
        scene.update(delta);
    }

    const auto changeUpdate = (Clock::now() - start) / Frames;
    start = Clock::now();

    for (int frame = 0; frame < Frames; ++frame) {
        graph.render(list);
    }

    const auto flatten = (Clock::now() - start) / Frames;
    std::printf(
        "10100 items: built %lld us, first update %lld us, first apply+render %lld us, one change %lld us, "
        "flatten %lld us\n",
        (long long)microseconds(built),
        (long long)microseconds(firstUpdate),
        (long long)microseconds(firstRender),
        (long long)microseconds(changeUpdate),
        (long long)microseconds(flatten));
    EXPECT_EQ(list.boxes().size(), 10000u);
}

} // namespace ikizama::gui::tests
