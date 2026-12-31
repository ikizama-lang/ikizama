#include "testing/mcpserver.h"

#include "render/imagefile.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/version.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/driver/exitcodes.h>
#include <ikizama/mcp/protocol.h>

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <istream>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <thread>

namespace ikizama::gui::apptest {

namespace {

namespace json = core::common::json;
namespace driver = core::driver;

constexpr std::string_view Instructions =
    "Drives applications written in Ikizama with the module ui, without windows of the system and "
    "with a virtual time: `launch` starts one, `tree` shows its items with their references (`@12`), "
    "`click`, `type`, `key` use them as a person does and tell what changed, `screenshot` shows "
    "the pixels (`annotate` frames the items that take the mouse), `check` finds the problems of the "
    "layout. Selectors name items by what they are and say: `#name`, `\"Save\"`, "
    "`Rectangle \"Save\"`, `#card >> Text`, `@12`.";

std::string base64(const std::vector<std::uint8_t>& bytes)
{
    static constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string text;
    text.reserve((bytes.size() + 2) / 3 * 4);

    for (std::size_t index = 0; index < bytes.size(); index += 3) {
        const std::uint32_t chunk = std::uint32_t(bytes[index]) << 16 |
                                    (index + 1 < bytes.size() ? std::uint32_t(bytes[index + 1]) << 8 : 0) |
                                    (index + 2 < bytes.size() ? std::uint32_t(bytes[index + 2]) : 0);
        text += Alphabet[chunk >> 18 & 63];
        text += Alphabet[chunk >> 12 & 63];
        text += index + 1 < bytes.size() ? Alphabet[chunk >> 6 & 63] : '=';
        text += index + 2 < bytes.size() ? Alphabet[chunk & 63] : '=';
    }

    return text;
}

// A property of the input of a tool: its name, JSON type and description.
struct Parameter
{
    std::string_view name;
    std::string_view type;
    std::string_view description;
    bool required = false;
};

struct Tool
{
    std::string_view name;
    std::string_view description;
    std::vector<Parameter> parameters;
};

constexpr std::string_view SelectorHelp =
    "the item, by a selector: `#name`, `\"text\"`, `role \"name\"` (`button \"Save\"`) or `Type \"text\"`, "
    "`#card >> \"Open\"`, `Type:nth(2)`, or the reference `@12` of the tree";

const std::vector<Tool>& tools()
{
    static const std::vector<Tool> list{
        {"launch",
         "Starts the application (the program of the server by default), without windows of the system and with a "
         "virtual time, and ends the one that runs. The answer lists its windows. Read its tree next.",
         {{"program", "string", "the .iki or .ikb file of the application"},
          {"arguments", "array", "its arguments (os::args())"},
          {"watch",
           "boolean",
           "the files of the program are read again before each tool and their changes applied, with what the user did "
           "(default true); the answer of the tool tells the reload, or the errors of a program that does not compile"}}},
        {"close", "Ends the application.", {}},
        {"tree",
         "The accessibility tree of the windows, what a screen reader is told: one line per node, `@ref role #name "
         "\"name\" [x,y widthxheight] states value=...` (`button \"Save\"`, `checkbox \"Wrap\" checked`, `textbox "
         "\"Email\" focused`). The first thing to read: the references `@n` name the items in the other tools. With "
         "`items`, the tree of every item (rectangles and layouts too) with its type.",
         {{"selector", "string", "only this item and what is inside it"},
          {"items", "boolean", "the tree of the items instead"},
          {"visible", "boolean", "only what is shown (not scrolled away)"},
          {"interactive",
           "boolean",
           "only what is used (controls, the items that take the mouse or the keys), as a list"},
          {"properties", "boolean", "the tree of the items with the properties that are not their default"},
          {"actions", "boolean", "with the actions a screen reader can ask of each node"}}},
        {"find", "The items a selector matches.", {{"selector", "string", SelectorHelp, true}}},
        {"get",
         "An item with all its properties, or one of them (text, x, y, width, height, states, color, ...).",
         {{"selector", "string", SelectorHelp, true}, {"property", "string", "one property"}}},
        {"source",
         "Where the item is written in the components (the .ikui files): file, line, column and the path of the object; "
         "the place where it is used first, then its own component.",
         {{"selector", "string", SelectorHelp, true}}},
        {"click",
         "Clicks the item as a person does: the mouse moves to its center, presses and releases. It fails when the "
         "item is hidden, disabled, out of the window or covered by another one. The answer tells what changed.",
         {{"selector", "string", SelectorHelp, true},
          {"button", "string", "left (default), right, middle"},
          {"modifiers", "string", "keys held, as `Ctrl+Shift`"},
          {"x", "number", "where in the item (its units), instead of its center"},
          {"y", "number", "where in the item"}}},
        {"double_click",
         "Double-clicks the item.",
         {{"selector", "string", SelectorHelp, true},
          {"button", "string", "left (default), right, middle"},
          {"modifiers", "string", "keys held"}}},
        {"hover", "Moves the mouse over the item.", {{"selector", "string", SelectorHelp, true}}},
        {"press",
         "Presses a button of the mouse over the item and holds it until `release`.",
         {{"selector", "string", SelectorHelp, true}, {"button", "string", "left (default), right, middle"}}},
        {"release", "Releases the button that `press` holds.", {}},
        {"drag",
         "Drags the item with the left button, by a distance or onto another item.",
         {{"selector", "string", SelectorHelp, true},
          {"dx", "number", "to the right"},
          {"dy", "number", "down"},
          {"to", "string", "the item to drag onto, instead of a distance"}}},
        {"scroll",
         "The wheel over the item: its content moves by the distance (dy > 0 shows what is below).",
         {{"selector", "string", SelectorHelp, true},
          {"dx", "number", "to the right"},
          {"dy", "number", "down", true}}},
        {"drop",
         "Drags files or a text of another application (the file manager, an editor) onto the item and releases "
         "them there. The answer says what the item did (copy, move, link) or that it refused them.",
         {{"selector", "string", SelectorHelp, true},
          {"files", "array", "the paths of the files"},
          {"text", "string", "a text"},
          {"x", "number", "where in the item (its units), instead of its center"},
          {"y", "number", "where in the item"}}},
        {"focus", "Gives the item the keyboard focus.", {{"selector", "string", SelectorHelp, true}}},
        {"act",
         "Does what a screen reader asks of the node of the item, as it does it: click, focus, increment, decrement, "
         "expand, collapse, set-value (with text), replace-selection (with text), scroll-into-view, scroll-up, "
         "scroll-down, scroll-left, scroll-right, show-context-menu. The answer tells what changed.",
         {{"selector", "string", SelectorHelp, true},
          {"action", "string", "the action", true},
          {"text", "string", "the value of set-value and replace-selection"}}},
        {"type", "Types the text into the item with the focus.", {{"text", "string", "the text", true}}},
        {"key",
         "Presses keys: `Return`, `Tab`, `Escape`, `Ctrl+S`, `Shift+Tab`, several separated by spaces.",
         {{"key", "string", "the keys", true}}},
        {"compose",
         "Shows in the item with the focus what an input method (Japanese, Chinese, Korean) is composing, before `type` "
         "gives its result.",
         {{"text", "string", "the text being composed; empty: it gave up", true}}},
        {"clipboard",
         "The text of the clipboard of the application (its own, not the one of the system); with `text`, a new one, "
         "which `Ctrl+V` pastes.",
         {{"text", "string", "the new text"}}},
        {"settle",
         "Lets the application finish what it does: animations, timers waiting (virtual time, at most 5000 ms).",
         {{"ms", "number", "the most milliseconds"}}},
        {"advance", "Lets the time pass (virtual: at once).", {{"ms", "number", "milliseconds", true}}},
        {"wait",
         "Lets the time pass until the item is there (or in a state, or gone).",
         {{"selector", "string", SelectorHelp, true},
          {"state", "string", "a state of the tree (`checked`, `focused`), or `gone`"},
          {"timeout", "number", "the most milliseconds (5000)"}}},
        {"screenshot",
         "The pixels of the first window, or of an item, as an image. With `annotate` the items that take the mouse "
         "are framed with their references.",
         {{"selector", "string", "only this item"},
          {"annotate", "boolean", "draw the references of the items that take the mouse"},
          {"file", "string", "also write the PNG file"}}},
        {"check",
         "Checks the layout: texts cut or elided, items that take the mouse overlapping, covered, out of the window, "
         "too small or out of the chain of Tab, items without a size that show something.",
         {{"selector", "string", "only inside this item"},
          {"ignore", "array", "the kinds left out: cut, elided, overlap, covered, outside, empty, small, tab"}}},
        {"resize",
         "Gives a window a new size, as the user does.",
         {{"width", "number", "logical units", true},
          {"height", "number", "logical units", true},
          {"window", "string", "the title of the window (the first one by default)"}}},
        {"appearance",
         "How the application looks: light or dark, the density, the accent color. What is named changes, as when the "
         "user or the system asks for it, without starting again; the answer tells it all.",
         {{"text",
           "string",
           "words separated by spaces: `system`, `light` or `dark`; `compact`, `normal` or `touch`; a color "
           "(`#e11d48`) or `default-accent`; `high-contrast` or `normal-contrast`"}}},
        {"windows", "The windows open, with their sizes, and those of the popups that go out of them.", {}},
        {"dialogs", "The dialogs of the system (files, messages) that wait for an answer: nothing shows them.", {}},
        {"answer_dialog",
         "What the user chooses in the dialog of the system that waits, or in the next one.",
         {{"answers",
           "array",
           "the paths of the files, or the text of the button; empty: closed without choosing",
           true}}},
        {"close_window",
         "Asks to close a window, as its button does (the application may keep it open).",
         {{"window", "string", "its title (the first one by default)"}}},
        {"tray",
         "The tray icons of the application with their menus (an entry a line, indented by its depth), and the badge "
         "of its icon: nothing shows them.",
         {}},
        {"tray_choose",
         "What the user chooses in the menu of a tray icon.",
         {{"entry", "string", "the text of the entry, or its path through the submenus (`More > Settings`)", true},
          {"tray", "string", "the tool tip of the tray icon (by default the only one)"}}},
        {"notifications", "The notifications of the system shown and not answered yet: nothing shows them.", {}},
        {"notification_click",
         "The user clicks a notification, or one of its buttons.",
         {{"title", "string", "the title of the notification", true},
          {"action", "string", "the text of a button (by default the notification itself)"}}},
        {"notification_dismiss",
         "The user dismisses a notification (or it expires).",
         {{"title", "string", "the title of the notification", true}}},
        {"frames",
         "The frames drawn since the last call (or the start): how many were slower than a screen of 60 Hz (16.7 ms), and "
         "for the slowest ones the handlers, the timers, the bindings and the elements that took the time, with their place "
         "in the source. The times are real, also where the time of the application is virtual.",
         {}},
        {"log", "What the application printed and its messages since it started.", {}},
        {"reload",
         "Applies the changes of the files of the program now, keeping what the user did (the values, the scrolling, the "
         "focus): new values of literals are written at once, new code of the functions replaces the old one, anything "
         "else makes the application again. With nothing changed, makes it again.",
         {}},
    };
    return list;
}

json::Value toolList()
{
    json::Value list = json::Value::makeArray();

    for (const Tool& tool : tools()) {
        json::Value properties = json::Value::makeObject();
        json::Value required = json::Value::makeArray();

        for (const Parameter& parameter : tool.parameters) {
            json::Value property =
                json::Value::makeObject({{"type", parameter.type}, {"description", parameter.description}});
            if (parameter.type == "array") {
                property.set("items", json::Value::makeObject({{"type", "string"}}));
            }

            properties.set(std::string(parameter.name), std::move(property));

            if (parameter.required) {
                required.push(parameter.name);
            }
        }

        json::Value schema = json::Value::makeObject({{"type", "object"}, {"properties", std::move(properties)}});

        if (!required.asArray().empty()) {
            schema.set("required", std::move(required));
        }

        list.push(json::Value::makeObject(
            {{"name", tool.name}, {"description", tool.description}, {"inputSchema", std::move(schema)}}));
    }

    return list;
}

json::Value textContent(const std::string& text)
{
    return json::Value::makeObject({{"type", "text"}, {"text", text}});
}

json::Value toolResult(const DriveResponse& response)
{
    std::string text = formatDriveText(response);

    // The empty line that ends an answer of drive.
    while (text.ends_with("\n")) {
        text.pop_back();
    }

    json::Value content = json::Value::makeArray();

    if (!response.image.empty()) {
        std::string error;

        if (const auto png = encodePng(response.image, error)) {
            content.push(
                json::Value::makeObject({{"type", "image"}, {"data", base64(*png)}, {"mimeType", "image/png"}}));
        }
        else {
            text += "\n(the image cannot be encoded: " + error + ")";
        }
    }

    content.push(textContent(text));
    return json::Value::makeObject({{"content", std::move(content)}, {"isError", !response.ok}});
}

mcp::Protocol::Description description()
{
    return {json::Value::makeObject(
                {{"name", "ikizama-gui"}, {"title", "Ikizama GUI"}, {"version", core::common::IKIZAMA_VERSION}}),
            json::Value::makeObject({{"tools", json::Value::makeObject()}}),
            std::string(Instructions)};
}

class Server : private mcp::Protocol
{
public:
    Server(const McpOptions& options, std::istream& in, std::ostream& out, std::ostream& err)
        : Protocol(description())
        , m_options(options)
        , m_in(in)
        , m_out(out)
        , m_err(err)
    {
    }

