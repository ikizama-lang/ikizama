// U30: an application in C++ with its own items, models and surfaces drawn with SDL_GPU (ikizama/gui.h,
// docs/embedding.md): a class of items written in C++ in a script and in a component (properties, bindings, handlers of
// its signals, constructor), a model of C++ in a view, the App that runs a program, the declarations of the module of
// the application for the tools, and a surface painted by the application.
#include "rendertest.h"
#include "scriptrun.h"

#include "items/scene.h"
#include "render/scenegraph.h"

#include <ikizama/core/common/nativedeclarations.h>
#include <ikizama/gui.h>

#include <gtest/gtest.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

using core::common::NativeContext;
using core::common::Type;
using core::common::VariableType;

// A meter: a bar filled to its value (0 to 1), which the user picks with a press.
class Meter : public Item
{
public:
    static constexpr PropertyKey valueKey{"value"};
    static constexpr PropertyKey colorKey{"color"};

    Meter()
    {
        setAcceptedButtons(buttons::Left);
    }

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Meter";
    }
    [[nodiscard]] double value() const
    {
        return m_value;
    }
    void setValue(double value)
    {
        if (assignProperty(valueKey, m_value, std::clamp(value, 0.0, 1.0))) {
            update();
        }
    }
    [[nodiscard]] const Color& color() const
    {
        return m_color;
    }
    void setColor(const Color& color)
    {
        if (assignProperty(colorKey, m_color, color)) {
            update();
        }
    }
    void describe(ItemDescription& description) const override
    {
        Item::describe(description);
        description.properties.emplace_back("value", std::to_string(int(std::lround(m_value * 100))) + "%");
    }

    Signal<double> picked;

protected:
    void paint(RenderList& list) const override
    {
        const Rect bounds = boundingRect();
        list.drawBox({bounds, CornerRadii::all(4), Color::rgb(0xe5e7eb)});
        list.drawBox({{0, 0, bounds.width * float(m_value), bounds.height}, CornerRadii::all(4), m_color});
    }
    // A value that the user gives keeps the binding that the program gave (only propertyChanged(), as an input of the
    // controls): the handler of the signal writes what the binding reads.
    void pointerPressed(PointerEvent& event) override
    {
        const double value = std::clamp(width() > 0 ? double(event.position.x / width()) : 0.0, 0.0, 1.0);

        if (value != m_value) {
            m_value = value;
            propertyChanged(valueKey);
            update();
        }

        picked.emit(m_value);
    }

private:
    double m_value = 0;
    Color m_color = Color::rgb(0x2563eb);
};

// A model of the numbers from 0 that counts the elements it made.
class Numbers : public HostModel
{
public:
    Numbers(UiModule& ui, std::size_t count) : HostModel(ui), m_count(count)
    {
    }

    [[nodiscard]] std::size_t count() const override
    {
        return m_count;
    }
    [[nodiscard]] embed::Value element(embed::Vm& /*vm*/, std::size_t index) override
    {
        ++made;
        return embed::Value(std::int64_t(m_first + index));
    }
    // Elements at the start, with the numbers before the first one.
    void prepend(std::size_t count)
    {
        m_first -= std::int64_t(count);
        m_count += count;
        inserted(0, count);
    }

    std::size_t made = 0;

private:
    std::size_t m_count;
    std::int64_t m_first = 0;
};

// The module `app` of the tests: app::Meter and app::numbers().
struct AppModule
{
    std::shared_ptr<Numbers> numbers;
};

