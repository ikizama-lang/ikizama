// U08: the layout without a GPU: anchors, positioners (Row, Column, Flow), layouts (RowLayout, ColumnLayout,
// GridLayout), the implicit sizes, right to left, the minimal invalidation (one pass per frame, only the subtree
// touched), the textual tree and the insertion positions of the visual editor (DU15).
#include "items/layouts.h"
#include "items/positioners.h"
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
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

std::shared_ptr<Rectangle> box(float width, float height, std::string name = {})
{
    auto item = std::make_shared<Rectangle>();
    item->setSize({width, height});
    item->setName(std::move(name));
    return item;
}

// An item without a size of its own.
std::shared_ptr<Rectangle> blank(std::string name = {})
{
    auto item = std::make_shared<Rectangle>();
    item->setName(std::move(name));
    return item;
}

template <typename T>
std::shared_ptr<T> add(Item& parent, std::shared_ptr<T> child)
{
    parent.appendChild(child);
    return child;
}

LayoutProperties fillWidth()
{
    LayoutProperties properties;
    properties.fillWidth = true;
    return properties;
}

// A layout that counts its passes.
template <typename Base>
class Counted : public Base
{
public:
    int polishes = 0;
    int arranges = 0;

protected:
    void polish() override
    {
        ++polishes;
        Base::polish();
    }
    void arrange() override
    {
        ++arranges;
        Base::arrange();
    }
};

} // namespace

// Anchors.

TEST(AnchorTests, FillTheParentWithMargins)
{
    Scene scene;
    scene.setSize({300, 200});
    auto item = add(scene.root(), box(10, 10));
    item->setAnchors(Anchors::fill(nullptr, 8));
    scene.updateLayout();
    EXPECT_EQ(item->geometry(), (Rect{8, 8, 284, 184}));
    EXPECT_TRUE(item->hasAssignedWidth());
    EXPECT_EQ(item->explicitWidth(), 10);

    // It follows the parent.
    scene.setSize({400, 100});
    scene.updateLayout();
    EXPECT_EQ(item->geometry(), (Rect{8, 8, 384, 84}));

    // A margin of its own.
    Anchors anchors = item->anchors();
    anchors.leftMargin = 20.0F;
    item->setAnchors(anchors);
    scene.updateLayout();
    EXPECT_EQ(item->geometry(), (Rect{20, 8, 372, 84}));

    // Without anchors: back to the size set, where it was.
    item->setAnchors({});
    scene.updateLayout();
    EXPECT_FALSE(item->hasAssignedWidth());
    EXPECT_EQ(item->geometry(), (Rect{20, 8, 10, 10}));
}

TEST(AnchorTests, SiblingsAndCenters)
{
    Scene scene;
    scene.setSize({300, 200});
    // Added before what they are anchored to: the anchors are resolved siblings first.
    auto badge = add(scene.root(), box(20, 10, "badge"));
    auto body = add(scene.root(), box(100, 0, "body"));
    auto header = add(scene.root(), box(0, 40, "header"));

    Anchors anchors;
    anchors.left = AnchorLine::ofParent(AnchorEdge::Left);
    anchors.right = AnchorLine::ofParent(AnchorEdge::Right);
    anchors.top = AnchorLine::ofParent(AnchorEdge::Top);
    header->setAnchors(anchors);

    anchors = {};
    anchors.top = AnchorLine::of(header, AnchorEdge::Bottom);
    anchors.bottom = AnchorLine::ofParent(AnchorEdge::Bottom);
    anchors.right = AnchorLine::ofParent(AnchorEdge::Right);
    anchors.margins = 4;
    body->setAnchors(anchors);

    anchors = Anchors::centerIn(body);
    anchors.horizontalCenterOffset = 10;
    badge->setAnchors(anchors);

    scene.updateLayout();
    EXPECT_EQ(header->geometry(), (Rect{0, 0, 300, 40}));
    EXPECT_EQ(body->geometry(), (Rect{196, 44, 100, 152}));
    EXPECT_EQ(badge->geometry(), (Rect{246 - 10 + 10, 115, 20, 10}));

    // A change of the header moves the body, and the badge with it.
    header->setHeight(60);
    scene.updateLayout();
    EXPECT_EQ(body->geometry(), (Rect{196, 64, 100, 132}));
    EXPECT_EQ(badge->geometry(), (Rect{246, 125, 20, 10}));
}

TEST(AnchorTests, AnEdgeAndTheCenterSetTheSize)
{
    Scene scene;
    scene.setSize({200, 100});
    auto item = add(scene.root(), box(10, 10));
    Anchors anchors;
    anchors.left = AnchorLine::ofParent(AnchorEdge::Left);
    anchors.leftMargin = 20.0F;
    anchors.horizontalCenter = AnchorLine::ofParent(AnchorEdge::HorizontalCenter);
    anchors.bottom = AnchorLine::ofParent(AnchorEdge::Bottom);
    anchors.verticalCenter = AnchorLine::ofParent(AnchorEdge::VerticalCenter);
    item->setAnchors(anchors);
    scene.updateLayout();
    EXPECT_EQ(item->geometry(), (Rect{20, 0, 160, 100}));
}

