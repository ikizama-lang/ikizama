#include "testing/drivesession.h"

#include "items/item.h"
#include "items/popup.h"
#include "items/scene.h"
#include "items/treedump.h"
#include "render/imagefile.h"
#include "testing/annotate.h"
#include "testing/layoutcheck.h"
#include "testing/selector.h"
#include "testing/treechanges.h"
#include "window/vmthread.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace ikizama::gui::apptest {

namespace {

namespace json = core::common::json;

constexpr double DefaultWait = 5;

std::vector<std::string> splitLines(std::string_view text)
{
    std::vector<std::string> lines;
    std::size_t start = 0;

    while (start < text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        lines.emplace_back(text.substr(start, end - start));
        start = end + 1;
    }

    return lines;
}

std::string codeOf(const DriveError& error)
{
    switch (error.kind()) {
        case DriveError::Kind::Failure:
            return "U0006";
        case DriveError::Kind::Usage:
            return "U0007";
        case DriveError::Kind::Application:
            return error.code().empty() ? "U0008" : error.code();
        case DriveError::Kind::Stopped:
            break;
    }

    return "U0008";
}

// The command changes the application: its answer tells what changed.
bool acts(const std::string& command)
{
    constexpr std::string_view Acting[] = {"reload",
                                           "click",
                                           "double-click",
                                           "press",
                                           "release",
                                           "hover",
                                           "drag",
                                           "scroll",
                                           "drop",
                                           "focus",
                                           "act",
                                           "type",
                                           "compose",
                                           "key",
                                           "settle",
                                           "advance",
                                           "wait",
                                           "resize",
                                           "answer-dialog",
                                           "close-window",
                                           "appearance",
                                           "tray-choose",
                                           "notification-click",
                                           "notification-dismiss"};
    return std::find(std::begin(Acting), std::end(Acting), command) != std::end(Acting);
}

bool takesInput(const Item& item)
{
    if (dynamic_cast<const PopupContent*>(&item) != nullptr ||
        (item.scene() != nullptr && item.scene()->isBlocked(item))) {
        return false;
    }

    for (const Item* current = &item; current != nullptr; current = current->parent()) {
        if (current->isInputTransparent()) {
            return false;
        }
    }

    return item.acceptedButtons() != buttons::None || item.acceptsWheel() || item.focusPolicy() != FocusPolicy::None;
}

// The items of the window that take the mouse or the keys and are shown, in the order of the tree.
void interactiveItems(const Item& item, std::vector<const Item*>& items)
{
    if (!item.isEffectivelyVisible()) {
        return;
    }

    if (takesInput(item) && item.isEffectivelyEnabled() && !visibleRect(item).empty()) {
        items.push_back(&item);
    }

    for (const auto& child : item.children()) {
        interactiveItems(*child, items);
    }
}

json::Value rectJson(const Rect& rect)
{
    return json::Value::makeArray({double(rect.x), double(rect.y), double(rect.width), double(rect.height)});
}

json::Value itemJson(const Item& item)
{
    const Rect rect = item.mapRectToScene(item.boundingRect());
    json::Value value = json::Value::makeObject({});
    value.set("reference", std::int64_t(item.reference()));
    value.set("type", item.shownType());

    if (!item.name().empty()) {
        value.set("name", item.name());
    }

    if (const std::string text = textOf(item); !text.empty()) {
        value.set("text", text);
    }

    value.set("rect",
              json::Value::makeArray({double(rect.x), double(rect.y), double(rect.width), double(rect.height)}));
    json::Value states = json::Value::makeArray({});

    for (const std::string& state : statesOf(item)) {
        states.push(state);
    }

    value.set("states", std::move(states));
    value.set("line", describeItem(item));
    return value;
}

// The part of the image of the window that shows the item (as AppDriver::capture() cuts it).
Image crop(const Image& image, const Rect& shown, float scale)
{
    const int left = std::clamp(int(std::floor(shown.x * scale)), 0, image.width);
    const int top = std::clamp(int(std::floor(shown.y * scale)), 0, image.height);
    const int right = std::clamp(int(std::ceil(shown.right() * scale)), left, image.width);
    const int bottom = std::clamp(int(std::ceil(shown.bottom() * scale)), top, image.height);
    Image part{right - left, bottom - top, {}};
    part.pixels.reserve(std::size_t(part.width) * std::size_t(part.height) * 4);

    for (int y = top; y < bottom; ++y) {
        part.pixels.insert(part.pixels.end(), image.at(left, y), image.at(left, y) + std::size_t(part.width) * 4);
    }

    return part;
}

} // namespace

