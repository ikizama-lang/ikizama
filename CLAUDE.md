# Ikizama — notes for Claude

Statically typed interpreted language (in `ikizama/`): compiler (scanner → parser → AST → bytecode) and stack-based
virtual machine, in C++20 with CMake + vcpkg (ICU, magic_enum) and GoogleTest.

## Work plan

The work is organized in tasks in [docs/PLAN.md](docs/PLAN.md). When the
user asks to run a task (e.g. "run T03"):
1. read the task section, the "Execution protocol" and the "Proposed design decisions";
2. check that the dependencies are done (`[x]` in the table);
3. at the end of the task update the status in the table and the "Notes from the execution" section.

The widget GUI library (T60, after the 0.1 of the language, T81; its own 1.0 after T59) has its own plan,
[docs/GUI-PLAN.md](docs/GUI-PLAN.md) (tasks `Uxx`, folder `gui/`); same steps, a `U` task can depend on `T` tasks.

## Layout

The repository is a monorepo: the language in `ikizama/` (a complete CMake project, also buildable on its own),
the widget GUI library in `gui/` (built with `-DIKIZAMA_BUILD_GUI=ON`, also buildable on its own); the root holds the
CMake super-project, `CMakePresets.json`, the vcpkg manifest (one for both, feature `gui`), `.github/`, `.clang-format`,
the checks of the sources in `tools/` and the plans in `docs/`.

This is the map. **How an area is made, and what a change of it must not forget, is in its document of
`ikizama/docs/internals/` or `gui/docs/internals/`: read it before changing the area, and write there what a task adds**
(here only a new folder, or a rule that holds for every task).

### The language (paths relative to `ikizama/`)

| Folder | What it is | Notes |
|---|---|---|
| `src/core/common` | types, values, heap objects, opcodes, the `.ikb`/`.ikl` files and their verifier, native functions and modules, diagnostics, permissions, JSON; `platform.h`, the only place for platform-specific APIs | [common.md](ikizama/docs/internals/common.md) |
| `src/core/compiler` | scanner → parser → AST → analysis → bytecode, with the modules, the components (`.ikui`), the fixes | [compiler.md](ikizama/docs/internals/compiler.md) |
| | ... the semantic model of the tools, the formatter, the operations of the visual editor | [semantic-model.md](ikizama/docs/internals/semantic-model.md) |
| `src/core/vm` | the virtual machine, the garbage collector, the linker, the hooks of the debugger, the profilers | [vm.md](ikizama/docs/internals/vm.md) |
| `src/core/stdlib` | the native standard library, a file per module | [stdlib.md](ikizama/docs/internals/stdlib.md) |
| `src/embed`, `src/testing` | the API of the host applications (`ikizama/embed.h`, `ikizama/debugger.h`), the script tests | [embedding.md](ikizama/docs/internals/embedding.md) |
| `src/dap`, `src/probe` | the debug adapter, the debugger of the command line | [embedding.md](ikizama/docs/internals/embedding.md) |
| `src/core/driver`, `src/core/lsp`, `src/project`, `src/query`, `src/mcp`, `src/apps` | what the executables share, the language server, the projects, `query`, the MCP server, the executables | [tools.md](ikizama/docs/internals/tools.md) |
| `editors/vscode` | the extension of VS Code (plain JavaScript) | [tools.md](ikizama/docs/internals/tools.md) |
| `tests`, `benchmarks`, `evals` | the tests, the times, the tasks given to an AI model | [testing.md](ikizama/docs/internals/testing.md) |
| `docs` | for the users: `getting-started.md`, `guide.md`, `grammar.md` (the reference), `compatibility.md`, `stdlib.md`, `tools.md`, `embedding.md`, `errors.md`, ...; `ai-reference.md` for the AI assistants | |

### The GUI (paths relative to `gui/`)

| Folder | What it is | Notes |
|---|---|---|
| `src/window`, `src/render`, `src/text`, `src/platform`, `shaders`, `benchmarks` | the threads and the windows, the renderer (SDL_GPU), the text, what is of a platform | [foundation.md](gui/docs/internals/foundation.md) |
| `src/items` | the items: tree, layout, input, text field, lists, popups, menus, drag and drop, accessibility | [items.md](gui/docs/internals/items.md) |
| `src/module`, `src/reactive`, `src/embedding` | the native module `ui`, the reactive core, the animations, the states, the applications in C++ | [module.md](gui/docs/internals/module.md) |
| `lib` | the library `controls`, in Ikizama; how the components are compiled | [components.md](gui/docs/internals/components.md) |
| `src/testing`, `src/preview`, `apps` | the runner `ikizama-gui`, the tests of the applications, `drive`, the preview, the profile | [tools.md](gui/docs/internals/tools.md) |
| `docs`, `examples` | for the users, a document per topic; the applications of reference | |

