# Command line tools

Ikizama has three executables, a tool for the projects, a language server and a debug adapter for
the editors, and a server for the AI assistants:

| Tool | Purpose | Links |
|---|---|---|
| `ikizamac` | compiles a `.iki` source file into a `.ikb` bytecode file, or a library into a `.ikl` file | compiler |
| `ikizama` | runs a `.ikb` file | virtual machine only, not the compiler |
| `ikizama-dev` | development: compiles and runs in memory, prints bytecode and syntax trees, runs the tests, formats the code | everything |
| `ikizama-build` | builds, runs and tests the targets of a [project](projects.md) | everything |
| `ikizama-lsp` | the language server (LSP) of the editors: completion, hover, definitions, diagnostics, ... | compiler |
| `ikizama-dap` | the debug adapter (DAP) of the editors: breakpoints, steps, variables, evaluation | compiler, embedding API |
| `ikizama-mcp` | the server of the tools for an AI assistant (MCP): check, run, test, debug, ... | `ikizama-dev`, which it runs |

They are built in `out/build/<preset>/ikizama/src/apps/<tool>/` (from the root of the repository) and installed in `<prefix>/bin` by `cmake --install`.
File names on the command line may contain any Unicode character, on Windows too.
The applications of the GUI library (`import ui;`) have their own runner, `ikizama-gui` ([gui/docs/tools.md](../../gui/docs/tools.md)),
which also writes the declarations of the module `ui` for `ikizamac --natives` and the language server.

## A first program

```
$ ikizamac hello.iki            # writes hello.ikb next to the source
$ ikizama hello.ikb
hello, world
```

## `ikizamac`

```
ikizamac [options] <file.iki>
ikizamac --check [options] <file.iki>...
ikizamac --explain <code>
```

