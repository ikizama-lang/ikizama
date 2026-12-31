# Library: a program that imports a compiled library

A compiled library is Ikizama code compiled once into a `.ikl` file and imported by name, like `import io;`
([libraries.md](../../docs/libraries.md)). The program is compiled against the interface of the library, without its
sources, and the virtual machine loads the library when the program runs.

| File | What it shows |
|---|---|
| `geometry/geometry.iki` | the source of the library: `export` of a variable, a constant, a class (`Point`), functions (one with a default value) and a namespace (`circle`); a function that is not exported (`square`) |
| `project.iki` | the project ([projects.md](../../docs/projects.md)): the library and the program that uses it |
| `main.iki` | the program: `import geometry;`, qualified names (`geometry::rectangle`), `use` for short names, the instances and methods of a class of the library, its variable read and assigned |

## With `ikizama-build`

`project.iki` declares the library `geometry` and the program `shapes`; from this folder:

```
ikizama-build run
```

compiles the library into `build/lib/geometry.ikl`, the program into `build/bin/shapes.ikb`, and runs it; the next time,
only what changed is compiled.

## By hand

`geometry.ikl`, next to `main.iki`, is the library already compiled (kept in git; compile it again after changing
`geometry/geometry.iki`, or when the format of the compiled files changes). Compile the library, then the program, then
run it (from the root of the language, `ikizama/`):

```
ikizamac --lib geometry --lib-version 1.0.0 -o examples/library/geometry.ikl examples/library/geometry/geometry.iki
ikizamac examples/library/main.iki
ikizama examples/library/main.ikb
```

The program needs only `geometry.ikl`, not the sources in `geometry/`. A library next to the program is found without
options (also by the editor and the debugger); one elsewhere is given with `--lib-path <dir>` or the environment
variable `IKIZAMA_PATH` ([libraries.md](../../docs/libraries.md)). A program is a `.ikb` file and cannot be imported:
only a library (`.ikl`, compiled with `--lib`) can. If the library is compiled again with a different interface, the
program must be compiled again too: the VM refuses to link it.
