# The tools (`src/core/driver`, `src/core/lsp`, `src/project`, `src/query`, `src/mcp`, `src/apps`, `editors/vscode`)

Notes for who works on the executables and what they share: how it is made and what a change must not forget. The
tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header. These are the ones of the language server.

- `completion.cpp`: the completion and the help of the calls.
- `documents.cpp`: the documents, their compilations and their diagnostics.
- `navigation.cpp`: what is shown of a symbol, where it is declared and used, the symbols of a document and of the
  workspace.
- `refactoring.cpp`: what changes the text: the renames, the fixes, the formatting.
- `serverimpl.h`: The language server (T51: server.h), for the files of its requests.
- `tools.cpp`: the requests of the extension of VS Code: the project, the tests, the visual editor.

## What the executables share

- `src/core/driver` — what the executables share (`driver.h`: exit codes, files and UTF-8 paths, running a program
  with runtime errors rendered, disassembly, `--explain` from `docs/errors.md` embedded at build time).
- T85: `limits.h` (`RunLimits`, `parseLimitOption()`: `--max-steps`, `--max-memory`, `--timeout` of whatever runs a
  program; `Watchdog`: the time on a thread of its own → `interrupt(limit)`, then `exitStuckProgram()` for a program
  inside a native that does not come back; paused by the DAP while the program is stopped); `EXIT_LIMIT_EXCEEDED` (5).
- T93: `profiling.h` (`ProfileArguments`: `--profile`, `--profile-calls`, `--profile-interval`; T94:
  `--profile-memory`, `--profile-live`, lines of JSON appended while the program runs; `writeProfile()`), written by
  `runProgram()` also after an error, a limit or `os::exit`. Links only `common` + `vm`.

## The projects

- `src/project` — the projects (T77, [docs/projects.md](../projects.md)), library `ikizama::project`:
  `project.h` (`loadProject()`: `project.iki` run by an `embed::Vm` whose registry has only `math`, `strings` and the
  module `build`, `src/buildmodule.cpp`, with limits, into plain data `Project`/`Target`, the targets after their
  libraries; E0800–E0803), `builder.h` (`build()`: threads `platform::Thread`, the results given in the order of the
  targets; the state `build/ikizama-build.json` with the fingerprints of the inputs, `common/sha256.h`;
  `interfaceFingerprint()` of `library.h`: **a new thing that the importers read of a `.ikl` must be written by
  `BytecodeWriter` without debug information, or they are not compiled again**; `TargetLibraries`, the libraries a
  target sees; `clean()`).