TEST(AnchorTests, OnlyTheParentAndTheSiblings)
{
    Scene scene;
    scene.setSize({200, 100});
    auto other = add(scene.root(), box(50, 50));
    other->setPosition({100, 30});
    auto nephew = add(*other, box(10, 10));
    auto item = add(scene.root(), box(10, 10));
    item->setPosition({5, 6});
    Anchors anchors;
    // Not a sibling.
    anchors.left = AnchorLine::of(nephew, AnchorEdge::Right);
    // An edge of the other axis.
    anchors.top = AnchorLine::ofParent(AnchorEdge::Left);
    item->setAnchors(anchors);
    scene.updateLayout();
    EXPECT_EQ(item->geometry(), (Rect{5, 6, 10, 10}));

    // A sibling that goes away.
    anchors = {};
    anchors.left = AnchorLine::of(other, AnchorEdge::Right);
    item->setAnchors(anchors);
    scene.updateLayout();
    EXPECT_EQ(item->x(), 150);
    scene.root().removeChild(*other);
    other.reset();
    nephew.reset();
    item->setX(7);
    scene.updateLayout();
    EXPECT_EQ(item->x(), 7);
}

TEST(AnchorTests, Baselines)
{
    Scene scene(&testFonts());
    scene.setSize({300, 100});
    auto title = add(scene.root(), std::make_shared<Text>());
    title->setText("Title");
    title->setFontSize(32);
    title->setPosition({10, 20});
    auto note = add(scene.root(), std::make_shared<Text>());
    note->setText("note");
    Anchors anchors;
    anchors.left = AnchorLine::of(title, AnchorEdge::Right);
    anchors.baseline = AnchorLine::of(title, AnchorEdge::Baseline);
    anchors.leftMargin = 8.0F;
    note->setAnchors(anchors);
    scene.updateLayout();
    EXPECT_GT(title->baselineOffset(), note->baselineOffset());
    EXPECT_NEAR(note->y() + note->baselineOffset(), title->y() + title->baselineOffset(), 1e-3f);
    EXPECT_FLOAT_EQ(note->x(), title->x() + title->width() + 8);
}

TEST(AnchorTests, LoopsAreReported)
{
    Scene scene;
    std::vector<std::string> warnings;
    scene.setOnWarning([&](std::string_view message) { warnings.emplace_back(message); });
    scene.setSize({200, 100});
    auto a = add(scene.root(), box(10, 10));
    auto b = add(scene.root(), box(10, 10));
    Anchors anchors;
    anchors.left = AnchorLine::of(b, AnchorEdge::Right);
    a->setAnchors(anchors);
    anchors.left = AnchorLine::of(a, AnchorEdge::Right);
    b->setAnchors(anchors);
    scene.updateLayout();
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("anchor loop"), std::string::npos);
}

TEST(AnchorTests, MirroredRightToLeft)
{
    Scene scene;
    scene.setSize({300, 100});
    auto item = add(scene.root(), box(50, 10));
    Anchors anchors;
    anchors.left = AnchorLine::ofParent(AnchorEdge::Left);
    anchors.leftMargin = 10.0F;
    item->setAnchors(anchors);
    auto centered = add(scene.root(), box(20, 10));
    anchors = {};
    anchors.horizontalCenter = AnchorLine::ofParent(AnchorEdge::HorizontalCenter);
    anchors.horizontalCenterOffset = 30;
    centered->setAnchors(anchors);
    scene.updateLayout();
    EXPECT_EQ(item->x(), 10);
    EXPECT_EQ(centered->x(), 170);

    // The left anchor is the right one, its margin too; the offset of the center turns.
    scene.root().setLayoutDirection(LayoutDirection::RightToLeft);
    scene.updateLayout();
    EXPECT_TRUE(item->isMirrored());
    EXPECT_EQ(item->x(), 240);
    EXPECT_EQ(centered->x(), 110);

    // An item can keep its own direction.
    item->setLayoutDirection(LayoutDirection::LeftToRight);
    scene.updateLayout();
    EXPECT_EQ(item->x(), 10);
}

TEST(AnchorTests, TheParentAnchorsFollowTheItem)
{
    Scene scene;
    scene.setSize({300, 200});
    auto first = add(scene.root(), box(100, 50));
    auto second = add(scene.root(), box(40, 60));
    second->setPosition({150, 0});
    auto item = add(*first, blank());
    item->setAnchors(Anchors::fill());
    scene.updateLayout();
    EXPECT_EQ(item->geometry(), (Rect{0, 0, 100, 50}));
    second->appendChild(item);
    scene.updateLayout();
    EXPECT_EQ(item->geometry(), (Rect{0, 0, 40, 60}));
}

// Positioners.

