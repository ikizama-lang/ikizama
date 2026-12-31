// U08: a panel laid out by anchors, a ColumnLayout, a RowLayout, a GridLayout and a Flow, drawn through the whole way
// of a frame and compared with reference images (references/layout/), left to right and mirrored.
#include "items/layouts.h"
#include "items/positioners.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "rendertest.h"
#include "textfonts.h"

namespace ikizama::gui::tests {

namespace {

class LayoutRenderTests : public RenderTest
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

const Color Ink{0.1f, 0.12f, 0.16f, 1};

template <typename T>
std::shared_ptr<T> add(Item& parent, std::shared_ptr<T> child)
{
    parent.appendChild(child);
    return child;
}

std::shared_ptr<Rectangle> shape(Item& parent, Size size, Color color, float radius)
{
    auto item = add(parent, std::make_shared<Rectangle>());
    item->setSize(size);
    item->setColor(color);
    item->setRadius(radius);
    return item;
}

std::shared_ptr<Text> label(Item& parent, std::string content)
{
    auto item = add(parent, std::make_shared<Text>());
    item->setText(std::move(content));
    item->setColor(Ink);
    item->setFontSize(13);
    return item;
}

void panel(Scene& scene, LayoutDirection direction)
{
    scene.setSize({320, 200});
    scene.root().setLayoutDirection(direction);
    auto card = add(scene.root(), std::make_shared<Rectangle>());
    card->setAnchors(Anchors::fill(nullptr, 8));
    card->setColor(Color::rgb(0xeef1f6));
    card->setRadius(8);

    auto column = add(*card, std::make_shared<ColumnLayout>());
    column->setAnchors(Anchors::fill(nullptr, 12));
    column->setSpacing(10);

    auto toolbar = add(*column, std::make_shared<RowLayout>());
    toolbar->setSpacing(6);
    shape(*toolbar, {16, 16}, Color::rgb(0x3366ff), 4);
    auto title = label(*toolbar, "Settings");
    title->setFontWeight(600);
    LayoutProperties fill;
    fill.fillWidth = true;
    title->setLayoutProperties(fill);
    shape(*toolbar, {24, 16}, Color::rgb(0xff8833), 8);

    auto form = add(*column, std::make_shared<GridLayout>());
    form->setColumns(2);
    form->setColumnSpacing(8);
    form->setRowSpacing(6);

    for (const char* name : {"Name", "Language"}) {
        label(*form, name);
        auto field = shape(*form, {0, 20}, {1, 1, 1, 1}, 4);
        field->setBorder(1, Color::rgb(0xb8c0cc));
        field->setLayoutProperties(fill);
    }

    auto chips = add(*column, std::make_shared<Flow>());
    chips->setSpacing(4);
    chips->setLayoutProperties(fill);

    for (const float width : {40.0f, 56.0f, 32.0f, 64.0f, 48.0f, 36.0f, 52.0f, 44.0f}) {
        shape(*chips, {width, 14}, Color::rgb(0x33aa66), 7);
    }

    // What is left of the column, at the bottom.
    auto filler = add(*column, std::make_shared<Item>());
    LayoutProperties fillBoth;
    fillBoth.fillHeight = true;
    filler->setLayoutProperties(fillBoth);
    auto footer = add(*column, std::make_shared<Row>());
    footer->setSpacing(6);
    LayoutProperties end;
    end.horizontalAlignment = Alignment::End;
    footer->setLayoutProperties(end);
    shape(*footer, {48, 18}, Color::rgb(0xb8c0cc), 9);
    shape(*footer, {48, 18}, Color::rgb(0x3366ff), 9);
}

} // namespace

TEST_F(LayoutRenderTests, Panel)
{
    Scene scene(&testFonts());
    panel(scene, LayoutDirection::LeftToRight);
    expectReference(draw(scene), "layout/panel");
}

TEST_F(LayoutRenderTests, PanelRightToLeft)
{
    Scene scene(&testFonts());
    panel(scene, LayoutDirection::RightToLeft);
    expectReference(draw(scene), "layout/panel-rtl");
}

} // namespace ikizama::gui::tests