void addApplication(Natives& natives, AppModule& application, std::size_t count = 1000)
{
    auto& module = natives.module("app");
    ItemType<Meter> meter(natives, module, "Meter");
    meter
        .real(
            "value",
            &Meter::valueKey,
            [](const Meter& m) { return m.value(); },
            [](Meter& m, double v) { m.setValue(v); },
            {"Meter", core::common::Variant(ikireal64_t{0}), 0.0, 1.0, 0.01},
            "How full it is, from 0 to 1.")
        .color(
            "color",
            &Meter::colorKey,
            [](const Meter& m) { return m.color(); },
            [](Meter& m, const Color& c) { m.setColor(c); },
            {"Meter", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The color of the bar.")
        .signal("onPicked", &Meter::picked, "The user picked a value with a press.")
        .method(
            "reset",
            module::fn({}, module::NONE),
            [](NativeContext&, Meter& m, auto) {
                m.setValue(0);
                return module::none();
            },
            {},
            "Empties it.")
        .document("A bar filled to its value.")
        .addConstructor("A meter, empty.");
    application.numbers = std::make_shared<Numbers>(natives.ui(), count);
    module.add("numbers",
               Type::function({}, HostModel::modelType(natives.ui(), Type(VariableType::Int))),
               [&application](NativeContext& context, auto) { return application.numbers->value(context); });
}

ScriptOptions withApplication(ScriptOptions options, AppModule& application, std::size_t count = 1000)
{
    options.natives = std::make_shared<Natives>();
    addApplication(*options.natives, application, count);
    return options;
}

ScriptOptions component(std::string text)
{
    ScriptOptions options;
    options.source = std::move(text);
    options.name = "test.ikui";
    return options;
}

} // namespace

TEST(EmbeddingTests, AnItemOfCppInAScript)
{
    AppModule application;
    ScriptRun run(withApplication(ScriptRun::source(R"(
import io;
import ui;
import app;

const window = ui::Window(title: "Meters", width: 200.0, height: 100.0);
const meter = app::Meter(value: 0.25, width: 100.0, height: 20.0, x: 10.0, y: 10.0);
const follower = app::Meter(width: 100.0, height: 20.0, x: 10.0, y: 50.0);
follower.properties.value.bind(() => 1.0 - meter.value);
meter.onPicked((value) => io::println($"picked {value}"));
meter.properties.value.onChanged((value) => io::println($"changed {value}"));
window.content.add(meter);
window.content.add(follower);
const item : ui::Item = meter;
io::println($"{meter.value} {follower.value} {item.width}");
meter.value = 0.75;
io::println($"{follower.value}");
follower.reset();
)"),
                                  application));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    // The handlers of the changes run once the code that made them returns (a batch of the graph).
    EXPECT_EQ(run.output(), "0.25 0.75 100\n0.25\nchanged 0.75\n");
    EXPECT_TRUE(run.errors().empty()) << run.errors().front();
    // The binding broke when the program wrote the value.
    const std::string tree = run.tree();
    EXPECT_NE(tree.find(" Meter [10,10 100x20] value=75%"), std::string::npos) << tree;
    EXPECT_NE(tree.find(" Meter [10,50 100x20] value=0%"), std::string::npos) << tree;

    // The press of the user picks a value: the signal reaches the handler of the script.
    run.click(60, 20);
    EXPECT_EQ(run.output(), "0.25 0.75 100\n0.25\nchanged 0.75\npicked 0.5\nchanged 0.5\n");
}

TEST(EmbeddingTests, AnItemOfCppInAComponent)
{
    AppModule application;
    ScriptRun run(withApplication(component(R"(
import ui;
import app;

export component Main : ui::Window {
    property level : real = 0.5;

    width: 240.0;
    height: 120.0;

    app::Meter {
        id: meter;
        x: 20.0;
        y: 20.0;
        width: 200.0;
        height: 20.0;
        value: level;
        color: if (level > 0.7) ui::color("#dc2626") else ui::color("#16a34a");

        onPicked(value) { level = value; }
    }
    ui::Text {
        y: 60.0;
        text: $"{meter.value}";
    }
}
)"),
                                  application));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_TRUE(run.errors().empty()) << run.errors().front();
    std::string tree = run.tree();
    EXPECT_NE(tree.find("Meter #meter [20,20 200x20] value=50% bound=color,value"), std::string::npos) << tree;
    EXPECT_NE(tree.find("\"0.5\""), std::string::npos) << tree;
    // The handler writes the property, whose binding gives the value again (kept: the press of the user is not a write
    // of the program) and the color.
    run.click(20 + 200 * 0.75f, 30);
    tree = run.tree();
    EXPECT_NE(tree.find("Meter #meter [20,20 200x20] value=75% bound=color,value"), std::string::npos) << tree;
    EXPECT_NE(tree.find("\"0.75\""), std::string::npos) << tree;
}

TEST(EmbeddingTests, AModelOfCppInAView)
{
    AppModule application;
    ScriptRun run(withApplication(component(R"(
import ui;
import app;

const numbers = app::numbers();

export component Main : ui::Window {
    width: 200.0;
    height: 200.0;

    ui::ListView {
        id: list;
        anchors.fill: parent;

        for (index, number in numbers) {
            ui::Text { height: 20.0; text: $"{index}: {number}"; }
        }
    }
    ui::Text {
        anchors.bottom: parent.bottom;
        text: $"{numbers.count} numbers";
    }
}
)"),
                                  application,
                                  100000));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_TRUE(run.errors().empty()) << run.errors().front();
    std::string tree = run.tree();
    EXPECT_NE(tree.find("\"0: 0\""), std::string::npos) << tree;
    EXPECT_NE(tree.find("\"100000 numbers\""), std::string::npos) << tree;
    // Only the rows in sight (and a few around them) were made.
    std::atomic<std::size_t> made = 0;
    run.application().postCall([&](VmThread&) { made = application.numbers->made; });
    run.iterate(2);
    EXPECT_GT(made.load(), 5u);
    EXPECT_LT(made.load(), 100u);

    // A change of C++ on the VM thread: the views and the bindings follow (the elements made with a step of the collector
    // after every allocation: they are traced by the model).
    run.application().postCall([&](VmThread& thread) {
        thread.vm().machine().setGcStressMode(core::vm::Heap::Stress::Full);
        application.numbers->prepend(3);
    });
    run.iterate(3);
    tree = run.tree();
    EXPECT_NE(tree.find("\"0: -3\""), std::string::npos) << tree;
    EXPECT_NE(tree.find("\"100003 numbers\""), std::string::npos) << tree;
}

TEST(EmbeddingTests, TheAppRunsAProgram)
{
    std::string output;
    std::string tree;
    AppOptions options;
    options.source = R"(
import io;
import ui;
import app;

const window = ui::Window(title: "App", width: 160.0, height: 60.0);
window.content.add(app::Meter(value: 0.41, width: 100.0, height: 10.0));
io::println($"started {app::numbers().get(41)}");
)";
    options.name = "main.iki";
    options.application.headless = true;
    options.application.frames = 5;
    options.application.gpu = false;
    options.application.fonts.systemFonts = false;
    options.application.vm.onOutput = [&output](std::string_view text) {
        output += text;
    };
    options.onTree = [&tree](WindowId, const std::string& text) {
        tree += text;
    };
    options.treeOptions.properties = true;
    App app(std::move(options));
    AppModule application;
    addApplication(app.natives(), application);
    std::atomic<bool> posted = false;
    // Before the start it waits; it runs on the VM thread after the top level.
    app.post([&](VmThread& thread) {
        output += "posted " + std::to_string(thread.vm().context().arguments().size()) + "\n";
        posted = true;
    });
    std::string error;
    ASSERT_TRUE(app.start(error)) << error;

    while (app.iterate()) {
    }

    app.shutdown();
    EXPECT_TRUE(posted);
    EXPECT_EQ(app.exitCode(), 0);
    EXPECT_EQ(output, "started 41\nposted 0\n");
    EXPECT_NE(tree.find(" Meter [0,0 100x10] value=41%"), std::string::npos) << tree;
}

