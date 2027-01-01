# Ikizama — Work plan (features, diagnostics, tests, binary, compiler/VM split)

> This file is the **source of truth** of the plan. Every task is meant to be executed in a
> new chat: it is enough to write *"Run task Txx of docs/PLAN.md"*.
> Before starting a task read `CLAUDE.md` (conventions, build, commits) and the section
> "Execution protocol" below.
>
> **Paths.** Since 17/11/2026 the language is in the folder `ikizama/` of the repository: the paths named in
> this plan (`src/`, `tests/`, `cmake/`, `examples/`, `editors/`, `docs/*.md` except the two plans) are relative to
> `ikizama/`; `docs/PLAN.md`, `docs/GUI-PLAN.md`, `CMakePresets.json`, `vcpkg.json` and `.github/` stay in the root.

---

## Progress

| #   | Task                                                              | Phase | Depends on  | Status |
|-----|-------------------------------------------------------------------|------|--------------|-------|
| T01 | Baseline: green build on MSVC and GCC, all the tests runnable     | 0    | —            | [x]   |
| T02 | Test infrastructure (a single helper, captured output, UI tests)  | 1    | T01          | [x]   |
| T03 | Stack discipline: expression statement, assignment, scope         | 2    | T02          | [x]   |
| T04 | Logical operators with short-circuit                              | 2    | T03          | [x]   |
| T05 | `else` of while/for: an explicit error (no ignored code)          | 2    | T03          | [x]   |
| T06 | Structured type system (no more string signatures)                | 3    | T02          | [x]   |
| T07 | Unified name resolution (symbol table, shadowing)                 | 3    | T06          | [x]   |
| T08 | Calls on arbitrary expressions, `->` token, block body            | 3    | T07          | [x]   |
| T09 | Check of the returns (all the paths, type, top level)             | 3    | T07          | [x]   |
| T10 | Semantics of functions: hoisting, closures, recursion, limits     | 3    | T08, T09     | [x]   |
| T11 | Heap and GC of the VM (per-VM objects, complete roots, stress mode) | 3  | T10          | [x]   |
| T12 | Runtime errors with stack trace and arithmetic checks             | 3    | T10          | [x]   |
| T13 | Spans in the source (tokens/AST) and `SourceFile`                 | 4    | T02          | [x]   |
| T14 | Diagnostic engine in the style of rustc (codes, labels, notes, help) | 4 | T13          | [x]   |
| T24 | Documentation in English (D8), to do right after T14              | 4    | T14          | [x]   |
| T15 | Diagnostics of the parser + error recovery                        | 4    | T14          | [x]   |
| T16a | Analysis of the expressions in one pass (types + constants, no exceptions) | 4 | T15   | [x]   |
| T16b | Iterative operator chains, no practical limit of length          | 4    | T16a         | [x]   |
| T16c | Semantic recovery: type `Error`, more errors per compilation     | 4    | T16a         | [x]   |
| T16d | Semantic messages with secondary labels and suggestions          | 4    | T16c         | [x]   |
| T16e | Internal errors (ICE) separate from the user's errors            | 4    | T16c         | [x]   |
| T17 | Warnings (unused variables/functions, unreachable code)           | 4    | T16d, T16e, T09 | [x] |
| T18 | Binary format `.ikb`: specification + complete serialization      | 5    | T10          | [x]   |
| T19 | Bytecode verifier at load time + robustness tests                 | 5    | T18          | [x]   |
| T20 | Split: `ikizamac` (compiler), `ikizama` (VM), `ikizama-dev`       | 5    | T18, T14     | [x]   |
| T21 | Code cleanup, CMake, documentation (updated grammar)              | 6    | T20          | [x]   |
| T22 | CI on GitHub Actions (MSVC + GCC/Clang, ASan/UBSan, clang-format) | 6    | T01 (better after T20) | [x] |
| T23 | *(optional)* `break`/`continue` and `else` of the loops           | 7    | T05          | [x]   |
| T37 | Loop labels: `break`/`continue` to an outer loop                  | 7    | T23          | [x]   |
| T38a | Repeatable benchmarks (`benchmarks/`, comparison script)         | 10   | T19, T21     | [x]   |
| T38 | Performance: dispatch, stack and values                           | 10   | T38a         | [x]   |
| T39 | Performance: opcodes typed by the compiler and fused instructions | 10   | T38          | [x]   |
| T40 | Performance: strings and allocations                              | 10   | T38          | [x]   |
| T25 | Namespaces (`namespace a { }`, access `a::b::f`)                  | 8    | T16          | [x]   |
| T26 | Modules: `import "file.iki"`, `export`, several files per program | 8    | T25, T20     | [x]   |
| T27 | Native standard library; `print`/`println` become functions       | 8    | T26          | [x]   |
| T28 | Compiled Ikizama libraries (`import geo;` from a search path)     | 8    | T27, T19     | [x]   |
| T28b | Enums in the compiled libraries (with and without data, generic) | 8    | T28, T64, T35 | [x]   |
| T29 | External native extensions (DLL/.so/.dylib, stable C API)         | 8    | T28          | [ ] [#6](https://github.com/ikizama-lang/ikizama/issues/6) |
| T30 | `typename`: type aliases and `typeof` (type as a value)           | 9    | T16          | [x]   |
| T31 | Enums (`enum Color { Red, Green }`, `Color::Red`)                 | 9    | T25, T30     | [x]   |
| T32 | Union types (`int \| string`), `is` and narrowing of the type     | 9    | T30          | [x]   |
| T32a | Exhaustive `match` on types (unions) and enums                    | 9    | T31, T32, T64 | [x]  |
| T32b | Unions with ambiguous members (`int \| Color`, `list<int> \| list<string>`) | 9 | T32, T33 | [x]   |
| T32c | `match`: subclasses in the coverage, fields by name in the semantic model | 9 | T32a       | [x]   |
| T33 | Generics: parametric functions `fun f<T>(...)`                    | 9    | T32          | [x]   |
| T33a | Printable values: unions to `println`/`toString`, `printable` constraint | 9 | T33, T27  | [x]   |
| T33b | Standard library and generics: generic natives, `numeric`, `join`/`format` | 9 | T33a | [x]   |
| T34a | Simple classes (fields, methods, `this`) and classes of the host | 9    | T27          | [x]   |
| T34 | Classes: single inheritance, override, abstract, visibility       | 9    | T33, T34a    | [x]   |
| T34b | Attributes `#[...]` on declarations (general mechanism)          | 9    | T34          | [x]   |
| T34c | Printable, comparable classes and keys: `#[derive]`, `#[implements]` | 9 | T34b, T33b, T61b | [x] |
| T34d | Arithmetic operators of the classes (`+`, `-`, `*`, `/`, `%`, unary minus) | 9 | T34c | [x]   |
| T35a | Built-in containers `list<T>` and `map<K, V>` (without generics) | 9    | T34a         | [x]   |
| T35 | Containers and generic classes (`class Box<T>`, list, map, set, ...) | 9  | T34, T27, T35a | [x]   |
| T35b | Unions of generic instances told apart at run time (`Box<int> \| Box<string>`) | 9 | T35, T32b | [x]   |
| T36 | Constants (`const`); W0007 active by default                      | 4    | T17          | [x]   |
| T41 | Missing operators: `%`, bits, compound assignments, conversions  | 11   | T21          | [x]   |
| T42 | Error handling in the language                                    | 11   | T27, T32     | [x]   |
| T43 | Coroutines and generators (`yield`, `for (x in gen)`)             | 11   | T33, T35, T42 | [x]  |
| T44a | Basic stdlib: strings, formatting, utf8, math, random numbers    | 11   | T35a, T41    | [x]   |
| T44b | System stdlib: files, stdin/stderr, os                           | 11   | T34a, T42, T44a, T58, T65, T69 | [x] |
| T44 | Extended standard library (regular expressions, generic containers) | 11 | T35, T44b    | [x]   |
| T44c | Network: TCP/UDP sockets, HTTP client (dependencies to decide)   | 11   | T44b, T43    | [ ] [#7](https://github.com/ikizama-lang/ikizama/issues/7) |
| T44d | `json`: reading and writing JSON                                  | 11   | T34a, T42    | [x]   |
| T44e | Functions on collections (sort, map, filter, range, ...)          | 11   | T33, T56 (part after T35) | [x] |
| T44f | `assert`, snapshots and module `test` to test the scripts         | 11   | T42          | [x]   |
| T44g | Dates, times and durations (extended `time`, zones with ICU)      | 11   | T44a, T42    | [x]   |
| T44h | Debug: `inspect`, current stack trace, time measures              | 11   | T33a         | [x]   |
| T44i | External processes (`process`), only outside the sandboxes        | 11   | T44b         | [ ] [#8](https://github.com/ikizama-lang/ikizama/issues/8) |
| T44j | Concurrency: threads and channels (to evaluate)                    | 11   | T43, T45     | [ ] [#9](https://github.com/ikizama-lang/ikizama/issues/9) |
| T45 | Embedding API (C++ and C): hosting the VM in an application       | 11   | T27, T34a    | [x]   |
| T45a | Embedding: name of a function value (`Value::functionName`)     | 11   | T45          | [x]   |
| T46 | REPL (`ikizama-dev repl`) with incremental compilation             | 11   | T20, T45     | [ ] [#10](https://github.com/ikizama-lang/ikizama/issues/10) |
| T47 | Incremental GC (short pauses) and memory limit                    | 10   | T40, T79     | [x]   |
| T48 | *(optional)* Tail calls (`return f(x)` without a new frame)       | 10   | T38          | [ ] [#11](https://github.com/ikizama-lang/ikizama/issues/11) |
| T49 | VS Code extension: colored syntax, editing, run commands          | 12 | T21       | [x]   |
| T50 | Semantic model: engine of the symbols, incomplete code, JSON      | 12   | T26          | [x]   |
| T51 | Language server `ikizama-lsp` (completion, hover, definitions...)  | 12 | T50          | [x]   |
| T52 | Code formatter (`fmt`), also in the language server                | 12   | T50          | [x]   |
| T53 | Debugging: debug information of the variables, hooks in the VM, `ikizama-dap` | 12 | T20, T38a | [x]   |
| T53b | Edit and continue: hot reload of the functions, restart frame     | 12 | T53       | [x]   |
| T54a | VS Code extension with the language server (completion, hover...) | 12 | T49, T51   | [x]   |
| T54 | Complete VS Code extension (debugger, formatter, tests) and packages | 12 | T54a, T52, T53, T44f | [x] |
| T55 | Reserved words of the 1.0 (closed list)                            | 9    | —            | [x]   |
| T56 | Anonymous functions (lambdas) and `if` as an expression            | 9    | T33          | [x]   |
| T57 | Optional values (`??`, `?.`), strings (Unicode, multi-line, raw), comments `/* */` | 9 | T32, T42 | [x] |
| T58 | Methods on the basic types (`s.length()`, `n.toString()`)          | 9    | T35a, T33b   | [x]   |
| T61 | Static members of the classes and `const` fields                   | 9    | T34          | [x]   |
| T61b | Methods and static functions public by default, redundant `public` | 9 | T61        | [x]   |
| T62 | Tuples and destructuring                                           | 9    | T32, T33     | [x]   |
| T63 | Parameters with a default value and named arguments                | 9    | T27, T33     | [x]   |
| T64 | Enums with associated data (algebraic sums)                        | 9    | T31, T32     | [x]   |
| T65 | Type `bytes` for binary data                                       | 11   | T35a         | [x]   |
| T66 | Structured corrections (fix-it, `--fix`, LSP, VS Code), runtime errors as JSON | 12 | T50, T51, T54a | [x] |
| T67 | Semantic queries and structure of the modules from the command line (`ikizama-dev query`) | 12 | T50 | [x] |
| T68 | Compact reference of the language for AI assistants                | 13   | T52, T44f    | [x]   |
| T69 | Permissions of the scripts (`--allow-read`, `--allow-env`, ...)    | 11   | T27, T45     | [x]   |
| T70 | Runnable examples in the documentation comments (doctest)         | 12   | T44f, T50    | [x]   |
| T71 | Deterministic mode (`--deterministic`: time, environment, seed)   | 11   | T44b, T44h, T69 | [x] |
| T72 | JSON schema from the types and host functions as tools (after the 1.0) | 11 | T44d, T45  | [ ] [#12](https://github.com/ikizama-lang/ikizama/issues/12) |
| T73 | Verifier of the types on the stack of the bytecode (after the 1.0) | 10   | T39          | [ ] [#13](https://github.com/ikizama-lang/ikizama/issues/13) |
| T74 | Ahead-of-time compilation (AOT) to C (after the 1.0)               | 10   | T39, T59     | [ ] [#14](https://github.com/ikizama-lang/ikizama/issues/14) |
| T75 | JIT: evaluation and possibly a baseline JIT (after the 1.0)        | 10   | T39, T74     | [ ] [#15](https://github.com/ikizama-lang/ikizama/issues/15) |
| T76a | Register VM: measured prototype and decisions (after the 1.0)    | 10   | T39, T53     | [ ] [#16](https://github.com/ikizama-lang/ikizama/issues/16) |
| T76 | Register VM: complete conversion (after the 1.0)                   | 10   | T76a, T53b   | [ ] [#17](https://github.com/ikizama-lang/ikizama/issues/17) |
| T77 | Projects: project file in Ikizama, libraries and executables, `ikizama-build` | 12 | T28, T45, T63, T44f | [x] |
| T77b | Projects: dependencies between projects, lock file, packages to distribute | 12 | T77, T44b | [x] |
| T77c | Projects in the tools: language server, debugger, VS Code         | 12   | T77, T54a, T53 | [x]   |
| T78a | Classes of the host: properties, hierarchy, enums and attributes of the native modules | 11 | T34, T45, T61, T64, T34b | [x] |
| T78b | Generic classes of the host (`ui::Property<T>`, `ui::ListModel<T>`) | 11  | T78a, T35, T35b, T33b | [x]  |
| T78c | Classes of the scripts that extend a class of the host           | 11   | T78a, T78b   | [x]   |
| T79 | Traced and weak references of the host (cycles host ↔ script)      | 10   | T78c         | [x]   |
| T80 | Modules of the host in the tools (`ikizamac`, LSP, DAP with an external runner) | 12 | T78c, T51, T53 | [x] |
| T81 | Release 0.1: the point from which the GUI starts                   | 13   | see "Version 0.1" | [x] |
| T82 | Complete standard library: more functions in the existing modules  | 11   | T81, T44, T44g, T44h, T71 | [x] |
| T83 | Module `uuid`: generation (v4, v7, v5), reading and comparison     | 11   | T81, T65, T44a, T34c | [x] |
| T84 | Diagnostics for the habits of other languages (`print`, `? :`, `let`, `null`...) | 12 | T66 | [x] |
| T85 | Execution limits from the command line, `ikizamac --check`         | 12   | T81, T45, T47, T69 | [x] |
| T86 | Non-interactive debugger (`--break`, `--print`, trace of the calls) | 12 | T53, T53b, T66 | [x] |
| T87 | MCP server `ikizama-mcp`: the tools of Ikizama as tools for the agents | 12 | T66, T67, T68, T85, T86, T93, T94, T44f | [x] |
| T88 | Evaluation suite with the models: tasks, measures, recurring errors | 13 | T68, T84, T87, T44f | [x] |
| T89 | Hexadecimal, binary and octal int literals and `_` separators of the digits | 9 | T81, T41, T52 | [x] |
| T90 | Int literals where a `real` is expected (`width: 100`)             | 9    | T81, T63, T33b | [x]   |
| T91 | Test campaign: edge cases and bugs (coverage, properties, comparison between runs, fuzz) | 13 | T82, T84, T86, T87, T88, T93, T94 | [x] |
| T92 | Structure of the code: shorter files, separate responsibilities, limit checked by the CI | 13 | T91 | [x] |
| T95 | The plans in English and the publication on the public repository | 5 | T59 | [x] |
| T96 | The `.ikb` files of a platform run on all the others (CI)          | 13   | T59          | [x] [#22](https://github.com/ikizama-lang/ikizama/issues/22) |
| T97 | The complete tests also on Linux ARM64 and macOS x64 (CI)          | 13   | T59          | [ ] [#23](https://github.com/ikizama-lang/ikizama/issues/23) |
| T93 | Profiler of the time: call tree, lines, natives (`--profile`, VS Code) | 12 | T85, T53, T54 | [x] |
| T94 | Profiler of the memory: allocations per line, memory over time, garbage collector (VS Code) | 12 | T93, T47 | [x] |
| T59 | Release 0.9 (it was to be the 1.0): documentation, compatibility, versions, CI            | 13   | see "Version 1.0" | [x] |
| T60  | Widget graphics library: its own plan [GUI-PLAN.md](GUI-PLAN.md) (tasks U01–U38) | 14 | T81 (U34: T59) | [ ] |

Update the **Status** column (`[x]`) in the same commit that closes the task. The number beside an open task is its issue on
GitHub, where it is discussed; the steps and the decisions stay here. A new task gets an issue, and the pull request that closes
the task closes it (`Closes #n`).

The order is meant to have first a safety net of tests (T01–T02), then to correct the basic semantics
(T03–T05), complete the functions (T06–T12), then the diagnostics (T13–T17) and finally the binary and the
split (T18–T20). Phases 3 and 4 are largely independent: T13–T15 can be moved earlier
if one prefers to work on the error messages first. Phase 8 (namespaces, modules and libraries,
T25–T29, D9) comes after the split of the executables: the modules need the driver of T20 to
find the files, and the libraries need the `.ikb` format of T18–T19. Phase 9 (extended type system,
T30–T35, D10) builds one step on the other: aliases and `typeof`, enums, unions, generics, classes and
finally the containers, made as built-in generic classes (native methods, T27).
Phase 10 (performance of the VM, T38–T40) is independent of phases 8 and 9 and can be moved earlier:
it starts from measurable benchmarks (T38) and changes only the inside of the VM and the bytecode, not the language.
Phase 11 (completeness, T41–T46) comes from the comparison with Lua of 14/11/2026: the compiler of Ikizama is already
richer (types, diagnostics, verifier), but what is missing are the basic operators (T41, independent: it can be done
at once), error handling in the language (T42), coroutines (T43), a wide standard library (T44,
after the containers), the embedding API to use Ikizama inside another application (T45: it needs only T27, and the
C level of the values is the same as that of the extensions of T29) and a REPL (T46). T47 and T48 complete the runtime in
phase 10 (GC with short pauses, tail calls).
Phase 12 (editor tools, T49–T54, asked by the user on 14/11/2026) brings Ikizama to VS Code: T49
(colored syntax and running) can be done at once; the smart features go through a semantic model
of the compiler (T50, the "engine of the symbols") and an LSP language server (T51), usable by other
editors too; the formatter (T52) and the debugger (T53, which needs new debug information in the `.ikb` and hooks in the
VM, shared with the embedding of T45) complete the extension (T54). The parts that change with the language
(TextMate grammar, completion) are to be updated by every later task that adds syntax.

**Priority: the smart features in VS Code (decision of the user of 15/11/2026).** True completion in VS
Code (members after `p.` and `geo::`, visible names, hover with the types, go to definition), that is the "level 3"
based on the compiler, has **precedence over all the other open tasks**. The order becomes:
1. **T50** (semantic model, also on incomplete code);
2. **T51** (language server `ikizama-lsp`; at the beginning decide the JSON library with the user);
3. **T54a** (LSP client in the extension of T49: npm and `vscode-languageclient` come in here);
4. then the order of before: T41, T44a, T30 → T31 → T32 → T42, ...; T52, T53 and T54 (debugger, formatter,
   publication) stay in phase 12 without being moved earlier.
The intermediate solutions without the compiler (completion with regular expressions in `extension.js`) are
discarded: they would have to be thrown away with T51. From here on every task that adds syntax or symbols also updates the
semantic model (T50) and its tests, as it already does with the TextMate grammar.

**Priority from 28/11/2026 (decision of the user)**: we concentrate on Ikizama until a **stable version 1.0** of the
language. Next to it there is a **widget graphics library** (T60, its own plan [GUI-PLAN.md](GUI-PLAN.md)). What is needed
to declare the 1.0 (which tasks, which guarantees of stability of the syntax, of the `.ikb` format and of the embedding API) is
defined in the section "Version 1.0" below (draft).

**Priority from 07/12/2026 (decision of the user): first version 0.1.** The GUI no longer waits for the 1.0: everything that
it needs from the language is moved up into a **version 0.1** (section "Version 0.1" below), after which the plan
of the GUI starts (U01) and reaches every task except U34 without other work on Ikizama. The rest of the 1.0 comes after the 0.1.

### Version 0.1 (decided on 07/12/2026)

**What it means.** The 0.1 is the point from which the plan of the GUI starts ([GUI-PLAN.md](GUI-PLAN.md), U01) and from which it reaches
every task except U34 **without other work on the language**: it contains every T task on which a U task depends, plus the gaps found on
07/12/2026 by comparing the plan of the GUI with the code (the classes of the host of T34a have only methods, statics,
constants and constructor; the host keeps the values of the scripts only by pinning them; the tools know only the standard
library). The rest of the 1.0 comes after the 0.1, in parallel with the GUI or before resuming it: the user decides.
U34 (the GUI 1.0) stays after T59.

**The syntax stops here.** The plan of the GUI waited for the 1.0 so that its API would not chase the syntax. With the
0.1 the same result is obtained like this: the tasks of the 1.0 that remain after the 0.1 (T77/T77b/T77c, T70, T44h, T44g, T83, T71, T44,
T82, T85, T66, T84, T67, T86, T93, T94, T68, T87, T88, T91, T92, T59) are library, tools, tests and documentation and **do not change the syntax of the `.iki` files**; for this reason the
formatter (T52), which was waiting for a stable syntax, enters the 0.1. If one of those tasks finds out that it has to change the
syntax, it is decided with the user and written in the notes of GUI-PLAN.md. The only planned exception are the `.ikui` files
(U17–U19): by DU3 of GUI-PLAN.md they are work on the compiler *inside* the plan of the GUI, with contextual keywords
that do not touch the `.iki` files.

**What it does not promise.** No formal compatibility (it arrives with T59 and `docs/compatibility.md`): syntax aside,
the standard library, the embedding API and the classes of the host can still change. An incompatible change of the
embedding API or of the classes of the host after the 0.1 is written in the notes of GUI-PLAN.md, because the GUI is built on it.

**Schedule of the 0.1** (in order of execution; it continues the schedule of the 1.0 after point 19, T53, done):

*Phase H — debugger and host*
1. **T53b** — edit and continue (it was point 20 of the 1.0, already the next one; U31 needs it). Done on 07/12/2026.
2. **T78a** — classes of the host: properties read and written like fields, hierarchy between classes of the host, enums of the native
   modules, attributes declared by a module (U10, U18, U32). Done on 07/12/2026.
3. **T78b** — generic classes of the host (`ui::Property<T>`, `ui::ListModel<T>`, the signals: U14, U23). Done on
   07/12/2026.
4. **T78c** — classes of the scripts that extend a class of the host (components of U18, controls of U21, items in C++
   of U30). Done on 07/12/2026.
5. **T79** — traced and weak references of the host: the tree of the items holds the closures of the handlers without immortal
   cycles (U10, U14). Done on 07/12/2026.
6. **T47** — incremental GC and memory limit (it was "after the 1.0": U14 wants no frame lost to the GC with 10,000
   items and bindings; after T79, because the barriers also cover the references held by the host). Done on 07/12/2026.
7. **T80** — modules of the host in the tools: `ikizamac`, `ikizama-dev`, `ikizama-lsp` understand `import ui;`, and a
   runner such as `ikizama-gui` acts as debug adapter (U11, U19, U32; after T78, because the declarations describe properties,
   generics and hierarchies). Done on 07/12/2026.

*Phase E1 — standard library for the applications* (points 22–26 of the 1.0)
8. **T65** — type `bytes` (new syntax: before the formatter).
9. **T69** — permissions of the scripts. Done on 08/12/2026.
10. **T44b** — files, console, os, arguments and options, paths, encodings (U29: saving the `todo`, the editor). Done on 08/12/2026.
11. **T44d** — `json` (U29). Done on 09/12/2026.
12. **T44f** — `assert`, snapshots and tests (U12: `ikizama-gui test` runs the `#[test]`s). Done on 09/12/2026.

*Phase F1 — tools* (points 31–32 of the 1.0)
13. **T52** — formatter (U19 extends it to the `.ikui` files). Done on 09/12/2026.
14. **T54** (the rest) — complete VS Code extension: formatter, Test panel, `.vsix` packages (U11, U19, U32). Done on 09/12/2026.

*Closing*
15. **T81** — release 0.1 (done on 09/12/2026, preceded by **T28b**, enums in the compiled libraries): verification, version number, `CHANGELOG.md`, check that the plan of the GUI has no more
    open dependencies on the language (except T59 for U34).

**What each task of the GUI needs** (as a check: a U task must not require anything of Ikizama outside of here):

| Task of the GUI | From the language |
|----------------|----------------|
| U10 (imperative `ui` module) | T78a (properties as fields, `ui::Rectangle` is a `ui::Item`, enums of the alignments), T79, T56, T63 |
| U11 (`ikizama-gui`) | T80 (compiling to `.ikb` an app with `import ui;`, running it in the debugger) |
| U12 (tests of the apps) | T44f |
| U14 (bindings and signals) | T78b (`Property<T>`, `Signal`), T79, T47 |
| U18 (compiled `.ikui`) | T78a (typed properties and children: the "protocol of the items"), T78c (`component X : ui::Item`) |
| U19 (`.ikui` in the tools) | T80, T52, T54 |
| U21, U30 (controls in Ikizama, items in C++) | T78c (overridable methods called by the host) |
| U23 (models and lists) | T78b (`ListModel<T>`) |
| U29 (example apps) | T44b, T44d (with T65 and T69) |
| U31 (hot reload) | T53b |
| U32 (preview) | T78a (`#[ui::preview(...)]`: attribute of a module, without touching the compiler), T80 |

**Exit criteria**: all the tasks of the schedule `[x]`; the CI green on Windows, Linux and macOS, also with the sanitizers;
no known internal error of the compiler; the table above checked again against GUI-PLAN.md by T81.

### Version 1.0 (draft of 28/11/2026, to review with the user)

> **Decision of the user of 31/12/2026: what this section calls "the 1.0" is published as the 0.9.0**, the language and the GUI with the same
> number. The promises written here and in `ikizama/docs/compatibility.md` hold from the real 1.0, which comes later and has no tasks yet:
> a "1.0" in the text of the tasks and of the notes before this day is the 0.9 of today, but for the promises of the 1.x.

**What it means.** The 1.0 is the point from which a program written today keeps compiling and doing the same thing in
every 1.x. We get there when the language is **complete** for real programs and for the scripting of an application (the
two reasons of Ikizama: command line scripts and embedded language, T45), not when it is fast.

**Schedule of the 1.0** (in order of execution, decided on 28/11/2026; it respects the dependencies of the table; a task can
be moved earlier only if its dependencies are `[x]`). The reason of the order: first the syntax that all the later tasks
will use in the tests, in the examples and in the library; then the types, the classes, the containers; the library when the
shape of the language is stable; the formatter when the syntax no longer changes.

*Phase A — foundations of the syntax*
1. **T55** — reserved words: first, so that every later task knows which names are free.
2. **T34b** — attributes `#[...]`: the mechanism used by T34c, T34d, T44d (`#[derive(json)]`), T44f (`#[test]`) and the
   deprecations.
3. **T56** — lambdas and `if` as an expression: T44e needs them and they simplify the code of all the tests.
4. **T57** — `??`, `?.`, strings (Unicode, multi-line, raw), comments `/* */`.
5. **T63** — parameters with a default value and named arguments: before the new signatures of the library (T35, T44b).
6. **T58** — methods on the basic types: before T44b, which would otherwise write the library in a form to change.

6b. **T89** — int literals in base 16, 2 and 8 and `_` separators (added on 12/12/2026, decision of the user after U10:
    `ui::rgb(0x3366ff)` of the plan of the GUI could not be written). Syntax: to do among the first open tasks of the 1.0,
    before T66/T84 and T68, which describe it; its dependencies are all `[x]`. Done on 24/12/2026.
6c. **T90** — an int literal counts as a `real` where a `real` is expected (added on 12/12/2026 with T89: the
    geometry of the GUI is `real` and today one writes `width: 100.0`). After T89 (the new literals count here too). Done on
    24/12/2026.

*Phase B — types*
7. **T32b** — type at run time in the unions: first the part of the enums (it heals the exclusion of the enums from
   `printable` in T33a), then functions and lists.
8. **T62** — tuples and destructuring: before `match`, which destructures them.
9. **T64** — enums with associated data: after T32b (representation of the enums) and before `match`.
10. **T32a** — exhaustive `match` on unions, enums, enums with data and tuples.
11. **T32c** — refinements of `match`: the subclasses in the coverage (a `Dog` arm after `Mammal` is unreachable),
    the fields written by name in the patterns as references to the fields in the semantic model.

*Phase C — classes*
12. **T61** — static members and `const` fields (the keys of T34c need the `const` fields).
12b. **T61b** — methods and static functions public by default (added on 01/12/2026, decision of the user: before
    T34c, whose methods of the contract are public).
13. **T34c** — printable, comparable classes, keys of maps (`#[derive]`, `#[implements]`).
14. **T34d** — arithmetic operators of the classes.

*Phase D — containers and iteration*
15. **T35** — generic classes of the user (`class Box<T>`) and containers made with them (after T34c: sets and maps
    with class keys).
15b. **T35b** — `Box<int> | Box<string>` and `Option<int> | Option<string>` told apart at run time (added on 02/12/2026
    at the request of the user, after T35). **Decision of the user (02/12/2026): it is the next task, before T44e.** Done on
    02/12/2026.
16. **T44e** — functions on collections (`sort`, `map`, `filter`, `range`, ...). Done on 02/12/2026.
17. **T43** — coroutines and generators (`yield`, `for (x in gen)`). Done on 05/12/2026.

*Phase D2 — performance and debugger* (the debugger moved up from Phase F, decision of the user of 30/11/2026: it is already needed to write the standard
library and its tests; after T43, because the coroutines change the frames on which the steps of the debugger work, and after
`match` and the generic classes, whose hidden slots must be described by the debug information)
18. **T38a** — repeatable benchmarks: T53 needs them to measure that the debug hooks cost nothing without a debugger. Done on
    05/12/2026.
18b. **T38** — performance: true threaded dispatch, pointer-based stack, trivially copyable `Constant`, no useless
    checks at every instruction. It enters the 1.0 (decision of the user of 05/12/2026, after the measures of T38a: Ikizama
    2–3 times slower than Python 3.14). Before T53 because it rewrites the interpreter loop in which T53 puts its
    hooks: so the hooks are born on the final loop and T53 measures their cost on the fast loop. Done on 05/12/2026.
18c. **T40** — performance: strings (conversions with `std::to_chars`, concatenation with a single allocation),
    allocation of the small objects, adaptive threshold of the GC. It enters the 1.0 with T38 (same decision); after T38 (its
    dependency), before T53 for the same reason (allocation and GC are part of the runtime that the debugger observes). Done on
    05/12/2026.
18d. **T39** — performance: opcodes typed by the compiler and fused instructions. It enters the 1.0 (decision of the user of
    05/12/2026, after T40: the dispatch is still 30–55% of every profile, `generators` 1.7 times Python). Before T53 for
    the same reason as T38: it changes the instructions and the interpreter loop in which T53 puts its hooks, and the
    debug information of T53 describes the bytecode that T39 emits.
19. **T53** — debugger: debug information in the `.ikb`, hooks in the VM (also in the embedding API), `ikizama-dap`.
20. **T53b** — edit and continue: the changed functions hot reloaded, the current function restarted
    (restart frame), the changes that cannot be applied refused with the reason; also for the host (the scripts of an application) → **in the 0.1** (07/12/2026).
21. **T54** (debugger part) — the debugger in the VS Code extension (launch configurations, breakpoints, debug
    console); the rest of T54 stays in Phase F.

*Phase E — standard library* (points 22–26 moved to the 0.1 on 07/12/2026)
22. **T65** — type `bytes` → **in the 0.1** (07/12/2026).
23. **T69** — permissions of the scripts: before T44b, so that the modules of the files and of the environment are born with their checks → **in the 0.1** (07/12/2026).
24. **T44b** — files, console, os, arguments and options, paths, encodings → **in the 0.1** (07/12/2026).
25. **T44d** — `json` (with `#[derive(json)]`) → **in the 0.1** (07/12/2026).
26. **T44f** — `assert`, snapshots and tests (`#[test]`) → **in the 0.1** (07/12/2026).
26b. **T77** — projects: project file in Ikizama, libraries and executables, `ikizama-build` (added on 06/12/2026,
    decision of the user: in the 1.0, after T44f, which gives the `test` command; T44b, before, gives the arguments of `run`). Done on 24/12/2026.
26c. **T77b** — dependencies between projects, lock file, packages to distribute. Done on 24/12/2026.
26d. **T77c** — the projects in the language server, in the debugger and in VS Code. Done on 24/12/2026.
27. **T70** — runnable examples in the documentation comments. Done on 25/12/2026.
28. **T44h** — `inspect`, stack trace, measures; it decides the printing of the containers. Done on 25/12/2026.
28b. **T44g** — dates, times, durations and time zones in the module `time` (it was "after the 1.0": moved to the 1.0 on 08/12/2026,
    decision of the user, together with T82; before T71, which must also cover the local time and the zone). Done on 25/12/2026.
28c. **T83** — module `uuid` (added on 08/12/2026, decision of the user: in the 1.0); before T71, which must also cover
    its random numbers and the time of the v7s. Done on 25/12/2026.
29. **T71** — deterministic mode (after T44b and T44h: it covers all the sources of non-determinism of the library). Done on
    25/12/2026.
30. **T44** — regular expressions and signatures with the generic containers (only what is needed). Done on 25/12/2026.
30b. **T82** — complete standard library: as many functions as possible in the modules that already exist (added on 08/12/2026,
    decision of the user: after the 0.1 and before the 1.0; last in phase E, when there are regex, dates, `inspect`
    and the deterministic mode, so that the new functions are born in their final form). Done on 27/12/2026.

*Phase F — tools* (the complete VS Code extension enters the 1.0, decision of the user of 28/11/2026)
31. **T52** — formatter (when the syntax no longer changes) → **in the 0.1** (07/12/2026).
32. **T54** (the rest) — complete VS Code extension: formatter, Test panel (`#[test]` of T44f), `.vsix` packages
    per platform from the CI (the debugger already came in with Phase D2) → **in the 0.1** (07/12/2026).
32b. **T85** — execution limits (`--max-steps`, `--max-memory`, `--timeout`) and `ikizamac --check` (added
    on 08/12/2026 with T84, T86, T87 and T88, decision of the user: all in the 1.0, for the AI assistants). Before T66:
    it depends on nothing open, and T87 uses it. Done on 27/12/2026.
33. **T66** — structured corrections in the diagnostics (`--fix`, code actions of the LSP without reading the text, "fix
    all" in VS Code) and runtime errors as JSON. Done on 30/12/2026.
33b. **T84** — diagnostics for the habits of other languages, with the corrections of T66. Done on 30/12/2026.
34. **T67** — semantic queries and structure of the modules from the command line (`ikizama-dev query`). Done on
    30/12/2026.
34b. **T86** — non-interactive debugger from the command line (its JSON output like the runtime errors of T66). Done on 30/12/2026.
34c. **T93** — profiler of the time: where a program spends its time, from the command line and in VS Code (added on
    27/12/2026 with T94, request of the user). Before T87, which offers it to the agents. Done on 27/12/2026, moved with T94
    before T66 at the request of the user.
34d. **T94** — profiler of the memory: who allocates, the memory over time, the pauses of the garbage collector. Done on 27/12/2026.

*Phase G — closing*
35. **T68** — compact reference of the language for the AI assistants (after the formatter: the syntax is stable). Done
    on 30/12/2026.
35b. **T87** — MCP server `ikizama-mcp`: compiling, running, querying, correcting, testing and reading the reference
    as tools of an agent (on top of T66, T67, T68, T85, T86). Done on 30/12/2026.
35c. **T88** — evaluation suite with the models: it measures T68, T84 and T87 before the release; what it finds is corrected
    before T59. Done on 30/12/2026.
35d. **T91** — test campaign to find edge cases and bugs (added on 25/12/2026, decision of the user: in the 1.0).
    After all the tasks that add code, so that it covers them all, and before T59, which releases what the campaign has
    corrected. The three segfaults found while writing it are already corrected. Done on 30/12/2026.
35e. **T92** — structure of the code: shorter files and separate responsibilities (added on 25/12/2026, request
    of the user). After T91, whose tests are the safety net, and before T59. Done on 30/12/2026.
36. **T59** — release: documentation, `docs/compatibility.md`, versions, CI on the three platforms, new check
    of the list of the reserved words of T55.

**What remains after the 1.0** (compatible additions, none changes the meaning of the programs): performance (T48, T73, the AOT to C T74, the JIT T75 and the register VM T76a/T76, proposed before T73–T75; T38, T40 and T39 entered the 1.0 on 05/12/2026, T47 the 0.1 on 07/12/2026; dates and zones, T44g, the 1.0 on 08/12/2026), native extensions with a C API (T29), network (T44c), processes (T44i), concurrency (T44j),
REPL (T46), JSON schema from the types and host functions as tools for the AI agents (T72). The widget graphics
library (T60, phase 14: [GUI-PLAN.md](GUI-PLAN.md)) starts instead from the 0.1; only its 1.0 (U34)
waits for this one.

**What is promised in the 1.x** (to confirm):
- **Source**: a valid program stays valid with the same behavior; constructs, functions,
  overloads, warnings are added; new keywords only if reserved before (list of the reserved words in the 1.0).
- **Standard library**: stable signatures and documented behavior; free additions; a function to remove goes through
  `#[deprecated]` (T34b) and leaves only in a 2.0.
- **Embedding API** (`ikizama/embed.h`, T45): compatible at the level of the C++ source in the 1.x, including
  the debug interface of T53.
- **Project files** (T77): the module `build` and the commands of `ikizama-build` follow the rules of the standard library
  (free additions, `#[deprecated]` before removing); the lock file stays readable by the later 1.x.
- **Protocols of the tools** (`ikizama-lsp`, `ikizama-dap`): they follow LSP and DAP; the settings of the VS
  Code extension stay compatible in the 1.x.
- **Format `.ikb`/`.ikl`** — **not stable in the 1.x** (decision of the user of 28/11/2026): it is tied to the version
  of the VM, like the `.pyc` files of Python; a `.ikb` is recompiled at every minor version and only the source is stable. The
  reader keeps refusing with a clear message the files of another version. So the tasks of the performance stay free after the
  1.0 (new or changed instructions like those of T39, which then entered the 1.0). To reconsider if compiled libraries are distributed.
- **Messages and error codes**: the codes (`E0xxx`) stable, the text of the messages not.

**Exit criteria**: all the tasks above `[x]`; the CI green on Windows, Linux and macOS, also with the sanitizers; the fuzz
of the semantic model on every character; no known internal error of the compiler; the documentation of T59 complete.

The language is in the subfolder `ikizama/`: the paths named in this file
(`src/`, `tests/`, `docs/`, ...) are relative to `ikizama/`.

---

## Execution protocol (valid for every task)

1. Read `CLAUDE.md` and the section of the task. Check that the dependencies are `[x]`.
2. Build and run **all** the tests before touching the code (baseline). If something fails
   already before, write it down and do not confuse it with regressions introduced by the task.
3. First write the tests that describe the expected behavior (where it makes sense), then the code.
4. At the end of the task: clean build (no warnings), all the tests green, the examples of `examples/` still
   runnable (tests `e2e_example_*`), formatting conforming to clang-format 19.1.5. No platform-specific
   code outside of `platform.h` (D7); if the CI (T22) exists, it must be green
   on Windows, Linux and macOS.
5. If the task changes the language (syntax, semantics, standard library), update the guide
   `ikizama/docs/guide.md` (examples checked by the test `GuideTests`) besides `docs/grammar.md`, and the
   tour `ikizama/examples/tour.iki` (a section or a few lines for every new feature, the expected
   output in `ikizama/tests/e2e/example_tour.stdout`; rule added on 02/12/2026 at the request
   of the user, after T64 and T35 had forgotten it).
6. Update this file (status of the task; any discoveries that change the later tasks go
   into the section "Notes from the execution" at the end).
7. Commit with the message `Txx: <description in English>` (see `CLAUDE.md`). A task can have more
   commits if it is large, all prefixed with `Txx:`.
8. If during the task a design decision not foreseen by the plan comes up, ask the user
   instead of choosing silently.

---

## Analysis of the current state (13/11/2026, commit `5ab693c`)

### Architecture

- `src/core/common` — basic types, `Variant`, `Constant`/heap objects (`ikiobject`, strings,
  `Closure`, `Upvalue`), `Chunk` (bytecode + constants + lines + object lists for the GC), opcodes
  (`opcode.h`), layout of the instructions (`opmapper.h`, packed structs), writer (`opwriter.*`),
  disassembler, `Function`, `ReadWriter` (serialization, incomplete).
- `src/core/compiler` — `Scanner` → `Parser` (recursive descent, AST `Expr`/`Stmt` with visitors) →
  `Compiler` (visitor that emits bytecode, inline type checking through `exprutils`), `Environment`
  (scopes + stack indexes), `ConstexprCompiler` (constant folding), `PreCompileOptimizer`.
- `src/core/vm` — stack-based `VirtualMachine` with computed goto (GCC/Clang) or switch (MSVC),
  call frames, closures with open/closed upvalues, mark&sweep GC per chunk.
- `src/apps/ikizama/main.cpp` — the only executable: it reads `example.iki` (path **hardcoded** through
  `EXAMPLE_FILE_PATH`), compiles, disassembles, runs.
- `tests/` — GoogleTest: `commontests`, `compilertests`, `vmtests` (parametrized inline tests +
  `.iki` files in `test_sources_ret_true/` and `test_sources_ret_none/`).

### Problems found (bugs, gaps, imprecisions)

Ordered by area; in parentheses the task that solves them.

**Build / portability**
- `opmapper.h`/`readwriter.cpp` use `htole32/htole64/le32toh/le64toh` (glibc/BSD API): they do not
  exist on MSVC → the Windows build of the current commit fails or depends on accidental includes. (T01)
- `ikireal64_to_chars` uses a **static** buffer of 20 chars (not thread-safe, truncates long values,
  ignores the `ec` of `to_chars`). (T01)
- Release flags `-O3 -march=native -flto` passed to MSVC too; `CMAKE_CONFIGURATION_TYPES` does not
  contain `Release`, so that branch is dead anyway. `.vscode/tasks.json` uses `/usr/bin/g++` on a
  single file. (T21)

**Binary serialization (`ReadWriter`)**
- `writeToFile(Chunk)` has a `for(;;)` **without an exit condition** (infinite loop/read past
  the buffer) and `serializeXxxMapper()` returns a vector that is **never written** to the file.
- The size is written **after** the code, but the reader reads it **before**.
- Not serialized: constants (pool), lines, arity, upvalues, nested functions (constants of
  type `Function`). No header/magic/version/checksum.
- The format on disk (32-bit op + 64-bit operands) differs from the one in memory (8-bit op,
  `ikisize_t` 32-bit operands) for no reason. (T18, T19)

**Semantics / compiler**
- The *expression statements* do not pop the value: the stack grows (e.g. `f();` in a loop) and
  the "implicit return value" of scripts and functions is the last value left on the stack. The current
  tests depend on this (`fun add(a:int,b:int):int { a + b; }`). (T03, T09)
- Assignment: `LocalVariableSet` pops, so `a = b = 1` and `print(a = 1)` do not work as
  expressions. (T03)
- `for (var i ...)`: the variable of the loop is declared in the outer scope and is never
  removed from the stack (no dedicated scope). (T03)
- `and`/`or` compiled as binary operators **without short-circuit** (`LogicalExpr` →
  `BinaryExpr`). (T04)
- The `else` branch of `while`/`for` is parsed but **silently ignored** by the compiler. (T05)
- The types are represented as **strings** (`"(int,real)->bool"`) and re-parsed several times
  (`FunctionInfo::fromVariableInfo`, `ExpressionTypeVisitor` that returns a string `Variant`). (T06)
- Inconsistent name lookup: `Environment::function()` first looks for the functions in the whole chain
  and only then for the variables → a local variable of function type is shadowed by an outer function
  with the same name; the compiler instead in `visit(CallExpr)` first looks for
  `functionLocal`. Lookups based on `try/catch`. (T07)
- Only calls to names (`f(x)`): `getFun()(1)` is not supported — and the parser in `call()` does a
  `return` inside the `while`, so it does not chain the calls either. (T08)
- The arrow of the function types is parsed as `-` followed by `>` (it accepts `( int ) - > bool`). (T08)
- The body of `fun` is any `statement()`, the grammar says `blockStmt`. (T08)
- No check "not all paths return a value": a function `: int` can end
  without a `return` and return `none`. (T09)
- `ConstexprCompiler` uses the exceptions as control flow (`throw CompileException(nullptr)`
  + `catch (...)` in `Compiler::compile`) — slow, and it swallows real errors. (T16/T21)
- `PreCompileOptimizer` removes "arithmetic" expression statements including undefined variables →
  lost compile errors (e.g. `x;` with `x` undefined, if it is not the last statement). (T03/T16)
- Type tables (`types.cpp`) with inconsistencies: `bool > bool` allowed, `real == none` allowed but
  `int == none` not. (T06)

**Functions / runtime**
- Hoisting: `collectFunctionDefinitions` reserves the slot with `none`; calling a function before
  its declaration in the same block works only if the closure has already been created,
  otherwise at run time "attempt to call a non-function value". (T10)
- No limit on the call depth (infinite recursion → unlimited growth). (T10/T12)
- GC: objects registered in the list of the **current chunk** (strings, closures, upvalues), GC
  run only on `Goto` and only on the current chunk; roots = only the stack. Objects created in other
  chunks are never collected; potential use-after-free with values reachable only from
  closed upvalues of closures not on the stack. (T11)
- `GotoIfFalse` reads `m_stack.back()` by reference **after** `pop_back()` (UB). (T12/T21)
- MSVC dispatch (`switch`) without `default`: unknown opcode → fall-through to `Print`. (T19)
- `INT64_MIN / -1` and integer overflows not handled. (T12)
- Runtime errors: only line and offset, no function name/stack trace, file always `"buffer"`. (T12)

**Diagnostics**
- Three different implementations of "print the line" (`main.cpp` 1-based, `compiler.cpp` 0-based,
  tests) and the library of the compiler prints on `std::cout`. (T13, T14)
- Tokens with line/column but without offset/length; AST without spans → underlining is impossible. (T13)
- The parser throws only the **first** error; `blockStatement` puts `nullptr` in the vector after
  an error. Inconsistent messages (double quotes `''` coming from ICU MessageFormat, capitals,
  "expect" vs "expected"). (T15)
- The compiler stops at the first error inside a function; "Critical" errors used for user
  cases. (T16)

**Tests**
- The error tests check only the **type** of the exception, not message/position → some tests
  pass for the wrong reason (e.g. `fun x(a : int) { } a(42.0);` calls `a`, which does not exist).
- Three identical `try/catch` blocks duplicated in `vmtests.cpp`; `opcodetests.cpp` empty;
  `parsertests.cpp` with a single test; no test of the output of `print`. (T02)
- `ReadWriterTest` writes `test_function.bin` in the cwd and does not check constants/lines. (T18)

---

## Proposed design decisions

They hold for the whole plan; if the user decides differently, update here before going on.

- **D1 – Value of a script/function.** The expression statements always discard the value.
  The functions return only through `return` (type other than `none` ⇒ `return` mandatory on
  all paths). For the **top-level script**, for convenience in tests/REPL, if the last statement is
  an expression statement its value becomes the return value of the script (equivalent to an
  implicit `return expr;`). The existing tests on the functions must be rewritten with `return`.
- **D2 – Types.** No implicit conversion (`int + real` stays an error). T90: an integer **literal** where the
  expected type is `real` is a `real`; not a value, an expression or an operand. Decided in T06:
  `==`/`!=` only between operands of the same type, `none` only with `none`, functions not comparable;
  `<`/`<=`/`>`/`>=` only for `int`, `real`, `string` (no `bool`); `string + x` and `x + string`
  concatenate the text form of `none`/`bool`/`int`/`real`/`string`, with `bool` written
  `true`/`false` as in `print`. The rules are checked by tests generated on every combination.
- **D3 – Functions.** `fun` declares an **immutable** binding of function type in the same namespace
  as the variables (a variable and a function with the same name cannot be in the same scope;
  shadowing allowed in the inner scopes, the innermost wins).
- **D4 – Binary format.** Explicit little-endian, header with magic + version, in-memory layout
  of the instructions == layout on disk (op `u8` + operands `i32` LE), constants and nested functions
  serialized recursively, debug info (file name, lines) optional. The loader always validates.
- **D5 – Executables.** `ikizamac` (compiles), `ikizama` (runs `.ikb`, does not link the compiler),
  `ikizama-dev` (compiles + runs in memory, disassembles; for development and end-to-end tests).
- **D6 – Error codes.** `E0xxx` errors, `W0xxx` warnings, catalogue in `docs/errors.md`.
- **D7 – Supported platforms.** Windows (MSVC, x64), Linux (GCC and Clang, x64/arm64) and macOS
  (Apple Clang, arm64/x64). Every task must build and pass the tests on all three; no API
  specific to a platform outside of a small layer `ikizama/core/common/platform.h`
  (UTF-8/ANSI console, endianness, paths). The `.ikb` format is identical on all the platforms
  (a file compiled on Windows runs on Linux/macOS and the other way round). The `.iki` sources are UTF-8,
  with line ending `\n` or `\r\n` indifferently (columns and spans must not count the `\r`).
- **D8 – Language.** Everything in **English**: code, identifiers, comments, compiler messages,
  commit messages, documentation (`README`, `docs/*.md`, `CLAUDE.md`, comments of the tests and of the
  `.iki` programs). Until T95 the only exception was this file, `docs/PLAN.md`, in Italian. Decided
  by the user on 13/11/2026 (alignment of the existing documentation: T24).
  **30/12/2026, decided by the user: every file is in English only, the plans too** (translated by T95).
- **D9 – Namespaces, modules and libraries.** Decided by the user on 13/11/2026:
  - **namespaces** with `namespace geo { ... }` (nestable) and qualified access with `::`
    (`geo::area(2.0, 3.0)`, `a::b::f`); new token `::`;
  - **modules**: every `.iki` file is a module with its own scope; `import "util/geo.iki";` (path
    relative to the importing file) makes the exported names accessible as `geo::area`, with an alias
    `import "util/geo.iki" as g;`. Every module is compiled and run only once; an import
    cycle is an error. No textual include;
  - **visibility**: everything is private to the module, except the declarations marked `export`
    (`export fun ...`, `export var ...`, `export namespace ...`);
  - **libraries**: three kinds, in this order of construction: **native** standard library (modules
    implemented in C++ in the VM, `import io;`), **compiled Ikizama** libraries (`.iki` modules
    compiled into a library file, imported by name from a search path) and
    **external native extensions** (dynamic libraries loaded at run time with a stable C API);
  - **`print`/`println`** stop being keywords and become functions of the native standard
    library, to import like any other symbol.
- **D10 – Extended type system.** Decided by the user on 13/11/2026:
  - **`typename`** covers three things: type alias (`typename Callback = (int) -> none;`), type as a
    value (`typeof(x)`, useful above all with the unions) and generics (type parameters `<T>`);
  - simple **enums** with qualified access `Color::Red` (details to decide in T31);
  - **variant = union of types**: `int | string`, checked at compile time; before the use the
    type must be verified (`if (x is int)`), with narrowing of the type in the branch; `string | none`
    expresses an optional value;
  - **generic containers** written `vector<int>`, `map<string, int>` (angle brackets, like the
    generics);
  - **classes** with **single** inheritance, virtual methods with `override` and `super`, abstract classes and
    methods, visibility of the members (`public`/`private`/`protected`); no interfaces.

---

## Task

### T01 — Baseline: green build on MSVC and GCC, all the tests runnable

**Goal.** Start from a state in which everything builds on the three platforms of **D7**
(Windows/MSVC with the VS 2022 generator already configured in `build/`, Linux/GCC, macOS/Apple Clang)
and all the existing tests run. No new feature.

**Context.** `src/core/common/include/ikizama/core/common/opmapper.h` (functions
`serialize*/deserialize*` with `htole*`), `src/core/common/src/readwriter.cpp`,
`src/core/common/include/ikizama/core/common/basetypes.h` (`ikireal64_to_chars`),
`tests/core/common/readwritertests.cpp`.

**Steps.**
1. Configure/build (`cmake --build build --config Debug`) and run `ctest -C Debug` (or the three
   test executables). Write down the errors.
2. Add `ikizama/core/common/endian.h` with portable helpers `toLittleEndian/fromLittleEndian`
   (C++20: `std::endian` + `std::byteswap` if available, otherwise a manual swap) and replace
   every use of `htole*/le*toh`.
3. Make `ReadWriter::writeToFile(Chunk)` at least not destructive (loop limited to `codeSize`,
   real writing of the bytes, size before the content) **or** mark the test
   `ReadWriterTest` as `DISABLED_` with a comment that points to T18. The real rewrite is in T18:
   here the goal is only that the suite does not hang.
4. `ikireal64_to_chars`: return `std::string` (local buffer of 32 chars, check of `ec`,
   shortest round-trip format). Update the callers.
5. Verify that `ikizama.exe` still runs `example.iki`.
6. Basic portability (D7): `CMakePresets.json` with presets `windows-msvc`, `linux-gcc`,
   `linux-clang`, `macos-clang` (Debug/Release); `cmake/Toolchain.cmake` recognizes macOS too
   (`IKIZAMA_PLATFORM_MACOS`); `basetypes.h` includes `<cstring>` on all the platforms (today only
   Linux); `.gitattributes` with `* text=auto eol=lf` (and `*.ikb binary`) to avoid CRLF
   conversions that change the tests.
7. Write down in `CLAUDE.md` the exact build/test commands that worked.

**Acceptance.** Debug build without errors on MSVC and GCC (e.g. WSL) — macOS verified at the latest
by the CI of T22; all the tests green (or `DISABLED_` with the reason); no remaining use of
`htole`/`le64toh`.

**Commit.** `T01: fix portable build and make the test suite runnable`

---

### T02 — Test infrastructure

**Goal.** Make it easy to write many precise end-to-end tests, which check value,
output of `print` and **expected error with its position**, to find regressions in the later tasks.

**Context.** `tests/core/vm/vmtests.cpp`, `tests/core/global/`, `src/core/vm/.../virtualmachine.*`.

**Steps.**
1. VM: add a configurable output `std::ostream&` (default `std::cout`) used by `Print`.
2. In `tests/core/global` create a helper `ikizama::tests::runSource(source, options)` that runs
   scanner → parser → compiler → VM and returns a struct
   `{ std::optional<Variant> value; std::string output; std::optional<ErrorInfo> error; }` where
   `ErrorInfo = { stage (scan/parse/compile/runtime), message, line, column }`. Remove the three
   duplicated `try/catch` blocks in `vmtests.cpp` by using the helper.
3. **UI tests on files** (in the style of `rustc/tests/ui`): new folder `tests/programs/` with
   subfolders per area (`functions/`, `closures/`, `control_flow/`, `types/`, `errors/` …).
   Every `.iki` declares its expectations in comments at the top:
   ```
   // expect-value: 42
   // expect-output: hello\nworld\n
   // expect-error: compile 3:12 undefined variable 'x'
   ```
   (for `expect-error` the comparison on the message is "contains"; the position is mandatory).
   A parametrized GoogleTest test discovers the files recursively. Migrate the files of
   `test_sources_ret_true/none` to the new format and remove the old folders.
4. Correct the existing error tests that pass for the wrong reason (e.g. in
   `CodeSuiteFunctionException` the calls `a(...)` must call `x(...)`), making them check
   the message too.
5. Add missing basic tests: `print`/`println` with captured output, `opcodetests.cpp`
   (sizes and mapping of the opcodes), `parsertests.cpp` (at least one test for every rule of the
   grammar, checking the AST with `AstPrinter`).
6. Make the tests independent of the cwd (temporary files in `std::filesystem::temp_directory_path`).

**Acceptance.** All the tests green; adding a case to `tests/programs` does not require touching
C++; every error test checks stage, message and line.

**Commit.** `T02: unified test harness, captured print output and file-based UI tests`

---

### T03 — Stack discipline: expression statements, assignment, scopes

**Goal.** Apply the decision **D1** and make the stack balanced: every statement leaves the
stack as it was.

**Context.** `compiler.cpp` (`visit(ExpressionStmt)`, `visit(AssignmentExpr)`, `visit(ForStmt)`,
`visit(BlockStmt)`, `compile()`), `environment.*`, `opcode.h`/`opmapper.h`/`opwriter.*`/
disassembler (new opcode), `virtualmachine.cpp`, `precompileoptimizer.cpp`.

**Steps.**
1. New opcode `Pop` (discards 1 value), with writer, mapper, disassembler, VM dispatch and tests.
2. `ExpressionStmt` emits `Pop`. Exception D1: if it is the last top-level statement of the script,
   it emits `Return` instead (value of the script).
3. Assignment as an expression: `LocalVariableSet`/`UpvalueVariableSet` **no longer** pop
   (the value stays as the result of the expression); the statement then discards it with the `Pop`.
   Support `a = b = 1`. Check the `assignment()` chain of the parser.
4. `for`: open a dedicated scope that contains the initializer and close it (pop) after the loop.
5. In Debug, an assertion in the compiler: after every statement `m_env->stackSize()` is the same as before
   (except declarations of variables/functions, +1). It helps to find future bugs.
6. `PreCompileOptimizer`: remove it or make it run **after** the type checking (today it removes
   statements with undefined names, hiding errors). Preference: remove it, the `Pop` makes it
   useless.
7. Rewrite the tests that relied on the implicit value of the functions (`{ a + b; }` →
   `{ return a + b; }`).

**Tests to add.** Function call in a loop of 100k iterations without growth of the
stack (check the size of the stack at the end of the execution through a debug accessor of the VM);
`a = b = 3`; `print(x = 2)`; variable of the `for` not visible after the loop (compile
error); `x;` with `x` undefined followed by other statements → error.

**Commit.** `T03: balanced stack - pop expression statements, assignment as expression, for scope`

---

### T04 — Logical operators with short-circuit

**Goal.** `a and b` does not evaluate `b` if `a` is false; `a or b` does not evaluate `b` if `a` is true.

**Steps.**
1. Opcodes `GotoIfFalseNoPop` / `GotoIfTrueNoPop` (or a `JumpIfFalse` that does not pop + an explicit
   `Pop`: choose the scheme of clox). Writer/mapper/disassembler/VM/tests.
2. Dedicated `Compiler::visit(LogicalExpr)` (no longer delegated to `BinaryExpr`), with type check: both
   operands `bool`, clear message otherwise.
3. `ConstexprCompiler`: the folding of `and/or` stays valid only if both sides are constant.
4. Remove `And`/`Or` from `OpBinaryOperatorType` if no longer used (update the tables in
   `types.cpp` and `constantoperation.h`).

**Tests.** Right side with an observable side effect (a function that prints / increments a
captured variable) not executed; precedence `a or b and c`; nested combinations.

**Commit.** `T04: short-circuit evaluation for and/or`

---

### T05 — `else` of while/for: no ignored code

**Goal.** Today `while (...) {...} else {...}` compiles but the `else` branch disappears. As long as
`break`/`continue` (T23) do not exist, the `else` branch must be **refused** with a clear error
("`else` on loops is not supported yet") with its position on the `else` token.

**Steps.** Error in the compiler (or in the parser) + UI tests. Remove the commented `TODO`s in
`visit(WhileStmt)`/`visit(ForStmt)`.

**Commit.** `T05: reject loop else branches instead of silently dropping them`

---

### T06 — Structured type system

**Goal.** Replace the string signatures with a structured representation, the base for generic
calls, precise error messages and the future introduction of the classes.

**Context.** `common/types.h|.cpp` (`VariableType`, `VariableTypeInfo`, operator tables),
`compiler/environment.h` (`FunctionInfo::fromVariableInfo`), `compiler/src/exprutils.cpp`
(`ExpressionTypeVisitor`), `parser.cpp` (`parseTypeSignature`), `readwriter.cpp`.

**Steps.**
1. New `Type` (immutable value, shared through `std::shared_ptr<const TypeData>` or
   interning): `kind` (`None, Bool, Int, Real, String, Function`), for `Function` a list of parameters +
   return type. Structural equality, `toString()` for the messages (`(int, real) -> bool`),
   `parse()` only for the binary format.
2. `ExpressionTypeVisitor` returns `std::optional<Type>` directly (no string `Variant`).
   Consider turning it into a real *type checker* that annotates the AST (map `Expr* → Type`) so
   the compiler does not compute the types of subexpressions several times (today quadratic complexity
   on nested expressions).
3. Remove `FunctionInfo::fromVariableInfo` and the string parser in `environment.h`.
4. Make the operator tables uniform (decision D2): remove `bool > bool`, handle `none`
   consistently; add complete table tests (every pair of types × every operator)
   generated, not written by hand.

**Acceptance.** No `signature()` used for logic (only printing/serialization); tests green.

**Commit.** `T06: structured type representation replacing string signatures`

---

### T07 — Unified name resolution

**Goal.** A single lookup mechanism used by the compiler and the type checker, with correct
shadowing (decision D3), without `try/catch` as control flow.

**Steps.**
1. `Environment` with a single map `name → Symbol { kind (Variable|Function|Parameter), Type,
   declToken, stackIndex, mutable, used }`.
2. `resolve(name)` → `Resolution { Local(index) | Upvalue(index) | NotFound }` with the `Symbol`;
   implement the capture of the upvalues here (today duplicated between `Compiler::resolveUpvalue` and
   `ExpressionTypeVisitor::resolveUpvalue`).
3. Assigning to a function (`f = ...` with `f` declared with `fun`) → error "cannot assign to
   function `f`".
4. Remove `variable()`/`function()`/`variableLocal()`/`functionLocal()` and their uses.

**Tests.** Local variable of function type that shadows an outer function with the same name (it must call
the local one); parameter that shadows a global function; redefinition in the same scope
(error); shadowing in a nested block (ok); assignment to a function (error).

**Commit.** `T07: unified symbol resolution with correct shadowing`

---

### T08 — Calls on arbitrary expressions, `->` token, block body

**Goal.** Complete the syntax of the functions.

**Steps.**
1. Scanner: token `ARROW` (`->`); the parser of the function types uses `ARROW`. Scanner tests.
2. Parser `call()`: a loop that chains the calls (`f(1)(2)`), error if > 255 arguments.
3. Compiler: the callee is any expression; its type must be `Function`
   (otherwise "expression of type `int` is not callable"); arity and argument types from the type.
   `visit(CallExpr)` compiles the callee with `compile(expr.callee())` instead of looking it up by name.
4. The body of `fun` must be a block (`expect '{' before function body`).
5. Default return type `none` that can be made explicit (`fun f() : none`), and function type
   `() -> none` that can be written in the annotations.
6. Update the grammar in `docs/grammar.md` (see T21; if the file does not exist yet, create it
   here by moving the grammar from `README.txt`).

**Tests.** `getFun()(43.0)`, `makeAdder(1)(2)`, `f(1)(2)(3)`, call of an `int` (error), function
that returns a function that returns a function, function types nested in the annotations
(`((int) -> int) -> (int) -> int`).

**Commit.** `T08: calls on arbitrary expressions, arrow token, block-only function bodies`

---

### T09 — Check of the returns

**Goal.** A function with a return type other than `none` must return a value on
all paths; types of the `return` always checked.

**Steps.**
1. "Always returns" analysis on the AST: `return` → yes; block → yes if one of its statements does; `if` → yes
   if all the branches (including `else`) do; loops → no (as long as there is no analysis of the constants).
   Error "function `f` must return a value of type `int` on all paths" with a label on the closing
   of the body / on the signature.
2. `return expr;` in a `none` function → error; `return;` in a non-`none` function → error
   (already there, check message/position).
3. Top-level `return`: allowed (D1), any type; document it.
4. The `none` functions end with an implicit `return none` (already so: check that it does not leave
   spurious values after T03).
5. Fix the line of the implicit `return`/`return;` (today `currentLine() + 1`).

**Tests.** `if/elif/else` with and without `else`, return inside `while`, return nested in blocks,
nested function that returns while the outer one does not.

**Commit.** `T09: return path and return type checking`

---

### T10 — Semantics of the functions: hoisting, closures, recursion, limits

**Goal.** Close the edge cases of the functions before moving on to the classes.

**Steps.**
1. **Hoisting.** Define and implement the rule: the functions of a block are visible in the whole
   block (mutual recursion), but a call executed *before* the declaration is a compile
   error if the function (directly or transitively) captures variables declared after
   the point of the call. A simpler alternative, to evaluate with the user if the first one turns out
   to be complex: create all the closures of the block at the entry of the block and forbid the capture of
   variables declared after the function.
2. **Closures in loops.** A function declared in the body of a loop captures the variable
   of the current iteration (the upvalues must be closed at the end of the iteration: check that the
   `StackPop` at the end of the block does it, with tests that save closures in outer variables).
3. **Call depth.** Configurable limit (default e.g. 10 000 frames) → runtime error
   "stack overflow" (in T12 with a stack trace).
4. **Static limits.** ≤ 255 parameters and arguments, ≤ 255 upvalues per function (or the limit
   chosen), with clear errors.
5. **Runtime check of the arity** in `Call` (needed when the bytecode comes from a file, T18).
6. Recursion of nested functions (a local function that calls itself) and local mutual
   recursion.

**Tests.** Mutual recursion `isEven/isOdd` top-level and in a block; counter with a closure shared
by two functions; closures created in a loop and called afterwards (distinct values); deep recursion
10 000 ok and infinite → clean error; function that returns a closure that captures a
parameter and survives the frame.

**Commit.** `T10: function semantics - hoisting rules, closures in loops, call depth limits`

---

### T11 — Heap and GC of the VM

**Goal.** Correct GC with functions and closures.

**Context.** `chunk.cpp` (`gc`, `markObject`), `constant.h` (objects), `virtualmachine.cpp`
(allocations in `m_chunk->objects()`), `opwriter`/compiler (constant objects in
`constantObjects`).

**Steps.**
1. Move the objects allocated at run time to a `Heap` owned by the VM (a single list);
   the `Chunk`s keep only the constants (immutable, never collected).
2. Roots: stack, closures of the call frames, `m_currentClosure`, open upvalues, return value in
   transit. Mark recursively closure → upvalue → closed values.
3. Trigger of the GC based on the allocated bytes/objects (not only on `Goto`) and **stress** mode
   (GC at every allocation) that can be enabled by an option of the VM, used in a test job.
4. Destructor of the VM that frees everything; no leak with ASan/LeakSanitizer or the CRT debug heap.
   Turn the leak detection on again in the test preset `linux-clang-asan`
   (`ASAN_OPTIONS=detect_leaks=1`, today disabled: the first run of the CI reported 3198 of them).
5. `Constant` **not packed** (today 1 byte of type + 8 of misaligned data: taking a
   reference to the payload is UB, reported by UBSan). If T18 is already done, remove
   `-fno-sanitize=alignment` from the preset `linux-clang-asan`.
6. CI: add to `.github/workflows/ci.yml` a run of the tests in stress mode (TODO already
   present in the workflow).

**Tests.** All the tests of `tests/programs` run in stress mode too (parameter of the test
harness); strings concatenated inside a closure in a loop; closures kept in closed upvalues.

**Commit.** `T11: VM-owned heap with complete GC roots and stress mode`

---

### T12 — Runtime errors with stack traces and arithmetic checks

**Goal.** Runtime errors as useful as the compile ones.

**Steps.**
1. `VirtualMachineException` with: message, position (file, line; column if available after
   T13), stack trace (`at f (file.iki:12)`, `at <script> (file.iki:30)`).
2. The name of the file is passed to the VM (today `"buffer"`).
3. `INT64_MIN / -1`, overflow of `+ - *` on integers: decide (runtime error recommended, or
   documented wrapping) and test.
4. Fix the UB in `GotoIfFalse` (copy of the value before the `pop_back`).
5. Format of the message consistent with the renderer of T14 (if T14 is not done yet, structure the data
   so that the renderer can use them later).

**Tests.** Division by zero inside a function called by a function (stack trace of 3 levels),
overflow, stack overflow.

**Commit.** `T12: runtime errors with stack traces and arithmetic checks`

---

### T13 — Spans in the source and `SourceFile`

**Goal.** Every token and AST node knows its exact position (start/end) so that the code can be
underlined.

**Steps.**
1. `SourceFile { name, text (UTF-8), lineStarts }` with `lineCol(offset)` and `lineText(line)`;
   it replaces the three `printLine` functions.
2. `Span { fileId, start, end }` (offset in UTF-8 bytes or in code units: choose and document; the
   columns shown to the user must count the characters, beware of CJK/emoji as in
   `example.iki`). Line endings `\r\n` and `\n` treated in the same way (D7), with tests on both.
3. `Token` gets `span()`; `Expr`/`Stmt` get `span()` computed while parsing
   (e.g. `BinaryExpr` = from the start of the left to the end of the right).
4. The chunk saves, besides the line, the column (or the span) per instruction, for the runtime errors.

**Tests.** Spans of multi-byte tokens, of nested expressions, of statements on several lines.

**Commit.** `T13: source spans for tokens and AST nodes`

---

### T14 — Diagnostics engine in the style of rustc

**Goal.** A single infrastructure for errors/warnings, with an output like:

```
error[E0308]: mismatched types
  --> example.iki:12:20
   |
12 |     var x : int = 4.2;
   |             ---   ^^^ expected `int`, found `real`
   |             |
   |             expected due to this
   |
help: use an integer literal
```

**Steps.**
1. `Diagnostic { severity, code, message, primary: Label{span, text}, secondary: [Label], notes,
   help }` and `DiagnosticBag` (collects, counts errors/warnings, maximum limit).
2. Textual `DiagnosticRenderer`: header, `-->` file:line:col, gutter with line numbers, underlines
   `^^^`/`---`, several labels on the same line, labels on different lines, notes/help, optional ANSI colors
   (TTY auto-detection with `isatty`/`_isatty`; on Windows enable the VT processing and the UTF-8 console
   through `platform.h`, respect `NO_COLOR`), width of the Unicode characters.
3. `docs/errors.md`: catalogue of the codes with example and explanation (in the style of `rustc --explain`).
4. The final summary: `error: could not compile `file.iki` due to 3 previous errors; 1 warning emitted`.
5. Scanner, parser, compiler and VM produce `Diagnostic`s instead of exceptions with strings
   (the exceptions can stay as an internal transport, but without printing anything). Remove
   `printOut` and every `std::cout` from the library of the compiler.
6. The test harness (T02) compares, besides code/position, the rendered output in "golden"
   tests (`tests/programs/errors/*.iki` + expected `*.stderr`, updatable with an environment
   variable `IKIZAMA_BLESS=1`, like the `--bless` of rustc).

**Commit.** `T14: rustc-style diagnostics engine and renderer`

---

### T24 — Documentation in English

**Goal.** Apply D8 to the existing documentation: everything in English except `docs/PLAN.md`.
To run right after T14, before T15 (inserted at the request of the user; the number is the first
free one, the order of execution is the one of the table).

**Steps.**
1. Translate into English `CLAUDE.md`, `docs/grammar.md`, `docs/errors.md`, keeping content,
   structure and links; in `CLAUDE.md` write the convention D8 (documentation in English, plan in
   Italian).
2. Check that `README.txt`, the comments of code/tests/CI and the programs in `tests/programs` are
   already in English (they are by convention since T01); correct any exceptions.
3. The later tasks that produce documentation (T18 `docs/bytecode-format.md`, T21 `README.md`,
   error catalogue in T15–T17) write it directly in English.

**Commit.** `T24: English documentation`

---

### T15 — Diagnostics of the parser + error recovery

**Goal.** The parser reports **all** the sensible syntax errors in one go, with
clear messages.

**Steps.**
1. Uniform messages: `expected `;`, found `}``, `expected expression, found `)``, with a label on the
   token found and, when useful, a secondary one on the open construct (e.g. unclosed `(`).
2. Recovery: `synchronize()` revised (statement boundaries and `}`), no `nullptr` in the AST
   (`ErrorStmt`/`ErrorExpr` node or skip), limit of cascading errors.
3. Common cases with `help`: `=` vs `==` in the conditions, missing `;` at the end of a line (label at the end
   of the previous line like rustc), missing type after `:`, missing `->` in the function type,
   keyword used as an identifier, `println` vs `print`.
4. Errors of the scanner (unterminated string, invalid character, invalid escape) in the
   same format.
5. Explicit limit of nesting (parentheses, unary operators, nested calls, blocks) with a
   clean error such as "expression nested too deeply (maximum 256)", instead of the stack overflow
   of the process (see the note of T10). First measure the real current limit in Debug and Release
   on MSVC/GCC/Clang to choose the value.

**Tests.** Golden tests for each message; file with 3 independent errors → 3 diagnostics;
nesting past the limit → error, not a crash.

**Commit.** `T15: parser diagnostics and multi-error recovery`

---

### T16 — Semantic diagnostics of the compiler (divided into T16a–T16e)

The original task was too large for a single iteration: at the request of the user (13/11/2026) it is
divided into five sub-tasks, each with its own commit. Overall goal unchanged: clear type/name
errors, with context, and more errors per compilation. The references to "T16" in the earlier
notes hold for the sub-task that deals with the subject.

---

### T16a — Analysis of the expressions in a single pass

**Goal.** A single analysis per expression that computes type and constant value and annotates them
on the AST, in place of `exprutils::expressionType` (quadratic recomputation of the types) and of the
`ConstexprCompiler` (exceptions as control flow). Base for T16b–T16d.

**Steps.**
1. `ExpressionAnalyzer` (name to confirm): for every node it computes the `Type` and, if constant, the
   value (constant folding), storing them in the node (`Expr::type()`, `Expr::constant()`, excluded
   from the `operator==`); every node is analyzed only once. The name resolution uses
   `resolve()` of T07 as today.
2. The compiler uses the annotations: a constant node becomes a single `Constant` instruction,
   otherwise the code of the children is emitted; no `try/catch` for the folding.
3. Remove the `ConstexprCompiler` and the elimination of the "dead code" based on it: today the
   code considered dead (e.g. `if (false) { ... }`) is not even type checked, and the
   rule is fragile (a block of constant statements only was considered dead). The unreachable
   code will be a warning in T17.
4. The folding never changes the error messages: a constant expression that fails (`42 / 0`,
   overflow) is not folded and fails at run time as today, or it becomes a compile
   error: decide with the user when executing, and test.
5. `exprutils` stays only if it serves something else (today `isArithmeticExpression`, to check whether it is used).

**Tests.** All the existing tests unchanged (same values, output and errors); tests on the annotations
(type and constant for every kind of node); an expression with 200 nested levels analyzed once
per node (no quadratic cost); `if (false) { x; }` with `x` undefined is an error.

**Commit.** `T16a: single-pass expression analysis with types and constants`

---

### T16b — Iterative chains of operators

**Goal.** No practical limit on the length of the chains of left-associative operators
(`a + b + c + ...`, typical of generated code), as Roslyn does.

**Steps.**
1. Analysis (T16a), compilation and constant folding visit the left spine of `BinaryExpr` and
   `LogicalExpr` with a loop (recursion only on the right operands).
2. The other recursive visitors that go through the expressions: `FreeNames` (T10), `AstPrinter`,
   `operator==` of the AST, and the **destructor** of the nodes (the chained destruction of the `shared_ptr`s
   of a deep tree is recursive): make them iterative on the left spine.
3. `Parser::MAX_EXPRESSION_DEPTH` (T15) measures the real recursion depth (the left spine
   does not count) instead of the height of the tree; the nesting limit of T15 stays for the true
   nesting.
4. Measure before and after (maximum depth in Debug and RelWithDebInfo, as in the note of T15).

**Tests.** Chain of 10 000 operands (`v + v + ... + v`, also with `and`/`or` and strings) compiled
and run without a crash, also in GC stress and under ASan in the CI; the nesting limit stays for
the parentheses.

**Commit.** `T16b: iterative operator chains`

---

### T16c — Semantic recovery

**Goal.** More errors per compilation without cascades: an error no longer interrupts the whole top-level
statement (today an error inside a function skips the rest of the function).

**Steps.**
1. `Error` type (internal, never shown): an expression with an error has type `Error`, which is
   compatible with everything and generates no other errors (no cascading "undetermined").
2. The errors of the compiler are recorded in the `DiagnosticBag` (no longer exceptions as
   transport) and the compilation goes on inside functions and blocks; the bytecode is not used if
   there are errors.
3. A variable whose declaration has an error is declared anyway (with type `Error` or
   the annotated one), so the later uses do not give "undefined variable".
4. Review the "cascading errors" notes of T14 and the golden `.stderr` files that contain some today.

**Tests.** Files with multiple errors in the same function and in different functions (one error per
real problem, no cascade), golden files updated.

**Commit.** `T16c: semantic error recovery`

---

### T16d — Semantic messages with labels and suggestions

**Goal.** Type and name errors with context, in the style of rustc (T14).

**Steps.**
1. Mismatched types (declaration, assignment, argument, return, condition) with a primary
   label on the value ("expected `int`, found `real`") and a secondary one on the annotation / parameter /
   signature that imposed the type.
2. Undefined name with the suggestion "did you mean `count`?" (Levenshtein distance on the visible
   names, as for `println` in T15).
3. Redefinition with a secondary label "previous definition here" (it replaces the "see 3:5" in the
   text).
4. Wrong number of arguments with a label on the signature of the function and the list of the parameters.
5. Operator not applicable ("cannot add `bool` to `int`") with labels on both operands.
6. Variable without type and without initializer, uninitialized function type (E0205, E0306)
   with a suggestion.
7. Update `docs/errors.md` with examples taken from the golden files.

**Tests.** Golden tests for every semantic error code (E02xx, E03xx, E04xx).

**Commit.** `T16d: semantic diagnostics with labels and suggestions`

---

### T16e — Internal compiler errors (ICE)

**Goal.** Tell the errors of the user from the bugs of the implementation.

**Steps.**
1. `InternalCompilerError` (exception and diagnostic) for the violated invariants, with a message in
   the style of rustc: "internal compiler error: ..." and a note "this is a bug in the compiler, please report
   it" with the useful data (position, stage).
2. Review every use of `CompileCriticalException` and of the errors without a code: the user errors
   have a code of the catalogue, the rest becomes an ICE (or an `assert` where it is a pure invariant).
3. Distinct exit code / stage in the test harness (`Stage::Internal`) and, after T20, in the executables.

**Tests.** An ICE caused artificially (AST built by hand) produces the expected message and is not
confused with a user error.

**Commit.** `T16e: internal compiler errors separated from user errors`

---

### T17 — Warnings

**Goal.** Useful warnings, which can be disabled.

**Steps.** Unused variable/parameter (`W0001`, prefix `_` to silence it as in Rust),
unused function, unreachable code after `return`, variable never reassigned?
(optional), comparison always true/false between constants (optional). Options of the compiler to
disable them or turn them into errors (`-W error`).

**Commit.** `T17: unused and unreachable code warnings`

---

### T18 — Binary format `.ikb`: specification + complete serialization

**Goal.** Save and reload a compiled program in a complete, portable and robust way
(decision D4).

**Steps.**
1. `docs/bytecode-format.md`: specification of the file:
   - header: magic `IKBC`, format version (`u16 major`, `u16 minor`), flags (debug info present),
     version of the compiler, checksum (CRC32) of the payload;
   - function (recursive): type, name, return type and signature (text format of the `Type` of T06),
     arity, upvalue descriptors, code, constant pool, debug info (RLE lines/columns, file name);
   - constants: tag + payload (`int64` LE, `real64` IEEE LE, `bool`, `none`, length-prefixed
     UTF-8 string, function → recursion).
2. Make the layout of the instructions in memory uniform (op `u8`, operands `i32` LE, packed) and
   `static_assert(std::endian::native == std::endian::little)` (or an explicit conversion), so the
   code is serialized as a block of bytes; remove the per-opcode `serialize*/deserialize*`.
3. Rewrite `ReadWriter` as `BytecodeWriter`/`BytecodeReader` on byte buffers
   (`std::vector<std::byte>`), with separate helpers for files; errors as a dedicated exception
   `BytecodeFormatException` with message and offset.
4. Portability (D7): no `long`/`size_t` in the format (only fixed-width types), `real64`
   serialized bit by bit; reference `.ikb` files versioned in `tests/` (generated once)
   that must load and run identically on all the platforms of the CI.
5. **Round-trip** tests: for every program of `tests/programs` without errors, compile →
   serialize → deserialize → disassemble and compare with the original → run and compare
   value/output. Version compatibility tests (file with a different major → clear error).
6. No direct access to the packed structs of the instructions (`reinterpret_cast` + references to the
   fields = UB): decoding with `memcpy`/reading by value, no bit-field (today
   `OpPrintMapper::newLine` is 1 bit wide). If T11 is already done, remove
   `-fno-sanitize=alignment` from the preset `linux-clang-asan`.
7. CI: cross job that compiles the `.ikb` on Linux and runs them on Windows and macOS (shared
   artifacts) to verify the portability of the format (TODO already present in the workflow).

**Commit.** `T18: complete .ikb bytecode format with round-trip tests`
---

### T19 — Bytecode verifier + robustness tests

**Goal.** The VM can load untrusted files without crashing.

**Steps.**
1. `BytecodeVerifier` run at load time: valid opcodes, instructions not truncated, targets of the
   jumps on instruction boundaries, valid indexes of constants/upvalues, types of the constants
   compatible with the opcode (`Closure` → function constant), stack depth computable
   statically and never negative (simple abstract interpretation), last opcode `Return`.
2. `switch` dispatch with `default` → corrupted binary error; the checks of `IKIZAMA_VM_DEBUG_LEVEL_1`
   become superfluous for verified bytecode.
3. Tests: file truncated at every possible length, wrong magic, wrong version, wrong
   checksum, random bytes changed (fixed seed, N iterations) → always a clean error, never a crash
   (run under ASan in the CI too).

**Commit.** `T19: bytecode verifier and corrupted-file robustness tests`

---

### T20 — Split of the executables

**Goal.** Decision D5: compiler and VM in two separate binaries + a development binary.

**Steps.**
1. Library `ikizama::driver` (new, in `src/core/driver` or `src/apps/common`): pipeline
   `SourceFile → Diagnostics + Function`, loading/saving of `.ikb`, handling of the exit codes.
   Used by the three executables and by the test harness (which today duplicates the pipeline).
2. `ikizamac`: `ikizamac <file.iki> [-o out.ikb] [--disassemble] [--no-debug-info] [--color=auto|always|never] [-W error] [--explain E0308]`.
   Exit codes: 0 ok, 1 compile errors, 64 wrong usage.
3. `ikizama` (VM): `ikizama <file.ikb>`; links only `common` + `vm`. Exit codes: 0 ok (or the int
   value returned by the script? decide), 2 runtime error, 3 invalid binary, 64 wrong usage.
4. `ikizama-dev`: `ikizama-dev run <file.iki>`, `ikizama-dev disasm <file.iki|file.ikb>`,
   `ikizama-dev ast <file.iki>`, option `--time`. It replaces the current `main.cpp` (remove
   `EXAMPLE_FILE_PATH`).
5. Parsing of the arguments written by hand (no new dependency) with `--help` and `--version`.
   On Windows the arguments must be read in Unicode (`wmain` or `GetCommandLineW` → UTF-8) to
   support non-ASCII paths; paths always handled with `std::filesystem::path` (D7).
6. End-to-end tests through CTest: for some programs, `ikizamac` → `.ikb` → `ikizama`, comparison of
   stdout/stderr/exit code with expected files; wrong usage of the parameters.
7. `CMakeLists`: separate targets, `install()` of the three executables.

**Commit.** `T20: split compiler and VM executables plus dev driver`

---

### T21 — Cleanup of the code, CMake, documentation

**Goal.** Reduce the technical debt found by the analysis.

**Steps.**
1. CMake: optimization flags per compiler (`$<CXX_COMPILER_ID>`), `Release` configuration,
   high warnings (`/W4`, `-Wall -Wextra -Wpedantic`) and fixing of the warnings; option
   `IKIZAMA_ENABLE_SANITIZERS`.
2. `README.md` (in place of `README.txt`): what it is, build, use of the three executables, links to
   `docs/grammar.md` (grammar updated: `println`, `return`, function types, `var` with
   inference, `elif`, `none`), `docs/errors.md`, `docs/bytecode-format.md`.
3. Remove/update: obsolete `.vscode/tasks.json`, `example.py`, commented code in
   `example.iki` (turn it into examples in `examples/`), solved `TODO`s.
4. Review of names/duplications: dispatch macros, duplicated `make_mapper`, `stringFormat` with
   ICU quotes (`''`), `assert(!!false)`.
5. `.gitignore`: `*.ikb`, temporary files of the tests.
6. `.clang-format` applied to all the files touched.

**Commit.** `T21: cleanup, build flags and documentation`

---

### T22 — GitHub Actions CI

**Goal.** Every push runs build and tests on several platforms to find regressions.

**Steps.** Workflow with a matrix (D7): Windows MSVC (Debug + Release), Ubuntu GCC (Debug +
Release), Ubuntu Clang with ASan+UBSan and tests in GC stress mode (T11), macOS Apple Clang arm64
(Debug + Release), job `clang-format --dry-run`. A cross job compiles `.ikb` on Linux and
runs them on Windows and macOS (shared artifacts) to verify the portability of the format.
Cache of vcpkg. Badge in the README.

Since it is the only way to verify macOS without an Apple machine, consider moving
this task right after T02.

**Commit.** `T22: CI with sanitizers and formatting check`

---

### T23 — *(optional)* `break`/`continue` and `else` of the loops

**Goal.** Complete the control constructs before the classes, if desired.

**Steps.** Tokens and statements `break`/`continue` (error outside of a loop), pop of the variables of the
scope before the jump, closing of the upvalues; `else` of the loops with the Python semantics (run if
the loop ends without `break`). Remove the error introduced in T05.

**From T17.** With `break` a loop with an always `true` condition can end: update
`Compiler::diverges()` (used by the check of the `return`s, E0400, and by the unreachable code, W0004): a
loop diverges only if its body does not contain a `break` that concerns it. Review W0006 too, which does not
report `while (true)` because today it is the only way to write an infinite loop.

**Commit.** `T23: break, continue and loop else`

---

### T25 — Namespaces

**Goal.** Group declarations under a name (D9), base for modules and libraries.

**Steps.**
1. Scanner: token `COLON_COLON` (`::`), with tests (`a::b`, `a : : b` stays an error, `::` inside
   the strings). Update the table of `AstPrinter` (see the note of T08).
2. Grammar (`docs/grammar.md`): `namespaceDecl → "namespace" IDENTIFIER "{" declaration* "}"`,
   allowed only at top level or inside another namespace (not in functions and blocks);
   `qualifiedName → IDENTIFIER ( "::" IDENTIFIER )*` where today there is `IDENTIFIER` in the expressions
   (variables, calls, assignments).
3. Semantics: the namespace is a scope with a name, its members live as long as the script (global
   slots, not locals of a block); inside the namespace the names are also used without
   qualification; from outside only qualified. A namespace is in the same name space as
   variables and functions (D3: no variable and namespace with the same name in the same scope).
   Decide with the user when executing: namespaces that can be reopened (`namespace a {}` twice in the
   same file) yes/no; allow `var` (state) in the namespaces or only functions.
4. Hoisting (T10) applied to the members of a namespace too.
5. Diagnostics: new codes in `docs/errors.md` ("namespace 'geo' has no member 'aera'" with a
   suggestion, namespace used as a value, `::` on something that is not a namespace).

**Tests.** Qualified and unqualified access, nested namespaces, mutual recursion between namespaces, errors
(nonexistent member, redefinition, namespace in a function), golden `.stderr`.

**Commit.** `T25: namespaces with qualified access`

---

### T26 — Modules: `import` of `.iki` files and `export`

**Goal.** Programs on several files (D9): every file is a module, `import` makes the
exported names of another file accessible.

**Steps.**
1. Syntax: `import "path/file.iki" ( "as" IDENTIFIER )? ";"` only at the start of the file (before
   every other declaration); `export` in front of `fun`, `var`, `namespace` at the top level of the
   module. The name of the module is the name of the file without extension (it must be a valid
   identifier, otherwise `as` is needed). The exported names are used as `geo::area` (the same `::` of T25).
2. Resolution of the paths relative to the importing file, normalized with `std::filesystem` (D7:
   separators, upper/lower case on Windows and macOS, non-ASCII paths); a module imported by several
   files is the same module.
3. Graph of the imports: loading from the driver of T20 through a `ModuleLoader` interface
   (replaceable in the tests with files in memory); cycle → error with the chain
   (`a.iki → b.iki → a.iki`); topological execution order, every module initialized once
   before those that import it.
4. Diagnostics on several files: multiple `SourceFile`s with `Span::fileId` (T13), the renderer shows the
   right file for every label (also labels in different files in the same diagnostic). New
   codes: file not found, cycle, name not exported ("'helper' is private in module 'geo'"),
   import after other declarations, conflict between the name of the module and local names.
5. Bytecode: a program becomes a set of module functions; decide (and document in
   `docs/bytecode-format.md`) whether `ikizamac` produces a single `.ikb` with all the modules (recommended
   for the executables) or a `.ikb` per module; the exported names stay resolved at compile time
   (no lookup by string at run time).
6. Test harness: the UI tests can be folders with several files (`tests/programs/modules/<case>/`
   with `main.iki`).

**Tests.** Simple import and with an alias, chain of three modules, diamond (A imports B and C, which
import D: D initialized once), cycle, private name, missing file, path with `..` and non
ASCII, type errors across the modules with labels in the right file.

**Commit.** `T26: modules with import and export`

---

### T27 — Native standard library; `print`/`println` as functions

**Goal.** Functions implemented in C++ in the VM, organized in importable native modules
(D9); `print` and `println` become library functions.

**Steps.**
1. Native functions: new object `NativeFunction` (name, signature `Type`, pointer to a C++ function
   that receives the arguments and returns a value or a runtime error) callable by `Call` like
   the closures, with stack trace (`at io::println (native)`). The signature is checked by the
   compiler as for the Ikizama functions.
2. Native modules registered in a `NativeRegistry` (compiler: signatures; VM: implementations),
   imported with `import io;` (name without quotes = library module; with quotes = file,
   T26). First core: `io` (`print`, `println`), `math` (`abs`, `min`, `max`, `sqrt`, `floor`,
   ...), `strings` (`length`, `substring`, conversions `toString`/`parseInt`), `time`. The catalogue
   of the functions is documented in `docs/stdlib.md` (English, D8).
3. `print`/`println`: remove keywords, `PrintStmt` and the opcode `Print`; they become
   `io::print`/`io::println`. Decide with the user when executing: how to express "any type"
   in the signature (special type reserved to the natives, overloads per type, or explicit conversion
   with `strings::toString`) and whether to offer a form to import single names
   (`import io::{print, println};`) in order not to qualify every call.
4. Migration: all the test programs, `example.iki`, `docs/grammar.md` and the golden `.stderr` files
   updated mechanically (script), checking that output and values do not change.
5. The output stays on the stream of the VM (`VirtualMachine(std::ostream&)`), so the tests still
   capture the output of `io::println`.

**Tests.** Every native function (normal cases and runtime errors), call of a native through a
variable of function type, type errors on the arguments of the natives, stack trace with a native
frame, all the UI tests migrated.

**Commit.** `T27: native standard library; print and println as library functions`

---

### T28 — Compiled Ikizama libraries

**Goal.** Distribute Ikizama modules already compiled and import them by name (D9).

**Steps.**
1. Library format (extension of the format of T18, documented in
   `docs/bytecode-format.md`): name and version of the library, modules contained, table of the
   exported symbols with their signatures (`Type`), bytecode and debug info. Verified at load time (T19).
2. `ikizamac --lib <name> <file.iki...> -o <name>.ikl` (extension to confirm) compiles a
   library; `import geo;` looks for `geo` in the search path (`--lib-path`, environment
   variable `IKIZAMA_PATH`, standard folder next to the executable), after the native modules.
3. The compiler checks the types by using the symbol table of the library without the sources;
   the VM loads the library when the program imports it. Incompatible version → clear
   error.

**Tests.** Library compiled and used by a program; missing library; symbol not exported;
incompatible version; the same library imported by several modules loaded once; CI job that
compiles a library on one platform and uses it on another (D7).

**Commit.** `T28: compiled Ikizama libraries`

---

### T28b — Enums in the compiled libraries

Found during T81 (bug noted on 30/11/2026 in T64, still open): a program that used an enum exported by a
`.ikl` made `ikizamac` crash (`std::out_of_range` from `m_enums.at()`), because the `.ikl` did not export the enums.
Decision of the user of 09/12/2026: complete support before the 0.1.

**Goal.** The enums of a library (with and without data, generic, exported or not) usable by the importers like
those of the program.

**Steps.**
1. Format 4.24: at the end of the file the enums of the library (`Function::EnumExport`: exported name, id, values or variants
   with the types of the fields, type parameters, deprecations) and the enums that the script uses from the imported libraries
   (`Imports::Enum`, with their shape, `EnumExport::shape()`).
2. Compiler: `collectExports()` writes the enums declared by the library; `linkLibrary()` rebuilds them
   (`declareLibraryEnum()`: `EnumInfo` without a declaration, with `library`), `importCompiledLibrary()` declares the
   exported ones; `canonicalType()` gives the `Sum` types read from the file the layout of their enum.
3. An enum is "used" (`EnumInfo::used`) when the code writes its descriptor (`enumDescriptor()`), verifies it in
   a `match` or reads the field of a variant; the linker compares the shape of the used enums (E0601). An unused enum
   can change.

**Tests.** `LibraryTests.enums` (values, `values`/`fromInt`, variants by position and by name, `match`, `is`, generics,
enum not exported, enum in a namespace, enum of a library passed by another one, keys of maps, GC in stress),
`LibraryTests.enumsDeprecatedAndChanged` (deprecations, compatibility, E0601), `BytecodeTests.libraryAndImports`.

**Commit.** `T28b: enums in compiled libraries`

---

### T29 — External native extensions

**Goal.** Load at run time dynamic libraries written in C/C++ that add native
modules (D9).

**Steps.**
1. Stable C API in a public header (`ikizama/extension.h`): version of the API, entry
   function exported by the library that registers modules and functions (name, textual signature,
   callback), types of the exchanged values (none/bool/int/real/string), reporting of runtime
   errors. No C++ type in the ABI (different compilers on Windows/Linux/macOS).
2. Dynamic loading only in `platform.h` (`LoadLibraryW`/`GetProcAddress`, `dlopen`/`dlsym`),
   search in the same path as the libraries of T28, check of the version of the API.
3. Safety: the extensions have full access to the process; the loading is explicit
   (`import` of a module that declares itself an extension, or option `--allow-native`):
   decide with the user when executing.
4. Example extension in the repository (built by the CI on all three platforms) and
   documentation in `docs/extensions.md`.

**Tests.** Example extension loaded and used; library missing or without the entry function;
incompatible version of the API; runtime error raised by a function of the extension with
stack trace.

**Commit.** `T29: external native extensions`

---

### T30 — `typename`: type aliases and `typeof`

**Goal.** First part of D10: give names to the types and obtain the type of a value.

**Steps.**
1. `typename Name = type;` (top level, in the namespaces and in the blocks, with the scope rules of D3):
   an alias is interchangeable with the type it names (structural typing, like the aliases of
   C++/TypeScript). Recursive aliases → error. The aliases can be exported (`export typename`, T26).
2. `typeof(expr)`: returns the name of the type as a `string` (form of `Type::toString()`). With the
   static types it is known at compile time; it becomes useful at run time with the unions (T32): decide
   when executing whether to return a `string` or a value of a comparable `Type` type.
3. In the error messages show the alias used by the user when there is one (`expected 'Callback',
   found 'int'`), as rustc does.
4. New codes in `docs/errors.md`.

**Tests.** Aliases of simple and function types, aliases of aliases, aliases as parameter and return,
`typeof` on every type, errors (recursive alias, redefinition, undefined alias), golden files.

**Commit.** `T30: type aliases and typeof`

---

### T31 — Enums

**Goal.** Enumerated types (D10).

**Steps.**
1. `enum Color { Red, Green, Blue }` (top level and in the namespaces), values as `Color::Red`
   (`::` of T25). Decide when executing: explicit integer values (`Red = 1`), explicit
   conversion from/to `int` (`Color::fromInt`, `toInt`), name as a string (`toString`),
   iteration on all the values.
2. Nominal type: `Color` is different from `int` and from every other enum; `==`/`!=` between values of the
   same enum; ordering yes/no (decide).
3. Representation in the VM: integer with a static type (no heap object); `print` shows the
   name (`Color::Red`).
4. Prepare the ground for an exhaustive `match` (possibly, with T32): an `if`/`elif` on all the
   values does not serve as a proof of completeness.

**Tests.** Declaration and use, comparison, enum as parameter/return/field, errors (nonexistent
value with a suggestion, comparison between different enums, duplicated enums).

**Commit.** `T31: enums`

---

### T32 — Union types (variant)

**Goal.** The variant type of D10: a value that can be of one among several types, checked at
compile time.

**Steps.**
1. Type `A | B | ...` in every type position (also with aliases of T30); normalization
   (`int | int` = `int`, order irrelevant, nested unions flattened); `T` is assignable to
   `T | U`.
2. `x is T` (`bool` expression) and **narrowing** of the type: in the true branch of `if (x is int)`
   `x` is `int`, in the false branch the rest of the union; with `and`/`or`, early `return`s and
   assignments that invalidate the narrowing. Consider an exhaustive `match` on the types.
3. Operations on a union that is not narrowed: only those valid for all the members (e.g. `==` if
   allowed by D2 for every pair), otherwise an error that suggests `is`.
4. VM: the values are already tagged with their type at run time, so `is` is a check of the tag
   (plus the function/enum/class type when additional information is needed).
5. `string | none` as an optional value; consider a sugar `string?` (decide).

**Tests.** Assignment, narrowing in all the control constructs, `typeof` at run time,
unions with functions and enums, errors (use without narrowing, `is` with a type not in the union),
golden files.

**Commit.** `T32: union types with is and narrowing`

---

### T32a — Exhaustive `match` on types and enums

**Goal.** A construct that chooses a branch by type (unions, T32) or by value (enums, T31) and that the compiler
checks to be complete (decided by the user on 16/11/2026: separate from T32).

**Steps.**
1. Syntax to decide when executing (e.g. `match (x) { int => ..., string | none => ..., }`, block or
   expression arms, `else`); for the enums the values (`Color::Red => ...`).
2. Narrowing of the type in the arm (it reuses the "facts" of T32: `ExpressionAnalyzer::Facts`); completeness: every member
   of the union / every value of the enum covered, otherwise an error with the list of the missing ones; unreachable arms:
   warning.
3. Code: a chain of `TypeTest`/comparisons; a complete `match` diverges if all the arms diverge (for E0400).
4. Semantic model, TextMate grammar, documentation.

**Decisions of the user (30/11/2026).** Arms `pattern => value` separated by commas, catch-all arm **`_`** (the
same wildcard as the patterns of T62, nestable: `(_, 0)`). **Statement and expression**, like `if` (T56): at the start of
a statement it is the statement (expression or block arms `{ ... }`), elsewhere an expression (value arms). **Patterns**:
types (`int`, `string | none`), values of the enums (`Color::Red`), variants with their fields (`Shape::Circle(r)`,
`Shape::Rect { width: w }`), tuples (`(a, _)`), `_`, **and also** constants (`0`, `"yes"`, `true`), alternatives `A | B` and
guards `pattern if cond =>`; the arms with a guard and the constants of `int`/`string` do not count for the completeness.
**Binding**: if the subject is a variable it is narrowed in the arm (like `is`), and a pattern can give a name to the value with
`name : type` (needed when the subject is a call).

**Tests.** Unions and enums, completeness and missing ones, duplicated arms, `match` as an expression (if chosen), golden files.

**Commit.** `T32a: exhaustive match`

---

### T32b — Unions with ambiguous members: type at run time

**Goal.** Remove the restriction of T32 (E0317): today a union cannot have two members that the VM does not
tell apart, because a value knows only its kind (and the class of an instance). It is fixed by giving the values
the type information that is missing, without "boxing" them (choice of T32), in the three cases:

1. **Enums** (`int | Color`, `Color | Size`): a value of an enum is an `int`. `Constant` has a tag of 1 byte and 7 bytes
   of padding before the data: a 32-bit enum index fits there without enlarging the value. `Color::Red`
   becomes an `int` tagged with the enum (0 for the `int`s); the operations on the `int`s ignore the tag,
   `TypeTest` compares it, `Enum::Name` can use it for the unions too (printing of `int | Color`). To verify:
   that the tag survives every copy/operation (the arithmetic of `toInt()` removes it), the format of the constants
   in the `.ikb` (the enum constants must be written with their tag: format version), the keys of the
   maps (`MapKey` with the enum), the embedding (the host sees the `int`).
2. **Lists and maps** (`list<int> | list<string>`): `ListObject`/`MapObject` keep the type of the elements (a
   pointer to a shared type or an index in a table of the types of the program). `NewList`/`NewMap` receive the
   type from the compiler (a constant operand: it changes the shape of the instruction, major version or new
   instructions), also for the empty containers; the native functions that create lists pass it to `makeList()`
   (`NativeContext`), `keys()`/`values()` derive it from the map. With the generics (T33) the type can be a
   parameter: for this reason T32b comes after T33.
3. **Functions** (`((int) -> int) | ((string) -> int)`): a closure knows its `Function`, which has the type; a
   native function has the type; a bound method the type of the method without `this`. It is enough that `hasType` compares the
   declared type instead of the kind only: the simplest case of the three.

**To heal (T33a, decision of the user of 28/11/2026).** With the tag of the enums the exclusions of T33a must be removed:
the constraint `printable` must accept the enums (`satisfies()` in `types.cpp`, E0324 with the suggestion `c.toString()`),
`io::print`/`io::println`/`strings::toString` and the interpolation the unions with an enum (E0307 and E0316 with the
suggestion "test it with `is` first"): the `Format` uses the tag to write `Color::Red` instead of the number.
Update `docs/grammar.md` (table of the constraints), `docs/stdlib.md` ("Printable values"), `docs/errors.md` and the tests
`generics/error_printable`, `unions/error_print_enum` (they become programs that pass).

**Steps.** Start from the functions (only the VM, no format change), then the enums, then the containers; for each one
remove the case from `indistinguishableMembers()` (E0317 stays for what cannot be told apart yet, or disappears),
update `TypeTest`, the verifier, `docs/bytecode-format.md`, `docs/grammar.md` (rules of the unions) and the
error catalogue. Measure the cost (T38): the tag of the enums is free, the type of the containers costs a
pointer per object.

**Tests.** `is` and `typeof` with every pair that was forbidden; narrowing; printing of `int | Color`; containers empty
and created by native functions; `.ikb` round trip; embedding; GC stress.

**Commit.** `T32b: unions of members told apart at run time`

---

### T32c — Refinements of `match`: subclasses in the coverage, fields by name in the semantic model

**Goal.** Close the two limits left after T32a (notes of T32a, "Not done").

**Steps.**
1. **Subclasses in the coverage** (`Coverage` in `matchanalysis.cpp`): today a type test that covers only a part
   of a constructor (a subclass, a narrower tuple alias) has as its key the signature of the type, so two arms
   cover the same part only with the same type. The covered part becomes the type itself (or the value, for the
   literals): an earlier arm covers that of the arm under check when its type contains it
   (`isAssignable(earlier, arm)`), so `Dog` after `Mammal` is unreachable (W0010). The completeness does not change (a
   subclass never covers the whole class).
2. **Fields by name in the semantic model**: in `Shape::Rect { width: w }` the name of the field is recorded as an access
   to the member (like `s.width` in T64): hover, definition, references. In the short form `{ width }` the token stays
   the new name of the arm (a single symbol per position). First check that the fields of the variants have a symbol
   to which the references can be linked; if it is missing, add it.

**Tests.** `match/unreachable.iki` (subclass after the class, tuple alias), `SemanticModelTests.Match` (hover and
references of a field by name), fuzz of the model.

**Commit.** `T32c: refine the coverage of subclasses and record the fields in match patterns`

---

### T33 — Generics

**Goal.** Type parameters (D10), needed by containers and generic classes.

**Steps.**
1. Generic functions: `fun first<T>(a : T, b : T) : T`; generic function types where they are needed.
2. Inference of the type parameters from the arguments; explicit instantiation in the expressions
   (ambiguity of `<` with less-than: decide when executing between `f<int>(x)` with disambiguation
   rules or a form such as `f::<int>(x)`).
3. Implementation strategy: **type erasure** (the VM has tagged values, so a single
   bytecode per generic function, all the type checking at compile time) unless reasons against it
   come up when executing.
4. Constraints on the type parameters (e.g. `T` comparable or orderable for `map`/`set` and `sort`):
   decide whether to introduce them here or with the classes.
5. Error messages with the instantiated types (`expected 'int', found 'string' (T = int)`).

**Tests.** Generic functions with one and more parameters, inference, explicit instantiation,
generics with unions and functions as arguments, inference and constraint errors, golden files.

**Commit.** `T33: generic functions`

---

### T33a — Printable values: unions and the constraint `printable`

**Goal.** Print and convert to text a value whose type is known only at run time (request of the user of
27/11/2026, born from `fun printlnT<T>(a : T) { println(a); }`, today E0307). Two parts, done together (the second uses the
mechanism of the first).

**Steps.**
1. **Unions to the printable natives**: when no overload of `io::print`/`io::println`/`strings::toString`
   matches and the argument is a union of printable types (`none`, `bool`, `int`, `real`, `string`, enum), the call
   is accepted and the value is converted according to its type at run time (for the enums the descriptor is needed: decide whether
   to allow them right away). Decide the mechanism: an instruction or an operation of `TypeTest`/`Format` that gives the text of the
   value, then the `string` overload; rules of the choice of the overloads in `docs/stdlib.md`.
2. **Constraint `printable`** (next to `equatable`, `ordered`, `key`, T33): satisfied by the printable types and by their
   unions; in the body a `T : printable` is passed to the natives of step 1 and interpolated (`$"{a}"`, today E0316), with the
   same mechanism at run time (type erasure). Signatures: `'T:printable` (new minor version of the format), `satisfies()`,
   messages of E0324 and of the suggestion of E0316.
3. Documentation (`docs/grammar.md`, `docs/stdlib.md`, `docs/errors.md`), example in `examples/tour.iki`.

**Tests.** Unions printed for every member type, overloads chosen as before when a type matches, `printable` with
inference and errors (E0324 for a list or a class), interpolation of a `T : printable`, `.ikb` round trip,
compiled libraries with `printable` functions, golden files.

**Commit.** `T33a: printable values`

---

### T33b — Standard library and generics

**Goal.** Request of the user of 28/11/2026, after a check of the standard library that followed T33a: the
functions with an overload per type, or that want only strings, cannot be used with a `T` or with a union, and the rule
of the enums as text of T31 holds even where it makes no sense.

**Steps.**
1. **Generic natives**: a native function can have a generic type (`Type::genericFunction`, erased like T33: a
   single implementation that looks at the value at run time), inferred and checked like that of the functions of the script
   (constraints, E0322 as a value without type arguments); signatures in the `.ikb` like those that already exist since 3.10.
   `math::min`, `math::max` become `<T : ordered>(T, T) -> T`, `math::clamp` `<T : ordered>(T, T, T) -> T` (also
   for strings and enums).
2. **Constraint `numeric`** (`int`, `real`; not the unions, which would mix an int and a real): it allows the arithmetic
   operators (`+ - * / %`, the unary minus) and implies `ordered`, `equatable` and `printable`. `math::abs` becomes
   `<T : numeric>(T) -> T`, `math::pow` `<T : numeric>(T, T) -> T`. The implications between constraints in a single function
   (`implies()`), used by `satisfies()`.
3. **`strings::join<T : printable>(list<T>, string)`** and **`strings::format`** with printable values
   (`<T : printable>(string, list<T>)`, `(string, map<string, T>)`): so the numeric specifications are really useful
   (today `format("{0:.2}", ["3.14159"])` gives `3.`, the precision of a string). Generic overloads are needed: the choice
   tries the inference on every overload. A constant template is checked by the compiler (syntax and, with `T` of a
   single type, the specifications); the rest stays at run time.
4. **Enums as text only where it makes sense**: the rule of T31 (an enum given to a `string` parameter of a native stands for its
   name) only for the natives marked `convertsToText` (T33a); `strings::length(Color::Red)` and
   `strings::parseInt(Color::Red)` become E0300 with the suggestion `c.toString()`. Incompatible change.
5. Documentation (`docs/grammar.md`, `docs/stdlib.md`, `docs/errors.md`), example in the tour.

**Tests.** Generic natives with inference, type arguments, violated constraints, as values; `numeric` with every operator
and its errors; `join`/`format` with every printable type and with unions, valid and invalid specifications, wrong constant
templates; the enums refused by the other natives; `.ikb` round trip, compiled libraries, golden files.

**Commit.** `T33b: generic natives and printable values in the standard library`

---

### T34a — Simple classes and classes of the host

**Goal.** The part of the classes (D10) that does not depend on unions and generics, moved earlier
(decision of the user of 15/11/2026): types defined by the user with fields and methods, and **classes of the host**
(types declared by an application with native methods), which T45 uses for the objects of the host. Inheritance,
`override`, `super`, abstract ones and visibility stay in T34.

**Steps.**
1. `class Point { var x : real; var y : real; fun init(x : real, y : real) { ... } fun length() : real { ... } }`:
   fields (with a type and an optional initial value), constructor (form to decide when executing: `init` or name
   of the class; call `Point(1.0, 2.0)`), methods, `this` (token already reserved). Only at the top level of a file
   or in a namespace, like `namespace`; exportable from a module (T26) and reachable with `use`.
2. Types: a class is a **nominal** type (new kind of `Type` with an identity: qualified name + module), usable
   in variables, parameters, returns and function types; instances by reference; `==`/`!=` by identity; no
   implicit conversion. No default value for a variable of class type (as for the functions, E0205)
   as long as there is no `none` in the unions (T32).
3. Access to the members with `.` (`p.x`, `p.x = 3.0`, `p.length()`), also chained (`a.b.c()`); a method used as a
   value (`var f = p.length;`) is a closure bound to the instance (decide whether to allow it right away). Errors: nonexistent
   member (with "did you mean"), assignment to a method, field not initialized by the constructor (decide:
   compile error or default value of the type).
4. **Classes of the host**: registered in the `NativeRegistry` (T27) next to the functions (`NativeClass`: name, native
   methods with their signature, optional constructor, opaque data of the host, finalizer called when the GC collects
   the instance); used like the others (`var hana : stage::Actor = stage::actor("hana"); hana.say("…");`). A script
   cannot extend them (there is no inheritance) nor read their internal data.
5. VM and GC: instances as objects of the heap (T11) with the fields as children in the marking; new instructions
   (creation of the instance, reading/writing of a field, method call: decide whether `GetField` + `Call` or
   a single instruction); verifier (T19) and `.ikb` format (description of the classes, classes of the host by name
   like the natives of T27; new minor or major version depending on the change), disassembler.
6. Tools: TextMate grammar (`class`, `this`), `docs/grammar.md`, error catalogue.

**Tests.** Fields, constructors, methods, `this`, instances shared by reference, classes in the namespaces and in the modules,
classes of the host (native methods, finalizer called by the GC in stress mode, opaque data), errors (nonexistent member,
wrong type, class used as a value, constructor with wrong arguments), GC with graphs of objects and cycles,
`.ikb` round trip, golden files.

**Commit.** `T34a: simple classes and host classes`

---

### T34 — Classes with single inheritance

**Goal.** Classes (D10), on top of the simple classes of T34a: inheritance, `override`, `super`, abstract ones and
visibility. The tokens `class`, `this`, `super` are already reserved by the scanner.

**Steps.**
1. *(Done in T34a: fields, constructor, methods, `this`, access with `.`, instances in the heap, classes of the host.)*
   The classes of the host stay not extensible by the scripts, unless decided otherwise here.
2. Single inheritance `class Circle : Shape`, call of the base constructor, `super.method()`;
   virtual methods with mandatory `override` (error if it is missing or if there is nothing to
   override); dispatch through the table of the methods (vtable) built at compile time.
3. `abstract` classes and methods: an abstract class cannot be instantiated; a concrete class must
   implement all the abstract methods (error with the list of the missing ones).
4. Visibility `public`/`private`/`protected` for fields and methods (default to decide), checked
   at compile time with clear errors.
5. Generic classes `class Box<T>` (T33) and classes exportable from the modules (T26).
6. Types: a class is a nominal type; a subclass is assignable to the base; `is` (T32)
   works on the classes too (with narrowing).
7. Bytecode and `.ikb` format (T18): new instructions (creation of an instance, get/set of a field, method
   call) and serialization of the classes.

**Tests.** Fields and methods, constructors with inheritance, override and `super`, polymorphic calls,
abstract ones, visibility, generic classes, GC with graphs of objects (also cycles), stress mode,
errors (missing override, abstract class instantiated, private member, nonexistent field), golden files.

**Commit.** `T34: classes with single inheritance`

---

### T34b — Attributes `#[...]`

**Goal.** Decision of the user of 28/11/2026 (way "A", on the model of Rust): a **general** mechanism of
attributes on the declarations, to tell the compiler something about a declaration without adding keywords. The
first use are the constraints of the classes (T34c); then the tests (`#[test]`, T44f), the reading and writing in JSON
(`#[derive(json)]`, T44d), the deprecations (`#[deprecated("...")]`). To do before the 1.0, so that the syntax is
stable. `#` because `@` already belongs to the labels of the loops (T37).

**Steps.**
1. **Syntax** (`docs/grammar.md`): `attribute → "#[" IDENTIFIER ( "(" arguments ")" )? "]"`, one or more before a
   declaration (class, function, method, enum; fields and variables if an attribute asks for it); arguments: names and
   literals (perhaps `name = value`); new token in the scanner, `#` alone stays an invalid character.
2. **Rules**: a catalogue of the known attributes (name, where they go, arguments), checked by the compiler: unknown
   name (with "did you mean"), wrong place, wrong arguments, repeated: new errors in the catalogue
   (`docs/errors.md`). No attributes defined by the user (perhaps after the 1.0).
3. **AST and tools**: attributes on the nodes of the declarations, `ikizama-dev ast`, semantic model (T50: completion
   of the names after `#[`, hover with the description), TextMate grammar, documentation of the symbols; the parser tolerates them
   on incomplete code like the rest.
4. **First simple attribute** to try the mechanism from end to end: `#[deprecated("message")]` on functions,
   classes and methods (new warning at every use, also from a compiled library: it goes in the table of the exports, a
   minor version of the format), or another one chosen when executing.

**Tests.** Parser (positions, errors, incomplete code), every error with a golden file, LSP (completion and hover), fuzz of the
semantic model, `.ikb`/`.ikl` round trip of the attribute that requires it.

**Commit.** `T34b: attributes`

---

### T34c — Printable, comparable classes and keys of maps

**Goal.** Decision of the user of 28/11/2026, on the model of the traits of Rust reduced to the constraints that already exist
(D10 stays: no interfaces defined by the user). A class declares that it satisfies `printable`, `equatable`,
`ordered`, `key` with the attributes of T34b: so its instances are printed, compared, act as keys of the maps and
are passed to the generics with those constraints (`math::max`, `strings::join`, `println`). A method does not become special because of its
name (nothing is enabled by accident): what counts is the attribute.

```
#[derive(equatable, key)]          // equals and hash generated field by field
#[implements(printable, ordered)]  // toString and compare written by hand
class Point {
    public var x : int;
    public var y : int;
    fun toString() : string { return $"({this.x}, {this.y})"; }
    fun compare(other : Point) : int { ... }
}
```

**Steps.**
1. **Methods of the contract**: `printable` → `toString() : string`, `equatable` → `equals(other : C) : bool`, `ordered`
   → `compare(other : C) : int` (implies `equatable`), `key` → `hash() : int` plus `equals`. With `#[implements]` they must be
   written (signature checked, new errors); with `#[derive]` they are generated from the fields (`equals`/`hash` field by field,
   `compare` lexicographic in the order of the fields, `toString` as `Point(x: 1, y: 2)`), only if the fields in turn satisfy
   the constraint (error that points at the field). To decide: visibility of the methods (public?), direct use
   (`p.equals(q)`), what to write if one is derived and one written.
2. **Inheritance**: the subclasses inherit the constraints and the methods; an `override` stays possible; decide the
   symmetry of `equals` between a base and a subclass (like Kotlin/Java or like Rust, where the type is a single one).
3. **Semantics**: `==`/`!=` of an `equatable` class call `equals` (today identity, T34a); a way is needed for the
   identity (`===` or a function, to decide); `<`... call `compare`; `println`/`$"{p}"`/`strings::toString`
   call `toString`; the maps with class keys use `hash` and `equals`.
4. **Types**: `satisfies()` knows the constraints declared by the classes (today it looks only at the `Type`: the table of the
   classes is needed, or an information in the type); unions with `printable` classes (T33a).
5. **VM**: `Binary`, `Format` and the operations of the maps on an instance call the method from the table of the class
   object (T34), with the re-entry of the VM (`VirtualMachine::call()`, T45): catchable errors, GC during the call,
   step limits; with the erased generics it is the only way. `.ikb` format: the constraints and the indexes of the methods in the
   class constants and in the classes of the libraries (version to decide).
6. **Classes of the host** (T34a): a `NativeClass` can declare the same constraints with native methods.
7. **Completion of the arguments of the attributes** (request of the user, postponed from T34b): inside `#[derive(`,
   `#[implements(` the LSP proposes the constraints (`printable`, `equatable`, `ordered`, `key`) without those already written; inside
   `#[deprecated(` the names of the parameters (`note = `, `since = `). The catalogue of `attributes.h` says for every parameter the
   values allowed (a closed list of names, or any string), so the same mechanism holds for the later
   attributes (`#[derive(json)]` of T44d, `#[test]` of T44f).
8. Documentation (`docs/grammar.md`, `docs/errors.md`, `docs/stdlib.md`, `docs/embedding.md`), example in the tour.

**Tests.** Every constraint derived and written; wrong signatures; fields that do not satisfy; inheritance and override; maps and
sets with class keys (many hash collisions); generics (`math::max` of instances, `strings::join`); errors
raised by `equals`/`toString` and caught; GC stress during the calls; compiled libraries; classes of the host;
LSP session of the completion of the arguments (after `(`, after `,`, with an argument already written).

**Commit.** `T34c: printable, comparable and hashable classes`

**Decisions of the user (01/12/2026).**
- **Identity**: new operators `===` and `!==` (like Kotlin), for every class, also not `equatable`; `==` of an
  `equatable` class calls `equals`, of a class without the constraint it stays the identity.
- **Visibility**: the methods of the contract are public (with T61b all the methods are by default); writing them
  `private`/`protected` is an error; they are also called directly (`p.equals(q)`, `p.toString()`), the derived ones
  too.
- **Inheritance**: the derived methods are generated in the class that declares the constraint, on its fields (also the
  inherited ones), and are inherited by the subclasses; the derived `equals` is true only between instances of the **same class at
  run time** (symmetric: `Dog("x") != Cat("x")`); a subclass can repeat `#[derive(...)]` to include its own
  fields, or `override`.
- **Keys**: `#[derive(key)]` requires all the fields to be `const` (error on the field, like the `frozen=True` of the
  dataclasses of Python); with `#[implements(key)]` the responsibility is of who writes `hash`.

---

### T34d — Arithmetic operators of the classes

**Goal.** Request of the user of 28/11/2026: the classes define `+`, `-`, `*`, `/`, `%` and the unary minus on their
instances (vectors, matrices, fractions, money, durations), like `Add`/`Mul` of Rust, with the same mechanism as T34c:
a method with the name of a contract counts only if the class declares it with `#[implements(...)]`.

```
#[implements(add, multiply, negate)]
class Vector {
    fun add(other : Vector) : Vector { ... }       // v + w
    fun multiply(k : real) : Vector { ... }        // v * 2.0
    fun negate() : Vector { ... }                  // -v
}
```

**Steps.**
1. **Contracts**: a name per operator (`add`, `subtract`, `multiply`, `divide`, `remainder`, `negate`); signature
   checked; the type of the right operand free (`Vector * real`) but one per method, or several methods (overloads): to
   decide; the type of the result free.
2. **To decide**: the left operand of another type (`2.0 * v`: a "right" method like the `__rmul__` of Python,
   or nothing); `+=` and the other compound ones (derived from the operator, as today); the commutativity is not presumed; a constraint
   of the generics for the types with the operators (extend `numeric`? a constraint per operator?).
3. **Analysis and VM**: the analyzer chooses the method from the static types (direct call, no cost for the `int`s);
   for a `T` of a generic with a constraint, the instruction `Binary` calls the method from the class object as in T34c.
4. Inheritance and override, classes of the libraries and of the host, documentation, tour.

**Tests.** Every operator, mixed operands, compound ones, inheritance, signature and type errors, generics, exceptions in the
methods, compiled libraries; golden files.

**Commit.** `T34d: arithmetic operators of classes`

**Decisions of the user (01/12/2026).**
- **Names**: verbs everywhere, the same for the constraint, the contract and the method: `#[implements(add, multiply)]`,
  `<'T : add>`, methods `add`, `subtract`, `multiply`, `divide`, `remainder`, `negate` (like `T: Add` of Rust).
- **Overloads**: a class can have several methods for the same operator (`multiply(k : real)` and
  `multiply(w : Vector)`); the analyzer chooses from the static types.
- **Left operand of another type**: "right" methods `addRight`, `subtractRight`, `multiplyRight`,
  `divideRight`, `remainderRight` (like `__rmul__` of Python): `2.0 * v` calls `v.multiplyRight(2.0)` only if the type
  on the left has no operator for that operand; same contract as the operator (`#[implements(multiply)]`
  allows `multiply` and/or `multiplyRight`, at least one); the commutativity is never presumed.
- **Compound ones**: `v += w` is `v = v + w` (no `addAssign` contract).
- **Generics**: a constraint per operator (`add`, ..., `negate`), satisfied by `int`/`real` (`add` also by `string`)
  and by the classes that implement it; `numeric` stays for `int`/`real`; the instruction `Binary` calls the method
  from the class object as in T34c. A type parameter can have **several constraints** joined by `+`
  (`<'T : add + divide>`, like Rust), for all the constraints, also the existing ones.

---

### T35a — Built-in containers `list<T>` and `map<K, V>`

**Goal.** Lists and maps right away, for the data of the scripts, without waiting for
the generics (T33) and the generic classes (T34/T35): two **built-in type constructors** known to the compiler (like
the maps and the slices of Go before the generics). T35 will redo them as generic classes of the library **without
changing their syntax** nor their semantics.

**Steps.**
1. Types `list<T>` and `map<K, V>` for any `T`/`V` (also nested: `list<map<string, int>>`); keys only
   `int`, `string`, `bool` (comparison by value). Semantics by reference, like the classes; `==` by identity.
   Angle brackets in the types (D10): extension of the parser of the types.
2. Literals `[1, 2, 3]` and `{"a": 1}`, type deduced from the elements or from the expected type (the empty literal `[]`/`{}`
   requires an expected type, like the overloads of T27); indexing `l[i]`, `m[k]` in reading and assignment.
3. Methods with the `.` syntax of T34a, implemented in C++ (like the natives): `length`, `push`, `pop`, `insert`,
   `remove`, `contains`, `keys`, `values`, ... (catalogue in `docs/stdlib.md`).
4. Loop `for (x in list)` and `for (k in map)` (or `for (k, v in map)`: to decide), with `break`/`continue`/labels
   (T23, T37); change during the iteration: decide (runtime error recommended).
5. Runtime errors with stack trace: index out of range, missing key, `pop` on an empty list (new codes
   E05xx). GC: elements as children in the marking (T11), stress mode.
6. VM, verifier and `.ikb`: the instructions needed (literals, indexing) and the serialization of the types
   in the signatures; TextMate grammar (`in` if it becomes a keyword).

**Tests.** Every method, literals and inference, nesting, containers of closures and of instances, iteration,
runtime and type errors, GC with large containers and cycles, `.ikb` round trip, golden files.

**Commit.** `T35a: built-in list and map`

---

### T35 — Containers and generic classes

**Goal.** The generic classes written in the programs (`class Box<T> { ... }`, postponed from T34) and the containers of the
library (D10) made with the same mechanism: `array`, `vector`, `list`, `map`, `dict`, `set`, `queue`, `stack` (and
possibly `deque`), written `vector<int>`, `map<string, int>`.

**Steps.**
0. **Generic classes of the user** (added on 28/11/2026 at the request of the user; they were step 5 of T34):
   `class Box<T> { var value : T; ... }` and `class Pair<K : key, V>`, with the constraints of T33 (and the class ones of T34c);
   types `Box<int>` in the declarations, arguments deduced at the construction (`Box(1)` is a `Box<int>`) or written
   (`Box<int?>(none)`); fields and methods that use `T` (the methods of the generic classes yes, the generic methods with
   parameters of their own stay out, E0229, to decide); inheritance from and to a generic class (`class IntBox :
   Box<int>`, `class Named<T> : Box<T>`); erased like the functions (T33: a single class in the VM, checked by the
   compiler), `is Box<int>` not allowed (like `x is T`, E0326); exported by the modules and by the compiled libraries
   (`.ikl`: the type parameters in the format); semantic model and LSP (completion of the members of a `Box<int>` with the
   types substituted, hover). The other steps build the containers on this.
   **Decisions of the user (02/12/2026)**: the containers are those of Python that are needed: `list<T>` and `map<K, V>`
   (already done), **`set<T>`** (insertion order, `T : key`), **`deque<T>`** (queue and stack), **`heap<T : ordered>`**
   (priority queue, a type and not functions on `list`); no array/vector/dict/linked list/frozenset/ChainMap;
   `defaultdict` and `Counter` become methods of `map` and functions of T44e. **Built-in types** (like `list`/`map` of
   T35a, operations of the instruction `Container`) and not generic classes with native methods: the performance before
   everything. **`==` by content** between containers (when the elements are `equatable`), `===` the identity. **Generic
   methods** (`fun map<U>(...)` in a class, today E0229) inside T35. The generic enums (`enum Option<T>`) in T35
   (decision of 30/11/2026).
   **API approved by the user (02/12/2026)**: `set<T : key>` in insertion order, literal `{1, 2, 3}` (empty `{}`
   where a set is expected), `length`, `contains`, `add(x) -> bool` (true if new), `remove(x) -> bool`, `clear`, `toList`,
   `union`/`intersection`/`difference(other)` (a new set), `for (x in s)`, `==` by content without order;
   `deque<T>` from a list literal where a deque is expected (empty by default), `length`, `push`/`pop` (at the end, like
   the list), `pushFront`/`popFront`, `contains`, `clear`, `q[i]` in reading and writing, `for`, `==` by content;
   `heap<T : ordered>` **min-heap** from a list literal where it is expected, `length`, `push`, `pop` (the minimum; E0509 if
   empty), `peek`, `clear`, `toList` (sorted), no `for`, not `equatable` (only `===`). Besides, `==` by content
   for lists and maps (the maps without order, like Python), `map.getOrInsert(k, default) -> V`, the names of the parameters of the
   methods of all the containers (`items.insert(index: 0, value: x)`).
1. Semantics to settle when executing with the user: `array<T>` of fixed size and dynamic
   `vector<T>`; `list<T>` linked list; `map<K, V>` ordered and `dict<K, V>` hash (or a single type
   with two names); `set<T>`, `queue<T>`, `stack<T>`. Copy semantics (reference, like the
   classes, recommended) and equality.
2. Made as **built-in generic classes** (T33, T34) with native methods (T27): no
   dedicated opcodes except those for indexing/literals if needed for the performance. `list<T>` and
   `map<K, V>` of T35a become two of these classes, with the same syntax and semantics (literals,
   indexing and `for (x in ...)` already done in T35a).
3. Syntax: literals `[1, 2, 3]` and `{'a': 1}` (type deduced or from the context), indexing
   `v[i]` and `m[k]` (reading and assignment), loop `for (x in v)` (extension of the grammar and
   of T23 for `break`/`continue`).
4. Runtime errors: index out of range, missing key, `pop` on an empty container, change
   during the iteration (decide), with stack trace.
5. GC: the elements are children in the marking (T11), tests in stress mode.
6. `docs/stdlib.md` updated (English, D8).

**Tests.** Generic classes of the user: construction with and without type arguments, violated constraints, methods with `T`,
inheritance, modules and `.ikl`, errors; every container and method, literals and inference, nested containers
(`vector<map<string, int>>`), containers of closures and of objects, runtime and type errors, GC
with large containers, golden files.

**Commit.** `T35: generic classes and containers` (also in two commits: the classes of the user, then the containers)

---

### T35b — Unions of generic instances told apart at run time

**Goal.** (Added on 02/12/2026 at the request of the user; to do **right after T35, before T44e**.) After T35 `Box<int> | Box<string>` is E0317: the
generics are erased and at run time a `Box` does not know its arguments. The same for the generic enums
(`Option<int> | Option<string>`). They are made distinguishable with the mechanism of T32b for `list<int> | list<string>`,
**without reifying the generics** (no hidden type arguments in the calls: zero cost for the code that does not use
these unions).

**Steps.**
1. `toldApart()` (`types.cpp`): two instances of the same class (or of the same enum with data) with different concrete
   arguments are told apart; with a type parameter in the arguments no (it stays E0317, like `list<T> | list<int>`).
2. `entryTags()`: an instance of a generic class or enum that enters a union with other members of the same class
   receives the tag of its static type (`ikiobject::m_typeTag`, already present in every object); never
   inside generic code (type with `T`: E0317 as today).
3. VM: `TypeTest` of `Box<int>` checks the class and then the tag; `typeof` returns the type with the arguments.
4. **Subclasses** (the delicate point): the same object can enter different unions with different views (`Named<int>`
   in one, `Box<int>` in another) and there is only one tag. Proposal: the tag keeps the most specific view known (a
   subclass is not overwritten with an ancestor); the VM goes up from `Named<int>` to `Box<int>` with the substitution towards the
   ancestors (like `asClass()` in the compiler, the table of the types must know the ancestors with their arguments); when
   the arguments of the ancestor do not determine those of the subclass (`class Weird<T, U> : Box<T>` seen as
   `Box<int>`) it stays E0317. **Decisions of the user (02/12/2026)**: views in the VM
   (the class descriptor of the `.ikb` keeps the type arguments of the ancestors, format 4.12); a test downwards towards
   a generic subclass whose arguments are not determined by what is known (`x : Box<int>`, `x is Weird<int,
   bool>`: today it checks only the class, it is true for a `Weird<int, string>` and the VM crashes) is an error with a
   **new code** (E0350), not E0326.
5. Narrowing, coverage of `match` (`Box<int>` and `Box<string>` become distinct parts), `is` in the patterns.
6. Format: the type table of `TypeTest` can already write `$1::Box<int>`; a change only if the ancestors are needed
   (minor version).
7. Semantic model and LSP (hover of the narrowed types), `docs/guide.md`, `docs/errors.md` (E0317 updated).

**Tests.** Generic classes and enums in unions: `is`, `match` with coverage, `typeof`, narrowing; generic subclasses and
not (`IntBox : Box<int>`); objects created in generic functions and then put in the union; cases that stay E0317;
modules and `.ikl`; GC stress.

**Commit.** `T35b: generic instances told apart at run time`

---

### T36 — Constants (`const`)

**Goal.** Immutable values declared with `const` (requested by the user on 14/11/2026, during T17),
so the warning W0007 "variable never reassigned" has a remedy and can become active by default.

**Steps.**
1. Syntax: `const NAME (: type)? = expr;` (mandatory initializer, type inferred as for `var`),
   in the same places as `var` (top level, blocks, functions; in the namespaces with T25, exportable with T26).
   New keyword `const` in the scanner (update the table of `AstPrinter`) and `docs/grammar.md`.
2. Semantics: immutable binding; assigning to it is an error with a new code in `docs/errors.md` (in the style of E0202,
   label on the declaration, help "declare it with `var`"). Same name space as variables and functions (D3).
3. Compile-time constants: if the initializer is a constant (annotation of the `ExpressionAnalyzer`) the uses
   of the constant are folded like literals (constant folding through the names), without a slot on the stack
   if it is not captured; otherwise it is an immutable local variable evaluated at run time. Decide
   when executing whether to allow only constant initializers (like `const` in Rust) or runtime values too
   (like `const` in JavaScript).
4. W0007 active by default, with help "declare it with `const`" (update
   `CompilerOptions::warningsDisabledByDefault()` and the golden files).
5. Hoisting (T10): a constant captured by a function follows the rules of the variables; the constants
   folded at compile time are not captures.

**Tests.** Declaration and use, type inference, assignment (error), folding (`const N = 2; N * 3`
becomes a constant; an expression of constants that fails is a compile error as in T16a),
capture in closures, shadowing, W0007 on existing programs (golden files), GC stress.

**Commit.** `T36: constants`

---

### T37 — Loop labels (`break`/`continue` with a name)

**Goal.** Leave an outer loop, or move to its next iteration, without helper variables, like
the labels of Rust (`'outer: loop { ... break 'outer; }`); requested by the user on 14/11/2026, after T23.

**Steps.**
1. **Syntax** (to decide when executing with the user). The form of Rust `'outer:` cannot be reused as it
   is: in Ikizama `'` opens a string literal, so the scanner would not tell `'outer: while` from a
   string. Alternatives:
   - identifier followed by `:` before the loop, `outer: while (...) { break outer; }` (Java, JavaScript):
     no new token; the parser recognizes `IDENTIFIER ":"` at the start of a statement (today `:` appears only
     in the types, no ambiguity);
   - a dedicated prefix, for example `@outer: while (...) { break @outer; }`, closer to the style of Rust
     (the label is told at a glance from the names of variables): a new token in the scanner.
   Grammar: `labeledLoop → LABEL ":" ( whileStmt | forStmt )`, `breakStmt → "break" LABEL? ";"`,
   `continueStmt → "continue" LABEL? ";"`. Update `docs/grammar.md`.
2. **Semantics**: `break label` leaves the loop with that label (skipping its `else` too, like the
   simple `break` of T23), `continue label` moves to its next iteration; the inner loops are
   abandoned (their variables removed from the stack, upvalues closed: `StackPop` at the height of the
   labeled loop, as in T23). The labels are visible only in the body of the loop that declares them (not in its
   `else`, not in the bodies of the nested functions), in a name space separate from that of variables and
   functions (D3 does not change: `outer` can also be a variable).
3. **Errors and warnings** (new codes in `docs/errors.md`):
   - unknown or out-of-reach label (`break outer` outside of the loop `outer`, also from a nested
     function), with the suggestion "did you mean" on the visible labels (`suggestions.h`);
   - label redeclared by an inner loop (in Rust it is a warning, here to decide: error or warning);
   - label never used (warning, like `unused_labels` of Rust; prefix `_` to silence it like W0001).
4. **Compiler**: `LoopContext` (T23) with the label; `break`/`continue` look for the context by name
   instead of using the last one. `Compiler::breaksOut()` must count the labeled `break`s that leave a loop
   also when they are inside a nested loop (today it does not enter the bodies of the nested loops), and `diverges()`
   (E0400, W0004) accordingly.
5. **Optional, to evaluate**: labeled blocks to leave with `break` (`label: { ... break label; }`,
   present in Rust); `continue` towards a block stays an error.

**Tests.** `break`/`continue` towards the outer loop from two and three nesting levels, with local variables and
closures in the inner loops (balanced stack, closed upvalues, per-iteration variable of the `for` after a labeled
`continue`), `else` of the outer loop skipped, label and variable with the same name, errors (unknown
label, out of reach from a function, redeclared) and warnings with golden files, E0400 with a labeled `break`
from an inner loop, `.ikb` round trip (no new opcode: the format does not change).

**Commit.** `T37: labeled break and continue`

---

### T38a — Repeatable benchmarks

**Goal.** The first step of T38, separated (28/11/2026) because it enters the 1.0: T53 uses it to verify that the
debug hooks do not slow the VM down when there is no debugger. The optimizations of T38 and T40 entered the 1.0 on
05/12/2026 (before T53), T39 right after (same day).

**Steps.** Step 1 of T38 below: folder `benchmarks/`, equivalent Python programs written in functions, the
script that runs them in Release several times and compares the medians with a saved reference; today's times written down
as the first reference.

**Tests.** The script run by hand in Release; no CTest test (variable times), possibly a manual job of the
CI.

**Commit.** `T38a: repeatable benchmarks`

---

### T38 — Performance: dispatch, stack and values

**Goal.** Measure repeatably and remove the fixed costs of the interpreter. Requested by the user on
14/11/2026 after a comparison with Python: `examples/benchmark.iki` takes about 60% of the time of the same
Python program written at top level, but the advantage is only apparent.

**Measured situation** (14/11/2026, GCC 13 Release, Python 3.12, 10 million iterations):

| Program | Ikizama | Python top level | Python in a function |
|---|---|---|---|
| `examples/benchmark.iki` (`"テスト文字列 " + i`) | 0.93 s | 1.52 s | 0.91 s |
| only the loop (`i = i + 1`) | 0.36 s | 0.40 s | 0.21 s |

Python at top level uses global variables (a lookup in a dictionary at every access); with local variables it is
as fast as Ikizama on the benchmark and almost twice as fast on the bare loop. Ikizama spends about 3.5 ns per
instruction (10 instructions per iteration); of the benchmark, about 0.55 s are the string (conversion, concatenation,
allocation, GC).

**Steps.**
1. **Repeatable benchmarks** (done in T38a, separated on 28/11/2026): folder `benchmarks/` with small and focused programs (bare loop, integer and
   real arithmetic, calls and recursion, closures and upvalues, strings, allocation and GC) and the equivalent Python programs
   written **in functions** (honest comparison); a script (CMake or Python, no new dependency) that runs them in
   Release several times and prints the median and the comparison with a saved reference. It is not part of the CTest tests (variable
   times), possibly a manual job of the CI.
2. **True threaded dispatch**: today every handler does `continue` and goes back to the top of the `for` (with the check
   `op == Return` for every instruction), cancelling the advantage of the computed `goto`. Every handler must jump
   directly to the next one (`DISPATCH()` at the end), `Return` handled in its own handler; equivalent MSVC branch
   (`switch` in a loop).
3. **Stack**: array of values with a pointer to the top (`Constant*`) in place of `std::vector::push_back`/`pop_back`;
   maximum size computed by the verifier (T19 already knows the maximum height of every function: it must be saved
   in the `Function`) plus the limit of the call depth, so no capacity checks at run time.
4. **Values**: `Constant` trivially copyable (today it has a copy constructor and an `operator=` written by hand);
   check with `static_assert(std::is_trivially_copyable_v<Constant>)`.
5. **Checks at every instruction**: `shouldCollect()` only after the instructions that really allocate; no
   `RawString` built for the error of the operations that cannot fail; local registers for `ip`, `stack`
   and `base` in the interpreter loop (not members read from memory at every instruction).

**Tests.** All the existing tests (also GC stress and ASan/UBSan), the robustness tests of T19; the benchmarks with the times
before and after written down here. Indicative goal: bare loop under the time of CPython 3.12 with local variables.

**Commit.** `T38: faster interpreter loop`

---

### T39 — Performance: opcodes typed by the compiler and fused instructions

**Goal.** Exploit the static types: the compiler knows the type of every operand, so the VM must not
check it at run time (CPython 3.12 gets there by specializing the instructions during the execution). It entered the 1.0 on
05/12/2026 (decision of the user), in the schedule after T40 and before T53 (18d).

**Steps** (revised on 05/12/2026 with the user: the type checking in the verifier moved to T73, after the 1.0).
1. **Typed numeric opcodes** emitted by the compiler on the basis of the annotations of the analyzer (T16a): few
   instructions with the type in the opcode and the operator as an operand (`BinaryInt op`, `BinaryReal op`, the negations),
   with the checks of overflow and division by zero of T12; the generic `Binary`/`Unary` stay where the type is not a
   number (strings, classes with operators, unions, type parameters). The strings already have `Concat` (T40).
   **Safety without verifying the types**: a numeric opcode never dereferences its operand; with a corrupted `.ikb`
   that gives it an object, it reads the bits as a number and writes a valid number (wrong result, no
   crash; the GC does not follow a number). The checks stay where the VM dereferences an object (fields, strings,
   containers), made as cheap as possible (one comparison of the type, the message in a cold function).
2. **Fused instructions** for the most frequent patterns, chosen by measuring on the bytecode of the benchmarks: comparison and jump
   (`JumpIfNotLessInt`), `LocalVariable` + `Constant` + operation, increment of a local variable
   (`i = i + 1` → `IncrementLocal`), `LocalVariableSet` + `Pop` (assignment used as a statement). Emitted by the
   compiler where it recognizes the construct (the condition of a loop, the assignment as a statement), not by a
   later pass: so no fusion steps over the target of a jump.
3. **Natives**: the path of the call of a native function (`callNative`: ~13% of `strings` in the profiles of T40)
   without `std::function` (a function pointer) and without the runtime check of the types of the arguments, already
   guaranteed by the compiler; the check stays for the calls from the host (embedding API, T45), where nobody has
   checked them, and the values that the native dereferences stay checked as in step 1.
4. **Generators** (1.7 times Python after T40): a dedicated profile, then the changes that the profile justifies
   (fast paths for `HasNext`/`Next` of a frame, fewer saves of the frame).
5. **Verifier** (T19): stack rules (heights) for every new opcode; no type checking (T73).
6. **`.ikb` format**: new opcodes → increase of the minor version (or major if the existing ones change),
   `docs/bytecode-format.md`, reference files regenerated; disassembler; table "adding an opcode" in
   `CLAUDE.md`.

**Tests.** Compiler tests on the emitted bytecode (right opcode for every combination of types), VM tests for
every opcode (overflow, division by zero), robustness tests: a numeric opcode with an object on the stack does not
crash, fuzz of T19 extended to the new opcodes; the natives called by the host with wrong types; benchmarks (cycles, see the
notes of T40) before/after.

**Commit.** `T39: typed opcodes and superinstructions`

---

### T40 — Performance: strings and allocations

**Goal.** Reduce the cost of the programs that create many strings (half of the time of
`examples/benchmark.iki`).

**Steps.**
1. Number → text conversion with `std::to_chars` in a buffer on the stack (today `std::to_string` and
   `ikireal64_to_chars` plus a temporary string); concatenation written directly in the destination
   string, with a single allocation of the right size.
2. Allocation of the objects of the heap: pool or arena for the small objects (short strings, upvalues, closures)
   instead of single `new`s; first measure with the allocation benchmarks of T38.
3. Evaluate (with measures) the short strings without allocation (small string inline in the object) and the interning of the
   constant strings of the program.
4. GC: adaptive threshold (growth in proportion to the live objects after a collection, like Lua) and cost of mark &
   sweep on the allocation benchmarks.

**Tests.** Existing tests, GC stress and ASan/UBSan (the new allocation strategies are the most delicate point),
tests on the Unicode strings, benchmarks of T38 before/after.

**Commit.** `T40: faster strings and allocations`

---

### T41 — Missing operators and conversions

**Goal.** Complete the basic expressions, which today stop at `+ - * /` (requested by the user on
14/11/2026, comparison with Lua).

**Steps.**
1. **Arithmetic**: remainder `%` (`int` and `real`; sign of the result to decide with the user: like the dividend,
   C/Rust, or like the divisor, Python/Lua), integer division (operator `//` or function: decide; `//` is today
   the start of a comment, so probably a function `math::div` or another spelling), power (`**` or
   function `math::pow`). Runtime errors of T12: remainder by zero, overflow.
2. **Bitwise operators** for `int`: `&`, `|`, `^`, `~`, `<<`, `>>` (shift past 63 bits or negative: runtime
   error or defined result, decide). Beware: `|` will be used in the types for the unions (T32) and `&&`/`||`
   already exist: the context (type or expression) separates them, to verify in the parser. Precedences as in C but
   with the bitwise operators **above** the comparisons (the known defect of C), to document in `docs/grammar.md`.
3. **Compound assignments**: `+=`, `-=`, `*=`, `/=`, `%=` and the bitwise ones; the target is evaluated once
   (it matters when the indexes of T35 and the fields of T34 arrive).
4. **Explicit conversions** between `int` and `real` (today impossible, D2 forbids the implicit ones): library
   functions (`math::toReal`, `math::trunc`/`round` → `int` with an error if out of range) if T27 is done,
   otherwise a form of the language (`int(x)`, `real(x)`): decide when executing.
5. New opcodes (table "adding an opcode" of `CLAUDE.md`), constant folding (T16a) and verifier.

**Tests.** Every operator for every combination of types (generated tests as for D2), precedences, overflow and
division by zero, constant folding, compound assignments with side effects, golden files.

**Commit.** `T41: remainder, bitwise and compound assignment operators`

---

### T42 — Error handling in the language

**Goal.** Today every runtime error ends the program; a program must be able to raise and handle errors
(in Lua `error`/`pcall`).

**Steps.**
1. Model to decide with the user when executing:
   - **exceptions**: `throw expr;` and `try { } catch (e) { } finally { }`, with an `error` type (message, code,
     stack trace) or, after T34, a hierarchy of classes;
   - **values**: union `T | error` (T32) with a propagation operator (`f()?` like Rust) and `panic` only for
     the unrecoverable errors.
   Recommended: values with unions for the expected errors (missing file, parsing) and `try`/`catch` only to
   intercept the runtime errors of the VM; to discuss.
2. Runtime errors of the VM (T12: overflow, division by zero, step limit excluded) catchable, with the stack
   trace kept in the error value.
3. VM: table of the handlers per frame (or instructions `TryBegin`/`TryEnd`), emptying of the stack and closing of the
   upvalues while unwinding; verifier (height of the stack at the entry of the handler).
4. Compiler: `return`/`break`/`continue` inside `try` with `finally`; analysis of the paths (T09) and of the
   unreachable code (T17) extended.

**Tests.** Error raised and handled at several call levels, runtime errors of the VM caught, `finally` with
every exit, closures captured inside `try`, GC stress, golden files, verifier with corrupted handlers.

**Commit.** `T42: error handling`

---

### T43 — Coroutines and generators

**Goal.** Functions that can be suspended (in Lua `coroutine`): generators for the loops and cooperative code.

**Steps.**
1. Syntax to decide: generators (`fun numbers() : generator<int> { yield 1; }`) and/or a type `coroutine<T>`
   with `resume`; recommended to start from the generators, which fit with `for (x in gen)` (T35).
2. VM: every coroutine has its own stack of values and of frames (object of the heap marked by the GC, T11); `yield`
   saves the state and goes back to whoever called `resume`; errors (T42) propagated to whoever resumes.
3. Types: the type of the produced values is checked (`yield` with the wrong type is an error); `yield` outside of
   a generator is an error.
4. Interaction with the step limit (T19), the stack trace of the runtime errors (frame of the coroutine) and
   the embedding (T45: a native function cannot `yield` across the C++, as in Lua without `lua_yieldk`;
   document it).

**Decisions of the user (05/12/2026).** **Stackless generators** (like Python/C#/JS): `yield` only in the body of the
generator function, the state is a frame saved in the generator object; a function is a generator when its
return type is `generator<T>` (`generator` a free name recognized from the context, T55); the stackful coroutines (and
`async`/`await`) stay after the 1.0. **Manual API `hasNext()`/`next()`** (like Kotlin: `hasNext()` advances up to the
next `yield` and keeps the value; `next()` on a finished generator is a runtime error). **Explicit closing**:
`yield` allowed everywhere, also in `try`/`finally`; the `for` that leaves early (break, return, error) closes the generator
and its `finally` blocks run right away (like `close()` of Python); `g.close()`; a generator abandoned without closing it is
only collected by the GC, without running the `finally` blocks (documented). **In addition**: anonymous generators and generator methods;
lazy `map`/`filter`/`take`/`toList` on the generators; delegation `yield* inner()` (form to settle when executing). No
`send` (value returned by `yield`).

**Tests.** Finite and infinite generators, nested, with closures, abandoned halfway (collected by the GC), errors inside
a generator, `break` from a `for` on a generator, GC stress.

**Commit.** `T43: coroutines and generators`

---

### T44a — Basic standard library: strings, formatting, utf8, math, random numbers

**Goal.** The part of T44 that depends neither on the generic containers (T35) nor
on the error handling in the language (T42), moved earlier (decision of the user of 15/11/2026). The errors
are runtime errors (E0505 and the like, as in T27); T42 can offer a form of them that is caught.

**Steps.**
1. **strings**: `split` (returns a `list<string>` of T35a), `join`, `find`, `replace`, `trim`,
   upper/lower case (ICU, with the language: Japanese has no upper case, Turkish does), comparison, repetition,
   iteration by character; `parseReal` (postponed from T27: portable implementation, not `from_chars` for the doubles
   on Apple Clang).
2. **Formatting**: `strings::format("{} = {:.2}", a, b)` or interpolation in the language `"x = {x}"`: decide
   when executing; numbers with decimal digits, width, alignment; the types of the arguments checked by the
   compiler where possible (overloads of T27 or a dedicated rule).
3. **utf8** / characters: code points, graphemes (ICU: a composed emoji is one grapheme), normalization (NFC/NFKC,
   useful to compare texts in Japanese: full-width and half-width forms), categories (hiragana,
   katakana, kanji) if needed.
4. **math**: complete (trigonometry, logarithms, power, constants as functions or `const` of the library), with the
   conversions of T41; **random numbers with a seed** reproducible on all the platforms (D7: fixed algorithm,
   for example PCG or xoshiro, not `std::` which varies between the implementations), as a class of the host of T34a
   (`var rng = math::Random(42); rng.nextInt(1, 6);`) so every script has its own generator.
5. Catalogue in `docs/stdlib.md` with an example per function.

**Tests.** Every function with normal cases, limits and errors; Unicode (graphemes, normalization, full width);
random sequences identical for the same seed (expected values written in the tests, equal on every platform).

**Commit.** `T44a: strings, formatting, utf8, math and random numbers`

---

### T44b — System standard library: files, stdin/stderr, os

**Goal.** The part of T44 that does not depend on the generic containers (division decided by the user on 27/11/2026):
reading and writing files, the input from the keyboard, the environment of the program. The built-in `list<string>` (T35a) is enough.

**Steps.**
1. **io**: files (open, read everything or by lines, write, append, close: file object as a class of the host
   of T34a, closed by the GC too with the finalizer), `readLine()` and `readAll()` from stdin (`none` at the end), stderr
   (`io::eprint`, `io::eprintln`); convenience functions `io::readFile(path) : string | error` and
   `io::writeFile(path, text) : none | error`; the files missing or without permissions are `error` **values** (T42) with documented
   codes, the wrong uses (a file already closed) runtime errors. UTF-8 text, line ending `\n` or `\r\n` (D7).
2. **os**: arguments of the program (`os::args() : list<string>`, without the name of the program; `ikizama prog.ikb a b` and
   `ikizama-dev run prog.iki -- a b`, where `--` separates the options of the tool from those of the program; a host
   passes them with the embedding API, T45), environment variables, exit code (`os::exit(code)`), existence/listing/removal of files and folders if needed; everything that depends on the
   platform in `platform.h` (D7), UTF-8 paths as in T20.
3. **Command line options** (request of the user of 27/11/2026): a module `args` to read them without writing
   the parsing by hand: options declared with a long and a short name, type (`bool` for the flags, `int`, `real`, `string`),
   default value, description; positional arguments; `--` to stop the options; errors as values (unknown
   option, value missing or of the wrong type, with the message ready to print); `--help` generated from the
   descriptions. Form to decide when executing (a class of the host `args::Parser` with methods `flag`, `option`,
   `positional`, `parse(os::args())`, or a function that receives a map of specifications).
4. **Paths** (`path::join`, `dirname`, `basename`, `extension`, `normalize`, `isAbsolute`; only text, without
   accessing the disk) and **encodings**: `base64`, `hex`, `crc32`, `sha256` (written by us, without dependencies; the CRC32
   of the `.ikb` format is reused).
5. **Sandbox**: every function that touches the disk or the environment checks the permissions of T69 (reading and writing per
   folder, environment variables); `io` (for the files) and `os` stay excluded when the host excludes them (T45, `addStandardLibrary`); decide
   whether to separate the console from the files (`io` for the console, `fs` for the files) so that an application can allow
   the one without the others.
6. Catalogue in `docs/stdlib.md` with an example per function; an example in `examples/` (for instance a word
   counter that reads a file or stdin, with its command line options).

**Tests.** Every function with normal cases, limits and errors; temporary files in the tests; non-ASCII file names (T20);
stdin with an e2e that passes an input; arguments and options with e2e of `ikizama` and `ikizama-dev run -- ...` (valid
options, unknown ones, wrong values, `--help`); sandbox without `io`/`os` (E0214).

**Commit.** `T44b: files, console and os`

---

### T44 — Extended standard library

**Goal.** What remains of the standard library after T44b, when there are the generic containers (T35).
The evolution of the standard library (request of the user of 27/11/2026) is divided into T44b–T44j; the
**databases** stay out (decision of the user: they would be an external dependency).

**Steps.**
1. Regular expressions with ICU (no Lua-style patterns), if needed.
2. Generic containers (T35) in the signatures where T44a and T44b use the built-in `list`/`map`, if something changes.
3. Catalogue in `docs/stdlib.md`.

**Tests.** Every function with normal cases, limits and errors; Unicode.

**Commit.** `T44: extended standard library`

---

### T44c — Network

**Goal.** Evaluation (request of the user of 27/11/2026) of a network library: sockets and an HTTP client.

**Evaluation.**
- **TCP/UDP sockets** can be written without dependencies on top of the APIs of the system (POSIX and Winsock) in `platform.h`
  (D7). But a call that blocks stops the whole VM: for a server or several connections the coroutines (T43) and an
  event loop are needed, or only calls with a timeout. Hence the dependency on T43.
- **HTTP without TLS** is of little use (almost all the services use HTTPS); **TLS** requires an external dependency
  (OpenSSL, mbedTLS) or the APIs of the system (Schannel on Windows, Secure Transport/Network on macOS, OpenSSL on Linux):
  the new dependencies must be asked to the user. A complete client (libcurl) solves HTTP, HTTPS and proxies in one go,
  at the cost of a large dependency.
- **Safety**: a separate module `net`, never included in the default sandboxes (T45): the scripts must not
  have the network without permission.
- **Proposal**: first T43 (coroutines), then a module `net` with an HTTP(S) client on top of libcurl (to approve) and TCP
  sockets with a timeout; the server and the general asynchronous I/O in a later task, if needed.

**Steps** (after the decision on the dependencies).
1. Module `net`: `net::get(url)`, `net::post(url, body, headers)` → `Response | error` (status, headers, body);
   timeout; no unlimited execution in the thread of the host (`interrupt()` of T45 interrupts it).
2. Client TCP sockets (connect, send, receive with timeout, close) as a class of the host; UDP if needed.
3. Integration with the coroutines of T43 in order not to block (if T43 allows it).
4. Documentation, sandbox, example.

**Tests.** A local HTTP server in the tests (a C++ thread in the test process), timeouts, network errors as values,
sandbox without `net`.

**Commit.** `T44c: networking`

---

### T44d — `json`

**Goal.** Read and write JSON (request of the user of 27/11/2026): configuration files, data,
exchange with other programs.

**Steps.**
1. With the classes of T34c, `#[derive(json)]` to read and write an instance (fields by name). Representation of a
   JSON value to decide: a class of the host `json::Value` (with `isObject()`, `get(k)`,
   `at(i)`, `asInt()`...) or a recursive union (a recursive type is needed: today an alias cannot contain itself,
   E0226).
2. `json::parse(text) : json::Value | error` (position and reason of the error), `json::stringify(value, indent)`,
   convenient conversions from and to `list`/`map` of simple types. Parser: `common/json.h` (already in the project, T51).
3. Documentation, example.

**Tests.** Valid and invalid documents (every error with its position), Unicode and escape sequences, large numbers,
round trip, sandbox.

**Commit.** `T44d: json`

---

### T44e — Functions on the collections

**Goal.** The common operations on the lists and on the maps without rewriting them every time.

**Steps.**
1. With the generics of T33 (functions written in Ikizama in a library of the system, or generic natives: they exist since T33b,
   as generic overloads next to the concrete ones): `sort` (with `T : ordered`, and with a comparator), `reverse`, `slice`, `map`, `filter`, `reduce`,
   `any`, `all`, `find`, `range(a, b)`, `min`/`max` of a list, `sum`, sorted keys of a map.
2. Decide the form: functions of a module (`list::sort(xs)`) or methods (`xs.sort()`, possible only for the
   built-in containers or after T35).
3. After T35: the same ones on the other containers (set, queue, ...).

**Decisions of the user (02/12/2026).** **Methods** of the containers (not functions of a module); `sort`/`reverse` **in
place and as a copy** (`sorted`/`reversed`, like Kotlin/Python); **`range(a, b)`/`range(a, b, step)` a built-in name**
without import (like `error(...)`, hidden by a declaration), `list<int>`, and `for (i in range(a, b))` compiled as
a counting loop, without a list; the operations with a function **written by the compiler in bytecode** (the loop in the
same dispatch: stack trace, step limit, debugger and generators without special cases), `sort` with a native
comparator (stable merge sort that calls the comparator through the VM, like the `compare` of the classes in the heaps).
**API**: `list<T>`: `sort()` (`T : ordered`, stable), `sort(compare: (T, T) -> int)`, `sortBy<K : ordered>(key)`,
`sorted()`/`sorted(compare)`/`sortedBy(key) -> list<T>`, `reverse()`/`reversed()`, `slice(start, end = length())`,
`map<U>(transform) -> list<U>`, `filter(predicate)`, `reduce<U>(initial, combine)`, `any`/`all`/`count(predicate)`,
`find(predicate) -> T?`, `findIndex(predicate) -> int` (-1), `min()`/`max()` (`T : ordered`, empty: E0509), `sum()`
(`int`/`real`, empty: 0), `join(separator)` (`T : printable`), `counts() -> map<T, int>` (`T : key`, the `Counter`);
`set`/`deque`: those that do not change the container (`map` → list, `filter` → the same type, `sorted` → list);
`map<K, V>`: `sortedKeys()`, `items() -> list<(K, V)>`.

**Tests.** Every function with empty lists, one element, many; stability of `sort`; comparators that raise errors.

**Commit.** `T44e: collection functions`

---

### T44f — `assert` and tests of the scripts

**Goal.** Write tests in Ikizama.

**Steps.**
1. `assert(condition, message)` and `assert::equals(expected, actual)` (runtime error, catchable, with a message that
   shows the two values).
2. Module `test`: `test::case("name", fun)` registers a case (or, with the attributes of T34b, `#[test]` on a function), `test::run()` runs them, catches the errors (T42),
   prints a summary and gives the exit code; perhaps `ikizama-dev test <file>`.
3. **Snapshots** (request of the user of 29/11/2026, for those who write the tests automatically): `assert::snapshot(name,
   value)` compares the text of the value (its printing of today; that of the containers when T44h arrives) with a file saved next to the test
   (`<file>.snapshots/<name>.txt`, form to decide); a file missing or different makes the test fail with the diff;
   `IKIZAMA_BLESS=1` (or `ikizama-dev test --bless`) rewrites them, like the golden files of this repository. The files are read
   also with the restricted permissions of T69 (they belong to the test, not to the program).
4. Output of the summary in JSON too (`--format=json`: cases, outcomes, messages, positions), for the tools, the
   Test panel of T54 and the AI assistants.
5. Documentation and example.

**Tests.** Cases that pass, that fail, that raise errors; snapshots new, equal, different, rewritten; JSON;
exit code; e2e.

**Commit.** `T44f: asserts, snapshots and script tests`

---

### T44g — Dates, times and durations

**Goal.** Work with dates beyond the clock of today (`time`).

**Steps.**
1. Local and UTC date and time, components (year, month, day, hour...), day of the week; time zones and daylight saving time with
   ICU (already a dependency).
2. Formatting and reading (`2026-11-27 14:30`, ISO 8601, formats per language with ICU), errors as values.
3. Durations: differences, sums, readable text (`2h 5m`).

**Tests.** End of the month, leap years, changes of the daylight saving time, different zones, invalid formats.

**Commit.** `T44g: dates and durations`

---

### T44h — Debugging

**Goal.** Understand what a script does.

**Steps.**
1. `debug::inspect(value) : string` for any value (lists, maps, instances with their fields, cycles marked), linked
   to the printable values of T33a.
2. `debug::trace() : string`, the current stack trace (like the `trace` field of an error, T42).
3. `time::measure(fun) : real` or a stopwatch to measure the code.

4. **Decided by the user on 25/12/2026: yes, with the inner strings between quotes** (note of T33b, 28/11/2026): whether `io::println` and the interpolation too show the lists and the maps of
   printable values (`println([1, 2])` today is E0307, `$"{m}"` E0316), with the same text as `inspect`; at run time the
   elements are visible, the enums not until they have their tag (T32b).

**Tests.** Every type of value, cyclic structures, nested traces.

**Commit.** `T44h: debug helpers`

---

### T44i — External processes

**Goal.** Launch another program and read its output (tools, build scripts).

**Steps.**
1. `process::run(program, args) : Result | error` (exit code, stdout, stderr), without a shell (no injections);
   optional environment and working folder; timeout.
2. All the system code in `platform.h` (D7: `posix_spawn`, `CreateProcessW`).
3. **Safety**: module never included in the default sandboxes (T45).

**Tests.** Programs that end well, with an error, with a lot of output, that exceed the timeout; arguments with spaces and
Unicode.

**Commit.** `T44i: external processes`

---

### T44j — Concurrency (to evaluate)

**Goal.** Evaluate whether and how to run code in parallel.

**Evaluation.** The VM is reentrant but one VM is not thread-safe; several VMs in parallel already work (T45). Two ways:
**threads with separate VMs** that communicate only with messages (channels, copied values: no shared memory, no
locks in the scripts; like the workers of JavaScript or the isolates of Dart), or **only coroutines** (T43) for the
cooperative concurrency in the same thread. The first is recommended, after T43, if a real use case asks for it.

**Steps** (if approved). Module `thread`: `thread::start(file or exported function)`, typed channels
(`channel<T>`, after T35), copy of the values between VMs, errors and termination; limits of the host (T45).

**Tests.** Messages in order, many threads, errors in a thread, termination, thread sanitizer.

**Commit.** `T44j: threads and channels`

---

### T82 — Complete standard library: more functions in the existing modules

**Goal.** Request of the user of 08/12/2026: after the 0.1 and before the 1.0, add to the modules that already
exist (`io`, `math` with `Random`, `strings` and the methods of the strings, `bytes`, `utf8`, `time`, `fs`, `os`, `path`,
`encoding`, `hash`, `args`) and to the methods of the containers (T35a, T35, T44e) **as many functions as possible**, so that the
common programs do not have to rewrite them by hand. New modules (network T44c, processes T44i, concurrency T44j) stay out:
here only what widens the modules of today. The task comes after T44 (regex), T44g (dates), T44h (`inspect`) and T71
(deterministic mode), so the new functions use those forms right away and do not have to be changed.

**Constraint of the 1.0.** After T59 a function of the standard library is not removed and does not change signature until the 2.0
(section "What is promised in the 1.x"): "as many functions as possible" means all those that are useful and with a clear
behavior, not all those imaginable. For this reason the first step is a list to approve with the user.

**List approved** on 25/12/2026: [T82-LIST.md](T82-LIST.md), with the decisions and the order of the work in five groups.

**Steps.**
1. **Inventory and comparison**: for every module and for the containers, the functions of today put next to the standard
   libraries of Python, Kotlin, Go, Rust, JavaScript and Lua; the missing ones in a table (name, signature, example, reason, from
   which language), with names consistent with those that are there (camelCase, `find`/`findIndex`, overloads instead of
   different names, default and named parameters of T63). **The list is approved with the user** before writing code.
   Starting candidates (to verify, not decided):
   - **strings**: `findLast`, `count`, `padStart`/`padEnd`, `lines`, `removePrefix`/`removeSuffix`, `replaceFirst`,
     `isEmpty`/`isBlank`, `reversed` (by graphemes), `truncate`, `splitOnce`/`split` with a limit, `parseInt` with a
     base and `toString` in a base, the classes of the Unicode characters (`isLetter`, `isDigit`, `isWhitespace`, with ICU), the
     versions of `parseInt`/`parseReal` that return `none` or an `error` instead of the runtime error;
   - **math**: `sign`, `cbrt`, `floorDiv`/`floorMod`, `gcd`/`lcm`, `log` in a base, `sinh`/`cosh`/`tanh`,
     `toDegrees`/`toRadians`, `lerp`, `isFinite`, constants `MAX_REAL`/`MIN_REAL`/`EPSILON`; `Random`: `nextGaussian`,
     `choice`, `shuffle` (in place), `sample`;
   - **containers**: `first`/`last` (with `none` on the empty list), `take`/`drop`, `zip`, `withIndex`, `flatMap`/
     `flatten`, `distinct`, `groupBy`, `partition`, `chunked`/`windowed`, `minBy`/`maxBy`/`sumBy`, `removeIf`,
     `addAll`/`extend`, `binarySearch`, `fill`, `swap`; maps: `getOrNone` (`V?`), `mapValues`, `filter`, `merge`/
     `addAll`, `entries`; sets: `isSubsetOf`, `symmetricDifference`; `deque.peek`/`peekFront`; `heap` with a
     comparison;
   - **bytes**: concatenation and `join`, `split`, reading and writing of integers (8/16/32/64 bits, little and big endian);
   - **utf8**: NFC/NFD/NFKC/NFKD normalization and width on the screen (East Asian Width) with ICU;
   - **io**: `input(prompt)`, reading of stdin line by line with a generator (T43);
   - **fs**: `isFile`/`isDirectory`, recursive `walk` (generator), `glob`, date of the last change (with T44g), temporary files and
     folders, `move` between disks, `readLines` as a generator;
   - **os**: `home`, `hostname`, `cpuCount`, `envNames`, `pid` (with the permissions of T69 where needed);
   - **path**: `relative(from, to)`, `matches` (glob), `expandHome` (no synonyms: one name for each thing);
   - **encoding**/**hash**: encoding of the URLs (percent-encoding), base32, sha1, sha512, HMAC-SHA256;
   - **args**: subcommands, allowed values (`choices`), default value from an environment variable.
2. **Implementation** module by module, in the file of its module (`src/core/stdlib/src/`); the methods of the basic types in
   `basicmethods.h`, those of the containers in `containerMethods()` (and in `compilercollections.cpp` those that take
   a function); errors as values where the error is a normal case (a file, a text to read), runtime errors
   for the wrong uses (E0505); permissions (T69) and deterministic mode (T71) for every function that touches the system
   or the time. No new dependency without asking (ICU is already there).
3. **Tools**: declarations of the natives for the hover and the completion (T80, `documentation`), completion of the
   new methods in the semantic model.
4. **Documentation**: `docs/stdlib.md` (every function with signature, description and example), `docs/guide.md` where an
   example becomes simpler, `docs/errors.md` for the new codes.

**Tests.** Every function with normal cases, limits (empty, Unicode, overflow, negatives) and errors, in
`tests/programs/stdlib/` and, for what touches the system, in `tests/embed/systemlibrarytests.cpp`; the permissions denied;
the deterministic mode; the benchmarks where a function replaces a loop written by hand.
**Commit.** `T82: more functions in the standard library` (also several commits, one per group of modules).

---

### T83 — Module `uuid`

**Goal.** Request of the user of 08/12/2026, in the 1.0: a module `uuid` of the standard library to create,
read, compare and convert the UUIDs (RFC 9562), without new dependencies.

**Steps.**
1. **Type**: class of the host `uuid::Uuid` (16 bytes in the data of the instance, immutable) with `#[implements]` of
   `equatable`, `ordered` (order of the bytes: the v7s are sorted by time), `key` and `printable` (T34c), so it goes into the
   maps, the sets and the interpolated strings. Evaluate at the start, by measuring, whether the class of the host is enough or
   a built-in type like `bytes` is needed (decision to take with the user: it touches the `.ikb` format).
2. **Generation**: `v4() -> Uuid` (random, from the cryptographic generator of the system in `platform.h`: `getrandom`/
   `arc4random_buf`/`BCryptGenRandom`), `v7() -> Uuid` (Unix milliseconds and random, monotonic also within the same
   millisecond, counter as in par. 6.2 of the RFC), `v5(namespace : Uuid, name : string | bytes) -> Uuid` (SHA-1,
   written in `common` like the sha256 of `hash`, which can offer `hash::sha1` too), constants `NIL`, `MAX` and the
   namespaces `DNS`, `URL`, `OID`, `X500`; an optional parameter `random : math::Random` for v4 and v7 reproducible in the
   tests. The v1, v3 (MD5) and v6 only if the user wants them (reading yes, always).
3. **Reading and conversion**: `parse(text : string) -> Uuid | error` (canonical form with the hyphens, upper or
   lower case; also `{...}` and `urn:uuid:...`? to decide), new error code in `docs/errors.md`;
   `fromBytes(bytes) -> Uuid | error` (16 bytes), `u.toBytes() -> bytes`, `u.toString()` (canonical lower case),
   `u.version() -> int`, `u.variant()`, `u.timestamp() -> int?` (milliseconds of the v7s, `none` for the others).
4. **Deterministic mode** (T71, later): v4 and v7 from the seed and from the clock of the mode.
5. **Tools and documentation**: declarations of the natives (T80), `docs/stdlib.md` (section `uuid`), an example in the
   guide if useful.

**Tests.** Vectors of RFC 9562 (v5 with the namespaces, v7 of the appendix), reading of the valid forms and refusal of the
others, version and variant, uniqueness and monotonicity of the v7s within the same millisecond, order, use as a key of a map,
interpolation, the seed of `math::Random` reproducible, GC (instances in lists and maps with `IKIZAMA_GC_STRESS`).

**Commit.** `T83: uuid module`

---

### T84 — Diagnostics for the habits of other languages

**Goal.** Request of the user of 08/12/2026 (Ikizama for the AI assistants): a model that has never seen
Ikizama writes by habit the constructs of the languages it knows. Today they are generic syntax errors; the
compiler must recognize them and say **in one line** the form of Ikizama, with a correction of T66 when it is safe.
Every compile → error → correction round saved is worth more than an elegant message.

**Steps.**
1. Catalogue of the cases from the habits of Python, JavaScript/TypeScript, Rust, Swift, Kotlin, Go, C/C++/Java/C# (T68 and
   T88, which come later, will add the cases they find, with the same mechanism). Candidates: `print(...)`/`console.log` without import (the name is not there: "use
   `io::println` after `import io;`"), `a ? b : c` (`if (a) b else c`), `let`/`fn`/`func`/`def`/`function`/`val`,
   `float`/`double`/`i32`/`boolean`/`String`, `null`/`nil`/`None`/`undefined` (`none`), `&&`/`||`/`!` if they are not the form
   of Ikizama (and the other way round), `for (int i = 0; ...; i++)` (`for (i in range(0, n))`), `i++`/`i--`, `switch`/`case`
   (`match`), `elif`/`else if` if different, `===` where it is not needed, `catch (e: Error)` with a type, `throw` (`panic` or
   `return error(...)`), `new Point(...)`, `self`, the strings with single quotes or backticks, `#` as a comment, `x as int`,
   `len(xs)`/`xs.size()`/`xs.count` (`xs.length()`), `.append`/`.add` on the lists (`push`), `str(x)`/`String(x)`,
   `import x from` / `from x import`, the semicolons missing where another language does not want them. Every case is first verified
   on the compiler: some already have a good message.
2. The parser (and where needed the analysis of the names) recognizes the case without changing the grammar: the foreign words that
   are not reserved stay valid names (a user can call a variable `let`); the special message comes
   only when the text does not compile otherwise. The reserved words of T55 are checked again here (adding one after the
   1.0 is an incompatible change: decide it with the user).
3. A code per family (not one per case), in the catalogue `docs/errors.md` with the wrong example and the right one
   (which `--explain` shows); the corrections `safe` where the translation is mechanical (`null` → `none`, `i++` → `i += 1`,
   `elif`), `maybe` where the structure changes (C-style `for`, `? :`).
4. The semantic model and the error recovery of T50: the code with these constructs stays analyzable after
   the error (the completion does not switch off).

**Tests.** A program per case in `tests/programs/foreign/` with the expected `.stderr`; the correction applied with
`--fix` compiles; the valid names (`let` as a variable) stay valid; the fuzz of the semantic model.

**Commit.** `T84: diagnostics for habits from other languages`

---

### T85 — Execution limits from the command line, `ikizamac --check`

**Goal.** Request of the user of 08/12/2026: an agent that runs code just written must not remain
stuck in an infinite loop or fill the memory. The VM already has the limits (steps, memory of T47, `interrupt()`),
the embedding exposes them (T45), the executables do not. And a quick check without writing anything.

**Steps.**
1. `ikizama`, `ikizama-dev run` and the `launch` configuration of the DAP: `--max-steps <n>`, `--max-memory <size>` (`64M`,
   `1G`), `--timeout <seconds>` (a thread that calls `interrupt()`); going past one is a runtime error with its
   code (an existing one if there is, otherwise new) and an exit code of its own, documented in `docs/tools.md`; the stack
   trace says where the program was.
2. `ikizamac --check` (and `ikizama-dev check`): scanner, parser, compiler and verifier, diagnostics as always
   (also `--diagnostics-format=json`), no file written; on several files or a program with modules.
3. Settings of the VS Code extension for the limits of **Run File** (empty by default).

**Tests.** e2e: an infinite loop stopped by each limit with the exit code, a program that stays within the limits,
`--check` on a good file and on one with errors (no `.ikb` created).

**Commit.** `T85: execution limits on the command line and ikizamac --check`

---

### T86 — Non-interactive debugger

**Goal.** Request of the user of 08/12/2026: an agent in a shell does not use the DAP. Today to see a value
it adds a `println` and then removes it. What is needed is the debugger of T53 driven by the options, which prints and goes on.

**Steps.**
1. `ikizama-dev run` (and `debug`, name to decide) with: `--break <file:line>[:condition]` (stops, prints the
   local variables and the stack, goes on), `--print <file:line>=<expression>` (a logpoint: it evaluates with
   `Debugger::evaluate()` and goes on), `--trace-calls [function...]` (every call with the arguments and the returned
   value, with a maximum depth), `--on-error` (at the first uncaught exception it prints the variables of every
   frame). A maximum number of prints per point, so that a loop does not flood the output.
2. Compact textual output on stderr (separate from the output of the program) and `--debug-format=json` with the same schema
   as the runtime errors in JSON of T66, documented in `docs/tools.md` and stable in the 1.x.
3. The invalid expressions or the lines without instructions are errors before starting (like the verified breakpoints of the
   DAP).

**Tests.** e2e: a breakpoint in a loop with a condition, a logpoint, the trace of a recursive function with the
depth, an uncaught error with the variables, the limits of the prints, JSON.

**Commit.** `T86: non-interactive debugging from the command line`

---

### T87 — MCP server `ikizama-mcp`

**Goal.** Request of the user of 08/12/2026: an agent uses Ikizama through tools with a schema, without
learning the options of the command line. The server is a thin layer on top of what the other tools do.

**Steps.**
1. `ikizama-mcp` (new executable in `src/apps/`, D5): Model Context Protocol on stdio (JSON-RPC, `common/json.h`,
   no new dependency; the version of the protocol to settle when executing), the logic in a library without
   input/output like `src/core/lsp` and `src/dap`.
2. Tools (names to decide): `check` (diagnostics with the corrections of T66), `fix`, `run` (with the permissions of T69 given
   by the user in the configuration of the server, never by the agent, and the limits of T85 always active), `test` (T44f, the
   JSON summary), `query` and `outline` (T67), `debug` (T86), `profile` (T93, T94: the summary), `explain` (an error code), `format` (T52). The code
   is passed as a file of the workspace or as text; the files stay inside the granted folders.
3. Resources: the reference of T68, `docs/stdlib.md`, the error catalogue; a prompt "write an Ikizama program"
   that loads the reference.
4. Documentation to configure it in Claude Code, VS Code and other clients (`docs/tools.md`); the VS Code extension can
   register it.

**Tests.** Sessions of messages like `tests/lsp` and `tests/dap` (`tests/mcp`, `IKIZAMA_BLESS=1`): every tool with a
good case and a wrong one, the permissions denied, an infinite loop stopped, paths outside of the workspace refused; e2e
`e2e_mcp_*`.

**Commit.** `T87: MCP server for AI agents`

---

### T88 — Evaluation suite with the models

**Goal.** Request of the user of 08/12/2026: measure, repeatably, how well a model writes
Ikizama having only the reference (T68) and the tools (T87), and use the results to decide what to improve
(diagnostics of T84, the reference, the messages). It makes step 3 of T68 repeatable.

**Steps.**
1. `evals/` (folder to decide): about thirty tasks of increasing difficulty (from "read a file and count the
   words" to the generics, `match`, errors, classes, modules), each with its statement and the `#[test]`s that judge it;
   also tasks of correction (a program with given errors) and of reading (what it prints).
2. A Python script (stdlib only, like `benchmarks/run.py`) that gives every task to a model with the reference in the
   context, with or without the tools of T87, and measures: compiles at the first attempt, how many rounds to compile, tests passed,
   the error codes met. **It calls an external API**: the key from an environment variable, never in the repository;
   it does not enter CTest nor the CI. **Decided by the user on 30/12/2026**: the model is reached with Claude Code
   (`claude -p`, the access of the user, no key); the context that the CLI adds must be reduced to the minimum and noted.
3. Report (text and JSON) with the comparison with an earlier saved run (`--reference`, like the benchmarks);
   the recurring errors become cases of T84 or corrections of the reference.
4. It is run before T59 and at every release; the result of the release is written in the notes.

**Tests.** The script with a fake model (recorded answers) in CTest: the loading of the tasks, the judgement with the
tests, the report; the reference solutions of every task pass their tests.

**Commit.** `T88: evaluation suite for AI models`

---

### T89 — Hexadecimal, binary, octal integer literals and digit separators

**Goal.** Request of the user of 12/12/2026, after U10: the colors (`ui::rgb(0x3366ff)`), the bit masks (the
operators of T41 are already there), the codes and the long numbers are written as in almost every language. Today the scanner
reads only decimal digits: `0x3366ff` is a syntax error.

**Steps.**
1. Scanner (`scanNumber()`): `0x`/`0X` with hexadecimal digits (upper or lower case), `0b`/`0B` with binary digits,
   `0o`/`0O` with octal digits; always `int`. Separator `_` between two digits, in every base and in the `real`s too
   (`1_000_000`, `0xff_ff`, `3.141_592`); not at the start nor at the end of the digits, not double, not next to `.` or to the
   prefix. The token keeps the written text (the formatter writes it back as it is, T52), the value is the one read.
2. Values past `int`: `0xffffffffffffffff` is an error like a decimal that is too large, with the help `-0x...` where the
   two's complement is needed (decide when executing whether to allow the hexadecimal literals up to 2^64 − 1 as the bits of a
   negative `int`, as Go does not and Java does: no is proposed, a single meaning for the literal).
3. Errors, in the catalogue `docs/errors.md` (with a test each): digit outside of the base (`0b102`, `0xfg`, the help says
   the base), prefix without digits (`0x`), `_` out of place. The leading zeros (`0755`, today 755): **error** with the help
   `0o755` or `755` (proposed: the trap of C, where it is octal; a program of the 0.1 that uses them changes, so to
   confirm with the user when executing), except `0` alone and the `real`s (`0.5`).
4. Wherever an integer literal goes: constants, values of the enums (`= 0x10`), patterns of `match`, arguments of the
   attributes, default values; the constant folding of T16a and the typed instructions of T39 do not change (the value is
   an `int`). The semantic model and the hover of the LSP show the decimal value next to the text.
5. Tools: the TextMate grammar of VS Code (the new numbers colored; CTest `editors_vscode`), the cases of the
   formatter (`tests/format`), the tokens of the fuzz of the compiler. The library: check that the printing
   (`$"{n:x}"`, `formatting.h`) and the reading in a base (`strings::parseInt(text, base)` or the like) are already there: what is missing goes to
   T82, not here.
6. Documentation: `docs/grammar.md` (numeric literals), the guide (`docs/guide.md`, section of the numbers), the CHANGELOG;
   the examples of the GUI (`gui/docs/module.md`) go back to `ui::rgb(0x3366ff)` where they read better.

**Tests.** Scanner (every base, upper case, separators, limits, errors); `tests/programs` (values, enums, `match`, bits with
masks); every new error in the catalogue with its test; formatter; fuzz of the semantic model (`compilertests_semantic_fuzz`).

**Commit.** `T89: hexadecimal, binary and octal integer literals, digit separators`

---

### T90 — Integer literals where a `real` is expected

**Goal.** Request of the user of 12/12/2026, after U10: the geometry of the GUI is `real` and D2 forbids the
implicit conversions, so one writes `ui::Rectangle(width: 100.0, height: 40.0)`; `width: 100` is an error. An integer
**literal** (not a value) must count as a `real` where the expected type is `real`, as in Swift, C# or with the untyped
constants of Go. D2 stays for the values: `const n = 3; f(n)` with `f(real)` is still an error, like `int + real`
between variables.

**Steps.**
1. The rule, in the `ExpressionAnalyzer`: an integer literal (also with the `-` in front, also hexadecimal of T89) whose
   expected type is `real` (or a union that contains `real` and not `int`, like `real?`) has type `real`, and the constant is
   written as a `real` in the bytecode (no conversion at run time, no opcode). Where there is an expected type: declarations
   with a type, assignments to variables, fields and properties of the host (`box.width = 100`), arguments (by position and by
   name, of the functions of the script and of the natives), `return`, default values, elements of lists, maps, sets and tuples
   with an expected type, branches of an `if` expression and of `??`, bodies of the lambdas with the expected type.
2. To decide with the user when executing (proposal: yes, like Go): an integer literal as the **operand** of an arithmetic
   or comparison operator whose other operand is `real` (`r * 2`, `r > 0`, `width / 2`); and the expressions made only
   of literals (`const x : real = 1 + 2;`; proposal: no, only the literal, more predictable).
3. Overloads (natives with several signatures, T33b; methods of the basic types, T58): an exact signature always wins (`math::abs(5)`
   stays `int`); the conversion of the literal counts only if no signature is exact, and an ambiguity stays an error. The
   generics: a `'T` deduced from an integer literal stays `int`.
4. Precision: a literal past 2^53 that is not exact as a `real` is an error (or a warning: decide), with the value
   it would become.
5. Messages: the error of today (an `int` where a `real` is expected) stays for the values, with the help of an explicit
   conversion (T41); for the literals it disappears.
   T84 (the habits of the other languages) must no longer suggest `.0` on the literals.
6. Semantic model and LSP: the type of the literal is `real` (hover, signatures); the formatter does not change the text. The
   `.ikb` does not change (the constant is already a `real`).
7. Documentation: D2 in this plan (the rule of the literals), `docs/grammar.md`, the guide (section of the numbers and of the
   conversions), the CHANGELOG; the examples and the documentation of the GUI (`gui/examples/counter.iki`,
   `gui/docs/module.md`) move to `width: 100`.

**Tests.** `tests/programs` for every context of step 1 and the cases that stay errors (variables, `int` from a function,
unions with `int`); overloads and generics; the natives with named arguments (a test module, and `ui` in the tests of the GUI);
precision past 2^53; the semantic model (type in the hover); guide compiled without warnings.

**Commit.** `T90: integer literals where a real is expected`

---

### T45 — Embedding API

**Goal.** Use Ikizama as a scripting language inside another application, the main use case of
Lua (requested by the user on 14/11/2026).

**Steps.**
1. **C++ API** in a public header (`ikizama/embed.h`), library `ikizama::embed` installable with a CMake
   package (`find_package(ikizama)`):
   - create an isolated VM (several independent instances in the same process, no global state);
   - compile from a string or a file (with the diagnostics of `compileProgram`, T26) or load a `.ikb` (verified,
     T19); modules provided by the host through `ModuleLoader`;
   - run the script and read the exported variables and functions; call an Ikizama function from the host
     with typed arguments and result (check of the signature at the call);
   - register functions and modules of the host, with a signature checked by the compiler: the same mechanism as the
     native functions of T27 (`NativeRegistry`);
   - **objects of the host** exposed to the scripts as instances of the **classes of the host** of T34a (type declared
     by the host, native methods, finalizer), with references from the C++ to the Ikizama objects that protect from the GC
     (handles with a count, roots of T11);
   - errors: compile and runtime ones as values (`Diagnostic`, runtime error with stack trace) without exceptions
     across the boundary; output of `print` to a stream or a callback of the host.
2. **Limits and sandbox**: limit of steps (already in `setStepLimit`, T19) and of memory (T47), interruption from another
   thread, choice of the modules of the standard library available (no `io`/`os` for untrusted scripts).
3. Thin **C API** on top of the C++ one (`ikizama/ikizama.h`, only C types, for other languages and different compilers,
   D7): it is the **same level** of values and registration as the extensions of T29, so whichever comes first between T29 and
   T45 defines it and the other reuses it.
4. Example in `examples/embedding/` (a C++ program that exposes an object and calls a function of the script),
   built by the CI on all three platforms; `docs/embedding.md` (English, D8).
5. The executables `ikizama` and `ikizama-dev` rewritten on top of the public API, when possible (a check that it is enough).

**Tests.** Unit tests of the API: several VMs in parallel (different threads), nested host → script → host calls, objects
of the host collected by the GC (stress mode) and handles that keep them alive, errors in every direction, limits of steps and
memory, wrong signatures; ASan/UBSan.

**Commit.** `T45: embedding API`

---

### T46 — REPL

**Goal.** An interactive session (`ikizama-dev repl`, like `lua` without arguments) to try the language.

**Steps.**
1. Incremental compilation: every line (or block, until the parentheses are balanced) is compiled in the
   scope of the previous ones; variables, functions and imports stay defined. The global declarations live in a
   persistent scope of the API of T45.
2. The value of an expression is printed (D1) with its type; compile and runtime errors shown without
   leaving, with the same rendering of the diagnostics (source of the line).
3. Commands (`:type expr`, `:disasm f`, `:quit`); history and editing of the line without new dependencies (simple
   reading; a possible library to ask the user for).
4. Redefining a function or a variable already declared: allowed in the REPL (exception to E0201), to decide.

**Tests.** Sessions written as end-to-end tests (stdin → stdout, `tests/e2e`), errors in the middle of a session, blocks on
several lines.

**Commit.** `T46: REPL`

---

### T47 — Incremental GC and memory limit

**Goal.** Short pauses (today mark & sweep stops everything, with a cost proportional to the heap) and control of the
memory for the embedding (T45). It entered the 0.1 on 07/12/2026 (before it was after the 1.0): the GUI (U14) must not lose
frames to the GC with 10,000 items and bindings. After T79: the barriers also cover the references traced by the host, which
go through its handles; the GC works on the thread of the VM, never on the render thread of the GUI.

**Steps.**
1. Incremental three-color marking with a **write barrier** on the instructions that write references (upvalues,
   fields and containers of T34/T35), work proportional to the allocation (like Lua 5.1+); incremental sweep.
2. Optional, only if the measures justify it: generational mode (Lua 5.4).
3. Accounting of the allocated memory and configurable **limit**: exceeding it is a runtime error (catchable by
   T42 and by the host).
4. `IKIZAMA_GC_STRESS` extended: an incremental step at every allocation and check of the invariant of the colors in
   Debug.

**Tests.** All the tests in stress mode, focused tests on the barriers (black object that receives a white reference),
memory limit, allocation benchmarks of T38 (maximum pause and total time before/after).

**Commit.** `T47: incremental garbage collector and memory limit`

---

### T48 — *(optional)* Tail calls

**Goal.** `return f(x);` reuses the current frame (like Lua): tail recursion without a depth limit.

**Steps.**
1. Opcode `TailCall` emitted by the compiler for the `return` of a call (not inside `try` with `finally`, T42);
   closing of the upvalues of the frame before the reuse.
2. Stack trace: the reused frames disappear (as in Lua: write "(tail calls)" in the trace).
3. Verifier and `.ikb` format (new opcode, minor version).

**Tests.** Deep tail recursion (millions of levels), mutual recursion, closures, stack traces with tail
calls, golden files.

**Commit.** `T48: tail calls`

---

### T49 — VS Code extension: syntax highlighting, language configuration, running

**Goal.** First step of the extension for VS Code (requested by the user on 14/11/2026), still without a
language server: colors, comfortable editing, compiling and running from the editor.

**Steps.**
1. Project of the extension in `editors/vscode/` (TypeScript, the only choice of VS Code). Node.js, npm and `vsce`
   are **new development dependencies**: ask the user before adding them (CLAUDE.md); they stay confined
   to that folder and do not touch the C++ build.
2. **TextMate grammar** (`ikizama.tmLanguage.json`): keywords, types, literals (strings with escapes,
   numbers), comments, labels `@name`, qualified names `a::b`, operators, declarations (`fun name`,
   `namespace name`). Tests of the grammar with `vscode-tmgrammar-test` on annotated `.iki` files (or an equivalent
   script) and a check that the keywords coincide with those of the scanner (a test that reads the list
   from the C++ source or from `docs/grammar.md`, so as not to diverge when the language changes: T27, T30–T35, T41).
3. **Language configuration**: comments (`//`, toggle), pairs of brackets, automatic closing of
   brackets and quotes, automatic indentation after `{`, folding, `wordPattern` that includes `::`.
4. **Snippets**: `fun`, `if`/`elif`/`else`, `while`, `for`, `namespace`, `import`.
5. **Running**: commands "Run file" (`ikizama-dev run`) and "Compile file" (`ikizamac`) with the output in a
   terminal; path of the executables configurable (`ikizama.toolsPath`) or looked up in the `PATH`; VS Code task
   with a **problem matcher** for the diagnostics of `ikizamac`, so the errors appear in the Problems panel already
   before the language server (better with the JSON output of T50).
6. Icon of the `.iki` file, `README` of the extension (English, D8), `.vsix` package built by the CI.

**Tests.** Tests of the grammar, tests of the extension with `@vscode/test-electron` (activation, commands) in the CI
on Linux; manual check noted here.

**Commit.** `T49: VS Code extension with syntax highlighting and run commands`

---

### T50 — Semantic model: engine of the symbols for the tools

**Goal.** The functions of the editor (completion, hover, go to definition, references, rename)
need to know, for every position of the source, which symbol is there, of what type it is and where it is declared.
Today the compiler computes this information (`Environment`, `ExpressionAnalyzer`) but throws it away after the
generation of the bytecode.

**Steps.**
1. **`SemanticModel`** produced by the compilation (option of `CompilationOptions`, no cost when it is
   off), library `ikizama::core::compiler` or a new `ikizama::core::tooling`:
   - table of the **symbols** of the whole program (modules, namespaces, functions, variables, constants, parameters,
     labels): qualified name, type, kind of the symbol, span of the declaration, module, `export`;
   - table of the **references**: every use of a name (span of the token, resolved symbol, read or write);
   - **scopes** with their interval in the source, to know which names are visible at a point (the
     completion);
   - type of every annotated expression (hover on an expression).
   The language has grown after the writing of this task: the model also covers the **classes** (T34a: fields,
   methods, `init`, `this`; classes of the host), the **containers** (T35a: `list<T>`/`map<K, V>` and their methods,
   variables of the `for-in`s), the native **libraries** (T27, overloads, `use`) and the **compiled** ones (T28: names and classes read
   from the table of the exports of the `.ikl`, without source: the definition leads to the library, not to a file).
2. **Queries**: `symbolAt(file, offset)`, `definition`, `references`, `visibleSymbolsAt(file, offset)`
   (with the members of a namespace, of a module or of a library after `a::`), **`membersAt(file, offset)`**
   (fields and methods after `p.` from the type of the expression on the left, also when the rest of the line is incomplete:
   `p.` followed by nothing is the normal case of the completion), `documentSymbols(file)` (structure of the file),
   signature of the function called at a point (signature help, also for the overloads of the natives and for the
   constructors of the classes).
3. **Incomplete code**: the editor compiles text with errors at every key. The recovery of the parser (T15) and the
   semantic one (T16c) must produce a useful model even with errors: tests on programs truncated at every
   position (no crash, no ICE, partial model). Possibly an `ErrorExpr` node in the AST where today the
   parser discards the statement.
4. **Comments as documentation**: the scanner keeps the comments (trivia) attached to the tokens, so the
   comment `///` or `//` before a declaration becomes the documentation shown in the hover (the
   formatter of T52 needs it too).
5. **Machine-readable diagnostics**: `ikizamac --diagnostics-format=json` (code, message, file, spans
   in UTF-16 lines/columns like LSP, labels, notes, help), used by T49 and documented in `docs/tools.md`. The
   offsets of `Span` are already in UTF-16 units (T13), convenient for LSP.
6. **Performance**: measure the compile time of a large (generated) program at every change;
   cache of the unchanged modules (reuse the AST and the exported symbols of the modules whose text has not changed).

**Tests.** Unit tests of the queries on programs with namespaces, modules, closures, shadowing, labels;
programs with errors and truncated (fuzz on every prefix of the programs of `tests/programs`); JSON of the diagnostics
compared with expected files (e2e).

**Commit.** `T50: semantic model for tooling`

---

### T51 — Language server (`ikizama-lsp`)

**Goal.** A Language Server Protocol server, so that the intelligent functions work in VS Code and in every
editor that speaks LSP (Neovim, Helix, Zed, ...).

**Steps.**
1. New executable `src/apps/ikizama-lsp` (C++, D5 extended): JSON-RPC on stdin/stdout. A JSON library is needed
   (proposal: `nlohmann-json` from vcpkg): **new dependency, ask the user**; as an alternative a small
   internal JSON parser.
2. Documents open in memory (incremental synchronization), overlaid on the files of the disk with a
   `ModuleLoader` (T26) that reads the buffers of the editor first; recompilation after a short pause of
   typing, in a separate thread, cancellable.
3. Functions, in order of value:
   - diagnostics published per file (also in the imported modules), with a clickable code towards
     `docs/errors.md`;
   - completion: visible names, members after `a::`, keywords, paths of the files after `import "`;
   - hover: type and documentation (comments, T50);
   - go to definition, find the references, highlight the occurrences;
   - symbols of the document and of the workspace (structure, search with Ctrl+T);
   - signature help in the calls;
   - rename (with a check that the new name creates no conflicts: same rules as E0201);
   - semantic tokens (colors based on the symbols: constant, function, namespace, parameter);
   - optional inlay hints: deduced type of the variables without annotation (`var x = 1` → `: int`);
   - code actions for the errors with a suggestion (`help` of the diagnostics, "did you mean" of T16d) and for the
     warnings (add `_` to the unused name);
   - formatting (T52), if done.
4. Robustness: an exception or an ICE in the compilation does not bring the server down (message in the log, internal
   diagnostic); step limit not relevant (the server does not run code).

**Tests.** Protocol tests with recorded sessions (JSON requests → expected answers, in the folder
`tests/lsp`, regenerable with `IKIZAMA_BLESS=1`), documents changed incrementally, files with errors,
modules; ASan/UBSan.

**Commit.** `T51: language server`

---

### T52 — Formatter (`ikizama fmt`)

**Goal.** A single style for the Ikizama code (like `rustfmt`, `gofmt`), used by the editor and by the CI of the
projects.

**Steps.**
1. Printing of the AST with the comments kept (trivia of T50): rules of indentation, spaces, blank lines
   (at most one), length of the line with the line breaks in the calls and in the long expressions; few options
   (width, indentation), read from a file `ikizama.toml` or the like (decide).
2. Guarantees: idempotent (formatting twice changes nothing) and safe (the AST before and after is the same,
   verified in Debug); a file with syntax errors is not touched.
3. Command `ikizama-dev fmt [--check] <file...>` (or an executable `ikizama-fmt`: decide) and formatting
   function in the language server (document and selection).
4. The examples and the test programs formatted (mechanically) and checked by the CI.

**Tests.** Expected files before/after, idempotence and preservation of the AST on all the programs of `tests/programs`,
comments in every position.

**Commit.** `T52: code formatter`

---

### T53 — Support for debugging in the VM and debug adapter (`ikizama-dap`)

**Goal.** Debugging from the editor: breakpoints, step by step execution, stack, variables.

**Steps.**
1. **Debug information** in the `.ikb` (T18): today there are the lines and the spans; also needed are the **names of the
   local variables** with the slot and the interval of instructions in which they are alive, the names of the upvalues and of the
   parameters. Extension of the format (minor version, `docs/bytecode-format.md`), omitted with
   `--no-debug-info`.
2. **Hooks in the VM**: debug interface (events at every new line, call, return, runtime error) with zero
   cost when it is not active (alternative dispatch or check of a flag outside of the hot loop: measure with the
   benchmarks of T38a). The same interface is exposed by the embedding API (T45) for the debuggers of the
   host applications: after the 1.0 it is stable like the rest of `embed.h`, so it must be designed with care.
3. Functions: breakpoints by line (also conditional ones and logpoints, evaluating an expression with the compiler),
   pause, step in/over/out, stack of the frames with file and line (also in the modules), local variables, upvalues and
   globals of the module with their type, evaluation of expressions in the frame (debug console), pause on the
   unhandled runtime errors (T42).
4. **Debug Adapter Protocol**: executable `ikizama-dap` (or mode `ikizama-dev dap`) that compiles and runs the
   program under control and speaks DAP on stdin/stdout (same JSON library as T51).
5. Design with **T53b** (edit and continue): a stable identity of the functions between two compilations in the debug
   information, and a VM that does not take for granted that the code of a function does not change.

**Tests.** Unit tests of the debug interface on the VM (expected sequences of events, steps in every construct: loops,
closures, nested calls, modules), debug information in the `.ikb` (reading, writing, verifier), DAP sessions
recorded as for T51; benchmarks of T38a to verify that without a debugger no speed is lost.

**Commit.** `T53: debugger support and debug adapter`

---

### T53b — Edit and continue (hot reload in the debugger)

**Goal.** During a debug session (T53) change the source and continue without restarting the program
(decision of the user of 30/11/2026: the reload of the functions yes; for the function stopped at the breakpoint the simple
way, the restart frame, not the remapping of the slots and of the current instruction).

**Steps.**
1. **Stable identity of the functions** between two compilations (module + qualified name; for the anonymous functions the
   function that contains them and the position in order), in the debug information of T53 (to design with T53).
2. **Comparison** between the new program and the running one: the changed bodies are applied hot; refused
   with a message that says why (like the "rude edits" of .NET) are the changes to what the live values
   assume: signatures of the functions, fields and method tables of the classes, variants of the enums, types or number of the
   global variables, captures of the closures, imports.
3. **VM**: replaces the code of a function keeping the `Function` object (existing closures, method tables,
   functions held by the host see the new code from the next call); the frames already active finish with the
   old code, kept alive as long as it is needed.
4. **Restart frame** (DAP `restartFrame`): the current function (or a chosen frame) starts again from the beginning with the
   arguments it was called with, removing the frames above it (closing their upvalues; the `finally`
   blocks are not run, as in a debugger).
5. **Embedding API** (`Vm::reload`, same logic without a debugger): an application reloads its scripts
   while it runs.
6. VS Code extension: "apply the changes" on save during a pause, messages of the refused changes.

**Out.** Changing the stopped function and continuing from the same line (remapping of slots and instruction): after the 1.0,
if it is needed.

**Tests.** Recorded DAP sessions (change, reload, next call with the new code; restart frame in
loops, closures, methods, modules), every kind of refused change with its message, reload from the embedding API
with values held by the host, GC during and after the reload.

**Commit.** `T53b: edit and continue`

---

### T54a — VS Code extension with the language server

**Goal.** The functions of T51 in VS Code (priority, see "Priorities" below the table): completion,
hover, diagnostics while writing, go to definition, references, symbols, signature help, rename.

**Steps.**
1. LSP client (`vscode-languageclient`) in the extension of T49, which starts `ikizama-lsp`: npm and a build step
   come in (plain JavaScript or TypeScript: decide when executing), avoided so far; `make-vsix.cmake` includes the
   dependencies of the client. Settings: path of the tools (`ikizama.toolsPath`, already existing), active
   warnings `-W`/`-A`, paths of the compiled libraries (`--lib-path`), restart of the server, log in an output
   channel.
2. The diagnostics of the server replace the problem matcher of T49 for the open files (the matcher stays for the
   Run/Compile commands).
3. Without `ikizama-lsp` installed the extension keeps working as in T49 (colors, snippets, commands), with
   a notice only once.

**Tests.** End-to-end tests with `@vscode/test-electron` in the CI on Linux (completion after `p.` and `geo::`, hover,
go to definition, diagnostic on an error); manual check noted here.

**Commit.** `T54a: VS Code extension with the language server`

---

### T54 — Complete VS Code extension and publication

**Goal.** Connect the debugger and the formatter to the extension of T54a, and distribute it.

**Steps.**
1. Settings of the formatter (width) and formatting on save, through the language server (T52).
2. Debugger: debug type `ikizama` with an example `launch.json`, automatic configuration for the current
   file (F5), arguments of the program (T44); "Run" and "Debug" buttons above the file (CodeLens or title
   bar).
3. Tests: integration with the Test panel of VS Code for the `#[test]` functions of T44f (discovered by the language
   server, run with the command of the tests of T44f; results and position of the errors in the panel).
4. Distribution: extensions per platform with the executables included (Windows x64, Linux x64/arm64, macOS
   arm64/x64, D7) or download at the first activation: decide with the user. Publication on the Marketplace
   of VS Code and on Open VSX: it requires a publisher account of the user, **to do only at their request**; the CI
   produces the `.vsix` for every release.
5. Documentation: `editors/vscode/README.md` with the images of the functions, `CHANGELOG`.

**Tests.** End-to-end tests of the extension with `@vscode/test-electron` (a debug session with a breakpoint, the
formatting, a test of T44f in the panel; those of T54a on Windows and macOS too) in the CI on Linux, Windows and
macOS.

It is part of the 1.0 (decision of the user of 28/11/2026): it comes after T44f, T52 and T53 in the schedule. The publication
on the Marketplace and on Open VSX stays at the request of the user; if it comes, T59 does it.

**Commit.** `T54: complete VS Code extension with language server and debugger`

---

### T55 — Reserved words of the 1.0

**Goal.** After the 1.0 a new keyword would break the programs that use it as a name: the list is closed
before. It is done early (the words of the later tasks of the 1.0 are already known) and touched up at the end.

**Steps.** Collect the words of today and the planned ones (`match`, `yield`, `static` or the one chosen in T61, ...) and the
likely ones after the 1.0 (`async`, `await`, `interface`, `trait`, `operator`, ...), decide them with the user; the scanner
refuses them as names (error with the suggestion of another name), even if they have no meaning yet; TextMate
grammar, completion of the LSP, `docs/grammar.md`.

**Tests.** Every reserved word as the name of a variable, function, field, parameter: error with a golden file.

**Commit.** `T55: reserved words`

---

### T56 — Anonymous functions and `if` as an expression

**Goal.** A function as an expression, essential for T44e (`map`, `filter`, `sort` with a comparator), and a
value chosen by a condition without an extra variable.

**Steps.**
1. **Lambda**: form to decide with the user (`fun (x : int) : int { return x * 2; }`, a short form
   `(x) => x * 2` with the types from the context, or both); the closures already exist (capture by reference); the types of the
   parameters deduced from the expected type (argument of a function, declared variable); generic ones no (like the written
   function types, T33).
2. **`if` as an expression** (`const n = if (a > b) a else b;`, with `elif`) or a ternary: to decide; the branches have a
   common type (union or error, to decide).
3. Semantic model, LSP, TextMate grammar, `docs/grammar.md`, tour.

**Tests.** Lambdas passed, returned, saved, capturing; deduced types and errors; nested `if`s; golden files; GC stress.

**Commit.** `T56: anonymous functions and if expressions`

---

### T57 — Optional values, strings and comments

**Goal.** Make the `T?`s comfortable (today an `if (x is none)` is always needed) and complete the literals.

**Steps.**
1. **`x ?? y`** (the value or an alternative, `y` evaluated only if needed) and **`p?.m`** / `p?.m()` (`none` if `p` is
   `none`); the type of the result and the narrowing; beware of `?` already used for the propagation of the errors (T42).
2. **Strings**: Unicode escapes `\u{1F600}`, strings on several lines and raw ones (form to decide: `"""..."""`, `r"..."`),
   also interpolated.
3. **Block comments** `/* ... */` (nested or not: to decide), also in the trivia of the semantic model (T50).

**Tests.** Every operator with `none` and not, chains, effects evaluated once; valid and invalid escapes; strings on several lines
in the error messages (positions); unclosed comments; golden files.

**Commit.** `T57: optional values, strings and block comments`

---

### T58 — Methods on the basic types

**Goal.** `s.length()`, `s.split(",")`, `n.toString()`, `r.round()`: the form of the methods for `string`,
`int`, `real`, `bool` too, as already for the lists, the maps and the enums. To decide before T44b, which would otherwise write
the library in a form to change.

**Steps.** Decide with the user which functions of `strings` and `math` become methods (and whether the functions stay: for
the compatibility and to use them as values); implementation like the operations of the containers (T35a) or as natives
bound to the value; semantic model (completion after `s.`), documentation, tour.

**Tests.** Every method; methods as values; errors on the wrong types; golden files.

**Commit.** `T58: methods of the basic types`

---

### T61 — Static members and `const` fields

**Goal.** Constants and functions of a class (`Point::ORIGIN`, `Color::count()` for the classes), today worked around with a
namespace next to it; fields immutable after `init` (the keys of T34c need them too).

**Steps.** Keyword (`static`?) and access (`Point::x`), visibility and inheritance of the static members,
initialization (order, hoisting of the classes); `const` in the fields: assigned once in the declaration or in
`init` (check of the compiler), then an error; classes of the libraries and of the host; semantic model.

**Tests.** Accesses, visibility, inheritance, order of initialization, `const` fields assigned twice or outside of
`init`; compiled libraries; golden files.

**Commit.** `T61: static members and const fields`

**Decisions of the user (01/12/2026).** Keyword `static` (`static var`, `static const`, `static fun`); the static
members are **always** named with the name of the class (`Point::count`), also inside the class, like `this.` for the
members of the instances; they **are not inherited** (a subclass writes `Shape::count`, `Circle::count` is an error); a
`const` field receives its value in the declaration or with a single assignment at the first level of `init` (not in the branches,
in the loops, in the functions, not from a subclass). In addition: static members of the classes of the host, static members
through the compiled libraries, generic static functions.

---

### T61b — Methods public by default

**Goal.** Decision of the user of 01/12/2026 (it came up while preparing T34c): the **methods** and the **static functions**
are public by default; the **fields** and the **static variables/constants** stay private (the state is encapsulated,
the behavior is public, as in Ruby and Smalltalk). The existing code almost always wrote `public fun` (93
against 7 `private`/`protected fun` in the programs and in the documents on 01/12/2026). A `public` written on a method or on
a static function becomes redundant: a new **warning** with the help to remove it.

**Steps.**
1. Compiler: the default of the methods (also abstract ones and `override`) and of the `static` functions becomes `public`; `init`
   stays public; the messages that say "private by default" change (E0231 and the like).
2. New warning `W00xx` on `public` written on a method, a static function, `init`; catalogue `docs/errors.md`.
3. Remove the redundant `public fun`s from tests, examples, guide, documents, golden files; the explicit
   `private`/`protected` stays where it is needed; the methods that had to stay private must be marked `private`.
4. Semantic model/LSP (`isPublic` of the symbols), classes of the compiled libraries (the visibility is in the format: no
   change), classes of the host (already public).
5. Documentation: `docs/grammar.md`, guide (chapters on classes and static members), `docs/errors.md`.

**Tests.** Access to a method without a modifier from outside; `private fun` stays private; `override` of a
`protected` method without a modifier (it becomes public: more visible, allowed); abstract ones without a modifier; static
functions; the warning (method, static one, `init`, `public override`); compiled libraries; golden files.

**Commit.** `T61b: make methods and static functions public by default`

---

### T62 — Tuples and destructuring

**Goal.** Return several values (`fun divmod(a : int, b : int) : (int, int)`) and separate them
(`const (q, r) = divmod(7, 2);`, also in `for ((k, v) in ...)`).

**Steps.** Tuple type and literals (syntax to tell from the parentheses and from the function types), access
(`t.0`?), equality and constraints (`equatable`, `key` if the members are), destructuring in `var`/`const` and in the
loops, representation in the VM (an immutable object), `.ikb` format, embedding.

**Decisions of the user (30/11/2026).** Types `(int, string)`, literals `(1, "a")`, at least two elements (no
`(x,)`), immutable; access **`t.0`, `t.1`** (checked by the compiler); destructuring in `var`/`const` with
**`_`** to ignore, **nested** (`const (a, (b, c)) = ...`), **in the `for`s** (`for ((name, age) in people)`,
`for (i, (a, b) in pairs)`) and **in the assignments** (`(a, b) = (b, a);`); `==` element by element, and when the
elements are: **keys** of maps (`key`), **printable** (`(1, a)`, `printable`), **ordered**
lexicographically (`ordered`).

**Tests.** Tuples nested, in the generics, as keys, wrong destructuring; round trip; golden files.

**Commit.** `T62: tuples and destructuring`

---

### T63 — Default parameters and named arguments

**Goal.** `fun greet(name : string, greeting : string = "ciao")` and `greet(name: "Hana", greeting: "yo")` (request
of the user of 28/11/2026).

**Steps.** Default values (constants or expressions evaluated at every call: to decide), named arguments after
the positional ones, errors (unknown name, repeated, missing parameter); the function types (`(int, int?) -> int`)
know neither the defaults nor the names (to decide); methods, `init`, override (same defaults?), natives and classes
of the host, compiled libraries (the names and the defaults in the table of the exports); signature in the LSP.

**Tests.** Every combination, errors, override, libraries, natives; golden files.

**Commit.** `T63: default parameters and named arguments`

---

### T64 — Enums with associated data

**Goal.** Algebraic sums in the style of Rust (`enum Shape { Circle(real), Rect(real, real) }`), designed together with the
`match` of T32a (which depends on this task): today they are obtained with unions of classes, much more verbose.

**Steps.** Syntax of the variants (with fields by position or by name), construction (`Shape::Circle(1.0)`), test with
`is` and destructuring in `match`, equality and constraints, relation with the simple enums (an enum without data stays an
`int`, T31/T32b), representation in the VM, `.ikb` format, generics (`Option<T>`? to decide), embedding.

**Decisions of the user (30/11/2026).** **No generics** in T64: `enum Tree<T>` arrives with the generic classes of T35
(same mechanism as the generic nominal types; `T?` and `error` already cover Option/Result). Fields **in both
forms**: by position `Circle(real)` and by name `Rect { width: real, height: real }` (construction also with named
arguments, T63). Before `match` (T32a) the fields are read with **`is` and the narrowing**: `s is Shape::Circle`
narrows `s` to the variant, then `s.0` / `s.width`; `match` will destructure with the `Pattern`s of T62. **Immutable**
values like the tuples, **structural `==`** (field by field), `equatable`/`key`/`printable` when all the
fields are; the variants without data preallocated. Second round: the type of a variant (`Shape::Circle`, subtype of
`Shape`) **is written everywhere** (parameters, variables, fields), the constructor `Shape::Circle(1.0)` has the type
**of the enum** `Shape` (like Rust), the printing follows **the declaration**: `Shape::Circle(1.5)`,
`Shape::Rect { width: 2.0, height: 3.0 }`, `Shape::Empty`.

**Tests.** Construction, test, destructuring, recursion (trees), GC; round trip; golden files.

**Commit.** `T64: enums with associated data`

---

### T65 — Type `bytes`

**Goal.** The binary data (binary files, encodings and hashes of T44b: base64, sha256) without lists of `int`.

**Steps.** Type `bytes` immutable or not (to decide), literals (`b"..."`?), index, length, slices, conversions from and
to `string` (UTF-8, errors), iteration; in the VM an object with a buffer; embedding; `.ikb` format for the
constants.

**Tests.** Every operation, invalid UTF-8, binary files in T44b; round trip; golden files.

**Commit.** `T65: bytes`

---

### T66 — Structured corrections in the diagnostics (fix-it)

**Goal.** Request of the user of 29/11/2026 (a language suited to the AIs): a diagnostic can carry one or more
**applicable corrections** (text replacements on a span), not only a help in prose. They serve those who correct the
code automatically (an AI assistant, `ikizamac --fix`) and the editor. Today the code actions of `ikizama-lsp`
(`Server::Impl::codeAction()`) get the name by reading the text "did you mean `x`?" and recognize the codes W0001–W0003
by hand: fragile, and every new correction must be written twice.

**Steps.**
1. `Fix` in `common/diagnostic.h`: a title, one or more edits (`Span` + new text, also in different files: modules),
   the safety (`safe`: it does not change the meaning beyond the error, applicable without a review; `maybe`: to review);
   a `Diagnostic` has zero or more of them. The edits of a correction do not overlap (checked in Debug).
2. The corrections where the compiler already knows what to write: "did you mean" of `suggestions.h` (names, members, types,
   attributes), `_` for the unused names, `;`/`)`/`]` missing from the parser, explicit conversions suggested by the type
   messages, `#[deprecated]` with the indicated replacement (if the attribute has one), the missing cases of a `match` (when
   T32a is done: empty arms to complete, `maybe`). Review the catalogue `docs/errors.md` and note which codes have
   a correction.
3. Outputs: the text renderer shows the correction like rustc (line with `+`/`-`); the JSON of
   `--diagnostics-format=json` includes it with the LSP positions (field `fixes`, documented and stable in the 1.x);
   `ikizamac --fix [--fix-unsafe]` applies the `safe` corrections (or all of them) and recompiles as long as something changes (a few
   rounds at most), then prints what remains; `ikizama-dev` the same.
4. `ikizama-lsp`: the code actions come from the corrections (`diagnostic.data`), no more reading of the text; `isPreferred`
   for the `safe` ones (applied with the quick fix, Ctrl+.), the `maybe` ones only proposed and never applied automatically;
   the corrections on several files (a name used in a module) as a single `WorkspaceEdit` with the edits of all the
   files. New kind of action `source.fixAll.ikizama` (declared in `codeActionKinds`): all the `safe` corrections of the
   file together, without overlaps (like the rounds of `--fix`). Session tests updated.
5. VS Code extension (everything in the 1.0, decision of the user of 29/11/2026): "fix all" in the "Source
   Action…" menu and on save with `"editor.codeActionsOnSave": { "source.fixAll.ikizama": "explicit" }` (documented in the
   `README` of the extension, not active by default); command "Ikizama: Fix all problems" in the palette, for the current
   file and for the whole workspace (`workspace/executeCommand` of the server or `ikizamac --fix`: to decide, better the
   server, which knows the open and unsaved documents).

6. **Runtime errors in JSON** (request of the user of 29/11/2026): today only the diagnostics of the compiler have
   the JSON. `ikizama` and `ikizama-dev run` with `--errors-format=json` (same name and same shape as
   `--diagnostics-format=json` where possible) give an uncaught runtime error (code, message, position,
   stack trace with the functions and the positions, the `panic` or the `error` of T42 with its fields) and the errors of reading
   and of verification of a `.ikb`; the schema in `docs/tools.md`, stable in the 1.x. From `driver.h`, which already makes the text.

**Tests.** Every correction: program before, diagnostic with the correction, program after that compiles (or with the next
expected error); the JSON format; idempotent `--fix`; the golden `.stderr` files with the lines of the corrections; in the LSP
sessions the code actions, `source.fixAll` and the `WorkspaceEdit`s on several files; e2e in VS Code (`editors/vscode/test`): a
quick fix and "fix all" applied, with the resulting text checked; runtime errors in JSON (e2e:
division by zero, `panic`, error propagated up to the top, recursion too deep, invalid `.ikb`).

**Commit.** `T66: structured fixes in the diagnostics and in VS Code, runtime errors in JSON`

---

### T67 — Semantic queries from the command line (`ikizama-dev query`)

**Goal.** Request of the user of 29/11/2026: whoever has no editor (an AI assistant that works in a shell, a
script, the CI) must be able to ask the compiler what today only the language server knows: the type of an expression,
where a name is defined, who uses it, the members of a type, the signature of a function. Everything is already in the `SemanticModel` of
T50; an interface is missing.

**Steps.**
1. Subcommand `ikizama-dev query <question> <file>[:line:column] [--json]` (lines and columns 1-based like the
   diagnostics, in characters): `type`, `definition`, `references`, `symbols` (the symbols of the file, like
   `documentSymbols`), `members`, `signature`, `visible` (the names visible at a point); a qualified name in place of the
   position (`ikizama-dev query definition main.iki geo::Point.length`), form to decide.
2. The program is compiled with its modules and the libraries (`--library-path` like `ikizamac`), also with errors (tolerant
   mode of T50): the answer says whether the file has errors.
3. Short text output (`main.iki:12:5: real`) and JSON with a schema documented in `docs/tools.md`, stable in the 1.x
   (it is an interface for other programs). The answers reuse the functions of the language server where possible, so LSP
   and CLI give the same result.
4. **Structure of a module** (request of the user of 29/11/2026): `ikizama-dev query outline <file.iki | lib.ikl |
   module of the standard library>` prints the exported declarations (or all of them, with `--all`) with the signatures, the types of the
   fields, the values of the enums, the attributes (`#[deprecated]`) and the documentation, without the bodies: the API of a library
   in a few lines, written in valid Ikizama syntax (like a header file); for a `.ikl` from the table of the
   exports, for the natives from the `NativeRegistry`. T68 needs it too for the signatures of the library.
5. To evaluate: `query` on several positions in one call (a file of requests) in order not to recompile.

**Tests.** e2e for every question on `tests/lsp/workspace` (the same answers as the LSP sessions), code with errors,
modules, compiled libraries, positions outside of the file, JSON.

**Commit.** `T67: semantic queries and module outlines from the command line`

---

### T68 — Compact reference of the language for the AI assistants

**Goal.** Request of the user of 29/11/2026: an AI assistant has never seen Ikizama during its training,
so it must learn it from what enters its context. A **short and complete** reference is needed (syntax, types,
errors, classes, modules, standard library by signatures, tools) to load at the start of a session, with the
differences from the similar languages (Rust, TypeScript, Swift) where a model would go wrong by habit: no implicit
`print`, `?` is the propagation and not the ternary, `if` as a value, `real` and not `float`, etc.

**Steps.**
1. `docs/ai-reference.md` (name to decide; also as `llms.txt` at the root or in the package) of a few pages: every
   construct with a minimal example, table of the keywords, rules that surprise, the signatures of the library in compact
   form, how to compile, run, test (`#[test]` of T44f), format (T52), correct (`--fix` of T66) and
   query (T67); the most common error codes with the pointer to `--explain`.
2. The examples of the reference are run by the tests (like the examples of the documentation of T59), so the file does not
   age; a check that every keyword of `Scanner::isKeyword()` and every module of the library appears in it.
3. Practical check: some trial tasks (write a program, correct one with errors) done by a model
   with only this file in the context; note the recurring errors and correct the file or, if needed, the language
   (messages, helps, corrections of T66). The repeatable and measured version of this check is T88.
4. The file is mentioned by `README` and by `ikizama-dev --help`; generated in part (the signatures of the library from the
   `NativeRegistry`?), to decide.

**Tests.** The examples compile and run with the written result; the completeness check; CTest.

**Commit.** `T68: compact language reference for AI assistants`

---

### T69 — Permissions of the scripts

**Goal.** Request of the user of 29/11/2026: run without risks a program written by others (an AI
assistant, a plugin, a downloaded script). Today the sandbox is by whole modules and decided by the host (T45: `io` included or not); from
the command line a program can do everything the library allows. Like the permissions of Deno: a program accesses
the disk, the environment, the network (T44c) and the processes (T44i) only if it is granted.

**To decide with the user at the start.** The default of `ikizama`/`ikizama-dev run`: everything allowed with `--sandbox` to
restrict (convenient for the scripts), or nothing allowed without `--allow-*` (safe, like Deno); the console (stdout,
stderr, stdin) always allowed or not.

**Steps.**
1. `Permissions` in `common` (or `vm`): reading and writing by folders (normalized paths, the symbolic links
   resolved before the check), environment variables (all or by name), network (by host, for T44c), processes (for T44i),
   arguments; a native function declares the permission it uses (`NativeFunction`) or checks it with
   `NativeContext::require(...)` when it depends on the arguments (the path of a file).
2. A missing permission is an `error` **value** of T42 with a documented code (`docs/errors.md`) and the permission to
   grant in the message (`--allow-read=/tmp/data`), not a crash; no partial access.
3. Command line: `--allow-read[=<folders>]`, `--allow-write[=...]`, `--allow-env[=<names>]`, `--allow-net[=...]`,
   `--allow-run`, `--allow-all`; embedding (T45): `Vm::setPermissions()`, the defaults of the host stay its own.
4. The compiler does not change: the permissions belong to the run time (a `.ikb` is the same with different permissions). To evaluate
   a list of the permissions used by a program, derived from the natives it calls (`ikizama-dev query permissions`?),
   to ask for them before running.
5. Documentation (`docs/tools.md`, `docs/embedding.md`, `docs/stdlib.md`: the permission of every function).

**Tests.** Every permission granted, denied, restricted to a folder; `..` and symbolic links that leave the
folder; messages; embedding; e2e of the command line.

**Commit.** `T69: script permissions`

---

### T70 — Runnable examples in the documentation comments

**Goal.** Request of the user of 29/11/2026: the examples are what the reader learns most from, person or
model; in the documentation comments (T50, `Parser::documentation()`) they must be code that compiles and does what it
says, like the doctests of Rust.

**Steps.**
1. Form of an example in the comment of a declaration (to decide: a block between ```` ``` ```` or lines that start
   with `>`), with the expected result (`// => 42` or the printed output), in the style of the expectations of `tests/programs`.
2. `ikizama-dev test` (T44f) extracts the examples of a file and of its modules, compiles each one as a program that
   imports the documented module, runs it and compares; the errors point at the line of the comment.
3. The hover of the language server and `query outline` (T67) show the examples as highlighted code; the reference of
   T68 and the examples of the standard library (`docs/stdlib.md`) use the same mechanism where possible.
4. Documentation in `docs/tools.md` and in the grammar of the comments.

**Tests.** Examples correct, wrong, that do not compile, with output; modules; positions of the errors; hover.

**Commit.** `T70: runnable examples in documentation comments`

---

### T71 — Deterministic mode

**Goal.** Request of the user of 29/11/2026: an error found by an AI assistant (or in the CI) is reproduced
identically, a test does not depend on the time or on the machine.

**Steps.**
1. `--deterministic` of `ikizama`/`ikizama-dev run`/`ikizama-dev test` (and embedding, T45): `time::now()` starts from a
   given instant (`--now=2026-01-01T00:00:00Z`, fixed default) and `time::clock()` advances with the steps of the VM, not with
   the clock; the environment empty except the names passed (it adds to T69); the lists of files sorted; the
   `math::Random` generators already have a seed, but a seed taken from `time::now()` becomes fixed.
2. Census of the other sources of non-determinism: order of the maps (already of insertion? verify), hash of the
   strings, moment of the GC (finalizers of the files of T44b), differences between platforms of the functions of `math`
   (documented in `docs/stdlib.md`); those that remain are written in the documentation.
3. To evaluate: record the inputs (stdin, files read) of an execution to run it again identically.

**Tests.** The same program twice with the same output (time, environment, files); e2e; embedding.

**Commit.** `T71: deterministic mode`

---

### T72 — JSON schema from the types and functions of the host as tools (after the 1.0)

**Goal.** Request of the user of 29/11/2026, **after the 1.0**: Ikizama as a language of the AI agents. From a
type (`#[derive(json)]` of T44d) its JSON schema is generated, so the structured output of a model is validated and
becomes a typed value in one step; the functions of a script or of the host are described as "tools" (name,
documentation, schema of the parameters from the signature) for the API of a model.

**Steps.** `json::schema<T>()` (classes, enums, unions, lists, maps, optionals; names and documentation of the fields), validated
reading `json::decode<T>(text) : T | error` with the errors by path (`$.items[2].name`), description of a
function as a tool (`json::toolOf(f)`?, form to decide), embedding (the schema from the host). No network call
in this task: it is the base for a module that talks to a model (T44c).

**Tests.** Schema of every type, validation and errors, round trip, embedding.

**Commit.** `T72: JSON schema from types`

---

### T73 — Verifier of the types on the stack of the bytecode (after the 1.0)

**Goal.** Separated from T39 on 05/12/2026 (decision of the user): the verifier (T19) today checks only the
heights of the stack; here it also checks the **types** of the values (abstract interpretation of the types on stack, slots,
upvalues, results of the calls and containers), so the VM can remove the checks that remain for the corrupted files
(`isTrue` of the conditions, `instanceWithField`, the operands of strings and containers) on the verified bytecode.

**Why after the 1.0.** The gain is small compared with the work (a second type checking, on the bytecode): after
T39 the checks that remain are well predicted comparisons, and the numeric opcodes are already safe without it (T39, step 1).
It is really needed only if a profile shows those checks, or to accept bytecode from untrusted sources with stronger
guarantees.

**Steps.**
1. The expected type of every slot and upvalue of a function in the `.ikb` (today it is not there): format, compiler, reader.
2. The abstract interpretation in the verifier, with the union of the types where the paths meet (like the heights).
3. The instructions of the VM without the type checks for the verified bytecode.

**Tests.** Verifier with wrong types for every instruction, fuzz of T19, benchmarks before/after.

**Commit.** `T73: type verification of the bytecode`

---

### T74 — Ahead-of-time compilation (AOT) to C (after the 1.0)

**Goal.** Added on 05/12/2026 (decision of the user, after a comparison with other interpreters: Ikizama on a par with
Python 3.14, PHP 8.5 2–4 times faster). An Ikizama program translated into C and compiled by the compiler of the system
(GCC, Clang, MSVC): `ikizamac --native` gives an executable or a shared library that the host loads. For a language with
static types it is the natural way to the performance of native code, without generating code at run time: it works also where the
JIT is forbidden (iOS, consoles) and adds no dependencies. **It stands beside the VM, it does not replace it**: the interpreter stays for the
plugins (native code from third parties is a risk, and it would have to be compiled for every platform), the REPL, the language server, the
debugger with edit and continue (T53, T53b) and the permissions of the scripts (T69).

**Decisions to take at the start (with the user).**
- **The input**: the typed bytecode of T39 (a first version instruction by instruction is simple and already removes the
  cost of the dispatch) or the annotated AST (structured control flow, cleaner C; it is the input chosen for a
  future WebAssembly backend, which would reuse the same representation of closures, generators and errors).
- **The errors**: return codes or `setjmp`/`longjmp` for `try`/`catch`/`finally`, `?` and the runtime errors.
- **The roots of the GC**: a "shadow stack" of the values that contain objects, or the values in the stack of the VM.

**Steps (indicative).**
1. The shared runtime: the generated code calls the functions of the VM for strings, containers, objects, GC and
   standard library (an internal API stable for the generated code); the `int`/`real` arithmetic written in C with the
   same checks of overflow and division by zero.
2. The translation: functions, variables, loops, direct calls, closures (structs with the captured variables), classes and
   virtual methods, `match`, the generators as state machines (`switch`), the errors with the codes of `docs/errors.md`
   and the stack traces with the lines of the source (`#line` directives).
3. The limits of the embedding (T45): steps and `interrupt()` checked on the backward jumps and in the calls, memory
   limit; the deterministic mode (T71).
4. The AOT must translate the **whole** language (unlike a JIT it cannot leave a function to the interpreter):
   as long as something is missing, the program is refused with a clear error.
5. `ikizamac --native`, the integration with CMake for the hosts, the documentation (`docs/tools.md`, `docs/embedding.md`).

**Tests.** Every program of `tests/programs` in AOT mode too (like the variants `_gcstress` and `_roundtrip`: same
output, same errors, same traces), with GC stress and sanitizers; the benchmarks compared with the VM, Python and PHP. Estimate
of the gain (to measure): 10–50 times the VM on the computing code, little on the code dominated by the runtime (strings,
allocations, GC).

**Commit.** `T74: ahead-of-time compilation to C`

---

### T75 — JIT: evaluation and possible baseline JIT (after the 1.0)

**Goal.** Added on 05/12/2026 (decision of the user). After T74, decide whether a JIT is still needed: the AOT already covers
the performance of the distributed code; a JIT would serve the code loaded at run time (scripts of the embedding, plugins) where
the AOT is not used. First the evaluation (measures with T74 at hand, platforms that forbid the JIT, cost of
maintenance), then, if the user decides so, a **baseline JIT** only for the hot and simple functions, with the interpreter as the
fallback for the others.

**Notes for the evaluation.**
- Kinds: a "template" JIT (every instruction a fixed piece of machine code, like Sparkplug of V8) removes the dispatch
  (about 1.5–2 times); a method JIT with the static types (variables in the registers, direct calls) reaches 3–10 times on the
  numeric loops; an optimizing JIT (inlining, like LuaJIT or TurboFan) is out of scale. The static types of Ikizama
  remove the speculation on the types and the deoptimization, the hardest part of the JITs of the dynamic languages.
- Costs: two architectures (x86-64, arm64) on three systems; W^X and `MAP_JIT` on macOS (only in `platform.h`); the roots of the
  GC in the registers; errors, stack traces, `try`, generators, step limits, debugger and edit and continue (T53, T53b)
  to handle or to leave to the interpreter; a backend (asmjit, MIR, ...) would be a new dependency to approve.

**Tests.** Every program of `tests/programs` also with the JIT forced on every function that it can compile; benchmarks.

**Commit.** `T75: just-in-time compilation` (or, if the evaluation says no, the decision noted here).

---

### T76a — Register VM: measured prototype and decisions (after the 1.0)

**Goal.** Added on 05/12/2026 (request of the user, after the comparison with Lua 5.4 and LuaJIT: see the notes).
Understand with measures how much it is worth to move from a stack VM to a **register VM** like that of Lua 5.4, and take the
decisions of T76 before converting everything. The reason: in a stack VM every value goes through the top of the stack, so
`total = total + i` in a `for` on `range` costs five instructions (`LocalVariable`, `LocalVariable`, `BinaryInt`,
`LocalVariableStore`, `ForRange`) where Lua executes two (`ADD R0 R0 R4`, `FORLOOP`); the fixed cost of every instruction
(reading the opcode, jumping to the handler, reading and writing the stack in memory) is today most of the time of the loops.
In the literature (Shi, Gregg, Beatty, Ertl, "Virtual Machine Showdown: Stack Versus Registers", 2005) the conversion executes
about 47% fewer instructions with a bytecode 25% larger, and saves about 30% of the time.

**The idea that makes a gradual change possible.** The "registers" of Lua are already our slots: the local variables at
fixed indexes from the base of the frame, and the temporary values above them, at the current height of the stack (which the
compiler knows, and the verifier recomputes). A three-address instruction `AddInt dst, a, b` that reads and writes
slots therefore lives together with the stack instructions of today: the compiler can convert one construct at a time, with all the
tests green at every step, instead of rewriting compiler and VM in one go.

**Steps.**
1. The compiler of the expressions with a **destination** (like `expdesc` of Lua): the result of an expression can
   stay "a constant k", "the variable in the slot l", "a value already in the temporary slot t" or "a jump to
   complete" (the conditions), and only when needed it becomes a value in a slot; a temporary takes the slot
   of the current height, so the stack instructions that remain find it where they expect it.
2. The first register instructions, only for what the computing benchmarks need: `Move`, `LoadConstant`, typed
   arithmetic with slot or constant operands, comparison and jump on two slots (or slot and constant), `ForRange` on its slot,
   `Return` of a slot; calls still on the stack.
3. Measure (cycles, as for T39) on `loop`, `loop_range`, `arith_int`, `arith_real` against the stack VM, and on the generated
   code: number of executed instructions and size of the bytecode.
4. **Decisions to take with the user** on the basis of the measures:
   - **Go on or not** with T76 (or stop at the register instructions of the loops, that is an extended form of the
     fusions of T39).
   - **The encoding of the instructions**: fixed 32-bit words like Lua (opcode and three 8-bit operands, or two of 8 and 16;
     decoding with shifts, aligned reads, but at most 255 registers per function and a "wide" instruction or an
     error beyond) or the byte encoding of today with 16-bit operands (no practical limit, longer instructions
     and unaligned reads). Today the slots are 4-byte operands without limits: a new limit must be decided and
     documented (`docs/errors.md`, an error of the compiler and not a crash).
   - **The order with respect to T73, T74 and T75**: a verifier of the types per slot (T73) is simpler on registers than on
     a stack that changes height; the translation to C (T74) from a register bytecode gives natural C variables; a template
     JIT (T75) on a register bytecode generates less code. Proposal: T76 before these three.

**Out.** The 8-byte values (NaN-boxing, like LuaJIT): they would remove half of the memory traffic, but the `int`s of
Ikizama are 64-bit (with NaN-boxing they would become objects on the heap or lose bits) and the values carry a type
at run time (T32b); possibly a separate task, after T76.

**Tests.** Those of today stay green at every step (programs, `.ikb` round trip, GC stress, sanitizers); tests of the new
instructions in the verifier and in the VM as for T39; the bytecode of a loop checked in the tests of the compiler.

**Commit.** `T76a: register instructions prototype`

---

### T76 — Register VM: complete conversion (after the 1.0)

**Goal.** If T76a says to go on: the whole compiler and the VM on registers, the stack instructions removed. The VM
no longer moves the values to the top of the stack to operate: the operands are slots of the frame or constants.

**Steps** (one construct at a time, on the basis of T76a, every step with the tests green).
1. Expressions: all the operations (also the generic `Binary`/`Unary`, `Concat`, `Format`, `TypeTest`, `Tuple`, `Variant`),
   the constants as operands (`k`), the fields (`GetField dst, obj, index`, `SetField`), the indexes and the methods of the
   containers, the upvalues (`GetUpvalue dst, n`, `SetUpvalue`), the closures.
2. Calls: the arguments in consecutive slots at the top of the frame, the called function finds them as its first registers
   (the same layout as today: the slot of the function and then the arguments), the result in the slot of the function;
   natives, virtual methods, `super`, default values (T63), operators of the classes (T34d), functions of the host.
3. Control flow: conditions as jumps (`if`, `while`, `&&`/`||`, `??` and `?.` of T57, `match` of T32a, `is` that
   narrows the type), `break`/`continue`, `try`/`catch`/`finally` (the handlers record the highest live slot instead
   of the height of the stack), `?` (T42), the generators (T43: the saved frame is the window of the registers).
4. What becomes superfluous: the fused instructions of T39 (`LocalVariableStore`, `IncrementLocal`, the `JumpIfNot...` on
   two values on top), `Pop`/`StackPop` where nobody pushes values any more, the register `sp` of the loop where it is not needed.
5. Verifier (T19): no longer the heights of the stack but every slot operand inside the size of the frame declared
   by the function (today `maxStackHeight()`), the destinations written before being read where it can be checked;
   disassembler; debug information (T53: the variables are already slots, but the temporaries and the lines change) and edit
   and continue (T53b).
6. `.ikb`/`.ikl` format: new **major** version (instructions changed), `docs/bytecode-format.md` rewritten in the part
   of the instructions, reference files regenerated, the table "adding an opcode" of `CLAUDE.md` updated.

**Tests.** All the existing ones (programs, `.ikb` round trip, GC stress, sanitizers, fuzz of the verifier and of the
compiler, embedding, debugger); the benchmarks of T38a before and after, with the comparison with Lua 5.4 and Python. Goal to
verify with the measures: the loops and the calls at the level of Lua 5.4 (today `loop_range` 1.9 times, `calls` 1.2 times).

**Commit.** `T76: register-based virtual machine` (several commits `T76:` per construct).

---

### T77 — Projects: project file in Ikizama, libraries and executables, `ikizama-build`

Request of the user of 06/12/2026: a manager of the Ikizama projects ("the CMake of Ikizama") that declares the libraries and
the executables of a project, derives the compilation order from them and creates the packages to distribute, with the idea of
writing the project file **in Ikizama itself**. Today a project with a library is compiled by hand, one command per
file in the right order (`examples/library/README.md`), and the tools find the libraries only next to the program or
with `--lib-path`. Divided into three tasks: this one (the project and the compilation), T77b (dependencies and packages), T77c (the
tools of the editor).

**Goal.** A file `project.iki` (name to decide) at the root of the project describes its targets; the command
`ikizama-build` compiles them in the order of the dependencies, only when something has changed, and runs or tests them.

**The project file in Ikizama: declarative, not a build script.** The model is Starlark of Bazel and
`build.zig`, not `make`: the file **declares** (targets, sources, dependencies, options) and the tool, written in C++,
**executes** (order, cache, parallelism). Why Ikizama and not TOML or JSON:
- the static types check the project file with the diagnostics of the compiler (a `version: 1` where a
  string is needed is an error with its position, a misspelled target a "did you mean");
- the editor understands it for free: completion, hover and signatures on the module `build`, because it is Ikizama code (T77c);
- it can compute (a list of examples derived from the files, a variant per platform, a function that creates ten
  similar targets) without a second template language;
- no new parser (TOML would want a dependency or a parser to write; JSON has no comments and is uncomfortable by hand).

The risks, with their remedies:
- **a project file that does everything** (writes files, reads the environment, depends on the time) makes the build not
  repeatable and slow to read for the tools. Remedy: it is evaluated with a `NativeRegistry` of its own, which contains
  only the module `build` (plus `math` and `strings`): no `io`, files, environment, processes nor network. It is the sandbox that the
  natives already give (T27, T45), without waiting for T69; the evaluation has a limit of steps and of memory (T45) and its
  result depends only on the file and on the list of the files of the project;
- **the external tools** (CI, the extension) cannot run Ikizama. Remedy: `ikizama-build describe --json`
  writes the evaluated project (targets, files, dependencies, outputs) as data;
- **the format of the file becomes a promise of compatibility**: the module `build` follows the rules of the standard
  library in the 1.x (free additions, `#[deprecated]` before removing).

A first idea of the form (to refine in the task; the named arguments are of T63):

```
import build;

const geometry = build::library(
    name: "geometry",
    version: "1.0.0",
    sources: build::files("geometry/**/*.iki"),
);

const shapes = build::executable(
    name: "shapes",
    main: "main.iki",
    libraries: [geometry],
);

build::project(name: "shapes", version: "0.1.0", targets: [geometry, shapes]);
```

`build::library`, `build::executable` and `build::test` create instances of classes of the host (T34a); `build::files` lists
the files with a pattern (only inside the folder of the project, in a stable order); `build::project` registers the project
(once: two calls are an error). `import build;` in a normal program stays E0214: the module exists only
in the evaluation of the project file.

**Steps.**
1. The module `build` (classes of the host, functions) and the evaluation of the file with the embedding API (T45) and a registry
   of the natives of its own; errors of the project file with the diagnostics of the compiler; `docs/projects.md` (English, D8).
2. The graph of the targets: libraries that use libraries, executables and tests that use them; cycles and errors (a target without
   sources, two targets with the same name, a library that imports a name that is neither a target nor a library
   found) with new codes in `docs/errors.md`; the topological order.
3. `ikizama-build` (new executable in `src/apps/`, D5; name to decide, as an alternative a subcommand of
   `ikizama-dev`): `build [target...]`, `run [target] -- arguments` (the arguments of the program with T44b), `test` (the
   `#[test]`s of T44f), `clean`, `describe --json`; it finds `project.iki` by going up from the current folder. The outputs in
   `build/` (to decide): `build/lib/<name>.ikl`, `build/bin/<name>.ikb`; the folder of the libraries is passed to the
   compiler and to the VM like a `--lib-path`.
4. Incremental compilation: a target is recompiled only if the fingerprint of its inputs changes (the content of the
   sources, the interfaces of the libraries it imports, the version of the compiler, the options); a change inside
   a library that does not touch its interface does not recompile who uses it (the fingerprint of the interface of the
   `.ikl` is needed). The fingerprints in a file of the output folder.
5. Parallel compilation of the independent targets (the compiler has no global state; the pool of the objects is per
   thread, T45); output ordered by target.
6. Example: `examples/library` becomes a project (the manual way of the README stays too).
7. `ikizama-build init` (added on 08/12/2026, for the AI assistants): it creates the project file, a `main.iki`, a test and
   an `AGENTS.md` (with a `CLAUDE.md` that includes it, names to check again when executing) that says in a few lines how to
   compile, run, test, format and correct the project and points to the reference of T68 and to the MCP server of
   T87 (when they are there).

**Tests.** Test projects in `tests/projects/` (one per case, with the expected results like the e2e tests): a library
and an executable, a chain of libraries, a cycle, a type error in the project file, a project file that
tries to import `io` (refused), the incremental recompilation (a touched source recompiles only the right targets;
a changed body without changing the interface does not recompile who uses it), `describe --json`, the parallel
compilation (same output as the sequential one).

**To decide with the user when executing**: the name of the file (`project.iki`, `ikizama.iki`, ...) and of the tool
(`ikizama-build`, a name of its own like `cargo`, a subcommand); the output folder. It enters the 1.0, after T44f
(decision of the user of 06/12/2026): the module `build` is therefore part of the promises of the 1.0 (section "Version
1.0").

**Commit.** `T77: Ikizama projects: project file, targets and ikizama-build`

---

### T77b — Projects: dependencies between projects, lock file, packages to distribute

**Goal.** A project uses the libraries of other projects and produces packages to distribute.

**Steps.**
1. **Dependencies**: `build::path("../geometry")` (a project on the same machine) and `build::git(url, tag: ...)` (a
   repository; it uses the installed `git` command: **a new external tool, to ask the user**); the libraries
   exported by the project depended on are compiled like the targets of the project (T77). Semantic versions
   (`version: ">=1.2, <2"`), a single version of a library per project (the simplest choice; the conflict is an
   error that says who asks for what).
2. **Lock file** (`project.lock`): the exact commit and the fingerprint of every dependency, written by `ikizama-build`,
   versioned with the project; `ikizama-build update` updates it. The downloaded dependencies in a cache of the user,
   shared between the projects.
3. **Packages of a library**: since the `.ikl` format is not stable in the 1.x (decision of 28/11/2026, section
   "Version 1.0"), the package of a library contains the **sources** and the project file and is compiled by who
   uses it; an already compiled `.ikl` is added only for the same version of the VM (to review if the format becomes
   stable).
4. **Packages of an executable**: `ikizama-build package` creates an archive per platform with the program, its
   libraries and the VM; to evaluate a **single executable** (the VM `ikizama` with the `.ikb` and the `.ikl`s attached at the end,
   like `deno compile`: one file to copy and launch). Format of the archive (zip or tar.gz written by us, without
   dependencies) to decide.
5. A **central registry of the packages** (like crates.io) stays out: it requires a service and a decision
   of the user.

**Tests.** A project with a dependency by path and one by git (a test repository created by the test); the lock
respected and updated; a conflict of versions; the package of a library used by another project; the
package of an executable launched on a clean machine (CI job on the three platforms, D7).

**Commit.** `T77b: project dependencies, lock file and packages`

---

### T77c — Projects in the tools: language server, debugger, VS Code

**Goal.** The editor and the debugger know the project, instead of looking for the libraries next to the file (the rule
of today, of 06/12/2026).

**Steps.**
1. **Language server**: it finds the `project.iki` by going up from the file; the files of a library of the project use the other
   libraries of the project **from the sources** (go to definition in the source of the library, not in the `.ikl`; a
   change is seen right away, without recompiling); the project file itself is analyzed with the module `build`
   (completion, hover, errors).
2. **Debugger**: `launch.json` with `"target": "shapes"` instead of `"program"`; the build of the target before the launch;
   the breakpoints in the sources of the libraries of the project.
3. **VS Code**: a task provider (build, run and test of every target), F5 on the executable target of the project, the
   project in the status bar; the settings `ikizama.libraryPaths` stay for the files outside of a project.

**Tests.** Sessions of the language server and of the debugger on a test project (`tests/lsp`, `tests/dap`); an
end-to-end test in VS Code (build task, F5 on a target, breakpoint in a library of the project).

**Commit.** `T77c: projects in the language server, the debugger and VS Code`

---

### T78a — Classes of the host: properties, hierarchy, enums and attributes of the native modules

**Goal.** The classes of the host of T34a have methods, static functions, constants and a constructor: enough for
`stage::Actor`, not for a tree of items. The GUI (U10, U18, U32; analysis of 07/12/2026, section "Version 0.1") wants
`rect.width = 100`, a `ui::Rectangle` that is a `ui::Item` (`children : list<ui::Item>`), `ui::Align::Center` and
`#[ui::preview(...)]`, without the compiler knowing the module `ui`.

**Steps.**
1. **Properties**: `NativeClass::property(name, type, getter, setter)` (without a setter: read-only, assigning to it is a
   new compile error in the catalogue). They are read and written like the fields: `r.width`, `r.width = 100`,
   `r.width += 10`, `r?.width` (T57), in the patterns by name of `match` if it makes sense (decide). A new
   `MemberAccess::Kind`; in the VM a call of the getter or of the setter (new instruction or existing `Method`: decide by measuring
   that an access costs as much as a native method call). Semantic model (completion after `r.`, hover with the
   type and the documentation).
2. **Hierarchy**: `NativeClass::base(other)` (single inheritance, also between modules of the same registry): subtype
   in the assignments and in the parameters (`list<ui::Item>` with `ui::Rectangle` elements), methods and properties inherited,
   redefined by the host (the dispatch goes to the class with which `makeInstance` created the instance); `is`, the narrowing
   (T32), `match` with the coverage of the subclasses (T32c), the tags in the unions (T32b); abstract classes of the host (without a
   constructor, as today).
3. **Enums of the native modules**: `NativeModule::addEnum(name, values)` (T31), used like those of the scripts (exhaustive
   `match`, name at run time with their `EnumDescriptor`); with associated data (T64) if it costs little, otherwise
   note it.
4. **Attributes of a module**: a native module declares its attributes (`NativeModule::attribute(name, arguments,
   where they can be put)`), written qualified (`#[ui::preview(width: 300)]`) where the module is imported,
   checked like those of the catalogue of T34b (`checkAttributes()`, E0242–E0245) and kept in the semantic model and
   in the `.ikl`, where the tools of the host read them.
5. **Embedding**: `Library` with properties and bases typed in C++ (`.property("width", getter, setter)`), updated
   `docs/embedding.md` and `examples/embedding`.
6. `.ikb`/`.ikl` format (minor version: the classes of the host by name, with their bases and properties, checked by the
   reader like the natives of T27), verifier, linker (T28: a `.ikl` that uses a class of the host with a base),
   `docs/grammar.md` (no new syntax), error catalogue.

**Tests.** Properties read, written, read-only, compound, in optional chains; subtypes, overrides of the host, `is`,
`match` with the coverage, unions; native enums in `match` and printed; attributes of a module (right, unknown,
wrong arguments); `.ikb` round trip; semantic model; GC in stress mode; embedding.

**Commit.** `T78a: host class properties, hierarchy, enums and attributes`

---

### T78b — Generic classes of the host

**Goal.** `ui::Property<T>` (U14), `ui::ListModel<T>` (U23) and the signals: classes of the host with type parameters,
like the generic classes of the scripts (T35) and the generic natives (T33b).

**Steps.**
1. `NativeClass` with type parameters (with their constraints, T33, T34d): methods, properties and constructors that use them
   (`get() : 'T`, `set(value : 'T)`, `at(index : int) : 'T`); type inferred from the constructor (`ui::Property(0)` is a
   `ui::Property<int>`) or written; erased as in T33/T35: the native code receives values.
2. Tags at run time like T35b (`ui::Property<int> | ui::Property<string>` told apart), generic bases between classes of the host
   (`ui::ListModel<T> : ui::Model`, with the arguments of the bases like `ClassDescriptor::ancestorTypes()`).
3. Type parameters that are functions or tuples (`connect(handler : ('T) -> none)`, `Signal<(int, string)>`): it must be possible to write
   a signal with several arguments without variadic generics, which Ikizama does not have. The form of the signals is chosen by U14;
   this task makes it possible and tries it with a test class.
4. Semantic model (hover with the types substituted, completion), `.ikb`, embedding (`Library`), documentation.

**Tests.** Instances of different types, inference, violated constraints (errors), unions and `match`, generic bases, function
and tuple parameters, `.ikb` round trip, GC.

**Commit.** `T78b: generic host classes`

---

### T78c — Classes of the scripts that extend a class of the host

**Goal.** Today a class of the host cannot be a base (T34a). The GUI needs it everywhere: an `.ikui`
component is a class that extends `ui::Item` (U18), the controls are written in Ikizama on top of the items (U21), an item
written in C++ is extended in the scripts (U30).

**Steps.**
1. `class Counter : ui::Item { ... }` (also a generic base: `class Rows : ui::ListModel<Row>`): the instance has the data
   of the host, created by the constructor of the host called by `super.init(...)` (mandatory when the constructor
   of the host has parameters, as in T34), and the fields of the script; in the VM a single object (like `Instance::create()`, or a
   `HostInstance` with the fields after it: decide), the finalizer of the host at the collection.
2. **Overridable methods**: the host declares which methods a script can override (`NativeClass::overridable(...)`);
   the script redefines them with `override` (T34); when the C++ calls the method on an instance (`NativeContext` and the embedding
   API: call of a method by name on an instance) it runs the one of the script; `super.m()` the one of the host.
   The properties of the host are not overridden (decide whether abstract properties are needed).
3. The host sees an instance of a subclass as an instance of its class (its data from `hostData()`), with the
   real type for the messages; `is` and `match` work as for the classes of the scripts.
4. Contracts (`#[derive]`, `#[implements]`, T34c) on a subclass; T53b refuses as a "rude edit" a change of the
   base; linker and `.ikl` (a subclass exported by a compiled library); semantic model; `docs/embedding.md`.

**Tests.** Subclasses with fields and methods, `super.init` missing or wrong, overrides called by the C++, `super.m()`,
subclasses of subclasses, generic bases, GC (stress), finalizers, `.ikb` and `.ikl` round trip, embedding.

**Commit.** `T78c: script classes extending host classes`

---

### T79 — Traced and weak references of the host

**Goal.** The host keeps a value of the script only by pinning it (T45: strong root as long as the `Value` exists). A tree
of items that holds the closures of the handlers, which capture the items, is a cycle that the GC never collects (U10 left
"to decide" the weakness of the references). The host must be able to tell the GC what it holds, and to keep weak references.

**Steps.**
1. **Traced references**: the data of a class of the host list the values of the scripts that they hold (a visiting
   function declared by the class, called by the marking); a value held by an instance of the host is alive as long as
   the instance is, so a host ↔ script cycle is collected. API in `native.h` and `embed.h` (a traced handle distinct from the
   pinned `Value`).
2. **Weak references** from the host (a handle that empties when the GC collects the object). If the
   scripts need it too (observers, caches) a type `weak<T>`: it is syntax, so to decide with the user here, before the 0.1.
3. Order of the finalizers in the cycles and objects "resurrected" by a finalizer: rules written in `docs/embedding.md`.
4. Designed for T47: the host writes a traced reference only through the handle, which will contain the barrier of the incremental
   GC; so T47 does not change the API.
5. The references belong to the thread of the VM (DU5 of the GUI: the VM on a thread of its own): a check in Debug.

**Tests.** Host ↔ closure cycles collected (stress mode), weak ones emptied, finalizers, resurrection, several VMs, ASan.

**Commit.** `T79: traced and weak host references`

---

### T80 — Modules of the host in the tools

**Goal.** `ikizamac`, `ikizama-dev`, `ikizama-lsp` and `ikizama-dap` know only the standard library
(`standardLibrary()`): a program with `import ui;` (or with a module of another application) is not compiled to `.ikb`, in the editor it is
full of errors and it cannot be put in the debugger. The GUI needs it (U11, U19, U32).

**Steps.**
1. **Declarations of the modules of the host**: a file with the signatures of a registry (functions, classes with properties, bases,
   generics, overridable methods, enums, constants, attributes, documentation; format to decide: a `.ikl` without code
   or JSON), written by the embedding API (`NativeRegistry` → file) and read into a registry of signatures only (calling a
   function fails with a clear error). The `.ikb` compiled this way runs in the real host, which resolves the natives by
   name and signature (T27).
2. `--natives <file>` (several files; also an environment variable or a searched folder: decide) in `ikizamac`,
   `ikizama-dev`, `ikizama-lsp`; setting of the VS Code extension; hover and completion with the documentation of the
   declarations.
3. **Debugging in another runner**: the DAP session (`src/dap`) usable by a host with its registry and its way of
   running the program (the thread is given by the host), so `ikizama-gui --dap` will be a debug adapter; the extension chooses
   the adapter (setting or `launch.json`).
4. Example: `examples/embedding` writes its declarations; an e2e compiles with `ikizamac --natives` a script that uses them
   and runs it in the example.

**Tests.** Round trip of the declarations (every kind of member), compilation and diagnostics with a declared module,
LSP session with `--natives`, DAP session in a test host, e2e.

**Commit.** `T80: host modules in the tools`

---

### T81 — Release of the 0.1

**Goal.** Close the 0.1 (section "Version 0.1"): the point from which the GUI starts.

**Steps.**
1. **Verification**: all the tasks of the schedule of the 0.1 `[x]`; CI green on Windows, Linux and macOS also with the sanitizers;
   fuzz of the compiler, of the bytecode and of the semantic model; no known internal error.
2. **Version**: a single number (`project(VERSION 0.1.0)` in CMake, `--version` of the executables,
   `ikizamaConfig.cmake`, the VS Code extension), `CHANGELOG.md` started, local tag `v0.1.0` (the user pushes it). T59
   reuses the same mechanism for the 1.0.
3. **Syntax stopped**: check again that the remaining tasks of the 1.0 do not change the syntax of the `.iki` files; note
   exceptions and decide them with the user.
4. **GUI-PLAN.md**: every U task has its T dependencies `[x]`, except U34 (T59); the table "What each task
   of the GUI needs" checked again; the open questions of the GUI that touch the language still valid.
5. **Documentation**: `README` with the status (0.1, not yet stable), guide and `docs/embedding.md` read again for the new
   parts (classes of the host, declarations of the modules).

**Commit.** `T81: release 0.1`

---

### T91 — Test campaign: edge cases and bugs

**Goal.** Request of the user of 25/12/2026: increase the existing tests to find edge cases and bugs before the
1.0. The purpose is to **find errors**, not to raise a number: the tests of today are born with each task and try what whoever wrote
it had in mind; here we look for the combinations between features and the limits that no task thought of.

**Steps.**
1. **Native recursion** (corrected on 25/12/2026, before the task: see the notes): look for what remains, that is other C++ code
   that calls itself following the data of a program (`json::stringify` and the destruction of nested values, the
   debugger, the GUI), and try it with the 1 MB stack of Windows and the 512 KB one of the threads of macOS.
2. **Census**: the coverage with the preset `linux-clang-coverage`, read file by file to find the branches never executed
   (above all errors and limits), and a table of the pairs of features (generators, `try`/`finally`, `match`, closures,
   generic classes, unions, tuples, default parameters, classes of the host...) with those without a test.
3. **Edge cases per area**, as programs in `tests/programs` (which already run also with the stress of the GC and from the `.ikb`):
   - numbers: `MIN_INT`, overflow, NaN, infinities, `-0.0`, conversions at the borders;
   - text: empty strings, graphemes, surrogates, invalid UTF-8, very long texts;
   - containers: empty, with one element, changed while they are iterated, sorted or compared, cycles;
   - code of the user called by the VM (`equals`, `compare`, `hash`, `toString`, functions passed to `sort` and `map`) that
     raises an error, changes the data, allocates, calls the same operation again;
   - exits (`return`, `break`, `?`, `yield`, `panic`) through `finally`, loops and generators;
   - standard library: every function at the borders of its parameters; unusual files, permissions, paths and dates.
4. **Properties** on random values and programs with a fixed seed, printed when they fail, without new dependencies:
   round trip (`parse(stringify(v))`, encodings, `.ikb`, formatter), laws (`a == b` implies the same `hash`, `sort`
   sorts and preserves the elements, an order is transitive), containers compared with a simple model.
5. **Comparison between executions** of the same program, generated and well typed: Debug and Release, with and without stress of the GC,
   from the source and from the `.ikb`, constant expressions (folded by the compiler) and the same ones with variables (computed by the VM),
   typed and general instructions (T39). Every difference is a bug.
6. **Fuzz**: new targets for what reads text from outside (`json::parse`, regular expressions and dates if there are any, the
   messages of LSP, DAP and MCP, `project.iki`), dictionary and seeds updated; a long session of every target, with the hours
   noted.
7. **Tools and GUI**: LSP and DAP with random changes in the middle of a word, requests out of order and cancelled; hot reload;
   for the GUI, random sequences of input with `drive` on the examples, looking for errors, binding loops and layouts that do not settle.
8. **Check of the tests themselves**: a few dozen errors introduced by hand in the code (a `<` for `<=`, a barrier of the GC
   removed); those that no test notices show where to write some.

**Rules.** Every bug found first has a test that shows it, then the correction; if the correction is large or changes the
language it becomes a task of its own. If the task is too large it is divided (T91a, T91b, ...), starting from steps 1–3. The new
tests must not lengthen the everyday suite much: the long ones have a separate CTest label, run by the CI.

**Done when.** The steps are executed on the three platforms and with the sanitizers; no known crash nor internal error stays
open; the notes report the bugs found per area, the coverage before and after and the hours of fuzz.

**Commit.** `T91: <area>: <what>` (one per area; the corrected bugs named in the message)

---

### T92 — Structure of the code: shorter files and separate responsibilities

**Goal.** Request of the user of 25/12/2026: limit the length of the files and give the code a better structure
where possible. The purpose is that the reader (a person or an assistant) finds a single thing per file and can
understand it without keeping the rest in mind. **No change of behavior**: same messages, same formats, same API.
It comes after T91 because its tests are what allows moving the code without fear.

**State on 25/12/2026** (lines; to measure again at the start, because the tasks before this one add code):

| File | Lines |
|------|-------|
| `compiler/src/expressionanalyzer.cpp` | 6718 |
| `vm/src/virtualmachine.cpp` | 6082 |
| `compiler/src/compiler.cpp` | 5883 |
| `compiler/src/compilerclasses.cpp` | 4557 |
| `compiler/src/parser.cpp` | 4097 |
| `lsp/src/server.cpp` | 3189 |
| `gui/src/items/itemview.cpp` | 3088 |
| `gui/src/items/textedit.cpp` | 2542 |
| `compiler/src/formatter.cpp` | 2369 |
| `gui/src/window/vmthread.cpp` | 2122 |

**Steps.**
1. **Census**: the longest files, classes and functions, dependencies between the headers, repeated code. For every file past the
   limit, the responsibilities it contains and the proposed division; the list goes into the notes before moving anything.
2. **Limit** (decided by the user on 30/12/2026): 1500 lines per file as the maximum, with less than 1000 as the normal
   measure; for the functions an indicative threshold, not an error. A script in `tools/`, like `blanklines.py`, checks it
   in the CI, with a list of justified exceptions that can only become shorter.
3. **Division by responsibility, not by number of lines**: first separate what is already independent into units with an
   interface of their own, then, if needed, divide the methods of a class into several `.cpp`s (as already `compilerclasses.cpp` and
   `compilermatch.cpp`). A file cut in half without a sensible boundary is not an improvement. Starting point:
   - analysis of the expressions: calls and inference, operators, access to the members, narrowing of the types;
   - compiler: statements, functions, modules and libraries; for the classes: hierarchy, contracts, operators, derived methods;
   - parser: types, expressions, declarations;
   - VM: the loop of `dispatch()` alone; containers, strings and text, classes, generators, errors, debug in other files;
   - LSP server: a file per group of requests;
   - GUI: views (rows, selection, dragging), text field (editing, input, drawing), thread of the VM (windows,
     timers, services of the system).
4. **Classes that are too large**: where a class has groups of fields used only by a part of its methods, make an object of its
   own out of them. Remove the repetitions found by the census.
5. **Tests**: the long test files divided by topic, with the same names of the tests.
6. **Documentation**: the map of the code in `CLAUDE.md` updated, and thinned out: today it has paragraphs of dozens of lines. The
   details of an area go into a document next to its code, with a pointer.

**Rules.**
- One commit per move, which compiles and passes the tests; never a move and a change of the code in the same commit.
  A bug found on the way is corrected separately, with its test.
- **Performance**: `dispatch()` and the functions it calls in the fast paths stay in the same file, or it is shown with
  `cycles:u` (T38) that moving them costs nothing; the GCC options of `virtualmachine.cpp` follow the loop. `benchmarks/` and
  `ikizama-gui-bench` before and after, with the numbers in the notes. Note the build time too.
- No abstraction added only to shorten a file, no new dependency.
- If it is too large it is divided: T92a compiler, T92b VM and common part, T92c tools, T92d GUI.

**Done when.** Every file respects the limit or is among the justified exceptions; the check is in the CI; the whole suite passes
without rewriting an expected result, on the three platforms and with the sanitizers; the benchmarks do not get worse beyond the noise.

**Commit.** `T92: <area>: <what>`

---

### T93 — Profiler of the time

**Goal.** Request of the user of 27/12/2026: see where a program spends its time, with the tree of the calls and
the times, without leaving VS Code. Today the only way is `time::measure()` put by hand, or `perf`, which shows the VM and not the script.

**Steps.**
1. **Sampling** in the VM: a thread raises a signal every millisecond (configurable interval) and the VM, at the next loop iteration
   or call, records the stack (function and line of every frame) with the elapsed time. The same check as `interrupt()` in
   `countStep()`: with the profiler off no cost, **to measure with `benchmarks/`**; on, the goal is under 5%.
2. **Natives**: a long native function does not go through that check, and its time would go to whoever follows it. It must be attributed
   to it (a sample at the exit of `callNative()` when a signal arrived during the call), as a frame with its name
   (`list.sort`, `regex::Regex.findAll`). The same for the operations of the containers and the steps of the garbage collector `(gc)`.
3. **Cases not to get wrong**: recursion (the total time counted once), generators (the time to whoever advances them), anonymous
   functions (`outer/<lambda>`), compiled libraries, programs without debug information, the maximum depth of the recorded stack.
4. **Exact counts** (`--profile-calls`): calls and time of every function, measured at every entry and exit. Slower and
   distorted for the small functions: a separate option, and the output says so.
5. **Output**: `--profile <file>` of `ikizama`, `ikizama-dev run` and `test`, `ikizama-build run`: a `.cpuprofile` (the format of Chrome, which VS
   Code opens by itself with the table and the tree; the flame chart with the extension `ms-vscode.vscode-js-profile-flame`), and on stderr a
   summary: the functions and the lines with the most self and total time. The summary in JSON too, with the schema in `docs/tools.md`.
   Written also when the program ends with an error or because of a limit of T85.
6. **Embedding**: the interface in `ikizama/` (start, stop, result as data) for an application that profiles its scripts.
7. **VS Code**: **Ikizama: Profile File** (and the executables of the projects) launches the program and opens the profile; the times next to the lines
   of the source (decorations, to switch off with a command).

**Decisions of the user (27/12/2026)**: real time, with the waits of `time::sleep` and of `io::readLine` apart; the viewer of
VS Code, without a panel of ours.

**Tests.** A program with a function that weighs much more than the others (the share with a wide margin, not the milliseconds); long
natives, recursion, generators, errors and `os::exit`; the file read as JSON and checked (ids, children, times); the benchmarks before and after;
the extension opens the profile.

**Commit.** `T93: time profiler`

---

### T94 — Profiler of the memory

**Goal.** Request of the user of 27/12/2026: a chart of the memory used and who uses it.

**Steps.**
1. **Allocations per line**: a sample of the stack every so many allocated bytes (proposal: 64 KB), on the path of `Heap::shouldStep()`, so with the
   profiler off it costs nothing. For every line and function the allocated bytes, and those still alive at the end (the sampled
   objects followed up to the sweep). Also the growth of the containers (`Heap::grew()`).
2. **Memory over time**: bytes in use, peak and steps of the garbage collector with their duration, at regular intervals.
3. **Output**: `--profile-memory <file>` (a `.heapprofile`, which VS Code opens by itself, if the format is enough) and the summary on stderr:
   the lines that allocate the most, the peak and when, the time of the garbage collector; in JSON like T93.
4. **VS Code**: the chart of the memory over time in a panel of ours (webview without new dependencies), with the steps of the garbage collector;
   live during the debugging, with a dedicated DAP event, and at the end for **Ikizama: Profile File**. A point of the chart leads to the
   functions that were allocating at that moment.
5. **Which objects**: how many and how large per type (`list<int>`, `Point`, strings) at a given moment, also with the program stopped in the
   debugger. The complete graph of who keeps what alive (heap snapshot) stays after the 1.0.

**Tests.** A program with a line that allocates almost everything; retained objects and freed objects told apart; `IKIZAMA_GC_STRESS`; the benchmarks
before and after; a DAP session with the event of the memory; the panel in VS Code.

**Commit.** `T94: memory profiler`

---

### T59 — Release of the 1.0 (published as the 0.9.0, see "Version 1.0")

**Goal.** What the 1.0 needs besides the features (section "Version 1.0"): after all the other tasks of the
list.

**Steps.**
1. **Documentation**: a complete and ordered reference of the language (today `docs/grammar.md` collects the rules task
   by task), a guide for beginners (the tour, `examples/tour.iki`, as the base), the standard library, the embedding, the
   tools; everything read again against the real behavior (the examples of the documentation run by the tests).
2. **Compatibility policy** written down (`docs/compatibility.md`): what the section "Version 1.0" promises, with the
   decision on the `.ikb` format; the list of the reserved words.
3. **Versions**: the number 1.0.0 with the mechanism of T81 (CMake, `--version` of the executables, `ikizamaConfig.cmake`,
   the VS Code extension), the `CHANGELOG.md`, the git tag.
4. **Verification**: CI green on the three platforms with the sanitizers, complete fuzz, review of the known internal errors and
   of the `TODO`s of the code.
5. **Packages** (decided by the user on 30/12/2026): the CI produces the archives of the executables per platform and the `.vsix` of the complete extension (T54); the
   publication on the Marketplace and on Open VSX only at the request of the user (their publisher account is needed).

**Commit.** `T59: release 1.0`

---

### T95 — The plans in English and the publication on the public repository

**Goal.** Asked by the user on 30/12/2026 (every file in English only; looked for on that day: the three plans are the only ones in
Italian, elsewhere there are only words of the tests): the content of this repository goes to the public repository
`git@github.com:ikizama-lang/ikizama.git`, after the work for the 1.0 is finished (T91, T92, T59) and the plans are in
English. From this day on the new entries of the plans are written in English.

**Steps.**
1. `docs/PLAN.md`, `docs/GUI-PLAN.md` and `docs/T82-ELENCO.md` (which becomes `docs/T82-LIST.md`) translated into English, nothing
   left out: the numbers of the tasks, the decisions, the dates and the links stay the same; decision D8 and the references to
   the language of the plans updated (`CLAUDE.md`).
2. What a stranger sees first read again: `README.md`, `LICENSE`, `CONTRIBUTING.md`, the addresses in the tools, in the
   packages and in the extension, the CI on the new repository; a `CONTRIBUTING.md`, which is not there today.
3. **No history** (decided by the user on 30/12/2026): the public repository starts from a first commit with the content of that
   day, made in a new repository (never a push of a branch of this one, which would carry its history); the history of git stays
   only in this private repository. Before that commit: the files looked for what must not be public (addresses, paths of the
   computer, links to the private repository) and the links to the old commits.
4. The push is done, or confirmed, by the user.

**Commit.** `T95: translate the plans into English`

---

### T96 — The `.ikb` files of a platform run on all the others

**Goal.** Asked by the user on 01/01/2027: a program compiled on Linux gives the same results on Windows, macOS and Linux ARM64. The
documentation promises it (`guide.md`, `bytecode-format.md`), but today only the four programs of `tests/programs/bytecode`
prove it: their `.ikb` is written once, and the compiler of each platform must give the same bytes. Every other program is compiled
and run on the same machine.

**Steps.**
1. A script in `tools/` (Python, no dependency) with two commands. `make`: compiles with `ikizamac` all the programs of `ikizama/tests/programs`
   that compile, runs them with `ikizama` and keeps in a folder the `.ikb` (and the `.ikl` of the libraries), the output, the errors and
   the exit code. `run`: runs the same files with the `ikizama` of another platform and compares. What depends on the system
   (paths, time, environment) is written in a list of exceptions with the reason, or runs with `--deterministic`.
2. The programs that need the natives of the tests (`components/`, `foreign/`) do not run with the plain `ikizama`: counted and
   said, not skipped in silence. Those of the GUI are replaced by the examples of `gui/examples`, compiled on Linux and run with
   `ikizama-gui --headless --dump-tree`: the same tree on every platform.
3. CI: the job of the package linux-x64 makes the folder with the tools of its archive; a job per platform (win32-x64, darwin-arm64,
   darwin-x64, linux-arm64) takes the archive of its platform and the folder, builds nothing and runs them. So what is tried is what
   the users download.
4. The opposite direction without running everything twice: each platform compiles the same programs, and its `.ikb` files must have
   the same bytes as those of Linux; a difference is a bug, or is written in `bytecode-format.md`.

**Tests.** The script fails when an output is changed by hand in the folder; the new jobs are among the required checks of `main`.

**Commit.** `T96: the bytecode of a platform runs on the others`

---

### T97 — The complete tests also on Linux ARM64 and macOS x64

**Goal.** Asked by the user on 01/01/2027: for these two platforms we publish packages, but the CI only tries them (the versions, an example,
the gallery without a screen, a project). The complete tests run on Windows x64, Linux x64 and macOS ARM64 only.

**Steps.**
1. In the matrix `build` of `ci.yml`: Linux ARM64 (`ubuntu-24.04-arm`, GCC) and macOS x64 (`macos-15-intel`), with the caches of vcpkg
   that the packages already have. One configuration each: Debug, which has the assertions, if the time allows it.
2. In the matrix `gui` the same two. The reference images are drawn by lavapipe on x64: on ARM64 measure the differences before
   deciding (the same images with their tolerance, or a tolerance of their own); on macOS the tests of the pixels are skipped, because
   the machines of the CI have no GPU device.
3. What fails is corrected, not skipped; what was found goes in the notes. The sanitizers on ARM64 only if step 1 finds errors of memory.
4. The time of the whole CI measured before and after (today about an hour; the machines with macOS are few and can wait).

**Tests.** The two platforms green, with the same number of tests as the others, or the difference explained; then among the required checks of
`main`.

**Commit.** `T97: the complete tests on Linux ARM64 and macOS x64`

---

### T60 — Widget graphics library (after the 0.1)

Request of the user of 28/11/2026, designed with the user on 30/11/2026 and 01/12/2026: a library to write
in Ikizama applications with a graphical interface (QML style, `.ikui` components, render thread, folder `gui/`), to introduce **after the 0.1** (T81; until 07/12/2026 it was after the 1.0, T59, which stays the dependency of the
GUI 1.0 only, U34). The complete plan, with the decisions (DU1–DU15), the architecture and the
tasks **U01–U36**, is in [GUI-PLAN.md](GUI-PLAN.md). This task becomes `[x]` when U34 is closed.

---

## Notes from the execution

*(add here the discoveries that change the later tasks, with the date and the task of origin)*

- 13/11/2026 (initial analysis): the MSVC Debug build of the commit `5ab693c` **fails** in
  `common` (`error C3861: 'le64toh'/'le32toh'/'htole64': identifier not found` in
  `opmapper.h` and `readwriter.cpp`). The other targets were not verified because they depend on
  `common`. T01 starts from here.
- 13/11/2026 (T01): MSVC Debug build green and 3/3 test executables green (`ctest`), also through
  the preset `windows-msvc`. Discoveries:
  - `ctest` found **no** test: `enable_testing()` was missing in the root `CMakeLists.txt`.
    Added, and `add_test` now uses the form `NAME/COMMAND` (needed with multi-config
    generators).
  - `ReadWriter`: besides the infinite loop, the reader advanced by `sizeof(mapper)` (layout in memory)
    instead of the serialized size, and `arity` was not serialized. The minimum was corrected
    (size before the code, bytes really written, `arity` as `u32` LE) to make
    `ReadWriterTest` pass; constants, lines, upvalues, header stay for **T18**.
  - GCC Release flags (`-O3 -march=native -flto`) now excluded on MSVC and `Release` added to
    `CMAKE_CONFIGURATION_TYPES`; the complete cleanup of the flags stays for T21.
  - `Toolchain.cmake` recognizes macOS (`IKIZAMA_PLATFORM_MACOS`) and the architecture `arm64`.
  - **Not verified**: GCC/Clang build on Linux and Apple Clang on macOS (no WSL/alternative
    compiler on this machine). To verify with the CI of **T22**, which should be moved earlier
    (it depends only on T01) or run on a Linux machine before T02.
- 13/11/2026 (T22, moved right after T01 on request): added `.github/workflows/ci.yml` with
  a matrix of Windows MSVC (Debug/Release, runner `windows-2022` to have VS 2022), Ubuntu GCC
  (Debug/Release), Ubuntu Clang ASan+UBSan (preset `linux-clang-asan`), macOS Apple Clang arm64
  (Debug/Release), binary cache of vcpkg and job `clang-format` (version fixed at 19.1.5).
  Status: **to verify at the first push**; T22 stays `[ ]` until it is green. Postponed parts:
  - run in GC stress mode → to add in **T11**;
  - cross `.ikb` job (compile on Linux, run on Windows/macOS) → to add in **T18**;
  - blocking `clang-format` job: all the sources reformatted (50 files out of 80 were not
    conforming) in a dedicated commit, listed in `.git-blame-ignore-revs`;
  - badge: the README is a `.txt`, only the link to the page of the CI was added.
- 13/11/2026 (first run of the CI, corrections of T01): problems visible only outside of MSVC:
  - `createConstant(unsigned long long)` was `constexpr` with an unconditional `assert(false)`:
    Clang refuses it (`-Winvalid-constexpr`). Now it is `= delete` (compile error if used).
  - macOS: `ptrdiff_t` is `long` ≠ `int64_t` (`long long`) → ambiguous conversion to
    `icu::Formattable` in `stringFormat`. Explicit casts to `ikiint64_t` in `virtualmachine.cpp`.
    Rule: pass to `stringFormat` only `int32_t`/`ikiint64_t`/`double`/strings.
  - **Uninitialized memory in the bytecode**: `OpPrintMapper::newLine` is a bit-field 1 bit
    wide; the mappers were declared without initialization, so the other 7 bits of the byte
    ended up in the chunk with random values (writer and reader). Now the mappers are zeroed with
    `memset`. In **T18** review the layout (no bit-field in the instructions, D4).
- 13/11/2026 (CI, ASan+UBSan job): UBSan reports misaligned accesses due to the packed structs
  (`Constant` and the mappers of the instructions). Decision of the user: exclude for now
  `-fsanitize=alignment` from the preset `linux-clang-asan` and correct in T11 (`Constant`) and T18
  (mappers), then enable it again. The other jobs of the CI are green.
- 13/11/2026 (CI, ASan+UBSan job): LeakSanitizer reports 3198 leaks (incomplete GC, see T11).
  Leak detection disabled (`detect_leaks=0`) in the test preset `linux-clang-asan` until
  T11, step 4. ASan (use-after-free, overflow) and UBSan (except alignment) stay active.
- 13/11/2026 (T22 closed): CI green on all the jobs (Windows MSVC, Ubuntu GCC, Ubuntu Clang
  ASan+UBSan, macOS, clang-format). The postponed parts are explicit steps of T11 (stress mode,
  `Constant` not packed, leaks) and T18 (cross `.ikb` job, decoding of the instructions without UB).
- 13/11/2026 (macOS CI after T08): the libc++ of Apple (Xcode 16.4) does not have `std::from_chars` for
  the floating point types; the runner of the tests uses a stream with `std::locale::classic()`. To keep
  in mind: the scanner (`scanner.cpp`) uses `std::stod`, which depends on the current C locale
  (`1.5` would fail with a locale that uses the comma); to make independent of the locale in T12.
- 13/11/2026 (T02): choices and discoveries.
  - `expect-error: <stage> <line>[:<column>] <message>`: the line is mandatory, the column is
    checked only if given, because today the runtime errors and some compile errors
    (without a token) have only the line. 1-based positions. Stages: `scan`, `parse`, `compile`,
    `runtime` (plus `internal` for unexpected exceptions). With T13/T16 make the column always
    available.
  - `expect-value` uses typed literals (`none`, `true`, `42`, `42.0`, `"text"`): `42` and
    `42.0` are different. Several `expect-output` lines are concatenated.
  - The runner of the files is a separate executable (`tests/programs/programtests.cpp`, CTest target
    `programstests`), not in `vmtests`.
  - The inline error tests (`VmErrorTests`) check stage, line and message. Corrected the 10 cases
    of `CodeSuiteFunctionException` that called `a(...)` (nonexistent function) instead of
    `x(...)`: now they fail because of the type/number of the arguments.
  - Messages with **0-based** positions in the text: runtime `"Error at line 0, byte 10: ..."`
    (VM) and `"variable 'test' redefined, see 0:4"` (compiler). The tests check only the stable
    part of the message; to correct in T12/T16.
  - A string not closed at the end of the line produces `"invalid character in string"` on the column of the
    newline instead of "unterminated string": to fix in T15.
  - `fun foo(a : real) : int { a; }` does not report the wrong return type (the test fails
    on the call `foo(42)`): to cover in T09.
  - Remaining limit: the error cases of `ParserTests` (unit tests of the parser) check only the
    **number** of errors. Message and position must be added in **T15**, together with the error
    recovery (the errors of the parser are already checked end to end by `VmErrorTests` and
    `tests/programs/errors`).
  - The VM has an output `std::ostream&` (constructor `VirtualMachine(std::ostream&)`); the
    default stays `std::cout`. The compiler still prints on `std::cout` (T14).
- 13/11/2026 (T03): choices and discoveries.
  - New opcode `Pop` (no operand) added **at the end** of the enum (value 14), so the
    existing opcodes do not change value. `StackPop` stays for the exit from the scopes (it truncates to an
    index and closes the upvalues).
  - The implicit `Return` at the end of a function/script now always pushes `none` and is always emitted.
    Before, the VM returned the top of the stack (that is the last local variable) and the `Return`
    was omitted if the last opcode was already a `Return`: an `if` without `else` that ends with
    `return` made the execution leave the end of the code. Covered by the tests.
  - The expression statements no longer go through the `ConstexprCompiler` at the level of statement
    (before, a constant expression was pushed without being discarded). For the other statements
    the elimination of the dead code stays (`if (false) ...`): that code **is not
    type-checked** (`if (false) { x; }` with `x` undefined compiles). To review in T16/T17.
  - The assertion of the balanced stack is in `Compiler::compile(stmt)` (Debug only, `assert`).
  - `example.iki` now returns `none` (the last statement is a `println`): before, it returned
    `ciao 43` because the variable `f3` stayed on top of the stack.
  - `PreCompileOptimizer` removed; `exprutils::isArithmeticExpression` stays (tested, to
    evaluate in T21).
- 13/11/2026 (T04): scheme of clox with a single new opcode, `GotoIfFalseNoPop` (at the end
  of the enum, value 15) plus `Pop`; `or` also uses a `Goto`. `And`/`Or` removed from
  `OpBinaryOperatorType` (they were the last two values: the others do not change), from the tables of
  `types.cpp` and from `constantoperation.h`. New message: "the left|right operand of 'and|or' must
  be of type 'bool', found '<type>'" (the left operand is reported first). The
  `ConstexprCompiler` folds `and`/`or` only if both sides are `bool` constants.
  Note: `bool + string` produces `"1"`/`"0"` (not `"true"`/`"false"`), while `print(true)` writes
  `true`: inconsistency to evaluate in T06.
- 13/11/2026 (T05): the error is in the parser (`Parser::rejectLoopElse`, stage `parse`, position on the
  `else` token); the compiler has a defensive check with the same message. The AST
  (`WhileStmt`/`ForStmt::elseBranch`) and the `AstPrinter` stay unchanged for T23. With an `else`
  followed by a block the parser also reports a second cascading error on the `}` after the
  resynchronization: to fix in T15.
- 13/11/2026 (T06): choices and discoveries.
  - `ikizama::core::common::Type` replaces `VariableTypeInfo`: `kind()` (enum `VariableType`),
    `parameters()`/`returnType()` for the functions, structural equality, `toString()` for the
    messages (`(int, real) -> bool`), compact `signature()` only for `AstPrinter` and serialization,
    `Type::parse()` only for the binary format. The classes `types::None/Bool/...` are replaced by
    `binaryResultType`/`unaryResultType`.
  - Beware of the name: inside classes with a nested enum `Type` (`Stmt`, `Expr`, `Function`) one must
    write `::ikizama::core::common::Type`.
  - `FunctionInfo::fromVariableInfo` no longer parses strings (it uses the parameters of the `Type`); the
    name resolution remains to be unified in T07.
  - Error messages: the types are written with `Type::toString()` (lower case, functions with the complete
    signature, e.g. `'() -> none'`) in the errors on the operators too, before `'Int'`/`'Function'`.
  - Bug corrected: `none == none` was allowed by the type checker but at run time returned `none`.
  - Evaluated and **postponed** the type checker that annotates the AST (`Expr* → Type`): today
    `exprutils::expressionType` recomputes the type of the subexpressions (quadratic on the
    nested expressions). Better done together with the semantic diagnostics of **T16**, which
    reorganizes the checking pass anyway.
  - `example.iki` now prints `f0 is: true` (before `f0 is: 1`).
- 13/11/2026 (T07): choices and discoveries.
  - `Environment` has a single map `name → Symbol {kind, type, declToken, stackIndex, isMutable,
    used}`; `resolve(name, env, context, capture)` returns `Local`/`Upvalue`/`NotFound` and is
    used both by the compiler (`capture = true`: it records the upvalues, marks `used`) and by the
    computation of the types (`capture = false`, without side effects).
  - **Choice**: parameters and body of a function are the **same scope**: `fun f(a : int) { var
    a : int = 2; }` is a redefinition error (as in C++/Java/C#), not shadowing. Before, the
    body was a nested scope.
  - Call of a name that is not a function: new error "'x' is not a function, its type is
    'int'" (before "undefined function").
  - With the hoisting of the functions, `var f ...; fun f() {}` in the same scope reports "a function
    with the same name 'f' already exists" on the `var` (the function is declared first).
  - The redefinition messages still contain 0-based positions (T16).
- 13/11/2026 (T08): `ARROW` inserted in the enum of the tokens right after `MINUS_EQUAL`. Beware:
  `AstPrinter` indexes its table by the value of the token, so every new token must be added
  there too in the same position (now there is an assertion and a test on the number of tokens). New
  messages: "expression of type 'int' is not callable" for non-nominal callees, "function of type
  '(int) -> int' expects N argument(s)..." for the arity; for the names "undefined function" and
  "'x' is not a function, its type is ..." stay. The grammar is now in `docs/grammar.md` (updated:
  `none` in place of `nil`, `return`, function types, `println`, chained calls); the README
  points there. Point 5 (`: none`, `() -> none`) already worked: tests added.
- 13/11/2026 (T09): choices and discoveries.
  - Conservative "always returns" analysis as planned (loops and constant conditions do not count):
    `while (true) { return 1; }` in a `: int` function requires a final `return` anyway.
    It can be relaxed when there is the analysis of the constants (T17, unreachable code).
  - The error "function 'f' must return a value of type 'int' on all paths" points at the closing `}`
    of the body: `BlockStmt` now keeps the token of the closing brace and `ReturnStmt`
    the `return` token (ignored by the comparison operators of the AST). The errors on the `return`s
    point at the keyword `return`.
  - Before, `return;` had no line (`ReturnStmt::line()` derived from the value, so
    `INVALID_LINE`) and `return expr;` used the line of the last emitted instruction: now both
    use the line of `return`; the implicit `return` of a function uses the line of the `}`.
  - The value of `return` is compiled before the type check: an error in the value (e.g.
    undefined variable) takes precedence over the wrong type. Removed an `assert` that in Debug
    aborted with `return 1 + true;`.
  - The implicit `return` is still emitted even when the analysis guarantees an explicit `return`
    (harmless dead code); to remove with T17.
  - Covered the case noted in T02 (`fun foo(a : real) : int { a; }`).
- 13/11/2026 (T10): choices and discoveries.
  - **Hoisting** (point 1, main variant of the plan): the closure of every function of a block
    is created as early as possible, at the entry of the block or right after the declaration of the last
    variable of the same block that it captures; the body is still compiled at the point of declaration,
    in the same `Function` object (the VM reads the descriptors of the upvalues from the object at run time).
    Using a function before its closure, or that of a function it depends on, exists is
    a compile error ("function 'f' cannot be used before the declaration of variable
    'x', which it captures" / "..., which is captured by function 'g' (used by 'f')"). The analysis is
    in `blockfunctions.h/.cpp` (free names with the same scope rules as the compiler; the uses
    inside functions nested in a statement count as uses in that statement: conservative).
    After the compilation of the body the compiler verifies that the upvalues capture only slots
    existing at the creation of the closure (internal error otherwise).
  - **Loops** (choice of the user): one variable per iteration for the variable of the `for` too, like
    `let` in JavaScript and Go ≥ 1.22. New opcode `CloseUpvalues stackIndex` (closes the upvalues
    without removing values from the stack), emitted after the body and before the increment only if the
    variable of the `for` is captured (`Symbol::captured`). The variables declared in the body were
    already per iteration (the `StackPop` at the end of the block closes the upvalues).
  - **Depth**: `VirtualMachine::setMaxCallDepth()` (default `DEFAULT_MAX_CALL_DEPTH` = 10 000
    nested calls, the script does not count) → runtime error "stack overflow: more than N nested
    calls (calling 'f')". The stack trace arrives with T12. `RunOptions::maxCallDepth` in the tests.
  - **Static limits**: 255 parameters/arguments (already in the parser), `MAX_UPVALUES` = 255 captured
    variables per function ("function 'f' captures more than 255 variables"). The encoding of the
    instructions imposes no limits (32/64-bit indexes).
  - **Arity at run time** in `Call`: "function 'f' expects N argument(s) but got M" (tested with
    bytecode built by hand).
  - **Discovery**: an expression with ~250 operands (`v0 + v1 + ... + v254`) sends the compiler into a
    stack overflow in Debug on MSVC (parser, compiler and `exprutils` are recursive, and the computation
    of the types is quadratic). Decided with the user: nesting limit with a clean error in T15
    (step 5), single pass of types and iterative binary chains in T16 (steps 5 and 6); the measure of the
    real limit is done in those tasks.
- 13/11/2026 (T11): choices and discoveries.
  - **Bug found**: the objects created at run time ended up in the list of the chunk of the running
    function and the GC (`Chunk::gc`) swept only that one; besides, an object of another chunk
    left `BLACK` by an earlier collection interrupted the marking, so its upvalues
    could be freed while they were reachable (use-after-free). Nobody freed the
    objects of `Chunk` (no destructor) nor the local lists in case of an exception: hence the leaks.
  - `vm::Heap` (owned by the VM): a single list of the runtime objects, iterative marking
    (gray list, no recursion), threshold = max(8192, 2 × surviving objects). Roots in
    `VirtualMachine::collectGarbage()`: stack of the values, open upvalues, current closure and those of the
    frames. The collection happens only between one instruction and the next, after the instructions that allocate
    (`Binary`, `Unary`, `Closure`); the return value in transit is never exposed (`Return`
    does not allocate). The trigger on `Goto` was removed.
  - `GarbageObjectsList` (formerly `std::vector<ikiobject*>`) owns the objects (RAII): the chunks use it
    for the constants, which are never collected; the temporary lists of the `ConstexprCompiler` are
    freed in case of an exception too.
  - Stress mode: `VirtualMachine::setGcStressMode()` collects after every instruction that allocated
    (not after every instruction: the deep recursion would become quadratic). Every program of
    `tests/programs` runs twice (normal and `_gcstress`); `IKIZAMA_GC_STRESS=1` turns the stress on
    in all the tests (`RunOptions::gcStress`), used by the new CI step under ASan.
  - `Constant` is no longer packed (16 bytes instead of 9): `operator==` compares type and payload instead
    of the raw bytes (the padding is not initialized). The serialization did not depend on the layout.
    `-fno-sanitize=alignment` stays in the ASan preset as long as the opmappers are packed (T18).
  - Created `ikizama/core/common/platform.h` (it did not exist) with `platform::environmentVariable()`
    (`_dupenv_s` on MSVC, `std::getenv` elsewhere).
  - `detect_leaks=1` enabled again in the preset `linux-clang-asan`: **not verifiable locally** (no
    LeakSanitizer on Windows); to confirm with the CI.
- 13/11/2026 (T12): choices and discoveries.
  - **Overflow** (choice of the user): runtime error "integer overflow: 9223372036854775807 + 1 does not
    fit in 'int'" for `+ - * /` and unary `-`, with portable checks before the operation
    (`constantoperation::checked`, no platform intrinsic). The constant folding does not
    hide the overflow: the expression is not folded and the error comes at run time (with T16 it can
    become a compile error).
  - `VirtualMachineException` now has a "clean" message (without "Error at line 0, byte 10", which
    was 0-based), line, file and `stackTrace()` (`StackTraceEntry{function, line}`, from the innermost
    frame to `<script>`); `toString()` produces the text for the user and compacts the identical consecutive
    frames ("[previous frame repeated N more times]"). Structured data ready for T14.
  - `interpret(function, file)`: the name of the file (default `<input>`, `example.iki` in the development
    app) replaces `"buffer"`.
  - Fix of the UB in `GotoIfFalse` (reference to `m_stack.back()` used after `pop_back()`).
  - Scanner: the real literals are read with a stream in the classic locale (before `std::stod`,
    dependent on the global locale); an integer literal that is too large is an error of the scanner
    (before, `std::stoll` threw `std::out_of_range`, which ended up as an internal error).
  - UI tests: new directive `// expect-trace: f:5 g:9 <script>:12`.
- 13/11/2026 (T13): choices and discoveries.
  - **Unit of the spans**: offsets in **UTF-16 code units** of the `UnicodeString` of the source (the
    scanner works on ICU); the columns shown are **characters** (code points), computed by
    `SourceFile::position()`. The width on the screen (double CJK, emoji) is a task of the renderer (T14).
    `Span{start, end, fileId}` half-open; `SourceFile{name, text, lineStarts}` with `position()`,
    `lineText()` (without `\n` nor `\r\n`) and `text(span)`; LF and CRLF give the same positions (test,
    with a CRLF `.iki` excluded from the normalization in `.gitattributes`).
  - **Bug found**: the scanner advanced by one code unit but read with `char32At`, so a
    character outside of the BMP (emoji) was read twice (`print '😀'` printed two emojis) and the
    columns counted code units. Now it advances by code points (`offsetOf()`).
  - `Token::span()`; `Expr`/`Stmt` have `span()`/`setSpan()` set by the parser (from the first
    to the last consumed token, `Parser::spanned()`), excluded from the `operator==`s of the AST (also
    `Token::operator==` ignores the end of the span: the tests build tokens by hand).
  - **Chunk**: instead of the column it saves the **span** of the instructions that can fail at run time
    (binary/unary operators, `Call`) in a table offset → span (`OpWriter::withSpan()`); the
    runtime errors and the stack trace report it (`VirtualMachineException::span()`) and the runner
    computes line and column from the span. The span per instruction is not serialized (T18, together
    with the lines, which today are not).
  - `printLine` of the development app treated 0-based lines as 1-based (it printed the next
    line): replaced, like `_printLine` of the compiler, with `SourceFile::lineText()`.
  - The identifiers stay ASCII only (`[A-Za-z_][A-Za-z0-9_]*`); extending them to Unicode is a
    choice of the language not foreseen by the plan.
- 13/11/2026 (T14): choices and discoveries.
  - `Diagnostic {severity, code, message, primary, secondary, notes, help}` + `DiagnosticBag` (limit
    of 100 stored errors) and `DiagnosticRenderer` in `common`: header, `-->`, gutter, `^^^`
    for the primary label and `---` for the secondary ones, several labels on the same line (messages on the right and
    below with `|`, like rustc), distant lines separated by `...`, notes/help also on several lines, optional ANSI
    colors, width on the screen (East Asian Wide/Fullwidth and emoji = 2, tab = 4).
    Simplifications: a span on several lines is underlined only on the first; overlapping labels are not
    drawn elegantly. The "line only" labels (errors without a token) show the line without
    underlining.
  - **Codes** (D6) assigned to every error point by category, catalogue in `docs/errors.md`:
    `E00xx` scanner, `E01xx` parser (for now `E0100` for all the syntax errors, plus `E0101`
    else on the loops and `E0102` limits), `E02xx` names, `E03xx` types, `E04xx` return, `E05xx` runtime.
    The internal errors have no code (the real separation of the ICEs is in T16).
  - The exceptions stay as transport (with `code()`), converted by `compiler/diagnostics.h` and
    `vm/diagnostics.h`. `Compiler::compile(statements, DiagnosticBag&)` returns `bool`: an error
    interrupts only its own top-level statement, the others are compiled and reported
    (possible cascading errors until the recovery of T16). Removed `printOut`, `_printLine` and every
    `std::cout` from the library of the compiler (only the debug prints of the VM remain, disabled).
  - The runtime errors become diagnostics with a label on the failing expression and the stack trace
    as a note. The summary "could not compile ..." is there only for the compile errors.
  - `platform.h/.cpp`: `isTerminal()` (`isatty`/`_isatty`), `prepareConsole()` (Windows: UTF-8 code page
    and `ENABLE_VIRTUAL_TERMINAL_PROCESSING`), `useColors()` (terminal and no `NO_COLOR`).
    The development app writes the diagnostics on stderr, colored if it is a terminal, and exits with 1.
  - Golden tests: every program of `tests/programs` with an error has a `.stderr` next to it (31 files);
    `IKIZAMA_BLESS=1` creates/updates them, a `.stderr` missing or different makes the test fail.
    `expect-error` accepts the optional code (`compile 3:12 E0201 ...`).
  - Corrected along the way: messages of the parser with doubled quotes (`expect '':''`) because they did not
    go through `stringFormat`; the positions in the redefinition messages are now 1-based; an
    early use error (E0203) left the later declarations without a closure, causing a
    false cascading "internal error" (now the closures are created before the check).
- 13/11/2026 (T24): translated into English `CLAUDE.md` (with the convention D8), `docs/grammar.md` and
  `docs/errors.md`. `README.txt`, the comments of code, tests, CI and the programs of `tests/programs`
  were already in English (verified with a search of Italian words); the non-ASCII strings of the
  tests (Japanese, Icelandic, Russian, Turkish, emoji) are Unicode test data, not documentation.
- 13/11/2026 (T15): choices and discoveries.
  - **Measures of the nesting** (maximum depth without a crash, MSVC x64, 1 MB stack, before the
    limits):

    | Nesting                | Debug (before) | Debug | RelWithDebInfo |
    |------------------------|---------------|-------|----------------|
    | parentheses `((…))`    | 172           | 172   | 245            |
    | unary `-(`             | 158           | 158   | 225            |
    | chain `v + v + …`      | **22**        | 355   | 856            |
    | blocks `{ { … } }`     | 710           | 710   | 1876           |
    | calls `f(f(…))`        | 58            | 138   | 279            |

    The chain collapsed at 22 levels because `Compiler::compile(expr)` compiled the children **inside** the
    `catch` of the control exception of the `ConstexprCompiler`: on MSVC every level kept an
    exception handler active. The compilation was moved out of the `catch` (column "Debug"); the elimination
    of the exceptions as control flow stays in T16.
  - **Limits chosen** (E0104): `Parser::MAX_NESTING = 100` levels of expressions, unary operators,
    arguments, statements/blocks and types (counted during the recursive descent, so 5000
    parentheses too give a clean error); `MAX_EXPRESSION_DEPTH = 256` for the height of the tree of
    an expression (it covers the chains of operators, which the parser reads with a loop but the compiler
    visits recursively). Margin ~25–30% with respect to the MSVC Debug measures; Linux/macOS have 8 MB.
    With T16 (iterative chains) the second limit can go up.
  - Uniform **messages** `expected <what> <context>, found <token>` (`keyword `var``, `identifier
    `x``, `string literal`, `end of file`); if the token found is on a later line, the primary
    label is right after the last token (like rustc for the missing `;`) and the token found is a
    secondary label; the open delimiter `(`/`{` is a label "unclosed delimiter".
  - **Recovery**: the statement with the error is discarded (no error node nor `nullptr`
    in the AST: the compiler does not start if there are syntax errors); `synchronize()` stops after
    `;`, before the keywords that start a statement and before the `}` of the current block;
    progress guaranteed; duplicate errors on the same token discarded; stop after 100 errors.
    `else` on the loops (E0101) no longer throws: the error is recorded and the branch parsed and
    discarded (no cascade). `class` (reserved, E0105) skips the whole declaration.
  - **Help**: keyword used as a name (the keyword is skipped in order not to generate
    cascades), missing type after `:` (it suggests the inference), missing `:`/`=` in the declaration,
    missing type of the parameter, missing `->` in the function types, `prinln 'x';` → "did you mean
    `println`?" (edit distance ≤ 2), invalid assignment (E0103, with `==`). `=` instead of `==`
    in a condition: it is a valid expression, so the suggestion is in the type error of the
    compiler (E0301 with a label on the condition); with a `bool` value (`if (ok = true)`) it compiles:
    candidate for a warning in T17.
  - **Scanner**: unterminated string (E0002) with a span from the opening quote to the end of the
    line (before: "invalid character in string" on the newline); escapes `\t`, `\'`, `\"` added, unknown
    escape = E0004 (before, `\q` became `q`).
  - `ParserException` carries a complete `Diagnostic`; new suite `ParserErrorTests` with
    message and position of every error; 13 golden programs in `tests/programs/syntax/`.
- 13/11/2026 (T16a): choices and discoveries.
  - `ExpressionAnalyzer` (`expressionanalyzer.h/.cpp`): one visit per root expression computes type
    and constant value of every node and annotates them (`Expr::analyzedType()`, `constantValue()`, mutable,
    outside of the `operator==`s); it contains all the type checks of the expressions that before were
    scattered in the `visit`s of the compiler (same messages and codes). The compiler: `compile(expr)` =
    analysis + `emit(expr)`; `emit` writes a single `Constant` for the constant nodes, otherwise it generates
    the code of the children with `emit` (never analyzed again). Every node is visited once (test with a
    counter: 271 nodes for an expression 90 levels deep, before the cost was quadratic).
  - Removed `ConstexprCompiler` (exceptions as control flow) and the elimination of the "dead"
    code based on it: `if (false) { x; }` with `x` undefined is now an error (E0200). The
    unreachable code will become a warning in T17.
  - **Constants that fail** (choice of the user): compile error with the same code and
    message as at run time (E0500 division by zero, E0501 overflow), with a label on the expression;
    with variables they stay runtime errors. Tests updated (`42 / 0` → compile; variants with a
    variable added) and the golden file `runtime_overflow_constant_expression` → `compile_...`.
  - `exprutils` reduced to `expressionType()` (a wrapper on the analyzer, `nullopt` if there is an
    error, used by the tests of the rules of the types); removed `isArithmeticExpression` (used only by its
    own test). E0305 ("type cannot be determined") is no longer produced: every expression has a type or
    a more precise error.
  - The type errors of the arguments now have the line (and the span) of the argument, not of the last
    emitted instruction.
- 14/11/2026 (local Linux build, before T16b): first build on a Linux machine (GCC 13.3). GCC
  refused `DiagnosticRenderer(const SourceFile&, Options options = {})`: the initializers of the
  members of a nested class cannot be used as a default argument before the outer class
  is complete (CWG 1397; MSVC accepts it). Replaced with two constructors. The first configure
  downloads the vcpkg ports (the network is needed).
- 14/11/2026 (T16b): choices and discoveries.
  - **Common helpers** in `expr.h`: `isChainNode` (`BinaryExpr`, `LogicalExpr`), `chainLeft/Right/Operator`,
    `leftSpine(root, follow)` (nodes of the left spine from the innermost to the root). The mixed chains
    (`a == b and c or d`) are a single spine. Analyzer (`analyzeChain`), compiler (`emitChain`, the
    spine stops at the nodes folded into a constant), `FreeNames`, `AstPrinter` (`printChain`, same text as
    before) and `operator==` of the AST (`chainEquals`) follow the spine with a loop and recur only on the
    right operands, in the same order as before (same errors, same bytecode).
  - **Destructor**: `~BinaryExpr`/`~LogicalExpr` call `releaseLeftSpine()`, which detaches the left
    operand and destroys the spine with a loop; a shared node (`use_count() > 1`) stops the loop.
  - **Depth** (`Expr::depth()`): a left operand that is in turn a node of a chain does not add
    a level (`Parser::finishChain`). `MAX_EXPRESSION_DEPTH` stays 256 and now counts only the true recursion
    (right operands nested by precedence, assignments, combinations with parentheses and unary operators).
  - **Bug found**: the chained assignments `x = x = ... = 1` sent the parser into a stack overflow
    (10 000 `=` → crash also with an 8 MB stack): the recursion of `assignment()` was not counted by
    `NestingGuard` and the limit of `finish()` was triggered only on return. Now every nested `=` counts as a
    level of `MAX_NESTING` (100, error E0104); `docs/errors.md` updated.
  - **Measures** (maximum length of a chain `v + v + ...` without a crash, GCC 13 Linux; 1 MB stack
    simulated with `ulimit -s 1024` to compare with Windows; limit of the parser raised only to measure):

    | Chain                | Debug 1 MB (before) | Debug 8 MB (before) | Release 1 MB (before) | Debug 1 MB (after) |
    |----------------------|--------------------|--------------------|----------------------|-------------------|
    | `v + v + …` (int)    | 992                | 8064               | 1072                 | > 1 000 000       |
    | `v and v and …`      | 800                | 6528               | 864                  | > 1 000 000       |
    | `v + v + …` (string) | 992                | 8064               | 1072                 | > 1 000 000       |

    MSVC not measured (no Windows machine in this session): the CI verifies the tests with chains of
    10 000 operands; the whole suite passes also with `ulimit -s 1024` in Debug and Release.
  - **Tests**: `tests/core/compiler/chaintests.cpp` (spine, depth, printer, equality and destruction
    of long chains, shared nodes), `VmChainTests` (chains of 10 000 operands of int, strings,
    mixed `and`/`or`, folded constants, short-circuit with side effects, compile and runtime
    errors at the end of the chain), count of the visited nodes and order of the errors in the analyzer.
    `VmNestingTests`: the chains are no longer an error; the chained assignments added.
  - **Not verified locally**: MSVC, Clang with ASan/UBSan (Clang not installed) and `clang-format`
    (not installed): to confirm with the CI.
  - To keep in mind: the constant annotations stay on every node, so a chain of n **constant**
    strings (`'a' + 'a' + …`) keeps in memory all the intermediate strings (O(n²) characters). With
    variables it does not happen. Possibly to review in T21.
- 14/11/2026 (T16c): choices and discoveries.
  - **`Error` type** as the *absence* of a type in the annotations of the compiler, not as a new value of
    `VariableType`: `Expr::analyzedType()` empty after the analysis (`Expr::hasErrorType()`,
    `setErrorType()`) and `Symbol::type` become `std::optional<Type>`. So the operator tables
    (D2, indexed by `VariableType`), the binary format and the generated tests of the rules stay
    unchanged, and the type cannot appear in a message nor in a `.ikb`.
  - **Analyzer**: it receives the `DiagnosticBag` and records the errors without exceptions, in the order of the
    source. Rules: an `Error` operand does not generate errors on the operator; `and`/`or` always have type
    `bool` (and are folded only with `bool` operands: without this check `1 or 2` reached the
    folding and made an assertion fail); a call with a valid callee has the return type also
    with arguments wrong or in the wrong number; a wrong callee does not prevent the analysis of the
    arguments; an assignment has the type of the variable; a constant that fails (E0500/E0501) keeps
    the type, without a value.
  - **Compiler**: `report()` in place of the `throw`s for every user error (conditions, declarations,
    `return`, missing return, redefinitions, E0203 and the limit of upvalues E0204, caught right
    where the helpers that still throw them are called). An expression with errors does not generate
    code but a placeholder `none`, so the accounting of the stack stays correct and the assertions of
    balanced stack stay valid; the bytecode is not used if there are errors. `compile(stmt)` has
    a safety net for the remaining `CompileException`s (it restores scopes and stack). Only the internal
    errors stay exceptions (`CompileCriticalException`, to review in T16e).
  - **Declarations with errors**: the variable is declared anyway, with the annotated type if there is one,
    otherwise `Error` (`var b = missing;` → no error on the uses of `b`). Redefinition: the
    first declaration stays; a redefined function is not declared but its body is compiled (to
    find its errors) without creating the closure.
  - **Order**: the redefinitions of functions are detected at the entry of the block (hoisting), so
    in the report they come before the errors of the earlier lines of the same block. Sorting the diagnostics
    by position requires comparing spans and "line only" labels (the `SourceFile` is needed): to evaluate
    in **T16d**.
  - New golden files in `tests/programs/errors/`: multiple errors in the same function, in different functions
    (also nested), no cascade, redefinitions. The existing golden files did not change: none
    contained cascades (the multiple errors were already in different top-level statements).
  - Tests of the analyzer: helper `codesOfErrors()` (all the codes in order) and tests on the `Error` type.
  - CI of T16b not verified from here (private repository, `gh` not installed).
- 14/11/2026 (T16d): choices and discoveries.
  - **Style of the messages** (like rustc): short message, names and types between backticks (before `'x'`), primary
    label on the wrong code, secondary labels on what imposes the expectation, `help` with the
    suggestions. The shared wordings are in `semanticdiagnostics.h/.cpp` (`semantic::undefinedName`,
    `redefinition`, `mismatchedTypes`, `addDeclaredType`, `addTruthinessHelp`); the analyzer and the
    compiler build `Diagnostic`s directly instead of `CompileException`, which stays only for
    E0204 (caught right away) and for the internal errors (T16e).
  - New messages: E0200 `undefined variable `x`` + label "not found in this scope" + "did you mean"; E0201
    `the name `x` is defined multiple times` with a label "previous definition of the variable/parameter/
    function" (it replaces "see 3:5"); E0300/E0401 `mismatched types` with a label "expected `int`, found
    `real`" on the value and a secondary one on the annotation, on the declaration of the variable or of the parameter,
    on the return type; E0302 `cannot add `bool` to `int`` (subtraction, multiplication, division,
    `cannot compare ... using `<``), `cannot apply unary operator ...`, operands of `and`/`or` with a label
    on the operand; E0303 `expected function, found `int``; E0304 `function `f` takes 2 arguments but 1
    argument was supplied` with a label on the signature and a note with the type; E0205/E0306 with a label on the annotation and
    help; E0400 with a label on the return type, a note on the conservativeness and help; E0203 with a label on the
    captured variable, note and help; E0204 with help.
  - **Changed positions**: E0301, E0401 and the operands of `and`/`or` point at the value (before: at the
    keyword `return` or at the operator). Tests updated.
  - **AST**: `VarDeclarationStmt::typeSpan()`, `FunDeclarationStmt::signatureSpan()`/`returnTypeSpan()`
    (outside of the `operator==`s); `Symbol` has `typeSpan` and `function` (the `fun` declaration).
    `Environment::define` no longer throws: it returns `{symbol, previous}` and the caller reports E0201;
    `BlockFunctions::checkUses` returns the diagnostics E0203. `Environment::visibleNames()` for the
    suggestions.
  - **"Did you mean"**: `suggestions.h` (`editDistance`, now used by the parser for `println` too, and
    `closestName`): at most one edit every three characters (at least one), like rustc; on a tie the
    first candidate wins. Candidates: all the visible names, also of the enclosing functions.
  - **Order** (from the note of T16c): the compiler sorts its diagnostics by the start of the primary
    span (`DiagnosticBag::sortByPosition`, stable; those without a span stay in their place). All the
    user errors of the compiler now have a span.
  - The old messages in the tests were converted with a script of regexes (not versioned), then
    verified by hand; a runtime message of the VM (arity) had been converted by mistake and was
    restored: the messages of the VM do not change in T16d.
  - New golden files in `tests/programs/diagnostics/`, one or more for every semantic code (E0204 with a
    generated program of 256 captured variables); `docs/errors.md` has for every semantic code an
    example of output taken from the golden files.
- 14/11/2026 (T16e): choices and discoveries.
  - **`InternalCompilerError`** (`internalerror.h`): stage (`parser`, `type checking`, `code generation`),
    message, optional token. It replaces `CompileCriticalException` and `ParserCriticalException`
    (removed) and the error without a code of `Environment::decStack`. It is not intercepted by
    `Compiler::compile()` nor by `Parser::parse()`: it propagates to the caller and the compilation stops (like
    the ICEs of rustc). `toDiagnostic()` produces `error: internal compiler error: ...` without a code, with a
    label "while compiling this" and the notes "this is a bug in the Ikizama compiler, not in the program:
    please report it" and "phase: ...".
  - **Review of the cases**: invalid binary/unary operator (type checking); function outside of a
    block, capture after the creation of the closure, type without a default value, negative stack (code
    generation); list of tokens without EOF (parser). The `else` of the loops (E0101) in the compiler is now an ICE:
    the parser already refuses it, so getting there means an AST built in another way. No user error
    was classified as critical. `CompileException` stays only for E0204 and always has a code (the
    constructors without a code removed).
  - **Test harness**: `Stage::Internal` with message and position of the ICE; the diagnostics of the user
    found before stay in the rendered output. New option `RunOptions::beforeCompile` to change
    the AST before the compilation (trees that the parser does not build). Tests: ICE in type checking (golden
    file of the text), in code generation, ICE after a user error, list of tokens without EOF.
  - **Development executable**: exit code **101** for an ICE (like rustc), 1 for the errors of the program.
    Provisional value: the final exit codes of the executables are decided in **T20**.
  - `docs/errors.md` shows the format of an ICE; `CLAUDE.md` lists the new files of the compiler
    (`semanticdiagnostics.h`, `suggestions.h`, `internalerror.h`).
- 14/11/2026 (T17): choices and discoveries.
  - **Decisions of the user**: "unused" warning everywhere, also at the top level of the script (the `export` names
    will be excluded with T26); all the optional warnings of the plan; golden `.stderr` mandatory for every
    test program with warnings; new task **T36** for `const`.
  - **Codes**: W0001 unused variable ("assigned to, but never used" if only assigned), W0002
    parameter, W0003 function (the uses inside its own body do not count; the mutual recursion does), W0004
    unreachable code (once per block; the `fun` declarations after a `return` no), W0005
    assignment as a condition (the parentheses silence it), W0006 constant condition (`while (true)` is not
    reported: today it is the only way to write an infinite loop), W0007 variable never reassigned,
    **disabled by default** until there is `const` (T36), otherwise it would fire on almost every `var`.
    The prefix `_` silences W0001-W0003 and W0007.
  - **Use of the names**: it is marked by the analysis (`Resolution::declaration` points at the real symbol; before, `used` was
    marked by the compiler during the emission, which skips the expressions with errors and also counted
    the self-recursion). New flags `Symbol::reassigned`, `usedRecursively`; `FunctionContext::declaration`.
    The warnings at the end of a scope are emitted at the closing of blocks, `for`, functions and script, then sorted by
    position together with the errors.
  - **`Compiler::diverges()`** replaces `alwaysReturns()`: a loop with an always `true` condition (or a
    `for` without a condition) does not end. Wanted consequence (note of T09): `while (true) { return 1; }` is now
    enough to satisfy E0400. To review with `break` in T23 (noted there). The implicit `return` at the end of a
    function is still emitted even when it is not reachable (note of T09): it serves as a valid destination of the
    jumps at the end of an `if`, and T19 expects the last opcode to be a `Return`.
  - **Options**: `CompilerOptions` (`compileroptions.h`) with `applyFlag()` in the syntax of the future CLI
    (T20): `-W error`, `-W <code>`, `-A <code>`. With `-W error` the warning becomes an error (same
    code `Wxxxx`, note "warnings are treated as errors"). `Compiler(CompilerOptions)`.
  - **Test harness**: directive `// compile-flags:` in the programs; `RunResult::diagnostics` also contains the
    warnings of a successful compilation; `makeError` takes the first error (a warning can precede it).
    New golden files for 4 existing programs with warnings, 26 error golden files updated (warnings added),
    7 programs in `tests/programs/warnings/`, tests of `CompilerOptions`.
  - The development app prints the warnings on stderr also when the compilation succeeds.
  - `docs/errors.md`: section Warnings with an example of output for every code.
- 14/11/2026 (T36): choices and discoveries.
  - **Decision of the user**: `const` also allows values computed at run time (like `const` of JavaScript);
    if the initializer is known at compile time the uses are folded like literals.
  - Keyword `CONST` inserted after `CLASS` in the enum of the tokens (updated the tables of `AstPrinter`,
    of the scanner and the tests that count the tokens). `const` reuses `VarDeclarationStmt` with `isConstant()`
    (part of the `operator==`s); mandatory initializer (syntax error "expected `=` after the type
    of the constant", E0100 with help). No `const` in the initializer of the `for`.
  - New `Symbol::Kind::Constant` (immutable) with `constantValue`: the analyzer annotates it on the uses,
    so `emit()` writes a single `Constant` and the expression that contains it is folded (also
    `1 / zero` becomes E0500 at compile time). New error **E0206** "cannot assign to constant".
  - **Simplification**: the slot of the constant on the stack is allocated and initialized anyway, even
    when all the uses are folded (the plan suggested avoiding it if not captured): minimal cost,
    no observable difference. Possibly to optimize in T21.
  - **Known limit**: the analysis of the hoisting (`BlockFunctions`, T10) still considers the use of
    a folded constant a capture, so `f(); const x = 1; fun f() { print x; }` is E0203 even if `f` does not really
    capture `x`. Conservative, left like this.
  - **W0007 active by default** (`warningsDisabledByDefault()` empty), help "declare it with `const`", only
    for variables with an initializer. Test programs (choice of the user): automatic conversion
    `var` → `const` where W0007 fired, kept in 14 programs in which the outcome and the purpose of the test do not
    change; restored with `// compile-flags: -A W0007` the 9 in which the conversion would have changed the
    purpose (folding that removes captures or runtime arithmetic, shifted columns, new W0006, tests on the hoisting,
    on the redefinitions and on the inference of `var`, the test of W0007 itself). `example.iki` uses `const`.
  - Tests: `tests/programs/constants/` (use, inference, runtime values, capture, shadowing, folding with an error,
    E0206, missing initializer, unused constant), `VmConstantTests` (folding verified on the
    disassembly, immutability), scanner/printer.
- 14/11/2026 (T18): choices and discoveries.
  - **Format 1.0** (`docs/bytecode-format.md`): 20-byte header (magic `IKBC`, version `u16`.`u16`, flags with
    the "debug info" bit, size of the payload, CRC-32 IEEE of the payload, an implementation of our own without
    dependencies), then version of the compiler (`IKIZAMA_VERSION` in `version.h`, new), name of the source (only
    with debug info) and the script function, serialized recursively: type, name, signature of the return type,
    arity, upvalues, code as a block, constants with a tag (none/bool/int/real bit by bit/string/function), RLE table
    of the lines and of the spans (only with debug info). Policy of the versions: same major, minor not more
    recent than that of the reader; a new opcode raises the minor.
  - **Layout of the instructions**: it was already op `u8` + operands `ikisize_t` (`int32`) packed. Chosen
    `static_assert(std::endian::native == std::endian::little)` instead of the conversions (all the platforms
    of D7 are little-endian), so the code in memory is the code of the file. Difference from D4: the kinds of
    operator of `Unary`/`Binary` and the flag of `Print` stay one-byte operands. The bit-field of
    `OpPrintMapper::newLine` became a byte. Decoding only by value (`readInstruction<T>()`, `memcpy`)
    in the VM and in the disassembler: no more pointers to the packed structs. Removed the functions
    `serialize*/deserialize*` per opcode and `ReadWriter` (with its test); `opmappertests.cpp` now verifies the
    sizes of the instructions against the specification, the order of the bytes and the decoding.
  - `BytecodeWriter`/`BytecodeReader` (`bytecode.h`) on `std::vector<std::byte>`, files with
    `std::filesystem::path`; `BytecodeFormatException` with message and offset. The reader checks the
    structure (sizes, counts against the remaining bytes, tags, versions, checksum, depth of the nested
    functions ≤ 256, line table that covers the code, sorted spans), not the code: that is T19.
  - **Tests**: `bytecodetests.cpp` (round trip of every part, with and without debug info, determinism, CRC-32 on the
    standard check value, invalid header and payload, truncation at every length also with the
    size and the checksum correct); variant `_roundtrip` of every program of `tests/programs` (written,
    read back, compared with the disassembly of all the nested functions and run: the golden files of the runtime
    errors confirm positions and stack traces from the debug info); reference files versioned in
    `tests/programs/bytecode/` (3 programs).
  - **Step 7 (cross CI job)**: replaced by the reference files. On every platform of the CI the
    compiler must produce exactly those bytes (generated on Linux) and the VM must run them: it is a stronger
    check than a job with artifacts (it also checks the determinism of the writer) and does not require the executables
    of T20. Comment updated in `ci.yml`. To regenerate (`IKIZAMA_BLESS=1`) when the output of the
    compiler or `IKIZAMA_VERSION`, which is written in the file, change.
  - Removed `-fno-sanitize=alignment` from the preset `linux-clang-asan` (T11 and T18 done): **not verifiable
    locally** (Clang not installed), to confirm with the CI.
  - Not serialized: the types of the parameters of the functions (the VM does not need them; the arity it does) and the last opcode
    written (`Chunk::m_lastOpCode`, needed only while compiling).
  - Side note: a correction in the numbers of the note of T36 (14 programs converted, 9 restored).
- 14/11/2026 (T19): choices and discoveries.
  - **`BytecodeVerifier`** (`bytecodeverifier.h/.cpp` in `common`), run by `BytecodeReader::read()` after the
    structural checks: a program read from a file is always verified. Linear decoding (known opcodes,
    complete instructions, last opcode `Return`), operands of every instruction even unreachable (indexes of
    constants and upvalues, `Constant` never on a function, `Closure` only on a function, operators and flags in range,
    targets of the jumps on the start of an instruction), then abstract interpretation of the height of the stack from the entry point
    (relative to the frame, parameters = first slots): never below what is needed, equal on every path, local slots and
    heights of `StackPop`/`CloseUpvalues` within the height, captures of `Closure` valid with respect to the height and to the
    upvalues of the function that creates it. The script has neither parameters nor upvalues. All the functions of the constant
    pools are verified, also those never called.
  - Error: `BytecodeVerificationException` (function, offset in the code); the reader converts it into
    `BytecodeFormatException` with the offset of the instruction **in the file** (map function → start of the code).
  - **Types not verified** (it would be an inference of the types on the stack): they are already checked at run time where the
    memory safety needs it (operators: wrong type → `none`; call: E0503). Two new checks in the
    VM: condition of `GotoIfFalse(NoPop)` that is not `bool` (before, it read a `bool` from a union of another type: UB) and
    open upvalue whose slot was removed without closing it (`Pop` on a captured slot: the verifier does not
    keep track of the captures) → `VirtualMachineCorruptedBinaryException`. The compiler never produces either
    of the two cases.
  - **VM**: removed the blocks `IKIZAMA_VM_DEBUG_LEVEL_1` (checks made superfluous by the verifier and debug
    prints) and the checks on the operators of `Unary`/`Binary` (they called the `toString()` of an invalid operator,
    which does an `assert`). The MSVC `switch` has a `default` → corrupted binary; the GCC table relies on the verification.
    `interpret()` documents that the code must be verified.
  - **Step limit** (not in the plan, the tests needed it): `VirtualMachine::setStepLimit()` counts the backward jumps
    and the calls (every loop and every recursion goes through there, cost only on the jumps); past the limit a new runtime
    error **E0504** "step limit exceeded". Default 0 = no limit. Useful also for T20 (a possible option of the
    VM) and for untrusted code.
  - **Tests**: `bytecodeverifiertests.cpp` (every rule, offset in the file); `bytecoderobustnesstests.cpp` in the tests
    of the VM: truncation at every length of three compiled programs, 3×3000 random corruptions with a fixed seed and
    recomputed checksum (loaded and run with limits of steps and of depth), 20000 random codes; verified
    that both paths (refused / run) are exercised. The output of the compiler is verified for every
    program of the suite (`runner.cpp`). New `RunOptions::execute` (compile without running). The sample of
    `bytecodetests.cpp` now passes the verifier (non-local upvalue moved into a nested function of the second
    level).
  - **Not verifiable locally**: execution under ASan/UBSan (Clang not installed) and the MSVC branch: left to the
    CI.
- 14/11/2026 (T20): choices and discoveries.
  - **Structure**: the pipeline scanner → parser → compiler is `compileSource()` in the library of the compiler
    (`pipeline.h`, with `parseOnly` and `beforeCompile`), not in the driver: so the library **`ikizama::driver`**
    (`src/core/driver`, a single header `driver.h` + `exitcodes.h`) links only `common` + `vm` and the executable
    `ikizama` stays without a compiler (D5, verified with `nm`: no symbol `ikizama::core::compiler`). The driver
    contains: exit codes, UTF-8 paths ↔ `std::filesystem::path`, reading of the sources (BOM removed), option
    `--color`, execution of a program with rendering of the runtime error, disassembly of all the functions,
    search of the source of a `.ikb`, `--explain`.
  - The **test harness** uses `compileSource()` and `disassembleProgram()` of the driver (the duplicated pipeline removed);
    new `RunOptions::execute` already since T19.
  - **Exit codes** (decision taken by me, the plan left open the one of the value of the script): 0 ok (the value
    returned by the script does **not** become the exit code: a value that is not `int` would make no sense and the test
    programs return arbitrary values), 1 compile errors, 2 runtime error, 3 invalid `.ikb`, 64 wrong
    usage, 66 unreadable input, 73 output that cannot be written (sysexits), 101 ICE. Documented in `docs/tools.md`
    (new).
  - **`ikizamac`**: options of the plan plus `-W <code>`/`-A <code>`, `--color` also as `--color <when>`.
    Default output: source with the extension `.ikb`; written only without errors. The name of the source recorded
    in the `.ikb` is the path as passed on the command line. `--disassemble` prints **and** writes the file.
    **`--explain`**: `docs/errors.md` embedded at build time (`cmake/embed.cmake` generates a `.cpp` with
    raw strings of 4000 bytes: MSVC limits a literal to 16 KB), section `### <code>` up to the next title.
  - **`ikizama`**: to show the code in the runtime errors it looks for the source at the recorded path (relative to the
    current directory) and then with the same name next to the `.ikb`; if it does not find it, it removes the underlining and
    adds the note "source file ... not found" (the stack trace has files and lines anyway). Without debug info the
    errors name the `.ikb`. Known limit: a source changed after the compilation shows wrong lines
    (the renderer limits the spans, no crash); a hash of the source could be recorded in the `.ikb`.
  - **`ikizama-dev`**: `run`, `disasm` (it recognizes a `.ikb` by the magic, not by the extension), `ast`, `--time`.
    Removed the old development `main.cpp` and `EXAMPLE_FILE_PATH`.
  - **Unicode arguments on Windows**: `platform::commandLineArguments()` reads the command line again with
    `GetCommandLineW` + `CommandLineToArgvW` (link to `shell32`) and converts to UTF-8; elsewhere `argv`. Chosen in
    place of `wmain` in order not to duplicate the `main`s. The error messages of `readBytecodeFile`/`writeBytecodeFile` no longer
    contain `path.string()` (on Windows it throws for names that cannot be represented in the ANSI code page).
  - **End-to-end tests** (`tests/e2e`, 36 CTest tests `e2e_*`): `check.cmake` runs a command and compares exit code,
    stdout, stderr (or a regex) with the expected files, line endings normalized, `IKIZAMA_BLESS=1` rewrites them. The pairs
    compile → run use the CTest fixtures. The programs are copied to the build directory and the commands
    use relative paths (no absolute paths in the expected files). Cases: compilation and execution, runtime error with
    the source and without debug info, non-ASCII file name, errors and warnings (`-W error`, `-A`), `ikizama-dev`, help,
    version, `--explain`, wrong usages, missing file, file that is not a `.ikb`, output that cannot be written; `example.iki` is only
    compiled (its loops last seconds, minutes under the sanitizers). Discovery: a `cmake -P` script starts with the
    old policies (CMP0054: the strings between quotes in the `if`s were dereferenced): a
    `cmake_minimum_required` at the top is needed.
  - `install()` of the three executables in `bin`; `INSTALL_GTEST OFF` because `cmake --install` also installed
    GoogleTest.
  - **Not verifiable locally**: build and e2e tests on Windows (Unicode arguments, non-ASCII file name passed by
    CTest, `\r\n` on stdout) and macOS: left to the CI.
- 14/11/2026 (T21): choices and discoveries.
  - **CI red after the push of T19/T20** (reported by the user): format and a UBSan error. The format: the CI uses
    clang-format **19.1.5**, locally there were only the versions 21–23 (which format differently); with the permission
    of the user I downloaded the wheel 19.1.5 from PyPI into a temporary folder and formatted all the files (22 files,
    many already out of format from previous tasks, `vmtests.cpp` above all) in a separate commit. UBSan:
    `opmappertests.cpp` passed to `EXPECT_EQ` (which takes references) an operand of a packed instruction, that is an
    unaligned reference: copied into a variable before the comparison (separate commit, `T19: ...`).
  - **Build flags** centralized in `cmake/Config.cmake` (`_IKIZAMA_FUN_APPLY_BUILD_OPTIONS`, applied by all
    the functions that declare a target, not to the dependencies): MSVC `/W4 /permissive- /utf-8`, GCC/Clang `-Wall
    -Wextra -Wpedantic -Wno-missing-field-initializers` (GCC reports the designated initializers that leave members
    at the default, an idiom used in all the tests). Optimization: the defaults of CMake for Release (`-O3`, `/O2`) plus LTO
    (`INTERPROCEDURAL_OPTIMIZATION_RELEASE` if supported). **Removed `-march=native`** from the defaults (the installed
    binaries must run on other machines): now the option `IKIZAMA_NATIVE_ARCH`. Also removed `-funroll-loops`
    (no measurement that justified it). New options `IKIZAMA_ENABLE_SANITIZERS` (ASan+UBSan, MSVC only ASan;
    used by the preset `linux-clang-asan` in place of the `CMAKE_CXX_FLAGS`, so GoogleTest is no longer instrumented)
    and `IKIZAMA_WARNINGS_AS_ERRORS` (default OFF: with MSVC `/W4` it is not verifiable locally; to turn on in the CI
    when the jobs are clean). `/utf-8` on MSVC is new: the sources contain UTF-8 literals without a BOM.
  - **Warnings solved** (GCC, ~200): sign-compare in the writers and in the tests, order of initialization (`OpWriter`,
    `Scanner::ErrorInfo`), `const bool` as a return type, unused variables and functions; the computed gotos of the VM
    (a GNU extension) are excluded from `-Wpedantic` with a pragma limited to `interpret()`. GCC Debug and Release builds
    without warnings. Clang and MSVC: to verify with the CI.
  - **Messages**: those built with `stringFormat` and the ICU quotes (`''{0}''` → `'x'`) now use backticks like
    the rest of the diagnostics (T16d) and are built without ICU escapes: invalid character, unknown escape,
    literals out of range (scanner), integer overflow (also the one without ICU, in `constantoperation.h`), arity and
    stack overflow (VM). Golden files and `expect-error` updated. `stringFormat` stays for the messages with numbers.
  - Removed `make_mapper` (VM and disassembler: now `readInstruction<T>()` directly) and `assert(!!false)` in the
    `toString`s of the operators (a byte out of range, possible only in the disassembly of unverified code, gives
    `?`); `#undef DISPATCH` after `interpret()`. The unsolved TODOs remain (making `Function::UpvalueDesc` private,
    missing tests of `FunDeclarationStmt` and of the disassembler, unary operator `+`).
  - **Files**: `README.md` (in place of `README.txt`: what it is, example, build, options, use of the three executables, links to the
    documents); `example.iki` (code mostly commented out) replaced by `examples/` (`hello`, `basics`,
    `functions`, `benchmark`), run by the e2e tests with the expected output and without warnings (the benchmark only
    compiled); removed `example.py` and `.vscode/tasks.json` (it compiled the active file with g++); `launch.json` launches
    `ikizama-dev run examples/basics.iki`. `.gitignore`: `*.ikb` (except `tests/programs/bytecode/*.ikb`), `*.tmp`,
    `.cache/`. `docs/grammar.md` was already up to date (T08–T36).
  - Previous notes postponed to T21 and **left open**: the intermediate strings of the chains of constants (T16b),
    the slot on the stack of the folded constants (T36), `exprutils` by now used only by the tests.
  - Verified locally: GCC Debug, Release (LTO), GCC with `IKIZAMA_ENABLE_SANITIZERS` (ASan+UBSan), 43 tests.
- 14/11/2026 (T23): choices and discoveries.
  - **Syntax**: keywords `break` and `continue` (tokens inserted in alphabetical order, after `AND` and `CONST`:
    updated the tables of scanner, `AstPrinter`, parser and the tests that count the tokens, `END_OF_FILE` = 55);
    statement `LoopControlStmt` (types `Stmt::Type::Break`/`Continue`). The parser counts the open loops in the
    current function (`m_loopDepth`, reset when entering a function body): outside of a loop **E0106**
    "`break` outside of a loop" (a note if inside a function declared in a loop); the statement stays
    in the AST so the rest is checked. The `else` branch of the loops does not count as a body: a `break` there leaves the
    outer loop (like Python). **E0101 is no longer emitted** (entry of the catalogue kept, code not reused).
  - **`else` of the loops**: Python semantics, run when the condition becomes false, skipped by `break`. In the
    `for` it is compiled in the scope of the loop: the variable of the loop is visible with its final value (my choice,
    consistent with Python). `for` without a condition: the `else` is never run.
  - **Generated code**: stack of `LoopContext` in the compiler (saved and emptied at every function body).
    `break`/`continue` emit `StackPop` at the height of the loop (scope of the `for` included), which also closes the
    upvalues of the variables of the inner blocks, then a `Goto`: `continue` of the `while` to the condition, of the `for`
    to the section "closing of the variable of the loop + increment" (so every iteration has its own variable also
    after `continue`), `break` after the `else`. No new opcode, `.ikb` format unchanged. The verifier of T19
    confirms the heights of the stack (all the programs also pass in the round-trip variant).
  - **`Compiler::diverges()`** (note of T17): `break` and `continue` do not complete (W0004 on the code after them);
    a loop diverges if it has no `break` that concerns it (`breaksOut()`: it does not enter the bodies of the nested loops, but
    it does enter their `else`s) and it never ends or ends only through an `else` that diverges. Note of E0400 and
    descriptions of E0400/W0004 updated (7 golden files). **W0006** reviewed: `while (true)` stays unreported, now
    it is also the idiom of the loop that exits with `break`.
  - **Tests**: `tests/programs/loops/` (break/continue in `while` and `for`, `else`, nested loops, upvalues closed by
    `break` and variable of the `for` per iteration after `continue`), `returns/` (loop with `break` that requires
    `return`, `else` that returns), `errors/break_outside_loop`, `warnings/unreachable_after_break`, tests of the
    parser (else, break/continue, E0106), balanced stack after `break`/`continue` from nested scopes
    (`VmStackTests`). The test ICE that used a loop `else` now uses a `break` outside of a loop. Removed the
    programs `errors/loop_else_*` (E0101).
  - Verified locally: GCC Debug, GC stress, Release, ASan+UBSan.
- 14/11/2026 (T37): choices and discoveries.
  - **Decisions of the user**: syntax `@outer: while (...)` with `break @outer;` / `continue @outer;` (dedicated
    prefix, closer to Rust; `'outer` is not possible because `'` opens the strings); a label redeclared
    by an inner loop is an **error**; only loops, no labeled blocks.
  - **Scanner**: token `LABEL` (after `NUMBER`, `END_OF_FILE` = 56), lexeme with the `@`; `@` not followed by a
    letter or `_` stays E0001 "invalid character". **Parser**: `labeledLoop → LABEL ":" (whileStmt | forStmt)`
    (otherwise E0100 "expected `while` or `for` after the label", note "only loops can have a label"), optional
    label after `break`/`continue`. The labels are resolved in the parser, which already knows the open loops (T23):
    stack `m_labels` with the start of the current function (`m_labelsStart`), label visible only in the body of
    its loop (not in the `else`, not in the nested functions). New errors **E0107** "undeclared label" (help "did
    you mean" with `closestName`, a note if the label is of a loop outside of the function) and **E0108** "label
    already used by an enclosing loop" (secondary label on the first declaration). Namespace separate from that of
    variables and functions. `LABEL` added to the synchronization points of the parser.
  - **AST**: `WhileStmt`/`ForStmt::setLabel()`/`label()`, `LoopControlStmt` with an optional label,
    `labelName()`; comparison by name; `AstPrinter` prints `@l: while ...` and `break @l;`.
  - **Compiler**: `LoopContext` with the label; labeled `break`/`continue` look for the context by name
    (ICE if it is missing: the parser guarantees it) and do `StackPop` at its height, abandoning the inner loops (their
    variables and upvalues). **W0008** "unused label" when no `break`/`continue` uses the label (a
    `break` without a label does not count, like in Rust), silenced by `@_name`. `breaksOut()` now receives
    the label of the loop and also counts the `break @label`s inside the nested loops (E0400, W0004). No new
    opcode, `.ikb` unchanged.
  - **Tests**: `loops/labels` (labeled continue and break from two levels, `else` of the labeled loop skipped,
    closures in the inner loops with upvalues closed by `continue @outer`/`break @outer`), errors E0107 (also from a
    nested function) and E0108, W0008, E0400 with `break @outer` from an inner loop, `continue @outer` that does not
    end the loop, tests of scanner, parser and balanced stack (`VmStackTests`).
  - Verified locally: GCC Debug, GC stress, ASan+UBSan.
- 14/11/2026 (T25): choices and discoveries.
  - **Decisions of the user**: **reopenable** namespaces (the following declarations add members); allowed
    members `fun`, `var`, `const`, `namespace` (mutable state too).
  - **Syntax**: token `COLON_COLON` (`::`) and keyword `namespace` (`END_OF_FILE` = 58). `namespaceDecl` only at
    the top level or in a namespace (**E0109**, parser), with only declarations inside (**E0110**: the code that runs
    belongs to the script). A qualified name `a::b::c` becomes **a single identifier token** with the whole
    text and the overall span: variables, calls and assignments work without new nodes of the AST, and the
    compiler resolves the names by text. `NamespaceStmt` in the AST.
  - **Semantics and implementation**: the members live in the scope of the script (slots of the frame of the script, for
    its whole duration) with the qualified name (`geo::area`). The scope of a namespace is a **view**
    (`Environment` with a prefix and a "storage" = scope of the script): `define()` records `prefix + name` in the
    storage, `findLocal()` tries `prefix + name` and then the outer scopes (containing namespaces, then the top level),
    the stack is that of the outer scope. The `Symbol::Kind::Namespace` symbols hold the scope of the namespace
    (`weak_ptr`: otherwise a cycle scope of the script → symbol → scope of the namespace → scope of the script, found by
    LeakSanitizer; the scopes are owned by the compiler during the compilation).
  - **Hoisting**: the compiler "flattens" the namespaces of the top level (`flattenNamespaces()`): the members become
    statements of the script, each with the scope of its namespace, in the order of the source. `declareBlockFunctions`/
    `beforeBlockStatement` use the scope of every statement and `BlockFunctions` receives the prefix of each (names
    looked up as in the scopes: `area` in `geo` is `geo::area`). So the functions of all the namespaces are hoisted
    together with those of the top level: **mutual recursion between namespaces** and use before the declaration, with the
    same E0203 check on the captured variables. The variables of a namespace are members only after their
    declaration (as at the top level).
  - **Diagnostics**: **E0207** "namespace `geo` has no member `are`" (did you mean among the members), **E0208** "`x` is
    not a namespace", **E0209** namespace used as a value, E0200 "undefined namespace" for the unknown
    prefix, E0201 for a name already used by a variable/function. The warnings of the members use the
    qualified name ("function `geo::area` is never used", help `geo::_area`); the namespaces are not reported as
    unused. "did you mean" inside a namespace also proposes its members without the prefix.
  - **Tests**: `tests/programs/namespaces/` (qualified and unqualified access, nested, state, reopening, mutual recursion,
    shadowing and scope, closures over the variables of a namespace), errors E0207-E0209, E0200, E0201, E0109, E0110 with
    golden files, tests of scanner (`::`, `: :`, `::` in the strings) and parser.
  - No new opcode, `.ikb` format unchanged. Verified locally: GCC Debug, GC stress, Release,
    ASan+UBSan.
- 14/11/2026 (T26): choices and discoveries.
  - **Decision of the user**: `ikizamac` produces **a single `.ikb`** with all the modules.
  - **Syntax**: keywords `import`, `export`, `as` (`END_OF_FILE` = 61; `as` can no longer be used as a name).
    `import "path" (as name)?;` only at the beginning of the file (**E0111**), `export` in front of `fun`/`var`/`const`/
    `namespace` only at the top level of a file (**E0112**; exporting a namespace exports all its members). Node
    `ImportStmt`; `Stmt::isExported()`.
  - **Loading** (`compileProgram()` in `pipeline.h`, in the library of the compiler because the driver does not
    link the compiler): interface `ModuleLoader` (`identify()` for the identity of a file, `read()`), with
    `FileModuleLoader` (`weakly_canonical`: symbolic links, `..`; paths always converted from/to UTF-8 with
    `u8string`, D7) and `MemoryModuleLoader` for the tests. Depth-first visit from the main file: path relative to the
    importing file, file not found **E0210**, cycle **E0211** with the chain (`a.iki -> b.iki -> a.iki`, error
    on the import that closes the cycle), invalid file name without `as` **E0213**. The order of execution is the
    post-order of the visit (every module after those it imports, only once: the diamond initializes the common module
    once). The names of the modules in the diagnostics are relative to the directory of the main file.
  - **Compilation** (`Compiler::compileModules()`): a single script; every module is a scope with the prefix
    `$<index>::` (it is not a valid name, so it does not collide) in the scope of the script, like the namespaces of T25;
    an import defines in the importing module a "module alias" namespace symbol towards the scope of the imported
    module. The qualified names are now resolved **one component at a time** (`findName()`/`findMember()`):
    through an alias only the exported members are visible (**E0212** "is private to module", label on the
    declaration in the other file); the prefix of the modules does not appear in the messages. The functions of the modules are
    hoisted as at the top level, but a closure is never created before the start of its module (found by
    a test: otherwise it captured variables of the imported modules not declared yet, ICE). The name of an imported
    module shares the space of the names (E0201 with another declaration, "previous definition of the
    module"). The exported members are not reported as unused.
  - **Several files in the diagnostics**: `Span::fileId` is now really filled in (scanner with `fileId`, the spans
    built by the parser propagate it); `DiagnosticRenderer` accepts several `SourceFile`s and shows a section per file
    (`-->` for the file of the main label, `:::` for the others, like rustc); the diagnostics are sorted by
    file and position.
  - **Runtime errors**: the VM receives the names of all the files (`interpret(function, files)`); every entry of the stack
    trace takes the file from its span (the instructions that can fail and the calls always have a span).
  - **`.ikb` format 2.0** (major: the layout changes): in place of the name of the source, the table of the source files
    by file id (main, then modules); the reader checks that every span refers to a file of the table.
    Reference files regenerated. `ikizama` looks for the sources of the modules relative to the directory of the main
    file (then next to the `.ikb`).
  - **Test harness**: `runSource` always uses `compileProgram` (options `moduleLoader` and `mainPath`); the tests of the
    multi-file programs are folders in `tests/programs/modules/<case>/` with `main.iki` (the other files are
    modules, not test cases). Cases: simple import and with an alias, exported namespace, shared state, diamond,
    path with `..` and non-ASCII file name, private member, missing file, cycle, invalid name, type error with
    labels in two files, runtime error with a stack trace over two files. e2e tests with `ikizamac` + `ikizama` and
    `ikizama-dev` on two files. Tests of the format for the table of the files.
  - **Not done / simplifications**: no warning for an unused import; the upper/lower case of the paths on
    case-insensitive file systems is normalized only as much as `weakly_canonical` does it (Windows yes, macOS
    depends): to verify with the CI. The single-file programs keep using the scope of the script without a
    prefix.
  - Verified locally: GCC Debug, GC stress, Release, ASan+UBSan (46 CTest tests).
- **T49 (14/11/2026)**:
  - **No new dependency**: the extension (`editors/vscode/`) is made only of JSON (manifest, TextMate
    grammar, language configuration, snippets) plus an `extension.js` in plain JavaScript, without
    TypeScript, npm or a build step. It is installed from a `.vsix` created by `editors/vscode/make-vsix.cmake` (only CMake: a `.vsix` is a
    zip with a manifest) and `code --install-extension`; a symbolic link in `~/.vscode/extensions` **is not enough** (the
    recent versions of VS Code load only the extensions registered in `extensions.json`, tried). Node.js, `vsce`, `@vscode/test-electron` and the `.vsix` package from the CI are postponed to
    T54, where they are needed anyway (LSP client).
  - **Execution**: the commands "Run File" (`Ctrl+F5`, button ▷) and "Compile File" run `ikizama-dev run` or
    `ikizamac` as tasks of VS Code in the folder of the file, with `--color never`; the problem matcher `$ikizama`
    (`error|warning[CODE]: message` + line `-->`) brings into the Problems panel compile errors, warnings and
    runtime errors (only the main label). Tasks of type `ikizama` also from `tasks.json`; settings
    `ikizama.toolsPath` and `ikizama.compilerArguments`.
  - **Tests**: CTest `editors_vscode` (`tests/editors/check_vscode.cmake`, only CMake): all the JSONs
    of the extension valid and keywords of the grammar **equal** to those of the scanner (read from
    `scanner.cpp`), so whoever adds a keyword must update the grammar. The negative case verified too
    (missing keyword, broken JSON). There is no automatic test of the colouring (it requires
    `vscode-textmate` with Node): visual check to do in VS Code.
  - **Not done**: icon of the `.iki` files, tests with `@vscode/test-electron`, `.vsix` package (T54).
- 15/11/2026 (T27): choices and discoveries.
  - **Decisions of the user**: the natives that accept several types are **overloads** (several signatures per name, chosen at
    compile time from the types of the arguments; reserved to the natives until the generics of T33); for the short names
    a **general `use` statement** (`use io::println;`, `use a::b as c;`) valid for libraries, namespaces and modules.
  - **Runtime** (`common/native.h`): `NativeFunction` (module, name, `Type`, `std::function` that receives
    `NativeContext&` and the arguments), `NativeModule` (overloads by name), `NativeRegistry`; `NativeError(code,
    message)` for the runtime errors. The value is a `NativeFunctionObject` object in the constant of the chunk (not in the
    heap: the function belongs to the registry, which must outlive the code). `Call` recognizes a native and runs it
    without a frame: arity checked (E0503), step counted (step limit), GC after the call. The VM implements
    `NativeContext` (`out()`, `makeString()`): to extend in T45. Stack trace with the native as the innermost frame,
    `at math::sqrt (native)`, position = the call (`StackTraceEntry::native`).
  - **Standard library** (`src/core/stdlib`, new CMake library linked by compiler and driver; catalogue
    `docs/stdlib.md`): `io` (`print`/`println` for none/bool/int/real/string, `println()`), `math` (`abs`, `min`,
    `max` int and real, `sqrt`, `floor`, `ceil`), `strings` (`length`, `substring` in characters, `toString`,
    `parseInt`), `time` (`clock` monotonic in seconds, `now` in ms). New runtime error **E0505** (invalid
    argument); `math::abs` of the minimum `int` is E0501. Postponed: `parseReal` (`from_chars` for the doubles is not reliable
    on Apple Clang), int/real conversions and roundings (T41).
  - **Compiler**: `import io;` (name without quotes, `ImportStmt::isLibrary()`) resolved by `compileProgram()`
    in the registry (`CompilationOptions::natives`, default `stdlib::standardLibrary()`; **E0214** unknown library,
    with "did you mean"). `compileSource()` now goes through `compileProgram()` (a file that imports only libraries). A
    library is a scope with the prefix `%io::` (like the modules of T26) with `Symbol::Kind::Native` symbols (the
    overloads, no slot of the stack, never captured as upvalues). The analyzer chooses the overload: in a
    call from the types of the arguments (**E0307**), as a value from the expected type (`analyze(expr, expected)`: declared
    type of the variable, parameter, return type; **E0308**); with a single overload the normal path holds
    (E0300/E0304). The compiler emits the chosen native as a `Constant`.
  - **`use`**: new keyword (`END_OF_FILE` = 60: `print`/`println` removed), only at the top level of a file or in a
    namespace (**E0113**), after the imports; the path must be qualified. The name is a symbol
    `Symbol::Kind::Alias` (name of the target + scope of the `use`) that `Environment::findName()` always follows
    (protection from the cycles): alias and target are the same thing (also to assign a variable). Declared
    at the beginning of the scope like the functions (`flattenNamespaces`), the `use` checks the target at its own point
    (the functions always, the variables only if declared before). `BlockFunctions` follows the aliases (also the first
    component, `use n::m;` then `m::g`) for the hoisting and the captures: without it, an ICE (found by a test).
  - **`print`/`println` removed**: keywords, `PrintStmt`, opcode `Print`. **`.ikb` format 3.0** (opcodes
    renumbered) with the constant tag 6 "native function" (qualified name + signature), resolved by
    `BytecodeReader(const NativeRegistry*)`: a file that uses an absent native is refused. Reference files
    regenerated. TextMate grammar: `use` among the keywords, `print`/`println` no longer highlighted.
  - **Migration** with a script: `println x;` → `println(x);` (same length up to the value: the columns do not
    change) and `import io; use io::println;` added to the first line of code (or after the last import); moved
    the columns of the expectations on that line. Output and values unchanged (the tests check them); golden `.stderr`
    regenerated and reviewed (only the text and the columns of the migrated lines change). The suggestion for
    `prinln 'x';` now explains `io::println`.
  - **Tests**: `tests/programs/stdlib/` (every function, runtime errors with stack trace, native as a value and as an
    argument, type errors, E0214/E0207/E0200/E0201/E0202/E0307/E0308), `tests/programs/use/`, the multi-file case
    `modules/libraries`, `nativetests.cpp` (registry, constants, `.ikb` round trip, unknown native), parser.
  - **Not done / simplifications**: no warning for an unused import or `use`; `export use` does not exist
    (a `use` in an exported namespace becomes a member of it); after a `use` with a wrong target, the uses of the name
    give a second error (E0200). For **T28**: `import geo;` will first look in the registry of the native libraries and
    then in the search path. For **T45**: an application registers its own module (`stage`) in a
    `NativeRegistry` (with `addStandardLibrary()` if needed) and passes it to `compileProgram()` and to `BytecodeReader`.
  - **Robustness**: the verifier does not check the types, so the VM checks the types of the arguments before
    calling a native (a corrupted `.ikb` does not make it read an integer as a string: "corrupted binary"; test in
    `bytecoderobustnesstests.cpp`).
  - Verified locally: GCC Debug, GC stress, Release, ASan+UBSan (49 CTest tests); format with clang-format 19.1.5
    (wheel of PyPI in a temporary folder, with the permission of the user).
- 15/11/2026 (plan): the classes divided in two (decision of the user). **T34a** (simple classes without inheritance
  and classes of the host, depends only on T27) goes before **T45**, which uses the classes of the host for the objects
  of the host: the API of an application immediately has the form with the methods (`hana.say("…")`) and does not change with T34.
  T34 (inheritance, `override`, `super`, abstract ones, visibility) stays after T32/T33: without `is` and narrowing
  the inheritance is of little use. Also added **T35a** (predefined `list<T>`/`map<K, V>` without generics, final
  syntax), which T35 will redo as generic classes. To fix in T45: the pool of the objects
  (`ikiObjectPool()`, `constant.h`) is a global singleton, to make per-thread in order to have several VMs in parallel.
- 15/11/2026 (plan): T44 divided (decision of the user). **T44a** (strings, formatting, utf8, math, random numbers
  with a seed; depends on T35a and T41) is the first part; **T44** (files, os, stdin/stderr) stays
  after T35 and T42.
- 15/11/2026 (T34a): choices and discoveries.
  - **Decisions of the user**: constructor `fun init(...)` (optional), instances created by calling the class
    (`Point(1.0, 2.0)`); fields with the default of the type like `var`, those of class or function type assigned by `init`
    before every other use of `this` (check of the compiler); `this.` always mandatory for the members in the methods;
    methods usable as values, bound to the instance.
  - **Choices made here** (to review if needed): the **type of a field is mandatory** (E0116: it is part
    of the interface, and avoids analyzing the values before the names of the program exist); `==`/`!=` by identity
    only between instances of the same class; the class is not a value (E0215); no warning for unused classes, fields or
    methods; inside a method a name that is a member suggests `this.` (help of E0200).
  - **Implementation without class objects at run time**: a method is a function of the program with `this` as first
    parameter, declared in the scope of the members (prefix `Point::`, like a namespace) and so hoisted and checked
    by `BlockFunctions` like the others (captures, E0203); `init` is always generated, with at its start the assignments of the
    fields with a value or default (`this.f = ...`, AST nodes created by the compiler) and at its end `return this`. The calls
    are static (no dynamic dispatch until there is inheritance, T34): `p.m(a)` loads the function of the method
    (resolved by symbol, `resolveSymbol()`, also when the name of the class is not visible), then `p`, then the
    arguments. The body of a method sees the scope that contains the class, not the members (that is why `this.` is
    mandatory without ambiguity). `BlockFunctions` considers `p.m` a dependency on every method named `m` and the name
    of the class a dependency on `init` (conservative).
  - **Types**: `Type` has the kind `Class` with a unique name (`$1::geo::Point`, with the prefix of the module; `stage::Actor`
    for the host) and a name for the messages; the class names written in the types are resolved after `flattenNamespaces()`
    (all the classes are known) in a pass over all the declarations (`resolveTypes()`, mutable setters in the AST);
    E0200 "undefined type", **E0222** "not a type". In the `.ikb` signatures a class is its unique name.
  - **VM and `.ikb` format 3.1** (minor: only additions): constant 7 "class" (`ClassDescriptor`: name and names of the fields),
    opcodes `NewInstance`, `GetField`, `SetField`, `BindMethod`; objects `Instance` (fields children in the GC), `BoundMethod`
    (method and instance; `Call` expands it), `HostInstance`. `GetField`/`SetField` check object and index at run time
    (the verifier does not know the types: corrupted binary). `hasType()` recognizes the classes for the arguments of the
    natives.
  - **Classes of the host** (`NativeClass` in `native.h`): native methods (with the instance as first parameter, name
    `stage::Actor::say` in the `.ikb`), optional constructor (`stage::Actor::init`; without it, **E0221**),
    `NativeContext::makeInstance(klass, std::shared_ptr<void>)`: the deleter of the `shared_ptr` is the finalizer, called
    when the GC collects the instance or with the VM. C++ tests in `hostclasstests.cpp` (also in GC stress: all the
    instances finalized).
  - **New diagnostics**: E0114 (class not at the top level), E0115 (statement in a class), E0116, E0215–E0222,
    E0309 (members of a type that is not a class), E0403 (`init` with a return type or value); E0202 also for
    the assignment to a method. E0105 ("classes are not supported yet") is no longer used.
  - **Tests**: `tests/programs/classes/` (fields, constructors, references, chains, methods as values, function fields,
    classes in the namespaces and closures over `this`, cycles collected by the GC, every error), `modules/classes` (exported
    class), parser, types, opcodes, verifier, robustness (`GetField` on something else), example `examples/classes.iki`
    (CTest `e2e_example_classes`), TextMate grammar (`class`, `this`) and snippets.
  - Verified locally: GCC Debug, GC stress, Release, ASan+UBSan (50 CTest tests).
  - **Not done / simplifications**: the check of the fields in `init` is conservative (only the assignments at the
    first level of the body count; `this.next = this;` is allowed); a `var` declared before a class with the same name
    used as a type gives "undefined type" instead of "not a type" (the types are resolved before the variables exist);
    no `const` for the fields; no static methods; a method that captures variables declared after the class can
    give E0203 also for uses of methods with the same name of other classes (dependency by name).
- 15/11/2026 (T45): choices and discoveries.
  - **Decisions of the user**: C API postponed to T29 (only C++ now); simple memory limit right away (T47 will
    refine it); the objects of the host are the classes of the host of T34a.
  - **API** (`src/embed`, header `ikizama/embed.h`, library `ikizama::embed`, guide `docs/embedding.md`): `Vm`
    (compile/compileFile/load/loadFile → `Program`; `run`; `get`/`set` of the exported variables; `call` by name,
    `invoke` by function value; `newInstance` of a class of the host; `interrupt`), `Value` (scalars, strings,
    functions and instances with their static type, kept alive with a "pin" in the VM, expired when the VM is destroyed),
    `Result<T>`/`Error` (no exceptions through the API: compile errors with rendered text, load errors,
    runtime ones with a stack trace, usage ones), `Library` (functions of the host typed with C++ types), `HostError` (**E0508**).
    The name `call` for the function values was ambiguous with the strings (implicit conversion into `Value`): `invoke`.
  - **Exports**: the host sees only the names exported by the main file (`export`, members of the exported namespaces, with
    the qualified name); the compiler collects them in `Function::exports()` (name, slot of the top-level variable,
    kind, type) and the **`.ikb` format 3.2** saves them after the script (the 3.0/3.1 files can still be read, without the table).
    The arguments of a call from the host are checked against the signature (`Usage` error, never a crash).
  - **Reentrant VM**: the execution loop is `run(stopDepth)`; `VirtualMachine::call()` calls a closure, a
    native or a bound method from the host or from a native (host → script → host at any depth), with a marked
    frame (`returnIp == nullptr`) whose `Return` goes back to the host; after an error the state is restored (stack,
    frames, upvalues) and the program can be called again. The stack trace shows `at <host> (native)` and, below, the code that
    had called the native. The arguments of the natives are copied before the call (the stack can grow in the
    call back); the stack no longer reserves a million values (1024). The exceptions of the host other than `NativeError`
    become E0508.
  - **Limits**: steps for every run and every call of the host; approximate memory (`ikiobject::memorySize()`,
    counted by `GarbageObjectsList`) checked after every collection, with collections also by a threshold of bytes
    (**E0506**); thread-safe `interrupt()` checked at every step (**E0507**); `addStandardLibrary(registry, {"math"})`
    for a sandbox without `io`.
  - **No global state**: the pool of the objects is `thread_local` (with a flag for the objects freed after its
    destruction); the objects of the constants are born marked (permanent `GarbageObjectsList` of the chunks), so the GC of
    a VM does not write them and a `Program` can run in several VMs and threads together (test with eight threads).
  - **CMake package**: `cmake/Install.cmake` installs common, stdlib, compiler, vm, embed, the headers and
    `ikizamaConfig.cmake` (dependencies ICU and magic_enum with `find_dependency`; version of the project 0.1.0, equal to
    `IKIZAMA_VERSION`); includes of the headers with `BUILD_INTERFACE`/`INSTALL_INTERFACE`. Verified by hand: install into
    a temporary folder, and an external project with `find_package(ikizama)` and the vcpkg toolchain compiles and runs
    the example. There is no automatic test of the package (it would require configuring a project with vcpkg in the CI).
  - **Example** `examples/embedding` (library `stage` with the class `Actor`, call of a function of the script with
    an actor of the host, wrong argument refused), compiled with the project (`IKIZAMA_BUILD_EXAMPLES`) and
    run by the CTest `e2e_example_embedding`.
  - **Tests** (`tests/embed`): exports, get/set, errors as values (compilation, runtime with the VM that goes on, failed
    top level), typed functions of the host and exceptions, nested calls host → script → host with an inner error,
    function values and instances kept alive by the host and refused by another VM, objects of the host finalized when
    the host does not hold them, limits of steps and memory, interruption from another thread, sandbox, `.ikb` between two VMs, eight VMs
    in parallel; robustness of the format (table of the exports, 3.1 file).
  - **Discovered by ASan**: the functions of the methods generated by `flattenClass()` (T34a) lived only in the local list
    of the statements, while symbols and `ClassTable` point at them also afterwards: now the compiler holds them
    (`m_generatedMethods`).
  - Verified locally: GCC Debug, GC stress, Release, ASan+UBSan (52 CTest tests).
  - **Not done**: C API (T29); the executables `ikizama`/`ikizama-dev` do not use the API (D5: `ikizama` must not link
    the compiler, the API contains it); values of the host other than the instances (lists and maps with T35a); the value of
    a script that is a function or an instance reaches the host as `none` (`run()` goes through `Variant`).
- 15/11/2026 (T35a): choices and discoveries.
  - **Decisions of the user**: `for (k, v in m)` and `for (k in m)` (and `for (i, x in l)`), maps in insertion
    order, missing key = runtime error (with `contains`/`get(k, default)`), modification during the iteration =
    runtime error.
  - **Types**: kinds `List`/`Map` in `Type` (`Type::list()`, `Type::map()`, `element()`/`key()`/`value()`; the types
    of the elements are in the shared data of the functions); written `list<T>`, `map<K, V>` (contextual names in the
    parser of the types, no new keywords); in the `.ikb` signatures `list<int>`, `map<string,int>`. Keys only
    `int`/`string`/`bool` (**E0311**, also in the declared types). New keyword `in` (`END_OF_FILE` = 61).
  - **Syntax**: literals `[...]` and `{k: v}` (in expression position: a `{` at the start of a statement stays a
    block), `c[i]` and `c[i] = v` (`IndexExpr`), methods with `.` (only called, **E0313**), `for-in` as a form of
    `ForStmt` (`setIn()`): labels, `break`/`continue`, `else` reuse the code of the loops. The type of the empty
    literals comes from the expected type (declarations, parameters, fields, returns, nested elements), **E0310** otherwise.
  - **Runtime**: `ListObject` and `MapObject` (vector of pairs + hash index by key; a version counter
    changes with the length); opcodes `NewList`, `NewMap`, `Container <operation>` (18 operations, effect on the stack
    in `containerOperationEffect()`, used by the verifier); the VM checks the kind of the operands (corrupted
    binary). The `for-in` uses three hidden variables (container, version, position) and `CheckVersion` at every turn;
    the variables of the loop are new at every iteration (the closures keep their value). Runtime errors **E0509**
    (index out of range, `pop` of an empty list), **E0510** (missing key), **E0511** (modification during the
    loop). Variables and fields of container type without an initial value start empty.
  - **`.ikb` format 3.3** (only additions). In the embedding API lists and maps reach the host as opaque values
    (`Value::Kind::Object` with the type): reading their elements from the host is to be done (with T44a or when needed).
  - **Tests**: `tests/programs/containers/` (methods, ordered maps, nestings with classes and functions, loops with
    positions, `continue`, labels, `else` and closures, GC, every error), parser, types, opcodes, robustness
    (operations on wrong values), TextMate grammar (`in`).
  - Verified locally: GCC Debug, GC stress, Release, ASan+UBSan.
  - **Not done**: methods of the containers as values; `slice`, sorting and other methods (T44a/T35); negative indexes;
    comparison by content (`==` is the identity).
- 15/11/2026 (T28): choices and discoveries.
  - **Decisions of the user**: **dynamic linking at load time** (the program names the library and the symbols
    it uses; the VM looks for it and links it when it loads it); extension **`.ikl`** (same container as the `.ikb`, with a
    flag); compatibility by **version + symbols** (declared version, shown in the errors; every used name must
    be there with the same kind and type); **classes exportable right away**.
  - **Model**: every library is a unit with its own script. The names imported from a compiled library are
    **upvalues of the script** that uses them (`Symbol::external`, `ExternalName` in `environment.h`, recorded at the first use
    in the table of the imports of `Function::imports()`: upvalue `i` = imported name `i`); the nested functions
    capture them like every upvalue of the script. The VM (`vm/linker.h`, `link()`) finds the libraries by name, also those
    imported by the libraries, checks the names and the types, and `interpret(LinkedProgram)` runs every library **once**,
    in order, leaving its top-level variables on the stack (the upvalues stay open on those slots: the state is
    shared by all the importers); then the program, with its base (`global()` of the host is relative to it).
  - **`.ikb` format 3.4** (only additions): flag bit 1 "library" with name and version after the version of the compiler,
    table of the **classes** of the library (exported name, unique name, fields, methods with slot and type), table of the
    **imports** (libraries with the version at compile time, imported names with kind and type, classes whose layout the program
    uses). The verifier allows upvalues in the script only as imported names.
  - **Classes**: unique name with the name of the library, `%geo::Point` (`%` like the scopes of the native libraries: it cannot
    coincide with a class of the program), shown as `geo::Point` (`Type::shownClassName()`). The importer receives a
    `ClassInfo` with the declared fields and methods without a body (the functions are external names of kind `Method`); the
    layout (fields) enters the imports when the program creates instances or uses fields, and the linking compares it.
    The classes that are not exported are in the table too (the instances can arrive from the exported functions).
  - **New errors**: E0223 (library not usable at compile time: invalid file, a program, another
    library), E0224 (a library that imports itself), new range **E0600–E0699** for the linking: E0600
    library not found, E0601 incompatible (missing name, different kind or type, changed method, different fields; with
    the installed version and that of the compilation), E0602 libraries that import each other (possible with versions
    compiled at different times), E0603 invalid file at linking. Exit code **4** of
    `ikizama`/`ikizama-dev`.
  - **Tools**: `ikizamac --lib <name> [--lib-version <v>]` (output `<name>.ikl` next to the source); `--lib-path`
    for `ikizamac`, `ikizama` and `ikizama-dev`; then `IKIZAMA_PATH` (`;` on Windows, `:` elsewhere; read in UTF-16 on Windows) and
    **`<prefix>/lib/ikizama`** (choice made here: the folder of the installation next to `bin/`, with
    `platform::executablePath()`). `ikizama-dev disasm` of a `.ikl`/`.ikb` shows interface and imports.
  - **Embedding**: `Options::libraries` (`FileLibraryLoader` or `MemoryLibraryLoader` for the bytes in
    `common/library.h`), `Vm::compileLibrary()`, errors of kind `Link`; `load()` refuses a library.
  - **Stack trace**: the libraries have their own source files; the VM moves their ids after those of the program (map
    chunk → offset, without modifying the shared functions), `<geo>` for the top-level code of a library.
  - **Choices made here** (to review if needed): a library is a main file (with its modules, like a
    program) instead of a list of files; the version is free text (default `0.0.0`); the members of an exported
    namespace no longer give W0003 (it was a defect of T26, evident with the libraries); E0207 says "library" for the
    libraries.
  - **Tests**: `tests/core/vm/librarytests.cpp` (exported names and shared state, private types and names, classes also not
    exported, library of libraries and the same library from several modules run once, GC stress, missing library,
    compatible and incompatible versions, invalid files, cycle, runtime error with a stack trace in the files of the
    library); e2e `e2e_library_*`; embed `compiledLibraries`; format `libraryAndImports`. The **CI job across
    platforms** of the plan is a test with reference files (`tests/core/vm/libraries/shapes.ikl` and `app.ikb`,
    written on Linux, linked and run by the CI on Windows, Linux and macOS; `IKIZAMA_BLESS=1` regenerates them) instead of
    a job with artifacts.
  - Verified locally: GCC Debug, GC stress, Release, ASan+UBSan (63 CTest tests).
  - **Not done**: "did you mean" among the compiled libraries; the source code of the libraries in the runtime errors;
    hot reload (to do as a separate task); re-exporting the names of another library;
    a library imported only for the types of its classes (from another library) is required at linking anyway.
- 15/11/2026 (plan): **the smart features in VS Code become a priority** (decision of the user, after the
  comparison between three levels: textual completion in `extension.js`, compiler queried from the command line,
  semantic model + LSP). The third is done: order **T50 → T51 → T54a**, before T41/T44a. T54 divided: **T54a**
  (LSP client in the extension, depends on T49 and T51) and **T54** (debugger, formatter, publication; depends on
  T54a, T52, T53). T50 updated for classes, containers and compiled libraries and with `membersAt()` for the
  completion after `p.`. The critical point is T50: today the semantic analysis starts only on programs without syntax
  errors, while the editor compiles incomplete text at every key. For T51 the JSON library remains to be decided
  (new dependency, `nlohmann-json` from vcpkg, or an internal parser).
- 16/11/2026 (T50): choices and discoveries.
  - **Where**: `SemanticModel` (`compiler/semanticmodel.h`, plain data: symbols, occurrences, scopes with their
    ranges, types of the expressions, accesses to the members, calls, members of the classes, structure of the files; UTF-16
    offsets like LSP, `offsetOf()`/`positionOf()` for the LSP positions) and `SemanticRecorder` (`semanticrecorder.h`) in the
    library `ikizama::core::compiler`, not in a new library: the recorder lives inside the compilation.
    `CompilationOptions::semanticModel` → `Compilation::model`. Without the option no cost (a null pointer);
    with the option, on a generated program of 10,001 lines: Release 142 ms → 167 ms (+18%), Debug 1.24 s → 1.46 s
    (measured with a manual test `DISABLED_LargeProgramTiming`, then removed).
  - **Recording**: `Environment::define()` tells the recorder (every scope inherits it from its parent;
    `Environment` is now `enable_shared_from_this`): the recorder keeps the scopes alive until `finish()` and reads the
    symbols at the end, with all their flags. The ranges of the scopes are given by the compiler (files, namespaces, classes,
    libraries, functions with signature and body, blocks, loops); the references by the analyzer (names, also the parts of
    `a::b::c` written without spaces, assignments as writes, constructors, overloads of the natives, members) and by the
    compiler (`use`, labels of the loops). The occurrences generated by the compiler at the declaration (the assignments
    of the fields in `init`) are discarded. Queries: `symbolAt`, `definition` (a module → its file),
    `references`, `visibleSymbolsAt` (innermost scope; the variables declared later in the same function are not
    seen; after `a::`/`a::b::` the members, only the exported ones for a module), `membersAt` (after `p.`, also with the name
    missing or partial; empty list after a `.` of unknown type), `membersOf`, `typeAt`, `signatureAt` (also without
    `)`, active parameter counting the commas outside of parentheses and strings, overloads of the natives with the chosen one
    active), `documentSymbols` (from the AST: namespaces, classes with fields and methods, nested functions, variables).
  - **Incomplete code**: the scanner with `setRecovery(true)` goes on after the errors (character skipped, string
    closed at the end of the line, escape kept, number out of range = 0); the parser recovers in place a missing `;` at the end of a
    statement (not in the header of the `for`; if the token after is on the same line it skips to the next statement),
    missing closing `)`/`]` (calls, parentheses, conditions of `if`/`elif`/`while`, indexes), missing expression
    (new node **`ErrorExpr`**, type Error without messages) and missing name after `.` (`Token::missing()`, empty name).
    After the first error of a statement the other errors of the same statement are not reported: the existing golden
    files have not changed. With the model the compiler also runs with syntax or import errors, in a
    **tolerant** way (`Compiler::setTolerant`: `break` outside of the loops, `import`/`namespace` in the blocks, functions not
    declared in a block are skipped instead of being ICEs) and its diagnostics are not reported: **the diagnostics
    are identical with and without the model** (test). An ICE during the construction of the model goes into
    `SemanticModel::internalError()` (with syntax errors it is not reported to the user).
  - **Fuzz**: every prefix of the programs of `tests/programs` (CTest `compilertests_semantic_fuzz`, a separate test to
    run in parallel): by default after the tokens that leave the code incomplete and one token out of three (about 10 s in
    Debug: a compilation costs ~1 ms in Debug), with `IKIZAMA_FUZZ_ALL=1` at every character (8 s in Release, over a
    minute in Debug; it passes). It found **two pre-existing bugs**, corrected with a golden file each: a member of a value
    whose declaration has an error (`const a = Q(1); a.x;`) was an ICE ("a member access without analysis") also
    in the normal compilation (now `emit()` does not generate code for the expressions of type Error); `while (1) {}`
    made an assertion fail in Debug (`toIkiBool()` on an integer in `alwaysTrue()`; a constant condition that is not
    `bool` now counts as true, so it does not produce a cascading E0400).
  - **Documentation**: the scanner keeps the `//` comments as trivia of the following token (`Token::comments()`, with
    `ownLine`; the final comments go to the end-of-file token), useful also to T52. The parser derives from them the documentation
    of the declarations (`Parser::documentation()`, by token of the name): the comments on lines of their own right before the
    declaration (without empty lines in between; `///` and `//` equal), otherwise a comment after the declaration on its
    last line. It holds for functions, variables, constants, namespaces, classes, fields and methods.
  - **JSON**: `ikizamac --diagnostics-format=json` (`common/diagnosticjson.h`): a document on stdout, LSP positions,
    all the labels, notes and helps; format in `docs/tools.md`, e2e `e2e_diagnostics_json*`. The problem matcher
    of the extension of T49 stays on the text (it already works): in VS Code the diagnostics will come from the language server.
  - **Not done** (for T51): the **cache** of the unmodified modules. The measurements do not make it urgent (167 ms for
    10,000 lines in Release) and a cache needs an owner that outlives the compilations (the server);
    moreover the AST is not reusable as it is: the compiler modifies it (`resolveTypes()` writes the resolved types
    of the classes) and annotates it (analysis). To decide in T51 with the measurements of the server (reusing at least tokens and AST by
    making the resolution of the types idempotent). Moreover: the **names of the classes in the type annotations** are not
    occurrences (the types have no spans: rename and references of a class incomplete until the parser gives a span
    to the names of the types); the native functions have neither parameter names nor documentation (signatures with only the types); a name
    used through `use` is a reference to the target, not to the alias; the keywords to complete are the job of the
    server. `Parser::match()` now takes a `std::initializer_list` (before, a `std::list` allocated at every call).
  - Verified locally: GCC Debug and Release, ASan+UBSan (66 CTest tests; the fuzz under the sanitizers lasts ~50 s), full
    fuzz `IKIZAMA_FUZZ_ALL=1` in Release.
- 16/11/2026 (T51): choices and discoveries.
  - **JSON** (decision of the user): internal parser and writer, `common/json.h` (`json::Value` with the objects in
    insertion order, `parse()` with a nesting limit, `quote()` used also by `diagnosticjson`); no
    new dependency.
  - **Structure**: library `src/core/lsp` (`protocol.h`: URI ↔ paths with drive letters and UNC, UTF-16 positions →
    UTF-8 bytes, `Content-Length` framing tolerant of `\n`; `server.h`: `Server::handle()` for a message,
    `compilePending()`) and the executable `ikizama-lsp` (installed in `bin/`): a thread reads the messages, the thread of the
    server handles them in order and compiles after 250 ms without changes; an incoming change **cancels** the
    compilation in progress (`CompilationOptions::cancel` / `Compiler::setCancel`, checked before every file and every
    first-level statement, exception `CompilationCancelled`). Choice: the compilation runs in the thread of the server
    (not in a third thread): the requests that arrive during a compilation wait for its end, but the reading does not
    block and the cancellation is immediate. A request on a changed document compiles it right away (the answers never
    use an old model). `platform::setBinaryStdio()` for Windows.
  - **Documents**: every open document is the main file of a program; the modules are read from the open documents,
    then from the disk (overlaid `ModuleLoader`); a change marks as to be recompiled also the open documents that import
    the file. **Diagnostics**: of the document and of the imported modules that are not open (an open module publishes its own); with
    syntax errors in the document the diagnostics of the modules stay the previous ones (otherwise they would disappear at every
    key); codes with a link to `docs/errors.md` (anchor computed like GitHub from the title of the embedded catalogue), secondary
    labels as `relatedInformation`, notes and helps in the message and the helps also in `data` (for the code actions).
  - **Features**: completion (members, `a::`, visible names + keywords, files after `import "`), hover (signature in the
    syntax of Ikizama, every overload of the natives, documentation, library), definition (a module → its file),
    references, highlighting (read/write), symbols of the document and of the workspace (`.iki` files of the folders
    of the workspace, recompiled only if changed on disk, at most 2000 files and 500 results, stable order),
    signature help, rename with `prepareRename`, semantic tokens, inlay hints of the inferred types, code actions ("did you
    mean", `_` for the unused names). **Rename**: refused for the names of the libraries, for a module with the name of the
    file, for invalid names or keywords (the labels want `@`), for a name already declared in the same scope
    (E0201) and when it would change what a name refers to: a use of the symbol would find a more inner declaration
    with the new name, or a use of another symbol with the new name would find the renamed one (more inner).
  - **Postponed by T50, done here** (decision of the user): the **names of the classes in the types** are occurrences (the parser
    collects the tokens of the names in `parseTypeSignature()` and gives them to the declarations, `Stmt::typeNames()` and
    `ClassStmt::Field::typeNames`; `resolveTypes()` records them): definition, references and rename of the classes
    complete. **Cache of the modules**: `ParseCache` (`pipeline.h`), trees reused by identity of the file, id of the file and
    text (LRU, 256 entries). To reuse them the compiler must not depend on what a previous compilation
    wrote in the tree: the types are resolved from the written types (`VarDeclarationStmt::writtenType()`,
    `FunDeclarationStmt::writtenParameterTypes()`/`writtenReturnType()`), the analysis clears the annotations of the nodes
    (`setNative`, `setConstructedClass`, `setMember`). Test: a module that changes (type of a field, class gone,
    return to the first version) with the main file taken from the cache. Measurement (Release, 10,001 lines, model
    active): 161 ms, 140 ms with the tree reused (-13%: the rest is the analysis, which must be redone because an imported
    module can have changed).
  - **Tests**: `tests/lsp` (`lsptests`): 8 protocol sessions (`sessions/*.session`, generated with the positions
    computed by `generate_sessions.py`, expected answers in `*.expected` regenerable with `IKIZAMA_BLESS=1`, files in
    `workspace/`): life cycle and protocol errors, diagnostics with incremental changes and modules, completion,
    navigation, signatures, rename with conflicts, semantic tokens/hints/code actions, robustness (Unicode, positions outside of the
    text, empty document); a test that types two files one character at a time with the requests of the editor at every key
    (no internal error); protocol (URIs, positions, framing); JSON (`commontests`); e2e `e2e_lsp_*` with
    the real executable (session on stdin, exit 1 without `shutdown`, `--version`; new parameter `INPUT` of
    `check.cmake`).
  - **Not done**: formatting (T52); the references and the rename see the open documents and the modules they import,
    not the files that are not open and import a module; the keywords are proposed everywhere (also where they make no sense);
    the VS Code extension does not use the server yet (T54a).
  - Verified locally: GCC Debug and Release, ASan+UBSan (70 CTest tests).
- 16/11/2026 (T54a): choices and discoveries.
  - **Decisions of the user**: plain JavaScript (no build step: `extension.js`, `npm ci` for the dependencies);
    Node.js is not installed on the development machine: used Node 22 LTS downloaded into a temporary folder of the
    session (nothing installed in the system).
  - **Dependencies**: `vscode-languageclient` 11.0.0 (exact version, `package-lock.json`; it requires VS Code ≥ 1.91:
    `engines.vscode` brought to `^1.91.0`) and, only for the tests, `@vscode/test-electron` 3.1.0. The client wants an output
    channel of the log kind (`createOutputChannel(name, {log: true})`): with a normal channel the start failed.
  - **Extension**: it starts `ikizama-lsp` (`ikizama.languageServer.path`, otherwise `ikizama.toolsPath`, otherwise the
    `PATH`) with `--lib-path` from `ikizama.libraryPaths` and only the `-W`/`-A` of `ikizama.compilerArguments` (the server now
    accepts them, like `ikizamac`); `ikizama.languageServer.enabled`, `ikizama.trace.server`, command **Restart Language
    Server**, restart when the settings change, watcher of the `*.iki` files (didChangeWatchedFiles). Without a server:
    a notice once per session (not awaited: a first attempt waited for the notification and blocked the activation, found
    by the tests) and everything else as in T49.
  - **Problem matcher**: with the server active the Run/Compile tasks use `$ikizama-runtime` (only the runtime errors
    E05xx/E06xx), so the compile errors do not appear twice; without a server `$ikizama` as before.
  - **Package**: `make-vsix.cmake` installs the production dependencies in the package (`npm ci --omit=dev`, so
    npm is needed) and declares the content type of every file extension present; verified with the installation in a
    temporary profile of VS Code.
  - **Tests**: `npm test` (`editors/vscode/test`): VS Code downloaded by `@vscode/test-electron`, its own profile
    (`--user-data-dir`, `--disable-extensions`: the window of the tests shows "all extensions are temporarily disabled",
    it concerns only that one), workspace `test/workspace`, server from `IKIZAMA_LSP`; cases: start of the server, diagnostic that
    appears and disappears while typing, completion after `p.` and `geo::`, hover with documentation, definition in another
    file, signature and symbols, rename; then a second run without a server. No test framework (assert of
    Node). Started from a terminal of VS Code they inherit `ELECTRON_RUN_AS_NODE`: `run.js` removes it. CI: in the job Ubuntu
    GCC Release (setup-node, `npm ci`, `xvfb-run -a npm test` with the `ikizama-lsp` just compiled); not in CTest
    (it downloads VS Code, a display is needed). `check_vscode.cmake` ignores `.vscode-test/`.
  - Verified locally (Linux, VS Code 1.146 downloaded by the tests): the 9 tests pass; the `.vsix` installs. Manual
    check in the editor of the user (16/11/2026): the extension works. From now on every task that changes the language
    also updates the extension (grammar, completion of the keywords of the server, tests of `editors/vscode`).
- 16/11/2026 (T41): choices and discoveries.
  - **Decisions of the user**: `%` with the sign of the dividend (C/Rust, consistent with `/` which truncates:
    `a == (a / b) * b + a % b`; for the `real`s `fmod`; `MIN % -1` is 0, never overflow); power as a function
    `math::pow` (overloads `int` with overflow E0501 and negative exponent E0505, and `real`); shifts outside of 0–63:
    runtime error, new code **E0512** (also at compile time with the constants); conversions as functions of `math`:
    `toReal(int)`, `trunc(real)` (towards zero) and `round(real)` (halves away from zero), E0505 for NaN or outside of the range
    of `int`. The integer division was already there: `/` between `int`s truncates.
  - **Operators**: `%`, `&`, `|`, `^`, `<<`, `>>` and the unary `~` are new values of `OpBinaryOperatorType`/
    `OpUnaryOperatorType`, operands of the existing instructions: **no new opcode**; the `.ikb` format goes to
    **3.5** (new values of an operand, rule written in `docs/bytecode-format.md`), reference files regenerated
    (only the byte of the version changes). `<<` works on the unsigned ones (the bits that go out are lost), `>>` is arithmetic. The
    error code of the operations is in a single place (`constantoperation::errorCode`, used by VM and folding).
    Precedences from the highest: unary, `* / %`, `+ -`, `<< >>`, `&`, `^`, `|`, comparisons, equality, `and`, `or`: the
    bitwise operators **above** the comparisons (`x & 1 == 0` is `(x & 1) == 0`), in `docs/grammar.md`. `&&`/`||` stay
    `and`/`or`; single `&` and `|` (before, invalid characters) are the bitwise operators. The parser splits `>>`, `>=` and
    `>>=` when they close type arguments (`list<list<int>>`, `map<string, list<int>>= ...`; before, `>=` after a type
    was an error).
  - **Compound assignments** (`+= -= *= /= %= &= |= ^= <<= >>=`): on a variable it is `x = x op v` (the tree:
    `AssignmentExpr` with a `BinaryExpr` whose left operand is the read); on a field or an element the node is a
    `SetExpr`/`IndexExpr` with `isCompound()`, whose value is the operator applied to the read that shares object and
    index: the analysis visits it once, the compiler evaluates object and index once and reads them again from their slot
    with `LocalVariable` (no duplication instruction). The result must have the type of the target (E0300).
    Invalid targets: E0103.
  - **Tests**: `OperatorTests` (vmtests): for every integer operator and 12×12 limit values the result of the compiler
    (constants) and of the VM (variables) coincide, errors and codes included, and for the new operators they coincide with a
    reference written in the test (only integer arithmetic, portable on MSVC); the table of the types is compared with the
    independent specification for all the 16 operators; programs `tests/programs/operators/` (remainder and bits, precedences,
    compound ones with counted side effects, nested type arguments), golden errors (E0512 at run time and constant, remainder
    by zero, types of the bitwise operators with the help for the `bool`s, compound ones with wrong types, constant, method,
    invalid target), `math` (pow, conversions, overflow, out of range); the tests that wanted `|` and `&` invalid
    now want the tokens.
  - **VS Code extension**: the TextMate grammar colours the new operators and the compound assignments; no new
    keyword. The semantic model does not change (a compound one on a variable has the read and the write on the
    same name).
  - Verified locally: GCC Debug and Release, ASan+UBSan (71 CTest tests).
  - **Not done**: `**` (the function was chosen); bitwise operators for `bool` (there are `and`/`or`/`!=`); `math::div`/
    division rounding downwards (not requested).
- 16/11/2026 (T44a): choices and discoveries.
  - **Decisions of the user**: formatting in **both** forms: interpolation in the language `$"{x:.2}"`
    (types and specifications checked by the compiler) and `strings::format(template, values)` for the templates that come from the
    data (translations), with `list<string>` (`{0}`, `{}`) or `map<string, string>` (`{name}`) and the same specifications;
    random numbers **xoshiro256\*\*** with the state filled by **splitmix64**, class `math::Random(seed)`; new library
    **`utf8`**; upper/lower case with an optional language (`strings::toUpper(t, "tr")`).
  - **Interpolation**: the scanner keeps a stack of the open interpolated strings (with the depth of the braces
    of the placeholder, so `:` and `}` of a nested map do not close the placeholder) and produces `INTERPOLATION_START`,
    the tokens of the expression, `FORMAT_SPEC`, `INTERPOLATION_MIDDLE`/`END`; without placeholders `$"..."` is a `STRING`. The
    string ends on its line also inside a placeholder (E0002, with recovery: an `END` for every open string),
    so an unclosed placeholder does not eat the rest of the file. Node `InterpolationExpr` (alternating texts and
    placeholders); the analysis accepts none/bool/int/real/string (**E0316** otherwise) and checks the specification for the type
    (**E0315**); a string of only constants is a constant. New codes also **E0005** (lone `}` in the text, one
    writes `}}`). Code: `Constant` of the texts, the expression, the new instruction **`Format`** (operand: the index
    of a string constant with the specification; omitted for a string without a specification) and `Binary +` between strings. The
    `.ikb` format goes to **3.6** (new opcode); the verifier checks that the constant is a string and the
    specification valid. Specifications `[[fill]align][+][0][width][.precision][kind]` (reduced Python style; `x X b` for the
    ints, `e f` for the reals; the precision truncates the strings; widths in characters) in `common/formatting.h`, a single
    engine for compiler (folding and check), VM and `strings::format`. The reals use `std::to_chars` (exact and
    portable, already used by `ikireal64_to_chars`).
  - **Library**: `stdlib.cpp` divided by module (`math.cpp`, `strings.cpp`, `utf8.cpp`, helpers in `support.h`). Two
    extensions of the native API were needed: `NativeContext::makeList()` (functions that return `list<...>`: `split`,
    `characters`, `codePoints`, `graphemes`, `permutation`) and the **constants of the modules** (`NativeModule::constant()`:
    `math::PI`, `TAU`, `E`, `INFINITY`, `MAX_INT`, `MIN_INT`), `Constant` symbols with the value folded in the code (no
    slot, nothing in the `.ikb`). `strings`: `parseReal` (grammar of the literals checked by hand, conversion with
    `istringstream` in the classic locale like the scanner), `split`, `join`, `characters`, `find` (also from an index),
    `contains`/`startsWith`/`endsWith`, `replace`, `trim*` (Unicode spaces, U+3000 too), `toUpper`/`toLower` (with a
    BCP 47 language), `compare` (by code point, or with the ICU `Collator` of a language), `repeat`, `format`. `utf8`:
    `byteLength`, `codePoints`, `fromCodePoint(s)`, `graphemes`/`graphemeCount` (`BreakIterator`), `nfc`/`nfd`/`nfkc`/
    `nfkd`, `isHiragana`/`isKatakana`/`isKanji` (`uscript_hasScript`, with the extensions: `ー` and `々` count),
    `toKatakana`/`toHiragana` (shift of 0x60, by hand), `toFullWidth`/`toHalfWidth` (ICU transliterators: the data
    are there in the ICU of vcpkg). `math`: `clamp`, `sin`…`atan2`, `hypot`, `exp`, `log`/`log2`/`log10` (E0505 outside of the
    domain, like `sqrt`), `isNaN`, `isInfinite`. Limits against memory exhaustion: strings built up to
    256 MB, `permutation` up to 2^24 (E0505).
  - **`math::Random`**: `nextInt(low, high)` inclusive and without bias (rejection below `2^64 mod range`; the whole range
    of `int` = the 64 raw bits), `nextReal()` (53 bits × 2^-53), `nextBool()`, `chance(p)`, `permutation(n)` (Fisher-Yates).
    **There is no `shuffle(list<T>)`**: the native methods are not generic (one type per method); `permutation(n)` gives the order
    in which to read a list of any type. To review with the generics (T33/T35). The state of the generator cannot be
    saved/restored yet (it is enough to save the seed and the number of draws; a `state()`/`fromState()` will be
    added when needed).
  - **Tests**: `FormattingTests` (commontests: grammar of the specifications, errors, alignments with non-ASCII characters,
    numbers at the limits, `nan`/`inf`, templates); verifier (`Format` with a non-string constant, invalid specification,
    empty stack); scanner (tokens, spans, recovery from nested unclosed strings, lone `}`); semantic model (names,
    members and types in the placeholders, completion in `$"{hero.` while typing); programs `tests/programs/interpolation/`
    (basic, specifications, folding, 6 golden errors) and `stdlib/` (text, format and its errors, utf8, math, Random): the
    **expected sequences of `Random` come from an independent implementation in Python** (seed 42: 1 1 6 6 5 1...). The
    functions of libm (sin, exp, log) can differ in the last digit between platforms: the tests print them with 6
    decimals. Fuzz of the semantic model on every character (`IKIZAMA_FUZZ_ALL=1`): green.
  - **VS Code extension**: the TextMate grammar colours `$"..."`/`$'...'` with the placeholders as code (also with
    nested maps) and the specification after `:` (not `::`); new end-to-end test (completion of the members inside a
    placeholder): the 10 tests pass in VS Code 1.146. No new keyword.
  - Verified locally: GCC Debug and Release, ASan+UBSan with GCC (`out/build/gcc-sanitizers`: clang is not installed
    on this machine), 71 CTest tests; documentation in `grammar.md`, `stdlib.md` (an example per function, verified by
    running them), `errors.md`, `bytecode-format.md`, `embedding.md`.
  - **Not done**: general Unicode categories beyond the Japanese scripts; `strings::format` with non-string values
    (an "any" type would be needed); interpolation over several lines.
- 16/11/2026 (T30): choices and discoveries.
  - **Decision of the user**: `typeof(expr)` returns a **`string`** (the structural form of the type, without aliases:
    `"int"`, `"list<string>"`, `"(int) -> none"`), a constant of the compiler; the expression **is not evaluated**
    (like `sizeof`). It will be reviewed with T32 (at run time `x is int` will be enough).
  - **Aliases**: `typename Name = type;` at the top level of the file, in the namespaces (brought forward like the classes: usable before the
    declaration, declared by `flattenNamespaces`) and in the blocks (visible in the whole block: `resolveTypes`
    keeps a stack `m_blockAliases`, the symbol is born when the block is compiled and then receives the occurrences
    collected for the semantic model). Every alias is resolved once, at the first use, in its declaration scope
    (`Compiler::resolveAlias`, state Pending/Resolving/Done: a cycle is **E0226**, reported once). `export
    typename` works between source modules (`hero::Party`); the compiled `.ikl` libraries do not export the aliases (no
    change of format: their signatures have the structural types). An alias is not a value (**E0225**); the constructor of
    a class is called only with the name of the class.
  - **Messages**: `Type` carries an annotation `alias()` (`withAlias()`), ignored by `==` and by `signature()`: the
    messages and the hover show the written name (`expected `Callback`, found `int``), `structuralString()` the
    structure (used by `typeof`). The "did you mean" suggestion of the undefined types includes the aliases.
  - **Tools**: symbol `TypeAlias` in the semantic model (references, definition, visibility, symbols of the
    document); in the LSP server completion and symbols with the kind "type parameter", hover `typename X = ...`, new
    kind of semantic token `type` (the legend changes: answers of the sessions regenerated). VS Code extension: keywords
    `typename`/`typeof` in the grammar and in the completion of the server, snippet `typename`.
  - **Tests**: programs `tests/programs/aliases/` (basic: simple, function, containers, classes, alias of an alias, use
    before the declaration, blocks; namespaces and shadowing; `typeof` on every type and without evaluating; golden errors:
    wrong type with the alias in the message, direct and indirect recursion, undefined with a suggestion,
    redefinition also against a variable, alias as a value, invalid map key), module
    `modules/type_aliases` (export), semantic model (`TypeAliases`, block aliases too). Fuzz on every character
    green. Verified locally: GCC Debug, Release, ASan+UBSan (71 tests).
  - **Not done**: generic aliases (`typename Pair<T> = ...`: with T33); aliases in the compiled libraries.
- 16/11/2026 (T31): choices and discoveries.
  - **Decisions of the user**: printing with the qualified name (`Color::Red`; `c.name()` gives `"Red"`); comparisons `==`
    `!=` and also `<` `<=` `>` `>=` (by the integer value) between values of the same enum; optional explicit integer
    values (the others continue +1, duplicates = error **E0227**), `c.toInt()`, `c.name()`, `c.toString()`,
    `Color::fromInt(i)` (runtime error E0505 for an int without a value, until T32 gives `Color | none`),
    `Color::values()` → `list<Color>` in declaration order; enums as keys of a `map`.
  - **Representation**: in the VM a value is its `int` (no object); the type is static and nominal
    (`VariableType::Enum`, `Type::enumType`, equality by id like the classes, signature `#id` in the `.ikb`). The name is needed
    only where the text is required, and the compiler inserts it with the new instruction **`Enum`** (operations
    `QualifiedName`, `Name`, `FromInt`) which carries the **descriptor** of the enum as a string constant (`Color\nRed=0\n
    Green=5`, `common/enums.h`): no new kind of constant in the format, which goes to **3.7**; the VM parses every
    descriptor once (cache per object), the verifier checks it. Conversions inserted: placeholders of the
    interpolated strings (also folded at compile time), arguments of the library functions that take a
    `string` (`io::println(c)`: first the exact match of the overloads, then with the enums as strings),
    `toString()`/`name()`. `string + c` stays an error (D2 speaks only of the base types): one uses `$"..."`, the message
    suggests it.
  - **Compiler**: the enums are declared by `flattenNamespaces` like the classes (only at the top level of the file or in the
    namespaces, **E0117**; usable before the declaration); the values are `Constant` symbols with `constantValue` in the
    scope of the enum (`Color::Red` is a folded constant: no code), `values`/`fromInt` symbols `EnumFunction`
    (only called, **E0313** generalized); `findName`/`findMember` accept an enum as the owner of the qualified
    names (like a namespace: `game::Level::High`, exported with the enum). An enum used as a value is **E0225**
    (like an alias); `var c : Color;` without a value is E0205 (no default value: found by the test, before it was
    an internal error). Suggestions in the wrong types: `fromInt`, `toInt()`, `toString()`.
  - **Tools**: symbol `Enum` in the semantic model (members after `Color::`, methods after `c.`, symbols of the
    document with the values), in the LSP server completion "Enum", hover `enum Color`, semantic token `type`; keyword
    `enum` (TextMate grammar with the declaration, completion, snippet). Embedding: the value reaches
    the host as an `int`.
  - **Tests**: `tests/programs/enums/` (basic: explicit and implicit values, printing, interpolation with specifications,
    methods, functions, parameter/return/field/key, `typeof`; namespaces with negative values and constants; invalid `fromInt`
    at run time; golden errors: non-existent value with a suggestion, different enums and int, operators,
    duplicates of name and value and reserved names, not at the top level, conversions, not initialized), module
    `modules/enums` (export and signature with enums between modules), types (`TypesTests.enums`: signature and parse), descriptor
    (`EnumDescriptorTests`), verifier, opcode, semantic model (`Enums`). Fuzz on every character green; tests in
    VS Code green. Verified locally: GCC Debug, Release, ASan+UBSan (71 tests).
  - **For the exhaustive `match` (possible, with T32)**: `EnumInfo::members` has the complete list of the values and the type is
    nominal, so a future `match` will be able to check the coverage; an `if`/`elif` is not used as a proof.
  - **Not done**: enums exported by compiled `.ikl` libraries (like the aliases: it would be necessary to export their table in the
    format); values with constant expressions (only integer literals); `string + enum`.
- 16/11/2026 (T32): choices and discoveries.
  - **Decisions of the user**: the members of a union must be **distinguishable at run time** (at most one between
    `int` and enums, one list, one map, one function type; the classes always: **E0317**), no "boxed" values;
    `typeof` of an expression of union type **evaluates** the expression and gives the type of the value (the other types stay
    the constant of T30); sugar **`T?`** = `T | none`; the exhaustive **`match`** is a separate task (**T32a**, added).
  - **Type**: `VariableType::Union`, `Type::unionOf` normalizes (flattens, removes the duplicates also through aliases,
    sorts by signature with `none` last; a single member is that type); text `int | string`, `T?` for two members with
    `none`, function types in parentheses; signature `int|string|none` (the parser of the signatures accepts `|` and the parentheses:
    format **3.8**). `isAssignable(to, from)` replaces `==` in all the type checks (declarations,
    assignments, arguments, `return`, fields, elements and values of the containers): a member, or a union of members, goes
    into a union; containers and functions are invariant. The list and map literals use the list/map member
    of the expected union (`var xs : list<int>? = [];`). A variable of a union with `none` starts as `none`, without
    `none` it is E0205.
  - **`is` and `typeof`**: new instruction **`TypeTest`** (`Is`: bool; `Name`: the member of the union of the value) with the
    signature of the type in a string constant; the VM uses the `hasType` of the linker (extended to the unions, cache of the parsed
    types), the verifier checks the signature. Errors **E0318** (`is` on a value not of a union) and **E0319**
    (type not in the union, or the whole union). The type after `is` is resolved during the analysis by a function of the
    compiler (classes, enums, aliases also inside the functions: `findTypeName` climbs the contexts).
  - **Narrowing**: "facts" of a condition (`Facts`: types when it is true / false) from `is`, `== none`/`!= none`,
    `!`, `and`, `or` (along the chain, without recursion on the long chains); stacks of "frames" (`Narrowings`) of the
    compiler: branches of `if`/`elif`/`else` (each starts again from the state before the `if`), body of the `while`, right
    operand of `and`/`or`, code after an `if` whose branches all diverge and without an `else`. Soundness: an assignment
    cancels the narrowing in all the frames; a loop forgets the names it assigns (also before the body); after an
    `if` the names assigned in it are forgotten; a nested function does not see the outer narrowings; only
    variables/parameters/constants local to the function are narrowed (a captured variable is not) and never a name
    assigned by a function that does not declare it (`unstableNames`, analysis by name, conservative, in
    `narrowing.cpp`). No narrowing after a loop (the `break` gets there with the condition true).
  - **Operators**: on a union that is not narrowed only `==`/`!=` with a type in common (E0302 otherwise, with the note
    "narrow it first"); at run time `==`/`!=` between different types now give `false`/`true` (before `none`, unreachable).
    The interpolated strings show the unions of base types (specification checked for every member). The library
    functions do not accept a union (the choice of the overload at run time would be needed): one narrows or interpolates.
  - **Other**: `(T)` is a type in parentheses only if after it another type or a `-` does not begin (so `(int) int` and
    `(int) - > bool` still say "`->` is missing"); embedding: a parameter of union type accepts a value of each
    member; keyword `is` (TextMate grammar, completion of the server).
  - **Tests**: `tests/programs/unions/` (basic, narrowing in all the constructs, classes/functions/enums/containers
    in the unions, `typeof` at run time, `T?` and aliases, golden errors: operation without narrowing, narrowing
    cancelled by assignment/loop/function, wrong `is`, indistinguishable members, not initialized), types
    (`TypesTests.unions`: normalization, signatures, assignability, distinguishability), verifier, opcode, semantic
    model (`Narrowing`: narrowed type in the hover and in the members). Fuzz on every character green. Verified
    locally: GCC Debug, Release, ASan+UBSan (71 tests).
- 21/11/2026 (T45a): an application must be able to name the function values.
  `Value::functionName()` in `embed.h`: the name of a function of the script (also not
  exported) or native (`io::println`), empty for another value or an expired value. Test `EmbedTests.functionNames`,
  documented in `docs/embedding.md`.
- 27/11/2026 (T42): error handling. **Decisions of the user** (27/11/2026): **mixed** model (the expected errors
  are values `T | error` with `?`, `try`/`catch`/`finally` for the runtime errors of the VM and the panics); `error(message)` and
  `error(message, code)` with the fields `message`, `code`, `trace`; `?` at the top level of the script panics (in a function
  the return type must accept `error`); limits of the host not catchable and `finally` "closed" (no `return`,
  `break`, `continue`, `?` that leave a `finally`, like in C#); `panic` a keyword.
  - **Language**: predefined type `error` (`VariableType::Error`, signature `error`), **not** a keyword: in the types
    `error` is always the predefined type (a class called `error` cannot be used as a type), in a call
    `error(...)` is the constructor if no declaration of the name is visible (a function `error` of the user
    hides it). Read-only fields (E0202), comparison by identity, no default value (E0205). Keywords
    `try`, `catch`, `finally`, `panic` (TextMate grammar, completion of the server, snippets). `catch { }` without a
    name is allowed. The code given to `error(...)` is kept when the error goes through `panic` (`programCode`
    of the exception) and the uncaught error shows it in a note.
  - **New errors**: E0118 (`try` without `catch`/`finally`), E0320 (`?` on a value never an error or always an error),
    E0321 (`panic` of a value that is neither a string nor an error), E0404 (exit from a `finally`), E0405 (`?` in a
    function that cannot return an error, `init` too), E0513 (panic at run time). All the runtime errors can be
    caught except E0503 (corrupted bytecode), E0504, E0506, E0507 (limits of the host): `isCatchable()`.
  - **VM**: three instructions (format **3.9**): `TryBegin pc` registers a handler (frame, height of the stack, level of
    reentrant execution), `TryEnd` removes it, `Error` with the operations `New`, `Panic`, `Check`, `Message`, `Code`,
    `Trace`. `run()` is now a loop around `dispatch()`: a catchable error with a handler of the same level
    (`m_runDepth`: a handler of code called by the host does not see the outer errors and vice versa) removes the frames,
    closes the upvalues above the height, puts the `ErrorObject` on the stack and jumps to the handler. No cost on the hot
    loop (the C++ exceptions were already there). `call()` and `interpret()` clean up the handlers after an error.
  - **Verifier**: the state of every instruction includes the stack of the handlers (the heights of the `TryBegin`s), equal on
    every path; `Return` without handlers, `TryEnd` with a handler, stack never below the height of the inner handler; the
    handler starts from the height of the `TryBegin` + 1.
  - **Compiler**: `m_tries` (saved at every function like `m_loops`); `emitReturn()` and `emitLoopExit()` are the
    only exits (return, `?`, break/continue, also towards a loop outside of several `try`s): they remove the handlers crossed
    and go through the `finally`s. A `finally` is compiled **once**: two hidden slots (code of the exit: 0 end, 1
    error, 2 return, 3+ every break/continue; returned value or error), then a dispatch that resumes the exit in the
    outer context (so the diagnostics of the block are not duplicated). `try/catch/finally` = finally around
    try/catch. Analysis of the returns and unreachable code: `panic` diverges; a `try` diverges if body and catch
    diverge or if the `finally` diverges.
  - **Tools**: semantic model (variable of the catch in its scope, fields of `error` after `e.`, type of `x?`),
    `ikizama-dev ast`, disassembler, the walkers of the tree (hoisting, `this` in the fields, narrowing).
  - **For the following tasks**: T43 (coroutines) will have to give every coroutine its own handlers (or forbid `yield` inside
    `try`) and propagate the error to whoever resumes; T44 (files, os) should return `T | error` for the expected errors; T34 will be able
    to add errors as derived classes (today the code is a string); T53 (debugger): the pause on the unhandled
    errors goes in `catchError()` (when there is no handler); T48 (tail calls): no `TailCall` inside a `try`.
    The embedding sees an `error` as an opaque value (`Kind::Object`); if needed, an access to message and code from the host.
  - **Tests**: `tests/programs/error_handling/` (values, trace, `?` in expressions/arguments/loops/methods/nested
    functions, catch at several levels and of every runtime error, finally with every exit and with several nested finallys,
    closures captured in the blocks left by the error, panics uncaught and rethrown, `?` at the top level, golden files of
    all the new errors), verifier (`handlersOfRuntimeErrors`, `errorOperations`), embedding
    (`errorHandlingAndTheHost`: limits not catchable, handlers across host → script → host, VM consistent after an
    error), semantic model (`ErrorHandling`). Fuzz on every character green. Verified locally: GCC Debug (87
    tests) and ASan+UBSan (commontests, compilertests, vmtests, programstests, embedtests).
- 27/11/2026 (T33): generic functions. **Decisions of the user** (27/11/2026): explicit instantiation **`f<int>(x)`**
  (like `list<int>`), **predefined constraints right away** (`equatable`, `ordered`, `key`), an **inference conflict is an
  error** (no implicit union). Confirmed the **type erasure** of the plan: a single function in the bytecode, no
  new instruction; the checks are all of the compiler.
  - **Syntax**: `fun f<T, U : ordered>(...)`; after a name, `<` opens type arguments only if a list of types
    closed by `>` is followed by `(`, `)`, `,`, `;`, `]` or `}` (`Parser::typeArgumentsFollow()`, it looks only at the tokens);
    the only case read differently from before is `g(a < b, c > (d))` (like in C#), documented with a note and a suggestion
    in E0325. The names of the constraints are not keywords.
  - **Types**: `VariableType::TypeParameter` (unique name per compilation `T@n`, name, constraint), `Type::genericFunction()`
    (the type parameters in the type of the function), `substituted()`, `containsTypeParameter()`, `satisfies()`. Signatures
    `'T` and `<'T,'U:ordered>('T)->'U` (format **3.10**: only new forms of the signatures). `ordered` and `key` do not accept
    unions (they would compare values of different types), `equatable` does if every member is.
  - **Inference** (`ExpressionAnalyzer::inferCall()`): the arguments are analyzed in order, each with the type of its
    parameter when the arguments before have already given it (so `[]` and `none` have an expected type); `T?` with `int?`
    or `int` gives `int`; between two types the one that contains the other stays, otherwise E0323; the parameters not given come
    from the expected type of the call, otherwise E0322. A generic function used as a value wants the type
    arguments or an expected function type (`instantiate()`). The message of a wrong argument has the note `T = int?`.
  - **Body**: a value of `T` can be passed, returned, put in lists and maps (`map<T, V>` with `T : key`), compared
    according to the constraint; `x is none` on a `T?` narrows to `T`. Forbidden: `x is T` and `typeof` of a union with a
    parameter (E0326, the erasure), the other operators, the interpolation (E0316 with a suggestion), `var x : T;` without a
    value (E0205), `T` as a value (E0225). Nested functions and aliases of a block see the type parameters of the
    function around (`AliasInfo::genericFunctions`).
  - **Compiler**: during `resolveTypes()` the type parameters are found in `m_genericFunctions`; during the
    compilation they are `Symbol::Kind::TypeParameter` symbols of the scope of the function (so `is`, the type
    arguments and the semantic model see them). The types of the parameters are redone at every compilation (`ParseCache`).
  - **Not done (for the following tasks)**: generic methods (E0229) and generic classes (T34/T35: `class Box<T>`, with the
    same `TypeParameter` and the same inference; the containers of T35 will be able to use `equatable` for `contains`/`indexOf`,
    today without a constraint on `list<T>`), generic aliases (`typename Pair<T> = ...`), generic function types written in the
    source (a parameter `f : <T>(T) -> T`), inference of a generic function passed to a parameter whose type
    depends on parameters not known yet (`apply(x, id)` wants `id<int>`). The host does not call the generic functions
    (`Usage` error). T32b: with the erasure `is list<T>` stays impossible; the tags of T32b change nothing here.
    T38/T39: no cost (no new instruction), the typed opcodes of T39 will not be able to specialize `==`/`<`
    on `T` (the generic `Binary` ones stay).
  - **Tools**: semantic model (symbol `TypeParameter`, references in the signature, in the body, in the nested
    functions; the instantiated type on the called name), LSP (hover `T : ordered`, `fun first<T>(...)`, token `type`),
    `ikizama-dev ast`.
  - **Tests**: `tests/programs/generics/` (inference, explicit arguments, `>>`, disambiguation, constraints with enums and
    classes, higher-order functions, recursion, nested functions and aliases, unions, golden files of every new error),
    `tests/programs/modules/generics` (exported by a module and by a namespace), `TypesTests.genericFunctions` and
    `constraints`, parser (`CodeSuiteGenerics`), semantic model (`Generics`), compiled libraries
    (`LibraryTests.genericFunctions`: signatures read from the `.ikl`, constraints checked), embedding (`genericFunctions`).
    Fuzz on every character green. Verified locally: GCC Debug (87 tests) and ASan+UBSan with GCC
    (commontests, compilertests, vmtests, programstests, embedtests, lsptests); Windows and macOS not verified.
  - **VS Code extension**: the calls with type arguments (`first<int>(...)`) highlighted; no new
    keyword (the constraints are names).
- 27/11/2026 (T34, first part: inheritance; the generic classes in the second commit). **Decisions of the user**
  (27/11/2026): members **private by default** (`public`/`protected`/`private`), with the exception of `init`, public unless
  `private fun init`/`protected fun init`; constructor of the base with **`super.init(...)`**; a subclass without `init`
  **inherits the parameters** of the `init` of the base; the classes of the host **cannot** be extended (E0230); the generic classes
  inside T34, in a separate commit.
  - **Syntax**: `abstract class C : Base { ... }` (the base is a written type, resolved like the others: classes of the
    program, of the modules and of the compiled libraries); modifiers of the members in any order, each once
    (E0119); `abstract fun f() : T;` without a body (E0120); `super.m(...)` is a `GetExpr` with `superKeyword()` and as
    object a `this` created by the parser. New keywords: `abstract`, `override`, `public`, `private`, `protected`.
  - **Choices made here** (to review if needed): every method is virtual (no `final`); an override has the same
    parameters, an equal return type or a subclass (covariant) and is not less visible (E0234); a private method is not
    overridden and its name stays taken in the subclasses (E0234); a field cannot have the name of an inherited
    member (E0235); `protected` holds in the methods of the class and of the subclasses on any instance (no rule of
    C++ on the type of the object); `super.init(...)` is a statement at the first level of `init` preceded only by
    assignments of the fields of the class itself (Swift style: so the fields of class or function type are ready for the
    methods of the base that use them; E0241), implicit if the `init` of the base has no parameters; the values of the fields of the
    subclass are given before; `Shape | Circle` is normalized into `Shape`; `typeof` stays the static type (the member
    of the union); `is` also holds on a value of class type against one of its subclasses, with the narrowing.
  - **Types**: `Type::classType(id, name, ancestors)` with the ancestors **shared** (`shared_ptr`) by the copies of the type:
    the compiler fills them in `resolveClassHierarchy()` after having created the types (the `this` parameters of the methods);
    `isAssignable()` accepts a subclass; the types read from the compiled libraries go through `canonicalType()`.
  - **Compiler**: `resolveClassHierarchy()` (bases, E0230/E0231, ancestors) before `resolveTypes()`;
    `completeClasses()` after: inherited fields first (`ClassInfo::Field::owner`, `fieldIndex()` searches from the last),
    table of the methods `ClassInfo::vtable` (that of the base, the overrides in their place, then the new methods by name),
    checks E0232–E0237, `completeInit()` (`super.init` written, added or with the inherited parameters). The abstract
    methods have no function: only the type.
  - **VM and `.ikb` format 4.0** (major: `NewInstance` changes): **class objects** at run time (`ClassObject`: descriptor and
    functions of the methods), made by `NewClass` when the script of the class gets to the point in which all the closures of
    its methods exist (`planClassObjects()`, with `BlockFunctions::addDependency()` from `init` to every method of the
    table, so E0203 also holds for the instances created too early), kept in a top-level slot (the symbol of the
    class, `ClassInfo::objectSymbol`; for a library an external name `Export::Kind::Class`). `NewInstance` takes
    the class object from the stack; `Method i` puts below the instance the function `i` of the table of its class (dynamic
    dispatch); `super.m` stays a direct call. The descriptor has ancestors and names of the methods (`TypeTest` recognizes the
    subclasses, also `hasType()` for the natives). The classes exported by a library have base, abstract, slot
    of the class object, visibility; the imported classes also record the table of the methods with the types (the linker
    recomputes the layout along the bases, also in different libraries: a new method in a class of a library
    changes the indexes of the subclasses and is an incompatibility E0601). The 3.x files can no longer be read.
  - **Existing code**: with the members private by default I added `public` to the members of the classes used from outside in the
    tests, in the examples and in the documentation.
  - **Tools**: semantic model (inherited members in the completions, the non-public ones only after `this.`/`super.`;
    the name of the base is a use of the class), LSP (new keywords in the completions), TextMate grammar
    (`storage.modifier`, `super` like `this`).
  - **Example** `examples/tour.iki` (request of the user): a tour of the whole language, section by section (CTest
    `e2e_example_tour`).
  - **Tests**: `tests/programs/inheritance/` (polymorphism, `super`, constructors, subtypes and narrowing, visibility,
    cycles in the GC, golden files of every new error E0119, E0120, E0230–E0241), `modules/inheritance`, libraries
    (`LibraryTests.inheritance`: abstract classes of a library extended by another library and by the program, overrides
    called by the methods of the library), robustness (`classesOfSomethingElse`), class of the host extended (E0230), semantic
    model (`Inheritance`). Fuzz on every character green. Verified locally: GCC Debug (88 tests)
    and ASan+UBSan with GCC; Windows and macOS not verified.
- 28/11/2026 (T33a): printable values. **Decisions of the user** (28/11/2026): the mechanism reuses the instruction
  `Format` with the empty specification (no new opcode); the **enums are excluded** for now (way 1 of four
  discussed: excluding them, a test on the type generated only for the unions, a hidden descriptor passed to the generics, the tag
  of the enum in the value of T32b). Reason: at run time a value of an enum is an `int` and with the type erasure neither a `T` nor
  a union knows that it is an enum. **To heal with the enum part of T32b** (step "To heal" in that task): the user wants
  the exclusion removed.
  - **Rules**: `printable` = `none`, `bool`, `int`, `real`, `string` and their unions, and a `T : printable` (also
    inside a union, `T?`); it implies `equatable` like the other constraints. An enum alone stays printable where the type is
    known (T31: `println(Color::Red)`, `$"{c}"`).
  - **Natives**: `NativeFunction::convertsToText` (`NativeModule::convertToText()`, also for the applications that
    embed the VM) for the overload `(string)` of `io::print`, `io::println` and of `strings::toString`, which receives
    the overload `(string) -> string` (the text itself). When no overload matches (neither exactly nor with an enum as a
    name) the compiler chooses the marked one and inserts `Format ""` after the argument; the rule is a single function,
    `isConvertedToText()` (`native.h`), used by the analyzer and by the generator. The other natives stay strict
    (`strings::length(int | real)` is E0300).
  - **Interpolation**: a `T : printable` counts as the union of the five types, so a specification must be valid for all
    (`{x:>8}` yes, `{x:.2}` E0315).
  - **Messages**: E0307 suggests `<T : printable>` (or "test it with `is` first" for a union with an enum), E0316
    `printable` instead of only the function that gives the text, E0324 for the enums `c.toString()`, E0228 lists
    `printable`.
  - **`.ikb` format 4.1** (minor: the constraint `printable` in the signatures); the reference files regenerated.
  - **Tests**: `generics/printable`, `generics/error_printable`, `generics/error_print_type_parameter`,
    `unions/error_print_enum`, `interpolation/printable_spec`, `LibraryTests.genericFunctions` (a `printable` function
    of a compiled library); example in the tour. Verified locally: GCC Debug (88 tests); Windows and macOS not
    verified.
- 28/11/2026 (plan, decision of the user): the focus is on Ikizama until a stable 1.0; then a widget graphics
  library (T60, to design). The criteria of the 1.0 are to be defined.
- 28/11/2026 (T33b): standard library and generics, after the check of the library requested by the user.
  - **Generic natives as additional overloads**, not in place of the concrete ones: the `.ikb` files already compiled cite the natives
    by name and signature (`math::max` `(int,int)->int`), which therefore stay. The ids of the type parameters of a native are
    their names (`T`), like those read back from a signature: so the reader of the `.ikb` finds them. The choice: exact
    overload, enum as a name (only for the `convertsToText` natives), generic overload (`matchGenericOverload()`:
    inference on the arguments already analyzed, constraints, assignability), conversion into text of T33a. A generic
    overload is never a function value (the values choose among the concrete ones with the expected type); the `math::max<int>`s
    with type arguments stay E0325.
  - **New**: `math::min`/`max`/`clamp` `<T : ordered>` (also strings and enums; comparison with the operator of the VM,
    `constantoperation::binaryOperator`), `math::abs`/`pow` `<T : numeric>` (they choose the int or real implementation from the
    value), `strings::join<T : printable>`, `strings::format<T : printable>` with list and map:
    `formatTemplate()` now receives the **values** (`Variant`), not the texts, so the numeric specifications work
    (`format("{0:.2}", [3.14159])` is `3.14`; before, `3.`). The template is not checked by the compiler (step 3 of the
    task proposed it for the constant templates: postponed, the errors stay runtime ones E0505 with the same message).
  - **Constraint `numeric`** (`int`, `real`, not the unions) with the arithmetic operators and the unary minus, which give a `T`
    (executed by the VM on the type of the value: the division of two ints is integer); `implies()`: `numeric` is `ordered` and
    `printable`, every constraint is `equatable`.
  - **Incompatible change**: an enum counts as its name only for `io::print`, `io::println`, `strings::toString`
    (`strings::length(Color::Red)` is E0300, `strings::find(Color::Red, ...)` E0307 with the suggestion `c.toString()`);
    no test used it.
  - **Messages**: E0307 suggests the constraint of the generic overload (`<T : ordered>`), `c.toString()` for an enum,
    `math::toReal` for an int and a real together; E0302 `T : numeric` for the arithmetic.
  - **`.ikb` format 4.2** (minor: `numeric` in the signatures and the generic signatures of the natives).
  - **Tests**: `generics/numeric`, `generics/error_numeric`, `stdlib/generic_natives`, `stdlib/format_spec_runtime`,
    `stdlib/error_enum_as_text`, `stdlib/error_generic_natives`, `LibraryTests.genericFunctions` (generic natives
    inside a compiled library). Verified locally: GCC Debug (88 tests); Windows and
    macOS not verified.
- 28/11/2026 (plan): special methods of the classes. **Decisions of the user**: classes that satisfy the constraints of the
  generics on the model of the traits of Rust reduced to the existing constraints (no interfaces, D10), declared with
  **attributes** `#[derive(...)]`/`#[implements(...)]` (way "A": attributes as a general mechanism, also for tests,
  json, deprecations); `init` stays `fun init`. Tasks T34b (attributes) and T34c (constraints of the classes). `#[...]` and not
  `@...` because `@` belongs to the labels (T37).
- 28/11/2026 (plan): draft of the section "Version 1.0" and of the task T59 (release), requested by the user; to review
  with them. Decision of the user: the `.ikb` format is not stable in the 1.x (tied to the version of the VM).
- 28/11/2026 (plan): gaps of the language for the 1.0 chosen by the user: reserved words (T55), lambdas and `if` as an
  expression (T56), `??`/`?.`, strings and block comments (T57), methods on the base types (T58), static members and `const`
  fields (T61), tuples (T62), defaults and **arguments by name** (T63, additional request of the user), enums with data (T64),
  `bytes` (T65). Left out: functions with variable arguments, Unicode identifiers, interfaces of the user (D10);
  the overloading of the arithmetic operators of the classes enters too (T34d, decision of the user).
- 28/11/2026 (T55): reserved words chosen by the user: for the 1.0 `match`, `yield`, `static`; for after the 1.0
  `async`, `await`, `interface`, `trait`, `impl`, `defer`, `operator`, `macro`, `type`, `module`, `where`, `struct`
  (all the proposed families, also those advised against because common as names). `list`, `map`, `error` and the future
  `bytes` (T65) and `generator` (T43) stay free names recognized by the context. The reserved words are in the same
  table as the keywords (`scanner.cpp`), as a token `RESERVED`: the check `editors_vscode` requires them also in the
  TextMate grammar (`keyword.other.reserved`); the LSP does not complete them and refuses to rename with them. The error stays
  E0100 with a help that proposes another name (`type` → `kind`, `where` → `place`, `module` → `unit`, ...). In addition:
  a statement that begins with a reserved word (`match (x) { ... }`) is skipped whole, and the synchronization of the
  parser after an error skips whole the `{ ... }` blocks of the wrong statement (before, `fun if() { return 1; }`
  also gave an error on the `}`, because it restarted from the `return` of the body); no existing golden file has changed.
  The words of the new forms (T32a, T43, T61) will have a token kind of their own at their task; the list is retouched at the end of the schedule (T59). Baseline: red only
  `e2e_example_tour`, because of the uncommitted lines of the user in `tour.iki` (warning W0007), left alone.
- 28/11/2026 (T34b): choices of the user: arguments as names, literals and `name = value`; first attribute
  `#[deprecated]` also across the compiled libraries; `#[deprecated]` on all the declarations with a name (functions,
  methods, classes, fields, enums and their values, variables, constants, type aliases; not namespaces, `use`, statements).
  Form: `#[deprecated("note")]` or `#[deprecated(note = "...", since = "1.2")]`. New errors E0242 (unknown, with
  "did you mean"), E0243 (wrong place), E0244 (arguments), E0245 (repeated); warning W0009 at every use (also before
  the declaration, from a module, from a `use`, from a compiled library, before `::` for enums and classes), not inside
  the declaration itself (recursion, methods of the class). Implementation: the attributes are checked on all the
  files before declaring anything (`Compiler::checkAttributes()`), the deprecations are in a table by token
  of the name of the declaration (it also holds for fields and methods, and for the tokens made for the names of a `.ikl`); the warning
  starts from the points where the names are already recorded for the semantic model, once per token of use (some
  expressions are analyzed twice, `conditionFacts`). Format `.ikb`/`.ikl` 4.3: the deprecation of the
  exports, of the classes of a library, of their fields and methods (the 4.0–4.2 files can still be read: nothing is
  deprecated). LSP: completion after `#[`, hover on the name of an attribute (the description of the catalogue) and on the deprecated
  symbols (the note in bold), tag `Deprecated` on the completion and on the diagnostic W0009 (the editors strike through the
  name); TextMate grammar `meta.attribute`. Found and corrected: inside a `namespace` a member with attributes was
  E0110 (the parser looked at the first token). Postponed: an attribute not known in the semantic model has the hover "Not an
  attribute of the language"; no completion of the arguments (added to T34c, step 7, on request of the user).
- 28/11/2026 (plan): **the complete VS Code extension enters the 1.0** (request of the user): T52, T53 and T54 in
  phase F of the schedule, before T59. For T53 it is necessary to measure the cost of the hooks, so step 1 of T38 (repeatable
  benchmarks) becomes **T38a**, in the schedule before T53; the rest of T38 (dispatch, stack, values) stays after the
  1.0 and depends on T38a. T54 now includes the Test panel of VS Code for `#[test]` (T44f, which comes before). The debug
  API of `embed.h` (T53) becomes part of the promises of the 1.x.
- 28/11/2026 (plan): **the generic classes of the user** (`class Box<T>`, left out of T34) enter **T35**,
  step 0, before the containers that use them (request of the user).
- 28/11/2026 (T56): choices of the user: **both forms** of the anonymous functions, `fun (x : int) : int { ... }` with
  the block and `(x) => x * 2` with a value; **`if` as an expression** (not the ternary: `?` is already the propagation of
  T42), mandatory `else`, repeatable `elif`; the **type of the branches as for the generics** (the expected type if all the
  values have it, otherwise that of a value that contains the others, otherwise E0328: no union that is not written).
  - **Syntax**: new token `=>` (`EQUAL_GREATER`); the short form is recognized from `(` followed by `)` `=>`, by a name,
    `)` and `=>`, or by a name and `,` or `:` (with the tuples of T62 `(a, b)` will have to be reviewed); after `=>` a `{` is an error with
    the help (a block is written with `fun`, a map in parentheses, like in JavaScript); the short form does not have a written
    return type. At the start of a statement `fun (` is an anonymous function, `if` stays the statement. The value after `else`
    reaches as far as an expression reaches (`if (c) 1 else 2 + 3`).
  - **Types**: the parameters without a type from the expected type (argument of a parameter of function type, variable, field or
    `return` with a declared type, argument of a library function with overloads that all have the same function type
    there); in the generic calls the types already known from the arguments before hold (`convert(4, (x) => $"{x}")`
    gives `T = int` and the value gives `U = string`). The return of the long form: written, expected or `none`; of the short one: expected
    or the type of the value; where `none` is expected the value is discarded. New errors E0327 (type of a parameter that cannot be
    inferred) and E0328; E0400/E0401 also for the anonymous functions. Name in the stack traces: `<lambda>`.
  - **Implementation**: `FunctionExpr` contains a `FunDeclarationStmt` (`isAnonymous()`); the body is compiled
    by the analysis of the expression at the moment it meets it (callback `ExpressionAnalyzer::FunctionCompiler`,
    `Compiler::compileFunctionExpr()`, once per node: the repeated analyses, like the facts of the conditions, reuse the
    result), with `compileFunctionBody()` extracted from `visit(FunDeclarationStmt)`; the emission only does the `Closure`.
    No new instruction, `.ikb` format unchanged. `if` expression: jumps like the statement, narrowing of the types
    in the values, folded to a constant if the conditions are. The visits of the statements that must enter the bodies
    (resolution of the types, attributes) use `exprutils::forEachFunction()`; free names (hoisting), unstable names of the
    narrowing and `this` before the fields have their own case. `synchronize()` after a skipped block goes on until the
    end of the line (no cascading errors after `=> { ... };`).
  - Tour: `if` as a value in the section of the control flow, the two forms in the section of the functions.
  - **Not done**: no W0006 warning for the constant conditions of the `if` expression; the unused parameters
    of the anonymous functions give W0002 like those of the functions (`_x` to ignore them). Baseline: red only
    `e2e_example_tour` (uncommitted lines of the user in `tour.iki`, then removed by the user during the task).
- 29/11/2026 (plan): request of the user to make Ikizama suited to the AI assistants. Added **T66** (structured
  corrections in the diagnostics, `--fix`, code actions of the LSP), **T67** (`ikizama-dev query`: the semantic model from the
  command line) and **T68** (compact reference of the language), put in the schedule of the 1.0 (phases F and G: the
  JSON format of the corrections and of the queries is promised stable in the 1.x). The other points discussed are already
  in the plan: tests in the scripts (T44f), canonical formatter (T52), explicit errors (T42), limits of the VM (T45).
- 29/11/2026 (plan): still for the AI assistants, everything in the 1.0 except T72 (decision of the user): T66 with the VS Code
  extension ("fix all", `source.fixAll.ikizama`, command for the workspace) and the runtime errors in JSON; T67 with
  `query outline` (the structure of a module without the bodies); T44f with the snapshots and the summary in JSON; new **T69**
  (permissions of the scripts, before T44b, which depends on it), **T70** (runnable examples in the documentation comments),
  **T71** (deterministic mode); **T72** (JSON schema from the types, functions as tools) after the 1.0.
- 29/11/2026 (T57): choices of the user: `?.` **decided by the type** (solution A): `x?.m` propagates the error if `x` can
  be an error and not `none` (as today, T42), it does the chaining if it can be `none` and not an error (also `error?`,
  which has nothing to propagate), E0331 if it can be both (one writes `(x?)?.m`), E0332 if neither;
  multi-line strings `"""` (or `'''`) with the indentation of the closing line removed from every line (like Swift and C#),
  raw `r"..."` (also `r"""`, `$r"..."`), comments `/* */` **nested**.
  - **Semantics**: like Swift/TypeScript, a `?.` that meets `none` skips the whole rest of the chain of postfixes
    (`user?.manager?.name`, `user?.greet()`), also an assignment at the end (`user?.name = v`, `+=`); the type is
    that of the chain with `none`. `??` between the comparisons and `|` (like Swift and Kotlin: `count ?? 0 < n` compares the
    value, `count ?? 0 + 1` is `count ?? (0 + 1)`), from the left; the type with the rule of the `if` expression
    (`commonType()`), the right one has as expected type the expected one or the left one without `none` (`items ?? []`). New errors
    E0006 (`\u{...}`), E0007 (unclosed comment), E0008 (form of a multi-line string), E0329/E0330
    (`??`), E0331/E0332 (`?.`); E0002 also for the unclosed multi-line string; E0309 suggests `?.` on a `T?`.
  - **Implementation**: no new instruction, `.ikb` format unchanged: the copy of the value to test is a
    `LocalVariable` of the top of the stack, then `TypeTest Is none`; the jump of the chaining gets to the end of the chain
    (with landing pads that remove the values below, for the methods of the classes of the host that have the function below
    the instance). `x??` (double propagation) is now written `(x?)?`: changed the only test that used it.
  - **Not done**: `x?[i]` and `f?(...)` (not requested by the plan); a placeholder of an interpolated string stays on one
    line also in the multi-line strings; `int??` in a type is not accepted (not needed).
- 29/11/2026 (T63): choices of the user (all the proposed ones): **default values that are expressions**, evaluated at every
  call that omits the argument, by the function itself (they see the parameters before, `[]` new every time); **arguments
  by name after the positional ones**, in any order, any parameter, evaluated in the order in which they are written;
  **rules of Kotlin**: the function types have neither names nor defaults, an override inherits the defaults and does not declare any
  (E0337), `super.m(...)` must give all the arguments (E0338, not `super.init`); **natives with names and defaults**
  (constants, passed by the compiler) and merging of the overloads that simulated a default: `strings::find(text, needle,
  from = 0)`, `toUpper`/`toLower(text, language : string? = none)`, `compare(a, b, language : string? = none)`.
  - **Implementation**: two new instructions (format **4.4**): `CallWithDefaults argc mask` (the omitted parameters,
    a placeholder `none` in their place; the mask goes into the frame, `CallFrame::prevDefaults`/`callSize` for the stack
    traces) and `GotoIfArgument i end` in the prologue of the function (`Compiler::compileDefaultValue()`); 32 bits: a
    parameter with a default among the first 32 (E0339). A method with defaults has the hidden method `$m` (same parameters,
    same tokens: a single symbol in the semantic model; nodes with empty spans): the call that omits arguments calls
    `$m` directly, which computes the defaults and calls `m` from the table (so the overrides inherit them, also from an
    abstract method and from a library); `init` has the prologue itself. `$m` is not in the table of the methods (compiler and
    linker). The binding arguments→parameters is `ExpressionAnalyzer::bindArguments()` (annotation
    `CallExpr::parameterArguments()`), used also for every overload of the natives; if the written order of the arguments
    that are not constant is not that of the parameters, the compiler evaluates them into temporaries and copies them (`LocalVariable`), then
    removes the temporaries below the result (`LocalVariableSet` + `StackPop`). `.ikl`: names and flags of the defaults in the
    exports and in the methods (declarations synthesized at the import, `setDeclaredDefaults()`). Natives:
    `NativeParameter`, last argument of `NativeModule::add()`, `NativeClass::method()`/`constructor()`,
    `NativeModule::parameters()`, `embed::Library::function()`; the whole standard library has the names of
    `docs/stdlib.md`. LSP: the defaults in the signature (`Parameter::label()`), the active parameter of an argument by name.
  - A subclass without `init` receives the parameters of the base `init` with the defaults (the expressions shared, analyzed
    again; not for a class of a compiled library, which has only the flags: there they stay mandatory); implicit `super.init()`
    also when all the parameters have a default. The host (`Vm::call`) always passes all the arguments.
  - New errors E0121–E0123 (parser), E0333–E0339; E0304 says "at least"/"at most". The attributes (T34b) stay
    `name = value`: different from the arguments by name (`name: value`), to review possibly with T68.
  - **Not done**: names for the operations of lists/maps, for the functions of the enums and for `error(...)` (E0336), to
    review with T58 (methods on the base types). The `.ikb` files that call the old overloads of `find`/`toUpper`/
    `toLower`/`compare` can no longer be loaded (before the 1.0: the reference files regenerated).
- 29/11/2026 (documentation, request of the user): **the guide of the language** `ikizama/docs/guide.md`, for those who
  learn Ikizama: a chapter per topic with examples (every block ` ```ikizama ` is a program compiled and run
  without warnings by the test `GuideTests` in `tests/programs/guidetests.cpp`), from the values to the classes, to the errors, to the
  modules, plus a quick reference and what is missing before the 1.0. Added to the protocol (step 5): a task that
  changes the language also updates the guide. README of the language updated (the list of the features stopped at
  T35a). T59 will start from this guide.
- 30/11/2026 (T58): **methods on the base types**. **Decisions of the user**: the functions stay (a method is the same
  native, with the value as the first argument; the function is also useful as an unbound value, `list.map(strings::trim)`
  in T44e); all the functions of `strings` with a string as first parameter become methods, `toString()` on every
  printable type, `s.toInt()`/`s.toReal()` (= `strings::parseInt`/`parseReal`), `n.toReal()` on the ints,
  `r.round()`/`r.trunc()` on the reals; the rest of `math` (abs, sqrt, min, max, trigonometry...) and `utf8` stay only
  functions (adding them later is compatible, removing them is not).
  - **Implementation**: table `basicmethods.h` (`basicMethods(type)`: name of the method → module and function;
    `basicMethodOverloads()`: the overloads whose first parameter is the type of the value, otherwise those that take it
    as text, `convertsToText`; `methodType()`), used by the analysis and by the semantic model (completion after `s.`,
    signatures). A method is a `MemberAccess::Kind::NativeMethod` like the methods of the classes of the host: call (arguments
    by name and defaults included) and bound value (`BindMethod`) without new code, no new opcode nor change of the
    format (the `.ikb` refers to the native by name). The natives come from the registry of the compilation
    (`Compiler::setNatives()`, from the pipeline; without it: the standard library): an application without `strings` does not have the
    methods of the strings (E0216 with a note). `format` has several overloads: `MemberAccess::overloads`, chosen from the
    arguments by `analyzeOverloadedCall()`, generalized (any callee, `method`: types without the first parameter);
    as a value it is E0308. `x.toString()` of a union or of a `T : printable`: the compiler converts the value into text
    (`Format ""`, `Compiler::emitReceiver()`) and calls the overload of `string`, as for the arguments (T33a).
  - Diagnostics: E0216 for a method that the base type does not have (with "did you mean", or "`round` is a method of
    `real`"); E0309 stays for the types without members (functions, `string?`: only `toString()`, the rest with `?.`), with the
    note updated; E0307/E0308 say "method"; the helps on `int`/`real` suggest `x.toReal()`,
    `x.round()`/`x.trunc()`.
  - Guide (conversions, section "Methods" of the strings), `grammar.md`, `stdlib.md` (section "Methods of the basic
    types"), `errors.md`, `examples/tour.iki` updated. Tests: `tests/programs/methods/`, `SemanticModelTests.
    MethodsOfBasicTypes`, `HostClassTests.methodsOfBasicTypesFromTheRegistry`.
  - **Not done**: the names of the parameters of the operations of lists and maps and of the functions of the enums (note of T63)
    stay without names: to do with T35, when the containers become generic classes; `join` stays a function
    (the first parameter is a list: `parts.join(", ")` is to be decided with T44e).
  - Corrected in passing `src/core/driver/cmake/embed.cmake`: it cut `errors.md` into literals every 4000 bytes, also
    inside a UTF-8 character (warning `-Winvalid-source-encoding` of Clang); now it cuts after a newline.
- 30/11/2026 (T32b): **unions with ambiguous members**. **Decisions of the user** (30/11/2026): for lists, maps and functions
  the tag of the type is put **at the entry into the union** (way recommended among three: only at the creation, or only
  enums and functions): a container created by generic code (`list<T>`, erased) takes the concrete type when it enters
  a union with others of its kind.
  - **Enums**: `Constant::p.data.tag` (`u32` in the padding after the kind: the value stays 16 bytes; copied, never
    compared by `operator==`), 1 + index in the table of the enums of the VM (`m_enumTags`, by unique name). It is
    put by `Enum Tag` (the compiler writes it after every constant of enum type, `Compiler::emit()`, and after the values of
    `values()`), `Enum FromInt`; it is removed by `Enum ToInt` (`c.toInt()`). The descriptor of the enums has the line `@id` with
    the unique name (two enums `Color` of two modules). A constant of an enum is not folded where the type is not the enum
    (`foldsAs()`: `const c : int | Color = Color::Red`, `if`/`??` of union type), because the folded value is an
    `int` without a tag. `==`/`!=` between an int and an enum (or two enums) of a union: `false`/`true`
    (`binaryOperator()`). `printable` accepts the enums (healed the exclusion of T33a): `Format` writes a tagged int
    with the name (`VirtualMachine::printable()`), the generic natives (`join`, `format`) with
    `NativeContext::printableValue()` (new, virtual with a default). Embedding: an `int` of the host for a parameter
    or a variable of enum type (or `Color?`) is tagged (`VirtualMachine::fromHost()`; if the program has not
    used the enum yet, the descriptor without members is completed at the first value: until then `Mood(0)` is printed).
  - **Lists, maps, functions**: `ikiobject::m_typeTag` (`u32` in the padding of the object), 1 + index in `m_typeTags`.
    `TypeTest Tag <type>`: a container is tagged in place (its elements have a single type: no object
    can have two types), a function is copied with the tag (the same `id<T>` can be `(int) -> int` and
    `(string) -> string`; the functions are not compared). Where: `entryTags(from, to)` (the members of `from` that are
    lists/maps/functions without type parameters, when `to` is a union with others of their kind); the analysis
    annotates them on the expression (`Expr::entryTags()`, `converted()`: arguments, assignments of variables/fields/indexes,
    elements of lists and values of maps, branches of `if` and `??`), the compiler writes them after the value (`emit()`) and after
    `compile(expr, expected)` (declarations, `return`, defaults, short bodies). `hasType(value, type, exact)`: exact
    for `is`/`typeof` (tags), by kind for the arguments of the natives. `expectedMember()` no longer chooses a
    member when the union has two of the same kind (`[1]` expected as `list<int> | list<string>`).
  - E0317 stays only for two lists/maps/functions of which one names a type parameter (`list<T> | list<int>`).
    Format **4.5** (new operations, line `@id`; reference files regenerated). No measurable cost expected: an
    `Enum Tag` after every constant of an enum (one instruction), a `TypeTest Tag` only at the entry into the ambiguous unions.
  - Tests: `unions/told_apart`, `containers_told_apart`, `functions_told_apart`, `print_enum`, `indistinguishable`
    (E0317 with the type parameters), `generics/printable_enums`, `error_printable` (now without the enum), `modules/
    enums_same_name`, `TypesTests.unions`, `EmbedTests.valuesOfEnumsFromTheHost`. Guide (section 9), grammar, stdlib,
    errors (E0316, E0317, E0324), embedding, bytecode-format.
  - Attention (discovery during the task): `IKIZAMA_BLESS=1` on the whole suite also rewrites the reference PNGs
    with the local driver: bless only the tests of the language (`-R`).
- 30/11/2026 (T62): **tuples and destructuring**, with the decisions of the user in the section of the task.
  - **Type**: `VariableType::Tuple` (at the end of the enum: the tables of the operators stay valid), `Type::tuple()`,
    `elements()`; written `(int, string)`, signature `(int,string)` (without `->`: the reader of the types tells it from the
    function). **Covariant** (`isAssignable` element by element: the tuples are immutable); constraints `equatable`,
    `ordered`, `key`, `printable` if all the elements satisfy them (`satisfies()`), never `numeric`. In the unions:
    distinct by number of elements or by a distinguishable element (`toldApart()` in `types.cpp`, which now is the general
    rule of `indistinguishableMembers()`); with T32b a tuple that enters a union tags its elements
    (recursive `entryTags()`, `VirtualMachine::tagValue()`).
  - **VM**: `TupleObject` (immutable; the GC marks its elements), new instruction **`Tuple`** (`New n`, `Get i`;
    format **4.6**), `hasType` element by element, `==`/`!=`/order element by element in `binaryOperator()`
    (the first different one decides), map keys (`MapKey::elements`, `checkKey()`), printing `(1, a)` in `printable()`
    (the enums by name). Embedding: opaque value like the lists.
  - **Syntax**: `(a, b)` (`TupleExpr`; `(x,)` is E0124), `t.0` (the scanner after a `.` reads only digits: `t.0.1` is
    `t.0` and `.1`), `shortFunctionFollows()` recognizes `(a, b) =>` only with `) =>` (before, `(a,` was always a lambda).
    Destructuring: `Pattern` (name, `_`, tuple of patterns) in `VarDeclarationStmt::pattern()` (the name of the
    declaration is hidden, `$tuple<offset>`; `names()` for the visitors), in `ForStmt::patterns()` (hidden
    variable `$element<offset>`, `variableNames()`), `DestructureExpr` for `(a, b) = value` (only variables and `_`:
    E0125; the value is the tuple, evaluated before every assignment). `ExpressionAnalyzer::matchPattern()` checks
    the shape (E0340) for all three; `Compiler::declarePattern()` puts the tuple in a hidden slot and a name per
    slot (the check of the stack per statement takes it into account), `emitElement()` reads an element through a path of
    indexes.
  - New errors: E0124 (tuple of one element), E0125 (destructuring into a field or an index), E0340 (shape); E0202
    for `t.0 = x`, E0205 for a tuple variable without a value, E0216 for an element outside of the tuple, E0311 accepts the
    tuples of keys. Semantic model: members `0`, `1`... after `t.`; the names of the patterns are symbols, the hidden ones are not.
  - Tests: `tests/programs/tuples/` (basics, destructuring, unions, errors), `ParserTests` (CodeSuiteTuples),
    `SemanticModelTests.Tuples`, tests of the opcodes, fuzz of the model on every prefix. Guide (ch. 8 "Lists, maps and
    tuples"), grammar (section "Tuples"), errors, stdlib, embedding, bytecode-format, tour.
  - **Not done**: tuples with names (`(q: int, r: int)`, discarded by the user), destructuring in the parameters of the
    functions (`fun f((a, b) : (int, int))`), assignment to fields or indexes in a destructuring (E0125).
- 30/11/2026 (T64): **enums with associated data**, with the decisions of the user in the section of the task.
  - **Type**: `VariableType::Sum` (at the end of the enum), `Type::sumType(id, name, variant, layout)`: the enum (`Shape`,
    empty variant) or one of its variants (`Shape::Circle`, assignable to `Shape`; `unionOf` removes a variant next to its
    enum). Signature `+id`, `+id.Variant`. The fields of the variants are in `SumLayout` (names, types, `named`), owned
    by the compiler (`EnumInfo::layout`) and pointed at **weakly** by the types (a field can be of the enum
    itself: a `shared_ptr` would make a cycle); the semantic model keeps the layouts alive (`keepLayout`).
    `satisfies()` field by field (`equatable`, `key`, `printable`; never `ordered`/`numeric`), with a set of the enums
    being visited for the recursive types; a layout not complete yet satisfies everything.
  - **Compiler**: `EnumStmt::Member` with `data` (`Positional`/`Named`) and `fields`; `EnumStmt::hasData()`. An enum with
    data has a symbol `Symbol::Kind::Variant` per variant (`variantIndex`): with data it is a constructor (function type from the
    fields to the enum), without data a value; no `values()`/`fromInt()`. The types of the fields are resolved by
    `resolveVariants()` (before `resolveTypes()`, then the checks that use the layouts). `resolveType()` resolves
    `Shape::Circle` into the type of the variant. Analysis: `VariableExpr::setVariant()`; the call uses the names of the fields as
    names of the parameters (arguments by name, T63); `is` on an enum with data (like the subclasses) and narrowing:
    in the `else` the remaining variants (`without()` splits the enum into its variants), `x is Shape` on a union with some
    variants (`testedMembers()`); the members (`analyzeVariantMember()`, also on a union of variants of the same enum,
    `variantsOf()`): `MemberAccess::Kind::VariantField` (`Tuple Get`) and `VariantMethod` (`name()`: `Variant Name`;
    `toString()`: `Format ""`, only if printable). `==`/`!=` between values of the same enum if `equatable`. Code:
    `Compiler::emitVariant()` (arguments by name out of order into temporaries, like the calls).
  - **VM**: the value is a `TupleObject` with `enumTag()` (1 + index in `m_enumTags`) and `variant()`; the descriptor of
    `Enum` has the lines of the variants (`Empty`, `Circle(1)`, `Rect{width,height}`, never mixed with the members with `=`);
    new instruction **`Variant`** (`New v`, `Name`; format **4.7**); the values without data made once
    (`m_unitVariants`, roots of the GC). `==` compares enum and variant before the fields, `MapKey` puts them in `number`,
    `hasType` for enum and variant, printing like the declaration (`variantText()`). Embedding: opaque value.
  - New errors: E0126 (variant with empty parentheses), E0246 (value `=` in an enum with data); E0201 for a repeated
    field, E0102 over 255 fields, E0216 (field before `is`, with the variants that have it), E0202, E0313 (variant
    with data not called), E0318/E0319, E0336 (names to a variant by position), notes of E0302.
  - Tests: `tests/programs/enums/data_*` (basics, narrowing, errors), `modules/enums_with_data` (two enums `Shape` of two
    modules in a union), `TypesTests.enumsWithData`, `EnumDescriptorTests.variants`, tests of the opcodes and of the
    disassembler, `CodeSuiteEnumsWithData`, `SemanticModelTests.EnumsWithData`, `EmbedTests.valuesOfEnumsWithData`.
    Guide (ch. 11), grammar, errors, stdlib, embedding, bytecode-format.
  - **Not done**: generic enums (with T35, decision of the user); `match` (T32a); the enums, with or without data, in the
    compiled libraries (pre-existing bug, note below). The type of the constructor is the enum (decision of the user):
    `var c : Shape::Circle = Shape::Circle(1.0)` is E0300, one goes through `is`.
- 30/11/2026 (discovered during T64, pre-existing bug): **the compiled libraries (`.ikl`, T28) do not handle the enums**.
  A library that exports an enum (also without data) and a function that uses it compiles, but the program that
  imports it makes `ikizamac` crash (`std::out_of_range` from `m_enums.at()` in `Compiler::visit(const CallExpr&)`, the
  conversion into text of T31 for `io::println(geo::color())`): the types of the enums of a library (`#%geo::Color`) are not
  in the table of the enums of the program, because the `.ikl` exports neither the declarations nor the descriptors of the
  enums. To do in a separate task (extension of T28): export the enums (with and without data, T64) in the `.ikl` like the
  classes; in the meantime at least a clear error instead of the crash. **Solved on 09/12/2026 by T28b** (found still
  open during T81).
- 30/11/2026 (T32a): **exhaustive `match`**, with the decisions of the user in the section of the task.
  - **Syntax**: `match (x) { pattern (if guard)? => value, ... }`; `match` is now a keyword (token `MATCH`, no
    longer reserved: updated the tests of T55, the TextMate grammar and a snippet). At the start of a statement it is
    the statement (`MatchStmt`: block arms, optional comma after the block, or expression; `return`/`break`/
    `continue`/`panic` go in a block, with a help), elsewhere the expression (`MatchExpr`). Patterns (`MatchPattern`):
    `_`, a lone name (type, constant known at compile time or new name, decided by the analysis), `n : type`, types written
    as types (`int`, `none`, `list<int>`, `T?`), literals (also `-1`), variants with the fields by position or by name
    (`{ width }` = `{ width: width }`, omitted fields free), tuples, alternatives `|`, guards. An arm with a syntax
    error is skipped up to its comma, the others stay.
  - **Analysis** (`matchanalysis.cpp`): every pattern becomes a `PatternNode` with respect to the type of its part (E0342 if
    it can never match, E0344 for the fields of the variants, E0345 for a qualified name that is neither a type nor a constant,
    E0326 for a type parameter); the alternatives are "flattened" (`MatchArm::analysis()`: per alternative the tests,
    type or value, on a path of indexes, and the paths of the names; at most 256, E0346); the names once (E0201), equal
    and of the same type in every alternative (E0343). **Completeness** with the algorithm of usefulness of Maranget on the
    constructors of the types (members of the unions, values of the enums, variants with the fields, `true`/`false`, tuples, `none`;
    the other types are an "opaque" constructor that only `_`, a name or the type cover; the literals of `int`/`string`/
    `real` and the subclasses cover a part of it), with the missing values as examples (E0341, at most 4 listed) and the unreachable
    arms or alternatives (W0010, new warning). The arms with a guard do not count. **Narrowing**: the matched
    variable has in every arm the type of the values that reach it (`_` and a name: the types not yet taken whole
    by the arms before, `withoutMembers()`, now a free function shared with `is`); the guard narrows like a condition.
    The values of the expression have a type as for the `if` (E0328, message extended).
  - **Code** (`compilermatch.cpp`, no new instruction, format unchanged): the value in a slot; every
    alternative is a series of `LocalVariable`/`Tuple Get`/`TypeTest Is` or `Constant`/`Binary ==` with `GotoIfFalse` to the
    next arm; the names are copies of the parts in the slots above the value; the false guard removes the names (`StackPop`) and
    goes to the next arm; in the expression the value of the arm goes into the slot of the value (`LocalVariableSet`, `StackPop`).
    Where no arm matches (never, if the completeness holds) a `panic`. **Names of the arms of an expression**: the analysis
    already compiles the lambdas of the arm, but the slots of the names are known only when the code of the expression is written
    (they depend on the temporaries around): the analysis declares them in a scope of the compiler (`enterArmScope()`, also
    the scope in which the lambdas are compiled) with placeholder slots `ARM_SLOT_PLACEHOLDER + i`; the code gives them the real
    slot and the `Closure` of a lambda that captures them receives the real slot (`Function::setUpvalueSlot()`).
  - Semantic model: the names of the arms are symbols (constants) visible only in the arm; types, variants and constants of the
    patterns are references. Walkers updated (blockfunctions, narrowing, attributes, classes, `diverges`, `breaksOut`,
    `exprutils::forEachPatternName()`).
  - Tests: `tests/programs/match/` (unions, enums, values, expressions with capturing lambdas, guards, `finally`,
    `break`/`continue`; errors E0201, E0301, E0326, E0328, E0341–E0346, W0010, syntax), `CodeSuiteMatch`,
    `SemanticModelTests.Match`, the tour. Guide (new ch. 12, following chapters renumbered), grammar, errors.
  - **Not done / to decide later**: `return`/`break` as arms without a block; a lone name that is a variable or
    a constant not known at compile time becomes a new name (like in Rust; the warning W0010 on the arms after reports it);
    the fields by name in the patterns are not recorded in the semantic model as members; the coverage does not know the
    hierarchies between subclasses (an arm `Dog` after `Mammal` is not reported as unreachable); these last two are the task **T32c** (done).
- 01/12/2026 (T32c): **refinements of `match`**.
  - **Coverage**: the part of a constructor covered by a pattern is no longer a textual key but a `Part`
    (`Coverage` in `matchanalysis.cpp`): a type (the part of the column, `overlap()`) or a value (the literals).
    `specialize()` for the part of an arm keeps the rows whose part contains it (`isAssignable(before, arm)`; the values
    only if equal): `Dog` after `Mammal` and `(int, int)` after `(int | string, int)` are W0010, also as alternatives. The
    completeness does not change (a part never covers the whole constructor).
  - **Fields of the variants as symbols**: they were missing (neither `s.width` nor the patterns had a symbol to connect to).
    Every variant with fields by name has a scope (`Shape::Rect::`, kind `Class` in the model: no name reaches it,
    `Shape::Rect::width` is not a name) with a symbol `Field` per field (type given by `resolveVariants()`, not mutable),
    kept in `EnumInfo::variantFields`; the `namespaceEnv` of the variant is that scope, so the container of the field
    in the model is the variant. `s.width` (`analyzeVariantMember`) and `width:` in `Shape::Rect { width: w }` are
    references to the field (hover, definition, references); in `{ width }` the token stays the name of the arm.
    `ExpressionAnalyzer::variantFieldSymbol()`, `recordMember()` with the symbol already known.
  - LSP: the hover of a field is `var` for the fields of the classes (now `isMutable` in the symbol) and `const` for those of the
    variants.
  - **Not done**: the arguments by name (`Shape::Rect(width: 1.0)`, and likewise for the functions) are not references to the
    fields/parameters; renaming a field does not rewrite the short form `{ width }` (it becomes `{ new }`, an error):
    it should be expanded into `{ new: width }` by the rename of the LSP.
- 01/12/2026 (T61): **static members and `const` fields**, with the decisions of the user in the section of the task.
  - **Choices made here**: the type of a static member can be inferred (`static var n = 0;`: they are variables and constants
    of the scope of the class like the members of a namespace; the type of the instance fields stays mandatory, E0116); a
    static member is private by default like the other members; the static functions (and the values of the static members,
    also the lambdas inside) see the private members of the class and of its instances; static functions and variables are never
    reported as unused (interface of the class, like the methods), W0007 is (with the help `static
    const`). No new error: E0119 (`static` outside of a class, with `override`/`abstract`, on `init`), E0115 (a
    field with a pattern), E0200 with the help `Point::x` for the name alone, E0207 (the class does not have that static
    member; not inherited: the note names the base class), E0217 (a field or a method read with `::`), E0218 with a
    note in a static function, E0239 (visibility), E0206 (static constant, `const` field assigned outside of its
    place), E0219 (`const` field never assigned).
  - **Implementation**: `flattenClass()` puts the static declarations in the scope of the members of the class, after the
    class (the values are computed there, in order; a function that uses them before is E0203), the static functions with the
    methods (hoisted, without `this`, `FunDeclarationStmt::staticOf()`, the body sees the scope outside of the class like
    the methods). The symbol of a static member has `staticOf` and `visibility` (from `Compiler::m_staticMembers`, by token);
    the symbol of the class has as `namespaceEnv` the scope of the members, and `Environment::findName()` through a class
    finds only the static members; `findLocal()` (that is `resolve()`) never finds a member of a class (field or
    static) by name alone, except the token of its declaration. `currentClass()` recognizes the static functions
    (`memberOf()`) and the values of the static members (the scope of the class in the chain). `const` fields:
    `ClassInfo::constAssignments` (the first assignment at the first level of `init`, before every `return`) and
    `fieldValues` (the assignments of the generated prologue); `checkConstField()` in the analysis of `SetExpr` (also
    compound). In the libraries the prefixes of the members of the classes (`%geo::Point::`) are reduced to `Point::` for
    `BlockFunctions` (otherwise a function that uses `Point::x` was created before the variable: internal error).
  - **`.ikb` format 4.8**: the exports have `staticVisibility` (the static members of the exported classes are exported
    as `Point::origin`: in a program only the public ones, in a library also the protected ones, never the private ones; the host sees
    only the public ones); the fields of the classes of a library have the flag `const`. The import of a library creates first
    the classes (with their scope), then the exports, and `scopeOf()` enters the classes.
  - **Classes of the host**: `NativeClass::staticFunction()` (with overloads) and `constant()`, found in the registry as
    `stage::Actor::find`; in the import they are symbols `Native`/`Constant` of the scope of the class.
  - **Semantic model and LSP**: `SymbolInfo::isStatic`/`isPublic`; after `Point::` the completion proposes the static
    members (the non-public ones only inside the class, `insideDeclaration()`), never fields and methods; outline with
    static variables, constants and functions; `static` in the keywords of the completion and in the TextMate grammar
    (`storage.modifier`). Removed `static` from the tests of the reserved words.
  - Tests: `tests/programs/classes/static_*.iki`, `const_field*.iki`, `modules/static_members`, `LibraryTests`,
    `HostClassTests.staticMembers`, `EmbedTests.staticMembersAreExports`, `SemanticModelTests.StaticMembersAfterColons`;
    guide (ch. 14), grammar, errors, embedding, libraries, bytecode-format.
  - **Not done**: no `static` for the initialization blocks nor computed properties; the `const` fields do not make
    the instance immutable (T34c will need it for the keys: a class with only `const` fields of key types); `use` of a
    static member works as for the members of the namespaces (the visibility is checked where the alias is used); the rename of the LSP of a static member has not
    been tried beyond the references.
- 01/12/2026 (plan): **T60 moved to a dedicated plan**, [GUI-PLAN.md](GUI-PLAN.md) (request of the user), and
  divided into the tasks U01–U34 (before, T60a–T60f); the new decisions with the user are DU8–DU13 of that plan.
- 01/12/2026 (plan, T34c): while preparing T34c the user decided the open questions of the task (identity `===`/`!==`,
  public contract methods, derived `equals` only between instances of the same class, `#[derive(key)]` with `const`
  fields: see "Decisions of the user" of T34c) and, on their proposal, **methods public by default** as a separate task
  before T34c (T61b), with a warning for the redundant `public`.
- 01/12/2026 (T61b): done.
  - **Compiler**: the default of the methods (also abstract and `override`), of `init` and of the `static` functions is
    `public` (`compilerclasses.cpp`, `visibilityOf(..., Public)`); fields and static variables/constants stay private.
    Warning **W0011** (redundant `public` on a method, a constructor, a static function), with the help to remove it.
    E0239: for methods and functions the note says that they are public unless `private`/`protected` and the help proposes to remove
    the modifier; E0234 (less visible override) and E0236 (private abstract) no longer propose `public`.
  - **Existing code**: removed the redundant `public`s from tests, examples, guide, `errors.md`, `libraries.md`; the
    tests that checked a method private by default now write `private` (`error_abstract_method`,
    `error_incompatible_override`, also `private override` for the less visible override); columns of the
    `expect-error`s, golden files, reference `.ikl` and LSP answers updated (only shifts of column).
  - No change of format: the visibility is already written in the `.ikb`/`.ikl` (the libraries compiled before stay as
    they were). Semantic model: `isPublic` comes from the visibility, no change.
  - Tests: `classes/public_by_default.iki`, `warnings/redundant_public.iki`. Verified locally: GCC Debug (72 tests).
- 01/12/2026 (T34c): done, with the decisions of the user written in the task.
  - **Syntax**: `#[derive(...)]` and `#[implements(...)]` in the catalogue of the attributes (`AttributeDefinition::names`, a
    closed list of names with their description: at least one, each once, without a name; E0243/E0244);
    `===`/`!==` (tokens `EQUAL_EQUAL_EQUAL`/`BANG_EQUAL_EQUAL`, operators `Identical`/`NotIdentical` of `Binary`) for
    instances, lists and maps, also in a union with `none` (`x !== none` narrows like `!= none`); E0302 between values that
    are not objects or that cannot be the same object.
  - **Compiler**: `ClassInfo::derives`/`implements` (`declareContracts()` in `flattenClass()`: `ordered` and `key`
    add `equatable` in the same attribute; a constraint both derived and implemented is E0248 and stays
    implemented); the derived methods are generated `FunDeclarationStmt`s, public, with the name of the method on the span of the
    name of the constraint, the body is the instruction `Derive` (`compileFunctionBody()`), `MethodFlags::isDerived` (override
    without `override`; the parameter `other` takes the type of the overridden method). `ClassConstraints` shared by the
    `Type` of the class (like the ancestors), computed by `resolveConstraints()` right after the hierarchy (needed by
    `checkMapKeys()` in `resolveTypes()`), read by `satisfies()`: every class is `equatable` (identity without `equals`),
    `ordered`/`key`/`printable` only if declared. `checkContracts()` after `completeClasses()`: E0247 (missing method,
    wrong type, not public), E0248 (derived and written; `ordered`/`key` derived with `equals` written), E0249
    (field that does not satisfy the constraint, non-`const` field of a derived key). Analysis: `<` between `ordered` classes
    (also subclasses), interpolation of the `printable` classes, keys of `key` classes, messages with the help
    `#[derive(...)]`.
  - **VM**: `ClassDescriptor::contracts()` (indexes of the four methods, class of `other` of `equals`/`compare`);
    `Binary` (comparisons on instances and tuples), `Format`, maps, `contains`/`indexOf` call the methods with `call()`
    (operands left on the stack as roots, copies of the `Constant`s because the stack can grow); `equals` only with
    an instance of the class of its `other`, otherwise `false`. `MapObject` rewritten: no more `MapKey`, index by
    hash computed by the VM (`keyHash`: values, tuples, variants, `hash` of the instances) and keys told apart by the VM
    (`equalKeys`, the tags of the enums ignored as before); a map changed by `equals`/`hash` during a search is
    E0511. Instruction `Derive` (`Equals` with the same class at run time, `Compare` lexicographic, `Hash`, `Text`
    `Point(x: 1, y: 2)` with the name of the class of the instance and the fields of the class that declares the method).
    `NativeContext::lessThan()` (used by the generic `math::min`/`max`/`clamp`) and `printableValue()` call the methods.
    Traces: `CallFrame::fromInstruction`, no `<host>` frame for the methods called by an instruction (it stays when a
    native function calls them, `strings::join`).
  - **Classes of the host**: `NativeClass::implements(TypeConstraint)` with the native methods declared before (asserts on the
    types); `ClassConstraints` in the type of the class.
  - **Format `.ikb`/`.ikl` 4.9** (only additions): `Derive` (opcode 35), operators 16/17 of `Binary`, the contracts in the
    class constants, the written constraints (`u8` derives, `u8` implements) in the classes of the libraries.
  - **LSP**: completion of the arguments of the attributes (inside `#[derive(`/`#[implements(` the constraints not yet
    written; inside `#[deprecated(` the parameters not yet given, `note = `/`since = `; nothing inside a string);
    `p.` proposes the derived methods with their type.
  - **Tests**: `tests/programs/contracts/` (derive, implements with all equal hashes, inheritance, generics, identity,
    runtime errors caught, E0247–E0249, operators), `attributes/error_derive_arguments`, `modules/contracts`,
    `LibraryTests.contracts`, `HostClassTests.contracts`, `SemanticModelTests.DerivedMethods`, LSP session
    `attributes`; guide (ch. 15, "Classes that compare and print"), tour, grammar, errors, stdlib, embedding,
    libraries, bytecode-format, TextMate grammar (`===`).
  - **Not done / to know**: the derived methods have no declaration in the semantic model (their name is not
    written in the source: no "go to definition" nor rename; the check `sourceText(span) == name` prevents
    it on purpose). The derived `equals` compares lists and maps of the fields by identity (like `==`, until the
    containers are compared by content). The derived `compare` inherited by two sibling subclasses compares the
    fields of the base: it can give 0 between instances that `equals` says are different. The hashes depend on the platform (they must not
    be saved). The derived `toString` writes the strings without quotes, like tuples and variants.
- 01/12/2026 (T34d): done, with the decisions of the user written in the task.
  - **Constraints**: `TypeConstraints` (a set, `Type::constraints()` in place of `constraint()`), six new constraints
    `add`, `subtract`, `multiply`, `divide`, `remainder`, `negate` (`int`/`real`, `add` also `string`; `numeric`
    implies them); `<T : add + divide>` in the parser (`TypeParameter::constraints`) and in the signatures (`<'T:add+divide>`); E0324
    names the first constraint not satisfied.
  - **Classes**: `#[implements(add, ...)]` (not `derive`); `OPERATOR_CONTRACTS` in `classes.h`. The overloads of the methods
    of the operators have a hidden name from the second on (`add#2`, `writtenMethodName()`; in the traces, in the
    messages and in the semantic model the written name); an override replaces the overload with the same types of the
    parameters (`completeClass()`); `ClassInfo::slotOf()`/`overloadSlots()`. `checkOperators()`: E0247 (missing
    method, two parameters, no value, not public, generic, default values), E0201 (two overloads with the
    same operand, overload of an operator not implemented). `resolveOperators()` puts the flags of
    `ClassConstraints` (the method that takes and returns an instance: that of the type parameters) and
    `ClassConstraints::operators` (the implemented operators).
  - **Analysis and code**: `OperatorMethod` on `BinaryExpr`/`UnaryExpr` (`chooseOperatorMethod()`: the exact type, then the
    most specific; E0302 with the notes on the overloads); `a + b` is `a.add(b)` (Method + Call), `2.0 * v` is
    `v.multiplyRight(2.0)` with the left operand left in its slot (LocalVariable, Call, LocalVariableSet, Pop:
    no new opcode, order of evaluation from the left); the compound ones go through `emitBinaryOperator()`; direct
    calls with overloads `v.multiply(x)` (`analyzeOverloadedMethodCall()`, E0307/E0308).
  - **VM**: `Binary`/`Unary` on an instance call `ClassContracts::operators` (or the native method of the class
    of the host); format `.ikb`/`.ikl` **4.10** (only additions: the operators in the class constants, `u8` operators
    in the classes of the libraries).
  - **Classes of the host**: `NativeClass::implements(TypeConstraint::Add)` with `add` and/or `addRight` (one method per name,
    no overloads).
  - **Tests**: `tests/programs/operators/` (operators, overloads, compound ones, order of evaluation, generics with several
    constraints, inheritance, runtime errors, E0247/E0201/E0302/E0307/E0308/E0324/E0228), `modules/operators`,
    `LibraryTests.operators`, `HostClassTests.operators`, `TypesTests.genericFunctions`; guide (ch. 15, "Classes with
    operators"), tour, grammar, errors, embedding, libraries, bytecode-format.
  - **Not done / to know**: the uses of an operator are not references to the method in the semantic model (no
    hover on `+`, "find the references" of `add` does not count them); a direct call of an overload records the first
    overload as an occurrence; no W0009 for a `#[deprecated]` operator method used with the operator; the overloads
    exist only for the methods of the operators (not for the other methods nor for the classes of the host).
- 02/12/2026 (T35, first commit: the generic classes and methods, step 0). Choices and discoveries.
  - **Decisions of the user** (02/12/2026, in the section of the task): the containers of Python that are needed (`set`, `deque`,
    `heap` new), predefined types for the performance, `==` by content, generic methods in T35.
  - **Types**: `Type::classType()` with `ClassGenerics` (type parameters of the class and ancestors as types with their
    arguments, owned by the compiler: weak pointer in the types, because an ancestor can name the class itself,
    `class Item : Comparable<Item>`); the type arguments in the shared data like the elements of a list
    (`typeArguments()`, `withTypeArguments()`); `asClass(id)` gives a subclass seen as its generic base
    (`IntBox` as `Box<int>`), `typeBindings()` the parameters of the class; equality with the arguments (invariant),
    `isAssignable` and `unionOf` for the subclasses with the arguments; signatures `$1::Box<int,string>`.
  - **Compiler**: `ClassStmt::typeParameters()`; `ClassInfo::typeParameters`/`generics`/`baseType`; the parameters are
    symbols `TypeParameter` of the scope of the members with `classId` (the types of the fields and of the methods see them, the bodies of the
    methods through `findTypeName()`), never visible to the static members (**E0347**, `m_staticMemberTypes`); the type of the
    class has its own parameters as arguments (`this` is `Box<T>`). `resolveType()` → `classWithArguments()`: number
    (E0325, also `Box` without arguments), constraints (E0324, `checkTypeArguments()`, postponed after
    `resolveConstraints()` for the bases). `resolveClassHierarchy()` fills `ClassGenerics::ancestors`;
    `completeClass()`/`completeInit()`/the operators substitute the types of the inherited members. A field of type `T`
    without a value must be assigned by `init` (E0219).
  - **Analysis**: `findMember(klass, member, receiver)` substitutes the parameters of the class that declares the member;
    the constructor of a generic class is a generic function (`Box(1)`, `Box<int>(1)` with `instantiate()`),
    inferred **first from the expected type** (`inferCall(..., expectedFirst)`: the type arguments are invariant);
    `Inference::match` and `mentions` know the classes; `chooseOperatorMethod()` substitutes.
  - **My choice (to confirm)**: the plan said "`is Box<int>` not allowed"; it is allowed when the union has a single
    `Box` (the VM looks at the class, the compiler at the rest), while `Box<int> | Box<string>` is E0317 (new note).
    Telling apart `Box<int> | Box<string>` too is the task **T35b** (added on 02/12/2026).
  - **Tour** (added later, 02/12/2026, on request of the user): `examples/tour.iki` had been updated neither by
    T64 nor by T35. Now "Lists and maps" has `==`/`===`, `getOrInsert`, arguments by name, sets, deques and heaps; "Enums" has
    an enum with data (`Drink`, `match` on the variants, `is`); the new section "Generic classes and enums" has `Box<T>` with
    a generic method, a subclass of `Box<int>` and `Maybe<T>`. Step 5 of the protocol now asks for the tour.
  - **Format 4.11** (only additions): the type parameters and the base with the arguments of the classes of a library; the
    reader accepts `this` with arguments in the methods.
  - **Semantic model**: `ClassMembers::typeParameters`, `membersOf()` substitutes (`b.` on a `Box<int>`); the `T`s in the
    types of the fields and of the base are references (`recordClassTypeParameters()`).
  - **Tests**: `tests/programs/generics/classes*.iki` and `error_class_*`, `modules/generic_classes`,
    `generics/methods.iki`, `error_generic_override`, `error_generic_method_value`, `TypesTests.genericClasses`,
    `SemanticModelTests.GenericClasses`, `LibraryTests.genericClasses`, `CodeSuiteGenerics`; guide (ch. 15, "Generic
    classes"), grammar, errors (E0347, E0317, E0219, E0324, E0325, E0322; E0229 withdrawn), bytecode-format.
  - **Generic methods** (same commit): E0229 withdrawn; the type of a method with type parameters is generic
    (`findMember()`), the call `b.map(f)` goes through `inferCall()` (which now takes the name, not the `VariableExpr`),
    `b.map<string>(f)` with the type arguments on `GetExpr` (parser, `instantiate()` a template for names and methods), a
    generic method as a value wants its arguments or an expected function type (E0322); an override has as many
    type parameters, in order, with the same constraints (E0234, the parameters renamed by position); abstract ones
    (`resolveTypes()` declares them), in the libraries (`.ikl`: the type of the method is generic, `useClassLayout()`);
    `SemanticRecorder::expressionAgain()` updates the type of a node instantiated by the call.
  - **Not done here** (next commits of T35): generic enums, containers.
- 02/12/2026 (T35, second commit: the generic enums). Choices and discoveries.
  - `enum Option<T> { None, Some(T) }`: type parameters (with constraints) for the types of the fields, only with data (**E0348**);
    `SumLayout::typeParameters`, the type `Sum` with the type arguments like the classes (`Option<int>`,
    `Option<int>::Some`, signature `+$1::Option.Some<int>`), `typeBindings()` from the layout; `EnumInfo::typeParameters` and
    `typeScope` (the scope of the parameters, where the types of the fields are resolved); `enumWithArguments()` (E0325, E0324).
  - A variant with data is a generic function (from the expected type first, like the constructors); one without data takes the
    arguments from the expected type (E0322 without it), also to the right of `==`/`!=` (`x == Option::None`); `is`, the patterns and the fields
    take those of the value (`withArgumentsOf()`); `testsTypeParameter()` (types.h): E0326 does not fire for the
    type arguments of classes and enums (the VM looks at the class and at the variant). The coverage of `match` substitutes.
  - **Bug of T64 found by the fuzz**: `var s : Shape;` (enum with data without a value) was an internal error; now E0205
    (`enums/data_uninitialized.iki`).
  - Tests: `enums/generic_*.iki`, `TypesTests.genericEnums`, `SemanticModelTests.GenericEnums`; guide (ch. 11), grammar,
    errors (E0348, E0322, E0325, E0317), bytecode-format.
  - **Not done**: the enums (generic or not) in the compiled libraries stay the pre-existing bug noted under T64.
- 02/12/2026 (T35, third commit: the containers; T35 closed). Choices and discoveries.
  - **Approved API** (in the section of the task). Types `VariableType::Set`/`Deque`/`Heap` like the list
    (`Type::sequence()`, `hasElements()`, `element()`); `satisfies(equatable)` of the containers through their elements
    (never the heap), never `ordered`/`key`/`printable`.
  - **VM**: a set is a `MapObject` of type `Set` (keys without values: hash, `equals` and insertion order already
    there), a heap a `ListObject` of type `Heap` (min-heap, `siftUp`/`siftDown` with `orderedValues`: the `compare`
    of a class that changes the heap is E0511), a deque a `DequeObject` (`std::deque`). **No new opcode**: twelve
    new operations of `Container` (format 4.11, same number as the commit of the classes), the literals and the empty values
    of sets/deques/heaps are converted lists (`ToSet`/`ToDeque`/`ToHeap`). `containerOperation()` rewritten for the six
    containers; the new objects stay on the stack while they are filled (GC).
  - **`==` by content** (`equalValues()`: lists and deques element by element, maps and sets without order; `hasContracts()`
    sends them there); E0302 for the containers of elements that are not `equatable` and for the heaps (`===` stays the identity). The derived
    `equals` now compare the container fields by content.
  - **Syntax**: `{1, 2}` is a set (no `:` after the first element; `MapExpr::isSet()`, entries without a value), `{}` is an
    empty set where a set and not a map is expected; a list literal makes a deque or a heap where it is expected.
  - **Errors**: E0311 also for the elements of the sets, **E0349** (elements of a heap that are not `ordered`), E0312/E0314 (set,
    heap), E0509/E0511 extended. `checkMapKeys()` also checks sets and heaps; `checkKeyType()` accepts the `T : key`s.
  - **Names of the parameters** of the methods of the containers (`ContainerMethod::parameters`, signature in the semantic model);
    the arguments by name out of order go through temporaries (like the calls). `map.getOrInsert(k, default)`.
  - Tests: `containers/sets.iki`, `deques.iki`, `heaps.iki`, `equality.iki`, `named_arguments.iki`,
    `gc_new_containers.iki`, `error_element_types.iki`, `heap_pop_empty.iki`, `set_modified_while_iterating.iki`,
    `SemanticModelTests.Containers`, `TypesTests.constraints`, `CodeSuiteContainers`; guide (ch. 8), grammar, stdlib,
    errors, bytecode-format.
  - **Not done**: the functions on the collections (`sort`, `map`, `filter`, `counts` for the `Counter` of Python: T44e); the
    printing of the containers (T44h); the containers in the embedding API stay opaque values.
- 02/12/2026 (T35b). Choices and discoveries.
  - **Decisions of the user**: views in the VM for the subclasses (the class descriptor holds the type arguments
    of the ancestors, `.ikb` **4.12**); the undetermined downward test is a **new code, E0350** (not E0326).
  - **Compiler**: `toldApart()` tells apart two types of the same class (or a class and a subclass seen as the
    base) and of the same generic enum by the arguments, except type parameters (E0317 stays only for those, a single
    note "a type parameter can be any type"). `entryTags()` gives the tag to an instance of a generic class (with arguments) or to
    a value of a generic enum that enters a union with other types of its class/enum; a class without parameters
    (`IntBox : Box<int>`) does not need it (the VM reads the ancestors in the descriptor). `undeterminedTest()` → E0350 in
    `is` and in the patterns (`checkDeterminedTest()`), only for the bases from which the test can be true; with a
    non-generic base (`Animal`) a `Box<int>` is not determined: **pre-existing bug closed** (`x : Box<int>; x is Weird<int,
    bool>` checked only the class, true for a `Weird<int, string>`, and the VM crashed).
  - **New syntax**: `Option<int>::Some` in the types (`Type::named(name, args, variant)`, `writtenVariant()`, resolved by
    `resolveType()`; E0222 for a name that is not a variant) and in the patterns (`Box<int>`, `Option<int>::None`,
    `Option<int>::Some(n)`: `Parser::m_variantName`, the token of the variant with the whole name at the span of `Some`,
    recorded in the semantic model). Without arguments on a value with several types of the enum: **E0325** ("needs its type
    arguments here", `checkImplicitArguments()`); `Option::None` where the expected type has several types of the enum: **E0322**.
    `inferCall()` does not take the arguments from the expected type when this has several types of the class being made (`Box("a")`
    for a `Box<int> | Box<string>`: the arguments decide).
  - **VM**: `tagValue()` for the instances (in place, never an ancestor in place of a more specific type) and for the values of
    enums (in place; the variants without data, made once, copied once per type in `m_taggedUnitVariants`,
    roots of the GC; `==` by content finds them equal, `===` does not). `hasTypeArguments()`: the signatures of the descriptor
    (`classGenerics()`, parsed once) matched to the tag and to the tested type with `bindTypeParameters()` (in
    `types.h`); a parameter that nothing determines counts as any type (the compiler guarantees that it does not matter).
  - **Pre-existing bug** found: `Type::unionOf()` read the vector inside `erase_if` (elements already moved: crash with
    a class, a subclass and another instance of the base in the same union); now it decides first what to remove.
  - Tests: `generics/classes_told_apart.iki`, `generics/error_undetermined_test.iki`, `generics/error_class_union.iki`
    (now the case with `T`), `enums/generic_told_apart.iki`, `enums/error_implicit_arguments.iki`,
    `modules/generic_told_apart/`, `LibraryTests.genericInstancesToldApart`, `TypesTests.genericClasses`/
    `undeterminedTests`/`genericEnums`, `SemanticModelTests.GenericTypesToldApart`; guide (ch. 11 and 15), grammar,
    errors (E0350 new; E0317, E0322, E0325, E0222), bytecode-format, tour. ASan/UBSan clean.
  - **Not done**: the enums in the compiled libraries (pre-existing bug of T64, unchanged); the map keys that are
    unions (E0311, as before).
- 02/12/2026 (T44e). Choices and discoveries.
  - **Decisions of the user** (in the section of the task): methods, in place and as a copy, `range` predefined, the operations
    with a function written by the compiler. The API is the approved one; `sort(compare)` has the optional parameter
    (`= ascending` in the signatures), not an overload.
  - **Compiler**: `containerMethods()` has the new functions (`ContainerMethod::collection`, `defaults`; `map`,
    `reduce`, `sortBy`, `sortedBy` with generic types, type parameters `U`/`K` with id = name like the generic natives of
    T33b); `genericCallee` accepts the methods of the containers (inference of the types of the lambdas from the elements);
    `MemberAccess::collection` (`CollectionMethod`, `collectionmethod.h`) sends the call to
    `Compiler::compileCollectionCall()` (`compilercollections.cpp`): the loops (container, version, position in slots
    without a name, `KeyAt`, `CheckVersion`, the function with `Call`), the early exits of `any`/`all`/`find` at the same
    height of the stack; `sorted`/`reversed` are a copy (`ToList` now also copies lists and deques) sorted or reversed
    in place. The methods without a function that correspond to an operation (`min`, `max`, `join`, `counts`, `items`,
    `reverse`) go through the way of T35a. Constraints on the elements: **E0324** (`checkElementConstraint()`), `sort()`
    without a function after the binding of the arguments.
  - **`range`**: `VariableExpr::isRange()` like `error(...)` (hidden by a declaration of the name), parameters with
    names `start`/`end`/`step = 1`; `for (i in range(...))` with one variable: `m_rangeLoop`/`m_rangeOperands`, then
    `compileForRange()`: the number of the elements computed once (`RangeLength`, without overflow), the value does not
    advance beyond the last one (`range(MAX_INT - 1, MAX_INT)` works). LSP completion and TextMate grammar.
  - **VM / format 4.13** (only additions, operations 30–42 of `Container`): `Sort`, `SortWith`, `SortByKeys` (in
    `sortList()`: fast ways for int, real with NaN last, values without methods; otherwise a stable merge sort on the
    positions, `sortedPositions()`, which does not read outside of its ranges whatever the comparator answers
    (std::stable_sort with an inconsistent comparator is undefined), on a copy in the stack (root of the GC), the list
    written at the end: an error leaves it as it was), `Reverse`, `Slice`, `Min`, `Max`, `Sum` (the zero from the compiler),
    `Join`, `Counts`, `Items`, `Range`, `RangeLength`.
  - Message of E0511 changed to "changed during a loop over it" (it also holds for `map`, `filter`...).
  - Tests: `tests/programs/collections/` (lists, sorting, other containers, `range`, `range` hidden, compile
    and runtime errors with the traces), `SemanticModelTests.CollectionFunctions`; guide (ch. 8), grammar, stdlib,
    errors (E0324, E0505, E0509, E0511), bytecode-format, tour.
  - **Not done**: the functions of the containers as values (`xs.map` without a call stays E0313); lazy `range` and
    `map`/`filter` on generators (T43); `join` also stays `strings::join`; the printing of the containers (T44h).
- 05/12/2026 (T43). Choices and discoveries.
  - **Decisions of the user** in the section of the task (stackless generators, `hasNext()`/`next()`, explicit closing,
    anonymous generators and methods, lazy `map`/`filter`/`take`/`toList`, `yield*`). Form of the delegation fixed: `yield*
    values;`, also on lists, sets, deques and keys of maps (it is the hidden loop `for (v in values) yield v;`, made
    by the parser). `yield` is a keyword (it was reserved since T55); `generator` stays a free name.
  - **Compiler**: a function is a generator when the return type is `generator<T>` and the body has a `yield`
    (without `yield` it is a normal function that returns a generator). New errors: **E0406** (`yield` outside of a
    generator, also in a nested function), **E0407** (type of the value), **E0408** (`return` with a value),
    **E0409** (`yield` in a `finally`: the closing must end); no E0400 for the generators. The type is
    covariant, without a default value (E0205), comparable only with `===` (E0302), neither a key nor printable; two
    generators in a union are E0317 (the value does not carry the type of its elements: dedicated note). The `for` over a
    generator is wrapped by `compileWithFinally()` (extracted from `visit(TryStmt)`), whose finally is `Generator Close`.
  - **VM / format 4.14** (only additions): instruction `Generator` (opcode 36: `Start`, `Yield` with the target of the
    closing, `HasNext`, `Next`, `Close`, `Map`, `Filter`, `Take`). Resumption "by repetition": the frame of the generator is
    put back on the stack with as return address the instruction that asked for the value (and no argument to remove),
    which after `Yield`/`Return` runs again and finds the value; so no C++ recursion, and the handlers of the errors
    (T42) saved with the frame (the note of T42 on "its own handlers" is solved this way). The open upvalues of a suspended
    frame are "parked" in the generator (`Upvalue::park()`). Runtime errors: **E0514** (`next()` at the end),
    **E0515** (generator that asks itself or closes itself), E0505 for a negative `take`. An error in the body
    ends the generator and passes to whoever asked (`abandonFrames()`).
  - **Bug found** by the fuzz of the semantic model: `var g : generator<int>;` was an internal error (the default
    value is missing): now E0205.
  - Tests: `tests/programs/generators/` (basic, lazy, delegation, closing with break/return/error/`close()`, anonymous
    functions and methods, compile and runtime errors), `EmbedTests.generatorsAndTheHost` (opaque object between calls,
    step limit, error in the body, collection by the GC), `SemanticModelTests.Generators`; LSP completion and
    TextMate grammar; the tests `syntax/reserved_word_*` now use `async`/`await`. Guide (new ch. 17, following
    chapters renumbered), grammar, errors, bytecode-format, embedding, tour. ASan/UBSan and GC stress clean.
  - **Not done**: `send` (excluded by the user), stackful coroutines and `async`/`await` (after the 1.0), reading a
    generator directly from the embedding API (the host calls a function of the script), lazy `range`.
- 05/12/2026 (T38a). Choices and measurements.
  - Folder `ikizama/benchmarks/`: ten programs (`loop`, `arith_int`, `arith_real`, `calls`, `closures`, `strings`,
    `objects`, `trees`, `containers`, `generators`), each with the Python twin in functions; the script `run.py`
    (Python, only the standard library) compiles with `ikizamac`, measures the time of the process `ikizama` (5 runs after 1 of
    warm-up), prints median/min/max, the variation from the reference and the geometric mean of the variations, and
    **checks that the output of Ikizama is equal to that of Python** (a benchmark that computes something else is not a
    measurement). Options: `--save`/`--reference` (JSON), `--max-slowdown P` (exit 1: for T53), `--build-dir` (the build of
    another copy, e.g. a `git worktree` of `main`), `--bin-dir`, `--python`, `--no-reference`.
  - The benchmark of the collections is called `containers`: `collections.py` hid the module of the standard library
    of Python (also from the script); the Python twins run with `-I`.
  - CTest only compiles the programs without warnings (`e2e_benchmark_*`); manual job `.github/workflows/benchmarks.yml`
    (`workflow_dispatch`): the Release build of the branch and of a base (default `main`) on the same runner, table in the
    summary. The reference in `reference.json` is of the local machine and holds only there.
  - **First reference** (commit `b4b262a`, GCC 13 Release, i7-1195G7, Python 3.14.4; seconds, median of 5):

    | Benchmark | Ikizama | Python | Ikizama/Python |
    |---|---|---|---|
    | `loop` (20 M iterations) | 0.82 | 0.32 | 2.6 |
    | `arith_int` | 0.87 | 0.84 | 1.0 |
    | `arith_real` | 0.73 | 0.33 | 2.2 |
    | `calls` | 0.49 | 0.18 | 2.7 |
    | `closures` | 0.55 | 0.27 | 2.0 |
    | `strings` | 0.82 | 0.42 | 2.0 |
    | `objects` | 0.42 | 0.22 | 1.9 |
    | `trees` | 0.46 | 0.21 | 2.2 |
    | `containers` | 0.45 | 0.31 | 1.5 |
    | `generators` | 0.47 | 0.15 | 3.1 |

    The runs of a program stay within 2–3%. With respect to 14/11 (table of T38) Ikizama is almost equal on the
    bare loop (~41 ns per iteration, it was 36), but Python 3.14 is faster than 3.12: Ikizama is now 2–3 times
    slower than Python with the local variables (on a par only on the integer arithmetic, where Python pays for the arbitrary
    precision integers). The margin to recover is the work of T38–T40.
- 05/12/2026 (decision of the user, after T38a). **T38 and T40 enter the 1.0**, in the schedule right after T38a and before
  T53 (18b, 18c): T38 rewrites the loop of the interpreter in which T53 puts its hooks, so it is better to do it first. Their
  dependencies are already done (T38a; T40 depends on T38). What stays after the 1.0: T39 (typed opcodes and fused
  instructions: they change the `.ikb` format, which in any case is not stable in the 1.x), T47 (incremental GC) and T48 (tail calls).
- 05/12/2026 (T38). Choices and measurements.
  - **Threaded dispatch**: every handler ends with `DISPATCH()`/`NEXT()` (no loop nor check of `Return` at every
    instruction); on MSVC a `switch` at the end of every handler. By itself the threaded dispatch turned out **slower**
    (+20%): every instruction copied the packed struct into memory and read back its misaligned operand (failed store
    forwarding). Now the operands are read where they are (`readOperand`, macro `IKIZAMA_OPERAND` in `opmapper.h`).
  - **Local registers**: `ip`, the top of the stack `sp`, the `base` of the frame and the constants of the chunk are local
    variables of `dispatch()`; `SYNC()` writes them back into the members before everything that reads the state of the VM (helpers,
    runtime errors, collections), `RELOAD()` reads them again after. The lambdas that captured the registers by reference
    kept them in memory: they are macros (`JUMP`, `CHECK_CONDITION`).
  - **Stack**: `ValueStack` (`valuestack.h`), an array with a pointer to the top; push without checks in the loop, because every
    frame at its entry receives the space of its maximum height (`Function::maxStackHeight()`, atomic, computed by the
    verifier: the highest of the heights at the start of the instructions); the rest of the code uses `push_back`/`insert`/
    `append`, which make the array grow. **Choice not foreseen by the plan**: the code that the compiler gives without
    verifying it is verified by `VirtualMachine::interpret()` (once per function); a function that is not verified
    and gets to a frame is a corrupted binary.
  - **Values**: `Constant` trivially copyable (`static_assert`, 16 bytes). The frames and `m_function` have a
    `const Function*` (the closure in the slot of the callee keeps it alive; `m_program` holds the script): no atomic counts
    of `shared_ptr` at every call.
  - **Checks**: `Binary`/`Unary` have a fast path for `int` and `real` (result in place of the operand,
    without `RawString` nor `collectIfNeeded()`; overflow and division by zero go through the general path, which gives
    the error); fast path for the call of a closure and for the return; `m_highestOpenSlot` says without a search whether
    a return, `StackPop` or `CloseUpvalues` have upvalues to close (before, the fast return was always skipped, because
    a recursive global function keeps an upvalue of the script open); inline read of the open upvalues;
    `countStep()` inline, the work only with a step limit or an `interrupt()`.
  - New tests: `BytecodeVerifierTests.theMaximumHeightOfEveryFunction`, `VmStackTests.theStackGrowsUnderDeepFrames`,
    `VmStackTests.openUpvaluesSurviveTheGrowthOfTheStack`. Suite green also with ASan/UBSan and `IKIZAMA_GC_STRESS=1`.
  - **Times** (same machine as T38a, GCC 13 Release, Python 3.14.4; seconds, median of 7; `reference.json`
    rewritten):

    | Benchmark | Before (T38a) | After | Variation | Python | Ikizama/Python |
    |---|---|---|---|---|---|
    | `loop` | 0.81 | 0.29 | −64% | 0.29 | 1.0 |
    | `arith_int` | 0.89 | 0.47 | −47% | 0.80 | 0.6 |
    | `arith_real` | 0.74 | 0.21 | −72% | 0.31 | 0.7 |
    | `calls` | 0.48 | 0.19 | −59% | 0.18 | 1.1 |
    | `closures` | 0.56 | 0.27 | −52% | 0.25 | 1.1 |
    | `strings` | 0.84 | 0.65 | −22% | 0.40 | 1.6 |
    | `objects` | 0.41 | 0.21 | −48% | 0.20 | 1.1 |
    | `trees` | 0.45 | 0.24 | −47% | 0.20 | 1.2 |
    | `containers` | 0.43 | 0.26 | −40% | 0.29 | 0.9 |
    | `generators` | 0.47 | 0.27 | −43% | 0.14 | 1.9 |

    Geometric mean −51%. The bare loop is on a par with Python 3.14 (the goal was CPython 3.12, slower).
    `strings` and `trees` stay far (allocations, strings and GC: T40) and `generators` (the operations of the generators
    go through the helpers: possibly T39).
  - Attention when measuring: right after an LTO build the hot CPU of the laptop gives times 10–15% higher; better
    to wait a minute.
- 05/12/2026 (T40). Choices and measurements.
  - **How it is measured**: `perf` (enabled by the user with `kernel.perf_event_paranoid=1`) for the profiles; for the comparisons the
    **cycles in user space** (`perf stat -e cycles:u`, median of 5, the two builds alternated), not the time: the time
    changes by 10–20% with the temperature of the CPU after an LTO build, the cycles by 1–2%. `loop` (no call,
    no allocation) acts as the control: it moves only because of the layout of the code (±4% in time).
  - **Strings**: an interpolation `$"item {i} of {n}: {i * 2}"` made 8 strings in the heap (3 `Format`, 5 `Binary
    Plus`, each a copy of the whole text before). **Choice not foreseen by the plan**: a new instruction `Concat n`
    (opcode 37, `.ikb` format **4.15**) joins the n pieces in a single allocation; the values of type none, bool, int and
    real without a specification are converted by it (the same text as `Format ""`), the others still go through `Format`; a
    single string is not joined. `+` between string and text reserves the right size and writes the numbers with
    `std::to_chars` (`constantoperation::appendText()`, shared with `Concat`). Tests: `interpolation/pieces.iki`, the tests
    of opcodes, mapper, disassembler, verifier and VM (`VmStringTests`).
  - **Allocation**: the pool per thread (`IkiObjectPool`, already since T45) now chooses the free list with an index by
    multiples of 8 bytes (it was a linear search), up to 512 bytes. An `Instance` holds its fields in the same block,
    after the object (`Instance::create()`, the size in 8 bytes before the block for its `operator delete`: no
    destroying delete, risky with the virtual destructors on MSVC); `fields()` is a `std::span`. It was half of the
    `malloc`s of `trees`.
  - **GC**: the threshold was already adaptive (twice the live objects after a collection, like Lua). Tried the factors 3 and
    4: no measurable difference (`trees`: 77 collections with ~17k live objects; fewer markings but a larger working
    set for the pool), 2 stays. Removed the pass over all the objects before the marking: the sweep turns the
    survivors white again. The cost that remains is per object (a marking and a `delete`), inherent to mark & sweep: T47.
  - **Calls** (found by the profile, outside of the plan but at zero cost): `enterClosure()` built the `CallFrame` apart
    and copied it with reads wider than the writes (failed store forwarding at every call, 20% of `trees`):
    now the fields are written in their place (also in the resumption of a generator); the error messages of the call in
    a cold function (`throwCallError()`), so the frame of `enterClosure()` no longer has the space of the messages nor the
    stack protection.
  - **Evaluated and left**: the short strings inside the object (the bytes after the object, a single allocation also over
    the 15 bytes of the SSO of `std::string`): they would remove about 10% of `strings` (the `malloc`/`free` of the long texts), but
    they change ~190 points (`toRawStringPtr()`, `asString()` of the library, the creation) from `std::string` to
    `std::string_view`; the interning of the string constants of the program: they are already unique objects of the chunk and the comparisons
    are by content, no gain without comparisons by pointer. Still visible in the profiles of `strings` is the path
    of the natives (`callNative`, `std::function`, check of the types of the arguments: ~13%), for T39.
  - **Race found by ASan** (of T38, not of T40): with `IKIZAMA_GC_STRESS=1` under ASan `EmbedTests.independentVmsInParallel`
    failed with "a function that was not verified": the verifier wrote the height of the script before verifying
    its functions, and the VM of another thread, finding the script verified, called a function not verified
    yet. Now the height of a function is written after those of the functions inside it, with release/acquire.
  - **Cycles** (millions, `HEAD` before T40 → after; GCC 13 Release, i7-1195G7; the ratio with Python from the time, measured
    together):

    | Benchmark | Before | After | Variation | Ikizama/Python |
    |---|---|---|---|---|
    | `loop` | 1376 | 1372 | 0% | 1.0 |
    | `arith_int` | 2225 | 2227 | 0% | 0.5 |
    | `arith_real` | 979 | 965 | −1% | 0.7 |
    | `calls` | 908 | 774 | −15% | 0.9 |
    | `closures` | 1280 | 1043 | −19% | 0.9 |
    | `strings` | 2943 | 1701 | −42% | 0.9 |
    | `objects` | 1017 | 886 | −13% | 1.0 |
    | `trees` | 1178 | 964 | −18% | 1.1 |
    | `containers` | 1074 | 1064 | −1% | 0.9 |
    | `generators` | 1204 | 1140 | −5% | 1.7 |

    Geometric mean −12.5%. `strings` goes from 1.6 to 0.9 times Python 3.14; only `generators` stays far (T39).
  - **Times** (seconds, median of 7, cold CPU; `reference.json` rewritten, the commit in the file is the one before T40
    because the work was not committed yet): `loop` 0.29 (−2%), `arith_int` 0.48 (−1%), `arith_real` 0.21 (−2%),
    `calls` 0.16 (−18%), `closures` 0.22 (−21%), `strings` 0.36 (−47%), `objects` 0.19 (−15%), `trees` 0.20 (−22%),
    `containers` 0.26 (−6%), `generators` 0.25 (−11%); geometric mean −15.6%.
- 05/12/2026 (decision of the user, after T40). **T39 enters the 1.0**, in the schedule after T40 and before T53 (18d), for the
  same reason as T38 (it rewrites the instructions and the loop in which T53 puts its hooks). Dependency (T38) already done. From the
  measurements of T40, the points to look at: the dispatch (30–55% of the profiles), the checks for the corrupted files in the hot
  instructions (`instanceWithField`, 5% of `trees`), the path of the natives (`callNative`, `std::function`, check of the
  types of the arguments: ~13% of `strings`), the generators (1.7 times Python). T47 and T48 stay after the 1.0.
- 05/12/2026 (decision of the user). T39 reviewed: the check of the types on the stack in the verifier becomes **T73**,
  after the 1.0 (a lot of work for little gain: the numeric opcodes are safe even without it, because they do not dereference their
  operand); into T39 enter the path of the natives and a profile of the generators.
- 05/12/2026 (decision of the user). Added, after the 1.0, **T74** (ahead-of-time compilation to C, `ikizamac --native`:
  it goes alongside the VM) and **T75** (JIT: first the evaluation after T74, then possibly a baseline JIT for the hot functions).
  Comparison measured that day (best of 5, same laptop): `loop` Ikizama 0.30 s, Python 3.14 0.29, Perl 5.40
  0.36, Node 22 `--jitless` 0.20, PHP 8.5 without opcache 0.08; `calls` Ikizama 0.17, Python 0.18, Perl 0.58, Node `--jitless`
  0.20, PHP 0.08 (Node with JIT ~0.09, almost all process start).
- 05/12/2026 (request of the user, first step of T39). **`for (i in range(...))` in one instruction per iteration**:
  the benchmark `loop_range` (added in T38a) took 0.79 s against 0.29 of the bare `while` (16 instructions of
  bookkeeping per iteration: index, comparison, advance of the value, `StackPop`). New opcode `ForRange slot, pc`
  (format 4.16): the slots of the arguments become value, number of the remaining values (`RangeLength`, computed
  once) and step; at the end of the body `ForRange` removes the slots of the iteration (closing the upvalues, like
  `StackPop`), decrements the number, and if some remain it advances the value, pushes it as the variable of the new iteration and
  jumps to the body. With a `continue` in the body the `StackPop` before `ForRange` stays (the two ways arrive with the
  same height). Safe without a check of the types (it does not dereference, wrapping arithmetic, it writes integers).
  `loop_range`: 0.79 → 0.34 s.
- 05/12/2026 (end of T39). All the steps done, measuring the cycles (`perf stat -e cycles:u`, alternated runs) on the
  bytecode of the benchmarks. **Instructions** (format 4.16, a single version for the whole T39): `BinaryInt`/`BinaryReal` with
  the operator as an operand and the `...Constant` forms (constant right operand), `UnaryInt`/`UnaryReal`,
  `JumpIfNotInt`/`JumpIfNotReal` (comparison and jump for the condition of `if`/`while`/`for`, the comparison without conditional
  jumps: a mask per relation), `LocalVariableStore` (assignment as a statement) and `IncrementLocal`
  (`i = i + k`, `i += k` with constant k), `Generator ForNext` (a `for` over a generator: `HasNext` + jump + `Next` in
  one). Overflow and division by zero fall back on the general path (same messages). **Main discovery**: a large
  part of the time of the numeric loops was a store forwarding stall (a value written in pieces, type/tag/
  payload, then copied with 16-byte reads): now a number is written with a single 16-byte write
  (`platform::storeWords`, SSE2/NEON), and the overflow checks return `bool` instead of `std::optional`s built
  in memory. **Natives**: `int`/`real` arguments without a check, `bool` from the byte of the type, strings from the type
  of the object, the others with the check of before (`hostData<T>` checks only that it is a host instance, not the class:
  removing the check would not be safe); arguments copied into a fixed buffer instead of a `std::vector`;
  `std::function` left (negligible cost in the profiles). **Generators**: `ForNext` and `saveGeneratorFrame` which does not
  go through the upvalues when none is open in the frame. Times (median of 11, `reference.json` updated): arith_int
  0.475 → 0.124 s, arith_real 0.206 → 0.093, calls 0.165 → 0.105, closures 0.222 → 0.135, containers 0.256 → 0.194,
  generators 0.245 → 0.159, loop 0.293 → 0.079, loop_range 0.791 → 0.120, objects 0.191 → 0.130, strings 0.361 → 0.303,
  trees 0.200 → 0.202 (allocations, unchanged); geometric mean −49.6%. With respect to Python 3.14 all faster (from 0.15
  to 0.74 times its time) except `generators` (1.07) and `trees` (1.06). Validated with ASan/UBSan and `IKIZAMA_GC_STRESS=1`.
  Ideas not done, to take up again with T73/T74: jump with a comparison of two locals, loop inversion.
- 05/12/2026 (after T39, request of the user). **Comparison with other interpreters** on the 11 benchmarks of T38a, translated
  with the same algorithm into PHP, JavaScript, Perl and Lua (same output checked; time of the process, same
  laptop; long series with the loops ×10 or so, in order not to reward the start). Without JIT: Ikizama faster than Python 3.14
  and Perl 5.40 everywhere (on a par with Python on `generators` and `trees`), on a par with Node 22 `--jitless` (faster
  on the numeric loops, slower on `strings` and `trees`), about 1.2 times slower than PHP 8.5 (PHP measured with `php
  -n`: Xdebug active in the configuration of the system slowed it down 7 times) and than Lua 5.4 on the loops and the calls
  (`loop_range` 0.49 s against 0.26, `calls` 1.14 against 0.92 in the long series), faster than both on `containers`,
  `strings` and `generators`. LuaJIT with only the interpreter (`-joff`, written in assembly, 8-byte values) is 1.5–2 times
  faster on the loops and the calls; the JITs (PHP, Node, LuaJIT) from 3 to 10 times. The difference with Lua 5.4 is
  above all the architecture: a register VM, two instructions per iteration of a `for` where Ikizama executes five.
  Added **T76a** (measured register prototype and decisions) and **T76** (complete conversion), after the 1.0, proposed
  before T73–T75.
- 06/12/2026 (decisions of the user at the start of T53). **Evaluation of the expressions** (debug console, conditional
  breakpoints, logpoints as an interpolated string): the program is recompiled with `(() => <expression>)` injected before
  the stopped statement (types and names of that point, the whole language) and the closure is bound to the live frame as the
  instruction `Closure` would do (the assignments to the locals hold); an outer variable that the function does not capture is a
  clear error (the variables of the script are always captured, the frame of the script is alive). **Zero-cost hooks**: the
  loop of the interpreter in two instances (`dispatch<Debug>`), the one with the debugger chosen at the start of a run or of a
  call (the debugger is attached before; the pause can be asked at any moment). **Separate executable `ikizama-dap`** (like
  `ikizama-lsp`: a library without I/O and a `main`). **Brought forward from T54 the minimal registration of the debugger
  in the VS Code extension** (launch of a `.iki`, breakpoints, steps, variables, console): at the end of T53 one debugs from
  VS Code; T54 keeps the refinements and the packages.

- 06/12/2026 (end of T53). **Done in three commits**: the debug information in the `.ikb` (format 4.17:
  `Function::DebugInfo` with a stable id per function, the locals with slot, lifetime range and type, the names of the
  upvalues, the statements with offset, line and span; `--no-debug-info` removes it; `ikizama-dev disasm --debug-info`), the
  hooks in the VM (`DebugHooks`, `dispatch<Debug>`) with the debugger of the embedding API (`ikizama/debugger.h`), and
  `ikizama-dap` with the registration in the VS Code extension (F5 on a `.iki`, **Ikizama: Debug File**; an end-to-end
  test in VS Code: breakpoint, stack, evaluation). Choices: the breakpoints go to the first statement at the given line
  or after; the steps by depth of the calls (over: same depth or less, out: less), so `stepOut`
  stops at the *next* statement of the caller; a condition that does not compile or fails is written in the console
  and stops the program; the functions declared with `fun` are not among the variables (they filled the globals of the script
  with `Point::init` and the like); the evaluations run without hooks (an evaluation does not stop at the breakpoints); the compile
  errors of an evaluation give only the message (the source would show the injected lambda). In the
  DAP session the program runs on a thread of its own, which answers the requests on the stopped program from a queue (the pool
  of the objects is per thread: the evaluations must run on the thread of the VM); `terminate` interrupts the VM *before*
  resuming it and discards the output from there on (before, under load, the program could get to the end).
  **Cost without a debugger**: the mere presence of the second instance of the loop cost 12% on `loop` and `arith_real`
  (`cycles:u`): with LTO GCC stopped inlining `countStep()` and merged the tails of the handlers (cross-jumping, tail
  merge), so many handlers shared the same indirect jump and the prediction got worse (the base also had some merged,
  35 indirect jumps against the 57 of now, but not on the hot handlers). Remedy: `countStep()` always inline and
  `virtualmachine.cpp` compiled with `-fno-crossjumping -fno-tree-tail-merge` (GCC only); tried and discarded the debug
  loop in a separate file (with LTO nothing changes) and `concat`/`format`/`deriveOperation` forced inline (worse,
  +30%). Result with respect to before T53 (`cycles:u`, median of 11 alternated runs): arith_int −1.0%, arith_real
  +4.1% (+5.3% over 25), calls +0.2%, closures +1.6%, containers +0.1%, generators +2.1%, loop −5.1%, loop_range +0.3%,
  objects +4.8%, strings +0.5%, trees +1.6%; geometric mean about +0.8%, effects of the layout of the code.
  Clang and MSVC not measured (the flag is only for GCC). `reference.json` not updated. **Limits** (in `docs/tools.md`):
  no evaluation in the frames of the short anonymous functions (`(x) => ...`) nor in the functions of the compiled libraries;
  the types narrowed by `if`/`match` are not narrowed inside the evaluation; no `attach`, data breakpoint, restart frame
  (T53b). In T54 remain the refinements of the debugger (for example `indexedVariables` for the long lists, the inline
  values).
- 06/12/2026 (after T53, on request of the user). **Return value**: a `next` or `stepIn` that would leave a
  function with a return type stops first at its end (the closing brace; the expression of `(x) => ...`),
  with the returned value as the first variable of the `Locals`, `(return value)` (read-only), and in
  `Debugger::Stop::returnValue`. Hook `DebugHooks::onReturn` only in the debug instance of `Return` (no cost without a
  debugger), not for the script nor for the generators that end. Excluded the functions without a value and the `init`s (they would give
  `none` or the instance). From the end of a function every step goes on in the caller (also `stepOut`, which does not stop
  at the end): a `next` now no longer enters another call of the same statement of the caller, as it did before
  from a `return`. The implicit `return` has no span: the position is the `}` found in the text of its line.
  **Breakpoint on the `}`** (reported by the user: it moved to the first statement after, also in another function):
  the end of a function (the line of its last instruction, the implicit `return`) is a valid place like the first
  statement of a line, and the breakpoint there stops when the function returns (from any `return`), with the value
  in the `Locals`, also for the functions without a value. Only where no statement begins at the line (a lambda
  `(x) => ...` ends on the line of its statement); not for the script nor for the generators. The `}` of an inner
  block still moves to the following statement (which usually is in the same function, or its `}`).
- 07/12/2026 (plan, decision of the user): **version 0.1** before the 1.0, with everything the GUI needs, which starts
  from there instead of from the 1.0 (section "Version 0.1"). The comparison of the plan of the GUI with the code found undeclared
  gaps, which became new tasks: T78a (properties, hierarchy, enums and attributes of the classes and modules of the host:
  `NativeClass` had only methods, statics, constants and constructor, and its type no base), T78b (generic classes of the
  host), T78c (classes of the scripts that extend a class of the host: today forbidden), T79 (traced and weak references of the host:
  today only pins, the cycles tree ↔ handler are not collected), T80 (modules of the host in the tools:
  `ikizamac`, `ikizama-lsp`, `ikizama-dap` use only `standardLibrary()`), T81 (the release of the 0.1). T47 goes from
  "after the 1.0" to the 0.1 (U14 depended on it, but it was outside of the 1.0) and also depends on T79; T53b, T65, T69, T44b, T44d,
  T44f, T52 and T54 go into the 0.1. After the 0.1 the syntax of the `.iki` files no longer changes (the remaining tasks are library,
  tools and documentation).
- 07/12/2026 (end of T53b). **Done**: `Vm::reload()` in the embedding API (`src/embed/src/reload.cpp`),
  `Debugger::restartFrame()`, in the debug adapter `restartFrame` and the custom request `applyChanges`, in the VS Code
  extension the application on save during a pause (setting `ikizama.debug.applyChangesOnSave`, command
  **Ikizama: Apply Changes**). Choices:
  - **Identity**: the functions are matched by the debug id of T53 (module, functions that contain it, name,
    occurrence). A changed function keeps its `Function` object: the old chunk is moved (with its buffers:
    the instruction pointers stay valid) into a "retired" copy that the VM keeps forever and that the active frames and the
    generators already started (`GeneratorObject::code`) go on executing; the function constants of the new program are
    made to point at the running functions. A function with the same code but shifted positions (lines inserted
    above) takes only lines, spans and debug info, without "old" frames; no function changes when the same
    program is reloaded (test on every program of `tests/programs`).
  - **Refused changes** (new range of the catalogue, E0700–E0705: signature, captured variables and their types,
    top-level declarations, classes, enums, imports of the compiled libraries), none applied if there is
    one. The comparison uses a description of the top level that the compiler writes only in memory
    (`Function::layout()`) and the span of the declaration (`DebugInfo::declaration`): **`.ikb` format unchanged**, but the
    reload holds only for the programs compiled from the sources (a `.ikb` gives a `Usage` error). The top-level code
    is not run again: a new top-level function or variable is refused (E0702); new
    nested functions and lambdas are fine, new enums too.
  - **Restart frame with the current values of the parameters, not with the arguments of the call** (different from what is
    written in the steps of the task; like `PopFrames` of the JVM): keeping the arguments would cost at every call, in all
    the paths (call, methods, default values, calls of the host, generators). A reassigned parameter starts again with the
    new value. The frame starts again at the next `onStop` returned and stops at the first statement with the reason
    `restart`; possible also when stopped at a runtime error (one corrects, applies, tries the call again). Not the
    script, a started generator, nor a frame below a native function or an instruction that called the program
    (`equals` for `==`): frames of the innermost run (`m_runStopDepth`).
  - In the frames that execute old code (`(old code)` in the stack of the DAP) the variables are seen but nothing
    is evaluated; `applyChanges` only with the program paused (when running: "pause the program to apply the changes"); after
    the application an `invalidated` event updates the stack in VS Code.
  - **Bug found and corrected in the task**: after a restart the loop of the debugger could keep the markers of the statements of the
    old code (same `Function*`): the markers are read again when `m_codeGeneration` changes (only in the instance with
    the debugger). Without a debugger the loop of the interpreter does not change (a comparison in `Generator Start` and one in
    `resumeGenerator`, outside of the hot loops): benchmarks not measured again.
  - Tests: `tests/embed/reloadtests.cpp` (reload from the API with values held by the host, closures, methods, nested
    functions, generators, GC stress, every refused change with its code, restart in loops, methods, modules, lambdas,
    after an error, from the end of a function), the DAP session `reload` (new `copy` lines in the sessions: the program
    changes during the session), the end-to-end test in VS Code `applyChanges`; ASan/UBSan clean.
- 07/12/2026 (end of T78a). **Done**, in three commits:
  - **Properties**: `NativeClass::property(name, type, getter, setter, documentation)` (`NativeProperty`; without a setter it is
    read-only: assigning it, also with `+=`, is the new **E0251**). The accessors are native functions
    (`ui::Item::width`, `(ui::Item) -> int` and `(ui::Item, int) -> int`, the setter returns the value: the assignment is
    an expression), `MemberAccess::Kind::NativeProperty`, compiled as `Constant` + instance + `Call`. **Decision
    (step 1, "new instruction or `Method`")**: no new instruction, an access is *by construction* a call of a native
    method, so it costs as much as that; not measured apart. `r?.width`, `r?.width = 3`, `r.width += 1` (the instance
    kept in its slot) work without code dedicated to the chains.
  - **Properties in the patterns of `match` by name: no** (decision of step 1): the classes of the scripts have no patterns
    by fields (only the variants, T32c); if they were needed, they will be added for both together.
  - **Hierarchy**: `NativeClass::base(other)` (single inheritance, also between modules of the same registry; called
    before the members of the class and after the base of the base, assertions of the host), the ancestors shared with the `Type`
    of the class (same way as the classes of the scripts: `isAssignable`, `is`, narrowing, coverage of `match` with W0010,
    tags in the unions). Methods and properties inherited; a redefinition has the same type (assertion). The compiler
    names the function of the class of the static type; `callNative()` goes to `NativeClass::implementationFor()` only when
    the class of the instance is another one (one more comparison of pointers for the methods of the classes of the host, none for
    the other natives: benchmarks not measured again). The base classes of a module that is not imported have their
    `ClassInfo` anyway (`Compiler::declareHostClass()`). The scripts do not extend a class of the host yet (E0230, T78c).
  - **Enums of the modules**: `NativeModule::addEnum()` (given values or 0, 1, 2...), declared like those of the scripts
    (`Compiler::declareNativeEnum()`, `EnumInfo::native`): folded constants, exhaustive `match`, `values()`, `fromInt()`,
    name at run time. The int returned by a native function (or by a getter) called directly takes its enum from the
    compiler (`emitNativeEnumTag()`); for the values put in a list there is `NativeContext::makeEnum()`. **Limits
    noted**: a native function called as a value (`const f = ui::defaultAlign; f()`) returns an int without a tag
    (printed as an int); a module that uses the enum of another module requires the script to import that one too;
    **enums with data (T64) of the modules not done** (they would cost a layout and `TupleObject`s built by the host: step 3
    left it to be noted).
  - **Attributes of the modules**: `NativeModule::attribute(NativeAttribute)`; `AttributeTarget` moved into
    `common/native.h`; the parser accepts qualified names (`#[ui::preview(...)]`, `Attribute::qualifier`), the catalogue
    of T34b checks them per file with the attributes of the native modules that the file imports, with the name of the import
    (`ModuleAttributes`); arguments also ints, numbers, `true`/`false`, and mandatory ones (`required`). The valid ones
    written before the exported declarations are in `Export::attributes` (and, in a `.ikl`, of the classes, of the fields
    and of the methods), with the name of the real module (`ui::preview`) and the arguments as written. Semantic model:
    `attributeAt()` with the description, `attributesOf()`/`findAttribute()` per file; the language server proposes them after
    `#[` and completes their arguments.
  - **Format 4.19**: at the end of the file the table of the types of the native modules (classes of the host with bases, with the
    ancestors; enums with the values), checked by the reader with its registry (a `.ikb` is refused if a base or a value
    changes), and the attributes of the modules. The table lists all the classes with bases and all the enums of the imported
    modules, not only the used ones: conservative (a changed enum that is not used refuses the file), simpler to
    verify. Reference files regenerated (`IKIZAMA_BLESS=1` only on `vmtests` and `programstests`).
  - **Embedding**: `Library::klass<T>()` → `ClassBuilder<T>` (constructor, methods, typed properties, `base()`; the data
    of a subclass derive from those of the base, as the first base), `Library::enumeration()`,
    `Library::attribute()`; `examples/embedding` uses a hierarchy (`stage::Prop` → `stage::Actor`), properties and an enum;
    `docs/embedding.md`, `grammar.md`, `bytecode-format.md`, `libraries.md`, `errors.md` updated. The guide and the tour do not
    change: the standard library has no classes with bases, properties, enums or attributes, and their examples use only that.
  - Semantic model: the properties are `Member::Kind::Property` (LSP completion of kind Property, hover with
    `property width : int` and the documentation, "Read-only." for the read-only ones; `SemanticModel::memberAt()`).
  - Tests: `tests/core/vm/hostpropertytests.cpp` (a module `ui` with `Item`/`Rectangle`/`Text`, `Align`, `#[ui::preview]`:
    properties, optional chains, subtypes, redefinitions, `is`, `match` and coverage, unions, enums, right and
    wrong attributes, `.ikb` round trip, table of the types refused with another registry, semantic model, GC stress),
    `EmbedTests.typedClassesWithPropertiesAndBases`.
  - For T78b: the generic classes of the host will be able to reuse the accessors as native functions; the children
    (`children : list<ui::Item>`) held by the host wait for T79.
- 07/12/2026 (end of T78b). **Done**, in one commit:
  - **API**: `NativeClass::typeParameters({T})` (declared first; `Type::typeParameter("T", "T")`: the unique name is
    the name, as for the generic natives of T33b, so two classes can both have a `T`), `type()` is
    `ui::Property<'T>` and the members are written with that; `base(other, {arguments})` for a generic base
    (`ListModel<T> : Model`, `IntModel : ListModel<int>`); the ancestors as types in a `ClassGenerics` owned by the
    class (weak in the types, as for the classes of the scripts), `ancestorTypes()`. The constructor of a generic class is
    a generic function (`<T>(T) -> ui::Property<T>`): the type is inferred (`ui::Property(0)`), also from the expected type,
    or written (`ui::Property<int?>(none)`). A method can be generic in turn (`describeWith<U : printable>`):
    the inference of the generic calls now also holds for the native methods (`MemberAccess::Kind::NativeMethod` in the
    branch of `inferCall()`, before only functions, methods of the scripts and of the containers).
  - **Compiler**: `declareHostClass()` copies parameters and base with the arguments into the `ClassInfo`; `findMember()`
    substitutes the types of methods and properties with the arguments of the receiver (`asClass()` of the class that declares the
    member, also inherited from a generic base), and so do the operators (`chooseOperatorMethod()`) and the semantic
    model (hover and completion with the substituted types). Constraints of the parameters (E0324), number of the arguments
    (E0325), undetermined tests (E0350) reuse the code of T35/T35b: no new error.
  - **VM**: an instance of the host takes the tag of the type when it enters a union like the instances of the scripts
    (`tagValue()`), and the exact `hasType()` compares its arguments (`hasTypeArguments()` generalized: id, own
    type, ancestors by name and as types, from the `NativeClass`). `ui::Property<int> | ui::Property<string>`, `is` and
    `match` work.
  - **Signals (step 3)**: no new syntax. A type parameter can be a function or a tuple; a signal
    with several arguments is `ui::Signal<(int, string)>` with `connect(handler : (T) -> none)`, the handler receives a tuple
    (`(p) => ... p.0 ... p.1`). Tried with a test class in `vmtests` and in the embedding, where the host holds the
    handlers as `Value`s and calls them with `Vm::invoke()`. **For U14**: the final form of the signals (tuple or other) is
    chosen by U14; with the tuple a handler cannot destructure the parameters in the signature (`(x, label) => ...` is not a
    handler of `(int, string)`): if U14 wants it, either the destructuring of the parameters of the lambdas or a rule
    that "spreads" the tuple is needed; to decide there.
  - **Embedding**: `ClassBuilder::typeParameters()`, `base(builder, arguments)`; the members that use the parameters are
    declared with `native()` (Ikizama types). **Correction**: `Vm::checkArguments()` refused an argument for a
    parameter of type parameter kind (a handler `('T) -> none` held by the host): now any value of the VM is accepted (the compiler has
    checked them). **Limit noted** (not of T78b): `Vm::invoke()` cannot be called from the top-level code of the
    running program (E0508 "the program of this VM stopped..."): the host calls back the handlers from a call
    into the program (`vm.call(...)`); for the GUI (U10/U14, the event loop calls the handlers after `run()`) it should not
    matter, to check again there.
  - **Format 4.20**: the table of the classes of the host also lists the generic classes, with the type parameters (`'T`,
    `'T:ordered`) and the bases as type signatures (`ui::ListModel<int>`; for a class without arguments the signature is the id,
    so the 4.19 files are read as before). The reader refuses a `.ikb` if they change. Reference files regenerated
    (only `vmtests` and `programstests`).
  - Guide and tour do not change (the standard library has no generic classes of the host); `docs/embedding.md`,
    `grammar.md`, `bytecode-format.md` updated.
  - Tests: `tests/core/vm/hostgenerictests.cpp` (inference, written arguments, types of the members, generic methods, generic
    bases, constraints, E0350, unions and `match`, function and tuple parameters, inside generic functions, semantic
    model, `.ikb` refused with another registry; GC stress and `.ikb` round trip), `EmbedTests.genericClassesOfTheHost`;
    ASan/UBSan clean. `daptests` failed once in the baseline with `ctest -j16`: it was not the test but a race
    of the debug adapter (T53), corrected right after in a separate commit: `stopProgram()` interrupted the program before
    setting `m_terminating`, and if the thread of the program saw the interruption first it took it for an error (event
    `stopped` with `reason: exception`, "interrupted by the host": in VS Code a spurious "Paused on error" when pressing Stop).
    Now it sets first, then interrupts; the test makes it deterministic with `Session::Options::afterInterrupt` (the session
    `running` waits for the program to have reacted: with the old order it always fails).
- 07/12/2026 (end of T78c). **Done**, in one commit:
  - **Representation (decision of step 1)**: the instance of a class of the script that extends a class of the host is
    an `Instance` like the others (a single object for the script, with `Instance::create()`), whose first hidden field
    `$host` (`HOST_FIELD`, `classes.h`) holds the part of the host, a `HostInstance` made by the constructor of the host.
    Discarded a `HostInstance` with the fields after it: the instructions of the fields (`GetField`/`SetField`) and `Method` would remain
    to be generalized in the hot loops. `ClassDescriptor::hostClass()` (set by the compiler and by the reader from the
    ancestors with its registry) says which instances have it; `hostInstanceOf()`/`hostData<T>()` in `native.h`
    find it also inside an instance of the script, so methods and properties of the host work without changes. The
    finalizer of the data runs when the part is collected (right after the instance).
  - **`super.init(...)`**: `NativeClass::baseConstructor()`, a native function `(instance, parameters) -> none` created
    with the constructor, calls `NativeContext::constructBase()`: the VM runs the constructor of the host, and the first
    `makeInstance()` of the class it does gives the data to the instance of the script and returns **that one** (the constructor sees
    the object that the script will use: for T79, which will want weak references from the data to the item). Mandatory when the
    constructor has parameters (E0241, reused); a subclass without `init` takes the parameters of the constructor of the host
    with the names and the default values (`LiteralExpr` from the `NativeParameter`s). A class of the host without a constructor cannot
    be extended (E0230, with a new message). `this` before `super.init` was already forbidden (T34): an instance without data
    reaches the host only from a corrupted `.ikb` (corrupted binary error).
  - **Overridable methods (step 2)**: `NativeClass::overridable({...})` (`ClassBuilder::overridable()`); the
    redefinition of one by a subclass of the host is overridable too. The override is a new method
    of the table of the class (dispatch with `Method` when the static type is the class of the script); a call of the
    native function (static type the class of the host, method as a value, `VirtualMachine::call()`) on an `Instance`
    that overrides it goes to the override (`redirectToOverride()` in the slow branch of `Call`, after `expandBoundMethod()`:
    no cost for the closures and for the natives that are not overridable). `super.paint()` uses the twin `direct` of the native
    (never redirected). The host calls a method by name with `NativeContext::callMethod()` and `Vm::callMethod()` (types from the
    method of the host, with the type arguments of the instance). Errors: E0252 new (method of the host that is not overridable),
    E0232/E0234/E0233/E0235 extended to the members of the host. **Abstract properties: no** (decision of step 2): no case
    of the GUI asks for them so far; they will be added if U18/U21 find one.
  - **Format 4.21**: no new tag. The constant of the class lists the class of the host and its bases among the
    ancestors (qualified names, never prefixed like those of the classes of the program) and has `$host` as its first field; the
    reader checks the bases of the class of the host with the registry. The two new natives have names that are not members:
    `ui::Item::super.init` and `ui::Item::super.paint` (`NativeFunction::linkName`, `serializedName()`). Reference
    files regenerated (only `vmtests` and `programstests`).
  - **Contracts (step 4)**: the constraints `equatable`/`ordered`/`key`/`printable` of the class of the host are inherited (the
    VM calls the methods of the host for the instances of the script without their own: `callContract`, `equalValues`,
    `orderedValues`); **the operators are not** (limit noted: no class of the GUI has any). `#[derive(...)]` treats the
    part of the host as a field, compared with the methods of the class of the host (E0249 if it does not have the constraint).
  - **Libraries**: a `.ikl` exports a subclass (the field `$host` is not among its own fields; the importer declares
    the class of the host even if it does not import the module; the linker adds `$host` to the layout when the base is of the host).
    T53b: a changed base was already refused (comparison by name). The debugger shows the field `$host` with the part
    of the host as a value.
  - Embedding: `docs/embedding.md` (new section), `examples/embedding` (`Narrator : stage::Actor`, the application calls
    its `greet`); `grammar.md` (section "Classes that extend a class of the host"), `errors.md`, `bytecode-format.md`,
    `libraries.md`. Guide and tour do not change: the standard library has no extendable classes of the host.
  - Tests: `tests/core/vm/hostsubclasstests.cpp` (fields, methods and properties of the host, implicit `init` with defaults,
    overrides called by the scripts and by the host, subclasses of subclasses, extension of a subclass of the host, `is`
    and `match`, generic base, inherited and derived contracts, finalizers, errors, semantic model, compiled library,
    `.ikb` refused with another registry; GC stress and `.ikb` round trip), `EmbedTests.scriptsExtendTheClassesOfTheHost`.
  - For T79: the data of the host know the instance of the script only if the constructor keeps it (it is given to it by
    `makeInstance()`); today the host can keep it only with a `Value` (pin, immortal cycle): it is the case that T79 solves.
- 07/12/2026 (end of T79). **Done**, in one commit:
  - **Decision of the user (step 2)**: no `weak<T>` in the scripts for the 0.1, only the handles of the host. If it is needed
    (observers, caches) it is added after the 0.1 as a predefined name that is not reserved, like `error` (a declaration
    of the script covers it): the existing `.iki` files do not break, so it does not violate "the syntax stops here".
  - **API** (`common/hostreference.h`, new): `TracedValue` and `WeakValue` (copyable handles: a copy is another
    handle to the same value; `set(NativeContext&, Constant)`, `get()`, `reset()`, `empty()`), `Tracer` (`tracer(v)`;
    with a `WeakValue` it is a compile error), `HostReferences` (the registry of the handles of a VM: intrusive
    list of those that hold an object, owned by the `Heap`, `NativeContext::hostReferences()`).
    `NativeClass::trace(NativeTraceFunction)`: the marking of a `HostInstance` calls the visit functions of the
    class **and of the bases** (the data of a subclass derive from those of the base). Embedding: `Traced`/`Weak`
    (`detail::HeldValue<Handle>`: `set(vm, Value)`, `set(context, constant, type)`, `get(vm)` → `Value`; the values that
    are not objects are copied) and `ClassBuilder<T>::trace([](const T&, Tracer&) {...})`.
  - **Safety by construction**: after the marking, before the sweep, `HostReferences::clearUnmarked()` empties every
    handle (traced or weak) whose object is not marked. So a handle never points at a freed object: a
    `Traced` forgotten by the visit function, or held by data that outlived their instance (the host holds the
    `shared_ptr`), reads none instead of a dangling pointer. With the VM destroyed the handles stay empty
    (`detachAll()` in `~Heap`, before the objects).
  - **Finalizers (step 3)**: they run in the sweep, in any order also inside a cycle; they find empty the handles
    to the objects of the same collection. **No resurrection possible**: during a collection (`Heap::collecting()`)
    the VM refuses to execute and to allocate (`VirtualMachine::call()`/`interpret()`/`collectGarbage()`,
    `makeString`/`makeList`/`makeInstance` throw `std::logic_error`; the embedding gives a Usage error, `newInstance()`
    a none, `collectGarbage()` 0). Rules in `docs/embedding.md`, section "Values held by the host".
  - **For T47 (step 4)**: every write of a handle goes through `HostReference::assign()` (copies and assignments too),
    which calls `HostReferences::written()` (today empty): the write barrier will go there, the API does not change.
  - **Threads (step 5)**: `HostReferences` remembers the thread that started the last run or call from the host
    (`interpret()`, `call()` from the host); `assert` in Debug on `get()`, linking and unlinking.
  - No new format, opcode or error of the catalogue; guide and tour do not change (no syntax).
  - Tests: `tests/core/common/hostreferencetests.cpp` (handles without a VM: linking, copies, emptying, registry
    destroyed, visit functions of the bases), `tests/embed/hostreferencetests.cpp` (host ↔ closure cycles collected, also
    during the execution in stress mode; traced bases; subclasses of the script; untraced handle emptied; weak ones
    emptied; finalizers that find the cycle empty and cannot use the VM; data that outlive the VM; two VMs;
    wrong thread with `EXPECT_DEBUG_DEATH`); verified also with ASan.
- 07/12/2026 (T47): incremental GC and memory limit.
  - **Algorithm** (`vm/heap.h`, like Lua 5.1+): tri-colour marking (`GarbageMarkType::GRAY` new), phases
    Idle/Propagate/Sweep. A cycle starts when the bytes reach 200% of those alive after the previous one (`PAUSE`, initial
    threshold 1 MiB: before it was in objects, 8192); then a step every 16 KiB allocated (`STEP_SIZE`) with work equal to 400%
    of what was allocated (`STEP_MULTIPLIER`; tracing an object costs its bytes, sweeping one `SWEEP_COST` = 32). Atomic
    phase at the end of the marking: the roots again (the stack has no barriers), the objects turned back to gray, then
    `clearUnmarked()` of the handles of the host. Incremental sweep in place (`GarbageObjectsList::beginSweep()`/
    `sweepSome()`: it compacts the list; the objects born during the sweep are not visited). `Heap::collect()` (and
    `collectGarbage()`) finishes the cycle in progress and does a whole one; `finishSweep()` before iterating over the objects
    (`replaceCode()` of T53b).
  - **Barriers**: backwards (a black object that is written turns back to gray in `m_grayAgain`, traced again in the atomic phase),
    `Heap::barrier(object)` right after every write and before anything can allocate: `SetField`, closed and
    parked upvalues, closing of the upvalues (return and generators), the frame and the values of the generators (`yield`, `map`,
    `filter`, `take`), push/set/insert/pushFront of the containers, `mapSet()`, the field `$host` of T78c. The sort does not
    need it (it permutes the elements of the list). The traced handles of the host do a forward barrier: they colour
    gray the written value (`HostReferences::written()`, prepared by T79: the API does not change).
  - **Stress mode** (step 4): `Heap::Stress::Incremental` (`IKIZAMA_GC_STRESS=1`, `setGcStressMode(true)`: a small
    step after every instruction that allocates and, in Debug, `checkColors()` at the start of every step: no black one points at a
    white one) and `Full` (`IKIZAMA_GC_STRESS=full`: the whole collection of before). `tests/programs` runs in both
    (`_gcstress`, `_gcfull`). Verified by removing one barrier at a time: the program `gc/write_barriers.iki` (a
    test per function, so the cycles are short) and the test of the embedding find them all except two, the parking of
    an open upvalue and the closing of the parked upvalues of an abandoned generator (windows that require a rare
    order of tracing): they stay, correct by analysis.
  - **Memory** (step 3): `Heap::grew()` counts the growth of the containers (before, a `push` in a loop without new
    objects never got to the limit). Above the limit everything is collected and E0506 only if it stays above. **E0506 can now be
    caught** (as the task said; T42 had excluded it with E0504/E0507): the limit holds anyway, and the variables
    of the `try` block go away with the error. Updated errors.md, guide.md, grammar.md, bytecode-format.md,
    embedding.md (new section "Garbage collection").
  - **Measurements** (Release, `ikizama-dev run --gc-stats`, new; the "before" with a measurement patch not committed on
    `74bd157`): a heap of ~1 million live objects with garbage around, maximum pause 43 ms → 6.7 ms (total time
    0.67 → 0.73 s, peak 238 → 318 MB); `trees` 0.34 → 0.07 ms; `strings` 0.16 → 0.05 ms. Benchmarks of T38a: +2.5% of
    geometric mean, in the noise (`loop`, without GC, +2.9%). The limit that remains: a container is traced in a single
    step (the 6.7 ms are a list of 500,000 elements); tracing it in pieces would require barriers on the removals too.
    The generational mode (step 2, optional) is not justified by these measurements: not done.
  - Tests: `tests/core/vm/gctests.cpp` (phases, colours, barrier, objects born during the sweep, whole collection in the middle of a
    cycle, pace of the steps, limit, growth), `gc/write_barriers.iki`, `EmbedTests.theMemoryLimitCanBeCaught`,
    `HostReferenceTests.handlesWrittenWhileMarkingKeepTheirValues`. No new format, opcode or syntax.
- 07/12/2026 (T80): modules of the host in the tools. **Done**, in one commit.
  - **Decisions of the user**: the declarations are a **JSON** file (neither a `.ikl` without code nor an Ikizama file of
    signatures: no new syntax); the tools look for them with **`--natives <file or folder>`** (repeatable), then the
    variable **`IKIZAMA_NATIVES`**, then **`share/ikizama/natives`** of the installation (the first declaration of a module
    wins). Requested halfway through the task: the file of an embed project is generated **with a CMake function**, as transparent
    as possible: `ikizama_natives(<name> FUNCTION <f> [HEADER] [LIBRARIES|SOURCES] [MODULES] [OUTPUT] [TARGET]
    [INSTALL_DESTINATION])` (`cmake/IkizamaNatives.cmake`, installed with the package and included by `ikizamaConfig.cmake`)
    builds a small generator from the template `cmake/natives-main.cpp.in` which calls the function that the application
    already has to fill the registry (`f(registry)`, the returned value ignored) and writes the JSON during the build
    (target `<name>-natives` in `all`, property `IKIZAMA_NATIVES_FILE`): the code of the application does not change, it is enough
    that the function is in a library or in sources that can be listed. Verified also from an external project with
    `find_package(ikizama)` after `cmake --install`, and an installed `ikizamac` finds the installed declarations by
    itself.
  - **Format** (`common/nativedeclarations.h`, `writeNativeDeclarations()`/`readNativeDeclarations()`, version 1, spec
    in `docs/embedding.md`): modules (the bases in another module first), enums, classes (type parameters `'T:ordered`,
    base as a type, `implements`, constructor, properties, methods with `overridable`, statics with overloads, constants),
    functions (overloads, parameters and defaults, `convertsToText`), constants, attributes, documentation; types in the
    compact form of the signatures, rebuilt on the classes and enums of the registry (bases, constraints, generics) and on the type
    parameters of the class. Deterministic text, a line per member except the short ones. The declared natives fail with **E0516**
    (new, runtime). The `.ikb` compiled with the declarations is **identical byte by byte** to the one compiled
    by the application (test). `json.cpp`: a double is always written with `.0` (before, `1.0` was read back as an int).
  - **Documentation of the natives** (new): `NativeFunction::documentation`, `NativeClass::document(member, text)`,
    `NativeModule::document(name, text)`, `NativeEnum::documentation`, in the embedding `Library::document()` and
    `ClassBuilder::document()`; the semantic model gives it to hover, completion and signature (also the hover of the methods of the
    classes of the host, before only the type).
  - **Tools**: `driver::nativeDeclarationFiles()`/`readNatives()`; `--natives` in `ikizamac` (exit 66 if the file cannot
    be read), `ikizama-dev`, `ikizama-lsp` (an unreadable file goes into the log of the client, the server starts with the standard
    library), `ikizama-dap`. **DAP in a runner of the host**: `dap::Session::Options::natives` and `Options::run` (the runner
    receives the function that runs the program and calls it on the thread it chooses; the session waits for the end in
    `stopProgram()`). VS Code: settings `ikizama.natives` and `ikizama.debugAdapter.arguments`, attribute
    `debugAdapter` of `launch.json` (`["ikizama-gui", "--dap"]`).
  - **Example**: `examples/embedding` separates `stage.h/.cpp` (library `embedding-stage`) and uses `ikizama_natives(stage ...)`;
    `main.cpp` also accepts a `.ikb`; e2e `example_embedding_natives_compile/run` (ikizamac `--natives` then
    the application), `natives_missing`.
  - Tests: `tests/embed/nativedeclarationstests.cpp` (round trip of every kind of member in two modules, `.ikb` identical and
    run by the application, E0516, diagnostics with a declared module, invalid files), LSP session
    `natives.session` with `natives.natives.json` (the bench reads `<session>.natives.json` when it is there),
    `HostRunnerTests` of the DAP (natives of the host, program on the thread of the host, breakpoint). No new syntax, opcode or
    `.ikb` format.
  - **Limit**: the library `dap` is not installed with the package: the runners outside of this repository cannot
    use it yet (for `ikizama-gui`, in the repository, it is enough). To decide with T81/T59 whether to install it.
- **T65 — Type `bytes`** (08/12/2026):
  - **Decisions**: `bytes` **immutable** like `string` (`VariableType::Bytes`): `equatable`, `ordered`, `key`,
    `printable`, `+` concatenates; literals **`b"..."`** (also `b'...'`, `b"""..."""`) with ASCII characters and escape
    `\xNN` (plus `\n \r \t \\ \"`); a non-ASCII character or `\u{...}` is **E0009**, an invalid escape **E0010**
    (scanner). Printed as a literal (`b"GIF\x89"`). No keyword: `bytes` is a free name, a type and a pattern
    (`x is bytes`) when no symbol has that name, like `error`.
  - **Operations**: `b[i]` is an `int` 0–255 (E0509 out of bounds, assigning is E0202), `for (x in b)`, interpolation;
    the methods are the natives of the new module `bytes` through T58 (`length`, `slice`, `find`, `contains`, `startsWith`,
    `endsWith`, `repeat`, `toList`, `toText`, `toTextLossy`) plus `bytes::fromList`/`join`; `s.toBytes()` (UTF-8, it does not
    fail). `b.toText()` is **`string | error`** (code **E0517**, with the position of the first invalid byte),
    `toTextLossy()` replaces with U+FFFD the invalid maximal subparts (table 3-7 of Unicode). Positions and
    limits of the slices with E0509 like the lists.
  - **VM**: `IkiObjectType::Bytes` with a `RawString` (it reuses the buffer of the strings); the `Container` operations
    `Index`/`Length`/`KeyAt`/`Version`/`CheckVersion` on the bytes, no new opcode; hash and keys of the maps.
    `NativeContext::makeBytes()` and **`NativeContext::makeError(code, message)`** (new: an `error` value with the trace,
    for the natives that return `T | error`; the default throws `NativeError`).
  - **`.ikb` format 4.22**: constant with tag 8 (length and bytes); reference `.ikb`/`.ikl` files regenerated.
  - **Embedding**: `Bytes` (`std::vector<std::uint8_t>`), `Value::Kind::Bytes`, `asBytes()`, `TypeOf<Bytes>`; debugger
    and reload. VS Code: grammar of the literals.
  - Tests: `tests/programs/bytes/` (literals, methods, UTF-8, loops, generics, errors), `bytecode/bytes.iki` with all the
    256 bytes, `bytestests.cpp`, `ScannerBytesTests`, `SemanticModelTests.Bytes`, `EmbedTests.bytesAndTheHost`; guide
    (section "Bytes"), `grammar.md`, `stdlib.md`, `embedding.md`, tour.
  - **Left to T44b**: hex/base64, hashes, reading and writing of binary files (the test "binary files" of the task).
- **T69 — Permissions of the scripts** (08/12/2026):
  - **Decisions of the user**: `ikizama`/`ikizama-dev run` **grant nothing** without `--allow-*` (like Deno); the
    **console** (stdout, stderr, stdin) is **always allowed**. A VM of the embedding also starts without permissions
    (`Options::permissions`, default empty: consistent with the command line).
  - **`common/permissions.h`**: `PermissionKind` (`Read`, `Write`, `Env`, `Net`, `Run`), `Permission` (a kind and a
    UTF-8 target, empty = the whole kind; `option()` and `deniedMessage()`), `Permissions` (`allow()`, `allows()`,
    `allowsAll()`, `all()`, `options()`, `parseOption()`). The paths are made absolute (current folder), normalized
    and with the symbolic links resolved (`weakly_canonical`) both when they are granted and when they are checked; a
    folder grants everything that is below it (comparison by elements: `data` does not contain `database`); the reading does not
    grant the writing. Environment variables by name (on Windows ignoring the case: `platform::ENVIRONMENT_NAMES_IGNORE_CASE`),
    network by host (every port) or `host:port`, programs by name as written (T44c and T44i will be able to refine them). The
    case of the paths always counts: on a file system that ignores it, it is one more refusal, never one more access.
  - **Natives**: `NativeFunction::permission` (a whole kind, checked by the VM in `callNative()` before the call;
    `NativeModule::permission(name, kind)`, `Library::permission()`), `NativeContext::require(Permission)` for a
    target that depends on the arguments (it returns the `error` value to return), `NativeContext::permissions()`.
    A missing permission is the `error` value **E0518** with the option to pass in the message (`read access to "x" is not
    allowed: grant it with --allow-read=/abs/x`); if the native cannot return `error` it is a runtime error E0518
    (catchable). No partial access: a native checks all the targets before acting.
  - **VM and embedding**: `VirtualMachine::setPermissions()`, `Options::permissions`, `Vm::setPermissions()`/`permissions()`
    (also between two calls). The compiler and the `.ikb` format do not change.
  - **Tools**: `--allow-read[=...]`, `--allow-write`, `--allow-env`, `--allow-net`, `--allow-run`, `--allow-all` for
    `ikizama` and `ikizama-dev run` (`driver::parsePermissionOption()`, `driver::PERMISSION_OPTIONS_USAGE`; a wrong
    option is a command line error, 64); `ikizama-dap`: argument `permissions` of `launch` (the same options) and
    `Session::Options::permissions` for a runner of the host; VS Code: setting `ikizama.permissions` (Run File and
    debugger, paths relative to the folder of the file) and attribute `permissions` of the launch configurations.
  - **No native of the standard library uses the permissions yet**: `io` is only the console, the rest does not leave the VM. The
    first ones will be those of **T44b** (files, `os::env`, ...), which declares them with this mechanism and writes the permission
    of every function in `docs/stdlib.md`; its tests of `tests/programs` will need a way to grant
    permissions to a program (for example a line `// allow: --allow-read=...` in the test bench).
  - **Postponed**: the list of the permissions used by a program derived from the natives it calls (step 4, "to evaluate")
    goes with **T67** (`ikizama-dev query permissions`); the permission in the JSON declarations of the natives (T80) for
    the hover of the tools, when there are natives that have one.
  - Tests: `PermissionsTests`/`PermissionFolder` in `tests/core/common/permissionstests.cpp` (kinds, folders, `..`,
    symbolic links, relative paths, options, messages), `tests/embed/permissiontests.cpp` (native with a declared
    permission and with `require()`, error as a value and as a caught runtime error, no partial access, permissions
    changed between calls, `Library::permission`), e2e `e2e_permissions_*`, DAP session `lifecycle` (invalid and valid
    `permissions`). Documentation: `tools.md` (section "Permissions"), `embedding.md`, `stdlib.md`, `errors.md`
    (E0518), README of the extension.
- **T44b — System standard library** (08/12/2026):
  - **Decisions of the user** (08/12/2026): the console stays in `io`, the files go into a module **`fs`** (so
    an application gives the console without the disk); the command line options are a class of the host
    **`args::Parser`**; **`os::exit`** stops the execution and the host reads the code (no `std::exit` in the process
    of the host); the names **`path`**, **`encoding`**, **`hash`**.
  - **`io`** (console, no permission): `eprint`/`eprintln` on `NativeContext::err()`, `readLine() : string?` (end of
    line `\n` or `\r\n`) and `readAll() : string` from `NativeContext::in()` (non-UTF-8 bytes → U+FFFD). `addIo` moved into
    `io.cpp`; `stdlib.cpp` has the table of the modules (`addStandardLibrary` by name).
  - **`fs`**: `readFile`, `readBytes`, `readLines`, `writeFile`, `writeBytes`, `appendFile`, `openRead`/`openWrite`/
    `openAppend` → class of the host **`fs::File`** (property `path`; `readLine`, `readAll`, `readLines`,
    `readBytes(count : int? = none)`, `write`, `writeLine`, `writeBytes`, `flush`, `close`, `isOpen`; closed by the GC too:
    the `shared_ptr` of the data closes the stream), `exists`/`isFile`/`isDirectory` (`bool`: without permission runtime
    error E0518), `size`, `list` (sorted names), `createDirectory` (with the missing folders), `remove`, `removeAll`,
    `rename`, `copy`. Permissions of T69 with `require()` for every path before acting. New codes: **E0519** (exit),
    **E0520** (file closed or opened in the other direction: runtime error), **E0521** (does not exist) and **E0522** (the system
    refuses: access denied by the system, folder, non-empty folder, too large) as values; E0517 for the text that is not
    UTF-8. Reading in binary, `\r\n` removed only from the lines; text written as it is.
  - **`os`**: `args()` (from `NativeContext::arguments()`, `VirtualMachine::setArguments()`), `env(name) : string | none |
    error` (permission env by name; `platform::environmentVariableUtf8()`, on Windows with the wide API), `exit(code = 0)`
    (0–255: the native throws **`ProgramExit`**, the VM turns it into the error E0519 with
    `VirtualMachineException::exitCode()`, not catchable, the `finally`s do not run, the hooks of the debugger do not stop),
    `platform()` (`platform::PLATFORM_NAME`), `currentDirectory()` (permission to read the folder), `tempDirectory()`.
  - **`path`**: only text (`join` of two and on a list, `dirname` ("." without a folder), `basename`, `extension` (with the
    dot; `.profile` has none), `stem`, `withExtension`, `normalize`, `isAbsolute`, `elements`); `/` always, on Windows
    also `\`, `C:` and `//server/share` (`platform::WINDOWS_PATHS`); `join` does not normalize (like Python).
  - **`encoding`/`hash`** written by us: base64 (RFC 4648, `url: true` without padding; the padding in decoding is
    optional but if it is there it must be right, leftover bits 0), hex; `crc32` reuses that of the `.ikb`, `sha256` (FIPS
    180-4); on `bytes` and `string`. Invalid decoding: **E0524**.
  - **`args`**: `args::Parser(program, description = "")` with `flag`, `intOption`, `realOption`, `stringOption` (name,
    `short`, `help`), `positional(name, help, required = true)`, `rest`; `parse(list<string>) : args::Arguments | error`
    (**E0523**, message ready), `parseOrExit` (help on stdout and exit 0, error and usage on stderr and exit 2),
    `help()`, `usage()`; `args::Arguments`: `getFlag`, `getInt`/`getReal`/`getString` (optional: no defaults in the
    declarations, one uses `??`), `getList`, `has`, `helpRequested`. `--help`/`-h` before `--` wins over the errors of the
    line; wrong declarations and undeclared names are E0505. `parseInteger`/`parseNumber` shared with `strings`.
  - **Tools**: `ikizama prog.ikb a b` (everything after the file belongs to the program), `ikizama-dev run prog.iki -- a b` (without
    `--` a second word stays an error, with the suggestion); the code of `os::exit` is the exit code, without a
    message (`driver::RunSettings::arguments`). `ikizama-dap`: argument `args` of `launch`, `io::eprint` in the
    category `stderr`, `exited` with the code of `os::exit`; no stdin. VS Code: attribute `args` of the launch
    configurations.
  - **Embedding**: `Options::onErrorOutput`/`errorOutput`, `Options::input` (**no input by default**: a script does not
    block the application), `Options::arguments`, `Vm::setArguments()`, `Error::Kind::Exit` with `Error::exitCode`. The bare
    VM (`VirtualMachine`) uses `std::cerr`/`std::cin` by default, like `std::cout`.
  - **Example**: `examples/wordcount.iki` (lines, words, characters, most frequent words; files or stdin) with e2e
    `example_wordcount` (stdin), `wordcount_files` (non-ASCII names, missing file → exit 1), `wordcount_denied`,
    `wordcount_help`, `wordcount_unknown_option`/`wrong_value` (exit 2), `wordcount_vm` (`ikizama` with the arguments after
    the file), `program_arguments_without_separator`; `two_inputs` now uses `ikizamac` (for `ikizama` the second word is
    an argument of the program).
  - Tests: `tests/programs/stdlib/` `path`, `encoding` (RFC 4648 and FIPS vectors), `args`, `args_mistakes`, `os_exit`,
    `permissions_denied`; `tests/embed/systemlibrarytests.cpp` (files in a temporary folder with non-ASCII names, File,
    errors as values and at run time, permissions by path, closing by the GC, console with `Options::input`/`onErrorOutput`,
    arguments and environment, `Error::Kind::Exit`, sandbox without `fs`/`os` → E0214); DAP session `system`; LSP completion
    of `io::`. Documentation: `stdlib.md` (new sections, permissions per function), `errors.md` (E0519–E0524), `guide.md`
    (section 20, "Files, the console and the command line"), tour, `tools.md`, `embedding.md`, README.
  - **Postponed**: the permission in the JSON declarations of the natives (T80) stays for when the hover needs it (here the
    permissions are checked with `require()` on the target, not declared by kind); no modification date of the files
    (with T44g); `fs` does not have the reading of a folder recursively nor the symbolic links yet.
- 08/12/2026 (plan): request of the user, still for the AI assistants, everything in the 1.0: **T84** (diagnostics for
  the habits of other languages, with corrections of T66), **T85** (execution limits from the command line and
  `ikizamac --check`), **T86** (non-interactive debugger), **T87** (MCP server `ikizama-mcp`), **T88** (evaluation
  suite with the models, with a call to an external API outside of CTest and CI); in T77 the step `ikizama-build
  init` with an `AGENTS.md`. On the same day: **T82** (more functions in the existing modules of the standard library),
  **T83** (`uuid`), **T44g** moved from after the 1.0 into the 1.0.
- 09/12/2026 (T44d): `json`. **Done**, in one commit.
  - **Decisions of the user** (09/12/2026): a JSON value is a class of the host `json::Value` (not a recursive
    union: no changes to the type system, the syntax of the 0.1 stays still); `#[derive(json)]` generates the
    method `toJson() : json::Value` and the static function `C::fromJson(value : json::Value) : C | error`, the fields by name,
    **without running `init`**; a missing key is an error except for a field `T?` (`none`), the extra keys are
    ignored.
  - **Module** (`stdlib/src/json.cpp`): `parse` (error **E0525** with line, column in characters and reason), `stringify`
    (`indent` 0–16), `of<T>(value)` (conversion at run time: lists, tuples, maps with string or enum keys, enums by
    name, `json::Value`s shared, instances with their `toJson()`; the rest E0505), `null()`, `array()`, `object()`; the
    class `json::Value` (enum `json::Kind`: `Null`, `Bool`, `Int`, `Real`, `String`, `Array`, `Object`; the `as...` give
    optionals, `get`/`at` optionals for `?.`, `set`/`push`/`remove`, `keys`, `length`, `copy`, `equatable` and
    `printable`). The nodes are shared by reference (like the objects of JavaScript): `get` gives the inner node, `copy()`
    a tree of its own; a value put inside itself is E0505 (no cycles). A real is always written with a fraction or an
    exponent (`1.0`), so it comes back a real.
  - **Common parser** (`common/json.cpp`, used also by LSP/DAP) stricter: no leading zeros (`01`), a number
    beyond the `double`s (`1e999`) is an error instead of infinity; the position of a control character and of an invalid
    escape is that of the character.
  - **`#[derive(json)]`** (`compilerjson.cpp`): it is not a constraint (it does not go into `ClassConstraints` nor into the bits of the `.ikl`);
    `declareJson()` adds the two members (the method with `addMethod`, the static one like the written statics, in
    `m_staticMembers`), marked `FunDeclarationStmt::JsonMethod`; the bodies (`compileJsonMethod()`) are a call to the
    hidden natives `json::$encode(this, fields)` and `json::$decode(value, description, classes)` (generic, `'T`: the VM
    does not check their arguments in depth). The description is a JSON text written by the compiler (`describeJson()`:
    the reachable classes, the first the one read, and the enums with their `EnumDescriptor`s), the classes passed as values
    (`emitClassObjectOf`) in a list: the native reads the whole tree, also the recursive classes, without calling back the
    scripts. **No new opcode, `.ikb` format unchanged.** The `$...` names of a native module do not become symbols
    at the `import` (neither completion nor use from the scripts). Checks after `completeClasses()` (`checkJson()`): **E0249**
    (field of a type that JSON does not hold: functions, unions other than `T?`, maps with non-string keys, classes without
    `derive(json)`, classes of compiled libraries; class that is generic, abstract or extends a class of the host; module
    `json` absent from the registry), **E0248** (`toJson` or `fromJson` written by hand).
  - **`NativeContext`** (for `fromJson` and `asMap`): `makeMap(entries)`, `makeEnumValue(descriptor, value)` (the tag
    of the enum like `Enum Tag`), `makeObject(classObject, fields)` (an instance of a class of the program without `init`);
    implemented by the VM, the base versions throw E0508 (`makeEnumValue` gives the int).
  - **Reading** (E0526, with the path `$.items[1].count`): `real` accepts an int, `int` does not accept a real; enums by
    name; maximum depth 512 like the parser.
  - Tests: `tests/programs/json/` (`values`, `parse` with every error and its position, `derive`, `derive_errors`,
    `error_derive_fields`, `error_derive_written`, `error_of_function`, `error_cycle`), `JsonTests` of the common parser,
    `SystemLibraryTests.jsonNeedsNoPermissionAndCanBeLeftOut` (no permission; a registry without `json` gives E0214 and
    E0249). Example `examples/catalog.iki` (e2e `example_catalog`), a section of the tour, `guide.md` ("JSON" in
    section 20), `stdlib.md`, `errors.md` (E0525, E0526, E0248/E0249 extended), `grammar.md`, `embedding.md`.
  - **Postponed**: `#[derive(json)]` of generic classes, abstract ones (one must know which subclass to read), of enums with
    data and of tuples; fields with different names in the JSON (`#[json(name = "...")]`); the classes of a compiled library as
    fields (the `.ikl` does not say that they derive `json` nor gives the types of the private fields); `json::parse` of `bytes`. T72 (JSON
    schema from the types) can start from `describeJson()`.
- 09/12/2026 (T44f): `assert`, snapshots and tests of the scripts. **Done**, in one commit.
  - **Decisions of the user** (09/12/2026): `assert(condition)` / `assert(condition, message)` **predefined** like
    `range` and `error` (no `import`, it is not a keyword: a declaration with that name hides it), no
    `assert::equals`; the tests are only functions `#[test]` / `#[test("name")]` (no `test::case`/`test::run`): first
    the top level of the file, then every test; the runner is in the embedding API (`ikizama-gui test` will reuse it, U12);
    a snapshot is **a file per name**, `<stem of the file>.snapshots/<name>.txt` (e.g. `math.snapshots/`).
  - **`assert`** (`compilerassert.cpp`, `VariableExpr::isAssert()`): type `(bool, string = "") -> none`, arguments by
    name. The message (built only when it fails, with a `Concat`) quotes the text of the condition in the sources
    (`Compiler::setSources()`, compressed spaces) and, for a comparison not folded to a constant (`==`, `<`, ..., `===`) with the
    two operands printable and without an operator method, the two values (`left:`/`right:`, the strings in quotes, the
    enums by name): the operands go into two slots and are evaluated only once. The optional message is evaluated
    only at the failure. New `ErrorOperation::Assert` (6): **catchable** runtime error **E0527**; `.ikb` format
    **4.23**. `CodeWriter` moved into `src/codewriter.h` (shared with `compilercollections.cpp`).
  - **`#[test]`** (catalogue in `attributes.cpp`): only functions at the top level (not in blocks, functions, classes:
    **E0253**), without parameters, not generic, that give `none` or `error?` (E0253 with the label on the signature). They are not
    W0001 if never called. `Function::Layout::tests` (only in memory, like the rest of the layout): the tests of the main
    file in source order, with the shown name (the prefix `$k::` of the modules removed). **The tests of the imported
    modules are not run.**
  - **Snapshots** (`common/snapshots.h`: the interface `Snapshots`, `isValidSnapshotName()`, `lineDifference()` with LCS,
    two lines of context), `NativeContext::snapshots()` / `VirtualMachine::setSnapshots()`. Module `test`
    (`stdlib/src/test.cpp`): `test::snapshot<T: printable>(name, value)` (the text of `printableValue`; new or different
    → E0527 with the diff `-` saved / `+` now; outside of the runner or name repeated in the same test → **E0528**; invalid
    name E0505), `test::fail(message)`. The files of the snapshots are read and written by the host (`FileSnapshots` in
    `embed/src/tests.cpp`), not by the script: the permissions of T69 do not touch them. CRLF normalized, a final `\n`.
  - **Embedding**: `Program::tests()` (`TestCase`: name, function, 1-based position), `Program::sources()`,
    `Vm::runTests(program, TestOptions)` (folder of the snapshots, `updateSnapshots`, `filter`, callbacks
    `onStart`/`onResult`) → `TestReport` (outcomes `Passed`/`Failed`/`Error`: E0527 is a failure, the other errors and a
    returned `error` are errors; snapshots written; snapshots never used, only if no test was skipped).
  - **`ikizama-dev test <file|folder>`** (`apps/ikizama-dev/test.cpp`): in the folder the `.iki` files that contain `#[test]`;
    `--bless` (or `IKIZAMA_BLESS=1`), `--filter`, `--list`, `--format text|json`, the permissions of `run`; exit 0, 1
    (compile errors), 2 (failed tests). The output of the tests is captured and shown only for those that fail.
  - Tests: `tests/programs/testing/` (assert, uncaught assert, errors, hidden `assert`, `#[test]` and its
    errors, snapshots outside of the runner, module `test`), `SnapshotsTests`, `TestRunnerTests` (embed), e2e `test_*` (text,
    JSON, list, filter, errors, no test, wrong format) and `example_shop_tests` (`examples/shop/tests.iki` with a
    snapshot). Documentation: `guide.md` (new section 21 "Tests", the following ones renumbered), `grammar.md`,
    `stdlib.md`, `tools.md`, `embedding.md`, `errors.md` (E0253, E0527, E0528), the tour (section 20), the TextMate
    grammar and the words of the LSP server.
  - **Postponed**: the narrowing of the types after `assert(x is T)`; the removal of the unused snapshots (today only
    a notice); the tests of a `.ikb` (the list of the tests is not in the format); the tests of the imported modules; a frame
    `<host> (native)` in the traces of the tests called by the runner; parametrized tests and `#[test]` in the methods.
- 09/12/2026 (T52): code formatter. **Done**, in one commit.
  - **Decisions** (proposed and accepted by the user with "go on with T52"): **no configuration file**
    (`ikizama.toml` postponed to T77, the projects): width 120 and indentation 4 fixed, with `--width`/`--indent` on the
    command line and `initializationOptions.format.{width,indent}` in the language server; the command is **`ikizama-dev
    fmt [--check] <file|folder|->...`** (no executable `ikizama-fmt`).
  - **Structure** (`compiler/formatter.h`: `formatSource()`, `FormatOptions`, `FormatResult`, `FormatterError`):
    an algebra of documents Wadler/Prettier style (`src/formatdoc.h`: text, soft and forced line breaks, groups, indent,
    `LineSuffix` for the final comments, `Barrier`, `Flat`; width of the wide characters from ICU) and the printing
    (`src/formatter.cpp`) which walks the AST for the structure but **emits the original tokens** with a cursor: the text of the
    literals, of the strings (also `"""` over several lines) and of the numbers is never rewritten. The comments are the trivia of
    T50, grouped by line: on a line of their own they stay so (with at most one empty line before), at the end of a
    line they stay final (aligned when they are on consecutive lines), those before a closing stay inside the
    block.
  - **Style**: blocks always expanded (empty `{}`), `else`/`elif`/`catch`/`finally` on the line after the `}` (like the
    existing sources), `x : int`, `name: value` for the arguments by name and the entries of the maps; a final comma
    keeps a list, a call, a `match` or an enum open; a lambda with a block as an argument stays attached
    to the call; the chains of operators of the same precedence break after the operator; the chains of 3 or more
    calls break before every `.`; the attributes on a line of their own (except on the values of the enums); CRLF
    kept if the first line uses it, the BOM kept by the command.
  - **Guarantees** checked at every run: the output is read again by the scanner (same kinds and texts of the tokens, same
    comments) and, in Debug, by the parser (same AST printed by `AstPrinter`); otherwise `FormatterError` (exit 101 of
    `fmt`) and the file is not touched. A file with syntax errors is not touched (exit 1, diagnostics on stderr).
  - **Language server**: `textDocument/formatting` and `rangeFormatting` (the edits are the blocks of different lines,
    from an LCS on the lines; the selection takes the blocks that touch it).
  - **What is formatted**: the examples (`examples/`, checked by `e2e_format_examples`), the ```ikizama blocks of
    `guide.md` and `embedding.md` (`GuideTests.everyExampleIsFormatted`). **Not** formatted: `tests/programs` (198 files
    would change, 90 with positions `line:column` in the expectations and 110 with a reference `.stderr`; many test
    precisely the layout of the text), and the files of the LSP/DAP sessions (the sessions cite positions). On `tests/programs` however the test
    `FormatterTests.ProgramsAndExamples` checks idempotence and preservation of the tokens and of the AST of every file.
  - Tests: `FormatterTests` (before/after cases in `tests/format/`: comments in every position, constructs, layout,
    empty lines, CRLF; width, indentation, syntax errors, multi-line strings, aligned comments), LSP
    session `formatting`, e2e `fmt_*`. Documentation: `tools.md` (section "Formatting"), `guide.md` (section 22).
  - **Postponed**: settings of the formatter and formatting on save in VS Code (T54, through
    `initializationOptions.format`); a configuration file of the project (T77); the `.ikui` files (U19); the formatting of the
    test programs, if one day the expectations become relative to the marks instead of the positions.
- 09/12/2026 (T54): complete VS Code extension. **Done**, in one commit.
  - **Decisions of the user**: extensions **per platform with the tools included** (not the download at the first
    activation); in order not to carry five copies of the ~31 MB of ICU data (every Release executable has one, linked
    statically: 41 MB, 16 MB compressed), **a single executable**: `ikizama-dev` has the commands `compile`, `lsp`, `dap`
    (the same code of `ikizamac`, `ikizama-lsp`, `ikizama-dap`: their `main`s became functions,
    `ikizama::apps::runCompiler/runLanguageServer/runDebugAdapter` in `ikizamac.cpp`, `languageserver.cpp`,
    `debugadapter.cpp`, compiled in both executables). The separate executables stay in the installation. The
    linux-x64 `.vsix` weighs 17.7 MB.
  - **Formatter**: `ikizama.format.width`/`indent` → `initializationOptions.format` (the server restarts when
    they change); `configurationDefaults` of `[ikizama]`: `editor.formatOnSave` active, tabs of 4 spaces.
  - **Test panel**: the LSP request `ikizama/tests` (the `#[test]`s of the file and of its namespaces from the syntax
    tree: shown name, qualified function, range; listed also with errors elsewhere; session
    `tests/lsp/sessions/tests.session`); the extension asks for the tests of the open documents while one types and of the files of the
    workspace that contain `#[test`, runs them per file with `ikizama-dev test --format json` and the new **`--only
    <function>`** (repeatable, exact name; e2e `test_only`), reports outcomes, messages at the line of the assertion and output;
    profile "Run and Update Snapshots" (`--bless`).
  - **Tools**: order setting of the tool → `ikizama.toolsPath` → `bin/ikizama-dev` of the package (with
    `chmod` at the activation) → PATH. `install-local.sh` now creates and installs the package of the platform (tools
    installed with `--strip`). `ikizama.toolsPath` must be left empty to use the included tool.
  - **Packages**: `make-vsix.cmake` with `-DPLATFORM=<target> -DTOOL=... -DLIBRARIES=... -DLICENSES=...`
    (`TargetPlatform` in the manifest, `bin/` with the licenses of ICU and magic_enum; on Windows vcpkg links ICU as DLLs,
    copied next to the executable); CI job `vscode-packages` (win32-x64, linux-x64, linux-arm64, darwin-arm64,
    darwin-x64; artifacts). Corrected an old error: the `Id` of the manifest was the name of the last file seen
    (`ikizama.tmLanguage.json`) because the loop of the content types reused the variable `name`. No publication
    (Marketplace/Open VSX): only on request of the user, possibly in T59.
  - **Tests**: e2e `dev_*` (the commands in `ikizama-dev`), `test_only`; in VS Code formatting, Test panel (discovery,
    all, one at the cursor) and a third run with `ikizama-dev` copied into `bin/` and no settings (server,
    tests, debugger); the step of the CI runs the tests of the extension also on Windows and macOS (not verified locally:
    the commits stay local), with explicit `IKIZAMA_DAP`/`IKIZAMA_DEV` for the multi-configuration builds.
  - **Observed**: GCC 15 locally gives a `-Wstringop-overflow` (false positive of the LTO, `Debugger::frames` inlined
    into `Session::stackTrace`) at the link of `ikizama-dap` and now also of `ikizama-dev`; it was already there before T54 for
    `ikizama-dap`; the CI uses GCC 13.
  - **Postponed**: the images in the README; a "Debug" profile of the tests (the debug adapter cannot start a single test);
    the refinements of the debugger noted in T53 (`indexedVariables`, inline values); the tests without a language server.
- 09/12/2026 (T28b, done; found by T81): the enums of the compiled libraries, format 4.24 (section "Enums of a library"
  of `bytecode-format.md`, compatibility rules in `libraries.md`).
  - **Choices**: all the enums declared by the library go into the `.ikl` (also those not exported, like the classes: their
    values come out of the exported functions); an enum of a library is an `EnumInfo` without a `declaration` (the points
    that read it now check it: `checkTypeArguments()`, `resolveVariants()`); the name shown outside of the
    library is qualified (`geo::Color::Red`), inside it stays `Color::Red`, as for the classes.
  - **Compatibility**: the program records the shape (values with their ints, or variants with the fields and the types) only of the
    enums of which it really uses values or variants (`EnumInfo::used`, set by `enumDescriptor()`, by the `match` and by the reading
    of the fields); an enum that is not used can change. The signatures of the types in the shape are those of the file (`signature()`), so
    importer and library write them equal. At run time nothing changes: the VM recognizes the enums by id (`enumTag()`).
  - **Not done**: the attributes of the native modules on the enums of the libraries (the classes have them since T78a) are not in the
    `.ikl`; nobody uses them yet.
- 09/12/2026 (T81, done): release of the **0.1**.
  - **Verification** (Linux only, by decision of the user: the CI and the Windows and macOS builds are postponed to the 1.0, T59):
    GCC Debug 152/152, Clang ASan/UBSan 136/136, the bytecode fuzzer for 10 minutes (1.6 million runs) without
    errors, that of the compiler for 10 minutes twice (a defect found, below), the fuzz of the semantic model (CTest). The bytecode fuzzer fell right away on a seed: a `.ikb` that imports a library
    (`examples/library/main.iki`, compilable only locally because of a `geometry.ikl` left in the folder, ignored by
    git) gave a `LinkError` not caught by the fuzzer: now it catches it (a mutated `.ikb` with imports would have got
    there anyway). The known internal error of the enums in the libraries is solved by T28b.
  - **Known defect, open** (decision of the user: the 0.1 comes out with this noted): the compiler fuzzer, in the
    mode of the semantic model (first byte 1), found an internal error in `Compiler::emitMethod()` ("the function
    of a method is not declared") on a very damaged text: a subclass (`class Quiet : Loud`) with an `override` that
    calls `super.say(...)` while the base class is truncated by other text. Only in the tolerant compilation of the
    language server (the diagnostics do not depend on the model); almost certainly pre-existing (T28b does not touch the methods),
    not reproduced yet in a small case. Input in `out/build/linux-clang-fuzz/ikizama/tests/fuzz/artifacts/` (not
    in git). To reduce, correct and add as a case of the fuzz of the semantic model before the 1.0.
  - **Version**: a single place, `project(VERSION 0.1.0)` in `ikizama/CMakeLists.txt`; `version.h` is generated from
    `src/core/common/version.h.in` in the build folder (`IKIZAMA_GENERATED_INCLUDE`, installed with the other headers),
    the version of the CMake package comes from there, the VS Code extension (`package.json`, `package-lock.json`) is
    checked by the CTest `editors_vscode`. `ikizama/CHANGELOG.md` started; local tag `v0.1.0`.
  - **Syntax still**: no remaining task changes the grammar of the `.iki` files. To keep an eye on T84, which checks again the
    reserved words of T55: adding one is a change of the syntax, to decide with the user.
  - **GUI-PLAN.md**: every U task has its T dependencies done, except U01 (T81, now done) and U34 (T59); note added there.
  - **Documentation**: `README` with the status (0.1, not stable), the tools and the extension of today; `embedding.md`:
    the line "Not yet" on the lists and maps of the host corrected (the natives of `native.h` have them, not yet the embedding
    API). Corrected the typo `[[x]` of T52 in the table.
- 12/12/2026 (plan, decision of the user after U10 of the GUI): added **T89** (hexadecimal, binary, octal integer
  literals and separators `_`) and **T90** (an integer literal counts as a `real` where a `real` is expected), in phase A of the
  schedule of the 1.0 (points 6b and 6c). Reason: the scripts of the GUI write `ui::color("#3366ff")` instead of
  `ui::rgb(0x3366ff)` and `width: 100.0` instead of `width: 100`. In T89 to confirm at the execution the leading zeros
  (`0755`) as an error; in T90 the operands of an operator with a `real` (`r * 2`) and the precision beyond 2^53.
- 24/12/2026 (T89, done): integer literals in base 16, 2 and 8 and separators `_` (`docs/grammar.md`, "Numbers").
  - **Decisions of the user**: the leading zeros (`0755`) are an error (E0014, the help proposes `755` and `0o755`), except
    `0` and the `real`s (`00.5` stays valid); a literal beyond the maximum of `int` is E0003 in every base
    (`0xffffffffffffffff` is not -1: the help writes the int with those 64 bits, `-0x1`).
  - **New errors**: E0011 (digit outside of the base), E0012 (prefix without digits), E0013 (`_` out of place), E0014. A
    wrong literal is a single error: after the prefix the scanner takes all the letters and the digits. The help that
    depends on the written text is in `Scanner::ErrorInfo::help()`. E0003 now underlines the whole literal, not the last digit.
  - **Token**: the value stays the lexeme, the written text is in `Token::written()` when it is different (messages of the parser and
    of the patterns); T90 can use it. Hover: `int = 65535` on `0xff_ff` (`SemanticModel::literalValueAt()`), only in the
    expressions, not in the values of the enums nor in the patterns.
  - **Elements of the tuples**: after a `.` only decimal digits, without `_` nor prefixes.
  - **Accepted edge case**: `0or x` (without a space) before was `0 or x`, now it is the start of an octal (E0011).
  - **Library**: the printing in a base is there (`{n:x}`, `{n:b}`), the reading in a base is not: it is already among the candidates of T82
    (`parseInt` with a base). The printing in octal is missing too: to evaluate in T82.
  - **Observed**: `tests/lsp/generate_sessions.py` is not aligned with the sessions `components_completion` and
    `components_designer`, modified by hand: regenerating them loses lines. To realign.
- 24/12/2026 (T90, done): integer literals where a `real` is expected (`docs/grammar.md`, "Int literals as reals").
  - **Decisions of the user**: the operands "like Rust", that is `r * 2` stays an error, with the help `2.0`; an expression of
    only literals (`1 + 2`) is not converted; a literal without an exact `real` (beyond 2^53) is a new error, E0351.
  - **Where**: the rule is in `ExpressionAnalyzer::visit(LiteralExpr)`, on the expected type (`m_expected`) that the analysis already passes
    everywhere; `-` and the parentheses let it through only to a literal (`intLiteral()`). So it also holds where the
    expected type comes from what is before: `[0.5, 1]` is valid, `[1, 0.5]` is not; `x ?? 0` with `x : real?`.
  - **Overloads**: first the exact signatures, then the literals as `real` if a single overload takes them (`expectLiteral()`),
    also for the methods of the operators called by name; an ambiguity stays E0307.
  - **Patterns of `match`**: `1` on a `real` stays E0342 (the help `1.0` was already there).
  - **Hot reload**: the fast path wrote the value of the token; now it writes it according to the type of the property, and
    going from `100` to `100.5` no longer recompiles right away.
  - **Tests of the GUI**: they always use lavapipe where it is installed (`gui/cmake/TestDriver.cmake`, request of the user): the three
    image tests that failed with the local GPU no longer depend on the machine.
  - **Postponed**: only `counter`, `guide.md`, `module.md` and `ikui.md` went to `width: 100`; the rest of the examples, the
    controls of `gui/lib` and the visual editor (`numberText()` writes `100.0`) stay valid as they are.
- 24/12/2026 (T77, done): projects and `ikizama-build` (`ikizama/docs/projects.md`, library `src/project`).
  - **Decisions of the user**: the file is called `project.iki`, the tool `ikizama-build` (also `ikizama-dev project`, for
    the VS Code extension), the output folder `build/`.
  - **Module `build`**: `library`, `executable`, `test`, `project`, `files(pattern, exclude)`. A target is an immutable value
    made with libraries that already exist: **a cycle cannot be written**, so the test case of the cycle is the other
    possible one, a library that imports in its sources a library of the project that it does not list (E0223, with the help).
  - **New errors**: E0800 (invalid declaration), E0801 (two targets with the same name), E0802 (project declared
    twice), E0803 (no project).
  - **Permissions**: only from the command line of `run` and `test`; the project file cannot grant them (a downloaded
    project would authorize itself).
  - **Incremental**: SHA-256 fingerprints of the content in `build/ikizama-build.json`; the interface of a library is its
    `.ikl` without code, slots and documentation (`interfaceFingerprint()`). A change of the interface also recompiles
    whoever uses the library through another one: the compiler also reads the transitive libraries. The warnings of an
    up-to-date target are shown again.
  - **`clean`** removes only the recorded outputs: `build/` can also be the CMake folder of a mixed project.
  - **Threads**: `platform::Thread`, with 8 MB of stack (macOS gives 512 KB to the secondary threads).
  - **`init`**: `AGENTS.md` does not name the reference of T68 nor the server of T87 yet: to add in those tasks.
  - **Known limits**: a runtime error inside a library of the project does not show the code (as for every compiled
    library), even if the source is there: to evaluate in T77c with the debugger; two `ikizama-build`s together on the same
    project do not coordinate; `run` of a program of the GUI stops at the first function of `ui` (E0516), it is run with
    `ikizama-gui --lib-path build/lib build/bin/<name>.ikb`.
- 24/12/2026 (T77b, done): dependencies between projects, `project.lock`, packages (`ikizama/docs/projects.md`, "Dependencies" and
  "Packages").
  - **Decisions of the user**: the installed command `git` (no new library); an executable is **a single file** (the VM
    with the program and the libraries at its end) inside an archive; `.zip` on Windows, `.tar.gz` elsewhere, written by us; the
    permissions are fixed by whoever creates the package (`package --allow-read=data`), never by the project file.
  - **Use**: `build::path("../geometry").library("geometry")`, `build::git(url, version: ">=1.2, <2")` (or `tag`, `branch`,
    `commit`). The libraries of the other projects are targets of whoever compiles, written in their `build/`.
  - **One version per repository**: if a request does not accept the version already chosen, the highest that suits
    all is taken and the evaluation starts again. The requests collected before stay: in rare cases a discarded version can leave
    a request too many and so an avoidable conflict (E0805).
  - **Ranges**: every condition wants an operator; `"1.2"` alone is an error, because elsewhere it means different things.
  - **Lock**: only the git repositories (a project of the same machine changes continuously); commit and fingerprint of the files. The
    content of the cache is checked again at every read.
  - **Security of git**: URLs only of known schemes (never `ext::`, options or passwords), hooks, symbolic links and LFS disabled,
    variables `GIT_DIR` and the like removed (a build launched by a hook does not touch the repository of the user).
  - **New errors**: E0804, E0805, E0806. `build::project` also has `files` (additional files in the packages).
  - **Single executable**: on Windows the ICU DLLs are next to the executable in the archive (the VM uses them as DLLs): there
    it is not a single file. The programs with modules of the host (`import ui;`) cannot be packaged: for the GUI the same
    work is needed with `ikizama-gui` as the VM.
  - **To verify in CI** (not run here: only Linux): `platform::runProcess()` on Windows; the start on macOS of an
    executable with data after the ad hoc signature (the test `e2e_project_package` tries it). There is no trial on a really
    clean machine: the test extracts the package into another folder of the same machine.
  - **Postponed**: a project in a subfolder of a repository; `--locked` and `--offline`; dynamic Huffman in the archives
    (the VM in Debug, 88 MB, becomes 37 MB).
- 24/12/2026 (T77c, done): the projects in the language server, in the debugger and in VS Code (`ikizama/docs/projects.md`, "In the
  editor").
  - **Language server**: the libraries of the project are compiled in memory from the sources (`SourceLibraries` in
    `src/project`); with an error in a library, whoever uses it goes on with the last valid version. All the files of a
    library are compiled together, so the document may not be file 0 of the compilation (`Analysis::file`). The
    project file is evaluated as it is in the editor and **never downloads anything** (`LoadOptions::offline`, E0806).
  - **Found on the way**: in the semantic model of a library the members of its own classes appeared to be of
    another library, without a declaration (wrong definition and hover): corrected in `semanticrecorder.cpp`.
  - **Debugger**: `target` builds only the libraries of the target; the program is compiled by the session from the sources, so
    `build/bin/<name>.ikb` is not updated. It also holds for `ikizama-gui --dap`.
  - **Runtime error in a library without code** (limit of T77): it stays so. The debugger already stops at the right
    line of the source; reading the file again from the disk only for the message could show code changed after the build.
  - **VS Code**: `projects.js`. F5 on a file of the project that is not a program of its own launches the executable of the status
    bar; an application of the GUI does not have a `run` task (`ikizama-build` does not know `ui`): **Run File** builds it, then
    runs it with `ikizama-gui`.
  - **Known limits**: `applyChanges` recompiles the program, not the libraries of the project (a new launch is needed); the
    evaluation in the frames of the libraries is missing as before; without a language server the extension does not know the projects.
- 25/12/2026 (T70, done): runnable examples in the documentation comments (`ikizama/docs/grammar.md`, "Examples in the
  documentation"; `docs/tools.md`, "`ikizama-dev test`").
  - **Form** (it was "to decide"): a block between two lines of three backticks, without a language or `ikizama`; `no-run`
    only compiles it, another language (`text`) is not an example. `expression; // => value` compares with `==` (the value is
    an expression, checked in the types: no printing of the containers, which T44h decides); `// prints: text` is a line of output.
  - **An example is a program of its own** next to the documented file, imported alone: it sees only the exported names,
    qualified (`geometry::area`). The other libraries are imported in the example.
  - **Positions**: the program has the same lines and columns as the file, so every error points at the comment.
  - **Modules**: a file given alone also runs the examples of the modules it imports; in a folder every file its own. The
    `#[test]`s of the modules instead stay with their file, as before.
  - **Hover and completion**: the blocks declare the language, so VS Code colours them. `query outline` will be done by T67.
  - **Known limits**: no examples in the `.ikui` files nor in `ikizama-gui test`; `ikizama-build test` runs those of the test files, not
    those of their modules nor of the sources of the libraries of the project; an expected error cannot be written (a `try`
    in the example is needed); the Test panel of VS Code does not list the examples. `docs/stdlib.md` stays as it is: the native functions have no
    comments in the Ikizama source (to be discussed again with T68).
- 25/12/2026 (T44h, done): the module `debug` and the printing of the containers (`ikizama/docs/stdlib.md`, "`debug`";
  `docs/grammar.md`, "Containers").
  - **Decision of the user**: lists, maps, sets and deques of printable values are `printable` (`println`, `$"{xs}"`, `join`,
    `test::snapshot`, the messages of `assert`), with the same text as `debug::inspect`: the strings inside a value are
    literals. **A text already printed changes**: `(1, "a")` instead of `(1, a)`, also in the enums with data and in the `toString` of
    `#[derive(printable)]`. A heap is not printable: its order is not that of its elements.
  - **A single piece of code** for all the texts, `VirtualMachine::inspect()`: a value inside itself, or beyond 500 levels, is
    `...` (before, printing a `#[derive(printable)]` instance with a cycle sent the VM into a segfault); the objects being
    written are roots of the GC, because a `toString` can remove them from their container. The text respects the memory limit (E0506) and the 2^28
    bytes (E0505): lists that share the elements have an exponential text.
  - `debug::trace()` is the text of the field `trace` of an error. `time::measure(f)` accepts a function with any
    result; a stopwatch is not needed, there is `time::clock()`. For T71: `measure` reads the same clock as `clock`.
  - **API of the natives**: `NativeContext::inspect()`, `stackTrace()` and `callFunction()` (a native that calls a function
    of the script; in the stack trace one sees `<host>`, not the name of the native).
  - **Known limits**: the text is always on one line; the containers do not have the method `toString()` (one writes `$"{xs}"`),
    like the tuples; `inspect` of a component of the GUI shows its properties as `<ui::Property>`, without the value.
- 25/12/2026 (plan): added **T91** (request of the user), the test campaign for the 1.0, after T88 and before T59.
  While writing it three valid programs were found that send the VM into a segfault in `==`.
- 25/12/2026 (correction, request of the user): the native recursion gives E0502 instead of a segfault. The cause was wider than `==`:
  also `compare`, `hash`, derived `toJson()`, recursive `equals`, `sort` and `time::measure` that call back the function that calls them.
  - **The limit is the remaining stack**, not a counter: `platform::stackNearlyExhausted()` reads the limits of the stack of the
    thread (128 KB of reserve, 256 with ASan). A level costs in Debug from 230 bytes (hash of an enum) to 5 KB (`toJson()`): a
    counter safe with 1 MB would have stopped around 100 levels programs that work with 8 MB. The depth
    reached therefore depends on the platform: to say in the documentation of T71.
  - Whoever writes code of the VM that calls itself according to the data calls `checkNativeStack()`.
  - The stack traces write only once a group of frames that repeats (up to 8), no longer only one frame.
  - To verify in CI: Windows and macOS (only Linux tried here, also with the stack reduced to 1 MB).
- 25/12/2026 (plan): added **T92** (request of the user), the structure of the code and the length of the files, after T91 and
  before T59.
- 25/12/2026 (documentation, request of the user): section "Credits" in the `README.md`, with a reference from those of
  `ikizama/` and `gui/`: *Crafting Interpreters* as the starting point and the languages from which ideas come. It is not in
  `NOTICE`, which whoever redistributes must keep. A task that takes an idea from another language adds it there.
- 25/12/2026 (T44g, done): dates, times, durations and time zones in the module `time` (`ikizama/docs/stdlib.md`, "Dates, times and
  durations"; `src/core/stdlib/src/time.cpp`).
  - **Decisions of the user**: three classes, `time::Date` (a day without a time nor a zone), `time::DateTime` (an instant with its
    zone) and `time::Duration`; `time::now()` stays an `int`, the current time as a date is `time::DateTime::now()`.
  - **Choices made here**, to review before the 1.0 if they are not liked: the default zone is `"local"` everywhere; the text of a
    `DateTime` is ISO 8601 with the offset from UTC, without the name of the zone; two `DateTime`s are equal if the instant is; an hour
    skipped by the change of the clocks goes forward (02:30 → 03:30), a repeated one is the first; years from 1 to 9999; precision to the
    millisecond; the patterns are those of ICU.
  - `t - duration` and `end - start` have different results and a class of the host has a single method per name: the first is
    `subtractRight` of `Duration`.
  - **For T71**: the time is read only in `currentTimestamp()`, the zone of the computer only in `localZone()`; `clock` and `measure`
    read the monotonic clock.
  - **For T82**: missing are the parts of a duration (hours and minutes separately), the weeks (`plusWeeks`, the ISO number), a time
    without a day, the modification date of the files; `#[derive(json)]` does not accept the fields of these types yet.
  - The example `kakeibo` uses `time::Date::today()`: before, "today" was in UTC, so the wrong day near midnight.
- 25/12/2026 (T83, done): the module `uuid` (`ikizama/docs/stdlib.md`, "`uuid`"; `src/core/stdlib/src/uuid.cpp`, the bits in
  `common/uuid.h`).
  - **Decisions of the user**: `uuid::Uuid` is a class of the host and not a predefined type; all the versions are generated, also
    v1, v3 and v6; `parse` accepts the canonical form, without hyphens, `{...}` and `urn:uuid:...`. The measurements (Release, 300,000 values,
    with other tests running, `time::Duration` and `bytes` as models): search in a map about 2 µs against 0.8 µs, `==` about
    1 µs against 0.3 µs.
  - **Different from the plan**: a constant of a native module can only be a simple value, so `NIL` and `MAX` are the functions
    `uuid::Uuid::nil()` and `max()`, and the namespaces of the RFC the enum `uuid::Namespace` (`v5` accepts that or any `Uuid`);
    `version`, `variant` and `timestamp` are properties, as in `time::Date`; `timestamp` is there also for v1 and v6.
  - `version` is `int?`: `none` when the variant is not that of the RFC (also for `nil()` and `max()`).
  - The v7 ones always grow in the process, also between several VMs: in the same millisecond the random bits increase by a random step; a
    clock gone back up to 10 seconds does not change the order, beyond that one starts again from the new time. The node of v1 and v6 is
    random, never the address of the network card.
  - **For T71**: the time comes from `systemTime()` of `support.h` (`time` uses it too), the random numbers only from `systemRandom()` of
    `uuid.cpp`; the state of v1, v6 and v7 (`timeUuids()`) belongs to the process: the deterministic mode wants its own.
  - **For T82**: SHA-1 and MD5 are in `common` (`sha1.h`, `md5.h`), ready for `hash`; they are not exposed to the scripts yet.
    `#[derive(json)]` does not accept `uuid::Uuid` fields, as for the dates.
  - To verify in CI: `BCryptGenRandom` (Windows, links `bcrypt`) and `arc4random_buf` (macOS).
- 25/12/2026 (T71, done): the deterministic mode (`ikizama/docs/tools.md`, "Deterministic runs"; `common/determinism.h`):
  `--deterministic`, `--now`, `--seed` in `ikizama`, `ikizama-dev run`/`test` and `ikizama-build run`/`test`,
  `Options::deterministic` in the embedding, `deterministic`/`now`/`seed` in the `launch` of the debugger.
  - **How**: `NativeContext::determinism()` gives the state of the run (`nullptr` in a normal one); the natives that ask
    the system for something go through there. The time advances by a microsecond at every step (those of the step limit: turns of a loop and
    calls), so a loop that waits for a time ends; `clock()` starts from 0. The zone `"local"` is UTC.
  - **Choices made here**, to review before the 1.0 if they are not liked: `--now` and `--seed` without `--deterministic` are an error
    of the command line; the default instant is `2026-01-01T00:00:00Z`; `os::env` gives `none` for a variable not named
    one by one in `--allow-env=NAME`, also with `--allow-env` or `--allow-all`.
  - Every test starts from the state left by the top-level code of its file: `--only` gives the same result as the whole file.
    An evaluation in the debugger does not move the time nor the random numbers of the program.
  - **Census**: already deterministic are the order of maps and sets (of insertion), `fs::list` (by name) and the moment of the GC (the
    allocated bytes are counted). There remain, written in the documentation: the last digit of `math`, the value of a derived
    `hash()` (`std::hash`, it changes with the C++ library), the data of ICU, the depth of E0502, the names of the machine
    (`os::platform`, `currentDirectory`, `tempDirectory`).
  - **Recording the inputs** (step 3): not done. Stdin and files are already preserved with a redirection and a copy of the folder;
    a recording would make sense with the network (T44c) and the processes (T44i), which cannot be copied.
  - **For T82, T44c, T44i**: a new function that asks the system for something looks first at `context.determinism()`. **For T85**: the steps
    of the limit and those of the time are counted in the same point (`countLimitedStep()`). The GUI already has its headless virtual
    time; `ikizama-gui` does not have these options.
- 25/12/2026 (T44, done): the module `regex` (`ikizama/docs/stdlib.md`, "`regex`"; `src/core/stdlib/src/regex.cpp`, the engine in
  `common/regex.h`, on top of ICU).
  - **Decisions of the user**: a module with the classes `regex::Regex` and `regex::Match`, without short functions that take the
    pattern; `regex::Regex(...)` stops with an error (E0505) if the pattern is wrong, `Regex::parse` gives `Regex | error` (E0531);
    the compiler checks the patterns whose text it knows (E0352) and points at the place of the error.
  - **Choices made here**, to review before the 1.0 if they are not liked: the options are parameters by name (`ignoreCase`,
    `multiline`, `dotAll`); in the replacing text a `$` alone or a group that does not exist is an error (`$$` for a `$`);
    `split` does not put the groups among the parts; an unknown escape sequence in the pattern is an error; positions in characters.
  - **How**: `NativeParameter::regex` marks the parameter (also in the JSON declarations of the modules of the host).
    `NativeContext::countSteps()` is new: a native that works for long counts its steps, so the step limit and
    `interrupt()` also stop an exponential pattern. Without limits `(a+)+b` on an unfavourable text does not end, like in Python
    and JavaScript. The memory of a search is limited to 64 MB (E0532).
  - **Measurements** (Release): about 1.5 µs for a search in a line of 60 characters; `findAll`, `replace` and `split` on 6 MB in
    0.14–0.19 s.
  - **Containers in the signatures** (step 2): reviewed the signatures that take or give lists, nothing changes; a set is
    passed with `toList()`.
  - **For T82**: `replaceFirst` and `split` with a limit must be thought together for `strings` and `regex` (a parameter with a default
    value is a compatible addition). **For T85**: `--max-steps` and `--timeout` also stop the searches.
    **For T91**: `regex::Regex::parse` and the search among the fuzz targets.
- 25/12/2026 (T82, in progress: group 1 of 5, the containers; `ikizama/docs/stdlib.md`, "Containers"): the list of the functions is
  approved by the user ([T82-LIST.md](T82-LIST.md)).
  - **How**: the methods with a function are loops of the compiler (`compilercollections.cpp`), as in T44e; the others are
    new operations of `Container` (43–67) and of `Generator` (`Drop`, `TakeWhile`): `.ikb` 4.28.
  - **Choices made here**: `insertionIndex` gives the position after the equal elements; `distinct`, `toSet`, `groupBy` and
    `distinctBy` want `key` elements (or keys); `flatten` and `toMap` exist only for the lists of lists and of pairs (E0324 for
    the others); `removeIf` first collects the positions, so an error in the function leaves the container as it was;
    `sumBy` in a generic function with `T : numeric` is E0324, like `sum`.
  - **Known limit**: in a list of `T?`, `first()`, `last()` and `getOrNone()` do not tell a contained `none` from the absence.
- 25/12/2026 (T82, in progress: group 2 of 5, `strings`, `int`, `math`, `math::Random`; `ikizama/docs/stdlib.md`):
  - **Parameters with a default, not overloads** (`parseInt`, `split`, `replace`, `substring`), like `toUpper`: used as a value the
    function also has that parameter, so `map(strings::parseInt)` no longer compiles and one writes `(t) => t.toInt()`. `math::log`
    has instead a second overload with the base.
  - **Choices made here**: `toIntOrNone` gives `none` also out of range, but a wrong base stays E0505; `lines()` follows
    `fs::readLines`; `truncate` and `reversed` do not break a grapheme (`graphemesOf()` in `support.h`, shared with `utf8`);
    `capitalize` changes only the first character; `roundTo` decides on the exact decimal digits of the number, so it is equal on every
    platform; `isClose` uses a relative tolerance above 1 and an absolute one below.
  - **`Random`**: the generic methods of a class of the host that is not generic work without changes to the compiler. `nextGaussian`
    discards the second value of the polar method (the state is only that of the generator) and uses `log`: the last digit can change
    between the platforms. The sequences of a seed are fixed by `more_random.iki`: they must not be changed.
  - The format specification `o` (octal) also holds for `strings::format`.
- 27/12/2026 (T82, in progress: group 3 of 5, `bytes`, `utf8`, `encoding`, `hash`; `ikizama/docs/stdlib.md`):
  - **Choices made here**: `bytes.split` and `bytes.replace` also have `limit` and `count`, like the strings (D3); `bytes::fromInt`
    accepts a number with or without a sign (from -128 to 255 in a byte); `fromReal` writes a single NaN, equal on every platform;
    `urlDecode` gives E0524 also when the bytes are not UTF-8.
  - **`removeMarks`** removes the marks with combining class from 200 up (the accents): the marks that make another
    letter stay (`が`, the Indian and Thai vowels). **`displayWidth`** counts a grapheme once, with the width of its widest
    part; the terminals do not agree on all the emoji.
  - **`bytes::random`** first asks `context.determinism()` (T71), tried in `tests/e2e/deterministic.iki`. SHA-512 is in
    `common/sha512.h`; the values are compared with those of Python.
- 27/12/2026 (T82, in progress: group 4 of 5, `io`, `fs`, `os`, `path`; `ikizama/docs/stdlib.md`):
  - **Native generators** (D4): `GeneratorObject::Kind::Native`, made by `NativeContext::makeGenerator()` with a C++ function that
    gives the next value; no new opcode, the `.ikb` format does not change. A `break` closes the generator, not the file.
  - **Links**: `walk`, `glob` and `copyAll` do not enter the folders behind a link and `copyAll` replaces a link in the
    destination instead of writing through it: otherwise one would leave the allowed folders (`linksDoNotLeadOutside`).
  - **Patterns** (`PathPattern`, `pathpattern.cpp`): compared one element at a time, so `glob` enters only where something can
    match. The names that begin with a dot match like the others, upper and lower case count everywhere.
  - **Choices made here**: `copyAll` counts files and folders, like `removeAll`; `isTerminal()` looks at whether the output is that of the
    process, so an application that leaves stdout to the program can have `true`; the temporary files are readable only
    by the user. `move` between different disks is tried by hand on Linux (`/tmp` and `/dev/shm`): the tests do not have two disks.
- 27/12/2026 (T82, closed: group 5 of 5, `time`, `args`, `regex` and the dates in JSON; `ikizama/docs/stdlib.md`):
  - **`time::sleep`** waits a hundredth of a second at a time and at every turn calls `countSteps(1)`: `interrupt()` and the
    step limit stop it. In a deterministic run it only moves the time (`Determinism::wait()`, at most 100000 days in all). A
    null or negative duration does not wait.
  - **Dates in JSON** (D7): a class of the library that JSON holds as text has the hidden static function `$fromJson(text)`;
    the compiler passes it to `json::$decode` after the classes, so `json` knows neither `time` nor `uuid`. The text of a `DateTime`
    must say its zone (otherwise the same file would give different instants on different computers) and the name of the zone does not stay.
  - **`args`**: a parser has commands or positional arguments, not both; a line without a command is valid (`command()` is `none`,
    the program decides); `--help` after the command is the help of the command.
  - **Whole months**: `monthsUntil` counts a month when one gets to the same day (from January 31 to February 28 they are 0), like
    Java and Kotlin; whoever was born on February 29 has their birthday on March 1 in the years that are not leap years.
  - **Corrected an error of T71**: with `--now` after 2262 the time was wrong (the nanoseconds do not fit in 64 bits); `systemTime()`
    now counts in units of 100 nanoseconds.
- 27/12/2026 (T85, done): `--max-steps`, `--max-memory`, `--timeout` and `ikizamac --check` (`ikizama/docs/tools.md`, "Limits" and
  "Checking without compiling").
  - **How**: `driver/limits.h` (`RunLimits`, `parseLimitOption()`, `Watchdog`); the limits go through `RunSettings::limits`. No
    new error code: E0504, E0506 and E0507, which with a time given by the host says "time limit exceeded: the program ran for
    more than 5 seconds" (`interrupt(timeLimit)`, also in `embed::Vm`, with `cancelInterrupt()`).
  - **Exit code 5** for all three limits (`EXIT_LIMIT_EXCEEDED`).
  - **`--timeout` and the natives**: `interrupt()` arrives only at the next turn of a loop or call, so a program stopped on
    `io::readLine()` would never have stopped. A second after the deadline the process ends anyway, with the same error and
    code but without the point of the program (and without flushing the files it was writing).
  - **More than the plan**: the limits also hold for `ikizama-dev test` and `ikizama-build run`/`test`, because an agent also launches the tests.
    There they are of every test: the one that exceeds them is an `error`, the others go on, the exit stays 2; a native that does not
    return is waited for.
  - **Debugger**: the time does not pass while the program is stopped; an evaluation has `maxSteps` steps of its own and does not consume those
    of the program (before, with a limit, it consumed them).
  - **`--check` with several files**: every file is a program; the warnings of a shared module appear only once and the modules
    have the path from the current folder. `ikizama-dev check` is the same command.
  - **Choices made here**, to review before the 1.0 if they are not liked: the code 5; the second of waiting; the units of `--max-memory`
    are of 1024 and only `K`, `M`, `G` are written; the memory is that of the objects, not of the process.
  - **Still without limits** are the programs of `ikizama-build package` and `ikizama-gui` (which already has `--timeout` in its tests).
  - **For T66**: the JSON of the runtime errors must also cover `exitStuckProgram()`, which writes the error by itself. **For T87**: the
    always active limits of the server are given with `RunLimits` and `Watchdog`; inside the process of the server `exitStuckProgram()` cannot
    be used: `run` must be launched as a separate process.
- 27/12/2026 (plan): added **T93** (times) and **T94** (memory), on request of the user: a tool in VS Code to find the
  inefficiencies. In the 1.0, after T86 and before T87, which offers them to the agents; for the GUI **U37** in GUI-PLAN.md. Verified: VS Code already
  has the extension that opens the profiles (`ms-vscode.vscode-js-profile-table`); the flame chart is another extension of Microsoft.
- 27/12/2026 (T93, done): `--profile`, `--profile-calls`, `--profile-interval`, `Vm::startProfile()` and **Ikizama: Profile File**
  (`ikizama/docs/tools.md`, "The profile of the time"). Brought forward before T66, which was not needed: the user asked for it, with T94 and U37.
  - **Decisions of the user** (27/12/2026): real time with the waits apart; the tree of the calls in the viewer of VS Code
    (a panel of ours only for the memory, T94, and the frames, U37).
  - **Different from the plan, where it samples**: not in `countStep()`. A short function without loops nor calls never goes through there and its
    time would end up to whoever follows it. The loop of the VM has a third instance (`Loop::Profile`) in which every instruction reads the jump
    table, and the thread swaps it with one that leads to the sample: no test per instruction (with a test the empty loop lost
    17%). The ordinary loop knows nothing of the profiler.
  - **The waits**: `time::sleep`, `io::readLine`, `io::input`, `io::readAll` are declared with `NativeModule::waits()`, under
    `(waiting)`; the code called by a native that waits counts as work (`ui::run()` will need it, U37). `io::lines`, a generator,
    is not among the waits.
  - **Measurements** (Release, user time, alternated runs, minimum). `perf` was not available (`perf_event_paranoid` at 4), so they are
    not cycles and the noise between two copies of the same executable gets to ±4%. With the profiler off from −2.7% to +5.6%, almost all
    inside the noise: **to measure again with `cycles:u`** when possible. On: empty loop +2%, arithmetic +1–3%, calls +5–9%,
    containers +5–11%, strings +9–15%. The goal of 5% holds for the sampling (2–4%), not always in total: with a
    second thread, even idle, `malloc` of glibc takes up its locks again (3–6%, the same with `--timeout`).
  - **Alignment**: with the third instance the ordinary loop had moved in memory and `arith_real` lost 8% without its
    code having changed; `virtualmachine.cpp` is now compiled with `-falign-functions=64 -falign-jumps=32` (GCC only).
  - **Known limits**: if the process must be closed inside a native that does not return the profile is not written (a message says so); on
    Windows the interval is that of the system timer, about 15 ms (fewer samples, right times); of a stack beyond the 256
    calls the two ends are kept; with `test` the examples of the documentation are not in the profile.
  - **For T94**: `Profiler::stack()` and the tree of the nodes also serve the allocations; the panel reads the member `ikizama`. **For
    U37**: `ui::run` must be declared `waits`; the message "cannot be profiled yet" of the extension must be removed. **For T87**: the JSON
    summary is already in the file.
- 27/12/2026 (T94, done): `--profile-memory`, `--profile-live`, `ProfileOptions::memoryInterval`, `Vm::memoryByType()` and the panel
  **Ikizama Profile** of VS Code (`ikizama/docs/tools.md`, "The profile of the memory").
  - **Added with respect to the plan, the live profile**: the user expected to see it while the application runs, not only at the
    end. `--profile-live <file>` appends a line of JSON every half second or so and the panel follows it: the file and not a pipe, because the
    program runs in a terminal of VS Code and there stdout and stderr are its own. In the debugger the same data arrive with the event `ikizama/memory`.
  - **The samples**: one every 64 KB on average, at random distances (always the same at every run): at a fixed distance a loop that allocates
    always the same objects would always be seen at the same point. The tree of the calls is that of T93; with only the memory there is no
    second thread. With the profiler off the check is the one that was already there (`shouldStep()`).
  - **A defect found by comparing the numbers**: the sampled objects appeared as freed during the sweep, while the heap removes their bytes
    only at its end: at the peak the sum of the rows was half of the truth. Now the moment is the same, and a test checks it.
  - **Defect of T93 corrected**: a profile started after the program (a C++ application already running) had neither files nor lines.
  - **Measurements** (Release, user time, alternated runs, minimum; `perf` still not available): off from −3.9% to +2.5% with respect to T93, inside
    the noise of ±4%; with `--profile-memory` from −2.6% to +8%, +12% for the strings.
  - **Known limits**: the amounts are estimates (what allocates little may not appear); the memory is that of the objects of the program, not
    of the process; who keeps an object alive is not seen (heap snapshot, after the 1.0).
  - `compilertests_semantic_fuzz` is divided into four parallel parts (`_0` … `_3`, the same programs): by itself it lengthened every round by
    three minutes.
- 30/12/2026 (T66, done): the corrections in the diagnostics (`ikizama/docs/errors.md`, "Fixes"), `--fix` and `--fix-unsafe`, the code actions and
  `source.fixAll.ikizama`, the commands of VS Code, `--errors-format=json` (`ikizama/docs/tools.md`, "Fixing the problems" and "Runtime errors as JSON").
  - **What is `safe`**: a close name only when it is certain (at least four letters, a single edit or only the case, same digits,
    no other name equally close). `_` in front of an unused name is `maybe`: it silences the warning instead of solving it; so also
    `(7 / 2).toReal()`, which would hide a division between integers. With `--fix` the errors come before the warnings: a name often appears
    unused only because its use is written badly.
  - **`#[deprecated]` has no correction**: the attribute has only `note` and `since`, no replacement to write. Adding an argument to the
    language was not in the task.
  - **Where they are written**: whoever creates the diagnostic does not always have the text of the file; `prepareFixes()` at the end of `compileProgram()` makes
    the positions exact and discards what does not correspond to the text. The corrections of the examples in the documentation (T70) are not shown: the
    positions are of a generated program.
  - **LSP**: the code actions are those of the current analysis, looked up by position, code and message of the received diagnostic: with an
    old diagnostic one would write in the wrong place. The corrections are in `diagnostic.data` anyway. "Fix all" is computed only
    when it is asked (it recompiles the file several times). The commands of VS Code use the request `ikizama/fixAll` and not `workspace/executeCommand`:
    the answer says how many problems were corrected.
  - **JSON of the runtime errors**: a single line on stderr, where the program writes too. With `ikizama-dev run` on stderr, in the
    same form, are also the diagnostics of the compilation.
  - **Tests**: `FixTests` applies one by one the corrections of all the programs of `tests/programs` and checks that the problem disappears; it
    found two wrong corrections (the target of `x += 1.5` converted, `_` on a name declared twice). A test keeps the table of `errors.md` complete.
  - **To know**: `tests/lsp/generate_sessions.py` does not contain some cases added by hand in `navigation`, `components_completion` and
    `components_designer`: when regenerating the sessions those three files must be restored.
  - **For T84**: a new diagnostic uses `Fix::replace()`/`insert()`; **for T86**: `runtimeErrorToJson()` in `driver.cpp`; **for T87**:
    `fixProgram()` of `compiler/fixer.h` does not write any file.
- 30/12/2026 (T67, done): `ikizama-dev query` with the eight questions of the plan, `outline` included (`ikizama/docs/tools.md`, "Asking about a
  program"); the library without input/output `ikizama::query` (`src/query`).
  - **Form decided for the names**: a separate argument after the file, written as the file would write it (`geo::area`, `Point.length`), or a type with
    its members (`'list<int>.push'`: the file is recompiled with one more function at the end, whose parameter has that type).
  - **`outline`** comes from the `SemanticModel` and not from the table of the exports or from the `NativeRegistry`, as the plan said: a library is
    what a one-line program that imports it sees, so sources, `.ikl` files and natives go through the same code. A test reads back with the parser
    the outline of every module of the standard library, another compares that of a source with that of its `.ikl`.
  - **Same answers as the LSP**: a test asks both for definition and uses of every word of the files of `tests/lsp/workspace`. The only wanted difference:
    on an `import` the editor stays where it is, the question says the file of the module or that it is a library. The reading of the projects of the LSP is now `SourceProject` in
    `ikizama::project`, used by both.
  - **Improved in the editor too**: the hover has names and default values of the parameters, "go to definition" finds the abstract methods, the documentation
    of the constructors arrives from the compiled libraries. Corrected a defect: on the first lines of a file with a class the hover showed one of its fields (the
    `this` of the initial values, written by the compiler, was at position 0).
  - **Not done, several positions in one call** (step 5): a compilation costs a few milliseconds and the server of T87 will keep the program in memory.
  - **Not done, `query permissions`** (postponed here from T69): `fs` and `os` check the permissions with `NativeContext::require()` while they run, and nothing in the
    declaration of a native says which ones; the list would be incomplete without saying so. An indication on every native would be needed, to
    test against what it really asks for.
  - **Known limits**: the uses in the files that import the asked one are not seen (as in the LSP); the uses of an abstract method are not known; a `.ikl` does not
    keep the type aliases nor the default values (`...`); the numbers with an exponent are written as `println` prints them (`1e-09`), which
    the language cannot read.
  - **For T68**: the signatures of the library are `ikizama-dev query outline <module>`; almost no function of the standard library has a
    documentation in its declaration (`strings` and `math` none), it must be written there. **For T87**: `query::ask()` with `Options::loader` also reads the texts
    that are not saved; `Answer::json()` is already the document to return.
- 30/12/2026 (T84, done): the habits of other languages (`ikizama/docs/errors.md`, E0015 and E0132–E0136; tables of the names in `foreign.cpp`,
  constructs in `foreignparser.cpp`).
  - **Choices made here** (the user was away): a code per family (declaration, statement, expression, import, type; E0015 for the comments `#`
    and the backticks, which belong to the scanner). The names (`null`, `String`, `len`) stay E0200/E0207/E0216: the problem is the same, the help and
    the correction change. No new reserved word: `let`, `fn`, `switch` stay valid names, and a name declared by the program is never explained.
  - **How it works**: the parser recognizes the construct only where the text cannot be Ikizama, reports it (`reportForeign()`: more than one per
    statement) and goes on as if it were written well, changing the tokens. So a file written with the syntax of Rust gives an error per habit and not a cascade, and
    the semantic model stays whole.
  - **`safe` or `maybe`**: `maybe` is what can mean something else: `? :` , `throw` (`panic` or `return error(...)`), `for (const [a, b] of xs)` (key and
    value of a map, or parts of an element), `number`, `print` (`println` ends the line, like in Python; in other languages it does not). `(x) => { return y; }`
    becomes `(x) => y`: with `fun (x) { ... }` the type of the result would be missing.
  - **Tests**: `tests/programs/foreign/` (45 programs) with the new directive `// expect-fixed: safe|review`: what `--fix` (or `--fix-unsafe`) writes must
    compile and is compared with `<name>.fixed`. `valid.iki` and `own_names.iki` keep the names valid.
  - **Traps for T68**: code of other languages that compiles and does something else, so no error explains it: `s.substring(a, b)` (the second is
    how many characters), `$"a ${x}"` (it writes the `$`), `fun main() { }` never called (W0003 now says it), `fun __init__`, `default =>` in a `match` (it binds a
    name, it takes everything), `--i` (two negations).
  - **Unstable since before**: `e2e_profile_tests` failed depending on the speed of the machine: with `--max-steps 1000` the whole test fitted inside a sample of the profiler (1 ms) and the function did not appear. Now it has a million steps.
- 30/12/2026 (T86, done): non-interactive debugger (`ikizama/docs/tools.md`, "Debugging from the command line"; library `ikizama::probe`).
  - **Choices made here**: options of `ikizama-dev run`, not a command `debug`: they are added to the line already written. Not in `test` (a test is reproduced with
    `run` of its file, or it can be added if needed). `--trace-calls` takes the names only after `=`, otherwise it would eat the file. An option that is not
    good for the program (line without statements, expression that does not compile, non-existent function) exits with 64 before starting; unlike the
    DAP an empty line does not slide to the next one. With the profiles it is an error: the debugger would change the measurements.
  - **Limits of what is written**: 20 times per point and per function, 10 calls one inside the other, 10 frames of a deep stack; at the end it is said
    how many times a point was reached, and if it never was.
  - **The generators are not traced**: they run when the values are asked for, not when they are called.
  - **Improved in the debugger of T53 too**: the condition of a breakpoint recompiled the whole program at every passage (and copied the whole stack); now it is
    compiled once per place.
  - **Known limit**: a syntax error in an expression speaks of the text in which it is inserted (`i +` says "found `)`"), as in the DAP.
  - **Seen and not touched**: the traces of the runtime errors show the hidden method of the default values (`at $scaled`): for T91.
  - **For T68**, mistakes made while writing the trial programs: `range(n)` with a single argument and `.toString()` on a list.
- 30/12/2026 (T68, done): reference for the assistants (`ikizama/docs/ai-reference.md`, about 12,000 tokens, printed by `ikizama-dev reference`).
  - **Choices made here**: the file is embedded in the tools (`driver::languageReference()`), so it is always that of the installed version and T87 offers it
    without looking for it; no `llms.txt` (it serves the sites: with the site, if there will be one). The signatures of the library, from `<!-- signatures -->` on, are written by a test from
    `query outline` (`IKIZAMA_BLESS=1`), not by the build. The blocks do not go through the formatter: the aligned comments cost tokens and teach nothing.
    `ikizama-build init` names the command in `AGENTS.md`.
  - **Checked by the tests**: every block is a program that is run, with the values `// => v` and the lines `// prints:`; every keyword, every module of the
    library and every signature are there.
  - **Practical trial** (step 3): 10 tasks given to a model with only this file in the context (`claude -p`, no tool), the first program compiled
    and run. Haiku: 7 out of 10, then 8 out of 10 after the corrections; Sonnet: 10 out of 10 (after the corrections). A single pass each time: it is an indication, not
    a measurement, which is the work of T88.
  - **Mistakes found by the trial**: `heap<int>()` and `list<int>()` for an empty container, which had no help (or suggested `fs::list`): now the
    containers called like constructors are explained and corrected by `--fix` (table of `foreign.cpp`, like T84); `strings::compare` without `import
    strings;`; `parseRealOrNone` as a method (it is `toRealOrNone`); `pop()` of a heap compared with `none`; assigning a `const` field outside of `init`.
    The first four are now in the reference; the last one is explained well by the message.
  - **Seen and not touched**: `x == none` with x of a type that is never `none` (E0302) does not say that the comparison is not needed; the literals have no exponents
    (`1e9`); an `error` returned and ignored gives no warning. To look at in T88 and T91.
- 30/12/2026 (T87, done): MCP server for the assistants (`ikizama/docs/tools.md`, "ikizama-mcp"; library `ikizama::mcp`, executable `ikizama-mcp`, command
  `ikizama-dev mcp`).
  - **Choices made here**: every tool is a command of `ikizama-dev` in a **separate process**, not a call of the libraries: a program blocked in a
    native function, or that crashes, is killed without losing the server, and the answers are those of the command line. `ikizama-mcp` looks for
    `ikizama-dev` next to itself, then in the `PATH`. The answers are text (the rendered diagnostics), also for `test`, not the JSON: they cost fewer tokens.
    `isError` only when the tool could not work, not when the program is wrong. In addition to the plan: the tool `reference` (not all the
    clients offer the resources to the model), with the sections and the libraries by name.
  - **Protocol**: the version 2026-07-28, where there is no `initialize` any more and every request carries its version, and those from 2024-11-05 to 2025-11-25.
    `ikizama-gui mcp` (U12b) still speaks only the previous ones: to update, maybe on `ikizama::mcp`.
  - **The folders also hold for the imported modules**: `import "/etc/passwd";` showed the lines of the file in the syntax errors. The variable
    `IKIZAMA_SOURCE_FOLDERS` limits `FileModuleLoader`; the server gives it to its processes.
  - **Standard limits**: 10 seconds, 512 MB, 16 MB of output (the answer shows 26 KB of it, the beginning and the end). A tool can only shorten the time.
  - **VS Code**: the extension registers the server (`mcp.js`, from VS Code 1.101); the permissions in `ikizama.mcp.arguments`, only in the settings
    of the user, so that a downloaded repository does not grant them to itself.
  - **Corrected in T86**: `--print` and the condition of `--break` were not evaluated in the imported modules when the program was given with a relative
    path (`main.iki`).
  - **Verified** with Claude Code and Haiku: reference, `check`, correction of the warning, `run`.
  - **For T88/T91**: `fs::read` and `fs::readText` do not suggest `fs::readFile`: a name that begins like another of the same library should be proposed.
- 30/12/2026 (T88, done): evaluation suite with the models, `ikizama/evals/` (`README.md`): 34 tasks (27 to write, 4 to correct, 3 to read) and
  `run.py`, which calls `claude -p`, judges with the tests and compares with `results.json`.
  - **Choices made here**: up to 3 answers to get a program that compiles (the errors are given back to the model), then the tests only once, without
    telling it their outcome. The programs of the model run without permissions, except the reading of their folder, with 20 s and 512 MB. A task without an answer (network,
    limits of the access) does not count as wrong: the run exits with 1 and is not saved. `--save` with some tasks updates only those.
  - **Context added by the CLI**: about 900 tokens with `--safe-mode`, without tools nor settings and in an empty folder. With `--mcp` the option
    `--safe-mode` would also remove the server: `--setting-sources ""` is used, and the model sees in addition the tools and the names of the working folders.
  - **In CTest** without a model: `evals_solutions` (the solutions pass their tests), `evals_tests` (a fake `claude` with recorded answers),
    `evals_formatted`. Python is needed: without it, they are skipped.
  - **Measurements** (30/12/2026, tasks solved; programs that compile at the first attempt):

    | Model | Before the corrections | After |
    |---|---|---|
    | Haiku 5.5 | 32 of 32; 25 of 29 | 34 of 34; 30 of 31 |
    | Haiku 5.5 with the tools | 30 of 32; 29 of 29 | 34 of 34; 31 of 31 |
    | Sonnet 5.6 | | 34 of 34; 31 of 31 |

    One run per column: one or two tasks of difference are noise. In the "after" `spreadsheet` was measured again for Haiku with the corrected statement (it did not
    say that every cell is computed only once, and the test demanded it); at the first run it had failed, with and without the tools.
  - **Corrected thanks to the suite**: the reference (body of statements after `=>`, type of the fields, final comma, `for ((a, b) in pairs)`, what
    `io::println` prints, the values that can be an `error`); automatic corrections for `f(a, b,)` and `var count = 0;` in a class; `xs == []` compiles; a
    help for the `is` of a certain type; the members of the same family when the name does not exist (`fs::read`: `readBytes`, `readFile`, `readLines`).
  - **Maps and sets**: removing a key cost a time proportional to the length (the whole index rewritten): 20,000 removals 3.5 s, now 4 ms.
    `MapObject` leaves a hole and closes it when the entries are walked; the index is an open addressing table, and the searches are about 30%
    faster. Benchmarks: -1.6% on average, no worsening beyond the noise.
  - **For T59**: run the suite again (`--save`). The models of today solve it all: the first attempt and the errors met count more.
- 30/12/2026 (T91, done): the test campaign. From here on the notes are in English.
  - **What was run**: the coverage before and after, the features used together in pairs (`tests/programs/pairs`), what the coverage never showed
    (`tests/programs/census`), the laws that hold for random values (`tests/programs/properties`), random programs and the standard library against Python
    (`tests/differential`), random input to the examples of the GUI (`gui/tests/random`), three new fuzz targets (`libraryfuzzer`, `projectfuzzer`,
    `messagesfuzzer`), the sanitizers on the whole suite of the language, mistakes put in the code on purpose (`tests/programs/mutants`).
  - **Coverage** (Clang, the language): regions 88.60% → 89.22%, lines 90.81% → 92.72%, branches 81.65% → 81.58% (more code, about the same branches),
    functions 95.65%.
  - **Mistakes put in the code**: 220, 19 not noticed by any test. Nine have a program now; the others change nothing that can be seen (the same result by
    another way, a time, a branch of Windows, a place never reached).
  - **Bugs of the virtual machine and of the library**: a loop over a container that becomes shorter ended in silence; a heap out of order after an error
    in `compare`; memory read after it was freed in `heap.pop()`, in the `filter`/`takeWhile` of the generators and in ten operations whose code of the
    program replaces the values meanwhile; objects held by the host instances freed by the collector (in the GUI, handlers lost); a stack overflow with long
    chains of generators and deep `json::Value`s; `min`/`max` with NaN; `path::withExtension("..")`; a map printed with a missing value;
    `strings::padStart`/`padEnd` with the smallest int (undefined behaviour).
  - **Bugs of the compiler and of the tools**: 20,000 nested namespaces crashed it; the parentheses lost the expected type; the hidden function `$m` in the
    traces; the stack of the thread of the debug adapter on macOS; `ikizama-gui mcp` spoke only the old versions of the protocol; in the GUI a paused
    animation that outlived its animator (a crash at the exit).
  - **Messages made better**: E0016 (exponents), E0302 with `none`, E0342, E0304 for `get`, `enumerate`, the named fields of a variant, several values
    given to `io::println` (with its fix).
  - **Hours of fuzz** (Clang, ASan and UBSan): 45 minutes of the three new targets (library 1,549,030 runs, project 325,978, messages 32,033), then
    the five on the code divided by T92 (compiler 68,361 runs, bytecode 332,482, library 201,381): no crash. An overflow of `strings::padStart` that the
    bytecode fuzzer found is corrected. The ASan preset passes, the long tests too.
  - **Seen and not changed**: an `error` returned and ignored gives no warning: a decision about the language, not a bug.
- 30/12/2026 (T92, done): the structure of the code. No behaviour changed: the whole suite passes without an expected result written again.
  - **Census**: 32 files over 1,500 lines, the longest `virtualmachine.cpp` (7,734), `expressionanalyzer.cpp` (7,154), `compiler.cpp` (5,952),
    `compilerclasses.cpp` (4,580), `parser.cpp` (4,518), `itemview.cpp` and `server.cpp` (about 3,000 each). Now one, `gui/examples/gallery.ikui` (1,539): an
    example, the only exception of `tools/filelengths.py`, which the CI runs.
  - **How they were divided**: a class keeps its header and has a file for each thing that its members do; the functions that those files share are in an
    internal header of `src/` (`analysissupport.h`, `vmsupport.h`, `serverimpl.h`, `debuggerimpl.h`, ...); a function used by one file stays in its anonymous
    namespace. The files are listed, with what they are for, in `ikizama/docs/internals/` and `gui/docs/internals/`, where the notes of `CLAUDE.md` went too
    (1,124 lines before, about 140 now: a map and the rules).
  - **A function made into a class**: `SemanticRecorder::finish()` (1,055 lines) is `SemanticRecorder::Builder`, a method for each part of the model.
  - **Long functions left as they are** (`tools/filelengths.py --functions`): `containerOperation` (1,449 lines, a switch over the operations: each is
    read alone, and its calls are on the paths of the loops), `BytecodeReader::read` (755, the order of the file), `compileCollectionCall`, the `add...()` that
    declare the modules (a list).
  - **Times** (Release, the two builds alternated 13 times, the user time; `perf` was not allowed): the bytecode of every benchmark is identical; ten
    of eleven within ±3% (`loop_range` -3%). `arith_real` +18% in the first measure: it depends on where the stack of the values falls in memory. Moved over 64 positions of a
    page, both builds have slow ones (up to +15%), median 0.098 s before and 0.101 s after: not the code. **To look at one day**: a place of the stack
    chosen by the VM would make the times of the loops steadier.
  - **GUI** (`ikizama-gui-bench --no-gpu`, 7 runs each): the frames within 4% but for `boxes` (4.7 → 5.9 µs for a frame where nothing changes), the same number of allocations.
  - **Compilation**: a whole Release build costs a little more (2,588 → 2,780 s of processor); after a change to one file of the analysis or of the VM about 2 s of
    compilation instead of 5.
- 31/12/2026 (T59, everything that can be done on this computer): the release 1.0.0. **Left, after the push of the user**: the CI green on Windows
  and macOS, then the tag `v1.0.0` (and the date in `ikizama/CHANGELOG.md`, if it is another day). Until then T59 stays `[ ]`.
  - **Documentation**: `grammar.md` is the reference of the language, in ten chapters by topic with an index (no rule was lost: the
    words before and after were compared); the file keeps its name, which the messages of the compiler and the links use. New `getting-started.md`,
    for who begins: its programs run in the tests and print what the page says (`GuideTests`). About 1,000 references to tasks, decisions and
    dates taken out of the documents for the users; they stay in `docs/internals/`. **For U34**: the same for `gui/docs/` (about 220) and for the
    descriptions of the module `ui` that the editors show (`U25: the user asks for the menu...`).
  - **Wrong in the documents and corrected**: the guide had `1e-3` among the reals (E0016), regular expressions "to come", and `embedding.md` said that
    a script cannot extend a class of the host and that `ikizama::dap` is not installed.
  - **Compatibility** (`docs/compatibility.md`): what the section "Version 1.0" proposed, unchanged. Added there: the numbers of a
    `math::Random` with a seed are promised (`stdlib.md` already said so); the warnings can grow, so `-W error` is not covered; a program accepted
    by a bug of the compiler can be refused later; the headers that the documentation does not name are not promised.
    `find_package(ikizama 1.0)` takes every 1.x (it was the same minor).
  - **Packages**: `ikizama/cmake/package-tools.cmake` (component `tools` of the installation) and the CI job `packages`, which was
    `vscode-packages`: an archive of the seven tools and the extension for each of the five platforms, as artifacts; the archive is
    extracted and tried (a program, a project created, tested and packaged).
  - **`TODO`s of the code**: three, closed (the tests of `FunDeclarationStmt` written). No internal error known.
  - **Bug found by the fuzzer** (half an hour for each of the five targets, with ASan/UBSan) and fixed: a modified `.ikb` could give to a native of the
    library (`Regex::replace`, `time::measure`, ...) a function that returns another type, and the native read the value as if it were the right one.
    `NativeContext::callFunction()` now wants the type of the result and checks it (`BytecodeRobustnessTests.aFunctionCalledByANativeThatReturnsAnotherType`):
    a source program could never do it. After the fix 10 more minutes on the bytecode (390,705 runs) without a crash; the other four targets without any.
  - **Verified here** (Linux, GCC): the whole suite in Debug (language 311 tests, GUI 99, the long ones), the semantic fuzz on every character with a Release
    build, the package extracted elsewhere and used as the CI does. The files of the tests that contain the version were written again (only that changed).
  - **Not done**: the evaluation suite was not run again (`evals/run.py --save`, suggested by T88): it uses the access of the user to Claude.
- 31/12/2026 (T95, steps 1 and 2): the plans are in English. **Left, all of the user**: the first commit of the public repository, without this
  history (step 3), and the push (step 4). Until then T95 stays `[ ]`.
  - **Translation**: the three files line by line, checked in pieces against the Italian: the same headings, tables, lists, links, task numbers,
    codes and figures; `T82-ELENCO.md` is now `T82-LIST.md`. The names of the sections changed with them ("Execution protocol", "Notes from the
    execution", ...): `CLAUDE.md` uses the new ones. In the other files the only Italian words are those that the tests of Unicode want (`perché`).
  - **For who arrives**: new `CONTRIBUTING.md`; every relative link of the documents, with its section, leads somewhere (checked with a script).
  - **Wrong and corrected**: the link of an error code in the editors went to `docs/errors.md`; in this repository the catalogue is
    `ikizama/docs/errors.md` (`Server` option `errorCatalogUrl`).
  - **To decide before the publication**: `CLAUDE.md` contains the e-mail address of the git identity (the only personal data found; no path of the
    computer and no link to the private repository). The binary fonts are in Git LFS: the new repository needs their objects too.
- 31/12/2026 (T59 and T95, decision of the user): the first public version is the **0.9.0**, not the 1.0.0, for the language and for the GUI, which has
  the same number from now on (`ikizama-gui --version` already took it from the language). Changed: `project(VERSION)`, the extension of VS Code,
  the changelogs, the `README`s, `compatibility.md` (its promises hold from the 1.0 on); `find_package(ikizama 0.9)` takes only the 0.9.x again
  (`SameMinorVersion`: to change at the 1.0). The tag, after the CI on Windows and macOS, is `v0.9.0`.
- 31/12/2026 (T95, steps 3 and 4: done): the first commit of `ikizama-lang/ikizama`, with the content of the private repository of the same day and
  without its history. **From here on the work goes on in the public repository**; the private one stays as the archive of the history. The numbers
  of the commits cited in the notes before this one are of that archive. The user asked to push it and to follow its CI until it is green;
  they left the way of making releases to who did the task:
  - **`RELEASING.md`**: only `main`, always ready; short branches and pull requests merged as one commit; one version number for everything; no
    branches for the versions until one is needed. 0.9.x for corrections, 0.10 for an incompatible change, the 1.0 when nobody asks for them any more.
  - **`.github/workflows/release.yml`**: a tag `v<version>` checks the version and the changelog (`tools/releasenotes.py`), runs the whole CI
    (`workflow_call` of `ci.yml`) and leaves a draft of a release with the packages of the five platforms and their checksums; a person publishes it.
  - **For who arrives**: `SECURITY.md` (reports in private), the forms of the issues, the template of the pull requests, Dependabot for the actions.
  - `CLAUDE.md` no longer names a person nor an e-mail address: the rule on the git identity holds for whoever works on it.
  - **Left**: the tag `v0.9.0`, which closes T59, and the settings of the repository on GitHub listed in `RELEASING.md`.
- 01/01/2027 (T59, done): the **0.9.0 is published** (https://github.com/ikizama-lang/ikizama/releases/tag/v0.9.0), from the tag on `9db46dc`:
  the archives of the tools and the extensions of VS Code for the five platforms, with their checksums and attestations. The draft was
  checked before publishing it: checksums, attestations, the files of every archive, the one of Linux x64 run from an empty folder.
  The archive of Linux ARM64 has no AccessKit, so no screen readers there (now written in `gui/docs/accessibility.md`).
  - **The open tasks are issues** (request of the user): #6–#20, with the labels `language`, `gui` and `idea`; the numbers are in the tables.
- 01/01/2027 (plan): added **T96** and **T97** (request of the user), the **next tasks**: what the CI does not prove today about the other platforms.
  Left out of them: the GUI used by a person on a real Windows and a real Mac (windows, GPU, input methods, notifications, screen readers),
  for which the machines are needed; on macOS the CI draws nothing, since its machines have no GPU device.
- 01/01/2027 (T96, done): `tools/crossplatform.py` and the job `bytecode` of the CI. 812 programs of the tests, of the examples and of the GUI are
  compiled on linux-x64; the 438 that compile (18 of the GUI) run on Windows, macOS (ARM64, x64) and Linux ARM64 with the same output, and every
  platform compiles the same bytes and writes the same diagnostics. Everything runs with the tools of the archives, in a few minutes for each job.
  - **Not as the steps said**: `foreign/` needs no natives (its programs have errors on purpose: their diagnostics are compared); 45 programs are left
    out, those of `components/` and the example in C++ of the GUI. 63 programs print nothing: only their exit code is compared. The list of the
    exceptions is empty. A third command, `self-test`, is the test of the script.
  - **What it found**: (1) the sign of a computed NaN was in the constants of the `.ikb`, and depends on the processor: `Chunk::writeConstant()`
    keeps one NaN; (2) `controls.ikl` had the absolute path of `theme.ikui`: the main file of a library is now its file name; (3) a message with a
    `/` at the end of a folder on Linux and macOS, not on Windows: `programDirectory()`; (4) **on macOS x64 no JPEG was ever loaded, in the 0.9.0
    too**: SDL_image was compiled with the `jpeglib.h` of Homebrew and linked to the libjpeg of vcpkg.
  - **For who builds on a Mac with an Intel processor**: `cmake/triplets/x64-osx.cmake`. Ignoring `/usr/local` in CMake was not enough, `-I`
    instead of `-isystem` was (`CMAKE_NO_SYSTEM_FROM_IMPORTED`).
  - **The job of the packages** wrote that error six times and was green: now it fails if the gallery writes anything on stderr.
  - Kakeibo reads its ledger in parts as long as the real clock says: its tree is compared after 600 frames, not 30.
- 01/01/2027 (**0.9.1**, decided by the user): a release for the JPEG of macOS x64, with the other corrections of T96.
