# Ikizama GUI — Work plan of the widget graphics library

> Plan **dedicated** to the widget graphics library of Ikizama (the task T60 of [PLAN.md](PLAN.md), requested
> by the user on 28/11/2026, designed on 30/11/2026 and divided into tasks on 01/12/2026). Like the plan of the language it is the source
> of truth of its project; everything (this plan, code, comments, documentation in `gui/docs/`,
> commit messages) follows D8 and is in English. Every task is designed for a new chat: *"Run the task Uxx of
> docs/GUI-PLAN.md"*. The tasks of the GUI have the prefix **U**; a U task can depend on a T task of the language
> (column "Depends on").
>
> **When.** After the **version 0.1** of the language (T81, decision of the user of 07/12/2026; before it was after the 1.0,
> T59): the 0.1 contains everything of Ikizama that the U tasks use, and after it the syntax of the `.iki` files no longer changes, so
> the API of the library does not chase the syntax. From U01 to U36 no other work on the language is needed beyond the one
> foreseen here (the frontend of the `.ikui` files, U17–U19, and the core of the designer, U35); only U34 (the GUI 1.0) waits for the 1.0 of the language (T59). Until
> the 0.1 this plan is not executed.
>
> **Version.** Decision of the user of 31/12/2026: the first public version is the **0.9.0**, the same number for the language and for this
> library ([PLAN.md](PLAN.md), "Version 1.0"). U34 stays the task of the 1.0 of the GUI.
>
> **Paths.** The paths that begin with `gui/` or `ikizama/` are relative to the root of the repository.

---

## Progress

