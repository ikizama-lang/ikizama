#pragma once

// U12b: the commands of `ikizama-gui drive` (docs/testing.md "Driving an application"), as a line of text or as a JSON
// object, the same request either way; the MCP server (testing/mcpserver.h) makes them from the arguments of its tools.
//
//     tree [--items] [--visible] [--interactive] [--properties] [--actions] [<selector>]
//     find <selector>                         get <selector> [<property>]
//     click <selector> [--button right] [--modifiers Ctrl+Shift] [--at x,y]     (double-click, hover, press, focus)
//     release                                 drag <selector> <dx> <dy>  |  drag <selector> to <selector>
//     scroll <selector> <dx> <dy>             type "text"              key Ctrl+S [Tab ...]
//     compose "text"                          clipboard ["text"]
//     drop <selector> [--file <path>]... [--text "text"] [--at x,y]
//     settle [<ms>]    advance <ms>           wait <selector> [--state gone] [--timeout <ms>]
//     screenshot <file.png> [--annotate] [<selector>]                  check [<selector>] [--ignore elided,tab]
//     resize <width> <height> [--window <title>]    appearance [dark compact #e11d48]
//     tray    tray-choose "<entry>" [--tray "<tool tip>"]    notifications
//     notification-click "<title>" [--action "<button>"]    notification-dismiss "<title>"
//     act <selector> <action> [--text "value"]
//     windows    frames    log    reload    help    quit
//
// A line that starts with `#` is a comment, an empty line nothing.
#include "render/geometry.h"

#include <ikizama/core/common/json.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui::apptest {

struct DriveRequest
{
    // The name of the command (`click`, `double-click`, ...); empty for a line with nothing to do.
    std::string command;
    std::string selector;
    // drag: the item to drag onto.
    std::string to;
    // type, compose, clipboard: the text; key: the chords, separated by spaces; appearance: its words.
    std::string text;
    // screenshot: the PNG file (none: the image is in the answer, for the MCP server).
    std::string file;
    // get: the property (none: all of them).
    std::string property;
    // wait: the state (none: visible), or `gone`.
    std::string state;
    // resize, close-window: the title of the window (none: the first one).
    std::string window;
    // click and the others.
    std::string button;
    std::string modifiers;
    std::optional<Point> at;
    // drag, scroll: the distance.
    std::optional<Point> distance;
    // settle, advance: milliseconds; wait: its limit.
    std::optional<double> milliseconds;
    std::optional<double> width;
    std::optional<double> height;
    // tree: U28, the accessibility tree unless `items` asks for the tree of the items (also asked by `properties`).
    bool items = false;
    bool visible = false;
    bool interactive = false;
    bool properties = false;
    bool actions = false;
    // screenshot.
    bool annotate = false;
    // check: the kinds of problems left out.
    std::vector<std::string> ignore;
    // U24: answer-dialog: the paths, or the button; none: `cancel`, in text. U26: drop: the files (the text in text).
    std::vector<std::string> answers;
    // U27: tray-choose: the tool tip of the tray icon (the entry in text); notification-click: the button (the title in
    // text).
    std::string tray;
    std::string action;
    // JSON: echoed in the answer.
    core::common::json::Value id;
    // The line as it was written (the transcripts).
    std::string line;
};

// The commands, with their help.
struct DriveCommandHelp
{
    std::string_view name;
    std::string_view usage;
    std::string_view description;
};
[[nodiscard]] const std::vector<DriveCommandHelp>& driveCommands();

// A line of text; nullopt with error set when it is not a command written well.
[[nodiscard]] std::optional<DriveRequest> parseDriveLine(std::string_view line, std::string& error);
// A JSON object: {"command": "click", "selector": "#ok", ...}; a member `line` is a line of text instead.
[[nodiscard]] std::optional<DriveRequest> parseDriveJson(const core::common::json::Value& value, std::string& error);

// The request written as a line (the recordings).
[[nodiscard]] std::string formatDriveLine(const DriveRequest& request);

// `--to-test`: the request as a statement of a test (`ui::test::click("#ok");`); nullopt for the commands that only
// look (`tree`, `find`, `screenshot` ...), which a test does not need.
[[nodiscard]] std::optional<std::string> driveStatement(const DriveRequest& request);

// A text between double quotes with the escapes of the selectors and of Ikizama (`\"`, `\\`, `\n`, `\t`).
[[nodiscard]] std::string quoteText(std::string_view text);

} // namespace ikizama::gui::apptest