std::string formatDriveText(const DriveResponse& response)
{
    std::string text;
    const auto add = [&text](std::string_view line) {
        // An empty line ends the answer: one inside it gets a space.
        text += line.empty() ? std::string_view(" ") : line;
        text += '\n';
    };
    std::vector<std::string> message = splitLines(response.message);
    std::string first = response.ok ? "ok" : "error[" + response.code + "]";

    if (!message.empty()) {
        first += ": " + message.front();
    }

    add(first);

    for (std::size_t index = 1; index < message.size(); ++index) {
        add(message[index]);
    }

    for (const std::string& entry : response.reload) {
        for (const std::string& line : splitLines(entry)) {
            add(line);
        }
    }

    for (const std::string& line : response.lines) {
        add(line);
    }

    for (const std::string& change : response.changes) {
        add(change);
    }

    for (const std::string& line : splitLines(response.output)) {
        add("| " + line);
    }

    for (const std::string& entry : response.messages) {
        for (const std::string& line : splitLines(entry)) {
            add(line);
        }
    }

    if (response.exitCode) {
        add("the application ended with the exit code " + std::to_string(*response.exitCode));
    }

    return text + "\n";
}

json::Value formatDriveJson(const DriveResponse& response, const json::Value& id)
{
    json::Value value = json::Value::makeObject({});

    if (!id.isNull()) {
        value.set("id", id);
    }

    value.set("ok", response.ok);

    if (!response.ok) {
        value.set("error", json::Value::makeObject({{"code", response.code}, {"message", response.message}}));
    }
    else if (!response.message.empty()) {
        value.set("message", response.message);
    }

    if (!response.result.isNull()) {
        value.set("result", response.result);
    }

    if (!response.changes.empty()) {
        json::Value changes = json::Value::makeArray({});

        for (const std::string& change : response.changes) {
            changes.push(change);
        }

        value.set("changes", std::move(changes));
    }

    if (!response.output.empty()) {
        value.set("output", response.output);
    }

    if (!response.reload.empty()) {
        json::Value reload = json::Value::makeArray({});

        for (const std::string& line : response.reload) {
            reload.push(line);
        }

        value.set("reload", std::move(reload));
    }

    if (!response.messages.empty()) {
        json::Value messages = json::Value::makeArray({});

        for (const std::string& message : response.messages) {
            messages.push(message);
        }

        value.set("messages", std::move(messages));
    }

    if (response.exitCode) {
        value.set("exitCode", *response.exitCode);
    }

    return value;
}

DriveSession::DriveSession(VmThread& thread) : m_thread(thread), m_driver(thread)
{
}

void DriveSession::output(std::string_view text)
{
    m_output += text;
}

std::string DriveSession::takeOutput()
{
    return std::exchange(m_output, {});
}

void DriveSession::message(LogLevel level, std::string_view text)
{
    if (level == LogLevel::Info) {
        return;
    }

    std::string entry = (level == LogLevel::Warning ? "warning: " : "error: ") + std::string(text);

    while (!entry.empty() && entry.back() == '\n') {
        entry.pop_back();
    }

    const std::lock_guard lock(m_messagesMutex);
    m_messages.push_back(std::move(entry));
}

