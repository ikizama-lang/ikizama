// U12b: an application driven from outside: the commands of `ikizama-gui drive` and their statements of a test, the
// selectors written for an item, the changes of the tree, the MCP server, the recording of what a user does played
// again. The transcripts of whole sessions and the layout checks are end-to-end tests (gui/tests/e2e, `gui_e2e_drive_*`).
#include "items/item.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "module/scriptlogic.h"
#include "testing/appdriver.h"
#include "testing/drivecommand.h"
#include "testing/driverunner.h"
#include "testing/mcpserver.h"
#include "testing/recorder.h"
#include "testing/selector.h"
#include "testing/treechanges.h"
#include "window/application.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/driver/driver.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace ikizama::gui::tests {

namespace {

namespace json = core::common::json;
using apptest::DriveRequest;
using apptest::SearchedWindow;
using apptest::Selector;

// The request of a line written again as a line, or `error: <message>`.
std::string normalized(const std::string& line)
{
    std::string error;
    const auto request = apptest::parseDriveLine(line, error);

    if (!request) {
        return "error: " + error;
    }

    return apptest::formatDriveLine(*request);
}

// The statement of a test for a line, or `-` for a command that only looks.
std::string statement(const std::string& line)
{
    std::string error;
    const auto request = apptest::parseDriveLine(line, error);

    if (!request) {
        return "error: " + error;
    }

    return apptest::driveStatement(*request).value_or("-");
}

std::filesystem::path emptyFolder(const std::string& name)
{
    const auto folder = std::filesystem::path(IKIZAMA_GUI_TEST_DIR) / "drive" / name;
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    return folder;
}

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

} // namespace

TEST(DriveCommandTests, Lines)
{
    // Written again the same, or with the options in their order.
    for (const char* line : {
             "tree",
             "tree #list --visible --interactive --properties",
             "click \"Save\"",
             "click button \"Save\" --button right --modifiers Ctrl+Shift --at 4,5",
             "double-click #save",
             "drag #box 49 -10",
             "drag #box to #place",
             "scroll #list 0 120",
             "type \"Hello, \\\"world\\\"\"",
             "key Tab Ctrl+S",
             "wait #status \"saved\" --state visible --timeout 2000",
             "wait #save --state gone",
             "screenshot shot.png #card --annotate",
             "check #form --ignore elided,tab",
             "resize 500 320 --window \"Second\"",
             "appearance dark compact",
             "get #total text",
             "get Column > Text",
             "settle 200",
             "advance 1000",
             "quit",
         }) {
        EXPECT_EQ(normalized(line), line);
    }

    EXPECT_EQ(normalized("  click   #save   "), "click #save");
    EXPECT_EQ(normalized("type hello world"), "type \"hello world\"");
    EXPECT_EQ(normalized("check --ignore \"cut, small\""), "check --ignore cut,small");
    // A comment and an empty line are not commands.
    std::string error;
    EXPECT_TRUE(apptest::parseDriveLine("# a comment", error)->command.empty());
    EXPECT_TRUE(apptest::parseDriveLine("   ", error)->command.empty());

    // The mistakes, with what to write.
    EXPECT_EQ(normalized("frobnicate"), "error: unknown command `frobnicate` (`help` lists them)");
    EXPECT_TRUE(contains(normalized("click"), "click needs a selector"));
    EXPECT_TRUE(contains(normalized("drag #box"), "drag <selector> <dx> <dy>"));
    EXPECT_TRUE(contains(normalized("key Ctrl+Nothing"), "`Ctrl+Nothing` is not a key"));
    EXPECT_TRUE(contains(normalized("click #a --button fourth"), "fourth"));
    EXPECT_TRUE(contains(normalized("click #a --at 4"), "--at"));
    EXPECT_TRUE(contains(normalized("check --ignore bogus"), "`bogus` is not a kind of problem"));
    EXPECT_TRUE(contains(normalized("click \"Save"), "\""));
    EXPECT_TRUE(contains(normalized("advance"), "advance"));
}

