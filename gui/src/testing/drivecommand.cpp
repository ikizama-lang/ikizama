#include "testing/drivecommand.h"

#include "items/accessibility.h"
#include "items/treedump.h"
#include "testing/appdriver.h"
#include "testing/layoutcheck.h"
#include "testing/selector.h"
#include "window/appearance.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ikizama::gui::apptest {

namespace {

namespace json = core::common::json;

// A word of a line: its text as written (a part of a selector), or the text between its quotes.
struct Token
{
    std::size_t start = 0;
    std::size_t end = 0;
    std::string raw;
    // The token is one text in double quotes: its value.
    std::optional<std::string> quoted;
};

std::optional<std::string> unquote(std::string_view raw)
{
    if (raw.size() < 2 || raw.front() != '"' || raw.back() != '"') {
        return std::nullopt;
    }

    std::string result;

    for (std::size_t index = 1; index + 1 < raw.size(); ++index) {
        char c = raw[index];

        if (c == '"') {
            return std::nullopt;
        }

        if (c == '\\') {
            if (index + 2 >= raw.size()) {
                return std::nullopt;
            }

            c = raw[++index];
            c = c == 'n' ? '\n' : (c == 't' ? '\t' : c);
        }

        result += c;
    }

    return result;
}

// The words of a line, the spaces inside double quotes kept; error set for a text without its closing quote.
std::vector<Token> tokenize(std::string_view line, std::string& error)
{
    std::vector<Token> tokens;
    std::size_t index = 0;

    while (index < line.size()) {
        if (std::isspace(static_cast<unsigned char>(line[index])) != 0) {
            ++index;
            continue;
        }

        Token token;
        token.start = index;
        bool inQuotes = false;

        while (index < line.size() && (inQuotes || std::isspace(static_cast<unsigned char>(line[index])) == 0)) {
            if (line[index] == '\\' && inQuotes && index + 1 < line.size()) {
                index += 2;
                continue;
            }

            if (line[index] == '"') {
                inQuotes = !inQuotes;
            }

            ++index;
        }

        if (inQuotes) {
            error = "a text has no closing `\"`";
            return {};
        }

        token.end = index;
        token.raw = std::string(line.substr(token.start, token.end - token.start));
        token.quoted = unquote(token.raw);
        tokens.push_back(std::move(token));
    }

    return tokens;
}

std::optional<double> number(std::string_view text)
{
    if (text.empty()) {
        return std::nullopt;
    }

    const std::string copy(text);
    char* end = nullptr;
    const double value = std::strtod(copy.c_str(), &end);

    if (end != copy.c_str() + copy.size() || !std::isfinite(value)) {
        return std::nullopt;
    }

    return value;
}

// `4,4`.
std::optional<Point> pointOf(std::string_view text)
{
    const std::size_t comma = text.find(',');

    if (comma == std::string_view::npos) {
        return std::nullopt;
    }

    const auto x = number(text.substr(0, comma));
    const auto y = number(text.substr(comma + 1));

    if (!x || !y) {
        return std::nullopt;
    }

    return Point{float(*x), float(*y)};
}

bool isBareWord(const std::string& text)
{
    return !text.empty() && std::isalpha(static_cast<unsigned char>(text.front())) != 0 &&
           std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isalnum(c) != 0 || c == '.'; });
}

bool validSelector(std::string_view text)
{
    std::string ignored;
    return Selector::parse(text, ignored).has_value();
}

std::string formatReal(double value)
{
    if (std::abs(value - std::round(value)) < 1e-9) {
        char text[32];
        std::snprintf(text, sizeof text, "%.1f", std::round(value) == 0 ? 0.0 : std::round(value));
        return text;
    }

    return formatNumber(float(value));
}

std::string formatMilliseconds(double value)
{
    return std::to_string(std::llround(value));
}

std::string buttonEnum(const std::string& button)
{
    std::string name = button;

    if (!name.empty()) {
        name.front() = char(std::toupper(static_cast<unsigned char>(name.front())));
    }

    return "ui::MouseButton::" + name;
}

