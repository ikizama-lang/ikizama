# The `.ikb` bytecode format

A `.ikb` file holds a compiled Ikizama program: the script and, recursively, the functions declared in it. A `.ikl`
file holds a compiled library ([libraries.md](libraries.md)) in the same format, marked by a flag. The
format is the same on every platform: a file written on Windows runs on Linux and macOS and vice
versa. It is written by `BytecodeWriter` and read by `BytecodeReader` (`src/core/common/include/ikizama/core/common/bytecode.h`);
the reader checks the structure of the file and then the code (see [Verification](#verification)), and reports
any problem with `BytecodeFormatException` (message and byte offset), never crashing on a truncated or corrupted
file.

Current version: **4.28** (`BYTECODE_FORMAT_MAJOR` and `BYTECODE_FORMAT_MINOR`). Below, "since 4.x" marks what the files of
an earlier 4.x version do not have; the format changes with the versions of Ikizama and is not covered by the
[compatibility policy](compatibility.md#compiled-files): recompile the sources.

## Conventions

- Integers are little-endian: `u8`, `u16`, `u32` unsigned, `i32`, `i64` two's complement.
- `f64`: an IEEE 754 binary64 value, stored bit by bit as a `u64` (every value round-trips, `-0.0` and infinities
  included). A NaN is always written as `0x7FF8000000000000`: the bits of a computed one depend on the processor.
- `string`: a `u32` length followed by that many bytes of UTF-8, without terminator.
- Sizes and counts that cannot fit in the rest of the file are errors (so a corrupted count never causes a
  huge allocation).

## File

| Offset | Size | Field | Content |
|---|---|---|---|
| 0 | 4 | magic | `IKBC` (`49 4B 42 43`) |
| 4 | 2 | major | `u16`, format version (4) |
| 6 | 2 | minor | `u16`, format version (28) |
| 8 | 4 | flags | `u32`; bit 0: debug information present; bit 1: a library (`.ikl`, since 3.4). Other bits must be 0 |
| 12 | 4 | payload size | `u32`, number of bytes after the header |
| 16 | 4 | checksum | `u32`, CRC-32 (IEEE 802.3, as zip and PNG) of the payload |
| 20 | … | payload | see below |

Versions: a reader accepts files with its own major version and a minor version lower than or equal to its own.
A new instruction, a new value of an operand (e.g. an operator, 3.5) or a new kind of constant raises the minor
version; any other change of the layout raises the major version.

Payload:

| Field | Type | Content |
|---|---|---|
| compiler version | `string` | version of Ikizama that wrote the file (`IKIZAMA_VERSION`) |
| library | | only for a library: `string` name (an identifier: letters, digits, `_`, not a digit first) and `string` version |
| source files | | only with debug information: `u32` count (at least 1), then the names (`string`) of the source files by file id: the main file first, then the modules it imports, shown relative to the directory of the main file. Used by the run-time errors; the `file id` of every span must be one of them |
| source root | `string` | only with debug information, since 4.18: the directory of the main source file when it was compiled, with `/` as separator, relative to the directory of this file when it can be (`geometry` for `geometry/geometry.iki` compiled into `geometry.ikl`), else absolute; empty when unknown. The main file is there with the file name of its source name, the others with their names; the debugger finds the sources of a library with it |
| script | function | the program (a function of kind script). A program made of modules is one script: the code of the modules, each once, in the order in which they run |
| exports | | since 3.2: the [export table](#export-table) |
| classes | | since 3.4: the [classes of a library](#classes-of-a-library) (count 0 for a program) |
| imports | | since 3.4: the [imports of compiled libraries](#imports-of-compiled-libraries) |
| native modules | | since 4.19: the [types of the native modules](#types-of-the-native-modules) and the [attributes](#attributes-of-the-native-modules) |

Nothing may follow them (the imports in a file before 4.19, the export table in a file before 3.4, the script before
3.2).

## Function

| Field | Type | Content |
|---|---|---|
| kind | `u8` | 1 for the script (only the outermost function), 0 for a function |
| name | `string` | `main` for the script |
| return type | `string` | the signature of the type, as written by `Type::signature()` (`int`, `(int,real)->bool`, ...; an enum is `#` and its unique name, `#$1::Color`, since 3.7; a union is its members separated by `\|`, a function type among them in parentheses, `int\|((int)->none)\|none`, since 3.8; a type parameter is `'` and its name, `'T`, since 3.10; a tuple is its elements in parentheses without `->`, `(int,string)`, since 4.6; an enum with data is `+` and its unique name, `+$1::Shape`, one of its variants adds `.` and the name of the variant, `+$1::Shape.Circle`, since 4.7) |
| arity | `i32` | number of parameters, not negative |
| upvalue count | `u32` | for the script: the number of imported names, each upvalue `(0, i)` for the imported name `i` |
| upvalues | | for each: `u8` 1 if it captures a local of the enclosing function, 0 if an upvalue of it; `i32` index |
| code size | `u32` | |
| code | bytes | the instructions (see below) |
| constant count | `u32` | |
| constants | | the constant pool (see below) |
| line table | | only with debug information: `u32` number of runs, then for each run `i32` number of code bytes and `i32` line (0-based); the runs cover the code exactly |
| span table | | only with debug information: `u32` count, then for each instruction that can fail at run time `i32` code offset, `i32` start and `i32` end (UTF-16 offsets in the source), `i32` file id; offsets strictly increasing |
| function debug information | | only with debug information, since 4.17: see [Debug information](#debug-information) |

## Export table

After the script: the names exported by the main file of the program, for the applications that embed
Ikizama. A `u32` count, then for each name: `string` name (qualified for the members of a namespace: `geo::area`),
`i32` slot of the top-level variable that holds it, `u8` kind (0 variable, 1 constant, 2 function), `string` type in
the compact form, since 4.3 its [deprecation](#deprecation), since 4.4 its [parameters](#parameters), since 4.8 `u8`
0, or for a static member of a class (`Point::origin`, named by the exported name of the class; the public ones,
and in a library the protected ones) 1 + its visibility (1 public, 2 protected). The slots are checked by the VM when they are read.

### Deprecation

Since 4.3: `u8` 1 for a name declared `#[deprecated]`, followed by `string` note and `string` version (`since`;
both empty when not written), or `u8` 0. A file of an earlier 4.x version has none: nothing is deprecated.

### Parameters

Since 4.4: a `u32` count, 0 (not a function) or one per parameter of the function (without the instance for a
method), then for each one `string` name and `u8` 1 when it has a default value, 0 otherwise. The default values are
computed by the function (`GotoIfArgument`); the names are for the named arguments of the importers. A file of an
earlier 4.x version has none: its functions are called with every argument, in order.

## Classes of a library

Every class of a library (exported or not: the instances of a private class can reach the importers through the
exported functions). A `u32` count, then for each class: `string` exported name (`Point`, `shapes::Circle`; empty when
the class is not exported), `string` unique name (`%geo::Point`: `%` and the name of the library first), `string` name
in the messages of the library (`Point`), `string` unique name of its base class (empty without one), `u8` 1 for an
abstract class (0 otherwise), `i32` slot of the top-level variable of the library that holds its class object (0 for an
abstract class), since 4.3 its [deprecation](#deprecation); `u32` field count and for each of its own fields (the ones
of the base classes come first in the instances) `string` name, `string` type, `u8` visibility (0 public, 1 protected,
2 private), since 4.3 its deprecation, since 4.8 `u8` 1 for a `const` field (0 otherwise) and since 4.25 `u8` what
the field of a component holds (0 an ordinary field, 1 the object of a property, whose type is the class of the
properties of the host with the type of the value, `ui::Property<int>`, 2 a signal, 3 an object of its tree; since 4.26, 4 the one that holds the objects written in its instances), `u32` method count and for each method it declares (also the overrides; the
others are inherited) `string` name, `i32` slot of the top-level variable of the library that holds its function (0
for an abstract method), `string` type (with the instance as first parameter), `u8` visibility, `u8` 1 for an abstract
method, since 4.3 its deprecation, since 4.4 its [parameters](#parameters); since 4.9 `u8` the constraints written
in its `#[derive(...)]` and `u8` the ones in its `#[implements(...)]` (bit 0 `equatable`, 1 `ordered`, 2 `key`, 3
`printable`; `equatable` included when `ordered` or `key` needs it; the importers add the inherited ones); since 4.10
`u8` the operators in its `#[implements(...)]` (bit 0 `add`, 1 `subtract`, 2 `multiply`, 3 `divide`, 4
`remainder`, 5 `negate`); since 4.11 `u32` the number of its type parameters and for each `string` its name and
`string` its constraints (`add+divide`, empty without), then `string` its base class with its type arguments
(`%geo::Box<'T>`, the type parameters by their names; empty without a base); since 4.25 `u8` 1 for a component
(0 otherwise). The types of a generic class name its
type parameters by their names (`'T`), and the instance (the first parameter of its methods) has them as its type
arguments (`%geo::Box<'T>`). The second and next overloads of a method of an operator have a hidden name: `add#2`, `add#3`. `init`, the
constructor, is a method. A program has no classes here. A method `m` that declares default values has the hidden method `$m` next to it,
with the same parameters: the calls of `m` that leave out arguments call it directly, it computes them and calls `m`
through the table of the methods (so the overrides get them too).

The table of the methods of a class (the order of the indexes of `Method`) is the table of its base class, with the
overrides in place, then the other methods it declares in the order of this list (by name), `init` and the hidden
methods `$m` excluded.

## Enums of a library

Since 4.24, at the end of the file (after the attributes of 4.19): every enum declared by a library (exported or not:
its values can reach the importers through the exported functions), sorted by unique name. A `u32` count, then for
each: `string` exported name (`Color`, `shapes::Kind`; empty when the enum is not exported), `string` unique name
(`%geo::Color`), `u8` 1 for an enum with data (0 otherwise), `u32` the number of its type parameters and for each
`string` its name and `string` its constraints (as for the classes; only an enum with data has them), its
[deprecation](#deprecation), `u32` count of its values or variants, in the order of the declaration, and for each
`string` name, then for an enum without data `i64` its int, for an enum with data `u8` 1 for a variant written by name
(`Rect { width: real }`, 0 by position) and `u32` count of its fields, each `string` name (empty by position) and
`string` type; then its deprecation. A program has no enums here.

Then `u32` count of the enums whose values or variants the script uses (it folds their ints into its code, writes their
descriptors in `Enum` and `Variant` instructions, tests them in a `match`, reads the fields of their variants), each
`u32` library index, `string` unique name and `string` its shape: the type parameters `<'T>`, then one line per value
(`Red=0`) or variant (`Some('T)`, `Rect{width:real,height:real}`); the linker refuses a library whose enum has another
shape (E0601).

## Documentation of a library

Since 4.27, at the end of the file (after the enums that the script uses), for the tools of the programs that import the
library: for each signal of a component (a field of kind 2), in the order of the classes and of their fields, `u32`
count and the `string` names of its values; then `u32` count of the documented names, sorted, each `string` name and
`string` text, the comment written before the declaration. An export is named by its exported name (`area`,
`shapes::area`), a class and an enum by their unique names (`%geo::Point`), a member of them after a dot
(`%geo::Point.x`). Without the debug information (`--no-debug-info`), and in a program, there is none.

## Imports of compiled libraries

What the script uses of the compiled libraries it imports, checked when the program is linked to them:

- `u32` count of libraries, then for each `string` name and `string` version it was compiled with;
- `u32` count of imported names, then for each `u32` library index, `string` name (the exported name, or the unique
  name of the class and the name of the method for a method: `%geo::Point::length`), `u8` kind (0 variable, 1
  constant, 2 function, 3 method, 4 the class object of a class, named by its unique name), `string` type. Name `i` is upvalue `i` of the script: the code reads and assigns it
  with `UpvalueVariable` and `UpvalueVariableSet`, the functions capture it as any upvalue of the script;
- `u32` count of classes whose layout the script uses (it creates instances, reads or assigns fields, calls methods,
  extends them), then for each `u32` library index, `string` unique name, `u32` field count and the fields (`string`
  name, `string` type; the ones of the base classes first), `u32` method count and the table of the methods
  (`string` name, `string` type with the instance first, in the order of the indexes).

The VM finds every library by name (also the ones the libraries import), runs them once in order, keeping their
top-level variables, and binds each imported name to the variable of its library (the slot of the export or of the
method).

## Types of the native modules

Since 4.19: what the script assumes of the native modules it imports, besides their functions (named by the native
function constants), checked by the reader against its registry (the file is refused when they differ):

- `u32` count of classes of the host that have base classes (or type parameters), then for each `string`
  qualified name (`ui::Rectangle`), `u32` count and the qualified names of its base classes, the nearest first (the
  script uses an instance of the class where one of the base is expected); since 4.20 the bases as type signatures, with
  their type arguments (`ui::ListModel<int>`; the signature of a class without them is its qualified name, as before),
  then `u32` count and the type parameters of the class (`'T`, `'T:ordered`, as in the signature of a generic
  function);
- `u32` count of enums, then for each `string` qualified name (`ui::Align`), `u32` count and the values, `string` name
  and `i64` int (the script folds the values into its code).

The methods and the accessors of the properties of a class of the host are native functions (tag 6) named
`ui::Item::width`: the getter of type `(ui::Item) -> int`, the setter `(ui::Item, int) -> int`. Of a generic class,
with its type parameters (`(ui::Property<'T>)->'T`); its constructor is a generic function
(`<'T>('T)->ui::Property<'T>`).

Since 4.21: a class of the program can extend a class of the host that has a constructor. Its class constant lists the
class of the host and its bases after the classes of the program among its base classes (their qualified names, never
prefixed like the unique names of the classes of the program), and its fields start with `$host`: the part of the host
of the instance, made by the constructor of the host. The reader finds the nearest base that its registry has, checks
that the bases that follow are the bases of that class in the registry and that the first field is `$host` (the file is
refused otherwise), and the VM gives the native functions the data of the host of such an instance. Two native
functions of a class of the host have names that are not members: `ui::Item::super.init`, the constructor called by
`super.init(...)` (type: the instance, then the parameters of the constructor, returning `none`), and
`ui::Item::super.paint`, an overridable method called by `super.paint()` (the method of the host itself: a call of
`ui::Item::paint` on an instance of a class of the program that overrides it runs the override, the function of the
table of its class with the name of the method).

## Attributes of the native modules

Since 4.19: the attributes of the native modules written before the declarations (`#[ui::preview(width = 300)]`),
kept for the tools of the host: a list for each export, in the order of the export table, then for each class of a
library its list, the lists of its fields and the lists of its methods, in their order. A list is a `u32` count, then
for each attribute `string` name (with the name of its module, `ui::preview`), `u32` count of arguments and for each
`string` parameter name and `string` value as written (the text of a string, a name, a number, `true`, `false`).

## Constants

Each constant is a `u8` tag followed by its value:

| Tag | Kind | Value |
|---|---|---|
| 0 | `none` | nothing |
| 1 | `bool` | `u8`, 0 or 1 |
| 2 | `int` | `i64` |
| 3 | `real` | `f64` |
| 4 | `string` | `string` |
| 5 | function | a function (recursively), used by the `Closure` instruction |
| 6 | native function | `string` qualified name (`io::println`), `string` type in the compact form (`(int)->none`) |
| 7 | class | `string` unique name (`$1::geo::Point`), `string` name for the messages, `u32` number of fields, then the name of each field (`string`; the ones of the base classes first), `u32` number of base classes and their unique names (the nearest first), `u32` number of methods and their names (the table of the methods); since 4.9 the methods of its contracts, `i32` each, -1 or an index in the table: `equals`, `compare`, `hash`, `toString`, then `string` the unique name of the class of the `other` of `equals` and `string` the one of `compare` (empty without them); since 4.10 for each operator (`add`, `subtract`, `multiply`, `divide`, `remainder`, `negate`) `i32` the index of its method that takes an instance of the class and returns one (-1 without it: the one `Binary` and `Unary` call on an instance) and `string` the unique name of the class of its operand (empty for `negate`); since 4.12 `u32` number of its type parameters and their signatures (`string`, `'T`), then `u32` number of its base classes with their type arguments (0 when neither the class nor its bases are generic, otherwise the number of its base classes) and their signatures in the order of the base classes, written with its type parameters (`$1::Box<'T>`, `$1::Box<int>`); used by `NewClass` |
| 8 | `bytes` | `string`: the bytes, any value (since 4.22) |

A native function is a function of a library implemented in C++, a value like a closure (`Constant` pushes it,
`Call` calls it). The file names it: the reader finds it in its `NativeRegistry` (the standard library for the
executables), by name and type, and refuses a file that uses a function it does not have (`unknown native function
'io::println' of type '(int) -> none'`). The methods and the constructor of a class of the host are native
functions named `stage::Actor::say` and `stage::Actor::init`.

A class appears in the types of the signatures by its unique name: `$1::geo::Point` for a class of the program
(with the prefix of its module), `stage::Actor` for a class of the host. Its methods are ordinary functions of the
program whose first parameter is the instance. Since 4.11: a generic class with its type arguments, `$1::Box<int>`,
`$1::Pair<string,list<int>>`; erased like the generic functions (one class in the file). Since 4.12: an instance of a
generic class and a value of a generic enum take a type tag where they go into a union with other types of their class
or enum (`TypeTest Tag`); `TypeTest` reads in the class constant the type arguments of the base classes of an instance
(see `TypeTest`).

A generic function is one function in the file, whatever the types given to its type parameters: their values
are erased (the instructions work on the values they get, and the compiler checked their types). In the signatures a
type parameter is `'` and its name, `'T`; the type of a generic function (an export of a library, its imports) starts
with the list of its type parameters, each one with its constraint, `<'T,'U:ordered>('T,list<'U>)->'T` (since 3.10; the constraint `printable` since 4.1, `numeric` since 4.2).
The return type of the function of a generic function names its type parameters (`'T`).

## Instructions

The code is a sequence of instructions: an opcode byte followed by its operands, without padding. The layout is
the same in memory and in the file (`opmapper.h`), so the code is copied as a block of bytes. Operands are `i32`
(indexes, offsets, counts) or `u8` (operator kinds, flags). Jump targets are offsets in the code of the same
function.

| Opcode | Name | Operands | Size |
|---|---|---|---|
| 0 | `Return` | | 1 |
| 1 | `Constant` | `i32` constant index | 5 |
| 2 | `Unary` | `u8` operator: 0 `!`, 1 `-`, 2 `~` (3.5) | 2 |
| 3 | `Binary` | `u8` operator: 0 `!=`, 1 `==`, 2 `>`, 3 `>=`, 4 `<`, 5 `<=`, 6 `-`, 7 `/`, 8 `*`, 9 `+`; since 3.5: 10 `%`, 11 `&`, 12 `\|`, 13 `^`, 14 `<<`, 15 `>>`; since 4.9: 16 `===`, 17 `!==` | 2 |
| 4 | `LocalVariable` | `i32` stack slot | 5 |
| 5 | `LocalVariableSet` | `i32` stack slot | 5 |
| 6 | `StackPop` | `i32` stack size to keep | 5 |
| 7 | `Goto` | `i32` target | 5 |
| 8 | `GotoIfFalse` | `i32` target | 5 |
| 9 | `Call` | `i32` argument count | 5 |
| 10 | `Closure` | `i32` constant index (a function) | 5 |
| 11 | `UpvalueVariable` | `i32` upvalue index | 5 |
| 12 | `UpvalueVariableSet` | `i32` upvalue index | 5 |
| 13 | `Pop` | | 1 |
| 14 | `GotoIfFalseNoPop` | `i32` target | 5 |
| 15 | `CloseUpvalues` | `i32` stack slot | 5 |
| 16 | `NewInstance` | (the class object is on the stack) | 1 |
| 17 | `GetField` | `i32` field index | 5 |
| 18 | `SetField` | `i32` field index | 5 |
| 19 | `BindMethod` | | 1 |
| 20 | `NewList` | `i32` count | 5 |
| 21 | `NewMap` | `i32` count (pairs) | 5 |
| 22 | `Container` | `u8` operation (below) | 2 |
| 23 | `Format` | `i32` constant index (a string: a format specification, since 3.6) | 5 |
| 24 | `Enum` | `u8` operation: 0 `QualifiedName`, 1 `Name`, 2 `FromInt`, 3 `Tag`, 4 `ToInt` (since 4.5); `i32` constant index (a string: an enum descriptor, since 3.7) | 6 |
| 25 | `TypeTest` | `u8` operation: 0 `Is`, 1 `Name`, 2 `Tag` (since 4.5); `i32` constant index (a string: a type signature, since 3.8) | 6 |
| 26 | `TryBegin` | `i32` target: the handler (since 3.9) | 5 |
| 27 | `TryEnd` | (since 3.9) | 1 |
| 28 | `Error` | `u8` operation: 0 `New`, 1 `Panic`, 2 `Check`, 3 `Message`, 4 `Code`, 5 `Trace` (since 3.9), 6 `Assert` (since 4.23) | 2 |
| 29 | `NewClass` | `i32` constant index (a class) | 5 |
| 30 | `Method` | `i32` index in the table of the methods | 5 |
| 31 | `CallWithDefaults` | `i32` argument count; `i32` mask: bit i set for the parameter i left to its default value, its argument a placeholder (since 4.4; not 0, no bit beyond the arguments; never a native function) | 9 |
| 32 | `GotoIfArgument` | `i32` parameter (one of the first 32 of the function, not in a script); `i32` target: jumps when the call gave the argument of the parameter (since 4.4) | 9 |
| 33 | `Tuple` | `u8` operation: 0 `New`, 1 `Get`; `i32` operand: the number of values (at least 2) or the index of the element (since 4.6) | 6 |
| 34 | `Variant` | `u8` operation: 0 `New`, 1 `Name`; `i32` the index of a variant; `i32` constant index (a string: the descriptor of an enum with data) (since 4.7) | 10 |
| 35 | `Derive` | `u8` operation: 0 `Equals`, 1 `Compare`, 2 `Hash`, 3 `Text`; `i32` the number of fields (since 4.9) | 6 |
| 36 | `Generator` | `u8` operation: 0 `Start`, 1 `Yield`, 2 `HasNext`, 3 `Next`, 4 `Close`, 5 `Map`, 6 `Filter`, 7 `Take`, 8 `ForNext` (since 4.16), 9 `Drop`, 10 `TakeWhile` (since 4.28); `i32` operand: for `Yield` the target of its closing (0: none), for `ForNext` the target when the generator has no more values, else 0 (since 4.14) | 6 |
| 37 | `Concat` | `i32` the number of values (at least 1): strings, or none, bool, int or real by their text (like `Format` with the empty specification), replaced by the string of their texts in order: an interpolated string (since 4.15) | 5 |
| 38 | `ForRange` | `i32` slot, `i32` target: the step of a `for` over `range`. The slot holds the next value, the slot after it the number of values left (counting the one of the iteration that ends), the one after that the step (ints). Drops the slots from slot + 3 (closing their upvalues); the number left decreases by 1; when it is still positive, the value advances by the step and is pushed (the variable of the next iteration), and the code goes on at the target; else at the next instruction (since 4.16) | 9 |
| 39 | `BinaryInt` | `u8` operator, as `Binary`: one of `+ - * / % & \| ^ << >>` and the comparisons; both operands are ints (the compiler knows their types and the VM does not test them) (since 4.16) | 2 |
| 40 | `BinaryReal` | `u8` operator: one of `+ - * / %` and the comparisons; both operands are reals (since 4.16) | 2 |
| 41 | `BinaryIntConstant` | `u8` operator as `BinaryInt`, `i32` index of an int constant: the right operand (the left one on the stack is replaced by the result) (since 4.16) | 6 |
| 42 | `BinaryRealConstant` | `u8` operator as `BinaryReal`, `i32` index of a real constant (since 4.16) | 6 |
| 43 | `UnaryInt` | `u8` operator, as `Unary`: `-` or `~` of an int (since 4.16) | 2 |
| 44 | `UnaryReal` | `u8` operator: `-` of a real (since 4.16) | 2 |
| 45 | `JumpIfNotInt` | `u8` comparison (`== != < <= > >=`, the codes of `Binary`), `i32` target: pops two ints and jumps when the comparison of them is false (the condition of an `if` or a loop) (since 4.16) | 6 |
| 46 | `JumpIfNotReal` | the same for two reals (since 4.16) | 6 |
| 47 | `LocalVariableStore` | `i32` slot: pops the value on top of the stack into the slot (an assignment used as a statement: `LocalVariableSet` and `Pop`) (since 4.16) | 5 |
| 48 | `IncrementLocal` | `i32` slot, `i32` amount: adds the amount to the int in the slot, nothing on the stack (`i = i + 1`, `i -= 2` as statements; an overflow is the error of `i + k` or `i - k`) (since 4.16) | 9 |

The operations of `Container` take the container below their operands and leave one value (none for the
operations without a result), except `CheckVersion`: 0 `Index` (container, index → element), 1 `IndexSet` (container,
index, value → value), 2 `Length`, 3 `Push` (list, value), 4 `Pop`, 5 `Insert` (list, index, value), 6 `RemoveAt`
(list, index), 7 `Contains`, 8 `IndexOf`, 9 `Clear`, 10 `Get` (map, key, default), 11 `Remove` (map, key), 12 `Keys`,
13 `Values`, 14 `Version` (container → int, changes with its length), 15 `CheckVersion` (container, version → nothing;
the runtime error E0511 when it changed), 16 `KeyAt` (container, position → element or key), 17 `ValueAt` (map,
position → value; since 4.22, `Index`, `Length`, `Version` (always 0), `CheckVersion` and `KeyAt` on bytes too, a
byte as an `int`); since 4.11 on the sets, deques and heaps too: 18 `Add` (set, value → bool), 19 `PushFront`
(deque, value), 20 `PopFront` (deque → element), 21 `Peek` (heap → smallest element), 22 `ToList` (set → its
elements, heap → its elements sorted), 23 `Union`, 24 `Intersection`, 25 `Difference` (set, set → new set), 26
`GetOrInsert` (map, key, default → value), 27 `ToSet`, 28 `ToDeque`, 29 `ToHeap` (list → new container: the literals and
the empty values of these types are lists converted); since 4.13 30 `Sort` (list → none: sorted in place,
stable, by the order of `<`, also `compare` of a class), 31 `SortWith` (list, function `(T, T) -> int` → none: sorted in
place, stable, an element before another when the function gives a negative number), 32 `SortByKeys` (list, keys →
none: a list of keys as long, one per element, sorted together by the order of the keys), 33 `Reverse` (list or deque →
none), 34 `Slice` (list, start, end → new list), 35 `Min`, 36 `Max` (list, deque or set → element; empty: E0509), 37
`Sum` (list, deque or set, zero → the sum of the elements, `zero` when empty; E0501 for an `int` overflow), 38 `Join`
(list, deque or set, separator → string, the text of the elements as `io::print` writes them), 39 `Counts` (list,
deque or set → new map from each element to its number), 40 `Items` (map → new list of `(key, value)` tuples), 41
`Range` (start, end, step: `int`s, not a container → new list of the ints from start, by step, before end; a step of
0: E0505), 42 `RangeLength` (start, end, step → `int`, the number of elements of the same range); `ToList` also copies
a list or a deque into a new list. Since 4.28: 43 `Copy` (container → new container of the same kind), 44 `First`,
45 `Last` (list, deque or set → element, `none` when empty), 46 `Take`, 47 `Drop` (list, deque or set, count → new list of
the first elements, of the others; a negative count: E0505), 48 `AddAll` (list, deque or set, list → none; map, map →
none), 49 `RemovePositions` (container, list of positions → the number of elements removed), 50 `LastIndexOf` (list,
value), 51 `BinarySearch` (sorted list, value → position of the first equal element, -1), 52 `InsertionIndex` (sorted list,
value → position after the elements not greater), 53 `Fill` (list, value → none), 54 `Swap` (list, index, index → none),
55 `Zip` (list, list → new list of the pairs), 56 `Flatten` (list of lists → new list), 57 `GroupAdd` (map of lists, key,
element → none: the element at the end of the list of the key, made when missing), 58 `Chunked` (list, size), 59
`Windowed` (list, size, step → new list of lists), 60 `MinBy`, 61 `MaxBy` (list, deque or set, list of a key per element →
element; empty: E0509), 62 `Average` (list, deque or set of numbers → `real`; empty: E0509), 63 `ToMap` (list of pairs → new
map), 64 `PeekFront` (deque → first element), 65 `SymmetricDifference` (set, set → new set), 66 `IsSubset`, 67 `IsDisjoint`
(set, set → bool); `Remove` also removes a value from a list or a deque, `Peek` also gives the last element of a deque. `Push` and `Pop` also work on a deque and a heap (the smallest
element), `Index` and `IndexSet` on a deque, `Contains` and `Remove` on a set, `Contains` on a deque. The VM checks the
kinds of the operands (a list operation on a map, an index that is not an `int`, a key that is not an `int`, `bool` or
`string`: corrupted binary). `==` and `!=` (`Binary`) compare lists, deques, maps and sets by content.

`Format` (interpolated strings) replaces the value on top of the stack (a `none`, `bool`, `int`, `real` or
`string`) with its text formatted by the specification of its string constant, with the grammar of
[grammar.md](grammar.md) (`>8.2`; empty: the text of `io::println`). The verifier rejects a constant that is not a
string or a specification that is not valid; that it applies to the type of the value is checked by the compiler (a
value it does not apply to is a runtime error, E0505).

`Enum` works on the value of an enum, an `int` in the VM, with the descriptor of the enum in its string constant:
its name, since 4.5 a line `@id` with the unique name of the enum (told apart from the enums of other modules with the
same name), then one line `Member=value` per member (`Color\n@Color\nRed=0\nGreen=5`; names and values all different,
at least one member). `QualifiedName` replaces the int with `Color::Red`, `Name` with `Red`, `FromInt` keeps it and
stops the program with E0505 when it is not a value of the enum (`Color::fromInt(7)`). The values of an enum
carry their enum, a tag in the value (an int of the VM is 16 bytes with its kind, the tag in the padding): `Tag` tags
the int (the compiler writes it after every constant of an enum type), `FromInt` tags it too, `ToInt` removes the tag
(`c.toInt()`). `==` and `!=` between an int and the value of an enum, or between the values of two enums, give `false`
and `true`; `Format` writes a tagged int by its name (`Color::Red`), also in a union or a type parameter. The verifier
rejects an operation out of range and a constant that is not a valid descriptor.

`TypeTest` tests the type of the value on top of the stack against the type of its string constant (a signature,
see above): `Is` replaces the value with a `bool` (`x is int`), `Name` with the structure of the member of the union
type whose value it is (`typeof(x)` of a union: `"int"`). The value knows its kind, for an instance its class, for an
int its enum, for a list, a map or a function its type tag: `Tag` (since 4.5) gives a list, a map or a
function of the kind of the type that tag (other values are left as they are; a function is copied with the tag, a
container is tagged in place), written by the compiler where the value goes into a union that has other members of its
kind (`list<int>` into `list<int> | list<string>`). `Is` and `Name` compare the tag when the value has one; the compiler
accepts only unions whose members these tell apart (not two of a kind when one mentions a type parameter, E0317).
`Tag` also tags an instance of a class (in place, only with a type of its class or of one of its base classes,
and never with a type of a class farther from its own than the one of its tag: the tag keeps the most specific type)
and a value of an enum with data (in place; the value of a variant without data, made once, is copied once per type).
`Is` and `Name` of a class type with type arguments (none of them a type parameter) match the signatures of the class
constant of the instance with what is known: its tag (a type of its class or of a base class) gives types to the type
parameters of its class, then the type tested must match the class seen as the tested class with them (a type
parameter that nothing gave matches any type: the compiler tests only what the tag or the class determines, E0350);
of an enum with data, the type arguments of the tag when the value has one. The verifier rejects an operation out of range and a
constant that is not a valid signature. Since 3.8 `==` and `!=` between values of different kinds give `false` and
`true` (the members of a union).

`Tuple`: `New n` replaces the `n` values on top of the stack (at least 2) with a tuple of them, in order; `Get i`
replaces the tuple on top of the stack with its element `i`. A tuple is immutable; `==`, `!=` and the order compare
its elements, a tuple of keys is a key of a map, `TypeTest` checks its elements (and `Tag` tags them). The
verifier rejects an operation out of range, `New` with fewer than 2 values and a negative operand; `Get` on a value that
is not a tuple, or out of it, is a corrupted file at run time.

`Variant` works on the values of an enum with data, with the descriptor of the enum in its string constant: the
descriptor of `Enum` (its name, the line `@id`) with a line per variant instead of the members: the name of the variant
alone when it has no fields, with the number of its fields in parentheses when they are by position, with their names
in braces when they are by name (`Shape\n@Shape\nEmpty\nCircle(1)\nRect{width,height}`; names all different, 1 to 255
fields). `New v` replaces the fields of the variant `v` on top of the stack (as many as the descriptor gives it, in
order; none for a variant without data) with a value of the variant: an immutable object with the enum, the variant and
the fields (the values of a variant without data are made once by the VM); `Get` of `Tuple` reads a field by its index.
`Name` replaces the value on top of the stack with the name of its variant (the variant operand is not used). `==` and
`!=` compare the enum, the variant, then the fields; a value whose fields are keys is a key of a map; `TypeTest` checks
the enum, and the variant for the type of a variant; `Format` writes it like its declaration
(`Shape::Rect { width: 2, height: 3 }`). The verifier rejects an operation out of range, a constant that is not the
descriptor of an enum with data (and the descriptor of an enum with data in `Enum`) and a variant out of the descriptor;
`Name` on a value that is not of an enum with data is a corrupted file at run time.

`Derive` is the body of a method generated by `#[derive(...)]`, on the first `n` fields of the instance (the
fields of the class that declares the method, the ones of its base classes first): `Equals` replaces the instance and
another value with whether they are instances of the same class whose fields are equal; `Compare` replaces them with
-1, 0 or 1 (the first different field decides); `Hash` replaces the instance with the hash of its fields (an `int`);
`Text` replaces it with `Point(x: 1, y: 2)` (the name of the class of the instance). The fields are compared, hashed and
printed as `==`, `<`, the keys of the maps and `Format` do: through the methods of their classes. On a value that is
not an instance with `n` fields it is a corrupted file at run time.

The operators `==`, `!=`, `<`, `<=`, `>`, `>=` of `Binary` on instances (and on tuples and values of an enum with
data that hold some), `Format`, the operations of the maps and `contains`/`indexOf` of the lists call the methods of the
contracts of the class of the instance, from its class constant (`equals` only with an instance of the class of its
`other`; without `equals`, `==` is the identity); a class of the host by the methods `equals`, `compare`, `hash` and
`toString` of the constraints it declares. `===` and `!==` are true for the same object (two `none` are the same; values
of other kinds never are). A runtime error in such a method goes through the instruction, which a handler can catch.
The keys of a map are found by their hash: the VM hashes the ints, booleans, strings, tuples and values of an enum with
data itself, and calls `hash` for an instance.

`TryBegin` registers a handler of runtime errors that starts at its target, in the same function, until the
matching `TryEnd` removes it. When a runtime error that a program can catch happens (all but E0503, E0504 and
E0507, see [errors.md](errors.md)) and the innermost handler was registered by the code that is running (not by a host
that called it), the frames above the one of the handler are dropped, the stack goes back to its height at
`TryBegin` (the upvalues of the dropped slots are closed), the handler is removed, the error is pushed as an `error`
value and the handler runs. The type signature of `error` is `error`.

`Error` works on the `error` values: `New` replaces a message and a code (strings, the code on top; `""` for no
code) with a new error, whose stack trace is the one of the instruction; `Panic` takes a string (a new runtime error
E0513 with that message) or an error (raised again with its code, message and stack trace) and stops with it, which a
handler can catch: nothing follows it; `Assert` takes a string and stops with the runtime error E0527 (a failed
`assert(...)`) with that message, like `Panic`; `Check` pushes whether the value on top is an error, keeping it (the `?`
operator); `Message`, `Code` and `Trace` replace an error with one of its strings. The VM checks the kinds of the
values (a corrupted file stops as a corrupted binary).

`Generator` runs the generators. A generator function is an ordinary function whose code starts with `Start`,
after the code of the default values of its parameters: `Start` turns the frame of the call (the function and its
arguments, the only values on its stack, with no handler) into a new suspended generator, and returns it to the caller
as `Return` would; the body goes on after `Start` when a value is asked for. `Yield` (in the code of a generator only)
takes the value on top of the stack, saves the frame (its values, the place after the instruction, its handlers of
runtime errors, the upvalues that point into it, which keep their values in the generator while it waits) and returns
to the instruction that resumed the generator, which runs again and finds the value. `HasNext` replaces a generator
with whether it has a value (running it up to its next `Yield` or its end when none waits), `Next` with that value
(E0514 at the end), `Close` with `none`: a generator that waits at a `Yield` whose operand is not 0 goes on at that
target with the stack below the value given (the code there runs the `finally` blocks around the `Yield` and returns),
then it is over; `Close` of a generator that has ended or not started only ends it, and closing a `Map`, `Filter` or
`Take` closes its source. The `Return` of a generator ends it (its value is dropped). `Map` and `Filter` replace a
generator and a function (`(T) -> U`, `(T) -> bool`) with a new generator that asks the first one for its values and
gives them through the function; `Take` replaces a generator and an `int` (E0505 when negative) with one that gives at
most that many. A generator asked for a value, or closed, by its own body (also through a `Map`...) is E0515; a runtime
error in its body ends it and goes to the instruction that resumed it (the frame of the generator stays in the trace).
The value of a generator has the type signature `generator<T>` (the type of its values; the VM does not keep it: `Is`
of `TypeTest` checks only that it is a generator). The verifier rejects an operation out of range, `Start` and `Yield`
outside of a function, `Start` with other values than the arguments on the stack or with a handler, and a `Yield`
target that is not the start of an instruction; it follows the target with the stack below the value. `ForNext`
is `HasNext`, `GotoIfFalse` and `Next` of a `for` loop in one: the generator on top of the stack is replaced by its next
value, or, when it has none, popped, and the code goes on at the target (the verifier follows it one value lower).

## Debug information

Without debug information (flag bit 0 clear, `ikizamac --no-debug-info`) the line and span tables, the source names and
the debug information of the functions are absent: the program runs the same, but run-time errors have no position and
a debugger sees no names. With it, the line of every instruction and the source range of the instructions that can fail
(operators, calls) give the position and the stack trace of run-time errors.

Since 4.17, after the span table, each function has what a debugger needs (`Function::DebugInfo`):

| Field | Type | Content |
|---|---|---|
| id | `string` | the identity of the function across two compilations of the same program: the ids of the enclosing functions and its own name, separated by `/` (`area`, `Point::length`, `main/<lambda>`; the second function with the same id adds `#2`); empty for the script |
| upvalue names | | `u32` count, 0 or the number of upvalues, then a `string` per upvalue: the name of the variable it captures |
| locals | | `u32` count, then for each named slot of the frame (a parameter, a variable, a constant, a function declared in a block) `string` name, `i32` slot, `i32` start and `i32` end (the code offsets of its first instruction alive and of the one after its last; `start <= end <= code size`), `string` type (a signature, as the return type); sorted by start. Slots are reused by later locals; two locals of a slot never overlap. The hidden slots of the compiler are not named |
| statements | | `u32` count, then for each statement with code `i32` code offset of its first instruction (the innermost statement that starts there), `i32` line (0-based), `i32` start, `i32` end (UTF-16 offsets in the source) and `i32` file id of the statement; offsets strictly increasing, below the code size. A debugger stops at these instructions. The value of a short anonymous function (`(x) => x + 1`) and the last expression of a script, its value, count as statements |

`ikizama-dev disasm --debug-info` prints them.

## Verification

After reading the structure, `BytecodeReader` runs `BytecodeVerifier` (`bytecodeverifier.h`) on the script and,
recursively, on every function in its constant pools (called or not). A program that passes is safe to run: the
virtual machine does not repeat these checks. The verifier rejects:

- an empty code, an unknown opcode, an instruction cut by the end of the code, a code that does not end with
  `Return`;
- a jump target that is not the start of an instruction;
- a constant index out of range, `Constant` on a function or a class, `Closure` on a constant that is not a function,
  `NewClass` on a constant that is not a class (or with fewer functions on the stack than its methods), a negative
  field or method index;
- an operator of `Unary`/`Binary` out of range, a negative argument count;
- an upvalue index not lower than the number of upvalues of the function (the script has none);
- a stack that is too low for an instruction, a local slot not lower than the height of the stack, a `StackPop` or
  `CloseUpvalues` height above it, a `Closure` whose function captures a local slot not on the stack or an upvalue
  that the enclosing function does not have;
- a stack height that depends on the path: the height before each instruction (relative to the frame, where the
  arguments are the first slots) is computed by abstract interpretation from the entry point and must be the same
  on every path. Unreachable code is decoded but not interpreted;
- An operation of `Error` out of range, a `TryBegin` whose target is not the start of an instruction, handlers
  of runtime errors that depend on the path: the handlers registered before each instruction (the stack heights of
  their `TryBegin`) are interpreted with the heights and must be the same on every path; a `TryEnd` without a
  handler, a `Return` with a handler still registered, a stack below the height of the innermost handler. A handler
  starts at the height of its `TryBegin` plus one (the error), with the handlers outside of it.
- An operator that the typed instruction does not have (`BinaryReal ^`, `UnaryReal ~`, `JumpIfNotInt +`), a
  constant of `BinaryIntConstant`/`BinaryRealConstant` that is not an int/a real, a `LocalVariableStore` slot not
  below the value it pops, `ForRange` slots above the stack; `ForRange` goes on at its target with one more value
  than after it.

The highest of these heights is the most values that a frame of the function has on the stack: the verifier records
it in the function (`Function::maxStackHeight()`, not part of the file), and the virtual machine gives each frame
that room when it enters it, so that its instructions push without checking. The output of the compiler that was
not verified (a program compiled and run in one process) is verified by `VirtualMachine::interpret()`.

The typed instructions (`BinaryInt` to `IncrementLocal`, `ForRange`) are not checked at run time either: they
never dereference their operands, so a corrupted file that gives them other values gets numbers made of their bits
(a wrong result, never a crash), and an overflow or a division by zero goes through the general operation.

Not verified, because the virtual machine checks them at run time: the types of the values (an operator on
values of the wrong type gives `none`; a condition that is not a `bool`, or an upvalue whose stack slot was
removed without closing it, stops the program as a corrupted binary), the callee and the number of arguments of
a call (E0503), also of a native function; the object and the index of `GetField`/`SetField` (a value that is not an
instance, or an index out of its fields, stops the program as a corrupted binary), and the same for `NewInstance` on a
value that is not a class object and `Method` on a value that is not an instance or with an index out of its table.

`NewClass` replaces the functions of the methods on top of the stack (one per name of the class constant, in its
order) with the class object of the class, made once by the script (or the library) that declares it and kept in a
top-level variable. `NewInstance` replaces the class object on top of the stack with a new instance of it, with all its
fields `none`; `Method` pushes, below the instance on top of the stack, the function with the given index in the table
of the class of the instance (dynamic dispatch: the overrides of the subclasses), ready for the arguments and `Call`.
`TypeTest` of a class is true for an instance of the class or of one of its subclasses (the bases of the constant).
`GetField` replaces the instance on top of the stack with a field; `SetField` stores the value on top in a field of the instance below it and leaves the value;
`BindMethod` replaces a function and an instance (on top) with the function bound to the instance, which `Call` calls
with the instance as first argument. The arguments of a native function are checked against its type before the
call (a corrupted file stops as a corrupted binary).

`CallWithDefaults` is `Call` for a function of the program whose call leaves some arguments to their default
values (a placeholder `none` in their place): the mask goes with the frame of the called function (shifted by one for
a bound method), and `GotoIfArgument i target` in its prologue skips the code of the default value of the parameter i
when the call gave its argument (`GotoIfArgument i end; <value>; LocalVariableSet i; Pop; end:`); a `Call` gives every
argument. On a native function `CallWithDefaults` stops as a corrupted binary (the compiler passes the default values
of the native functions as constants).

The error names the function and its offset is the position of the instruction in the file, e.g.
`invalid code in function 'f': Pop needs 1 value(s) on the stack, there are 0`.

## Tests

- `tests/core/common/bytecodetests.cpp`: round trips of every part of a function, determinism, invalid headers
  and payloads, truncation at every length.
- `tests/core/common/bytecodeverifiertests.cpp`: every rule of the verifier. The output of the compiler is
  verified for every program of the test suite (`runner.cpp`).
- `tests/core/vm/bytecoderobustnesstests.cpp`: compiled programs truncated at every length and corrupted with
  random bytes (fixed seed, checksum updated), random code: always refused or run to a clean end, with a step
  limit (`VirtualMachine::setStepLimit`) for the programs that no longer end. Run under ASan/UBSan by the CI.
- Every program of `tests/programs` also runs from its `.ikb` form (`_roundtrip` variant): written, read back,
  compared by disassembly and run.
- Reference files: `tests/programs/bytecode/*.ikb`, checked in. On every platform the compiler must produce
  exactly these bytes and the VM must run them; regenerate them with `IKIZAMA_BLESS=1` when the compiler output or
  `IKIZAMA_VERSION` changes.
- Between the platforms: the CI compiles the programs of `tests/programs`, the examples and those of the GUI on Linux x64,
  runs these files on Windows, macOS and Linux ARM64, and checks that the compiler there writes the same bytes
  (`tools/crossplatform.py`).
