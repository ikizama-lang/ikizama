# Versions and compatibility

**Ikizama is at version 0.9: what this page promises holds from the 1.0 on.** The 0.9 is there to be tried before the promise
is made: until the 1.0 a minor version (0.10) can still change what experience shows to be wrong, and the
[changelog](../CHANGELOG.md) says what changes and what to write instead; a patch (0.9.1) only corrects mistakes.

The rest of the page is what a program, a project or an application written for the 1.0 will be able to count on. The number
of a version is `major.minor.patch`: a **patch** (1.0.1) corrects mistakes, a **minor** (1.1) adds, only a **major** (2.0) can
take something away. The [GUI library](../../gui/) has the same number as the language, but this page does not speak of it:
its promise is still to be written.

| | In 1.x |
|---|---|
| [The language](#the-language) | a valid program stays valid, with the same behavior |
| [The standard library](#the-standard-library) | the documented functions, their types and their behavior stay |
| [Compiled files](#compiled-files), `.ikb` and `.ikl` | **not stable**: compile again with each version |
| [The C++ API](#the-c-api) | compatible at the level of the sources |
| [Projects](#projects) | `project.iki`, the commands and the lock file stay valid |
| [The tools](#the-tools) | the commands, the options, the exit codes and the codes of the errors stay; the texts do not |

## The language

- A program that compiles without errors with 1.0 compiles with every 1.x and does the same thing, as described by
  [grammar.md](grammar.md) and [guide.md](guide.md).
- The next versions can add syntax, types, attributes, warnings and optimizations. A program that treats the warnings as
  errors (`-W error`) can therefore stop compiling with a new version: use it in your own checks, not in what you give to
  others.
- **New keywords** come only from the reserved words, which no program can use as names today:

  ```text
  async await defer impl interface macro module operator struct trait type where
  ```

  A word that is not in this list can still get a meaning in a place where a name was not valid, as `range` and `assert`
  did: a program that declares that name keeps its own.
- What a program does **by mistake** is not promised: a runtime error can become an error of the compiler when the compiler
  learns to see it, and a program accepted because of a bug of the compiler can be refused once the bug is corrected. The
  changelog says so.
- The limits (255 parameters, 10 000 nested calls, ...) can only grow.

## The standard library

- The functions, the classes and the constants of [stdlib.md](stdlib.md) keep their names, the names and the types of their
  parameters, their default values and the behavior described there.
- New functions, overloads, parameters with a default value, methods and modules can be added. A name of yours always wins
  over the one of a library, and `import` makes only the name of the module visible: an addition does not collide with a
  program.
- What has to go is first marked `#[deprecated]`: it still works, with a warning (W0009) that says what to use instead, and
  is removed only by a 2.0.
- Not promised: the texts of the messages of the errors (their codes are), the text of `debug::inspect`, the order
  of what the documentation says has no order. The names of the time zones and the rules of the languages come from ICU and
  follow its data. The numbers of a `math::Random` with a seed, instead, are promised.

## Compiled files

A `.ikb` file (a program) or a `.ikl` file (a library) belongs to the version of the virtual machine that it was made for,
like the `.pyc` files of Python. **Keep the sources, and compile them again when you change the version of Ikizama.** The
files have a version of their format ([bytecode-format.md](bytecode-format.md)); a file of a format that a virtual machine
does not read is refused before anything runs, with a message that says it and the exit code 3. It is never run in a wrong
way.

This leaves the instructions of the virtual machine free to change, which is where the speed comes from. The same file works
on every platform, with the same version. For a program to give to others there is `ikizama-build package`: one executable
with the virtual machine inside, that needs nothing else.

A library compiled again with the same version of Ikizama is checked by what its programs use of it
([libraries.md](libraries.md), "Versions").

## The C++ API

- `ikizama/embed.h` and `ikizama/debugger.h`, and what [embedding.md](embedding.md) describes of the native modules, are
  compatible at the level of the **sources** in 1.x: an application that compiles with 1.0 compiles with 1.x. There is no
  binary compatibility: compile the application again with each version.
- `find_package(ikizama 1.0)` will take every 1.x; `find_package(ikizama 0.9)` takes only the 0.9.x.
- The other headers that are installed (`ikizama/core/...`) are there because these need them: what the documentation does
  not name can change.

## Projects

- `project.iki`: the module `build` follows the rules of the standard library.
- The commands and the options of `ikizama-build` stay; a `project.lock` written by a 1.x is read by the later ones.
- The folder `build/` and what is in it belong to the version that wrote them: they can always be deleted.

## The tools

- The commands, the options and the [exit codes](tools.md#exit-codes) stay valid. New ones can be added.
- The **codes** of the errors and of the warnings (`E0300`, `W0009`) keep their meaning, and a code no longer used is not
  given to something else. The texts, the positions of the labels and the corrections proposed get better: do not compare
  them in a program. The programs read `--diagnostics-format=json` and the other JSON outputs, where fields can be added.
- `ikizama-lsp` and `ikizama-dap` follow the Language Server Protocol and the Debug Adapter Protocol, `ikizama-mcp` the Model
  Context Protocol. The settings of the extension of VS Code (`ikizama.*`) stay compatible.
- `ikizama-dev fmt` can lay out something in another way in a new minor version, never change what the program does.

## The platforms

Windows (x64), Linux (x64 and ARM64, from the C library of Ubuntu 24.04) and macOS (ARM64 and x64). A program gives the
same results on all of them, except for what it asks the system.
