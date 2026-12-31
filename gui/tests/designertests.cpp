// U35: the core of the visual editor on the components of the GUI, with its real module and its controls: a sequence of
// operations on an example that then runs (its textual tree has what the operations made), the palette of the language
// server with the controls of the library, random operations on the examples (never a syntax error, the layout of the
// formatter). The language has its own tests with a small module (ikizama/tests/core/compiler/designertests.cpp).
#include "module/libraries.h"
#include "module/uimodule.h"
#include "scriptrun.h"

#include <ikizama/core/compiler/designer.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/lsp/protocol.h>
#include <ikizama/core/lsp/server.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

namespace json = core::common::json;
namespace designer = core::compiler::designer;
using core::compiler::Compilation;

struct Tools
{
    core::common::NativeRegistry registry;
    std::unique_ptr<UiModule> module;
    std::unique_ptr<GuiLibraryLoader> libraries;

    Tools()
    {
        core::stdlib::addStandardLibrary(registry);
        module = std::make_unique<UiModule>(registry);
        libraries = std::make_unique<GuiLibraryLoader>(std::vector<std::filesystem::path>{}, &registry);
    }

    [[nodiscard]] Compilation compile(const std::filesystem::path& path, const std::string& text) const
    {
        core::compiler::CompilationOptions options;
        options.semanticModel = true;
        options.natives = &registry;
        options.libraries = libraries.get();
        return compileProgram(path.filename().string(), path, text, core::compiler::FileModuleLoader(), options);
    }
};

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

std::vector<std::string> errorsOf(const Compilation& compilation)
{
    std::vector<std::string> errors;

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        if (diagnostic.severity == core::common::Severity::Error) {
            errors.push_back(diagnostic.code + " " + diagnostic.message);
        }
    }

    std::sort(errors.begin(), errors.end());
    return errors;
}

designer::Operation operation(const std::string& text)
{
    std::string error;
    auto read = designer::readOperation(json::parse(text), error);
    EXPECT_TRUE(read) << error;
    return read.value_or(designer::Operation{});
}

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

} // namespace

// The counter given a button of the controls (the import made), its text, a wrapper, a copy, and run.
TEST(DesignerTests, OperationsOnTheCounterThatRuns)
{
    const Tools tools;
    const auto path = std::filesystem::path(IKIZAMA_GUI_EXAMPLES_DIR) / "counter.ikui";
    auto text = readFile(path);
    std::string made;

    for (
        const auto* step : {
            R"({"kind": "insert", "place": {"parent": "Counter/Column", "index": 0}, "class": "controls::Button",
                 "import": "controls"})",
            R"({"kind": "setProperty", "object": "Counter/Column/Button", "name": "text", "value": "\"Twice\""})",
            R"({"kind": "setProperty", "object": "Counter/Column/Button", "name": "onClicked", "value": "x"})",
            R"({"kind": "wrap", "objects": ["Counter/Column/Text"], "class": "ui::Item"})",
            R"({"kind": "setProperty", "object": "Counter/Column/Item", "name": "implicitWidth", "value": "80.0"})",
            R"({"kind": "setProperty", "object": "Counter/Column/Item", "name": "implicitHeight", "value": "70.0"})",
            R"({"kind": "duplicate", "object": "Counter/Column/Row/Button#3"})",
            R"({"kind": "setProperty", "object": "Counter/Column/Row/Button#4", "name": "caption", "value": "\"+2\""})",
        }) {
        SCOPED_TRACE(step);
        const auto before = tools.compile(path, text);
        ASSERT_TRUE(errorsOf(before).empty()) << errorsOf(before).front() << "\n" << text;
        const auto result = designer::apply(text, *before.model, 0, operation(step), core::compiler::FormatOptions{});

        if (contains(step, "onClicked")) {
            // A handler is not a property.
            EXPECT_EQ(result.error, "`onClicked` is the name of a handler, not of a property");
            continue;
        }

        ASSERT_TRUE(result.text) << result.error;
        text = *result.text;
    }

    EXPECT_TRUE(contains(text, "import ui;\nimport controls;\n")) << text;
    EXPECT_TRUE(contains(text, "        controls::Button { text: \"Twice\"; }\n")) << text;
    EXPECT_TRUE(contains(text, "            Button { caption: \"+2\"; onClicked { count += 1; } }\n")) << text;
    // Formatted as the formatter would.
    core::compiler::FormatOptions format;
    format.components = true;
    EXPECT_EQ(core::compiler::formatSource(text, format).text.value_or(""), text);

    ScriptOptions options;
    options.source = text;
    options.name = "counter.ikui";
    ScriptRun run(std::move(options));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    const auto tree = run.tree();
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(contains(tree, "    @3 Button [")) << tree;
    EXPECT_TRUE(contains(tree, "Text #label \"Twice\"")) << tree;
    // The wrapper of the count, its size given, with the count inside it.
    EXPECT_TRUE(contains(tree, "    @7 Item [140,79 80x70] source=counter.ikui:56:9\n      @8 Text \"0\"")) << tree;
    EXPECT_TRUE(contains(tree, "Text \"+2\"")) << tree;
}

