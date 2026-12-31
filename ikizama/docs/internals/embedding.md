# The embedding API and the debugger (`src/embed`, `src/dap`, `src/probe`)

Notes for who works on the API of the host applications and the tools built on its debugger: how it is made and what a
change must not forget. The tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `debuggerevaluation.cpp`: the expressions evaluated in a stopped program.
- `debuggerimpl.h`: for its files.
- `debuggerstops.cpp`: the breakpoints, the steps, the traced calls.
- `debuggervalues.cpp`: the values shown.

## The API

- `src/embed` — the embedding API (T45, [docs/embedding.md](../embedding.md)): header `ikizama/embed.h`,
  library `ikizama::embed` (`Vm`, `Program`, `Value`, `Result`/`Error`, `Library` for typed host functions); installed
  with `cmake --install` as the CMake package `ikizama` (`cmake/Install.cmake`). Example: `examples/embedding` (CTest
  `e2e_example_embedding`). The VM is re-entrant (`VirtualMachine::call()`: host → script → host), objects held by the
  host are pinned roots (T79: inside the data of a host instance, `Traced` values listed by the class's trace function
  `ClassBuilder::trace()`, and `Weak` ones: `common/hostreference.h`, `TracedValue`/`WeakValue`/`Tracer`, the registry
  `HostReferences` owned by the `Heap`; a collection empties the handles of unreachable objects before the sweep, the
  finalizers cannot use the VM, `Heap::collecting()`; `HostReference::assign()` is where T47's barrier goes), limits
  of steps/memory and `interrupt()`; nothing global (the object pool is per thread).
- U10: the host may call into the program while its top level runs (`Vm::State::running`: a native's event loop,
  `ui::run()`).
- T44f: the script tests, `Program::tests()` (from `Function::Layout::tests`, the `#[test]` functions of the main
  file) and `Vm::runTests()` (`src/tests.cpp`: top level, then each test; snapshots in `<stem>.snapshots/<name>.txt`,
  kept by `SnapshotFiles`, U12: also by the host for several runs, `TestOptions::snapshots`), used by `ikizama-dev
  test`, whose report, selection and JSON are the library `ikizama::testing` (`src/testing`, U12: shared with
  `ikizama-gui test`); `assert(cond, msg)` is built in like `range` (`compilerassert.cpp`, the condition's text and
  the two sides of a comparison in the message; `ErrorOperation::Assert`, E0527, `.ikb` 4.23).
- T70: the examples of the documentation comments (`docs/grammar.md`, "Examples in the documentation"): `examples.h`
  of the compiler (`documentationExamples()`: from `Parser::documentationLines()`, a program per block whose code
  keeps the lines and the columns of the file, `// => value` turned into an `assert` around it, `inSource()` back to
  the comment; `documentationMarkdown()` for the LSP), run by `ikizama-dev test` and `ikizama-build test`
  (`ExampleRunner` in `test.cpp`).
- T53: `ikizama/debugger.h` (`Debugger`: breakpoints with conditions/hit counts/logpoints, steps by call depth, pause,
  stops at runtime errors, frames/scopes/variables with references valid while stopped; `evaluate()` compiles the
  program again with `(() => (expr\n)); ` injected at the statement of the frame (an `OverlayLoader`), finds the
  lambda inside the function with the same debug id and runs it with `VirtualMachine::debugCall()`, its upvalues bound
  to the frame's slots, upvalues or the script's globals), `src/internal.h` (`Vm::State`, shared by the two files).
- T53b: edit and continue, `Vm::reload()` (`src/reload.cpp`): functions matched by their debug id; the changes refused
  (E0700–E0705) are checked against `Function::layout()` (the top-level slots, classes and enums of a script, in
  memory only, written by `Compiler::collectExports()`) and `DebugInfo::declaration`; the function constants of the
  new program are pointed to the running functions, then `VirtualMachine::replaceCode()`; `Debugger::restartFrame()`,
  `Frame::oldCode`, `StopReason::Restart` (the debugger reads its frames again after a reload, `Vm::State::reloads`).

## The debug adapter

- `src/dap` — the debug adapter without its input/output (T94: launch `memory`, the events `ikizama/memory`, the
  request `memory`; T80: `Session::Options::natives` and `run`, for a runner of the host such as `ikizama-gui --dap`;
  T53; T77c: `launch` with `target`/`project`, `prepareTarget()` builds its libraries; T53b: `restartFrame`, the
  custom request `applyChanges`, answered by the thread of the stopped program, and the lines `copy <from> <to>` of
  the test sessions, `${WORK}`): `session.h` (`Session::handle()` one DAP request; the program runs on a thread of the
  session, which answers the requests about the stopped program from a queue; the framing is
  `lsp::readMessage`/`writeMessage`).
- Tests: `tests/dap` (sessions like `tests/lsp`, `waitQuiet()` after each request, `nowait`/`output` lines for a
  program that runs until paused), e2e `e2e_dap_*`.

## The debugger of the command line

- `src/probe` — T86, [docs/tools.md](../tools.md) "Debugging from the command line": the library
  `ikizama::probe` without input/output (`Probe`: `embed::Debugger` driven by `Options`, its events given as lines of
  text or JSON; `problems()` before the run), used by `ikizama-dev run --break ...` (`apps/ikizama-dev/debug.cpp`, the
  options and the run). For it `Debugger` has `checkExpression()`, `traceCalls()` (a call is seen at its first
  statement or at its return, by the depth of its frame; what an error dropped at the next statement) and compiles an
  expression once per place (`Impl::compileExpression()`, `expressions`, forgotten by a reload); hidden functions
  (`$m`) are left out.
- Tests: `tests/probe`, e2e `e2e_debug_*`.
