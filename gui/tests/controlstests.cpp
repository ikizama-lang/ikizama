// U20: what the theme of the controls stands on: the appearance of the application and the changes of the system, the
// library embedded in the programs, the states and the sizes that a control gives and reads, the colors. The theme and the
// controls themselves are tested as an application (apps/theme.iki).
#include "items/mousearea.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "module/libraries.h"
#include "reactive/graph.h"
#include "reactive/property.h"
#include "render/colormath.h"
#include "scriptrun.h"
#include "textfonts.h"
#include "window/appearance.h"

#include <ikizama/core/common/bytecode.h>

#include <gtest/gtest.h>

#include <cmath>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace ikizama::gui::tests {

namespace {

ScriptOptions component(std::string text)
{
    ScriptOptions options;
    options.source = std::move(text);
    options.name = "test.ikui";
    return options;
}

void expectNoErrors(ScriptRun& run)
{
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

} // namespace

TEST(AppearanceTests, Words)
{
    AppearanceOptions options;
    std::string error;
    EXPECT_EQ(appearanceText(options), "system (light) normal");
    ASSERT_TRUE(readAppearance(" dark  compact #e11d48 high-contrast ", options, error));
    EXPECT_EQ(appearanceText(options), "dark compact #e11d48 high-contrast");
    // Only what is named changes.
    ASSERT_TRUE(readAppearance("light teal", options, error));
    EXPECT_EQ(appearanceText(options), "light compact #008080 high-contrast");
    ASSERT_TRUE(readAppearance("system normal default-accent system-contrast", options, error));
    EXPECT_EQ(options, AppearanceOptions());
    ASSERT_TRUE(readAppearance("", options, error));
    // A wrong word changes nothing.
    EXPECT_FALSE(readAppearance("touch darker", options, error));
    EXPECT_NE(error.find("`darker` is not an appearance: `system`, `light` or `dark`"), std::string::npos);
    EXPECT_EQ(options, AppearanceOptions());
}

TEST(AppearanceTests, DarkFollowsTheSystemUntilAScheme)
{
    Appearance appearance;
    ReactiveGraph graph;
    int changes = 0;
    Property<bool> dark(false);
    graph.bind(dark, [&] {
        ++changes;
        return graph.read(appearance, Appearance::darkKey, [&] { return appearance.isDark(); });
    });
    EXPECT_FALSE(dark.get());
    appearance.setSystemDark(true);
    EXPECT_TRUE(dark.get());
    appearance.setScheme(ColorScheme::Dark);
    EXPECT_TRUE(dark.get());
    // Dark already: nothing to compute again.
    EXPECT_EQ(changes, 2);
    appearance.setSystemDark(false);
    EXPECT_TRUE(dark.get());
    appearance.setScheme(ColorScheme::System);
    EXPECT_FALSE(dark.get());
    EXPECT_EQ(changes, 3);
}

// The system changes its colors while the application runs: its theme follows, without a new item.
TEST(AppearanceTests, TheSystemChanges)
{
    ScriptRun run(component(R"ikizama(
import io;
import ui;
import controls;
use controls::theme;
export component Main : controls::Window {
    ui::Text { text: if (theme.dark) "dark" else "light"; onTextChanged(t) { io::println(t); } }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    run.application().postSystemScheme(true);
    run.iterate(3);
    EXPECT_NE(run.tree().find("\"dark\""), std::string::npos) << run.tree();
    run.application().postSystemScheme(true);
    run.application().postSystemScheme(false);
    run.iterate(3);
    EXPECT_EQ(run.output(), "dark\nlight\n");
    expectNoErrors(run);
}

// A VM without an application has an appearance too.
TEST(AppearanceTests, WithoutAnApplication)
{
    core::common::NativeRegistry registry;
    core::stdlib::addStandardLibrary(registry);
    UiModule module(registry);
    std::string output;
    embed::Options options;
    options.natives = &registry;
    options.onOutput = [&output](std::string_view text) {
        output += text;
    };
    embed::Vm vm(std::move(options));
    module.attach(vm, nullptr);
    const auto program = vm.compile(R"(
import io;
import ui;
const appearance = ui::appearance();
appearance.scheme = ui::ColorScheme::Dark;
appearance.accent = ui::color("red");
appearance.density = ui::Density::Touch;
appearance.highContrast = true;
io::println($"{ui::appearance().dark} {ui::appearance().scheme} {appearance.density} {appearance.highContrast}");
const accent = appearance.accent;
io::println(if (accent is ui::Color) $"{accent}" else "none");
appearance.accent = none;
io::println($"{appearance.accent is none}");
)",
                                    "test.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;
    const auto result = vm.run(program.value());
    EXPECT_TRUE(result.ok()) << result.error().text;
    EXPECT_EQ(output, "true ui::ColorScheme::Dark ui::Density::Touch true\n#ff0000\ntrue\n");
    module.detach();
}

// T96: the same bytes wherever it is compiled: the places in its files are written without the folder of the build.
TEST(ControlsLibraryTests, KeepsNoPathOfTheBuild)
{
    for (const auto& library : embeddedLibraries()) {
        const std::string_view bytes(reinterpret_cast<const char*>(library.bytes.data()), library.bytes.size());
        EXPECT_NE(bytes.find("theme.ikui:"), std::string_view::npos);
        EXPECT_EQ(bytes.find("/theme.ikui:"), std::string_view::npos);
        EXPECT_EQ(bytes.find("\\theme.ikui:"), std::string_view::npos);
    }
}

TEST(ControlsLibraryTests, FilesComeBeforeTheEmbeddedOnes)
{
    core::common::NativeRegistry registry;
    core::stdlib::addStandardLibrary(registry);
    const UiModule module(registry);
    const GuiLibraryLoader embedded({}, &registry);
    const auto controls = embedded.load("controls");
    ASSERT_TRUE(controls);
    EXPECT_EQ(embedded.load("other"), nullptr);
    ASSERT_TRUE(controls->library);
    EXPECT_EQ(controls->library->name, "controls");

    // Another version of the library in a directory.
    const auto directory = std::filesystem::path(IKIZAMA_GUI_TEST_DIR) / "libraries";
    std::filesystem::create_directories(directory);
    const auto file = directory / "controls.ikl";
    {
        embed::Options options;
        options.natives = &registry;
        embed::Vm vm(std::move(options));
        auto library = vm.compileLibrary("export const VERSION = 2;", "controls", "2.0.0");
        ASSERT_TRUE(library.ok()) << library.error().text;
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(library.value().data()), std::streamsize(library.value().size()));
    }
    const GuiLibraryLoader files({directory}, &registry);
    const auto other = files.load("controls");
    ASSERT_TRUE(other);
    EXPECT_EQ(other->library->version, "2.0.0");
    std::filesystem::remove(file);
}

// What a control reads of the theme is known by the compiler: nothing is recorded when its bindings run (also through
// the methods of a color, which change nothing).
TEST(ControlsLibraryTests, BindingsToTheThemeAreStatic)
{
    ScriptRun run(component(R"ikizama(
import ui;
import controls;
use controls::theme;
export component Main : ui::Window {
    ui::Rectangle { color: theme.accent.withAlpha(0.2).mix(theme.surface, 0.5); radius: theme.radius; }
}
)ikizama"));
    ReactiveGraph::Statistics before;
    ReactiveGraph::Statistics after;
    run.logic().onFrame = [&](VmThread& thread) {
        after = thread.graph().statistics();
    };
    ScriptRun without(component(R"ikizama(
import ui;
import controls;
use controls::theme;
export component Main : ui::Window {
    ui::Rectangle { radius: 1.0; visible: theme.radius > 0.0; }
}
)ikizama"));
    without.logic().onFrame = [&](VmThread& thread) {
        before = thread.graph().statistics();
    };
    ASSERT_TRUE(run.start());
    ASSERT_TRUE(without.start());
    run.iterate(3);
    without.iterate(3);
    run.application().shutdown();
    without.application().shutdown();
    EXPECT_EQ(after.bindings, before.bindings + 1);
    EXPECT_EQ(after.givenDependencies, before.givenDependencies + 1);
    expectNoErrors(run);
}

TEST(ControlItemTests, ImplicitSizeGivenByTheProgram)
{
    auto parent = std::make_shared<Item>();
    auto item = std::make_shared<Rectangle>();
    parent->appendChild(item);
    item->setImplicitWidth(80);
    item->setImplicitHeight(32);
    EXPECT_EQ(item->width(), 80);
    EXPECT_EQ(item->height(), 32);
    // A size given hides it, and gives it back.
    item->setWidth(120);
    EXPECT_EQ(item->width(), 120);
    EXPECT_EQ(item->implicitWidth(), 80);
    item->resetWidth();
    EXPECT_EQ(item->width(), 80);
    // Not a size: 0.
    item->setImplicitWidth(-5);
    EXPECT_EQ(item->implicitWidth(), 0);
}

// The program wins over what the item measures of its content, on the axis it gives.
TEST(ControlItemTests, ImplicitSizeOverTheContent)
{
    FontCollection fonts({.systemFonts = false});
    Scene scene(&fonts);
    auto text = std::make_shared<Text>();
    text->setText("Hello");
    scene.root().appendChild(text);
    const float height = text->implicitHeight();
    EXPECT_GT(text->implicitWidth(), 20);
    text->setImplicitWidth(200);
    text->setText("A longer text than before, as long as it can be");
    EXPECT_EQ(text->implicitWidth(), 200);
    EXPECT_EQ(text->implicitHeight(), height);
}

TEST(ControlItemTests, DisabledFollowsTheItemsAround)
{
    ReactiveGraph graph;
    auto page = std::make_shared<Item>();
    auto group = std::make_shared<Item>();
    auto button = std::make_shared<Item>();
    page->appendChild(group);
    group->appendChild(button);
    int changes = 0;
    Property<bool> disabled(false);
    graph.bind(disabled, [&] {
        ++changes;
        return graph.read(*button, ItemProperties::disabled);
    });
    EXPECT_FALSE(disabled.get());
    page->setEnabled(false);
    EXPECT_TRUE(disabled.get());
    EXPECT_EQ(changes, 2);
    // Already disabled: the group does not change it.
    group->setEnabled(false);
    page->setEnabled(true);
    EXPECT_TRUE(disabled.get());
    EXPECT_EQ(changes, 2);
    group->setEnabled(true);
    EXPECT_FALSE(disabled.get());
    // Moved into a disabled item, and out of it.
    auto off = std::make_shared<Item>();
    off->setEnabled(false);
    off->appendChild(group);
    EXPECT_TRUE(disabled.get());
    off->removeChild(*group);
    EXPECT_FALSE(disabled.get());
    EXPECT_EQ(changes, 5);
}

TEST(ControlItemTests, ClickFromTheProgram)
{
    auto parent = std::make_shared<Item>();
    auto area = std::make_shared<MouseArea>();
    area->setPosition({10, 20});
    area->setSize({40, 20});
    parent->appendChild(area);
    std::vector<PointerEvent> events;
    area->clicked.connect([&](const PointerEvent& event) { events.push_back(event); });
    area->click();
    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].position.x, 20);
    EXPECT_EQ(events[0].scenePosition.y, 30);
    EXPECT_EQ(events[0].button, buttons::Left);
    parent->setEnabled(false);
    area->click();
    EXPECT_EQ(events.size(), 1u);
}

TEST(ColorMathTests, MixAndContrast)
{
    const Color white = Color::rgb(0xffffff);
    const Color black = Color::rgb(0x000000);
    EXPECT_NEAR(contrastRatio(white, black), 21, 1e-3);
    EXPECT_NEAR(contrastRatio(black, white), 21, 1e-3);
    EXPECT_NEAR(contrastRatio(white, white), 1, 1e-6);
    // The example of WCAG: #767676 on white is the lightest grey of 4.5.
    EXPECT_GE(contrastRatio(Color::rgb(0x767676), white), 4.5);
    EXPECT_LT(contrastRatio(Color::rgb(0x777777), white), 4.5);

    const Color red = Color::rgb(0xff0000);
    const Color blue = Color::rgb(0x0000ff);
    EXPECT_EQ(mixColors(red, blue, 0), red);
    EXPECT_EQ(mixColors(red, blue, 1), blue);
    // CSS: color-mix(in oklab, white, black) is #636363.
    const Color grey = mixColors(white, black, 0.5);
    EXPECT_NEAR(grey.red * 255, 0x63, 1);
    EXPECT_NEAR(grey.green * 255, 0x63, 1);
    EXPECT_NEAR(grey.blue * 255, 0x63, 1);
    // Toward a transparent color only the opacity goes.
    const Color faded = mixColors(red, Color::transparent(), 0.25);
    EXPECT_NEAR(faded.red, 1, 1e-3);
    EXPECT_NEAR(faded.blue, 0, 1e-3);
    EXPECT_NEAR(faded.alpha, 0.75, 1e-6);
}

// How long an application with the controls takes to start, and to change its whole appearance.
TEST(ControlsLibraryTests, Benchmark)
{
    if (std::getenv("IKIZAMA_GUI_BENCHMARK") == nullptr) {
        GTEST_SKIP() << "IKIZAMA_GUI_BENCHMARK=1 runs it";
    }

    using Clock = std::chrono::steady_clock;
    const auto milliseconds = [](Clock::duration time) {
        return std::chrono::duration<double, std::milli>(time).count();
    };

    for (const int count : {0, 1000}) {
        const auto start = Clock::now();
        ScriptRun run(component(R"ikizama(
import ui;
import controls;
export component Main : controls::Window {
    ui::Flow { anchors.fill: parent; for (i in range(0, )ikizama" +
                                std::to_string(count) +
                                R"ikizama()) controls::Button { text: $"{i}"; primary: i % 7 == 0; } }
}
)ikizama"));
        ASSERT_TRUE(run.start());
        run.iterate(2);
        const auto started = Clock::now();
        run.application().postSystemScheme(true);
        run.iterate(1);
        const auto changed = Clock::now();
        run.iterate(1);
        std::printf("%d buttons: started in %.1f ms, changed to dark in %.1f ms (an empty frame %.2f ms)\n",
                    count,
                    milliseconds(started - start),
                    milliseconds(changed - started),
                    milliseconds(Clock::now() - changed));
        expectNoErrors(run);
    }
}

TEST(ControlItemTests, ShownAndMirrored)
{
    Scene scene;
    ReactiveGraph graph;
    auto page = std::make_shared<Item>();
    auto control = std::make_shared<Item>();
    page->appendChild(control);
    Property<bool> shown(false);
    Property<bool> mirrored(false);
    int changes = 0;
    graph.bind(shown, [&] {
        ++changes;
        return graph.read(*control, ItemProperties::shown);
    });
    graph.bind(mirrored, [&] { return graph.read(*control, ItemProperties::mirrored); });
    EXPECT_FALSE(shown.get());
    scene.root().appendChild(page);
    EXPECT_TRUE(shown.get());
    page->setVisible(false);
    EXPECT_FALSE(shown.get());
    // Hidden already: its own visibility does not change it.
    changes = 0;
    control->setVisible(false);
    control->setVisible(true);
    EXPECT_FALSE(shown.get());
    EXPECT_EQ(changes, 0);
    page->setVisible(true);
    EXPECT_TRUE(shown.get());
    scene.root().removeChild(*page);
    EXPECT_FALSE(shown.get());

    EXPECT_FALSE(mirrored.get());
    page->setLayoutDirection(LayoutDirection::RightToLeft);
    EXPECT_TRUE(mirrored.get());
    page->removeChild(*control);
    EXPECT_FALSE(mirrored.get());
}

TEST(ControlItemTests, StatesOfAControl)
{
    Item item;
    item.setAccessibleState(" checked  expanded ");
    item.setAccessibleValue("40");
    ItemDescription description;
    item.describe(description);
    EXPECT_EQ(description.states, (std::vector<std::string>{"checked", "expanded", "value=40"}));
}

// U21: what the user changes through a control keeps the binding of the application, which goes on deciding the value; a
// write of the application breaks it, as that of any property.
TEST(ControlsLibraryTests, TheUserDoesNotBreakTheBinding)
{
    ScriptRun run(component(R"ikizama(
import io;
import ui;
import controls;
export component Main : controls::Window {
    property on : bool = false;
    property level : real = 0.2;
    controls::CheckBox { id: box; checked: on; onToggled(v) { on = v; } }
    controls::Slider { id: slider; value: level; }
    onCompleted {
        box.click();
        io::println($"{on} {box.checked} {box.accessibleState}");
        // The application changes its mind: the box follows.
        on = false;
        io::println($"{box.checked}");
        box.click();
        box.click();
        io::println($"{on} {box.checked}");
        // Written by the application: from then on the box is on its own.
        box.checked = true;
        on = true;
        on = false;
        io::println($"{box.checked}");
        level = 0.5;
        io::println($"{slider.value}");
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_EQ(run.output(), "true true checked\nfalse\nfalse false\ntrue\n0.5\n");
    expectNoErrors(run);
}

// The radio buttons of different parents, exclusive in their group.
TEST(ControlsLibraryTests, RadioButtonsOfAGroup)
{
    ScriptRun run(component(R"ikizama(
import io;
import ui;
import controls;
use controls::RadioButton;
export component Main : controls::Window {
    ui::Row {
        id: all;
        ui::Column { RadioButton { id: a; group: all; checked: true; } RadioButton { id: b; group: all; } }
        ui::Column { RadioButton { id: c; group: all; onToggled(v) { io::println($"c {v}"); } } }
    }
    fun shownStates() : string { return $"{a.checked} {b.checked} {c.checked}"; }
    onCompleted {
        c.click();
        io::println(shownStates());
        b.choose();
        io::println(shownStates());
        // Chosen already.
        b.click();
        io::println(shownStates());
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_EQ(run.output(), "c true\nfalse false true\nc false\nfalse true false\nfalse true false\n");
    expectNoErrors(run);
}

// The objects written in a container follow its repeaters and conditions, whose parent is the inner layout.
TEST(ControlsLibraryTests, ContainersHoldWhatIsWrittenInThem)
{
    ScriptRun run(component(R"ikizama(
import ui;
import controls;
export component Main : controls::Window {
    property names : list<string> = ["one", "two"];
    controls::GroupBox {
        id: group;
        title: "Names";
        for (n in names) controls::Label { text: n; }
        if (names.length() > 2) controls::Label { text: "many"; }
        controls::Label { text: "last"; }
    }
    onCompleted { ui::after(20, () => names.push("three")); }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(10);
    const std::string tree = run.tree();
    std::size_t from = tree.find("ColumnLayout #content");
    ASSERT_NE(from, std::string::npos) << tree;

    for (const char* text : {"Names", "one", "two", "three", "many", "last"}) {
        const auto found = tree.find("Label \"" + std::string(text) + "\"", from);
        ASSERT_NE(found, std::string::npos) << text << "\n" << tree;
        from = found;
    }

    expectNoErrors(run);
}

// What moves stops when it goes: nothing is left to do. U15: the controls move with native animations, which wait (no frame,
// no wake) once their items are in no window, and go with them.
TEST(ControlsLibraryTests, WhatMovesStopsWhenItGoes)
{
    ScriptRun run(component(R"ikizama(
import io;
import ui;
import controls;
export component Main : controls::Window {
    property busy : bool = true;
    if (busy) controls::ProgressBar { indeterminate: true; }
    if (busy) controls::BusyIndicator { }
    controls::Label { id: note; text: "before"; }
    onCompleted { ui::after(100, () => stop()); ui::after(400, () => look()); }
    fun stop() { busy = false; }
    // Something to draw: the last frame of the test.
    fun look() { note.text = "after"; }
}
)ikizama"));
    std::size_t timers = 0;
    bool frames = false;
    bool wakes = false;
    run.logic().onFrame = [&](VmThread& thread) {
        timers = thread.timers().size();
        const AnimationSchedule schedule = thread.animator().schedule();
        frames = schedule.frames;
        wakes = std::isfinite(schedule.wake);
    };
    ASSERT_TRUE(run.start());
    run.iterate(4);
    // The two `ui::after()` and the animation of the bar (the spinner turns on the render thread).
    EXPECT_EQ(timers, 2u);
    EXPECT_TRUE(frames);
    run.iterate(30);
    EXPECT_NE(run.tree().find("\"after\""), std::string::npos);
    run.application().shutdown();
    EXPECT_EQ(timers, 0u);
    EXPECT_FALSE(frames);
    EXPECT_FALSE(wakes);
    expectNoErrors(run);
}

// U29: changes of the text of a TextArea one after the other in a handler, with a handler of its own on `edited`: none is
// undone by the binding of the text inside it (it waited, and read later it gave the text before the last change).
TEST(TextAreaTests, ChangesInARowStay)
{
    ScriptRun run(component(R"ikizama(
import ui;
import controls;
import io;

export component Main : controls::Window {
    property changes : int = 0;
    width: 300.0;
    height: 200.0;
    controls::TextArea { id: area; anchors.fill: parent; onEdited { changes += 1; } }
    onCompleted {
        ui::after(10, fun () {
            area.text = "a name b name c";
            ui::after(10, fun () {
                const edit = area.editor();
                edit.select(9, 13);
                edit.insertText("who");
                edit.select(2, 6);
                edit.insertText("who");
                edit.select(0, 1);
                edit.insertText("A");
                ui::after(10, fun () {
                    io::println($"{edit.text} {area.text} {changes} {edit.canUndo}");
                    edit.undo();
                    io::println(edit.text);
                    ui::quit();
                });
            });
        });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 0);
    expectNoErrors(run);
    EXPECT_EQ(run.output(), "A who b who c A who b who c 3 true\na who b who c\n");
}

} // namespace ikizama::gui::tests