TEST(EmbeddingTests, TheAppTellsTheErrorsOfTheProgram)
{
    std::string errors;
    AppOptions options;
    options.source = "import app;\nconst meter = app::Meter(value: \"full\");\n";
    options.name = "main.iki";
    options.application.headless = true;
    options.application.gpu = false;
    options.application.log = [&errors](LogLevel level, std::string_view message) {
        if (level == LogLevel::Error) {
            errors += message;
        }
    };
    App app(std::move(options));
    AppModule application;
    addApplication(app.natives(), application);
    std::string error;
    ASSERT_TRUE(app.start(error)) << error;

    while (app.iterate()) {
    }

    app.shutdown();
    EXPECT_EQ(app.exitCode(), 1);
    EXPECT_NE(errors.find("E0300"), std::string::npos) << errors;
}

// The declarations of the module of the application, for the tools: read after those of ui, the meter is an item.
TEST(EmbeddingTests, TheDeclarationsOfTheModuleOfTheApplication)
{
    Natives natives;
    AppModule application;
    addApplication(natives, application);
    const std::string ui = core::common::writeNativeDeclarations(natives.registry(), {"ui"});
    const std::string app = core::common::writeNativeDeclarations(natives.registry(), {"app"});
    EXPECT_NE(app.find("\"Meter\""), std::string::npos);
    EXPECT_NE(app.find("ui::Item"), std::string::npos);
    core::common::NativeRegistry read;
    core::stdlib::addStandardLibrary(read);
    core::common::readNativeDeclarations(ui, read);
    core::common::readNativeDeclarations(app, read);
    const auto* meter = read.findClass("app::Meter");
    ASSERT_NE(meter, nullptr);
    EXPECT_TRUE(meter->isOrDerivesFrom("ui::Item"));
    // A component of the application compiles with them alone.
    embed::Vm vm({.natives = &read});
    const auto program = vm.compile(R"(
import ui;
import app;

export component Main : ui::Window {
    app::Meter { value: 0.5; onPicked(value) { } }
}
)",
                                    "main.ikui");
    EXPECT_TRUE(program.ok()) << (program.ok() ? "" : program.error().text);
}