TEST(PositionerTests, RowPutsTheChildrenSideBySide)
{
    Scene scene;
    scene.setSize({300, 200});
    auto row = add(scene.root(), std::make_shared<Row>());
    row->setSpacing(4);
    row->setPadding({1, 2, 3, 4});
    auto a = add(*row, box(10, 20));
    auto b = add(*row, box(30, 10));
    auto hidden = add(*row, box(50, 50));
    hidden->setVisible(false);
    auto c = add(*row, box(20, 30));
    scene.updateLayout();
    EXPECT_EQ(row->geometry(), (Rect{0, 0, 72, 36}));
    EXPECT_EQ(a->geometry(), (Rect{1, 2, 10, 20}));
    EXPECT_EQ(b->geometry(), (Rect{15, 2, 30, 10}));
    EXPECT_EQ(c->geometry(), (Rect{49, 2, 20, 30}));

    row->setAlignment(Alignment::Center);
    scene.updateLayout();
    EXPECT_EQ(a->y(), 7);
    EXPECT_EQ(b->y(), 12);
    row->setAlignment(Alignment::End);
    scene.updateLayout();
    EXPECT_EQ(b->y(), 22);

    // The size of a child moves the others and the size of the row.
    b->setWidth(40);
    hidden->setVisible(true);
    scene.updateLayout();
    EXPECT_EQ(row->width(), 136);
    EXPECT_EQ(c->x(), 113);

    // Right to left: from the right of the row.
    hidden->setVisible(false);
    b->setWidth(30);
    row->setLayoutDirection(LayoutDirection::RightToLeft);
    scene.updateLayout();
    EXPECT_EQ(a->x(), 59);
    EXPECT_EQ(b->x(), 25);
    EXPECT_EQ(c->x(), 1);
}

TEST(PositionerTests, ColumnStacksTheChildren)
{
    Scene scene;
    scene.setSize({300, 200});
    auto column = add(scene.root(), std::make_shared<Column>());
    column->setSpacing(5);
    auto a = add(*column, box(10, 20));
    auto b = add(*column, box(30, 10));
    scene.updateLayout();
    EXPECT_EQ(column->geometry(), (Rect{0, 0, 30, 35}));
    EXPECT_EQ(a->geometry(), (Rect{0, 0, 10, 20}));
    EXPECT_EQ(b->geometry(), (Rect{0, 25, 30, 10}));

    column->setAlignment(Alignment::Center);
    scene.updateLayout();
    EXPECT_EQ(a->x(), 10);
    column->setAlignment(Alignment::Start);
    column->setLayoutDirection(LayoutDirection::RightToLeft);
    scene.updateLayout();
    EXPECT_EQ(a->x(), 20);
    EXPECT_EQ(b->x(), 0);

    // A width set: the alignment in it.
    column->setWidth(100);
    column->setAlignment(Alignment::End);
    scene.updateLayout();
    EXPECT_EQ(a->x(), 0);
    column->setLayoutDirection(LayoutDirection::LeftToRight);
    scene.updateLayout();
    EXPECT_EQ(a->x(), 90);
}

TEST(PositionerTests, FlowWrapsItsChildren)
{
    Scene scene;
    scene.setSize({300, 200});
    auto flow = add(scene.root(), std::make_shared<Flow>());
    flow->setSpacing(10);
    auto a = add(*flow, box(40, 10));
    auto b = add(*flow, box(40, 20));
    auto c = add(*flow, box(40, 10));
    auto d = add(*flow, box(90, 5));

    // Without a width: one row.
    scene.updateLayout();
    EXPECT_EQ(flow->geometry(), (Rect{0, 0, 240, 20}));
    EXPECT_EQ(d->x(), 150);

    flow->setWidth(100);
    scene.updateLayout();
    EXPECT_EQ(a->geometry(), (Rect{0, 0, 40, 10}));
    EXPECT_EQ(b->geometry(), (Rect{50, 0, 40, 20}));
    EXPECT_EQ(c->geometry(), (Rect{0, 30, 40, 10}));
    EXPECT_EQ(d->geometry(), (Rect{0, 50, 90, 5}));
    EXPECT_EQ(flow->implicitWidth(), 240);
    EXPECT_EQ(flow->height(), 55);

    // Right to left: the rows fill from the right.
    flow->setLayoutDirection(LayoutDirection::RightToLeft);
    scene.updateLayout();
    EXPECT_EQ(a->x(), 60);
    EXPECT_EQ(b->x(), 10);
    EXPECT_EQ(d->x(), 10);

    // In columns, wrapped at the height.
    flow->setLayoutDirection(LayoutDirection::Inherit);
    flow->setFlow(FlowDirection::TopToBottom);
    flow->setHeight(40);
    scene.updateLayout();
    EXPECT_EQ(a->geometry(), (Rect{0, 0, 40, 10}));
    EXPECT_EQ(b->geometry(), (Rect{0, 20, 40, 20}));
    EXPECT_EQ(c->geometry(), (Rect{50, 0, 40, 10}));
    EXPECT_EQ(d->geometry(), (Rect{50, 20, 90, 5}));
    EXPECT_EQ(flow->implicitWidth(), 140);
}

TEST(PositionerTests, TextsGiveTheirSizes)
{
    Scene scene(&testFonts());
    scene.setSize({300, 200});
    auto row = add(scene.root(), std::make_shared<Row>());
    auto first = add(*row, std::make_shared<Text>());
    first->setText("First");
    auto second = add(*row, std::make_shared<Text>());
    second->setText("Second");
    scene.updateLayout();
    EXPECT_GT(first->width(), 0);
    EXPECT_FLOAT_EQ(second->x(), first->width());
    EXPECT_FLOAT_EQ(row->width(), first->width() + second->width());

    // A longer text moves the next one.
    const float before = second->x();
    first->setText("First, longer");
    scene.updateLayout();
    EXPECT_GT(second->x(), before);
    EXPECT_FLOAT_EQ(second->x(), first->width());
}

// Layouts.

