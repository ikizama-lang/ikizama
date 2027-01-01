<img src="ikizama/editors/vscode/icons/iki.svg" width="72" alt="The logo of Ikizama">

# Ikizama

[![CI](https://github.com/ikizama-lang/ikizama/actions/workflows/ci.yml/badge.svg)](https://github.com/ikizama-lang/ikizama/actions/workflows/ci.yml)

**A programming language and a GUI toolkit made for each other, to write native desktop applications.** Ikizama is an
open source alternative to Qt, Slint and the other toolkits, developed with AI assistants under
[strict engineering rules](#ai-driven-not-vibe-coded) and meant to grow with a community.

> [!WARNING]
> **Ikizama, the language and the GUI library, is at version 0.9.** It works and it is meant to be tried, but nothing is
> promised stable before the 1.0 ([compatibility](ikizama/docs/compatibility.md)): the language is not expected to change much, the
> module `ui`, the controls and the `.ikui` files can change more. All of it is young: there are bugs, and it is developed and tried mostly on Linux, while Windows and
> macOS are built by the CI but little used so far. Try it, break it, tell us what is missing.

![Kakeibo, a household ledger written entirely in Ikizama: a month chosen in a chart, the trends, a search in all the years, the dark theme](docs/images/kakeibo.gif)

*[Kakeibo](gui/examples/kakeibo/), the showcase: more than 100,000 entries, charts, search, undo, files. It is written
entirely in Ikizama, with no C++.*

## What it is

- **[The language](ikizama/)**: statically typed, compiled to bytecode and run by its own virtual machine, for
  applications, command line scripts and scripting inside a C++ program.
- **[The GUI library](gui/)**: windows described as trees of components in `.ikui` files and drawn on the GPU.
- **[The tools](ikizama/docs/tools.md)**: everything to write, debug and test the two, also in
  [VS Code](ikizama/editors/vscode/).

A whole application, `counter.ikui`:

```
import ui;
import controls;

export component Counter : ui::Window {
    property count : int = 0;

    title: "Counter";
    width: 320.0;
    height: 160.0;
    color: controls::theme.background;

    ui::Column {
        anchors.centerIn: parent;
        spacing: 12.0;

        controls::Label { id: total; text: $"Clicked {count} times"; }
        controls::Button { text: "Click me"; onClicked { count += 1; } }
    }
}
```

`ikizama-gui counter.ikui` runs it; with `--watch` the window follows the file while you edit it. And this is its test,
which clicks the real button without opening a window (`ikizama-gui test counter_test.iki`):

```
import ui;
import "counter.ikui" as app;

const _window = app::Counter();

#[test]
fun countsTheClicks() {
    ui::test::click("button \"Click me\"");
    assert(ui::test::text("#total") == "Clicked 1 times");
}
```

## Features

| | | |
|---|---|---|
| <img src="docs/images/icons/code.svg" width="22" alt=""> | **A typed language** | Inference, unions with narrowing, exhaustive `match`, generics, closures, generators, errors as values. [Guide](ikizama/docs/guide.md) |
| <img src="docs/images/icons/shapes.svg" width="22" alt=""> | **Declarative components** | `.ikui` files with properties, signals, bindings, states and transitions, checked by the compiler. [Components](gui/docs/ikui.md) |
| <img src="docs/images/icons/palette.svg" width="22" alt=""> | **Controls and themes** | Buttons, sliders, fields, tabs, dialogs, drawers...; light and dark, accent color, density, high contrast. [Controls](gui/docs/controls.md) |
| <img src="docs/images/icons/table.svg" width="22" alt=""> | **Large data** | Lists, grids, tables and trees that make only the rows in sight, over typed models. [Lists](gui/docs/lists.md) |
| <img src="docs/images/icons/zap.svg" width="22" alt=""> | **GPU rendering and animations** | Vulkan, Metal and Direct3D 12; easing curves and springs, blur, shadows, SVG. [Rendering](gui/docs/rendering.md), [animations](gui/docs/animations.md) |
| <img src="docs/images/icons/languages.svg" width="22" alt=""> | **Text in every script** | Shaping, right to left, font fallback, color emoji, input methods. [Text](gui/docs/text.md) |
| <img src="docs/images/icons/keyboard.svg" width="22" alt=""> | **Desktop citizen** | Menus and shortcuts, several windows, system dialogs, drag and drop, clipboard. [Menus](gui/docs/menus.md), [windows](gui/docs/windows.md) |
| <img src="docs/images/icons/bell.svg" width="22" alt=""> | **System integration** | Tray icons, notifications, badge and progress on the icon of the application. [Desktop](gui/docs/desktop.md) |
| <img src="docs/images/icons/accessibility.svg" width="22" alt=""> | **Accessibility** | Screen readers, keyboard, automatic checks of names and contrast. [Accessibility](gui/docs/accessibility.md) |
| <img src="docs/images/icons/refresh-cw.svg" width="22" alt=""> | **Hot reload** | The window follows the source while it runs. [Tools](gui/docs/tools.md) |
| <img src="docs/images/icons/square-pen.svg" width="22" alt=""> | **Visual editor** | In VS Code: preview, structure, palette and properties, writing plain source. [Guide](gui/docs/guide.md) |
| <img src="docs/images/icons/bug.svg" width="22" alt=""> | **Complete tooling** | Language server, debugger with edit and continue, formatter, readable errors. [Tools](ikizama/docs/tools.md) |
| <img src="docs/images/icons/target.svg" width="22" alt=""> | **Tests of the interface** | Written in Ikizama: clicks, keys, snapshots, images, checks of the layout. [Testing](gui/docs/testing.md) |
| <img src="docs/images/icons/sparkles.svg" width="22" alt=""> | **AI ready** | An assistant can start an application, use it and see it through MCP. [MCP server](gui/docs/testing.md#the-mcp-server) |
| <img src="docs/images/icons/plug.svg" width="22" alt=""> | **C++ embedding** | The language as a scripting engine, or the interface of a C++ application. [Embedding](gui/docs/embedding.md) |

## Screenshots

Every image is a reference of the tests, drawn by the library itself.

| | |
|---|---|
| <img src="gui/tests/apps/kakeibo.snapshots/trends_all.png" alt="The trends of Kakeibo over 26 years"> | <img src="gui/tests/apps/kakeibo.snapshots/budgets_dark.png" alt="The budgets of Kakeibo in the dark theme"> |
| Kakeibo: 26 years of entries, in charts | Kakeibo: the budgets, in the dark theme |
| <img src="gui/tests/apps/controls.snapshots/values_light.png" alt="Sliders, spin boxes and progress bars"> | <img src="gui/tests/apps/controls.snapshots/buttons_dark.png" alt="Buttons and tool bars in the dark theme"> |
| The [gallery](gui/examples/gallery.ikui) of the controls | The same gallery, dark, with its appearance panel |
| <img src="gui/tests/apps/library.snapshots/covers.png" alt="A grid of 5,000 books"> | <img src="gui/tests/apps/kakeibo.snapshots/entries_house.png" alt="A table of almost 100,000 entries"> |
| [A library](gui/examples/library.ikui): a grid of 5,000 books | Kakeibo: a search over almost 100,000 entries |

## Why another toolkit

Qt is powerful, but large: an interface in QML brings JavaScript for its logic, usually with C++ behind it. Slint has a
modern, typed language for the interface, and leaves the logic to another one. Web based toolkits carry a browser. An
application often ends up in two languages, with a border to cross and keep in step.

Ikizama starts from the opposite idea: **one typed language for the interface and for the logic**, with the compiler,
the renderer and the tools designed together. There is a second reason: more and more code is written with AI
assistants, and a toolkit should let them, like people, check their own work. They need errors that say what is wrong
and where, and a way to use an application and see what happened.

## The advantages

What the project is meant to offer at its 1.0. Much of it already works.

| | Today | For the 1.0 |
|---|---|---|
| **One language** for interface, logic, tests and scripts | works | |
| **Errors found by the compiler**: a wrong type or an unknown property in a binding is an error with its position and a suggestion | works, with fixes applied by the editor or from the command line | |
| **Fast by design**: only the bindings that depend on a change run, animations can run on the render thread, a window at rest does no work | works, [measured](gui/docs/performance.md) | verified on every platform |
| **Quick to try**: hot reload, live preview, a visual editor whose only format is the source file | works in VS Code | |
| **Testable without a screen**: tests that click, type and compare images | works | |
| **Ready for AI assistants**: an application can be [driven from outside](gui/docs/testing.md), also through an MCP server | works: MCP servers for the interface and for the language, a [compact reference](ikizama/docs/ai-reference.md) for models, an [evaluation](ikizama/evals/README.md) of how well they write Ikizama | |
| **Accessible**: screen readers through AccessKit, checks of names, contrast and keyboard order | works | |
| **Open to C++**: [embed the language](ikizama/docs/embedding.md) or [write the interface of a C++ application](gui/docs/embedding.md) | works | a stable API |
| **Simple to distribute** | [projects](ikizama/docs/projects.md) with dependencies, programs in one executable file; the applications with windows need the runner `ikizama-gui` | standalone applications for Windows, macOS and Linux |
| **On devices too**: panels, kiosks and instruments with a screen that run Linux | not yet: no board has been tried | [embedded Linux](docs/GUI-PLAN.md#u38--embedded-linux-devices-with-a-screen), full screen without a desktop, tried and measured on a real board |
| **Stable**: a program written for 1.0 keeps working in every 1.x | not yet; [what will be promised](ikizama/docs/compatibility.md) for the language is written | promised for the language and for the interface |

What Ikizama does not try to be: it targets the desktop today and, for the 1.0, embedded Linux devices with a screen; not
phones, microcontrollers or the browser. And Qt has decades of maturity, of modules and of users that a young project does
not have.

## AI driven, not vibe coded

Most of the code, the tests and the documentation of Ikizama is written by AI assistants (Claude, by Anthropic). Vibe
coding means asking for something, seeing that it seems to work and moving on. Here the assistant writes, and
engineering decides what stays: a person sets the direction, takes the design decisions and answers for the result, and
every change has to prove that it works.

**The tests are the foundation.** They are what allows a compiler, a virtual machine and a renderer to change quickly
without breaking. Today the repository has:

| | |
|---|---|
| **about 1,400** | tests in C++, from the scanner to the garbage collector, the layout and the GPU renderer |
| **about 800** | Ikizama programs with their expected result, error or stack trace, each also run from its compiled form |
| **180** | tests of whole applications, written in Ikizama, that click, type and check what is on the screen |
| **more than 100** | reference images, to notice a pixel that moves |
| **more than 250** | cataloged errors and warnings, kept in step with the tests that produce them |

**How a change is made:**

1. **Design before code.** The work is divided into tasks with a goal, dependencies, steps and tests, in public
   [plans](docs/). The decisions are written down with their reasons and the alternatives discarded.
2. **Small, verifiable steps.** About 150 tasks completed so far, each closed with its tests, its documentation and
   notes on what was found and what is still missing.
3. **Automatic checks that do not trust the author**, human or AI. The CI builds on Linux, Windows and macOS and runs the
   tests, also with the address and undefined behavior sanitizers, with a garbage collection after every allocation and
   with fuzzers on the compiler and on the bytecode.
4. **Documentation that cannot lie.** The examples of the language and GUI guides are compiled and run by the tests; the
   reference of the GUI module is written from its declarations.
5. **Performance is measured.** Repeatable benchmarks and written goals, with
   [the results that miss them](gui/docs/performance.md) too.
6. **The product is built for the same method.** The errors, the headless tests and the MCP server that let an assistant
   check its work on Ikizama are the ones you get for your applications.

The method is an experiment as much as the product, and it does not make the software mature: tests find the errors
someone thought of, and only use finds the others. The bet is that this is what modern development looks like: the
assistants bring speed, while the design, the responsibility and the proof that things work stay as strict as in any
serious project, or stricter.

## Who makes it

Ikizama is created and led by **Francesco Marcantoni**, a software developer with 15 years of experience in the
industry.

The aim is a **community driven** project: its direction should come from the people who use it, not from one person or
one company. It is early, which is the best time to have a say:

- **try it** and [open an issue](https://github.com/ikizama-lang/ikizama/issues): a bug, a missing control, a message
  that did not help, an idea on the design;
- **build something** with it, and tell what got in the way;
- **contribute** code, documentation, examples or tests with a pull request, written with or without an AI assistant:
  the same checks hold for all. For a large change, open an issue first.

How to report, build, test and send a change is in [CONTRIBUTING.md](CONTRIBUTING.md); the conventions of the code are in
[CLAUDE.md](CLAUDE.md), which the AI assistants read too.

## Install

The [releases](https://github.com/ikizama-lang/ikizama/releases) have, for Windows (x64), Linux (x64, ARM64) and macOS
(ARM64, x64), an archive with the tools of the language, `ikizama-gui`, the documentation and the examples, and the
extension of VS Code. Extract the archive, add its `bin` to the `PATH`, and follow
[getting started](ikizama/docs/getting-started.md). The applications with windows run with `ikizama-gui`:

```
ikizama-gui doc/gui/examples/gallery.ikui   # all the controls
```

## Build

Requirements: CMake 3.21+, a C++20 compiler (MSVC 2022, GCC 13+, Clang), Ninja on Linux and macOS, Git LFS for the fonts
(`git lfs pull`). The first configure needs network access: it downloads the dependencies. On Linux the GUI also needs
the system packages listed in the job `gui` of [ci.yml](.github/workflows/ci.yml).

```
cmake --preset linux-gcc-release -DIKIZAMA_BUILD_GUI=ON   # or linux-clang-release, macos-clang-release, windows-msvc
cmake --build --preset linux-gcc-release                 # windows: --preset windows-msvc-release
ctest --preset linux-gcc-release
```

Then, on Linux:

```
out/build/linux-gcc-release/gui/apps/ikizama-gui/ikizama-gui gui/examples/gallery.ikui           # all the controls
out/build/linux-gcc-release/gui/apps/ikizama-gui/ikizama-gui gui/examples/kakeibo/kakeibo.ikui   # the showcase
```

Without `-DIKIZAMA_BUILD_GUI=ON` only the language and its tools are built.

## Documentation

- The language: [getting started](ikizama/docs/getting-started.md), [guide](ikizama/docs/guide.md),
  [standard library](ikizama/docs/stdlib.md), [reference](ikizama/docs/grammar.md),
  [versions and compatibility](ikizama/docs/compatibility.md), [tools](ikizama/docs/tools.md), [examples](ikizama/examples/)
- The GUI: [guide](gui/docs/guide.md), [components](gui/docs/ikui.md), [controls](gui/docs/controls.md),
  [testing](gui/docs/testing.md), [reference](gui/docs/reference.md), [examples](gui/examples/)
- The plans of the work: [language](docs/PLAN.md), [GUI](docs/GUI-PLAN.md)

## Credits

Ikizama began with **[Crafting Interpreters](https://craftinginterpreters.com/)** by Robert Nystrom, the book that opened
the door to the world of compilers. The first steps of the language, a scanner, a parser and a stack-based virtual machine
running bytecode, come from what it teaches. If you are curious about how a language works, start there.

Many ideas come from other languages and toolkits, and we are grateful to the people who made them:

- **[Rust](https://www.rust-lang.org/)**: the errors with their code, position and suggestions, the attributes `#[...]`,
  enums with data and `match`, the `?` of the errors, the constraints of the generics, the examples of the documentation
  run as tests;
- **[Python](https://www.python.org/)**: the `else` of the loops, the generators, the operators with the object on the
  right;
- **[Lua](https://www.lua.org/)**: a small language made to live inside another program, and the pace of its garbage
  collector;
- **[Kotlin](https://kotlinlang.org/)**, **[Swift](https://www.swift.org/)** and
  **[C#](https://learn.microsoft.com/dotnet/csharp/)**: `?.` and `??`, named arguments, multi-line strings, the identity
  `===`;
- **[QML and Qt Quick](https://doc.qt.io/qt-6/qtquick-index.html)**: the model of the GUI library, trees of components
  with properties, bindings, signals, anchors and states;
- **[Slint](https://slint.dev/)**: a declarative language for interfaces that is typed and compiled, with a live preview;
- **CSS**: how the text, the gradients, the clips and the easing curves behave.

They are inspirations: none of these projects is affiliated with Ikizama or endorses it, and the mistakes are ours. The
libraries that Ikizama is built on are in [vcpkg.json](vcpkg.json) and, for the GUI, in
[gui/LICENSES.md](gui/LICENSES.md).

## License

[Apache License 2.0](LICENSE). You can use, change and distribute Ikizama, also in commercial and closed source
products,
**as long as you give credit**: whoever distributes it, or a work derived from it, must include the license, keep the
copyright notices and the attribution of the [NOTICE](NOTICE) file, and say which files were changed. Programs that you
write in Ikizama are yours; if you ship them with its runtime or its libraries, include the two files.

Third-party code and assets of the GUI are listed in [gui/LICENSES.md](gui/LICENSES.md). The icons of this page are from
[Lucide](https://lucide.dev) ([license](docs/images/icons/LICENSE)).
