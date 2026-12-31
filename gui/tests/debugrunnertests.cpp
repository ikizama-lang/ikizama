// U11: `ikizama-gui --dap`, the debug adapter of the applications: the session runs the program in an application
// (headless here), its handlers stop at the breakpoints like its top level, and the session ends with the application.
#include "module/debugrunner.h"

#include <ikizama/core/common/json.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ikizama::gui::tests {

namespace {

namespace json = core::common::json;

// A client of the session: the messages it received, requests by command.
class Client
{
public:
    Client()
    {
        DebugRunner::Options options;
        options.application.headless = true;
        options.application.gpu = false;
        options.application.fonts.systemFonts = false;
        options.application.log = [this](LogLevel level, std::string_view message) {
            if (level == LogLevel::Error) {
                const std::lock_guard lock(m_mutex);
                m_errors += std::string(message) + "\n";
            }
        };
        m_runner = std::make_unique<DebugRunner>(
            [this](const json::Value& message) {
                const std::lock_guard lock(m_mutex);
                m_messages.push_back(message);
            },
            std::move(options));
    }

    // A request; quiet: then wait until the session is quiet (not while the program runs).
    void request(const std::string& command, json::Value arguments = json::Value::makeObject(), bool quiet = true)
    {
        m_runner->handle(json::Value::makeObject(
            {{"type", "request"}, {"seq", ++m_sequence}, {"command", command}, {"arguments", std::move(arguments)}}));
        if (quiet) {
            m_runner->waitQuiet();
        }
    }

    // Waits (at most ten seconds) for a message, iterating the application or not; the message or null.
    json::Value waitFor(const std::function<bool(const json::Value&)>& wanted, bool iterate)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

        while (std::chrono::steady_clock::now() < deadline) {
            {
                const std::lock_guard lock(m_mutex);

                for (const auto& message : m_messages) {
                    if (wanted(message)) {
                        return message;
                    }
                }
            }

            if (iterate) {
                m_runner->iterate();
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }

        return json::Value();
    }

    json::Value waitForEvent(const std::string& event, bool iterate)
    {
        return waitFor([&event](const json::Value& message) { return message["event"].asString() == event; }, iterate);
    }

    json::Value response(const std::string& command)
    {
        return waitFor(
            [&command](const json::Value& message) {
                return message["type"].asString() == "response" && message["command"].asString() == command;
            },
            false);
    }

    // The output of the program so far.
    std::string output()
    {
        const std::lock_guard lock(m_mutex);
        return outputUnlocked();
    }

    bool waitForOutput(const std::string& text, bool iterate)
    {
        return !waitFor([this, &text](const json::Value&) { return outputUnlocked().find(text) != std::string::npos; },
                        iterate)
                    .isNull();
    }

    std::vector<json::Value> failedResponses()
    {
        const std::lock_guard lock(m_mutex);
        std::vector<json::Value> failed;

        for (const auto& message : m_messages) {
            if (message["type"].asString() == "response" && !message["success"].asBool()) {
                failed.push_back(message);
            }
        }

        return failed;
    }

    std::string errors()
    {
        const std::lock_guard lock(m_mutex);
        return m_errors;
    }

    DebugRunner& runner()
    {
        return *m_runner;
    }

private:
    // With the lock held by waitFor().
    std::string outputUnlocked() const
    {
        std::string text;

        for (const auto& message : m_messages) {
            if (message["event"].asString() == "output" && message["body"]["category"].asString() == "stdout") {
                text += message["body"]["output"].asString();
            }
        }

        return text;
    }

    std::mutex m_mutex;
    std::vector<json::Value> m_messages;
    std::string m_errors;
    std::int64_t m_sequence = 0;
    std::unique_ptr<DebugRunner> m_runner;
};

std::string writeProgram(const std::string& name, const std::string& source)
{
    const auto directory = std::filesystem::path(IKIZAMA_GUI_TEST_DIR) / "debug";
    const auto path = directory / name;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << source;
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

void click(Application& application, float x, float y)
{
    const auto ids = application.windowIds();
    ASSERT_FALSE(ids.empty());
    PointerInput input;
    input.position = {x, y};
    application.postInput(ids.front(), input);
    input.kind = PointerInput::Kind::Press;
    input.button = buttons::Left;
    input.buttons = buttons::Left;
    application.postInput(ids.front(), input);
    input.kind = PointerInput::Kind::Release;
    input.buttons = buttons::None;
    application.postInput(ids.front(), input);
}

const char* const ClickingProgram = R"ikizama(import ui;
import io;

const window = ui::Window(title: "Debug", width: 200.0, height: 100.0);
const area = ui::MouseArea(width: 200.0, height: 100.0);
var clicks = 0;
area.onClicked(fun (_event) {
    clicks += 1;
    io::println($"clicked {clicks}");
});
window.content.add(area);
io::println("ready");
)ikizama";

} // namespace