- T77b: `src/dependencies.h` (`Dependencies`: `build::path()`/`build::git()`, evaluated by nested `evaluate()`s that
  share it; one choice per URL, a request that it does not satisfy chooses again and restarts the evaluation,
  `takeRestart()`; `git` run by `platform::runProcess()` only, URLs checked by `repositoryUrl()`; the cache
  `IKIZAMA_CACHE`, `project.lock` written by the command with `writeLock()`), `src/versions.h`, `src/archive.h`
  (deflate, tar.gz, zip of ours), `package.h`; a target has the `root` of its project (**its sources are relative to
  it, not to `Project::root`**) and `dependency`; the one-file executables are `driver/packagedprogram.h` (the program
  at the end of the VM, run by `ikizama`'s `runPackaged()`). The commands in `apps/ikizama-build/projectcommand.cpp`,
  compiled into `ikizama-dev` too (`project`); tests `tests/project` (projects in a temporary folder) and
  `e2e_project_*` (`tests/e2e/projects`).
- T77c: `sources.h` (`SourceLibraries`: the libraries compiled in memory from their sources, the last valid one kept
  while a library has errors, `compilation()` with its model), `LoadOptions::offline`/`loader`,
  `Environment::libraries` (the embedded libraries of a host).
- T67: `sourceproject.h` (`SourceProject`: a project evaluated for the tools, `programOf()` how a file of it is
  compiled, `declarationOf()` a name of its libraries in their sources), shared by the language server and `query`.

## Asking about a program

- `src/query` — T67, [docs/tools.md](../tools.md) "Asking about a program": the library `ikizama::query`
  without input/output (`ask(Request, Options)` → `Answer` with the text and the JSON), used by `ikizama-dev query`
  (`apps/ikizama-dev/query.cpp`). Everything comes from the `SemanticModel`: **what an answer needs is added to
  `SymbolInfo` or `Member` by the `SemanticRecorder`, not read from the AST**; the text of a symbol is `symboltext.h`
  of the compiler (`symbolSignature()`, `memberSymbol()`), shared with the language server. `outline.cpp` writes a
  scope in the syntax of the language (of a library: the scope of the names of a program `import <name>;`): a new kind
  of declaration or of member goes there too.
- Tests: `tests/query` (`cases/*.queries` → `.expected`, `IKIZAMA_BLESS=1`; every word of the LSP workspace asked to
  both; the outlines of the standard library parsed), e2e `e2e_query_*`.

## The MCP server

- `src/mcp` — T87, [docs/tools.md](../tools.md) "ikizama-mcp": the library `ikizama::mcp`: `protocol.h`
  (`Protocol`: JSON-RPC, the protocol of MCP in its two ages, by the `_meta` of each request, shared with `ikizama-gui
  mcp`), `server.h` (`Server`; `serve()` reads on a thread of its own so that a cancellation arrives; resources and
  prompt), `toolbox.h` (`Toolbox`: the table `tools()` with the arguments of each tool; **a tool is a command of
  `ikizama-dev` run in a process**, `platform::runProcess()` with `ProcessOptions::stop`, its output cut). The folders
  granted: `checkedPath()` for the files of a call, the variable `IKIZAMA_SOURCE_FOLDERS`
  (`FileModuleLoader::isAllowed()`) for what they import: **whatever reads the sources of a program goes through
  `FileModuleLoader`**. A new tool goes in the table of `docs/tools.md` too (`DocumentationTests`). The command
  `apps/ikizama-mcp/mcpserver.cpp` is also `ikizama-dev mcp`; in VS Code `editors/vscode/mcp.js`.
- Tests: `tests/mcp` (`sessions/*.session` → `.expected`, `IKIZAMA_BLESS=1`), e2e `e2e_mcp_*`.

## The executables

- `src/apps/` — executables (D5, [docs/tools.md](../tools.md)): `ikizamac` (compiler, `.iki` → `.ikb`),
  `ikizama` (VM, runs a `.ikb`; does not link the compiler), `ikizama-build` (T77, the projects), `ikizama-dev`
  (`run`, `disasm`, `ast`, `test`, `fmt`, `query`; T86: the options of the debugger of `run`; T54:
  `compile`/`check`/`lsp`/`dap`/`project`/`mcp` are the other tools, whose commands are functions in `ikizamac.cpp`,
  `languageserver.cpp`, `debugadapter.cpp` compiled into both executables), `ikizama-lsp` (T51, the language server: a
  reader thread, the server thread compiles after a pause of the typing and is cancelled by an edit), `ikizama-dap`
  (T53, the debug adapter: reads and handles the messages on the main thread).

## The language server

- `src/core/lsp` — the language server without its input/output (T51): `protocol.h` (URI ↔ path, UTF-16 positions,
  `Content-Length` framing), `server.h` (`Server::handle()` one message, `compilePending()`; every feature answers
  from the `SemanticModel`). JSON: `common/json.h` (`json::Value`, `parse()`, no external library). The compilations
  share a `ParseCache` (`pipeline.h`: the trees of unchanged files are reused, so the compiler must never depend on
  what an earlier compilation wrote in them: types are resolved from `writtenType()`, the analysis resets its
  annotations).
- T77c: a document of a project is compiled as its target (`Impl::analyze()`, `projectOf()`): a file of a library with
  the whole library, so **its file id is `Analysis::file`, never 0 by assumption**; the errors of the evaluation are
  published on `project.iki`; the request `ikizama/project`; sessions `project*` in `tests/lsp/project`.
- Tests: `tests/lsp` (sessions of messages in `sessions/*.session` with the answers in `*.expected`,
  `IKIZAMA_BLESS=1`; files in `workspace/`; a file typed keystroke by keystroke), e2e `e2e_lsp_*`.
- U19: the `.ikui` files; in the tree of a component the completion is `treeCompletion()` (snippets when the client
  has them); the sessions `components*` run with the module `ui` of the tests (`componentsmodule.h`),
  `gui/tests/toolstests.cpp` with the real one and the controls.

## The packages

- T59: `cmake/package-tools.cmake` makes the archive of the tools of a platform from a Release build, by the component
  `tools` of the installation (`install(TARGETS ... COMPONENT tools)` of every executable: a new one is added to its list too).
  With `IKIZAMA_BUILD_GUI` it has `ikizama-gui`, the declarations of `ui` and the controls, whose licenses are apart
  (`share/ikizama/licenses-gui`): `ikizama-build package` copies the whole of `share/ikizama/licenses` beside every program.
  `tools/packagedocs.py` puts the documents for the users and the examples in `doc/`, and corrects their links.
  The CI job `packages` makes and tries the archives (`tools-<platform>`) and the extensions (`vscode-<platform>`) of the
  five platforms.

## The extension of VS Code

- `editors/vscode/` — VS Code extension (T49, T54a): TextMate grammar, language configuration, snippets, run/compile
  commands, the debugger (T53: the `debuggers` contribution, `ikizama-dap` started by a
  `DebugAdapterDescriptorFactory`, F5 without launch.json debugs the file of the editor), the LSP client that starts
  `ikizama-lsp` (`extension.js`, plain JavaScript without build step; the only dependency is `vscode-languageclient`,
  pinned in `package-lock.json`: `npm ci`).
- U19: two languages, `ikizama` and `ikui` (`isSource()`), each with snippets and an icon; the components run and are
  debugged by `ikizama-gui`. A new keyword must be added to `syntaxes/ikizama.tmLanguage.json` too (checked by the
  CTest `editors_vscode`).
- End-to-end tests in VS Code: `IKIZAMA_LSP=<ikizama-lsp> npm test` (`IKIZAMA_DAP` defaults to the `ikizama-dap` of
  the same build; `test/`, `@vscode/test-electron`; run by the CI on Linux under xvfb, not by CTest; locally without
  windows: `IKIZAMA_VSCODE_ARGUMENTS=--ozone-platform=headless`). Their module `ui` is
  `test/workspace/natives/ui.json`, written from `componentsmodule.h` by `IKIZAMA_BLESS=1 lsptests`.
- T93: `profile.js` (**Profile File**, **Profile the Executable of the Project**: the program run with `--profile`,
  the file opened by the viewer of VS Code, the times beside the lines from its member `ikizama`, moved with the
  edits).
- T94: `profilepanel.js` (`ProfilePanel`, the panel **Ikizama Profile**: follows the file of `--profile-live`, or the
  events `ikizama/memory` of a debugged program) with its page in `media/` (plain JavaScript and SVG, the colors of
  the theme of VS Code but for the series; **look at a change rendered**, light and dark: `BODY` with a stub of
  `acquireVsCodeApi()` in a browser).
- T77c: `projects.js` (the projects from the request `ikizama/project`, the tasks of the targets, the status bar, F5
  on a target).
- T54: formatting through the server (`ikizama.format.*` → `initializationOptions.format`, format on save by default),
  the Test panel (`#[test]` found by the LSP request `ikizama/tests`, run by `ikizama-dev test --format json --only
  <f>`), the tools resolved by `resolveTool()` (setting, `toolsPath`, the bundled `bin/ikizama-dev` used as
  `ikizama-dev lsp|dap|compile`, the PATH). `.vsix`: `cmake -P ikizama/editors/vscode/make-vsix.cmake` (needs npm;
  with `-DPLATFORM=<target> -DTOOL=<ikizama-dev> [-DLIBRARIES=...] [-DLICENSES=...]` a platform package with the tool;
  the CI job `packages` builds the five); `ikizama/editors/vscode/install-local.sh`: Release build, `cmake
  --install --strip` into `out/install`, the platform `.vsix` packed and installed with `code` (the user's local
  setup).
