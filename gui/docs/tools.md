# The tools of the GUI

`ikizama-gui` is the runner of the applications written with the GUI library (U11 of the plan,
[docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)): it runs them, debugs them in the editor and tells the other tools of
Ikizama about the module `ui`. The tools of the language (`ikizamac`, `ikizama`, `ikizama-dev`, `ikizama-lsp`,
`ikizama-dap`) are in [ikizama/docs/tools.md](../../ikizama/docs/tools.md); the guide of the library is
[guide.md](guide.md).

## Running an application

```
ikizama-gui [options] <app.iki | app.ikb> [arguments...]
```

- A `.iki` file is compiled with the modules it imports, the standard library and `ui`; a `.ikb` file compiled by
  `ikizamac` (with the declarations of `ui`, below) is loaded and checked by the verifier. The arguments after the file are
  the program's (`os::args()`).
- The top level of the program opens the windows and makes the items; then the application handles the events until its
  last window closes or the program calls `ui::quit()`. A program that ends without opening a window ends there.
- The output of the program (`io::println`) goes to stdout. The warnings of the compiler, the compile errors and the
  runtime errors go to stderr, rendered as `ikizama-dev run` renders them (no colors). A runtime error in a handler or a
  timer is printed with its stack trace and the application goes on.
- **Without a terminal** (started by a double click, a file manager, a desktop launcher) the errors are also shown in a
  window of the system: `--error-window auto` (the default; never headless), `always` or `never`.
- What the program may access outside the VM (the disk, the environment, the network, other processes) is granted by the
  options `--allow-read`, `--allow-write`, `--allow-env`, `--allow-net`, `--allow-run` and `--allow-all`, as for `ikizama`
  (nothing by default; the console is always allowed). U29: the program may always use the
  [folder of the application](desktop.md#the-folder-of-the-application) (`--data-folder <dir>` gives another one; headless
  it is a new temporary folder) and the files that the user chooses in a dialog of the system or drops on a window. The compiled libraries (`.ikl`) are found next to the program,
  in the folders of `--lib-path <dir>` (repeatable), of `IKIZAMA_PATH` and in `lib/ikizama` of the installation; the
  library of the controls (`import controls;`, [controls.md](controls.md)) is inside `ikizama-gui`, and comes after
  them.
- `--appearance <words>` is how the application looks at the start, as if the user had chosen it: `system`, `light` or
  `dark`, `compact`, `normal` or `touch`, an accent color (`#e11d48`, `teal`), `high-contrast` (U28: `normal-contrast` and
  `system-contrast`, `text-scale=1.5` and `system-text-scale`, [accessibility.md](accessibility.md); U15:
  `reduced-motion`) (`--appearance "dark compact"`). The program can change it (`ui::appearance()`).

### Hot reload: `--watch`

```
ikizama-gui --watch app.ikui
```

With `--watch` the files of the program (the main one, the modules and the components it imports) are read again five
times a second, and a change is seen in the windows that are open, without losing what the user did (U31). After each
reload a line on stderr tells what happened:

```
reloaded app.ikui: 1 object given the new values
reloaded util.iki: in place (format)
reloaded app.ikui: rebuilt (a component changed), 3 values kept
reloaded app.ikui: it does not compile (the errors are over the windows)
```

A change is applied in the first of these ways that fits it:

- **New values of literals** in a `.ikui` file (`width: 120.0;`, `text: "Save";`, `visible: false;`, also negative
  numbers): the objects made from those places get the new values at once, nothing compiled nor made again. An object whose
  use gives the property a value of its own (`Button { width: 150.0; }`) keeps it. The program is compiled a moment
  later and replaces the running one in place, so that the objects made afterwards have the new values too.
- **New bodies of functions** in `.iki` files: the functions get their new code (the edit and continue of the debugger,
  [ikizama/docs/embedding.md](../../ikizama/docs/embedding.md)), and every value of the program lives on: its variables,
  its models, its windows. The bindings are computed again, since they may call the new code; the code that already ran
  (the top level, a function that made the items) does not run again.
- **Anything else** (a component changed beyond its literals, the top-level code, a new variable or class, a changed
  signature): the program runs again in the same VM and in the same windows, and gets back what the user did:
  - the windows: the n-th window it opens is the n-th that was open, with the size the user gave it and its place (unless
    the program asks another size than before);
  - the values of the properties of the components that were written while the events ran (by the input, a handler or
    a timer; not those that a binding computes, nor those written by the top level), found by the place of their object
    in the tree (its class and `id` from the window, `0/Main[0]/Column[0]/Card#first[0]`) and their name, when they are
    simple values (numbers, text, true or false, values of enums, colors and the other immutable values of `ui`) and the
    new property has no binding and a value of the same kind;
  - the positions of the scrolling (`ui::Flickable` and what is made of it: lists, scroll views) and the item with the
    focus.
  The variables of the program, its models and the open popups and menus do not survive: they are made again.