TEST(DriveCommandTests, JsonObjects)
{
    const auto request = [](const std::string& text) {
        std::string error;
        const auto parsed = apptest::parseDriveJson(json::parse(text), error);
        return parsed ? apptest::formatDriveLine(*parsed) : "error: " + error;
    };
    EXPECT_EQ(request(R"({"command": "click", "selector": "#save", "button": "right", "x": 3, "y": 4})"),
              "click #save --button right --at 3,4");
    EXPECT_EQ(request(R"({"command": "drag", "selector": "#box", "dx": 10, "dy": -5})"), "drag #box 10 -5");
    EXPECT_EQ(request(R"({"command": "drag", "selector": "#box", "to": "#place"})"), "drag #box to #place");
    // Out of the macro: MSVC reads the escapes of a raw string in its argument.
    const std::string quotes = R"({"command": "type", "text": "a \"b\""})";
    EXPECT_EQ(request(quotes), "type \"a \\\"b\\\"\"");
    EXPECT_EQ(request(R"({"command": "key", "key": "Ctrl+S Return"})"), "key Ctrl+S Return");
    EXPECT_EQ(request(R"({"command": "check", "ignore": ["tab", "small"]})"), "check --ignore tab,small");
    EXPECT_EQ(request(R"({"command": "wait", "selector": "#a", "state": "gone", "timeout": 300})"),
              "wait #a --state gone --timeout 300");
    EXPECT_EQ(request(R"({"line": "click #save"})"), "click #save");
    EXPECT_TRUE(contains(request(R"({"command": "nonsense"})"), "unknown command"));
    EXPECT_TRUE(contains(request(R"({"selector": "#a"})"), "command"));
    EXPECT_TRUE(contains(request(R"({"command": "click", "selector": 3})"), "selector"));
    // U27: the tools of the MCP server for the tray and the notifications.
    EXPECT_EQ(request(R"({"command": "tray-choose", "entry": "More > Settings", "tray": "Timer"})"),
              "tray-choose \"More > Settings\" --tray \"Timer\"");
    EXPECT_EQ(request(R"({"command": "notification-click", "title": "Done", "action": "Open"})"),
              "notification-click \"Done\" --action \"Open\"");
    EXPECT_TRUE(contains(request(R"({"command": "notification-dismiss"})"), "the title of a notification"));
}

// The commands that act are statements of `ui::test`; those that only look are left out of a test.
TEST(DriveCommandTests, StatementsOfATest)
{
    EXPECT_EQ(statement("click \"Save\""), "ui::test::click(\"\\\"Save\\\"\");");
    EXPECT_EQ(statement("click #save --button right --modifiers Shift --at 5,6"),
              "ui::test::click(\"#save\", button: ui::MouseButton::Right, modifiers: \"Shift\", at: ui::Point(5.0, "
              "6.0));");
    EXPECT_EQ(statement("double-click #save"), "ui::test::doubleClick(\"#save\");");
    EXPECT_EQ(statement("press #save"), "ui::test::press(\"#save\");");
    EXPECT_EQ(statement("release"), "ui::test::release();");
    EXPECT_EQ(statement("hover #save"), "ui::test::hover(\"#save\");");
    EXPECT_EQ(statement("drag #box 49 0"), "ui::test::drag(\"#box\", 49.0, 0.0);");
    EXPECT_EQ(statement("drag #box to #place"), "ui::test::dragTo(\"#box\", \"#place\");");
    EXPECT_EQ(statement("scroll #list 0 -12.5"), "ui::test::scroll(\"#list\", 0.0, -12.5);");
    EXPECT_EQ(statement("focus #field"), "ui::test::focus(\"#field\");");
    EXPECT_EQ(statement("type \"a\\nb\""), "ui::test::typeText(\"a\\nb\");");
    EXPECT_EQ(statement("key Tab Ctrl+S"), "ui::test::pressKey(\"Tab\");\nui::test::pressKey(\"Ctrl+S\");");
    EXPECT_EQ(statement("settle"), "ui::test::settle();");
    EXPECT_EQ(statement("advance 250"), "ui::test::advance(250);");
    EXPECT_EQ(statement("wait #status \"saved\""), "ui::test::waitFor(\"#status \\\"saved\\\"\");");
    EXPECT_EQ(statement("wait #save --state gone --timeout 300"),
              "ui::test::waitFor(\"#save\", state: \"gone\", timeout: 300);");
    EXPECT_EQ(statement("appearance dark #e11d48 high-contrast"),
              "ui::appearance().scheme = ui::ColorScheme::Dark;\n"
              "ui::appearance().accent = ui::color(\"#e11d48\");\n"
              "ui::appearance().highContrast = true;");
    EXPECT_EQ(statement("appearance touch default-accent"),
              "ui::appearance().density = ui::Density::Touch;\nui::appearance().accent = none;");
    EXPECT_EQ(statement("resize 500 320"), "ui::test::resize(500.0, 320.0);");
    EXPECT_EQ(statement("check --ignore tab"), "ui::test::checkLayout(ignore: \"tab\");");
    EXPECT_EQ(statement("check #form"), "ui::test::checkLayout(\"#form\");");
    // U27.
    EXPECT_EQ(statement("tray-choose Start"), "ui::test::chooseInTray(\"Start\");");
    EXPECT_EQ(statement("tray-choose \"More > Settings\" --tray Timer"),
              "ui::test::chooseInTray(\"More > Settings\", toolTip: \"Timer\");");
    EXPECT_EQ(statement("notification-click \"Done\" --action \"Open\""),
              "ui::test::clickNotification(\"Done\", action: \"Open\");");
    EXPECT_EQ(statement("notification-dismiss \"Done\""), "ui::test::dismissNotification(\"Done\");");

    for (const char* looking : {"tree",
                                "find #a",
                                "get #a",
                                "windows",
                                "log",
                                "help",
                                "screenshot a.png",
                                "quit",
                                "tray",
                                "notifications",
                                "frames"}) {
        EXPECT_EQ(statement(looking), "-") << looking;
    }

    // The test of a session: the program imported by its path from the test, the tree at the end.
    std::vector<DriveRequest> requests;

    for (const char* line : {"tree", "click \"+\"", "key Return"}) {
        std::string error;
        requests.push_back(*apptest::parseDriveLine(line, error));
    }

    EXPECT_EQ(apptest::testFromCommands(requests, "apps/counter.iki", "tests/counter test.iki", "drive ..."),
              "// Written by `drive ...`: the commands of the session as a test (docs/testing.md).\n"
              "import ui;\n"
              "import \"../apps/counter.iki\" as app;\n"
              "\n"
              "#[test]\n"
              "fun recorded() {\n"
              "    ui::test::click(\"\\\"+\\\"\");\n"
              "    ui::test::pressKey(\"Return\");\n"
              "    ui::test::snapshotTree(\"counter_test\");\n"
              "}\n");
}

// A window with cards, buttons and texts that repeat: the selector written for each item finds it, and only it.
TEST(DriveSelectorTests, SelectorForEveryItem)
{
    FontCollection::Options fontOptions;
    fontOptions.systemFonts = false;
    FontCollection fonts(fontOptions);
    Scene scene(&fonts);
    scene.setSize({400, 400});
    const auto text = [](const std::string& value) {
        auto item = std::make_shared<Text>();
        item->setText(value);
        return item;
    };
    float y = 0;

    for (const char* name : {"first", "", "third"}) {
        auto card = std::make_shared<Rectangle>();
        card->setName(name);
        card->setWidth(300);
        card->setHeight(100);
        card->setY(y);
        card->appendChild(text("A title long enough to be shortened in a selector"));

        for (int index = 0; index < 2; ++index) {
            auto button = std::make_shared<Rectangle>();
            button->setWidth(80);
            button->setHeight(30);
            button->setX(float(index) * 100);
            button->setY(50);
            button->appendChild(text("Open"));
            card->appendChild(button);
        }

        scene.root().appendChild(card);
        y += 120;
    }

    scene.updateLayout();
    const std::vector<SearchedWindow> windows{{.id = 1, .title = "Cards", .scene = &scene}};

    std::vector<std::string> written;
    std::function<void(Item&)> visit = [&](Item& item) {
        const std::string selector = apptest::selectorFor(item, windows);
        written.push_back(selector);
        std::string error;
        const auto parsed = Selector::parse(selector, error);
        ASSERT_TRUE(parsed) << selector << ": " << error;
        const auto found = parsed->find(windows);
        ASSERT_EQ(found.size(), 1u) << selector;
        EXPECT_EQ(found[0].item.get(), &item) << selector;

        for (const auto& child : item.children()) {
            visit(*child);
        }
    };
    visit(scene.root());
    // A name, the text with its type or its beginning, inside the nearest named ancestor, the position among the like.
    EXPECT_EQ(written[1], "#first");
    EXPECT_EQ(written[2], "#first >> ~\"A title long enough to be shor\"");
    EXPECT_EQ(written[3], "#first >> Rectangle \"Open\":nth(1)");
    EXPECT_EQ(written[4], "#first >> \"Open\":nth(1)");
    EXPECT_EQ(written[7], "Rectangle:nth(4)");
    EXPECT_EQ(written[8], "Text:nth(4)");
}

// What a command changed: texts, items that come and go, states, windows; not the geometry alone.
TEST(DriveTreeChangesTests, Changes)
{
    FontCollection::Options fontOptions;
    fontOptions.systemFonts = false;
    FontCollection fonts(fontOptions);
    Scene scene(&fonts);
    scene.setSize({300, 200});
    auto label = std::make_shared<Text>();
    label->setText("0");
    scene.root().appendChild(label);
    // U28: the nodes of the accessibility tree: a group with a text in it.
    auto panel = std::make_shared<Rectangle>();
    panel->setWidth(100);
    panel->setHeight(50);
    panel->setAccessibleRole(AccessibleRole::Group);
    auto inside = std::make_shared<Text>();
    inside->setText("inside");
    panel->appendChild(inside);
    scene.root().appendChild(panel);
    scene.updateLayout();
    std::vector<SearchedWindow> windows{{.id = 1, .title = "Main", .scene = &scene}};

    const auto before = apptest::TreeState::capture(windows);
    EXPECT_TRUE(before.changesSince(before).empty());
    label->setText("1");
    panel->setX(20);
    panel->removeFromParent();
    auto added = std::make_shared<Text>();
    added->setText("new");
    scene.root().appendChild(added);
    scene.updateLayout();
    auto changes = apptest::TreeState::capture(windows).changesSince(before);
    ASSERT_EQ(changes.size(), 3u);
    // What went first, then what changed and what came.
    EXPECT_EQ(changes[0], "- @3 group (and 1 inside)");
    EXPECT_EQ(changes[1], "~ @2 label \"1\" (was \"0\")");
    EXPECT_TRUE(changes[2].starts_with("+ @5 label \"new\" [")) << changes[2];

    // Only a move: nothing to tell.
    const auto moved = apptest::TreeState::capture(windows);
    added->setX(50);
    scene.updateLayout();
    EXPECT_TRUE(apptest::TreeState::capture(windows).changesSince(moved).empty());

    // A window more: the lines say which.
    Scene second(&fonts);
    second.setSize({100, 60});
    windows.push_back({.id = 2, .title = "Second", .scene = &second});
    changes = apptest::TreeState::capture(windows).changesSince(moved);
    ASSERT_EQ(changes.size(), 1u);
    EXPECT_EQ(changes[0], "+ window \"Second\" 100x60");
}

// A session of the MCP server: the tools listed, an application launched by the first tool and driven, the errors of
// the protocol and those of the tools.
TEST(McpTests, Session)
{
    const auto folder = emptyFolder("mcp");
    const std::filesystem::path program = std::filesystem::path(IKIZAMA_GUI_EXAMPLES_DIR) / "counter.iki";
    std::string error;
    std::vector<std::string> arguments{"--no-gpu", utf8(program)};
    std::vector<const char*> pointers;

    for (const auto& argument : arguments) {
        pointers.push_back(argument.c_str());
    }

    auto commandLine = apptest::parseMcpArguments(pointers);
    ASSERT_TRUE(commandLine.error.empty()) << commandLine.error;

    std::istringstream in(
        R"({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}})"
        "\n"
        R"({"jsonrpc": "2.0", "method": "notifications/initialized"})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "click", "arguments": {"selector": "\"+\""}}})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {"name": "get", "arguments": {"selector": "Column > Text", "property": "text"}}})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 5, "method": "tools/call", "params": {"name": "click", "arguments": {"selector": "#nothing"}}})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 6, "method": "tools/call", "params": {"name": "screenshot", "arguments": {}}})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 7, "method": "tools/call", "params": {"name": "close", "arguments": {}}})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 8, "method": "tools/call", "params": {"name": "tree", "arguments": {}}})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 9, "method": "tools/call", "params": {"name": "launch", "arguments": {}}})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 10, "method": "tools/call", "params": {"name": "get", "arguments": {"selector": "Column > Text", "property": "text"}}})"
        "\n"
        R"({"jsonrpc": "2.0", "id": 11, "method": "frobnicate"})"
        "\n"
        "not json\n"
        R"({"jsonrpc": "2.0", "id": 12, "method": "ping"})"
        "\n"
        // The version of the protocol without `initialize`.
        R"({"jsonrpc": "2.0", "id": 13, "method": "server/discover", "params": {"_meta": {"io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientCapabilities": {}}}})"
        "\n");
    std::ostringstream out;
    std::ostringstream err;
    EXPECT_EQ(apptest::runMcp(commandLine.options, in, out, err), 0) << err.str();

    std::map<std::string, json::Value> answers;
    std::vector<json::Value> withoutId;
    std::istringstream lines(out.str());
    std::string line;

    while (std::getline(lines, line)) {
        const json::Value message = json::parse(line);
        EXPECT_EQ(message.find("jsonrpc")->asString(), "2.0");
        const json::Value* id = message.find("id");

        if (id == nullptr || id->isNull()) {
            withoutId.push_back(message);
        }
        else {
            answers[id->dump()] = message;
        }
    }

    const auto result = [&](const char* id) -> const json::Value& {
        static const json::Value none;
        const auto found = answers.find(id);

        if (found == answers.end() || found->second.find("result") == nullptr) {
            ADD_FAILURE() << "no result for " << id << ":\n" << out.str();
            return none;
        }

        return *found->second.find("result");
    };
    // The text of the first content of a tool's result, and whether it is an error.
    const auto text = [&](const char* id) {
        const json::Value& value = result(id);
        const json::Value* content = value.find("content");

        if (content == nullptr || content->asArray().empty()) {
            return std::string("(no content)");
        }

        const json::Value* isError = value.find("isError");
        return std::string(isError != nullptr && isError->asBool() ? "error: " : "") +
               content->asArray()[0].find("text")->asString();
    };

    EXPECT_EQ(result("1").find("protocolVersion")->asString(), "2025-06-18");
    EXPECT_EQ(result("1").find("serverInfo")->find("name")->asString(), "ikizama-gui");
    std::vector<std::string> tools;

    for (const json::Value& tool : result("2").find("tools")->asArray()) {
        tools.push_back(tool.find("name")->asString());
        EXPECT_NE(tool.find("description"), nullptr);
        EXPECT_EQ(tool.find("inputSchema")->find("type")->asString(), "object");
    }

    for (const char* name : {"launch", "close", "tree", "click", "type", "key", "screenshot", "check", "wait"}) {
        EXPECT_NE(std::find(tools.begin(), tools.end(), name), tools.end()) << name;
    }

    EXPECT_TRUE(contains(text("3"), "~ @3 label \"1\" (was \"0\")")) << text("3");
    EXPECT_EQ(text("4"), "ok\n1");
    EXPECT_TRUE(contains(text("5"), "error: ")) << text("5");
    EXPECT_TRUE(contains(text("5"), "no item matches")) << text("5");
    EXPECT_TRUE(contains(text("6"), "no GPU")) << text("6");
    EXPECT_TRUE(contains(text("7"), "the application ended with the exit code 0")) << text("7");
    EXPECT_TRUE(contains(text("8"), "error: ")) << text("8");
    EXPECT_TRUE(contains(text("9"), "1 window")) << text("9");
    // Launched again: a new application.
    EXPECT_EQ(text("10"), "ok\n0");
    EXPECT_EQ(answers["11"].find("error")->find("code")->asDouble(), -32601);
    ASSERT_EQ(withoutId.size(), 1u);
    EXPECT_EQ(withoutId[0].find("error")->find("code")->asDouble(), -32700);
    EXPECT_NE(answers["12"].find("result"), nullptr);
    EXPECT_EQ(result("13").find("supportedVersions")->asArray().front().asString(), "2026-07-28");
    EXPECT_EQ(result("13").find("resultType")->asString(), "complete");
}