| #     | Task                                                                           | Stage  | Depends on               | Status |
|-------|--------------------------------------------------------------------------------|--------|--------------------------|--------|
| U01   | Project `gui/`: CMake, vcpkg feature, presets, CI on the three platforms       | 1      | T81                      | [x]    |
| U02   | Window, main/render thread and thread of the VM, frame loop, headless          | 1      | U01                      | [x]    |
| U03   | Renderer: SDF box shader, batches, clip, HiDPI, image tests                    | 1      | U02                      | [x]    |
| U04   | Text: fonts, fallback, shaping, bidi, line breaking, glyph atlas               | 1      | U03                      | [x]    |
| U07   | Tree of the items, Rectangle and Text, scene graph towards the render thread   | 1      | U04                      | [x]    |
| U08   | Layout: anchors, Row, Column, Grid, flex                                       | 1      | U07                      | [x]    |
| U09   | Input: hit testing, mouse, wheel, keyboard, focus, MouseArea, Flickable        | 1      | U07                      | [x]    |
| U10   | Native module `ui`: imperative API from Ikizama                                | 1      | U08, U09, T78a, T79      | [x]    |
| U11   | Executable `ikizama-gui`, guide of the GUI, first examples                     | 1      | U10, T80                 | [x]    |
| U12   | Tests of the applications: simulated input, waits, reference images            | 1      | U11, T44f                | [x]    |
| U12b  | Driving an app from outside: `drive`, MCP server, checks of the layout         | 1      | U12                      | [x]    |
| U13   | Reactive core in C++: properties, push-pull graph of the bindings              | 1      | U07                      | [x]    |
| U14   | Properties, bindings and signals from Ikizama (dependencies at run time)       | 1      | U10, U13, T78b, T79, T47 | [x]    |
| U17   | `.ikui` files: syntax and parser                                               | 1      | U14                      | [x]    |
| U18   | `.ikui` files: analysis, static dependencies of the bindings, generation       | 1      | U17, T78c                | [x]    |
| U20   | Theme (light/dark, accent, density) and structure of the library of the controls | 1    | U18                      | [x]    |
| U21   | Basic controls in Ikizama                                                      | 1      | U20, U12b                | [x]    |
| U22   | Native text field: TextField, TextArea, IME, selection, undo                   | 2      | U20                      | [x]    |
| U19   | `.ikui` files in the tools: semantic model, LSP, TextMate, formatter           | 2      | U18, T52, T54, T80       | [x]    |
| U05   | Images, SVG, paths, offscreen layers and effects (and their items)             | 2      | U03, U10                 | [x]    |
| U06   | Benchmark of the renderer and performance goals                                | 2      | U04, U05                 | [x]    |
| U15   | Native animations and `behavior` (also in the `.ikui` files)                   | 2      | U14, U19                 | [x]    |
| U21b  | `TabBar` that scrolls: wheel, arrows at the edges, chosen tab in view          | 2      | U21, U15                 | [x]    |
| U16   | States and transitions (also in the `.ikui` files)                             | 2      | U15                      | [x]    |
| U23   | Typed models, virtualized ListView/GridView/TableView                          | 2      | U20, T78b                | [x]    |
| U23b  | `TreeView`: tree model, rows that open, keyboard                               | 2      | U23                      | [x]    |
| U24   | Several windows, popups, dialogs, native file dialogs                          | 2      | U21                      | [x]    |
| U25   | Actions, shortcuts, context menus, menu bar (native on macOS)                  | 2      | U24                      | [x]    |
| U31   | Hot reload of the `.ikui` files and of the scripts in a live window            | 3      | U18, T53b                | [x]    |
| U32   | Preview of the components in VS Code                                           | 3      | U31, U19, T78a, T80      | [x]    |
| U35   | Core of the designer: model of the `.ikui` files, operations → text edits      | 3      | U19, U32                 | [x]    |
| U36   | Visual editor in VS Code: canvas, selection, drag & drop, property panel       | 3      | U35, U31, U21            | [x]    |
| U30   | Embedding from C++: `ikizama/gui.h`, items written in C++, CMake package       | 3      | U18, T78c                | [x]    |
| U26   | Drag & drop and rich clipboard                                                 | 3      | U21                      | [x]    |
| U27   | Icon in the tray and notifications of the system                               | 3      | U25                      | [x]    |
| U28   | Accessibility: tree, screen readers (AccessKit), keyboard, contrast            | 3      | U21, U22, U23b, U25      | [x]    |
| U29   | Gallery of the controls and example applications                               | 3      | U22, U23, U25, U26, T44b, T44d | [x] |
| U37   | Profiler of the applications: times of the frames, of the handlers and of the bindings, memory | 3 | U32, U06, T93, T94  | [x]    |
| U33   | Standalone executable: `ikizama-gui bundle` (Windows, macOS `.app`, Linux)     | 3      | U29                      | [ ] [#18](https://github.com/ikizama-lang/ikizama/issues/18) |
| U38   | Embedded Linux: devices with a screen, full screen without a desktop           | 3      | U29, U33                 | [ ] [#19](https://github.com/ikizama-lang/ikizama/issues/19) |
| U34   | Release of the GUI 1.0: documentation, compatibility, verification, packages   | 3      | all the others, T59      | [ ] [#20](https://github.com/ikizama-lang/ikizama/issues/20) |

Update the column **Status** (`[x]`) in the same commit that closes the task; the number is its issue on GitHub, as in PLAN.md. In [PLAN.md](PLAN.md) the task T60 is
a single row that refers to this plan: it becomes `[x]` with U34.

**The order: three stages** (decided with the user on 09/12/2026). The tasks are executed in the order of the table, not in that
of the numbers: the IDs stay those of the first draft because PLAN.md and the notes cite them.
- **Stage 1 — the first `.ikui` app with the basic controls** (U01–U04, U07–U14, U17, U18, U20, U21): the shortest way
  to write a `.ikui` file with `Button`, `Label`, `CheckBox`, `Slider`, ... in the layouts, run it with `ikizama-gui`,
  test it and drive it. Window, renderer of boxes and text, items `Rectangle`/`Text`, layout, input, module `ui`, runner,
  tests and `drive`, properties and bindings, `.ikui` (components, properties, signals, bindings, handlers, `id`, repeaters),
  theme and basic controls. Left out are images and SVG, animations and states, the text field, the lists, the popups.
  Of the `.ikui` files the TextMate grammar is there right away (U17); the rest of the tools arrives with U19.
- **Stage 2 — real apps** (U22, U19, U05, U06, U15, U21b, U16, U23, U23b, U24, U25): the text field, the complete tools for the
  `.ikui` files, images and icons, the benchmark (now on the whole stack), animations and states (also in the syntax of the `.ikui` files),
  lists, windows and popups, actions and menus.
- **Stage 3 — desktop, completeness and distribution** (U31, U32, U35, U36, U30, U26–U29, U37, U33, U38, U34): hot reload and
  preview, the visual editor of the `.ikui` files in VS Code (DU15), embedding from C++, drag & drop, tray, accessibility, gallery
  and example apps, standalone executables, embedded Linux, the release.

The levels of "Architecture" (L0–L4) say where the code is, not the order: stage 1 does a part of every level.
The visual editor (DU15) arrives in stage 3, but its foundations are in the tasks before (U08–U12b, U17–U21, U31, U32: the
points marked "DU15"): every task does them when it touches its part, so the editor does not ask to redo anything.
U13 (reactive core in C++) does not depend on the module `ui` and can be done in parallel with U08–U12. U30 can be brought forward
after U18. In stage 2, U22 and U23 are independent of each other.

---

## Execution protocol (it holds for every task)

The "Execution protocol" of [PLAN.md](PLAN.md) holds (baseline of the tests, tests before the code, build without warnings,
clang-format 19.1.5, green CI, unforeseen decisions asked to the user, commit `Uxx: <summary in English>`), with in addition:

1. Read `CLAUDE.md`, this section, the "Decisions" and the section of the task; check that the dependencies (T too)
   are `[x]`.
2. **GPU tests**: one draws offscreen (video driver `offscreen`, lavapipe:
   `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json`) and compares with the images of `gui/tests/references/`;
   `IKIZAMA_BLESS=1` only with `-R` on the tests of the task: the whole suite would also rewrite the expectations of the other tests.
   Without a GPU device the tests are skipped, they do not fail.
3. **Headless**: every function that can be tried without a window is tried without a window (`--headless --frames <n>`,
   virtual time, U02).
4. **Documentation**: from U11 on the guide of the GUI (`gui/docs/guide.md`) and the reference of the module `ui`
   (`gui/docs/reference.md`) are updated at every task that adds something; every block ` ```ikizama ` / ` ```ikui ` of the
   guide is a complete program, run headless by the tests (like `GuideTests` of the language).
5. **Errors**: a new error of the compiler (`.ikui`, U17–U18) goes into the catalogue `ikizama/docs/errors.md` with a test;
   the runtime errors of the library (cyclic binding, unknown property in U14) have a code in the catalogue of the
   GUI `gui/docs/errors.md` (prefix to decide in U14).
6. **Dependencies**: only those of the list of DU6; a new one is asked to the user. Every dependency and every third-party asset
   (fonts, icons) goes into `gui/LICENSES.md`.
7. **Platforms**: platform code only in `gui/src/platform/` (or through SDL3); Windows, Linux (X11 and Wayland) and
   macOS. When a task cannot be verified locally on a platform, the CI decides; note it in the notes.
8. **Performance**: after U06 (stage 2), a task that touches the path of the frames launches the benchmark and notes the numbers
   in the notes; in stage 1 the counter of the frames of U02 and the measurements of the tasks (U13, U14) are enough.
9. **Testability (DU14)**: every new item, control or function appears in the text tree with a role, a name and its
   states, is reached with the selectors and is commanded with the simulated input; what depends on the system (dialogs,
   clipboard, tray, notifications, theme, fonts) has its substitute in the test profile. From U12b on the new behaviour is
   verified also by driving an app (`ikizama-gui drive`) besides the tests, and what was seen is noted in the notes.
10. At the end of the task: status in the table, notes at the end of this file, and if the task changes the language (new errors, the
   parser of the `.ikui` files) also `CLAUDE.md`.

---

## Design decisions

Taken with the user on 30/11/2026 (DU1–DU7, already in T60 of PLAN.md), on 01/12/2026 (DU8–DU13), on 09/12/2026 (DU14) and on
10/12/2026 (DU15).

**DU1 — A component of its own.** Folder `gui/` in the root (second component of the monorepo, next to `ikizama/`), target
`ikizama::gui`, configured with `-DIKIZAMA_BUILD_GUI=ON`, its own vcpkg feature `gui`. It depends only on
`ikizama/` (embedding T45, classes of the host T34a, registry of the natives T27).

**DU2 — QML style.** Declarative tree of typed objects, properties with bindings, signals and handlers, states,
transitions and animations, reusable components.

**DU3 — Components in `.ikui` files.** Inside a `.ikui` the words `component`, `property`, `signal`, `behavior`, `states`
are keywords, outside they are not: the 1.0 must not reserve anything and the grammar of the `.iki` files does not change. Expressions and
statements inside a `.ikui` are normal Ikizama; a `.iki` imports a `.ikui` like a module (`import "counter.ikui";`).
Same compiler, a different entry rule of the parser.

**DU4 — Fine-grained bindings, not recomposition.** In the model of Compose, SwiftUI or React every change runs again the
function that describes the UI and compares the result: a lot of script code for every frame. With the bindings of QML (or of
Slint, SolidJS) a click runs only the closures that depend on the changed value, usually one line; layout, animations
and drawing stay C++. For a bytecode VM it is the right model. And the bindings of Ikizama are better than those of QML: the
dependencies of an expression are computed by the **compiler** (the types are static), not by a capture at run time; an unknown
property or a wrong type are `E0xxx` errors with labels and "did you mean", not warnings of `qmllint`. Discarded:
immediate mode Dear ImGui style (the script runs at every frame, the opposite of QML); RmlUi (HTML/CSS) and Qt as a base (Qt is
enormous and brings its JavaScript). Reference to study: Slint (declarative, typed, compiled DSL).

**DU5 — Render thread from the beginning.** SDL wants the window, the events and the acquisition of the swapchain on the thread
that created the window (the main thread, mandatory on macOS): so **the main thread is the render thread** (SDL
events and GPU) and the **VM runs on a thread of its own** (scripts, items, bindings, layout). The events go from the main thread to the VM
through a queue; at every frame the VM hands to the render thread the changed nodes of the scene graph (double buffer, a single
synchronization point, like Qt Quick). The animations of opacity and transformations can run on the render thread,
so they stay smooth even if the script is busy. The VM and its objects stay on a single thread (the pool of the
objects is per thread, T45).

**DU6 — Dependencies** (list confirmed by the user on 01/12/2026): **SDL3** (window, input, GPU, threads, tray,
file dialogs, clipboard), **SDL3_image** (PNG, JPEG and the other raster formats), **lunasvg** (complete SVGs for icons and
images, rasterized at the scale of the screen), **FreeType + HarfBuzz** (glyphs and shaping), **ICU** (already in the
language: line breaking, bidi, segmentation into graphemes), **AccessKit** (DU10; to verify in U28 how it enters the build).
SDL_shadercross only as a development tool (feature `shader-tools`), compiled shaders in git. Every
other dependency is asked.

**DU7 — Prerequisites of the language.** T35 (generic classes: `Property<T>`, `ListModel<T>`), T47 (incremental GC: a
long pause makes frames drop), T45 (done), T44f (`#[test]` for the tests of the applications), T52 and T54 (formatter and
complete extension, for the tools of the `.ikui` files), T53b (hot reload). Recommended T38–T40 (performance, done),
optional T43 (coroutines for the asynchronous sequences, done). Added on 07/12/2026, after the comparison of the plan with the
code: T78a (properties, hierarchy, enums and attributes of the classes and modules of the host), T78b (generic classes of the
host), T78c (classes of the scripts that extend `ui::Item`), T79 (traced and weak references of the host), T80
(`import ui;` understood by `ikizamac`, by the language server and by the debugger). All in the **version 0.1** (section "Version
0.1" of PLAN.md, with the table U task → T task). The native module `ui` is never in the standard library by
default, nor in the sandboxes (T45, T69).

**DU8 — Three ways to start an application.**
1. **`ikizama-gui app.iki`** (U11): an executable like `qml` or `love` that compiles and runs the script with the module `ui`
   and the window ready; also `ikizama-gui app.ikb`.
2. **Embedding from C++** (U30): a C++ application embeds the VM (T45) and the library, registers its classes of the host
   next to `ui` and can write items of its own that draw with the renderer.
3. **Standalone executable** (U33): `ikizama-gui bundle` packs bytecode, libraries and assets into a copy of the runner:
   an `.exe`, an `.app` or a Linux folder to distribute without Ikizama installed.

**DU9 — Desktop, and embedded Linux before the 1.0**: Windows, Linux (X11 and Wayland), macOS; then the devices with a screen that
run Linux (U38, decided with the user on 01/01/2027: until then it was "desktop only"). Microcontrollers, mobile and web outside of
the plan (the touch of the trackpads and of the touch screens of the laptops yes, as input).

**DU10 — Real accessibility**: an accessibility tree (roles, names, states, actions) on every item, exposed to the screen
readers through **AccessKit** (UIA on Windows, NSAccessibility on macOS, AT-SPI on Linux); complete navigation from the
keyboard, visible focus, high contrast theme, scale of the text of the system.

**DU11 — Integration with the desktop**: several windows and popups (menus, drop-downs and tooltips that go out of the window), native
menus (the menu bar of macOS) and shortcuts declared once, drag & drop (files and between items) and clipboard with several
formats, icon in the tray and notifications of the system.

**DU12 — A theme of its own**: a single style of the library (simple, between Fluent and Material), light and dark from the system,
accent colour and density configurable, themes written in Ikizama and replaceable. No imitation of the native controls.

**DU13 — Reference applications**: a **gallery** of all the controls and 4 small apps (counter, to-do
list, converter, simple text editor) guide the plan: they are examples, tests (simulated input and images) and
measures of completeness (U29).

**DU14 — Testable and drivable, also by an AI** (proposal of 09/12/2026, to confirm with the user). An app written
with Ikizama is tried without looking at it: from a test in Ikizama (U12) and from outside, one command at a time (U12b), which is the
way in which an AI assistant works (and Claude during the development of the U tasks). A single engine under both; rules:
- **The text tree is the main view**, the images the second. A compact and stable format, meant to be
  read by a person and by a model: a line per item with a short reference (`@12`), role, name or text, `id`,
  states (focused, disabled, checked, pressed, expanded, elided, offscreen), rectangle in logical units; filters (only
  visible, only interactive, a subtree). It is born with U07 (C++ items), is enriched with the controls and in U28 coincides
  with the accessibility tree (a single source for screen readers, tests and AI).
- **Semantic selectors** like those of Playwright: by role and name (`button "Save"`), text, `id`, path,
  reference. A selector that finds zero or several items fails saying what is there (the closest candidates), not only "not
  found".
- **Input from the same entry as SDL**: the simulated input enters where the real events enter (hit test, focus,
  propagation), no shortcut that skips the real path; `click` on an item = movement, press and release
  at its visible centre, with an error if the item is covered or disabled.
- **Determinism (test profile)**: virtual time, only the embedded fonts, fixed scale and size of the window,
  fixed theme and locale, fixed seed of the random numbers, clipboard in memory, file dialogs, tray and notifications replaced
  by fakes that record and answer as the test asks. Two runs give the same trees and the same pixels.
- **Without a GPU everything except the pixels**: layout, text (measured on the CPU), input and tree work also without a
  GPU device; only screenshots and image snapshots require it (lavapipe locally and in the CI).
- **The failures explain themselves**: a test that fails leaves in a folder the screenshot, the tree, the
  difference of the images and the log of the app (output and runtime errors), with the paths in the message and in the JSON
  (`--format json` like `ikizama-dev test`).
- **No new dependency**: the protocol of `drive` and the MCP server use `common/json.h` and the JSON-RPC frame on
  stdio already used by LSP and DAP.

**DU15 — A visual editor (WYSIWYG) of the `.ikui` files in VS Code, before the 1.0** (decision of the user of 10/12/2026). An
editor with a canvas where one sees the components, selects and moves the items, drags the controls from a
palette into the layouts, changes the properties in a panel. Rules:
- **The `.ikui` file is the only source.** No separate designer format (like the `.ui` files of Qt Designer): every action
  of the editor becomes a minimal change of the text (like a refactoring), comments and formatting stay, who writes by
  hand and who uses the editor work on the same file, even together. The undo is that of VS Code (the changes are
  `WorkspaceEdit`). References to study: the preview with visual editing of Slint (through its LSP) and the
  "rewriter" of the QML of Qt Design Studio.
- **It lives in VS Code**: the canvas is the window of the preview of U32 (true rendering of `ikizama-gui`, with an overlay
  level for selection, handles and guides); palette, structure and property panel are views
  of the extension (tree view and webview); the code (handlers, functions) is written in the text editor, to which the visual
  editor refers.
- **Three pieces, each tested on its own**: the **core of the designer** (U35, C++ in the language server: the model of the
  objects of a `.ikui` and the operations that become changes of the text, without a window), the **design mode**
  of the preview (U32: it instantiates a component without running the logic of the app, knows which object of the source created
  every item, answers to picking and insertion positions) and the **extension** (U36) that connects them.
- **The foundations are in the tasks before**, marked "DU15" in the steps: syntax editable by a program (U17), link
  instance ↔ source and catalogue of the components (U18), metadata of the properties for the panel (U10, U18, U21),
  questions of the layouts for the drag & drop (U08), picking separate from the input (U09), formatted fragments (U19), fast path
  of the reload for the literal values (U31), resources with paths relative to the file (U05).
- As for DU14: everything the editor does is tried without looking at it (operations of the core with the expected text, the
  protocol of the preview with recorded sessions, the extension with the e2e tests).

---

## Architecture

From the bottom:
- **L0 — GPU renderer** (C++, U03–U06): SDL_GPU (Vulkan, Metal, D3D12). A single SDF "box" shader with instancing for
  rounded rectangles, borders, gradients and shadows (thousands of elements in few draw calls); text from a glyph atlas
  rasterized at the scale of the screen; images, paths, clip, offscreen layers for group opacity and effects (blur).
  HiDPI and several windows. One draws only when something changed: with a still window zero CPU and zero GPU.
- **L1 — tree of the items** (C++, classes of the host, U07–U10): geometric and visual properties in native memory (x, y,
  size, opacity, transform, clip, z); layout (anchors, Row, Column, Grid, then flex); hit testing, focus, keyboard,
  mouse, touch, wheel; the primitives `Rectangle`, `Text`, `Image`, `Path`, `MouseArea`, `Flickable`.
- **L2 — reactive core** (C++, U13–U16): `Property<T>` and push-pull graph of the bindings: a write marks dirty only the
  dependents, the re-evaluation is lazy and grouped once per frame (no glitch, no double recomputation,
  cycles detected with an error). A binding is an Ikizama closure plus the list of its dependencies (at run time in U14,
  static from the compiler in U18). Animations, `behavior`, transitions and states run in C++ on the native properties, never
  in a tick of the script.
- **L3 — `.ikui` components** (U17–U19): sugar of the compiler translated into calls of L1/L2 (construction,
  assignments, bindings, handlers, `id` as local names of the component). Semantic model, TextMate, LSP and formatter
  understand them.
- **L4 — controls** (Ikizama, `.ikl` library, U20–U29): Button, CheckBox, Slider, menus, dialogs, theme; native only the
  heavy pieces: the text field (IME, selection, bidi, undo) and the virtualized lists with reuse of the delegates.
- **Tools** (U19, U31, U32, U35, U36): language server, formatter, hot reload, preview and the visual editor
  (DU15), which work on the same text of the `.ikui` files: the core of the designer is in the language server (it knows the
  source), the design mode in the preview (it knows the live items), the extension of VS Code connects them.

**Example** (`counter.ikui`, indicative syntax, to be fixed in U17):

```
import ui;

component Counter : ui::Item {
    property count: int = 0;
    signal reset();

    ui::Column {
        spacing: 8
        ui::Text {
            text: $"Clicks: {count}"                        // binding: it depends on count, the compiler knows it
            color: if (count > 10) theme.accent else theme.text
        }
        ui::Button {
            id: plus
            text: "Increase"
            onClicked: { count += 1; }                      // handler: normal statements
        }
        ui::Rectangle {
            width: plus.width; height: 4
            opacity: if (plus.hovered) 1.0 else 0.3
            behavior opacity: ui::Ease(150, "out-cubic");   // native animation
        }
    }
}
```

**Performance goals** (measured by the benchmark of U06 and by the benchmarks of the language of T38a): 10,000 visible items
(rectangles and text) at 120 fps on an integrated GPU; a click that changes a property costs only the dependent closures;
no allocation per frame in the renderer; zero work with a still window; start of an empty window under 100 ms; a
ListView of 100,000 rows scrolls at 120 fps.

---

## Structure of `gui/` (proposal, fixed in U01)

```
gui/
  CMakeLists.txt            CMake project (also on its own, like ikizama/)
  LICENSES.md               third-party dependencies and assets
  include/ikizama/gui.h      the public C++ API (U30)
  src/
    window/                 window, threads, frame loop (U02)
    render/                 renderer L0, text, images (U03–U06)
    items/                  tree of the items, layout, input (U07–U09)
    reactive/               properties, bindings, animations, states (U13–U16)
    module/                 the native module `ui` (U10, U14)
    platform/               the only platform code besides SDL3 (menu of macOS, notifications, ...)
  shaders/                  HLSL and shaders/compiled/ in git
  lib/                      the library of the controls in Ikizama (`.ikui`/`.iki` → `.ikl`, U20)
  apps/ikizama-gui/          the runner (U11), also `bundle` (U33)
  assets/                   default fonts and icons
  examples/                 gallery and example apps (U29), embedding (U30)
  docs/                     guide.md, reference.md, errors.md, controls.md, embedding.md, ...
  tests/                    GoogleTest, tests of the apps in Ikizama, references/ (images)
```

The frontend of the `.ikui` files (parser and analysis, U17–U18) lives in the compiler of `ikizama/` (same compiler, DU3), but it does not
know the module `ui`: it works on a generic protocol of the "item" classes of the host (construction, properties, children,
signals), so a `.ikui` works also with items registered by a C++ application (U30).

---

## Open questions (to decide with the user at the start of the task indicated)

- ~~**U04 — font**~~: decided on 10/12/2026 (Inter embedded; the fallbacks from the system fonts without fontconfig; the fonts
  of the other scripts only in the tests), see the notes of U04.
- ~~**U14 — prefix of the codes of the runtime errors of the GUI**~~: decided on 13/12/2026 (`U0001`–`U0999`, catalogue
  `gui/docs/errors.md`), see the notes of U14.
- ~~**U17 — the final syntax of the `.ikui` files**~~: decided on 13/12/2026 (`;` mandatory, handlers as blocks without
  `:`, `id: name;`), see the notes of U17 and [gui/docs/ikui.md](../gui/docs/ikui.md).
- ~~**U20 — distribution of the controls**~~: decided on 14/12/2026 (precompiled `.ikl` library, embedded in
  `ikizama-gui` and installed; it is imported as `controls`), see the notes of U20 and
  [gui/docs/controls.md](../gui/docs/controls.md).
- ~~**U25 — menu bar on Windows and Linux**~~: decided on 22/12/2026 (drawn by the library on Windows and Linux, native
  only on macOS), see the notes of U25 and [gui/docs/menus.md](../gui/docs/menus.md).
- ~~**U27 — notifications**~~: decided on 23/12/2026 (all three platforms: Linux D-Bus, Windows toast with an AUMID
  registered by the application in HKCU, macOS only inside a bundle, U33; plus the badge and the progress), see the notes of U27 and
  [gui/docs/desktop.md](../gui/docs/desktop.md).
- ~~**U28 — AccessKit**~~: decided on 23/12/2026 (no vcpkg port: the precompiled static library of the release, downloaded
  by CMake with fixed version and hash; no Rust), see the notes of U28 and [gui/docs/accessibility.md](../gui/docs/accessibility.md).
- ~~**U36 — the canvas of the editor**~~: decided on 22/12/2026 (the native window of the preview; structure, palette and
  properties in the side bar), see the notes of U36.
- **U33 — signature and notarization** (macOS, Windows): outside of the plan unless requested (an account of the user is needed).
- **U38 — embedded Linux**: the board of reference (it must have a Vulkan driver, see the task); whether the direct output on the
  screen (KMS/DRM) is supported or only a kiosk compositor of Wayland; the goals of memory and of starting time.
- **Windows without a frame, with corners of their own or transparent** (asked by the user during U24): possible with the same copy
  of the popups (offscreen drawing, then `SDL_Renderer` in a transparent window), at the cost of a copy for every frame drawn
  and of a frame of ours (dragging, resizing: `SDL_SetWindowHitTest`). To decide whether to make a task of it, optional.
- **After the GUI 1.0**: translation of the strings of the applications (`tr()`), charts, printing, mobile, web; **dragging
  from the application towards the others on Windows and macOS** (decision of the user in U26, on 23/12/2026: on Linux it is already there;
  OLE `DoDragDrop` on Windows and `NSDraggingSession` on macOS are needed, in `gui/src/platform/dragout.cpp`, which SDL 3 does not have).

---

## Tasks

### Stage 1 — the first `.ikui` app with the basic controls

#### U01 — Project `gui/`: CMake, vcpkg feature, presets, CI

**Goal.** The skeleton of the third component of the monorepo, compiled and tested on the three platforms, without yet
a window.

**Steps.**
1. `gui/CMakeLists.txt` (complete project, buildable also on its own like `ikizama/`), option `IKIZAMA_BUILD_GUI` in the
   super-project of the root, target `ikizama::gui` (static library, C++ namespace `ikizama::gui`), warnings like the
   rest (`cmake/Config.cmake`).
2. vcpkg feature `gui` in the manifest of the root with the dependencies of DU6 except AccessKit (SDL3 with `vulkan` and, on Linux,
   `dbus`; SDL3_image; lunasvg; freetype; harfbuzz). The feature `shader-tools` holds also for `gui/`.
3. Structure of the folders of "Structure of `gui/`", `gui/LICENSES.md`, `gui/README.md`.
4. Empty GoogleTest test with the CTest label `gui` (`ctest -L gui`); GPU fixture `gui/tests/gputest.h`.
5. CI: a job `gui` in `.github/workflows/ci.yml` on the three platforms (system packages of SDL3,
   lavapipe on Linux for the GPU tests), format checked also on `gui/`.
6. `CLAUDE.md`: the section `gui/` (layout, build, tests); `README.md` of the root.

**Tests.** The job of the CI green on Windows, Linux and macOS; `cmake --preset linux-gcc-debug -DIKIZAMA_BUILD_GUI=ON` compiles.

**Commit.** `U01: gui project skeleton`

---

#### U02 — Window, threads, frame loop, headless

**Goal.** The model of the threads of DU5 working and measured, before any real drawing.

**Steps.**
1. `Application` and `Window` (SDL3 with the main callbacks): the main thread creates the windows, receives the
   SDL events, acquires the swapchain and draws; a `VmThread` owns the VM (empty for now) and the "logical" side.
2. Queue of the events main → VM (without locks in the common case) and delivery of the frames VM → main: double buffer of a
   `FrameSnapshot` (for now a list of drawing commands), a single synchronization point per frame.
3. **Drawing on request**: the main thread sleeps in `SDL_WaitEvent` when nothing is dirty; an animation or a change
   ask for a frame (`requestFrame()`); vsync; smooth resizing (on Windows and macOS the resizing blocks the
   event loop: draw inside the callback of the event, to verify).
4. HiDPI: scale of the window (`SDL_GetWindowDisplayScale`), change of screen with different scales, logical units vs pixels.
5. Several windows from here on (each with its swapchain, a single device).
6. **Headless**: `--headless --frames <n>` with virtual time (a frame per iteration), an offscreen target in place of the
   swapchain: the base of all the tests.
7. Orderly closing (the VM stops, then the GPU), errors of the device reported.

**Tests.** Unit tests of the queue and of the double buffer (also with TSan, if the preset is available); headless test that counts
the frames; still window: no frame drawn in 1 s (counter). Manual verification on the three platforms (CI for
Windows/macOS) noted in the notes.

**Commit.** `U02: windows, render and VM threads, frame loop`

---

#### U03 — Renderer: SDF box shader, batches, clip, image tests

**Goal.** The heart of L0: rounded rectangles with borders, gradients and shadows in few draw calls.

**Steps.**
1. Pipeline of the shaders (`gui/cmake/Shaders.cmake`, target `ikizama-gui-shaders`,
   compiled in `gui/shaders/compiled/`, checked by the CI).
2. **Box shader**: an instance per box (rectangle, radii per corner, border with widths and colours, solid fill or
   linear/radial/conic gradient with several stops, outer and inner shadow with blur) evaluated with an SDF
   in analytic antialiasing; instancing, buffers of the instances reused (no allocation per frame).
3. Drawing order: flat list sorted by z and order of the tree, batches by pipeline and texture.
4. **Clip**: rectangular with scissor; rounded or transformed with stencil.
5. Affine 2D transformations per node, pixel snapping at the scale of the screen, HiDPI.
6. Colours: premultiplied everywhere, sRGB space (decide and document in `gui/docs/rendering.md` whether the gradients are
   interpolated in linear or in OKLab).
7. Internal API `RenderList` (commands of the frame) produced by the VM side and consumed by the render thread.

**Tests.** Reference images (lavapipe) for radii, borders, gradients, shadows, nested and transformed clips, scale
1x/1.5x/2x.

**Commit.** `U03: box renderer with SDF shapes, batching and clipping`

---

#### U04 — Text

**Goal.** Correct text in every language: shaping, fallback, bidi, line breaking, sharp rasterization.

**Steps.** (at the start: the open question on the fonts)
1. `Font`/`FontStack` (FreeType + HarfBuzz, variable weight, colour emoji CBDT/COLR
   as far as FreeType allows), fallback per grapheme cluster.
2. Bidi with ICU (`ubidi`): mixed lines, visual order, direction of the paragraph.
3. Line breaking with ICU (rules per language; the Japanese kinsoku as an option), ellipsis (`elide` on the right, in the
   middle, on the left), maximum number of lines, alignments, line height, spacing.
4. Reusable `TextLayout`: measurement without drawing (for the layout of U08), position of the cursor and selection from the
   coordinates (for U22), rectangles of a range.
5. Simple rich text: spans with weight, italic, colour, underlined, struck through, link (without HTML: a structure of spans).
6. Glyph atlas at the scale of the screen (pages, LRU), horizontal subpixel positioning, gamma of the text; text drawn
   by the same batch as the box when possible.
7. Default fonts in `gui/assets/fonts/` (Git LFS if large binaries), licences in `gui/LICENSES.md`.

**Tests.** Reference images (Latin, Arabic, Hebrew, Japanese, emoji, mixed); unit tests of line breaking, ellipsis, bidi,
coordinates ↔ index.

**Commit.** `U04: text shaping, bidi, line breaking and glyph atlas`

---

#### U07 — Tree of the items, primitives, scene graph

**Goal.** L1: the items in C++ and their delivery to the render thread.

**Steps.**
1. `Item`: parent and children, geometry (x, y, width, height, implicitWidth/Height), z, visible, enabled, opacity,
   transform (scale, rotation, origin), clip; local ↔ global coordinates.
2. Primitives: `Rectangle` (colour, gradient, radii, border, shadow), `Text` (the properties of U04); `Image`, `Path`,
   `Svg`/`Icon`, `Layer` arrive with U05 (stage 2): the structure of the items must not presuppose only these two.
3. Tracking of what is dirty: only the changed nodes generate work; the frame produces the delta of the scene graph for the
   render thread (DU5), the render thread keeps its copy of the nodes.
4. Life of the items: owned by the tree, destroyed with the parent; preparation for the objects of the script (U10:
   an item can be referenced by Ikizama, roots of the GC).
5. Several windows: every window has its root.
6. **Text tree** (DU14): `dumpTree()` with the format of DU14 (references, type, text, geometry, states), decided
   here and documented in `gui/docs/testing.md`; the C++ tests of U07–U11 compare trees of text before images.

**Tests.** Unit tests of the tree and of the coordinates; expected text trees; reference images of trees of
primitives; test that a change of an item touches a single node of the delta.

**Commit.** `U07: item tree, primitives and scene graph`

---

#### U08 — Layout

**Goal.** Position the items without computing it by hand.

**Steps.**
1. **Anchors** (left/right/top/bottom/horizontalCenter/verticalCenter/fill/centerIn, margins) with the rules of QML.
2. **Positioners**: `Row`, `Column`, `Flow` (spacing, padding, alignments, `layoutDirection` for RTL).
3. **Layouts with sizes**: `RowLayout`, `ColumnLayout`, `GridLayout` with properties per child (fill, preferred, min,
   max, stretch, span, alignment); then **flex** (`FlexBox`: direction, wrap, grow, shrink, basis, justify, align) to
   evaluate whether to cover the case with the previous layouts (decide in the task, giving the reasons).
4. Implicit sizes propagated from the content (text measured with U04), minimal invalidation (a change recomputes
   only the touched subtree and the necessary ancestors), one layout pass per frame.
5. RTL mirroring of the layouts.
6. **DU15**: the questions of the editor to the layouts: where an item dropped at a point would go (the index in `Row`/`Column`/
   `Flow`, the cell in `GridLayout`, the point for the anchors) with the rectangle to highlight; the properties per child
   (fill, span, alignment, margins, anchors) are normal properties, readable and writable by name like the others.

**Tests.** Numeric unit tests of every layout (without GPU), limit cases (min > max, empty content, RTL), a handful of
reference images.

**Commit.** `U08: anchors and layouts`

---

#### U09 — Input, focus, MouseArea, Flickable

**Goal.** The events of SDL up to the right items.

**Steps.**
1. Hit testing (rounded and transformed shapes, clip, `enabled`, items transparent to the input), capture of the pointer.
2. Events: press/release/click/double click/move/enter/leave/hover, wheel (also the fine one of the trackpads, with phases), touch and
   gestures of the trackpad (pinch where SDL3 gives them), basic tablet/pen; propagation and acceptance as in QML.
3. Keyboard: key events with modifiers and repetition, text entered (`SDL_EVENT_TEXT_INPUT`, base for U22).
4. **Focus**: focusable item, Tab chain (order of the tree or explicit), focus scope, active focus per window,
   focus visible only from the keyboard.
5. Mouse cursors per item.
6. `MouseArea`, `HoverHandler`, `TapHandler`, `DragHandler` (choose in the task a minimal, coherent set); `Flickable`:
   scrolling with inertia, bounce, wheel, scroll bars as separate items.

7. A single entry for the events, real and synthetic (DU14): the simulated input of the tests goes through the same point where
   the events of SDL arrive.
8. **DU15**: a **picking** separate from the input: the items under a point (from the topmost), also disabled, transparent
   to the input or under an area that captures the mouse, with a filter; and an overlay level per window (above
   the tree, outside of it and of the text tree) where the tools draw: selection of the editor, `--annotate` of
   U12b, highlights of the preview.

**Tests.** Headless unit tests with synthetic events (hit test, propagation, focus chain, inertia in virtual time).

**Commit.** `U09: input, focus and flickable`

---

#### U10 — Native module `ui`: imperative API

**Goal.** Write an application in Ikizama, in imperative form.

**Steps.**
1. The module `ui` (classes of the host of T34a, registry of T27) with all the items of U07–U09: constructors with named
   arguments (T63: `ui::Rectangle(width: 100, height: 40, color: ui::rgb(0x3366ff))`), properties as fields, `children`,
   `add()`/`remove()`.
2. Value types: `ui::Color` (rgb, hsl, oklch, names, `with(alpha)`), `ui::Point`, `ui::Size`, `ui::Rect`, `ui::Font`,
   enums for the alignments (T31, T64).
3. Handlers as lambdas (T56): `button.onClicked(() => { ... })`; the objects of the script held by the tree are
   references traced by the items (T79), not pins: a cycle item → closure → item is collected when the tree is no longer
   reachable; weak references where needed (T79). The properties of the items are properties of the classes of the host
   (T78a), the hierarchy `ui::Item` → `ui::Rectangle` ... is that of the classes of the host (T78a), the enums are enums of the
   module (T78a).
4. `ui::Window(...)`, `ui::run()`: the VM runs on its thread, the handlers in order on the thread of the VM; runtime errors
   in a handler reported (with the stack trace of T12) without bringing down the window.
5. Timers (`ui::after(ms, f)`, `ui::every(ms, f)`), `ui::quit()`.
6. First examples in `gui/examples/` (the imperative counter).
7. **DU15**: the metadata of the properties of the items for the tools, in the declarations of the module (T80) next to
   type and documentation: group (Geometry, Layout, Appearance, Text, ...), default, ranges, the editor that suits
   it (colour, font, file, enum, number with step), read only, children allowed; a form (attribute or argument
   of `ClassBuilder`) that also the `.ikui` components (U18) and the controls (U21) will be able to use.

**Tests.** GoogleTest tests that compile and run scripts with the module `ui` headless and check the tree; reference
images of the example.

**Commit.** `U10: the ui module with the imperative API`

---

#### U11 — Executable `ikizama-gui`, guide, first examples

**Goal.** The first way of starting of DU8 and the documentation that will grow with the plan.

**Steps.**
1. `gui/apps/ikizama-gui`: `ikizama-gui app.iki` (it compiles with `compileProgram()`, `ui` among the natives), `ikizama-gui app.ikb`,
   options in common with `ikizama` (`--version`, `--help`, arguments of the script), `--headless --frames <n>`,
   `--screenshot <png>` (saves the last frame), `--dump-tree` (the text tree of DU14 of the last frame).
2. Diagnostics: compile errors on the terminal like `ikizamac` (renderer of `common/diagnosticrenderer.h`) and, if there is
   no terminal (Windows `WIN32`, double click), in a simple error window; runtime errors likewise.
3. `gui/docs/guide.md` (the guide, with examples checked by a test like `GuideTests` of the language, run headless),
   `gui/docs/reference.md` (the module `ui`), `gui/docs/tools.md` (`ikizama-gui`).
4. E2e of `ikizama-gui` like those of `ikizama/tests/e2e`.
5. VS Code extension: the command "Run" uses `ikizama-gui` when the file imports `ui` (setting for the path).
6. The tools (T80): `ikizama-gui` writes the declarations of the module `ui` (installed next to the executable), which
   `ikizamac`, `ikizama-lsp` and the extension use to understand `import ui;`; `ikizama-gui --dap` is the debug adapter of the apps.

**Tests.** E2e (headless run, screenshot, compile error, runtime error); the blocks of the guide.

**Commit.** `U11: the ikizama-gui runner and the GUI guide`

---

#### U12 — Tests of the applications

**Goal.** The applications written in Ikizama are tested from Ikizama, without a window: it serves all the tasks of the controls.

**Steps.**
1. The engine of the tests in C++ (`gui/src/testing/`, shared with U12b): the test profile of DU14 (virtual time, embedded
   fonts, scale, theme, locale, seed, clipboard in memory, fakes for what depends on the system), the semantic
   selectors with the messages on the candidates, the simulated input from the entry of U09, `settle()` (frames, bindings, animations
   and timers until quiet, with a limit and an error that says what does not stop).
2. Module `ui::test` (only in the tests): `find`/`findAll` with the selectors, `click`, `doubleClick`, `typeText`, `pressKey`
   (with modifiers), `scroll`, `drag`, `hover`, `focus`, `settle()`, `advance(ms)`; reading of properties and states
   of the item found; `expect` with a wait (`waitFor(selector, state)`) for what arrives after some frames.
3. `ikizama-gui test <file or folder>`: runs the `#[test]` functions (T44f) inside a headless application; `--format
   json`, `--list`, `--only` like `ikizama-dev test` (so the Test panel of VS Code uses them without new code).
4. Snapshots: `ui::test::snapshotTree("name")` (the text tree, with the text snapshots of T44f: the differences are
   read in the diff, even without a GPU) and `ui::test::snapshot("name")` (reference image next to the test,
   `IKIZAMA_BLESS=1`, tolerance for the drivers; differences saved as an image).
5. Artefacts of the failures (DU14): screenshot (if there is the GPU), tree, difference, log of the app in
   `<stem>.failures/<test>/`, paths in the message and in the JSON.
6. Integration in CTest (`gui/tests/apps/*.iki`) and in the Test panel of VS Code (T54).
7. `gui/docs/testing.md`: the guide to the tests of the apps (format of the tree, selectors, test profile, fakes).

**Tests.** The tests of the function itself (a trial app clicked and checked), messages of the ambiguous or empty selectors,
`settle()` that does not stop, a snapshot failure (text and image) reported well with its artefacts; the same
trials without a GPU device (everything except the pixels).

**Commit.** `U12: testing GUI applications`

---

#### U12b — Driving an app from outside

**Goal.** DU14: try an app without writing a test, one command at a time, looking at the tree and the images: the
way of working of an AI assistant (and of Claude in the following tasks), and the way to turn a trial into a test.

**Steps.**
1. `ikizama-gui drive app.iki [-- arguments]`: the headless app (or with `--window`, visible, to follow it) commanded by
   lines on stdin, one answer per command on stdout. Short text commands (`tree`, `tree --interactive`, `find
   button "Save"`, `click @12`, `type "hello"`, `key Ctrl+S`, `scroll @4 0 -300`, `drag @3 @9`, `settle`, `advance 500`,
   `screenshot out.png [--annotate]`, `get @12 text`, `log`, `dialogs`, `answer-dialog ...`, `resize 800 600`, `quit`) and
   the same thing in JSON (`--json`); after a command that changes something the answer says briefly what changed
   in the tree (items that appeared, disappeared, states changed) and the runtime errors that happened. Also from a file:
   `ikizama-gui drive app.iki --script trial.txt` prints the transcript (e2e and reproductions of bugs).
2. `screenshot --annotate`: the references `@n` drawn on the interactive items, so a model that looks at the image
   knows what to click.
3. **MCP server**: `ikizama-gui mcp [app.iki]` exposes the same commands as MCP tools (start/close the app, tree,
   find, click, text, keys, screenshot as an image, log), JSON-RPC on stdio with the frame of LSP/DAP: an assistant
   (Claude Code: `claude mcp add ikizama-gui -- ikizama-gui mcp`) uses the app like a browser with Playwright.
4. **Checks of the layout** (`check` in `drive`, `ui::test::checkLayout()` in the tests): text cut or with an ellipsis not
   wanted, interactive items overlapping or covered, outside of the window, of zero size with content, too
   small for the click, not reachable with Tab; every warning with the reference and the rectangle. In U28
   missing accessible name and contrast are added.
5. **Recording**: `ikizama-gui --record trial.txt app.iki` records the real use (visible window) as commands of
   `drive` with semantic selectors (not coordinates); `ikizama-gui drive --script` repeats it; `--to-test` writes it as a
   `#[test]` function of U12. The user reproduces a bug, the AI receives the file.
6. **DU15**: in the text tree and in the answers of `drive` the position in the source of an item created by a `.ikui`
   (when there is one, from U18: `counter.ikui:12:5`), and the command `source @12`; the protocol is the same that the design
   mode of the preview (U32) uses with the editor.
7. `gui/docs/testing.md`: the section "Driving an app" with an example of a session; `CLAUDE.md`: how Claude tries a
   change to the GUI (`drive` commands from Bash, or the MCP server); T68 (reference for the AI assistants) refers here.

**Tests.** E2e of `drive` with scripts and expected transcripts (`IKIZAMA_BLESS=1`), also `--json`; MCP sessions like
`tests/lsp` (messages and expected answers); checks of the layout on apps built on purpose to be wrong; a recording
repeated that gives the same tree; `--to-test` that produces a test that passes.

**Commit.** `U12b: driving GUI applications from outside (drive, MCP, layout checks, recording)`

---

#### U13 — Reactive core in C++

**Goal.** L2 without the script: properties and bindings that are correct, fast and without glitches.

**Steps.**
1. Native `Property<T>` (value, observers), properties of the items of U07 rewritten on it without an extra cost when
   they are not observed.
2. **Push-pull** graph of the bindings: a write marks dirty only the dependents (push), the re-evaluation is lazy and
   grouped once per frame before the layout (pull); topological order, no glitch, no double recomputation.
3. Cycles detected with an error that names the properties; write of a property with a binding: the binding breaks
   (like QML) or error (decide in the task, giving the reasons).
4. Transactions (`batch`) for several writes.
5. Memory: nodes of the graph in a pool, no allocation for a write in a stable state.

**Tests.** Unit tests (diamonds, long chains, cycles, breaking of the bindings), micro-benchmarks (cost of a write with N
dependents).

**Commit.** `U13: reactive core`

---

#### U14 — Properties, bindings and signals from Ikizama

**Goal.** Reactivity in the imperative API: dependencies captured at run time (the compiler will replace them in U18).

**Steps.**
1. Properties of the user: `ui::Property<T>` (generic class of the host, T78b) with `get`/`set`; the items expose their properties
   as `Property` (direct access still as a field).
2. `ui::bind(() => expr)`: the closure is run recording the properties read (dynamic capture); `item.bind("width",
   () => ...)` or a typed form to choose in the task.
3. **Signals**: `ui::Signal<Args>` (or a form without variadic generics, which Ikizama does not have: decide among those that T78b
   makes possible, for example `Signal<(int, string)>`), `connect`,
   `emit`, automatic disconnection at the destruction.
4. GC: closures of the bindings as roots as long as the item lives; measurement of the pauses with the incremental GC (T47) in the benchmark:
   no frame lost for the GC with 10,000 items and bindings.
5. Runtime errors of the library with a code (prefix to decide, `gui/docs/errors.md`).

**Tests.** Headless scripts with bindings and signals; cycle detected with its error; benchmark of the click (cost = only the
dependent closures).

**Commit.** `U14: properties, bindings and signals from Ikizama`

---

#### U17 — `.ikui` files: syntax and parser

**Goal.** The syntax of the declarative components, settled and documented.

**Steps.** (at the start: the open question on the syntax, with a written proposal and comparisons with QML and Slint)
1. Grammar in `gui/docs/ikui.md` (and a reference from `ikizama/docs/grammar.md`): `component Name : Base { ... }`,
   `property name: T = value;`, `signal name(args);`, child objects `ui::Text { ... }`, assignments `prop: expr` (a
   binding if the expression is not constant), handlers `onX: { ... }` / `onX: (args) => ...`, `id: name`, `behavior prop:
   animation;`, `states { ... }`/`transitions { ... }`, repeaters (`for (x in model) ui::Item { ... }`), `if` in the tree,
   import of other `.ikui` files. The grammar is written **whole** here, but is implemented without `behavior`, `states` and
   `transitions`, which arrive with U15 and U16 (stage 2): the syntax is decided only once, also for the parts that
   arrive later.
2. Scanner: the contextual keywords of the `.ikui` files (DU3) only with the entry rule of the `.ikui` files; `Scanner::isKeyword()`
   stays that of the 1.0 for the `.iki` files.
3. Parser: new AST nodes (`ComponentStmt`, `ObjectExpr`, `PropertyAssignment`, ...) with recovery like the rest
   (partial statements, `ErrorExpr`), documentation from the comments.
4. `import "x.ikui";` from a `.iki` and from a `.ikui` (modules of T26, `ModuleLoader`).
5. `ikizama-dev ast` shows the new nodes.
6. **DU15 — a syntax editable by a program**, an explicit criterion of the proposal: a canonical form of objects,
   properties, `id`, repeaters (a program writes it without ambiguity: separators, one property per line); literal
   values distinguishable from the bindings (the editor changes the former, shows the latter as expressions); every node
   (object, property, value, `id`) with its exact position, even in an incomplete file; the declarative part
   separate from the code (long handlers as methods of the component).
7. VS Code extension: the language `ikui` registered with a TextMate grammar (colours) and the configuration of the
   language (comments, brackets), so the `.ikui` files are written comfortably already in stage 1; the rest of the tools
   arrives with U19.

**Tests.** `editors_vscode` with the new grammar; `tests/programs` with `.ikui` files (syntax errors with their `.stderr`), fuzz of the compiler on `.ikui`.

**Commit.** `U17: .ikui syntax and parser`

---

#### U18 — `.ikui` files: analysis, static dependencies, generation

**Goal.** The `.ikui` files compiled into calls to L1/L2, with the errors at the compiler.

**Steps.**
1. Generic protocol of the "item" classes of the host (still independent of the module `ui`, see "Structure of `gui/`"):
   how the compiler discovers properties, types, signals, children allowed of a class of the host; on top of the properties, the
   bases and the generics of the classes of the host (T78a, T78b), a component is a class of the script that extends an item
   (T78c).
2. Analysis: type of every property and assignment (with the conversions of Ikizama), `id` as local names of the component,
   handlers with the signature of the signal, unknown properties with "did you mean" (`suggestions.h`), new errors in the catalogue
   `ikizama/docs/errors.md`.
3. **Static dependencies**: for every binding the set of the properties read (also through `id`, chains `a.b.c`,
   properties of models), computed by the compiler; the bindings whose dependency is not static (calls to functions that
   read properties) fall back on the run-time capture of U14, with a warning or without (decide in the task).
4. Generation: constructor of the component, assignments, bindings with their dependencies, connections (the states with
   U16); a
   component is a class (it can be inherited, instantiated from `.iki`, have methods).
5. Repeaters and `if` in the tree, created and destroyed by the models (the real virtualized lists stay in U23).
6. **DU15 — link instance ↔ source**: with the debug information (or an option of the compilation) every item created
   by a `.ikui` knows which object it comes from (file, position, stable path of the object in the component, like the `id` of
   T53); a place in the `Item` to know it, empty otherwise (no cost). And the **catalogue of the components** readable
   from outside (like the declarations of T80): properties with types, defaults, documentation from the comments and metadata of U10,
   signals, children allowed, of the `.ikui` components as of the items of the host.
7. Examples of U10–U14 rewritten in `.ikui`; the guide moves to the `.ikui` files; `ikizama-gui app.ikui` runs a root
   component (a `ui::Window` or an item put in a window), tests and `drive` of U12/U12b also on the `.ikui` files.

**Tests.** `tests/programs` (type errors, unknown properties, wrong handlers), headless tests that the static bindings
record nothing at run time, benchmark of the click unchanged or better.

**Commit.** `U18: .ikui analysis and code generation`

---

#### U20 — Theme and structure of the library of the controls

**Goal.** DU12 and the home of the controls.

**Steps.** (at the start: the open question on the distribution of the controls)
1. Library `ui::controls` in Ikizama (`gui/lib/`, `.ikui` and `.iki`), compiled into `.ikl` (T28) by the build, looked for by
   `ikizama-gui`; rules to write a control in `gui/docs/controls.md` (states: hover, pressed, focus, disabled,
   checked; sizes; accessibility foreseen for U28).
2. `Theme`: semantic colours (background, surface, text, accent, error, borders), typography (scale of the characters), spaces,
   radii, density (compact, normal, touch), durations and curves; light and dark (`SDL_GetSystemTheme` and its event),
   configurable accent, high contrast (for U28); live change without recreating the tree (bindings).
3. Replaceable themes: an application provides its `Theme` (an Ikizama object).
4. The default icons arrive with U05 (stage 2); durations and curves of the theme serve from U15.
5. **DU15**: theme, density and accent are changed from outside without reloading (the preview and the editor show a
   component in light, dark, compact); the colours and the spaces of the theme have names that the property panel
   proposes as values.

**Tests.** Light/dark reference images of a trial page; change of theme at run time.

**Commit.** `U20: theme and the controls library`

---

#### U21 — Basic controls

> **DU15**: every control declares the metadata of U10 (groups of the properties, suitable editors) and an icon and a category
> for the palette of the editor (U36); a control just inserted has sensible initial values (`Button` with a text).

**Goal.** The everyday controls, written in Ikizama on top of the primitives.

**Steps.**
1. `Label`, `Button` (also with icon, `flat`, `default`), `ToolButton`, `CheckBox` (three states), `RadioButton` with
   group, `Switch`, `Slider` and `RangeSlider`, `ProgressBar` (also indeterminate), `BusyIndicator`, `SpinBox`,
   `ScrollView` with `ScrollBar`, `Frame`/`GroupBox`, `TabBar` + `StackLayout`, `SplitView`, `Pane`, `ToolBar`,
   `Separator`.
2. Every control: complete keyboard, visible focus, states, density, RTL, documentation with example and image.
3. Controls that need the popups (`ComboBox`, `ToolTip`, `Menu`) arrive with U24/U25, the text field with U22.
   Without U05 and U15 (stage 2): the mark of `CheckBox` and the arrows are drawn with the boxes of U03 (or a glyph of the font), the
   icons of the buttons wait for U05; `BusyIndicator` and the indeterminate `ProgressBar` move with a timer
   (`ui::every`), the visual changes of state are immediate (the transitions with U15).
4. **Closing of stage 1**: `gui/examples/` with a small `.ikui` app that uses the controls (a form with counter,
   options and sliders), with its tests, a `drive` script and no warning of the checks of the layout; in the notes what was
   missing while writing it.

**Tests.** An app test (U12) per control (mouse and keyboard), light/dark snapshots; the example app of the stage.

**Commit.** `U21: basic controls`

---

### Stage 2 — real apps

#### U22 — Native text field

**Goal.** The hardest control, in C++: editing of the text like in a native app.

**Steps.**
1. Native item `TextEdit` (C++) on top of `TextLayout` of U04: cursor, selection with mouse and keyboard (word, line, all),
   movements by grapheme/word/line also in bidi text, scrolling to the cursor.
2. **IME**: `SDL_StartTextInput`, text in composition shown underlined, rectangle of the IME updated
   (`SDL_SetTextInputArea`), candidates; tried with the Japanese IME on Windows, macOS and Linux (IBus/Fcitx).
3. Text clipboard (copy, cut, paste, primary selection on Linux), undo/redo with grouping; the context
   menu with U25.
4. Controls in Ikizama on top of the item: `TextField` (one line, placeholder, password, validator, mask), `TextArea`
   (several lines, wrapping, scrolling); large text: suitable data structure (piece table or rope) for the editor of U29.
5. Selectable text for `Label` (optional).

**Tests.** Unit tests of the editing (insertion, deletion by grapheme, undo), app tests with simulated IME
(synthetic composition events), snapshots.

**Commit.** `U22: native text editing`

---

#### U19 — `.ikui` files in the tools

**Goal.** The same level of help of the `.iki` files inside the `.ikui` files.

**Steps.**
1. Semantic model (T50): components, properties, signals, `id`, bindings recorded; completion of the properties inside
   `ui::Text { | }`, hover with type and documentation, go to definition, references, rename of the `id`s; fuzz of the
   prefixes of the `.ikui` files.
2. LSP: the language `.ikui` in the server (open documents, diagnostics, semantic tokens).
3. VS Code extension: the TextMate grammar of U17 completed, snippets, icon of the file, command "Run" of the `.ikui` files;
   e2e tests.
4. Formatter (T52) for the `.ikui` files.
5. **DU15**: the formatter also writes a **new fragment** (an object or a property inserted) in the style and
   at the indentation of the point where it goes; the semantic model of the `.ikui` files gives for every object its nodes and their
   positions, the base of the operations of U35.

**Tests.** `semanticmodeltests.cpp`, LSP sessions (`tests/lsp/sessions`), `editors_vscode`, tests of the formatter.

**Commit.** `U19: .ikui in the semantic model, LSP, VS Code and formatter`

---

#### U05 — Images, SVG, paths, layers and effects

**Goal.** The rest of the primitives of L0 and their items (stage 2: it arrives after the module `ui` and the `.ikui` files, so the
new items are immediately usable from Ikizama).

**Steps.**
1. Images with SDL3_image (PNG, JPEG, WebP if available), cache of the textures with reference counting, atlas for
   the small images, fitting modes (stretch, fit, fill, tile, nine-patch), sampling.
2. SVG with lunasvg: rasterized at the scale of the screen on
   a ladder of sizes, replaceable colour for the monochrome icons (`currentColor`).
3. **Path**: fill and stroke of curves (Bézier, arcs) tessellated on the CPU with
   antialiasing; joins, caps, dashes.
4. **Offscreen layers**: group opacity, masks, effects (Gaussian blur, shadow of a group, colour);
   targets reused from a pool.
5. Images loaded outside of the render thread (a loading thread), signalled when ready.
6. The items `Image`, `Svg`/`Icon`, `Path`, `Layer` (L1, like those of U07) in the module `ui` and therefore in the `.ikui` files; in the text
   tree of DU14 with the source and the mode.
7. **DU15**: the resources (images, SVG) are named with paths relative to the file that uses them, resolved in the same way
   by `ikizama-gui`, by the preview, by the editor (which proposes the files of the project) and by `bundle` (U33).
8. Default icons (an SVG set with an open licence, chosen in the task) as `ui::Icon("name")`; the controls of U21 that
   have an icon (`Button`, `ToolButton`, the mark of `CheckBox` if it was provisional) use it.

**Tests.** Reference images for every mode, trial SVGs, complex paths, nested layers with opacity; the items from
a `.ikui`.

**Commit.** `U05: images, SVG, paths, layers and effects`

---

#### U06 — Benchmark of the renderer and performance goals

**Goal.** Measure the performance goals. Moved to stage 2: it measures the renderer and also the stack
above (items, layout, bindings, VM) already done in stage 1; a problem found here is fixed before U15–U25.

**Steps.**
1. Benchmark `ikizama-gui-bench` (or a test with `IKIZAMA_GUI_BENCHMARK=1`): 10,000 visible boxes and texts, scrolling,
   animation of all; CPU time per frame (VM side and render side), draw calls, memory, allocations per frame
   (counter in the allocator in debug).
2. Start of an empty window (goal < 100 ms), still window (zero frames, zero CPU).
3. Optimizations necessary for the goals; the numbers in the notes, with the machine used.
4. The benchmark in the CI only as a run (not as a threshold: the machines of the CI vary).

**Tests.** The benchmark runs headless in the CI; a test that fails if the renderer allocates during a stable frame.

**Commit.** `U06: renderer benchmark`

---

#### U15 — Native animations

**Goal.** Animations that run in C++, smooth even with a busy script.

**Steps.**
1. Easing (named curves, `cubic-bezier`, spring), interpolation per type (numbers, colours in
   OKLab, points, rectangles, transformations).
2. `NumberAnimation`, `ColorAnimation`, `PropertyAnimation`, `SequentialAnimation`, `ParallelAnimation`, `PauseAnimation`,
   `SpringAnimation`; controls (start, stop, pause, loops, signal finished).
3. `behavior`: an implicit animation on every change of a property (`ui::behavior(item, "opacity", ui::Ease(150,
   "out-cubic"))` in the imperative API).
4. **On the render thread**: opacity and transform of a node animated by the render thread (DU5) when the animation has no
   observers in the script; the final value brought back to the VM.
5. Time: clock of the frames (virtual in headless), animations suspended with a minimized window, `ui::animationsEnabled`
   for the "reduce motion" of the system.
6. **In the `.ikui` files** (the task comes after U17–U19): `behavior prop: animation;` and the animations as objects, with the
   grammar already written in U17; parser, analysis, generation, semantic model, TextMate and formatter. The controls
   of U21 move to the native animations where they used a timer (`BusyIndicator`, indeterminate `ProgressBar`) and
   gain the transitions of hover and press.

**Tests.** Unit tests in virtual time (values halfway, end, loops); test that an animation of opacity continues with the thread
of the VM blocked; images at fixed frames; `behavior` in a `.ikui` (with the cases of `tests/programs`, LSP and formatter).

**Commit.** `U15: native animations`

---

#### U21b — `TabBar` that scrolls

**Goal.** A `TabBar` with more tabs than fit in its width (the gallery with the page
"Motion", a narrow window, the density `Touch`): the tabs scroll and one sees that there are others on the right or on the
left. Added on 16/12/2026 at the request of the user, to do right after U15.

**Steps.**
1. The tabs in a horizontal `ui::Flickable` that clips them: the vertical wheel scrolls them sideways (the
   `Flickable` that scrolls only sideways already turns it, U09), the horizontal one of the trackpads and the dragging too;
   when they all fit the bar is as it is today (no scrolling, no sign).
2. **One sees that there are others**: at the edges, only on the side where there are hidden tabs, a button with an arrow
   (`chevron-left`/`chevron-right`, already among the icons) that scrolls by a page, animated (U15; at once with
   `reducedMotion`); the tab cut at the edge stays as a hint. To decide in the task: also a fade at the
   edges, which wants a gradient in the module (the mask of a `ui::Layer` with a gradient: limit of U05), or only the
   arrows.
3. **Keyboard**: the chosen tab is always in view (arrows, Home, End, the Tab that brings the focus there), with the
   animated scrolling of `Item::revealDescendant()` (U21); the arrows at the edges are not in the Tab chain (the
   keyboard already has its own), their click does not take the focus from the bar.
4. Right-to-left (the arrows and the scrolling are mirrored), density, high contrast; the text tree says which
   tabs are out of view (`offscreen`) and the selectors find them all the same (`click("Tab \"Motion\"")` brings it into
   view before the click, like a user).
5. `gui/docs/controls.md` (the `TabBar`, with an image of the bar that scrolls) and the gallery in a narrow window.

**Tests.** App tests (U12): wheel, dragging, click on the arrows, keyboard, `resize()` that makes the arrows appear and
disappear, right-to-left; light and dark images of the bar that scrolls; `checkLayout()` without problems (a tab
cut by the scrolling is not a cut text); a session of `drive`.

**Commit.** `U21b: a TabBar that scrolls`

---

#### U16 — States and transitions

**Goal.** Declared changes of state, with the animations between one state and the other.

**Steps.**
1. `ui::State` (name, `when`, changes of properties, also of bindings), current `state` of an item, return to the base
   values.
2. `ui::Transition` (`from`/`to`, animations that are applied to the changed properties), interruption halfway.
3. Complete imperative API and the declarative form `states { ... }`/`transitions { ... }` of the `.ikui` files, with the grammar
   already written in U17: parser, analysis, generation, semantic model, TextMate and formatter.

**Tests.** Headless scripts with states and interrupted transitions; images at fixed frames; states in a `.ikui`.

**Commit.** `U16: states and transitions`

---

#### U23 — Models and virtualized lists

**Goal.** Lists and tables of any length, with typed models.

**Steps.**
1. `ui::ListModel<T>` (T35): insertions, removals, moves, updates notified as ranges; derived
   models (filtered, sorted) without copying; a model from a `list<T>` of Ikizama.
2. Native `ListView` and `GridView`: they create only the visible delegates plus a margin, reuse of the delegates (pool), variable heights
   (estimate + measurement), sections with sticky headers, single/multiple selection, navigation from the keyboard, scrolling to an
   index, animations of insertion/removal.
3. `TableView`: resizable and sortable columns, headers, cells per column.
4. `TreeView` (on top of a tree model) if it fits in the task, otherwise one more task.
5. Goal: 100,000 rows at 120 fps while scrolling (benchmark of U06 extended).

**Tests.** Unit tests of the reuse and of the ranges; app tests (scrolling, selection, keyboard); benchmark.

**Commit.** `U23: typed models and virtualized views`

---

#### U23b — `TreeView`

*(divided from U23, decision of the user of 21/12/2026: point 4 of U23 foresaw it)*

**Goal.** A tree of any size on the base of the views of U23.

**Steps.**
1. `ui::TreeModel<T>`: the roots and a function `(T) -> list<T>` (or a `ui::Model<T>`) that gives the children, called only when a
   node opens; it is a `ui::Model<T>` of the visible nodes, in order, which says its changes as ranges (opening =
   `Inserted`, closing = `Removed`): `depth(index)`, `isExpanded(index)`, `expand`, `collapse`, `toggle`, `expandAll`,
   `reveal(value)`.
2. `ui::TreeView`, a `ListView`: the indentation per level and the arrow that opens and closes (space and clicks of the row,
   not of the cells), Left and Right (close or go to the parent, open or go to the first child), states `expanded`/`collapsed`
   and level in the text tree. A tree `TableView` is worth it too (the arrow in the first column).
3. `controls::TreeView` with the colours of the theme, in the gallery.

**Tests.** The model against a naive tree with random changes; app tests (mouse, keyboard, many nodes); benchmark
with an open tree of 100,000 nodes.

**Commit.** `U23b: tree view`

---

#### U24 — Several windows, popups, dialogs

**Goal.** The windows beyond the first.

**Steps.**
1. Secondary `ui::Window`s (properties, modality, children of another), position and size remembered (optional).
2. **Popups** as popup windows of SDL3 (`SDL_CreatePopupWindow`: menus and tooltips that go out of the edges, also on Wayland
   with xdg_popup); `Popup` with closing at the click outside, Esc, focus.
3. Controls that use them: `ComboBox` (also editable), `ToolTip` (delay, position), `Drawer`.
4. `Dialog` (modal to the window, standard buttons, Esc/Enter), `MessageBox` (also that of SDL3 for the fatal errors).
5. Native file dialogs (`SDL_ShowOpenFileDialog`, save, folder) with filters, asynchronous results as signals.
6. DU14: all the windows and the popups in the text tree (a root per window) and reachable by the selectors; in the
   test profile the native dialogs and the `MessageBox`es are fakes: they record the request (title, filters) and answer
   with what the test or `drive` have queued (`ui::test::answerFileDialog(...)`, `answer-dialog`), or
   fail saying that a dialog waits for an answer.

**Tests.** App tests with multiple headless windows (an offscreen target per window), popups opened and closed from the
keyboard, fake file dialogs; manual verification of Wayland, X11, Windows, macOS noted.

**Commit.** `U24: windows, popups and dialogs`

---

#### U25 — Actions, shortcuts, menus

**Goal.** The commands of the application declared once.

**Steps.** (at the start: the open question on the menu bar on Windows and Linux)
1. `ui::Action` (text, icon, shortcut, enabled, checkable, triggered); shortcuts with `Ctrl` that becomes `Cmd` on
   macOS (`StandardKey`: copy, paste, undo, ...), conflicts reported, context (window, application).
2. `Menu` and context menus (popups of U24), submenus, separators, navigation from the keyboard, accelerators.
3. `MenuBar`: **native on macOS** (NSMenu in `gui/src/platform/macos/`, Objective-C++; standard application menu),
   drawn by the library on Windows and Linux (or native Win32, according to the answer).
4. The actions in the buttons and in the toolbars (`Button { action: save }`).
5. The context menu of the text fields (postponed by U22): undo, redo, cut, copy, paste, select all.

**Tests.** App tests (shortcuts, menus from the keyboard); test of the Ctrl/Cmd translation; manual verification of the bar of
macOS (CI: at least the construction).

**Commit.** `U25: actions, shortcuts and menus`

---

### Stage 3 — desktop, completeness and distribution

#### U31 — Hot reload

**Goal.** Change a `.ikui` and see it in the live window, without losing the state.

**Steps.**
1. `ikizama-gui --watch`: watches the files of the program (SDL3 or `gui/src/platform/`), recompiles the changed ones.
2. A changed component: the instances rebuilt, the state preserved where possible (properties of the user by `id` and
   name, scroll position, focus), with the edit and continue of T53b for the functions of the scripts.
3. Compile errors shown as an overlay in the window (and on the terminal) without closing it; they go away when
   the file is correct.
4. Also for the embedded applications (U30): API for the reload.
5. **DU15 — fast path**: a change that touches only the literal value of a property (the comparison of the
   two trees of the `.ikui` files says so) is applied at once to the live instance, without recompiling nor rebuilding; the complete
   compilation follows in the background and confirms. Dragging an item in the editor stays at 60 fps.
6. `ikizama-gui drive --watch` and the MCP server of U12b reload the app when a file changes, preserving the state, and
   the answer reports the reload (or the compile errors): edit, look at the tree, repeat.

**Tests.** Headless tests: change of a file in memory (`MemoryModuleLoader`), reload, state preserved; error and
recovery.

**Commit.** `U31: hot reload of components`

---

#### U32 — Preview in VS Code

**Goal.** See the component while writing it.

**Steps.**
1. `ikizama-gui --preview <file.ikui> [--component Name]`: a window that shows the component (or the first) with example
   values, reloaded at every change (U31) also from the unsaved text sent by the extension.
2. VS Code extension: command "Preview of the component" that starts the preview next to the editor (separate window),
   updates it from the open document, synchronizes the selection (click on an item → line in the source, cursor → item
   highlighted) if reasonable.
3. Example values for the properties (`#[ui::preview(...)]`, an attribute declared by the module `ui` with T78a, without
   touching the compiler; form to decide in the task).
4. **DU15 — design mode** (`--design`): the component instantiated without the logic of the app (handlers not run,
   models with example data, timers stopped), the last good state shown while the file does not compile; a
   JSON-RPC protocol with the extension (the frame of LSP/DAP, the commands of `drive` of U12b plus those of the editor): picking (U09)
   with the object of the source of every item (U18), rectangles, insertion positions of the layouts (U08), the
   overlay of selection and guides; theme and density switchable (U20). It is the canvas of the editor of U36.

**Tests.** E2e tests of the extension (with `IKIZAMA_LSP` and a headless `ikizama-gui`); tests of the protocol of the preview.

**Commit.** `U32: component preview in VS Code`

---

#### U35 — Core of the designer

**Goal.** DU15: the operations of the visual editor as changes of the text of the `.ikui` files, without a window.

**Steps.**
1. In the language server (next to the semantic model, U19): the **model of the objects** of a `.ikui` (components,
   objects, properties with the literal value or the binding, `id`, repeaters), with the stable path of every object
   (the same of U18) and the position in the text.
2. **Operations** → minimal changes of the text: insert an object (a control of the catalogue, U18) at a point of a
   layout, remove it, move it (in the same parent or in another), change its order, set and remove a
   property (literal; a binding as a written expression), give an `id` when an operation needs it (anchors
   towards a sibling), wrap in a layout and remove the wrapper, duplicate. The fragments written by the formatter
   (U19); comments and formatting of the rest untouched.
3. LSP requests of its own (`ikui/designer/...`): the model of a document, the properties of an object with the metadata
   (U10/U18) and the current value, the operations (they answer with a `WorkspaceEdit`), the palette (the components of the
   catalogue and those of the project).
4. An operation on a file with syntax errors works on the healthy part or is refused with the reason, never a wrong
   change.
5. `gui/docs/designer.md`: the model, the operations, the protocol.

**Tests.** For every operation starting `.ikui` files and the expected ones after it (`IKIZAMA_BLESS=1`, like the tests of the formatter);
every result recompiles and its text tree is the expected one; LSP sessions (`tests/lsp/sessions`); fuzz: random
operations on example files always give a file that compiles.

**Commit.** `U35: the designer core (.ikui object model and edits)`

---

#### U36 — Visual editor in VS Code

**Goal.** DU15: the WYSIWYG editor of the `.ikui` files, inside VS Code, on top of U32 (canvas) and U35 (edits).

**Steps.** (at the start: the open question on the canvas and on the panel)
1. Command "Open in the visual editor" of a `.ikui`: the canvas (the preview in design mode, U32) next to the text.
2. **Selection** on the canvas (click, Esc for the parent, multiple selection) synchronized with the view **Structure**
   (the tree of the objects) and with the cursor in the text, both ways.
3. **Moving and resizing**: handles for the items with free geometry, guides and snapping to the siblings and to the
   grid; inside a layout, dragging changes the order or the cell (insertion indicator of U08); during the
   dragging the fast path of U31, at the release a single change (a single undo).
4. **Palette** (view of the extension): the controls (U21) and the components of the project by category, dragged onto the
   canvas inside a layout or an item.
5. **Property panel** (webview): the properties of the selected object by groups with the suitable editor (colour,
   font, number, enum, resource files, names of the theme), literals editable, bindings shown as an expression with
   "edit in the text", signals with the jump to the handler (or its creation as a method).
6. Commands: delete, duplicate, wrap in `Row`/`Column`/..., copy and paste of objects (as `.ikui` text), preview
   in light/dark/density and at several sizes of the window.
7. Undo and redo of VS Code (every action is a `WorkspaceEdit`); the text changed by hand updates canvas and panels.
8. Documentation: the section "Visual editor" of the guide of the GUI and of the README of the extension.

**Tests.** E2e tests of the extension (`@vscode/test-electron`, headless `ikizama-gui`): open, select, insert from the
palette, move in a layout, change a property, undo, always checking the resulting text and the text
tree of the canvas; recorded sessions of the protocol between extension and preview.

**Commit.** `U36: the visual .ikui editor in VS Code`

#### U37 — Profiler of the applications

**Goal.** Request of the user of 27/12/2026 (with T93 and T94 of PLAN.md): why a window stutters. The profiler of the language says
which function costs; here one needs to know **in which frame** and what made it run.

**Steps.**
1. `ikizama-gui --profile <file>` and `--profile-memory <file>`: the profiler of T93 and T94 on the thread of the VM, for the whole life of the application.
2. The frames next to the profile: the parts already measured by `FrameProfile` (U06) on the thread of the VM and on the main one, the frames over their
   time marked, and for each one the handlers, the bindings evaluated (component and property, with the place in the `.ikui`) and the items created.
3. In VS Code: the timeline of the frames in the panel of T94; a chosen frame shows its call tree.
4. In `drive`/MCP a command that summarizes the slow frames between two actions.

**Tests.** An application with a slow handler and a slow binding: the frame marked and the right cause; the benchmark of U06 before and after (with the
profiler off no allocation in a stable frame).

**Commit.** `U37: profiler of the applications`

---

#### U30 — Embedding from C++

**Goal.** The second way of starting of DU8: a C++ application with an interface in Ikizama.

**Steps.**
1. Public header `ikizama/gui.h` (on top of `ikizama/embed.h` of T45): create the application and the windows, load a
   `.iki`/`.ikui`/`.ikb`, register classes of the host next to `ui`, integrate the loop (the application can have its own
   main callbacks or leave those of the library).
2. **Items in C++**: a class of the host that derives from `Item` and draws with a public API of the renderer (boxes, text,
   images, paths) or with an SDL_GPU pipeline of its own; reactive native properties (U13) exposed to the bindings and to the `.ikui` files.
3. C++ models for the lists (U23) exposed to the script.
4. Installation with `cmake --install` as a component of the CMake package `ikizama` (`find_package(ikizama COMPONENTS
   gui)`), `gui/docs/embedding.md`, example `gui/examples/embedding` (CTest e2e).

**Tests.** The example built against the installed package (like `e2e_example_embedding`), unit tests of the item in C++.

**Commit.** `U30: C++ embedding of the GUI`

---

#### U26 — Drag & drop and rich clipboard

**Goal.** Exchange data with the other applications and inside the application.

**Steps.**
1. Files dragged into the window (`SDL_EVENT_DROP_*`: position, text, files), `DropArea` with acceptance and
   highlighting.
2. Dragging between items of the same application (`Drag` with typed data, dragged image, cancellation), also
   between windows; reordering in the lists of U23.
3. Clipboard with several formats (`SDL_SetClipboardData`: text, HTML, PNG images, MIME types of one's own), asynchronous reading.
4. Dragging towards the outside: not supported by SDL3, to evaluate in the task (platform code) or postpone.
5. DU14: in the test profile the clipboard is in memory (read and written by the test), and the drop of files or text is
   simulated by `ui::test` and by `drive`.

**Tests.** App tests with synthetic drop events; clipboard in round trip (where the CI has a clipboard).

**Commit.** `U26: drag and drop and rich clipboard`

---

#### U27 — Tray and notifications

**Goal.** The application that lives in the notification area and notifies the user.

**Steps.** (at the start: the open question on the notifications)
1. `ui::TrayIcon` on top of `SDL_CreateTray` (icon, tooltip, menu with the actions of U25, click).
2. Notifications of the system in `gui/src/platform/`: Linux with D-Bus (`org.freedesktop.Notifications`, libdbus already loaded
   by SDL), macOS with `UNUserNotificationCenter` (it requires a bundle: with U33), Windows with the toast notifications (AUMID) or
   the notifications of the tray as a fallback.
3. Badge and progress in the taskbar (optional, if simple).
4. DU14: in the test profile tray and notifications are fakes that record (the notifications sent are read by the test and with
   `drive`), and the click on the tray or on a notification is simulated.

**Tests.** Construction on all three platforms; manual verification noted; headless test that the calls do not fail
without a notification service.

**Commit.** `U27: tray icon and notifications`

---

#### U28 — Accessibility

**Goal.** DU10: the applications usable with a screen reader and with the keyboard only.

**Steps.** (at the start: the open question on how AccessKit enters the build)
1. Property `accessible` on every item (role, name, description, value, states, actions), filled by the controls of U21–U25
   and deduced where possible (the text of a `Button`).
2. Accessibility tree updated incrementally (from the delta of the scene graph) and handed to **AccessKit**
   (Windows, macOS, Unix adapters); actions of the screen readers (activate, focus, scroll, set value) brought back as
   events to the VM.
3. Review of the keyboard of all the controls, visible focus, order of the Tab; high contrast theme; scale of the
   text of the system; "reduce motion" (U15).
4. `gui/docs/accessibility.md`: rules for who writes a control.
5. DU14: the text tree of the tests and of `drive` becomes the accessibility tree (same roles, names and states: a
   single source); the selectors by role use the accessible roles; the checks of the layout of U12b add missing accessible
   name, insufficient contrast and order of the Tab.

**Tests.** Accessibility tree dumped as text in the app tests (roles and names of the gallery); manual verification with
Narrator, VoiceOver and Orca noted.

**Commit.** `U28: accessibility`

---

#### U29 — Gallery and example applications

**Goal.** DU13: demonstrate and measure the completeness of the library.

**Steps.**
1. `gui/examples/gallery`: a page for every control, with its variants, light/dark/high contrast theme and density
   switchable.
2. Apps: `counter` (the minimum), `todo` (list with model, filter, saving to a file with T44b/T44d), `converter` (fields,
   validation, bindings), `editor` (simple text editor: large TextArea, open/save with the native dialogs, menus,
   shortcuts, undo, search, files dragged in).
3. Every app has its tests (U12), snapshots of the tree and of the images and a `drive` script (U12b) that goes through it,
   without warnings of the checks of the layout; all run with `ikizama-gui` and from the guide; the gaps found become
   fixes in the task or new tasks noted.

**Tests.** The tests of the apps in the CI (headless), e2e of the start.

**Commit.** `U29: gallery and example applications`

---

#### U33 — Standalone executable

**Goal.** The third way of starting of DU8: distribute an application without Ikizama installed.

**Steps.** (at the start: the open question on signature and notarization)
1. `ikizama-gui bundle app.iki -o out/` : compiles the program and the libraries into a package (bytecode `.ikb`/`.ikl`, assets)
   attached to a copy of the runner (data at the end of the executable or a file next to it; the runner looks for them before the
   arguments).
2. **Windows**: `.exe` without a console, icon and version information (resources written in the PE by the command, without a
   resource compiler), DLLs next to it.
3. **macOS**: `.app` with `Info.plist`, icon `.icns` from the SVG/PNG, libraries in the bundle (`@rpath`); universal if the runner
   is.
4. **Linux**: folder with the executable, libraries with `RPATH=$ORIGIN`, `.desktop` file and icon; AppImage to evaluate.
5. Metadata of the application (name, id, version, icon) from a file of the project or from the arguments.

**Tests.** E2e: pack `counter` and run it headless from the package on every platform of the CI.

**Commit.** `U33: standalone application bundles`

---

#### U38 — Embedded Linux: devices with a screen

**Goal.** An application written for the desktop runs full screen on a device with Linux and a screen (industrial panel, kiosk,
instrument), without a desktop environment, with the touch screen as its only input. Microcontrollers stay outside: the
virtual machine and the GUI need an operating system and a GPU.

**What is there already.** The packages for Linux ARM64, the events of the fingers (`gui/src/window/sdlinput.cpp`), the density
`Touch` of the theme, the tests without a screen. **What is not known**: nothing has been tried on a board. The renderer uses
SDL_GPU, which on Linux has only Vulkan: a board with OpenGL ES alone is not supported, and the driver must have the optional
features that SDL asks for (`SDL_gpu.h`, "System Requirements": `depthClamp`, `shaderClipDistance`, ...; some can be given up with a
property of the device). The SDL that vcpkg builds has the driver `kmsdrm` already.

**Steps.** (at the start: the open question on the board and on the output)
1. **A trial before anything else**: the gallery and Kakeibo on the board of reference, from the ARM64 package, with the
   desktop of its system; note what does not work, and decide with the user whether the goal holds.
2. **Without a desktop**: a kiosk compositor of Wayland (`cage`, `weston` with the kiosk shell); then, if it is decided, the driver
   `kmsdrm` of SDL (with Vulkan, the access to the screen and to the inputs, the keyboard and the cursor).
3. **Full screen**: a property of the window for it (today there is none); rotation of the screen, a cursor that can be
   hidden, what the dialogs, the popups and the tray do where there is only one window.
4. **Touch only**: a keyboard on the screen for the text fields (that of the compositor or a control of the library), the
   controls of the gallery used with the fingers, no function that can be reached only with the hover or the right button.
5. **Measures on the board**: time from the start to the first frame, memory at rest, times of the frames of the gallery and of
   `ikizama-gui-bench`; the goals and the results in `gui/docs/performance.md`, the gaps found become fixes or new tasks.
6. **The package**: the bundle of U33 for Linux ARM64 started by a `systemd` unit; the libraries of the system it needs and the
   oldest C library supported (today that of Ubuntu 24.04), without the parts of the desktop where possible. The release of AccessKit
   has no library for Linux ARM64 (`gui/cmake/AccessKit.cmake`): without one there are no screen readers on the device.
7. `gui/docs/embedded.md`: the boards tried, how to prepare the device, starting at boot, the limits; the README and DU9 updated.

**Tests.** In the CI, on the ARM64 machine: a bundle that starts full screen in a headless Wayland compositor with the software
Vulkan driver, and is driven with touches only. On the board: by hand, with the measures noted.

**Commit.** `U38: embedded Linux`

---

#### U34 — Release of the GUI 1.0

**Goal.** Like T59 for the language: what is needed to declare the library stable.

**Steps.**
1. Complete documentation in `gui/docs/` (guide, reference of every item and control with images, `.ikui`, theme,
   embedding, accessibility, tools), re-read against the real behaviour.
2. Compatibility policy (`gui/docs/compatibility.md`): API of the module `ui` and of the controls, syntax of the `.ikui` files,
   C++ API of `ikizama/gui.h`, appearance of the theme (not stable to the pixel).
3. Performance goals verified and noted; no known error of the platforms; CI green with the sanitizers.
4. Version and `CHANGELOG` (with those of the language), packages of `ikizama-gui` per platform; T60 `[x]` in PLAN.md.

**Commit.** `U34: GUI 1.0`

---

## Notes from the execution

*(add here discoveries that change the following tasks, with date and task of origin)*

- 01/12/2026 (plan): T60 of [PLAN.md](PLAN.md) moved into this file and divided into the tasks U01–U34. The decisions of
  30/11/2026 are DU1–DU7; those of 01/12/2026 (starting in three ways, desktop only, accessibility with AccessKit, native
  menus, tray and notifications, drag & drop, a theme of its own, SDL3_image and lunasvg among the dependencies, gallery and example apps
  as a reference) are DU8–DU13. Correspondence with the old sub-tasks: T60a → U01–U06, T60b → U07–U12, T60c →
  U13–U16, T60d → U17–U19, T60e → U20–U29, T60f → U31–U33 (U12: the image tests brought forward).
- 07/12/2026 (plan, decision of the user): the plan starts from the **version 0.1** of the language (T81) instead of from the
  1.0; only U34 waits for T59. The comparison with the code added the dependencies T78a (U10, U32), T78b (U14, U23), T78c
  (U18, U30), T79 (U10, U14), T80 (U11, U19, U32) and made explicit T44b/T44d (U29) and T59 (U34); T47 entered the 0.1.
  The table U task → T task is in the section "Version 0.1" of PLAN.md.
- 07/12/2026 (T79 of PLAN.md, done): the data of the items hold the handlers as `Traced` (embed) / `TracedValue`
  (native.h), listed by the visit function of the class (`ClassBuilder::trace()`), and observe without holding with
  `Weak`; a cycle item → closure → item is collected. An item whose data outlive its instance (held by the C++ tree
  when the script no longer has the item) loses its `Traced` at the next collection: the tree of the items must hold
  the instance (a `Value` for the root, `Traced` for the children), not only the data. The scripts do not have `weak<T>` (decision
  of the user: possibly after the 0.1, without breaking the `.iki` files). Rules of the finalizers in `ikizama/docs/embedding.md`.
- 07/12/2026 (T80 of PLAN.md, done): for U11, `ikizama-gui` writes the declarations of the module `ui` with
  `ikizama_natives(ui FUNCTION <the function that adds ui> ... INSTALL_DESTINATION ${CMAKE_INSTALL_DATADIR}/ikizama/natives)`
  (or `writeNativeDeclarations()` from an option of its own): installed there, `ikizamac`, `ikizama-lsp` and the extension find them
  by themselves. `ikizama-gui --dap` builds a `dap::Session` with `Options::natives` (its registry) and `Options::run`
  (the program on the main thread, the messages on another); in VS Code `"debugAdapter": ["ikizama-gui", "--dap"]`.
  The documentation of `ui` for hover and completion is given with `document()` (embed `Library`/`ClassBuilder`).
- 09/12/2026 (T81 of PLAN.md, done): the **0.1** of the language is closed (`project(VERSION 0.1.0)`, `ikizama/CHANGELOG.md`,
  local tag `v0.1.0`): U01 can start. Every U task has its T dependencies done, except U34 (T59). Before the 0.1
  T28b was done: the enums (with and without data, generic) of the compiled libraries, so the open question of U20
  (controls in a precompiled `.ikl`) no longer has that limit. The open questions above stay valid; none
  touches the syntax of the `.iki` files. Not verified for the 0.1 (postponed to T59 by decision of the user): the CI and the
  Windows and macOS builds.
- 09/12/2026 (plan, request of the user before U01): the testing reviewed thinking also of the AI assistants. Added
  the decision DU14 (testable and drivable: text tree as the main view, semantic selectors, input from the
  same entry as SDL, deterministic test profile with fakes for dialogs/clipboard/tray/notifications, everything except the
  pixels without a GPU, failures with their artefacts) and the task U12b (`ikizama-gui drive`, MCP server, checks of the layout,
  recording → test); U21 now depends on U12b. Touched in consequence U07 (format of the tree), U09 (a single
  entry of the events), U11 (`--dump-tree`), U12 (rewritten), U24, U26, U27 (the fakes), U28 (tree = accessibility),
  U29, U31 (`drive --watch`) and point 9 of the protocol.
- 09/12/2026 (plan, decision of the user): the tasks reordered in **three stages** to arrive as soon as possible at a
  `.ikui` app with the basic controls (stage 1: U01–U04, U07–U14 with U12b, U17, U18, U20, U21). The IDs do not change; the
  table and the sections follow the order of execution. Moved to stage 2: U05 (it now also brings the items `Image`,
  `Svg`/`Icon`, `Path`, `Layer` and the icons of U20), U06 (it measures the whole stack), U15 and U16 (with their syntax in the
  `.ikui` files: the complete grammar stays written in U17), U19 (U17 gives right away the TextMate grammar of the `.ikui` files).
  Dependencies changed: U07 ← U04, U05 ← U03 + U10, U15 ← U14 + U19, U17 ← U14. U21 closes stage 1 with an example app.
- 09/12/2026 (U01, done): `gui/` with its CMake project (also on its own: `cmake -S gui -B <dir>` includes the toolchain
  of vcpkg with the feature `gui` and adds `ikizama/`), the static library `ikizama::gui` (namespace `ikizama::gui`;
  the internal headers are next to the sources in `gui/src/`, `include/` is only for the public API of U30), the vcpkg
  feature `gui` (SDL3 with vulkan and dbus on Linux, SDL3_image with png and **jpeg** (libjpeg-turbo, in `gui/LICENSES.md`),
  freetype, harfbuzz, lunasvg), `dependencies.h` (the libraries with the versions read at run time, for the `--version` of
  U11), the GPU fixture `gui/tests/gputest.h` (until U03 brings images and textures, `Image`,
  comparison and PNG are in the fixture and the reading of the target is done by it), the test `gui_guitests` (label `gui`), the job
  `gui` of the CI (Windows, Ubuntu GCC and ASan, macOS) and `gui/` in the check of clang-format. No new preset:
  `-DIKIZAMA_BUILD_GUI=ON` on the existing presets. The folders of "Structure of `gui/`" are described in
  `gui/README.md` and are created by the task that fills them. The feature `shader-tools` for `gui/` (option and target that compiles
  the shaders) arrives with the first shader, in U03. Verified locally only Linux GCC; Windows,
  macOS and the ASan job are decided by the CI at the first push.
- 10/12/2026 (U02, done): `gui/src/window/`. `Application` on the main thread (= render thread), driven by the main callbacks
  of SDL in the runner `gui/apps/ikizama-gui` (for now a demo of coloured windows, `--headless --frames --scale --size
  --windows --animate`; U11 puts the scripts there); `VmThread` (thread of SDL with 16 MiB of stack, the compiler and the VM
  recurse; it owns the `embed::Vm`, created and destroyed there) with the interface `Logic` (`start`, `event`, `frame`,
  `closeRequested`, `quitRequested`, `stop`; an exception is logged and exits with 1); `EventQueue` main → VM (SPSC ring
  without locks plus an overflow list under a mutex, wait with `std::atomic::wait`; a wrong order found by the
  test with two threads: `pop()` re-reads the ring under the lock); `FrameExchange` VM → main (three `FrameSnapshot`s that turn by
  swap, one lock per side per frame held for the swap, no allocation at steady state); `CommandQueue` VM → main (open and
  close window, `RequestFrame`, `Quit`). **The protocol of the frames**: the logic calls `requestFrame()` → command →
  the main thread sends a `Tick` (at most one waiting for an answer) → the VM builds the snapshot (or answers "nothing")
  → the main thread draws the windows whose `version` changed or which the system damaged, with vsync;
  an animation asks for a frame inside `frame()` and goes at the pace of the display. The main thread is woken by a user
  event of SDL; the main callbacks call `SDL_AppEvent` also on the thread that does the push (the VM): `handleEvent()` ignores
  the events outside of the main thread. **Headless**: a tick per iteration, virtual time (n − 1)/60 s, the main thread
  waits for the answer (deterministic); without a GPU device everything works except the pixels. **HiDPI**: logical unit =
  pixel / `SDL_GetWindowDisplayScale`; the size asked is converted with scale / density (Windows: coordinates in
  pixels). **Several windows**: one device, one command buffer per frame; only the first acquisition of a swapchain of the frame
  waits, the others do not (XWayland slows a covered window to ~8 fps and it blocked all the others: found with two
  overlapping windows), a window not ready goes first at the next round. **Live resizing**: the frame of the
  new size is built and drawn inside the `EXPOSED` with `data1 == 1` (maximum wait 50 ms), tried only with
  a synthetic event: the real behaviour on Windows and macOS is to verify by hand (the CI does not resize).
  **Tests**: the "real" windows run with the video driver `offscreen` of SDL, which with lavapipe gives a real swapchain
  (still window: zero frames in 1 s); that driver however polls the events (≈2% of CPU when still), the real drivers
  sleep: measured by hand Wayland and X11, 0 ticks of CPU in 3 s when still, 120 animated frames in 2.2 s (60 Hz), three windows
  at 60 Hz. TSan: no preset; queue and exchange compiled on their own with `-fsanitize=thread`, clean (TSan does not model
  `atomic_thread_fence`). ASan+UBSan: the `gui` tests green with `linux-clang-asan`. Windows and macOS not verified
  locally (CI). `Image` and `readTexture()` are now in `gui/src/render/` (the fixture uses them too). For U03: the content
  of a window (`WindowContent`) is only the background colour, the `RenderList` replaces it. For U07: the snapshot is
  a complete copy per frame, to make incremental (only the changed nodes). `std::from_chars` of the floats is missing in the
  libc++ of Xcode 16: `strtof`.
- 10/12/2026 (U03, done): `gui/src/render/` and [gui/docs/rendering.md](../gui/docs/rendering.md). **`RenderList`** (in
  `WindowContent::list`, filled on the thread of the VM with `VmThread::updateContent()`, which empties it, changes the version
  and asks for a frame like `setBackground()`): boxes (radii per corner, border with widths per side and **one** colour, solid
  fill or gradient), outer and inner shadows (`box-shadow` of CSS), affine transformations and nested clips, in logical
  units and in drawing order (the sorting by `z` and tree is done by who builds the list, U07). The snapshot now
  copies the content by assignment and only if the version changed (the lists keep the memory). **A single shader**
  (`gui/shaders/box.{vert,frag}.hlsl`): instances of 144 bytes, quads of 4 vertices (triangle strip from `SV_VertexID`), SDF in
  local units and analytic antialiasing (the distance in pixels with the scale of the transformation), shadows with the method of Evan
  Wallace (erf on one axis, 4 samples on the other), linear/radial/conic gradients with several stops from a storage buffer.
  **Batches** (`batcher.cpp`, without GPU, tested on its own): they are cut only at a change of scissor or of stencil; a thousand boxes
  with different transformations and gradients are one draw call; the shapes outside of the scissor are discarded. **Clip**: an
  aligned rectangle is a scissor (rounded to the pixels like the boxes); rounded or rotated uses the stencil (shape
  drawn with increment at the push and decrement at the pop, content with `EQUAL` at the depth, up to 255 levels), with
  the stencil created only for the windows that need it (`RenderSurface`). **Decision taken (step 6)**: sRGB colours
  with straight alpha in the API, premultiplied everywhere afterwards; the blending in sRGB like the browsers; the **gradients in OKLab
  by default** (no grey between blue and yellow), with `ColorSpace::Srgb` to reproduce a mockup and `LinearSrgb`,
  premultiplied interpolation like CSS, dithering against the banding. **Pixel snapping**: the aligned boxes have the sides
  on whole pixels and the borders rounded down (minimum 1 pixel: a border of 1 stays one pixel at 1.5x), the thin
  lines become one pixel. **Known limits**: the edges of the stencil clips are not antialiased (a layer with a
  mask is needed, U05); one colour per border; inner corners of borders with different widths circular instead of elliptical.
  Pipeline of the shaders (`gui/cmake/Shaders.cmake`, option `IKIZAMA_GUI_SHADER_TOOLS` that adds the
  vcpkg feature `shader-tools`, target `ikizama-gui-shaders`; the GCC job of the CI `gui` checks the compiled ones). The
  runner shows a demo of the renderer (cards with shadows, gradients, a rotated clip with `--animate`); verified in a
  real window on Wayland with the screenshot layer of Mesa (`VK_INSTANCE_LAYERS=VK_LAYER_MESA_screenshot`), a useful
  way to see the frames of a real window also in the following tasks. Tests: `batchertests.cpp` (CPU) and
  `renderertests.cpp` (9 reference images in `gui/tests/references/renderer/`: radii, borders, gradients in the three
  spaces, shadows, nested and rotated clips, transformations, scales 1x/1.5x/2x; exact pixels where they matter). Windows and macOS
  not verified locally (CI; in particular DXIL and MSL of the storage buffer of the gradients). For U04: the text
  adds a type of instance with a texture (atlas of the glyphs), so the batches are cut also by texture; for U05: the
  offscreen layers give the antialiased clips and the group opacity.
- 10/12/2026 (U04, done; decision of the user at the start of the task): **default font Inter 4.1** (variable 100–900,
  regular and italic, OFL), embedded in the library from `gui/assets/fonts/` (`gui/cmake/embed-fonts.cmake`, array of
  bytes: half a second of CMake, the compilation is instantaneous); **the fallbacks of the other scripts come from the system
  fonts**, looked for without fontconfig in the standard folders of every platform (`gui/src/platform/fontfolders.cpp`) and
  only when a cluster has no font: the files sorted by preference (Noto Sans, Noto, the common sans-serifs, the regular
  styles first), scanned one at a time reading only the character map (FreeType stream on SDL), the winning
  face loaded. Noto Sans Arabic/Hebrew/JP and Noto Color Emoji (OFL, LFS) are only in `gui/tests/fonts/`; the
  profile of the tests turns the system off (`FontCollection::Options::systemFonts`). Measured here (Debug, 359 font files):
  the first Japanese text 82 ms (listing, 10 faces scanned, a CJK collection loaded), then Arabic and Hebrew 1–2
  ms, the first emoji 13 ms. `gui/src/text/` ([gui/docs/text.md](../gui/docs/text.md)): `FontFace` (a face of a
  file) and `Font` (face + weight + style: axis `wght`, **synthetic bold and oblique** like the browsers, HarfBuzz for the
  positions and FreeType for the outlines), `FontCollection` (families, weight matching of CSS Fonts 4, `FontStack`
  per families/weight/style kept in a cache, fallback per grapheme cluster with the emoji on a colour font),
  `layoutText()` → `TextLayout` (plain data in logical units, positions = byte offsets of the UTF-8): ICU graphemes,
  bidi `ubidi` per paragraph, HarfBuzz shaping per run (font, script, level) with the whole text as context, units
  = graphemes or ligatures, line breaking UAX #14 for the locale with the Japanese **kinsoku** as an option
  (`LineBreakRules::Strict`), trailing spaces hanging, words too long cut, `maxLines`, **ellipsis** at the end
  (also on several lines), at the start or in the middle (on one line), alignments Start/End/Left/Right/Center/**Justify**,
  line height (half-leading of CSS), letter spacing, tabs as fixed spaces, spans with weight, italic, colour,
  underlined, struck through and link; questions for U08/U22: `caretAt`, `positionAt`, `rangeRects` (visual pieces in the bidi),
  `spanAt`, `next/previousPosition`. **Drawing**: `RenderList::drawText`; the **atlas of the glyphs**
  (`gui/src/render/glyphatlas.h`) is in memory (pages 1024² premultiplied RGBA, shelves, LRU per frame, never the page
  of the current frame) and the renderer uploads only the changed rows, one texture per page; the glyphs are instances of the
  **same shader as the boxes** (type `Glyph`, the texture coordinates in place of the radii), so boxes and text are in the
  same batches and only a change of page cuts them. Positioning: baseline on the pixel, pen on the quarter of a pixel (one
  raster per quarter), light hinting only vertical; rotated, stretched or beyond 256 px: raster at the scale of the
  transformation, filtered. Greyscale antialiasing (no subpixel RGB); since the blending is in sRGB the light
  text on dark looked thin: the coverage has a gamma that goes with the luminance of the colour (1 for black, 0.7
  for white). Tests: `textlayouttests.cpp` and `fonttests.cpp` without GPU, `texttests.cpp` (batches and 6 reference
  images in `gui/tests/references/text/`: Latin at sizes, weights and styles on light and dark at 1x/1.5x/2x, Arabic,
  Hebrew, Japanese, emoji and mixed lines, paragraph layout, transformations; plus exact pixels). The demo of the runner has the
  text; seen in a real window on Wayland (screenshot layer of Mesa): the other scripts arrive from the system
  fonts. The fixture `render()` of the tests of the renderer is now `gui/tests/rendertest.h`. The job `gui` of the CI downloads the
  LFS files (kept in the cache). Windows and macOS not verified locally (CI: in particular the folders of the system
  fonts and the binding of the sampler in DXIL/MSL). **Limits** (in `text.md`): a single size per layout (the spans
  change neither size nor family), a single caret at the boundaries of direction, no tab stops, letter spacing
  also on the cursive scripts, COLR v1 without gradients, the order of the system fonts is a heuristic on the names of the files.
  For U07: the item `Text` keeps a `TextLayout` (redone when text, style or width change) and the `FontCollection`
  is with the tree of the items on the thread of the VM; for U08: `layoutText` measures without GPU; for U22: caret, hit test and
  ranges are there, the double caret and the visual navigation by line are missing.
- 10/12/2026 (U07, done): `gui/src/items/` ([gui/docs/items.md](../gui/docs/items.md)) and
  `gui/src/render/scenegraph.*`. **`Item`**: shared objects (`std::shared_ptr`, like the data of the classes of the host of
  T78a), the tree keeps the children; a parent that disappears leaves the children without a parent (they live if someone holds them);
  cycles and the root of a scene refused. Geometry in the units of the parent with explicit or **implicit** size
  (QML: without `width` it is `implicitWidth`, `resetWidth()`), `z`, `visible`/`enabled`/`opacity` with the effective values,
  `scale` and `rotation` (degrees) around `transformOrigin` (nine points, centre by default; the quarter turns exact),
  `clip`; `itemTransform`/`sceneTransform`/`mapTo*`/`mapFrom*` (`Transform::inverted()`). **Choice**: the `clip` cuts
  only the children, not the drawing of the item (like `overflow: hidden` of CSS, different from QML): a rounded card with
  `clip` keeps its shadow; the clip of a `Rectangle` follows its radii. **Primitives**: `Rectangle` (white colour by
  default, gradient in the units of the item, radii per corner, border, outer and inner shadows) and `Text` (text or spans,
  style of U04, does not wrap by default like QML; implicit width = natural, implicit height = that of the
  lines in the width; `verticalAlignment`; without a scene no fonts and size 0). For the items written in C++
  (U30): `paint(RenderList&)` in the units of the item, `update()`, `polish()`/`requestPolish()`/`setImplicitSize()`,
  `geometryChanged()`, `sceneChanged()`, `clipRadii()`, `describe()`. **Scene** (`Scene`, one per window,
  `VmThread::scene(id)`): root that fills the window (the `contentItem` of QML), ids of the nodes (reused after their
  `Destroy` has left) and references `@n` (never reused in the scene); a change marks the item dirty
  (properties, drawing or children) and asks for a frame; `update()` does the polish and writes the **delta** of only the dirty items
  (`Destroy`, `Root`, `Properties`, `Paint` = a `RenderList` in the units of the node, `Children` sorted by z). **Scene
  graph** on the main thread (`SceneGraph` inside `Window`): it applies the deltas (the paints swapped, not copied) and
  flattens the nodes into the list of the window (`RenderList::append()`: composed transformations, alpha × inherited
  opacity, clip around the children) only when something changed. Opacity multiplied along the tree like QML;
  the group opacity with the layers of U05. The snapshot no longer copies the lists: `WindowContent::delta`;
  `FrameExchange::take()` is no longer const (the deltas are consumed) and two frames published without a `take()` are merged
  (`FrameSnapshot::follow()`, the deltas are sequences of operations); the main thread processes the commands after the
  `take()`, so the windows opened by the VM exist before their first delta. `VmThread::updateContent()` is gone;
  `ApplicationOptions::fonts` (the tests turn off the system fonts) and the `FontCollection` created by the VM at the first
  window. **Text tree** (DU14, [gui/docs/testing.md](../gui/docs/testing.md)): `dumpTree()`, a line per item:
  `@n Type #name "text" [x,y wxh]` with the rectangle in the window (transformed bounding box), states `hidden`,
  `disabled`, `offscreen`, `elided`; options `onlyVisible`, `properties` (the non-default properties), `maximumText`;
  whole numbers or with two decimals, colours `#rrggbb[aa]`. The demo of the runner is made of items (seen in a real
  window on Wayland with the screenshot layer of Mesa, `VK_LAYER_MESA_SCREENSHOT_CONFIG="frames=60;output_dir=..."`).
  **Measurements** (Release, `SceneTests.Benchmark` with `IKIZAMA_GUI_BENCHMARK=1`, 10,000 rectangles): construction 1.7 ms, first
  frame 4.5 ms on the VM and 4.4 ms on the render thread, a frame with one item changed **less than 1 µs** on the VM,
  flattening again the 10,000 nodes 0.28 ms on the render thread (only in the frames with changes; for U06: if it matters, the
  lists of the still subtrees are kept). The local preset `linux-gcc-release` now has `-DIKIZAMA_BUILD_GUI=ON`. Tests:
  `itemtests.cpp` (tree, coordinates, states, delta: a colour = a `Paint` of one node, a position = a `Properties`,
  a z = the `Children` of the parent; removal = `Destroy` of the subtree; `Text`; expected text trees),
  `scenegraphtests.cpp` (flattening, merged deltas = deltas in sequence, frames not taken merged, `append()`),
  `itemrendertests.cpp` (images in `gui/tests/references/items/`: shapes at 1x and 2x, texts), `applicationtests.cpp` (the
  scenes arrive at the main thread without GPU; the items drawn). Clean with ASan+UBSan (Clang). Windows and macOS
  not verified locally (CI). **For U08**: the layouts read `implicitWidth()` (it does the polish if needed) and can use
  `geometryChanged()`; a layout that changes the geometry in the polish goes before the emission of the delta (the loop of the
  polish in `Scene::update()` accepts new requests while it runs). **For U09**: hit test with
  `sceneTransform().inverted()` and the clips of the ancestors, `isEffectivelyEnabled()`. **For U10**: the item does not yet have the
  place for its instance of the script (the note of T79: the tree must hold the instance, `Value` for the root, `Traced`
  for the children), to add there; the `Text`s outside of a scene could have the fonts of the module; the gradients of the
  `Rectangle`s are in units of the item (relative to the size to decide for the scripts). **For U05**: group
  opacity and antialiased clips with the layers; a node draws under all its children (no content above the children).
- 10/12/2026 (plan, decision of the user after U07): a **visual editor (WYSIWYG) of the `.ikui` files** with drag & drop and
  property panel, **in VS Code** and **before the GUI 1.0**: the decision DU15 (the `.ikui` is the only source,
  every action is a change of the text; core in the language server, canvas in the preview in design mode, extension
  that connects them) and the new tasks **U35** (core of the designer) and **U36** (visual editor), in stage 3 after U32. The
  foundations are steps marked "DU15" in the tasks before: U05 (resources relative to the file), U08 (insertion positions of the
  layouts, properties per child as properties), U09 (picking separate from the input, overlay), U10 (metadata of the
  properties), U12b (position in the source in the tree), U17 (syntax editable by a program), U18 (link
  instance ↔ source, catalogue of the components), U19 (formatted fragments), U20 (theme switchable from outside), U21
  (metadata and palette of the controls), U31 (fast path of the literals), U32 (design mode). New open question of U36
  (the canvas: native window or webview). U07 is not to redo: stable references, text tree and scene graph already serve
  the editor; in U18 the `Item` receives the place for the link with the source.
- 12/12/2026 (U08, done): `gui/src/items/` ([gui/docs/layout.md](../gui/docs/layout.md)). **Two passes** in
  `Scene::updateLayout()` (called by `update()`, and by the program to read the geometry at once): `polish()` measures from the
  bottom (lazy: reading the implicit size of a child measures it first), `arrange()` arranges from the top, in rounds by
  depth (parents before the children; what a round changes goes into the next round, with the polish in between; after 1000 rounds
  a warning). A child tells the parent what changed (`Item::childChanged(child, ChildChange)`: position, size,
  implicit size, visibility, layout properties, anchors, added/removed/moved), never while the parent is arranging;
  so a change redoes only the touched subtree and the ancestors that change, once per frame. **Assigned
  size** (decision taken here, different from QML): what a layout or the anchors give (`assignWidth()`) hides the
  size set by the program without replacing it; the layouts read the one set as preferred, and a child that
  leaves the parent returns to its own; `hasDefiniteWidth()` (set or assigned) makes a `Text` wrap. Rule: an
  implicit size never follows the given one (the `Text` keeps the natural width, the `Flow` that of one row),
  only the other axis can (the height of a wrapped text), so the layout converges. **Anchors** with the rules of QML (towards the
  parent or a sibling, `ofParent` follows the item into another parent; baseline with `Item::baselineOffset()`; siblings
  first, a cycle is a warning with `Scene::setOnWarning()`, connected to the log of the `VmThread`); ignored in the children of
  positioners and layouts. **Positioners** `Row`, `Column`, `Flow` (spacing, padding, alignment, flow; they never size the
  children). **Layouts** `RowLayout`, `ColumnLayout`, `GridLayout` on a single grid engine: per child min/preferred/max,
  fill, stretch, cell and span, alignment, margins (`LayoutProperties`; the defaults from `Item::sizeConstraints()`, a
  layout inside a layout fills as in QML); the distribution in `layoutsolver.h`. **Difference from QML**: without any
  fill the leftover space stays at the end (QML spreads it among the cells); a single track (the column of a `ColumnLayout`)
  takes the whole length, so the alignment works. **No FlexBox** (step 3, decided here): grow = fill with
  stretch, basis = preferred, shrink = towards the minimum, wrap = `Flow`, justify-content = an empty `Item` that fills; a
  second model for the same layouts would divide controls, editor (DU15) and guide. **RTL**: `Item::layoutDirection`
  inherited (left→right at the root), mirrors Row/RowLayout/Flow/columns of the grid/alignments and the horizontal
  anchors (like `LayoutMirroring` of QML); padding and margins stay physical. **DU15**: `Item::insertionAt(point)` →
  `Insertion` (free position for an `Item`, index for Row/Column/linear layout/Flow with the line to highlight, cell
  for `GridLayout` also new); properties per child and anchors are plain data of the item, with the names that the scripts
  will use (`layout.fillWidth`, `anchors.margins`): U10 exposes them by name. **Text tree**: after the properties of the type,
  `anchors=fill:parent anchors.margins=8`, `layout.fillWidth=true`, and `spacing`/`padding`/`columns`/... of the containers.
  **Measurements** (Release, `LayoutInvalidationTests.Benchmark`, 10,000 rectangles in 100 `RowLayout`s in a `ColumnLayout`):
  first layout and frame 3.4 ms, a child that changes width 13 µs, the window resized 0.9 ms. Tests:
  `layoutsolvertests.cpp`, `layouttests.cpp` (anchors, positioners, layouts, limit cases min > max/empty/invisible, RTL,
  wrapped text, invalidation with counters, tree, insertion) without GPU, `layoutrendertests.cpp` (2 images in
  `gui/tests/references/layout/`, left→right and mirrored). Clean with ASan+UBSan (Clang). Windows and macOS not
  verified locally (CI). **Limits** (in `layout.md`): anchors of the children of a layout ignored silently (U12b can
  report them), spans distributed in equal parts, no alignment to the baseline in the layouts. **For U10**: expose
  `Anchors` and `LayoutProperties` as grouped properties (`anchors.left: parent.left` becomes an `AnchorLine`
  `ofParent`); `Scene::updateLayout()` serves a script that reads the geometry right after changing it (or it is
  made lazy at the reading). **For U09**: the hit test uses the geometries after `updateLayout()`. After the commit, on a question
  of the user ("how do I try the layouts live?"): `ikizama-gui --demo layout [--rtl] [--animate]` (a window made
  only of anchors and layouts; the text tree printed at the closing; test `gui_runner_layout`). The demo found an
  error: with little space all the columns shrank together, so a side bar of fixed width gave way to
  a wrapped paragraph (preferred width = a single line); now **the columns that fill give way first**, then the others
  (like the fixed width of the children without fill of QML).
- 12/12/2026 (U09, done): `gui/src/items/` ([gui/docs/input.md](../gui/docs/input.md)). **A single entry** (DU14): the
  main thread translates the events of SDL (`window/sdlinput.h`, `SdlInputTranslator`: coordinates of the window →
  logical units with `SDL_GetWindowPixelDensity` / scale, the normalized touches, the "mouse" copies of touches and pens
  discarded and touches and pens translated separately) into the **input of a window** (`items/input.h`: `PointerInput`,
  `WheelInput`, `PinchInput`, `KeyInput`, `TextInput`, `WindowFocusInput`), which goes through the queue of the thread of the VM
  (`events::Input`) to the **router** of the scene (`InputRouter`, `Scene::input()`); the simulated input enters the same way
  (`Application::postInput()`). The events stay plain data (the queue does not allocate): a text over 63 bytes arrives in
  several `TextInput`s, cut between the characters (a `std::string` in the `variant` also gave a false `-Wmaybe-uninitialized`
  of GCC 15 in Release). **Hit test**: the stack of the items under the point from the topmost (children by z, then the last ones, before
  the parent), with the transformations, `contains()` (rounded for `Rectangle`) and the clips of the ancestors; hidden,
  disabled and `inputTransparent` skipped with their children; **only the items that take input are targets** (buttons,
  hover, wheel, pinch, a cursor, the focus at the click): a `Text` on top of a button does not stop the clicks. **Press** to the
  first that accepts the button and does not do `ignore()`, which **captures** the pointer until the release of the last button;
  the capture is cancelled (`pointerCancelled()`) if the item leaves, is hidden, is disabled, if the window becomes
  inactive or if an ancestor takes it: the **filters** of the ancestors (`filterChildPointerEvent()`, like
  `childMouseEventFilter` of QML, from the outermost) and `setKeepsGrab()` (the `keepMouseGrab` of QML). Clicks in a row from SDL
  for the mouse, counted by the router otherwise. **Hover** in the CSS way (the topmost target and its ancestors; a covered
  sibling no), redone at every frame if the mouse is still and the items move; **cursor** from the target or from its first
  ancestor that has one, that of who captures during the capture (command `SetCursor`, system cursors of SDL: no
  hands). **Keyboard and focus** (decision taken here): `FocusPolicy` like Qt (`None`/`Tab`/`Click`/`Strong`); keys to the
  focus and up through the ancestors, a Tab not taken moves the focus in the **Tab chain** (order of the tree, `setTabNext()`
  for an explicit order, Ctrl/Alt/Super+Tab no); a click gives the focus to the first ancestor of the pressed item with focus at the
  click, a click on the void leaves it where it is (like Qt); **focus scopes** that remember their item; **visible focus** only
  from the keyboard (`:focus-visible` of CSS); active focus only with an active window; text to the item with `acceptsTextInput()`,
  which turns on the input method of the window (command `SetTextInput`, base of U22). **Minimal set chosen (step 6)**:
  only `MouseArea` (signals with `items/signal.h`, clicks and double clicks, hover, wheel and pinch on request, cursor, drag of
  an item with axis and limits, `preventStealing`); no handlers in the Qt 6 way (a second model for the same things);
  `Flickable` (content in `contentItem()`, explicit size or the extent of the children, **clip active by default**,
  different from QML; drag with a threshold of 8 that takes the press away from the child, a press during the motion stops it and is not a
  click; **inertia** with exponential decay (τ = 0.4 s, the speed of the last 0.1 s), **elastic edges** with the
  curve of iOS, return with a critical spring, the four `BoundsBehavior`s of QML; wheel in steps of 48 animated by a
  spring, at once for a trackpad, which passes to the outer Flickable at the edge; `scrollTo()`, `flick()`) and `ScrollBar`
  (separate item connected to a Flickable: draggable thumb, a page with a click on the track, visible only if it
  scrolls). The motions are computed from their start to the time of the frame (exact, deterministic in virtual time) through
  a generic hook: `Item::requestAnimation()` → `animate(seconds)` called by `Scene::advance()` at the start of the frame
  (the thread of the VM asks for another frame as long as an item animates). **DU15**: `InputRouter::pick()` (all the items under
  a point, also disabled and transparent, with a filter) and the **overlay** `Scene::overlay()` (a second
  tree on top of the items, created at the first request, outside of the text tree, of the input and of the picking;
  `SceneDelta::Kind::Overlay`). **Text tree**: states `focused`, `visible-focus`, `hovered`, `pressed`, `dragging`,
  `flicking`; properties `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `acceptedButtons`, `hoverEnabled`,
  `contentX/Y/Width/Height`. Tests: `inputtests.cpp` (23, without GPU, synthetic events and virtual time: hit test with shapes,
  rotations, clips, z; propagation and capture; cancellations; clicks and double clicks; drag; hover and cursor; Tab chain,
  keys, focus at the click, scopes, visible focus; Flickable: theft of the press, inertia (the distance = v × 0.4 s), elastic
  edges and return, nested wheel; ScrollBar; overlay; animations; translation of SDL; input of
  an application through the queue). Demo **`ikizama-gui --demo input`** (buttons, draggable card, list of 60
  rows with its bar, status line, P for the picking in the overlay; `--animate` scrolls the list and
  turns the focus with Tab; test `gui_runner_input`): seen in a real window on Wayland with the screenshot layer of Mesa
  (focus ring, list in motion); the use with a real mouse and with a trackpad is to try by hand. Fixed two problems
  already present found with ASan: `WindowedTests.AnimationDrawsContinuously` failed ~1 time in 10 (one drawing more for
  the expose of the window; now it waits for 11 drawings) and the counter of the frames built was incremented after the
  publication. Clean with ASan+UBSan (Clang); Release GCC without warnings. Windows and macOS not verified locally (CI;
  in particular the coordinates in pixels of Windows and the density of macOS). **Limits** (in `input.md`): no phases of the
  wheel of the trackpads in SDL3 (no bounce nor flick with the trackpad), pen without buttons nor tilt, no two-finger
  gestures on the touch screens, no long press (timers of U10) nor shortcuts (U25). **For U10**: expose the
  signals of `MouseArea`/`Flickable` as handlers of the scripts, the input properties (`focusPolicy`, `cursor`, ...) and
  `forceActiveFocus()`; the timers for the long press. **For U12/U12b**: the simulated input is there (`postInput()`); the
  selectors and `click` at the visible centre use `itemsAt()`/`pick()` to say whether an item is covered. **For U22**:
  `acceptsTextInput()`, `TextInput`, `SetTextInput`; the preedit and the position of the candidate are missing.
- 12/12/2026 (U10, done): `gui/src/module/` ([gui/docs/module.md](../gui/docs/module.md)), example
  `gui/examples/counter.iki`. **The module `ui`** (`UiModule`, registered in a `NativeRegistry` next to the standard
  library): every item of U07–U09 is a class of the host with the hierarchy of the library (`ui::Item` → `Rectangle`,
  `Text`, `MouseArea`, `Flickable`, `ScrollBar`; `ui::Positioner` and `ui::Layout` abstract); the **constructors** have
  as a named argument every writable property of the class and of the bases, plus `children` (generated by a builder,
  `ItemClass`, which declares once property, type, getter/setter, metadata and documentation); properties as fields
  (reading a geometry does the layout first), `add`/`insert`/`remove`/`removeFromParent`, `children`/`parent`; views
  `item.anchors` (lines with a check of the axis, `fill`, `centerIn`, margins, `fillParent()`, `centerInParent()`,
  `clear()`), `item.layout`, `area.drag`. **Values**: `ui::Color` (`rgb`, `rgba`, `hsl`, `oklch`, `color("#…")` with the
  148 names of CSS, `withAlpha`), `Point`, `Size`, `Rect`, `Font`, `Shadow`, immutable, compared by value and
  printable; 15 enums of the module; `ui::Key` (constants and `Key::of("a")`; the keys stay `int`). **Identity**: the instance
  of the script and the item are the same thing (`children[0] === label`), also for a class of the script that extends an
  item (T78c): the link goes through an `ItemAttachment` of the item (new in `item.h`, which also receives the keys not taken
  by the C++ class), which holds the instance and the handlers as traced references (T79); the trace function of
  `ui::Item` traces handlers and children, the window traces the root: **a cycle item → closure → item is collected**
  when it leaves the tree (test). **Handlers**: a method `onX` per signal; every call adds one (the keys, one
  per item: it decides whether the key is taken); they receive their event (`ui::PointerEvent`, `WheelEvent`, `PinchEvent`,
  `KeyEvent`), `fun (_event) { }` if it is not needed. **Windows and loop**: `ui::Window(...)` (root `content`, `title`,
  `width`, `height`, `color`, `open`, `close()`); `ui::run()` is **optional**: it runs the events inside the top level
  until `ui::quit()` (`VmThread::runEventLoop()`, a nested loop; the code after runs while the application closes),
  without it the events run after the top level; for this `embed::Vm` allows `call()`/`invoke()` from the host while
  the top level runs (`Vm::State::running`, test `callsFromTheHostWhileTheTopLevelRuns`). Runtime error in a handler or
  in a timer: reported (`ScriptOptions::onError`, by default the log) and the application goes on; in the top level: log and
  exit with 1 (`os::exit(n)` with n). **Timers** (`ui::after`, `ui::every` → `ui::Timer` with `running`, `interval`,
  `stop()`): on the thread of the VM at the clock of the frames (`VmThread::startTimer()`), they fire before the frame of the tick in
  which they expire (what they change is in that frame, without one more frame); a timer started by one that fires counts from the
  moment in which that one expired, so `every` **does not drift** (unless it is late by more than its interval: no
  bursts after a pause); headless in virtual time (deterministic), with the windows a new command `WakeAt` makes
  the main thread arm a timer of SDL that wakes it. **DU15**: `PropertyMetadata` of `native.h` (group,
  default, minimum, maximum, step, editor) with `NativeClass::metadata()`, and `NativeClass::children()` (the class of the children
  allowed, inherited); written and re-read by the declarations of T80 (`"group"`, `"default"`, ..., `"children"`); groups
  used: Geometry, Appearance, Text, Layout, Input; editors `color`, `font`, `multiline`. The read only is already in the
  declarations (property without a setter). **Runner**: `ikizama-gui program.iki [arguments]` (`ScriptLogic`: it compiles
  with the standard library and `ui`, warnings in the log, closes if the program ends without windows); the rest (`.ikb`,
  rendered diagnostics, screenshot) stays to U11. Tests: `moduletests.cpp` (13: tree of a script and of the counter, clicks
  simulated with `postInput()` and hover, class of the script that extends `Rectangle`, values/enums/views, error of a
  handler, keys to the focus, timers in virtual time, `ui::run()`/`quit`, closing of the last window, errors of the top
  level, collection of the cycles, metadata in the declarations, reference image `module/counter.png` at scale 2); also
  with `IKIZAMA_GC_STRESS=1` and `=full`; whole suite of the language green (136), GUI green with lavapipe; Release GCC
  without warnings. Two text tests already present (`ItemRenderTests.Texts`, `TextRendererTests.Transforms`) differ
  by a few pixels on the real GPU of the machine (not with lavapipe, with which the references are written): to keep
  in mind.
  **Deviations from the plan**: the geometry is `real` (`width: 100.0`): the language does not convert `int` to `real` (D2) and
  `ui::rgb(0x3366ff)` of the plan cannot be written because **there are no hexadecimal literals** (the examples use
  `ui::color("#3366ff")`; `ui::rgb(int)` stays for the computed values); `() => { ... }` does not exist (a body with
  statements is `fun () { ... }`). Added to the plan of the language as T89 (hexadecimal,
  binary, octal literals, separators) and T90 (integer literals where a `real` is expected); when those are done, the examples are rewritten. **Limits**: no bindings (U13/U14: a property that follows
  another is reassigned in a handler), no gradients nor images in the module, errors of use `E0505`/`E0508` until
  U14 decides the codes of the GUI, `children` is a copy. **For U11**: the runner is already there for the `.iki` files; missing are
  `--screenshot`, the `.ikb`, the diagnostics rendered with the sources and the `--dap` of T80 with `ScriptLogic`. **For U13/U14**:
  the properties are already properties of the host with metadata; the signals are `items/signal.h` connected by the `onX`.
- 12/12/2026 (U11, done): the runner `ikizama-gui`, the guide, the first examples ([gui/docs/tools.md](../gui/docs/tools.md),
  [gui/docs/guide.md](../gui/docs/guide.md), [gui/docs/reference.md](../gui/docs/reference.md)). **Runner**
  (`gui/apps/ikizama-gui/main.cpp`): `.iki` (compiled with the modules) or `.ikb` (loaded and verified; `ScriptLogic` chooses
  from the extension), arguments of the script, the options of `ikizama` (`--version`, `--help`/`-h`, `--lib-path`, `--allow-*`;
  no `--color`: the `Error::text` of the embedding is without colours), `--option=value` for all the options with a value;
  **exit codes** of the tools (`driver/exitcodes.h`: 1 compilation, 2 runtime of the top level, 3 `.ikb` not
  valid, 4 library, 64 command line, 66 unreadable file, 73 screenshot not written; before every error was 1): the main
  callbacks of SDL give only 0/1, so `SDL_AppQuit` calls `SDL_Quit()` and `std::exit(code)`. **Diagnostics** rendered
  like `ikizama-dev run` (the warnings with the sources and the summary, `DiagnosticBag`), on stderr; the `Info` messages of the app
  (missing GPU) are not printed. **Error window** (`SDL_ShowSimpleMessageBox`, on the main thread at every round and
  at the end): `--error-window auto|always|never`, auto = without a terminal and not headless (`platform/terminal.h`: on Windows
  redirected stderr or a console shared with another process, `GetConsoleProcessList`; elsewhere `isatty` of stderr or
  stdin); the executable stays of the console subsystem on Windows (WIN32 would lose the output when launched from a prompt: to
  review with the bundle of U33). **Headless**: `--dump-tree[=properties]` (`ScriptOptions::onTree`: the trees of the
  windows closed by the user and of those open at the end; those closed by the script with `close()` no),
  `--screenshot <png>` **only headless** (a real window is not read back: error of use without `--headless`; following
  windows in `<name>-2.png`), the headless GPU only if the screenshot is needed, and **only the embedded fonts** headless (the
  trees and the pixels equal on every machine, DU14). **Declarations** (`--write-natives <file|->`): written after every build
  in `gui/apps/ikizama-gui/natives/ui.json` (property `IKIZAMA_NATIVES_FILE` of the target), installed in
  `share/ikizama/natives` with the runner (`install()`); `ikizamac --natives` compiles a `.ikb` that the runner runs
  (e2e).
  **`--dap`** (`module/debugrunner.h`, `DebugRunner`): the session of the language with the registry of the runner; the VM is
  that of the session (the `embed::Vm` of the `VmThread` stays unused), the program runs on the thread of the VM inside
  `Logic::start()`. Three new hooks were needed in `dap::Session::Options` (small change of T80, documented in
  `embedding.md`): `prepare(embed::Vm&)` (the module binds to the VM of the session), `afterTopLevel` (the event loop
  inside the function of the program, before the end is reported: **the handlers stop at the breakpoints**, tried by
  a simulated click that stops at the line of the handler) and `stop` (the session closes the application:
  `Application::requestQuit()`, new, from any thread). The destructor of `DebugRunner` stops the session on another
  thread while it goes on iterating the application (otherwise they would wait for each other); a client that closes the input
  becomes a `disconnect` and the messages after are not written. **Documentation**: `guide.md` (the guide for who writes
  an app: window, items, values, layout, input, Flickable, timers, event loop and several windows, classes that extend
  the items, errors and debugging, headless; 10 complete programs run headless by `GuideTests` without warnings nor errors),
  `reference.md` **written from the declarations** (`module/reference.h`, `moduleReference()`: functions, items, events, other
  classes with constructor, table of the properties with type, default (of the enums by name), range, step and group,
  methods, statics, enums; `ReferenceTests` compares it, `IKIZAMA_BLESS=1` rewrites it: it cannot diverge from the module),
  `tools.md` (the runner, headless, exit codes, declarations, `--dap`); `module.md` stays the internal description;
  a reference in `ikizama/docs/tools.md`. **E2e** `gui/tests/e2e` (`gui_e2e_*`, label `gui`, the `check.cmake` of the
  language): version, help, usage, missing file, trees of the counter (also with the properties) and of the new examples,
  arguments, `os::exit`, declarations, compile/runtime/handler errors, `.ikb` not valid, `ikizamac --natives`
  then the `.ikb`, screenshot (skipped without GPU with `SKIP_REGULAR_EXPRESSION`), a DAP session. **Examples**:
  `stopwatch.iki` (timer, buttons as a class that extends `Rectangle`, keys, laps in a `Flickable` with `ScrollBar`) and
  `palette.iki` (OKLCh grid in a `GridLayout`, hover that enlarges on top of the neighbours with `z`, selection with click and
  arrows). **VS Code**: Run File and Debug File use `ikizama-gui` for the files with `import ui;` (setting
  `ikizama.gui.path`, then `ikizama.toolsPath`, next to the included tools, the PATH; clear error if it is missing), and
  at the activation `ikizama-gui --write-natives` in the storage of the extension gives the declarations to the language server, to
  `ikizamac` and to `ikizama-dap`; the e2e tests of the extension (`npm test`, Electron) **not run** here: `node --check` and
  valid `package.json`. Tests: `DebugRunnerTests` (3: breakpoint in a handler, disconnect that closes the app, program
  without windows), `CommandLineTests` (new options and errors), `ModuleTests` (exit codes), `GuideTests`,
  `ReferenceTests`, 19 e2e (`gui_e2e_*`). **Deviations**: no colours in the diagnostics; the error window is not verified
  by hand (nobody has seen it open: on Linux without a display it fails silently); Windows and macOS are decided by the CI.
  **For U12**: `--dump-tree` and `--screenshot` are already the observation from outside; the test profile of DU14 starts from
  `fonts.systemFonts = false` headless; `DebugRunner` shows how an app runs inside another "owner" of the VM
  (useful to `drive` of U12b). In Release with GCC 15 and LTO the new hooks of the session made
  `Debugger::frames()` be inlined in `stackTrace` with a false `-Wstringop-overflow` (the move of a `std::filesystem::path`):
  `frames()` now fills the `Frame`s in place (`emplace_back()`).
  From the trial of the demo: the click that activates a window did not reach the buttons (SDL discards it by default); now
  `Application::start()` sets `SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH`.
- 12/12/2026 (U12, done): the tests of the applications written in Ikizama, `ikizama-gui test`
  ([gui/docs/testing.md](../gui/docs/testing.md)). **How a test runs**: on the thread of the VM, inside `Logic::start()`, in
  a normal headless `Application`; `VmThread::step()` handles the events until the next tick, so between two steps the
  main thread has drawn and sleeps (deterministic); pixels and resizing go through
  `FrameExchange::callMain()`; the GPU device is born at the first image asked (`gpuOnDemand`), so the tests without
  images cost a few milliseconds. **Engine** in `gui/src/testing/` (namespace `apptest`: `testing` would hide that
  of GoogleTest): selectors with the candidates in the messages, `AppDriver` (a frame after every event, error if the item is
  hidden, disabled, outside of the window or covered, and by whom), `settle()` with a virtual limit of 5 s and the reason,
  snapshots, artefacts, runner with a guardian in real time (`--timeout`, 60 s). Options in addition: `--filter`, `--scale`,
  `--no-gpu`. **Deviations**: `ui::test` is a class with only static functions of the module `ui` (`import ui::test;` is not
  in the grammar), always declared but usable only in the runner (E0508 elsewhere); **a new application for every
  test** (the top level starts again: `--only` gives the same results as the complete run); `dragTo(target, to)` instead of a
  second `drag` (the overloads of the natives do not convert towards a union); no `expect`: `assert`, `waitFor()` and
  `waitUntil()`; the runtime errors of a handler make the action that ran it fail; a dragging starts 9 units
  after the press, as under the hand. The **test profile** fixes time, fonts and scale; theme, locale, clipboard, dialogs,
  tray and notifications do not exist yet: every task that adds them adds its fake in `applyTestProfile()`. The Test
  panel of VS Code required little code (the choice of `ikizama-gui` for the files that import `ui`), tried with a simulated
  API of VS Code and not with `npm test`. **In the language**: library `ikizama::testing` (`ikizama/src/testing`: selection and
  report, shared with `ikizama-dev test`) and `embed::SnapshotFiles`/`TestOptions::snapshots`. **Bug found by the tests
  and fixed**: a handler that closed its own window (`window.close()` from a button) destroyed the scene
  during the distribution of the event (use after free); now the scene stays alive until the end of the event.
  **Bug of U11 fixed**: `ikizama-gui --dap` could wait forever if the messages of the client arrived before
  SDL started the queue of the events (in Release 55 times out of 60 with the e2e `dap_session`, now 0 out of 100). The text tree
  shows the **class of the script** (`Button` instead of `Rectangle`). Tests: `apptestingtests.cpp`, 18 tests in Ikizama in
  `gui/tests/apps/` (also with `IKIZAMA_GC_STRESS=1`), e2e of the failures in text and JSON, the programs with tests of
  `guide.md` and `testing.md`. Windows and macOS are decided by the CI. **For U12b**: `AppDriver` and `Selector` are already separate from
  `ui::test`; `tree()` has the references `@n`; the runner shows how to keep an app still between two commands (`step()`). **For
  U14**: choose the codes of the GUI (now E0527 for a wait not met, E0505 for a wrong selector, E0508 outside of the
  tests). **For U20/U28**: `checked`, `expanded` and the roles are added in `describe()` and the selectors see them by themselves; a
  state written badly in a selector is not an error, it finds nothing.
- 13/12/2026 (U12b, done): driving an application from outside ([gui/docs/testing.md](../gui/docs/testing.md), from
  "Checking the layout"). All on top of the engine of U12, in `gui/src/testing/`: `drivecommand` (the lines and the JSON objects
  of the commands, and the `ui::test` statement of each one for `--to-test`), `drivesession` (runs a command on the thread
  of the VM and composes the answer: `ok`/`error[code]`, the lines, the changes to the tree, the output of the program after `| `,
  the errors of the handlers), `treechanges` (the changes: texts, states, items and windows appeared or gone; a move
  alone is not said), `layoutcheck` (eight kinds: `cut`, `elided`, `overlap`, `covered`, `outside`, `empty`, `small` under
  24x24 like WCAG 2.5.8, `tab`), `annotate` (frame and `@n` drawn on the pixels with a 5x7 bitmap font, no
  dependencies), `driverunner` (`ikizama-gui drive`: a channel of commands towards a headless `Application` with the test
  profile, a guardian per command), `mcpserver` (`ikizama-gui mcp`), `recorder` (`--record`); `selectorFor()` in
  `selector.h` writes a readable selector for an item (name, text, inside the closest ancestor with a name, `:nth`,
  finally `@n`). New hooks: `Logic::beforeInput()` (the input before the router) and `ScriptOptions::beforeInput`/`onEvent`,
  `ApplicationOptions::headlessFrameTimeout` 0 (no limit: the app waits for the next command as long as needed),
  `headlessMirror`/`onMirrorClosed`, `UiModule::setDriver()` (as in the tests, `ui::run()` returns at once and `ui::quit()` closes
  the session), `obstructionAt()` extracted from `AppDriver`, `encodePng()`; `ui::test::checkLayout(target, ignore:)`.
  **Deviations**: the MCP server uses the **stdio transport of the standard** (a JSON-RPC message per line), not the frame
  of LSP/DAP that the plan said: the MCP clients speak only that; versions of the protocol 2025-06-18, 2025-03-26 and
  2024-11-05; tools with `_` (`double_click`), plus `launch` and `close`; the answer of a tool is the text of the
  answer of `drive` (with `isError`), `screenshot` without `file` gives the image. `drag @3 @9` is `drag @3 to @9` (two numbers
  are a distance). `--window` shows the windows as **mirrors** of the headless ones (virtual time, the input
  of the user does not enter, closing one closes the session): tried only with the driver `offscreen` of SDL, not on a visible
  desktop. `dialogs`/`answer-dialog` postponed to U24 (there are no dialogs); the position in the source and `source @12`
  (step 6, DU15) to U18. `get` reads the fixed properties (`text`, `x`, `width`, `states`, ...) and those that `describe()`
  writes. Codes reused from U12: E0527 a failed command, E0505 a wrong command, E0508 the app has ended. `--to-test`
  only with `--script` and only if every command succeeded. The **recording** chooses the item which the receiver is part of
  (the button, not its `MouseArea`) when a click at its centre arrives at the same receiver, a click that gives only the
  focus becomes `focus`, a pause becomes `advance` only if the app had timers or animations (also those started
  by the action before); a dragging is repeated with its distance from the centre of the item, so the item follows from the
  threshold as in a test (equal if the real movement went through the threshold). **Bugs found by the tests and fixed**:
  `selectorFor()` never used the ancestor with a name (the check of the ancestor looked for the item itself); `drive` stayed
  hanging at the exit when the app ended before stdin (`quit`, a program that does not compile: the reader of stdin held the
  lock that the exit takes), now the process exits with `std::_Exit()` after flushing the streams. Tests: `drivetests.cpp`
  (commands, statements, `selectorFor()` on every item of a scene, changes of the tree, a complete MCP session, a
  recording of `form.iki` repeated by `drive --script` that gives the same tree), 15 e2e `gui_e2e_drive_*`/`mcp_*`
  (transcripts in text and JSON, errors, the problems of `layout_wrong.iki`, `--to-test` followed by `ikizama-gui test`,
  annotated screenshot), `gui/tests/apps/layout.iki` and a failure of `checkLayout()` in `failing_tests.iki`. The MCP
  server has not been tried with a real client (`claude mcp add`), only with the sessions. **For T68**: the reference for the
  assistants refers to `gui/docs/testing.md` ("Driving an application", "The MCP server"). **For U14**: the codes of the
  GUI are to choose also for `drive`. **For U18**: the position in the source in the tree and in the answers, the command
  `source`. **For U20/U21**: `tab` looks at the `focusPolicy` of the item or of the parent, so the controls must set it;
  the controls with name and text give readable selectors to the recordings. **For U24**: commands `dialogs`/`answer-dialog`
  and the fake in the test profile. **For U28**: missing accessible name and contrast are added in `layoutcheck.cpp`
  (`layoutProblemKinds()`).
- 13/12/2026 (U13, done): the reactive core in C++, `gui/src/reactive/` ([gui/docs/reactive.md](../gui/docs/reactive.md)).
  **Model**: a `ReactiveGraph` per thread of the VM (`VmThread::graph()`, for all the windows: a binding can read
  an item of another window), no global nor thread-local state: a binding function reads with `graph.read()`.
  Nodes = properties: `Property<T>` (its own value + a pointer, null as long as nobody observes it) and the properties of an
  `Observable` (the items: descriptors `ObservableProperty` with name, get and set; one pointer per item to the table of the
  nodes). **Push-pull**: a write marks dirty the direct readers and "to check" those downstream (with a stack,
  no recursion) and puts them in a list; `updateBindings()` (the scene at every round of `updateLayout()`, so also before
  the hit test and when the script reads a geometry) and `flush()` (the thread of the VM before every frame:
  `settleGraph()`, a few rounds with the layouts) evaluate them, or a read pulls them. A binding to check first brings
  its dependencies up to date and is evaluated only if a version changed; topological order without sorting, no
  glitch, one evaluation per change (the diamond is evaluated once: a test caught it out, the read that
  pulled the other side marked dirty the one that was reading; now at the end of the evaluation the versions read are compared). Dependencies
  **dynamic** (recorded at every evaluation, the links reused in place) or **given** (`graph.dependency()`, for U18:
  brought up to date before the evaluation). **Decision: a write of the program breaks the binding** (like QML, Qt 6 and
  Slint), the writes of the binding itself do not: an error would prevent a handler from changing a property bound by
  default, a component from overriding a binding of who uses it, the states and the animations (U15/U16) from writing
  over the bindings; the price (a binding broken by mistake, silently) is shown in the tools (U14: the bound
  properties in the tree). `Text::setStyle()` writes only the properties of the style that changes. **Cycles**: found when the
  pull reaches a binding already being updated below itself, `ReactiveError::Loop` with the properties in order
  (`binding loop: a.width -> Rectangle@4.width -> a.width`, item by `name` or type@reference), the bindings of the cycle
  left still until the next round (finite values); a binding or effect evaluated more than 100 times in a round is
  `NotSettling`; the thread of the VM writes them in the log (codes in U14). **Effects** (`graph.effect()`, `Effect` as a
  handle: the future `onXChanged`) at the `flush()` after the bindings; **batch** (`graph.batch(f)`): the effects wait for the end
  of the outermost batch even if in the middle the bindings are updated, then a `flush()`. `setOnScheduled()`: something
  waiting asks for a frame. **Memory**: nodes, bindings and links in block pools; a write in a stable state does not allocate
  (`statistics()`, test); a binding removed while the graph works (it dissolves itself, its item destroyed by an
  effect) is freed at the end of the operation; a graph destroyed before the properties detaches them; an exception of a function
  leaves the graph consistent and goes on towards who called `flush()`. **Items**: `Item` is `Observable`; observable are
  `ItemProperties` (x, y, width, height, z, visible, enabled, opacity, scale, rotation, transformOrigin, clip; read
  only implicitWidth, implicitHeight, hovered, activeFocus), `RectangleProperties` (color, radii, borderWidths,
  borderColor), `TextProperties` (text, color, fontSize, fontWeight, italic); every setter calls `propertyWritten()` and
  `propertyChanged()` (a pointer test if the item is not observed; width/height notified also when they change because of
  layout or implicit size, `sizeChanged(width, height)`). **Measurements** (Release GCC, `ReactiveTests.Benchmark` with
  `IKIZAMA_GUI_BENCHMARK=1`): write + `flush()` with N dependent bindings ~32 ns per dependent, linear from 1 to
  10,000 (39 ns with 1, 0.33 ms with 10,000); the write alone (the marks) 4 ns with 1 dependent, 3 ns per dependent;
  `Item::setX` of an item not observed 3.5 ns in all (with `markDirty` and the parent). Tests: `reactivetests.cpp` (26:
  laziness, diamond, unchanged intermediate, chain of 10,000 from both ends, dynamic and given dependencies, cycles,
  breaking, effects and batch, not settling, `onScheduled`, lifetimes, exceptions, memory, properties of the items with
  layout, text, hover and focus); whole GUI suite green, also with ASan/UBSan. No new behaviour visible to the
  scripts (`drive` has nothing new to show until U14). **For U14**: make observable the properties of the
  other classes (MouseArea `pressed`/`containsMouse`/`mouseX`..., Flickable `contentX`/`contentY`/..., positioners,
  layouts, `ScrollBar`, `cursor`, `focusPolicy`, ...): every property read by a script must notify, otherwise a
  binding is silently not updated; the getters of the module read with `graph.read()` (pull + recording) and the setters
  go through the setters of the items (the breaking comes by itself); the closures of the bindings are to be held as `Traced` by the target;
  the `onXChanged` as effects; a `batch` around every handler (the effects at the end of the handler); the codes of the
  `ReactiveError`s; show the bound properties in the text tree.
- 13/12/2026 (U14, done): properties, bindings and signals from Ikizama ([gui/docs/reactive.md](../gui/docs/reactive.md),
  "From Ikizama"; guide, "Properties and bindings"). **Decisions of the user**: the codes of the GUI have the prefix `U`
  (`U0001`...) and those that reused E0505/E0508/E0527 moved to the new codes; the form of the bindings is **typed**
  (`label.properties.width.bind(() => ...)`), not by name. **API** (`gui/src/module/reactive.cpp`): `ui::Property<T>`
  (`get`/`set`/`value`, `bind`, `unbind`, `bound`, `onChanged`, `name`) is both a value of the program (`ui::Property(0)`)
  and a property of an item, from the view `item.properties` (a class per class of item, `ui::TextProperties` :
  `ui::ItemProperties`, generated by `ItemClass`; that of `ui::Layout` is `ui::LayoutItemProperties`, because
  `ui::LayoutProperties` is `item.layout`); `ui::Signal<T>` (`connect(handler, owner)`, `emit`, `disconnectAll`,
  `connections`; several values = a tuple, none = `Signal<none>` with `emit(none)`); `ui::Connection` (`disconnect`,
  `connected`). No free `ui::bind()`. **Disconnection at the destruction**: the handlers go away with their signal
  or with their property; with `owner:` the item holds them, so they go away with it. **Dependencies**: the getters of the module
  read with the graph; the grouped views (`anchors`, `layout`, `drag`) are followed whole, `geometry` by its four
  parts, the size of a window by its `content`; variables and fields of the program, `timer.running`,
  `window.open` are not followed. **C++ items**: every property visible in the module has a key and notifies (`assignProperty()`;
  `reportState()` of `MouseArea` and `Flickable` before the signals, so a handler reads the bindings up to date);
  `Text` notifies every field of the style. **Graph**: `read(object, key, get)`, `bindWith()`, `untracked()`,
  `versionOf()`, `boundProperties()`. **`onChanged`** is an effect, compared with the version at the moment of the
  connection; every call to the script (handler, timer, `emit`) is a `batch`. **Errors**: catalogue
  [gui/docs/errors.md](../gui/docs/errors.md), `U0001` cycle, `U0002` does not settle, `U0003` an application is needed,
  `U0004` `ui::run()` in a handler, `U0005` read-only property, `U0006` the app is not as the test expects (it was
  E0527), `U0007` wrong selector or command (it was E0505), `U0008` the app has ended (it was E0508); a wrong argument stays
  E0505, the snapshots without a place or repeated E0528; `GuiErrorCatalogTests` compares catalogue, code and tests. An error
  in the closure of a binding is reported like that of a handler and the value stays. **Tree**: `bound=text,width` with
  the properties. **Language** (small additions): `Vm::invokeConstant()` (the values of an enum do not lose their enum),
  `TestOptions::failureCodes` (`U0006` is a failure, not an error), a read-only property of the host can be
  redefined with a more specific type (`NativeClass::property()` and the reader of the declarations). **GC**: the closures are
  traced by their object (`module/reactions.h`), never roots. **Measurements** (Release GCC, `BindingTests.Benchmark`): a
  change with N dependent bindings among 10,000 that are not runs only the N, 0.4 µs with 1, 18 µs with 100,
  0.18 ms with 1,000 (~0.18 µs each); with 10,000 items and bindings, 100 updated at every frame and garbage of the script, the
  median frame is 0.07 ms and the longest out of 5,000 2 ms (a whole collection 5 ms): no frame lost at 120 fps. Tests:
  `bindingtests.cpp` (also with `IKIZAMA_GC_STRESS=1` and `=full`, and with ASan/UBSan, which found a use after
  free: a `ui::Property` taken from `item.properties` is a temporary object, the effects and the bindings must not
  point at it but hold the item and the descriptor of the property), three programs of the guide driven with `drive`
  (the counter, the volume, a component with a signal). **Limits**: `anchors.margins` and the other properties of the views are
  read in a binding but are not bound; the handlers of the items stay the methods `onX`, not `ui::Signal`s; two
  `ui::color("red")` are different values for a `ui::Property` (different objects: one notification more). **For U17/U18**: a
  `property` becomes a field `ui::Property<T>`, a `signal` a `ui::Signal` of a tuple; the binding of the
  properties of the views (`anchors.margins: ...`) and the one with the given dependencies (`bindWith()` already accepts them) are needed. **For U15**:
  an animation writes over a binding without breaking it: a write that does not call `propertyWritten()` is needed.
- 13/12/2026 (U17, done): syntax and parser of the `.ikui` files ([gui/docs/ikui.md](../gui/docs/ikui.md), the whole grammar,
  also of `behavior`, `states` and `transitions`). **Decisions of the user**: `;` mandatory after every property (like
  Ikizama and Slint); the handlers are a name and a block **without `:`** (`onClicked { ... }`, `onMoved(event) { ... }`),
  so `{` is not confused with a map and the code is distinguished from the properties; `id: name;` (not `name := Object`),
  first member of the object. **Decided in the task**: several components per file, `export` as in the modules; `this` is the
  component in the whole tree, `self` the object described and `parent` the one that contains it in the source (only
  in the tree, where they cannot be declared); a component without a base (`component Settings { property ... }`) is a
  reactive object without a tree; an object is not a value; no `init` nor abstract functions; `for`/`if`/`elif`/`else`
  in the tree with one object or several between braces; at the top of the file only declarations. **Deviation from the plan**: the scanner
  does not change: the words of the components are recognized by the **place** (`Parser::checkWord()`), so they stay names also
  inside a `.ikui`; the entry rule of the parser is enough (`Parser::Source::Components`, chosen by the extension of the file
  in `pipeline.cpp`, so also for the imports). **AST** (`component.h`, `componentparser.cpp`): `ComponentStmt`
  (properties, signals, fields, functions and the root object) and the members `ObjectId`, `PropertyAssignment` (`isLiteral()` for
  DU15), `HandlerMember` (a `FunctionExpr` with the name of the handler), `ObjectNode` (`variable()`: the name of the variable
  that will hold it, the `id` or `$n`), `RepeatMember`, `ConditionMember`, each with its position, even in an
  incomplete file (every prefix tried); `VariableExpr::object()` binds `self` and `parent` to their object. Errors E0127–E0131;
  `behavior`/`states`/`transitions` are E0131 ("not available yet"), and for now also the compilation of a
  component (it disappears with U18). VS Code extension: language `ikui` with the TextMate grammar, tried with the real
  engine of VS Code (`vscode-textmate`), the words compared with the parser by `editors_vscode`. The fuzzer of the compiler
  reads also the `.ikui` files (bit 2 of the first byte). Tests: `componenttests.cpp`, `tests/programs/components/syntax`.
  **Design for U18** (having read the code, to follow or to change there):
  - *Protocol*: a native module declares its components (`NativeModule`: root class of the items, `Property`,
    `Signal`, hidden functions `$bind`, `$children`, `$repeat`, `$select`, `$origin`, called like `json::$encode`),
    written also in the JSON declarations; `NativeProperty` says whether it is observable (key in the graph), dynamic (a view,
    `geometry`) or pure.
  - *Generation*: `ComponentStmt` → `ClassStmt` in `flattenNamespaces()`, then `flattenClass()`: a property is a field
    `ui::Property<T>` with a flag (`ClassInfo::Field`, also in the `.ikl`), a signal a field `ui::Signal<tuple>`, the `id`s
    private fields and local constants of `init`. `init` without parameters: the fields, `super.init()` (in `completeInit()` it is
    to insert at `prologueSize`, not at the end), all the objects (`const $n = ui::Text();`), the bindings of the properties, the
    assignments and the handlers, the children. Normal statements plus **a single** new `Expr` node with operands (assignment,
    handler, children, repeater, condition), so the visitors of the tree have one more case.
  - *Names*: inside a component its members are seen by the name alone (symbols of the scope of the class, after the locals and
    before the file); the inherited ones with `this.`. In `ExpressionAnalyzer` an annotated `Expr::replacement()`
    (`count` → `this.count` → `.value`; `reset()` → `.emit(...)`), which `Compiler::emit()` follows.
  - *Static dependencies*: before the analysis a syntactic visit says whether the value is constant (simple assignment);
    otherwise the closure is analyzed and a visit of the annotated nodes collects the observable properties of stable objects
    (`this`, `id`, `self`, `parent`, global constants); everything else (functions of the script, chains, views) falls back on the
    capture at run time, without a warning. A warning if a binding reads a global `var` variable (it does not follow it).
  - *Handlers*: method `onX` of the class, then signal `x`, then `on<Prop>Changed`; the parameters written can be fewer
    than those of the signal, a tuple is destructured.
  - *Repeaters and `if`*: groups ordered among the siblings, "structural" effects evaluated before the bindings (otherwise a
    delegate that is about to disappear reads outside of the list); at the removal the bindings of the subtree are dissolved; reuse of the
    prefix only for equal primitive values.
  - `ui::Window` as a root: the setters of `title`, `width`, `height`, `resizable` and the children in `content` are needed;
    `ikizama-gui app.ikui` creates the first component of the file (an item goes into a window of its own).
- 13/12/2026 (U18, done): analysis and generation of the `.ikui` files ([gui/docs/ikui.md](../gui/docs/ikui.md), "What a component
  means"; guide, "Components"). **Protocol** (step 1, in `native.h`, in the JSON declarations): `NativeModule::components({item,
  property, signal})` tells the compiler the classes of the components, `NativeProperty::tracking` (`Followed`/`Constant`/`Dynamic`,
  set by `ItemClass` for every property with a key), `NativeFunction::pure` (`NativeModule::pure()`: the standard library and the
  values of `ui`), `NativeClass::container()` (`content` of a window, of a Flickable); the hidden functions `$object`,
  `$bind`, `$onChanged`, `$touched`, `$add`, `$repeat`, `$select`, `$show`, `$completed`, `$mark`, `$complete`. A toy `ui`
  module in the tests of the language (`componentsmodule.h`) proves that the protocol does not depend on the GUI.
  **Generation** as designed in U17: `ComponentStmt` → `ClassStmt` (`lowerComponent()`), property = field
  `ui::Property<T>`, signal = field `ui::Signal<tuple>` (`none` without values), `id` = constant private field (in the
  repeaters: constants of the function that makes the objects); a single new node, `ComponentExpr`; the names of the component with
  `Expr::replacement()`. Order of `init`: objects of the properties (with the value if constant), of the signals, `super.init()`,
  objects of the tree, values/bindings/handlers in the order written, children from the inside, `onCompleted` (from the inside; for a
  component made by the code before the call returns, `$mark`/`$complete`). **Static dependencies** (step 3,
  decided in the task): a value is constant if made of literals, constants, objects of the tree and pure functions (given once);
  otherwise a binding, with the dependencies given when the visit of the analyzed expression finds only followed properties of
  stable objects; if it reads a property only in a branch of `if`/`&&`, calls functions of the program, methods of classes or
  operators of classes, it falls on the run-time capture of U14 **without a warning**; a **warning W0012** only if it reads a `var` or
  a field, which neither of the two ways follows. **Handlers**: method of the host that takes a function (`onClicked`), then signal
  `x`, then `on<Prop>Changed`, then `onCompleted`; parameters ≤ values of the signal (E0258), a tuple is destructured.
  **Repeaters and `if`** (step 5): `DynamicChildren` with a new **structural effect** of the graph
  (`ReactiveGraph::structure()`, run before the waiting bindings, in order of creation) — as foreseen, without it a
  binding of a delegate that disappears can read outside of the list; a `Delegate` remembers bindings, handlers and groups made
  by its function and dissolves them when it goes; equal prefix and suffix are reused (same value as the write of a
  `ui::Property`; with the index used only the prefix). `items.push(x)`/`items[0] = x` on the container of a property of
  a component notify it (`$touched`, emitted by the compiler). **Window as a root**: `title`, `width`, `height`,
  `resizable`, `color` writable and bindable (the window is an `Observable`; `commands::UpdateWindow`); an opened window
  is told to the main thread only when the thread of the VM waits (`tellWindows()`), so the first title and the first
  size are those given by the component. `ikizama-gui app.ikui` shows **the last** exported component of the file
  (otherwise the last one with a base; deviation: the design said the first, but the components used come before the one that
  uses them), an item in a window of its size. **DU15** (step 6): every object knows where it is written
  (`ScriptItem::origins`, `ItemAttachment::sources()`: `counter.ikui:12:5 Counter/Column/Text`, first where it is used then
  in its component; `source=` in the tree with the properties, command `source` of `drive` and MCP tool; gone with
  `ikizamac --no-debug-info`, `CompilerOptions::componentSources`); the **catalogue** `ikizama-dev components file.ikui`
  (JSON: properties with type, value and whether literal, documentation, attributes of the modules like `#[ui::metadata("Text",
  editor = "multiline")]` new of `ui`, signals, class of the children). **New errors**: E0254 it is not a property, E0255
  handler of no signal, E0256 object out of place, E0257 property without a value, E0258 handler with too many values,
  E0259 no library of items (it was E0131 for the components), W0012; the distance of the suggestions counts the swap of two
  neighbours as one error (`widht` → `width`). Format `.ikb` 4.25. **Step 7**: examples `counter.ikui`, `stopwatch.ikui`,
  `palette.ikui` (the last two replace the `.iki` ones; `counter.iki` stays as the version in code), the guide has the
  chapter "Components" with two `ikui` programs (run by `GuideTests` together with those of `ikui.md`), the rest of the
  guide stays in code (it says what the components are made of). Tried with `drive`: counter, stopwatch (laps from a
  repeater), palette (2880 squares in a trial: 11,530 items, start and 3 frames 0.7 s in Debug). Tests: `componenttests.cpp`
  (window of a component, given dependencies counted by `Statistics::givenDependencies`, repeaters that keep the
  objects, bindings dissolved at the removal, nested, runtime errors, sources, collection; also with
  `IKIZAMA_GC_STRESS=1` and `=full`), `tests/programs/components/{run,errors,modules,without_library}` (with the GC and
  `.ikb` variants), e2e `gui_e2e_component_*` (drive with `source`, test, catalogue, compilation and `.ikb`, errors), test app of the
  stopwatch on the `.ikui`. **Limits**: no tool yet for the `.ikui` files beyond the grammar (U19: semantic model,
  LSP, formatter); Run File of VS Code for the `.ikui` files not tried; the reuse of the objects of a repeater is by prefix and
  suffix (a reordered list redoes the objects in the middle); `parent` in a repeater is the object of the source;
  `anchors.fill: parent` among the children of a repeater works because the children are added in their place. **For U19**: the
  semantic model does not see the nodes made by the compiler (empty spans) nor the replacements: record the names of the components
  (`componentMember()`), the steps `ComponentExpr` and the properties of the groups. **For U20/U21**: a control is a component
  in `gui/lib/`; the metadata of the properties are written with `#[ui::metadata(...)]` and the catalogue reports them. **For U30**:
  a C++ application gives its items to the components with the same protocol (the `$...` functions of `ui` are the model).
- 13/12/2026 (after U18, example `gui/examples/board.ikui`, 5000+ rows, ~74,000 items): a long list without
  virtualization showed four quadratic or per-frame costs, fixed. (1) The hit test visited the whole tree at
  every input and, for the hover, at every frame (~9.5 ms with 74k items): now it skips the subtrees whose bounds do not contain the
  point, `Item::subtreeBounds()` in a cache, invalidated by `markDirty()` of properties/children towards the ancestors (invariant:
  not valid ⇒ parent not valid; for this the bounds of the hidden children are computed anyway). (2) `ReactiveGraph::
  track()`: a read out of place (an element removed from the list that the binding goes through) searched among all the links
  already read, quadratic; the search is needed only if a nested evaluation read the node (`trackStamp` more recent
  than the stamp of the binding). Removal of an element: 227 → 17 ms. (3) `processStructures()` looked for the minimum
  `order` among all the waiting structures at every step: now the list, usually already in order, is gone through. (4) The
  repeater reused only prefix and suffix: now (without an index) it matches the elements by value and keeps the longest
  increasing subsequence in the old order (`DynamicChildren::keptDelegates()`), the groups created inside a delegate
  know their place without `before()` (which went through all the previous delegates). Filter "Open" 1.7 s → 60 ms,
  "All" (recreates ~1600 rows) 2.9 s → 0.8 s. The cost of construction stays (~0.1 ms per row, ~100k bindings called
  in the script at the start: ~2 s): the virtualization of U23 solves it, not this repeater.
- 14/12/2026 (U20, done): theme and library of the controls ([gui/docs/controls.md](../gui/docs/controls.md), with the rules
  to write a control; guide, "The controls"). **Decisions of the user**: the controls are a precompiled `.ikl`,
  **embedded** in `ikizama-gui` and installed also in `lib/ikizama` (a file found before, `--lib-path`, wins); they are
  imported as **`controls`** (`controls::Button`: the name of a library is an identifier, `ui::controls` was not
  possible). **Library** (`gui/lib/`): `theme.ikui`, `window.ikui`, `label.ikui`, `control.ikui` (the base of what is
  clicked: a `ui::MouseArea` with keyboard, Tab chain and focus ring) and `button.ikui` (only text and `primary`: it is the
  control that tries the rules, U21 completes it). A `.ikl` exports only its main file and the modules are not
  re-exported: instead of touching the syntax, `ikizamac --lib name a.ikui b.ikui` makes of several files **a single module**
  (`CompilationOptions::libraryFiles`; E0211 if one imports the other). Build: the tool `gui-declarations` writes
  `natives/ui.json` (before it was written by `ikizama-gui`, which now needs the library), `ikizamac` compiles the controls, the
  CMake target `ikizama::gui` is the C++ library plus the embedded controls (`GuiLibraryLoader`, also in `test`, `drive`,
  `--dap`). `ikizama-gui --write-libraries <dir>` writes them for the other tools (the extension of VS Code does it).
  **Appearance**: native `ui::appearance()` (scheme light/dark/system, `dark`, accent, density, high contrast), one per
  application, followed by the bindings; the system arrives from `SDL_GetSystemTheme()` and its event, headless is always light.
  It is in C++ and not in the theme because it is also commanded from outside and by different themes: `--appearance "dark compact #e11d48"`,
  command `appearance` of `drive`, MCP tool, `--to-test` (DU15, step 5). **Theme**: `controls::theme` is always the
  same object (`CurrentTheme`) that copies the values of its `source`, so the dependencies of the controls stay static
  and changing theme is a change of values; a theme of the app is a component that extends `controls::Theme` and gives only what
  changes. The names of the values, with groups and ranges (`#[ui::metadata]`), are in the catalogue for the panel. Contrasts
  guaranteed for any accent (`textOnAccent`, `accentText`), proven by a test on 8 accents per scheme. **Additions to
  `ui`**: `implicitWidth`/`implicitHeight` writable (a control gives its natural size), `disabled` (effective,
  with the ancestors) and `visibleFocus` read only, `MouseArea.click()`, `Color.mix()` and `contrast()`; the methods of the
  value classes are pure (`NativeClass::immutable()`), so `theme.accent.withAlpha(0.1)` is a static binding.
  **Bugs fixed**: (1) in the compiler `super.init()` counted as a call to *any* `init` (E0203 for a
  global constant used by the constructors of other classes): now it is only the function of the base class; (2) a race at the
  closing of `ikizama-gui --dap`, VM and reactive graph destroyed together on two threads: now in sequence, and the graph ends
  on the thread of the VM. **Measurements** (Release GCC, `ControlsLibraryTests.Benchmark`): empty window of the controls 3.2 ms,
  with 1000 buttons 67 ms, their change to dark 17 ms; the benchmarks of the bindings unchanged. Tests: `controlstests.cpp`,
  `gui/tests/apps/theme.iki` (the example `gui/examples/theme.ikui` in light, dark, compact, touch, high contrast and with
  another theme, 7 images; mouse and keyboard), the blocks of `controls.md`, e2e `gui_e2e_{example_theme,appearance_*,
  controls_*,write_libraries,written_library}`; whole suite green, GUI also with ASan/UBSan and `IKIZAMA_GC_STRESS=1`.
  Tried with `drive` (appearance, buttons, keyboard, `check` without problems). **Not verified**: the change of theme of a
  real desktop (only the simulated event), the extension of VS Code in the editor, Windows and macOS (CI after the push).
  **Limits**: a property that begins with `on` and a capital letter can be declared but not assigned (it is a handler, E0127): for
  this `textOnAccent` and not `onAccent`; an error at the declaration would be clearer (**for U19**). A `.ikb` compiled
  with one version of the controls does not start with another in which the classes it uses have changed (E0601, rule of the
  libraries): **for U34**, the compatibility. **For U21**: the rules are in `controls.md`; a new value of the theme goes in
  `Theme` and in `CurrentTheme`; the document has an example `Toggle` to start from for `Switch`. **For U15**: durations and
  curve are already there. **For U28**: `highContrast` does not have a source of the system in SDL. **For U33**: the controls are already
  inside the runner.
- 14/12/2026 (U21, done; **it closes stage 1**): the basic controls ([gui/docs/controls.md](../gui/docs/controls.md),
  "The controls", with examples and images). `gui/lib/`: `Button` (`flat`, `highlighted`), `ToolButton` (`checkable`),
  `CheckBox` (`partial`: the third state), `RadioButton`, `Switch`, `Slider`, `RangeSlider`, `ProgressBar`, `BusyIndicator`,
  `SpinBox`, `Pane`, `Frame`, `GroupBox`, `ToolBar`, `ScrollView`, `SplitView`, `Separator`, `TabBar`, `FocusRing`; all with
  keyboard, focus ring, density, high contrast and right-to-left. **Two additions to the language of the components**
  (proposed in the task and confirmed by the user on 14/12/2026, additive, `gui/docs/ikui.md`; a two-way binding like
  `<=>` of Slint stays possible later, as an abbreviation): `#[container(content)]` on a component, so that the objects written by
  who uses it go into an object of its tree (without it, `GroupBox { CheckBox { } }` could not be written; it holds also for
  the repeaters, for `parent` and for who extends the component; E0260, `.ikb` 4.26, `container` in the catalogue for DU15); and
  `#[input]` on a property, so that the click of the user does not break the binding given by the application (`checked: wrap`, the
  known defect of QML): the write of the component on itself goes through `$input`, one from outside breaks the binding as
  always. **Choices**: the radios are exclusive among siblings, or inside the item given with `group`, without a group object; a
  single Tab stop per group and the arrows choose (like ARIA); `TabBar` takes a `list<string>` and the pages are shown by
  `ui::StackLayout`, native (QML: it sets `visible` of the children itself); in the containers the content is a column; the last
  pane of a `SplitView` takes the rest. **Additions to `ui`**: `accessibleState`/`accessibleValue` (the states in the tree
  and in the selectors, base for U28), `mirrored`, `shown`, `StackLayout`, `ScrollBar.color`, `#[ui::palette(category, icon)]`
  (DU15); the focus from the keyboard scrolls into view (`Item::revealDescendant()`). **Checks of the layout**: `tab` accepts the pieces
  of a composite control (tabs, double thumbs, radios with policy `Click`), `small` the draggable edge.
  **Found while writing the tests**: a layout without space squashed the buttons (now `layout.minimumHeight`; `check` does not
  see it as long as the text fits); an `if`/`for` that removes a `BusyIndicator` dissolves its bindings before `shown` changes,
  so the timer stops in its own function. **Closing app** `gui/examples/coffee.ikui` (form with counter,
  options and slider): tests with the mouse and with the keyboard, `drive` session (`coffee.drive`), `check` without problems. What was
  missing while writing it: a text field for the name (U22), a `ComboBox` (U24), the formatting of currencies and numbers, a
  way to keep together the two-way bindings shorter than `checked: x; onToggled(v) { x = v; }`. **Gallery** brought forward from
  U29, asked by the user: `gui/examples/gallery.ikui`, a page per family with scheme, density, accent, theme Paper,
  high contrast and right-to-left to change (U29 completes it with the controls of stages 2 and 3). The tab of the texts has
  Japanese and eleven more examples of scripts (asked by the user); to look at them without a window `--system-fonts` in headless and in
  `drive` (otherwise only Inter, the same everywhere). Tests: 18 app tests
  in `controls.iki` (mouse and keyboard per control, every page in six appearances without warnings, light and dark images, which
  are those of the documentation), 4 in `coffee.iki`, `controlstests.cpp`, `inputtests.cpp`, `layouttests.cpp`,
  `tests/programs/components/{run/containers,run/inputs,errors/containers}`. **Limits**: the internal `id`s of a control
  (`#content`, `#label`) are seen in the selectors and can clash with those of the application (**for U28**: search
  first outside of the controls); `SpinBox` cannot be typed by hand (U22) and is only integer; the icons of the buttons wait for U05,
  the transitions for U15. **For U19**: `container` and `input` in the completion and in the hover of the `.ikui` files. **For U23**: `ScrollView`
  does not virtualize. Windows and macOS not verified locally (CI after the push).
  **Measurements** (Release GCC, `ControlsLibraryTests.Benchmark`): an empty window of the controls starts in 11 ms (3 with U20:
  the library has grown and is loaded whole), 1000 buttons in 97 ms (67), their change to dark in 18 ms; the whole
  gallery, process included, in 37 ms.
- 14/12/2026 (plan, decision of the user): in stage 2 **U22 goes before U19**. U22 depends only on U20 and no
  task between the two waits for U19 (it is awaited by U15, U32 and U35); the dependencies do not change. Until U19 the `.ikui` files have
  in the editor only the TextMate grammar of U17, also those of `TextField` and `TextArea`.
- 14/12/2026 (U22, done): the text field ([gui/docs/textedit.md](../gui/docs/textedit.md)). `ui::TextEdit`
  (`gui/src/items/textedit.h`, module in `module/textedit.cpp`) and on top of it, in `gui/lib/textfield.ikui`, `TextField`
  (placeholder, password, mask, maximum length, validator with `error`/`valid`/`check()`), `TextArea` and
  `SelectableLabel` (step 5); `SpinBox` can now also be typed by hand. **Choices**: `TextEdit` **is a `Flickable`** over its text
  (wheel, finger, `ScrollBar` and scrolling to the cursor without a container around it); the text is a `TextDocument`
  (`text/textdocument.h`): paragraphs in blocks with the totals, each laid out on its own when it is seen, the others with
  an estimated height, and the view stays still when an estimate is corrected (neither piece table nor rope: the unit to lay out is the
  paragraph); the text in composition is in the layout, never in `text`; with bidi text the arrows follow the logical order in the
  direction of the paragraph (like Qt and Windows); Ctrl+right goes to the start of the next word, on macOS Option to the end; the
  masks complete themselves while typing (no empty places `_` as in QML); a write of the program replaces
  only what changes and forgets the history. **The system** arrives at the items from the host of the scene (`items/scenehost.h`:
  clipboard, timers, conventions of the platform): the clipboard belongs to the main thread, so the reading is asynchronous and what
  is typed while waiting ends up after the paste; headless it is in memory, the cursor does not blink and the keys are
  those of Windows/Linux everywhere (DU14). The style properties shared with `Text` and the declaration of the classes of items
  are now in `module/itemclass.h`. **Tests and `drive`**: `compose`, `clipboard` (also in the MCP tools) and
  `ui::test::compose/clipboard/setClipboard`; the check `tab` recognizes a group that has the focus inside. The recording
  (`--record`) contains the texts typed as they are, **passwords included** (written in `testing.md`). Gallery: tab
  "Fields"; `coffee.ikui` has the name. **Verifications**: `textedittests.cpp` (document and history against random models, keys,
  mouse, IME, large texts), a real window on the driver `offscreen` with the clipboard of SDL, 7 new app tests with
  images, `drive` sessions. **Measurements** (Release GCC, 30 MB in 200,000 lines): 126 ms to the first frame, 0.18 ms for a
  character typed in the middle, 4 ms for a new width. **Not verified**: a real IME (IBus, Fcitx, Windows, macOS:
  only the simulated events of SDL), the keyboard on macOS, Windows and macOS in general (CI after the push). **Limits**: a single style
  for the whole text (**for U29**: the colours of the syntax ask for styles per range; `cursorLine`, `lineCount` and
  `rectAt()` are there for the status bar and the line numbers); a huge paragraph is laid out whole; beyond some hundreds
  of thousands of lines the scrolling goes in steps of a pixel or more (float). **For U25**: the context menu (decided with
  the user: with the menus, not a provisional one here) on the actions that are already there (`undo`, `cut`, `copy`, `paste`, `selectAll`,
  `canUndo`...); Return on one line goes on towards the parents, for the main button of a dialog (U24). **For U26**:
  dragging the selected text, clipboard with several formats. **For U05**: the buttons in the field (show the password, clear)
  wait for the icons. **For U19**: the tools already see the new controls from the declarations.
- 14/12/2026 (U22, fixes after the trial of the user): the `SpinBox` takes at most the digits of the longest number and the
  number never leaves the space between the buttons. Windows narrower than the frame on Wayland: libdecor-gtk does not go below
  about 180 points but SDL 3.4 goes on narrowing the content, and one saw what is behind: now on Wayland the minimum is
  240 points (`NarrowestWaylandWindow` in `window.cpp`), and `ui::Window` has `minimumWidth`/`minimumHeight` (respected also
  by `ui::test::resize()`; gallery and `coffee.ikui` use them).
- 14/12/2026 (U19, done): the `.ikui` files in the tools ([ikizama/docs/tools.md](../ikizama/docs/tools.md), `ikizama-lsp`;
  [gui/docs/tools.md](../gui/docs/tools.md), "Editing components"). **Semantic model**: properties, signals and objects with an
  `id` are symbols with a type of their own (the value, the function that emits, the class), the names of the component are seen by
  name in its whole body (a scope between the local ones and that of the file), every branch of an `if`/`for` has its `id`s; the
  hidden names of the generated code are not seen. The name of a handler is an occurrence of the signal or of the property
  (`onOpened`, `onTitleChanged`) with its spelling, so the rename rewrites it; `#[container(content)]` too is a use
  of the `id`. **DU15**: `SemanticModel::components()` gives the tree of the objects as plain data (every member with the whole
  range, the name, the value and whether it is literal, the blocks of `for`/`if`, even in an incomplete file) and
  `formatMembers()` writes an object or a property in the style and at the column of the place where it goes: the foundations of U35.
  **Completion**: where a member can be it proposes properties not yet given, groups, handlers (those of the changes
  after `on`), `id`, objects and libraries that have some, as snippets; after `for`/`if`/`else`/`ui::` only objects; in a value the
  values of the enum first, the names of the component, `self`/`parent`. With the real module and controls about 30 ms in Debug.
  **Parser**: in the tree the recovery goes member by member (a name alone on its line does not take away the members after it);
  consequence: a name with the dot is on a single line. **E0261** (asked by U20): a property `onAccent`. **Choices
  of the task**: (1) the formatter leaves on one line the object, the handler and the condition written on one line as long as they
  fit, otherwise one member per line; the code of the functions has the layout of the `.iki` files; (2) `if` as a value, if it does not fit
  on one line, one branch per line with its value next to it and `else if` in the same chain: it holds **also for the `.iki` files** (before
  the value always went on a new line and the chains nested; no file of `ikizama/examples` changed); (3) the compiled libraries
  keep the documentation and the names of the values of the signals (`.ikb` **4.27**, additive, gone with `--no-debug-info`):
  without it, hover and completion of the controls were mute; the values of the enums too now have their documentation.
  `gui/lib`, `gui/examples` and the `ikui` blocks of the guides are formatted and checked (`gui_e2e_formatted`,
  `GuideTests.ComponentsAreFormatted`). **VS Code**: language `ikui` with server, formatting on save, snippets,
  icons (also of the `.iki` files), breakpoints, Test panel, Run/Debug File with `ikizama-gui`. Tests:
  `semanticcomponenttests.cpp`, fuzz of the prefixes of the `.ikui` files with the module of the tests, three LSP sessions, the
  formatting of `components.ikui`, `toolstests.cpp` (examples and controls with the real module), `debugrunnertests.cpp` (a
  breakpoint in a handler), e2e of the extension (locally without windows:
  `IKIZAMA_VSCODE_ARGUMENTS=--ozone-platform=headless`). **Limits**: the changes saved during the debugging are applied by
  themselves only to the `.iki` files (**for U31**); the inherited names are completed after `this.`; the definition of a control is not there (the
  library does not carry the sources); an unused parameter of a handler with several values is called "constant" in the warning.
  Windows and macOS not verified locally (CI after the push). **For U15/U16**: `behavior`, `states` and `transitions` are to
  add also to `TreeBuilder`, to the formatter, to the completion and to `synchronizeMember()`.
- 15/12/2026 (U05, done; decisions of the user at the start of the task): **default icons = a subset of Lucide**
  (ISC; those derived from Feather MIT), 220 names in `gui/tools/icons.txt`, written in `gui/assets/icons` by
  `gui/tools/icons.py` (from the package `lucide-static` 1.92.0, aliases refused) and embedded sorted **by name**
  (sorting them by path put `bell-off.svg` before `bell.svg`); **WebP yes** (`sdl3-image[webp]`, libwebp 1.6.0 in
  `gui/LICENSES.md`); **paths rasterized with plutovg** instead of the tessellation of the plan (antialiasing, joins,
  caps, dashes and fill rules without code of ours; a path that changes at every frame is rasterized at
  every frame); **resources relative to the file at the moment of the compilation** (below). **L0**: an image is an instance of the
  shader of the boxes (`InstanceKind::Image`: antialiased rounded rectangle that samples a texture, colour that
  multiplies or `colorize` with colour or gradient, colour matrix for the layers); `RasterCache` without GPU: the small
  rasters (≤ 256 px) in the pages of the atlas of the glyphs (icons and text in the same batch), the others in textures of their own
  (bitmaps with mipmaps), SVGs and paths rasterized at the exact scale of the rectangle on the target (an icon snapped to the pixels
  is its raster); a batch has texture and sampler (linear/nearest, clamp/repeat). **Layers**: the frame is a list of
  steps (passes in offscreen targets, then halvings and separable blur), those of a layer before the
  pass that draws it; under an aligned transformation the target is the part of the pixels of the parent (a layer at
  opacity 1 changes no pixel, tested), rotated it is drawn in its units; only the visible part (at most 4096
  px); mask = one more target applied with blend `0, src alpha`; shadow of the group = blurred alpha; the targets come from
  a pool by size (rounded to 64). **L1**: `ImageItem` (modes `Stretch`/`Fit`/`Fill`/`Center`/`Tile`/`NinePatch`,
  `radius`, `color`, `smooth`, `status`), `IconItem` (default name or SVG, one colour), `PathItem` (SVG data; `contains()`
  is the fill or the distance from the stroke: `plutovg_canvas_stroke_contains` also takes the inside of a closed path),
  `LayerItem` (group opacity, antialiased corners, blur, shadow, saturation/contrast/brightness, mask = a
  child). The loading goes through `SceneHost::loadImage()`: **headless and in the tests at once** (DU14: identical frames), in
  an application on the thread of `ImageLoader`, which wakes the main thread with `commands::DeliverImages` (the
  main thread sends `events::ImagesLoaded` to the VM: the queue of the events stays with one producer). Errors **U0009**
  (unreadable image) and **U0010** (unknown icon name, with the closest one), warnings of the scene. **Resources
  (DU15)**: `NativeParameter::resource` or a property with editor `"file"`: the compiler rewrites a string literal
  written in a module of another folder relative to the folder of the program (also in the branches of an `if` and in the
  bindings of a component; the names without folder nor extension stay: they are icons), `"resource"` in the JSON of the
  declarations; at run time the folder is that of the main file (runner, tests, drive). **Controls**: `Button.icon`
  (conditional object: the trees of the buttons without an icon do not change), the mark of the `CheckBox` is a `ui::Path` (the
  glyph "✓" was provisional; the icon `check` of Lucide was too thin), `TextField.clearButton` and `revealButton`
  (`FieldButton`, a `Control` reached by Tab: the check `tab` of the layout asked for it). **Gallery** (asked
  by the user): page "Images" (fill modes, avatars, pixel art, SVG, nine-patch, buttons with icons, all the 220
  icons with `ui::icons()`, paths with width and dashes, a layer with opacity, radius, blur, saturation and shadow
  commanded by the controls), files in `gui/examples/images/`; in the page of the fields the name is cleared and the password is
  shown. Seen with `drive` (screenshots, light and dark, sliders and switches). Tests: `imagerendertests.cpp` (batcher
  without GPU; 9 reference images: images, SVG at 1x/2x, paths at 1x/1.5x, layers at 1x/2x; an aligned layer equal to the
  direct drawing), `imageitemtests.cpp` (modes, formats, errors, deferred and replaced loading, thread of the loader,
  icons, paths, layers and mask in the node, the component `gui/tests/images/showcase.ikui` with a module in a
  subfolder, image `module/images@2x`), `resourcetests.cpp` of the language, `controls.iki` (`fieldButtons`,
  `imagesPage`, the new page in `layouts` and in the images). `ItemDescription::readable`: the source of an image
  does not enter the text of the parent (`Button "Save"` is found also with the icon). **Limits**: a path given to a property
  of a component (`Button.icon`, a `property` of one's own) is relative to the folder of the program wherever it is written
  (a mark on the fields of the components and in the format of the libraries would be needed: **for U35**); under the debugger the paths
  are relative to the working folder (the DAP session does not give the program: **for U31/U32**); the compiled libraries do not
  have resources of their own (**for U30/U33**); no `@2x` in the names of the files; no gradients in the module (the mask of a
  gradient waits for the module to have them). **For U06**: measure the cost of the rasters (rasterization at every change of
  scale) and of the layers (a pass and a texture each). **For U15**: an animation of scale rasterizes at every frame the
  SVGs and the animated paths (a stepped scale during the animation, if it costs). Windows and macOS not verified locally (CI
  after the push; in particular DXIL/MSL of the two new shaders and `SampleGrad`).
- 15/12/2026 (U06, done): the benchmark **`ikizama-gui-bench`** (`gui/benchmarks/`, built with the GUI, not
  installed; [gui/docs/performance.md](../gui/docs/performance.md)): Ikizama programs (`scenarios/`: `boxes`, `texts`,
  `scroll`, `animate`, `images`, `empty`) run headless through the whole stack, from the VM to the GPU; per frame the
  CPU time on the thread of the VM and on the main thread (with `--details` the parts: timers, animations, bindings, layout,
  scene | reception, flattening, preparation, recording, sending), the wait for the GPU (a fence per frame), draw
  calls, instances, allocations per frame on each thread, memory; then the start (first empty window and following ones,
  headless, the gallery, the process `ikizama-gui --frames 1`) divided into video, `start()`, first frame, end; and a
  still window (the gallery: ticks, frames, CPU time). `--json`, `--scale`, `--offscreen`; the CTest `gui_bench`
  (`--quick --offscreen`) checks only that it runs. **Profile of the frames**: `ApplicationOptions::profile`
  (`window/profile.h`, `FrameProfile`: the part of the VM travels in the snapshot, that of the main thread in
  `Application::draw()`, `Renderer::Statistics::prepareTime/ recordTime`, `Window::flattenTime()`). **Counter of the
  allocations**: `gui/benchmarks/allocationcounter.h`, the target `gui-allocation-counter` replaces the global `operator new`
  (benchmark and `guitests`). `platform/processinfo.h` (CPU time of the process, resident memory).
  **Measurements** (Release GCC, i7-1195G7 with Iris Xe TGL GT2, Mesa Vulkan, GNOME on Wayland; window 1920×1080 scale 1; ms per
  frame, medians): `boxes` (10,000 boxes) VM 0.02, main 1.5, GPU 4.7; `texts` (10,000 texts, 28,826 glyphs) main 3.3, GPU 2.7;
  `scroll` (40,000 items, half visible) main 6.7 (flattening 2.5, preparing 3.8), GPU 5.1 (7.7 at scale 2); `animate`
  (10,000 rectangles moved by 30,000 bindings of the script) VM 23; `images` (2,000 icons, 400 images, 24 layers) main 1.1,
  GPU 4.5. The laptop varies by 2–3 times with the heat (CPU and GPU share the power): two builds are compared by alternating them.
  **Goals**: 10,000 items at 120 fps respected (each thread and the GPU under 8.3 ms; `scroll` at scale 2 close to the limit);
  a click costs only the dependent closures (0.02 ms on the VM; U14); **no allocation in a stable frame** on
  both threads (verified by `PerformanceTests`); still window: 0 ticks, 0 frames, 0.1 ms of CPU per second
  (verified on the gallery); start of an empty window under 100 ms in the process with X11 (64 ms; 77 on Wayland with a loaded
  system), **not** on Wayland of GNOME the first time (240 ms: SDL decorates the windows with libdecor, whose plugin loads
  GTK, the theme and Glycin, 140 ms) nor counting the process (126 ms with X11, 257 on GNOME: the loading of the Vulkan driver
  and the end). `animate` (40 fps) is not a goal: an animation of many items is the job of U15.
  **Optimizations done**: the thread of the VM starts before the GPU device (the program is compiled meanwhile: the
  gallery 15–20 ms earlier; `Application::startVideo()`/`startDevice()`); a timer that repeats is rearmed by the thread
  of the VM with its function and its id (`VmThread::fireTimers()`) and the module calls the function with `callConstant()`
  (three allocations per frame less); the stack of the layers of the batcher keeps the memory (`PreparedFrame::layerStack`); a
  cache of the glyphs looked up last in front of the map of the atlas (−8% on the preparation of the texts). **Bug found**
  (by the test of the allocations under ASan, of U05): `Preparer::blurred()` and `pushMask()` held a reference to a target
  of the frame across `addTarget()`, which can move them: now copies. Again under ASan: the thread of the loader of the
  images (a `std::thread`, U05) did not free what SDL keeps per thread (the text of the last error): now it calls
  `SDL_CleanupTLS()` at the end (the tests `ImageItem*` leaked 241 bytes); three tests of `WindowedTests` (U22) gave the
  logic variables on the stack of the test, which the logic still read until `TearDown()`: now it holds them.
  **Levers measured and not used** (for who will need them): the GPU pays per instance, not per pixel (a box 0.35 µs, an icon
  2.3 µs, equal at scale 2): with 3 varyings instead of 9 flat `float4`s the GPU time of `boxes` drops by 28% (instances in
  a storage buffer read by both stages, the index from a uniform of the batch: `SV_InstanceID` does not count the first
  instance in the same way on every backend); `GetDimensions` at every pixel of the images costs 10% (the size can
  come with the instance), `SampleLevel` instead of `SampleGrad` gains nothing. **For U23**: the main thread flattens again
  the whole graph at every change (2.5 ms for 40,000 nodes, half out of view: the batcher discards them, later): lists
  kept of the still subtrees or bounds of the subtrees to skip what is outside of a clip; memory ~4 KB per item
  (`scroll` 147 MB for 40,000 items, of which 1.3 MB in the VM). **For U15**: `animate` is the case to redo with the native
  animations and compare. **For U29/U33**: the system fonts cost the gallery 60 ms at the start (its page of the texts
  in a dozen scripts; the files opened one by one, without fontconfig): an on-disk cache of the scan. **For U05
  (asked)**: a layer costs ~40 µs of CPU of the main thread and ~20 µs of GPU (24 layers: +0.9/+0.5 ms); a change of scale
  rasterizes everything again like the first frame (`images`: ~17 ms on the main thread for ~220 icons, the images and their
  upload). SDL creates two Vulkan instances at the start (trial of the driver and device, ~30 ms in all): keeping the
  loader loaded between the two gains nothing. Clean with ASan+UBSan (Clang). Windows and macOS not verified locally (CI after the
  push: `processinfo.cpp`, the `operator new` replaced with MSVC, `std::system` with the quotes of `cmd.exe`).
- 16/12/2026 (U15, done): the native animations ([gui/docs/animations.md](../gui/docs/animations.md)). **Decision
  of the user** (at the start of the task): an animation names the property it moves in a **typed** way: in a tree `target:
  card.x;` or `target: phase;` (where a `ui::Property` is expected the compiler gives the property, not its value, and
  checks its type: `propertyReference()`, `GetExpr::readsPropertyObject()`), in the code `card.properties.x`. **Decided
  in the task**: the motions are values, `ui::Ease(ms, curve)` and `ui::Spring(ms, bounce)` (springs by duration and bounce like
  those of Apple, in closed form: exact at every step, the velocity kept when the goal changes), under `ui::Motion`; the
  curves by name (`out-cubic`, the words of CSS, `cubic-bezier(...)`), an unknown name is **U0011** with the closest one;
  the classes `ui::Animation` → `PropertyAnimation` → `NumberAnimation`/`ColorAnimation` (OKLab), `SpringAnimation`,
  `PauseAnimation`, `SequentialAnimation`/`ParallelAnimation` (the parts of a group run with the group: **U0012**),
  objects of the reactive graph (`ScriptObject` with `ObjectProperty`): they are bound in the trees (`running: busy;`), they are
  followed (`onRunningChanged`); `ui::behavior()` generic (the overloads of the natives want exact types: a
  `ui::Ease` is not a `ui::Motion?`), a type that cannot be animated is a runtime error from there, **E0262** in the `.ikui` files. The
  "reduce motion" is `ui::appearance().motion` (`MotionPreference`) and `reducedMotion` (the `ui::animationsEnabled` of the
  plan): animations finished at once, an endless one still at the start, behaviors immediate; from the system on Windows and macOS,
  not yet on Linux; `--appearance reduced-motion`. **Engine** (`reactive/animation.h`, without script, tests in virtual
  time): an `Animator` per thread of the VM, advanced at the start of every frame; an animation started now begins at the next
  frame from the values of now; the writes keep the binding (`ReactiveGraph::keepingBindings()`); a behavior does not animate
  before the end of the first frame after it (the first value of a binding is not animated), nor without a window. **On the
  render thread** (DU5): an animation with a curve of opacity, x, y, scale or rotation of an item that nothing observes
  (`hasObservers()`) goes into the node (`NodeProperties::animation`), the main thread draws by itself at every frame and the VM
  wakes only at the end (`scheduleWake()`); as soon as a binding reads it it returns to the VM. The item keeps the starting value:
  input, text tree (`animating=opacity`) and reads of the script see the value drawn now
  (`Item::shownValue()`, `SceneHost::now()`). **Clock**: animations still in the minimized windows
  (`events::WindowVisibility`) and for the items outside of every window, also through the item that holds them
  (`Animation::setOwner()`: what a `for`/`if` removes stops moving and goes away with the GC, `abandon()` without the VM).
  **In the `.ikui` files**: `behavior` (parser, `BehaviorMember`, `$behavior`, semantic model, completion of the properties
  that can be animated after `behavior`, formatter, TextMate already from U17); the animations as objects of the tree (protocol
  `NativeComponents::motion`/`animated`/`objects`, also in the JSON of the declarations; a non-item host with `children()`
  takes the parts). A `running: true` written in the tree starts at the next frame (`Animator::later()`): the tree is complete and
  the group has its parts (the values come before the children). **Controls**: transitions of hover and press (buttons,
  boxes), the knob of the `Switch` slides, `BusyIndicator` turns on the render thread (before a timer), the indeterminate
  `ProgressBar` is a native animation. **Tests**: `animationtests.cpp`, `animationscripttests.cpp`,
  `WindowedTests.RenderThreadAnimatesWhileTheVmThreadIsBlocked` (the window drawn with the thread of the VM blocked), the
  images at fixed times of `gui/tests/apps/motion.iki` (new example `gui/examples/motion.ikui`), the cases of
  `tests/programs/components` (module of the tests extended), LSP session, formatter, `animations.md` and the guide run.
  `ui::test::snapshot` waits for the end of the animations that finish (`wait: false` for an image of now), `settle()`
  ignores the endless ones. **Gallery** (asked by the user): page "Motion" (the curves one next to the other, a spring with its
  bounce, a pulse in sequence, a square that turns on the render thread, the switch "Reduced motion"), in the tests of the
  controls (`motionPage`, light and dark images, layout in the six appearances). **Bugs found**: the rotation of the render thread turned around the corner (the origin sent
  only for an item already scaled or rotated: found by the image of the controls); headless the drawing of a capture was at the
  tick after that of the VM. **Measurements** (Release GCC, Iris Xe, ms per frame; [performance.md](../gui/docs/performance.md)):
  `animate` (bindings of the script, U06) VM 29.3, frame 34.1; `animations` (10,000 rectangles with native animations on the
  render thread) VM 0, main 4.9 (flattening 2.3, preparing 2.2), frame 9.1; `animations-vm` (the same ones observed) VM 13.4
  (animations 4.5, bindings 6.5), frame 18.7; 10,000 animation objects lengthen the start by 120 ms. **Limits**: the render
  thread flattens again the whole graph at every animated frame (**for U23**); a literal list passed to a constructor
  takes the type from the first element (`ui::SequentialAnimation([a, ui::PauseAnimation()])` does not compile without a
  declared `list<ui::Animation>`: **for the language**); springs and colours only on the thread of the VM; the engine of the
  animations of the `Flickable`s (U09) stays its own. **For U16**: states and transitions will use `Behavior`/`PropertyAnimation`
  (a transition is a motion for the changed properties, `retarget()` for the interruption halfway). Windows and macOS not
  verified locally (CI after the push: `platform/motion.cpp`, AppKit).
- 16/12/2026 (plan, decision of the user): a new task, **U21b** (the `TabBar` that scrolls with the wheel when the
  tabs do not fit, with a visible sign of the hidden tabs on the right or on the left), to do at once, after U15
  and before U16: with the page "Motion" the bar of the gallery is at the limit of its width.
- 16/12/2026 (U21b, done): the `TabBar` that scrolls ([gui/docs/controls.md](../gui/docs/controls.md), `gui/lib/tabs.ikui`).
  **Decisions taken in the task** (the plan left them open): **only the arrows, no fade** at the edges (no
  gradient in the mask of a `ui::Layer`: the tab cut at the edge is enough as a hint); the arrows are
  **on top of** the edges of the `Flickable` (which takes the whole bar), only on the side with hidden tabs, and cover the
  tabs under them with the colour `background` of the bar (the background of the theme) plus a fade of 8 units in stripes
  (the module has no gradients in the `Rectangle`s). First version (corrected at the request of the user the same day): the
  arrows **next to** the `Flickable`, with two places reserved at the sides as soon as the bar scrolled (like Material and GTK), so
  the tabs did not jump; but at the start an empty space stayed on the left, which the user did not like. In order not
  to leave the chosen tab under an arrow, the `Flickable` has a **`scrollPadding`** (the `scroll-padding` of
  CSS): what is brought into view is inside that margin, and for the tests the part under the margin is not shown
  (`uncoveredRect()` in `treedump.h`: the click first brings the tab into view, `overlap` and `covered` do not count the
  tabs scrolled under the arrows). A page is the width of the
  view minus the two arrows with their fades (at least half a view). **C++**: `Flickable::scrollBy()` (from the goal of a scrolling in progress:
  two clicks on an arrow add up); `SceneHost::reducedMotion()` (the appearance, in an application): with less motion
  `scrollTo()`, `scrollBy()`, the steps of the wheel and what the focus brings into view go at once to the point (the flick and the
  elastic edges stay: they follow the hand); a **mirrored** `Flickable` has the content that starts from the right: it starts
  from the right end, keeps the distance from it when the sizes change, the change of direction shows from the other end
  what it showed, the wheel turned sideways goes to the left (`Item::mirroredChanged()`, new virtual; not for a
  `TextEdit`, which follows its cursor); `contentX` stays measured from the left. **Module**: `ui::Item.reveal()` (brings
  the item into view in the `Flickable`s around it: `revealInAncestors()` is now public), `ui::Flickable.scrollBy()` and
  `scrollPadding`. **Chosen tab
  in view**: the `Tab` calls `reveal()` when it becomes the chosen one or takes the focus ring (`onCurrentChanged`,
  `onRingedChanged`), and the bar also for a key that chooses the one already chosen (Home on the first). **Tests of the apps**:
  `click`/`press`/`move`/`drag` on an item that a `Flickable` shows only in part (or the point `at` out of view) bring it
  first into view and wait for the end of the scrolling (`AppDriver::revealInFlickables()`; `scroll` no); `checkLayout()`:
  `overlap` looks at the shown part of an item inside a `Flickable`, and `tab` goes through the `Flickable`s between an item and the
  control that puts it in the Tab chain. **Tests**: `InputTests.ScrollByGoesOnFromWhereTheViewIsGoing`,
  `MirroredFlickableStartsAtTheRight`, `ScrollsAtOnceWithLessMotion`; the app `gui/tests/apps/tabs.ikui` (arrows, wheel,
  dragging, keyboard, click on a tab out of view, less motion, `resize()`, right-to-left, light and
  dark images); `narrowWindow` in `controls.iki` (the gallery at 640 in the six appearances, `checkLayout()` clean); the session
  `gui_e2e_gallery_tabs`. **Narrow gallery**: at 640 the page "Motion" cut two texts (the row of the animations now
  is on two rows, the caption wraps) and in the `SplitView` of "Containers" one text was cut and one had the dots (now
  they wrap). **Found, not fixed**: from right to left the page "Motion" sets by hand the `x` of the dots
  of the curves (not mirrored, the labels end up under them); `ui::test::snapshot` waits for the animations of U15 but not
  for the scrolling of a `Flickable` (in the tests a `settle()` before). **Measurements** (Release GCC, Iris Xe, one run;
  the task touches `Flickable::arrange()` and the gallery has one more `Flickable`): `scroll` main 12.7 ms, frame 18.3 ms, 0
  allocations per frame; start of the gallery 174 ms (first frame 117, almost all the fonts of the system); the stable frames
  do not allocate (`PerformanceTests`). Windows and macOS not verified locally (CI).
- 21/12/2026 (U16, done): states and transitions ([gui/docs/states.md](../gui/docs/states.md)). The syntax is the one written
  in U17, without changes. **Decided in the task** (the plan did not say them; where QML is ambiguous the rule without
  history was chosen): the current state is **the first one written whose `when` holds**, otherwise the one **chosen by the program** (`state =
  "wide"`, also a binding; it stays under the conditions and returns when they end), otherwise none (`""`); one state at a
  time (no `extend`). The base value of a property is **suspended** while a state changes it: a binding is not
  evaluated and returns up to date, a width not given returns to that of the content; a write of the program inside the state
  holds as long as it lasts. Two items that change the same property: layers, one sees the last one entered. The states written in
  an instance come before those of its component (in QML they replace them). The first state is entered without a
  transition. Among the transitions the most precise one wins (the two names, the destination, the origin, `* -> *`); it animates only
  the properties it names, before their `behavior`; the motions are computed when it starts. **Engine**
  (`module/states.{h,cpp}`): a state is an effect of the graph that evaluates the conditions; `ReactiveGraph::suspend()`/`resume()`
  new; a transition is a `Behavior` that lasts one change (it accepts the writes of its frame, so also that
  of a binding evaluated later, and those that arrive while it moves the property), interrupted it starts again from where it is, a spring with
  its velocity; the base of a property on its way is where it was going, not where it is. **Imperative API**: `ui::State`,
  `ui::Transition`, `ui::change()` (a value or a function), `ui::animate()`, `item.states`/`transitions`/`state` (also
  of the windows). **Compiler**: four new steps of `ComponentExpr`; errors **E0263** (two `states`, two states with the
  same name), **E0264** (transition of a state that is not there), **E0265** (an object without states), at run time **U0013**;
  E0131 is no longer produced (section kept). Formatter, semantic model (a block per state), completion (the
  properties, the `id`s of the other objects, the names of the states), TextMate, catalogue of the components (`states`). In the text
  tree `state=open`, in the selectors `Card:state=open`. **Tests**: `statetests.cpp`, the two of `reactivetests.cpp` on the
  suspended bindings, the new example `gui/examples/states.ikui` with the images at fixed times of `gui/tests/apps/states.iki`,
  `tests/programs/components`, the LSP session `components_states`; tried with `drive` (opening, narrow window).
  **Measurements** (Release GCC, Iris Xe, ms per frame, two runs; the task touches the graph and the write of the properties):
  `scroll` main 6.6, frame 12.0; `animate` VM 20.8; `animations-vm` VM 10.3; 0 allocations per frame: no slowdown
  with respect to U15. Verified also with Clang and ASan/UBSan and with the GC under stress; Windows and macOS not locally (CI).
  **Limits**: `state`, `states` and `transitions` are now members of every item and window, so a component cannot
  declare its own with those names (E0235); the names of the states are not symbols (no go to definition nor rename among `states`, `transitions` and
  `state = "..."`, a wrong name in a text is a runtime error); the grouped properties (`anchors.margins`) and
  those of the windows change in a state but are not animated (as with `behavior`); a state that changes what its
  condition reads is U0002, which now names the object (`box.state does not settle`). **For U31**: the reload of a
  component must redo the groups of states (`leave()` before removing the objects). **For U35**: every state and every
  value of it has its position in the model.
- 21/12/2026 (U23, done): virtualized models and views ([gui/docs/lists.md](../gui/docs/lists.md)). **Decisions
  of the user** (at the start of the task): the rows are written with the **`for` inside the view** (like Slint; no property
  `delegate`), typed and without new words, and in a table every object of the `for` is the cell of its column; the
  **reuse of the rows is on** (`reuseItems: false` turns it off; rule written in the guide: the state that must stay goes
  in the element); the **`TreeView` is a task of its own, U23b**, right after. **In the compiler**: the `for` of an item that extends
  `NativeComponents::view` is the step `$view`; element and index are two `ui::Property` that the view writes when it gives the row
  to another element, and their names in the code are what they contain (`Symbol::followedType`,
  `VariableExpr::isHolder()`): static dependencies, the value of now in the handlers, E0206 if they are written; a second `for`
  is **E0266** (at run time, under a condition, **U0014**); `NativeComponents::model` is what a repeater goes over besides the
  lists. Small addition to the language: the types of the parameters of an anonymous function are deduced also where
  `((int) -> string)?` is expected. **C++ (L1)**: `items/itemview.h` (rows made, reused, measured, anchored on the first row in view,
  selection, keyboard, sections with the title that stays at the top, animated changes, `followEnd`), `rowheights.h` (heights in
  blocks, those not measured are worth the average), `indexranges.h` (the selection by ranges), `itemmodel.h` (the changes:
  ranges, moves, or a new order), `tableview.h`; `Scene::requestPopulate()`: the rows are made between one round and
  the other of the layout, never inside `arrange()` nor during an update of the graph; the `Flickable` keeps the positions in
  double precision and the origin of the content close to the view (a million rows without jolts; the float limits
  noted in U22 are over for who uses `contentOrigin`, the `TextEdit` not yet). **Models** (`module/models.cpp`): `ui::ListModel<T>`,
  `filtered()`, `sorted()`/`sortBy()` that follow the source and the properties read by their function (effects of the graph,
  updated also at the reading: `ReactiveGraph::refresh()`), without copying; a `list<T>` is compared at every change.
  **Controls**: `ListView`, `GridView`, `TableView` (header that sorts and resizes), `ListItem`, `SectionTitle`;
  a `ui::ScrollBar` written in a `Flickable` is its own. Example `gui/examples/library.ikui`, page "Lists" of the gallery
  (the images of the controls have one more tab). **Measurements** (Release GCC, Iris Xe, ms per frame): 100,000 rows at more
  than one row per frame **1.3** (`list`), another page at every frame 4.0 (`list-pages`), sorted table of 6 columns 1.7
  (`table`): the goal of 8.3 is respected with a margin; start 46 ms; the flattening of the graph no longer needs to be touched.
  **Bugs found while writing it**: a derived model was collected by the GC while its function was running (a native that runs
  code of the script must hold what it has just made: `embed::Value`); rows measured before their bindings were worth 0 and
  the view made 5,000 of them. **Tests**: `viewtests.cpp` (structures against vectors, 1,500 random steps of a variable list),
  `viewscripttests.cpp` (400 random changes of the models against the lists of the language), `library.iki`, `listsPage` in
  `controls.iki`, `tests/programs/components/{run,errors}/views.ikui`, the `drive` session `library.drive`; tried with
  `drive` and looked at in light and dark. **Limits**: `is` does not narrow the element of a view (`match` does); a `var` field
  of the element is not followed (W0012; `touch(index)`); an item that takes the focus under the title of a section does not come
  completely out of it; `ui::test::snapshot()` right after a change does not wait for an animation that starts in that frame (a
  `settle()` before: already so since U15); the horizontal bar of a table covers the bottom of the last row. Windows and macOS not verified locally
  (CI after the push). **For U23b**: the tree model is one more `ModelData`, the view a `ListView`. **For U24**: the drop-down
  of `ComboBox` is a `ListView` with `activateOnClick`. **For U26**: `ItemModel::Moved` and `insertionAt()` for the reordering.
  **For U28**: role, index and count are already in the text tree. **For U30**: `ItemModel` and `RowFactory` are the C++ API
  of the models and of the rows. **For U31**: a reload redoes the rows with `setRows()`.
- 21/12/2026 (after U23): `gui/examples/board.ikui` rewritten on `ui::ListView` and the models (start 2.07 → 0.10 s, memory
  525 → 46 MB, Release GCC). **Bug found while writing it**: the value of a `var`/`const` field of a component that used by
  name a property, a signal, an object of the tree, a method or a field declared later passed the compilation and
  failed at the start with "Corrupted binary format" (the fields are computed before those objects exist). Now it is **E0220**,
  like `this` in the value of a field of a class, also inside a function written in the value; the fields
  declared before stay allowed (`ExpressionAnalyzer::checkInFieldValue()`). What depends on a property is a `property`.
- 21/12/2026 (U23b, done): the trees ([gui/docs/lists.md](../gui/docs/lists.md), "Trees"). **`ui::TreeModel<T>`**
  (`module/treemodel.cpp`): `ui::TreeModel(roots, (e) => children, hasChildren: ...)`, where roots and children are a `list<T>` or a
  `ui::Model<T>`; it is a model of the rows shown, so it goes into every view. **Choices**: the function of the children is called
  when a node opens and for the nodes in view (it serves to know whether they have the arrow); with `hasChildren` only when it opens (files
  to read, endless trees). The children are followed (changes of the model, properties read by the function), so the
  search and the sorting **per level** are written in the function; `filtered()`/`sorted()` of the tree work on the flat
  rows. A closed branch remembers what was open inside, and also an element that leaves and returns (a search, a move into
  another folder: **for U26**) is open as before. `isExpanded(i)`, `depth(i)`, ... answer also out of range: the
  rows that fade away still ask for it. Beyond the plan: `collapseAll()`, `roots` writable, `touch()`, `refresh()`,
  `expandAll(levels)`, `reveal(value, through)`. **The view**: `ui::TreeView`, and the same thing in a **`TableView`** on top of a
  tree (the arrow in the first visible column): indentation, arrow (`RowArrow`, it does not select the row), Right and Left
  (swapped from right to left), states `expanded`/`collapsed` and `depth` in the text tree; when a branch closes the current
  row that was inside becomes its own (`ModelChange::folded`). Properties `indentation`, `arrowColor`. **Language**: the
  type parameters are deduced also through a union of generic types (`list<T> | ui::Model<T>`; test
  `generics/union_parameters.iki`). **Control** `controls::TreeView`, in the gallery; example `gui/examples/project.ikui`.
  **Bugs of U23 found**: with changes of the model more frequent than the duration of the animation the rows that faded away were
  never freed (the memory grew: seen by the benchmark, now each one fades with its time); the title of a column
  that cannot be sorted took the mouse without doing anything. **Measurements** (Release GCC, Iris Xe): 110,100 rows all open, **1.1 ms** per
  frame of scrolling with a folder that closes and opens again (`tree`), start 125 ms; `expandAll()` 63 ms, closing a branch
  of 1,100 rows 0.03 ms; `list`, `list-pages` and `table` as before. **Tests**: `treescripttests.cpp` (600 random changes
  against a naive tree, children as a model and as a list; a tree 20,000 deep), `gui/tests/apps/project.iki`, the `drive`
  session `project.drive`; tried with ASan/UBSan; images looked at in light, in dark and from right to left. The image
  tests want `VK_DRIVER_FILES` on lavapipe: with the local GPU three tests already fail without these changes. **Limits**: a row that fades away shows
  for a moment the `isExpanded(i)` of another; in a first column narrower than the indentation the arrow goes out of it. Windows and macOS
  not verified locally (CI after the push). **For U28**: level, open/closed and parent are in `TreeLevels`. **For U30**:
  `ItemModel::levels()` is the C++ API of the trees.
- 21/12/2026 (U24, done): popups, dialogs and windows ([gui/docs/windows.md](../gui/docs/windows.md)). **Decisions of the user**
  (at the start of the task): the popups are **inside the window when they fit**, otherwise in a window of their own (property
  `placement`); `Dialog` and `MessageBox` are **panels in the window** with a veil (who wants a real window uses `ui::Window`
  with `parent` and `modal`); position and size remembered **postponed** (to U29/U33, where the application has a name and a folder
  of its own). **The limit of SDL**: the GPU API of SDL 3.4 refuses the transparent windows (`SDL_ClaimWindowForGPUDevice`), so the
  window of a popup would be a rectangle without a shadow; overcome without touching SDL: one draws offscreen, as headless, and an
  `SDL_Renderer` copies the pixels into the transparent window, only when they change (0.3–1.5 ms for 520×680 pixels). **Items**
  (`items/popup.h`): `ui::Popup` and `ui::Overlay`, written inside the item they refer to, without space; the content has a
  parent only while they are open; focus, Tab, Esc and press outside are in the router of the scene; a tooltip is a popup with
  `hoverDelay`. The window of a popup never takes the keyboard: the keys arrive at the one around it, which passes them to the popup,
  the same on every system and in the tests. **Windows**: `parent`, `modal`, `raise()`, `onCloseRequested` (with `ignore()`), `onClosed`,
  `ui::windowOf(item)` (a function, in order not to take another name from the items of the components). **Dialogs of the system**:
  `ui::FileDialog` and `ui::MessageDialog` (objects of a tree, with handlers; the name `answerFileDialog` of the plan became
  `ui::test::answerDialog()`, a single one for the two); an error of the system is U0015. **Controls**: `ComboBox` (also editable),
  `ToolTip` and `toolTip` of the buttons, `Dialog`, `MessageBox`, `Drawer`; page "Dialogs" of the gallery. **DU14**: a popup in the
  window is in its tree, one outside has a tree of its own (`popup of window "..." at x,y`) which the selectors cross by themselves; the
  references `@n` are unique among all the windows (before they were repeated); a screenshot includes the popups; `settle()` fails if
  a dialog waits for an answer; `drive` and MCP have `dialogs`, `answer-dialog`, `close-window`; `checkLayout()` does not look at what
  is under a dialog. **Bug found**: `behavior` on a property of the component whose first value is a binding failed
  at the start with U0005 (the binding had not been computed yet; U15), fixed with a test. **Verifications**: `popuptests.cpp`,
  `gui/tests/apps/windows.iki` (mouse, keyboard, light and dark, compact, touch, high contrast, from right to left),
  `dialogs.drive`, Clang with ASan/UBSan, GC under stress. Tried on the desktop of the user (GNOME) with Wayland (`xdg_popup` 272×372
  out of a window of 300×140, the modal child) and with X11, without errors; corners and shadow of a popup out of the window
  confirmed by sight by the user, who also tried the real dialog to open a file; Windows and macOS not verified locally (CI after the push). **Measurements** (Release GCC, Iris Xe):
  the scenarios as before (`list` 1.4 ms, `tree` 1.3, `scroll` 12.4), no allocation in the stable frames. **Limits**: on Wayland
  one does not know where the window is, so a popup does not turn to the other side (the compositor moves it); a `Dialog` taller than the
  window does not scroll; the recordings do not contain the answers to the dialogs of the system; `parent`, `modal` and `raise` are now
  names of `ui::Window`. **For U25**: `ui::Popup.openAt(x, y)` is the context menu, a popup inside a popup is a submenu; the gesture
  "press, drag, release" from a menu is missing. **For U28**: `Dialog` and `ToolTip` have their name in the tree. **For U29**:
  the editor opens files chosen by the user but `fs` asks for `--allow-read` anyway: decide whether a file chosen in a dialog is granted
  by itself. **For U31**: a reload must close the popups before removing the objects.
- 22/12/2026 (U25, done): actions, shortcuts and menus ([gui/docs/menus.md](../gui/docs/menus.md)). **Decision of the user**
  (at the start of the task, the open question): the menu bar is **drawn by the library on Windows and Linux** (in the theme,
  in the text tree, tried headless), native only on macOS. **Actions** (`items/action.h`, `ui::Action`, an object
  of the tree like the animations): text with the mnemonic (`&Save`), icon, shortcut (text or `ui::StandardKey`), context
  (`Window`, `Application`, `Item`), `enabled`, `checkable`; they are used by `controls::MenuItem`, `Button.action` and `ToolButton`.
  **The order of the keys** (chosen here): a key goes first to the item with the focus and to its parents (a field keeps its
  Ctrl+C), only the one that nobody takes goes to the actions: those of the item with the focus and of the parents (context `Item`, the
  closest), then of the window (of the items shown and enabled, also in the closed menus; while a popup has the keys only its own),
  then of the other windows (`Application`); two at the same level are **U0016** and none runs (Qt does the same). Ctrl is the
  key of the commands (Command on macOS, where Meta is Control, like Qt); the letters hold for their position (Ctrl+S on a
  Russian keyboard). **Menus**: the native pieces give structure and behaviour (`ui::Menu` is a `ui::Popup`, `ui::MenuItem` a
  `ui::MouseArea`, `ui::MenuSeparator`, `ui::MenuBar`, `ui::MenuBarItem`), the appearance is in the controls (`gui/lib/menus.ikui`); a
  submenu is a `Menu` written in a `MenuItem` (it opens at its side); complete keyboard (arrows that skip separators and
  disabled ones, Right/Left between submenu and menus of the bar, Enter, mnemonics or first letter, Esc one level at a
  time), F10 and Alt alone, Alt+mnemonic, the mnemonics underlined (`ui::Text.mnemonic`) only if opened by the keys; the gesture
  "press, drag, release" (from the title of the bar and from the context menu: `InputRouter::takeMouseGrab()`); a chosen
  element first closes the menus from the inside, so the focus returns where it was when the action runs. **Context menus**:
  `onContextMenu(e)` of every item (right button that nobody takes, Menu key, Shift+F10), on every system at the press (Windows
  opens its own at the release); **the menu of the text fields** (postponed by U22: undo, redo, cut, copy, paste, delete,
  select all) is made at the first request, one per field. **macOS**: the bar of the system from the runtime of Objective-C in
  C++ (`platform/menubar.cpp`, like `motion.cpp`: no `.mm` nor new languages in CMake); the menus of the system show the
  shortcuts but **never run them** (the delegate answers no to `menuHasKeyEquivalent`): the keys arrive at the window and the
  actions take them as elsewhere, so a field keeps Command+C; the data (`SystemMenuEntry`) compared at every frame and sent
  only if they change. **Not verified on a Mac** (nor the build: checked only with `clang -fsyntax-only` on fake headers
  of the runtime; the CI after the push). **DU14**: `MenuItem "Save" shortcut=Ctrl+S` with `checked`, `current`, `expanded`; a text
  alone (`"Save"`) is of the control, not of its label (new rule of the selectors); `pressKey("Alt")` presses a modifier
  alone; the check `tab` does not report titles and entries of the menus; transcript `menus.drive`. **Bugs found and fixed**: a
  `TextEdit` took Alt+letter, which outside of macOS types nothing (now it passes to the menus); the driver of the tests wrote the
  character of a key also when that key closed a menu and gave the focus back to a field (now it decides before the key, like
  the system); the title of a bar inside a `Flickable` lost the dragged press (`preventStealing`); a menu opened
  by the keys under a still mouse took as current the element under the pointer. Gallery: page "Menus" (bar,
  submenu, toolbar with the same actions, context menu, field). **Verifications**: `menutests.cpp` (shortcuts
  of the two platforms, standard keys, mnemonics, contexts and conflicts, menus from keyboard and mouse, bar, bar of the system with
  a "macOS" host), `gui/tests/apps/menus.iki` (mouse, keyboard, shortcuts, context menus, three appearances, light and
  dark images), `menus.drive`, Clang with ASan/UBSan, GC under stress. **Measurements** (Release GCC, Iris Xe): as before (`list` 1.24 ms,
  `tree` 1.15, `scroll` 12.1), no allocation in the stable frames; the gallery starts in 182 ms. **Limits**: a submenu
  opens at once under the pointer (no delay nor "triangle"), a menu taller than the screen does not scroll, the icons are not
  in the bar of macOS. **For U27**: the menu of the tray will use the same `ui::Menu`s (data `SystemMenuEntry`). **For U28**: the
  roles and the states of the menus are already in the tree (`MenuItem`, `MenuBarItem`, `checked`, `expanded`). **For U29**: the editor has
  actions, bar and context menu ready. **For U31**: a reload must close the open menus (they are popups).
- 22/12/2026 (U31, done): hot reload ([gui/docs/tools.md](../gui/docs/tools.md), "Hot reload"). **Decision
  of the user** (at the start of the task): when a change is not applied in place, the program **starts again in the same VM and
  in the same windows** and resumes the state of the interface: the values of the properties of the components written while the
  events run (input, handlers, timers; not by the bindings nor by the top level), of simple types (numbers, text, booleans, enums,
  colours and the other immutable values of `ui`), the scrolling and the focus; the variables of the program and the models
  start again (the alternatives "also the global variables" and "simple restart" were discarded). **Three ways** (`module/hotreload.h`,
  `HotReload`, `ReloadReport`): (1) **fast path of DU15** (`patch()`): the tokens of the old and the new `.ikui` differ only
  in literals that are the whole value of `name: literal;` (also negative) → written in the objects whose origins
  (`ScriptItem::origins`) name that place, unless an outer origin gives the property a value of its own; the
  compilation follows after 0.3 s (`confirm()`, a timer of the thread of the VM) and replaces the program in place, so the
  objects made later have the new values; (2) **in place**: only the bodies of functions of the `.iki` files change → `Vm::reload()`
  of T53b, then `ReactiveGraph::reevaluateBindings()` (the bindings can call the new code); (3) **reconstruction**:
  everything else (a component changed beyond the literals, the code of the top level: `Reloaded::topLevel`, new; a
  change that T53b refuses) → `capture()` of the state by place of the item (`0/Main[0]/Column[0]/Card#id[0]`: class
  shown, `id`, index among the equal siblings), `UiModule::releaseProgram()` (windows kept without their handlers, timers,
  animations, dialogs), `Scene::resetRoot()` (the open popups and menus close), `adoptWindows()` (the n-th `ui::Window`
  made takes the n-th window of before: title and the rest changed, the size given by the user stays if the program
  asks for the same as before, `askedSize()`), `vm.run()` of the new program in the same VM, `restore()` (before the loop of
  `ui::run()` with `UiModule::setBeforeEvents()`). A program that does not compile (or whose top level fails again) goes
  on as it was, with the errors on the terminal and **on top of the windows** (the overlay of the scenes, in a compact form: without the
  lines of the source, whose `^^^` want a monospaced font that is not there); they disappear at the next change that
  compiles; at the start it does not open windows until it compiles. **Choices**: the watching **re-reads the texts** with a background
  timer (0.2 s; SDL3 does not have an API to watch the files, and so no platform code nor dependencies); the files are
  those that the compilation read (a `Loader` that records them, also those looked for and not found: a module created after
  an error is seen); a reconstruction never happens inside an event: it leaves the loop (`VmThread::leaveEventLoop()`,
  `rebuildPending()`), and with `watch` `ScriptLogic` handles the events inside `start()` (also for a program inside
  `ui::run()`, whose code after `ui::run()` runs before the reconstruction). In the compiler `componentObjectPaths()`
  (`component.h`: the paths of the objects in the order of the source, used also by the `Builder`; the same as before in the existing
  cases) and the root of a window component has its origin (`$object` no longer skipped for `this`: the root
  shows `source=` in the tree, `source` finds it; `shelf.transcript` updated). Embed: `Program::paths()`,
  `Vm::context()`, `Reloaded::topLevel`. `ikizama-gui --watch` (not with a `.ikb`: 64), **`drive --watch`** (before every
  command; the answer reports the reload after the first line, field `reload` in JSON), the command **`reload`** (it applies
  at once, or rebuilds if nothing has changed; **U0017** when the program does not compile), the **MCP** server watches by
  default (`--no-watch`, `watch` of `launch`; tool `reload`). Tried: `hotreloadtests.cpp` (8 tests: files in memory
  changed while the app runs; also with `IKIZAMA_GC_STRESS=1` and `=full`), `DriveWatchTests` (files on the disk between two commands),
  `ReactiveTests.ReevaluateBindings`, `ReloadTests.theChangedTopLevelIsTold`/`pathsAndContext`; from the terminal `--watch`
  headless with a file changed while it runs (counter preserved through two reconstructions, the error and the recovery) and the
  screenshot of the overlay (lavapipe). Baseline: three image tests already fail before the task (`ItemRenderTests.Texts`,
  `TextRendererTests.Transforms` also with lavapipe, `ImageRendererTests.Layers` with the local driver). The path of the frames
  is not touched (a flag in the event loop): benchmark not launched again. **Limits**: the fast path holds for the simple
  properties (not `anchors.margins`, not the initial values of the `property`s, not inside `states`/`transitions`), and a text that
  is the path of a resource in a module of another folder arrives at the live object as it is written (the confirmation
  rewrites it only for the objects made later); the objects made between the write and the confirmation have the old value; the
  "compilation in the background" is a timer on the thread of the VM, not a thread: a large program stops the frames for the
  time of its compilation (the dragging of U36 stays at 60 fps because the confirmation waits for it to stop); the state
  brought back does not include lists, maps, instances, `none` (an empty `T?`), nor the native properties written by the program (the
  `state` of an item, the text of a `ui::TextEdit` that is not in a `TextField`); a `.iki` that builds the items in a
  function already called changes in place, and it is seen only at the next call; Windows and macOS not verified locally
  (CI after the push); not under `--dap`; the **Run File** of VS Code does not use `--watch` yet (**for U32**). **For U30**:
  the API of the reload is `HotReload` + `ScriptOptions::watch`/`loader`/`onReload`, to expose in `ikizama/gui.h`. **For
  U32**: `HotReload::setText()` for the unsaved text of the editor, `reload()` without waiting for the timer, `ReloadReport`
  for the protocol. **For U35/U36**: `componentObjectPaths()` is the key of an object in the source (the same of the
  origins), and the fast path writes the values that the property panel changes.
- 22/12/2026 (U32, done): preview of the components ([gui/docs/tools.md](../gui/docs/tools.md), "The preview" and "The
  protocol of the preview"). **Decisions of the user** (22/12/2026): (1) the form of `#[ui::preview]` is a **preview
  component**: the attribute (declared by the module `ui`, `name` positional and `appearance`, the words of `--appearance`)
  marks a component that is an example of others, with the values written in its tree (also models and size of the
  window); no change to the compiler for the values (discarded: a function that returns the item, in the Compose way; a
  value per property as the text of an expression); (2) the command of VS Code opens the **live** preview (the component
  works; Alt+click on an item brings to its line) with a command for the **design mode**. **Form**: an option of the
  runner, `ikizama-gui --preview [--component <name>] [--design] [--stdio] file.ikui` (as in the plan, not a subcommand:
  it reuses the options and the loop of the main callbacks, so a real window also on macOS). In the compiler only
  `CompilerOptions::shownComponent` (`showComponent()` shows that one; **E0267** with "did you mean" and the list of those that
  can be shown; it holds also for a `.iki`); in the embedding `Vm::compilerOptions()`/`setCompilerOptions()` and
  `Program::components()` (name, base, exported, attributes of the modules, position; from the `Layout`, only in memory). In the GUI
  `gui/src/preview/preview.h` (`PreviewLogic`: `HotReload` to compile and reload, `setOnReload()` new for the confirmations
  without a timer; `textOf()` public), `VmThread::postCall()` (an `events::Call` per call: a call that rebuilds
  leaves the loop and the following ones come after; a first attempt that ran them all together gave the tree from before the
  reconstruction, the e2e test saw it), `Logic::takeInput()` (the input taken before the router), `UiModule::setDesign()` (the
  timers of `ui::after`/`every` do not start). **Design**: no input arrives at the items (a click selects, the pointer
  frames the object under it, Esc the one around), timers still, reduced motion (the animations finish at once); the
  construction code and `onCompleted` run (they make the component). **The objects** are those of the component shown:
  from the origins of U18 (`ItemAttachment::sources()`) the first whose path begins with its name, going up the
  ancestors (an item inside a `Card` used by `Main` is `Main/Card`, even if `Card` is of the same file; to look inside it
  one shows `Card`); the cursor of the editor → the innermost object that contains it in the current text (analyzed with the
  recovery of the errors, `componentObjectPaths()`), the object → its extent in the current text (`end`). Selection,
  object under the pointer and insertion position (U08, `insertionAt()`) drawn in `Scene::overlay()`, updated
  at every frame as long as they are there. **Protocol**: JSON-RPC 2.0 with the frame of LSP/DAP, requests `preview/setText`
  (notification), `show`, `design`, `appearance`, `components`, `pick`, `select`, `insertion`, `tree`, `quit`; notifications
  `preview/reloaded` (also at the first start, with the components and the errors) and `preview/selected`; with `--stdio` the output of the
  program goes to stderr and the end of the input closes the preview (a notification `preview/quit` in the queue, not `requestQuit()`:
  the messages arrived before the start were overtaken). Of the commands of `drive` there is only `tree`: the others (click,
  keys) want the virtual time of `AppDriver::step()`, which a real window does not have; they stay with `ikizama-gui drive`.
  **VS Code** (`editors/vscode/preview.js`, new file also in `make-vsix.cmake`): **Ikizama: Preview Component** (Ctrl+K V,
  button of the title of the `.ikui` files), **Preview Another Component** (also from the status bar, with the previews and their
  `appearance`), **Toggle the Design Mode**, **Change the Appearance**, **Close the Preview**; the unsaved text after
  150 ms, the saving and the closing put back that of the file; the cursor → `preview/select`, `preview/selected` → the
  cursor on the object; setting `ikizama.preview.arguments`. Done also the point left by U31: **Run File** uses
  `--watch` for the applications of the GUI (`ikizama.gui.watch`, true by default). **Tests**: `previewtests.cpp` (8: the
  component of the file and the others, the appearance of a preview and the return to that of the editor, E0267 and the recovery, the
  unsaved text (patched) and its withdrawal, live Alt+click, design (timers still, the click does not arrive, `Main/Card`), pick,
  select and insertion, messages before the start and errors of the protocol), `EmbedTests.componentsOfAFileAndTheOneShown`,
  e2e `gui_e2e_preview_session` (the frame on stdin) and `gui_e2e_preview_usage`, the blocks of `tools.md` in `GuideTests`;
  e2e of the extension: a fourth run `gui` with `IKIZAMA_GUI` (by default the `ikizama-gui` of the same build), headless
  (`--headless` in `ikizama.preview.arguments`): it follows the typed text, the cursor, the chosen object, another component,
  design, the appearance, the closing; it passes locally (VS Code 1.151). The CI of the extension compiles without the GUI: the run `gui`
  is skipped there (it says so). Seen with lavapipe: the screenshot of `--preview --stdio --headless --screenshot` shows the frame
  of the selection and the bar of the insertion. The path of the frames is not touched (an `if` in `Logic::takeInput()`):
  benchmark not launched again. **Limits**: a real window not verified locally (headless yes; the windows and the real clicks
  with the extension installed by the user); Windows and macOS not verified (CI after the push); the selection from the cursor holds
  for the `.ikui` files (a `.iki` that makes the items from code has no objects in the text); `Esc` in design goes up by one object only
  inside the component shown. **For U35/U36**: `preview/insertion` gives the parent and the point, `preview/pick` and
  `preview/select` the key `path` of the two sides; the overlay and the drawing of the selection are those to extend with
  handles and guides; the open question of U36 (native window or webview) stays.
- 22/12/2026 (U32, later, asked by the user): the cursor of the editor on an object of a page not shown shows it.
  `PreviewLogic::reveal()`: for every `ui::StackLayout` around the item the page that contains it is chosen by writing
  the index in the property read by the binding of its `currentIndex` (`ReactiveGraph::bindingSources()`, new: the given
  dependencies of U18; a `ui::Property` of type `int`, so the `TabBar` goes to its tab and the binding stays), otherwise in the
  `StackLayout` itself (the binding breaks, like a write of the program); then `revealInAncestors()` scrolls the views
  (live with the animation). Test `PreviewTests.TheCursorInAPageNotShownShowsIt` (the `TabBar` of the controls, a page
  without a binding, a `Flickable`); tried on the gallery (a `Label` of the page of the menus: the `TabBar` goes to "Menus" and
  scrolls to it, screenshot with lavapipe). Other ways of hiding (an `if`, `visible`) stay as they are.
- 22/12/2026 (U32, later, from a report of the user: an E0513 of `label.ikui` in a window of the system): the preview
  with `--stdio` no longer opens the window of the errors (they go to the editor); the `preview/setText` of a file that wait
  are reduced to the last one (typing in the gallery, which is rebuilt in a few seconds, queued a reconstruction per
  character); `choosePage()` writes only an `int` without an enum. The E0513 (a `match (style)` of `Label` without a branch, with the stack
  that gives to the file of the program the lines of `label.ikui`) **not reproduced**: neither at the start, nor after literals, reconstructions,
  compile errors, design, another component, the cursor on other pages, a real window (driver `offscreen`),
  `controls.ikl` replaced on the disk; test `EmbedTests.theTraceNamesTheFilesOfALibraryWhenTheProgramRunsAgain` (the lines of
  a library with its file also when the program starts again in the same VM). The wrong name means code of
  a library that is not the one linked by the last `interpret()` (`m_fileOffsets` by address of the chunks): to follow up
  with the steps of the user.
- 22/12/2026 (U35, done): the core of the designer ([gui/docs/designer.md](../gui/docs/designer.md)). **Choices of the task**
  (no open question in the plan; to review with the user if needed): (1) the core is in the **compiler**
  (`ikizama/core/compiler/designer.h`, next to the semantic model and the formatter), so it is tried without the language
  server; the language server makes its requests (`src/core/lsp/src/designer.cpp`); (2) the model of the objects is that of
  U19 (`SemanticModel::components()`), with in addition `TreeObject::path` (the key of `componentObjectPaths()`, the same of the
  origins, of the reload and of the preview: an object chosen in the preview is an object of the text); (3) an operation gives
  the **whole new text** and the change is the **diff of the lines** (`lineEdits()`, the same that the formatting
  of the language server now uses): a single `WorkspaceEdit` with the version of the document, a single undo; (4) **no wrong
  changes**: the core refuses with the reason (object that is not there, the root, inside itself, name not valid or already
  used, a handler as a property, a value that is not an expression, a missing `}` around it, a change that cuts or
  copies the text of a syntax error; one that replaces it whole is done), and the language server **compiles the new
  text** and refuses the operation that adds an error, with the error and the line (an `id` still used, a property that the
  class does not have, a child that the parent does not take). **Operations**: `insert` (a class with the `import` it needs,
  written after the others, or a copied text with the `id`s already present renamed), `remove` (with the comments above and the one
  at the end of the line), `move`, `setProperty` (also towards another object: its `id` made if missing, `parent`/`self`),
  `removeProperty`, `setId` (given, made from the class, or renamed with every use), `wrap`, `unwrap`, `duplicate` (the `id`s
  of the copy renamed). The new text goes where the canonical order of the `.ikui` files puts it (U17), with a blank line between the
  groups; written by `formatMembers()` at the column of the place; an object on one line or a block without braces of `for`/`if`
  is laid out again (the block takes the braces). Inside: a `Rewrite` of replacements that do not overlap (a
  new layout absorbs those inside it) and a mark that follows the object made through the formatter (by the
  number of its token), to tell the editor which one to select. **Requests** (`experimental.ikuiDesigner` in the
  capabilities): `ikui/designer/model` (components, objects, values with `literal`, handlers, children, `inside` for `for`/`if`),
  `properties` (the writable properties, also of the groups like `anchors.fill`, with type, documentation, metadata and written
  value; the handlers), `palette` (the items of the module of the components, the components of the file, of the modules and of the imported
  libraries, and those of the compiled libraries of the search path not yet imported, with the `import`; category and
  icon from `#[ui::palette]`), `apply`. **In the language**: the semantic model has the attributes of the modules of the
  declarations (`SymbolInfo::attributes`, also of the compiled libraries: the compiler keeps them under the tokens that it makes for
  their names), `SymbolInfo::palette` and `Member::metadata` (the `PropertyMetadata` of the host, or `#[ui::metadata(...)]` of a
  property of a component); `NativeComponents::metadata`/`palette` name those two attributes of the module (also in the
  JSON of the declarations), the module `ui` gives them, that of the tests too (with the metadata of `width` and `color`). **Tests**:
  `tests/designer/objects` and `properties` (58 operations, 10 refused; the diff of the lines, the object to select and
  the objects after; every result compiles without new errors), `DesignerTests.SyntaxErrors`, `RandomOperations` (the files of
  `tests/programs/components/run`: never a syntax error, always laid out like the formatter; with
  `IKIZAMA_FUZZ_ALL=1` 2800 operations, 30 s in Debug), the LSP session `components_designer`, and in the GUI
  `gui/tests/designertests.cpp` with the real module and controls (the counter with a `controls::Button` and its import,
  a wrapper, a copy: it compiles, is formatted and runs headless with those items in the text tree; the palette has the
  controls not imported with category and icon; random operations on the examples). Tried also from the terminal with
  `ikizama-lsp --natives ui.json --lib-path <controls>` on `counter.ikui`: 89 entries in the palette, a `controls::Switch`
  inserted with its import (two lines changed), the properties of a `ui::Text` by groups. The path of the frames is not
  touched: benchmark not launched again. **Limits**: the index of a place counts the written children (a `for` is one), not the items
  it makes: for U36 the position of `preview/insertion` is to translate into a place of the text; a value goes to the object (not to a
  state, nor to a `behavior`, nor to the initial value of a `property`); with syntax errors the compiler reports only
  those, so a semantic error made by an operation there is not seen; `unwrap` loses the values and the comments of the
  wrapper itself; the name made for an `id` is the name of the class (`text`, `text2`). **For U36**: the requests are the
  property panel (metadata and values), the palette (with `import`), the view Structure (`model`), and every action is
  an `apply` that answers with the `WorkspaceEdit` and the path to select; during a dragging the fast path of U31
  (`patch()`) changes the literals without recompiling, at the release a single `apply`. Baseline: besides the three image tests already
  broken, `PreviewTests.TheTextsThatWaitGiveOneReload` fails at times (already before the task; after, 4 times out of 6 on its own): it is a
  race of the test, the thread of the VM can take the first text before the second arrives and then the `patched` are two
  (the test should keep the thread of the VM busy while it sends the texts). Fixed right after, asked by the user:
  `PreviewRun::hold()`/`release()` keep the thread of the VM in the answer to a request while the test sends the texts
  (which so really wait); 20 runs out of 20 and 40 out of 40 with eight copies in parallel.
- 22/12/2026 (U36, done): the visual editor in VS Code ([gui/docs/guide.md](../gui/docs/guide.md), "The visual editor";
  [gui/docs/designer.md](../gui/docs/designer.md), "The editor in VS Code"). **Decisions of the user** (22/12/2026): (1) the
  canvas is the **native window** of the preview of U32 in design mode, next to VS Code (true rendering, no delay; it does not
  work with remote VS Code, and from VS Code one does not drag into the window); (2) **Structure and Palette as tree views,
  Properties as a webview**, in the container **Ikizama Designer** of the activity bar. **The preview** (C++,
  `PreviewLogic`): the selection is a list (Ctrl or Shift + click adds or removes one; `preview/selected` also has
  `objects`; `preview/select` also takes `paths`, from the Structure); a dragging (`Drag`: beyond 3 units) of an
  object of a layout shows the bar of the insertion and at the release says `preview/dropped` (the place in the text, below);
  an item with **free geometry** (the parent does not position the children, no anchor, not the component) is moved and
  resized with the 8 handles of the selected one, snapped to the edges and to the centres of the siblings and of the parent within 6
  units, otherwise to a grid of 8 (`preview/design` `grid`), with the red guides in the overlay, and at the release it says
  `preview/geometry` (only the changed values); with Alt it goes into another place like an object of a layout; the arrows move
  it by 1 (Shift: the grid). During the dragging the item moves by itself (`setX`): faster than the fast path
  of U31, and the text changes once at the release. `preview/place` arms the palette (the bar follows the pointer, a click →
  `preview/placed`, Esc → `class` null); the keys of an editor (`standardShortcuts()`: undo, redo, copy, cut,
  paste, delete; Ctrl+D, Enter, F2) → `preview/command`. **The place in the text**: `insertionAt()` chooses the container
  (the `#[container]` of a control, found from the parent of the items made by the objects written inside, `containerOf()`;
  an object in a layout → the layout around it, before or after it; otherwise the object itself, at a point) and translates
  the index of the items into that of the written children (`writtenIndex()`, a `for` is one), with the `values` of a point (`x`, `y`
  on the grid) or of a cell (`layout.row`, `layout.column`). For the tests and the recorded sessions `preview/pointer` and
  `preview/key` (the input goes through `takeInput()` like that of the window) and `preview/resize`. **The core** (U35):
  `setProperty` with `values` (several values in one change, the new ones written together after the values) and the new operation
  `addHandler` (`onOpened(times) { }` with the parameters of the signal; none for a method of the host); the language server
  writes the numbers of `values` as the type of the property (`56.0`, `2`), and `properties` gives `choices` (the values of an
  enum), `suggestions` (the properties of the same type of the constants exported by the imported libraries: the theme,
  `controls::theme.accent`; a generic choice, without naming `controls`) and the `parameters` of the handlers. **The extension**
  (`designer.js`, new, also in `make-vsix.cmake`): **Ikizama: Open in the Visual Editor** (button of the title of the
  `.ikui` files, menu of the Explorer) starts the preview with `--design` (or brings it into design); the selection is shared by canvas,
  Structure and cursor (the innermost object); every action is an `apply` whose change goes to the editor of the document with
  `editor.edit()` and the `undoStop`s of a single change: an action of several operations (moving, then `x`/`y` of the point) is a
  single undo; then `preview.flush()` sends the text at once and the named object is selected again. Palette: a click
  arms the canvas, dragged onto the Structure it inserts, "Insert into the Selection" inside or after; Structure: dragging an
  object onto another moves it inside, menu with cut/copy/paste (`.ikui` text), duplicate, wrap (the classes of the
  layouts first, with the `import`), remove the wrapper, id, delete, keys when the view has the focus; Properties: by groups,
  filter, number with the limits, box, text, enum, colour (picker + text; `ui::color("#…")` recognized even if it is not
  a literal) with the names of the theme, files (dialog, relative path), an expression shown as code with the jump to the
  text, the handlers ("Add" writes the handler and puts the cursor inside); title of the Structure: undo, redo, appearance,
  size of the window. **Tests**: `PreviewTests` (4 new: multiple selection and keys; moving, snapping,
  resizing, arrows, and an item with anchors that does not move; the places of a layout also among the rows of a `for`, Alt,
  a point of a free parent; the palette, Esc, `preview/resize`), `tests/designer/handlers` (13 operations, 5
  refused), `DesignerTests.ReadOperation`, the LSP session `components_designer` (two requests),
  `DesignerTests.ThePanelOfThePropertiesHasTheChoices` (GUI: enums, theme, parameters), e2e `gui_e2e_preview_design_session`
  (recorded session of the protocol), e2e of the extension: the run `gui` has `designer` (it opens, Structure, selection from the
  Structure and from the canvas, free move and undo, the palette with a click on the canvas, a dragging in the column,
  a property from the panel and the tree of the canvas that follows it, a handler, deleting and undoing, a change by hand), it passes
  locally (VS Code 1.151, headless); `IKIZAMA_TEST_SUITES=gui` in `test/run.js` launches a single run. Seen with lavapipe
  (`--preview --stdio --headless --design --screenshot`): the handles, the guide of a snap, the bar of the insertion
  of the palette. Complete suite: it passes, except the three image tests already broken (`ItemRenderTests.Texts`,
  `TextRendererTests.Transforms`, `ImageRendererTests.Layers`). The path of the frames is not touched (the logic
  of the preview): benchmark not launched again. **Limits**: from the palette one does not drag into the native window (click to
  place, or drag onto the Structure); a container control still empty has no visible container
  (`containerOf()` finds it from the children): the first object goes there from the Structure or with "Insert into the Selection"; one
  object is dragged at a time (the one under the pointer); the handles only with one selected object with free
  geometry; an action of several operations one of which is refused leaves the previous ones applied (the undo removes them); a
  real window not verified locally (headless yes; the windows and the real clicks with the extension installed
  by the user); Windows and macOS not verified (CI after the push; on macOS the keys use Cmd through
  `standardShortcuts()`).
- 22/12/2026 (U36, later, **decision of the user**): having tried the editor, the editing in the window of the preview
  (dragging, handles, snaps and guides, placing from the palette with a click, the keys as commands) is cumbersome and is not
  needed; what is useful instead is **Ikizama Designer** in VS Code (Structure, Palette, Properties). So the editing was removed from the
  window: the preview in design **shows** the component and **selects** (click, Esc for the parent, the selection
  shared with the Structure and the cursor), as in U32. Removed from `PreviewLogic` `Drag`, the handles, `snapped()`, the
  guides, the grid (`preview/design` `grid`), `preview/place`, the Ctrl+click, and the notifications `preview/dropped`,
  `geometry`, `placed`, `command`; what stays is `preview/select` with `paths`, `preview/insertion` with the `place` in the text and the
  `values` (`containerOf()`, `writtenIndex()`: useful to a future editor), `preview/resize` (the size of the window
  from the title of the Structure), `preview/pointer` and `preview/key` (for the tests). In the extension the Palette inserts with
  **+** (inside the selected object, or after) or dragged onto the Structure; removed `ikizama.designer.place` and the handlers
  of the notifications. The core stays as it was (`setProperty` with `values`, `addHandler`). Tests: `PreviewTests` (the three tests of the
  dragging, of the handles and of the palette on the canvas replaced by `TheCanvasOfTheVisualEditor`: selection,
  `paths`, Esc, the places in the text, `resize`, no notification of a change), `gui_e2e_preview_design_session` (click, `paths`,
  Esc, `resize`), e2e of the extension `designer` (the palette in the selection, a move like a drop onto the
  Structure and its undo in place of the draggings on the canvas). Documentation updated (guide, tools, designer,
  README and CHANGELOG of the extension, CLAUDE.md).
- 22/12/2026 (U30, done): the applications in C++ with the interface in Ikizama ([gui/docs/embedding.md](../gui/docs/embedding.md)).
  **Decisions of the user** (at the start of the task): (1) **a facade with the real types**: `gui/include/ikizama/gui.h` has the
  new parts (`App`, `ItemType<T>`, `HostModel`, `GpuItem`) and includes the headers of the implementation, installed as they are
  in `include/ikizama/gui` (as `embed.h` exposes `core::common`): a C++ item derives from `ikizama::gui::Item` and draws on the
  real `RenderList`, no promise of stability before the 1.0 (U34); (2) **SDL_GPU into a texture**: a new image
  content (`GpuSurface`, `ImageContent::Kind::Surface`) whose `GpuPainter` draws on the render thread with the
  command buffer of the frame, then the texture is an image like the others (clip, corners, opacity, layers); (3) **a CTest that
  installs** and builds the example against the package. **Done**: `App` (`gui/src/embedding/app.h`: the program and the
  options of `ikizama-gui`, `Natives` + `ScriptLogic` + `GuiLibraryLoader`; `run()` with `SDL_EnterAppMainCallbacks`, or
  `start()`/`iterate()`/`handleEvent()`/`shutdown()` from the callbacks of the application; `post()` towards the thread of the VM
  (`Application::postCall()`), in a queue before the start; the hot reload with `AppOptions::watch`); `Natives`
  (`module/natives.h`: the registry with the standard library and `UiModule`, shared with `ScriptOptions::natives`);
  `ItemType<T>` (`itemtype.h`, on top of `module::ItemClass`: properties `real`/`whole`/`flag`/`text`/`color`/`choice`/
  `property` with the key of the graph and the metadata, `signal()` with bools, numbers and strings, `method()`, the constructor with the
  named arguments and the children; base `Item`, `Rectangle`, `MouseArea` or `Flickable`: `Classes::itemClass`/`rectangleClass`;
  the `typeName()` in `Classes::itemClasses`); `HostModel` (`hostmodel.h`: a `ui::Model<T>` whose elements the application makes
  at the first request, held as `TracedValue` until a change says that they are others; `inserted`/`removed`/
  `moved`/`updated`/`reset`); `GpuSurface`/`GpuItem` (the batcher gives every surface of the frame a texture of its
  size on the screen, `PreparedFrame::surfaces`; `Renderer::paintSurfaces()` makes it transparent when it is new or changes
  size, calls the painter when the surface has been invalidated, frees it after 60 frames without use with `release()`
  on the render thread); installation (`gui/cmake/Install.cmake`, export `ikizamaGuiTargets`: `ikizama::gui` = the controls
  + `gui-library`; the language also installs `driver`, `dap` and `testing`; `ikizamaConfig.cmake` looks for the dependencies of the
  component `gui` and gives `IKIZAMA_GUI_NATIVES_FILE`, `IKIZAMA_LIBRARY_DIR`); `ikizama_gui_natives()`
  (`gui/cmake/IkizamaGuiNatives.cmake`: the function of the application takes `gui::Natives&`, the file also has `ui`,
  so it is enough for the tools in whatever order they are read). **Rule discovered while writing the tests**: a C++ write
  with `assignProperty()` breaks the binding (like one of the program); a value given by the user (a press, a
  dragging) must only say `propertyChanged()` and then emit the signal, so the binding given by the program stays
  (like `#[input]` of the controls): written in the documentation and done by the items of the tests and of the example. **Example**
  `gui/examples/embedding` (`gui-embedding-example`: `meters::Gauge`, a dial drawn with the paths and chosen with the mouse;
  `meters::Spectrum`, bars drawn with SDL_GPU, uploaded with a copy pass; `meters::readings()`, a C++ model of
  `meters::Reading` filled by a thread of the application with `post()`; the interface `dashboard.ikui` with the controls),
  looked at in a capture with lavapipe. **Tests**: `embeddingtests.cpp` (a C++ item in a program: properties, bindings,
  signal, method, the click; in a component: static bindings, handlers, the binding that stays after a click; a model of
  100,000 elements in a `ListView`, it makes fewer than 100 of them, a change from C++ with the GC in stress `Full`; `App` headless
  with `post()` before the start, a compile error with the code 1; the declarations of the module read after those
  of `ui` and a component compiled only with those; `SurfaceRenderTests` on GPU: size in pixels, a single painting
  until it changes, `requestRender()`, new texture at the resizing, `release()` after 60 frames), e2e
  `gui_e2e_example_embedding` (the headless tree), `_compile` + `_ikb` (the interface compiled by `ikizamac` with
  only `meters.natives.json`, then run from the `.ikb` by the application), `gui_e2e_embedding_package`
  (`gui/tests/e2e/package.cmake`: `cmake --install` in a folder of its own, the example configured as a project of its own with
  `find_package(ikizama COMPONENTS gui)` and the vcpkg toolchain of the build with `VCPKG_MANIFEST_MODE=OFF`, built and
  run; 19 s in Debug). GUI suite (80) and that of the language (140) pass with lavapipe. **Benchmark** (Release, Iris Xe,
  `--offscreen`, alternating the build of before and the new one): `boxes` main 3.05–3.08 ms against 3.07–3.11, `texts`
  3.25–3.40 against 3.31–3.36, `scroll` 6.61–6.66 against 6.63–6.65, `list` 0.13–0.14 equal, `images` 2.15–2.16 against
  2.20–2.21; no new allocation per frame. **Found, pre-existing**: `IKIZAMA_GC_STRESS` is read neither by
  `ikizama-gui` nor by the embedding API (only by the runner of the tests of the language), so `gui_app_tests_gcstress` is
  equal to `gui_app_tests`. **Limits**: the tools that run a program by themselves (`ikizama-gui test`, `drive`,
  `mcp`, the preview) have only `ui` and the controls: a program that imports the modules of an application runs only
  in the application; the objects of the trees that are not items (animations, `NativeComponents::objects`) are not
  written in C++ yet; the ICU warning ("Missing fixup handler for io->in") of `find_dependency(ICU ...)` of the
  package of the language stays; Windows (multi-configuration generator, `.exe`) and macOS not verified locally (CI
  after the push). **For U33**: `App` is the base of a standalone executable with the program inside (`AppOptions::source` or
  a `.ikb`). **For U29**: the C++ example is one of the example applications.
- 23/12/2026 (U26, done): drag & drop and rich clipboard ([gui/docs/dragdrop.md](../gui/docs/dragdrop.md)). **Decisions
  of the user** (at the start of the task): (1) the dragging **towards the other applications only on Linux** (X11 and Wayland);
  Windows and macOS after the GUI 1.0 (noted in the open questions); inside the application and from the others towards
  the application everywhere; (2) an **object `ui::Drag`** in the tree (like `ui::Action`), written in the item that is dragged;
  (3) the image is a **copy of the item**, also between the windows (in a window of its own when the system gives it, otherwise
  in the window under the pointer); (4) the **reordering integrated in the views** (`reorderable`). **Data**: `ui::MimeData`
  (immutable value: text, HTML, files and links as `text/uri-list`, PNG, formats of one's own with `with()`/`withText()`; every name
  of the text of the systems is the text), in C++ `items/mimedata.h` without SDL. **Clipboard**: `ui::clipboard()` (and `primary: true`),
  `formats`/`hasText`/`has()` followed by the bindings also when another application changes them (`SDL_EVENT_CLIPBOARD_UPDATE`
  → `events::ClipboardChanged`, `ClipboardState` in the `SceneHost`), `setText`/`setData`/`clear`, asynchronous reading `read()`/
  `readText()` (at once in memory, in the tests and headless); the main thread offers the data with `SDL_SetClipboardData` (the text
  with all its names) and reads them by format; the texts of U22 go through the same data. **Drops from the other applications**:
  `SDL_EVENT_DROP_*` become a `DropInput` of the window (plain data), files and text wait in the host
  (`offerDropData()`/`takeDropData()`); SDL does not say the formats before the release, so before it `e.has()` answers yes for text
  and files and a `DropArea` of files refuses a text only at the release; always copies. **Core** (`items/dragdrop.h`):
  `DragInfo`, `DragEvent` (the decision shared with the event of the script), `Item::acceptsDrops()` and
  `dragEnter`/`dragMove`/`dragLeave`/`dragDrop`; `InputRouter::dragOver()` gives the dragging to the topmost item that
  takes it (refused, to the one under it). `ui::DropArea` (`keys`, `acceptedActions`, `active`; `containsDrag`, `dragX`/`dragY`,
  `dragAction`; `onEntered`/`onMoved`/`onExited`/`onDropped`), `ui::DragEvent` (`data`, `formats`, `source`, `action`,
  `accept()`, `ignore()`), `ui::DropAction`. **Draggings of the application** (`items/drag.h`): `Drag` and `DragSession`
  (one per application, in the host: it follows the pointer of the window it starts from, Escape cancels, the modifiers choose
  the action: Ctrl copies, Shift moves, both link; on macOS Option and Option+Command); a `MouseArea` starts the `Drag`
  written in it or in its parent beyond the threshold (and a Flickable around it no longer takes the press from it); the **typed
  data** are the source: `e.source is Card` narrows the item to the class of the program (nothing new in the language).
  The image is a `DragImageItem` whose node shows the node of the item (**`NodeMirror`** in `render/scenegraph.h`: paint and
  children of a node, also of the scene graph of another window, `SceneGraph::GraphLookup` given by the `Application` to every
  `Window`), in a passive window of its own (`SceneHost::openDragWindow()`, like the tooltips of U24) or in the overlay of the window
  under the pointer; between the windows where the system says where they are (`SceneHost::screenPosition()`: not on Wayland nor
  headless). During a dragging no hover (`InputRouter::dragStarted()`): a row that scrolled under the point of the
  press stayed highlighted, seen in the images. **Views** (`ItemView`): `reorderable`, `dropKeys`, `dropIndex`,
  `draggedIndex`; the dragging of a row starts from the press filtered by the row (`filterChildPointerEvent()`), its
  source is what the row contains (`e.source is TaskRow`), the format `application/x-ikizama-row`; the other rows make
  room with an animation (`ViewRow::m_shift`, folded into the change of the model at the release, so they do not jump); in the
  same view a row **takes the place** of the one under the pointer (above if it goes up, below if it goes down), from another
  view the half of the row counts; at the release `ItemModel::moveElement()` (`ui::ListModel` does it), then `onReordered(from,
  to)`; `onDropped(e, index)`, `onDragFinished(index, action)` (after a `Move` the starting view removes the element); in a
  grid a mark in place of the space. **Text field** (postponed by U22): the selection is dragged (it moves, with Ctrl
  it copies; a press in the selection that does not move puts the cursor there), the field takes the dragged texts, also from
  outside, with a cursor where they would go; `readOnly` gives only copies, a password is not dragged. **Towards the other
  applications** (`platform/dragout.h`, only Linux): when the pointer leaves all the windows and the data have a format
  for the others (not `application/x-...`), `commands::StartDrag` → the main thread → `events::SystemDragFinished`; X11 with
  the XDND protocol through the event hook of SDL (selection `XdndSelection`, grab of the pointer and of the keyboard,
  `XdndEnter`/`Position`/`Drop`, answer to the requests of the data); Wayland with a `wl_data_source` and `start_drag` on the seat,
  the serial of the press read by a `wl_pointer` of ours (prepared at the opening of the first window) and a queue served
  by a **thread of ours**: SDL reads the data of a drop on the main thread waiting up to 5 s, and when the drop is on one of
  our windows the answer must come from elsewhere; libX11 and libwayland-client loaded with `dlopen` as SDL does (the
  macros before the headers make the functions and the interfaces pointers: no new link dependency). Brought back onto one of
  our windows it is again a dragging of the application (`DragSession::isSystem()`, `InputRouter::dispatchDrop()`).
  **DU14**: `ui::test::drop(target, data, at)` (returns the action), `ui::test::hover(..., modifiers: "Ctrl")` (beyond the
  plan: a dragging that copies in the tests), `drive` `drop <selector> --file ... --text ...` (also in `--to-test`) and the
  MCP tool `drop`; in the tree `dragged`, `dragged-over`, `dropAction=`, `dragging=`, `dropAt=`. **Example**
  `gui/examples/dragdrop.ikui` (two lists of tasks, the files, copy and paste). **Tests**: `dragdroptests.cpp` (data, clipboard
  in memory, external drops, refusals and choices of the handlers, `MouseArea` + `Drag` with actions, Escape, image, two windows, a
  window that closes during the dragging, rows reordered and dragged out, `NodeMirror` between two graphs,
  modifiers), `gui/tests/apps/dragdrop.iki` (images during the dragging, looked at), e2e `gui_e2e_example_dragdrop`
  (`dragdrop.drive`), the block of `dragdrop.md` in `GuideTests`. **Changed**: in `TextEditTests.SelectsWithTheMouse` a
  press in the selection now drags it (as in every editor): the test first removes the selection. GUI suite (81) and that of the
  language (156) pass with lavapipe; Clang with ASan/UBSan clean on the tests of the task and on the tests of the apps; tried with
  a real window on Wayland and X11 the clean opening and closing.
  **Benchmark** (Release, Iris Xe, `--offscreen`, two rounds, against the numbers of U30): main thread `boxes` 3.16 ms
  (3.05–3.08), `texts` 3.26–3.30 (3.25–3.40), `scroll` 6.59–6.61 (6.61–6.66), `list` 0.15–0.20 (0.13–0.14), `images`
  2.25–2.27 (2.15–2.16): within the swings of the machine, the check of one more mirror node per node is little; the
  allocations per frame are those already written in `performance.md` (the text that changes, the new rows of `list`).
  **Not verified**: the real dragging towards the file manager or an editor (X11 and Wayland: a person is needed), the window
  of the image between two real windows, Windows and macOS (only compiled by the CI after the push). **Limits**: from the other
  applications only files and texts, always copies; on Wayland no image towards the outside and no internal dragging between
  two windows; a view does not scroll by itself at the edge; `--record` does not record the external drops. **For U28**: roles and states of the
  dragging are already in the text tree. **For U29**: the text editor takes the dragged files (a `DropArea`
  on the window); the gallery can have a page with the example. **For the rule of the blank lines** (asked by the user
  during U26): the code written before the request follows the dense style; the script of the commit after U26 fixes it.
- 23/12/2026 (U27, done): icon in the tray, notifications of the system, badge and progress
  ([gui/docs/desktop.md](../gui/docs/desktop.md)). **Decisions of the user** (the open question): notifications on all
  three platforms outside of a standalone executable, macOS only in a bundle (`ui::Notification::supported()` false outside,
  no error: the notification closes at once); badge and progress done (step 3 was optional). **SDL 3.4** has the tray
  (icon, tooltip, native menu; a click on the icon always opens the menu: no other click, so no `onClicked` on the
  tray) and the progress in the bar (`SDL_SetWindowProgressState`/`Value`; on Linux it is the Unity signal, the same as our
  badge), not the notifications nor the badge. **The model**: plain data in `window/desktop.h` (`TrayData` with the menu as the
  `SystemMenuEntry` of U25, ids of the tray), held by the thread of the VM and sent to the main thread only outside of
  headless (which is the test profile of DU14: no separate fakes, the tests read `VmThread::trays()`/`notifications()`).
  `ui::TrayIcon` is an object of the trees (`NativeComponents::objects`): a `ui::Menu` written in it is its menu
  (`addTrayMenu()` in `$add`), read by an **effect of the graph** that repeats when what it read changes (the entries, their
  texts and states: the menu is not in a scene, no frame would look at it); the entries are chosen by ids of the tray (the items
  outside of a scene have no `reference()`). An application with a tray **does not end with the last window**; without
  windows it ends when the last tray goes. `ui::Notification`: exactly one handler per `show()` (`onClicked`,
  `onAction(button)`, `onClosed`), `close()` without handlers, U0018 when the system refuses it; `show()` reads its
  properties through the graph (a waiting binding, `body: $"{done} so far"` right after `done += 1`, is evaluated first:
  seen in the test of desktop.md). **Changed on the way**: the properties of the window are called `taskbarProgress` and
  `taskbarProgressState`, not `progress`: an `id: progress` in a window (`coffee.ikui`) became E0235. **Platforms**
  (`platform/desktop.h`): Linux libdbus with `dlopen` like SDL (types of the ABI of ours, no header), a private connection
  on a thread of ours that reads `ActionInvoked`/`NotificationClosed` only while there are open notifications (otherwise
  it sleeps), the badge `com.canonical.Unity.LauncherEntry` (`count`) on the same connection kept open (the docks forget
  the count when it closes); Windows `desktopwindows.cpp` with C++/WinRT of the SDK (`windowsapp.lib`), the AUMID from the
  metadata of SDL or `Ikizama.Gui.<name>`, registered in `HKCU\Software\Classes\AppUserModelId` with `DisplayName`, the badge an
  overlay drawn by us (red disc, 3×5 digits) for every window with `ITaskbarList3`; macOS UserNotifications with the
  runtime of Objective-C and the blocks of Clang, a delegate made at run time, a category per notification with the buttons,
  the icon copied into a temporary file (the system moves the attachments), the badge `dockTile.badgeLabel`. The name
  of the application is that of the metadata of SDL: `ikizama-gui` puts the name of the program. **DU14**: `ui::test::tray()`,
  `chooseInTray(entry, toolTip:)` (by text or path `More > Settings`, the errors list the menu), `notifications()`,
  `clickNotification(title, action:)`, `dismissNotification()`, `badge()`; `drive`/MCP `tray` (with the badge),
  `tray-choose`, `notifications`, `notification-click`, `notification-dismiss` (also `--to-test`), `windows` with
  `progress=40%`. **Example** `gui/examples/reminder.ikui`, test `gui/tests/apps/reminder.iki`; `desktoptests.cpp`, the blocks
  of `desktop.md` in `GuideTests`, the commands in `drivetests.cpp`. **Verified by hand** on this machine (GNOME, Wayland):
  with `dbus-monitor` the call `Notify` (button and body with the escape), `CloseNotification`, the signal of the badge; a
  `NotificationClosed` emitted with `gdbus emit` arrives at the program (D-Bus thread → main → VM, `onClosed`); the icon
  of the tray appears through appindicator (which prints a deprecation warning of its own). GUI suite (81) and that of the language (140)
  pass with lavapipe. **Performance**: the path of the frames gains an atomic read in `iterate()` (the answers of the
  notifications), no benchmark necessary. **Not verified**: Windows and macOS (only compiled by the CI after the push:
  C++/WinRT with `/std:c++20` is the point most at risk), the real click on a notification and on its buttons (a person is needed),
  KDE. **Limits**: on Windows a click on a notification after the end of the application does not restart it (a COM
  activator would be needed); the menu of the tray does not show the shortcuts (SDL does not have them); an embedded icon is painted white or black according to
  the theme of the system, not that of the bar. **For U33**: the bundle of macOS must have a `CFBundleIdentifier` for the
  notifications to work; on Windows the identifier of the metadata of SDL becomes the AUMID. **For U28**: the tray and the
  notifications are of the system, already accessible.
- 23/12/2026 (after U27, request of the user): **the queue of the events towards the VM had several producers**. `EventQueue` (U02) has
  one producer, but `VmThread::postCall()` (the thread that reads the messages of the preview, U32; `Application::postCall()`
  from any thread, U30), the answers of the file dialogs (the threads of SDL, U24) and the end of a dragging towards the
  other applications (the thread of Wayland, U26) pushed into the ring together with the main thread: with ThreadSanitizer the
  race on `tryPushRing()`/`tryPopRing()` is seen at once. Now the other threads use `EventQueue::pushShared()` (a list
  under a mutex of its own, taken by the consumer before the ring, the events of every thread in order) and `VmThread::post()`
  chooses by thread: the one that made the `VmThread` (the main one) stays without locks. Tests `EventQueueTests.OtherThreadsPushToo`
  and `WaitWakesUpForAnotherThread`; the same scenario with ThreadSanitizer (clang, outside of the build) is clean, the one of before
  gave the race.
- 23/12/2026 (U28, done): accessibility ([gui/docs/accessibility.md](../gui/docs/accessibility.md)). **Decisions of the user**
  (at the start of the task): AccessKit enters as the **precompiled static library of the release, downloaded by CMake**
  (`gui/cmake/AccessKit.cmake`: 0.24.0, URL and SHA256 fixed, `SOURCE_SUBDIR` empty because its CMakeLists would compile with
  cargo; imported target `ikizama::accesskit`, installed with the package and redefined by `ikizamaGuiAccessKit.cmake`; option
  `IKIZAMA_GUI_ACCESSKIT`, off where the release does not have the library: Linux ARM, MinGW); the **text tree of `drive` and of the
  MCP server becomes the accessibility tree** (also the changes after every command; `tree --items` gives that of the items),
  while the tests (`ui::test::tree()`, `snapshotTree()`) and `--dump-tree` keep the tree of the items. **Model**
  (`items/accessibility.h`): roles (`AccessibleRole`, the names of ARIA in the tree, `ui::Role`), states as bits, actions,
  `AccessibleInfo` = what the item says of itself (`Item::accessible()`: `Text` label, `TextEdit` textbox, rows of the views
  listitem/treeitem/row with place and level, menus, `PopupContent` the role of its popup) + what the program writes
  (`accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleState`/`accessibleValue` of U21,
  `accessibleMinimum`/`Maximum`) + the name from the texts inside for the roles that take it from the content. The tree has only the
  items that are something; the children of a button, a box, a tab, a slider are parts (ARIA, "children
  presentational"); the labels of a row already in its name are not nodes; the focus goes to the node around the item (the field
  inside a spin box) and, for a bar of tabs or a list, to the chosen tab or to the current row; the children of a
  view in reading order (the titles of the sections are made after the rows). **A single source** for screen readers,
  `drive`/MCP, tests (`ui::test::accessibilityTree()`, `snapshotAccessibility()`, `act()`) and selectors (`button "Save"` finds
  the role, the text is also the accessible name). **Actions** done as the user would do them
  (`VmThread::performAccessibleAction()`: the click of the `MouseArea`, the keys Up/Down/Right/Left/Esc/Menu with the focus,
  `TextEdit::accessibleAction()` for the value), also from `drive` (`act`). **Controls** (`gui/lib`): `Control` is a
  `Button`, each gives its role, the text field is the `TextEdit` inside, named by the `TextField` (`accessibleName`, otherwise
  the placeholder), the `GroupBox` named by the title, the `Label`s of title are headings, the chosen tab is `selected` (no
  longer `checked`). **Screen readers**: `platform/accessibility.cpp`, the only one that knows AccessKit; an `AccessibilityBridge`
  per window made before showing it (Windows subclasses the window); no work until a reader arrives:
  the activation asks the thread of the VM for the tree (`setAccessibilityActive()`), then every frame sends the changed nodes
  (`WindowContent::accessibility`, merged by `follow()`); the bridge keeps a copy for a reader that returns; the actions (from the
  thread of AccessKit on Linux) go with `postCall()`. Not with the drivers of the tests nor headless (`IKIZAMA_GUI_ACCESSIBILITY=1`
  forces it, `=0` removes it). **System** (`platform/preferences.h`): high contrast (Windows `SPI_GETHIGHCONTRAST`, macOS
  `accessibilityDisplayShouldIncreaseContrast`, Linux the portal `org.freedesktop.appearance contrast` or `high-contrast` of
  GNOME), scale of the text (Windows `UISettings.TextScaleFactor`, Linux `text-scaling-factor`; macOS has none) and, closing the
  "not yet" of U15, the reduced motion on Linux (`enable-animations`): the portal with the libdbus of U27 moved into
  `platform/dbus.h`. `ui::appearance().highContrast` now follows the system until it is written (`ContrastPreference`,
  `--appearance system-contrast`), `textScale` new (`text-scale=1.5`): the theme multiplies the sizes of the texts,
  `controlHeight` and `indicatorSize`. **Checks of the layout**: `unnamed`, `contrast` (it paints the items in order,
  `Scene::paintItem()`, and composes the fills under the centre of the text on the background of the window; it skips the colours that are
  animated, the images and the gradients, the disabled controls like WCAG) and `taborder`. **Keyboard**: reviewed with `drive` on
  all the pages of the gallery (Tab, arrows, Home/End of the bar, views, spin box, sliders, combo box, menus); no gap
  found beyond those already of the controls. **Found** by the new checks: contrasts under 4.5:1 in the theme (`accentText` on the
  dark background of "paper", `textMuted` on the selection, the text of a highlighted `ToolButton` in the dark: now
  `readableOn(..., selection, ...)`), in the examples (`board`, `stopwatch` with colours of their own, `library` on the covers,
  `counter.iki` white on `#6366f1` when the mouse is over it); controls without a name in the gallery and in the examples (sliders, spin
  boxes, fields, combo boxes, buttons with only an icon: now named); the `MouseArea`s of `counter.iki`/`counter.ikui` and of the first
  example of the guide without a role. **Manual verification**: on Linux through AT-SPI with the Python bindings (`gi.repository.Atspi`,
  the same interface that Orca reads), with the window on the driver `offscreen` and `IsEnabled` of the a11y bus on only for the
  trial: roles, names, states, values and ranges of `coffee.ikui` and of the gallery, the actions `click` and `grab_focus` of the client
  (box checked, focus moved). Orca not launched (it speaks and takes the keyboard of the session); Narrator and VoiceOver not
  verified locally (Windows and macOS only compiled by the CI after the push). **Measurements** (Release GCC, Iris Xe, `ikizama-gui-bench --offscreen`): as
  before (`list` 1.34 ms, `tree` 1.13, `scroll` 12.08: within the noise of the bench); without a screen reader the frame looks at
  only a null pointer; the gallery starts in 158 ms. **Limits**: the text of
  a field is only its value (no text runs of AccessKit: caret and selection for the reader); no live regions (a
  state said by itself when it changes); a label does not name the field next to it (`labelledBy`); the settings of the system are
  read at the start, they are not followed; a value set by the reader only for the text fields (not the sliders); on Windows and
  macOS the reader does not say when it goes away: once activated the tree is sent until the end; the menus of the bar of macOS
  are of AppKit, already accessible. **For U29**: the gallery is the proof: its pages have the accessibility snapshots in
  `gui/tests/apps/accessibility.snapshots/`; every example app must pass `checkLayout()` with `unnamed`, `contrast` and
  `taborder`. **For U33**: the bundle brings the static library, no file more; the licences of AccessKit are in
  `share/ikizama/licenses/accesskit`. **For U34**: verify Narrator and VoiceOver on the real machines.
- 23/12/2026 (U29, done): the gallery and the reference applications ([gui/docs/guide.md](../gui/docs/guide.md), "Examples").
  **Decisions of the user** (at the start of the task, the three questions left by the previous tasks): (1) **a file chosen
  by the user belongs to the program**: the answer of a `ui::FileDialog` grants by itself the reading of the chosen files (`Open`,
  `OpenMultiple`, `Folder` with what is inside) and the writing of the file of `Save`, and of the files opened with the new
  property `writable` (an editor that saves what it has opened); the files dragged from another application can be read;
  only the answer of the system grants, never a path made by the program nor the data of an internal dragging
  (`VmThread::grantAccess()` → `embed::Vm::setPermissions()`, `SceneHost::grantAccess()` called by the router in the drop from
  outside); (2) **the folder of the data of the application and the remembered windows in U29**: `ui::applicationFolder()`
  (`window/datafolder.h`, `DataFolder`: that of the system with `SDL_GetPrefPath()` for the name of the program under
  `Ikizama/`; `--data-folder <dir>`; headless, in the tests and in `drive` a new temporary
  folder, removed at the end), read and written without `--allow-*`, made only at the first request (new error **U0019** when
  it is not possible); `ui::Window.remember: "main"` keeps position, size and maximization in `windows.json`: the main thread
  tells the VM thread where the window is (`events::WindowPlacement`, only for the remembered windows), the VM thread writes
  when the window closes or the application ends and puts back the size when it tells it to the main thread (before the first
  frame; the position only if it is still on a screen, never on Wayland); a C++ application chooses its name
  (`ApplicationOptions::data`); (3) **styles per range in the text field** and the colours of the syntax in the editor:
  `ui::SpanStyle` (colour, background, weight, italic, underlined, struck through), `ui::TextEdit.mark()`/`unmark()` (the marks belong
  to the text: they move with it, a deleted piece loses them, a text written in the middle does not have them; `TextParagraph::marks`,
  carried by `TextDocument::replace()`), `ui::Syntax` (a small lexer described by data, `text/syntax.h`,
  `SyntaxHighlighter`: words by kind, comments of one line and of several lines, nested or not, strings of one or several lines with the
  prefixes, numbers, attributes, names with a capital letter as types, names before `(` as functions; one line at a time from the
  state of the previous one, coloured when it enters the view, and after a change only up to where the states become equal again,
  `TextEdit::highlightUpTo()`), `find()` with and without case (simple folding of ICU, one letter for one);
  `controls::TextArea` has `syntax` and `fontSize`. **Families of the system by name**: a named family that is not registered
  is looked for among the fonts of the system (first the files that are called like it), and the generic **`monospace`** is the first of the
  monospaced ones of the platform (`platform::monospaceFamilies()`); headless it stays Inter. **The gallery**: two new pages,
  "Drag and drop" (the lists of `dragdrop.ikui`, imported; a parcel to drag onto a box, which the click and the keyboard
  also deliver; the drops from outside) and "Desktop" (the icon of the tray turned on by a switch: with an icon always on the
  gallery would not end with its last window; a notification, the badge, the progress on the icon of the window).
  **The four apps** (DU13): `counter.ikui` (it was there), `todo.ikui` (a `ui::ListModel` of immutable `Task`s with a filter,
  renaming and removal, saved in JSON with `#[derive(json)]` in the folder of the application at every change, window
  remembered), `converter.ikui` (two fields that follow each other through a conversion of units, the field written last
  keeps its text and the other is computed again from it, never from a number already rounded; validator, units in `ComboBox`),
  `editor/editor.ikui` + `syntax.iki` (open and save with the dialogs of the system, dragged files, menu bar, actions and
  shortcuts, toolbar, undo, incremental search that marks the matches and the chosen one more strongly,
  replace one and all, the colours of Ikizama light and dark, line and column, zoom, wrapping, what is not saved asked
  before new, open and close); plus the C++ example of U30. Each with its tests (`gui/tests/apps/{todo,converter,editor}.iki`,
  17 tests, light and dark images looked at before keeping them, `checkLayout()` with all the checks), a `drive` session
  (`gui/tests/e2e/{todo,converter,editor,gallery_desktop}.drive`, e2e `gui_e2e_example_*`) and a start e2e without warnings.
  **Found while writing them and fixed in the task**: (a) **the compiler** (language): a variable of the program assigned by
  a function prevented the narrowing of the types (`is error`) of every variable of the same name in the other modules, because
  the "unstable" names were of the whole program; now they are per module (`Compiler::m_moduleUnstableNames`, found
  by the analysis going up to the scopes of the module; program `tests/programs/modules/narrowing`); (b) **the compiler**: a method
  with the same name as a field gave, after E0201, an internal error in the generation of the code (`emitMethod()`), now it does not
  (`tests/programs/classes/field_and_method_same_name`); (c) **two changes of a `TextArea` in a row** in a handler, with
  an `onEdited` of the program, cancelled each other: the reading of `self.text` of the internal handler evaluated the binding of the text
  left waiting by the change before, which rewrote the old text after the new one and erased the history; now the
  `TextEdit` has the binding of its text evaluated before every change of its own (`Observable::settleProperty()`,
  `ReactiveGraph::settle()`, like `$input` of the properties; `TextAreaTests.ChangesInARowStay`); (d) **`ikizama-gui
  test`, `drive` and `--dap` closed the windows without asking `onCloseRequested`** (only `ScriptLogic` and
  the preview did it: the example of `windows.md` passed because `GuideTests` uses `ScriptLogic`); (e) the Tab
  chain entered the rows that leave a view (transparent to the input while they fade away): now it skips what the
  pointer goes through (`inputTransparent`); (f) `TextDocument::paragraph(i)` looks for the block from the start: going through by
  index cost O(n × blocks) (`forEachParagraph()`, used by the marks, by the syntax and by `setSyntax()`). **Gaps
  noted, not fixed**: the text of a `TextField` arrives at its `TextEdit` at the following update of the bindings,
  so a `selectAll()` right after `text = ...` is lost (in `todo` the text is also written in the `TextEdit`); a
  `CheckBox` without text is 18 wide, under the 24 of the checks; a file given on the command line (`ikizama-gui
  editor.ikui notes.txt`) still asks for `--allow-read`. **Measurements** (Release GCC, Iris Xe): `ikizama-gui-bench` as
  before (`list` 1.24 ms, `tree` 0.97, `scroll` 11.9), no new allocation in the stable frames; the gallery starts in
  235 ms (158 in U28: two pages and the import of `dragdrop.ikui`; the bench swings); `TextEditTests.BenchmarkSyntax` (30
  MB, 200,000 lines): the syntax set in the middle 148 ms (about 1.5 µs per line, once), a character typed with
  the syntax 0.16 ms as without, a comment opened and closed 0.55 ms, a mark on each of the 40 lines in view with the
  frame 3.5 ms (95 before `forEachParagraph()`). **Not verified**: the remembered position with a real window manager
  (the driver `offscreen` of SDL does not move the windows: the test looks at the size and that the position is written), the
  monospaced fonts on Windows and macOS, the real dialogs of the system with the permissions (only the answers of the tests), Windows
  and macOS in general (CI after the push). **For U33**: a bundle has its name and its organization for the folder of the
  data (not `Ikizama/`); the scan of the fonts by name costs the first time (an on-disk cache would serve there too);
  a file opened by the system with the application (double click) should be granted like those of the dialogs.
- 27/12/2026 (plan): added **U37** (request of the user), the profiler of the applications, after T93 and T94 of PLAN.md and before U33.
- 27/12/2026 (U37, done): `ikizama-gui --profile`, `--profile-memory`, `--profile-live` (with the other options of `ikizama`), the command
  `frames` of `drive` and of MCP and the frames in the panel **Ikizama Profile** of VS Code, also live (`gui/docs/tools.md`, "The profile
  of an application").
  - **How**: `module/frames.h` (`FrameRecorder`) receives the times of `FrameProfile` (U06) and keeps, for the frames over 16.67 ms, the parts, the
    causes (handlers, bindings, items created, timers, with the name, the place in the `.ikui`, how many times and for how long) and the call
    tree, taken from the samples of T93 that fell in that frame. Every call of the module into the program goes through a `module::Work`; without a
    profiler it is the test of a pointer. The frames are in the member `frames` of the `.cpuprofile` and in the lines of `--profile-live`.
  - **The work between two waits**: what the thread of the VM does between one wait and the other is counted, events included, and it goes into the
    following frame; if for 50 ms there is no other work the count closes by itself (a slow handler that changes nothing is seen all the same).
    `ui::run` is declared `waits`.
  - **In VS Code**: an application is profiled with the same commands of T93, also from a target of the project; it runs in
    `ikizama-gui` without `--watch`. The chart of the frames is the first of the panel, the slow ones are marked, and a chosen one shows parts, causes and
    calls.
  - **Cost of the profile when on, found by measuring**: every call of the application to the VM took two samples, and with 30,000 bindings
    per frame (`animate`) the time rose by 70% and the file was 40 MB. Now the short calls are added up to an interval of work
    of the program and the time outside of the program is kept apart (`Profiler::enter()`/`leave()`): +30% and 400 KB; `list` +6%, within the
    noise. It holds also for who embeds the language.
  - **Measurements with the profiler off** (Release GCC, medians of alternated runs before and after, time and not cycles because `perf` was not
    available): without GPU `animate` +1.4%, `list` +1.1%, `list-pages` −1.3%, `tree` +2.5%; with the GPU `list` −2.9%, `tree` +1.3%, the
    rest within the noise. Allocations identical, none in the stable frames. After the last change, which touches only
    the code of the profiler when on, only `list` (+1.3%) and `tree` (−0.3%) were measured again, without GPU.
  - **Tests**: with ASan the four `compilertests_semantic_fuzz_*` last 6 minutes each on their own and exceed the limit of 600 s if meanwhile
    something is compiled: they are to launch with nothing else running.
  - **Known limits**: a binding evaluated again while a handler or a timer is running counts in the part of that handler or timer; with
    `--profile-calls` the frames do not have the call tree (there are no samples); a call shorter than the interval appears
    in the causes but can be missing in the tree; no profile with `--dap` and `--preview`.
  - **Not verified**: Windows and macOS (CI after the push); the panel with a real window on the screen (tried headless, with the
    driver `offscreen` of SDL and in the tests of the extension).
- 01/01/2027 (plan): added **U38** (decision of the user), embedded Linux before the GUI 1.0; DU9 is no longer "desktop only".
