# Changelog

## 0.9.1

- The tools of Ikizama 0.9.1. On macOS with an Intel processor the applications and the preview show the JPEG images.

## 0.9.0

With the 0.9 of Ikizama, its first public version.

- The applications of the GUI: the files that import `ui` run in `ikizama-gui` and are debugged by `ikizama-gui --dap`;
  the declarations of the module `ui` go to the language server. Setting `ikizama.gui.path`.
- The files of components (`.ikui`): a language of their own with its colors, snippets and icon, and the language server:
  completion of the members of an object, hover, definition, references, rename (with the handlers), outline,
  diagnostics while typing, formatting; Run File and Debug File in `ikizama-gui`.
- The files have an icon.
- The tools of Ikizama for the AI assistants of VS Code (the server `ikizama-mcp`, registered by the extension): settings
  `ikizama.mcp.enabled` and `ikizama.mcp.arguments`.
- The colors of the hexadecimal, binary and octal literals and of the separators of the digits (`0xff`, `1_000`).
- The Test panel runs the tests of the applications of the GUI with `ikizama-gui test`.
- The preview of the components (`ikizama-gui --preview`): it follows the text as it is typed, the cursor and the
  objects of the preview point to each other (Alt+click), another component or a preview (`#[ui::preview]`), design
  mode, the appearance. Settings `ikizama.preview.arguments` and `ikizama.gui.watch` (Run File with the hot reload).
- The visual editor of the components: **Open in the Visual Editor** of a `.ikui` file; the views Structure, Palette and
  Properties of **Ikizama Designer**, with the preview in design mode showing the component and sharing the selection;
  every action is an edit of the text (one undo).
- The projects (`project.iki`): the libraries of a project seen from their sources, without a build; tasks to build, run
  and test each target; the executable of the project in the status bar, run by **Run File** and debugged by F5 (its
  libraries are built first); `target` and `project` in `launch.json`; the Test panel builds the libraries of a test;
  completion and errors in the project file.
- Limits for the programs of **Run File**: the settings `ikizama.run.maxSteps`, `ikizama.run.maxMemory` and
  `ikizama.run.timeout`; `maxSteps`, `maxMemory` and `timeout` in `launch.json`.
- **Profile File** and **Profile the Executable of the Project**: where a program spends its time, in the viewer of VS Code
  (the table and the tree of the calls) and beside the lines of the source. Setting `ikizama.profile.arguments`.
- The panel **Ikizama Profile**, which follows the program while it runs: the memory in use, the garbage collector, who
  spends the time and who allocates; **Show the Memory of the Program** opens it for a program that is debugged, with the objects
  in use while it is paused. Setting `ikizama.debug.memory`, `memory` in `launch.json`.
- The same for the applications of the GUI, with their frames: the slow ones, and what the program did for each (handlers,
  bindings, elements, the tree of the calls).
- The quick fixes come from the compiler: also a missing `;` or parenthesis, a conversion (`.toReal()`), the cases that a
  `match` leaves out, `export` in the module of a private name, `override`, `const` for a `var` never assigned; the safe ones
  are preferred (**Auto Fix**). **Fix All Problems in the File** and **in the Workspace** apply every safe fix, as the source
  action **Fix all the problems with a safe fix** (`source.fixAll.ikizama`), which can run on save.

## 0.1.0

The first version, with the 0.1 of the language.

- The language server (`ikizama-lsp`): completion, hover, go to definition, references, highlights, symbols, signature
  help, rename, semantic colors, inlay hints, quick fixes, diagnostics while typing.
- Formatting: Format Document, Format Selection, format on save (on by default); settings `ikizama.format.width` and
  `ikizama.format.indent`.
- The debugger (`ikizama-dap`): breakpoints (conditions, hit counts, logpoints), steps, the return value of a function,
  variables, watches and the debug console, stop at runtime errors, edit and continue with Restart Frame; F5 on a file
  without `launch.json`.
- The Test panel: the `#[test]` functions of the workspace, run one, a file or all; Run and Update Snapshots.
- Commands Run File, Debug File, Compile File, Apply Changes, Restart Language Server; syntax highlighting, snippets.
- Packages for Windows x64, Linux x64 and arm64, macOS arm64 and x64 with the tools bundled (`ikizama-dev`).
