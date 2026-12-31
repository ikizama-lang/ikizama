// U32: the preview of the components (preview/preview.h), headless: the file is in memory, the messages of the protocol
// are given to the logic as the reader of `--stdio` gives them, its answers and notifications collected. The component of
// the file and the others, the previews with their appearance, the text of an editor not saved, design mode (no input
// reaches the items, no timer fires, a click selects), Alt+click in live mode, the places of the objects (pick, select,
// insertion). U36, the canvas of the visual editor: several objects selected from the editor, the places in the text of a
// point, the input of the protocol, another size of the window.
#include "module/libraries.h"
#include "preview/preview.h"
#include "window/application.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/compiler/pipeline.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

namespace json = core::common::json;

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

class Files final : public core::compiler::ModuleLoader
{
public:
    void set(const std::filesystem::path& path, std::string text)
    {
        const std::lock_guard lock(m_mutex);
        m_files[path.lexically_normal().generic_string()] = std::move(text);
    }

    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& path) const override
    {
        const std::lock_guard lock(m_mutex);
        const auto found = m_files.find(path.lexically_normal().generic_string());
        return found == m_files.end() ? std::nullopt : std::optional(found->second);
    }

private:
    mutable std::mutex m_mutex;
    std::map<std::string, std::string> m_files;
};

const char* const cards = R"ikui(import ui;

component Card : ui::Rectangle {
    property title : string = "Card";
    property clicks : int = 0;

    width: 160.0;
    height: 48.0;
    color: if (ui::appearance().dark) ui::color("#1f2937") else ui::color("#f3f4f6");

    ui::Text { id: caption; text: $"{title} {clicks}"; anchors.centerIn: parent; }
    ui::MouseArea {
        anchors.fill: parent;
        onClicked { clicks += 1; }
    }
}

#[ui::preview("Two cards", appearance = "dark")]
component TwoCards : ui::Column {
    spacing: 8.0;
    Card { title: "A title much too long"; }
    Card { title: "Short"; }
}

component Ticking : ui::Item {
    property ticks : int = 0;

    width: 100.0;
    height: 40.0;

    ui::Text { text: $"ticks {ticks}"; }
    onCompleted { ui::every(10, fun () { ticks += 1; }); }
}

export component Main : ui::Window {
    title: "Cards";
    width: 300.0;
    height: 200.0;
    Card { title: "One"; }
}
)ikui";

// The preview of a file in memory, headless.
class PreviewRun
{
public:
    explicit PreviewRun(std::string text, std::string component = {}, bool design = false)
    {
        m_files.set(path(), std::move(text));
        preview::PreviewOptions options;
        options.path = path();
        options.name = "cards.ikui";
        options.component = std::move(component);
        options.design = design;
        options.watchInterval = 0;
        options.loader = &m_files;
        options.send = [this](const json::Value& message) {
            std::unique_lock lock(m_mutex);
            m_messages.push_back(message);

            // The VM thread kept in the answer of a request (hold()).
            if (m_holding && message["id"].asInteger(-1) == m_holdId) {
                m_held = true;
                m_changed.notify_all();
                m_changed.wait(lock, [this]() { return !m_holding; });
            }
        };
        options.onReload = [](const ReloadReport&) {
        };
        auto logic = std::make_unique<preview::PreviewLogic>(std::move(options));
        m_logic = logic.get();
        ApplicationOptions application;
        application.headless = true;
        application.gpu = false;
        application.fonts.systemFonts = false;
        application.vm.natives = &logic->natives();
        m_libraries = std::make_unique<GuiLibraryLoader>(std::vector<std::filesystem::path>{}, &logic->natives());
        application.vm.libraries = m_libraries.get();
        application.log = [this](LogLevel level, std::string_view message) {
            if (level == LogLevel::Error) {
                const std::lock_guard lock(m_mutex);
                m_errors += message;
            }
        };
        m_application = std::make_unique<Application>(std::move(application), std::move(logic));
    }
    ~PreviewRun()
    {
        m_application->shutdown();
    }

    static std::filesystem::path path()
    {
        return std::filesystem::path("/work/cards.ikui");
    }

