# The tests (`tests`, `benchmarks`, `evals`)

Notes for who works on the tests, the benchmarks and the evaluations: how it is made and what a change must not
forget. The tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## Tests of the parts

- `tests/core/{common,compiler,vm}` — GoogleTest tests. `tests/core/global` holds the helper
  `ikizama::tests::runSource` (`compileSource()` → verifier → VM; returns the value, the `print` output and the first
  error with stage/line/column, 1-based, plus the rendered diagnostics).
- T91: `tests/programs/pairs` (features used together), `tests/programs/census` (what the coverage never showed).

## Programs with their expectations

- `tests/programs/` — file-based UI tests: every `.iki` declares its expectations in comments (`// expect-value: 42`,
  `// expect-output: a\n`, `// expect-error: compile 3:12 E0200 message`, `// expect-trace: f:5 <script>:9`); adding a
  case does not require touching C++ (see the header of `programtests.cpp`). Every program with errors or warnings has
  a golden `.stderr` next to it with the rendered diagnostics: create/update them by running the tests with
  `IKIZAMA_BLESS=1`, then review the diff. Every program also runs from its `.ikb` form (T18);
  `tests/programs/bytecode` holds reference `.ikb` files. Programs with modules (T26): one folder per case in
  `tests/programs/modules/`, `main.iki` with the expectations, the other files are its modules.

## The bytecode of a platform on the others

- `tools/crossplatform.py` (T96), in the CI with the tools of the packages: `make` on linux-x64 compiles and runs the programs of
  `tests/programs`, the examples and those of `gui/examples`, and keeps the files and what they wrote; `run`, in the job `bytecode`
  of the other platforms, runs the same files and compiles the same sources, which must give the same bytes and diagnostics;
  `self-test` changes three results by hand and looks for them. A new program of `tests/programs` is in it without doing
  anything; what it prints must not depend on the system, or it goes in `EXCEPTIONS` with the reason.
- A program of the GUI is compared by its tree after 30 frames: one that measures the real clock (Kakeibo reads its ledger in
  parts) needs enough frames to have finished, in `MORE_FRAMES`.
- To try it here: `python3 tools/crossplatform.py make --tools <archive>/bin <folder>`, then `run`. It needs the layout of an archive
  of the tools (`lib/ikizama`, `share/ikizama` beside `bin`), not that of a build.

## The documentation

- `docs/ai-reference.md` — T68: the language for the AI assistants, in a few pages, embedded in the tools
  (`ikizama-dev reference`, `driver::languageReference()`): **a task that changes the language updates it too** (its
  blocks run with their `// => value` and `// prints:` checked by `GuideTests`; the signatures at its end are written
  by `QueryTests.TheReferenceForAssistantsHasTheLibraries`, `IKIZAMA_BLESS=1`, when a library changes).
- `docs/guide.md` — the language guide for the users, one section per topic: a task that changes the language updates
  it too; every ` ```ikizama ` block is a complete program, compiled and run without warnings by
  `tests/programs/guidetests.cpp` (` ```text ` for the code that does not compile).
- `docs/getting-started.md` (T59) — for who begins: its blocks run and are formatted like the ones of the guide, and the
  ` ```text ` block after the line `It prints:` is compared with the output of the program before it.
- The documents for the users carry no numbers of tasks, decisions or dates of the plan: those are for `docs/internals/`,
  the comments of the code and the plan.

## Fuzzing and random programs

- `tests/fuzz` — libFuzzer targets (`compilerfuzzer`: source text; `bytecodefuzzer`: `.ikb` files; T91:
  `libraryfuzzer`: a text given to a part of the library by `library.iki`, whose `assert`s say what must always hold;
  `projectfuzzer`: `project.iki`; `messagesfuzzer`: the sessions of `tests/{lsp,dap,mcp}` with their lines and values
  mixed), preset `linux-clang-fuzz`; a bug they find becomes a program in `tests/programs` or a robustness test.
- `tests/differential` — T91, Python against Ikizama (CTest label `long`): `differential.py` writes random well-typed
  programs with their twins in Python (`generator.py`) and runs them in every way (from the source, the `.ikb`, with
  the GC stress, formatted: the same output and error; `IKIZAMA_DIFFERENTIAL=<first>-<last>`: other seeds);
  `library.py` compares the standard library with Python's. `tests/programs/properties` — the laws that hold for
  random values (containers against a simple model, round trips, dates).

## Benchmarks

- `benchmarks/` — (T38a) small programs, each with its Python twin `.py` (same output, checked), timed in Release by
  `benchmarks/run.py` (stdlib Python: median of runs, `--save`/`--reference` JSON, `--max-slowdown`, `--build-dir` of
  another checkout, `--python`); `reference.json` holds times of the user's machine; `benchmarks/languages/` the same
  programs in PHP, JavaScript, Perl and Lua, timed side by side by `languages/compare.py` (`--long`). Not in CTest
  (only compiled, `e2e_benchmark_*`); manual workflow `.github/workflows/benchmarks.yml` compares a branch with a base
  on one runner.

## Evaluations with a model

- `evals/` — T88, [evals/README.md](../../evals/README.md): the tasks given to an AI model (`tasks/<name>/`:
  `task.md`, `tests.iki`, `solution.iki`, `start.iki` or `program.iki`, `files/`) and `run.py`, which reaches it with
  Claude Code (`claude -p`; with `--mcp` the tools of `ikizama-mcp`), judges its programs with the tests and compares
  with `results.json` (`--save`). In CTest without a model: `evals_solutions` (`run.py --check`), `evals_tests`
  (`tests/evals`, a fake `claude` with recorded answers), `evals_formatted`. An error that comes back again and again
  becomes a fix, or a line of `docs/ai-reference.md`.
