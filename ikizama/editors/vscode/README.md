# Ikizama for Visual Studio Code

Support for the [Ikizama](https://github.com/ikizama-lang/ikizama) language (`.iki` files, and the `.ikui` files of components):

- the language server `ikizama-lsp` (see `docs/tools.md` of the repository): completion (members after `p.`, names
  after `geo::`, visible names, keywords, files after `import "`), hover with types and documentation, go to
  definition, find references, highlights, outline and workspace symbols (`Ctrl+T`), signature help, rename, semantic
  colors, inlay hints of the inferred types, quick fixes, and the diagnostics while typing. Without `ikizama-lsp` the
  extension works as before, and says so once;
- the debugger `ikizama-dap` (T53): **F5** on a `.iki` file (or **Ikizama: Debug File**, also in the ▷ menu of the
  editor title) runs it under the debugger: breakpoints, also conditional, with a hit count, and logpoints
  (`sum is {sum}`); pause; step over, into and out (a step over or into that leaves a function first stops at its closing
  brace, with the value it returns at the top of the locals); the stack with the variables of each frame (locals, the captured
  variables, the globals; lists, maps and instances expanded); the debug console and the watches evaluate expressions
  and assignments (`x = 3`) in the frame selected; stop at runtime errors (the ones no `try` catches, or all). A
  `launch.json` configuration of type `ikizama`: `program` (or `target` and `project`), `stopOnEntry`, `libPaths`, `args` (T44b: `os::args()`), `permissions` (T69), `maxSteps`, `maxMemory`, `timeout` (T85), `debugAdapter` (T80: the runner of
  an application, e.g. `["ikizama-gui", "--dap"]`, which debugs the program with its own native modules);
- edit and continue (T53b): a `.iki` file saved while the program is paused is applied to it (or **Ikizama: Apply
  Changes**): the functions that changed run their new code from their next call, the values of the program live on.
  The frames that still run the old code show `(old code)`; **Restart Frame** (the context menu of the call stack)
  starts a frame again with the new code. A change that the running program cannot take (a signature, a class, a
  top-level variable, ...) is reported, with its diagnostic in the debug console, and nothing is applied;
- the fixes of the problems (T66): the light bulb (`Ctrl+.`) proposes what the compiler can write: the name meant by a
  misspelled one, a missing `;`, a conversion, the cases that a `match` leaves out, `export` in the file of a private name.
  Those that surely keep what the program means are preferred (**Auto Fix**); the others are only proposed. **Ikizama: Fix All
  Problems in the File** and **in the Workspace** apply all the safe ones, also to the files not saved, as **Source Action… >
  Fix all the problems with a safe fix** does for the file. To do it at each save (not by default), in `settings.json`:

  ```json
  "[ikizama]": { "editor.codeActionsOnSave": { "source.fixAll.ikizama": "explicit" } },
  "[ikui]": { "editor.codeActionsOnSave": { "source.fixAll.ikizama": "explicit" } }
  ```

- formatting (T52, T54): **Format Document**, **Format Selection** and format on save (on by default:
  `editor.formatOnSave` in the `[ikizama]` and `[ikui]` settings), done by the language server as `ikizama-dev fmt` does; the
  width and the indentation are the settings `ikizama.format.width` and `ikizama.format.indent`;
- the Test panel (T54): the `#[test]` functions of the files of the workspace (found by the language server, also while
  typing), with ▷ in the gutter of each one; run one, a file or all of them (`ikizama-dev test`): failures and errors
  with their message at the line of the assertion, the output of each test; the profile **Run and Update Snapshots**
  writes the snapshots that are new or different (`--bless`). The tests of a file that imports `ui` run in `ikizama-gui
  test` (U12), which uses the application without showing it: the output lists the screenshot and the tree that a
  failure leaves;
- syntax highlighting (TextMate grammar: keywords, types, strings with escapes, numbers, comments, loop labels
  `@outer`, qualified names `geo::area`, function declarations and calls);
- editing: comment toggling (`Ctrl+/`), bracket matching and auto-closing, indentation after `{`, words that include
  `::`, folding of `// region` / `// endregion`;
- snippets: `fun`, `if`, `ifelse`, `while`, `for`, `@loop`, `namespace`, `import`, `importas`; in the components `window`,
  `component`, `property`, `signal`, `object`, `for`, `if`, `on`;
- commands **Ikizama: Run File** (`Ctrl+F5`, also the ▷ button of the editor title) and **Ikizama: Compile File**:
  they save the file and run `ikizama-dev run` or `ikizamac` in a terminal, in the directory of the file. Runtime
  errors appear in the Problems panel (also the compilation errors when the language server is not running: with
  it, they come from the server);
- the profile of the time (T93): **Ikizama: Profile File** (also in the menu of the ▷ button), or **Profile the Executable of
  the Project**, runs the program, then opens the table of its functions and the tree of its calls in the viewer of VS Code,
  and shows beside each line its time with what it calls (in orange the lines that have 10% of the time or more themselves).
  The times follow the lines while the file is edited; **Hide the Times of the Profile** removes them, **Show the Times of the
  Profile in the Source** (on a `.cpuprofile` file, in the Explorer or open) shows them again;
- the panel **Ikizama Profile** (T94): **Profile File** opens it with the program that starts, and it follows the program while it runs: the
  memory in use and the work of the garbage collector in the time, the functions and the lines that spend the time, the lines and the types that
  allocate. At the end, dragging over the graph chooses a part of the time, and the tables are of it; a click on a function or a line
  opens the source, **Tree of the Calls** the viewer of VS Code. While a program is debugged, **Show the Memory of the Program** (in the toolbar
  of the debugger) opens the same panel, with the objects in use by type while it is paused. **Open in the Panel of the Profiles**
  shows a `.cpuprofile` or a `.heapprofile` file again;
- the frames of the applications of the GUI (U37): **Profile File** and **Profile the Executable of the Project** also run the programs that
  import `ui`, in `ikizama-gui`. While you use the application the panel draws its frames above the memory, the ones slower than the
  screen (16.7 ms) in red; a slow frame chosen in the graph or in the list says what made it slow: the handlers, the bindings, the elements
  and the tree of the calls, each a link to its line;
- the projects (T77c, `docs/projects.md` of the repository): in the folder of a `project.iki` the files see the libraries of
  their target from their sources, without a build: a change is seen at once, go to definition opens the source. **Tasks:
  Run Task** has `build`, `run` and `test` of each target (`ikizama-build`); the status bar shows the project and its
  executable (click to choose another one). **F5** on a file of the project debugs that executable, or the one whose main file is
  open; **Run File** on a main file runs its target. In both cases what changed is built first. The Test panel builds the
  libraries of a test before it runs. Commands **Ikizama: Build Project**, **Run the Executable of the Project**, **Debug
  the Executable of the Project**, **Select the Executable of the Project**. The projects are read by the language server:
  without it only `launch.json` (`"target": "app"`, `"project": "${workspaceFolder}"`) and `tasks.json` know them;
- the applications of the GUI (U11): a file that imports `ui` runs in `ikizama-gui` (**Run File**) and is debugged by
  `ikizama-gui --dap` (**Debug File**, F5: breakpoints in the handlers too); the declarations of the module `ui`,
  written by `ikizama-gui --write-natives`, go to the language server, so `ui::` has completion, hover and diagnostics;
  so do its libraries (`import controls;`), written by `ikizama-gui --write-libraries`;
- the components (`.ikui` files, U19): the same help as in the `.iki` files, and the completion of what an object can
  have: its properties (`width: `), groups (`anchors.`), handlers (`onClicked { }`), objects (`ui::Text { }`, the
  controls), the values of an enum; the rename of a property or of a signal renames its handlers too; formatting (on
  save, `[ikui]` settings), outline with the tree of the objects, breakpoints in the handlers; **Run File** shows the
  last component of the file in `ikizama-gui`, with the hot reload (U31: a change saved is seen in its window, with what
  the user did; `ikizama.gui.watch`);
- the preview of the components (U32): **Ikizama: Preview Component** (`Ctrl+K V`, or the button of the editor title of
  a `.ikui` file) opens a window of `ikizama-gui --preview` next to the editor, which follows the text as it is typed,
  not saved (a file that does not compile leaves the last good state, with its errors over it). The cursor in a
  component shows the object under it framed in the preview, on its tab and scrolled into view; **Alt+click** on an item
  of the preview puts the cursor on the object that made it. **Ikizama: Preview Another Component** (or a click on the
  status bar) shows another component of the file: those marked `#[ui::preview("Name", appearance = "dark")]` are the
  previews, examples of the others with the values of their trees. **Ikizama: Toggle the Design Mode of the Preview**
  runs nothing of the logic (no clicks reach the items, no timers, no animations): a click selects, the pointer shows
  the object under it. **Ikizama: Change the Appearance of the Preview**: light, dark, density, contrast.;
- the visual editor of the components (U36): **Ikizama: Open in the Visual Editor** (the button of the editor title of a
  `.ikui` file, or the Explorer) opens the views of **Ikizama Designer** in the activity bar, and the preview in design
  mode to show the component: **Structure** (the objects of the file; cut, copy, paste, duplicate, wrap, unwrap, id,
  delete, with their keys; drag an object onto another), **Palette** (the classes that can be objects, by category:
  inserted into the object selected with **+**, or dragged onto the Structure) and **Properties** (the values of the
  object selected, with an editor for each kind: numbers, checkboxes, texts, enums, colors with those of the theme,
  files; an expression opens in the text; the handlers, added with the cursor in them). The selection is the same in the
  Structure, at the cursor and in the preview (a click there selects). Every action is a change of the text, laid out by
  the formatter, undone by **Undo**; the text changed by hand is followed at once. The title of the Structure has Undo,
  Redo, the appearance and the size of the window of the preview. It needs the language server and `ikizama-gui`.

## The tools

The packages for a platform (`ikizama-<platform>-<version>.vsix`: Windows x64, Linux x64 and arm64, macOS arm64 and x64)
carry the tools: one `ikizama-dev` in `bin/`, which is also the language server (`ikizama-dev lsp`), the debugger
(`ikizama-dev dap`) and the compiler (`ikizama-dev compile`); nothing to set. The tools are looked up in this order: the
setting of the tool (`ikizama.languageServer.path`, `ikizama.debugAdapter.path`), `ikizama.toolsPath`, the bundled ones,
the `PATH`. The package without a platform (`ikizama-<version>.vsix`) has no tools: they come from the settings or the
`PATH`.

## Settings

| Setting | |
|---|---|
| `ikizama.toolsPath` | directory that contains `ikizamac`, `ikizama-dev`, `ikizama-lsp` and `ikizama-dap`; empty (default): the bundled tools, else the `PATH` |
| `ikizama.compilerArguments` | extra arguments, e.g. `["-W", "error"]` or `["-A", "W0001"]`; the warning options apply to the language server and the tests too |
| `ikizama.format.width` | the longest line written by the formatter (default 120) |
| `ikizama.format.indent` | the spaces of a level of indentation (default 4) |
| `ikizama.languageServer.enabled` | start the language server (default `true`) |
| `ikizama.languageServer.path` | the `ikizama-lsp` executable, when it is not in `ikizama.toolsPath` or the `PATH` |
| `ikizama.debugAdapter.path` | the `ikizama-dap` executable, when it is not in `ikizama.toolsPath` or the `PATH` |
| `ikizama.mcp.enabled` | (T87) offer the tools of Ikizama to the AI assistants of VS Code: the server `ikizama-mcp` (`docs/tools.md`) on the folders of the workspace (default `true`; VS Code asks before it starts it) |
| `ikizama.mcp.arguments` | what the programs run by the assistants may do: options of `ikizama-mcp` (`--allow-read=data`, `--timeout=30`); only in the settings of the user |
| `ikizama.debug.applyChangesOnSave` | apply the changes of a saved `.iki` file to the program paused in the debugger (default `true`) |
| `ikizama.libraryPaths` | directories of the compiled libraries (`.ikl`) imported by the programs (`--lib-path`); a library next to the file is found without them; the libraries of a project need nothing |
| `ikizama.natives` | declarations of the native modules of an application that embeds Ikizama (`.json` files written by its build with `ikizama_natives()`, or directories of them; `--natives`): its scripts compile, with completion and hover of its modules |
| `ikizama.permissions` | what the programs of **Run File**, of the debugger and of the tests may access: options of `ikizama-dev run` (`--allow-read=data`, `--allow-env=HOME`, `--allow-all`; nothing by default, the console always; relative paths against the folder of the file); a launch configuration can give its own `permissions` |
| `ikizama.run.maxSteps`, `ikizama.run.maxMemory`, `ikizama.run.timeout` | (T85) **Run File** stops a program above these limits: loop iterations and calls, the memory of its objects (`64M`), seconds; empty by default, no limit. A launch configuration has its own (`maxSteps`, `maxMemory`, `timeout`) |
| `ikizama.profile.arguments` | more options of **Profile File**: `--profile-calls` (every call measured, exact counts, slower), `--profile-interval=<ms>` (default 1) |
| `ikizama.debug.memory` | record the memory of the debugged programs, for **Show the Memory of the Program** (default `true`); `memory` in a launch configuration |
| `ikizama.debugAdapter.arguments` | the arguments of a debug adapter set by `ikizama.debugAdapter.path` that is not `ikizama-dap` (the runner of an application, e.g. `["--dap"]`) |
| `ikizama.gui.path` | the `ikizama-gui` executable (the runner of the applications of the GUI), when it is not in `ikizama.toolsPath`, next to the bundled tools or in the `PATH` |
| `ikizama.gui.watch` | **Run File** runs the applications of the GUI with the hot reload, `ikizama-gui --watch` (default `true`) |
| `ikizama.preview.arguments` | more arguments of `ikizama-gui --preview` (`["--appearance", "dark"]`; `["--headless"]`: no window, for the tests) |
| `ikizama.trace.server` | `off`, `messages`, `verbose`: the messages with the server in the output channel **Ikizama Language Server** |

The command **Ikizama: Restart Language Server** starts it again (also done when a setting above changes); its log is in
the output channel **Ikizama Language Server**.

Tasks can also be written in `tasks.json`:

```json
{ "type": "ikizama", "command": "run", "file": "${file}", "problemMatcher": ["$ikizama"] }
```

```json
{ "type": "ikizama", "command": "build", "target": "app", "project": "samples/shapes" }
```

(`command`: `build`, `run` or `test`; without `target`, all of them; `project`: the folder of the project, by default the one of
the workspace.)

## Install from the repository

`ikizama/editors/vscode/install-local.sh` (Linux, macOS) does everything: a Release build, the tools installed in
`out/install`, the package of this platform with its `ikizama-dev` packed into `out/ikizama-<platform>.vsix` and
installed with `code`.

By hand: the extension is plain JavaScript, with nothing to build; its only dependency is the LSP client
(`vscode-languageclient`, pinned in `package-lock.json`). Pack it into a `.vsix` file (CMake and npm: the script installs
the dependencies in the package) and install it:

```
cmake -P ikizama/editors/vscode/make-vsix.cmake   # writes ikizama-<version>.vsix in the current directory
code --install-extension ikizama-0.9.0.vsix
```

A package for a platform takes the `ikizama-dev` of a Release build of it (stripped), the shared libraries it needs (the
ICU DLLs on Windows) and the licenses of what it links:

```
cmake -DPLATFORM=linux-x64 -DTOOL=out/install/bin/ikizama-dev \
      -DLICENSES="out/build/linux-gcc-release/vcpkg_installed/x64-linux/share/icu/copyright;..." \
      -P ikizama/editors/vscode/make-vsix.cmake   # writes ikizama-linux-x64-<version>.vsix
```

The CI builds the five packages (job `packages`, artifacts `vscode-<platform>`). They are not published on the
Marketplace or Open VSX.

Then run **Developer: Reload Window**. Repeat both steps after changing the extension. A symbolic link in
`~/.vscode/extensions` is not enough: recent versions of VS Code load only the extensions registered by an
installation.

To develop it: `npm ci` in this directory, open it in VS Code and press `F5` (Extension Development Host, which loads it
from here).

## Tests

`ctest -R editors` checks that every JSON file is valid and that the keywords of the grammar are exactly those of
the scanner (`tests/editors/check_vscode.cmake`): adding a keyword to the language without updating the grammar fails
the test.

`npm test` (after `npm ci`) runs the end-to-end tests in a VS Code downloaded by `@vscode/test-electron` (into
`.vscode-test/`), with its own profile, the workspace `test/workspace`, the server given by `IKIZAMA_LSP` and the debug
adapter given by `IKIZAMA_DAP` and the `ikizama-dev` given by `IKIZAMA_DEV` (default: the ones of the same build or
installation): the server starts, diagnostics while typing, completion after `p.` and `geo::`, hover, definition,
signature help, symbols, rename, a quick fix and all the fixes of a file, a debug session (breakpoint, stack, evaluation), edit and continue (a change saved
while paused, a frame restarted), formatting, the Test panel (the tests found, all run, one at the cursor); then
without the server (the extension still works); then with `ikizama-dev` bundled in `bin/` and no setting (copied there for
the run: server, tests and debugger through it); then, when an `ikizama-gui` is found (`IKIZAMA_GUI`, default: the one
of the same build), the preview of the components headless (it follows the editor, the cursor, another component, design
mode). The CI runs them on Linux (under `xvfb`), Windows and macOS:

```
IKIZAMA_LSP=$PWD/out/build/linux-gcc-release/ikizama/src/apps/ikizama-lsp/ikizama-lsp \
    npm --prefix ikizama/editors/vscode test     # from the root of the repository
```