// What a command needs, checked for both forms.
bool validate(DriveRequest& request, std::string& error)
{
    const auto& commands = driveCommands();
    const auto known = std::find_if(
        commands.begin(), commands.end(), [&](const DriveCommandHelp& help) { return help.name == request.command; });
    if (known == commands.end()) {
        error = "unknown command `" + request.command + "` (`help` lists them)";
        return false;
    }

    const auto needs = [&](bool condition, const std::string& what) {
        if (!condition) {
            error = request.command + " needs " + what + ": " + std::string(known->usage);
        }

        return condition;
    };
    const std::string& command = request.command;
    const bool selects = command == "find" || command == "get" || command == "source" || command == "click" ||
                         command == "double-click" || command == "hover" || command == "press" || command == "focus" ||
                         command == "drag" || command == "scroll" || command == "wait" || command == "drop" ||
                         command == "act";
    if (selects && !needs(!request.selector.empty(), "a selector")) {
        return false;
    }

    if (!request.selector.empty()) {
        std::string selectorError;

        if (!Selector::parse(request.selector, selectorError)) {
            error = selectorError;
            return false;
        }
    }

    if (command == "act" && !actionNamed(request.action)) {
        error = "act needs an action: " + std::string(known->usage);
        return false;
    }

    if (!request.to.empty() && !Selector::parse(request.to, error)) {
        return false;
    }

    if (command == "drag" && !needs(request.distance || !request.to.empty(), "a distance or `to` an item")) {
        return false;
    }

    if (command == "scroll" && !needs(request.distance.has_value(), "a distance")) {
        return false;
    }

    if (command == "drop" && !needs(!request.answers.empty() || !request.text.empty(), "files or a text")) {
        return false;
    }

    if (command == "answer-dialog" &&
        !needs(!request.answers.empty() || request.text == "cancel", "the paths, the button or `cancel`")) {
        return false;
    }

    if (command == "tray-choose" && !needs(!request.text.empty(), "an entry of the menu")) {
        return false;
    }

    if ((command == "notification-click" || command == "notification-dismiss") &&
        !needs(!request.text.empty(), "the title of a notification")) {
        return false;
    }

    if (command == "type" && !needs(!request.text.empty(), "a text")) {
        return false;
    }

    if (command == "key") {
        if (!needs(!request.text.empty(), "a key")) {
            return false;
        }

        std::size_t start = 0;

        while (start < request.text.size()) {
            std::size_t end = request.text.find(' ', start);
            end = end == std::string::npos ? request.text.size() : end;
            const std::string chord = request.text.substr(start, end - start);

            if (!chord.empty() && !parseKeyChord(chord)) {
                error = "`" + chord +
                        "` is not a key: a character or a name of `ui::Key` (`Return`, `Tab`, `F5`), after `Ctrl+`, "
                        "`Shift+`, `Alt+`, `Meta+`";
                return false;
            }

            start = end + 1;
        }
    }

    if (command == "appearance") {
        AppearanceOptions ignored;

        if (!readAppearance(request.text, ignored, error)) {
            return false;
        }
    }

    if (command == "advance" && !needs(request.milliseconds.has_value(), "the milliseconds")) {
        return false;
    }

    if (request.milliseconds && *request.milliseconds < 0) {
        error = "a time is 0 or more milliseconds";
        return false;
    }

    if (command == "resize") {
        if (!needs(request.width && request.height, "a width and a height")) {
            return false;
        }

        if (*request.width < 1 || *request.height < 1) {
            error = "a window is at least 1x1";
            return false;
        }
    }

    if (!request.button.empty()) {
        constexpr std::string_view Buttons[] = {"left", "right", "middle", "back", "forward"};

        if (std::find(std::begin(Buttons), std::end(Buttons), request.button) == std::end(Buttons)) {
            error = "the button is left, right, middle, back or forward, not `" + request.button + "`";
            return false;
        }
    }

    if (!request.modifiers.empty() && !parseModifiers(request.modifiers)) {
        error = "the modifiers are `Ctrl`, `Shift`, `Alt` and `Meta` joined by `+`, not `" + request.modifiers + "`";
        return false;
    }

    if (command == "screenshot" && !request.file.empty() && !request.file.ends_with(".png")) {
        error = "a screenshot is a .png file";
        return false;
    }

    return true;
}

} // namespace

