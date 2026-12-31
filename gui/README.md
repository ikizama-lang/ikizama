# Ikizama GUI

The widget GUI library of [Ikizama](../ikizama/), at version 0.9 like the language (it can still change before the 1.0): a declarative tree of typed items in the style of
QML, with properties and bindings whose dependencies the compiler knows, components in `.ikui` files, a GPU renderer
on SDL_GPU and its own theme. Desktop only: Windows, Linux (X11 and Wayland), macOS.

The work is organized in the [plan](../docs/GUI-PLAN.md). So far: the skeleton of the project (U01); the
windows, the two threads (the main thread draws, the VM runs on its own thread) and the frame loop on demand, also
headless (U02); the renderer of boxes, gradients, shadows and clips (U03, [docs/rendering.md](docs/rendering.md)); text
in every script, with fonts and their fallbacks, bidi, line breaking and a glyph atlas (U04, [docs/text.md](docs/text.md));
the tree of items with `Rectangle` and `Text`, the scene graph that sends only the changed nodes to the render thread,
and the textual tree of the items for the tests (U07, [docs/items.md](docs/items.md), [docs/testing.md](docs/testing.md));
anchors, the positioners `Row`, `Column`, `Flow` and the layouts `RowLayout`, `ColumnLayout`, `GridLayout`, also right to
left (U08, [docs/layout.md](docs/layout.md)); the input: the pointer, the wheel, the keyboard and the focus, `MouseArea`,
`Flickable` and `ScrollBar` (U09, [docs/input.md](docs/input.md)); the native module `ui`, with which a program written
in Ikizama makes its windows and items, gives them handlers and timers (U10, [docs/module.md](docs/module.md)); the runner
`ikizama-gui`, which runs, debugs (`--dap`) and checks headless the applications and declares the module `ui` to the
other tools, with the guide of the library (U11: [docs/guide.md](docs/guide.md), [docs/reference.md](docs/reference.md),
[docs/tools.md](docs/tools.md)); the tests of the applications, written in Ikizama with `ui::test` and run by
`ikizama-gui test` (U12: [docs/testing.md](docs/testing.md)); an application driven from outside, a command at a time,
by `ikizama-gui drive`, by an assistant through `ikizama-gui mcp`, recorded by `--record`, with the checks of the layout
(U12b); the reactive core in C++: properties, bindings evaluated lazily once per change and without glitches, effects
(U13, [docs/reactive.md](docs/reactive.md)), and the same from Ikizama: `ui::Property`, bindings on the properties of
the items, `ui::Signal` (U14), with the catalog of the errors of the library ([docs/errors.md](docs/errors.md)); the
components in `.ikui` files (U17, U18, [docs/ikui.md](docs/ikui.md)); the library `controls`, written in Ikizama, with
its theme, light and dark (U20), and the controls of every day: buttons, choices, sliders, tabs, panes (U21), fields of
text with the clipboard, undo and the input methods (U22, [docs/textedit.md](docs/textedit.md);
[docs/controls.md](docs/controls.md); `ikizama-gui gui/examples/gallery.ikui` shows them all); images, icons, paths and
layers (U05, [docs/images.md](docs/images.md)); the benchmark `ikizama-gui-bench` and the goals of performance (U06,
[docs/performance.md](docs/performance.md)); lists, grids and tables of any length over typed models (U23), and trees
(U23b, [docs/lists.md](docs/lists.md)); popups that go out of the window, dialogs, drawers, modal windows and the dialogs of the
system (U24, [docs/windows.md](docs/windows.md)); actions with their shortcuts, menus, context menus and the bar of the menus,
the system's on macOS (U25, [docs/menus.md](docs/menus.md)); the hot reload of a window that runs (U31) and the preview of
the components, live or in design mode, in VS Code (U32, [docs/tools.md](docs/tools.md)); the core of the visual editor:
its operations as the smallest changes of the text of a `.ikui` file, answered by the language server (U35,
[docs/designer.md](docs/designer.md)), and the visual editor in VS Code (U36); applications written in C++ with their
interface in Ikizama, their own items, models and surfaces drawn with SDL_GPU, and the CMake package
`find_package(ikizama COMPONENTS gui)` (U30, [docs/embedding.md](docs/embedding.md)); drag and drop, also with the other applications, and the clipboards in several
formats (U26, [docs/dragdrop.md](docs/dragdrop.md)); the icons of the tray with their menus,
the notifications of the system, the badge and the progress on the icon of the application (U27,
[docs/desktop.md](docs/desktop.md)); the accessibility: the tree of what a screen reader is told, given to the screen
readers of the systems through AccessKit (downloaded by CMake), the checks of names, contrast and order of Tab, the high
contrast and the scale of the texts of the system (U28, [docs/accessibility.md](docs/accessibility.md)); the gallery and
four applications of reference, a counter, a list of things to do, a converter and an editor of text with the colors
of a syntax, each with its tests and a session of `drive`; the folder of the data of an application, windows that keep
their places, the files chosen or dropped by the user given to the program (U29, [docs/guide.md](docs/guide.md),
"Examples").

## Build and test