TEST(LayoutTests, RowLayoutFillsAndKeepsThePreferredSizes)
{
    Scene scene;
    scene.setSize({400, 200});
    auto layout = add(scene.root(), std::make_shared<RowLayout>());
    layout->setSize({300, 50});
    layout->setSpacing(10);
    auto a = add(*layout, box(50, 20));
    auto b = add(*layout, blank());
    LayoutProperties properties = fillWidth();
    properties.fillHeight = true;
    b->setLayoutProperties(properties);
    auto c = add(*layout, blank());
    c->setHeight(10);
    properties = fillWidth();
    properties.horizontalStretch = 2;
    properties.maximumWidth = 100.0F;
    c->setLayoutProperties(properties);
    scene.updateLayout();
    // 230 left: 1 part for b, 2 for c up to its maximum, the rest to b.
    EXPECT_EQ(a->geometry(), (Rect{0, 15, 50, 20}));
    EXPECT_EQ(b->geometry(), (Rect{60, 0, 130, 50}));
    EXPECT_EQ(c->geometry(), (Rect{200, 20, 100, 10}));
    EXPECT_EQ(layout->columns().size(), 3u);
}

TEST(LayoutTests, ImplicitSizeAndConstraints)
{
    Scene scene;
    scene.setSize({400, 200});
    auto layout = add(scene.root(), std::make_shared<RowLayout>());
    layout->setSpacing(10);
    layout->setPadding(Padding::all(5));
    add(*layout, box(50, 20));
    auto b = add(*layout, blank());
    LayoutProperties properties = fillWidth();
    properties.minimumWidth = 30.0F;
    b->setLayoutProperties(properties);
    scene.updateLayout();
    EXPECT_EQ(layout->geometry(), (Rect{0, 0, 100, 30}));
    const SizeConstraints constraints = layout->sizeConstraints();
    EXPECT_EQ(constraints.minimum, (Size{50, 10}));
    EXPECT_EQ(constraints.maximum, (Size{Unlimited, 30}));
    EXPECT_TRUE(constraints.fillWidth);
    EXPECT_TRUE(constraints.fillHeight);

    // Empty: its padding.
    auto empty = add(scene.root(), std::make_shared<GridLayout>());
    empty->setPadding({1, 2, 3, 4});
    scene.updateLayout();
    EXPECT_EQ(empty->geometry(), (Rect{0, 0, 4, 6}));
    EXPECT_EQ(empty->sizeConstraints().maximum, (Size{4, 6}));
}

TEST(LayoutTests, ShortSpaceShrinksTowardTheMinimums)
{
    Scene scene;
    scene.setSize({400, 200});
    auto layout = add(scene.root(), std::make_shared<RowLayout>());
    layout->setWidth(100);
    auto a = add(*layout, box(100, 10));
    LayoutProperties properties;
    properties.minimumWidth = 50.0F;
    a->setLayoutProperties(properties);
    auto b = add(*layout, box(50, 10));
    scene.updateLayout();
    EXPECT_EQ(a->width(), 75);
    EXPECT_EQ(b->width(), 25);
    EXPECT_EQ(b->x(), 75);

    // Below the minimums: the minimums, out of the layout.
    layout->setWidth(20);
    scene.updateLayout();
    EXPECT_EQ(a->width(), 50);
    EXPECT_EQ(b->width(), 0);
}

TEST(LayoutTests, TheMinimumWinsOverTheMaximum)
{
    Scene scene;
    scene.setSize({400, 200});
    auto layout = add(scene.root(), std::make_shared<RowLayout>());
    layout->setWidth(300);
    auto item = add(*layout, blank());
    LayoutProperties properties = fillWidth();
    properties.minimumWidth = 80.0F;
    properties.maximumWidth = 50.0F;
    item->setLayoutProperties(properties);
    scene.updateLayout();
    EXPECT_EQ(item->width(), 80);
}

TEST(LayoutTests, TheWidthSetIsThePreferredOne)
{
    Scene scene;
    scene.setSize({400, 200});
    auto layout = add(scene.root(), std::make_shared<RowLayout>());
    layout->setWidth(200);
    auto item = add(*layout, box(70, 10));
    scene.updateLayout();
    EXPECT_EQ(item->width(), 70);
    item->setLayoutProperties(fillWidth());
    scene.updateLayout();
    EXPECT_EQ(item->width(), 200);
    EXPECT_EQ(item->explicitWidth(), 70);
    EXPECT_TRUE(item->hasAssignedWidth());

    // A preferred width wins over the width set.
    LayoutProperties properties;
    properties.preferredWidth = 40.0F;
    item->setLayoutProperties(properties);
    scene.updateLayout();
    EXPECT_EQ(item->width(), 40);

    // Out of the layout: its own width again.
    layout->removeChild(*item);
    EXPECT_FALSE(item->hasAssignedWidth());
    EXPECT_EQ(item->width(), 70);
}

