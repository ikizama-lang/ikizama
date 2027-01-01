# Changelog

The versions of Ikizama: the language, its standard library, the tools, the embedding API, the `.ikb`/`.ikl`
formats and the GUI library. The version is written once, in `project(VERSION)` of [CMakeLists.txt](CMakeLists.txt); the tools show it
with `--version`, the CMake package `ikizama` and the VS Code extension carry the same number.

## 0.9.1 — 2027-01-01

Corrections. The files of the 0.9.0 (`.ikb`, `.ikl`) still run.

### Language

- Programs that are correct are no longer refused with "internal compiler error: ... captures a variable declared after its closure
  is created". It happened when a function used a variable and something else had the same name in another scope: a method called
  like a variable (`var count = 1; class C { fun count() : int { return count; } }`), a function called like a variable of a
  namespace, a `use` of a class called like a nearer one, a `use` of another `use`.
- In the same cases the use of a function before the variables it captures is reported by the compiler (E0203), as it is
  everywhere else; it was an error while the program ran (E0503).

### GUI

- macOS with an Intel processor: the JPEG images are loaded. In the 0.9.0 every one was refused (U0009, "JPEG loading error").

### Tools

- The compiler writes the same `.ikb` and `.ikl` bytes on every platform also for a program with a constant that is not a number
  (`math::INFINITY - math::INFINITY`): its sign depended on the processor.
- A library of components (`.ikui`) compiled from an absolute path no longer keeps that path, as `controls.ikl` of the 0.9.0 did.

## 0.9.0 — 2026-12-31

The first public version, of the language and of the [GUI library](../gui/), which have the same number from here on. It is
complete enough to write real applications, and it is there to be tried before the 1.0: until then something can still
change. What the 1.0 will promise, and what it will not (the compiled files), is in
[docs/compatibility.md](docs/compatibility.md).

The archives of the release have the tools of the language, `ikizama-gui`, the documentation and the examples; the files `.vsix`
are the extension of VS Code, to be installed with `code --install-extension`.

New for who begins: [docs/getting-started.md](docs/getting-started.md). [docs/grammar.md](docs/grammar.md) is now the reference of the
language, ordered by topic. The programs of the 0.1 that must change are under "Incompatible".

### Incompatible with 0.1

- A string inside a printed value is written as a literal: `(1, "a")` instead of `(1, a)`, also in the
  enums with data and in the `toString` of `#[derive(printable)]`. A string alone is printed as before.
- A decimal int with leading zeros (`0755`) is an error (E0014); it is written `755`, or `0o755` for an
  octal number.
- The `.ikb` and `.ikl` files are compiled again (format 4.28).

### Language

- Int literals in hexadecimal, binary and octal (`0xff`, `0b1010`, `0o755`), `_` between the digits of a number
  (`1_000_000`, `3.141_592`).
- An int literal is a real where a `real` is expected (`const x : real = 1;`, `width: 100`); not as an operand (`x * 2`)
  nor in an expression. One above 2^53 without an exact real is an error (E0351).
- Examples in the documentation comments, between lines of three backquotes, with the values they give (`// => 6.0`) and
  what they print (`// prints: 6`): `ikizama-dev test` compiles and runs them, the editors show them as code.
- The lists, maps, sets and deques of printable values are printed and interpolated: `println([1, 2])`, `$"{scores}"`.
- `xs == []` and `scores == {}` compile: the empty container is of the type of the value before it.
- Maps and sets: removing a key no longer takes a time that grows with their length, and looking for a key is about 30% faster.

### Standard library

- Many functions more in the modules of the 0.1: the containers (`take`, `drop`, `groupBy`, `partition`, `minBy`, `sumBy`,
  `distinct`, `zip`, `chunked`, `windowed`, ...), the strings (`lines`, `padStart`, `toIntOrNone`, `removePrefix`, ...), `math`
  (`clamp`, `gcd`, `lerp`, `isClose`, ...), the numbers inside `bytes`, `utf8` (words, width in a terminal, accents), `encoding`
  (base32, URLs), `hash` (SHA-512, HMAC), `fs` (`walk`, `glob`, `copyAll`, temporary files), `io::lines()`, and in `args` commands,
  choices and options given more than once.