The library is part of the build of the repository with `-DIKIZAMA_BUILD_GUI=ON` (it adds the feature `gui` of the
vcpkg manifest: SDL3, SDL3_image, FreeType, HarfBuzz, lunasvg). On Linux SDL3 needs the headers of X11, Wayland and
the input methods (the packages are listed in the job `gui` of [ci.yml](../.github/workflows/ci.yml)).

```
cmake --preset linux-gcc-debug -DIKIZAMA_BUILD_GUI=ON      # from the root of the repository
cmake --build --preset linux-gcc-debug
ctest --preset linux-gcc-debug -L gui
```

It can also be configured on its own (it adds the language itself): `cmake -S gui -B out/build/gui -G Ninja`.

The runner `ikizama-gui` (in `out/build/<preset>/gui/apps/ikizama-gui/`) runs a program written in Ikizama:
`ikizama-gui examples/stopwatch.ikui` ([docs/guide.md](docs/guide.md), [docs/tools.md](docs/tools.md): `.ikb` files,
`--headless --frames <n> --dump-tree --screenshot <png>`, `--dap`, `--write-natives`). Without a program it shows a demo
of the windows, of the frame loop, of the items, of the renderer and of the text: `ikizama-gui --windows 2 --animate`,
headless `ikizama-gui --headless --frames 10` (`--help` for the options).
At rest it draws nothing and uses no CPU. `ikizama-gui --demo layout` shows a window laid out by anchors and layouts:
resize it to see it laid out again, `--rtl` mirrors it, `--animate` changes it on its own; when the window closes its
textual tree is printed (`--demo layout --headless --frames 1 --size 900x560` prints it at once). `ikizama-gui --demo input`
shows the input: buttons with hover, press and a focus ring by Tab, a card to drag (the wheel turns it), a list that
scrolls with inertia and elastic edges, and P to outline the item under the mouse ([docs/input.md](docs/input.md)).

The GPU tests draw offscreen and compare with the images in `tests/references/` (rewritten with `IKIZAMA_BLESS=1`,
always with `-R` on the tests concerned); without a GPU device they are skipped. The fonts (the embedded Inter in
`assets/fonts/`, the fonts of the tests in `tests/fonts/`) are in Git LFS: `git lfs pull`. The references are drawn with
lavapipe, the software Vulkan of Mesa (`mesa-vulkan-drivers`): the tests use it by themselves where it is installed,
whatever the GPU of the machine (`-DIKIZAMA_GUI_TEST_DRIVER=` at configure gives them the driver of the system).

The shaders (`shaders/`, HLSL) are compiled into `shaders/compiled/`, which is in git; who changes them configures with
`-DIKIZAMA_GUI_SHADER_TOOLS=ON` and builds the target `ikizama-gui-shaders` (Windows and Linux x64 only, see
[docs/rendering.md](docs/rendering.md)).

## Layout

```
gui/
  CMakeLists.txt            the CMake project (also on its own, like ikizama/)
  LICENSES.md               third-party libraries and assets
  include/ikizama/gui.h      the public C++ API (U30)
  src/                      the library ikizama::gui (namespace ikizama::gui); headers next to their sources
    window/                 window, threads, frame loop (U02)
    render/                 renderer, glyph atlas, images (U03–U06)
    text/                   fonts, font collection, text layout (U04), the document of the text field (U22)
    items/                  item tree, layout, input (U07–U09), text field (U22), lists, grids and tables (U23)
    reactive/               properties, bindings, animations, states (U13–U16)
    module/                 the native module `ui` (U10, U14), the models of the lists (U23)
    embedding/              the C++ API of the applications: App, ItemType, HostModel (U30, include/ikizama/gui.h)
    testing/                the engine of the tests of the applications: selectors, driver, runner (U12); drive, MCP, layout checks, recorder (U12b)
    platform/               the only platform-specific code besides SDL3
  shaders/                  HLSL sources, compiled/ in git
  lib/                      the controls written in Ikizama (U20)
  apps/ikizama-gui/          the runner (U02; the programs since U10, U11)
  assets/                   default fonts (Inter, U04) and icons (Lucide, U05: assets/icons, written by tools/icons.py)
  tools/                    the scripts of the development (U05: icons.py, the list icons.txt)
  benchmarks/               ikizama-gui-bench and its scenarios, the counter of the allocations (U06)
  examples/                 the gallery and the applications of the examples (U29: counter, todo, converter, editor/;
                            stopwatch, palette, library, ...); kakeibo/: the showcase of the language and of the
                            library; embedding/: an application in C++ (U30)
  cmake/                    the configuration, the shaders, the installation (U30) and ikizama_gui_natives()
  docs/                     guide.md, reference.md (written from the declarations), tools.md, ...
  tests/                    GoogleTest, apps/ (tests in Ikizama, U12), e2e/ (of ikizama-gui), references/ (images), fonts/ (of the text tests), images/ (U05: files to decode)
```

The folders are created by the tasks that fill them.

## Credits

The model of the library, trees of components with properties, bindings, signals, anchors and states, comes from QML and
Qt Quick; Slint showed that such a language can be typed and compiled. The [credits](../README.md#credits) of the project
have the others; the third-party code and assets are in [LICENSES.md](LICENSES.md).
