// U07: trees of primitives drawn through the whole way of a frame (items → scene → delta → scene graph → render
// list → renderer), offscreen, compared with reference images (references/items/).
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "rendertest.h"
#include "textfonts.h"

namespace ikizama::gui::tests {

namespace {

class ItemRenderTests : public RenderTest
{
protected:
    Image draw(Scene& scene, float scale = 1)
    {
        SceneDelta delta;
        scene.update(delta);
        m_graph.apply(delta);
        RenderList list;
        m_graph.render(list);
        return render(list, scene.size().width, scene.size().height, scale);
    }

    SceneGraph m_graph;
};

std::shared_ptr<Rectangle> box(Item& parent, Rect geometry, Color color)
{
    auto item = std::make_shared<Rectangle>();
    item->setPosition({geometry.x, geometry.y});
    item->setSize({geometry.width, geometry.height});
    item->setColor(color);
    parent.appendChild(item);
    return item;
}

std::shared_ptr<Text> text(Item& parent, Point position, std::string content)
{
    auto item = std::make_shared<Text>();
    item->setPosition(position);
    item->setText(std::move(content));
    item->setColor({0.1f, 0.12f, 0.16f, 1});
    parent.appendChild(item);
    return item;
}

const Color Blue = Color::rgb(0x3366ff);
const Color Orange = Color::rgb(0xff8833);
const Color Green = Color::rgb(0x33aa66);

// Rectangles: radii, borders, gradients, shadows; opacity (no group opacity), z, a rotation, a scale, a rounded clip.
void shapes(Scene& scene)
{
    scene.setSize({320, 200});
    Item& root = scene.root();
    auto card = box(root, {12, 12, 90, 60}, {1, 1, 1, 1});
    card->setRadius(10);
    card->setBorder(1, {0, 0, 0, 0.2f});
    card->setShadows({{{0, 0, 0, 0.3f}, {0, 4}, 10, 0, false}});
    auto gradient = box(root, {116, 12, 90, 60}, {});
    gradient->setRadii({20, 0, 20, 0});
    gradient->setGradient(Gradient::linear({0, 0}, {90, 0}), {{0, Blue}, {1, Orange}});
    auto inset = box(root, {220, 12, 88, 60}, {0.95f, 0.95f, 0.97f, 1});
    inset->setRadius(30);
    inset->setShadows({{{0, 0, 0, 0.5f}, {2, 2}, 6, 0, true}});

    // Half opaque, the two children show through each other; the later child is under the first by its z.
    auto faded = std::make_shared<Item>();
    faded->setPosition({12, 90});
    faded->setOpacity(0.5f);
    root.appendChild(faded);
    auto over = box(*faded, {0, 0, 50, 50}, Blue);
    over->setZ(1);
    box(*faded, {25, 25, 50, 50}, Orange);

    auto turned = box(root, {120, 100, 60, 30}, Green);
    turned->setRotation(30);
    auto grown = box(root, {200, 110, 20, 20}, Blue);
    grown->setScale(1.5f);
    grown->setTransformOrigin(TransformOrigin::TopLeft);

    // The children clipped to the rounded corners; the shadow of the clipping rectangle stays.
    auto clipping = box(root, {250, 100, 60, 80}, {1, 1, 1, 1});
    clipping->setRadius(16);
    clipping->setClip(true);
    clipping->setShadows({{{0, 0, 0, 0.4f}, {0, 3}, 8, 0, false}});
    box(*clipping, {-10, -10, 40, 100}, Orange);
}

} // namespace

TEST_F(ItemRenderTests, Shapes)
{
    Scene scene;
    shapes(scene);
    expectReference(draw(scene), "items/shapes");
}

TEST_F(ItemRenderTests, ShapesAtTwiceTheScale)
{
    Scene scene;
    shapes(scene);
    expectReference(draw(scene, 2), "items/shapes@2x");
}

TEST_F(ItemRenderTests, Texts)
{
    Scene scene(&testFonts());
    scene.setSize({320, 200});
    Item& root = scene.root();
    text(root, {12, 10}, "A plain text");
    auto bold = text(root, {12, 32}, "Bold and italic");
    bold->setFontWeight(700);
    bold->setItalic(true);
    bold->setFontSize(18);

    // Aligned in a width, elided, wrapped, centered in a box.
    const TextAlignment alignments[] = {TextAlignment::Left, TextAlignment::Center, TextAlignment::Right};
    float y = 62;

    for (const TextAlignment alignment : alignments) {
        auto frame = box(root, {12, y, 140, 20}, {0.9f, 0.92f, 0.97f, 1});
        auto aligned = text(*frame, {0, 0}, "Aligned");
        aligned->setWidth(140);
        aligned->setAlignment(alignment);
        y += 24;
    }

    auto elided = text(root, {12, 140}, "A text too long for its width, elided at the end");
    elided->setWidth(140);
    elided->setElide(TextElide::End);
    auto wrapped = text(root, {170, 10}, "A longer text that wraps on more lines in its width, at the words.");
    wrapped->setWidth(140);
    wrapped->setWrap(TextWrap::Word);
    auto button = box(root, {170, 120, 140, 40}, Blue);
    button->setRadius(8);
    auto label = text(*button, {0, 0}, "Centered");
    label->setColor({1, 1, 1, 1});
    label->setSize({140, 40});
    label->setAlignment(TextAlignment::Center);
    label->setVerticalAlignment(VerticalAlignment::Center);
    // A turned text item.
    auto turned = text(root, {20, 170}, "Turned");
    turned->setRotation(-10);
    expectReference(draw(scene), "items/texts");
}

TEST_F(ItemRenderTests, AChangeRedrawsFromTheGraph)
{
    // A frame after another: the graph keeps what did not change.
    Scene scene;
    scene.setSize({40, 20});
    auto first = box(scene.root(), {0, 0, 20, 20}, {1, 0, 0, 1});
    auto second = box(scene.root(), {20, 0, 20, 20}, {0, 0, 1, 1});
    Image image = draw(scene);
    expectPixel(image, 5, 5, {1, 0, 0, 1});
    expectPixel(image, 25, 5, {0, 0, 1, 1});
    second->setColor({0, 1, 0, 1});
    first->setVisible(false);
    image = draw(scene);
    expectPixel(image, 5, 5, {0.96f, 0.96f, 0.98f, 1});
    expectPixel(image, 25, 5, {0, 1, 0, 1});
}

} // namespace ikizama::gui::tests
