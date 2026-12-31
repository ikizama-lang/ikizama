# Compiled libraries

A compiled library is Ikizama code compiled once into a `.ikl` file and imported by name, like the native
libraries of the [standard library](stdlib.md): `import geo;`. The programs that use it are compiled against its
interface (the exported names with their types, its classes), without its sources; the virtual machine loads it
when the program runs. A library can import other libraries, native or compiled.

## Writing and compiling a library

A library is a file (with the modules it imports, as a program: [grammar.md](grammar.md)) whose `export`
declarations are its interface:

```
// geo.iki
export var calls = 0;
export const UNIT : real = 1.0;

export fun area(w : real, h : real) : real {
    calls = calls + 1;
    return w * h;
}

export class Point {
    public var x : real;
    public var y : real;
    fun init(x : real, y : real) { this.x = x; this.y = y; }
    fun length() : real { return this.x + this.y; }
}

export namespace shapes {
    fun square(side : real) : real { return area(side, side); }
}
```

```
$ ikizamac --lib geo --lib-version 1.0.0 geo.iki     # writes geo.ikl next to the source
```

The name of the library (`--lib`) is the name of the importers: an identifier. The version (`--lib-version`, default
`0.0.0`) is free text, shown when a program cannot be linked to the library. A program cannot import a library with
the name of a native library (the native one is found first), and a library cannot import itself (E0224).

**Several files.** The exports of a library are those of its main file, not of the modules it imports. A library
too large for one file is given as several files, which are then **one module**:

```
$ ikizamac --lib controls theme.ikui button.ikui slider.ikui
```

They see each other's names without importing each other (E0211 for an import of one of them), so a name is declared
once in all of them (E0201); each file imports the libraries and the modules it uses; their top-level code runs in the
order in which they are given. A declaration can move to another file, and a file can be added, without changing the
interface of the library.

In a [project](projects.md) `ikizama-build` does it: the project file lists the libraries and who uses them, and each
one is compiled when it changes.

## Using a library

```
import io;
import geo;
use geo::shapes::square;

io::println(geo::area(2.0, 3.0));
const p : geo::Point = geo::Point(1.0, 2.0);
io::println(p.length() + square(2.0));
geo::calls = 0;
```

```
$ ikizamac --lib-path libs main.iki      # libs/geo.ikl: the types are checked against it
$ ikizama --lib-path libs main.ikb       # the VM loads libs/geo.ikl and links main.ikb to it
```

The libraries are looked for, in order, in the directory of the program (of its main `.iki` file when it is compiled,
of its `.ikb` file when it runs; in the language server, of the file being edited), in the directories given with
`--lib-path` (repeatable), in the ones of the environment variable `IKIZAMA_PATH` (separated by `:`, `;` on Windows),
and in `lib/ikizama` of the installation (`<prefix>/bin/ikizama` looks in `<prefix>/lib/ikizama`). The file of the
library `geo` is `geo.ikl`: a `geo.ikl` next to `main.iki` needs no option.

What the importers see:

- the exported variables, constants and functions, with their qualified names (`geo::shapes::square`): a variable is
  the variable of the library, not a copy: the library and every importer see the same value;
- the exported classes: instances (`geo::Point(...)`), fields, methods, types (`var p : geo::Point;`); the instances
  of a class that the library does not export can reach the importers through its functions, and their methods can
  be called; the importers extend the exported classes (also the abstract ones), and the methods of the library
  call the overrides of their subclasses (every class has its table of methods, made when its script runs); the
  public and protected static members of the exported classes (`geo::Point::origin()`, `geo::Point::count`: the
  variables of the library, shared like the others), and the `const` fields (assigned only by the library); the
  constraints of the classes (`#[derive(...)]`, `#[implements(...)]`): the importers compare, print and hash their
  instances, give them to the generic functions, and their subclasses inherit them; the arithmetic operators of
  the classes (`#[implements(add)]`), with the overloads of their methods;