    bool start()
    {
        std::string error;
        const bool started = m_application->start(error);
        EXPECT_TRUE(started) << error;
        return started;
    }
    void iterate(int count = 1)
    {
        for (int index = 0; index < count; ++index) {
            m_application->iterate();
        }
    }
    void change(std::string text)
    {
        m_files.set(path(), std::move(text));
    }

    // A message as the reader gives it, before the start or after.
    void send(const std::string& method, json::Value params, std::optional<int> id)
    {
        json::Value message = json::Value::makeObject({{"jsonrpc", "2.0"}, {"method", method}, {"params", params}});

        if (id) {
            message.set("id", *id);
        }

        m_logic->receive(std::move(message));
    }
    // A request, and its answer (the frames until it comes, at most limit).
    json::Value request(const std::string& method, json::Value params = json::Value::makeObject(), int limit = 60)
    {
        const int id = ++m_id;
        send(method, std::move(params), id);

        for (int frame = 0; frame < limit; ++frame) {
            iterate();
            const std::lock_guard lock(m_mutex);

            for (auto it = m_messages.begin(); it != m_messages.end(); ++it) {
                if ((*it)["id"].asInteger(-1) == id) {
                    json::Value answer = *it;
                    m_messages.erase(it);
                    return answer;
                }
            }
        }

        ADD_FAILURE() << "no answer to " << method;
        return {};
    }
    json::Value result(const std::string& method, json::Value params = json::Value::makeObject())
    {
        const json::Value answer = request(method, std::move(params));
        EXPECT_EQ(answer.find("error"), nullptr) << answer.dump();
        return answer["result"];
    }
    // The next notification of the method (the frames until it comes).
    json::Value notification(const std::string& method, int limit = 60)
    {
        for (int frame = 0; frame <= limit; ++frame) {
            {
                const std::lock_guard lock(m_mutex);

                for (auto it = m_messages.begin(); it != m_messages.end(); ++it) {
                    if ((*it)["method"].isString() && (*it)["method"].asString() == method) {
                        json::Value params = (*it)["params"];
                        m_messages.erase(it);
                        return params;
                    }
                }
            }
            iterate();
        }

        ADD_FAILURE() << "no notification " << method;
        return {};
    }
    // Keeps the VM thread busy, in the answer of a request, until release(): the messages sent meanwhile wait for it, as
    // those of an editor while a large program is compiled. No frame may be asked for meanwhile (it would wait for the VM).
    void hold()
    {
        const int id = ++m_id;
        {
            const std::lock_guard lock(m_mutex);
            m_holding = true;
            m_held = false;
            m_holdId = id;
        }
        send("preview/components", json::Value::makeObject(), id);
        std::unique_lock lock(m_mutex);
        EXPECT_TRUE(m_changed.wait_for(lock, std::chrono::seconds(10), [this]() { return m_held; }))
            << "the VM thread did not answer";
    }
    void release()
    {
        {
            const std::lock_guard lock(m_mutex);
            m_holding = false;
        }
        m_changed.notify_all();
    }

    // The notifications of the method that came and were not taken.
    std::size_t waiting(const std::string& method)
    {
        const std::lock_guard lock(m_mutex);
        return std::size_t(std::count_if(m_messages.begin(), m_messages.end(), [&](const json::Value& message) {
            return message["method"].isString() && message["method"].asString() == method;
        }));
    }
    std::string tree(bool properties = false)
    {
        return result("preview/tree", json::Value::makeObject({{"properties", properties}}))["tree"].asString();
    }
    std::string errors()
    {
        const std::lock_guard lock(m_mutex);
        return m_errors;
    }

    // Input of the first window, the way of the input of the system.
    void post(PointerInput input)
    {
        m_application->postInput(m_application->windowIds().front(), input);
    }
    void click(float x, float y, Modifiers modifiers = modifiers::None)
    {
        PointerInput input;
        input.position = {x, y};
        input.modifiers = modifiers;
        post(input);
        input.kind = PointerInput::Kind::Press;
        input.button = buttons::Left;
        input.buttons = buttons::Left;
        post(input);
        input.kind = PointerInput::Kind::Release;
        input.buttons = buttons::None;
        post(input);
        iterate(3);
    }

private:
    Files m_files;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    bool m_holding = false;
    bool m_held = false;
    int m_holdId = 0;
    std::vector<json::Value> m_messages;
    std::string m_errors;
    int m_id = 0;
    preview::PreviewLogic* m_logic = nullptr;
    std::unique_ptr<GuiLibraryLoader> m_libraries;
    std::unique_ptr<Application> m_application;
};