TEST(DebugRunnerTests, HandlersStopAtTheBreakpoints)
{
    const auto program = writeProgram("clicks.iki", ClickingProgram);
    Client client;
    client.request("initialize");
    client.request("launch", json::Value::makeObject({{"program", program}}));
    client.request(
        "setBreakpoints",
        json::Value::makeObject({{"source", json::Value::makeObject({{"path", program}})},
                                 {"breakpoints", json::Value::makeArray({json::Value::makeObject({{"line", 9}})})}}));
    // The program starts with the application, made by the main thread (this one) in iterate().
    client.request("configurationDone", json::Value::makeObject(), false);
    ASSERT_TRUE(client.waitForOutput("ready\n", true)) << client.output() << client.errors();
    ASSERT_NE(client.runner().application(), nullptr);
    client.runner().iterate();

    // The click runs the handler on the VM thread, which stops at the breakpoint (the main thread does not tick then).
    click(*client.runner().application(), 100, 50);
    const auto stopped = client.waitForEvent("stopped", false);
    ASSERT_FALSE(stopped.isNull()) << client.output() << client.errors();
    EXPECT_EQ(stopped["body"]["reason"].asString(), "breakpoint");
    client.request("stackTrace", json::Value::makeObject({{"threadId", 1}}));
    const auto trace = client.response("stackTrace");
    ASSERT_FALSE(trace.isNull());
    const auto& frames = trace["body"]["stackFrames"].asArray();
    ASSERT_FALSE(frames.empty());
    EXPECT_EQ(frames.front()["line"].asInteger(), 9);
    EXPECT_EQ(client.output(), "ready\n");

    client.request("continue", json::Value::makeObject({{"threadId", 1}}), false);
    EXPECT_TRUE(client.waitForOutput("clicked 1\n", true)) << client.output();

    // The application quits (the user closes it): the session reports the end of the program.
    client.runner().application()->requestQuit();
    EXPECT_FALSE(client.waitForEvent("terminated", true).isNull());

    for (int index = 0; index < 100 && client.runner().application() != nullptr; ++index) {
        client.runner().iterate();
    }

    EXPECT_EQ(client.runner().application(), nullptr);
    client.request("disconnect");
    EXPECT_TRUE(client.runner().finished());
    EXPECT_FALSE(client.runner().iterate());
    EXPECT_TRUE(client.failedResponses().empty()) << client.failedResponses().front().dump();
    EXPECT_EQ(client.errors(), "");
}

// U19: a file of components: a breakpoint in a handler of its tree, the members of the component evaluated there.
TEST(DebugRunnerTests, HandlersOfAComponentStopAtTheBreakpoints)
{
    const auto program = writeProgram("clicks.ikui", R"ikizama(import io;
import ui;

export component Main : ui::Window {
    property clicks : int = 41;

    width: 200.0;
    height: 100.0;
    ui::MouseArea {
        anchors.fill: parent;
        onClicked {
            clicks += 1;
            io::println($"clicked {clicks}");
        }
        onCompleted { io::println("ready"); }
    }
}
)ikizama");
    Client client;
    client.request("initialize");
    client.request("launch", json::Value::makeObject({{"program", program}}));
    client.request(
        "setBreakpoints",
        json::Value::makeObject({{"source", json::Value::makeObject({{"path", program}})},
                                 {"breakpoints", json::Value::makeArray({json::Value::makeObject({{"line", 13}})})}}));
    client.request("configurationDone", json::Value::makeObject(), false);
    ASSERT_TRUE(client.waitForOutput("ready\n", true)) << client.output() << client.errors();
    client.runner().iterate();
    click(*client.runner().application(), 100, 50);
    ASSERT_FALSE(client.waitForEvent("stopped", false).isNull()) << client.output() << client.errors();
    client.request("stackTrace", json::Value::makeObject({{"threadId", 1}}));
    const auto trace = client.response("stackTrace");
    const auto& frames = trace["body"]["stackFrames"].asArray();
    ASSERT_FALSE(frames.empty());
    EXPECT_EQ(frames.front()["line"].asInteger(), 13);
    client.request("evaluate",
                   json::Value::makeObject({{"expression", "this.clicks + 100"}, {"frameId", frames.front()["id"]}}));
    EXPECT_EQ(client.response("evaluate")["body"]["result"].asString(), "142");
    client.request("continue", json::Value::makeObject({{"threadId", 1}}), false);
    EXPECT_TRUE(client.waitForOutput("clicked 42\n", true)) << client.output();
    client.runner().application()->requestQuit();
    EXPECT_FALSE(client.waitForEvent("terminated", true).isNull());

    for (int index = 0; index < 100 && client.runner().application() != nullptr; ++index) {
        client.runner().iterate();
    }

    client.request("disconnect");
}