- The exported enums, with and without data, also generic ones: their values (`geo::Color::Red`,
  `geo::Color::values()`), their variants (`geo::Shape::Circle(1.0)`), their types, `match` and `is` on them; the values of an
  enum that the library does not export can reach the importers through its functions (they are printed, compared,
  matched by `_`);
- not the names that the library does not export;
- The attributes of the native modules written before the exported declarations, the classes, their fields and
  their methods (`#[ui::preview(300)]`), with their arguments, for the tools of the application;
- The names of the parameters of the functions and of the methods, and which ones have a default value: the
  importers name the arguments and leave them out, the functions of the library compute the default values (also for
  the overrides of its methods in the importers: an override has the default values of the method it overrides).

## Running

A program and the libraries it needs, directly or through other libraries, are **linked** before anything runs:
each library once, however many modules and libraries import it, and in order (a library after the ones it imports,
the program last). The top-level code of each library runs then, once; its variables live as long as the program.

A runtime error inside a library shows the frames of the library in the stack trace, with the source files of the
library (`at area (geo.iki:5)`) and `<geo>` for its top-level code; its source code is not shown.

## Debugging

The debugger (`ikizama-dap`, [tools.md](tools.md)) stops at the breakpoints in the sources of a library and shows its
frames at their place in those sources, when it finds them: `ikizamac` keeps in the library (with the debug information,
not with `--no-debug-info`) the directory of its sources, relative to the `.ikl` file, so the sources and the library can
move together. Evaluating an expression in a frame of a library is not available.

## Versions

A program compiled with a version of a library runs with another version when everything it uses is still there:

- each name it uses is exported, with the same kind (variable, constant, function) and the same type;
- each method it calls has the same type;
- each class whose instances it creates, whose fields it reads or assigns, whose methods it calls or that it extends,
  has the same fields (names and types, in the same order, the ones of its base classes first) and the same table of
  methods (names and types, in the same order: a new method in a class of the library changes the indexes of the
  methods of its subclasses). A class that extends a class of the host has the field `$host` first (the data of
  the host), which the class of the host keeps whatever its version; the reader of the `.ikl` checks the class of the
  host and its bases against its registry;
- Each enum whose values or variants it uses (by name, in a `match`, printing or comparing them, reading the fields
  of a variant) has the same values with the same ints, or the same variants with the same fields, in the same order
  (the program folds the ints and the indexes into its code). A new value in an enum that the program does not use is
  compatible.

Otherwise the program does not start: E0601 names the library with its version, what changed and the version the
program was compiled with. The rest can change freely: the bodies of the functions, private names, new exports.

```
error[E0601]: the library `geo` 2.0.0 exports `area` with type `(real, int) -> real`
  = note: the program was compiled with `geo` 1.0.0, where it has the type `(real, real) -> real`
  = note: compile it again with the version of the library that is installed
```

To retire a name without breaking the programs that use it, mark it `#[deprecated("use `area`")]`
([grammar.md](grammar.md), "Attributes"): the `.ikl` keeps it, and the programs compiled against that version get a
warning (W0009) at every use, while they still run. Deprecations are not checked when a program is linked.

A missing library is E0600, an invalid `.ikl` file E0603 (E0223 when compiling), libraries that import each other
E0602 (possible with versions compiled at different times). The format of the files is in
[bytecode-format.md](bytecode-format.md): a `.ikl` file compiled on one platform works on the others.

## In an application

An application that embeds Ikizama gives its VM a `LibraryLoader` (`Options::libraries`, [embedding.md](embedding.md)):
`FileLibraryLoader` reads `.ikl` files from directories, `MemoryLibraryLoader` takes their bytes (from an archive, from
the files of a mod); `Vm::compileLibrary()` compiles a library in memory. `ikizama-dev disasm geo.ikl` prints the
interface of a library and its code.