namespace {

// Paints its surface with a color: a render pass that clears it.
class ColorPainter : public GpuPainter
{
public:
    void paint(const GpuTarget& target) override
    {
        SDL_GPUColorTargetInfo info{};
        info.texture = target.texture;
        info.load_op = SDL_GPU_LOADOP_CLEAR;
        info.store_op = SDL_GPU_STOREOP_STORE;
        const Color c = color;
        info.clear_color = {c.red * c.alpha, c.green * c.alpha, c.blue * c.alpha, c.alpha};
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(target.commands, &info, 1, nullptr));
        ++painted;
        width = target.width;
        height = target.height;
    }
    void release(SDL_GPUDevice* /*device*/) override
    {
        ++released;
    }

    Color color = Color::rgb(0xff0000);
    int painted = 0;
    int released = 0;
    int width = 0;
    int height = 0;
};

class SurfaceRenderTests : public RenderTest
{
protected:
    Image draw(Scene& scene, float scale)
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

} // namespace

TEST_F(SurfaceRenderTests, TheApplicationPaintsASurface)
{
    auto painter = std::make_shared<ColorPainter>();
    Scene scene;
    scene.setSize({100, 60});
    auto item = std::make_shared<GpuItem>(painter);
    item->setPosition({10, 10});
    item->setSize({40, 20});
    item->setOpacity(0.5f);
    scene.root().appendChild(item);
    // A texture of the size on the screen, painted once while it does not change.
    Image image = draw(scene, 2);
    EXPECT_EQ(painter->painted, 1);
    EXPECT_EQ(painter->width, 80);
    EXPECT_EQ(painter->height, 40);
    const Color background{0.96f, 0.96f, 0.98f, 1};
    const auto over = [&](const Color& color) {
        return Color{background.red * 0.5f + color.red * 0.5f,
                     background.green * 0.5f + color.green * 0.5f,
                     background.blue * 0.5f + color.blue * 0.5f,
                     1};
    };
    expectPixel(image, 60, 40, over(painter->color), 2);
    expectPixel(image, 10, 10, background, 1);
    image = draw(scene, 2);
    EXPECT_EQ(painter->painted, 1);

    // Invalidated: painted again; resized: a new texture.
    painter->color = Color::rgb(0x0000ff);
    item->requestRender();
    image = draw(scene, 2);
    EXPECT_EQ(painter->painted, 2);
    expectPixel(image, 60, 40, over(painter->color), 2);
    item->setSize({20, 20});
    image = draw(scene, 2);
    EXPECT_EQ(painter->painted, 3);
    EXPECT_EQ(painter->width, 40);
    EXPECT_EQ(painter->released, 0);

    // No longer drawn: released after a while, on the render thread.
    item->setVisible(false);

    for (int frame = 0; frame < 70; ++frame) {
        draw(scene, 2);
    }

    EXPECT_EQ(painter->released, 1);
}

} // namespace ikizama::gui::tests