// The palette of a document: the items of `ui`, the components of the file, and those of the controls, not imported,
// with their category and their icon.
// A language server with the module ui and the controls, on one document.
class ServerRun
{
public:
    explicit ServerRun(const std::string& text)
        : m_uri(core::lsp::pathToUri(std::filesystem::path(IKIZAMA_GUI_TEST_DIR) / "palette.ikui"))
    {
        core::lsp::Server::Options options;
        options.natives = &m_tools.registry;
        options.libraryPaths = {IKIZAMA_GUI_LIBRARY_DIR};
        m_server = std::make_unique<core::lsp::Server>(
            [this](const json::Value& message) { m_answers.push_back(message); }, options);
        send(json::Value::makeObject(
            {{"id", 1},
             {"method", "initialize"},
             {"params", json::Value::makeObject({{"capabilities", json::Value::makeObject()}})}}));
        send(json::Value::makeObject(
            {{"method", "textDocument/didOpen"},
             {"params",
              json::Value::makeObject(
                  {{"textDocument",
                    json::Value::makeObject(
                        {{"uri", m_uri}, {"languageId", "ikui"}, {"version", 1}, {"text", text}})}})}}));
    }

    // The result of a request on the document.
    json::Value request(const std::string& method, json::Value params = json::Value::makeObject())
    {
        const int id = ++m_id;
        params.set("textDocument", json::Value::makeObject({{"uri", m_uri}}));
        send(json::Value::makeObject({{"id", id}, {"method", method}, {"params", std::move(params)}}));
        const auto it = std::find_if(m_answers.begin(), m_answers.end(), [id](const json::Value& answer) {
            return answer["id"].asInteger(-1) == id;
        });
        EXPECT_NE(it, m_answers.end()) << method;
        return it != m_answers.end() ? (*it)["result"] : json::Value();
    }

private:
    void send(json::Value message)
    {
        message.set("jsonrpc", "2.0");
        m_server->handle(message);
        m_server->compilePending();
    }

    const Tools m_tools;
    std::string m_uri;
    std::vector<json::Value> m_answers;
    std::unique_ptr<core::lsp::Server> m_server;
    int m_id = 1;
};

TEST(DesignerTests, ThePaletteHasTheControls)
{
    ServerRun run("import ui;\ncomponent Card : ui::Item { }\n");
    const json::Value result = run.request("ikui/designer/palette");
    std::map<std::string, json::Value> items;

    for (const auto& item : result["items"].asArray()) {
        items[item["name"].asString()] = item;
    }

    ASSERT_TRUE(items.contains("ui::Rectangle")) << result.dump();
    ASSERT_TRUE(items.contains("Card"));
    ASSERT_TRUE(items.contains("controls::Switch")) << result.dump();
    EXPECT_EQ(items["controls::Switch"]["import"].asString(), "controls");
    EXPECT_EQ(items["controls::Switch"]["category"].asString(), "Choices");
    EXPECT_EQ(items["controls::Switch"]["icon"].asString(), "switch");
    EXPECT_FALSE(items["controls::Switch"]["documentation"].asString().empty());
}

