// U05: images, SVG documents, paths and layers in the renderer: what the batcher makes of them (no GPU), and drawn
// offscreen and compared with reference images (lavapipe), with a few exact pixels.
#include "rendertest.h"

#include "render/batcher.h"
#include "render/imagecontent.h"
#include "render/rastercache.h"

#include <array>
#include <numbers>

namespace ikizama::gui::tests {

namespace {

const Color Ink{0.13f, 0.14f, 0.18f, 1};
const Color Accent{0.20f, 0.45f, 0.95f, 1};
const Color Coral{0.98f, 0.45f, 0.35f, 1};
const Color Leaf{0.25f, 0.70f, 0.40f, 1};

// A bitmap of 4 × 4 squares of the size, in four colors, the bottom right one half transparent.
std::shared_ptr<const Bitmap> checkerboard(int square = 4)
{
    const int side = square * 4;
    Image image{side, side, std::vector<std::uint8_t>(std::size_t(side) * std::size_t(side) * 4)};
    const std::array<std::array<std::uint8_t, 4>, 4> colors{{
        {230, 60, 50, 255},
        {40, 110, 230, 255},
        {250, 200, 40, 255},
        {40, 170, 90, 128},
    }};

    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const auto& color = colors[std::size_t((x / square + y / square) % 4)];
            std::copy(color.begin(), color.end(), image.pixels.begin() + (std::ptrdiff_t(y) * side + x) * 4);
        }
    }

    return Bitmap::fromStraight(std::move(image));
}

// A bitmap of the size, filled with a color (straight).
std::shared_ptr<const Bitmap> filled(int width, int height, std::array<std::uint8_t, 4> color)
{
    Image image{width, height, std::vector<std::uint8_t>(std::size_t(width) * std::size_t(height) * 4)};

    for (std::size_t i = 0; i < image.pixels.size(); i += 4) {
        std::copy(color.begin(), color.end(), image.pixels.begin() + std::ptrdiff_t(i));
    }

    return Bitmap::fromStraight(std::move(image));
}

// A small illustration: a sky, a sun with a gradient, a hill, a path.
constexpr std::string_view Scene =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="40" height="30" viewBox="0 0 40 30">
  <defs>
    <radialGradient id="sun"><stop offset="0" stop-color="#ffe066"/><stop offset="1" stop-color="#ff8c42"/></radialGradient>
  </defs>
  <rect width="40" height="30" rx="4" fill="#bfe3ff"/>
  <circle cx="29" cy="10" r="6" fill="url(#sun)"/>
  <path d="M0 30 Q 14 12 26 22 T 40 20 V 30 Z" fill="#3fa35c"/>
  <path d="M4 8 l 6 -3 l 6 3" fill="none" stroke="#1f2937" stroke-width="1.5" stroke-linecap="round"/>
</svg>)svg";

// An icon drawn with currentColor (black when it is not set): a coverage to colorize.
constexpr std::string_view Bell =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24"
  fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
  <path d="M6 8a6 6 0 0 1 12 0c0 7 3 9 3 9H3s3-2 3-9"/><path d="M10.3 21a1.94 1.94 0 0 0 3.4 0"/>
</svg>)svg";

std::shared_ptr<const VectorImage> vector(std::string_view svg)
{
    std::string error;
    auto image = VectorImage::parse(svg, error);
    EXPECT_TRUE(image) << error;
    return image;
}

std::shared_ptr<const PathGeometry> geometry(std::string_view data)
{
    std::string error;
    auto path = PathGeometry::parse(data, error);
    EXPECT_TRUE(path) << error;
    return path;
}

ImageDraw drawAt(Rect rect)
{
    ImageDraw draw;
    draw.rect = rect;
    return draw;
}

const TextureReference& textureOf(const PreparedFrame& frame, const Batch& batch)
{
    return frame.textures.at(std::size_t(batch.texture));
}

} // namespace

TEST(ImageContentTests, BitmapsArePremultiplied)
{
    Image image{1, 1, {200, 100, 50, 128}};
    const auto bitmap = Bitmap::fromStraight(image);
    EXPECT_EQ(bitmap->pixels().pixels, (std::vector<std::uint8_t>{100, 50, 25, 128}));
    EXPECT_EQ(bitmap->bounds().width, 1);
    EXPECT_NE(bitmap->id(), Bitmap::fromStraight(image)->id());
}

