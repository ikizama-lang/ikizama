// U03: the render list and the part of the renderer that needs no GPU: batches, clips, snapping, radii, colors.
#include "render/batcher.h"
#include "render/renderlist.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstring>
#include <numbers>

namespace ikizama::gui::tests {

namespace {

PreparedFrame prepare(const RenderList& list, int width = 200, int height = 100, float scale = 1, bool stencil = true)
{
    PreparedFrame frame;
    prepareFrame(list, {width, height, scale, stencil}, frame);
    return frame;
}

Box solid(Rect rect)
{
    return {rect, {}, {1, 0, 0, 1}};
}

} // namespace

TEST(RenderListTests, TransformsCompose)
{
    RenderList list;
    list.pushTransform(Transform::translation(10, 20));
    list.pushTransform(Transform::scaling(2, 3));
    const Point point = list.transform().apply({1, 1});
    EXPECT_FLOAT_EQ(point.x, 12);
    EXPECT_FLOAT_EQ(point.y, 23);
    list.drawBox(solid({0, 0, 1, 1}));
    list.popTransform();
    list.popTransform();
    // A pop too many is ignored.
    list.popTransform();
    EXPECT_EQ(list.transform(), Transform{});
    ASSERT_EQ(list.commands().size(), 1u);
    EXPECT_EQ(list.transforms()[list.commands()[0].transform],
              Transform::translation(10, 20) * Transform::scaling(2, 3));
}

TEST(RenderListTests, RotationIsClockwise)
{
    // On the screen y goes down: a quarter turn takes the x axis to the y axis.
    const Point point = Transform::rotation(float(std::numbers::pi / 2)).apply({1, 0});
    EXPECT_NEAR(point.x, 0, 1e-6);
    EXPECT_NEAR(point.y, 1, 1e-6);
}

TEST(RenderListTests, StopsAreClampedAndOrdered)
{
    RenderList list;
    const std::array stops{GradientStop{-1, {}}, GradientStop{0.6f, {}}, GradientStop{0.3f, {}}, GradientStop{2, {}}};
    const GradientId id = list.addGradient(Gradient::linear({0, 0}, {1, 0}), stops);
    ASSERT_EQ(id, 0u);
    ASSERT_EQ(list.gradients()[0].stopCount, 4u);
    EXPECT_FLOAT_EQ(list.stops()[0].offset, 0);
    EXPECT_FLOAT_EQ(list.stops()[1].offset, 0.6f);
    EXPECT_FLOAT_EQ(list.stops()[2].offset, 0.6f);
    EXPECT_FLOAT_EQ(list.stops()[3].offset, 1);
}

TEST(RenderListTests, ClearKeepsNothingButMemory)
{
    RenderList list;
    list.pushTransform(Transform::translation(1, 1));
    list.pushClip({0, 0, 10, 10});
    list.drawBox(solid({0, 0, 1, 1}));
    list.clear();
    EXPECT_TRUE(list.empty());
    EXPECT_EQ(list.transform(), Transform{});
    // The clip of before is not open any more.
    list.popClip();
    EXPECT_TRUE(list.empty());
}

TEST(BatcherTests, RadiiFitLikeCss)
{
    const CornerRadii fitted = fitRadii({30, 30, 10, -5}, 40, 100);
    // 30 + 30 > 40: everything × 2/3.
    EXPECT_FLOAT_EQ(fitted.topLeft, 20);
    EXPECT_FLOAT_EQ(fitted.topRight, 20);
    EXPECT_FLOAT_EQ(fitted.bottomRight, 10.0f * 2 / 3);
    EXPECT_FLOAT_EQ(fitted.bottomLeft, 0);
    EXPECT_EQ(fitRadii(CornerRadii::all(5), 40, 100), CornerRadii::all(5));
}

TEST(BatcherTests, ManyBoxesAreOneBatch)
{
    RenderList list;
    const std::array stops{GradientStop{0, {1, 0, 0, 1}}, GradientStop{1, {0, 0, 1, 1}}};
    const GradientId gradient = list.addGradient(Gradient::linear({0, 0}, {10, 0}), stops);

    for (int index = 0; index < 1000; ++index) {
        // All inside the target (whatever the rotation), so none is left out.
        list.pushTransform(Transform::translation(float(50 + index % 100), 50) * Transform::rotation(float(index)));
        Box box = solid({0, 0, 10, 10});
        box.radii = CornerRadii::all(float(index % 4));

        if (index % 3 == 0) {
            box.gradient = gradient;
        }

        list.drawBox(box);
        list.drawShadow({{0, 0, 5, 5}, {}, {0, 0, 0, 0.5f}, {1, 1}, 4, 0});
        list.popTransform();
    }

    const PreparedFrame frame = prepare(list);
    EXPECT_EQ(frame.instances.size(), 2000u);
    ASSERT_EQ(frame.batches.size(), 1u);
    EXPECT_EQ(frame.batches[0].instanceCount, 2000u);
    EXPECT_EQ(frame.stops.size(), 2u);
    EXPECT_FALSE(frame.usesStencil);
}

TEST(BatcherTests, InvisibleAndOutsideShapesAreLeftOut)
{
    RenderList list;
    list.drawBox(solid({300, 10, 10, 10}));                     // outside the target
    list.drawBox({{10, 10, 10, 10}, {}, Color::transparent()}); // nothing to draw
    list.drawBox(solid({10, 10, 0, 10}));                       // empty
    list.drawShadow({{10, 10, 10, 10}, {}, Color::transparent(), {}, 4});
    list.drawShadow({{210, 10, 10, 10}, {}, {0, 0, 0, 1}, {}, 20}); // its blur reaches the target
    const PreparedFrame frame = prepare(list);
    ASSERT_EQ(frame.instances.size(), 1u);
    EXPECT_EQ(frame.instances[0].info[0], std::uint32_t(InstanceKind::OuterShadow));
}

TEST(BatcherTests, RectangularClipIsAScissor)
{
    RenderList list;
    list.drawBox(solid({0, 0, 10, 10}));
    list.pushClip({10.4f, 20.6f, 50, 30});
    list.drawBox(solid({0, 0, 100, 100}));
    list.drawBox(solid({0, 0, 100, 100}));
    list.pushClip({0, 0, 30, 100});
    list.drawBox(solid({0, 0, 100, 100}));
    list.popClip();
    list.popClip();
    list.drawBox(solid({0, 0, 10, 10}));
    const PreparedFrame frame = prepare(list);
    EXPECT_FALSE(frame.usesStencil);
    ASSERT_EQ(frame.batches.size(), 4u);
    EXPECT_EQ(frame.batches[0].scissor, (PixelRect{0, 0, 200, 100}));
    EXPECT_EQ(frame.batches[1].scissor, (PixelRect{10, 21, 50, 30}));
    EXPECT_EQ(frame.batches[1].instanceCount, 2u);
    EXPECT_EQ(frame.batches[2].scissor, (PixelRect{10, 21, 20, 30}));
    EXPECT_EQ(frame.batches[3].scissor, (PixelRect{0, 0, 200, 100}));
}

TEST(BatcherTests, ScissorFollowsTheScale)
{
    RenderList list;
    list.pushClip({10, 10, 20, 20});
    list.drawBox(solid({0, 0, 100, 100}));
    const PreparedFrame frame = prepare(list, 200, 100, 1.5f);
    ASSERT_EQ(frame.batches.size(), 1u);
    EXPECT_EQ(frame.batches[0].scissor, (PixelRect{15, 15, 30, 30}));
}

TEST(BatcherTests, EmptyClipHidesItsContent)
{
    RenderList list;
    list.pushClip({0, 0, 0, 10});
    list.drawBox(solid({0, 0, 100, 100}));
    list.pushClip({0, 0, 10, 10}, CornerRadii::all(2));
    list.drawBox(solid({0, 0, 100, 100}));
    list.popClip();
    list.popClip();
    list.drawBox(solid({0, 0, 10, 10}));
    const PreparedFrame frame = prepare(list);
    EXPECT_FALSE(frame.usesStencil);
    ASSERT_EQ(frame.batches.size(), 1u);
    EXPECT_EQ(frame.instances.size(), 1u);
}

TEST(BatcherTests, RoundedAndTransformedClipsUseTheStencil)
{
    RenderList list;
    list.pushClip({10, 10, 100, 60}, CornerRadii::all(8));
    list.drawBox(solid({0, 0, 200, 100}));
    list.pushTransform(Transform::rotation(0.3f));
    list.pushClip({20, 20, 40, 40});
    list.drawBox(solid({0, 0, 200, 100}));
    list.popClip();
    list.popTransform();
    list.drawBox(solid({0, 0, 200, 100}));
    list.popClip();
    list.drawBox(solid({0, 0, 200, 100}));
    const PreparedFrame frame = prepare(list);
    EXPECT_TRUE(frame.usesStencil);
    const std::array expected{std::pair{BatchKind::ClipIncrement, 0},
                              std::pair{BatchKind::Draw, 1},
                              std::pair{BatchKind::ClipIncrement, 1},
                              std::pair{BatchKind::Draw, 2},
                              std::pair{BatchKind::ClipDecrement, 2},
                              std::pair{BatchKind::Draw, 1},
                              std::pair{BatchKind::ClipDecrement, 1},
                              std::pair{BatchKind::Draw, 0}};
    ASSERT_EQ(frame.batches.size(), expected.size());

    for (std::size_t index = 0; index < expected.size(); ++index) {
        EXPECT_EQ(frame.batches[index].kind, expected[index].first) << index;
        EXPECT_EQ(frame.batches[index].stencilReference, expected[index].second) << index;
    }

    // The content of a stencil clip is scissored to its bounding box too.
    EXPECT_EQ(frame.batches[1].scissor, (PixelRect{10, 10, 100, 60}));
    EXPECT_EQ(frame.instances[frame.batches[0].firstInstance].info[0], std::uint32_t(InstanceKind::Clip));
    // The pop draws the same shape as the push.
    EXPECT_EQ(std::memcmp(&frame.instances[frame.batches[0].firstInstance],
                          &frame.instances[frame.batches[6].firstInstance],
                          sizeof(BoxInstance)),
              0);
}

TEST(BatcherTests, WithoutStencilClipsUseTheirBounds)
{
    RenderList list;
    list.pushClip({10, 10, 100, 60}, CornerRadii::all(8));
    list.drawBox(solid({0, 0, 200, 100}));
    list.popClip();
    const PreparedFrame frame = prepare(list, 200, 100, 1, false);
    EXPECT_FALSE(frame.usesStencil);
    ASSERT_EQ(frame.batches.size(), 1u);
    EXPECT_EQ(frame.batches[0].scissor, (PixelRect{10, 10, 100, 60}));
}

TEST(BatcherTests, BoxesSnapToPixels)
{
    RenderList list;
    Box box = solid({10.2f, 5.4f, 20.5f, 0.3f});
    box.border = {1, 1, 2, 0.2f};
    box.borderColor = {0, 0, 0, 1};
    list.drawBox(box);
    box.snap = false;
    list.drawBox(box);
    const PreparedFrame frame = prepare(list, 200, 100, 1.5f);
    ASSERT_EQ(frame.instances.size(), 2u);
    const BoxInstance& snapped = frame.instances[0];
    const auto pixel = [](float value) {
        return value * 1.5f;
    };
    // The edges on whole pixels: 15.3 → 15, 46.05 → 46; 8.1 → 8, and a box thinner than a pixel keeps one.
    EXPECT_FLOAT_EQ(pixel(snapped.rect[0]), 15);
    EXPECT_FLOAT_EQ(pixel(snapped.rect[0] + snapped.rect[2]), 46);
    EXPECT_FLOAT_EQ(pixel(snapped.rect[1]), 8);
    EXPECT_FLOAT_EQ(pixel(snapped.rect[3]), 1);
    // Border widths rounded down to whole pixels, one at least: 1.5 → 1, 3 → 3, 0.3 → 1.
    EXPECT_FLOAT_EQ(pixel(snapped.edges[0]), 1);
    EXPECT_FLOAT_EQ(pixel(snapped.edges[2]), 3);
    EXPECT_FLOAT_EQ(pixel(snapped.edges[3]), 1);
    EXPECT_FLOAT_EQ(frame.instances[1].rect[0], 10.2f);
    EXPECT_FLOAT_EQ(frame.instances[1].edges[3], 0.2f);
    // The scale of the display is in the transform of the instance.
    EXPECT_FLOAT_EQ(snapped.linear[0], 1.5f);
    EXPECT_FLOAT_EQ(snapped.linear[3], 1.5f);
}

TEST(BatcherTests, GradientStopsInTheirSpace)
{
    float out[4];
    colorInSpace({1, 1, 1, 0.5f}, ColorSpace::Oklab, out);
    EXPECT_NEAR(out[0], 0.5f, 1e-4);
    EXPECT_NEAR(out[1], 0, 1e-4);
    EXPECT_NEAR(out[2], 0, 1e-4);
    EXPECT_FLOAT_EQ(out[3], 0.5f);
    colorInSpace({0.5f, 0, 1, 1}, ColorSpace::LinearSrgb, out);
    EXPECT_NEAR(out[0], 0.2140f, 1e-3);
    EXPECT_FLOAT_EQ(out[2], 1);
    colorInSpace({0.5f, 0.25f, 1, 0.5f}, ColorSpace::Srgb, out);
    EXPECT_FLOAT_EQ(out[0], 0.25f);
    EXPECT_FLOAT_EQ(out[1], 0.125f);

    RenderList list;
    const std::array one{GradientStop{0.5f, {0, 1, 0, 1}}};
    Box box = solid({0, 0, 10, 10});
    box.gradient = list.addGradient(Gradient::radial({5, 5}, 5, 5), one);
    list.drawBox(box);
    const PreparedFrame frame = prepare(list);
    ASSERT_EQ(frame.instances.size(), 1u);
    // One stop: a solid fill of its color.
    EXPECT_EQ(frame.instances[0].info[0] >> 4 & 15, std::uint32_t(InstanceFill::Solid));
    EXPECT_FLOAT_EQ(frame.instances[0].fill[1], 1);
}

} // namespace ikizama::gui::tests