## Rules for every task

- **The version is 0.9.1**, one number for the language and the GUI (`project(VERSION)` of `ikizama/CMakeLists.txt`); an incompatible
  change is still possible, written under "Incompatible" in the changelog, and only for a good reason.
- **From the 1.0 on nothing that `ikizama/docs/compatibility.md` promises changes** in a 1.x: a program, a signature, a command, an
  option or a JSON output is added, never changed nor removed (what has to go is `#[deprecated]` first). What the users see
  goes, already now, under "Unreleased" in `ikizama/CHANGELOG.md`.
- **The language changes** → `docs/guide.md` (every ```` ```ikizama ```` block is a complete program, compiled and run
  without warnings by the tests; ```` ```text ```` for the code that does not compile), `docs/grammar.md`,
  `examples/tour.iki`, `docs/ai-reference.md`. A new keyword or syntax also in the scanner's table
  (`Scanner::isKeyword()`), the formatter (cases in `tests/format`), the semantic model (`semanticmodel*tests.cpp`), the
  grammars of `editors/vscode/syntaxes`.
- **A new error or warning** → a code in `docs/errors.md` (`gui/docs/errors.md` for the `U0xxx`) with a test that produces
  it; when the compiler can write the correction, a fix (`Safe` only when nothing else can have been meant).
- **A new library function** → the file of its module and `docs/stdlib.md`; one that only waits is declared with
  `waits()`, one that asks the system for something that changes between two runs asks `NativeContext::determinism()`
  first, one that reaches files, the environment, the network or a process asks for its permission.
- **A new opcode** → the list in [common.md](ikizama/docs/internals/common.md), "A new opcode".
- **In the VM and in the natives**: every write of a reference into a heap object is followed by the barrier; whatever
  C++ keeps in a local while the program's code may run is a root (`Held`, `NativeContext::hold()`, `embed::Value`).
  Compare the times by `cycles:u` after changing the loop.
- **In the GUI**: a new bindable property of an item needs `propertyWritten()` and `propertyChanged()`, a stable frame
  allocates nothing, a new loop over the windows says what it does with the popups; what touches the path of the frames
  is measured with `ikizama-gui-bench` and its numbers noted.
- What reads the sources of a program goes through `FileModuleLoader`; the libraries never print.

**Trying a GUI change**: `out/build/<preset>/gui/apps/ikizama-gui/ikizama-gui drive --no-gpu app.iki` from Bash, the
commands on stdin (`printf 'tree\nclick "Save"\ncheck\n' | ikizama-gui drive app.iki`) or in a file with `--script`;
`screenshot out.png --annotate` (it needs a GPU device: `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json`) and look at
the PNG.

**The programs of the tests**: `tests/programs/**/*.iki` declare what they expect in comments (`// expect-value: 42`,
`// expect-output: a\n`, `// expect-error: compile 3:12 E0200 message`; see the header of `programtests.cpp`): a new case
needs no C++. The golden files next to them (`.stderr`, `.fixed`, and those of the other suites) are written by running
**only the tests concerned** with `IKIZAMA_BLESS=1`; review the diff.

## Build and test

Presets in `CMakePresets.json` at the root (binaries in `out/build/<preset>/`, the language in `out/build/<preset>/ikizama/`, ignored by git): `windows-msvc`
(build/test presets `windows-msvc-debug|release`), `linux-gcc-debug|release`, `linux-clang-debug|release`
(Ninja), `linux-clang-asan` (Debug + ASan/UBSan), `linux-clang-coverage` (Debug + code coverage: after its
`ctest`, `cmake -P ikizama/cmake/coverage.cmake` writes `out/build/linux-clang-coverage/coverage/summary.txt` and
`html/`), `linux-clang-fuzz` (the libFuzzer targets of `ikizama/tests/fuzz`, with ASan/UBSan: see its `README.md`),
`macos-clang-debug|release` (Ninja). CI:
`.github/workflows/ci.yml` (same presets). The vcpkg toolchain is downloaded by CMake (FetchContent): do
not pass it in the presets.