TEST(LayoutTests, ColumnLayoutWithMarginsAndAlignments)
{
    Scene scene;
    scene.setSize({400, 200});
    auto layout = add(scene.root(), std::make_shared<ColumnLayout>());
    layout->setWidth(100);
    auto a = add(*layout, box(40, 10));
    LayoutProperties properties;
    properties.margins = 5;
    a->setLayoutProperties(properties);
    auto b = add(*layout, box(30, 10));
    properties = {};
    properties.topMargin = 3.0F;
    b->setLayoutProperties(properties);
    scene.updateLayout();
    EXPECT_EQ(layout->height(), 33);
    EXPECT_EQ(a->geometry(), (Rect{5, 5, 40, 10}));
    EXPECT_EQ(b->geometry(), (Rect{0, 23, 30, 10}));

    properties = a->layoutProperties();
    properties.horizontalAlignment = Alignment::End;
    a->setLayoutProperties(properties);
    scene.updateLayout();
    EXPECT_EQ(a->x(), 55);
    properties.horizontalAlignment = Alignment::Center;
    a->setLayoutProperties(properties);
    scene.updateLayout();
    EXPECT_EQ(a->x(), 30);

    // Mirrored: Start is the right.
    layout->setLayoutDirection(LayoutDirection::RightToLeft);
    scene.updateLayout();
    EXPECT_EQ(b->x(), 70);
}

TEST(LayoutTests, GridPlacesTheChildrenInCells)
{
    Scene scene;
    scene.setSize({400, 200});
    auto grid = add(scene.root(), std::make_shared<GridLayout>());
    grid->setColumns(3);
    std::vector<std::shared_ptr<Rectangle>> items;

    for (int index = 0; index < 5; ++index) {
        items.push_back(add(*grid, box(10, 10)));
    }

    LayoutProperties properties;
    properties.columnSpan = 2;
    items[0]->setLayoutProperties(properties);
    properties = {};
    properties.row = 2;
    properties.column = 1;
    items[3]->setLayoutProperties(properties);
    scene.updateLayout();
    EXPECT_EQ(items[0]->geometry(), (Rect{0, 0, 10, 10}));
    EXPECT_EQ(items[1]->geometry(), (Rect{20, 0, 10, 10}));
    EXPECT_EQ(items[2]->geometry(), (Rect{0, 10, 10, 10}));
    EXPECT_EQ(items[3]->geometry(), (Rect{10, 20, 10, 10}));
    EXPECT_EQ(items[4]->geometry(), (Rect{20, 20, 10, 10}));
    EXPECT_EQ(grid->geometry(), (Rect{0, 0, 30, 30}));

    // Top to bottom, two rows.
    grid->setFlow(GridFlow::TopToBottom);
    grid->setRows(2);

    for (const auto& item : items) {
        item->setLayoutProperties({});
    }

    items[4]->setVisible(false);
    scene.updateLayout();
    EXPECT_EQ(items[0]->geometry(), (Rect{0, 0, 10, 10}));
    EXPECT_EQ(items[1]->geometry(), (Rect{0, 10, 10, 10}));
    EXPECT_EQ(items[2]->geometry(), (Rect{10, 0, 10, 10}));
    EXPECT_EQ(items[3]->geometry(), (Rect{10, 10, 10, 10}));
}

TEST(LayoutTests, GridSizesItsColumnsAndRows)
{
    Scene scene;
    scene.setSize({400, 200});
    auto grid = add(scene.root(), std::make_shared<GridLayout>());
    grid->setColumns(2);
    grid->setWidth(200);
    grid->setColumnSpacing(10);
    grid->setRowSpacing(5);
    auto label = add(*grid, box(60, 20));
    auto field = add(*grid, blank());
    field->setHeight(20);
    field->setLayoutProperties(fillWidth());
    auto shortLabel = add(*grid, box(40, 20));
    LayoutProperties properties;
    properties.horizontalAlignment = Alignment::End;
    shortLabel->setLayoutProperties(properties);
    auto tall = add(*grid, blank());
    tall->setHeight(30);
    tall->setLayoutProperties(fillWidth());
    scene.updateLayout();
    EXPECT_EQ(label->geometry(), (Rect{0, 0, 60, 20}));
    EXPECT_EQ(field->geometry(), (Rect{70, 0, 130, 20}));
    EXPECT_EQ(shortLabel->geometry(), (Rect{20, 30, 40, 20}));
    EXPECT_EQ(tall->geometry(), (Rect{70, 25, 130, 30}));
    ASSERT_EQ(grid->rows().size(), 2u);
    EXPECT_EQ(grid->rows()[1].start, 25);
    EXPECT_EQ(grid->height(), 55);

    // Mirrored: the columns from the right.
    grid->setLayoutDirection(LayoutDirection::RightToLeft);
    scene.updateLayout();
    EXPECT_EQ(label->geometry(), (Rect{140, 0, 60, 20}));
    EXPECT_EQ(field->geometry(), (Rect{0, 0, 130, 20}));
    EXPECT_EQ(shortLabel->x(), 140);
}

TEST(LayoutTests, ASpanningChildWidensItsColumns)
{
    Scene scene;
    scene.setSize({400, 200});
    auto grid = add(scene.root(), std::make_shared<GridLayout>());
    grid->setColumns(2);
    add(*grid, box(30, 10));
    auto second = add(*grid, box(30, 10));
    auto wide = add(*grid, box(100, 10));
    LayoutProperties properties;
    properties.columnSpan = 2;
    wide->setLayoutProperties(properties);
    scene.updateLayout();
    EXPECT_EQ(grid->width(), 100);
    EXPECT_EQ(second->x(), 50);
    EXPECT_EQ(wide->geometry(), (Rect{0, 10, 100, 10}));
}