std::vector<std::string> names(const json::Value& components)
{
    std::vector<std::string> found;

    for (const json::Value& component : components["components"].asArray()) {
        found.push_back(component["name"].asString());
    }

    return found;
}

} // namespace

TEST(PreviewTests, ShowsTheComponentOfTheFileAndTellsTheOthers)
{
    PreviewRun run(cards);
    ASSERT_TRUE(run.start());
    const json::Value started = run.notification("preview/reloaded");
    EXPECT_EQ(started["kind"].asString(), "started");
    EXPECT_EQ(started["shown"].asString(), "Main");
    EXPECT_EQ(names(started), (std::vector<std::string>{"Card", "TwoCards", "Ticking", "Main"}));
    // The preview, with its name and its appearance.
    const json::Value& twoCards = started["components"][1];
    EXPECT_EQ(twoCards["preview"]["name"].asString(), "Two cards");
    EXPECT_EQ(twoCards["preview"]["appearance"].asString(), "dark");
    EXPECT_EQ(twoCards["line"].asInteger(), 18);
    EXPECT_EQ(started["components"][0].find("preview"), nullptr);
    EXPECT_TRUE(contains(run.tree(), "Card [0,0 160x48]")) << run.tree();
    EXPECT_TRUE(contains(run.tree(), "\"One 0\""));

    const json::Value components = run.result("preview/components");
    EXPECT_EQ(components["shown"].asString(), "Main");
    EXPECT_FALSE(components["design"].asBool(true));
}

TEST(PreviewTests, AnotherComponentWithTheAppearanceOfItsPreview)
{
    PreviewRun run(cards);
    ASSERT_TRUE(run.start());
    (void)run.notification("preview/reloaded");
    EXPECT_TRUE(run.result("preview/show", json::Value::makeObject({{"component", "TwoCards"}})).isNull());
    const json::Value reloaded = run.notification("preview/reloaded");
    EXPECT_EQ(reloaded["kind"].asString(), "rebuilt");
    EXPECT_EQ(reloaded["shown"].asString(), "TwoCards");
    const std::string tree = run.tree(true);
    EXPECT_TRUE(contains(tree, "TwoCards [0,0 160x104]")) << tree;
    EXPECT_TRUE(contains(tree, "\"A title much too long 0\""));
    // Dark, as the attribute says: the binding of the color of the cards follows it.
    EXPECT_TRUE(contains(tree, "color=#1f2937")) << tree;
    const json::Value appearance =
        run.result("preview/appearance", json::Value::makeObject({{"appearance", "compact"}}));
    EXPECT_TRUE(contains(appearance["appearance"].asString(), "dark compact")) << appearance.dump();

    // Back to the one of the file: the appearance asked by the editor, not the preview's.
    (void)run.result("preview/show", json::Value::makeObject({{"component", nullptr}}));
    EXPECT_EQ(run.notification("preview/reloaded")["shown"].asString(), "Main");
    EXPECT_TRUE(contains(run.tree(true), "color=#f3f4f6"));
    const json::Value back = run.result("preview/appearance", json::Value::makeObject({{"appearance", "normal"}}));
    EXPECT_FALSE(contains(back["appearance"].asString(), "dark")) << back.dump();
}

TEST(PreviewTests, AComponentThatIsNotThereIsAnErrorUntilAnotherIsAsked)
{
    PreviewRun run(cards, "Crad");
    ASSERT_TRUE(run.start());
    const json::Value failed = run.notification("preview/reloaded");
    EXPECT_EQ(failed["kind"].asString(), "failed");
    EXPECT_TRUE(contains(failed["errors"].asString(), "error[E0267]: no component `Crad` to show"))
        << failed["errors"].asString();
    EXPECT_TRUE(contains(failed["errors"].asString(), "did you mean `Card`?"));
    EXPECT_TRUE(run.tree().empty());

    (void)run.result("preview/show", json::Value::makeObject({{"component", "Card"}}));
    const json::Value shown = run.notification("preview/reloaded");
    EXPECT_EQ(shown["kind"].asString(), "rebuilt");
    // An item gets a window of its size.
    EXPECT_TRUE(contains(run.tree(), "Card [0,0 160x48]")) << run.tree();
}