// U31: `drive --watch`: the files of the program are read again before each command, the answer tells the reload; the
// command `reload` applies the changes itself, U0017 when the program does not compile.
TEST(DriveWatchTests, ChangesAreAppliedBeforeEachCommand)
{
    const auto folder = emptyFolder("watch");
    const auto program = folder / "main.ikui";
    const std::string source = R"ikizama(import ui;

export component Main : ui::Window {
    property count : int = 0;

    width: 200.0;
    height: 100.0;

    ui::Text { id: label; text: $"count {count}"; }
    ui::MouseArea { id: area; y: 20.0; width: 200.0; height: 70.0; onClicked { count += 1; } }
    ui::Rectangle { id: box; y: 90.0; width: 20.0; height: 10.0; }
}
)ikizama";
    const auto write = [&](const std::string& text) {
        std::ofstream(program, std::ios::binary) << text;
    };
    const auto replaced = [](std::string text, const std::string& from, const std::string& to) {
        text.replace(text.find(from), from.size(), to);
        return text;
    };
    write(source);
    apptest::DriveOptions options;
    options.program = utf8(program);
    options.gpu = false;
    options.watch = true;
    std::promise<apptest::DriveResponse> started;
    apptest::DrivenApplication application(
        options, [&](const apptest::DriveResponse& response) { started.set_value(response); });
    std::vector<apptest::DriveResponse> answers;
    std::thread commands([&] {
        EXPECT_TRUE(started.get_future().get().ok);
        const auto run = [&](const std::string& line) {
            std::string error;
            auto request = apptest::parseDriveLine(line, error);
            std::promise<apptest::DriveResponse> answer;
            auto future = answer.get_future();
            application.submit(
                request, error, [&](const apptest::DriveResponse& response) { answer.set_value(response); });
            answers.push_back(future.get());
            return answers.back();
        };
        auto response = run("click #area");
        EXPECT_TRUE(response.ok) << apptest::formatDriveText(response);
        EXPECT_TRUE(response.reload.empty());

        // A literal: written at once, the same items.
        std::string text = replaced(source, "width: 20.0;", "width: 40.0;");
        write(text);
        response = run("get #box width");
        ASSERT_EQ(response.reload.size(), 1u) << apptest::formatDriveText(response);
        EXPECT_TRUE(contains(response.reload[0], "main.ikui: 1 object given the new values")) << response.reload[0];
        EXPECT_EQ(apptest::formatDriveText(response).substr(0, 3), "ok\n");
        EXPECT_TRUE(contains(apptest::formatDriveText(response), "\n40\n")) << apptest::formatDriveText(response);

        // Another text: made again, the count kept.
        text = replaced(text, "$\"count {count}\"", "$\"total {count}\"");
        write(text);
        response = run("get #label text");
        ASSERT_EQ(response.reload.size(), 1u) << apptest::formatDriveText(response);
        EXPECT_TRUE(contains(response.reload[0], "rebuilt (a component changed), 1 value kept")) << response.reload[0];
        EXPECT_TRUE(contains(apptest::formatDriveText(response), "total 1")) << apptest::formatDriveText(response);

        // An error: told, the application as it was; `reload` fails with U0017.
        write(replaced(text, "count += 1;", "count += true;"));
        response = run("click #area");
        ASSERT_EQ(response.reload.size(), 2u) << apptest::formatDriveText(response);
        EXPECT_TRUE(contains(response.reload[0], "error[E0")) << response.reload[0];
        EXPECT_TRUE(contains(response.reload[1], ": it does not compile (the errors are over the windows)"))
            << response.reload[1];
        EXPECT_TRUE(contains(apptest::formatDriveText(response), "total 2")) << apptest::formatDriveText(response);
        response = run("reload");
        EXPECT_FALSE(response.ok);
        EXPECT_EQ(response.code, "U0017");
        EXPECT_TRUE(contains(response.message, "error[E0")) << response.message;

        write(text);
        response = run("reload");
        EXPECT_TRUE(response.ok) << apptest::formatDriveText(response);
        EXPECT_TRUE(contains(response.message, "rebuilt (a component changed), 1 value kept")) << response.message;
        EXPECT_TRUE(response.changes.empty());
        // Nothing changed: made again all the same.
        response = run("reload");
        EXPECT_TRUE(contains(response.message, ": rebuilt (asked), 1 value kept")) << response.message;
        EXPECT_TRUE(contains(apptest::formatDriveText(run("get #label text")), "total 2"));
        application.close();
    });
    EXPECT_EQ(application.run(), 0);
    commands.join();
}

