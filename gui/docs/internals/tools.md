# The tools of the GUI (`gui/apps`, `gui/src/testing`, `gui/src/preview`)

Notes for who works on the runner, the tests, the preview, the visual editor and the profile: how it is made and what
a change must not forget. The tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `previewobjects.h`: The objects of the files of components, as the preview finds them: their places in the text and
  in the window.
- `previewselection.cpp`: The preview in design mode: the objects selected, the places where one can be inserted, what
  is drawn over the component.

## The runner

- U11: the runner `gui/apps/ikizama-gui` ([gui/docs/tools.md](../tools.md)): `.iki` or `.ikb` (`ScriptLogic`
  loads it), the options of `ikizama` (`--lib-path`, `--allow-*`, `--version`), `--headless --frames <n>` (headless:
  embedded fonts only), `--dump-tree[=properties]` (`ScriptOptions::onTree`), `--screenshot <png>` (headless only,
  `render/imagefile.h`), the exit codes of `driver/exitcodes.h`, diagnostics rendered like `ikizama-dev run` and in a
  window without a terminal (`--error-window`, `platform/terminal.h`), `--write-natives <file>` (the build writes
  `gui/apps/ikizama-gui/natives/ui.json`, installed into `share/ikizama/natives`), `--dap` (`module/debugrunner.h`:
  `dap::Session` with `Options::prepare`/`afterTopLevel`/`stop`; the program runs on the VM thread with the session's
  VM, its handlers stop at the breakpoints; `Application::requestQuit()` from any thread). The guide
  `gui/docs/guide.md` (every ```` ```ikizama ```` block run headless by `GuideTests`), `gui/docs/reference.md` written
  from the declarations by `moduleReference()` (`ReferenceTests`, `IKIZAMA_BLESS=1`); e2e in `gui/tests/e2e`
  (`gui_e2e_*`, the `check.cmake` of the language); examples (U18: `.ikui`) `stopwatch.ikui`, `palette.ikui`. VS Code:
  Run/Debug File use `ikizama-gui` for the files that import `ui` (`ikizama.gui.path`), its declarations go to the
  language server.

## The tests of the applications

- U12: the tests of the applications ([gui/docs/testing.md](../testing.md)): `ikizama-gui test <file|dir>` runs
  the `#[test]` functions; `gui/src/testing/` (namespace `ikizama::gui::apptest`): `selector.h` (`button "Save"`,
  `#name`, `>>`, `:nth(2)`; the candidates in the messages), `appdriver.h` (`AppDriver`, on the VM thread: input given
  to the router an event per frame, `settle()`, `waitFor()`; `DriveError`; `applyTestProfile()`), `testsession.h`
  (snapshots, images with a tolerance `imagecompare.h`, the files of a failure in `<file>.failures/<test>/`),
  `testrunner.h` (an `Application` per test, a watchdog for `--timeout`); the module's class `ui::test`
  (`module/testing.cpp`, static functions only). The test runs inside `Logic::start()`: `VmThread::step()` handles the
  events up to the next tick, `capture()`/`resize()` run on the main thread through `FrameExchange::callMain()`; the
  GPU device is made at the first capture (`ApplicationOptions::gpuOnDemand`). A window closed by one of its own
  handlers keeps its scene until the event ends (`m_closedScenes`). The tree shows the class of the script
  (`Item::shownType()`). Tests in Ikizama in `gui/tests/apps/` (CTest `gui_app_tests`, snapshots next to them); the
  programs with tests of `guide.md`/`testing.md` run in `GuideTests`.

## An application driven from outside

- U12b: an application driven from outside ([gui/docs/testing.md](../testing.md), from "Checking the layout"):
  `ikizama-gui drive app.iki` (commands on stdin, an answer each with the changes of the tree; `--json`, `--script
  <file>` prints the transcript, `--to-test` writes a `#[test]`, `--window` mirror windows), `ikizama-gui mcp
  [app.iki]` (MCP server, newline-delimited JSON-RPC on stdio, the commands as tools + `launch`/`close`), `ikizama-gui
  --record <file> app.iki` (the user's input as drive commands); in `gui/src/testing/`: `drivecommand.h` (parsing,
  `driveStatement()`), `drivesession.h` (one command on the VM thread → `DriveResponse`), `treechanges.h`,
  `layoutcheck.h` (`check`, `ui::test::checkLayout()`: cut, elided, overlap, covered, outside, empty, small, tab),
  `annotate.h`, `driverunner.h`, `mcpserver.h`, `recorder.h` (`Logic::beforeInput()`), `selectorFor()` in
  `selector.h`.