const std::vector<DriveCommandHelp>& driveCommands()
{
    static const std::vector<DriveCommandHelp> commands{
        {"tree",
         "tree [--items] [--visible] [--interactive] [--properties] [--actions] [<selector>]",
         "the accessibility tree of the windows (what a screen reader is told: roles, names, states), or of an item; "
         "--items the tree of every item; only the shown ones, only those that are used, the properties that are not "
         "their default (of the items), the actions of the nodes"},
        {"windows", "windows", "the windows open: their titles and sizes"},
        {"find", "find <selector>", "the items the selector matches"},
        {"get", "get <selector> [<property>]", "the line of the item with all its properties, or one of them"},
        {"source",
         "source <selector>",
         "where the item is written in the components: file, line, column and the path of the object"},
        {"click", "click <selector> [--button <b>] [--modifiers <m>] [--at <x>,<y>]", "clicks the item"},
        {"double-click", "double-click <selector> [--button <b>] [--modifiers <m>] [--at <x>,<y>]", "double-clicks it"},
        {"press", "press <selector> [--button <b>] [--modifiers <m>] [--at <x>,<y>]", "presses a button over it"},
        {"release", "release", "releases the button pressed"},
        {"hover", "hover <selector> [--at <x>,<y>]", "moves the mouse over the item"},
        {"drag",
         "drag <selector> <dx> <dy> | drag <selector> to <selector>",
         "drags the item by a distance, or onto another"},
        {"scroll", "scroll <selector> <dx> <dy>", "the wheel over the item: its content moves by the distance"},
        {"drop",
         "drop <selector> [--file <path>]... [--text \"<text>\"] [--at <x>,<y>]",
         "drags files or a text of another application onto the item and releases them there"},
        {"focus", "focus <selector>", "gives the item the keyboard focus"},
        {"act",
         "act <selector> <action> [--text \"value\"]",
         "what a screen reader asks of the node of the item: click, focus, increment, decrement, expand, collapse, "
         "set-value (--text), replace-selection (--text), scroll-into-view, scroll-up, scroll-down, scroll-left, "
         "scroll-right, show-context-menu"},
        {"type", "type \"<text>\"", "types the text into the item with the focus"},
        {"key", "key <key>...", "presses keys, as `Return`, `Ctrl+S`, `Shift+Tab`"},
        {"compose",
         "compose \"<text>\"",
         "what an input method shows before its text is typed (`type`), in the item with the focus; `\"\"`: nothing more"},
        {"clipboard", "clipboard [\"<text>\"]", "the text of the clipboard, or a new one for `key Ctrl+V`"},
        {"settle", "settle [<ms>]", "lets the application finish what it does (at most 5000 ms of virtual time)"},
        {"advance", "advance <ms>", "lets the time pass (virtual: at once)"},
        {"wait",
         "wait <selector> [--state <state>|gone] [--timeout <ms>]",
         "lets the time pass until the item is there"},
        {"screenshot",
         "screenshot <file.png> [--annotate] [<selector>]",
         "the pixels of the first window, or of the item; "
         "--annotate draws the references of the items that take the mouse"},
        {"check",
         "check [<selector>] [--ignore <kinds>]",
         "the problems of the layout: cut, elided, overlap, covered, "
         "outside, empty, small, tab"},
        {"resize", "resize <width> <height> [--window <title>]", "gives a window a new size"},
        {"appearance",
         "appearance [system|light|dark] [compact|normal|touch] [<color>|default-accent] "
         "[high-contrast|normal-contrast]",
         "how the application looks (`ui::appearance()`): what is named changes, the answer tells it all"},
        {"dialogs", "dialogs", "the dialogs of the system that wait for an answer"},
        {"answer-dialog",
         "answer-dialog <path>... | \"<button>\" | cancel",
         "what the user chooses in the dialog of the system that waits, or in the next one"},
        {"close-window", "close-window [<title>]", "asks to close a window, as its button does"},
        {"tray", "tray", "the tray icons of the application with their menus, and the badge"},
        {"tray-choose",
         "tray-choose \"<entry>\" [--tray \"<tool tip>\"]",
         "what the user chooses in the menu of a tray icon: an entry, or its path (`More > Settings`)"},
        {"notifications", "notifications", "the notifications shown and not answered yet"},
        {"notification-click",
         "notification-click \"<title>\" [--action \"<button>\"]",
         "the user clicks the notification, or one of its buttons"},
        {"notification-dismiss", "notification-dismiss \"<title>\"", "the user dismisses the notification"},
        {"reload",
         "reload",
         "applies the changes of the files of the program now (U31: `drive --watch` does it before each command); "
         "when none changed, makes the application again with what the user did"},
        {"frames",
         "frames",
         "the frames drawn since the last `frames` (or the start), and why the slow ones were slow: the handlers, the "
         "bindings, the elements with their time"},
        {"log", "log", "what the application printed and its messages, since it started"},
        {"help", "help", "this list"},
        {"quit", "quit", "ends the application and the session"},
    };
    return commands;
}

std::string quoteText(std::string_view text)
{
    std::string result = "\"";

    for (const char c : text) {
        switch (c) {
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\t':
                result += "\\t";
                break;
            default:
                result += c;
        }
    }

    return result + "\"";
}

