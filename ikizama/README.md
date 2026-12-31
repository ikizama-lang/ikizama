# Ikizama

[![CI](https://github.com/ikizama-lang/ikizama/actions/workflows/ci.yml/badge.svg)](https://github.com/ikizama-lang/ikizama/actions/workflows/ci.yml)

Ikizama is a small statically typed, interpreted programming language: a compiler (scanner, parser, type checker,
bytecode generator) and a stack-based virtual machine with a garbage collector, written in C++20.

**Status: version 0.9** ([CHANGELOG.md](CHANGELOG.md)), complete but not yet promised stable: the language is not expected to change
much before the 1.0, from which on what works keeps working ([docs/compatibility.md](docs/compatibility.md)).

```
import io;

fun makeCounter(step : int) : () -> int {
    var count = 0;
    fun next() : int {
        count = count + step;
        return count;
    }
    return next;
}

const byTen = makeCounter(10);
byTen();
io::println("count: " + byTen());   // count: 20
```

The language has `int` (64 bits, overflow is an error), `real`, `bool`, `string` (Unicode, with interpolation
`$"{x:.2}"`, raw and multi-line strings, methods like `s.trim()`), `none` and function types; variables (`var`, with type inference) and
constants (`const`); `if`/`elif`/`else` (also as an expression), `while`, `for`, `for (x in xs)`, labeled
`break`/`continue` and loop `else`; functions with closures, recursion, anonymous functions (`(x) => x * 2`), default
values and named arguments; built-in `list<T>` and `map<K, V>`, tuples and destructuring (`const (q, r) = divmod(7, 2);`); unions (`int | string`, `T?`) with `is` and the
narrowing of the types, `??` and `?.`; type aliases, enums and generic functions with constraints (`<T : ordered>`);
classes with single inheritance, abstract classes and virtual methods; errors as values (`T | error`, `?`) and
`try`/`catch`/`finally` for the runtime errors; namespaces, programs made of several files (`import "util/geo.iki";`,
`export`), a native standard library (`io`, `fs`, `os`, `args`, `json`, `math`, `regex`, `strings`, `utf8`, `uuid`, ...: [docs/stdlib.md](docs/stdlib.md)) and
compiled libraries (`import geo;`: [docs/libraries.md](docs/libraries.md)). Ikizama can also be embedded in a C++
application as its scripting language ([docs/embedding.md](docs/embedding.md)).

**New to Ikizama? Start from [docs/getting-started.md](docs/getting-started.md).** [The language guide](docs/guide.md) goes
through all of it with examples; [docs/grammar.md](docs/grammar.md) is the reference and [examples/tour.iki](examples/tour.iki) a runnable tour.

Errors are reported with their source, in the style of rustc:

```
error[E0300]: mismatched types
 --> example.iki:2:15
  |
2 | var a : int = "text";
  |         ---   ^^^^^^ expected `int`, found `string`
  |         |
  |         expected due to this
```

## Build

Requirements: CMake 3.21+, a C++20 compiler (MSVC 2022, GCC 13, Clang or Apple Clang; the versions used by the
CI are in `.github/workflows/ci.yml`), Ninja on Linux and macOS, network access for the first configure (vcpkg
downloads ICU and magic_enum, CMake downloads GoogleTest). The presets are at the root of the repository; run the
commands from there:

```
cmake --preset linux-gcc-release            # or linux-clang-release, macos-clang-release, windows-msvc
cmake --build --preset linux-gcc-release    # windows: --preset windows-msvc-release
ctest --preset linux-gcc-release
cmake --install out/build/linux-gcc-release --prefix <dir> --component tools   # the tools in <dir>/bin
```

Options: `-DIKIZAMA_ENABLE_SANITIZERS=ON` (ASan + UBSan; preset `linux-clang-asan`), `-DIKIZAMA_WARNINGS_AS_ERRORS=ON`,
`-DIKIZAMA_NATIVE_ARCH=ON` (`-march=native`: faster, not portable), `-DIKIZAMA_BUILD_TESTS=OFF`, `-DIKIZAMA_ENABLE_IPO=OFF`
(no link time optimization: a faster build). Code coverage (Clang): `-DIKIZAMA_ENABLE_COVERAGE=ON`, preset
`linux-clang-coverage`; after `ctest --preset linux-clang-coverage`, `cmake -P ikizama/cmake/coverage.cmake` writes
the report into `out/build/linux-clang-coverage/coverage/`. Fuzzers (Clang, libFuzzer):
`-DIKIZAMA_BUILD_FUZZERS=ON`, preset `linux-clang-fuzz`, see `tests/fuzz/README.md`. The binaries are in
`out/build/<preset>/ikizama/`. The language can also be configured on its own, without the rest of the repository
(`cmake -S ikizama -B <dir>`): the vcpkg manifest is still the one at the root.

Benchmarks: `python3 ikizama/benchmarks/run.py` times the programs of [benchmarks/](benchmarks/) in a Release build and
compares them with a saved reference (and with Python: `--python`); see its `README.md`.

Evaluation: `python3 ikizama/evals/run.py --model <model>` measures how well an AI model writes Ikizama from
[docs/ai-reference.md](docs/ai-reference.md) alone, through Claude Code; see [evals/README.md](evals/README.md).

## Use

```
ikizamac hello.iki          # compiles to hello.ikb
ikizama hello.ikb           # runs it
ikizama-dev run hello.iki   # compiles and runs in memory
ikizama-dev test tests.iki  # runs the #[test] functions
ikizama-dev fmt hello.iki   # formats the file
ikizama-dev query outline strings   # the declarations of a library
ikizama-build init hello    # creates a project; then, in it: ikizama-build run, ikizama-build test
ikizamac --explain E0300    # explanation of an error code
```

`ikizama-dev` also has `disasm` and `ast`, and the other tools as commands (`compile`, `lsp`, `dap`, `project`, `mcp`): see
[docs/tools.md](docs/tools.md).

More examples in [examples/](examples/).

Editor support: the VS Code extension in [editors/vscode/](editors/vscode/) (highlighting, snippets, the language
server `ikizama-lsp` with completion, hover, definitions and diagnostics, the debugger `ikizama-dap`, formatting, the
Test panel, run and compile commands).

AI assistants: `ikizama-mcp` gives them the tools of Ikizama (Model Context Protocol), within the permissions and the limits that
you choose: `claude mcp add ikizama -- ikizama-mcp` ([docs/tools.md](docs/tools.md)).

## Documentation

- [docs/getting-started.md](docs/getting-started.md): from the installation to a small program, for who begins
- [docs/guide.md](docs/guide.md): the language guide, every feature with examples
- [docs/ai-reference.md](docs/ai-reference.md): the language in a few pages for an AI assistant (`ikizama-dev reference` prints it): to
  load at the start of a session
- [docs/grammar.md](docs/grammar.md): the reference of the language: the grammar and the rules, by topic
- [docs/compatibility.md](docs/compatibility.md): what stays the same in the next versions
- [docs/stdlib.md](docs/stdlib.md): the standard library
- [docs/embedding.md](docs/embedding.md): Ikizama in a C++ application
- [docs/tools.md](docs/tools.md): the command line tools and their exit codes
- [docs/errors.md](docs/errors.md): catalog of the errors and warnings
- [docs/projects.md](docs/projects.md): projects, their targets and `ikizama-build`
- [docs/libraries.md](docs/libraries.md): compiled libraries (`.ikl`), the search path and their versions
- [docs/bytecode-format.md](docs/bytecode-format.md): the `.ikb` and `.ikl` file format and the bytecode verifier
- [CHANGELOG.md](CHANGELOG.md): the versions
- [../docs/PLAN.md](../docs/PLAN.md): work plan

## Credits

The starting point of Ikizama was [Crafting Interpreters](https://craftinginterpreters.com/) by Robert Nystrom. The
language also owes ideas to Rust, Python, Lua, Kotlin, Swift and C#: which ones is in the
[credits](../README.md#credits) of the project.

## License

Apache License 2.0: see [LICENSE](../LICENSE) and the attribution to keep in [NOTICE](../NOTICE).