TEST(LayoutTests, RowLayoutRightToLeft)
{
    Scene scene;
    scene.setSize({400, 200});
    scene.root().setLayoutDirection(LayoutDirection::RightToLeft);
    auto layout = add(scene.root(), std::make_shared<RowLayout>());
    layout->setSize({300, 20});
    layout->setSpacing(10);
    auto a = add(*layout, box(50, 20));
    auto b = add(*layout, box(30, 20));
    scene.updateLayout();
    EXPECT_EQ(a->x(), 250);
    EXPECT_EQ(b->x(), 210);
}

TEST(LayoutTests, NestedLayoutsFillByDefault)
{
    Scene scene;
    scene.setSize({400, 300});
    auto column = add(scene.root(), std::make_shared<ColumnLayout>());
    column->setAnchors(Anchors::fill(nullptr, 10));
    auto row = add(*column, std::make_shared<RowLayout>());
    auto wide = add(*row, blank());
    wide->setHeight(30);
    wide->setLayoutProperties(fillWidth());
    auto small = add(*column, box(20, 20));
    scene.updateLayout();
    EXPECT_EQ(column->geometry(), (Rect{10, 10, 380, 280}));
    // The row fills the width; its height cannot pass what its children take.
    EXPECT_EQ(row->geometry(), (Rect{0, 0, 380, 30}));
    EXPECT_EQ(wide->geometry(), (Rect{0, 0, 380, 30}));
    EXPECT_EQ(small->geometry(), (Rect{0, 30, 20, 20}));

    // A size of the window goes down the layouts.
    scene.setSize({200, 300});
    scene.updateLayout();
    EXPECT_EQ(wide->width(), 180);
}

TEST(LayoutTests, AWrappedTextTakesTheHeightOfItsWidth)
{
    Scene scene(&testFonts());
    scene.setSize({400, 400});
    auto column = add(scene.root(), std::make_shared<ColumnLayout>());
    column->setWidth(120);
    auto text = add(*column, std::make_shared<Text>());
    text->setText("A text long enough to wrap on a few lines in the column");
    text->setWrap(TextWrap::Word);
    text->setLayoutProperties(fillWidth());
    auto after = add(*column, box(10, 10));
    scene.updateLayout();
    EXPECT_EQ(text->width(), 120);
    EXPECT_GE(text->layout().lines.size(), 3u);
    EXPECT_FLOAT_EQ(text->height(), text->layout().size.height);
    EXPECT_FLOAT_EQ(after->y(), text->height());
    EXPECT_FLOAT_EQ(column->height(), text->height() + 10);

    // Wider: fewer lines, and the rest follows.
    column->setWidth(400);
    scene.updateLayout();
    EXPECT_EQ(text->layout().lines.size(), 1u);
    EXPECT_FLOAT_EQ(after->y(), text->height());
}

TEST(LayoutTests, TextsKeepTheirNaturalWidth)
{
    Scene scene(&testFonts());
    scene.setSize({400, 400});
    auto layout = add(scene.root(), std::make_shared<RowLayout>());
    auto text = add(*layout, std::make_shared<Text>());
    text->setText("A label on one line");
    scene.updateLayout();
    // Its width given by the layout is its natural width: it stays on one line.
    EXPECT_TRUE(text->hasAssignedWidth());
    EXPECT_EQ(text->layout().lines.size(), 1u);
    EXPECT_FLOAT_EQ(layout->width(), text->implicitWidth());
}

// The invalidation: a change lays out its subtree and the ancestors it changes, once per frame.

TEST(LayoutInvalidationTests, OnlyTheSubtreeTouchedIsLaidOut)
{
    Scene scene;
    scene.setSize({400, 300});
    auto column = add(scene.root(), std::make_shared<Counted<ColumnLayout>>());
    column->setAnchors(Anchors::fill());
    auto first = add(*column, std::make_shared<Counted<RowLayout>>());
    auto second = add(*column, std::make_shared<Counted<RowLayout>>());
    std::vector<std::shared_ptr<Rectangle>> boxes;

    for (int index = 0; index < 3; ++index) {
        boxes.push_back(add(*first, box(20, 20)));
        add(*second, box(20, 20));
    }

    SceneDelta delta;
    scene.update(delta);
    const auto reset = [&] {
        for (Counted<RowLayout>* row : {first.get(), second.get()}) {
            row->polishes = 0;
            row->arranges = 0;
        }

        column->polishes = 0;
        column->arranges = 0;
    };

    // Nothing changed: nothing to do.
    reset();
    delta.clear();
    scene.update(delta);
    EXPECT_EQ(first->arranges + second->arranges + column->arranges, 0);
    EXPECT_TRUE(delta.entries().empty());

    // A color: no layout.
    reset();
    boxes[0]->setColor(Color::rgb(0xff0000));
    scene.update(delta);
    EXPECT_EQ(first->polishes + first->arranges + column->arranges, 0);

    // Many changes in a row of the first row: one pass of it; the column measures it again but the second row has
    // nothing to do.
    reset();
    boxes[0]->setWidth(30);
    boxes[1]->setWidth(30);
    boxes[2]->setHeight(40);
    scene.update(delta);
    EXPECT_EQ(first->polishes, 1);
    EXPECT_EQ(first->arranges, 1);
    EXPECT_EQ(column->arranges, 1);
    EXPECT_EQ(second->polishes, 0);
    EXPECT_EQ(second->arranges, 0);
    EXPECT_EQ(boxes[2]->x(), 60);
    EXPECT_EQ(second->y(), 40);
}