void DriveSession::finish(DriveResponse& response)
{
    response.output = takeOutput();
    {
        const std::lock_guard lock(m_messagesMutex);
        response.messages = std::exchange(m_messages, {});
    }

    for (const std::string& line : splitLines(response.output)) {
        m_log += "| " + line + "\n";
    }

    for (const std::string& message : response.messages) {
        m_log += message + "\n";
    }

    if (!response.exitCode) {
        response.exitCode = m_driver.quitCode();
    }
}

DriveResponse DriveSession::start()
{
    DriveResponse response;

    try {
        m_driver.start();
        const auto windows = m_driver.windows();
        response.message = windows.empty()
                               ? "no window is open"
                               : std::to_string(windows.size()) + (windows.size() == 1 ? " window" : " windows");
        json::Value list = json::Value::makeArray({});

        for (const SearchedWindow& window : windows) {
            const Size size = window.scene->size();
            response.lines.push_back(windowHeading(window) + " " + formatNumber(size.width) + "x" +
                                     formatNumber(size.height) + (window.modal ? " modal" : ""));
            list.push(json::Value::makeObject(
                {{"title", window.title}, {"width", double(size.width)}, {"height", double(size.height)}}));
        }

        response.result = json::Value::makeObject({{"windows", list}});
    } catch (const DriveError& error) {
        response.ok = false;
        response.code = codeOf(error);
        response.message = error.what();
    }

    finish(response);
    return response;
}

DriveResponse DriveSession::execute(const DriveRequest& request)
{
    DriveResponse response;

    if (request.command.empty()) {
        return response;
    }

    std::optional<TreeState> before;

    if (acts(request.command)) {
        m_driver.updateLayout();
        before = TreeState::capture(m_driver.windows());
    }

    try {
        run(request, response);
    } catch (const DriveError& error) {
        response.ok = false;
        response.code = codeOf(error);
        response.message = error.what();

        if (error.kind() == DriveError::Kind::Stopped) {
            response.exitCode = m_driver.quitCode().value_or(0);
        }
    }

    if (before && !std::exchange(m_rebuilt, false)) {
        m_driver.updateLayout();
        response.changes = TreeState::capture(m_driver.windows()).changesSince(*before);
    }

    finish(response);
    return response;
}

WindowId DriveSession::windowNamed(const std::string& title)
{
    const auto windows = m_driver.windows();

    if (windows.empty()) {
        throw DriveError(DriveError::Kind::Failure, "no window is open");
    }

    if (title.empty()) {
        return windows.front().id;
    }

    std::string titles;

    for (const SearchedWindow& window : windows) {
        if (window.popup) {
            continue;
        }

        if (window.title == title) {
            return window.id;
        }

        titles += " \"" + window.title + "\"";
    }

    throw DriveError(DriveError::Kind::Failure,
                     "no window is titled \"" + title + "\": the windows open are:" + titles);
}