TEST(PreviewTests, TheTextOfTheEditorNotSaved)
{
    PreviewRun run(cards);
    ASSERT_TRUE(run.start());
    (void)run.notification("preview/reloaded");
    std::string text = cards;
    text.replace(text.find("\"One\""), 5, "\"Two\"");
    // A notification of the editor: no answer.
    run.send("preview/setText",
             json::Value::makeObject({{"file", PreviewRun::path().generic_string()}, {"text", text}}),
             std::nullopt);
    const json::Value patched = run.notification("preview/reloaded");
    EXPECT_EQ(patched["kind"].asString(), "patched") << patched.dump();
    EXPECT_TRUE(contains(run.tree(), "\"Two 0\"")) << run.tree();

    // Closed without saving: the text of the file again.
    run.send("preview/setText",
             json::Value::makeObject({{"file", PreviewRun::path().generic_string()}, {"text", nullptr}}),
             std::nullopt);
    (void)run.notification("preview/reloaded");
    EXPECT_TRUE(contains(run.tree(), "\"One 0\"")) << run.tree();
}

// Typed faster than it compiles: of the texts of a file that wait, only the last one is applied.
TEST(PreviewTests, TheTextsThatWaitGiveOneReload)
{
    PreviewRun run(cards);
    ASSERT_TRUE(run.start());
    (void)run.notification("preview/reloaded");
    // Typed while the VM thread is busy: they wait.
    run.hold();

    for (const char* title : {"\"Tw\"", "\"Two\"", "\"Three\""}) {
        std::string text = cards;
        text.replace(text.find("\"One\""), 5, title);
        run.send("preview/setText",
                 json::Value::makeObject({{"file", PreviewRun::path().generic_string()}, {"text", text}}),
                 std::nullopt);
    }

    run.release();
    EXPECT_EQ(run.notification("preview/reloaded")["kind"].asString(), "patched");
    EXPECT_TRUE(contains(run.tree(), "\"Three 0\"")) << run.tree();
    // The confirmation compiles in place: nothing more is told.
    run.iterate(60);
    EXPECT_EQ(run.waiting("preview/reloaded"), 0U);
    EXPECT_TRUE(contains(run.tree(), "\"Three 0\""));
}

TEST(PreviewTests, LiveTheComponentWorksAndAltClickSelects)
{
    PreviewRun run(cards);
    ASSERT_TRUE(run.start());
    (void)run.notification("preview/reloaded");
    run.click(20, 20);
    EXPECT_TRUE(contains(run.tree(), "\"One 1\"")) << run.tree();

    run.click(20, 20, modifiers::Alt);
    EXPECT_TRUE(contains(run.tree(), "\"One 1\"")) << "the click went to the items: " << run.tree();
    const json::Value selected = run.notification("preview/selected");
    const json::Value& object = selected["object"];
    EXPECT_EQ(object["path"].asString(), "Main/Card");
    EXPECT_EQ(object["type"].asString(), "Card");
    EXPECT_EQ(object["file"].asString(), PreviewRun::path().make_preferred().string());
    // `    Card { title: "One"; }`, line 39 from 1.
    EXPECT_EQ(object["line"].asInteger(), 38);
    EXPECT_EQ(object["character"].asInteger(), 4);
    EXPECT_EQ(object["end"]["line"].asInteger(), 38);
    EXPECT_EQ(object["end"]["character"].asInteger(), 26);
    EXPECT_EQ(object["rect"]["width"].asDouble(), 160.0);
}

TEST(PreviewTests, DesignModeRunsNothingOfTheLogicAndAClickSelects)
{
    PreviewRun run(cards, "Ticking", true);
    ASSERT_TRUE(run.start());
    const json::Value started = run.notification("preview/reloaded");
    EXPECT_TRUE(started["design"].asBool());
    run.iterate(30);
    // The timer started by onCompleted never fires.
    EXPECT_TRUE(contains(run.tree(), "\"ticks 0\"")) << run.tree();

    (void)run.result("preview/show", json::Value::makeObject({{"component", "Main"}}));
    (void)run.notification("preview/reloaded");
    run.click(20, 20);
    // Nothing reached the MouseArea.
    EXPECT_TRUE(contains(run.tree(), "\"One 0\"")) << run.tree();
    // The object under the pointer is the use of Card, not the items inside the component.
    EXPECT_EQ(run.notification("preview/selected")["object"]["path"].asString(), "Main/Card");

    // Live again: the timer runs, the clicks count.
    (void)run.result("preview/design", json::Value::makeObject({{"enabled", false}}));
    EXPECT_FALSE(run.notification("preview/reloaded")["design"].asBool(true));
    run.click(20, 20);
    EXPECT_TRUE(contains(run.tree(), "\"One 1\"")) << run.tree();
    (void)run.result("preview/show", json::Value::makeObject({{"component", "Ticking"}}));
    (void)run.notification("preview/reloaded");
    run.iterate(30);
    EXPECT_FALSE(contains(run.tree(), "\"ticks 0\"")) << run.tree();
}

