# Benchmarks

Small programs that each measure one part of the virtual machine, and a script that times them in a Release build and
compares the times with a saved reference. They tell whether a change of the compiler or of the VM made Ikizama faster
or slower (the performance tasks, and the debugger hooks, which must cost nothing when no debugger is attached).

| Benchmark | What it measures |
|---|---|
| `loop` | the bare `while` loop: the fixed cost of an instruction |
| `loop_range` | the idiomatic counting loop of each language, `for (i in range(0, n))` and `for i in range(0, n)`: Python counts in C, Ikizama in its own instructions |
| `arith_int` | `int` arithmetic, shifts and bitwise operators |
| `arith_real` | `real` arithmetic |
| `calls` | calls and recursion (naive Fibonacci numbers), a function with several arguments |
| `closures` | a closure that changes a captured variable, functions passed as values |
| `strings` | numbers converted and concatenated, interpolation, a method of `string` |
| `objects` | virtual methods through an abstract class, fields read and written by methods |
| `trees` | allocation and garbage collection: many short-lived binary trees and one long-lived |
| `containers` | a `map<int, int>` written and read, a `list<int>` filled, indexed and sorted |
| `generators` | a generator read by `for`, through a lazy `filter` |

Every `<name>.iki` has a twin `<name>.py`: the same program in Python, written in functions (local variables, as fast as
Python gets without libraries), so that the comparison is honest. The two must print the same thing: the script checks
it, so a benchmark never measures a program that computes something else. Each program runs for about half a second
in Release on a recent laptop.

## Running them

Build a Release preset first (`cmake --preset linux-gcc-release && cmake --build --preset linux-gcc-release`), then from
the root of the repository:

```sh
python3 ikizama/benchmarks/run.py                     # all, compared with reference.json
python3 ikizama/benchmarks/run.py calls trees         # only some
python3 ikizama/benchmarks/run.py --python            # also time the Python twins (python3, or --python-exe)
python3 ikizama/benchmarks/run.py --runs 10           # more runs (default 5, after 1 of warm-up)
```

Only the Python standard library is needed. The executables come from `out/build/<preset>/` (default
`linux-gcc-release`, `macos-clang-release` on macOS, `windows-msvc` with its `Release` folder on Windows); `--preset`,
`--build-dir` (the build folder of another checkout) and `--bin-dir` (an installation) choose others.

Each program is compiled once by `ikizamac`; the time of a run is the wall time of the `ikizama` process, so it includes
loading the `.ikb` (a few milliseconds). The table shows the median, the fastest and the slowest run, the change of the
median from the reference and, at the end, the geometric mean of the changes. On a quiet machine the runs of a program
stay within 2–3% of each other: a change under 3% is noise. Close the other programs, and keep the laptop on power.

## Comparing two versions

The times belong to a machine: compare only times taken on the same one.

```sh
python3 ikizama/benchmarks/run.py --save before.json                     # before the change
# ... change, build ...
python3 ikizama/benchmarks/run.py --reference before.json --max-slowdown 3
```

`--max-slowdown P` exits with 1 when a median is more than P% slower than the reference. `--build-dir` times another
build without switching branches: for instance a `git worktree` of `main` built with the same preset.

`reference.json` holds the first times (T38a, 5 December 2026), with the machine and the commit they come from; rewrite
it with `--save` (and `--python`) when a task changes the times on purpose, and say so in its notes.

## In the CI

The workflow `Benchmarks` (`.github/workflows/benchmarks.yml`) runs only by hand (*Actions → Benchmarks → Run
workflow*): it builds the chosen branch and a base (default `main`) in Release on the same runner, times both and puts
the table in the summary of the run. The times of a shared runner vary more than the ones of a quiet machine, so the
benchmarks are not part of the CI and not of CTest; CTest only compiles them (`e2e_benchmark_*`), so that they keep
compiling without warnings as the language changes.

## Adding a benchmark

Write `<name>.iki` and `<name>.py` (the same algorithm, in functions, printing the same result; not a name of a module
of the Python standard library, such as `collections`), check that `run.py <name> --python` passes, add it to the table
above and save the reference again.

## Other languages

`languages/` holds the same benchmarks in PHP (`.php`), JavaScript (`.js`, for Node), Perl (`.pl`, no `generators`: Perl
has none) and Lua (`.lua`, for Lua 5.4 and LuaJIT; `arith_int.luajit.lua` for LuaJIT, which has only doubles and no
bitwise operators), each the same algorithm as the Python twin and printing the same thing. `languages/compare.py` times
them next to Ikizama, one column per interpreter installed (Python, PHP with and without its JIT, Perl, Node with and
without its JIT, Lua 5.4, LuaJIT with only its interpreter and with its JIT), and checks that every language prints the
same output:

```sh
python3 ikizama/benchmarks/languages/compare.py                      # the short series
python3 ikizama/benchmarks/languages/compare.py --long --runs 3      # about ten times the work: the start of an
                                                                    # interpreter and the warm-up of a JIT weigh little
python3 ikizama/benchmarks/languages/compare.py --languages ikizama,lua5.4 loop calls
```

The times include starting the interpreter (Node about 40 ms), so the short series favors the interpreters that start
fast; compare the JITs on the long one. PHP runs without its configuration files (`php -n`), because an extension such
as Xdebug, often enabled by the system, slows it down several times. The results of 5 December 2026 are in the notes of
`docs/PLAN.md` (T76a).