std::optional<DriveRequest> parseDriveLine(std::string_view line, std::string& error)
{
    DriveRequest request;
    request.line = std::string(line);
    std::size_t first = line.find_first_not_of(" \t\r");

    if (first == std::string_view::npos || line[first] == '#') {
        return request;
    }

    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
        line.remove_suffix(1);
    }

    auto tokens = tokenize(line, error);

    if (tokens.empty()) {
        return std::nullopt;
    }

    request.command = tokens.front().raw;

    if (request.command == "type" || request.command == "compose" || request.command == "clipboard") {
        // The rest of the line: a text in quotes, or as it is.
        const std::string_view rest = line.substr(tokens.front().end);
        const std::size_t start = rest.find_first_not_of(" \t");

        if (start != std::string_view::npos) {
            const std::string_view text = rest.substr(start);

            if (text.front() == '"') {
                const auto value = unquote(text);

                if (!value) {
                    error = "the text of `" + request.command +
                            "` is one text in double quotes, or the rest of the line without them";
                    return std::nullopt;
                }

                request.text = *value;
            }
            else {
                request.text = std::string(text);
            }
        }

        if (!validate(request, error)) {
            return std::nullopt;
        }

        return request;
    }

    // The options, wherever they are; the other words in order.
    std::vector<Token> words;

    for (std::size_t index = 1; index < tokens.size(); ++index) {
        const Token& token = tokens[index];

        if (!token.raw.starts_with("--")) {
            words.push_back(token);
            continue;
        }

        const std::string option = token.raw.substr(2);

        if (option == "visible" || option == "interactive" || option == "properties" || option == "annotate" ||
            option == "items" || option == "actions") {
            (option == "visible"       ? request.visible
             : option == "interactive" ? request.interactive
             : option == "properties"  ? request.properties
             : option == "items"       ? request.items
             : option == "actions"     ? request.actions
                                       : request.annotate) = true;
            continue;
        }

        constexpr std::string_view WithValue[] = {
            "button", "modifiers", "at", "state", "timeout", "ignore", "window", "file", "text", "tray", "action"};
        if (std::find(std::begin(WithValue), std::end(WithValue), option) == std::end(WithValue)) {
            error = "unknown option " + token.raw;
            return std::nullopt;
        }

        if (index + 1 >= tokens.size()) {
            error = token.raw + " needs a value";
            return std::nullopt;
        }

        const Token& value = tokens[++index];
        const std::string text = value.quoted.value_or(value.raw);

        if (option == "button") {
            request.button = text;
        }
        else if (option == "modifiers") {
            request.modifiers = text;
        }
        else if (option == "at") {
            request.at = pointOf(text);

            if (!request.at) {
                error = "--at needs a point of the item, as in `--at 4,4`";
                return std::nullopt;
            }
        }
        else if (option == "state") {
            request.state = text;
        }
        else if (option == "timeout") {
            request.milliseconds = number(text);

            if (!request.milliseconds) {
                error = "--timeout needs milliseconds";
                return std::nullopt;
            }
        }
        else if (option == "file") {
            request.answers.push_back(text);
        }
        else if (option == "text") {
            request.text = text;
        }
        else if (option == "tray") {
            request.tray = text;
        }
        else if (option == "action") {
            request.action = text;
        }
        else if (option == "ignore") {
            request.ignore = parseProblemKinds(text, error);

            if (!error.empty()) {
                return std::nullopt;
            }
        }
        else {
            request.window = text;
        }
    }

    // The words from `from` to `to` (excluded) as they are written.
    const auto span = [&](std::size_t from, std::size_t to) {
        if (from >= to) {
            return std::string();
        }

        return std::string(line.substr(words[from].start, words[to - 1].end - words[from].start));
    };
    const std::string& command = request.command;
    const std::size_t count = words.size();
    const auto lastTwoNumbers = [&]() -> std::optional<Point> {
        if (count < 2) {
            return std::nullopt;
        }

        const auto x = number(words[count - 2].raw);
        const auto y = number(words[count - 1].raw);
        return x && y ? std::optional<Point>(Point{float(*x), float(*y)}) : std::nullopt;
    };
    if (command == "drag") {
        if (const auto distance = lastTwoNumbers(); distance && count > 2) {
            request.distance = distance;
            request.selector = span(0, count - 2);
        }
        else {
            std::size_t to = 0;

            while (to < count && words[to].raw != "to") {
                ++to;
            }

            request.selector = span(0, std::min(to, count));
            request.to = to < count ? span(to + 1, count) : std::string();

            if (to < count && request.to.empty()) {
                error = "drag needs an item after `to`";
                return std::nullopt;
            }
        }
    }
    else if (command == "scroll") {
        if (const auto distance = lastTwoNumbers(); distance && count > 2) {
            request.distance = distance;
            request.selector = span(0, count - 2);
        }
        else {
            request.selector = span(0, count);
        }
    }
    else if (command == "get") {
        const std::string all = span(0, count);

        if (count >= 2 && isBareWord(words.back().raw) && !validSelector(all)) {
            request.property = words.back().raw;
            request.selector = span(0, count - 1);
        }
        else {
            request.selector = all;
        }
    }
    else if (command == "act") {
        if (count < 2 || !actionNamed(words.back().raw)) {
            error =
                "act needs a selector and an action: act <selector> <action> [--text \"value\"] (`help` lists them)";
            return std::nullopt;
        }

        request.action = words.back().raw;
        request.selector = span(0, count - 1);
    }
    else if (command == "key" || command == "appearance") {
        for (const Token& word : words) {
            request.text += (request.text.empty() ? "" : " ") + word.raw;
        }
    }
    else if (command == "settle" || command == "advance") {
        if (count > 1 || (count == 1 && !number(words.front().raw))) {
            error = command + " takes milliseconds: " + (command == "settle" ? "settle [<ms>]" : "advance <ms>");
            return std::nullopt;
        }

        if (count == 1) {
            request.milliseconds = number(words.front().raw);
        }
    }
    else if (command == "resize") {
        if (count != 2 || !number(words[0].raw) || !number(words[1].raw)) {
            error = "resize needs a width and a height: resize <width> <height> [--window <title>]";
            return std::nullopt;
        }

        request.width = number(words[0].raw);
        request.height = number(words[1].raw);
    }
    else if (command == "screenshot") {
        if (count > 0) {
            request.file = words.front().quoted.value_or(words.front().raw);
            request.selector = span(1, count);
        }

        if (request.file.empty()) {
            error = "screenshot needs a file: screenshot <file.png> [--annotate] [<selector>]";
            return std::nullopt;
        }
    }
    else if (command == "release" || command == "windows" || command == "log" || command == "help" ||
             command == "quit" || command == "dialogs" || command == "reload" || command == "tray" ||
             command == "notifications" || command == "frames") {
        if (count > 0) {
            error = command + " takes nothing";
            return std::nullopt;
        }
    }
    else if (command == "answer-dialog") {
        if (count == 1 && words.front().raw == "cancel") {
            request.text = "cancel";
        }
        else {
            for (const Token& word : words) {
                request.answers.push_back(word.quoted.value_or(word.raw));
            }
        }
    }
    else if (command == "close-window") {
        if (count > 0) {
            request.window = count == 1 && words.front().quoted ? *words.front().quoted : span(0, count);
        }
    }
    else if (command == "tray-choose" || command == "notification-click" || command == "notification-dismiss") {
        if (count > 0) {
            request.text = count == 1 && words.front().quoted ? *words.front().quoted : span(0, count);
        }
    }
    else {
        request.selector = span(0, count);
    }

    if (!validate(request, error)) {
        return std::nullopt;
    }

    return request;
}

