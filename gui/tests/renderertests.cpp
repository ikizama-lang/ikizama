// U03: the renderer on a GPU device: shapes, borders, gradients, shadows, clips and transforms drawn offscreen and
// compared with reference images (lavapipe), at the scales 1, 1.5 and 2; a few exact pixels besides.
#include "rendertest.h"

#include <array>
#include <numbers>

namespace ikizama::gui::tests {

namespace {

const Color Background{0.96f, 0.96f, 0.98f, 1};
const Color Ink{0.13f, 0.14f, 0.18f, 1};
const Color Accent{0.20f, 0.45f, 0.95f, 1};
const Color Coral{0.98f, 0.45f, 0.35f, 1};

} // namespace

class RendererTests : public RenderTest
{
};

namespace {

// Radii (equal, per corner, larger than the box), borders (uniform, per side, with radii), at any scale.
void shapes(RenderList& list)
{
    list.drawBox({{8, 8, 40, 30}, {}, Accent});
    list.drawBox({{56, 8, 40, 30}, CornerRadii::all(8), Accent});
    list.drawBox({{104, 8, 40, 30}, {0, 15, 4, 10}, Coral});
    list.drawBox({{152, 8, 40, 30}, CornerRadii::all(100), Coral});
    list.drawBox({{8, 46, 40, 30}, {}, {1, 1, 1, 1}, NoGradient, BorderWidths::all(1), Ink});
    list.drawBox({{56, 46, 40, 30}, CornerRadii::all(8), {1, 1, 1, 1}, NoGradient, BorderWidths::all(3), Accent});
    list.drawBox({{104, 46, 40, 30}, CornerRadii::all(10), Color::transparent(), NoGradient, {1, 4, 8, 2}, Ink});
    list.drawBox({{152, 46, 40, 30},
                  CornerRadii::all(15),
                  Coral.withAlpha(0.5f),
                  NoGradient,
                  BorderWidths::all(2),
                  Ink.withAlpha(0.5f)});
    // A hairline: thinner than a pixel, snapped to one.
    list.drawBox({{8, 84, 184, 0.25f}, {}, Ink});
}

} // namespace

TEST_F(RendererTests, Shapes)
{
    RenderList list;
    shapes(list);
    expectReference(render(list, 200, 90), "renderer/shapes");
    EXPECT_EQ(m_renderer->statistics().batches, 1u);
    EXPECT_EQ(m_renderer->statistics().instances, 9u);
}

TEST_F(RendererTests, ShapesAtTheScalesOfTheDisplay)
{
    RenderList list;
    shapes(list);
    expectReference(render(list, 200, 90, 1.5f), "renderer/shapes@1.5x");
    expectReference(render(list, 200, 90, 2), "renderer/shapes@2x");
}

TEST_F(RendererTests, SnappedBoxesHaveSharpEdges)
{
    RenderList list;
    list.drawBox({{3.3f, 2.6f, 10.2f, 5.1f}, {}, Ink});
    list.drawBox({{3.3f, 12, 10.2f, 5}, {}, {1, 1, 1, 1}, NoGradient, BorderWidths::all(1), Accent});

    for (const float scale : {1.0f, 1.25f, 1.5f, 2.0f}) {
        const Image image = render(list, 20, 20, scale);
        int partial = 0;

        for (int y = 0; y < image.height; ++y) {
            for (int x = 0; x < image.width; ++x) {
                const std::uint8_t* pixel = image.at(x, y);
                const bool background = std::abs(pixel[0] - 245) <= 1 && std::abs(pixel[2] - 250) <= 1;
                const bool ink = std::abs(pixel[0] - 33) <= 1 && std::abs(pixel[2] - 46) <= 1;
                const bool accent = std::abs(pixel[0] - 51) <= 1 && std::abs(pixel[2] - 242) <= 1;
                const bool white = pixel[0] == 255 && pixel[1] == 255;
                partial += !(background || ink || accent || white);
            }
        }

        EXPECT_EQ(partial, 0) << "scale " << scale;
    }

    const Image image = render(list, 20, 20, 1);
    expectPixel(image, 3, 3, Ink);
    expectPixel(image, 2, 3, Background);
    expectPixel(image, 13, 7, Ink);
    expectPixel(image, 14, 7, Background);
    expectPixel(image, 3, 12, Accent);
    expectPixel(image, 4, 13, {1, 1, 1, 1});
}

TEST_F(RendererTests, Gradients)
{
    RenderList list;
    const std::array twoStops{GradientStop{0, Accent}, GradientStop{1, Coral}};
    const std::array complementary{GradientStop{0, {0, 0, 1, 1}}, GradientStop{1, {1, 1, 0, 1}}};
    const std::array rainbow{GradientStop{0, {1, 0, 0, 1}},
                             GradientStop{0.25f, {1, 0.8f, 0, 1}},
                             GradientStop{0.5f, {0, 0.8f, 0.3f, 1}},
                             GradientStop{0.75f, {0, 0.4f, 1, 1}},
                             GradientStop{1, {0.6f, 0, 0.8f, 1}}};
    const std::array fade{GradientStop{0, Coral}, GradientStop{1, Coral.withAlpha(0)}};
    float y = 8;

    // Blue to yellow in the three spaces: grey in sRGB, light in linear, colorful in OKLab.
    for (const ColorSpace space : {ColorSpace::Srgb, ColorSpace::LinearSrgb, ColorSpace::Oklab}) {
        const GradientId id = list.addGradient(Gradient::linear({8, 0}, {192, 0}, space), complementary);
        list.drawBox({{8, y, 184, 16}, CornerRadii::all(4), {}, id});
        y += 20;
    }

    list.drawBox(
        {{8, y, 184, 16}, CornerRadii::all(4), {}, list.addGradient(Gradient::linear({8, 0}, {192, 0}), rainbow)});
    y += 20;
    // Diagonal, with a hard stop in the middle.
    const std::array hard{
        GradientStop{0, Accent}, GradientStop{0.5f, Accent}, GradientStop{0.5f, Coral}, GradientStop{1, Coral}};
    list.drawBox({{8, y, 56, 56}, {}, {}, list.addGradient(Gradient::linear({8, y}, {64, y + 56}), hard)});
    list.drawBox({{72, y, 56, 56},
                  CornerRadii::all(28),
                  {},
                  list.addGradient(Gradient::radial({100, y + 28}, 28, 14), twoStops)});
    // Not at 45 degrees: the centers of the pixels on the seam would be of either side, as the GPU rounds.
    list.drawBox({{136, y, 56, 56},
                  CornerRadii::all(28),
                  {},
                  list.addGradient(Gradient::conic({164, y + 28}, 0.7f), rainbow),
                  BorderWidths::all(2),
                  Ink});
    y += 64;
    // Fading to transparent over a border: premultiplied, no dark fringe.
    list.drawBox({{8, y, 184, 16}, {}, {1, 1, 1, 1}, NoGradient, BorderWidths::all(1), Ink});
    list.drawBox({{8, y, 184, 16}, {}, {}, list.addGradient(Gradient::linear({8, 0}, {192, 0}), fade)});
    expectReference(render(list, 200, y + 24), "renderer/gradients");
    EXPECT_EQ(m_renderer->statistics().batches, 1u);
}

TEST_F(RendererTests, Shadows)
{
    RenderList list;
    const CornerRadii radii = CornerRadii::all(8);
    const Rect a{16, 16, 48, 40};
    list.drawShadow({a, radii, {0, 0, 0, 0.4f}, {0, 4}, 12, 0});
    list.drawBox({a, radii, {1, 1, 1, 1}});
    const Rect b{88, 16, 48, 40};
    list.drawShadow({b, {}, Accent.withAlpha(0.8f), {}, 0, 4});
    list.drawBox({b, {}, {1, 1, 1, 1}});
    const Rect c{160, 16, 48, 40};
    list.drawShadow({c, CornerRadii::all(20), Coral, {6, 6}, 4, -2});
    // A translucent box: its outer shadow does not show under it.
    list.drawBox({c, CornerRadii::all(20), Accent.withAlpha(0.3f)});
    const Rect d{16, 80, 80, 40};
    list.drawBox({d, radii, {1, 1, 1, 1}});
    list.drawShadow({d, radii, {0, 0, 0, 0.5f}, {3, 3}, 8, 0, true});
    const Rect e{120, 80, 80, 40};
    list.drawBox({e, CornerRadii::all(20), Accent});
    list.drawShadow({e, CornerRadii::all(20), {0, 0, 0, 0.6f}, {}, 6, 6, true});
    expectReference(render(list, 224, 136), "renderer/shadows");
    expectReference(render(list, 224, 136, 2), "renderer/shadows@2x");
}

TEST_F(RendererTests, Clips)
{
    RenderList list;
    const std::array stripes{GradientStop{0, Accent}, GradientStop{1, Coral}};
    const GradientId gradient = list.addGradient(Gradient::linear({0, 0}, {0, 140}), stripes);
    // Nested rectangular clips (the scissor).
    list.pushClip({8, 8, 60, 60});
    list.pushClip({20, 20, 80, 30});
    list.drawBox({{0, 0, 200, 200}, {}, {}, gradient});
    list.popClip();
    list.drawBox({{8, 56, 200, 12}, {}, Ink});
    list.popClip();
    // A rounded clip with a rectangular one inside and a rounded one inside that.
    list.pushClip({80, 8, 80, 60}, CornerRadii::all(20));
    list.drawBox({{0, 0, 200, 200}, {}, Coral});
    list.pushClip({70, 30, 200, 200});
    list.drawBox({{0, 0, 200, 200}, {}, Accent});
    list.pushClip({120, 20, 60, 40}, CornerRadii::all(20));
    list.drawBox({{0, 0, 200, 200}, {}, Ink});
    list.popClip();
    list.popClip();
    list.drawBox({{150, 0, 4, 200}, {}, {1, 1, 1, 1}});
    list.popClip();
    // A rotated clip, a rounded clip inside it.
    list.pushTransform(Transform::translation(60, 110) * Transform::rotation(float(std::numbers::pi / 8)));
    list.pushClip({-40, -25, 80, 50});
    list.drawBox({{-100, -100, 200, 200}, {}, {}, gradient});
    list.pushClip({-20, -40, 80, 60}, CornerRadii::all(16));
    list.drawBox({{-100, -100, 200, 200}, {}, Ink.withAlpha(0.6f)});
    list.popClip();
    list.popClip();
    list.popTransform();
    // After the clips, nothing is clipped any more.
    list.drawBox({{120, 90, 60, 40}, CornerRadii::all(6), Accent});
    const Image image = render(list, 200, 150);
    EXPECT_TRUE(m_renderer->statistics().stencil);
    expectReference(image, "renderer/clips");
    // Clipped away: inside the outer rectangle but outside the inner one; outside the outer one.
    expectPixel(image, 12, 12, Background);
    expectPixel(image, 70, 30, Background);
    // The corner of the rounded clip; the line after the rectangular clip inside it, and outside its corner.
    expectPixel(image, 81, 9, Background);
    expectPixel(image, 151, 40, {1, 1, 1, 1});
    expectPixel(image, 151, 10, Background);
    expectPixel(image, 150, 140, Background);
    expectReference(render(list, 200, 150, 1.5f), "renderer/clips@1.5x");
}

TEST_F(RendererTests, Transforms)
{
    RenderList list;

    for (int index = 0; index < 8; ++index) {
        list.pushTransform(Transform::translation(60, 60) * Transform::rotation(float(index * std::numbers::pi / 4)));
        list.drawShadow({{20, -6, 30, 12}, CornerRadii::all(6), {0, 0, 0, 0.3f}, {0, 2}, 4});
        list.drawBox({{20, -6, 30, 12},
                      CornerRadii::all(6),
                      index % 2 == 0 ? Accent : Coral,
                      NoGradient,
                      BorderWidths::all(1),
                      Ink});
        list.popTransform();
    }

    // A scale that is not uniform keeps the shapes antialiased.
    list.pushTransform(Transform::translation(130, 20) * Transform::scaling(3, 1));
    list.drawBox({{0, 0, 20, 30}, CornerRadii::all(8), Accent, NoGradient, BorderWidths::all(2), Ink});
    list.popTransform();
    // A mirror.
    list.pushTransform(Transform::translation(200, 70) * Transform::scaling(-1, 1));
    list.drawBox({{0, 0, 60, 30}, {12, 0, 0, 0}, Coral});
    list.popTransform();
    expectReference(render(list, 210, 120), "renderer/transforms");
}

TEST_F(RendererTests, EmptyListClearsTheTarget)
{
    const Image image = render(RenderList{}, 8, 8, 1, {0.2f, 0.4f, 0.6f, 0.5f});
    expectPixel(image, 4, 4, {0.2f, 0.4f, 0.6f, 0.5f});
    EXPECT_EQ(m_renderer->statistics().instances, 0u);
}

TEST_F(RendererTests, BuffersGrowAndAreReused)
{
    RenderList list;

    for (int index = 0; index < 5000; ++index) {
        list.drawBox({{float(index % 100), float(index / 100), 1, 1}, {}, Ink});
    }

    const Image first = render(list, 100, 50);
    expectPixel(first, 99, 49, Ink);
    // Then a smaller frame in the same buffers.
    list.clear();
    list.drawBox({{0, 0, 10, 10}, {}, Coral});
    const Image second = render(list, 100, 50);
    expectPixel(second, 5, 5, Coral);
    expectPixel(second, 50, 25, Background);
}

} // namespace ikizama::gui::tests
