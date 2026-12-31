// U04: the text drawn: glyphs batched with the boxes (no GPU), then drawn offscreen and compared with reference
// images (lavapipe): Latin at sizes, weights and styles, the scripts of the tests (Arabic, Hebrew, Japanese, emoji, a
// mixed line), layouts (wrapping, alignment, justification, ellipses, decorations), transforms, the scales of the
// display, and a few exact pixels.
#include "rendertest.h"
#include "textfonts.h"

#include <numbers>

namespace ikizama::gui::tests {

namespace {

const Color Paper{0.98f, 0.98f, 0.97f, 1};
const Color Ink{0.10f, 0.11f, 0.14f, 1};
const Color Night{0.09f, 0.10f, 0.13f, 1};
const Color Accent{0.16f, 0.42f, 0.90f, 1};

TextStyle style(float size, Color color = Ink)
{
    TextStyle result;
    result.size = size;
    result.color = color;
    return result;
}

// Draws a text and returns its height.
float text(RenderList& list, std::string_view content, const TextStyle& textStyle, Point origin)
{
    const TextLayout layout = layoutText(testFonts(), content, textStyle);
    list.drawText(layout, origin);
    return layout.size.height;
}

// U05: the page of the atlas a batch samples, -1 when it samples none.
int pageOf(const PreparedFrame& frame, const Batch& batch)
{
    if (batch.texture < 0) {
        return -1;
    }

    const TextureReference& texture = frame.textures[std::size_t(batch.texture)];
    return texture.kind == TextureReference::Kind::Page ? int(texture.index) : -1;
}

} // namespace

TEST(TextBatchingTests, GlyphsShareTheBatchOfTheBoxes)
{
    RenderList list;
    list.drawBox({{0, 0, 100, 40}, {}, Paper});
    const TextLayout layout = layoutText(testFonts(), "Batched text", style(16));
    list.drawText(layout, {4, 4});
    list.drawBox({{0, 30, 100, 2}, {}, Accent});
    GlyphAtlas atlas;
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1, true}, frame, &atlas);
    // Two boxes and the glyphs but the space.
    EXPECT_EQ(frame.instances.size(), 2 + layout.glyphs.size() - 1);
    ASSERT_EQ(frame.batches.size(), 1u);
    EXPECT_EQ(pageOf(frame, frame.batches[0]), 0);
    EXPECT_EQ(frame.instances[1].info[0], std::uint32_t(InstanceKind::Glyph));

    // The pen of a glyph on a whole pixel vertically, on a quarter of one horizontally: the quad on whole pixels.
    for (std::size_t i = 1; i + 1 < frame.instances.size(); ++i) {
        EXPECT_EQ(frame.instances[i].rect[1], std::round(frame.instances[i].rect[1]));
        EXPECT_EQ(frame.instances[i].rect[0], std::round(frame.instances[i].rect[0]));
    }

    // Without an atlas the glyphs are left out.
    prepareFrame(list, {200, 100, 1, true}, frame, nullptr);
    EXPECT_EQ(frame.instances.size(), 2u);
}

TEST(TextBatchingTests, APageChangeCutsTheBatch)
{
    RenderList list;
    // Large glyphs on small pages: one page each.
    const TextLayout layout = layoutText(testFonts(), "WM", style(48));
    list.drawText(layout, {0, 0});
    GlyphAtlas atlas(64, 4);
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1, true}, frame, &atlas);
    ASSERT_EQ(frame.batches.size(), 2u);
    EXPECT_EQ(pageOf(frame, frame.batches[0]), 0);
    EXPECT_EQ(pageOf(frame, frame.batches[1]), 1);
}

TEST(TextBatchingTests, ColorGlyphsAreMarked)
{
    RenderList list;
    list.drawText(layoutText(testFonts(), "a😀", style(20)), {0, 0});
    GlyphAtlas atlas;
    PreparedFrame frame;
    prepareFrame(list, {100, 40, 1, true}, frame, &atlas);
    ASSERT_EQ(frame.instances.size(), 2u);
    EXPECT_EQ(frame.instances[0].info[1], 0u);
    EXPECT_EQ(frame.instances[1].info[1], 1u);
}