// U36: what the panel of the properties offers: the values of an enum, the values of the theme of the controls for a
// color, the parameters of the handler of a signal.
TEST(DesignerTests, ThePanelOfThePropertiesHasTheChoices)
{
    ServerRun run(R"(import ui;
import controls;

component Card : ui::Item {
    signal opened(times : int);

    ui::Text { wrap: ui::TextWrap::Word; }
    ui::Rectangle { }
}
)");
    const auto propertyOf = [](const json::Value& result, const std::string& name) {
        for (const auto& property : result["properties"].asArray()) {
            if (property["name"].asString() == name) {
                return property;
            }
        }

        ADD_FAILURE() << "no property " << name << " in " << result.dump();
        return json::Value();
    };
    const auto text = run.request("ikui/designer/properties", json::Value::makeObject({{"object", "Card/Text"}}));
    const auto wrap = propertyOf(text, "wrap");
    EXPECT_EQ(wrap["choices"].dump(), R"(["ui::TextWrap::None","ui::TextWrap::Word"])");
    EXPECT_EQ(wrap["value"]["text"].asString(), "ui::TextWrap::Word");
    const auto rectangle =
        run.request("ikui/designer/properties", json::Value::makeObject({{"object", "Card/Rectangle"}}));
    const auto color = propertyOf(rectangle, "color");
    EXPECT_TRUE(contains(color["suggestions"].dump(), "\"controls::theme.accent\"")) << color.dump();
    EXPECT_FALSE(contains(color["suggestions"].dump(), "theme.radius")) << color.dump();
    const auto card = run.request("ikui/designer/properties", json::Value::makeObject({{"object", "Card"}}));
    bool found = false;

    for (const auto& handler : card["handlers"].asArray()) {
        if (handler["name"].asString() == "onOpened") {
            found = true;
            EXPECT_EQ(handler["parameters"].dump(), R"(["times"])");
        }
    }

    EXPECT_TRUE(found) << card.dump();
}

// Random operations on the examples: what they make never has a syntax error, and is laid out as the formatter would.
TEST(DesignerTests, RandomOperationsOnTheExamples)
{
    const Tools tools;
    std::vector<std::filesystem::path> files;

    for (const auto& entry : std::filesystem::directory_iterator(IKIZAMA_GUI_EXAMPLES_DIR)) {
        if (entry.path().extension() == ".ikui") {
            files.push_back(entry.path());
        }
    }

    std::sort(files.begin(), files.end());
    const char* classes[] = {"ui::Rectangle", "controls::Button", "ui::Column"};
    const char* names[] = {"width", "visible", "opacity", "text"};
    const char* values[] = {"12.0", "false", "0.5", "\"x\""};
    std::mt19937 random(35);
    int compiled = 0;

    for (const auto& file : files) {
        SCOPED_TRACE(file.filename().string());
        const auto text = readFile(file);
        const auto start = tools.compile(file, text);
        ASSERT_TRUE(start.model);
        std::vector<std::string> paths;

        for (const auto* component : start.model->components(0)) {
            for (const auto& object : component->objects) {
                paths.push_back(object.path);
            }
        }

        const auto pick = [&]() {
            return paths[random() % paths.size()];
        };

        for (int i = 0; i < 6; ++i) {
            designer::Operation operation;
            operation.kind = static_cast<designer::Operation::Kind>(random() % 9);
            operation.objects = {pick()};
            operation.place.parent = pick();
            operation.place.index = random() % 2;
            operation.className = classes[random() % 3];
            operation.import = operation.className.starts_with("controls") ? "controls" : "";
            const auto property = random() % 4;
            operation.name = operation.kind == designer::Operation::Kind::SetId ? "" : names[property];
            operation.value = values[property];
            const auto result = designer::apply(text, *start.model, 0, operation, core::compiler::FormatOptions{});

            if (!result.text) {
                EXPECT_FALSE(result.error.empty());
                continue;
            }

            const auto after = tools.compile(file, *result.text);

            for (const auto& error : errorsOf(after)) {
                EXPECT_GE(error.substr(0, 5), "E0200") << error << "\n" << *result.text;
            }

            compiled += errorsOf(after).empty() ? 1 : 0;
            core::compiler::FormatOptions format;
            format.components = true;

            if (core::compiler::formatSource(text, format).text == text) {
                EXPECT_EQ(core::compiler::formatSource(*result.text, format).text.value_or(""), *result.text);
            }
        }
    }

    EXPECT_GT(compiled, 10);
}

} // namespace ikizama::gui::tests