TEST(ImageContentTests, VectorImagesRasterizeAtAScale)
{
    const auto scene = vector(Scene);
    ASSERT_TRUE(scene);
    EXPECT_EQ(scene->bounds().width, 40);
    EXPECT_EQ(scene->bounds().height, 30);
    const auto raster = scene->rasterize(2, 2, scene->bounds());
    ASSERT_TRUE(raster);
    EXPECT_EQ(raster->image.width, 80);
    EXPECT_EQ(raster->image.height, 60);
    // A part of the document only.
    const auto part = scene->rasterize(1.5f, 1.5f, {20, 0, 20, 20});
    ASSERT_TRUE(part);
    EXPECT_EQ(part->image.width, 30);
    EXPECT_EQ(part->bounds.x, 20);
    std::string error;
    EXPECT_FALSE(VectorImage::parse("<html/>", error));
    EXPECT_FALSE(error.empty());
}

TEST(ImageContentTests, PathsHaveBoundsAndHitTests)
{
    const auto square = geometry("M 10 10 H 30 V 30 H 10 Z");
    ASSERT_TRUE(square);
    EXPECT_EQ(square->bounds().x, 10);
    EXPECT_EQ(square->bounds().width, 20);
    const PathShape fill(square, FillRule::NonZero);
    // A unit around for the antialiasing.
    EXPECT_EQ(fill.bounds().x, 9);
    EXPECT_EQ(fill.bounds().width, 22);
    EXPECT_TRUE(fill.contains({20, 20}));
    EXPECT_FALSE(fill.contains({5, 20}));
    const PathShape stroke(square, StrokeStyle{4});
    EXPECT_EQ(stroke.bounds().x, 7);
    EXPECT_TRUE(stroke.contains({11, 20}));
    EXPECT_FALSE(stroke.contains({20, 20}));
    // Even-odd: the inner square of two is a hole.
    const auto squares = geometry("M0 0 H40 V40 H0 Z M10 10 H30 V30 H10 Z");
    EXPECT_TRUE(PathShape(squares, FillRule::NonZero).contains({20, 20}));
    EXPECT_FALSE(PathShape(squares, FillRule::EvenOdd).contains({20, 20}));
    std::string error;
    EXPECT_FALSE(PathGeometry::parse("M 10 Q", error));
    const auto empty = geometry("");
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->empty());
    EXPECT_TRUE(PathShape(empty, FillRule::NonZero).bounds().empty());
}

TEST(ImageBatchingTests, SmallImagesShareTheAtlasWithTheText)
{
    RenderList list;
    const auto board = checkerboard();
    list.drawBox({{0, 0, 100, 40}, {}, Accent});
    list.drawImage(board, drawAt({4, 4, 16, 16}));
    list.drawImage(vector(Bell), [] {
        ImageDraw draw = drawAt({24, 4, 24, 24});
        draw.colorize = true;
        draw.color = Coral;
        return draw;
    }());
    GlyphAtlas atlas;
    RasterCache rasters;
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1, true}, frame, &atlas, &rasters);
    ASSERT_EQ(frame.batches.size(), 1u);
    EXPECT_EQ(textureOf(frame, frame.batches[0]), (TextureReference{TextureReference::Kind::Page, 0}));
    EXPECT_EQ(frame.instances[1].info[0] & 15, std::uint32_t(InstanceKind::Image));
    EXPECT_NE(frame.instances[2].info[0] & InstanceColorize, 0u);
    // The bitmap at its size: its pixels, the icon at the scale: 24 pixels.
    EXPECT_EQ(atlas.pages().size(), 1u);
    EXPECT_EQ(rasters.statistics().rasterized, 1u);
    EXPECT_EQ(rasters.slots().size(), 0u);
    // The same frame again rasterizes nothing.
    prepareFrame(list, {200, 100, 1, true}, frame, &atlas, &rasters);
    EXPECT_EQ(rasters.statistics().rasterized, 1u);
    // At another scale, a raster of its own.
    prepareFrame(list, {200, 100, 2, true}, frame, &atlas, &rasters);
    EXPECT_EQ(rasters.statistics().rasterized, 2u);
    // Without a cache, no image.
    prepareFrame(list, {200, 100, 1, true}, frame, &atlas, nullptr);
    EXPECT_EQ(frame.instances.size(), 1u);
}