void DriveSession::run(const DriveRequest& request, DriveResponse& response)
{
    const std::string& command = request.command;
    PointerOptions pointer;

    if (!request.button.empty()) {
        constexpr std::pair<std::string_view, MouseButtons> Buttons[] = {{"left", buttons::Left},
                                                                         {"right", buttons::Right},
                                                                         {"middle", buttons::Middle},
                                                                         {"back", buttons::Back},
                                                                         {"forward", buttons::Forward}};
        for (const auto& [name, button] : Buttons) {
            if (name == request.button) {
                pointer.button = button;
            }
        }
    }

    if (!request.modifiers.empty()) {
        pointer.modifiers = parseModifiers(request.modifiers).value_or(modifiers::None);
    }

    pointer.at = request.at;

    if (command == "tree") {
        tree(request, response);
    }
    else if (command == "reload") {
        if (!m_reload) {
            throw DriveError(DriveError::Kind::Usage, "only a program run from its sources can be reloaded");
        }

        const ReloadReport report = m_reload();
        m_driver.settle();

        if (report.kind == ReloadReport::Kind::Failed) {
            throw DriveError(
                DriveError::Kind::Application, "the program does not run with the changes:\n" + report.errors, "U0017");
        }

        response.message = report.summary();

        if (report.kind == ReloadReport::Kind::Rebuilt) {
            // Every item is another one: their changes would be all of them.
            m_rebuilt = true;
            response.lines.push_back("the items are new: `tree` shows them");
        }
    }
    else if (command == "windows") {
        json::Value list = json::Value::makeArray({});

        for (const SearchedWindow& window : m_driver.windows()) {
            const Size size = window.scene->size();
            std::string progress;

            // U27: what its icon in the taskbar shows.
            if (const WindowState* state = m_thread.window(window.id);
                state != nullptr && state->progress != TaskbarProgress::None) {
                static constexpr const char* States[] = {"", "indeterminate", "", "paused", "error"};
                progress = " progress=" + formatNumber(std::round(state->progressValue * 100)) + "%";

                if (*States[std::size_t(state->progress)] != '\0') {
                    progress += std::string(" ") + States[std::size_t(state->progress)];
                }
            }

            response.lines.push_back(windowHeading(window) + " " + formatNumber(size.width) + "x" +
                                     formatNumber(size.height) + (window.modal ? " modal" : "") + progress);
            list.push(json::Value::makeObject(
                {{"title", window.title}, {"width", double(size.width)}, {"height", double(size.height)}}));
        }

        if (response.lines.empty()) {
            response.message = "no window is open";
        }

        response.result = std::move(list);
    }
    else if (command == "find") {
        std::string error;
        const auto selector = Selector::parse(request.selector, error);
        m_driver.updateLayout();
        const auto windows = m_driver.windows();
        const auto found = selector->find(windows);
        json::Value list = json::Value::makeArray({});

        for (const Found& match : found) {
            response.lines.push_back(describeItem(*match.item));
            list.push(itemJson(*match.item));
        }

        response.message = found.empty() ? "nothing matches: " + selector->explainNothing(windows)
                                         : std::to_string(found.size()) + (found.size() == 1 ? " item" : " items");
        response.result = std::move(list);
    }
    else if (command == "get") {
        get(request, response);
    }
    else if (command == "source") {
        const Found found = m_driver.find(request.selector);
        const auto* attachment = found.item->attachment();
        const auto sources = attachment != nullptr ? attachment->sources() : std::vector<std::string>{};
        json::Value list = json::Value::makeArray({});

        for (const std::string& source : sources) {
            response.lines.push_back(source);
            list.push(source);
        }

        if (sources.empty()) {
            response.message = "not written in a component";
        }

        response.result = std::move(list);
    }
    else if (command == "click") {
        m_driver.click(m_driver.find(request.selector), pointer);
    }
    else if (command == "double-click") {
        m_driver.doubleClick(m_driver.find(request.selector), pointer);
    }
    else if (command == "press") {
        m_driver.press(m_driver.find(request.selector), pointer);
    }
    else if (command == "release") {
        m_driver.release();
    }
    else if (command == "hover") {
        m_driver.move(m_driver.find(request.selector), pointer);
    }
    else if (command == "drag") {
        const Found target = m_driver.find(request.selector);

        if (request.distance) {
            m_driver.drag(target, *request.distance, pointer);
        }
        else {
            m_driver.drag(target, m_driver.find(request.to), pointer);
        }
    }
    else if (command == "scroll") {
        m_driver.scroll(m_driver.find(request.selector), *request.distance);
    }
    else if (command == "drop") {
        MimeData data;

        if (!request.answers.empty()) {
            data.setFiles(request.answers);
        }

        if (!request.text.empty()) {
            data.setText(request.text);
        }

        const DropAction action = m_driver.drop(m_driver.find(request.selector), std::move(data), pointer);
        response.message = action == DropAction::None ? "refused" : std::string("dropped: ") + dropActionName(action);
        response.result = std::string(dropActionName(action));
    }
    else if (command == "focus") {
        m_driver.focus(m_driver.find(request.selector));
    }
    else if (command == "act") {
        m_driver.act(m_driver.find(request.selector), *actionNamed(request.action), request.text);
    }
    else if (command == "type") {
        m_driver.typeText(request.text);
    }
    else if (command == "compose") {
        m_driver.compose(request.text);
    }
    else if (command == "clipboard") {
        if (!request.text.empty()) {
            m_driver.setClipboardText(request.text);
        }

        const std::string text = m_driver.clipboardText();
        response.message = text.empty() ? "empty" : quoteText(text);
        response.result = text;
    }
    else if (command == "key") {
        std::size_t start = 0;

        while (start < request.text.size()) {
            std::size_t end = request.text.find(' ', start);
            end = end == std::string::npos ? request.text.size() : end;

            if (const auto chord = parseKeyChord(request.text.substr(start, end - start))) {
                m_driver.pressKey(*chord);
            }

            start = end + 1;
        }
    }
    else if (command == "settle") {
        m_driver.settle(request.milliseconds ? *request.milliseconds / 1000 : AppDriver::DefaultLimit);
    }
    else if (command == "advance") {
        m_driver.advance(*request.milliseconds / 1000);
    }
    else if (command == "wait") {
        m_driver.waitFor(request.selector,
                         request.state.empty() ? "visible" : request.state,
                         request.milliseconds ? *request.milliseconds / 1000 : DefaultWait);
    }
    else if (command == "screenshot") {
        screenshot(request, response);
    }
    else if (command == "check") {
        check(request, response);
    }
    else if (command == "resize") {
        m_driver.resize(windowNamed(request.window), float(*request.width), float(*request.height));
    }
    else if (command == "dialogs") {
        response.lines = m_driver.dialogs();
        json::Value list = json::Value::makeArray({});

        for (const std::string& dialog : response.lines) {
            list.push(dialog);
        }

        if (response.lines.empty()) {
            response.message = "no dialog waits";
        }

        response.result = std::move(list);
    }
    else if (command == "answer-dialog") {
        const auto waiting = m_driver.dialogs();
        response.message = waiting.empty() ? "for the next dialog" : waiting.front();
        m_driver.answerDialog(request.answers);
    }
    else if (command == "close-window") {
        m_driver.closeWindow(windowNamed(request.window));
    }
    else if (command == "tray" || command == "notifications") {
        response.lines = command == "tray" ? m_driver.tray() : m_driver.notifications();

        if (command == "tray" && m_driver.badge() > 0) {
            response.lines.push_back("badge " + std::to_string(m_driver.badge()));
        }

        json::Value list = json::Value::makeArray({});

        for (const std::string& line : response.lines) {
            list.push(line);
        }

        if (response.lines.empty()) {
            response.message = command == "tray" ? "no tray icon" : "no notification is shown";
        }

        response.result = std::move(list);
    }
    else if (command == "tray-choose") {
        m_driver.chooseInTray(request.text, request.tray);
    }
    else if (command == "notification-click" || command == "notification-dismiss") {
        m_driver.answerNotification(request.text, request.action, command == "notification-dismiss");
    }
    else if (command == "appearance") {
        Appearance& appearance = m_thread.appearance();
        AppearanceOptions options = appearance.options();
        std::string error;

        if (readAppearance(request.text, options, error) && options != appearance.options()) {
            m_thread.graph().batch([&] { appearance.set(options); });
            m_driver.frame();
        }

        response.message = appearanceText(appearance.options());
        response.result = response.message;
    }
    else if (command == "frames") {
        if (!m_frames) {
            throw DriveError(DriveError::Kind::Usage, "the frames of this application are not recorded");
        }

        const FrameReport report = m_frames->take(true);

        for (const std::string& line : splitLines(framesText(report))) {
            if (response.message.empty()) {
                response.message = line;
            }
            else if (!line.empty()) {
                response.lines.push_back(line);
            }
        }

        response.result = json::parse(framesJson(report));
    }
    else if (command == "log") {
        response.lines = splitLines(m_log);

        if (response.lines.empty()) {
            response.message = "nothing yet";
        }

        response.result = m_log;
    }
    else if (command == "help") {
        for (const DriveCommandHelp& help : driveCommands()) {
            response.lines.push_back(std::string(help.usage));
            response.lines.push_back("    " + std::string(help.description));
        }
    }
    else if (command == "quit") {
        response.exitCode = m_driver.quitCode().value_or(0);
    }
}

