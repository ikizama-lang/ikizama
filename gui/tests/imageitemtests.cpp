// U05: the items Image, Icon, Path and Layer (items/imageitem.h, items/pathitem.h, items/layeritem.h): what they paint,
// their sources decoded through the host of the scene (at once, or later as in an application), their textual tree;
// then the same from a component (gui/tests/images/showcase.ikui) run headless, and its pixels.
#include "gputest.h"
#include "scriptrun.h"

#include "items/imageitem.h"
#include "items/layeritem.h"
#include "items/pathitem.h"
#include "items/scene.h"
#include "items/scenehost.h"
#include "items/treedump.h"
#include "render/icons.h"
#include "render/imageloading.h"
#include "render/scenegraph.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <thread>
#include <vector>

namespace ikizama::gui::tests {

namespace {

const std::filesystem::path Images = std::filesystem::path(IKIZAMA_GUI_TESTS_SOURCE_DIR) / "images";

std::string imageFile(const std::string& name)
{
    const auto text = (Images / name).generic_u8string();
    return std::string(text.begin(), text.end());
}

std::shared_ptr<const Bitmap> bitmap(int width, int height)
{
    return std::make_shared<Bitmap>(
        Image{width, height, std::vector<std::uint8_t>(std::size_t(width) * std::size_t(height) * 4, 255)});
}

// The window list of the scene, flattened as the render thread does it (its copy of the nodes kept from frame to
// frame: a delta has only what changed).
RenderList rendered(Scene& scene)
{
    static std::map<const Scene*, SceneGraph> graphs;
    SceneDelta delta;
    scene.update(delta);
    SceneGraph& graph = graphs[&scene];
    graph.apply(delta);
    RenderList list;
    graph.render(list);
    return list;
}

// A host that decodes later, when the test says so (an application's loader).
class LaterHost : public SceneHost
{
public:
    void loadImage(const std::string& path, bool asynchronous, std::function<void(ImageResult)> function) override
    {
        if (!asynchronous) {
            SceneHost::loadImage(path, asynchronous, std::move(function));
            return;
        }

        m_waiting.emplace_back(path, std::move(function));
    }

    void deliver()
    {
        auto waiting = std::move(m_waiting);
        m_waiting.clear();

        for (auto& [path, function] : waiting) {
            function(loadImageFile(path));
        }
    }