TEST(ImageBatchingTests, LargeAndTiledImagesHaveTexturesOfTheirOwn)
{
    RenderList list;
    list.drawImage(filled(300, 200, {10, 20, 30, 255}), drawAt({0, 0, 150, 100}));
    ImageDraw tiled = drawAt({0, 0, 100, 100});
    tiled.tile = true;
    tiled.tileSize = {16, 16};
    tiled.sampling = ImageSampling::Pixelated;
    list.drawImage(checkerboard(), tiled);
    GlyphAtlas atlas;
    RasterCache rasters;
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1, true}, frame, &atlas, &rasters);
    ASSERT_EQ(frame.batches.size(), 2u);
    EXPECT_EQ(textureOf(frame, frame.batches[0]).kind, TextureReference::Kind::Slot);
    EXPECT_EQ(frame.batches[0].sampler, Sampler::Linear);
    EXPECT_EQ(textureOf(frame, frame.batches[1]).kind, TextureReference::Kind::Slot);
    EXPECT_EQ(frame.batches[1].sampler, Sampler::NearestRepeat);
    ASSERT_EQ(rasters.slots().size(), 2u);
    EXPECT_TRUE(rasters.slots()[0].mipmaps);
    EXPECT_TRUE(rasters.slots()[0].pending);
    rasters.uploaded(0);
    EXPECT_FALSE(rasters.slots()[0].pending);
    // Not drawn for a while: released.
    RenderList empty;

    for (std::uint64_t i = 0; i <= RasterCache::KeepFrames + 1; ++i) {
        rasters.beginFrame();
        prepareFrame(empty, {200, 100, 1, true}, frame, &atlas, &rasters);
    }

    EXPECT_EQ(rasters.takeReleased().size(), 2u);
}

TEST(ImageBatchingTests, ASnappedImageIsRasterizedAtItsPixels)
{
    RenderList list;
    ImageDraw draw = drawAt({10.3f, 10.3f, 24, 24});
    draw.colorize = true;
    list.drawImage(vector(Bell), draw);
    GlyphAtlas atlas;
    RasterCache rasters;
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1.5f, true}, frame, &atlas, &rasters);
    ASSERT_EQ(frame.instances.size(), 1u);
    // 36 pixels from a whole pixel.
    const BoxInstance& instance = frame.instances[0];
    EXPECT_FLOAT_EQ(instance.rect[0] * 1.5f, std::round(instance.rect[0] * 1.5f));
    EXPECT_FLOAT_EQ(instance.rect[2] * 1.5f, 36);
    // The raster is the 36 pixels (texture coordinates across 36 pixels of the page).
    EXPECT_NEAR((instance.edges[2] - instance.edges[0]) * float(atlas.pageSize()), 36, 1e-3);
}

TEST(LayerBatchingTests, ALayerIsAPassBeforeTheOneThatDrawsIt)
{
    RenderList list;
    list.drawBox({{0, 0, 200, 100}, {}, Accent});
    list.pushLayer({{10, 10, 50, 40}, 0.5f, {}});
    list.drawBox({{10, 10, 30, 30}, {}, Coral});
    list.drawBox({{30, 20, 30, 30}, {}, Leaf});
    list.popLayer();
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1, true}, frame);
    ASSERT_EQ(frame.targets.size(), 1u);
    // Under an aligned transform, the pixels it covers.
    EXPECT_EQ(frame.targets[0].width, 50);
    EXPECT_EQ(frame.targets[0].height, 40);
    EXPECT_EQ(frame.targets[0].textureWidth, 64);
    ASSERT_EQ(frame.steps.size(), 2u);
    EXPECT_EQ(frame.steps[0].kind, FrameStep::Kind::Pass);
    EXPECT_EQ(frame.steps[0].target, 0);
    EXPECT_EQ(frame.steps[0].batchCount, 1u);
    EXPECT_EQ(frame.steps[1].target, -1);
    // The background, then the layer.
    ASSERT_EQ(frame.steps[1].batchCount, 2u);
    const Batch& composite = frame.batches[frame.steps[1].firstBatch + 1];
    EXPECT_EQ(textureOf(frame, composite), (TextureReference{TextureReference::Kind::Target, 0}));
    const BoxInstance& instance = frame.instances[composite.firstInstance];
    EXPECT_EQ(instance.fill[3], 0.5f);
    // The content in the pixels of the target: the box at its origin.
    const BoxInstance& content = frame.instances[frame.batches[0].firstInstance];
    EXPECT_EQ(content.translation[0], -10);
}

