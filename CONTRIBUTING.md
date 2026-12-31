# Contributing to Ikizama

Thank you for the time you want to give. Ikizama is young, and every report, question or change helps to decide where it goes.

## Reports and ideas

[Open an issue](https://github.com/ikizama-lang/ikizama/issues). For a bug, write:

- the program that shows it, as short as you can make it;
- what you expected and what happened, with the whole message;
- the output of `ikizama-dev --version`, and your system.

A message of the compiler that did not help you is a bug too.

## Before a large change

Open an issue first and say what you want to do: a new syntax, a new function of the standard library or a new dependency
is easier to discuss before the code than after. From the 1.0 on, what [compatibility.md](ikizama/docs/compatibility.md)
promises does not change in a 1.x: a program that is valid today stays valid, so what is added stays for a long time.

Small changes (a fix, a test, a sentence of the documentation) do not need an issue.

## Building and testing

The requirements and the commands are in the [README](README.md#build). For the work on the code, with a Debug build
(`linux-gcc-debug`; also `linux-clang-debug`, `macos-clang-debug`, `windows-msvc`):

```
cmake --preset linux-gcc-debug
cmake --build --preset linux-gcc-debug
ctest --preset linux-gcc-debug
```

Add `-DIKIZAMA_BUILD_GUI=ON` to the first command for the GUI library, and run its tests alone with `-L gui`.

Most tests of the language are programs: a file in `ikizama/tests/programs` says in its comments what it must print or which
error it must give (`// expect-value: 42`, `// expect-error: compile 3:12 E0200 message`), so a new case needs no C++. The
suites are described in [testing.md](ikizama/docs/internals/testing.md).

## A pull request

- From a branch that starts from `main`. It is merged as one commit, whose title is the one of the pull request.
- One subject for each pull request, with the tests that show it: a test that fails before the change and passes after it.
- Everything in the repository is written in **English**: code, comments, messages, documentation.
- The code is formatted with **clang-format 19.1.5** (other versions give another result), and
  `python3 tools/blanklines.py --check` and `python3 tools/filelengths.py --check` pass. The CI checks all three.
- No warnings, on Windows (MSVC), Linux (GCC and Clang) and macOS: the CI builds and tests on all of them.
- What the users see goes in the documentation and under "Unreleased" in the [changelog](ikizama/CHANGELOG.md).

[CLAUDE.md](CLAUDE.md) has the conventions in full and the map of the code; how each area is made is in
[ikizama/docs/internals](ikizama/docs/internals/) and [gui/docs/internals](gui/docs/internals/). The work already planned is in the
[plan of the language](docs/PLAN.md) and in [that of the GUI](docs/GUI-PLAN.md).

You can use an AI assistant. You answer for what you send: read it, understand it and try it first.

## Versions

How the versions are numbered and published is in [RELEASING.md](RELEASING.md). A security problem is reported in private:
[SECURITY.md](SECURITY.md).

## License

Ikizama is under the [Apache License 2.0](LICENSE); what you contribute is under the same license.