TEST(PreviewTests, ThePlacesOfTheObjects)
{
    PreviewRun run(cards, "TwoCards");
    ASSERT_TRUE(run.start());
    (void)run.notification("preview/reloaded");
    // The second card, under the point.
    const json::Value picked = run.result("preview/pick", json::Value::makeObject({{"x", 20}, {"y", 70}}));
    EXPECT_EQ(picked["path"].asString(), "TwoCards/Card#2");
    EXPECT_EQ(picked["line"].asInteger(), 21);
    EXPECT_EQ(picked["rect"]["y"].asDouble(), 56.0);
    EXPECT_TRUE(run.result("preview/pick", json::Value::makeObject({{"x", 500}, {"y", 500}})).isNull());

    // The cursor in the first card (on `title`): its object and its items.
    const json::Value selected = run.result(
        "preview/select",
        json::Value::makeObject({{"file", PreviewRun::path().generic_string()}, {"line", 20}, {"character", 12}}));
    EXPECT_EQ(selected["path"].asString(), "TwoCards/Card");
    ASSERT_EQ(selected["items"].asArray().size(), 1U);
    EXPECT_EQ(selected["items"][0]["rect"]["y"].asDouble(), 0.0);
    // On `spacing`: the root of the component.
    EXPECT_EQ(run.result("preview/select",
                         json::Value::makeObject(
                             {{"file", PreviewRun::path().generic_string()}, {"line", 19}, {"character", 4}}))["path"]
                  .asString(),
              "TwoCards");
    EXPECT_TRUE(run.result("preview/select")["items"].asArray().empty());

    // Between the cards: before the second one, in the column.
    const json::Value insertion = run.result("preview/insertion", json::Value::makeObject({{"x", 20}, {"y", 51}}));
    EXPECT_EQ(insertion["parent"]["path"].asString(), "TwoCards");
    EXPECT_EQ(insertion["kind"].asString(), "index");
    EXPECT_EQ(insertion["index"].asInteger(), 1);
    EXPECT_TRUE(run.result("preview/insertion").isNull());
}

const char* const board = R"ikui(import ui;

component Board : ui::Item {
    width: 300.0;
    height: 200.0;

    ui::Rectangle { x: 10.0; y: 10.0; width: 40.0; height: 40.0; color: ui::color("red"); }
    ui::Rectangle { x: 100.0; y: 10.0; width: 40.0; height: 40.0; color: ui::color("blue"); }
    ui::Column {
        x: 10.0;
        y: 100.0;
        spacing: 4.0;
        ui::Rectangle { width: 30.0; height: 20.0; color: ui::color("green"); }
        for (n in range(0, 2)) ui::Rectangle { width: 30.0; height: 20.0; color: ui::color("gray"); }
        ui::Rectangle { width: 30.0; height: 20.0; color: ui::color("black"); }
    }
    ui::Rectangle { anchors.right: parent.right; width: 20.0; height: 20.0; color: ui::color("white"); }
}
)ikui";

json::Value pointer(const char* kind, float x, float y, std::vector<std::string> modifiers = {})
{
    json::Value words = json::Value::makeArray();

    for (const auto& word : modifiers) {
        words.push(word);
    }

    return json::Value::makeObject({{"kind", kind}, {"x", double(x)}, {"y", double(y)}, {"modifiers", words}});
}

std::vector<std::string> strings(const json::Value& array)
{
    std::vector<std::string> list;

    for (const auto& value : array.asArray()) {
        list.push_back(value.asString());
    }

    return list;
}