TEST(LayerBatchingTests, NestedLayersAndEffectsAreSteps)
{
    RenderList list;
    LayerEffect blur;
    blur.blur = 8;
    list.pushLayer({{0, 0, 100, 100}, 1, blur});
    list.pushLayer({{20, 20, 40, 40}, 0.5f, {}});
    list.drawBox({{20, 20, 40, 40}, {}, Coral});
    list.popLayer();
    list.popLayer();
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1, true}, frame);
    std::vector<FrameStep::Kind> kinds;

    for (const FrameStep& step : frame.steps) {
        kinds.push_back(step.kind);
    }

    // The inner layer, the outer one, its blur (halved once: 8 → 4 → 2 pixels, then along x and y), the frame.
    EXPECT_EQ(kinds,
              (std::vector{FrameStep::Kind::Pass,
                           FrameStep::Kind::Pass,
                           FrameStep::Kind::Reduce,
                           FrameStep::Kind::Reduce,
                           FrameStep::Kind::BlurX,
                           FrameStep::Kind::BlurY,
                           FrameStep::Kind::Pass}));
    EXPECT_EQ(frame.steps[0].target, 1);
    EXPECT_EQ(frame.steps[1].target, 0);
    EXPECT_EQ(frame.steps.back().target, -1);
    EXPECT_FLOAT_EQ(frame.steps[4].sigma, 2);
    // The blur draws around the layer: three standard deviations on each side.
    EXPECT_EQ(frame.targets[0].width, 148);
}

TEST(LayerBatchingTests, LayersOutsideTheTargetAreLeftOut)
{
    RenderList list;
    list.pushLayer({{300, 0, 50, 50}, 1, {}});
    list.drawBox({{300, 0, 50, 50}, {}, Coral});
    list.pushLayer({{300, 0, 20, 20}, 1, {}});
    list.popLayer();
    list.popLayer();
    list.pushLayer({{0, 0, 50, 50}, 0, {}});
    list.drawBox({{0, 0, 50, 50}, {}, Coral});
    list.popLayer();
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1, true}, frame);
    EXPECT_TRUE(frame.targets.empty());
    EXPECT_TRUE(frame.instances.empty());
    ASSERT_EQ(frame.steps.size(), 1u);
}

TEST(LayerBatchingTests, AMaskIsAPassAppliedToItsLayer)
{
    RenderList list;
    list.pushLayer({{0, 0, 100, 50}, 1, {}});
    list.drawBox({{0, 0, 100, 50}, {}, Coral});
    list.pushMask();
    list.drawBox({{0, 0, 50, 50}, CornerRadii::all(25), Ink});
    list.popMask();
    list.popLayer();
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1, true}, frame);
    ASSERT_EQ(frame.targets.size(), 2u);
    ASSERT_EQ(frame.steps.size(), 3u);
    // The mask first, then the layer (its content, then the mask over it), then the frame.
    EXPECT_EQ(frame.steps[0].target, 1);
    EXPECT_EQ(frame.steps[1].target, 0);
    ASSERT_EQ(frame.steps[1].batchCount, 2u);
    const Batch& mask = frame.batches[frame.steps[1].firstBatch + 1];
    EXPECT_EQ(mask.kind, BatchKind::Mask);
    EXPECT_EQ(textureOf(frame, mask), (TextureReference{TextureReference::Kind::Target, 1}));
}

TEST(LayerBatchingTests, ARotatedLayerIsDrawnInItsOwnUnits)
{
    RenderList list;
    list.pushTransform(Transform::translation(100, 50) * Transform::rotation(0.3f) * Transform::scaling(2, 2));
    list.pushLayer({{-10, -10, 20, 20}, 1, {}});
    list.drawBox({{-10, -10, 20, 20}, {}, Coral});
    list.popLayer();
    list.popTransform();
    PreparedFrame frame;
    prepareFrame(list, {200, 100, 1.5f, true}, frame);
    ASSERT_EQ(frame.targets.size(), 1u);
    // 20 units at 2 × 1.5 pixels each.
    EXPECT_EQ(frame.targets[0].width, 60);
    EXPECT_EQ(frame.targets[0].height, 60);
    const BoxInstance& content = frame.instances[frame.batches[0].firstInstance];
    EXPECT_NEAR(content.linear[0], 3, 1e-4);
    EXPECT_NEAR(content.linear[1], 0, 1e-4);
}