class TextRendererTests : public RenderTest
{
};

namespace {

// Sizes, weights, italics (real and synthetic), dark on light and light on dark.
void latin(RenderList& list)
{
    list.drawBox({{0, 0, 360, 150}, {}, Paper});
    list.drawBox({{0, 150, 360, 70}, {}, Night});
    float y = 6;

    for (const float size : {9.0f, 11.0f, 13.0f, 16.0f, 22.0f}) {
        y += text(list, "Sphinx of black quartz, judge my vow", style(size), {8, y});
    }

    TextStyle weights = style(18);
    float x = 8;

    for (const float weight : {100.0f, 300.0f, 400.0f, 600.0f, 900.0f}) {
        weights.weight = weight;
        const TextLayout layout = layoutText(testFonts(), "Wg", weights);
        list.drawText(layout, {x, y + 2});
        x += layout.size.width + 10;
    }

    TextStyle italic = style(18);
    italic.italic = true;
    text(list, "italic", italic, {x + 4, y + 2});
    TextStyle light = style(14, {0.95f, 0.96f, 0.98f, 1});
    text(list, "Light text on a dark background, 14", light, {8, 160});
    light.size = 11;
    text(list, "and at 11 pixels: thin strokes stay visible", light, {8, 184});
    light.size = 13;
    light.color = {0.55f, 0.75f, 1, 0.5f};
    text(list, "a color, half transparent", light, {8, 200});
}

} // namespace

TEST_F(TextRendererTests, Latin)
{
    RenderList list;
    latin(list);
    expectReference(render(list, 360, 220), "text/latin");
}

TEST_F(TextRendererTests, LatinAtTheScalesOfTheDisplay)
{
    RenderList list;
    latin(list);
    expectReference(render(list, 360, 220, 1.5f), "text/latin@1.5x");
    expectReference(render(list, 360, 220, 2), "text/latin@2x");
}

TEST_F(TextRendererTests, Scripts)
{
    RenderList list;
    list.drawBox({{0, 0, 300, 170}, {}, Paper});
    float y = 6;
    y += text(list, "العربية: مرحبا بالعالم", style(20), {8, y});
    y += text(list, "עברית: שלום עולם", style(20), {8, y});
    y += text(list, "日本語：吾輩は猫である。", style(20), {8, y});
    y += text(list, "Emoji 😀 👍🏽 👨‍👩‍👧 🇯🇵 ❤️", style(20), {8, y});
    TextStyle mixed = style(16);
    mixed.maxWidth = 284;
    y += text(list, "The word שלום (shalom) and 123 in Hebrew: מספר 123.", mixed, {8, y + 2});
    TextStyle rtl = style(16);
    rtl.maxWidth = 284;
    text(list, "سطر من اليمين إلى اليسار", rtl, {8, y + 4});
    expectReference(render(list, 300, 170), "text/scripts");
}