- The library `debug`: `debug::inspect(value)`, the text of any value (instances by their fields, values inside
  themselves as `...`), and `debug::trace()`, the functions being called; `time::measure(f)`, the seconds a function takes.
- Dates and times in the library `time`: `time::Date` (a day), `time::DateTime` (an instant in a time zone, with the daylight
  saving time), `time::Duration` (`end - start`, `t + time::Duration::hours(2)`); read from texts and written as patterns or
  in the styles of the languages.
- The library `uuid`: `uuid::v4()` (random), `v7()` (sorted by time), `v5()` (from a name), also `v1`, `v3` and `v6`; the class
  `uuid::Uuid`, read from texts and bytes, compared, sorted, a key of maps.
- Regular expressions: the library `regex`, with the engine of ICU: `regex::Regex(r"\d+")` with `contains`, `matches`, `find`,
  `findAll`, `replace` (by a text with the groups, or by a function) and `split`, the class `regex::Match`. The compiler checks
  the patterns written in the program (E0352).

### Tools and embedding

- Projects ([docs/projects.md](docs/projects.md)): a file `project.iki`, written in Ikizama with the module `build`, declares
  the libraries, the executables and the tests; the new tool `ikizama-build` (also `ikizama-dev project`) compiles what
  changed, in parallel, runs and tests them, and creates new projects.
- Projects that use other projects: `build::path()` and `build::git()` (with the installed `git`), semantic versions, the
  lock file `project.lock`, `ikizama-build update`. `ikizama-build package` makes an archive with an executable in one file
  (the VM, the program and its libraries) or with the sources of a library.
- The projects in the editor: the language server reads the libraries of a project from their sources and analyzes the
  project file, the debugger launches a `target`, the VS Code extension has the tasks of the targets and the executable
  of the project in the status bar.
- Deterministic runs: with `--deterministic` (`ikizama`, `ikizama-dev run` and `test`, `ikizama-build run` and `test`, the
  debugger, `Options::deterministic` of the embedding API) the time, the time zone, the random numbers of the system and
  the environment are the same at every run; `--now` and `--seed` choose them.
- `ikizama-gui mcp` speaks the versions of the Model Context Protocol of `ikizama-mcp`, up to 2026-07-28.
- Better errors: a number with an exponent (`1e5`, E0016, with its fix), a comparison with `none` of what is never `none`, the
  name of a constant in a pattern, `get(key)` of a map without the default value, `xs.enumerate()`, the fields with names of a
  variant written in parentheses, `io::println(a, b)` (with a fix: one text); the stack traces leave out the hidden method that computes the default values.
- The profile of the time: `--profile <file>` of `ikizama`, `ikizama-dev run` and `test`, `ikizama-build run` and `test` writes
  where a program spends its time (functions, lines, the tree of the calls, the functions of the library, the garbage
  collector, the waits apart) as a file that VS Code opens, with a summary; `--profile-calls` counts every call. In VS Code
  **Profile File** shows the times beside the lines. `Vm::startProfile()` and `stopProfile()` of the embedding API.
- The profile of the memory: `--profile-memory <file>` of the same commands writes who allocates (lines, functions, types), what is in
  use at the peak and at the end, the memory in the time and the pauses of the garbage collector. `--profile-live <file>` writes
  the profile while the program runs; in VS Code a panel follows it, also for a program that is debugged (`memory` in the
  launch configuration), whose objects in use are counted by type while it is paused. `ProfileOptions::memoryInterval`,
  `Vm::memoryByType()` of the embedding API.
- The profile of the applications of the GUI: `--profile`, `--profile-memory` and `--profile-live` of `ikizama-gui`, with the frames
  slower than the screen and what the program did for them; the command `frames` of `ikizama-gui drive` and of its MCP server.
  `Vm::profileApplication()`, `profileProgress()` and `placeOf()` of the embedding API.
- The diagnostics carry their fixes (a misspelled name, a missing `;`, a conversion, the cases that a `match` leaves out,
  `export`, `override`, `const`, ...): shown as the lines before and after, in the `fixes` of `--diagnostics-format=json`, applied by
  `--fix` (the safe ones) and `--fix-unsafe` of `ikizamac` and `ikizama-dev`, proposed by the editors; the language server has
  the action `source.fixAll.ikizama`.