TEST(LayerBatchingTests, AppendedLayersKeepTheirColors)
{
    RenderList inner;
    inner.pushLayer({{0, 0, 10, 10}, 0.8f, {}});
    inner.drawBox({{0, 0, 10, 10}, {}, Coral});
    inner.popLayer();
    inner.drawBox({{0, 0, 10, 10}, {}, Coral});
    RenderList list;
    list.append(inner, 0.5f);
    ASSERT_EQ(list.layers().size(), 1u);
    EXPECT_FLOAT_EQ(list.layers()[0].opacity, 0.4f);
    EXPECT_FLOAT_EQ(list.boxes()[0].fill.alpha, 1);
    EXPECT_FLOAT_EQ(list.boxes()[1].fill.alpha, 0.5f);
    // A layer left open is closed.
    RenderList open;
    open.pushLayer({{0, 0, 10, 10}, 1, {}});
    list.clear();
    list.append(open);
    EXPECT_EQ(list.commands().back().type, RenderList::CommandType::PopLayer);
}

class ImageRendererTests : public RenderTest
{
};

TEST_F(ImageRendererTests, Images)
{
    const auto board = checkerboard();
    RenderList list;
    // At its size, three times larger (filtered, then pixelated), rounded, tinted, a part of it, repeated.
    list.drawImage(board, drawAt({8, 8, 16, 16}));
    list.drawImage(board, drawAt({32, 8, 48, 48}));
    ImageDraw pixelated = drawAt({88, 8, 48, 48});
    pixelated.sampling = ImageSampling::Pixelated;
    list.drawImage(board, pixelated);
    ImageDraw rounded = drawAt({144, 8, 48, 48});
    rounded.radii = CornerRadii::all(24);
    rounded.sampling = ImageSampling::Pixelated;
    list.drawImage(board, rounded);
    ImageDraw tinted = drawAt({8, 64, 32, 32});
    tinted.color = {1, 1, 1, 0.5f};
    list.drawImage(board, tinted);
    ImageDraw part = drawAt({48, 64, 32, 32});
    part.source = {4, 4, 8, 8};
    part.sampling = ImageSampling::Pixelated;
    list.drawImage(board, part);
    ImageDraw tiled = drawAt({88, 64, 104, 32});
    tiled.tile = true;
    tiled.tileSize = {16, 16};
    tiled.sampling = ImageSampling::Pixelated;
    list.drawImage(board, tiled);
    // A large bitmap drawn small: its mipmaps.
    list.drawImage(filled(400, 300, {200, 60, 120, 255}), drawAt({8, 104, 40, 30}));
    const Image image = render(list, 200, 140);
    expectReference(image, "renderer/images");
    // The pixels of the bitmap at its size, exactly.
    expectPixel(image, 9, 9, {230 / 255.0f, 60 / 255.0f, 50 / 255.0f, 1});
    expectPixel(image, 13, 9, {40 / 255.0f, 110 / 255.0f, 230 / 255.0f, 1});
    expectPixel(image, 20, 20, {250 / 255.0f, 200 / 255.0f, 40 / 255.0f, 1});
    EXPECT_EQ(m_renderer->statistics().imageUploads, 2u);
    // Drawn again: nothing uploaded.
    (void)render(list, 200, 140);
    EXPECT_EQ(m_renderer->statistics().imageUploads, 0u);
}

TEST_F(ImageRendererTests, VectorImages)
{
    const auto scene = vector(Scene);
    const auto bell = vector(Bell);
    RenderList list;
    list.drawImage(scene, drawAt({8, 8, 40, 30}));
    list.drawImage(scene, drawAt({56, 8, 80, 60}));
    list.pushTransform(Transform::translation(168, 38) * Transform::rotation(0.4f));
    list.drawImage(scene, drawAt({-20, -15, 40, 30}));
    list.popTransform();
    float x = 8;

    for (const Color& color : {Ink, Accent, Coral}) {
        ImageDraw icon = drawAt({x, 76, 24, 24});
        icon.colorize = true;
        icon.color = color;
        list.drawImage(bell, icon);
        x += 32;
    }

    ImageDraw large = drawAt({104, 76, 48, 48});
    large.colorize = true;
    large.color = Leaf;
    list.drawImage(bell, large);
    expectReference(render(list, 200, 130), "renderer/vectors");
    expectReference(render(list, 200, 130, 2), "renderer/vectors@2x");
}