using Strings = std::vector<std::string>;

TEST(PreviewTests, TheCanvasOfTheVisualEditor)
{
    PreviewRun run(board, "", true);
    ASSERT_TRUE(run.start());
    (void)run.notification("preview/reloaded");
    // A click of the protocol, as one of the window: it selects.
    (void)run.result("preview/pointer", pointer("press", 20, 20));
    (void)run.result("preview/pointer", pointer("release", 20, 20));
    json::Value selected = run.notification("preview/selected");
    EXPECT_EQ(selected["object"]["path"].asString(), "Board/Rectangle");
    EXPECT_EQ(strings(selected["objects"]), Strings{"Board/Rectangle"});
    // Nothing moves: a drag selects, and the editor alone changes the text.
    (void)run.result("preview/pointer", pointer("press", 110, 20));
    (void)run.result("preview/pointer", pointer("move", 160, 80));
    (void)run.result("preview/pointer", pointer("release", 160, 80));
    EXPECT_EQ(run.notification("preview/selected")["object"]["path"].asString(), "Board/Rectangle#2");
    EXPECT_TRUE(contains(run.tree(), "@4 Rectangle [100,10 40x40]")) << run.tree();

    // From the editor: the objects of paths, with their items.
    selected = run.result(
        "preview/select",
        json::Value::makeObject({{"paths", json::Value::makeArray({"Board/Column", "Board/Column/Rectangle#2"})}}));
    EXPECT_EQ(selected["path"].asString(), "Board/Column");
    EXPECT_EQ(strings(selected["paths"]), (Strings{"Board/Column", "Board/Column/Rectangle#2"}));
    // The column and the two rectangles of the repeater.
    EXPECT_EQ(selected["items"].asArray().size(), 3U);
    // Esc: the object around the first one.
    (void)run.result("preview/key", json::Value::makeObject({{"key", "Escape"}}));
    selected = run.notification("preview/selected");
    EXPECT_EQ(selected["object"]["path"].asString(), "Board");

    // The places in the text: next to an object of a layout (in the layout), between the rows of a repeater (before it),
    // at the end, at a point of an item that does not place its children.
    json::Value insertion = run.result("preview/insertion", json::Value::makeObject({{"x", 20}, {"y", 102}}));
    EXPECT_EQ(insertion["parent"]["path"].asString(), "Board/Column");
    EXPECT_EQ(insertion["place"].dump(), R"({"parent":"Board/Column","index":0})");
    insertion = run.result("preview/insertion", json::Value::makeObject({{"x", 20}, {"y", 146}}));
    EXPECT_EQ(insertion["index"].asInteger(), 2);
    EXPECT_EQ(insertion["place"].dump(), R"({"parent":"Board/Column","index":1})");
    insertion = run.result("preview/insertion", json::Value::makeObject({{"x", 20}, {"y", 190}}));
    EXPECT_EQ(insertion["place"].dump(), R"({"parent":"Board/Column"})");
    insertion = run.result("preview/insertion", json::Value::makeObject({{"x", 201}, {"y", 151}}));
    EXPECT_EQ(insertion["kind"].asString(), "position");
    EXPECT_EQ(insertion["place"].dump(), R"({"parent":"Board"})");
    EXPECT_EQ(insertion["values"].dump(), R"({"x":201.0,"y":151.0})");

    // Another size of the window.
    (void)run.result("preview/resize", json::Value::makeObject({{"width", 400}, {"height", 320}}));
    run.iterate(5);
    EXPECT_TRUE(contains(run.tree(), "400x320")) << run.tree();
    EXPECT_EQ(run.request("preview/resize", json::Value::makeObject({{"width", 0}, {"height", 320}}))["error"]["code"]
                  .asInteger(),
              -32602);
    EXPECT_EQ(run.waiting("preview/geometry") + run.waiting("preview/dropped") + run.waiting("preview/command"), 0U);
}