void DriveSession::tree(const DriveRequest& request, DriveResponse& response)
{
    m_driver.updateLayout();
    // The heading before it, the title of its window, the root.
    std::vector<std::tuple<std::string, std::string, const Item*>> roots;

    if (!request.selector.empty()) {
        const Found found = m_driver.find(request.selector);
        roots.emplace_back(std::string(), std::string(), found.item.get());
    }
    else {
        const auto windows = m_driver.windows();

        for (const SearchedWindow& window : windows) {
            roots.emplace_back(
                windows.size() > 1 ? windowHeading(window) : std::string(), window.title, &window.scene->root());
        }

        if (windows.empty()) {
            response.message = "no window is open";
        }
    }

    TreeDumpOptions options;
    options.onlyVisible = request.visible;
    options.properties = request.properties;
    // U28: the accessibility tree, unless the items are asked.
    AccessibleTreeOptions accessibility;
    accessibility.onlyVisible = request.visible;
    accessibility.interactive = request.interactive;
    accessibility.actions = request.actions;
    const bool items = request.items || request.properties;
    std::string text;

    for (const auto& [heading, title, root] : roots) {
        if (!heading.empty()) {
            text += heading + "\n";
        }

        if (!items) {
            text += dumpAccessibilityTree(*root, title, accessibility);
        }
        else if (request.interactive) {
            std::vector<const Item*> found;
            interactiveItems(*root, found);

            for (const Item* item : found) {
                text += describeItem(*item, options) + "\n";
            }
        }
        else {
            text += dumpTree(*root, options);
        }
    }

    response.lines = splitLines(text);
    response.result = text;
}