When the program does not compile (or its top level fails when it runs again), the errors are printed on stderr and shown
over its windows, and the application goes on as it was; they go away with the next change that compiles. A program that
does not compile at the start opens its windows once it does. A program that runs the events itself (`ui::run()`) leaves
its loop for a rebuild: the code after `ui::run()` runs, then the program runs again.

`drive --watch` and the MCP server do the same before each command ([testing.md](testing.md#driving-an-application)).
Not with a `.ikb` file, nor under the debugger (`--dap`). **Run File** of VS Code runs the applications this way
(`ikizama.gui.watch`).

### The preview: `--preview`

```
ikizama-gui --preview [--component <name>] [--design] [--stdio] card.ikui
```

shows a component of a file in a window, and follows the changes of its files as `--watch` does (U32). The component is
the one the file shows when it runs (its last exported one), or the one of `--component`; any component of the file with
a base class can be shown, and an item gets a window of its size. A component that does not exist is the error E0267,
whose note lists those that do.

**Previews.** A component marked `#[ui::preview]` is an example of others, with the values of its tree; the attribute
gives its name in the list of the editor and, optionally, how the application looks while it is shown (the words of
`--appearance`):

```ikui
import ui;

component Card : ui::Rectangle {
    property title : string = "Card";

    width: 160.0;
    height: 48.0;
    radius: 8.0;
    color: if (ui::appearance().dark) ui::color("#1f2937") else ui::color("#f3f4f6");

    ui::Text {
        text: title;
        anchors.centerIn: parent;
        color: if (ui::appearance().dark) ui::color("white") else ui::color("#111827");
    }
}

#[ui::preview("Long titles", appearance = "dark")]
component LongTitles : ui::Column {
    spacing: 8.0;
    Card { title: "A title much too long for the card"; }
    Card { title: "Short"; }
}

export component Main : ui::Window {
    title: "Cards";
    width: 300.0;
    height: 200.0;
    Card { title: "One"; }
}
```

`ikizama-gui --preview --component LongTitles cards.ikui` shows the two cards, dark. A preview is an ordinary component: it
can make a model with data of its own, put the component in a window of a given size (its `width` and `height`), show it
in several states side by side; a program that runs the file is not changed by it (it shows `Main`).

**Live and design.** By default the component works as in the application: clicks, handlers, timers, animations;
**Alt+click** on an item says which object of the sources made it (to the editor, below). With `--design` nothing of the
logic runs once the component is made: no input reaches the items (a click selects an object, the pointer frames the one
under it, Esc selects the one around it), the timers of `ui::after()` and `ui::every()` never fire and the animations end
at once (the motion is reduced). The visual editor of VS Code shows the component so (U36,
[guide.md](guide.md#the-visual-editor)): the preview never changes the text, the editor does, and the preview follows it.
The objects are those of the component shown: an item inside a component that it uses
(a `Button`, a `Card` of the same file) is that use (`Main/Card`), as the editor sees it; to look inside `Card`, show
`Card`.

A file that does not compile goes on showing the last state that did, with its errors over the window, as `--watch`.

### The protocol of the preview

With `--stdio` the preview speaks with an editor (the extension of VS Code) on stdin and stdout: JSON-RPC 2.0 framed as
LSP and DAP (`Content-Length: <n>\r\n\r\n` then the JSON), and the preview ends with its input. What the program prints
goes to stderr, with the reports of the reloads. The positions in the sources are those of LSP (lines from 0, characters
in UTF-16 code units), the files absolute paths; a window is named by its id (`window`, the first one when it is left
out), the points and rectangles are in its logical units (`{"x", "y", "width", "height"}`). An object of the sources is:

```json
{"file": "/work/cards.ikui", "line": 24, "character": 4, "end": {"line": 24, "character": 26},
 "path": "Main/Card", "type": "Card", "window": 1, "rect": {"x": 0, "y": 0, "width": 160, "height": 48}}
```

`path` is the place of the object in its component (`Main/Column/Card#2`: the second `Card` there), the key of the
objects for the hot reload and the visual editor; `end` is there when the file parses.

| Request | Params | Result |
|---|---|---|
| `preview/setText` (a notification) | `file`, `text` (null: the text of the file again) | — the text of an editor, not saved; the reload follows |
| `preview/show` | `component`: a name, or null for the one of the file | null; the component is made again (`preview/reloaded` follows) |
| `preview/design` | `enabled` | null; the same |
| `preview/appearance` | `appearance`: words (`dark compact #e11d48`) | `appearance`: how it looks now, in the same words |
| `preview/components` | | `file`, `components` (`name`, `base`, `exported`, `line`, `preview`: `name`, `appearance`), `shown`, `design` |
| `preview/pick` | `x`, `y`, `window` | the object at the point, or null |
| `preview/select` | `file`, `line`, `character`; or `paths` (and `file`, the shown one by default); or nothing | `path` (the first), `paths` and `items` (`window`, `path`, `rect`): the items made by the innermost object of the source around the position, or by the objects of the paths, framed in the preview and shown (below); nothing clears |
| `preview/insertion` | `x`, `y`, `window`, or nothing | where an object dropped at the point would go: `parent` (an object), `kind` (`index` with `index`, `cell` with `row` and `column`, `position` with `position`), `highlight` (shown), and in the text: `place` (a place of [designer.md](designer.md#the-operations)) and `values` (`x` and `y` of a point, `layout.row` and `layout.column` of a cell); nothing clears |
| `preview/resize` | `width`, `height`, `window` | null; the window takes the size |
| `preview/pointer` | `kind` (`press`, `move`, `release`), `x`, `y`, `modifiers` (`["ctrl", "shift"]`), `window` | null; the input of the pointer as if it came from the window (the tests, the recorded sessions) |
| `preview/key` | `key` (`Escape`, `Ctrl+D`), `modifiers`, `window` | null; a key pressed and released in the window (the tests) |
| `preview/tree` | `properties` | `tree`: the textual tree of the windows ([testing.md](testing.md)) |
| `preview/quit` | | null; the preview ends |

An object selected from the editor is shown: the pages of the `ui::StackLayout`s around it are chosen, through what
chooses them when the page is a binding of a property (`currentIndex: tabs.currentIndex;`: the `TabBar` goes to its tab,
and the binding stays), else the page itself; then the views around it scroll to it.

The preview tells:

- `preview/reloaded` after the start and after each reload: what `preview/components` answers, with `kind` (`started`,
  `patched`, `inPlace`, `rebuilt`, `failed`), `summary` (the line of `--watch`) and `errors` (the diagnostics, rendered,
  of a program that does not compile);
- `preview/selected`: `object`, the object chosen in the window (Alt+click, a click in design mode), or null; `objects`,
  the paths of all those selected.

An error is `-32601` (no such method), `-32602` (wrong params), `-32002` (nothing to answer yet: no window is open).

### The profile of an application

```
ikizama-gui --profile prices.cpuprofile [--profile-memory prices.heapprofile] prices.ikui
```

`--profile <file>` (U37) tells why a window is not smooth. It records where the program spends its time, as `ikizama-dev run
--profile` does (the same file, options and summary: [The profile of the
time](../../ikizama/docs/tools.md#the-profile-of-the-time)), and **the frames**: a screen of 60 Hz shows one every 16.7 ms, and
one that takes longer is late. For each of those the profile says what the program did for it. The application runs as always;
at its end the files are written and the summary goes to stderr, the frames first:

```
frames: 1482, 39 slower than 16.7 ms

  33.4 ms  after 3847 ms: timers 29.1 ms, scene 4.2 ms
      23.7 ms  binding Text.text  prices.ikui:40
       4.9 ms  elements Column.for (91 times)  prices.ikui:50
       0.3 ms  timer  prices.ikui:56

  ... and 34 more slow frames
```

The first line of a frame is its time and its parts; then what took it, each with its place in the source and the time that is
its own (a handler without the bindings it made evaluate, an element without its bindings), the largest first:

| | |
|---|---|
| `start` | the top level of the program, in the first frame |
| `handler Button.onClicked`, `change`, `timer` | a function of the program called by a signal or a key, by the change of a property, by `ui::after()` or `ui::every()` |
| `binding Text.text` | the value of a property computed again; `Column.for` and `Column.if` are the elements and the condition of a `for` and of an `if` |
| `elements Column.for` | the items made by a `for`, an `if` or the rows of a view |
| `state` | a condition, a value or a transition of the [states](states.md) |

The two threads of an application work at the same time (one runs the program and the layout, the other draws), so the time of a
frame is the one of the slower of the two; `drawing` says that it was the second one, and its parts are then those of
[performance.md](performance.md). The parts of the first: `events` (the input and its handlers), `timers`, `animations`,
`bindings`, `layout`, `scene` (what changed, told to the thread that draws). A binding is evaluated in the part that needs its value
first: often the handler or the timer that changed what it reads. The wait for the screen is in neither.

- `--profile-memory <file>` records who allocates and the garbage collector
  ([The profile of the memory](../../ikizama/docs/tools.md#the-profile-of-the-memory)), whose pauses are inside the frames too.
- `--profile-live <file>` appends the profile so far to a file while the application runs, about twice a second, when it is about to wait
  (never in the middle of a frame): what the editors draw.
- `--profile-calls` and `--profile-interval <ms>` as for `ikizama-dev run`; with every call measured the frames have no tree of
  the calls.
- Measuring costs a little: about 0.2 µs each time the application calls the program, about a third more time in a frame that
  evaluates 30,000 bindings, hardly anything in the others.
- It is not for `--dap` nor `--preview`. With `--watch` the profile goes on through the changes.

In VS Code **Ikizama: Profile File** does it all: the panel **Ikizama Profile** draws the frames above the memory while the
application is used, the slow ones in red, and a slow frame chosen (in the graph or in the list) shows what the program did for it and the tree
of its calls, each a link to the source. Between two actions of a session the command
[`frames`](testing.md#driving-an-application) of `drive` gives the same summary.

**In the file**: the member `ikizama` of the `.cpuprofile`, and each line of `--profile-live`, have a member `frames` (the times in
microseconds; in the lines, only the frames that are new):

| Member | |
|---|---|
| `budget` | the time of a frame of the screen, 16666 |
| `time`, `vm`, `main`, `drawn` | a column each, a value per frame: when its work began, the time on the thread of the program and on the one that draws, 1 when it was drawn (0: long work that changed nothing to draw) |
| `slowCount` | how many were slower than `budget` |
| `slow` | their details (at most 300, the slowest): `time`, `drawn`, `vm`, `main`, the parts `vmParts` and `mainParts`, `work` (`kind`, `name`, `count`, `self`, `total`, `file`, `path`, `line`) and `calls`, the tree of the functions that ran (`name`, `self`, `total`, `file`, `path`, `line`, `calls`) |

### Headless

```
ikizama-gui --headless --frames 60 --dump-tree --screenshot app.png app.iki
```

- `--headless` opens no window of the system: each window draws into an offscreen target of its size, and the time is
  virtual, one frame per iteration at 60 frames a second, so two runs give the same frames and fire the same timers. Only
  the embedded fonts are used (the system fonts would differ from machine to machine), and the GPU only when pixels are
  asked for.
- `--system-fonts`, headless, uses the fonts of the system too: without it only Inter, embedded, draws the texts, the same
  on every machine, and what it has not (Japanese, Arabic, ...) is an empty box. A window of the system always has them.
- `--frames <n>` ends the application after n frames (headless: n iterations; with windows, n frames drawn).
- `--dump-tree` writes the textual tree of each window to stdout when the window goes (closed by the user, or open when
  the application ends); `--dump-tree=properties` adds the properties that are not their default. Its format is in
  [testing.md](testing.md).
- `--screenshot <png>` (headless only) writes the last frame of each window open at the end into a PNG file; the second
  window goes into `<name>-2.png`, the third into `<name>-3.png`, ... `--scale <s>` draws the windows with more pixels
  (2 for a screen at 200%). It needs a GPU device (lavapipe, the software Vulkan of Mesa, is enough).

### The tests of an application

```
ikizama-gui test [--bless] [--only <function>] [--format json] ... <app.iki | directory>
```

runs the `#[test]` functions, which use the application with `ui::test` (clicks, keys, time, snapshots), headless:
[testing.md](testing.md).

### Driving an application from outside

```
ikizama-gui drive [--script <file> [--to-test <test.iki>]] [--json] [--window] <app.iki> [-- arguments...]
ikizama-gui mcp [app.iki]
ikizama-gui --record <session.drive> <app.iki>
```

`drive` runs the application headless and in virtual time, and takes commands on stdin (`tree`, `click "Save"`, `type
"hello"`, `check`, `screenshot shot.png --annotate`, ...), an answer for each, with what the command changed in the
tree; `--script` runs a file of commands and prints the transcript, `--to-test` writes it as a test. `mcp` is a server
of the Model Context Protocol whose tools are those commands, for an assistant (`claude mcp add ikizama-gui --
ikizama-gui mcp`). `--record` writes what the user does in the windows as commands that `drive --script` plays again.
All of them in [testing.md](testing.md), from "Checking the layout".

### Exit codes

| Code | |
|---|---|
| 0 | the application ended (its last window closed, `ui::quit()`, the frames of `--frames`) |
| n | the code given to `ui::quit(n)` or `os::exit(n)` |
| 1 | the program has compilation errors, or none of its windows could be opened (the reason is on stderr) |
| 2 | a runtime error of the top level |
| 3 | the `.ikb` file is not a valid program |
| 4 | a compiled library the program imports is missing or incompatible |
| 64 | wrong command line (`--watch` with a `.ikb` file) |
| 66 | the program cannot be read |
| 73 | a screenshot could not be written (no window open at the end, no GPU device, a file not writable), or the recording of `--record`, or a profile |

## The other tools and the module `ui`

The module `ui` lives in `ikizama-gui`, not in the standard library: `ikizamac`, `ikizama-lsp` and `ikizama-dap` learn
it from its **declarations** (T80, [ikizama/docs/embedding.md](../../ikizama/docs/embedding.md)), a JSON file with the
classes, functions, enums, documentation and metadata of the module:

```
ikizama-gui --write-natives ui.json            # - for stdout
ikizamac --natives ui.json app.iki             # app.ikb, which ikizama-gui runs
ikizama-lsp --natives ui.json
```

The build writes them next to the runner (`out/build/<preset>/gui/apps/ikizama-gui/natives/ui.json`) and `cmake
--install` puts them in `share/ikizama/natives`, where the installed tools find them without `--natives`. The extension of
VS Code writes them with the `ikizama-gui` it finds and gives them to the language server. In the same way
`ikizama-gui --write-libraries <dir>` writes the compiled library of the controls for the `--lib-path` of these tools
([controls.md](controls.md)).

## Editing components

With those declarations and libraries the language server helps in the `.ikui` files as in the `.iki` ones (U19):
completion of what an object can have (its properties, groups, handlers and children, the values of an enum), hover with
the documentation (of the controls too: their compiled library carries it), definition, references, outline, rename (a
signal with its handlers), diagnostics while typing. `ikizama-dev fmt` and the language server format them: a member per
line, and an object, a handler or a condition written on one line stays there while it fits. For the visual editor the
language server also answers the requests `ikui/designer/...`: the objects of a file, the properties of an object for
a panel, the palette, and the operations of the editor as edits of the text ([designer.md](designer.md)). The details are in
[ikizama/docs/tools.md](../../ikizama/docs/tools.md), the extension of VS Code has all of it with **Run File** and
**Debug File**.

## Debugging: `ikizama-gui --dap`

`ikizama-gui --dap` is the debug adapter of the applications: it speaks the Debug Adapter Protocol on stdin and stdout,
like `ikizama-dap`, and runs the program (or the `target` of a project) of the `launch` request in an application with its windows (the debugger is the
one of the language: breakpoints with conditions and logpoints, steps, the variables, evaluations).
The handlers and the timers stop at the breakpoints like the top level: a click on a button stops at the line of its
handler, while the window keeps its last frame. Stopping the session closes the application, and closing the
application ends the session. `--lib-path` and the `--allow-*` options apply; `--headless` too (the tests).

In VS Code nothing is to be set: **Run File** and **Debug File** use `ikizama-gui` for the components (`.ikui`) and for
the files that import `ui` (the setting `ikizama.gui.path`, else `ikizama-gui` in `ikizama.toolsPath`, else the `PATH`). In a `launch.json`:

```json
{"type": "ikizama", "request": "launch", "name": "App", "program": "${workspaceFolder}/app.iki",
 "debugAdapter": ["ikizama-gui", "--dap"]}
```

## The demos

Without a program, `ikizama-gui` shows the demos of the library, for its development: `--demo cards` (the default: the
renderer and the text; `--windows <n>`, `--animate`), `--demo layout` (anchors and layouts, `--rtl` mirrors them) and
`--demo input` (the pointer, the keyboard, the focus, scrolling); see [README.md](../README.md).

## Reference

```
Usage: ikizama-gui [options] <app.iki | app.ikb> [arguments...]
       ikizama-gui test [options] <app.iki | directory>
       ikizama-gui --dap | --write-natives <file> | --write-libraries <dir> | --demo <name>
```

`ikizama-gui --help` lists every option.