| Option | |
|---|---|
| `-o <file>` | output file; default: the source file with the `.ikb` extension |
| `--lib <name>` | compile a [library](libraries.md) named `<name>` (default output: `<name>.ikl` next to the source file) |
| `--lib-version <ver>` | the version of the library (default `0.0.0`) |
| `--lib-path <dir>` | look for the compiled libraries the source imports in `<dir>` (repeatable), after the directory of the source and before `IKIZAMA_PATH` and `lib/ikizama` of the installation ([libraries.md](libraries.md)) |
| `--natives <path>` | the declarations of the native modules of an application that embeds Ikizama (a `.json` file written by its build, or a directory of them; repeatable), before the ones of `IKIZAMA_NATIVES` and `share/ikizama/natives` of the installation: the program can import those modules, and the `.ikb` runs in the application ([embedding.md](embedding.md), "Declarations of the native modules") |
| `--check` | only look for errors and warnings, without writing anything: see [Checking without compiling](#checking-without-compiling) |
| `--fix`, `--fix-unsafe` | apply the fixes of the diagnostics to the files: see [Fixing the problems](#fixing-the-problems) |
| `--disassemble` | also print the bytecode of every function on stdout |
| `--no-debug-info` | leave out lines, source positions and the information of the debugger: smaller file, runtime errors without position, no breakpoints |
| `--color <when>` | colors of the diagnostics: `auto` (default: stderr is a terminal and `NO_COLOR` is not set), `always`, `never` |
| `--diagnostics-format <format>` | `text` (default: rendered on stderr) or `json` (on stdout, for the tools: [below](#diagnostics-as-json)) |
| `-W error` | treat warnings as errors |
| `-W <code>` | enable a warning (e.g. `-W W0007`) |
| `-A <code>` | allow (disable) a warning (e.g. `-A W0001`) |
| `--explain <code>` | print the entry of the [error catalog](errors.md) for a code (`E0300`, `W0004`) and exit |
| `-h`, `--help` / `--version` | |

The files imported by the program (`import "util/geo.iki";`) are read from the disk, relative to the importing
file, and compiled into the same `.ikb` file. Diagnostics (errors and warnings) go to stderr, in the format of
[docs/errors.md](errors.md), each label in the file of its code. The `.ikb` file is
written only when there are no errors. It records the source file name as given on the command line, used by
`ikizama` to show runtime errors in the code.

### Checking without compiling

`ikizamac --check` (also `ikizama-dev check`) does everything but writing the file: it reads the program and its
modules, compiles them, runs the bytecode verifier, and gives the same diagnostics (also with
`--diagnostics-format=json`) and exit codes. It is the quickest way to know whether what was just written is right.

```
ikizamac --check main.iki
ikizama-dev check --diagnostics-format=json app.iki tools/report.iki
```

Several files are several programs, checked one after the other: the diagnostics of a module that more than one of them
imports are given once, and the modules are named from the current directory (not from the one of their program). The
exit code is the highest of the ones that each program would have; a file that cannot be read (66) does not stop the
others. With `--lib` the files are one library, as when it is compiled. `-o` and `--disassemble` do not go with `--check`.

### Fixing the problems

`--fix` (also of `ikizama-dev check` and `ikizama-dev run`) writes the **safe** fixes of the diagnostics into the files of
the program, the modules it imports included, then compiles what they are now and prints what is left. `--fix-unsafe`
applies also the fixes to review: look at the changes. Which codes have a fix, and which of them are safe, is in the
[catalog](errors.md#fixes). What is written by habit from another language (`let x = 1`, `c ? a : b`, `null`) has one too: a program
sketched with the syntax of Python, JavaScript or Rust often becomes a valid one.

```
$ ikizamac --check --fix main.iki
fixed 3 problems in `main.iki`, `shapes.iki`
```

The errors are fixed first, then the warnings. A fix can show another problem (a syntax error hides the ones of the names)
and two fixes can touch the same place: the program is compiled again until there is nothing more to fix (at most 20
times). The line above goes to stderr, only when something changed; the exit code is the one of the program as it is now.
A file is written only when it has a fix; one that is not valid UTF-8, or cannot be written, is left as it is (exit code 73).

### Diagnostics as JSON

With `--diagnostics-format=json` the diagnostics are written on stdout as one JSON document (also when there is
none: `{"diagnostics":[]}`), in source order, one diagnostic per line; nothing is written on stderr for them, and the
exit codes do not change. The positions are the ones of the [Language Server Protocol](https://microsoft.github.io/language-server-protocol/):
0-based lines and characters counted in UTF-16 code units (a character outside the BMP, such as an emoji, counts
two), the end excluded.

```json
{"diagnostics":[
{"severity":"error","code":"E0300","message":"mismatched types","file":"main.iki",
 "range":{"start":{"line":3,"character":39},"end":{"line":3,"character":47}},
 "labels":[{"primary":true,"file":"main.iki","range":{...},"message":"expected `int`, found `string`"},
           {"primary":false,"file":"main.iki","range":{...},"message":"expected due to this"}],
 "notes":[],"help":[],"fixes":[]},
{"severity":"error","code":"E0200","message":"undefined variable `cuont`","file":"main.iki","range":{...},"labels":[...],
 "notes":[],"help":["did you mean `count`?"],
 "fixes":[{"title":"change to `count`","safety":"safe",
           "edits":[{"file":"main.iki","range":{"start":{"line":5,"character":12},"end":{"line":5,"character":17}},"newText":"count"}]}]}
]}
```

| Field | |
|---|---|
| `severity` | `error` or `warning` |
| `code` | the code of the [catalog](errors.md) (`E0300`, `W0001`); empty for an internal compiler error |
| `message` | the message, as in the text format |
| `file`, `range` | where the primary label is: the file name as shown in the text format (the main file as given on the command line, the modules relative to its directory); missing when the diagnostic has no position. A label that knows only its line has an empty range at the beginning of the line |
| `labels` | every label, the primary one first (`primary`: `true`), each with `file`, `range` and `message` (possibly empty) |
| `notes`, `help` | the `= note:` and `= help:` lines |
| `fixes` | the corrections that can be applied, alternatives to each other, the most likely first; empty when there is none. Each has a `title`, its `safety` (`safe`, or `maybe`: to review) and its `edits`: in the `file`, the text of `range` becomes `newText` (an empty range: an insertion). The edits of a fix go together, can be in several files and do not overlap; their ranges are the ones of the text compiled |

The format is stable from the 1.0 on, in every 1.x: members can be added, not changed nor removed.

## `ikizama`

```
ikizama [options] <file.ikb> [arguments...]
```

The words after the file are the arguments of the program (`os::args()`), also the ones that start with `-`:
`ikizama wordcount.ikb --top 3 notes.txt`. The options of `ikizama` come before the file.

| Option | |
|---|---|
| `--lib-path <dir>` | as for `ikizamac`: where the compiled libraries the program imports are found |
| `--color <when>` | as for `ikizamac` |
| `--allow-read[=<paths>]`, `--allow-write[=<paths>]`, `--allow-env[=<names>]`, `--allow-net[=<hosts>]`, `--allow-run[=<programs>]`, `--allow-all` | what the program may access: see [Permissions](#permissions) |
| `--errors-format <format>` | how an error that ends the program is written on stderr: `text` (the default) or `json`, for the tools: see [Runtime errors as JSON](#runtime-errors-as-json) |
| `--deterministic`, `--now <instant>`, `--seed <n>` | the same output at every run: see [Deterministic runs](#deterministic-runs) |
| `--max-steps <n>`, `--max-memory <size>`, `--timeout <seconds>` | stop a program that goes on for too long or grows too much: see [Limits](#limits) |
| `--profile <file>`, `--profile-calls`, `--profile-interval <ms>` | where the program spends its time: see [The profile of the time](#the-profile-of-the-time) |
| `--profile-memory <file>`, `--profile-live <file>` | who allocates the memory, how much is in use and the garbage collector, also while the program runs: see [The profile of the memory](#the-profile-of-the-memory) |
| `-h`, `--help` / `--version` | |

The file is checked before running anything (structure, checksum, version, bytecode verifier: see
[docs/bytecode-format.md](bytecode-format.md)). `io::print` and `io::println` write to stdout, `io::eprint` and
`io::eprintln` to stderr, `io::readLine` and `io::readAll` read stdin. A runtime error is reported on stderr
with its stack trace; the code is shown when the source file can be found: at the path recorded by `ikizamac`
(relative to the current directory) or, with the same name, next to the `.ikb` file; the modules relative to the
directory of the main file. The value of the script is
not used (the exit code is 0 when it ends, or the code of `os::exit(code)`, without a message). A program that imports compiled libraries is first linked to them
([libraries.md](libraries.md)): a missing or incompatible library stops it before it runs (exit code 4).

### Runtime errors as JSON

With `--errors-format=json` (also `ikizama-dev run`) an error that ends the program is written on stderr as **one line**,
after what the program wrote there: a JSON document with the members of the [diagnostics](#diagnostics-as-json) (`file` and
`range` are where the error happened, when the position is known) and those of the runtime errors. The exit codes do not
change.

```json
{"diagnostics":[{"severity":"error","code":"E0513","message":"not a number: four","file":"main.iki","range":{...},
 "labels":[...],"notes":[],"help":[],"fixes":[],
 "trace":[{"function":"parsed","file":"main.iki","range":{...}},{"function":"<script>","file":"main.iki","range":{...}}],
 "error":{"message":"not a number: four","code":"parse"}}]}
```

| Field | |
|---|---|
| `trace` | the functions being called, the innermost first: `function` (`<script>` is the top level), `file` and `range` of the point reached (missing in a program compiled with `--no-debug-info`; an empty range when only the line is known), `native`: `true` for a function of a library in C++, which has no place. `{"repeat":{"frames":2,"times":4999}}`: the 2 members before it are repeated 4999 more times |
| `error` | the value that ended the program, with `panic` or `?` at the top level: its `message` and its `code` |

A `.ikb` file that cannot be read or is not valid, a missing library (E0600–E0603) and a limit (E0504, E0506, E0507) are
written the same way, without the members that they do not have; the first two have an empty `code`. `ikizama-dev run` also writes the errors and
the warnings of the compilation so, on a line of their own before the program runs. A wrong command line is always text.
The format is stable from the 1.0 on, in every 1.x: members can be added, not changed nor removed.

## `ikizama-dev`

```
ikizama-dev run <file.iki> [-- args...]  compile and run in memory; the words after `--` are the arguments of the
                                       program (os::args())
ikizama-dev disasm <file.iki|.ikb|.ikl> bytecode of every function (a .ikb or .ikl file is recognized by its
                                       content: then its exports, classes and imported libraries first)
ikizama-dev ast <file.iki|file.ikui>    syntax tree
ikizama-dev components <file.ikui>      the catalog of the components: JSON for the tools
ikizama-dev test <file.iki|directory>   run the `#[test]` functions of the file, or of every .iki file of the
                                       directory (and its subdirectories) that has some, and the examples of
                                       their documentation
ikizama-dev fmt <file|directory|->...   format the files in place (a directory: its .iki and .ikui files and those of its
                                       subdirectories; `-`: stdin to stdout), see [Formatting](#formatting)
ikizama-dev query <question> <file>...  the type of an expression, where a name is declared and used, the interface of a
                                       module, ..., see [Asking about a program](#asking-about-a-program)
ikizama-dev reference                   docs/ai-reference.md: the language and its library in a few pages, for an AI
                                       assistant that has never seen it
ikizama-dev compile [options] <file>    ikizamac, with its options
ikizama-dev check [options] <file>...   ikizamac --check: the errors and warnings, without writing anything
ikizama-dev lsp [options]               ikizama-lsp, the language server, with its options
ikizama-dev dap [options]               ikizama-dap, the debug adapter, with its options
ikizama-dev mcp [options]               ikizama-mcp, the server for the AI assistants, with its options
ikizama-dev project <command> [options] ikizama-build, with its commands and options
```

`compile`, `check`, `lsp`, `dap`, `project` and `mcp` are the other tools in `ikizama-dev`, the same code with the rest of the command line
as their options: one executable is enough for an editor (the packages of the VS Code extension carry only
`ikizama-dev`, since every executable holds its own copy of the ICU data). `ikizama` (the VM alone) has no such command.

Options: `--fix`, `--fix-unsafe` (`run`, `check` and `compile`: see [Fixing the problems](#fixing-the-problems)), `--errors-format`
(`run`: see [Runtime errors as JSON](#runtime-errors-as-json)), `--lib-path`, `--natives` (as `ikizamac`; `run` stops at the first call of a function that is only declared,
E0516), `--time` (compilation and run times on stderr), `--gc-stats` (`run`: what the garbage collector
did, on stderr: cycles, steps, objects freed, the time in it and the longest step, the peak of the heap), `--debug-info` (`disasm`: also the debug
information of every function, its id, locals, upvalue names and statements), `--color`, `-W`, `-A`, `--help`, `--version`,
and, of `run` and `test`, the permissions (`--allow-read`, ...: see [Permissions](#permissions)), `--deterministic`,
`--now`, `--seed` (see [Deterministic runs](#deterministic-runs)), `--max-steps`, `--max-memory`, `--timeout` (see
[Limits](#limits)) and `--profile`, `--profile-calls`, `--profile-interval` (see
[The profile of the time](#the-profile-of-the-time)), `--profile-memory`, `--profile-live` (see
[The profile of the memory](#the-profile-of-the-memory)); of `run`, the ones of the debugger: `--break`, `--print`, `--trace-calls`,
`--on-error`, ... (see [Debugging from the command line](#debugging-from-the-command-line)).

### `ikizama-dev test`

The tests of the scripts ([grammar.md](grammar.md), "Tests"; the module `test` in [stdlib.md](stdlib.md)). For each
file (given, or found in a directory: the `.iki` files that contain `#[test`, by name) the runner compiles the program,
runs its top-level code, then each `#[test]` function of the file (not the ones of the modules it imports: they run when
those files are tested), in the order of their declarations, in a VM of its own per file. Each test **passes** (it
returned), **fails** (E0527: `assert`, `test::snapshot`, `test::fail`) or is an **error** (any other runtime error, or an
error returned by a test declared `error?`). What the program prints is kept per test and shown with the failures; the
warnings of the compilation go to stderr. The permissions (`--allow-*`) and the arguments after `--` are given to every
program, as `run` does.

```
$ ikizama-dev test examples/shop
examples/shop/tests.iki
  ok      cents are written with two digits
  FAILED  vatIsAddedToTheNet

  --- vatIsAddedToTheNet (examples/shop/tests.iki:18)
  error[E0527]: assertion `money::tax::vat(1000) == 200` failed
    left: 220
    right: 200
    --> examples/shop/tests.iki:20:5
  ...

FAILED: 2 tests: 1 passed, 1 failed, 0 errors
```

| Option | Meaning |
|---|---|
| `--bless` | write the snapshots that are new or different instead of failing (also `IKIZAMA_BLESS=1`): `<file>.snapshots/<name>.txt` next to the test file; the ones written are shown after their test. Check the values (or the diff of the files) before |
| `--filter <text>` | only the tests whose name contains the text |
| `--only <function>` | only the test of this function, with its namespaces as `--list` and the JSON name it (`more::zero`); repeatable (the Test panel of VS Code runs the tests chosen so) |
| `--list` | list the tests (name, function, file and line) without running them |
| `--format <format>` | `text` (the default) or `json`, for the tools (the Test panel of VS Code, the AI assistants) |

Then come the **examples of the documentation comments** ([grammar.md](grammar.md), "Examples in the documentation"),
each one a program of its own, in its own VM, with the same permissions: `example of area`, `example 2 of area`;
their functions, for `--only` and the JSON, are `example:area`, `example:area#2`, `example:Point::length`. An example passes
when it compiles, ends without an error, and gives the values and the output it declares; the errors point to its line in the
comment. A file given by itself runs also the examples of the modules it imports; in a directory each file runs its own.
A file that has only examples is not run by itself, but the examples import it, which runs its top-level code. The
warnings of the examples are not shown. The examples of the `.ikui` files are not run.

```
$ ikizama-dev test geometry.iki
geometry.iki
  FAILED  example of `area`

  --- example of `area` (geometry.iki:2)
  error[E0527]: the example does not give this value
    left: 6
    right: 5
   --> geometry.iki:3:4
    |
  3 | // geometry::area(2.0, 3.0); // => 5.0
    |    ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
  ...
```

The snapshots of a file that no test compared are reported (only when every test ran), never deleted. The exit code is
0 when every test passed, 1 when a file does not compile, 2 when a test failed or was an error or a program stopped before
its tests.

`--format=json` prints one object (`--list` too, without outcomes and counts):

```json
{"files": [{"file": "tests.iki", "error": null, "output": "printed by the top-level code\n",
            "tests": [{"name": "adds the numbers", "function": "adds", "file": "tests.iki", "line": 12, "column": 5,
                       "outcome": "failed",
                       "error": {"kind": "runtime", "code": "E0527", "message": "assertion `...` failed",
                                 "text": "the error as the text output shows it", "file": "tests.iki", "line": 14,
                                 "column": 5},
                       "output": "printed by the test\n", "writtenSnapshots": []}],
            "skipped": 0, "unusedSnapshots": []}],
 "passed": 0, "failed": 1, "errors": 0}
```

`outcome` is `passed`, `failed` or `error`; `error` of a test is where the error happened (`file`, `line`, `column`,
1-based, when known), of a file its compilation errors or the error that stopped its top-level code (`kind`: `compile`,
`link`, `runtime`, `usage`, `exit`; `text` is the rendered diagnostics).

The applications of the GUI library have the same command, `ikizama-gui test`, with the same report
([gui/docs/testing.md](../../gui/docs/testing.md)): its tests also have `artifacts`, the files left by a failure, and
`notes`, when there are.

### Formatting

`ikizama-dev fmt` gives the code one layout, the same for everybody, as `gofmt` and `rustfmt` do: there is nothing
to configure but the width of the lines and of the indentation.

```
ikizama-dev fmt [--check] [--width <columns>] [--indent <spaces>] [--components] <file|directory|->...
```

- the files are rewritten in place (a file already formatted is not touched); a directory stands for its `.iki` and
  `.ikui` files and those of its subdirectories; `-` reads the source from stdin and writes it formatted on stdout
  (`--components`: it is a `.ikui` file);
- `--check` changes nothing: it prints the files that are not formatted, one per line, and ends with 1 when there is one
  (for the CI of a project: `ikizama-dev fmt --check .`);
- `--width` is the longest line, 120 columns by default (a wide character, as in `日本語`, counts two); `--indent` the
  spaces of a level, 4 by default;
- a file with syntax errors is never changed: its errors are reported and the exit code is 1.

The formatter changes only the spaces and the line breaks: the tokens and the comments stay as they are, in their order
(the text of the strings, of the numbers and of the comments too). It checks this on every file it writes (the text it
made, scanned again, gives the same tokens and comments; the same syntax tree in the debug builds): if it ever did not,
it would be a bug of the formatter, reported with the exit code 101, and the file would not be changed. Formatting a
formatted file changes nothing.

The layout:

- four spaces of indentation, a statement per line; the declarations and the statements keep the empty lines between
  them, at most one, none at the start or the end of a block;
- `{` at the end of the line, `else`, `elif`, `catch` and `finally` on the line after the `}`;
- spaces around the binary operators, `=` and `=>`, after `,`, around the `:` of a declaration (`x : int`, also in
  `<T : ordered>`), none in `name: value` (named arguments, maps, fields of a pattern) and in `list<int>`, `x?`, `a::b`,
  `p.x`, `f(x)`;
- what fits in the width stays on one line; otherwise a call, a list, a map, a tuple or the parameters of a function
  put each item on its own line, indented, and the closing bracket on a line of its own; a chain of operators breaks
  after each operator; a chain of three or more method calls (`xs.filter(...).map(...).join(...)`) before each `.`;
  a value after `=` or `return` moves to the next line when that is enough; an `if` used as a value puts each branch
  on its own line, with its value;
- a trailing comma keeps a list, a map, a `match`, an `enum` or the arguments of a call on several lines (one item per
  line) even when they would fit on one: it is the way to ask for that layout;
- a lambda with a block as an argument stays on the line of the call, its block indented from that line;
- a `match` statement, a class, a namespace and a block always have one item per line; a `match` expression and an
  `enum` stay on one line when they fit;
- in a component (`.ikui`), a member per line; an object, a handler, a repeater and a condition written on one line
  stay there while they fit (`ui::Text { text: name; }`, `onClicked { count += 1; }`), and one written on several lines
  has one member (or statement) per line;
- attributes (`#[test]`) go on their own line, before the declaration (on the line of a value of an enum);
- the comments stay where they are: on a line of their own, after code on its line, or inside a line (`/* ... */`);
  the `//` comments at the end of consecutive lines are aligned one space after the longest of those lines;
- the line breaks are those of the source (`\r\n` when its first line ends so); a multi-line string `"""..."""` is kept
  as it is (its value depends on the indentation of its closing line).

The language server formats too (documents and selections, below), and the CTest `e2e_format_examples` checks that
`examples/` is formatted; the examples of [guide.md](guide.md) are checked by the test `GuideTests`.

### Asking about a program

What the editors know of a program, for who has none: a script, an assistant that works in a shell.

```
ikizama-dev query [options] <question> <file>:<line>:<column>
ikizama-dev query [options] <question> <file> <name>
ikizama-dev query [options] symbols <file>
ikizama-dev query [options] outline <file.iki|.ikui|library.ikl|library>
```

| Question | |
|---|---|
| `type` | the type of the expression at a place (in a branch of an `is`, the one that is left there), or of a name |
| `definition` | what a name is, where it is declared, and its documentation; a name of a library has no place: `library io: fun ...` |
| `references` | every place where a name is declared, read or written, in the file and in the modules it imports |
| `members` | the members of the type of an expression, or of a class, an enum, a namespace, a module or a library by its name; after a `.`, the ones that can be written there |
| `signature` | how the function whose arguments are at a place is called, with the argument that is there; or the one of a name |
| `visible` | the names that can be written at a place, the nearest first |
| `symbols` | the declarations of the file, nested |
| `outline` | the interface of a module, without the bodies: see below |

```
$ ikizama-dev query type main.iki:21:25
main.iki:21:25: Point
$ ikizama-dev query definition main.iki geo::area
geo.iki:4:12: fun area(w : real, h : real) : real
    // The area of a rectangle.
$ ikizama-dev query references main.iki Point.x
main.iki:7:16: declaration: public var x : real = 0.0;
main.iki:21:27: read: const total = geo::area(p.x, 2.0);
```

Lines and columns are the ones of the diagnostics: from 1, the columns in characters. Instead of a place, a **name** as the
top level of the file can write it: `area`, `geo::area` (of a namespace, a module, a library), `Point.length` (a member), or a
type and its members, `'list<int>.push'`.

The program is compiled with its modules, its libraries (`--lib-path`, `--natives`: as `ikizamac`) and, for a file of a
[project](projects.md), as its target is, with the libraries of the project from their sources (nothing is downloaded). The
answers are the ones of the [language server](#ikizama-lsp). A program with errors is answered about too: a note on stderr says
how many it has, since the answer can be incomplete. The files that import the one asked about are not read: `references` does
not know the uses in them.

`outline` writes the declarations that a file exports (`--all`: every declaration, and the private members of the classes)
with their types, the values of the enums, the attributes and the documentation, in the syntax of Ikizama with a `;` in place
of the bodies and `...` for the values that are not known. Of a compiled library (a `.ikl` file, or its name, looked for as
an `import` does; in the folder of a project, also its libraries) it writes what a program can import, and of a library of
the language what [stdlib.md](stdlib.md) describes: `ikizama-dev query outline strings`.

```
$ ikizama-dev query outline geo.iki
// The area of a rectangle.
export fun area(w : real, h : real) : real;

export class Shape {
    public var size : int;
}
```

Options: `--json`; `--all` (`outline`, and `members`: also the ones that are not public); `--lib-path`, `--natives`, `--color`.
The exit code is 0 when there is an answer, 1 when there is none (no name there, a place outside the file, an unknown name or
library: the reason is on stderr), 3 for a `.ikl` file that is not valid, 64 and 66 as [below](#exit-codes).

With `--json` the answer, or the reason why there is none, is one JSON object on one line of stdout:

```json
{"query":"definition","target":"main.iki","name":"geo::area","errors":0,
 "answer":{"name":"area","qualifiedName":"area","kind":"function","signature":"fun area(w : real, h : real) : real",
           "type":"(real, real) -> real","documentation":"The area of a rectangle.","exported":true,
           "signatures":[{"label":"area(w : real, h : real) : real","returns":"real",
                          "parameters":[{"name":"w","type":"real"},{"name":"h","type":"real"}]}],
           "file":"geo.iki","range":{"start":{"line":3,"character":11},"end":{"line":3,"character":15}}}}
```

| Member | |
|---|---|
| `query`, `target`, `line`, `column`, `name` | the question as it was asked (1-based) |
| `errors` | the errors of the program; `projectError`: the one of its project file, when it has one |
| `answer` | see below; `null` when there is none, and `message` says why |

A **place** is the members `file` and `range`, as in the [diagnostics](#diagnostics-as-json): 0-based, in UTF-16 code units.
The file asked about is written as it was given, the others relative to the current folder (absolute when the given one is).

| Question | `answer` |
|---|---|
| `type` | `type`; its place; `value`, for a number whose decimal value is not the text written |
| `definition` | a symbol |
| `references` | `symbol`, and `references`: each a place with its `role` (`declaration`, `read`, `write`) and the `line` of the source |
| `members` | `members`, a list of symbols, and the `type` that has them, when it is one |
| `signature` | `signatures`; inside a call also `activeSignature` and `activeParameter`, indexes from 0 |
| `visible` | a list of symbols, whose `name` is the one that can be written |
| `symbols` | a list of `name`, `kind`, `type`, `range` (the whole declaration), `selectionRange` (its name), `children` |
| `outline` | `kind` (`file`, `library`: a compiled one, `native`), `name`, and `declarations`, a list of symbols whose `members` are symbols |

A **symbol** has its `name`, `qualifiedName`, `kind` (`function`, `method`, `variable`, `constant`, `parameter`, `field`, `class`,
`enum`, `typeAlias`, `typeParameter`, `namespace`, `module`, `library`, `alias`, `label`; in the components `component`,
`property`, `signal`, `object`) and `signature`, its declaration as the hover of the editors shows it. When there is something
to say, also: its place, `type`, `value` (of a constant), `library` (the one that declares it), `documentation`, `deprecated`,
`base`, `exported`, `static`, `abstract`, `derives`, `implements`, `attributes`, `signatures` (one per overload: `label`,
`parameters` with `name`, `type` and `default`, `returns`, `documentation`), and of a member `from` (the class that declares it),
`readOnly` and `visibility` (`private` or `protected`).

The JSON is stable from the 1.0 on, in every 1.x: members can be added, not changed nor removed. The text is for people: it can change.

### Debugging from the command line

The debugger for who cannot stop in front of a program (an assistant that works in a shell, a script, a CI job), instead of a
`println` to add and then to take away. The program never waits: what is asked for is written on stderr while it runs, its
own output stays on stdout.

```
ikizama-dev run --break "12:i > 100" main.iki              the variables and the stack when the line is reached
ikizama-dev run --print "shapes.iki:30=area / 2" main.iki  the value of an expression
ikizama-dev run --trace-calls=fib,Point::length main.iki   the calls, with the arguments and the values
ikizama-dev run --on-error main.iki                        the variables of every function at the error that ends it
```

| Option | |
|---|---|
| `--break [<file>:]<line>[:<condition>]` | each time the line is reached, before it runs, and the condition (an expression of the program, a `bool`) is true |
| `--print [<file>:]<line>=<expression>` | the same, with the value of one expression; one that fails while the program runs is written with its error, and the program goes on |
| `--trace-calls[=<f,g>]` | the calls of the functions with these names (`area`, `geometry::area`, `Point::length`), or of every function written in Ikizama; the names only after `=`. Not the generators, which run when their values are asked for |
| `--trace-depth <n>` | the traced calls written inside one another (default 10) |
| `--on-error` | not for an error that a `catch` handles |
| `--debug-limit <n>` | how many times each point and each function is written (default 20); at the end, how many times it was reached |
| `--debug-format text\|json` | text (the default), or a JSON object for each line |

They can be given together, the first three more than once. Without a file the line is in the file given to the command; a file
of the program can be named by the end of its path. A line with several statements is reached once for each of them; the
closing brace of a function is reached when it returns. The `}` of a loop, a line without a statement, a condition or an
expression that does not compile there, a function that does not exist are errors **before the program runs** (exit code 64). The
other exit codes, the limits (`--timeout` does not count the time in which the debugger writes), the permissions and `--errors-format` are the ones of `run`; the profiles cannot be
taken together with the debugger.

```text
[break] main.iki:32 (hit 1): total += i;
  total: int = 0
  i: int = 1
  at main.iki:32:5 in <script>
[print] main.iki:33: total * 10 = 10
[call] fib(n: 2) from main.iki:36:21
[call]   fib(n: 1) from main.iki:21:12
[return]   fib = 1
```

With `--debug-format=json` each event is an object on a line of its own; `file` and `range` are the ones of the
[diagnostics](#diagnostics-as-json) (lines and characters from 0), a variable is `{"name":...,"type":...,"value":...}`, its value as text:

| `event` | Members |
|---|---|
| `break` | `point` (`main.iki:32`), `hit` (from 1), `variables`, `trace` (as in the [runtime errors](#runtime-errors-as-json); a deep one has `{"omitted":<n>}` in the middle) |
| `print` | `point`, `hit`, `file` and `range`, `expression`, and `type` and `value`, or `error` |
| `call` | `function`, `depth` (from 1), `file` and `range` of the call, `arguments` (`this` too) |
| `return` | `function`, `depth`, `type` and `value` when it returns one, `failed`: `true` when an error ended it |
| `error` | `code`, `message`, `trace`, each function with its `variables` |
| `warning` | `message`: a condition that failed while the program ran |
| `end` | `points` (`point`, `hits`, `written`) and, with `--trace-calls`, `functions` (`function`, `calls`): always the last, unless the process was stopped |

The JSON is stable from the 1.0 on, in every 1.x, as the one of the errors. The text can change.

## `ikizama-build`

```
ikizama-build build [targets...]
ikizama-build run [target] [-- args...]
ikizama-build test [targets...] [-- args...]
ikizama-build package [targets...]
ikizama-build update [names...]
ikizama-build clean
ikizama-build describe [--json]
ikizama-build init [folder]
```

The projects, declared by a file `project.iki`; the commands and the module `build` are described in
[projects.md](projects.md).

| Option | |
|---|---|
| `--project <path>` | the project file, or its folder; default: the nearest `project.iki`, in the current folder or above it |
| `-j <n>`, `--jobs <n>` | how many targets are compiled at the same time (default: the number of processors) |
| `--lib-path <dir>` | where the compiled libraries that are not of the project are looked for (repeatable), before `IKIZAMA_PATH` and `lib/ikizama` of the installation |
| `--natives <path>`, `--no-debug-info`, `--color <when>`, `-W`, `-A` | as for `ikizamac` |
| `--filter <text>`, `--only <function>`, `--list`, `--format <text\|json>`, `--bless` | `test`: as for `ikizama-dev test` |
| `--allow-read`, ... | `run` and `test`: see [Permissions](#permissions); `package`: the ones that the program will always have. A project file cannot grant them |
| `--deterministic`, `--now <instant>`, `--seed <n>` | `run` and `test`: see [Deterministic runs](#deterministic-runs) |
| `--max-steps <n>`, `--max-memory <size>`, `--timeout <seconds>` | `run` and `test`: see [Limits](#limits) |
| `--profile <file>`, `--profile-calls`, `--profile-interval <ms>` | `run` and `test`: see [The profile of the time](#the-profile-of-the-time) |
| `--profile-memory <file>`, `--profile-live <file>` | `run` and `test`: see [The profile of the memory](#the-profile-of-the-memory) |
| `--runtime <file>` | `package`: the VM put in the package, the executable `ikizama` of the same version (default: the one beside this tool) |
| `--json` | `describe`: the project as JSON |
| `-h`, `--help` / `--version` | |

The projects of git repositories are downloaded with the command `git` into the folder of the environment variable
`IKIZAMA_CACHE` (default: the cache folder of the user).

## Permissions

A program run by `ikizama` or `ikizama-dev run` reaches the disk, the environment variables, the network and other
processes only through the functions of the standard library, and only when the command line grants it (as in
Deno): **nothing is granted by default**, so a program written by someone else (an AI assistant, a script downloaded)
can run without risks. The console (stdout, stderr, stdin) needs no permission.

| Option | Grants |
|---|---|
| `--allow-read[=<paths>]` | reading files and folders: all of them, or only these files and folders (each with everything below it) |
| `--allow-write[=<paths>]` | writing, creating and removing files and folders: everywhere, or only in these |
| `--allow-env[=<names>]` | reading the environment variables: all of them, or only these (on Windows the case of the names does not count) |
| `--allow-net[=<hosts>]` | the network: everywhere, or only these hosts (`example.com`: any port; `example.com:443`; `[::1]:8080`) |
| `--allow-run[=<programs>]` | starting other programs: all of them, or only these (by name, as the program writes it) |
| `--allow-all` | all of the above |

The lists are separated by commas; an option can be repeated (the grants add up). The paths are relative to the current
directory; they are made absolute, normalized and their symbolic links resolved when the option is read, and so is the
path a program uses before it is checked: `data/../secret` or a link inside `data` that points outside do not reach
outside `--allow-read=data`. `--allow-read` does not grant writing.

A function that needs a permission that was not granted returns the `error` E0518 (`T | error`; a runtime error for
the few that cannot return an error), with the option that grants it in the message, and does nothing:

```text
read access to "notes.txt" is not allowed: grant it with --allow-read=/home/me/notes.txt
```

The permissions belong to the run, not to the compilation: the same `.ikb` runs with different permissions. The
debugger takes them in the `permissions` argument of `launch` ([`ikizama-dap`](#ikizama-dap)); an application that
embeds the VM sets its own ([embedding.md](embedding.md), "Limits and sandbox"). [stdlib.md](stdlib.md) gives the
permission of each function.

## Deterministic runs

With `--deterministic` `ikizama`, `ikizama-dev run` and `test`, `ikizama-build run` and `test` give a program the same
world every time: with the same arguments, input and files it prints the same output and fails in the same place, today or
in a year, here or in a CI. A mistake found once can be looked at again, and a test does not depend on the day it runs.

```
ikizama-dev run --deterministic --now 2028-02-29T23:59:00Z --seed 7 report.iki
```

| What | In a deterministic run |
|---|---|
| `time::now()`, `Date::today()`, `DateTime::now()` | start from `--now` (default `2026-01-01T00:00:00Z`) and move with the program, a microsecond for each loop iteration and call: a loop that waits for a time ends |
| `time::sleep()` | moves the time without waiting |
| `time::clock()`, `time::measure()` | start from 0 and move in the same way: they count the work of the program, they do not measure its speed |
| the zone `"local"`, `time::localZone()` | UTC |
| `uuid::v4()`, `v7()`, `v1()`, `v6()`, `bytes::random()` | from the seed (`--seed`, an integer from 0, default 0) and the time above: anyone can guess them |
| `math::Random(seed)` | as always, the same numbers for the same seed; a seed taken from `time::now()` is the same too |
| `os::env(name)` | `none`, but for the variables named one by one, `--allow-env=HOME,LANG`; `--allow-env` and `--allow-all` alone let the program ask and find nothing |

`--now` takes a day (`2026-01-01`, its midnight in UTC) or a day and a time with `Z` or a distance from UTC
(`2026-01-01T09:30:00+01:00`). With `test` each test starts from the time and the random numbers that the top-level code of
its file left, whatever tests ran before it: `--only` gives what the whole file gives.

Some things are the same in every run without any option: the order of maps and sets (the one of insertion), the one of
`fs::list()` (by name), the moment when the objects are collected.

What is **not** covered:

- the files, the standard input and the arguments: they are the input of the run, to be kept with it;
- what names the computer: `os::platform()`, `os::currentDirectory()`, `os::homeDirectory()`, `os::tempDirectory()`, the texts of the errors of
  the system;
- the differences between platforms and versions of Ikizama: the last digit of `math::sin` and the like, the value of a
  derived `hash()`, the zones and the languages known by ICU, how deep a recursion inside the VM can go before E0502 (it
  depends on the stack of the system), when `--gc-stats` or a memory limit see a collection;
- the native functions of an application, unless they ask `NativeContext::determinism()`.

## Limits

A program that was just written may never end, or fill the memory. `ikizama`, `ikizama-dev run` and `test`,
`ikizama-build run` and `test` stop it at a limit (none by default):

| Option | Stops the program | Error |
|---|---|---|
| `--max-steps <n>` | after `n` loop iterations and calls: always in the same place, on every computer | E0504 |
| `--max-memory <size>` | when its objects use more memory than this, in bytes or with `K`, `M` or `G` (`64M`, `1G`; units of 1024). The size is approximate and counts what the program holds, not the whole process | E0506 |
| `--timeout <seconds>` | when it has run for longer than this, in real time (also `0.5`); the compilation of `ikizama-dev run` does not count | E0507 |

```
$ ikizama-dev run --timeout 5 endless.iki
error[E0507]: time limit exceeded: the program ran for more than 5 seconds
 --> endless.iki:8
  |
8 |         n = (n + 1) % 1000;
  |
  = note: stack trace (innermost call first):
            at spin (endless.iki:8)
            at <script> (endless.iki:13)
```

It is a runtime error, with the stack trace that says where the program was, and an exit code of its own, **5**. A `catch`
does not stop the steps nor the time, and the `finally` blocks do not run; the memory can be caught, as for an
application ([errors.md](errors.md), E0506): a program that lets go of its data goes on.

The time is looked at when the program begins a loop iteration or a call, and by the functions of the library that may
work or wait for long (`regex`, `time::sleep`). A program inside another function that does not come back, such as
`io::readLine()` with an input that never ends, is given a second more, then the whole process ends: the same error and exit code,
without the place in the program.

With `test` the limits are of each test (and of the top-level code of each file, and of each example): a test above one is
an `error`, the others run, and the exit code is 2 as for every test that does not pass. There a function that does not
come back is waited for.

The debugger takes `maxSteps`, `maxMemory` and `timeout` in `launch` ([`ikizama-dap`](#ikizama-dap)); an application that
embeds the VM has its own limits ([embedding.md](embedding.md), "Limits and sandbox"). The programs made by
`ikizama-build package` have none.

## The profile of the time

`--profile <file>` of `ikizama`, `ikizama-dev run` and `test`, `ikizama-build run` and `test` tells where a program
spends its time. The file is a `.cpuprofile`, which VS Code opens by itself (the table of the functions and the tree of the
calls; the flame graph with the extension `ms-vscode.vscode-js-profile-flame`), as the developer tools of Chrome do; a
summary goes to stderr:

```
$ ikizama-dev run --profile report.cpuprofile report.iki
profile: 83.7 ms at work, 20.3 ms waiting, 105 samples

      self             total           function
   83.0 ms  99.2%    83.0 ms  99.2%  busy  report.iki:6
    0.7 ms   0.8%    83.7 ms 100.0%  <script>  report.iki:1

      self             total           line
   53.0 ms  63.3%    53.0 ms  63.3%  report.iki:8
   30.1 ms  35.9%    30.1 ms  35.9%  report.iki:7
    0.0 ms   0.0%    83.0 ms  99.2%  report.iki:15

   waiting  function
   20.3 ms  time::sleep  report.iki:16

written to report.cpuprofile
```

`self` is the time of the function (or of the line) itself, `total` also the time of what it calls; a recursive function is
counted once. The first ten of each are listed, the file has them all. The time is the one of the clock. What the program
only waits for (`time::sleep`, `io::readLine`, `io::input`, `io::readAll`) is kept apart, under `(waiting)` in the tree of the
calls, and is not in the percentages.

| Option | |
|---|---|
| `--profile <file>` | writes the profile. Also when the program stops with a runtime error, above a [limit](#limits) or with `os::exit`; not when the process has to be ended inside a function that does not come back |
| `--profile-interval <ms>` | the time between two samples, from 0.01 to 1000 (default 1) |
| `--profile-calls` | measures every call instead of taking samples: the summary has the exact number of calls, but the program is slower, and the small functions look slower than they are |

The stack of the calls is recorded at every interval, with the time that has passed since the sample before: a function that
takes less than a few intervals in all may not be there. An application that calls many short functions of the program (the
bindings of an interface) gets a sample at each interval of their time together. The samples also name what is not a
function of the program: the functions of the library (`regex::Regex.findAll`), the operations of the containers
(`list.sort`), `(garbage collector)`, `(application)` for the code of an application that embeds the VM. The time of a
generator goes to who asks for its values. Of a stack deeper than 256 calls the middle is left out, `(...)`. With `test` the
profile is of all the tests together, without the examples of the documentation.

Without `--profile` a program runs at its full speed. With it the sampling costs about 2–4%; programs that allocate a lot lose up to
about 15%, because the memory allocator of some systems is slower in a process with two threads. On Windows the
interval is at least the one of the timer of the system, about 15 ms: fewer samples, with the right times.

The member `ikizama` of the file, which the viewers ignore, is the whole summary, for the tools (the times beside the lines
in VS Code come from it). The times are integers in microseconds, the lines start from 1:

| Member | |
|---|---|
| `version` | 1 |
| `mode` | `"samples"`, or `"calls"` with `--profile-calls` |
| `time`, `waiting` | the time at work and the time of the waits |
| `interval`, `samples` | with `"samples"`: the interval and the number of samples |
| `files` | the source files: `name` (as in the messages) and `path` (absolute, empty when it is not known) |
| `functions` | `name`, `kind` (`script`, `function`, `native`, `container`, `collector`, `host`, `cut`), `file` (an index of `files`) and `line` of its declaration when they are known, `self`, `total`, with `"calls"` also `calls`; the largest `self` first |
| `lines` | `file`, `line`, `self`, `total` |
| `waits` | `name` of the function that waited, `file` and `line` of who called it, `time` |
| `frames` | Only of an application of the GUI, its frames: see [gui/docs/tools.md](../../gui/docs/tools.md#the-profile-of-an-application) |

`ikizama-gui` has the same options for the applications of the GUI, with the frames of their windows
([gui/docs/tools.md](../../gui/docs/tools.md#the-profile-of-an-application)). An application profiles its scripts with `Vm::startProfile()` ([embedding.md](embedding.md), "Profiling").

## The profile of the memory

`--profile-memory <file>`, on the same commands and also together with `--profile`, tells who allocates the memory of a
program, how much is in use in the time and the work of the garbage collector. The file is a `.heapprofile`, which VS Code opens by itself
(the functions by the bytes they allocated), as the developer tools of Chrome do; a summary goes to stderr:

```
$ ikizama-dev run --profile-memory report.heapprofile report.iki
memory: 55.6 MB at most (after 3383 ms), 19.7 MB at the end, 479.7 MB allocated in 3504 ms
garbage collector: 1130 ms in 39 cycles, the longest pause 4.8 ms

   allocated          at the peak  at the end  line
    401.2 MB  83.6%      29.8 MB         0 B  report.iki:12
     44.1 MB   9.2%      14.4 MB     11.2 MB  report.iki:19
     34.3 MB   7.2%      11.4 MB      8.5 MB  report.iki:6
...
```

The same follows by function and by type (`list<int>`, `Point`, `string`). `allocated` is everything that was allocated there, also what is
gone since: what makes the garbage collector work. `at the peak` is what was in use when the program used the most memory, `at the
end` what was still in use after a last collection (after a runtime error, before the functions go). The memory is the one of the objects of
the program (strings, containers, instances, ...), not the one of the process.

A line and its functions are recorded once every 64 KB allocated, on average: the amounts are estimates, good for what
allocates a lot, and what allocates little may not be there. The growth of a container counts where it grows. The
memory in use in the time and the peak are exact. With it alone, programs lose a few percent of their speed, more when they allocate a lot; without it, nothing.

**While the program runs**: `--profile-live <file>`, with one or both of the others, appends to a file a line of JSON about every
half second, with the profile so far. It is for the editors, which draw it: `version`, `files`; `time` with `--profile` (`time`,
`waiting`, the first `functions` and `lines`); `memory` with `--profile-memory` (`duration`, `allocated`, `peak`, the first `lines` and
`types`, each with `allocated`, `peak`, `end`: here what is in use now) and `points`, only the new ones. In VS Code **Profile File** opens a
panel that follows the program this way.

The member `ikizama` of the `.heapprofile` is the whole profile. Times are in microseconds, lines start from 1; what has many entries is written by
columns (`{"time": [...], "bytes": [...]}`), an entry being the values at the same index:

| Member | |
|---|---|
| `version`, `mode` | 1, `"memory"` |
| `interval` | the bytes between two samples |
| `duration`, `allocated`, `end` | how long the program ran, the bytes allocated, the ones in use at the end |
| `peak` | `time`, `bytes` |
| `collector` | `time`, the longest `pause`, the `cycles` |
| `files`, `functions` | as in the profile of the time |
| `types` | the names of the types |
| `byLine`, `byFunction`, `byType` | the summary: `allocated`, `peak`, `end` of each `file` and `line`, `function` (an index of `functions`), `type` (a name) |
| `step`, `points` | the memory in the time, a point every `step` where something happened: `time`, `bytes` in use at its end, the `most` in it, `allocated`, the time of the `collector`, its longest `pause`, the `cycles` that ended |
| `nodes` | the tree of the calls: `function`, `parent` (−1: none), `line` |
| `allocations` | the samples: the `time`, when it was `freed` (−1: in use at the end), the `node`, the `type` (indexes), the `bytes` it stands for |

An application records it with `ProfileOptions::memoryInterval` ([embedding.md](embedding.md), "Profiling"); the debugger while a
program is debugged ([`ikizama-dap`](#ikizama-dap), `memory`).

## `ikizama-lsp`

```
ikizama-lsp [--lib-path <dir>]... [--natives <path>]...
```

The language server of Ikizama: it speaks the [Language Server Protocol](https://microsoft.github.io/language-server-protocol/)
3.17 on stdin and stdout (JSON-RPC messages with `Content-Length` headers), started by the editor; `--stdio` is
accepted and ignored. Any editor with an LSP client can use it (VS Code, Neovim, Helix, Zed, ...): give it the command
`ikizama-lsp` for the files `*.iki` and `*.ikui`. Positions are counted in UTF-16 code units, as LSP requires. `--natives` as for
`ikizamac`: the modules of an application, with the documentation of their declarations in hover, completion and
signature help; a file that cannot be read is reported in the log of the client.

Every open document is compiled as the main file of a program (its modules are read from the open documents, else from
the disk) after a pause of the typing (250 ms); a change cancels the compilation in progress. The semantic model of the
compiler (docs: `semanticmodel.h`) answers the requests, also while the code is incomplete. The trees of the files that
did not change are reused between compilations.

| Feature | |
|---|---|
| diagnostics | errors and warnings of the open documents, and of the modules they import that are not open; the code links to the [catalog](errors.md); the secondary labels are related information; while a document has syntax errors, the diagnostics of its modules stay as they were |
| completion | after `p.` the fields and methods (classes, lists, maps); after `geo::` the members of a namespace, module (exported only) or library; else the names visible at the position and the keywords; after `import "` the `.iki` and `.ikui` files and the directories; in a component, see below |
| hover | the declaration of the name (`fun area(w : real, h : real = 1.0) : real`, every overload of a native function) with its documentation (the `//` comments before the declaration, or after it on its line); else the type of the expression |
| definition, references, highlights | also through the modules of the program and the names of classes in the types; the definition of a module is its file |
| symbols | the structure of a document (namespaces, classes with fields and methods, functions, variables); the symbols of the workspace (`Ctrl+T`), searched in the `.iki` and `.ikui` files of the workspace folders |
| signature help | the parameters of the called function, the one being typed active; every overload of a native function |
| rename | the declaration and every use in the program (modules included); refused for the names of libraries, for a module named by its file, for invalid names, for a name declared in the same scope (E0201) and when a use would find another declaration |
| semantic tokens | namespaces, classes, functions, methods, variables (constants `readonly`), parameters, fields; `declaration` and `defaultLibrary` modifiers |
| inlay hints | the type of the variables declared without one (`var x = 1` shows `: int`) |
| code actions | the fixes of the diagnostics ([catalog](errors.md#fixes)), also in several files: the safe ones are preferred (`isPreferred`), the others proposed. They are also in the `data` of the diagnostics published (`fixes`: `title`, `safety`, `changes` as in a `WorkspaceEdit`). `source.fixAll.ikizama`, only when it is asked for: every safe fix of the file, as `ikizamac --fix` |
| formatting | the document, or the lines of a selection, laid out as `ikizama-dev fmt` does: the edits change only the lines that differ; nothing while the document has syntax errors. The width and the indentation come from the `initializationOptions` of the client, `{"format": {"width": 100, "indent": 4}}` (120 and 4 by default); the `tabSize` of the request is not used, so the layout is the same in every editor |

The files of a **project** ([projects.md](projects.md#in-the-editor)) are compiled as their target is: with the
libraries of the project from their sources, all the files of a library together; `--lib-path` then gives only the
libraries that are not of the project, and the ones next to the file are not looked for. The project file is analyzed
with the module `build` and evaluated, without downloading anything.

In the **components** (`.ikui` files; compiled with the declarations of the module of their items, `--natives`, and
with the libraries of its controls, `--lib-path`):

- completion where a member of an object goes: its properties (not the ones it already gives), its groups (`anchors.`),
  its handlers (of the signals, of the items; the ones of the changes, `onWidthChanged`, once `on` is written), `id`,
  the classes that can be objects and the libraries that have some; in the component itself also its declarations
  (`property`, `signal`, `fun`). They are snippets when the client has them (`width: $0;`). After `for (...)`, `if (...)`
  and `ui::` only the objects. In a value: the values of the enum first when the property is of an enum, the members of
  the component by their names, `self` and `parent`; in `#[container(`, the objects of the component;
- hover, definition, references and highlights of the properties, the signals and the objects (`id`), also from the name
  of a handler (`onOpened` is the signal `opened`, `onTitleChanged` the property `title`) and from `#[container(...)]`;
- rename of a property or of a signal with its handlers, refused when the new name would be found elsewhere (a parameter
  of a handler, a name of the file) or is the one of a handler;
- the structure of a component is its declarations and the tree of its objects.

Besides the protocol, the request `ikizama/tests` (for the Test panel of the editors) gives the `#[test]` functions of
a document, of the file and of its namespaces, in source order: `{"textDocument": {"uri": ...}}` →
`[{"name": "double of zero", "function": "more::zero", "range": ..., "selectionRange": ...}]` (`name` is the one of
`#[test("...")]`, else the function; `range` from the attribute to the end of the body, `selectionRange` the name). They
are read from the syntax tree, so the tests of a file with errors elsewhere are listed.

The request `ikizama/project` gives the project of a document, `null` without one: `{"textDocument": {"uri": ...}}` →
`{"file": ..., "name": "shapes", "version": "0.1.0", "targets": [{"name": "app", "kind": "executable", "sources": [...]}]}`
(URIs; `kind` is `library`, `executable` or `test`; the targets of the projects that it uses are left out). While the
project file has errors there is `error`, with the project as it was, if it ever was valid.

The request `ikizama/fixAll` gives every safe fix of a document, `{"textDocument": {"uri": ...}}`, or without parameters of
all the files of the workspace, open or not: `{"fixed": 6, "files": 3, "edit": {"changes": ...}}` (how many problems, in how many
files, and the `WorkspaceEdit` that the editor applies).

The requests `ikui/designer/model`, `ikui/designer/properties`, `ikui/designer/palette` and `ikui/designer/apply` are
for the visual editor of the components of the GUI (the capability `"experimental": {"ikuiDesigner": 1}`): the objects of
a `.ikui` document, the properties of one of them with their metadata, the classes that can be objects there, and an
operation of the editor (insert, move, give a value, ...) as a `WorkspaceEdit` of the lines that change, refused when what
it makes does not compile. They are described in [gui/docs/designer.md](../../gui/docs/designer.md).

Not supported yet: the uses in the files that import a module but are not open (references and rename see the open
documents and the modules they import).

## `ikizama-dap`

```
ikizama-dap [--lib-path <dir>]... [--natives <path>]... [-W <code>|error]... [-A <code>]...
```

`--natives` as for `ikizamac`: the program compiles, and stops at the first call of a function that is only
declared (E0516). An application debugs its scripts with its own modules through its own runner, built on the same
session ([embedding.md](embedding.md), "Declarations of the native modules").

The debug adapter of Ikizama: it speaks the [Debug Adapter Protocol](https://microsoft.github.io/debug-adapter-protocol/)
on stdin and stdout (messages with `Content-Length` headers), started by the editor for each debug session. It is
built on the debugger of the embedding API ([embedding.md](embedding.md), "Debugging"). The VS Code extension starts it
(`F5` on a `.iki` file); another editor with a DAP client (Neovim with nvim-dap, Helix, Zed, ...) gives it the command
`ikizama-dap` and a `launch` request.

The `launch` request compiles the program (its errors go to the debug console, and the launch fails) with the
arguments:

| Argument | |
|---|---|
| `program` | the `.iki` file to debug; this or `target` is required |
| `target` | an executable of a [project](projects.md), instead of `program`: the libraries that it uses are built first (their errors go to the debug console, and the launch fails) |
| `project` | with `target`: the folder of the project, or its `project.iki` (default: the nearest one, from the current directory of the adapter) |
| `stopOnEntry` | stop at the first statement (default `false`) |
| `libPaths` | directories of the compiled libraries (`.ikl`) that the program imports, after the directory of the program (not with `target`) and before `--lib-path` |
| `args` | the arguments of the program, strings (`os::args()`) |
| `permissions` | what the program may access, as the options of `ikizama-dev run`: `["--allow-read=data", "--allow-env"]` (nothing by default; relative paths are relative to the current directory of the adapter; [Permissions](#permissions)) |
| `deterministic`, `now`, `seed` | `true`: a [deterministic run](#deterministic-runs), which starts at the instant `now` (a string, as `--now`) with the `seed` (a number); the expressions evaluated by the debugger do not move its time nor its random numbers |
| `maxSteps`, `maxMemory`, `timeout` | the [limits](#limits) of the program: a number of steps, a size (`"64M"`, or a number of bytes), a number of seconds, without the ones the program is paused for. The program stops at the error, as at every uncaught one. An expression evaluated has the steps of `maxSteps` for itself |
| `memory` | `true`: the memory of the program is recorded, see below (default `false`) |

The program runs after `configurationDone`, in one thread (`threads` answers one, `main`); what it prints goes to the
debug console (`output` events, category `stdout`, and `stderr` for `io::eprint`); it has no standard input
(`io::readLine()` is `none`). The session ends with the program (`exited` with the exit code of `ikizama`, then
`terminated`; `os::exit(code)` ends it with its code, without stopping as at an error), or with
`terminate`/`disconnect`, which stop it.

| Feature | |
|---|---|
| breakpoints | on a line (the first statement at the line or after it, or the closing brace of a function, where it stops when the function returns, with `(return value)` in `Locals`: the breakpoint moves there), with a `condition` (a `bool` expression), a `hitCondition` (`5`: the 5th time; `>= 5`, `> 5`, `== 5`, `< 5`, `<= 5`, `% 5`: every 5th) or a `logMessage` (an interpolated string without the `$"..."`: `sum is {sum}`, written to the debug console instead of stopping); a condition that does not compile or fails is reported in the debug console and stops the program |
| errors | the filters `uncaught` (default: the runtime errors that no `try` catches) and `all`; the program stops before the error unwinds, `exceptionInfo` gives its code, message and stack trace |
| execution | `continue`, `next` (over the calls), `stepIn`, `stepOut` (to the next statement of a caller), `pause`; a `next` or `stepIn` that would leave a function with a return type stops first at its end (the closing brace), where `Locals` begins with the value it returns, `(return value)`; the next step goes on in the caller |
| stack | the frames with their function (`area`, `Point::length`, `<lambda>`, `<script>`) and the place of the statement (the innermost frame) or of the call |
| variables | the scopes `Locals` (also the parameters), `Captured` (the variables of the enclosing functions that a closure uses) and `Globals` (the top-level variables of the program); lists, sets, maps, tuples, instances and errors expand into their elements or fields; `setVariable` assigns the value of an expression |
| evaluation | the debug console, the watches and the hovers evaluate an expression, or an assignment (`x = 3`), in the selected frame with the names visible there: it is compiled into the program at the place of the frame, then run in it |
| edit and continue | the custom request `applyChanges`, while the program is paused: the program is compiled again from its files and its functions that changed run their new code from their next call ([embedding.md](embedding.md), "Edit and continue"); the answer lists them (`changed`, `added`, `oldFrames`), the debug console says so, an `invalidated` event refreshes the stack. A change that the running program cannot take (E0700–E0705: a signature, a class, a top-level variable, ...) is refused with its diagnostic in the debug console. The frames that still run old code are shown as `name (old code)` |
| restart frame | `restartFrame` starts a frame again from the start of its function, with its new code and the current values of its parameters (the frames above it are removed); the program stops at the first statement with the reason `restart`. Not the script, a generator, nor a frame below a function called by a native function or an instruction (`canRestart` of the frames) |

With `memory` the adapter sends the event `ikizama/memory` about every half second while the program runs, and when it stops:
its body is a line of `--profile-live` ([The profile of the memory](#the-profile-of-the-memory)); at the end the body is
`{"profile": ...}`, the member `ikizama` of a `.heapprofile`. The time that the program is paused for is not in it. The request
`memory`, while the program is paused, with or without the recording, gives the objects in use by type: `{"types": [{"type": "Point", "objects": 1200,
"bytes": 76800}, ...]}`, the largest first.

The breakpoints work in the sources of the compiled libraries that the program imports too, when the library knows
where its sources are ([libraries.md](libraries.md), "Debugging").

Limits: the evaluation is not available in the frames of the short anonymous functions (`(x) => x + 1`) nor in the
functions of the compiled libraries (`.ikl`), and the types narrowed by an `if` or a `match` are not narrowed in it;
no `attach`, no data breakpoints. Edit and continue does not change the function where a frame is stopped and go on from
the same line: the frame finishes with the old code, or is restarted.

## `ikizama-mcp`

```
ikizama-mcp [--folder <dir>]... [--allow-...] [--timeout <seconds>] [--max-memory <size>] [--max-steps <n>]
            [--lib-path <dir>]... [--natives <path>]... [--tool <file>]
```

The tools of Ikizama for an AI assistant: a server of the [Model Context Protocol](https://modelcontextprotocol.io) on
stdin and stdout (JSON-RPC, a message per line; the version 2026-07-28 and the ones before it, from 2024-11-05). The client of the
assistant starts it. In Claude Code:

```
claude mcp add ikizama -- ikizama-mcp
```

In the file of the project, `.mcp.json` (Claude Code) or `.vscode/mcp.json` (VS Code, where the member is `servers` instead of
`mcpServers`; the VS Code extension registers the server by itself), with a program that may read a folder:

```json
{"mcpServers": {"ikizama": {"command": "ikizama-mcp", "args": ["--allow-read=data"]}}}
```

| Tool | Arguments | |
|---|---|---|
| `reference` | `topic` | the language in a few pages ([ai-reference.md](ai-reference.md)); with a topic, a section of it or a library with the description of its functions |
| `check` | `file` or `code`, `components` | the errors and the warnings, with their fixes |
| `fix` | `file` or `code`, `components`, `unsafe` | applies the fixes to the file and to the modules that it imports (`unsafe`: also the ones to review), and tells what is left; for `code`, the answer is the new text |
| `run` | `file` or `code`, `arguments`, `input`, `timeout`, `deterministic` | the output, the errors and the exit code of the program |
| `test` | `file` (also a folder) or `code`, `filter`, `update_snapshots`, `timeout` | the `#[test]` functions and the examples of the documentation: what fails and why |
| `format` | `file` (also a folder) or `code`, `components` | lays out the file, or gives the text laid out |
| `query` | `question` (`type`, `definition`, `references`, `members`, `signature`, `visible`, `symbols`), `file`, `line` and `column` or `name`, `all` | [what the compiler knows](#asking-about-a-program) of a place or of a name |
| `outline` | `target`, `all` | the interface of a file, or of a library by its name |
| `debug` | `file` or `code`, `breaks`, `prints`, `trace`, `limit`, `arguments`, `input`, `timeout` | the variables, the values and the calls [at the points asked for](#debugging-from-the-command-line), and the variables at the error that ends the program |
| `profile` | `file` or `code`, `memory`, `arguments`, `input`, `timeout` | where the time goes, or who allocates the memory |
| `explain` | `code` | the entry of an error in the [catalog](errors.md) |

A program is a file, or `code`: a text that stands alone (it imports only the libraries; `components`: of a file `.ikui`). The
answers are the texts of the commands of `ikizama-dev`, which does the work in a process for each call: a program that crashes, or
that hangs in a native function, takes nothing with it. The answer of a tool is an error of the protocol (`isError`) only when the
tool could not do what it was asked (a wrong argument, a missing file), not when the program is wrong.

**What the assistant cannot decide.** The options of the server belong to who configures it, and no tool changes them:

- the [permissions](#permissions) of the programs: none by default; a refusal tells the assistant which option to ask the user for;
- the [limits](#limits), always on: 10 seconds and 512 MB for each program by default (`timeout` in a call can only shorten the
  time), and 16 MB of output, of which the answer shows the beginning and the end;
- the folders: the files given to the tools, and the modules that they import, are inside the folders of `--folder` (default: the
  current one), links resolved. Relative paths start from the first one.

`fix`, `format` and `test` with `update_snapshots` write in those folders. The projects (`project.iki`) are built with
[`ikizama-build`](#ikizama-build), not from here.

The documents are also resources, for the clients that offer them (`ikizama://reference`, `ikizama://stdlib`, `ikizama://errors`), and
the prompt `write-program` puts the reference before a task. The server ends when its input ends. `--tool` is the executable
`ikizama-dev` to use: by default the one beside `ikizama-mcp`, then the one in the `PATH` (`ikizama-dev mcp` uses itself).

An application of the GUI library is driven by the server of its own runner, `ikizama-gui mcp`
([gui/docs/testing.md](../../gui/docs/testing.md)).

## Exit codes

| Code | Meaning | Tools |
|---|---|---|
| 0 | success | all |
| 0–255 | the code of `os::exit(code)`: the program chose it (`args::Parser.parseOrExit` uses 0 for `--help`, 2 for a wrong command line) | `ikizama`, `ikizama-dev run`, `ikizama-build run` |
| 1 | compilation errors (warnings with `-W error` included); syntax errors of a file to format, or a file not formatted with `--check`; a question without an answer | `ikizamac`, `ikizama-dev`, `ikizama-build` (also of the project file) |
| 2 | runtime error; a test failed or was an error, or a program stopped before its tests | `ikizama`, `ikizama-dev run`, `ikizama-dev test`, `ikizama-build run`, `ikizama-build test` |
| 3 | not a valid `.ikb` file (corrupted, other version, rejected by the verifier, a library); not a valid `.ikl` file | `ikizama`, `ikizama-dev disasm`, `ikizama-dev query` |
| 4 | a compiled library the program imports is missing or incompatible (E0600–E0603) | `ikizama`, `ikizama-dev run`, `ikizama-build run`, `ikizama-build package` |
| 5 | the program went above a [limit](#limits) of the command line: steps, memory or time (E0504, E0506, E0507) | `ikizama`, `ikizama-dev run`, `ikizama-build run` |
| 64 | wrong command line (unknown option or code, missing file name) | all |
| 66 | input file not readable (also the declarations of `--natives`; a file to format not writable; no project file; no VM for `package`) | all |
| 73 | output file not writable (`init` where there is a project; the profile of a program that ended well; a file to fix) | `ikizamac`, `ikizama-build`, `ikizama`, `ikizama-dev` |
| 101 | internal compiler error (a bug of Ikizama; of the formatter) | `ikizamac`, `ikizama-dev`, `ikizama-build` |

`ikizama-lsp` ends with 0 after the `shutdown` request and the `exit` notification, with 1 when the input ends or `exit`
comes without `shutdown`. `ikizama-dap` ends with 0 after `disconnect` or at the end of its input (the program it
debugs gets the exit codes of `ikizama`: 0, 5 above a limit, or 2 for another runtime error, also when it is stopped).

64, 66 and 73 come from the BSD `sysexits.h`, 101 from rustc.

## Tests

`tests/e2e`: end-to-end tests run by CTest (`e2e_*`). Each one runs a command and compares its exit code, stdout
and stderr with the files of the directory; `IKIZAMA_BLESS=1 ctest -R e2e` rewrites them (review the diff).

`tests/query`: the questions of `ikizama-dev query` with their answers (`cases/`), and the comparison with the language server.
