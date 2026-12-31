# Testing the applications

How the applications written with the GUI library are tested and driven without looking at them (DU14 of the plan,
[docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)). The tests are written in Ikizama and run by `ikizama-gui test` (U12): no window
of the system opens, the time is virtual and the results are the same on every machine. The same engine drives an
application from outside, a command at a time (`ikizama-gui drive`, U12b): from a terminal, a script, or an assistant
through its MCP server.

- [A first test](#a-first-test)
- [Selectors](#selectors): how a test names an item
- [Using the application](#using-the-application): the mouse, the keyboard, the time
- [Snapshots](#snapshots): trees and images compared with the saved ones
- [When a test fails](#when-a-test-fails)
- [The runner](#the-runner): `ikizama-gui test`, the profile of the tests, CTest, VS Code
- [Checking the layout](#checking-the-layout): texts cut, items covered, too small, out of the chain of Tab
- [Driving an application](#driving-an-application): `ikizama-gui drive`, its commands and answers
- [The MCP server](#the-mcp-server): `ikizama-gui mcp`, for an assistant
- [Recording a session](#recording-a-session): `ikizama-gui --record`, played again or written as a test
- [The textual tree](#the-textual-tree)
- [The simulated input](#the-simulated-input), for the C++ tests

## A first test

A test is a `#[test]` function ([ikizama/docs/grammar.md](../../ikizama/docs/grammar.md), "Tests"), in the file of the
application or in a file of its own that imports it (`import "counter.iki" as counter;`):

```ikizama
import ui;

use ui::test::click;
use ui::test::text;

var count = 0;
const window = ui::Window(title: "Counter", width: 240.0, height: 120.0);
const value = ui::Text("0", name: "value", fontSize: 32.0);
const add = ui::Rectangle(width: 88.0, height: 44.0, radius: 10.0, color: ui::color("#4f46e5"));
add.add(ui::Text("Add", color: ui::color("white")));
const area = ui::MouseArea(width: 88.0, height: 44.0);
area.onClicked(fun (_event) { count += 1; value.text = $"{count}"; });
add.add(area);
window.content.add(ui::Column(children: [value, add]));

#[test]
fun addsOne() {
    click("\"Add\"");
    assert(text("#value") == "1");
}

#[test("the first look")]
fun look() {
    ui::test::snapshotTree("start");
}
```

```
$ ikizama-gui test --bless counter.iki
counter.iki
  ok      addsOne
  ok      the first look  (snapshot `start` written)

ok: 2 tests: 2 passed, 0 failed, 0 errors
```

Each test has an **application of its own**: the top level of the program runs, opens the windows and makes the items,
then the test uses them. Nothing a test does is there in the next one, and a test alone (`--only`) gives the same result
as with the others. The top level must reach its end: `ui::run()` returns at once in a test, and `ui::quit()` and the
last window that closes do not end the application, they are only remembered (`ui::test::quitCode()`).

The functions are those of the class `ui::test` ([reference.md](reference.md#uitest) lists them all); they work only under
the runner (U0003 elsewhere). The test sees the variables of its file too: `count` and `value.text` can be read as they
are, without a selector.

## Selectors

A function takes a `ui::Item`, or a **selector**, a text that names the item as a person would: by what it is and what
it says.

| Selector | Matches |
|---|---|
| `Button "Save"` | a type and a text: the class of the script or of the library, in any case (`button`), and all the text inside it |
| `button "Save"` | U28: also a **role** of the [accessibility tree](accessibility.md) and its name: what a screen reader calls a button named Save (a `ToolButton`, a `MouseArea` with `accessibleRole`, one with an icon named by its tooltip) |
| `"Save"` | the item that has this text itself |
| `~"items left"` | ... that contains it, in any case |
| `#total` | a name (the `name` of the item) |
| `Button#save` | a type and a name |
| `#card >> "Open"` | anywhere inside the item `#card` |
| `#card > Text` | a child of it |
| `Row:nth(2) >> #price` | the second of those found, in the order of the tree; also `:first`, `:last` |
| `MouseArea:hovered` | in a state of the [textual tree](#the-textual-tree); also `:visible`, `:enabled`, and `Card:state=open`, the current one of its [states](states.md) |
| `window "Settings" >> #ok` | in the window with this title |
| `@12` | the reference of the textual tree (for one run only: it changes when the program does) |
| `*` | any item |

`find()`, `click()` and the others want **exactly one** item. With none or several they fail, and the message shows the
candidates:

```text
error[U0006]: no item matches the selector `"Sav"`: the closest are:
  @4 Text #save "Save" [0,20 32.4x16.94]
  @5 Text "Save all" [0,36.94 50.98x16.94]
error[U0006]: the selector `Text` matches 2 items: add a name, a text or `:nth(n)`, or say what they are in (`#card >> ...`)
```

The hidden items are left out unless the selector asks for them (`#menu:hidden`); those out of the window or scrolled
away are found (`offscreen`). `findAll()` gives a list, also an empty one; `exists()` a bool. A name is the most solid
selector, a text the one that reads best; a position and the structure (`>`) break when the page is laid out
differently.

`text(target)` reads the text of an item (or the ones inside it, separated by spaces), `states(target)` its states and
`has(target, "pressed")` whether it is in one. The other properties are read from the item: `find()` gives a `ui::Item`,
and after `is` it has the members of its class.

```ikizama
import ui;

const window = ui::Window(title: "Card", width: 200.0, height: 100.0);
window.content.add(ui::Rectangle(name: "card", width: 120.0, height: 40.0, color: ui::color("#4f46e5"),
                                 children: [ui::Text("Title")]));

#[test]
fun colorOfTheCard() {
    const card = ui::test::find("#card");
    assert(card is ui::Rectangle && card.color == ui::color("#4f46e5"));
    assert(ui::test::findAll("#card > Text").length() == 1);
    assert(ui::test::has("#card", "visible"));
}
```

## Using the application

The input enters where the input of the system does: what takes a click is decided by the same rules (who is on top,
the grabs, a `ui::Flickable` that steals a drag). After each event a frame passes (1/60 s), so the handlers have run
and the page is laid out again when the function returns.

- **Mouse**: `click`, `doubleClick`, `hover`, `press` and `release`, `drag(target, dx, dy)`, `dragTo(target, to)`,
  `scroll(target, dx, dy)`. They go to the center of what is visible of the item, or to a point of it (`at:
  ui::Point(4.0, 4.0)`); `button: ui::MouseButton::Right`, `modifiers: "Ctrl+Shift"`. An item that a `ui::Flickable`
  shows only in part, or not at all (or the point asked; what is under its `scrollPadding` is not shown), is scrolled
  into view first and the pointer waits for the scroll
  to end, as a person would scroll to it (U21b: the tab of a bar out of view); `scroll` does not. An item that is hidden,
  disabled, out of the window or **covered** by another one fails the test with the item that covers it: a person could
  not click it either.
- **Keyboard**: `focus(target)`, `pressKey("Ctrl+S")`, `typeText("hello")`; the keys go to the item with the focus. A key
  is a character or a name of `ui::Key`, after `Ctrl+`, `Shift+`, `Alt+`, `Meta+`; a modifier alone is its key
  (`pressKey("Alt")`: Alt pressed and released, which puts the keys on the bar of the menus). The shortcuts of a text field
  and of the actions are the ones of Windows and Linux on every system (`Ctrl+C`; [menus.md](menus.md#in-the-tests)).
- **A screen reader** (U28): `act(target, "click")`, `act("#volume", "increment")`, `act("#name", "set-value", "Ada")`: what
  a screen reader asks of the node of the item ([accessibility.md](accessibility.md#the-actions-of-a-screen-reader));
  `accessibilityTree()` what it is told.
- **Text**: `compose("にほん")` shows what an input method is composing in the field, `typeText("日本")` gives its result;
  `setClipboard(text)` and `clipboard()` are the clipboard of the test, in memory ([textedit.md](textedit.md)).
- **Drag and drop** (U26): the drags of the application with the mouse (`dragTo`, or `press`, `hover` and `release`;
  `hover(target, modifiers: "Ctrl")` holds Ctrl while the drag moves: a copy); `drop(target, ui::MimeData(files:
  ["notes.txt"]))` drags data of another application onto the item and releases it there, and returns the action done
  ([dragdrop.md](dragdrop.md#in-the-tests)).
- **Window**: `resize(width, height)`, `closeWindow(title)` (as its button does), `quitCode()`. The popups, the modal windows
  and the **dialogs of the system**, which a test answers with `answerDialog(["/home/ada/cat.png"])`, are in
  [windows.md](windows.md#in-the-tests).
- **Desktop** (U27): the tray icons and the notifications are not shown either: `tray()` and `chooseInTray("Start")`,
  `notifications()`, `clickNotification("Done", action: "Open")`, `dismissNotification("Done")`, `badge()`
  ([desktop.md](desktop.md#in-the-tests)).
- **Layout**: `checkLayout()` fails with the problems of the layout ([below](#checking-the-layout)).

A **runtime error of a handler** fails the action that ran it, with the stack trace of the handler: in the tests an
application never goes on after an error.

**The time** is virtual: it passes only when the test asks, at once.

- `advance(500)` lets 500 milliseconds pass: the timers fire, the animations move.
- `settle()` lets the application finish what it is doing: the changes not drawn yet, the animations that end, the
  `ui::after()` that wait. The timers of `ui::every()` and the animations that loop forever (a spinner, U15) never end and
  are not waited for. An application that never stops (an `ui::after()` that starts itself again, items that change at
  every frame) fails after 5000 virtual milliseconds with what keeps it busy; use `advance()` there.
- `waitFor(selector)` waits until the item is there and visible, `waitFor(selector, "gone")` until it is not,
  `waitFor(selector, "enabled")` until it is in a state; `waitUntil(() => count > 3)` until a condition is true. `timeout:`
  changes the 5000 milliseconds.

## Snapshots

A snapshot compares what the application shows with what was saved when somebody looked at it and said it was right.

- `ui::test::snapshotTree("name")` the [textual tree](#the-textual-tree) of the windows, or of an item (`snapshotTree("card",
  "#card")`), without references: a text, whose differences are read line by line. It needs no GPU; prefer it.
- `ui::test::snapshotAccessibility("name")` (U28) the [accessibility tree](accessibility.md#the-accessibility-tree) of the
  windows, or of an item: what a screen reader is told stays as it was.
- `ui::test::snapshot("name")` the **pixels** of the first window, or of an item: for what only the pixels tell (colors,
  shadows, a glyph). U15: the animations that end are let finish first, so the image is the one of their end; `wait:
  false` takes the image of now, the animations where they are ([animations.md](animations.md#tests)).
- `test::snapshot("name", value)` of the module `test` ([ikizama/docs/stdlib.md](../../ikizama/docs/stdlib.md)), for a value.

They are kept in `<file>.snapshots/` next to the test, `<name>.txt` and `<name>.png`, to be committed with it. A new one
or a different one fails the test; `ikizama-gui test --bless` (or `IKIZAMA_BLESS=1`) writes it: look at the diff first.
A name is used once in a file. The files that no test compares any more are reported, never deleted.

The images have a tolerance for the drivers of the GPUs: a pixel is the same when no channel differs by more than 16 of
255, and 4 pixels, or 0.02% of the image, may differ by more. Without a GPU device the images are not compared: the test
goes on and its line says so. The references are best drawn by the driver of the CI (lavapipe, the software Vulkan of
Mesa: `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json`).

## When a test fails

A failed test leaves what is needed to understand it in `<file>.failures/<test>/` (not to be committed:
`*.failures/` in `.gitignore`), listed in the report and in the JSON:

| File | |
|---|---|
| `tree.txt` | the textual tree of the windows at the failure |
| `screenshot.png`, `screenshot-2.png`, ... | the windows, when there is a GPU device |
| `<name>.actual.png`, `<name>.difference.png` | the image drawn by a `snapshot()`, and the pixels that differ from the saved one, in red |
| `log.txt` | the messages of the application (a warning of the layout), when there are |

The folder of a test is emptied when the test runs again.

## The runner

```
ikizama-gui test [options] <app.iki | directory> [-- arguments...]
```

It runs the tests of a file, or of every `.iki` file of a directory that has some, and prints the same report as
`ikizama-dev test` ([ikizama/docs/tools.md](../../ikizama/docs/tools.md)), as text or with `--format json`; `artifacts` of a
test are the files of its failure and `notes` the remarks (an image not compared), when there are.

| Option | |
|---|---|
| `--list` | the tests, without running them |
| `--only <function>`, `--filter <text>` | some of the tests |
| `--bless` | writes the snapshots that are new or different |
| `--format text\|json`, `--color auto\|always\|never` | the report |
| `--scale <s>` | the pixels per logical unit (2: a screen at 200%); the images have another size |
| `--no-gpu` | does not draw: the images are not compared |
| `--timeout <seconds>` | how long a test may take in real time, 60 by default: a loop that never ends is stopped there |
| `--lib-path <dir>`, `--allow-*` | as for the applications |

Exit codes: 0 every test passed, 1 a file does not compile, 2 a test failed or a program stopped before its tests, 64
wrong command line, 66 no such file.

**The profile of the tests** makes two runs give the same trees and the same pixels: virtual time, 60 frames a second;
only the embedded fonts; the scale given, whatever the screen; the GPU only when an image is asked for, so a test that
compares none runs in a few milliseconds. The random numbers of Ikizama have a seed written in the program
(`math::Random(1)`). The system is light, whatever the one of the machine; a test changes
the look with `ui::appearance()`. What depends on the system (the clipboard, the dialogs of the files, the language) will
have a stand-in here when the library has it. U29: each test has a [folder of the application](desktop.md#the-folder-of-the-application)
of its own, new and empty, removed at its end (`ui::applicationFolder()`, the windows remembered); the files that a test
answers a dialog with, or drops, are granted as the user's ([windows.md](windows.md#the-dialogs-of-the-system)).

**CTest** (and any other CI) runs the command: `add_test(NAME app_tests COMMAND ikizama-gui test tests)`; the tests of
the library written in Ikizama are in [tests/apps/](../tests/apps/). In **VS Code** the Test panel runs the tests of the
files that import `ui` with `ikizama-gui test`, and the output of a test lists the files of its failure.

## Checking the layout

`ui::test::checkLayout()` looks at the windows as a reviewer would and fails with what is wrong, one problem per line:

| Kind | |
|---|---|
| `cut` | a text larger than its box and not elided: it overflows it, or the clip of an ancestor cuts it |
| `elided` | a text that does not show all of itself (an ellipsis, lines beyond `maxLines`) |
| `overlap` | two items that take the mouse overlap, neither inside the other: a click there goes to one of them (of an item inside a `ui::Flickable`, the part it shows) |
| `covered` | an item that takes the mouse cannot be clicked at its center: another one is over it |
| `outside` | an item that takes the mouse, or a text, goes out of its window (not inside a `ui::Flickable`) |
| `empty` | an item without a size that has a text or children with one: its parent gives them no room |
| `small` | an item that takes the mouse smaller than 24x24 (WCAG 2.5.8); not a border to drag (a `Resize...` cursor) |
| `tab` | an item that takes the mouse that neither it, nor its parent (through the layouts and the `ui::Flickable`s between them: the tabs of a bar), nor a child of it puts in the chain of Tab (`focusPolicy`); not one of policy `Click`, which the arrows reach from its neighbours (a group of radio buttons), nor the titles of a menu bar and the items of a menu (F10, Alt and the arrows reach them) |
| `unnamed` | U28: a control without a name in the [accessibility tree](accessibility.md): a screen reader says only "button" |
| `contrast` | U28: a text too close in color to what is drawn under it: less than 4.5:1, 3:1 for a large text (WCAG 1.4.3) |
| `taborder` | U28: Tab goes back against the order of reading: up in the same column, or back along a line |

```text
error[U0006]: the layout has 2 problems:
  small @3 MouseArea #broken [0,0 50x20]: 50x20 is smaller than 24x24: hard to hit with the mouse or a finger
  tab @3 MouseArea #broken [0,0 50x20]: it takes the mouse but cannot be reached with Tab: neither it nor its parent is in the chain of Tab (`focusPolicy`)
```

`checkLayout("#form")` checks only an item and what is inside it; `ignore: "elided, tab"` leaves kinds out (an elided
text is often what the design wants). The items inside a `ui::Flickable` are cut by it on purpose and are not
`outside`. The command `check` of `ikizama-gui drive` gives the same list.

## Driving an application

```
ikizama-gui drive [options] <app.iki | app.ikb> [-- arguments...]
```

runs the application with the profile of the tests (no window of the system, virtual time, the embedded fonts) and
takes **commands on stdin, one per line**; every command gets an answer on stdout, which ends with an empty line. The
time passes only when a command lets it (an action waits a frame, `advance`, `settle`, `wait`), so a session gives the
same answers every time. It is how a person or an assistant looks at an application and uses it without seeing it:

```text
ok: 1 window
window "Counter" 360x240

> tree --interactive
ok
@7 button "One less" [36,139.88 88x44]
@10 button "Reset" [136,139.88 88x44]
@13 button "One more" [236,139.88 88x44]

> click "+"
ok
~ @3 label "1" (was "0")

> get Column > Text text
ok
1

> click "Nope"
error[U0006]: no item matches the selector `"Nope"`: nothing like it is visible

> check --ignore tab
ok: no problem
```

The first answer comes when the top level has run: the windows open. An answer starts with `ok` (and what it found), or
with `error[<code>]: <message>` (the codes of [errors.md](errors.md)): U0006 a command that failed (the messages of the
tests: the candidates of a selector, the item that covers another), U0007 a command that is not one, U0008 the
application has ended. An action tells **what
it changed** in the accessibility tree: `~` a name or a state that changed, `+` a node or a window that came, `-` one that
went (with how many nodes inside); a move alone is not told, nor a node scrolled out of sight and back. What the program printed since the last command follows, each line
after `| `, then the runtime errors of its handlers: the application goes on after them, as outside the tests.

| Command | |
|---|---|
| `tree [<selector>] [--items] [--visible] [--interactive] [--properties] [--actions]` | U28: the [accessibility tree](accessibility.md#the-accessibility-tree) of the windows or of an item, what a screen reader is told (a node per control, text and group: the rectangles and the layouts are left out); `--items` the [tree of the items](#the-textual-tree); only what is shown, only what is used (as a list), the properties that are not their default (of the items: `--properties` gives that tree), the actions of the nodes |
| `windows` | the windows open, their titles and sizes (U27: and the progress on their icons, `progress=40%`) |
| `find <selector>` | the items the selector matches |
| `get <selector> [<property>]` | the line of the item with its properties, or one of them (`text`, `x`, `width`, `states`, ...) |
| `source <selector>` | where the item is written in the components (U18): `counter.ikui:12:5 Counter/Column/Text`, the file, the line and the column, the path of the object in its component; first where it is used, then in its own component (DU15) |
| `click`, `double-click`, `press <selector> [--button <b>] [--modifiers <m>] [--at <x>,<y>]`, `release`, `hover <selector>` | the mouse, as `ui::test::click()` |
| `drag <selector> <dx> <dy>`, `drag <selector> to <selector>`, `scroll <selector> <dx> <dy>` | |
| `focus <selector>`, `type "<text>"`, `key <key>...` | the keyboard: `key Tab Ctrl+S` |
| `act <selector> <action> [--text "<value>"]` | U28: what a screen reader asks of the node of the item: `click`, `focus`, `increment`, `decrement`, `expand`, `collapse`, `set-value`, `replace-selection`, `scroll-into-view`, ... ([accessibility.md](accessibility.md#the-actions-of-a-screen-reader)) |
| `compose "<text>"`, `clipboard ["<text>"]` | what an input method is composing (`type` gives its result, `""` takes it away); the clipboard of the application, in memory, read or written |
| `settle [<ms>]`, `advance <ms>`, `wait <selector> [--state <state>\|gone] [--timeout <ms>]` | the time |
| `screenshot <file.png> [<selector>] [--annotate]` | the pixels of the first window or of an item; `--annotate` draws a frame and the reference (`@7`) of each item that takes the mouse, to point at them in the next command |
| `check [<selector>] [--ignore <kinds>]` | the problems of the layout |
| `resize <width> <height> [--window "<title>"]` | |
| `appearance [<words>]` | how the application looks (`ui::appearance()`), changed while it runs: `system`, `light`, `dark`, `compact`, `normal`, `touch`, a color for the accent or `default-accent`, `high-contrast`, `normal-contrast`, `system-contrast`, `reduced-motion`, `full-motion`, `system-motion`, `text-scale=1.5`, `system-text-scale`; the answer tells it all |
| `dialogs`, `answer-dialog <path>...`, `answer-dialog "<button>"`, `answer-dialog cancel` | the dialogs of the system that wait (they are not shown), and what the user chooses in the first, or in the next one ([windows.md](windows.md#in-the-tests)) |
| `close-window [<title>]` | asks to close a window, as its button does |
| `tray`, `tray-choose "<entry>" [--tray "<tool tip>"]` | the tray icons with their menus and the badge (not shown), and what the user chooses in a menu: an entry or its path (`"More > Settings"`) ([desktop.md](desktop.md#in-the-tests)) |
| `notifications`, `notification-click "<title>" [--action "<button>"]`, `notification-dismiss "<title>"` | the notifications shown and not answered (not shown), and what the user does with one |
| `frames` | U37: the frames drawn since the last `frames` (or the start), how many were slower than 16.7 ms, and for the slowest ones what the program did for them: the handlers, the bindings, the elements, with their time and their place ([tools.md](tools.md#the-profile-of-an-application)). The times are real, also here where the time of the application is virtual |
| `log` | what the program printed and its messages since it started |
| `reload` | applies the changes of the files of the program now, as `--watch` does; when none changed, makes the application again with what the user did; U0017 when the program does not compile |
| `help`, `quit` | |

A selector is the one of the tests, and the references of the tree (`@12`) work too: within a session they never
change. A line that starts with `#` is a comment.

- `--json`: each answer is a JSON line (`{"ok": true, "result": ..., "changes": [...]}` or `{"ok": false, "error":
  {"code": ..., "message": ...}}`), and a command may be a JSON object (`{"command": "click", "selector": "#save",
  "button": "right", "x": 4, "y": 4}`, `{"line": "click #save"}`); its `id` comes back in the answer.
- `--script <file>` runs the commands of a file and prints the **transcript**: each command after `> ` with its answer.
  The exit code is 2 when a command failed (the script goes on), otherwise the code of the application.
  `--to-test <file.iki>` then writes the commands that act as a `#[test]` of `ikizama-gui test`, which imports the
  program and ends with `snapshotTree()`: a session becomes a test of the CI.
- `--window` shows the windows on the screen while they are driven (still in virtual time; the input of the user is not
  taken; closing one ends the session). `--scale <s>`, `--no-gpu`, `--system-fonts` (the texts in the scripts that
  Inter has not; the result depends on the machine), `--timeout <seconds>` (the real time a command may
  take, 60 by default: a handler that never ends is stopped), `--lib-path`, `--allow-*` as for the tests.
- `--watch`: before each command the files of the program are read again and a change is applied as `ikizama-gui
  --watch` does ([tools.md](tools.md#hot-reload---watch)): new literals written into the objects, new code of the
  functions in place, anything else a rebuild that keeps what the user did. The answer tells it after its first line, and
  a program that does not compile gives its errors there and goes on as it was. The way to work on an application: edit,
  look at the tree, edit again.

```text
> click #area
ok
~ @2 Text #label "count 1" (was "count 0")

> get #box width
ok
reloaded app.ikui: 1 object given the new values
40

> tree
ok
reloaded app.ikui: rebuilt (a component changed), 1 value kept
@7 Item [0,0 200x100] source=app.ikui:3:18
  @8 Text #label "total 1" [0,0 41.66x16.94] source=app.ikui:9:5
  ...
```


## The MCP server

```
ikizama-gui mcp [options] [app.iki | app.ikb] [-- arguments...]
```

is a server of the [Model Context Protocol](https://modelcontextprotocol.io) on stdin and stdout (JSON-RPC, one message
per line; the versions of the protocol from 2024-11-05 to 2026-07-28, as `ikizama-mcp`), so that an assistant drives the applications with tools rather than with a terminal:

```
claude mcp add ikizama-gui -- ikizama-gui mcp
```

Its tools are the commands of `drive` (`tree`, `find`, `get`, `click`, `double_click`, `hover`, `press`, `release`,
`drag`, `scroll`, `focus`, `type`, `key`, `settle`, `advance`, `wait`, `screenshot`, `check`, `resize`, `appearance`, `windows`,
`frames`, `log`, `reload`), with `launch` (`program`, `arguments`, `watch`: starts an application, ending the one that runs) and
`close`. A tool answers with the text of the answer of `drive`, marked as an error when it failed; `screenshot` without a
`file` answers with the image. The program on the command line is the one the first tool starts. The files of the
applications are watched as with `drive --watch` (`--no-watch`, or `watch: false` in `launch`, leaves it to `reload`):
the assistant edits a file, and the next tool applies the change and says so.

## Recording a session

```
ikizama-gui --record session.drive app.iki
```

runs the application with its windows and writes what the user does in them as commands of `drive`, when it ends: a
click on an item by its selector (the button, not the mouse area inside it; `--at` when the press was off its center),
double clicks, drags by their distance, the wheel, the keys and the text typed, the windows resized, and `advance` for a
pause while the application had something to wait for (a timer, an animation). `ikizama-gui drive app.iki --script
session.drive` plays it again, `--to-test` makes a test of it. A drag is played again by its distance from the center
of the item; the item follows from the threshold of the drag, as in a test. The file has **every text typed as it is, the
passwords too**; what was pasted from the clipboard is not in it (`key Ctrl+V` pastes what `clipboard "<text>"` put there).

## The textual tree

The first view of an application is a text, not an image. There are two: the [accessibility
tree](accessibility.md#the-accessibility-tree) (U28), what a screen reader is told, one line per control, text and group,
which `ikizama-gui drive` and the MCP server show first and `ui::test::accessibilityTree()` gives; and the tree of the
items, one line per item with its type, for the layout and the drawing, which the tests show (`ui::test::tree()`,
`snapshotTree()`, `--dump-tree`, `tree --items`). The two have the same references. `dumpTree(item, options)`
(`src/items/treedump.h`) writes the tree of the items of an item (the root of a window: `scene->root()`).

```text
@1 Item [0,0 320x200]
  @2 Rectangle #card [16,16 200x120]
    @3 Text "Say \"hi\"\non two lines" [28,24 79.53x33.88]
    @4 Text "A text that does not fit in the card and is elided at its en…" [28,76 100x16.94] elided
    @5 Rectangle #hidden [16,16 10x10] hidden
      @6 Rectangle [17,17 2x2] hidden
    @7 Rectangle #clipped [316,16 10x10] disabled offscreen
  @8 Rectangle #turned [245,35 10x20]
```

Each line, indented by two spaces per level:

1. the **reference** `@n` of the item: unique in its window and never reused there while the window lives (an item that
   leaves and comes back gets a new one); left out for an item outside a window;
2. its **type** (`Item`, `Rectangle`, `Text`; its role is in the accessibility tree), or the class of the script
   when it extends an item (`class Button : ui::Rectangle` is a `Button`);
3. its **name** `#name`, when it has one (the `id` of a component);
4. its **text**, in double quotes, when it has one: `"`, `\` and the control characters escaped (`\"`, `\\`, `\n`, `\t`,
   `\xNN`), cut after `maximumText` characters (60 by default) with `…`;
5. its **rectangle in the window** `[x,y widthxheight]`, in logical units: the bounding box of the item once
   transformed (a rotated item gives the box around it);
6. its **states**: `hidden` (not visible, itself or an ancestor), `disabled` (itself or an ancestor), `offscreen` (it
   has a size but nothing of it is inside the window and the clips of its ancestors), then those of its type: `elided`
   for a text that does not show all of itself; of the input ([input.md](input.md)): `focused` (the active focus of the
   window), `visible-focus` (that focus came from the keyboard and is shown), `hovered`, `pressed` and `dragging` of a
   `MouseArea`, `dragging` or `flicking` of a `Flickable`, `pressed` of a `ScrollBar`; of a control (U21), the words
   of its `accessibleState` (`checked`, `partial`, `busy`) and its `accessibleValue` as `value=40`; U16: `state=open`, its current state
   ([states.md](states.md)).

**Numbers** are written as integers when they are whole, else with at most two decimals (`12`, `0.5`, `79.53`); colors
as `#rrggbb`, or `#rrggbbaa` when not opaque. The tree is the same on every machine when the fonts are (the profile of
the tests uses only the embedded and registered fonts).

**Options** (`TreeDumpOptions`):

- `references`: false leaves out the references, as in the snapshots;
- `onlyVisible`: leaves out the hidden items (with their children) and the offscreen ones (unless one of their children
  is shown);
- `properties`: adds the properties that are not their default, `name=value` after the states: of every item `z`,
  `opacity`, `scale`, `rotation`, `origin` (when it matters), `clip`, `layoutDirection`; of a `Rectangle` its `color`
  (or `gradient`), `radius`, `border`, `shadows`; of a `Text` its `color`, `size`, `weight`, `italic`, `wrap`,
  `maxLines`, `elide`, `align`; of the positioners and layouts their `spacing`, `padding`, `alignment`, `flow`,
  `columns`, `rows`, `rowSpacing`, `columnSpacing`; of the input `cursor`, `focusPolicy`, `focusScope`,
  `inputTransparent`, of a `MouseArea` `acceptedButtons` (when not the left one) and `hoverEnabled`, of a `Flickable`
  always `contentX`, `contentY`, `contentWidth`, `contentHeight`, of a `ScrollBar` its `orientation`; U15:
  `animating=opacity,x`, the properties that an animation moves (their values as they are drawn now,
  [animations.md](animations.md)); then, of every
  item, how its parent places it: its anchors
  (`anchors=fill:parent anchors.margins=8`) and its layout properties (`layout.fillWidth=true`), as in
  [layout.md](layout.md); then `bound=text,width`, the properties that a binding computes ([reactive.md](reactive.md)); last,
  `source=counter.ikui:12:5`, where an item made by a component is written (U18, `ikizamac --no-debug-info` leaves it
  out);
- `maximumText`: where the texts are cut.

```text
@1 Item [0,0 320x200]
  @2 Rectangle #card [16,16 200x120] clip=true color=#3366ff radius=8
    @3 Text "Say \"hi\"\no…" [28,24 79.53x33.88]
    @4 Text "A text tha…" [28,76 100x16.94] elided elide=end
  @8 Rectangle #turned [245,35 10x20] z=2 opacity=0.5 rotation=90 color=#ffffff
```

The C++ tests of the library compare trees before images: a tree says what is where and why, an image only that
something differs. Images (`tests/references/`) check what only pixels show.

## The simulated input

The input simulated by a test enters where the input of the system enters (U09, [input.md](input.md)): an
`InputEvent` of a window (`PointerInput`, `WheelInput`, `KeyInput`, `TextInput`, ...) given to
`Application::postInput()` goes through the queue of the VM thread to the router of the window, exactly as the
translated events of SDL do, so the hit test, the grabs, the filters of the Flickables, the hover and the focus are
the real ones. A test of the items without an application gives the same events to `scene.input().dispatch()`. The
events without a time take the time of the last frame (`Scene::advance()`): a test that flicks gives the times of its
moves and advances the frames itself, in virtual time.