std::optional<DriveRequest> parseDriveJson(const json::Value& value, std::string& error)
{
    if (!value.isObject()) {
        error = "a command is a JSON object, as {\"command\": \"tree\"}";
        return std::nullopt;
    }

    const json::Value* id = value.find("id");

    if (const json::Value* line = value.find("line"); line != nullptr) {
        if (!line->isString()) {
            error = "`line` is a string";
            return std::nullopt;
        }

        auto request = parseDriveLine(line->asString(), error);

        if (request && id != nullptr) {
            request->id = *id;
        }

        return request;
    }

    DriveRequest request;

    if (id != nullptr) {
        request.id = *id;
    }

    const auto string = [&](const char* name, std::string& target) {
        if (const json::Value* member = value.find(name); member != nullptr && !member->isNull()) {
            if (!member->isString()) {
                error = std::string("`") + name + "` is a string";
                return false;
            }

            target = member->asString();
        }

        return true;
    };
    const auto real = [&](const char* name, std::optional<double>& target) {
        if (const json::Value* member = value.find(name); member != nullptr && !member->isNull()) {
            if (!member->isNumber()) {
                error = std::string("`") + name + "` is a number";
                return false;
            }

            target = member->asDouble();
        }

        return true;
    };
    const auto flag = [&](const char* name, bool& target) {
        if (const json::Value* member = value.find(name); member != nullptr && !member->isNull()) {
            if (!member->isBool()) {
                error = std::string("`") + name + "` is true or false";
                return false;
            }

            target = member->asBool();
        }

        return true;
    };
    std::string ignore;
    std::optional<double> dx;
    std::optional<double> dy;
    std::optional<double> x;
    std::optional<double> y;

    if (!string("command", request.command) || !string("selector", request.selector) || !string("to", request.to) ||
        !string("text", request.text) || !string("key", request.text) || !string("file", request.file) ||
        !string("property", request.property) || !string("state", request.state) || !string("window", request.window) ||
        !string("button", request.button) || !string("modifiers", request.modifiers) ||
        !string("entry", request.text) || !string("title", request.text) || !string("tray", request.tray) ||
        !string("action", request.action) || !real("dx", dx) || !real("dy", dy) || !real("x", x) || !real("y", y) ||
        !real("ms", request.milliseconds) || !real("timeout", request.milliseconds) || !real("width", request.width) ||
        !real("height", request.height) || !flag("visible", request.visible) ||
        !flag("interactive", request.interactive) || !flag("properties", request.properties) ||
        !flag("annotate", request.annotate) || !flag("items", request.items) || !flag("actions", request.actions)) {
        return std::nullopt;
    }

    if (request.command.empty()) {
        error = "a command has a `command`, as {\"command\": \"tree\"}";
        return std::nullopt;
    }

    if (dx || dy) {
        request.distance = Point{float(dx.value_or(0)), float(dy.value_or(0))};
    }

    if (x || y) {
        request.at = Point{float(x.value_or(0)), float(y.value_or(0))};
    }

    if (const json::Value* member = value.find("answers"); member != nullptr && !member->isNull()) {
        if (!member->isArray()) {
            error = "`answers` is a list of strings";
            return std::nullopt;
        }

        for (const json::Value& answer : member->asArray()) {
            if (!answer.isString()) {
                error = "`answers` is a list of strings";
                return std::nullopt;
            }

            request.answers.push_back(answer.asString());
        }

        if (request.answers.empty()) {
            request.text = "cancel";
        }
    }

    if (const json::Value* member = value.find("files"); member != nullptr && !member->isNull()) {
        if (!member->isArray()) {
            error = "`files` is a list of strings";
            return std::nullopt;
        }

        for (const json::Value& file : member->asArray()) {
            if (!file.isString()) {
                error = "`files` is a list of strings";
                return std::nullopt;
            }

            request.answers.push_back(file.asString());
        }
    }

    if (const json::Value* member = value.find("ignore"); member != nullptr && !member->isNull()) {
        if (member->isString()) {
            ignore = member->asString();
        }
        else if (member->isArray()) {
            for (const json::Value& kind : member->asArray()) {
                if (!kind.isString()) {
                    error = "`ignore` is a list of strings";
                    return std::nullopt;
                }

                ignore += kind.asString() + ",";
            }
        }
        else {
            error = "`ignore` is a list of strings";
            return std::nullopt;
        }

        request.ignore = parseProblemKinds(ignore, error);

        if (!error.empty()) {
            return std::nullopt;
        }
    }

    if (!validate(request, error)) {
        return std::nullopt;
    }

    request.line = formatDriveLine(request);
    return request;
}