    [[nodiscard]] std::size_t waiting() const
    {
        return m_waiting.size();
    }

private:
    std::vector<std::pair<std::string, std::function<void(ImageResult)>>> m_waiting;
};

} // namespace

TEST(ImageItemTests, FillModesPlaceTheImage)
{
    Scene scene;
    scene.setSize({200, 200});
    auto image = std::make_shared<ImageItem>();
    image->setContent(bitmap(40, 20));
    scene.root().appendChild(image);
    EXPECT_EQ(image->status(), ImageStatus::Ready);
    // Its implicit size is the image's.
    EXPECT_EQ(image->width(), 40);
    EXPECT_EQ(image->height(), 20);
    image->setSize({100, 100});
    const auto draw = [&] {
        const RenderList list = rendered(scene);
        EXPECT_EQ(list.imageDraws().size(), 1u);
        return list.imageDraws().empty() ? ImageDraw{} : list.imageDraws()[0];
    };
    EXPECT_EQ(draw().rect, (Rect{0, 0, 100, 100}));
    image->setFillMode(FillMode::Fit);
    EXPECT_EQ(draw().rect, (Rect{0, 25, 100, 50}));
    image->setFillMode(FillMode::Fill);
    const ImageDraw fill = draw();
    EXPECT_EQ(fill.rect, (Rect{0, 0, 100, 100}));
    EXPECT_EQ(fill.source, (Rect{10, 0, 20, 20}));
    image->setFillMode(FillMode::Center);
    EXPECT_EQ(draw().rect, (Rect{30, 40, 40, 20}));
    image->setFillMode(FillMode::Tile);
    EXPECT_TRUE(draw().tile);
    EXPECT_EQ(draw().tileSize, (Size{40, 20}));
    // Its corners at their size: nine pieces.
    image->setFillMode(FillMode::NinePatch);
    image->setSlices(BorderWidths::all(5));
    const RenderList list = rendered(scene);
    ASSERT_EQ(list.imageDraws().size(), 9u);
    EXPECT_EQ(list.imageDraws()[0].rect, (Rect{0, 0, 5, 5}));
    EXPECT_EQ(list.imageDraws()[0].source, (Rect{0, 0, 5, 5}));
    EXPECT_EQ(list.imageDraws()[4].rect, (Rect{5, 5, 90, 90}));
    EXPECT_EQ(list.imageDraws()[4].source, (Rect{5, 5, 30, 10}));
    EXPECT_EQ(list.imageDraws()[8].rect, (Rect{95, 95, 5, 5}));
    image->setFillMode(FillMode::Stretch);
    image->setSmooth(false);
    image->setRadius(10);
    image->setColor({1, 1, 1, 0.5f});
    EXPECT_EQ(draw().sampling, ImageSampling::Pixelated);
    EXPECT_EQ(draw().radii, CornerRadii::all(10));
    EXPECT_EQ(dumpTree(scene.root(), {.properties = true}),
              "@1 Item [0,0 200x200]\n"
              "  @2 Image [0,0 100x100] smooth=false color=#ffffff80 radius=10 sourceSize=40x20\n");
}

TEST(ImageItemTests, FilesAreDecodedInEveryFormat)
{
    Scene scene;

    for (const auto& [name, width, height] : {std::tuple{"landscape.jpg", 160, 100},
                                              std::tuple{"landscape.webp", 160, 100},
                                              std::tuple{"heart.png", 12, 12},
                                              std::tuple{"badge.svg", 48, 48}}) {
        auto image = std::make_shared<ImageItem>();
        scene.root().appendChild(image);
        image->setSource(name, imageFile(name));
        EXPECT_EQ(image->status(), ImageStatus::Ready) << name << ": " << image->error();
        EXPECT_EQ(image->sourceSize(), (Size{float(width), float(height)})) << name;
        EXPECT_EQ(image->content()->kind(),
                  std::string_view(name).ends_with(".svg") ? ImageContent::Kind::Vector : ImageContent::Kind::Bitmap);
    }

    // A file read again while its content lives is the same content.
    EXPECT_EQ(loadImageFile(imageFile("heart.png")).content.get(), loadImageFile(imageFile("heart.png")).content.get());
}

// The decoders of SDL3_image for the formats that are not in the documentation are never reached.
TEST(ImageItemTests, OnlyTheDocumentedFormatsAreRead)
{
    using namespace std::string_view_literals;

    // A correct bitmap of Windows, of a white pixel.
    constexpr auto bitmap =
        "BM\x3a\0\0\0\0\0\0\0\x36\0\0\0\x28\0\0\0\x01\0\0\0\x01\0\0\0\x01\0\x18\0\0\0\0\0"
        "\x04\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\xff\xff\xff\0"sv;

    for (const auto& [name, bytes] : {std::pair{"white.bmp", bitmap},
                                      std::pair{"white.png", bitmap},
                                      std::pair{"image.xcf", "gimp xcf file\0"sv},
                                      std::pair{"cursor.ani", "RIFF\x04\0\0\0ACON"sv},
                                      std::pair{"empty.png", ""sv}}) {
        const auto result = decodeImage(bytes, name);
        EXPECT_EQ(result.content, nullptr) << name;
        EXPECT_NE(result.error.find("not an image that can be read"), std::string::npos) << result.error;
    }

    EXPECT_NE(decodeImage(bitmap, "white.bmp").error.find("the formats are PNG, JPEG, WebP and SVG"),
              std::string::npos);
}

TEST(ImageItemTests, AFileThatCannotBeReadIsAnError)
{
    Scene scene;
    std::vector<std::string> warnings;
    scene.setOnWarning([&](std::string_view message) { warnings.emplace_back(message); });
    auto image = std::make_shared<ImageItem>();
    scene.root().appendChild(image);
    image->setSource("missing.png", imageFile("missing.png"));
    EXPECT_EQ(image->status(), ImageStatus::Error);
    EXPECT_FALSE(image->content());
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_TRUE(warnings[0].starts_with("error[U0009]: cannot load the image: cannot read ")) << warnings[0];
    // Not an image: the file of a font.
    image->setSource("not an image", imageFile("../fonts/OFL-NotoSansJP.txt"));
    EXPECT_EQ(image->status(), ImageStatus::Error);
    EXPECT_EQ(describeItem(*image), "@2 Image \"not an image\" [0,0 0x0] error");
    image->setSource("");
    EXPECT_EQ(image->status(), ImageStatus::Null);
}

TEST(ImageItemTests, ASourceSetOutsideASceneLoadsInIt)
{
    auto image = std::make_shared<ImageItem>();
    image->setSource("heart.png", imageFile("heart.png"));
    EXPECT_EQ(image->status(), ImageStatus::Loading);
    Scene scene;
    scene.root().appendChild(image);
    EXPECT_EQ(image->status(), ImageStatus::Ready);
    EXPECT_EQ(image->width(), 12);
}

TEST(ImageItemTests, AsynchronousSourcesAreReadyLater)
{
    // Before the scene, which asks it for the drags when it goes.
    LaterHost host;
    Scene scene;
    scene.setHost(&host);
    auto image = std::make_shared<ImageItem>();
    scene.root().appendChild(image);
    image->setSource("landscape.jpg", imageFile("landscape.jpg"));
    EXPECT_EQ(image->status(), ImageStatus::Loading);
    EXPECT_EQ(describeItem(*image), "@2 Image \"landscape.jpg\" [0,0 0x0] loading");
    // A newer source wins over the one still loading.
    image->setSource("heart.png", imageFile("heart.png"));
    EXPECT_EQ(host.waiting(), 2u);
    host.deliver();
    EXPECT_EQ(image->status(), ImageStatus::Ready);
    EXPECT_EQ(image->sourceSize(), (Size{12, 12}));
    // Synchronous: at once.
    image->setAsynchronous(false);
    image->setSource("badge.svg", imageFile("badge.svg"));
    EXPECT_EQ(image->status(), ImageStatus::Ready);
    // An item gone before its image is ready is not touched.
    image->setAsynchronous(true);
    image->setSource("landscape.webp", imageFile("landscape.webp"));
    image->removeFromParent();
    image.reset();
    host.deliver();
}

TEST(ImageItemTests, TheLoaderDecodesOnItsThread)
{
    std::atomic<int> notified{0};
    ImageLoader loader([&notified] { ++notified; });
    std::vector<ImageResult> results;
    loader.load(imageFile("heart.png"), [&](ImageResult result) { results.push_back(std::move(result)); });
    loader.load(imageFile("missing.png"), [&](ImageResult result) { results.push_back(std::move(result)); });
    EXPECT_EQ(loader.pending(), 2u);
    const auto start = std::chrono::steady_clock::now();

    while (results.size() < 2 && std::chrono::steady_clock::now() - start < std::chrono::seconds(10)) {
        loader.deliver();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    ASSERT_EQ(results.size(), 2u);
    EXPECT_TRUE(results[0].content);
    EXPECT_FALSE(results[1].content);
    EXPECT_FALSE(results[1].error.empty());
    EXPECT_EQ(loader.pending(), 0u);
    EXPECT_EQ(notified, 2);
}

TEST(ImageItemTests, IconsByTheirNames)
{
    EXPECT_GE(embeddedIcons().size(), 200u);

    // Sorted by name (the search), "bell" before "bell-off".
    for (std::size_t i = 1; i < embeddedIcons().size(); ++i) {
        EXPECT_LT(embeddedIcons()[i - 1].name, embeddedIcons()[i].name);
    }

    EXPECT_TRUE(iconSvg("bell"));
    EXPECT_TRUE(iconSvg("bell-off"));
    EXPECT_FALSE(iconSvg("bel"));
    Scene scene;
    scene.setSize({100, 100});
    std::vector<std::string> warnings;
    scene.setOnWarning([&](std::string_view message) { warnings.emplace_back(message); });
    auto icon = std::make_shared<IconItem>();
    scene.root().appendChild(icon);
    // 24 × 24 while it has nothing.
    EXPECT_EQ(icon->width(), 24);
    icon->setSource("save");
    EXPECT_EQ(icon->status(), ImageStatus::Ready);
    EXPECT_EQ(icon->sourceSize(), (Size{24, 24}));
    icon->setColor({1, 0, 0, 1});
    const RenderList list = rendered(scene);
    ASSERT_EQ(list.imageDraws().size(), 1u);
    EXPECT_TRUE(list.imageDraws()[0].colorize);
    EXPECT_EQ(list.imageDraws()[0].color, (Color{1, 0, 0, 1}));
    // A name that is not one: an error that tells the closest.
    icon->setSource("serach");
    EXPECT_EQ(icon->status(), ImageStatus::Error);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_EQ(warnings[0], "error[U0010]: no icon is named \"serach\": did you mean \"search\"?");
    // A file is drawn in its color too.
    icon->setSource("badge.svg", imageFile("badge.svg"));
    EXPECT_EQ(icon->status(), ImageStatus::Ready);
    EXPECT_EQ(icon->width(), 48);
    EXPECT_EQ(dumpTree(scene.root(), {.properties = true}),
              "@1 Item [0,0 100x100]\n"
              "  @2 Icon \"badge.svg\" [0,0 48x48] color=#ff0000\n");
}

TEST(PathItemTests, AShapeFromPathData)
{
    Scene scene;
    scene.setSize({100, 100});
    auto path = std::make_shared<PathItem>();
    scene.root().appendChild(path);
    path->setData("M 10 10 L 50 10 L 50 30 Z");
    EXPECT_TRUE(path->dataError().empty());
    // Its implicit size reaches what it draws: the line of 1, half outside the shape (a miter of the corners).
    EXPECT_GE(path->width(), 50.5f);
    EXPECT_GE(path->height(), 30.5f);
    // Not filled by default: on the line only.
    EXPECT_FALSE(path->contains({40, 15}));
    EXPECT_TRUE(path->contains({30, 10}));
    path->setFill({0, 0, 1, 1});
    EXPECT_TRUE(path->contains({40, 15}));
    EXPECT_FALSE(path->contains({15, 25}));
    // A fill and a stroke: two coverages, colored.
    RenderList list = rendered(scene);
    ASSERT_EQ(list.imageDraws().size(), 2u);
    EXPECT_EQ(list.imageDraws()[0].color, (Color{0, 0, 1, 1}));
    EXPECT_TRUE(list.imageDraws()[1].colorize);
    path->setStroke(Color::transparent());
    path->setStrokeWidth(4);
    path->setDashes({4, 2});
    path->setCapStyle(CapStyle::Round);
    path->setJoinStyle(JoinStyle::Bevel);
    list = rendered(scene);
    EXPECT_EQ(list.imageDraws().size(), 1u);
    EXPECT_EQ(describeItem(*path, {.properties = true}),
              "@2 Path [0,0 52x32] fill=#0000ff stroke=#00000000 strokeWidth=4 joinStyle=bevel capStyle=round "
              "dashes=4,2");
    // Data that is not valid draws nothing.
    path->setData("M 10 Q");
    EXPECT_FALSE(path->dataError().empty());
    EXPECT_TRUE(rendered(scene).imageDraws().empty());
    EXPECT_EQ(path->width(), 0);
}

TEST(LayerItemTests, ALayerAndItsMaskAreInTheNode)
{
    Scene scene;
    scene.setSize({100, 100});
    auto layer = std::make_shared<LayerItem>();
    layer->setSize({80, 60});
    auto content = std::make_shared<Rectangle>();
    auto mask = std::make_shared<Rectangle>();
    layer->appendChild(content);
    layer->appendChild(mask);
    scene.root().appendChild(layer);
    layer->setRadius(8);
    layer->setBlur(2);
    layer->setSaturation(0);
    layer->setMask(mask);
    layer->setOpacity(0.5f);
    SceneDelta delta;
    scene.update(delta);
    SceneGraph graph;
    graph.apply(delta);
    const SceneGraph::Node* node = graph.node(layer->node());
    ASSERT_NE(node, nullptr);
    ASSERT_TRUE(node->properties.layer);
    EXPECT_EQ(node->properties.layer->radii, CornerRadii::all(8));
    EXPECT_EQ(node->properties.layer->blur, 2);
    EXPECT_TRUE(node->properties.layer->hasColorMatrix);
    EXPECT_EQ(node->properties.mask, mask->node());
    // Drawn: the layer with the opacity, its content, then the mask.
    RenderList list;
    graph.render(list);
    std::vector<RenderList::CommandType> types;

    for (const auto& command : list.commands()) {
        types.push_back(command.type);
    }

    EXPECT_EQ(types,
              (std::vector{RenderList::CommandType::PushLayer,
                           RenderList::CommandType::Box,
                           RenderList::CommandType::PushMask,
                           RenderList::CommandType::Box,
                           RenderList::CommandType::PopMask,
                           RenderList::CommandType::PopLayer}));
    EXPECT_EQ(list.layers()[0].opacity, 0.5f);
    EXPECT_EQ(list.layers()[0].rect, (Rect{0, 0, 80, 60}));
    EXPECT_EQ(describeItem(*layer, {.properties = true}),
              "@2 Layer [0,0 80x60] opacity=0.5 radius=8 blur=2 saturation=0 mask=@4");
    // The mask removed from the layer: none.
    layer->removeChild(*mask);
    delta.clear();
    scene.update(delta);
    graph.apply(delta);
    EXPECT_EQ(graph.node(layer->node())->properties.mask, NoNode);
}

TEST(LayerItemTests, ColorAdjustments)
{
    // Saturation 0: the luminance on the three channels; contrast 0: middle gray; brightness 0: black.
    const auto gray = colorAdjustment(0, 1, 1);
    EXPECT_FLOAT_EQ(gray[0], 0.2126f);
    EXPECT_FLOAT_EQ(gray[6], 0.7152f);
    const auto flat = colorAdjustment(1, 0, 1);
    EXPECT_FLOAT_EQ(flat[0], 0);
    EXPECT_FLOAT_EQ(flat[4], 0.5f);
    const auto black = colorAdjustment(1, 1, 0);
    EXPECT_FLOAT_EQ(black[0], 0);
    EXPECT_FLOAT_EQ(black[18], 1);
    const auto same = colorAdjustment(1, 1, 1);
    EXPECT_EQ(same, (std::array<float, 20>{1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0}));
}

// The component, headless: its tree (the paths of a module in a folder made relative to the program), then its pixels.
TEST(ImageModuleTests, AComponentWithImages)
{
    ScriptOptions script;
    script.path = Images / "showcase.ikui";
    ScriptRun run(std::move(script), true, 2);
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    const std::string tree = run.tree();
    EXPECT_NE(tree.find("@9 Image \"heart.png\" [304,8 24x24] smooth=false sourceSize=12x12"), std::string::npos)
        << tree;
    EXPECT_NE(tree.find("@10 Image \"parts/dot.svg\" [332,8 24x24] sourceSize=16x16"), std::string::npos) << tree;
    EXPECT_NE(tree.find("@12 Icon \"save\" [8,76 24x24] color=#1c7ed6"), std::string::npos) << tree;
    EXPECT_NE(tree.find("@21 Layer [118,108 72x48] opacity=0.6 radius=10 shadow=#00000066 0,3 8"), std::string::npos)
        << tree;
    EXPECT_EQ(tree.find(" error"), std::string::npos) << tree;

    if (!run.application().hasGpu()) {
        GTEST_SKIP() << "no GPU device";
    }

    expectReference(run.application().readPixels(run.firstWindow()), "module/images@2x", 4);
}

TEST(ImageModuleTests, TheErrorsOfTheScripts)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;

const window = ui::Window(title: "Errors", width: 100.0, height: 100.0);
window.content.add(ui::Icon(source: "serach"));
window.content.add(ui::Image(source: "nowhere.png"));
const path = ui::Path();
window.content.add(path);
path.data = "M 0 0 Q";
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    const auto warnings = joined(run.warnings());
    EXPECT_NE(warnings.find("error[U0010]: no icon is named \"serach\": did you mean \"search\"?"), std::string::npos)
        << warnings;
    EXPECT_NE(warnings.find("error[U0009]: cannot load the image: cannot read nowhere.png"), std::string::npos)
        << warnings;
    const auto errors = joined(run.errors());
    EXPECT_NE(errors.find("E0505"), std::string::npos) << errors;
    EXPECT_NE(errors.find("the data of a ui::Path: not valid SVG path data"), std::string::npos) << errors;
}

} // namespace ikizama::gui::tests
