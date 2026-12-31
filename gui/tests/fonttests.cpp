// U04: fonts and their collection: loading, metrics, the matching of weights and styles, synthetic bold and oblique,
// the stacks, the system fallback (on a folder of the tests), and the glyph atlas without a GPU.
#include "textfonts.h"

#include "render/glyphatlas.h"
#include "text/embeddedfonts.h"
#include "text/fontimpl.h"

#include <gtest/gtest.h>

namespace ikizama::gui::tests {

TEST(FontTests, TheEmbeddedFontsAreInter)
{
    ASSERT_EQ(embeddedFonts().size(), 2u);
    FontCollection fonts(FontCollection::Options{true, false, {}});
    EXPECT_EQ(fonts.families(), std::vector<std::string>{"Inter"});
    const auto stack = fonts.stack({}, 400, false);
    ASSERT_EQ(stack->fonts().size(), 1u);
    const FontFace& face = stack->primary()->face();
    EXPECT_TRUE(face.isVariable());
    EXPECT_FLOAT_EQ(face.minimumWeight(), 100);
    EXPECT_FLOAT_EQ(face.maximumWeight(), 900);
    EXPECT_FALSE(face.isItalic());
    EXPECT_TRUE(face.hasCharacter(U'A'));
    EXPECT_TRUE(face.hasCharacter(U'Ж'));
    EXPECT_FALSE(face.hasCharacter(U'あ'));
    const FontMetrics& metrics = face.metrics();
    EXPECT_NEAR(metrics.ascender, 0.97f, 0.01f);
    EXPECT_NEAR(metrics.descender, 0.24f, 0.01f);
    EXPECT_GT(metrics.underlinePosition, 0);
    EXPECT_GT(metrics.underlineThickness, 0);
    EXPECT_GT(metrics.strikeoutPosition, 0.2f);
    // The family is known by its own name too.
    EXPECT_TRUE(fonts.hasFamily("inter variable"));
    EXPECT_TRUE(fonts.hasFamily("INTER"));
}

TEST(FontTests, WeightsAndStylesMatch)
{
    FontCollection& fonts = testFonts();
    const auto bold = fonts.stack({}, 700, false);
    EXPECT_FLOAT_EQ(bold->primary()->weight(), 700);
    EXPECT_FALSE(bold->primary()->syntheticBold());
    const auto italic = fonts.stack({}, 400, true);
    EXPECT_TRUE(italic->primary()->face().isItalic());
    EXPECT_FALSE(italic->primary()->syntheticOblique());
    // Clamped to the axis.
    const auto heavy = fonts.stack({}, 2000, false);
    EXPECT_FLOAT_EQ(heavy->primary()->weight(), 900);
    // The same arguments give the same stack.
    EXPECT_EQ(fonts.stack({}, 700, false), bold);
    // The other families follow the default one, as fallbacks.
    ASSERT_EQ(bold->fonts().size(), 5u);
    EXPECT_EQ(bold->fonts()[1]->face().family(), "Noto Sans Arabic");
}

TEST(FontTests, SyntheticBoldAndOblique)
{
    FontCollection& fonts = testFonts();
    // Hebrew has no italic: an oblique is made.
    const std::vector<std::string> hebrew{"Noto Sans Hebrew"};
    const auto oblique = fonts.stack(hebrew, 400, true);
    EXPECT_TRUE(oblique->primary()->syntheticOblique());
    // The emoji font has one weight: a bold is made.
    const std::vector<std::string> emoji{"Noto Color Emoji"};
    const auto bold = fonts.stack(emoji, 700, false);
    EXPECT_TRUE(bold->primary()->syntheticBold());
    // A synthetic bold widens the advances (HarfBuzz) as the outlines grow (FreeType).
    TextStyle textStyle;
    textStyle.families = emoji;
    textStyle.size = 40;
    const float regularWidth = layoutText(fonts, "😀", textStyle).size.width;
    textStyle.weight = 700;
    EXPECT_NEAR(layoutText(fonts, "😀", textStyle).size.width, regularWidth + 40 * SyntheticBoldStrength, 0.05f);
    // An oblique leans: the raster of a stem is wider than the upright one.
    const auto upright = fonts.stack(hebrew, 400, false)->primary();
    hb_codepoint_t glyph = 0;
    hb_font_get_nominal_glyph(static_cast<hb_font_t*>(upright->harfbuzz()), U'l', &glyph);
    std::string error;
    const auto straight = upright->rasterize(glyph, 40, 0, error);
    const auto leaning = oblique->primary()->rasterize(glyph, 40, 0, error);
    ASSERT_TRUE(straight && leaning) << error;
    EXPECT_GT(leaning->image.width, straight->image.width + 4);
}

TEST(FontTests, RasterizesAGlyph)
{
    const auto font = testFonts().stack({}, 400, false)->primary();
    const auto glyphIndex = [&](char32_t c) {
        hb_codepoint_t glyph = 0;
        hb_font_get_nominal_glyph(static_cast<hb_font_t*>(font->harfbuzz()), c, &glyph);
        return std::uint32_t(glyph);
    };
    std::string error;
    const auto bitmap = font->rasterize(glyphIndex(U'H'), 32, 0, error);
    ASSERT_TRUE(bitmap) << error;
    EXPECT_FALSE(bitmap->color);
    EXPECT_GT(bitmap->image.width, 10);
    EXPECT_GT(bitmap->image.height, 20);
    // The top above the baseline (y down: negative).
    EXPECT_LT(bitmap->top, -20);
    // A space is empty.
    const auto space = font->rasterize(glyphIndex(U' '), 32, 0, error);
    ASSERT_TRUE(space);
    EXPECT_TRUE(space->image.empty());
    // An emoji has colors.
    const auto emojiFont = testFonts().stack(std::vector<std::string>{"Noto Color Emoji"}, 400, false)->primary();
    hb_codepoint_t emojiGlyph = 0;
    hb_font_get_nominal_glyph(static_cast<hb_font_t*>(emojiFont->harfbuzz()), U'😀', &emojiGlyph);
    const auto emoji = emojiFont->rasterize(emojiGlyph, 32, 0, error);
    ASSERT_TRUE(emoji) << error;
    EXPECT_TRUE(emoji->color);
    EXPECT_NEAR(emoji->image.width, 38, 4);
}

TEST(FontTests, SystemFontsFillTheGaps)
{
    // The folder of the test fonts as the system: Japanese is found there, scanned on demand.
    FontCollection fonts(FontCollection::Options{true, true, {IKIZAMA_GUI_TEST_FONTS_DIR}});
    EXPECT_EQ(fonts.statistics().systemFiles, 0u);
    const TextLayout latin = layoutText(fonts, "Latin", TextStyle{});
    EXPECT_EQ(fonts.statistics().systemFiles, 0u);
    const TextLayout japanese = layoutText(fonts, "日本語", TextStyle{});
    EXPECT_EQ(fonts.statistics().systemFiles, 4u);
    EXPECT_GE(fonts.statistics().systemFacesScanned, 1u);
    EXPECT_EQ(fonts.statistics().systemFacesLoaded, 1u);
    ASSERT_EQ(japanese.glyphs.size(), 3u);
    EXPECT_EQ(familyOf(japanese, japanese.glyphs[0]), "Noto Sans JP");
    EXPECT_NE(japanese.glyphs[0].glyph, 0u);
    // An emoji prefers the color font of the system.
    const TextLayout emoji = layoutText(fonts, "😀", TextStyle{});
    ASSERT_EQ(emoji.glyphs.size(), 1u);
    EXPECT_TRUE(emoji.fonts[emoji.glyphs[0].font]->face().isColor());
    // Without the system: the missing glyph of the primary font.
    FontCollection closed(FontCollection::Options{true, false, {IKIZAMA_GUI_TEST_FONTS_DIR}});
    const TextLayout missing = layoutText(closed, "日本語", TextStyle{});
    ASSERT_EQ(missing.glyphs.size(), 3u);
    EXPECT_EQ(missing.glyphs[0].glyph, 0u);
}

// U29: a family named that is not registered is one of the system, found by its name (the file named like it scanned
// first); a family that is nowhere is skipped, and without the system nothing is looked for.
TEST(FontTests, FamiliesOfTheSystemByName)
{
    FontCollection fonts(FontCollection::Options{true, true, {IKIZAMA_GUI_TEST_FONTS_DIR}});
    TextStyle style;
    style.families = {"Noto Sans Hebrew"};
    const TextLayout hebrew = layoutText(fonts, "abc", style);
    ASSERT_EQ(hebrew.glyphs.size(), 3u);
    EXPECT_EQ(familyOf(hebrew, hebrew.glyphs[0]), "Noto Sans Hebrew");
    EXPECT_EQ(fonts.statistics().systemFacesScanned, 1u);
    EXPECT_TRUE(fonts.hasFamily("Noto Sans Hebrew"));
    style.families = {"No Such Family"};
    const TextLayout fallback = layoutText(fonts, "abc", style);
    EXPECT_EQ(familyOf(fallback, fallback.glyphs[0]), "Inter Variable");
    EXPECT_EQ(fonts.statistics().systemFacesScanned, 4u);
    // The generic family: none of the test fonts is monospaced.
    style.families = {"monospace"};
    const TextLayout mono = layoutText(fonts, "abc", style);
    EXPECT_EQ(familyOf(mono, mono.glyphs[0]), "Inter Variable");
    FontCollection closed(FontCollection::Options{true, false, {IKIZAMA_GUI_TEST_FONTS_DIR}});
    style.families = {"Noto Sans Hebrew"};
    const TextLayout inter = layoutText(closed, "abc", style);
    EXPECT_EQ(familyOf(inter, inter.glyphs[0]), "Inter Variable");
    EXPECT_EQ(closed.statistics().systemFiles, 0u);
}

TEST(FontTests, ALfsPointerIsReported)
{
    std::string error;
    EXPECT_EQ(FontFace::fromMemory("version https://git-lfs.github.com/spec/v1\noid sha256:0\n", "x.ttf", 0, error),
              nullptr);
    EXPECT_NE(error.find("git lfs pull"), std::string::npos);
    EXPECT_EQ(FontFace::fromMemory("not a font", "y.ttf", 0, error), nullptr);
    EXPECT_NE(error.find("y.ttf"), std::string::npos);
    EXPECT_EQ(FontFace::load("/no/such/font.ttf", 0, error), nullptr);
}

TEST(GlyphAtlasTests, KeepsTheGlyphs)
{
    const auto font = testFonts().stack({}, 400, false)->primary();
    GlyphAtlas atlas(256, 2);
    const GlyphAtlas::Entry first = atlas.glyph(font, 43, 20, 0);
    ASSERT_EQ(first.page, 0);
    EXPECT_GT(first.width, 0);
    EXPECT_EQ(atlas.statistics().rasterized, 1u);
    const GlyphAtlas::Entry again = atlas.glyph(font, 43, 20, 0);
    EXPECT_EQ(again.x, first.x);
    EXPECT_EQ(atlas.statistics().rasterized, 1u);
    // Another subpixel step or size is another raster.
    const GlyphAtlas::Entry shifted = atlas.glyph(font, 43, 20, 2);
    EXPECT_NE(shifted.x, first.x);
    (void)atlas.glyph(font, 43, 21, 0);
    EXPECT_EQ(atlas.statistics().rasterized, 3u);
    // The rows written wait for their upload.
    const GlyphAtlas::Page& page = atlas.pages()[0];
    EXPECT_LT(page.dirtyTop, page.dirtyBottom);
    // With the empty ones around the glyph, which the filtering of a transformed glyph reads.
    EXPECT_LT(page.dirtyTop, first.y);
    EXPECT_GT(page.dirtyBottom, first.y + first.height);
    atlas.markUploaded(0);
    EXPECT_EQ(atlas.pages()[0].dirtyTop, atlas.pages()[0].dirtyBottom);
    // The pixels: white coverage, empty around the glyph.
    const std::uint8_t* pixel = page.pixels.at(first.x - 1, first.y);
    EXPECT_EQ(pixel[3], 0);
}

TEST(GlyphAtlasTests, EmptiesThePageLeastRecentlyUsed)
{
    const auto font = testFonts().stack({}, 400, false)->primary();
    const auto glyphOf = [&](char32_t c) {
        hb_codepoint_t glyph = 0;
        hb_font_get_nominal_glyph(static_cast<hb_font_t*>(font->harfbuzz()), c, &glyph);
        return std::uint32_t(glyph);
    };
    const std::uint32_t w = glyphOf(U'W');
    const std::uint32_t m = glyphOf(U'M');
    const std::uint32_t h = glyphOf(U'H');
    GlyphAtlas atlas(64, 1);
    // Glyphs of 48 pixels, wider than half a page and taller than a third: one per page.
    const GlyphAtlas::Entry first = atlas.glyph(font, w, 48, 0);
    EXPECT_EQ(first.page, 0);
    EXPECT_GT(first.width, 32);
    // In the same frame a second page is added beyond the maximum.
    const GlyphAtlas::Entry second = atlas.glyph(font, m, 48, 0);
    EXPECT_EQ(second.page, 1);
    EXPECT_EQ(atlas.pages().size(), 2u);
    EXPECT_EQ(atlas.statistics().evictions, 0u);
    // In the next frame, page 0 (used before page 1) is emptied for a new glyph.
    atlas.beginFrame();
    (void)atlas.glyph(font, m, 48, 0);
    const GlyphAtlas::Entry third = atlas.glyph(font, h, 48, 0);
    EXPECT_EQ(third.page, 0);
    EXPECT_EQ(atlas.statistics().evictions, 1u);
    EXPECT_EQ(atlas.pages()[0].dirtyTop, 0);
    EXPECT_EQ(atlas.pages()[0].dirtyBottom, 64);
    // W was on it: rasterized again.
    const std::size_t rasterized = atlas.statistics().rasterized;
    (void)atlas.glyph(font, w, 48, 0);
    EXPECT_EQ(atlas.statistics().rasterized, rasterized + 1);
}

} // namespace ikizama::gui::tests