void DriveSession::get(const DriveRequest& request, DriveResponse& response)
{
    const Found found = m_driver.find(request.selector);
    const Item& item = *found.item;
    TreeDumpOptions options;
    options.properties = true;
    options.maximumText = 10000;
    ItemDescription description;
    item.describe(description);
    const Rect rect = item.mapRectToScene(item.boundingRect());
    std::vector<std::pair<std::string, std::string>> values{
        {"type", item.shownType()},
        {"name", item.name()},
        {"text", textOf(item)},
        {"x", formatNumber(rect.x)},
        {"y", formatNumber(rect.y)},
        {"width", formatNumber(rect.width)},
        {"height", formatNumber(rect.height)},
        {"visible", item.isEffectivelyVisible() ? "true" : "false"},
        {"enabled", item.isEffectivelyEnabled() ? "true" : "false"},
    };
    std::string states;

    for (const std::string& state : statesOf(item)) {
        states += (states.empty() ? "" : " ") + state;
    }

    values.emplace_back("states", states);

    for (const auto& [name, value] : description.properties) {
        values.emplace_back(name, value);
    }

    if (request.property.empty()) {
        response.lines.push_back(describeItem(item, options));
        json::Value value = itemJson(item);
        json::Value properties = json::Value::makeObject({});

        for (const auto& [name, text] : description.properties) {
            properties.set(name, text);
        }

        value.set("properties", std::move(properties));
        response.result = std::move(value);
        return;
    }

    for (const auto& [name, value] : values) {
        if (name == request.property) {
            response.lines.push_back(value);
            response.result = value;
            return;
        }
    }

    std::string known;

    for (const auto& [name, value] : values) {
        known += (known.empty() ? "" : ", ") + name;
    }

    throw DriveError(DriveError::Kind::Failure,
                     "the item has no property `" + request.property + "` that is not its default: it has " + known +
                         " (" + describeItem(item) + ")");
}