TEST(LayoutInvalidationTests, Benchmark)
{
    // The cost of the layout of 10,000 items in 100 RowLayouts in a ColumnLayout (IKIZAMA_GUI_BENCHMARK=1; numbers in
    // the notes of U08): the first layout, a frame where one child changed its width, a frame where the window
    // changed its size (everything arranged again).
    if (std::getenv("IKIZAMA_GUI_BENCHMARK") == nullptr) {
        GTEST_SKIP() << "IKIZAMA_GUI_BENCHMARK=1 runs it";
    }

    using Clock = std::chrono::steady_clock;
    const auto microseconds = [](Clock::duration duration) {
        return (long long)std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
    };
    Scene scene;
    scene.setSize({1920, 1080});
    auto column = add(scene.root(), std::make_shared<ColumnLayout>());
    column->setAnchors(Anchors::fill());
    column->setSpacing(2);
    std::vector<std::shared_ptr<Rectangle>> items;

    for (int row = 0; row < 100; ++row) {
        auto line = add(*column, std::make_shared<RowLayout>());
        line->setSpacing(3);

        for (int index = 0; index < 100; ++index) {
            auto item = add(*line, box(16, 8));

            if (index % 10 == 0) {
                item->setLayoutProperties(fillWidth());
            }

            items.push_back(std::move(item));
        }
    }

    SceneDelta delta;
    auto start = Clock::now();
    scene.update(delta);
    const auto first = Clock::now() - start;

    constexpr int Frames = 100;
    start = Clock::now();

    for (int frame = 0; frame < Frames; ++frame) {
        items[std::size_t(frame * 37 % 10000)]->setWidth(float(16 + frame % 2));
        delta.clear();
        scene.update(delta);
    }

    const auto change = (Clock::now() - start) / Frames;
    start = Clock::now();

    for (int frame = 0; frame < Frames; ++frame) {
        scene.setSize({float(1920 - frame % 2), 1080});
        delta.clear();
        scene.update(delta);
    }

    const auto resize = (Clock::now() - start) / Frames;
    std::printf("10000 items in layouts: first update %lld us, one width %lld us, window resized %lld us\n",
                microseconds(first),
                microseconds(change),
                microseconds(resize));
    EXPECT_GT(items.back()->x(), 1800);
}

// The textual tree.

TEST(LayoutTreeTests, TheTreeShowsTheLayoutProperties)
{
    Scene scene;
    scene.setSize({200, 100});
    auto layout = add(scene.root(), std::make_shared<RowLayout>());
    layout->setName("toolbar");
    layout->setAnchors(Anchors::fill(nullptr, 4));
    layout->setSpacing(6);
    auto icon = add(*layout, box(16, 16, "icon"));
    auto title = add(*layout, blank("title"));
    LayoutProperties properties = fillWidth();
    properties.minimumWidth = 20.0F;
    properties.horizontalAlignment = Alignment::Center;
    title->setLayoutProperties(properties);
    title->setHeight(10);
    auto badge = add(scene.root(), box(8, 8, "badge"));
    Anchors anchors;
    anchors.right = AnchorLine::of(layout, AnchorEdge::Right);
    anchors.top = AnchorLine::ofParent(AnchorEdge::Top);
    anchors.rightMargin = 2.0F;
    badge->setAnchors(anchors);
    auto grid = add(scene.root(), std::make_shared<GridLayout>());
    grid->setColumns(2);
    grid->setRowSpacing(3);
    grid->setPadding({1, 2, 1, 2});
    grid->setLayoutDirection(LayoutDirection::RightToLeft);
    scene.updateLayout();
    TreeDumpOptions options;
    options.properties = true;
    EXPECT_EQ(dumpTree(scene.root(), options),
              "@1 Item [0,0 200x100]\n"
              "  @2 RowLayout #toolbar [4,4 192x92] spacing=6 anchors=fill:parent anchors.margins=4\n"
              "    @3 Rectangle #icon [4,42 16x16] color=#ffffff\n"
              "    @4 Rectangle #title [26,45 170x10] color=#ffffff layout.fillWidth=true layout.minimumWidth=20 "
              "layout.horizontalAlignment=center\n"
              "  @5 Rectangle #badge [186,0 8x8] color=#ffffff anchors=right:#toolbar.right,top:parent.top "
              "anchors.rightMargin=2\n"
              "  @6 GridLayout [0,0 2x4] layoutDirection=rtl padding=1,2,1,2 columns=2 rowSpacing=3\n");
}

// Where an item dropped at a point would go (DU15).