// The cursor in an object of a page that is not shown: the page is chosen through what chooses it (the TabBar follows,
// the binding of the StackLayout stays), or the page itself when nothing does; a view that scrolls scrolls to it.
TEST(PreviewTests, TheCursorInAPageNotShownShowsIt)
{
    const std::string pages = R"ikui(import ui;
import controls;

use controls::TabBar;

export component Main : ui::Window {
    width: 300.0;
    height: 200.0;

    ui::Column {
        TabBar { id: tabs; width: 300.0; tabs: ["First", "Second"]; }
        ui::Text { text: $"tab {tabs.currentIndex}"; }
        ui::StackLayout {
            width: 300.0;
            height: 60.0;
            currentIndex: tabs.currentIndex;
            ui::Text { text: "first page"; }
            ui::Text { text: "second page"; }
        }
        ui::StackLayout {
            width: 300.0;
            height: 20.0;
            ui::Text { text: "one"; }
            ui::Text { text: "two"; }
        }
        ui::Flickable {
            width: 300.0;
            height: 40.0;
            contentHeight: 1000.0;
            ui::Text { y: 900.0; text: "deep"; }
        }
    }
}
)ikui";
    PreviewRun run(pages);
    ASSERT_TRUE(run.start());
    (void)run.notification("preview/reloaded");
    const auto select = [&](const std::string& needle) {
        const auto offset = pages.find(needle);
        const auto start = pages.rfind('\n', offset) + 1;
        const auto line = std::count(pages.begin(), pages.begin() + std::ptrdiff_t(offset), '\n');
        return run.result("preview/select",
                          json::Value::makeObject({{"file", PreviewRun::path().generic_string()},
                                                   {"line", std::int64_t(line)},
                                                   {"character", std::int64_t(offset - start)}}));
    };
    EXPECT_TRUE(contains(run.tree(), "\"tab 0\"")) << run.tree();

    const json::Value second = select("\"second page\"");
    EXPECT_EQ(second["path"].asString(), "Main/Column/StackLayout/Text#2");
    EXPECT_TRUE(contains(run.tree(), "\"tab 1\"")) << "the TabBar did not follow: " << run.tree();
    EXPECT_TRUE(contains(run.tree(), "\"second page\"")) << run.tree();
    const auto lineOf = [](const std::string& tree, const std::string& text) {
        const auto at = tree.find(text);
        return at == std::string::npos ? std::string() : tree.substr(at, tree.find('\n', at) - at);
    };
    EXPECT_TRUE(contains(lineOf(run.tree(), "\"first page\""), " hidden")) << run.tree();
    EXPECT_FALSE(contains(lineOf(run.tree(), "\"second page\""), " hidden")) << run.tree();
    // Its binding is there: back to the first page through the TabBar.
    (void)select("\"first page\"");
    EXPECT_TRUE(contains(run.tree(), "\"tab 0\"")) << run.tree();

    // Nothing chooses the page: the StackLayout itself.
    (void)select("\"two\"");
    EXPECT_TRUE(contains(run.tree(true), "currentIndex=1")) << run.tree(true);
    EXPECT_TRUE(contains(run.tree(), "\"tab 0\""));

    // Out of the view: scrolled to it (an animation, live).
    (void)select("\"deep\"");
    run.iterate(60);
    const json::Value deep = select("\"deep\"");
    ASSERT_EQ(deep["items"].asArray().size(), 1U);
    const double y = deep["items"][0]["rect"]["y"].asDouble();
    EXPECT_GE(y, 0.0) << deep.dump();
    EXPECT_LE(y + deep["items"][0]["rect"]["height"].asDouble(), 200.0) << deep.dump();
}

TEST(PreviewTests, MessagesBeforeTheStartAndErrorsOfTheProtocol)
{
    PreviewRun run(cards);
    run.send("preview/show", json::Value::makeObject({{"component", "Card"}}), 100);
    ASSERT_TRUE(run.start());
    (void)run.notification("preview/reloaded");
    EXPECT_EQ(run.notification("preview/reloaded")["shown"].asString(), "Card");

    const json::Value unknown = run.request("preview/unknown");
    EXPECT_EQ(unknown["error"]["code"].asInteger(), -32601);
    const json::Value wrong = run.request("preview/design", json::Value::makeObject({{"enabled", "yes"}}));
    EXPECT_EQ(wrong["error"]["code"].asInteger(), -32602);
    const json::Value appearance =
        run.request("preview/appearance", json::Value::makeObject({{"appearance", "pink!"}}));
    EXPECT_EQ(appearance["error"]["code"].asInteger(), -32602);
    EXPECT_TRUE(run.errors().empty()) << run.errors();
}

} // namespace ikizama::gui::tests