- `--errors-format=json` of `ikizama` and `ikizama-dev run`: the error that ends a program as JSON, with its stack trace.
- `ikizama-dev query`: what the editors know of a program from the command line, as text or JSON: the type of an expression, the
  declaration and the uses of a name, the members of a type, the signature of a function, the visible names; and with `outline`
  the interface of a file, of a compiled library or of a library of the language, without the bodies.
- What is written by habit from another language (`let`, `fn`, `def`, `c ? a : b`, `new Point()`, `x => x`, `if x > 1 {`,
  `for (const x of xs)`, `switch`, `null`, `String`, `int[]`, `list<int>()`, `len(x)`, `xs.append(x)`, `print("a")`, `#` comments, ...) is
  recognized: the error says in one line how it is written in Ikizama, with a fix that `--fix` applies when it is certain, and the
  rest of the program is still checked (E0015, E0132–E0136). These words stay valid names.
- [docs/ai-reference.md](docs/ai-reference.md), printed by `ikizama-dev reference`: the language, its traps and the signatures of the
  whole standard library in a few pages, for AI assistants that have never seen it.
- `ikizama-mcp`, a server of the Model Context Protocol: an AI assistant checks, fixes, runs, tests, formats, debugs and profiles
  programs, asks about them and reads the reference of the language, inside the folders, the permissions and the limits chosen by
  who configures it.
- An evaluation suite ([evals/](evals/README.md)): tasks given to an AI model with only the reference, or with the tools of `ikizama-mcp`,
  judged by their tests.
- Fixes for a comma after the last argument or parameter (`f(a, b,)`) and for a field without its type (`var count = 0;`).
- The debugger from the command line, for scripts and assistants: `ikizama-dev run` with `--break <line>[:<condition>]` (the variables
  and the stack), `--print <line>=<expression>`, `--trace-calls`, `--on-error` (the variables of every function at the error that
  ends the program), as text or JSON (`--debug-format=json`); the program never waits. In the embedding API
  `Debugger::traceCalls()`, `checkExpression()`, `functions()` and `hasFile()`, and `Error::json`. The conditions of the breakpoints
  are compiled once, no longer at each hit.
- The editors show the names and the default values of the parameters in the declaration of a function, and find the declaration
  of an abstract method. Fixed: the first lines of a file with a class showed one of its fields.

### Fixed

- Comparing, hashing, printing or converting to JSON a value that holds itself or is very deep, and a recursion
  through a native function (`sort`, `time::measure`) or a method called by the VM (`equals`, `compare`, `hash`), crashed
  the process; they are now the runtime error E0502, which a `catch` handles.
- The stack traces write a repeated group of frames once.
- A `for` or a collection function over a container that became shorter than the position of the loop ended in
  silence; it is E0511 like the other changes. A heap whose `compare` fails is left as it was.
- Memory used after it was freed when a method of a class called by the VM (`compare`, `equals`, `hash`, `toString`), or
  the function of a `filter` or `takeWhile` of a generator, replaced or removed the values being compared or passed on.
- A correct program could be refused, or not, from one run to the next (`` `is` needs a value of a union type ``): the type
  that a name had after an `if` that leaves the iteration (`if (x is none) { continue; }`) stayed when its block ended,
  and a new name could take it.
- A value held by the data of the host could be collected while still in use when that data moved from an object of the
  host to another during a collection (in the GUI, a handler of an item added to a tree already marked).
- A `json::Value` nested tens of thousands of levels deep, a chain of as many `filter`s of a generator and as many
  nested namespaces crashed the process.
- `math::min(1.0, math::NAN)` was `1` and `math::min(math::NAN, 1.0)` `nan`: `min` and `max`, also of the containers, are
  not a number as soon as a value is not.
