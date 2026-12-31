# Evaluation with AI models

How well does a model that has never seen Ikizama write it, with nothing but [ai-reference.md](../docs/ai-reference.md)? This folder
answers with numbers that can be compared from a version to the next: tasks, a script that gives them to a model, and the tests that
judge its programs. What goes wrong again and again is a fault of ours: of the reference, of a diagnostic, of the library.

## Running it

The model is reached with [Claude Code](https://code.claude.com/docs) (`claude -p`), with the access of who runs the script: there is no
key to give and none is read. Every answer uses that access: the whole suite is about 35 questions, some 100,000 tokens written by the
model. Nothing here runs in the CI but the checks without a model (below).

```sh
python3 ikizama/evals/run.py --model haiku                  # all the tasks, compared with results.json
python3 ikizama/evals/run.py --model haiku --mcp            # the model can call the tools of ikizama-mcp
python3 ikizama/evals/run.py --model sonnet lru csv --keep out   # two tasks; the answers and the calls in out/
python3 ikizama/evals/run.py --model haiku --save           # write the results into results.json
python3 ikizama/evals/run.py --model haiku --save csv       # only of a task whose text has changed
```

The tools come from `out/build/<preset>/` (a Release build by default; `--preset`, `--build-dir`, `--bin-dir` choose others). Only the
standard library of Python is needed. Claude Code is looked for in the `PATH`, then in the extension of VS Code; `--claude <path>` names
it. `--reference <file>` compares with other results, `--json <file>` writes the whole report with the failures, `--rounds`, `--jobs` and
`--timeout` change the answers allowed (3), the tasks at the same time (4) and the seconds for an answer (600). It exits with 1 when some
task had no answer (the network, the limits of the access): such a run is not saved.

A model does not answer twice in the same way: **a difference of one or two tasks between two runs says nothing**. The errors met and
the programs that compile at the first try say more than the total.

## What is measured

Each task starts from scratch: the reference in the system prompt, the text of the task in the question, no memory, no settings and an
empty folder. Claude Code adds about 900 tokens of its own to the context; with `--mcp` also the description of the tools and of the
folder. The program of the answer is compiled (`ikizama-dev check`); when it does not compile the errors are given back, for 3 answers at
most; then the tests of the task run, once, and their result is not told to the model.

- **solved**: all the tests pass (for a task of reading: the output is the right one). `solved (2)` compiled at the second answer;
- **compile at the first try**, in the end, and the tests passed;
- **errors met**: the codes of the errors ([errors.md](../docs/errors.md)), in the answers and, with `--mcp`, in what the tools answered.

The programs of the model run without permissions but the reading of their own folder, for 20 seconds and with 512 MB at most.

## The tasks

A folder of [tasks/](tasks/) each, with `task.md`: the `kind`, the `level` from 1 to 3, an empty line and the text.

| Kind | The model | Files |
|---|---|---|
| `write` | writes a program | `tests.iki`, which imports `solution.iki`, the reference solution |
| `fix` | corrects a program with errors, or that does not do what it should | also `start.iki`, the wrong program, shown to the model |
| `read` | says what a program prints | `program.iki`; the right answer is what it prints |

What is in `files/` is put next to the program; its `.iki` files are shown to the model too. The text says everything that the tests
check, names and types included: a failure must be the fault of the program.

`python3 ikizama/evals/run.py --check` runs the tests on the reference solutions, without a model. It is in CTest (`evals_solutions`),
with the tests of the script, whose model gives recorded answers (`evals_tests`, in [tests/evals](../tests/evals/)).

## The results

[results.json](results.json) holds the last results of each model, with and without the tools (`haiku`, `haiku+mcp`). They are written
again before each release, and noted in the plan.