- Windows, verified (T01): historical `build/` directory (VS 17 2022, x64):
  - build: `cmake --build build --config Debug`
  - test: `ctest --test-dir build -C Debug --output-on-failure`
  - or: `cmake --preset windows-msvc && cmake --build --preset windows-msvc-debug && ctest --preset windows-msvc-debug`
- Linux / macOS: `linux-gcc-debug|release` verified locally on a Linux machine (GCC 13, T16b); Clang and macOS
  verified by the CI (T22):
  `cmake --preset linux-gcc-debug && cmake --build --preset linux-gcc-debug && ctest --preset linux-gcc-debug`
  (likewise `linux-clang-debug`, `macos-clang-debug`). The first configure downloads the vcpkg ports, so it
  needs network access. Executables: `out/build/linux-gcc-debug/ikizama/src/apps/{ikizamac,ikizama,ikizama-dev}/`.
  To approximate the 1 MB stack of Windows when testing recursion limits: `ulimit -s 1024` before `ctest`.
- The GUI: configure with `-DIKIZAMA_BUILD_GUI=ON` (on Linux SDL3 needs
  the system headers listed in the `gui` job of `.github/workflows/ci.yml`); tests `ctest --preset
  <p> -L gui`.
- Run a program: `ikizama-dev run ikizama/examples/basics.iki`, or `ikizamac ikizama/examples/basics.iki && ikizama ikizama/examples/basics.ikb`
  ([docs/tools.md](ikizama/docs/tools.md)). End-to-end tests of the executables: `ikizama/tests/e2e` (CTest `e2e_*`, expected
  outputs rewritten with `IKIZAMA_BLESS=1`).

## Conventions

- Language (D8): code, identifiers, comments, compiler messages, commit messages and **all the
  documentation** (`README`, `ikizama/docs/*.md`, `gui/docs/`, this file, the plans, comments of tests and `.iki` programs) are in
  **English**, without exceptions (decided on 30/12/2026).
- Formatting according to `.clang-format`, checked by the CI with **clang-format 19.1.5** (other versions format
  differently): `git ls-files 'ikizama/src/*.cpp' 'ikizama/src/*.h' 'ikizama/tests/*.cpp' 'ikizama/tests/*.h' 'gui/*.cpp' 'gui/*.h' | xargs clang-format -i`.
- Blank lines in C++ (the user's rule): a statement with a block (`if`, `for`, `while`, `do`, `switch`, `try`, with its
  `else` and `catch`) that takes more than one line has a blank line before and after it, except at the start and at the
  end of the block around it, next to a label or a preprocessor line, and between its own parts; the comments just above
  it go with it. `python3 tools/blanklines.py` applies it to the files of git (or to the files given), `--check` is run by
  the CI next to clang-format, which keeps these lines.
- The length of a file (T92): one responsibility and at most 1500 lines, under a thousand in the normal case.
  `python3 tools/filelengths.py --check` is run by the CI; its list of exceptions, each with its reason, can only become
  shorter. The functions shared by the files of an area are declared in an internal header of `src/`.
- Warnings: every target builds with `/W4` or `-Wall -Wextra -Wpedantic` (`cmake/Config.cmake`); keep the
  build free of warnings. Build options: `IKIZAMA_ENABLE_SANITIZERS`, `IKIZAMA_WARNINGS_AS_ERRORS`,
  `IKIZAMA_NATIVE_ARCH`, `IKIZAMA_ENABLE_COVERAGE`, `IKIZAMA_BUILD_FUZZERS`, `IKIZAMA_BUILD_TESTS`,
  `IKIZAMA_ENABLE_IPO` and `IKIZAMA_BUILD_GUI` (root only).
- Commit messages: `Txx: <imperative summary>` for the tasks of the plan.
- Commits use the git identity already configured by who works here: do not change the configuration of git and do not pass
  `--author`.
- Branches, versions, tags and releases: [RELEASING.md](RELEASING.md). A push, a tag or a release only when the user asks for it.
- Do not add new external dependencies without asking.
- Supported platforms: Windows (MSVC), Linux (GCC/Clang), macOS (Apple Clang). The code must build on all
  of them; platform-specific APIs only in `ikizama/core/common/platform.h`. The `.ikb` format is
  platform-independent.