- An expression in parentheses did not know the type expected of it (`const x : int? = (if (c) 1 else none);`).
- `path::withExtension("..", "txt")` was `...txt`; a path that ends with `.` or `..` has no name to change (E0505).
- An application of the GUI that ended with an animation paused could crash at its exit.
- On Windows the editors kept showing the errors of a file after the module it imports had been corrected but not saved.
- Rotated or scaled text in the GUI could have dark pixels at the edges of its glyphs.
- Two `ikizama-build` on the same project at the same time (the editor's and one in a terminal) could compile again what was up
  to date.
- The GUI reads only the images of the formats it documents (PNG, JPEG, WebP, SVG): the decoders of the other formats of its
  library, less safe with a damaged file, are no longer reached.
- An application of the GUI none of whose windows could be opened ran for ever with nothing on the screen; it ends with the
  exit code 1.

## 0.1.0 — 2026-12-09

The first version: the point from which the widget GUI library starts. Nothing is stable yet: the standard library,
the embedding API, the classes of the host and the file formats can still change. The syntax of the `.iki` files is
not expected to change before 1.0; compatibility is promised from 1.0.

Verified on Linux (GCC, Clang, ASan/UBSan, the fuzzers). Windows and macOS are not verified for this version: they are
left to 1.0.

### Language

- Static types with inference: `int` (64 bits, overflow is an error), `real`, `bool`, `string` (Unicode; interpolated
  `$"{x:.2}"`, raw `r"..."` and multi-line `"""` strings), `bytes`, `none`, function types; `var` and `const`.
- Control flow: `if`/`elif`/`else` (also as an expression), `while`, `for`, `for (x in xs)`, labeled
  `break`/`continue`, loop `else`, `match` with patterns, guards and exhaustiveness checks.
- Functions: closures, recursion, anonymous functions (`(x) => x * 2`), default values and named arguments, generic
  functions with constraints (`<'T : ordered>`), generators (`generator<T>`, `yield`, `yield*`).
- Data: built-in `list<T>` and `map<K, V>` with collection methods (`map`, `filter`, `sorted`, ...), tuples and
  destructuring, unions and optional values (`int | string`, `T?`) with `is` and narrowing, `??` and `?.`, type
  aliases, enums, enums with data.
- Classes: fields private by default, single inheritance, abstract classes and virtual methods, static members,
  `const` fields, generic classes, contracts (`#[derive(...)]`, `#[implements(...)]`) and operators.
- Errors as values (`T | error`, `?`), `panic`, `try`/`catch`/`finally` for the runtime errors.
- Attributes (`#[test]`, `#[deprecated]`, ...), namespaces, programs of several files (`import "file.iki";`, `export`),
  compiled libraries (`.ikl`) with their functions, variables, classes and enums, checked again when a program is
  linked to them.

### Standard library

`io`, `fs`, `os`, `path`, `args`, `json`, `bytes`, `encoding`, `hash`, `math` (with `math::Random`), `strings`,
`utf8`, `time`, `test`; the methods of the basic types (`s.trim()`, `n.toString()`). Scripts read and write files and
read the environment only with the permissions they are given (`--allow-*`).

### Tools

- `ikizamac` (compiler, `.iki` → `.ikb`, diagnostics as text or JSON, `--explain`), `ikizama` (runs a `.ikb`),
  `ikizama-dev` (`run`, `test`, `fmt`, `disasm`, `ast`, and the other tools as commands).
- `ikizama-lsp`: diagnostics, completion, hover, signatures, definitions, references, symbols, formatting, tests.
- `ikizama-dap`: breakpoints (conditions, hit counts, logpoints), steps, evaluation, edit and continue.
- The formatter (`ikizama-dev fmt`), script tests (`#[test]`, `assert`, snapshots).
- The VS Code extension: highlighting, the language server, the debugger, formatting, the Test panel; packages for
  each platform with the tools inside.

### Embedding

The C++ API `ikizama/embed.h` (CMake package `ikizama`): programs, values, typed host functions, classes of the host
with properties, hierarchies, enums, attributes and type parameters, script classes that extend them, traced and weak
references held by the host, limits of steps and memory, an incremental garbage collector, the debugger, edit and
continue, script tests; the declarations of the native modules of an application for the tools (`ikizama_natives()`).

### Formats

`.ikb` (programs) and `.ikl` (libraries), format 4.24, checked by the bytecode verifier before running.