TEST(InsertionTests, AmongTheChildrenOfARow)
{
    Scene scene;
    scene.setSize({200, 100});
    auto row = add(scene.root(), std::make_shared<Row>());
    row->setSpacing(10);
    add(*row, box(20, 10));
    auto hidden = add(*row, box(20, 10));
    hidden->setVisible(false);
    add(*row, box(20, 10));
    add(*row, box(20, 10));
    scene.updateLayout();

    Insertion insertion = row->insertionAt({5, 5});
    EXPECT_EQ(insertion.kind, Insertion::Kind::Index);
    EXPECT_EQ(insertion.index, 0u);
    EXPECT_EQ(insertion.highlight, (Rect{-1, 0, 2, 10}));
    insertion = row->insertionAt({25, 5});
    EXPECT_EQ(insertion.index, 2u);
    EXPECT_EQ(insertion.highlight, (Rect{24, 0, 2, 10}));
    insertion = row->insertionAt({90, 5});
    EXPECT_EQ(insertion.index, 4u);
    EXPECT_EQ(insertion.highlight, (Rect{79, 0, 2, 10}));

    // Mirrored: the first child is at the right.
    row->setLayoutDirection(LayoutDirection::RightToLeft);
    scene.updateLayout();
    EXPECT_EQ(row->insertionAt({75, 5}).index, 0u);
    EXPECT_EQ(row->insertionAt({5, 5}).index, 4u);

    // An empty column: at its start.
    auto column = add(scene.root(), std::make_shared<ColumnLayout>());
    column->setPadding(Padding::all(4));
    column->setWidth(50);
    scene.updateLayout();
    insertion = column->insertionAt({10, 10});
    EXPECT_EQ(insertion.index, 0u);
    EXPECT_EQ(insertion.highlight, (Rect{4, 3, 42, 2}));
}

TEST(InsertionTests, InTheLinesOfAFlow)
{
    Scene scene;
    scene.setSize({200, 100});
    auto flow = add(scene.root(), std::make_shared<Flow>());
    flow->setWidth(100);
    flow->setSpacing(10);
    add(*flow, box(40, 10));
    add(*flow, box(40, 20));
    add(*flow, box(40, 10));
    add(*flow, box(90, 5));
    scene.updateLayout();
    // In the second line (y 30–40), after its only child: before the first child of the third line.
    Insertion insertion = flow->insertionAt({70, 35});
    EXPECT_EQ(insertion.index, 3u);
    EXPECT_EQ(insertion.highlight, (Rect{39, 30, 2, 10}));
    // Between the two children of the first line.
    insertion = flow->insertionAt({48, 2});
    EXPECT_EQ(insertion.index, 1u);
    EXPECT_EQ(insertion.highlight, (Rect{44, 0, 2, 20}));
    // Under the last line: the nearest, the last.
    EXPECT_EQ(flow->insertionAt({95, 90}).index, 4u);
}

TEST(InsertionTests, InTheCellsOfAGrid)
{
    Scene scene;
    scene.setSize({200, 100});
    auto grid = add(scene.root(), std::make_shared<GridLayout>());
    grid->setColumns(2);
    grid->setColumnSpacing(10);

    for (int index = 0; index < 3; ++index) {
        add(*grid, box(20, 10));
    }

    scene.updateLayout();
    Insertion insertion = grid->insertionAt({35, 15});
    EXPECT_EQ(insertion.kind, Insertion::Kind::Cell);
    EXPECT_EQ(insertion.row, 1);
    EXPECT_EQ(insertion.column, 1);
    EXPECT_EQ(insertion.highlight, (Rect{30, 10, 20, 10}));
    // Past the last column of a grid of two: the last one; under the last row: a new row.
    insertion = grid->insertionAt({90, 40});
    EXPECT_EQ(insertion.column, 1);
    EXPECT_EQ(insertion.row, 2);
    EXPECT_EQ(insertion.highlight, (Rect{30, 20, 20, 2}));
}

TEST(InsertionTests, AnItemPlacesFreely)
{
    Item item;
    const Insertion insertion = item.insertionAt({12, 34});
    EXPECT_EQ(insertion.kind, Insertion::Kind::Position);
    EXPECT_EQ(insertion.position, (Point{12, 34}));
}

// U21: the pages on top of each other: one shown, which fills the stack, as large as the largest of them.
TEST(LayoutTests, StackLayoutShowsOnePage)
{
    Scene scene;
    auto stack = std::make_shared<StackLayout>();
    scene.root().appendChild(stack);
    const auto first = add(*stack, box(100, 20, "first"));
    const auto second = add(*stack, box(40, 60, "second"));
    scene.updateLayout();
    EXPECT_EQ(stack->implicitWidth(), 100);
    EXPECT_EQ(stack->implicitHeight(), 60);
    EXPECT_TRUE(first->isVisible());
    EXPECT_FALSE(second->isVisible());
    EXPECT_EQ(first->geometry(), (Rect{0, 0, 100, 60}));

    stack->setCurrentIndex(1);
    stack->setSize({300, 200});
    scene.updateLayout();
    EXPECT_FALSE(first->isVisible());
    EXPECT_EQ(second->geometry(), (Rect{0, 0, 300, 200}));
    // The pages added and removed keep one shown, by its place.
    const auto third = add(*stack, box(10, 10, "third"));
    EXPECT_FALSE(third->isVisible());
    stack->removeChild(*first);
    EXPECT_TRUE(third->isVisible());
    EXPECT_FALSE(second->isVisible());
    // No such page: none.
    stack->setCurrentIndex(-1);
    EXPECT_FALSE(second->isVisible() || third->isVisible());
    scene.updateLayout();
}

} // namespace ikizama::gui::tests