std::string formatDriveLine(const DriveRequest& request)
{
    std::string line = request.command;
    const auto add = [&line](const std::string& text) {
        if (!text.empty()) {
            line += " " + text;
        }
    };
    const std::string& command = request.command;

    if (command == "type" || command == "compose" || (command == "clipboard" && !request.text.empty())) {
        add(quoteText(request.text));
        return line;
    }

    if (command == "act") {
        add(request.selector);
        add(request.action);

        if (!request.text.empty()) {
            add("--text " + quoteText(request.text));
        }

        return line;
    }

    if (command == "key" || command == "appearance") {
        add(request.text);
        return line;
    }

    if (command == "answer-dialog") {
        for (const std::string& answer : request.answers) {
            add(quoteText(answer));
        }

        add(request.text);
        return line;
    }

    if (command == "close-window") {
        add(request.window.empty() ? std::string() : quoteText(request.window));
        return line;
    }

    if (command == "tray-choose" || command == "notification-click" || command == "notification-dismiss") {
        add(quoteText(request.text));

        if (!request.tray.empty()) {
            add("--tray " + quoteText(request.tray));
        }

        if (!request.action.empty()) {
            add("--action " + quoteText(request.action));
        }

        return line;
    }

    if (command == "screenshot") {
        add(request.file.find(' ') != std::string::npos ? quoteText(request.file) : request.file);
    }

    if (command == "drop") {
        add(request.selector);

        for (const std::string& file : request.answers) {
            add("--file " + quoteText(file));
        }

        if (!request.text.empty()) {
            add("--text " + quoteText(request.text));
        }

        if (request.at) {
            add("--at " + formatNumber(request.at->x) + "," + formatNumber(request.at->y));
        }

        return line;
    }

    add(request.selector);

    if (request.distance) {
        add(formatNumber(request.distance->x) + " " + formatNumber(request.distance->y));
    }

    if (!request.to.empty()) {
        add("to " + request.to);
    }

    if (!request.property.empty()) {
        add(request.property);
    }

    if ((command == "settle" || command == "advance") && request.milliseconds) {
        add(formatMilliseconds(*request.milliseconds));
    }

    if (command == "resize" && request.width && request.height) {
        add(formatNumber(float(*request.width)) + " " + formatNumber(float(*request.height)));
    }

    if (request.items) {
        add("--items");
    }

    if (request.visible) {
        add("--visible");
    }

    if (request.interactive) {
        add("--interactive");
    }

    if (request.properties) {
        add("--properties");
    }

    if (request.actions) {
        add("--actions");
    }

    if (request.annotate) {
        add("--annotate");
    }

    if (!request.button.empty()) {
        add("--button " + request.button);
    }

    if (!request.modifiers.empty()) {
        add("--modifiers " + request.modifiers);
    }

    if (request.at) {
        add("--at " + formatNumber(request.at->x) + "," + formatNumber(request.at->y));
    }

    if (!request.state.empty()) {
        add("--state " + request.state);
    }

    if (command == "wait" && request.milliseconds) {
        add("--timeout " + formatMilliseconds(*request.milliseconds));
    }

    if (!request.ignore.empty()) {
        std::string kinds;

        for (const std::string& kind : request.ignore) {
            kinds += (kinds.empty() ? "" : ",") + kind;
        }

        add("--ignore " + kinds);
    }

    if (!request.window.empty()) {
        add("--window " + quoteText(request.window));
    }

    return line;
}