// What a user does in the windows (input posted as SDL would give it), recorded as commands and played again by
// `drive --script`: the same tree at the end.
TEST(DriveRecorderTests, RecordingPlayedAgain)
{
    const auto folder = emptyFolder("recorder");
    const std::string source = utf8(std::filesystem::path(IKIZAMA_GUI_APPS_DIR) / "form.iki");
    const std::string script = utf8(folder / "form.drive");
    apptest::InputRecorder recorder(source, script);

    std::mutex treeMutex;
    std::string recordedTree;
    ScriptOptions scriptOptions;
    scriptOptions.path = core::driver::pathFromUtf8(source);
    scriptOptions.beforeInput = [&](VmThread& thread, WindowId window, const InputEvent& input) {
        recorder.input(thread, window, input);
    };
    scriptOptions.onEvent = [&](VmThread& thread, const Event& event) {
        recorder.event(thread, event);
    };
    scriptOptions.onTree = [&](WindowId /*window*/, const std::string& tree) {
        const std::lock_guard lock(treeMutex);
        recordedTree = tree;
    };
    auto logic = std::make_unique<ScriptLogic>(std::move(scriptOptions));
    ApplicationOptions options;
    apptest::applyTestProfile(options, 1);
    options.gpu = false;
    options.vm.natives = &logic->natives();
    Application application(std::move(options), std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    application.iterate();
    const auto windows = application.windowIds();
    ASSERT_EQ(windows.size(), 1u);
    const WindowId window = windows.front();
    const auto iterate = [&](int count) {
        for (int index = 0; index < count; ++index) {
            ASSERT_TRUE(application.iterate());
        }
    };
    const auto pointer = [&](PointerInput::Kind kind, Point position, Modifiers modifiers = modifiers::None) {
        PointerInput input;
        input.kind = kind;
        input.position = position;
        input.modifiers = modifiers;

        if (kind != PointerInput::Kind::Move) {
            input.button = buttons::Left;
            input.clicks = 1;
        }

        input.buttons = kind == PointerInput::Kind::Press ? buttons::Left : buttons::None;
        application.postInput(window, input);
        iterate(1);
    };
    const auto click = [&](Point position, Modifiers modifiers = modifiers::None) {
        pointer(PointerInput::Kind::Move, position);
        pointer(PointerInput::Kind::Press, position, modifiers);
        pointer(PointerInput::Kind::Release, position, modifiers);
        iterate(5);
    };
    const auto key = [&](Key code, Modifiers modifiers = modifiers::None) {
        KeyInput input;
        input.key = code;
        input.modifiers = modifiers;
        application.postInput(window, input);
        input.pressed = false;
        application.postInput(window, input);
        iterate(1);
    };

    // Save (its timer: "saved" after 400 ms), the field focused by a click and keys typed in it, the box dragged
    // towards its place, the list scrolled, a pause.
    click({40, 15});
    iterate(60);
    click({100, 78});

    for (const Key code : {Key('h'), Key('e'), Key('l')}) {
        key(code);
    }

    key(Key('d'), modifiers::Shift);
    key(keys::Return);
    pointer(PointerInput::Kind::Move, {15, 115});
    pointer(PointerInput::Kind::Press, {15, 115});

    for (int step = 1; step <= 9; ++step) {
        pointer(PointerInput::Kind::Move, {15.0F + float(step) * 9, 115});
    }

    pointer(PointerInput::Kind::Release, {96, 115});
    WheelInput wheel;
    wheel.position = {100, 240};
    wheel.delta = {0, -2};
    application.postInput(window, wheel);
    iterate(60);
    application.requestQuit();

    while (application.iterate()) {
    }

    application.shutdown();

    const std::string commands = recorder.text();
    EXPECT_TRUE(contains(commands,
                         "\nclick #save\nadvance 1100\nfocus #field\nkey h e l Shift+d Return\n"
                         "drag #box 81 0\nscroll #list 0 "))
        << commands;

    // Played again, with the tree of the items at the end.
    std::ofstream(core::driver::pathFromUtf8(script), std::ios::binary) << commands << "tree --items\n";
    apptest::DriveOptions drive;
    drive.program = source;
    drive.script = script;
    drive.gpu = false;
    std::istringstream none;
    std::ostringstream out;
    std::ostringstream err;
    EXPECT_EQ(apptest::runDrive(drive, none, out, err), 0) << out.str() << err.str();
    const std::string transcript = out.str();
    EXPECT_FALSE(contains(transcript, "error[")) << transcript;
    std::string played = transcript.substr(transcript.rfind("> tree --items\nok\n") + 18);
    played = played.substr(0, played.find("\n\n") + 1);
    const std::lock_guard lock(treeMutex);
    EXPECT_EQ(played, recordedTree);
}

} // namespace ikizama::gui::tests