- Tests `drivetests.cpp`, e2e `gui_e2e_drive_*` (transcripts, `IKIZAMA_BLESS=1 ctest -R gui_e2e`). **Trying a GUI
  change**: run the program with `out/build/<preset>/gui/apps/ikizama-gui/ikizama-gui drive --no-gpu app.iki` from
  Bash, giving the commands on stdin (`printf 'tree\nclick "Save"\ncheck\n' | ikizama-gui drive app.iki`) or in a file
  with `--script`; `screenshot out.png --annotate` (needs a GPU device:
  `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json`) and look at the PNG; or the MCP server when it is
  configured.

## Random input

- `gui/tests/random` — T91: random input to the examples through `drive` (CTest `gui_random_input`, label `long`;
  `IKIZAMA_RANDOM_INPUT=<first>-<last>`: other seeds), run twice: no error, and the same answers.

## The hot reload

- U31: the hot reload ([gui/docs/tools.md](../tools.md), "Hot reload"): `module/hotreload.h` (`HotReload`: the
  files that the compilation read, remembered by its `Loader` (missing ones too), read again by a background timer
  (`watch()`) or before each command; `ReloadReport` Patched/InPlace/Rebuilt/Failed). DU15's fast way, `patch()`: the
  tokens of the old and new `.ikui` differ only in literals that are the whole value of `name: literal;` → written to
  the objects whose `ScriptItem::origins` name that place (`componentObjectPaths()` of `component.h`, the paths in
  source order, also used by the compiler's `Builder`; the root of a window component has its origin too, `$object` is
  not skipped for `this`), unless an outer origin assigns the same property; `confirm()` compiles after
  `CONFIRM_DELAY` and reloads in place. Only `.iki` function bodies → `embed::Vm::reload()` in place
  (`Reloaded::topLevel` → rebuild) and `ReactiveGraph::reevaluateBindings()`. Else a rebuild in the same VM:
  `capture()` (the `PropertyData::written` values of the ui::Property fields of the components, set by `set`/`$input`
  while `UiModule::recordingWrites()`, of simple kinds; the scroll of the Flickables; the focus; by item place
  `0/Main[0]/Column[0]/Card#id[0]`), `UiModule::releaseProgram()`, `Scene::resetRoot()`, `adoptWindows()` (the n-th
  `ui::Window` made takes the n-th old window; sizes only remembered, `askedSize()`), `vm.run()`, `restore()` (before
  `ui::run()`'s loop through `UiModule::setBeforeEvents()`). Never inside an event: it leaves the loop
  (`VmThread::leaveEventLoop()`, `rebuildPending()`) and `ScriptLogic` runs the events itself with `watch`
  (`ScriptOptions::watch`/`loader`/`onReload`). Errors in the overlay of the scenes. `ikizama-gui --watch`, `drive
  --watch` and `reload` (U0017), MCP (`watch` on by default, tool `reload`). Embed: `Program::paths()`,
  `Vm::context()`.
- Tests `hotreloadtests.cpp` (files in memory), `DriveWatchTests`.

## The preview of the components

- U32: the preview of the components ([gui/docs/tools.md](../tools.md), "The preview"): `ikizama-gui --preview
  [--component <name>] [--design] [--stdio] file.ikui`, `gui/src/preview/preview.h` (`PreviewLogic`: the program
  through `HotReload` with `CompilerOptions::shownComponent` (the compiler's `showComponent()` shows that one, E0267
  otherwise; set with `embed::Vm::setCompilerOptions()`), `embed::Program::components()` with their attributes, the
  module attribute `#[ui::preview(name, appearance = ...)]` on a component; design mode: `Logic::takeInput()` takes
  the input before the router (a click selects, Alt+click in live mode), `UiModule::setDesign()` (the timers of
  `ui::after`/`every` never start), the motion reduced; the selection is drawn in `Scene::overlay()`; the objects are
  those of the component shown (the origins whose path starts with it), found by `ItemAttachment::sources()`, a cursor
  position by parsing the text (`componentObjectPaths()`). The protocol: JSON-RPC framed as LSP, `preview/*` requests,
  notifications `preview/reloaded` and `preview/selected`; messages from another thread through `VmThread::postCall()`
  (an `events::Call` per call, in order: a call that rebuilds leaves the loop first). VS Code:
  `editors/vscode/preview.js` (**Ikizama: Preview Component**, the text not saved as `preview/setText`, cursor ↔
  object), Run File with `--watch` (`ikizama.gui.watch`); its e2e run `gui` needs an `ikizama-gui` (`IKIZAMA_GUI`,
  default the one of the same build). Tests `previewtests.cpp`, `gui_e2e_preview_*`,
  `EmbedTests.componentsOfAFileAndTheOneShown`. An object selected from the editor is shown
  (`PreviewLogic::reveal()`): the page of a `StackLayout` chosen through the source of its binding
  (`ReactiveGraph::bindingSources()`: the `TabBar` follows), then `revealInAncestors()`.

## The core of the visual editor

- U35: the core of the visual editor ([gui/docs/designer.md](../designer.md)), in the compiler: `designer.h`
  (`designer::apply()`: an `Operation` (insert, remove, move, setProperty, removeProperty, setId, wrap, unwrap,
  duplicate) on the objects of `SemanticModel::components()`, named by `TreeObject::path` (the
  `componentObjectPaths()` key), → the whole new text: a `Rewrite` of replacements that never overlap (a reformat
  absorbs those inside it; a mark follows the object made through the formatter by its token), member `Extent`s with
  their comments, what is written laid out by `formatMembers()` at the column of its place (a one-line object or a
  block without braces laid out again); refused with the reason, also where the file has a syntax error; `lineEdits()`
  (the line diff, also of the formatting of the LSP), `readOperation()` (the JSON)); the language server answers
  `ikui/designer/model`, `properties`, `palette`, `apply` (`src/core/lsp/src/designer.cpp`; `apply` compiles the new
  text and refuses an operation that adds an error; capability `experimental.ikuiDesigner`). The semantic model has
  the module attributes of the declarations (`SymbolInfo::attributes`, also of the compiled libraries: the compiler
  keeps them under the tokens it makes), `SymbolInfo::palette` and `Member::metadata` (`PropertyMetadata` of the host,
  or the attribute of the module named by `NativeComponents::metadata`/`palette`, in the declarations JSON).
- Tests: `tests/designer/*.ikui` + `.ops` → `.expected` (`DesignerTests.Cases`, `IKIZAMA_BLESS=1`; random operations,
  more with `IKIZAMA_FUZZ_ALL=1`), the LSP session `components_designer`, `gui/tests/designertests.cpp` (the real
  controls, the counter changed and run).

## The visual editor in VS Code

- U36: the visual editor in VS Code ([gui/docs/guide.md](../guide.md) "The visual editor", designer.md "The
  editor in VS Code"): `editors/vscode/designer.js` (the container **Ikizama Designer**: Structure and Palette tree
  views, with drag and drop from the palette and between the objects, Properties a webview; the selection is a list of
  paths shared by the tree, the cursor and the preview; every action is `ikui/designer/apply`, its edit applied by
  `editor.edit()` with the undo stops of one change, a chain of operations being one undo; `preview.flush()` sends the
  text at once). The preview in design mode only shows the component and selects (**nothing is edited in its window**:
  dragging, handles and placing there were tried and removed at the user's request); for the editor `preview/select`
  takes `paths`, `preview/insertion` gives the `place` in the text (`containerOf()`, `writtenIndex()`) and `values`,
  `preview/resize`, and `preview/pointer`/`preview/key` give input for the tests. In the core: `setProperty` with
  `Operation::values` (one change), `addHandler` (the parameters of the signal); the language server writes the
  numbers of `values` as the types of their properties, and `properties` gives `choices` (the values of an enum),
  `suggestions` (the properties of the exported constants of the libraries with the same type: the theme) and the
  `parameters` of the handlers.
- Tests: `PreviewTests.TheCanvasOfTheVisualEditor`, `tests/designer/handlers`,
  `DesignerTests.ThePanelOfThePropertiesHasTheChoices`, e2e `gui_e2e_preview_design_session`, the extension's `gui`
  run (`designer`; `IKIZAMA_TEST_SUITES=gui` runs only it).

## The profile of the applications

- U37: the profile of the applications ([gui/docs/tools.md](../tools.md), "The profile of an application"):
  `ikizama-gui --profile`, `--profile-memory`, `--profile-live` (`driver::ProfileArguments`), the command `frames` of
  `drive`/MCP. `module/frames.h` (`FrameRecorder`, a `FrameWatch` of `window/profile.h`:
  `ApplicationOptions::profile.watch` and `UiModule::setFrames()`): the frames slower than 16.67 ms with their
  `FrameWork` (kind, name, place, `self`/`total`) and the tree of the calls (`FrameCall`, from the samples of the VM's
  profile of that frame); `framesText()`, `framesJson()` (the member `frames` of the `.cpuprofile` and of the live
  lines). **Every call that the module makes into the program is inside a `module::Work`** (`call()` and
  `callConstant()` have it; one made another way needs its own), with the owner and the name that say what it is;
  without a recorder it is the test of a pointer (`PerformanceTests`: nothing allocated). The work of the VM thread is
  counted between two waits (`VmThread::beginWork()`/`endWork()`: the events go into the next frame; 50 ms without
  work closes it, tick 0), what the logic does outside of the events in a `VmThread::Work`; a program is run by
  `UiModule::run()`, not by `vm.run()`, and changed in place with `forgetFrames()` after. `ui::run` is declared
  `waits`; `embed::Vm::profileApplication()` around each wait makes the rest work. The live lines are written only
  when the thread is about to wait (`FrameRecorder::setOnProgress()`). In VS Code the frames are the first chart of
  `media/profile.js`.
- Tests: `gui/tests/profiletests.cpp`, `gui_e2e_profile*`, the extension's `gui` run (`profile`).