std::optional<std::string> driveStatement(const DriveRequest& request)
{
    const std::string& command = request.command;
    const std::string selector = quoteText(request.selector);
    std::string named;
    const auto argument = [&named](const std::string& name, const std::string& value) {
        named += ", " + name + ": " + value;
    };

    if (command == "click" || command == "double-click" || command == "press" || command == "hover") {
        if (!request.button.empty() && command != "hover") {
            argument("button", buttonEnum(request.button));
        }

        if (!request.modifiers.empty() && command != "hover") {
            argument("modifiers", quoteText(request.modifiers));
        }

        if (request.at) {
            argument("at", "ui::Point(" + formatReal(request.at->x) + ", " + formatReal(request.at->y) + ")");
        }

        const std::string function = command == "double-click" ? "doubleClick" : command;
        return "ui::test::" + function + "(" + selector + named + ");";
    }

    if (command == "release") {
        return std::string("ui::test::release();");
    }

    if (command == "drag") {
        if (!request.to.empty()) {
            return "ui::test::dragTo(" + selector + ", " + quoteText(request.to) + ");";
        }

        return "ui::test::drag(" + selector + ", " + formatReal(request.distance->x) + ", " +
               formatReal(request.distance->y) + ");";
    }

    if (command == "scroll") {
        return "ui::test::scroll(" + selector + ", " + formatReal(request.distance->x) + ", " +
               formatReal(request.distance->y) + ");";
    }

    if (command == "drop") {
        std::string arguments;

        if (!request.answers.empty()) {
            std::string files;

            for (const std::string& file : request.answers) {
                files += (files.empty() ? "" : ", ") + quoteText(file);
            }

            arguments = "files: [" + files + "]";
        }

        if (!request.text.empty()) {
            arguments += (arguments.empty() ? "" : ", ") + ("text: " + quoteText(request.text));
        }

        std::string at;

        if (request.at) {
            at = ", at: ui::Point(" + formatReal(request.at->x) + ", " + formatReal(request.at->y) + ")";
        }

        return "ui::test::drop(" + selector + ", ui::MimeData(" + arguments + ")" + at + ");";
    }

    if (command == "focus") {
        return "ui::test::focus(" + selector + ");";
    }

    if (command == "act") {
        return "ui::test::act(" + selector + ", " + quoteText(request.action) +
               (request.text.empty() ? std::string() : ", " + quoteText(request.text)) + ");";
    }

    if (command == "type") {
        return "ui::test::typeText(" + quoteText(request.text) + ");";
    }

    if (command == "compose") {
        return "ui::test::compose(" + quoteText(request.text) + ");";
    }

    if (command == "clipboard" && !request.text.empty()) {
        return "ui::test::setClipboard(" + quoteText(request.text) + ");";
    }

    if (command == "key") {
        std::string statements;
        std::size_t start = 0;

        while (start < request.text.size()) {
            std::size_t end = request.text.find(' ', start);
            end = end == std::string::npos ? request.text.size() : end;

            if (end > start) {
                statements += (statements.empty() ? "" : "\n") +
                              ("ui::test::pressKey(" + quoteText(request.text.substr(start, end - start)) + ");");
            }

            start = end + 1;
        }

        return statements;
    }

    if (command == "settle") {
        return request.milliseconds ? "ui::test::settle(" + formatMilliseconds(*request.milliseconds) + ");"
                                    : std::string("ui::test::settle();");
    }

    if (command == "advance") {
        return "ui::test::advance(" + formatMilliseconds(*request.milliseconds) + ");";
    }

    if (command == "wait") {
        if (!request.state.empty()) {
            argument("state", quoteText(request.state));
        }

        if (request.milliseconds) {
            argument("timeout", formatMilliseconds(*request.milliseconds));
        }

        return "ui::test::waitFor(" + selector + named + ");";
    }

    if (command == "answer-dialog") {
        std::string answers;

        for (const std::string& answer : request.answers) {
            answers += (answers.empty() ? "" : ", ") + quoteText(answer);
        }

        return "ui::test::answerDialog([" + answers + "]);";
    }

    if (command == "close-window") {
        return "ui::test::closeWindow(" + (request.window.empty() ? std::string() : quoteText(request.window)) + ");";
    }

    if (command == "tray-choose") {
        return "ui::test::chooseInTray(" + quoteText(request.text) +
               (request.tray.empty() ? std::string() : ", toolTip: " + quoteText(request.tray)) + ");";
    }

    if (command == "notification-click") {
        return "ui::test::clickNotification(" + quoteText(request.text) +
               (request.action.empty() ? std::string() : ", action: " + quoteText(request.action)) + ");";
    }

    if (command == "notification-dismiss") {
        return "ui::test::dismissNotification(" + quoteText(request.text) + ");";
    }

    if (command == "resize") {
        return "ui::test::resize(" + formatReal(*request.width) + ", " + formatReal(*request.height) + ");";
    }

    if (command == "appearance") {
        std::string statements;
        std::size_t start = 0;

        while (start < request.text.size()) {
            const std::size_t end = std::min(request.text.find(' ', start), request.text.size());
            const std::string word = request.text.substr(start, end - start);
            start = end + 1;

            if (word.empty()) {
                continue;
            }

            std::string name = word;
            name.front() = char(std::toupper(static_cast<unsigned char>(name.front())));
            std::string change;

            if (word == "system" || word == "light" || word == "dark") {
                change = "scheme = ui::ColorScheme::" + name;
            }
            else if (word == "compact" || word == "normal" || word == "touch") {
                change = "density = ui::Density::" + name;
            }
            else if (word == "high-contrast" || word == "normal-contrast") {
                change = std::string("highContrast = ") + (word == "high-contrast" ? "true" : "false");
            }
            else {
                change = "accent = " + (word == "default-accent" ? "none" : "ui::color(" + quoteText(word) + ")");
            }

            statements += (statements.empty() ? "" : "\n") + ("ui::appearance()." + change + ";");
        }

        return statements.empty() ? std::nullopt : std::optional(statements);
    }

    if (command == "check") {
        std::string arguments;

        if (!request.selector.empty()) {
            arguments = selector;
        }

        if (!request.ignore.empty()) {
            std::string kinds;

            for (const std::string& kind : request.ignore) {
                kinds += (kinds.empty() ? "" : ", ") + kind;
            }

            arguments += (arguments.empty() ? "" : ", ") + std::string("ignore: ") + quoteText(kinds);
        }

        return "ui::test::checkLayout(" + arguments + ");";
    }

    return std::nullopt;
}

} // namespace ikizama::gui::apptest