TEST_F(ImageRendererTests, Paths)
{
    RenderList list;
    const auto star = geometry("M 30 4 L 37 24 L 56 24 L 41 36 L 47 56 L 30 44 L 13 56 L 19 36 L 4 24 L 23 24 Z");
    const auto pentagram = geometry("M 90 4 L 106 56 L 64 24 L 116 24 L 74 56 Z");
    ImageDraw fill;
    fill.colorize = true;
    fill.color = Coral;
    const PathShape starFill(star, FillRule::NonZero);
    fill.rect = starFill.bounds();
    list.drawImage(std::make_shared<PathShape>(star, FillRule::NonZero), fill);

    for (const FillRule rule : {FillRule::NonZero, FillRule::EvenOdd}) {
        const auto shape = std::make_shared<PathShape>(pentagram, rule);
        ImageDraw draw = fill;
        draw.color = Accent;
        draw.rect = shape->bounds();

        if (rule == FillRule::EvenOdd) {
            list.pushTransform(Transform::translation(64, 0));
        }

        list.drawImage(shape, draw);

        if (rule == FillRule::EvenOdd) {
            list.popTransform();
        }
    }

    // The joins and the caps of a stroke.
    const auto zigzag = geometry("M 8 90 L 24 70 L 40 90");
    float y = 0;

    for (const auto& [join, cap] : {std::pair{JoinStyle::Miter, CapStyle::Butt},
                                    std::pair{JoinStyle::Round, CapStyle::Round},
                                    std::pair{JoinStyle::Bevel, CapStyle::Square}}) {
        StrokeStyle style;
        style.width = 6;
        style.join = join;
        style.cap = cap;
        const auto shape = std::make_shared<PathShape>(zigzag, style);
        ImageDraw draw;
        draw.colorize = true;
        draw.color = Ink;
        draw.rect = shape->bounds();
        list.pushTransform(Transform::translation(y, 0));
        list.drawImage(shape, draw);
        list.popTransform();
        y += 44;
    }

    // A dashed circle, a curve with a gradient.
    StrokeStyle dashed;
    dashed.width = 3;
    dashed.dashes = {6, 4};
    dashed.cap = CapStyle::Round;
    const auto circle =
        std::make_shared<PathShape>(geometry("M 160 80 a 16 16 0 1 0 32 0 a 16 16 0 1 0 -32 0"), dashed);
    ImageDraw circleDraw;
    circleDraw.colorize = true;
    circleDraw.color = Leaf;
    circleDraw.rect = circle->bounds();
    list.drawImage(circle, circleDraw);
    StrokeStyle thick;
    thick.width = 8;
    thick.cap = CapStyle::Round;
    const auto wave = std::make_shared<PathShape>(geometry("M 8 116 C 40 96, 60 136, 92 116 S 150 96, 184 116"), thick);
    ImageDraw waveDraw;
    waveDraw.colorize = true;
    waveDraw.rect = wave->bounds();
    const std::array stops{GradientStop{0, Accent}, GradientStop{1, Coral}};
    waveDraw.gradient = list.addGradient(Gradient::linear({8, 0}, {184, 0}), stops);
    list.drawImage(wave, waveDraw);
    expectReference(render(list, 200, 130), "renderer/paths");
    expectReference(render(list, 200, 130, 1.5f), "renderer/paths@1.5x");
}

namespace {

// Two overlapping boxes and a text-like bar, the content of the layers.
void group(RenderList& list, float x, float y)
{
    list.drawBox({{x, y, 30, 30}, CornerRadii::all(4), Coral});
    list.drawBox({{x + 15, y + 12, 30, 30}, CornerRadii::all(4), Accent});
    list.drawBox({{x + 4, y + 34, 40, 4}, {}, Ink});
}

} // namespace