TEST(DebugRunnerTests, DisconnectQuitsTheApplication)
{
    const auto program = writeProgram("disconnect.iki", ClickingProgram);
    Client client;
    client.request("initialize");
    client.request("launch", json::Value::makeObject({{"program", program}}));
    client.request("configurationDone", json::Value::makeObject(), false);
    ASSERT_TRUE(client.waitForOutput("ready\n", true)) << client.errors();
    // `disconnect` waits for the end of the program, which needs the main thread: the client is another thread.
    std::thread disconnecting([&client] { client.request("disconnect", json::Value::makeObject(), false); });
    EXPECT_FALSE(client.waitForEvent("terminated", true).isNull());

    while (client.runner().iterate() && !client.runner().finished()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    disconnecting.join();
    EXPECT_TRUE(client.runner().finished());
    EXPECT_FALSE(client.response("disconnect").isNull());
}

TEST(DebugRunnerTests, ProgramWithoutWindowsEnds)
{
    const auto program = writeProgram("plain.iki", "import io;\nio::println(\"no windows\");\n");
    Client client;
    client.request("initialize");
    client.request("launch", json::Value::makeObject({{"program", program}}));
    client.request("configurationDone", json::Value::makeObject(), false);
    const auto exited = client.waitForEvent("exited", true);
    ASSERT_FALSE(exited.isNull()) << client.errors();
    EXPECT_EQ(exited["body"]["exitCode"].asInteger(), 0);
    EXPECT_EQ(client.output(), "no windows\n");
    client.request("disconnect");
}

// U20: the debugger finds the controls embedded in ikizama-gui, and shows their frames.
TEST(DebugRunnerTests, TheControlsAreFound)
{
    const auto program = writeProgram("controls.iki", R"ikizama(import ui;
import io;
import controls;

const window = controls::Window();
const button = controls::Button();
button.onClicked(fun (_event) { io::println("clicked"); });
window.content.add(button);
button.click();
)ikizama");
    Client client;
    client.request("initialize");
    client.request("launch", json::Value::makeObject({{"program", program}}));
    client.request("configurationDone", json::Value::makeObject(), false);
    EXPECT_TRUE(client.waitForOutput("clicked\n", true)) << client.output() << client.errors();
    EXPECT_TRUE(client.failedResponses().empty());
}

// T77c: an executable of a project, whose library of components uses the embedded controls.
TEST(DebugRunnerTests, ATargetOfAProject)
{
    writeProgram("project/project.iki", R"ikizama(import build;

const parts = build::library(name: "parts", sources: ["parts.ikui"]);
build::project(name: "app", targets: [build::executable(name: "app", main: "main.iki", libraries: [parts])]);
)ikizama");
    writeProgram("project/parts.ikui", R"ikizama(import ui;
import controls;

export component Confirm : controls::Button {
    text: "OK";
}
)ikizama");
    const auto program = writeProgram("project/main.iki", R"ikizama(import ui;
import io;
import controls;
import parts;

const window = controls::Window();
const button = parts::Confirm();
button.onClicked(fun (_event) { io::println(button.text); });
window.content.add(button);
button.click();
)ikizama");
    const auto folder = std::filesystem::path(std::u8string(program.begin(), program.end())).parent_path();
    std::filesystem::remove_all(folder / "build");
    const auto text = folder.u8string();
    Client client;
    client.request("initialize");
    client.request("launch",
                   json::Value::makeObject({{"target", "app"}, {"project", std::string(text.begin(), text.end())}}));
    client.request("configurationDone", json::Value::makeObject(), false);
    EXPECT_TRUE(client.waitForOutput("OK\n", true)) << client.output() << client.errors();
    EXPECT_TRUE(client.failedResponses().empty());
    EXPECT_TRUE(std::filesystem::exists(folder / "build" / "lib" / "parts.ikl"));
}

} // namespace ikizama::gui::tests