TEST_F(TextRendererTests, Layout)
{
    RenderList list;
    list.drawBox({{0, 0, 420, 170}, {}, Paper});
    const std::string_view paragraph =
        "Text wraps at the words when it has a width, and a justified paragraph fills every line but its last one.";
    TextStyle justified = style(13);
    justified.maxWidth = 190;
    justified.alignment = TextAlignment::Justify;
    list.drawBox({{8, 8, 190, 1}, {}, Accent.withAlpha(0.3f)});
    float y = 10 + text(list, paragraph, justified, {8, 10});
    TextStyle centered = justified;
    centered.alignment = TextAlignment::Center;
    y += text(list, "Centered lines\nof different widths", centered, {8, y + 6});
    TextStyle right = justified;
    right.alignment = TextAlignment::Right;
    text(list, "Right\naligned", right, {8, y + 12});

    TextStyle elided = style(13);
    elided.maxWidth = 190;
    elided.maxLines = 1;
    float x = 220;
    y = 10;

    for (const TextElide mode : {TextElide::End, TextElide::Start, TextElide::Middle}) {
        elided.elide = mode;
        list.drawBox({{x, y, 190, 18}, {}, Accent.withAlpha(0.08f)});
        y += text(list, "/home/someone/projects/ikizama/gui/src/text/textlayout.cpp", elided, {x, y}) + 4;
    }

    TextStyle clamped = style(13);
    clamped.maxWidth = 190;
    clamped.maxLines = 2;
    clamped.elide = TextElide::End;
    y += text(list, paragraph, clamped, {x, y}) + 6;

    const std::vector<TextSpan> spans{
        {"Rich text: ", {}, {}, {}, false, false, {}},
        {"bold", 700.0f, {}, {}, false, false, {}},
        {", ", {}, {}, {}, false, false, {}},
        {"italic", {}, true, {}, false, false, {}},
        {", a ", {}, {}, {}, false, false, {}},
        {"link", {}, {}, Accent, true, false, "https://example.org"},
        {", ", {}, {}, {}, false, false, {}},
        {"struck", {}, {}, Color{0.8f, 0.2f, 0.2f, 1}, false, true, {}},
        {" and spaced.", {}, {}, {}, false, false, {}},
    };
    TextStyle rich = style(14);
    rich.maxWidth = 190;
    list.drawText(layoutText(testFonts(), spans, rich), {x, y});
    TextStyle spaced = style(12);
    spaced.letterSpacing = 3;
    spaced.weight = 600;
    text(list, "LETTER SPACING", spaced, {8, 150});
    expectReference(render(list, 420, 170), "text/layout");
}

TEST_F(TextRendererTests, Transforms)
{
    RenderList list;
    list.drawBox({{0, 0, 440, 300}, {}, Paper});

    for (int index = 0; index < 6; ++index) {
        list.pushTransform(Transform::translation(90, 120) *
                           Transform::rotation(float(index) * float(std::numbers::pi) / 6 - 0.6f));
        text(list, "rotated text", style(14), {10, -8});
        list.popTransform();
    }

    // A glyph larger than the rasters (264 pixels: drawn from one of 256, scaled).
    list.pushTransform(Transform::translation(230, -50) * Transform::scaling(4, 4));
    text(list, "A", style(66), {0, 0});
    list.popTransform();
    // Stretched.
    list.pushTransform(Transform::translation(20, 255) * Transform::scaling(2, 1));
    text(list, "stretched", style(16), {0, 0});
    list.popTransform();
    expectReference(render(list, 440, 300), "text/transforms");
}

TEST_F(TextRendererTests, CoveredPixelsHaveTheColorOfTheText)
{
    RenderList list;
    // The stem of a large I covers whole pixels: exactly the color, as a box would.
    const TextLayout layout = layoutText(testFonts(), "I", style(80, Accent));
    list.drawText(layout, {10, 0});
    const Image image = render(list, 60, 100, 1, Paper);
    const float middle = layout.lines[0].baseline - 25;
    const TextGrapheme& grapheme = layout.graphemes[0];
    expectPixel(image, int(10 + grapheme.x + grapheme.width / 2), int(middle), Accent);
    expectPixel(image, 2, 2, Paper);
}

TEST_F(TextRendererTests, TheAtlasIsUploadedOnce)
{
    RenderList list;
    text(list, "Uploaded once", style(16), {4, 4});
    (void)render(list, 140, 30);
    EXPECT_GT(m_renderer->statistics().atlasBytes, 0u);
    EXPECT_EQ(m_renderer->statistics().atlasPages, 1u);
    const Image second = render(list, 140, 30);
    EXPECT_EQ(m_renderer->statistics().atlasBytes, 0u);
    EXPECT_EQ(m_renderer->statistics().batches, 1u);
}

} // namespace ikizama::gui::tests