TEST_F(ImageRendererTests, Layers)
{
    RenderList list;
    // Without a layer the boxes show through each other; with one, the group is faded as a whole.
    list.pushTransform(Transform{1, 0, 0, 1, 0, 0});
    RenderList faded;
    group(faded, 8, 8);
    list.append(faded, 0.5f);
    list.popTransform();
    list.pushLayer({{64, 8, 48, 42}, 0.5f, {}});
    group(list, 64, 8);
    list.popLayer();
    // Nested: a layer at 0.5 in one at 0.5.
    list.pushLayer({{120, 8, 72, 42}, 0.5f, {}});
    list.drawBox({{120, 8, 72, 42}, {}, Leaf});
    list.pushLayer({{130, 14, 48, 42}, 0.5f, {}});
    group(list, 130, 14);
    list.popLayer();
    list.popLayer();
    // Rounded (antialiased), rotated, blurred, with a shadow, gray, masked.
    LayerEffect rounded;
    rounded.radii = CornerRadii::all(14);
    list.pushLayer({{8, 60, 48, 42}, 1, rounded});
    group(list, 8, 60);
    list.popLayer();
    list.pushTransform(Transform::translation(88, 80) * Transform::rotation(0.35f));
    list.pushLayer({{-24, -21, 48, 42}, 0.8f, rounded});
    group(list, -24, -21);
    list.popLayer();
    list.popTransform();
    LayerEffect blur;
    blur.blur = 3;
    list.pushLayer({{120, 60, 48, 42}, 1, blur});
    group(list, 120, 60);
    list.popLayer();
    LayerEffect shadow;
    shadow.shadowColor = {0, 0, 0, 0.45f};
    shadow.shadowOffset = {3, 4};
    shadow.shadowBlur = 6;
    list.pushLayer({{8, 112, 48, 42}, 1, shadow});
    group(list, 8, 112);
    list.popLayer();
    LayerEffect gray;
    gray.hasColorMatrix = true;
    gray.colorMatrix = {0.2126f, 0.7152f, 0.0722f, 0, 0, 0.2126f, 0.7152f, 0.0722f, 0, 0,
                        0.2126f, 0.7152f, 0.0722f, 0, 0, 0,       0,       0,       1, 0};
    list.pushLayer({{64, 112, 48, 42}, 1, gray});
    group(list, 64, 112);
    list.popLayer();
    list.pushLayer({{120, 112, 72, 42}, 1, {}});
    list.drawBox({{120, 112, 72, 42}, {}, Accent});
    group(list, 130, 112);
    list.pushMask();
    const std::array fade{GradientStop{0, Ink}, GradientStop{1, Ink.withAlpha(0)}};
    list.drawBox({{120, 112, 72, 42}, {}, {}, list.addGradient(Gradient::linear({120, 0}, {192, 0}), fade)});
    list.popMask();
    list.popLayer();
    const Image image = render(list, 200, 160);
    expectReference(image, "renderer/layers");
    // The group's opacity: where the boxes overlap, the blue at half over the background (not the coral through it).
    const Color background{0.96f, 0.96f, 0.98f, 1};
    const auto over = [&](const Color& color, float alpha) {
        return Color{color.red * alpha + background.red * (1 - alpha),
                     color.green * alpha + background.green * (1 - alpha),
                     color.blue * alpha + background.blue * (1 - alpha),
                     1};
    };
    expectPixel(image, 64 + 20, 8 + 20, over(Accent, 0.5f), 2);
    EXPECT_GE(m_renderer->statistics().targets, 9u);
    const std::size_t pooled = m_renderer->pooledTargets();
    // The next frame reuses the targets.
    (void)render(list, 200, 160);
    EXPECT_EQ(m_renderer->pooledTargets(), pooled);
    expectReference(render(list, 200, 160, 2), "renderer/layers@2x");
}

TEST_F(ImageRendererTests, ALayerOnAlignedPixelsIsExact)
{
    // The content of a layer at opacity 1 is the content without it.
    RenderList plain;
    group(plain, 10.5f, 7.25f);
    RenderList layered;
    layered.pushLayer({{10.5f, 7.25f, 48, 42}, 1, {}});
    group(layered, 10.5f, 7.25f);
    layered.popLayer();

    for (const float scale : {1.0f, 1.5f}) {
        const Image expected = render(plain, 70, 60, scale);
        const Image actual = render(layered, 70, 60, scale);
        ASSERT_EQ(expected.pixels.size(), actual.pixels.size());
        int different = 0;

        for (std::size_t i = 0; i < expected.pixels.size(); ++i) {
            different += std::abs(int(expected.pixels[i]) - int(actual.pixels[i])) > 1;
        }

        EXPECT_EQ(different, 0) << "scale " << scale;
    }
}

} // namespace ikizama::gui::tests