void DriveSession::screenshot(const DriveRequest& request, DriveResponse& response)
{
    std::optional<Found> target;
    WindowId window = 0;

    if (!request.selector.empty()) {
        target = m_driver.find(request.selector);
        window = target->window;
    }
    else {
        window = windowNamed({});
    }

    auto [image, origin] = m_driver.shoot(window);

    if (image.empty()) {
        throw DriveError(DriveError::Kind::Failure,
                         "no screenshot: there is no GPU device (the tree tells the same without pixels)");
    }

    const WindowState* state = m_thread.window(window);
    const float scale = state != nullptr ? state->geometry.scale : 1.0f;

    if (request.annotate) {
        m_driver.updateLayout();
        std::vector<Annotation> annotations;

        // U24: with the popups over it.
        for (const WindowState& shown : m_thread.windows()) {
            Point offset;
            const WindowState* around = &shown;

            while (around != nullptr && around->id != window && around->isPopup()) {
                offset.x += around->area.x;
                offset.y += around->area.y;
                around = m_thread.window(around->parent);
            }

            if (around == nullptr || around->id != window) {
                continue;
            }

            std::vector<const Item*> items;
            interactiveItems(shown.scene->root(), items);

            for (const Item* item : items) {
                Rect rect = visibleRect(*item);
                rect.x += offset.x - origin.x;
                rect.y += offset.y - origin.y;
                annotations.push_back({rect, "@" + std::to_string(item->reference())});
            }
        }

        annotate(image, scale, annotations);
        response.lines.push_back(std::to_string(annotations.size()) + " items annotated");
    }

    if (target) {
        Rect shown = visibleRect(*target->item);

        if (shown.empty()) {
            throw DriveError(DriveError::Kind::Failure, "the item is not shown: " + describeItem(*target->item));
        }

        shown.x -= origin.x;
        shown.y -= origin.y;
        image = crop(image, shown, scale);
    }

    response.message = std::to_string(image.width) + "x" + std::to_string(image.height) + " pixels";

    if (request.file.empty()) {
        response.image = std::move(image);
        return;
    }

    std::string error;

    if (!writePng(image, request.file, error)) {
        throw DriveError(DriveError::Kind::Failure, "cannot write '" + request.file + "': " + error);
    }

    response.lines.insert(response.lines.begin(), request.file);
    response.result = request.file;
}

void DriveSession::check(const DriveRequest& request, DriveResponse& response)
{
    LayoutCheckOptions options;
    options.ignore = request.ignore;
    std::optional<Found> within;

    if (!request.selector.empty()) {
        within = m_driver.find(request.selector);
        options.within = within->item.get();
    }

    m_driver.updateLayout();
    const auto problems = checkLayout(m_driver.windows(), options);
    json::Value list = json::Value::makeArray({});

    for (const LayoutProblem& problem : problems) {
        response.lines.push_back(formatProblem(problem));
        list.push(json::Value::makeObject({{"kind", problem.kind},
                                           {"reference", std::int64_t(problem.item->reference())},
                                           {"rect", rectJson(problem.rect)},
                                           {"message", problem.message},
                                           {"line", describeItem(*problem.item)}}));
    }

    response.message = problems.empty()       ? "no problem"
                       : problems.size() == 1 ? "1 problem"
                                              : std::to_string(problems.size()) + " problems";
    response.result = std::move(list);
}

} // namespace ikizama::gui::apptest