    int run()
    {
        std::thread reader([this] { read(); });
        // The applications, one after the other, on this thread.
        std::unique_lock lock(m_mutex);

        for (;;) {
            m_changed.wait(lock, [this] { return m_launch.has_value() || m_finished; });

            if (!m_launch) {
                break;
            }

            const DriveOptions options = *std::exchange(m_launch, std::nullopt);
            auto application = std::make_shared<DrivenApplication>(options, [this](const DriveResponse& response) {
                const std::lock_guard started(m_mutex);
                m_started = response;
                m_changed.notify_all();
            });
            m_application = application;
            m_running = true;
            lock.unlock();
            application->run();
            lock.lock();
            m_application.reset();
            m_running = false;

            if (!m_started) {
                m_started = DriveResponse{.ok = false, .code = "U0008", .message = "the application did not start"};
            }

            m_changed.notify_all();
        }

        lock.unlock();
        reader.join();
        return driver::EXIT_OK;
    }

private:
    void read()
    {
        std::string line;

        while (std::getline(m_in, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            if (line.find_first_not_of(" \t") == std::string::npos) {
                continue;
            }

            std::optional<json::Value> answer;

            try {
                answer = handle(json::parse(line));
            } catch (const json::ParseError& error) {
                answer = mcp::notJson(error.what());
            }

            if (answer) {
                send(*answer);
            }
        }

        // The client went away: the application ends, then the server.
        std::shared_ptr<DrivenApplication> application;
        {
            const std::lock_guard lock(m_mutex);
            m_finished = true;
            application = m_application;
        }

        if (application) {
            application->close();
        }

        m_changed.notify_all();
    }

    void send(const json::Value& message)
    {
        const std::lock_guard lock(m_outputMutex);
        m_out << message.dump() << "\n";
        m_out.flush();
    }

    std::optional<Result> request(const std::string& method,
                                  const json::Value& /*id*/,
                                  const json::Value& parameters) override
    {
        if (method == "tools/list") {
            return Result{json::Value::makeObject({{"tools", toolList()}})};
        }

        if (method == "tools/call") {
            const auto [name, arguments] = toolCall(parameters);
            const auto& list = tools();

            if (std::none_of(list.begin(), list.end(), [&](const Tool& known) { return known.name == name; })) {
                throw unknownTool(name);
            }

            return Result{toolResult(call(name, arguments)), false};
        }

        return std::nullopt;
    }

    DriveResponse call(const std::string& tool, const json::Value& arguments)
    {
        if (tool == "launch") {
            DriveOptions options = m_options.drive;

            if (const json::Value* program = arguments.find("program"); program != nullptr && program->isString()) {
                options.program = program->asString();
                options.arguments.clear();
            }

            if (const json::Value* watch = arguments.find("watch"); watch != nullptr && watch->isBool()) {
                options.watch = watch->asBool();
            }

            if (const json::Value* list = arguments.find("arguments"); list != nullptr && list->isArray()) {
                options.arguments.clear();

                for (const json::Value& argument : list->asArray()) {
                    options.arguments.push_back(argument.isString() ? argument.asString() : argument.dump());
                }
            }

            return launch(options);
        }

        std::shared_ptr<DrivenApplication> application;
        {
            const std::lock_guard lock(m_mutex);
            application = m_application;
        }

        if (!application) {
            if (tool == "close") {
                return DriveResponse{.message = "no application runs"};
            }

            if (m_launched || m_options.drive.program.empty()) {
                return DriveResponse{
                    .ok = false, .code = "U0008", .message = "no application runs: `launch` starts one"};
            }

            DriveResponse started = launch(m_options.drive);

            if (!started.ok) {
                return started;
            }

            const std::lock_guard lock(m_mutex);
            application = m_application;

            if (!application) {
                return started;
            }
        }

        json::Value request = arguments.isObject() ? arguments : json::Value::makeObject();
        std::string command = tool == "close" ? "quit" : tool;
        std::replace(command.begin(), command.end(), '_', '-');
        request.set("command", command);
        std::string error;
        const auto parsed = parseDriveJson(request, error);
        std::promise<DriveResponse> answer;
        auto future = answer.get_future();
        application->submit(parsed, error, [&answer](const DriveResponse& response) { answer.set_value(response); });
        DriveResponse response = future.get();

        if (response.exitCode) {
            // The next tool finds no application.
            std::unique_lock lock(m_mutex);
            m_changed.wait(lock, [&] { return m_application != application; });
        }

        return response;
    }

    // Ends the application that runs, starts another one and waits for its start.
    DriveResponse launch(const DriveOptions& options)
    {
        std::error_code ignored;

        if (options.program.empty()) {
            return DriveResponse{.ok = false, .code = "U0007", .message = "launch needs a program"};
        }

        if (!std::filesystem::is_regular_file(driver::pathFromUtf8(options.program), ignored)) {
            return DriveResponse{
                .ok = false, .code = "U0007", .message = "cannot read '" + options.program + "': no such file"};
        }

        std::unique_lock lock(m_mutex);

        if (m_application) {
            m_application->close();
            m_changed.wait(lock, [this] { return !m_running; });
        }

        if (m_finished) {
            return DriveResponse{.ok = false, .code = "U0008", .message = "the server is ending"};
        }

        m_launched = true;
        m_started.reset();
        m_launch = options;
        m_changed.notify_all();
        m_changed.wait(lock, [this] { return m_started.has_value(); });
        DriveResponse started = *m_started;

        if (!started.ok) {
            // The diagnostics, for the assistant to read.
            std::string diagnostics;

            for (const std::string& line : started.lines) {
                diagnostics += line + "\n";
            }

            if (!diagnostics.empty()) {
                started.message += "\n" + diagnostics;
            }

            started.lines.clear();
        }

        return started;
    }

    const McpOptions& m_options;
    std::istream& m_in;
    std::ostream& m_out;
    [[maybe_unused]] std::ostream& m_err;
    std::mutex m_outputMutex;

    // Shared by the reader and the main thread.
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::optional<DriveOptions> m_launch;
    std::optional<DriveResponse> m_started;
    std::shared_ptr<DrivenApplication> m_application;
    bool m_running = false;
    bool m_finished = false;
    bool m_launched = false;
};

} // namespace

McpCommandLine parseMcpArguments(std::span<const char* const> arguments)
{
    // The options of drive that make sense for the applications of the server.
    McpCommandLine result;

    for (const char* argument : arguments) {
        const std::string_view text(argument);

        if (text == "--json" || text.starts_with("--script") || text.starts_with("--to-test")) {
            result.error = "unknown option " + std::string(text);
            return result;
        }
    }

    // U31: the files of the programs are watched, unless `--no-watch`.
    bool watch = true;
    std::vector<const char*> rest;

    for (const char* argument : arguments) {
        if (std::string_view(argument) == "--no-watch") {
            watch = false;
        }
        else {
            rest.push_back(argument);
        }
    }

    auto parsed = parseDriveArguments(rest);
    result.options.help = parsed.options.help;
    result.options.drive = std::move(parsed.options);
    result.options.drive.watch = watch;

    if (!parsed.error.empty() && parsed.error != "drive needs a program") {
        result.error = std::move(parsed.error);
    }

    return result;
}

std::string mcpUsage(const std::string& program)
{
    return "Usage: " + program +
           " mcp [options] [app.iki | app.ikb] [-- arguments...]\n"
           "\n"
           "A server of the Model Context Protocol on stdin and stdout: an assistant drives the applications with its\n"
           "tools (launch, tree, find, get, click, double_click, hover, press, release, drag, scroll, focus, type, key,\n"
           "settle, advance, wait, screenshot, check, resize, appearance, windows, log, reload, close), the commands of `" +
           program +
           " drive`.\nThe program given is the one `launch` starts by default, and the first tool starts it. The files of\n"
           "the applications are watched: a change is applied before the next tool, which tells it.\n"
           "\n"
           "    claude mcp add ikizama-gui -- " +
           program +
           " mcp\n"
           "\n"
           "Options:\n"
           "  --window               shows the windows on the screen while they are driven\n"
           "  --scale <s>            the scale of the windows (2: twice the pixels of the logical size)\n"
           "  --no-gpu               no screenshots\n"
           "  --no-watch             the changes of the files are applied only by the tool reload\n"
           "  --timeout <seconds>    how long a tool may take, in real time (default 60)\n"
           "  --lib-path <dir>       look for the compiled libraries (.ikl) in <dir> (repeatable)\n"
           "  -h, --help             print this help and exit\n"
           "\n" +
           driver::PERMISSION_OPTIONS_USAGE;
}

int runMcp(const McpOptions& options, std::istream& in, std::ostream& out, std::ostream& err)
{
    Server server(options, in, out, err);
    return server.run();
}

} // namespace ikizama::gui::apptest
