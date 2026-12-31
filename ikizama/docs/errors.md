# Error catalog

Every Ikizama diagnostic has a code: `E0xxx` for errors, `W0xxx` for warnings. The code is
shown in the header, `error[E0200]: undefined variable `y``, and it is stable: messages may improve, the meaning of a code does not change.

Every code is produced by at least one test (`ErrorCatalogTests`, `tests/programs/errorcatalogtests.cpp`): a new code
comes with a program in `tests/programs` (or a C++ test when no program can produce it). A code that is no longer
produced keeps its section, which begins with "No longer reported" or "Reserved".

Internal compiler errors (bugs of the implementation, never caused by the program) have no code. They stop
the compilation and look like this (the development executable exits with code 101 instead of 1):

```text
error: internal compiler error: invalid binary operator
 --> <input>:2:6
  |
2 | true and false;
  |      ^^^ while compiling this
  |
  = note: this is a bug in the Ikizama compiler, not in the program: please report it
  = note: phase: type checking
```

Ranges:

| Codes         | Stage                                 |
|---------------|---------------------------------------|
| `E0001–E0099` | scanner (lexical)                     |
| `E0100–E0199` | parser (syntax)                       |
| `E0200–E0299` | names and declarations                |
| `E0300–E0399` | types                                 |
| `E0400–E0499` | `return`                              |
| `E0500–E0599` | runtime errors                        |
| `E0600–E0699` | linking to the compiled libraries     |
| `E0700–E0799` | changes applied to a running program (edit and continue) |
| `W0001–W0999` | warnings, see [Warnings](#warnings) |

One compilation reports all the independent errors. The parser skips to the next statement after a syntax
error; the compiler runs only on a program without syntax errors and goes on after each error, also inside
functions and blocks. An expression with an error, or a variable whose declaration has an error, is not
checked further, so each problem is reported once (no cascades of follow-up errors).

## Fixes

A diagnostic can carry one or more **fixes**: changes of the text that the tools apply, shown after the help as the
lines before and after:

```text
error[E0200]: undefined variable `cuont`
 --> main.iki:3:13
  |
3 | io::println(cuont);
  |             ^^^^^ not found in this scope
  |
  = help: did you mean `count`?
  = fix: change to `count`
  |
3 - io::println(cuont);
3 + io::println(count);
```

A fix is **safe** when it only writes what the program surely means: `ikizamac --fix` and "fix all" of the editors apply it
without asking. The others are marked `(to review)`: they are one of several answers, or they could hide a mistake; only
`--fix-unsafe`, or who chooses them in the editor, applies them. A name is changed safely when it has at least four
characters, differs by one edit or only in the case of its letters, not in its digits, and no other name is as close.

| Codes | Fix | |
|---|---|---|
| `E0015`, `E0016`, `E0132`, `E0133`, `E0134`, `E0135`, `E0136` | the same thing as it is written in Ikizama | safe; to review when it can mean more than one thing |
| `E0100` | the missing `;` | safe |
| `E0100` | the missing `)` or `]` | to review: where it goes is a guess |
| `E0100` | the comma after the last argument or parameter, removed | safe |
| `E0116` | the type of a field whose value is a literal | safe |
| `E0107`, `E0200`, `E0207`, `E0214`, `E0216`, `E0228`, `E0233`, `E0242`, `E0244`, `E0255`, `E0260`, `E0264`, `E0267`, `E0333` | the close name ("did you mean") | safe when it is certain, as above |
| `E0200`, `E0207`, `E0216` | the name in Ikizama of a value, a type, a function or a method of other languages: `null`, `String`, `len(x)`, `xs.append(x)` | safe; to review for the ones that differ in something |
| `E0200` | `[]` or `{}` for a container called as a constructor, where its type is known: `list<int>()`, `Set()` | safe |
| `E0200` | `import io;` for a library that is not imported; `io::println` for `print` and `println` | safe; to review where the name could be another one |
| `E0200`, `E0209`, `E0215`, `E0225` | `::` for the `.` after a library, a namespace, a class or an enum | safe |
| `E0200` | `this.x`, `Point::x` for a member of the class written by its name alone | safe |
| `E0207` | a static member through the class that declares it | to review |
| `E0212` | `export` in the module of a private name | to review |
| `E0232`, `E0233` | `override` added or removed | to review |
| `E0250` | `import name;` for a compiled library imported by its file | safe |
| `E0300`, `E0321`, `E0401`, `E0407` | `x.toReal()` where a `real` is expected; `4` for `4.0` where an `int` is | safe (to review when the int comes from a division) |
| `E0300`, `E0321`, `E0401`, `E0407` | `x.round()`, `x.trunc()`, and `toInt()`, `toString()` of an enum | to review |
| `E0300`, `E0302`, `E0313`, `E0321`, `E0401`, `E0407` | `()` after a method that is not called, where its result is what is expected | safe |
| `E0301`, `W0005` | `==` for an `=` in a condition | to review |
| `E0302` | an int literal written as a real | safe |
| `E0302` | `==` and `!=` for `===` and `!==` between values that have no identity | safe |
| `E0302` | `x.toReal()` of an int operand | to review |
| `E0304` | `getOrNone(key)` for the `get(key)` of a map without the default value | to review |
| `E0307` | the values given to `io::println`, which prints one, as one text: `io::println($"total: {n}")` | to review |
| `E0341` | the arms that a `match` leaves out, to be completed | to review |
| `W0001`, `W0002`, `W0003` | `_` before an unused name | to review: it silences the warning |
| `W0007` | `const` for a `var` never assigned again | safe |
| `W0008` | an unused label removed | safe |
| `W0011` | a redundant `public` removed | safe |

## Scanner

### E0001 — invalid character

A character that is not part of the language, outside strings and comments.

```
var x : int = 4 @ 2;    // '@' is not an operator
```

### E0002 — unterminated string

A string without its closing quote before the end of the line. Strings cannot span several lines: a line
break inside a string is written `\n`, or the string is a multi-line one (`"""`). A multi-line string without its
closing quotes at the start of a line is this error too, shown on its opening quotes.

```
io::print('hello);
```

### E0003 — number literal out of range

An integer above `9223372036854775807` or a real that cannot be represented. The minimum `int` is
written `-9223372036854775807 - 1`. It is the same in every base: a hexadecimal literal is never the bits of a
negative int, and the message says how to write that int.

```
var x : int = 9223372036854775808;
const mask = 0xffffffffffffffff;   // -0x1
```

### E0004 — unknown escape sequence

A backslash in a string followed by a character that is not an escape. The escapes are `\n` (line
feed), `\r` (carriage return), `\t` (tab), `\\`, `\'`, `\"` and `\u{...}`. A raw string (`r"..."`) has none.

```
io::print('C:\data');    // write 'C:\\data', or r'C:\data'
```

### E0005 — single `}` in an interpolated string

In the text of an interpolated string a brace is written twice: `{{` for `{`, `}}` for `}`; a single `{`
starts a placeholder, a single `}` is this error.

```
const text = $"a } b";       // write $"a }} b"
```

### E0006 — invalid Unicode escape

`\u{...}` writes a character by its code point: 1 to 6 hexadecimal digits between braces, a Unicode scalar value
(at most `10FFFF`, not a surrogate `D800`-`DFFF`).

```
const smile = "\u{1F600}";
const bad = "\u1F600";       // the braces are required
const big = "\u{110000}";    // above 10FFFF
```

### E0007 — unterminated block comment

A `/*` without its `*/`. Block comments nest: each `/*` inside one needs its own `*/`.

```
/* outer
   /* nested */
```

### E0008 — layout of a multi-line string

The text of a multi-line string starts on the line after the opening `"""` (only spaces can follow them), and
every line of it has at least the indentation of the closing `"""` (spaces and tabs alike), which is removed from
every line.

```
const text = """ first     // the text starts on the next line
    line
  less               // less indented than the closing quotes
    """;
```

### E0009 — not a byte

A bytes literal (`b"..."`) holds ASCII characters and the escapes `\n`, `\r`, `\t`, `\\`, `\'`, `\"` and
`\xNN`: a character that is not ASCII, or a Unicode escape `\u{...}`, is not one byte. The bytes of a text in UTF-8 are
`"...".toBytes()`.

```
const ok = b"GIF89a\x00\xff";
const accent = b"café";       // `é` is two bytes in UTF-8: b"caf\xc3\xa9", or "café".toBytes()
const letter = b"\u{41}";     // b"A", or b"\x41"
```

### E0010 — invalid byte escape

In a bytes literal `\x` is followed by exactly two hexadecimal digits, a byte from `\x00` to `\xff`.

```
const nul = b"\x00";
const short = b"\x0";         // two digits: b"\x00"
```

### E0011 — digit out of the base

A digit or a letter that the base of an int literal does not have: `0x` takes `0`-`9` and `a`-`f` (also `A`-`F`),
`0b` takes `0` and `1`, `0o` takes `0`-`7`. The letters and digits written after the prefix are all of the literal.

```
const flags = 0b102;
const mask = 0xfg;
```

### E0012 — prefix without digits

`0x`, `0b` or `0o` not followed by a digit.

```
const mask = 0x;             // 0x0
```

### E0013 — misplaced `_` in a number

In a number `_` separates two digits, one at a time: not at the start or at the end of the digits, nor next to the
`.` or to the prefix.

```
const count = 1__000;        // 1_000
const ratio = 1_.5;          // 1.5
const mask = 0x_ff;          // 0xff
```

### E0014 — leading zeros in an integer literal

A decimal int does not start with `0`: in C and in other languages `0755` is an octal number, 493. The octal
literals are written with `0o`. `0` alone and the reals (`0.5`) are not concerned.

```
const mode = 0755;           // 0o755, or 755
```

### E0015 — a comment or a string of another language

A comment that starts with `#` (Python, the shells, PHP), a directive of the preprocessor of C (`#include <stdio.h>`),
or a string between backticks (JavaScript, Go). The rest of the line, or the string, is read as what it is, so the
other errors of the file are reported too. An attribute, `#[deprecated]`, is not concerned.

```
# the total                  // the total
const text = `hi ${name}`;   // $"hi {name}"
```

### E0016 — a number with an exponent

`1e5` and `1.5e-3` are reals in most languages; in Ikizama a real is written in full, with a `_` between its digits where
it helps to read them. `"1e300".toReal()` reads a text with an exponent, and `$"{x:e}"` writes one.

```
const limit = 1e5;           // 100_000.0
const step = 1.5e-3;         // 0.0015
```

## Parser

### E0100 — syntax error

The code does not follow the grammar ([grammar.md](grammar.md)): a token is missing or unexpected. The
message says what was expected and what was found (`expected `;` after the variable declaration, found
keyword `var``); a missing token at the end of a line is reported right after the last token of that line,
and an unclosed `(` or `{` is shown too. After an error the parser resumes at the next statement and reports
the other errors as well. A keyword, or a word reserved for a future version of the language (`match`, `type`, ...,
see [grammar.md](grammar.md#keywords)), cannot be a name: the help says so and proposes another name.

```
var x : int = ;     // missing expression
var y : int = 1     // missing ';'
var type = 1;       // a reserved word: choose another name, for example `kind`
```

### E0101 — `else` on loops is not supported

No longer reported: loops have an `else` branch (run when the loop ends without `break`). The code
is not reused.

### E0102 — too many parameters or arguments

A function has at most 255 parameters and a call at most 255 arguments.

### E0103 — invalid left-hand side of assignment

Only a variable can be assigned. Often `=` was written instead of `==`.

```
a + 1 = 3;
```

### E0104 — code nested too deeply

More than 100 nested levels of parentheses, unary operators, call arguments, chained assignments
(`a = b = c`), blocks or types, or an expression that would need more than 256 levels of recursion to be
compiled. The compiler is recursive and such code would exhaust the native stack; split the code using
intermediate variables or functions. Chains of binary and logical operators (`a + b + c + ...`,
`a and b or c ...`) are not nesting: they are compiled with a loop and have no practical length limit.

### E0105 — classes are not supported yet

No longer reported: classes exist. The code is not reused.

### E0106 — `break` or `continue` outside of a loop

`break` and `continue` are allowed only in the body of a loop of the same function. A function declared
inside a loop is not part of it, and neither is the `else` of a loop: there they refer to an enclosing loop,
if any.

```
while (true) {
    fun f() {
        break;
    }
}
```

```text
error[E0106]: `break` outside of a loop
 --> errors/break_outside_loop.iki:6:9
  |
6 |         break;
  |         ^^^^^ cannot `break` outside of a loop
  |
  = note: a function body is not part of the loops around its declaration
```

### E0107 — undeclared label

`break @name` or `continue @name` without an enclosing loop labeled `@name` in the same function. The
loops around a function declaration are not visible in its body.

```text
error[E0107]: undeclared label `@colums`
 --> errors/label_undeclared.iki:6:15
  |
6 |         break @colums;
  |               ^^^^^^^ not a label of an enclosing loop
  |
  = help: did you mean `@columns`?
```

### E0108 — label already used by an enclosing loop

A loop nested in another one cannot have the same label (`break @outer` would be ambiguous for the reader).

```text
error[E0108]: label `@outer` already used by an enclosing loop
 --> errors/label_redeclared.iki:5:5
  |
4 | @outer: while (true) {
  | ------ first declared here
5 |     @outer: while (true) {
  |     ^^^^^^ label already in use
  |
  = help: give the inner loop a different label
```

### E0109 — namespace not at the top level

A `namespace` declared in a function or in a block. Namespaces are declared at the top level of the script
or in another namespace: their members live as long as the script.

```text
error[E0109]: a namespace can be declared only at the top level or inside a namespace
 --> errors/namespace_not_at_top_level.iki:5:5
  |
5 |     namespace inner {
  |     ^^^^^^^^^^^^^^^ not allowed here
```

### E0110 — statement in a namespace

A namespace contains only declarations (`fun`, `var`, `const`, `namespace`, and `use`): code that runs
belongs to the script.

```text
error[E0110]: only declarations are allowed in a namespace
  --> errors/namespace_not_at_top_level.iki:10:5
   |
10 |     println("code");
   |     ^^^^^^^^^^^^^^^^ not a `fun`, `var`, `const`, `namespace` or `use`
   |
   = help: move it out of the namespace
```

### E0111 — import after other declarations

`import` comes before every other declaration or statement of the file.

```text
error[E0111]: `import` must come before the other declarations of the file
 --> t.iki:1:12
  |
1 | var x = 1; import "util/log.iki";
  |            ^^^^^^ too late for an import
  |
  = help: move it to the beginning of the file
```

### E0112 — `export` not at the top level

`export` marks the declarations of the top level of a module; inside a namespace it is not needed: exporting
the namespace exports its members.

### E0113 — `use` not at the top level

`use` gives a name to a member of a namespace, a module or a library; like a namespace, it is allowed only at
the top level of a file or inside a namespace. In a function, write the qualified name.

```text
error[E0113]: `use` is allowed only at the top level of a file or inside a namespace
 --> use/use_in_function.iki:5:5
  |
5 |     use io::println;
  |     ^^^^^^^^^^^^^^^ not allowed here
  |
  = help: move it to the top level, or write the qualified name `io::println`
```

### E0114 — class not at the top level

A `class` declared in a function or in a block. Classes are declared at the top level of a file or in a
namespace, like namespaces: their methods live as long as the script.

```text
error[E0114]: a class can be declared only at the top level or inside a namespace
 --> classes/class_in_function.iki:3:5
  |
3 |     class Local {}
  |     ^^^^^^^^^^^ not allowed here
```

### E0115 — statement in a class

A class contains fields (`var`, `const`) and methods (`fun`) only, and a field declares one name (not a
pattern `var (a, b) = ...;`).

```text
error[E0115]: only fields and methods are allowed in a class
 --> classes/statement_in_class.iki:4:5
  |
4 |     x = 2;
  |     ^ not a `var`, a `const` or a `fun`
  |
  = help: declare a field with `var name : type;` and a method with `fun name() { ... }`
```

### E0116 — field without a type

The type of a field is part of the interface of its class: it is always written, also with a value. When the value is
a literal the fix writes its type.

```text
error[E0116]: a field needs a type
 --> classes/field_without_type.iki:3:9
  |
3 |     var x = 1;
  |         ^ no type
  |
  = help: declare it: `var x : int = ...;`
  = fix: write the type
  |
3 -     var x = 1;
3 +     var x : int = 1;
```

### E0117 — enum not at the top level

An enum is declared at the top level of a file or in a namespace, like a class, not in a function or a block.

### E0118 — `try` without `catch` or `finally`

A `try` block is followed by a `catch` block, a `finally` block or both.

```text
error[E0118]: `try` without `catch` or `finally`
 --> error_handling/try_without_handler.iki:5:2
  |
3 | try {
  | --- this `try` catches nothing
...
5 | }
  |  ^ expected `catch` or `finally`
```

### E0119 — misplaced modifier

The modifiers of the members of a class are `public`, `protected`, `private`, `override`, `abstract` and `static`:
each at most once, one visibility per member, `abstract` and `override` only on methods (not on `init`), `static`
not with them nor on `init`, never outside a class (the declarations of a module are exported with `export`);
`abstract` before a declaration only declares a class.

```
class A {
    public public var x : int;
}
public fun f() { }
```

### E0120 — body of an abstract method

An abstract method has no body (`abstract fun area() : real;`); the other methods have one.

```
abstract class Shape {
    abstract fun area() : real { return 0.0; }
}
```

### E0121 — positional argument after a named argument

The named arguments of a call come after the positional ones.

```
greet(times: 2, "Ana");             // greet("Ana", times: 2)
```

### E0122 — parameter without a default value after one with it

The parameters with a default value come after the other ones: a call gives the first ones in order.

```
fun f(a : int = 1, b : int) { }     // fun f(b : int, a : int = 1)
```

### E0123 — default value in an anonymous function

An anonymous function is a value of a function type, which is always called with all its arguments: its
parameters have no default values. Declare the function with `fun` and a name to give them.

```
const twice = (x : int = 1) => x * 2;
```

### E0124 — a tuple of one element

A tuple has at least two elements, and so has a tuple of names in a destructuring: a single value is written
without parentheses or comma (`(x)` is `x`).

```
const one = (1,);
const (a) = pair;
```

### E0125 — destructuring into something that is not a variable

`(a, b) = value` assigns existing variables (and `_`, which ignores an element), not fields or elements of a
container: assign the tuple to variables, then those to the fields.

```
(point.x, point.y) = (1, 2);    // const (x, y) = (1, 2); point.x = x; point.y = y;
```

### E0126 — a variant with no fields

A variant of an enum with data that has parentheses or braces has at least one field; a variant without data is
written with its name alone.

```
enum Shape { Empty(), Circle(real) }    // enum Shape { Empty, Circle(real) }
```

### E0127 — a member that does not belong in a component

In a tree of objects of a `.ikui` file ([ikui.md](../../gui/docs/ikui.md)): something that is neither a declaration
of the component, a property, a handler nor an object; a property given with `=`, a handler without its block or with a
`:`, a declaration in an object instead of the component, an object used as a value, an `init`; in a state or in a
transition, something that is not a property with its value.

```
component Panel : ui::Item {
    width = 100.0;               // width: 100.0;
    onClicked: { save(); }       // onClicked { save(); }
    target: ui::Item { }         // ui::Item { id: card; }  target: card;
}
```

### E0128 — a misplaced `id`

An object has one `id`, its first member; the component itself has none (it is `this`).

```
ui::Text {
    text: "a";
    id: label;      // first
}
```

### E0129 — `self` and `parent` in a tree of objects

In a tree of objects `self` is the object being described and `parent` the one around it: they cannot be declared as
names there, and the component has no `parent` in its own tree.

```
component Panel : ui::Item {
    width: parent.width;                                  // the component is the root: this.parent
    ui::Button { onClicked(parent) { } }                  // another name
}
```

### E0130 — a statement in a file of components

The top level of a `.ikui` file has only declarations; the statements go in the functions and in the handlers.

```
import ui;
start();                        // in a handler, or in the program that imports the file
component Panel : ui::Item { }
```

### E0131 — not available yet

No longer reported: `states`, `transitions` and `behavior` exist in a component. It was for a
construct whose syntax was decided but that did not exist yet. The code is not reused.

### E0132 — a declaration of another language

`let x = 1;`, `fn f()`, `def f():`, `struct Point { }`, `interface`, `class A extends B`, `constructor()`, `int x = 1;`,
`x := 1;`, .... The parser recognizes the declarations of the most used languages where the code could not be
Ikizama, says how the same thing is written, with a fix when it can write it, and goes on as if it had been written so: one
habit is one error, and the errors of the rest of the program are reported too.

The words of the other languages are not reserved: `var let = 1;` and `fun func() { }` are valid, and a name that the
program declares keeps its meaning.

```
let x = 1;                          // var x = 1;
fn area(w: int) -> int { }          // fun area(w: int) : int { }
class Circle extends Shape { }      // class Circle : Shape { }
```

### E0133 — a statement of another language

A condition or the header of a loop without parentheses, a block made by the indentation, `for (const x of xs)`,
`for i in 0..3`, `for (int i = 0; i < n; i++)`, `foreach`, `switch`, `do ... while`, `loop`, `unless`, `throw`, `except`,
`catch (Error e)`, `outer:` for the label `@outer:`, ... (as E0132).

```
if x > 1 { }                        // if (x > 1) { }
for (const x of xs) { }             // for (x in xs) { }
throw new Error("no");              // panic "no"; or: return error("no");
```

### E0134 — an expression of another language

`c ? a : b`, `new Point()`, `x => x * 2`, `|x| x * 2`, `lambda x: x * 2`, `f"{x}"`, `x as real`, `(string) x`,
`x instanceof T`, `a not in b`, `xs[1:2]`, `a <> b`, `println!("x")`, `&x`, ... (as E0132).

```
const s = n > 0 ? "yes" : "no";     // if (n > 0) "yes" else "no"
const p = new Point(1, 2);          // Point(1, 2)
```

### E0135 — an import of another language

`import { a } from "./m"`, `from m import a`, `use std::io;`, `package main;`, ...
(as E0132). A library is imported with `import io;`, a file with `import "file.iki";`, and `use io::println;` gives a
name of it.

```
import { area } from "./shapes";    // import "shapes.iki"; use shapes::area;
```

### E0136 — a type of another language

`int[]`, `[int]`, `[]int`, `list[int]`, `map[string]int`, `[string: int]`, `fn(int) -> int`, `(x: int) => int`, `&str`, ... (as E0132). The names of the types of other languages (`String`, `float`, `Vec`) are undefined types, E0200,
whose help and fix say the one of Ikizama.

```
const xs : int[] = [1];             // list<int>
const f : (int) => int = g;         // (int) -> int
```

## Names and declarations

### E0200 — undefined name

A variable or a function that is used but not declared in a visible scope. Variables are visible only
after their declaration; functions in their whole block. When a visible name is close enough (at most one
edit every three characters), the help suggests it: `did you mean `count`?`.

```
var z : int = y + 1;    // 'y' does not exist
```

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0200]: undefined variable `cout`
 --> diagnostics/undefined_name_suggestion.iki:6:17
  |
6 | var total = 1 + cout;
  |                 ^^^^ not found in this scope
  |
  = help: did you mean `count`?
```

### E0201 — name already defined

Two declarations with the same name in the same scope (variables, parameters and functions share one
namespace). The parameters and the body of a function are the same scope. A pattern of a `match` gives each
name once. The methods of an operator that a class implements (`add`, `multiplyRight`, ...) can have overloads,
each with operands of its own types: two with the same operand types, or overloads of an operator the class does not
implement, are this error.

```
var count : int = 1;
var count : int = 2;
fun f(a : int) { var a : int = 2; }
```

The compiler reports it as (from the tests in `tests/programs/errors`):

```text
error[E0201]: the name `x` is defined multiple times
 --> errors/compile_redefinitions.iki:6:5
  |
5 | var x : int = 1;
  |     - previous definition of the variable `x`
6 | var x : bool = true;
  |     ^ `x` redefined here
  |
  = note: variables, parameters and functions share one namespace in each scope
```

### E0202 — assignment to a function

A function declared with `fun` is not a variable: it cannot be reassigned. A variable of function type
can. Also the elements of a tuple, the fields of the value of an enum with data and the bytes of a `bytes`
value (`b[0] = 1`): the values are immutable, make another one.

```
fun f() {}
f = g;
```

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0202]: cannot assign to function `f`
 --> diagnostics/assign_to_function.iki:5:1
  |
4 | fun f(x : int) : int { return x; }
  |     - `f` is declared as a function here
5 | f = f;
  | ^ cannot assign to a function
  |
  = help: to reassign it, declare a variable of function type: `var f : (int) -> int = ...;`
```

### E0203 — function used before a variable it captures

A function that captures variables of its own block (also indirectly, through the functions it uses) can
be used only after the declaration of those variables (hoisting).

```
f();
var x : int = 1;
fun f() { io::println(x); }
```

The compiler reports it as (from the tests in `tests/programs/errors`):

```text
error[E0203]: function `f` cannot be used before the declaration of variable `x`
 --> errors/hoisting_use_before_captured_variable_transitive.iki:3:15
  |
3 | var a : int = f();
  |               ^ `f` used here
4 | var x : int = 1;
  |     - `x` is declared here
  |
  = note: `f` uses `g`, which captures `x`: their closures can be created only after that declaration
  = help: move the use after the declaration of `x`, or the declaration before the use
```

### E0204 — too many captured variables

A function can capture at most 255 variables of the functions that contain it.

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0204]: function `inner` captures more than 255 variables
   --> diagnostics/too_many_captured_variables.iki:517:15
    |
517 |         print(v255);
    |               ^^^^ one capture too many
    |
    = help: pass some values as parameters instead of capturing them
```

### E0205 — uninitialized variable

A variable whose type has no initial value (for example a function type) must be initialized in its
declaration.

```
var f : (int) -> int;
```

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0205]: variable `callback` of type `(int) -> bool` must be initialized
 --> diagnostics/uninitialized_function_variable.iki:4:5
  |
4 | var callback : (int) -> bool;
  |     ^^^^^^^^   ------------- function types have no default value
  |
  = help: initialize it with a function of type `(int) -> bool`
```

### E0206 — assignment to a constant

A constant declared with `const` cannot be assigned. Declare it with `var` to change its value. Also a
static constant of a class (`Point::ORIGIN = ...;`), and a `const` field outside the assignment that gives its value
(its value in the declaration, or the first assignment at the top level of the `init` of its class): again in `init`,
in a branch or a loop, in a method, in the `init` of a subclass, outside the class.

```text
error[E0206]: cannot assign to constant `limit`
 --> constants/assign_to_constant.iki:6:1
  |
4 | const limit : int = 10;
  |       ----- `limit` is declared as a constant here
...
6 | limit = 20;
  | ^^^^^ cannot assign to a constant
  |
  = help: to change its value, declare it with `var`
```

### E0207 — namespace has no member

`geo::are` where the namespace `geo` has no member `are`, with a suggestion when a member has a similar
name. A variable of a namespace is a member only after its declaration. `Point::x` where the class `Point` has no
static member `x`; the static members are not inherited (`Circle::count` for a `count` of its base class `Shape`: the
note names `Shape::count`).

```text
error[E0207]: namespace `geo` has no member `are`
  --> errors/namespace_no_member.iki:10:7
   |
10 | print(geo::are(2));
   |       ^^^^^^^^ not found in `geo`
   |
   = help: did you mean `geo::area`?
```

### E0208 — not a namespace

`x::y` where `x` is a variable, a constant or a function.

```text
error[E0208]: `size` is not a namespace
  --> errors/namespace_errors.iki:10:9
   |
 8 | var size = 1;
   |     ---- `size` is declared here
...
10 | println(size::x);
   |         ^^^^ not a namespace
   |
   = note: `::` reads a member of a namespace
```

### E0209 — namespace used as a value

A namespace is not a value: it cannot be printed, assigned, passed or called.

```text
error[E0209]: expected a value, found namespace `geo`
 --> errors/namespace_errors.iki:9:9
  |
9 | println(geo);
  |         ^^^ a namespace, not a value
  |
  = help: use one of its members: `geo::...`
```

### E0210 — module file not found

The file of an `import` cannot be read. The path is relative to the importing file.

```text
error[E0210]: cannot find the module `nowhere.iki`
 --> modules/missing_file/main.iki:4:8
  |
4 | import "nowhere.iki";
  |        ^^^^^^^^^^^^^ file not found
  |
  = note: the path is relative to the importing file: looked for `nowhere.iki`
```

### E0211 — import cycle

Modules that import each other, directly or through other modules: a module runs after the ones it imports,
so a cycle has no valid order. The error is reported at the import that closes the cycle.

```text
error[E0211]: import cycle: a.iki -> b.iki -> a.iki
 --> b.iki:1:8
  |
1 | import "a.iki";
  |        ^^^^^^^ imports a module that imports this one
```

Also for a file of a library made of several files (`ikizamac --lib geo a.iki b.iki`) that imports another of them:
they are one module, whose names are seen without importing them.

### E0212 — private member of a module

`module::name` where `name` is declared in the module without `export`.

```text
error[E0212]: `helper` is private to module `tools`
 --> modules/private_member/main.iki:5:9
  |
5 | println(tools::helper());
  |         ^^^^^^^^^^^^^ not exported
 ::: tools.iki:1:5
  |
1 | fun helper() : int {
  |     ------ `helper` is declared here
  |
  = help: mark the declaration with `export` to use it from other modules
```

### E0213 — file name not valid as a module name

The name of an imported module is its file name without extension, which must be a valid name (letters,
digits, `_`, not a keyword); otherwise `as` gives one.

```text
error[E0213]: the file name `my-module` is not a valid module name
 --> modules/invalid_module_name/main.iki:4:8
  |
4 | import "my-module.iki";
  |        ^^^^^^^^^^^^^^^ cannot be used as a name
  |
  = help: give the module a name: `import "my-module.iki" as name;`
```

### E0214 — unknown library

`import name;` without quotes imports a library: the standard library has `io`, `math`, `strings`, `fs`, `os`, ...
([stdlib.md](stdlib.md)); then a compiled library, `name.ikl` in the search path ([libraries.md](libraries.md):
a note lists the directories). A file is imported with its path in quotes.

```text
error[E0214]: unknown library `mth`
 --> stdlib/unknown_library.iki:2:8
  |
2 | import mth;
  |        ^^^ not a library
  |
  = note: to import a file, write its path in quotes: `import "mth.iki";`
  = help: did you mean `math`?
```

### E0215 — class used as a value

A class is a type and a constructor, not a value: it is called to create an instance.

```text
error[E0215]: the class `Point` is not a value
 --> classes/class_as_value.iki:3:9
  |
3 | var p = Point;
  |         ^^^^^ a class
  |
  = help: to create an instance, call it: `Point(...)`
```

### E0216 — no such member

`object.name` where the class of the object has no field or method `name`. The constructor `init` is not a
member: it is called through the class. Also a method that a list, a map, an enum or a basic type does not have
(`5.trim()`; the note says which basic types have it), a method of a library that the application left out of
the registry, or an element out of a tuple (`t.2` of a `(int, string)`). A field of an enum with data read
before `is` has told its variant (`s.width` of a `Shape`: the note says which variants have it), a field that the
variant does not have, or a field by position of a variant whose fields have names (and the other way round).

```text
error[E0216]: the class `Point` has no member `z`
 --> classes/no_member.iki:8:3
  |
8 | p.z = 3;
  |   ^ not a field or a method of `Point`
  |
  = help: did you mean `x`?
```

### E0217 — method without an instance

The function of a method used by its name (`Point::length`): a method is called on an instance, `p.length()` or
`this.length()`. The same for a field (`Point::x`): `::` reads only the static members of a class.

### E0218 — `this` outside of a method

`this` is the instance on which a method is called; it does not exist elsewhere.

```text
error[E0218]: `this` is only available in the methods of a class
 --> classes/this_outside_method.iki:2:9
  |
2 | var x = this;
  |         ^^^^ not in a method
```

### E0219 — field not initialized

A field of a class or function type (or of a type parameter of the class) has no default value: it needs a
value in its declaration or an assignment `this.field = ...;` at the beginning of `init`, before any other use of `this`
and any `return`. The check
is conservative: only the assignments at the top level of the body of `init` count. Also a `const` field without
a value that the `init` of its class does not assign at the top level of its body, before any `return`.

```text
error[E0219]: the field `action` of type `() -> none` is not initialized
 --> classes/field_not_initialized.iki:4:9
  |
4 |     var action : () -> none;
  |         ^^^^^^ no value and no default value
  |
  = note: the fields of class and function types and of type parameters have no default value: `init` assigns them before any other use of `this`
  = help: give it a value, or assign it in `init`: `fun init(...) { this.action = ...; }`
```

### E0220 — `this` used too early

`this` used in `init` (a method call, a closure, passing it to a function) while a field without default value is not
assigned yet, or in the value of a field (the values run before `init`). Assigning the instance itself to a field,
`this.next = this;`, is allowed.

In a component also a member used by its name in the value of a `const` or `var` field: a property, a signal, an
object of the tree, a method, or a field declared after it. The fields before it can be used. A value that reads a
property is a property too, which follows it: `property next : int = count + 1;`.

```text
error[E0220]: `this` is used before the field `owner` is assigned
 --> classes/this_before_fields.iki:9:9
  |
3 |     var owner : Person;
  |         ----- it has no default value
...
9 |         this.describe();
  |         ^^^^ used here
  |
  = help: assign the fields of class and function types at the beginning of `init`
```

### E0221 — class of the host without constructor

A class of an application that embeds Ikizama whose instances are only made by the functions of its library.

### E0222 — not a type

A name used as a type is a namespace, not a class, an enum or a type alias. The types are resolved before the
variables and the functions are declared: a variable or a function used as a type is an undefined type (E0200). So is a name after the type arguments that is not a variant of the generic enum (`Option<int>::Nothing`, `Box<int>::X`).

### E0223 — library not usable

`import name;` finds the file of a compiled library that cannot be used: not a valid `.ikl` file (truncated,
corrupted, another version of the format), a program instead of a library, or another library (`geo.ikl` that is the
library `shapes`). The note says which. Compile the library again.

### E0224 — library that imports itself

A library being compiled (`ikizamac --lib geo`) imports `geo`, its own name.

### E0225 — type used as a value

A type alias or an enum (use one of its values, `Color::Red`) used where a value is expected. To get the name of the type of a value use `typeof(value)`; the
constructor of a class is called through the name of the class, not through an alias.

```
typename Id = int;
const x = Id;            // a type, not a value
```

### E0226 — recursive type alias

A type alias that contains itself, directly or through other aliases. An alias is only another name of a type,
which must exist without it; a recursive structure is a class, whose fields can be of the class.

```
typename Tree = list<Tree>;      // class Tree { var children : list<Tree>; }
typename A = B;
typename B = map<string, A>;
```

### E0227 — two values of an enum with the same int

The values of an enum are different ints: a value without `=` is the previous one plus 1 (the first is 0), and
it can meet a value written with `=`.

```
enum Size { Small = 1, Big = 0, Huge }    // Huge is 1, like Small
```

### E0228 — unknown constraint

The constraint of a type parameter is `equatable`, `ordered`, `key`, `printable`, `numeric` or the
constraint of an operator (`add`, `subtract`, `multiply`, `divide`, `remainder`, `negate`); several are joined by
`+` (`<T : add + printable>`).

```
fun sort<T : sortable>(items : list<T>) : list<T> { return items; }
```

### E0229 — a method cannot have type parameters

No longer reported: a method can have type parameters (`fun map<U>(f : (T) -> U) : Box<U>`). Before, only
the functions declared with `fun` outside of a class were generic.

### E0230 — cannot extend

The base of a class is a class of the program, of a module or of a compiled library, or a class of the
host that the scripts can create (it has a constructor, which `super.init(...)` calls to make its data): not another
type (an enum, an alias of something else), nor a class of the host without constructor (its instances come only from
the functions of its library).

```
class A : int { }
```

### E0231 — class that extends itself

A class cannot be one of its own base classes, directly or through others.

```
class A : B { }
class B : A { }
```

### E0232 — override without `override`

A method with the name of a method of a base class replaces it: it is written `override fun` (or gets another name).
Also a method that overrides an overridable method of a class of the host that the class extends.

```
class Base { fun speak() { } }
class Derived : Base { fun speak() { } }
```

### E0233 — override of nothing

`override` on a method whose name is not a method of the base classes (often a typo: the help suggests the name).

```
class Base { fun speak() { } }
class Derived : Base { override fun speek() { } }
```

### E0234 — incompatible override

An override takes the same parameters as the method it replaces, returns the same type or a subclass of it, and is not
less visible; a private method cannot be overridden (rename the method, or make the other one `protected`). The
override of a method of a class of the host is public and has its type (as the class gives its type arguments).

```
class Base { fun size(n : int) : int { return n; } }
class Derived : Base { override fun size(n : real) : int { return 1; } }
```

### E0235 — name of an inherited member

A field cannot have the name of a member of a base class, a method cannot have the name of an inherited field. Nor of a property of a class of the host that the class extends (and a field not of one of its methods).

```
class Base { public var size : int; }
class Derived : Base { var size : int; }
```

### E0236 — misplaced abstract method

An abstract method is declared only in an abstract class (`abstract class`), and is not private (no subclass could
implement it).

```
class A {
    abstract fun f() : int;
}
```

### E0237 — abstract methods not implemented

A class that is not abstract implements every abstract method of its base classes; the message lists the missing ones.

```
abstract class Shape { abstract fun area() : real; }
class Square : Shape { }
```

### E0238 — instance of an abstract class

An abstract class is a base class: instances are created from its concrete subclasses.

```
abstract class Shape { abstract fun area() : real; }
const s = Shape();
```

### E0239 — member not visible

A private member is used only by the methods of the class that declares it, a protected one also by the methods of its
subclasses. The fields are private unless written otherwise (`public var`), the methods and `init` public unless
written `private` or `protected`. The same for the static members (the variables and constants private, the
functions public), used by the methods, the static functions and the values of the static members of their class (and
of its subclasses when protected).

```
class Account { var balance : int; }
Account().balance;
```

### E0240 — wrong use of `super`

`super.m(...)` calls a method of the base class, in the methods of a subclass: not elsewhere, not in a class without a
base class, not on a field (`this.x`) nor on an abstract method (it has no implementation). Nor on a property of
a class of the host (`this.width`).

```
class Alone { fun f() { super.f(); } }
```

### E0241 — constructor of the base class

The `init` of a subclass calls the `init` of its base class with `super.init(...)`, a statement at its top level that
only the assignments of the fields of the class itself can precede; it is required when the `init` of the base class
has parameters (without parameters it is called implicitly), and allowed nowhere else.

```
class Base { fun init(n : int) { } }
class A : Base { fun init() { } }
```

### E0242 — unknown attribute

The name after `#[` is not an attribute of the language (the table under "Attributes" in [grammar.md](grammar.md)):
the programs cannot define their own. The help proposes the closest one. A qualified name (`#[ui::preview]`) is
an attribute of a native module of the application: unknown when the file does not import that module (the note says
to import it) or the module has no such attribute.

```
#[deprecatd]
fun area() {}
```

### E0243 — attribute in the wrong place

The attribute does not apply to what follows it: `#[deprecated]` applies to the declarations with a name (functions,
methods, classes, fields, enums and their values, variables, constants, type aliases), not to a statement that
declares nothing, a namespace or a `use`. The note lists where it can be written.

```
#[deprecated]
if (ready) { start(); }
```

### E0244 — wrong arguments of an attribute

An argument that the attribute does not have, given twice, of the wrong kind (a string where a string is expected,
`#[deprecated(note = 1)]`), or one too many without a name. The note shows the arguments of the attribute. The
arguments of `#[derive]` and `#[implements]` are one or more names of constraints (`equatable`, `ordered`, `key`,
`printable`), without names, each once (with "did you mean" for a misspelled one). The attributes of the native
modules also take ints, numbers and `true`/`false`, and can require an argument (`the argument `width` of
`#[ui::preview]` is required`).

```
#[deprecated(reason = "old")]
fun area() {}
```

### E0245 — attribute written twice

The same attribute twice on one declaration.

```
#[deprecated] #[deprecated("use `area`")]
fun surface() {}
```

### E0246 — a value written for a variant of an enum with data

The values of an enum are ints only when none of them has data; in an enum with data the variants have no
int, so they cannot be given one with `= value`.

```
enum Shape { Empty = 0, Circle(real) }
```

### E0247 — method of a constraint missing or wrong

A class that declares a constraint with `#[implements(...)]` writes (or inherits) its method with the type of
the constraint: `toString() : string` (`printable`), `equals(other : C) : bool` (`equatable`, also needed by `ordered`
and `key`), `compare(other : C) : int` (`ordered`), `hash() : int` (`key`), where `C` is the class or one of its base
classes; the method is public. `#[derive(...)]` generates it instead. An operator (`#[implements(add)]`) needs its
method or its right-hand method (`add`, `addRight`), each taking one operand (`negate` none), returning a value, public,
not generic and without default values.

```
#[implements(printable)]
class Plain { }
```

### E0248 — constraint both derived and written

A constraint in both `#[derive(...)]` and `#[implements(...)]`, a method derived and also written by the class, or a
derived `ordered` or `key` with an `equals` written by hand: the derived `compare` and `hash` use every field, so
they would not agree with it. Keep one of them: derive `equatable` too, or implement the other constraint.
Also a method `toJson` or a static function `fromJson` written by a class with `#[derive(json)]`.

```
#[derive(equatable)]
class Written {
    fun equals(_other : Written) : bool { return true; }
}
```

### E0249 — field that cannot be derived

The methods of `#[derive(...)]` use every field of the class, also the inherited ones: each one must satisfy the
constraint (a function can be neither compared nor printed). The fields of a derived `key` are all `const`: a
key that changes inside a map is never found again. Write the method and `#[implements(...)]` to choose the fields.

The fields of `#[derive(json)]` are of a type that JSON holds: `bool`, `int`, `real`, `string`, `json::Value`,
`T?`, `list<T>`, `map<string, T>`, the enums without data, the dates, the durations and the UUIDs of the library
(`time::Date`, `time::DateTime`, `time::Duration`, `uuid::Uuid`) and the classes of the program that derive `json` too; the
class itself is not generic, not abstract and does not extend a class of the host (`fromJson` makes its instances), and
the program has the module `json` (an application that leaves it out of its registry cannot derive it).

```text
error[E0249]: cannot derive `key` for `Counter`: its field `count` is not `const`
  --> contracts/error_fields.iki:12:9
   |
 9 | #[derive(key)]
   |          --- derived here
...
12 |     var count : int = 0;
   |         ^^^^^ it can change
   |
   = note: a key that changes inside a map is never found again: the fields of a derived key are `const`
   = help: declare it `const count : ...`, or write `hash` and `#[implements(key)]`
```

### E0254 — not a property

The tree of a component ([ikui.md](../../gui/docs/ikui.md)) gives values to properties, `name: value;`: not to a
field (`var`), a method or a signal. Declare it `property`, or assign it in a handler.

```text
error[E0254]: `hits` is a field of `Shown`, not a property
 --> components/errors/not_a_property.ikui:8:5
  |
8 |     hits: 3;
  |     ^^^^ not a property
  |
  = note: the tree of a component gives values to properties: `name: value;`
  = help: declare it `property hits : ...;`, or assign it in a handler
```

### E0255 — a handler of no signal

A handler in a component is named after a signal of its object, `onClicked` for `clicked`, or after a property that
changes, `onWidthChanged` for `width`; `onCompleted` runs when everything is made.

```text
error[E0255]: `ui::Area` has no signal `clickd`
  --> components/errors/handlers.ikui:18:9
   |
18 |         onClickd { }
   |         ^^^^^^^^ a handler of no signal
   |
   = note: a handler is named after a signal (`onClicked` for `clicked`), or after a property that changes (`onWidthChanged`)
   = help: did you mean `onClicked`?
```

### E0256 — an object that does not belong in a tree

The objects of a component are items (instances of the classes that extend the item of the library, `ui::Item`) and
components. An item goes inside an item or a window, not inside a component without a base class, which has no tree.

```
component Settings { property dark : bool; }

component Panel : ui::Item {
    Settings { id: settings; }        // an object without items
    Settings { ui::Text { } }         // E0256: `Settings` takes no objects
    ui::Window { }                    // E0256: a window is not an item
}
```

### E0257 — a property without a value

A property of a component of a type without a default value (a class, a function, an enum) needs one: a component
has no `init` to give it. Or let it be `none`.

```
component Panel : ui::Item {
    property target : ui::Item;       // E0257
    property other : ui::Item?;       // none
}
```

### E0258 — a handler with too many values

A handler in a component takes the values that its signal gives, or less: never more.

```
signal moved(x : int, y : int);

onMoved(x) { }                        // the others are left out
onMoved(x, y, z) { }                  // E0258: the signal gives 2 values
```

### E0259 — no library of items

The components of the `.ikui` files are made of the items of a library of the host, such as the module `ui` of
`ikizama-gui`. The other tools compile them with the declarations of that module (`--natives`,
[tools.md](tools.md)), which `ikizama-gui` installs.

### E0260 — container that is not an object of the component

`#[container(content)]` before a component names the object of its tree that holds the objects written in its
instances. It is an object with that `id`, in the component itself, that always exists: not one made by a `for` or an
`if`.

```
#[container(conten)]                  // E0260: did you mean `content`?
component Panel : ui::Item {
    ui::Column { id: content; }
}
```

### E0261 — property named like a handler

In the tree of a component, a name that starts with `on` and a capital letter is the handler of a signal
(`onClicked { ... }`): a property with such a name could be declared, but never given a value there.

```
component Badge : ui::Item {
    property onAccent : int = 0;      // E0261: `onAccent: 3;` would be a handler
    property textOnAccent : int = 0;
}
```

### E0262 — property that cannot be animated

A `behavior` animates the changes of a property from a value to another: a number (`real`, `int`) or one of the values
that the library of the items animates (a `ui::Color`, [animations.md](../../gui/docs/animations.md)). A text, a
`bool`, an optional value or an object cannot go from one to another.

```
ui::Text {
    behavior text: ui::Ease(150);      // E0262: a `string`
    behavior opacity: ui::Ease(150);
}
```

### E0263 — states or transitions given twice

An object has one `states` and one `transitions` ([ikui.md](../../gui/docs/ikui.md#states)); two states of an object
have different names, two of its transitions different states.

```
states {
    open { opacity: 1.0; }
    open { width: 100.0; }      // E0263: in the first one
}
```

### E0264 — transition of an unknown state

A transition names the states of its object, or `*` for any (and none): another name would never be a transition.
The states of an instance of a component, which can have some of its own, are not checked.

```
states { open when (ready) { opacity: 1.0; } }
transitions {
    * -> opne { opacity: ui::Ease(150); }      // E0264: did you mean `open`?
}
```

### E0265 — object without states

Only the items and the windows have states: not an animation, nor a component without a base class.

```
component Settings {
    property dark : bool = false;
    states { night when (dark) { } }      // E0265
}
```

### E0266 — view with two repeaters

A view (a `ui::ListView`: an item that makes only the rows in sight) shows the elements of one `for`. The elements
of several lists go in one model, or each list in a view of its own; a `for` inside the one of the view is an ordinary
repeater.

```
ui::ListView {
    for (task in open) TaskRow { }
    for (task in done) TaskRow { }      // E0266
}
```

### E0267 — no component to show

A file of components run as a program shows its last exported component; the host may ask for another one by its name
(`ikizama-gui preview --component Card app.ikui`). The name must be the one of a component of the main file with a
base class: the note lists them.

```
ikizama-gui preview --component Crad card.ikui      // E0267: did you mean `Card`?
```

## Types

### E0250 — compiled code imported as a module

`import "geo.ikl";` or `import "app.ikb";`: a path in quotes imports a source file (a module). A compiled library
is imported by its name, without quotes (`import geo;`, found in the search path: [libraries.md](libraries.md)); a
compiled program cannot be imported.

```text
error[E0250]: `geo.ikl` is a compiled library, not a module
 --> modules/compiled_import/main.iki:4:8
  |
4 | import "geo.ikl";
  |        ^^^^^^^^^ a path in quotes imports a source file
  |
  = help: import the library by its name, without quotes: `import geo;`
```

### E0251 — read-only property

A property of a class of the host (`rect.width`, read and written like a field through functions of the
application that runs the script) that the host declares without a way to change it, assigned by the script (also with
`+=` and the other compound assignments).

```text
error[E0251]: cannot assign to the read-only property `id`
 --> scene.iki:4:3
  |
4 | r.id = "other";
  |   ^^ a read-only property
  |
  = note: the property `id` of `ui::Item` is given by the host (the application that runs the script), which does not let the scripts change it
```

### E0252 — method of the host that cannot be overridden

A class that extends a class of the host overrides only the methods that the host declares overridable (the ones
the application calls on the instances of the scripts); the other methods always run the code of the host, and a method
of the class cannot have their name.

```text
error[E0252]: the method `tag` of `ui::Item` cannot be overridden
 --> button.iki:3:18
  |
3 |     override fun tag() : string { return "mine"; }
  |                  ^^^ a method of the host
  |
  = note: a class of the host declares which of its methods the scripts can override; the others always run the code of the host
  = help: give the method another name
```

### E0253 — test of a wrong shape

A function marked `#[test]` is called by the test runner (`ikizama-dev test`) without arguments, and passes when it
returns: it is declared at the top level of a file or in one of its namespaces (not inside a function or a block, not in
a class), has no parameters and no type parameters, and returns `none` or `error?` (an error returned fails the test).

```text
error[E0253]: the test `params` has parameters
 --> testing/test_attribute_errors.iki:6:5
  |
6 | fun params(x : int) {
  |     ^^^^^^^^^^^^^^^ called without arguments by the test runner
```

### E0300 — mismatched types

The type of a value is not the required one: initialization or assignment of a variable, argument of a
call. There are no implicit conversions.

```
var y : bool = 1;
```

An int literal is a real where a `real` is expected (`var x : real = 1;`); an int value is not, nor an expression
(`1 + 2`): convert it, `n.toReal()`.

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0300]: mismatched types
 --> diagnostics/mismatched_types.iki:5:20
  |
5 | var ratio : real = 'half';
  |             ----   ^^^^^^ expected `real`, found `string`
  |             |
  |             expected due to this
```

### E0301 — non-boolean condition

The condition of `if`, `elif`, `while` and `for` must be of type `bool` (no truthiness); the guard of an arm of a
`match` too.

```
var n : int = 3;
while (n) { n = n - 1; }
```

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0301]: the condition must be of type `bool`, found `int`
 --> diagnostics/non_bool_condition.iki:5:8
  |
5 | while (n) { n = n - 1; }
  |        ^ expected `bool`, found `int`
  |
  = help: there is no truthiness: compare the value explicitly, for example `n != 0`
```

### E0302 — operator not applicable

The operator is not defined for the types of its operands: for example `and`/`or` on values that
are not `bool`, `<` on `bool`, `==` between different types. On the values of a type parameter only what its constraint allows:
`==` (`equatable`), the comparisons (`ordered`), the arithmetic and the unary `-` (`numeric`). The order of
the instances of a class that is not declared `ordered`; `===` and `!==` between values that are not objects
(instances, lists, maps) or that can never be the same object. An arithmetic operator with an instance of a class
that does not implement it, or whose methods of the operator do not take the other operand (none, or several with none
more specific); on a type parameter, the constraint of the operator (`add`, ...) allows it too.

```
1 == true;
true and 0;
```

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0302]: cannot apply unary operator `-` to type `bool`
 --> diagnostics/operators_not_applicable.iki:5:7
  |
5 | print(- flag);
  |       ^ ---- bool
```

### E0303 — expression not callable

The called value is not a function.

```
var x : int = 1;
x();
```

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0303]: expected function, found `int`
 --> diagnostics/not_callable.iki:5:1
  |
4 | var limit : int = 10;
  |     ----- `limit` is declared here with type `int`
5 | limit(1);
  | ^^^^^ call expression requires a function
```

### E0304 — wrong number of arguments

The call does not pass as many arguments as the function has parameters. With default values, it passes fewer
than the parameters without one ("at least"), or more positional arguments than the parameters ("at most").

```
fun add(a : int, b : int) : int { return a + b; }
add(1);
```

The compiler reports it as (from the tests in `tests/programs/diagnostics`):

```text
error[E0304]: function `add` takes 2 arguments but 1 argument was supplied
 --> diagnostics/wrong_argument_count.iki:7:1
  |
5 | fun add(a : int, b : int) : int { return a + b; }
  |     --------------------------- `add` is declared here
...
7 | add(1);
  | ^^^^^^ expected 2 arguments
  |
  = note: the type of the function is `(int, int) -> int`
```

### E0305 — type cannot be determined

Reserved: the compiler could not compute the type of an expression. Every expression has a type
or another, more precise error; the code is kept for compatibility.

### E0306 — invalid type for a variable

A variable of type `none` without initializer (`var x;`, with neither type nor value, is a syntax error
instead, E0100).

```
var x : none;
```

The compiler reports it as (from the tests in `tests/programs/errors`):

```text
error[E0306]: variable `x` of type `none` must be initialized
 --> errors/compile_variable_of_type_none.iki:3:5
  |
3 | var x : none;
  |     ^   ---- `none` has no default value
  |
  = help: write `var x = none;`, or declare another type
```

### E0307 — no matching overload

A library function with several overloads is called with arguments whose types are not the parameters of any
of them. `io::print`, `io::println` and `strings::toString` also take a union of `none`, `bool`, `int`, `real` and
`string`, a `T : printable` and, a list, a map, a set or a deque of printable values, not a type parameter without that constraint nor a union with an enum (an enum
is an `int` at run time: test it with `is` first). A generic overload (`math::max<T : ordered>`) takes the values
of a type parameter only with its constraint. Only the functions that print take an enum as its name: pass
`c.toString()` to the others, and they take one value: several are written in a text, `$"{a} {b}"`. There are no implicit conversions between `int` and `real` (`math::max(1, 2.5)`).

```text
error[E0307]: no overload of function `math::abs` takes the arguments `(string)`
 --> stdlib/no_matching_overload.iki:4:9
  |
4 | var a = math::abs("minus three");
  |         ^^^^^^^^^^^^^^^^^^^^^^^^ no matching overload
  |
  = note: the overloads of `math::abs` are:
            `(int) -> int`
            `(real) -> real`
```

### E0308 — ambiguous overloaded function

A library function with several overloads used as a value (not called) needs a type that chooses one: the declared
type of the variable, the type of the parameter it is passed to, the return type of the function. A method of a basic
type with several overloads (`text.format`) can only be called: wrap the call in an anonymous function.

```text
error[E0308]: function `io::println` has several overloads: which one is meant?
 --> stdlib/ambiguous_overload.iki:4:9
  |
4 | var p = io::println;
  |         ^^^^^^^^^^^ ambiguous
  |
  = note: the overloads of `io::println` are:
            `(none) -> none`
            `(bool) -> none`
            `(int) -> none`
            `(real) -> none`
            `(string) -> none`
            `() -> none`
  = help: declare the type of the value to choose one, for example `var f : (bool) -> none = io::println;`
```

### E0309 — no members

`.` on a value that has no members: a function, a value that can be `none` (`value?.name`), a type
parameter without the constraint `printable` (the printable values have `toString()`).

```text
error[E0309]: the type `() -> int` has no members
 --> classes/members_of_function.iki:3:3
  |
3 | f.x;
  | - ^ no member `x`
  | |
  | this is of type `() -> int`
  |
  = note: the instances of classes have fields and methods; `string`, `int`, `real`, `bool`, lists, maps, enums and errors have their own
```

### E0310 — empty container without a type

The type of `[]` or `{}` comes from where the value goes: a declared type, a parameter, a field, a return
type; after `==` and `!=` it is the one of the value on their left (`xs == []`). Alone, it is not known.

```text
error[E0310]: the type of an empty list is not known
 --> containers/empty_literal_without_type.iki:2:15
  |
2 | const items = [];
  |               ^^ the type of the elements is not known
  |
  = help: declare it where the list goes: `var items : list<int> = [];`
```

### E0311 — invalid key type

The keys of a map are `int`, `string`, `bool`, an enum, a tuple or an enum with data whose elements are
keys, a class declared `key` (`#[derive(key)]` or `#[implements(key)]`) or a type parameter declared
`T : key`. So are the elements of a set.

```
var seen : set<list<int>>;                 // `set<(int, int)>`
```

### E0312 — not indexable

`value[index]` on a value that is not a list or a map, or a deque. A set and a heap have no positions:
`contains`, `peek`.

### E0313 — method not called

The methods of lists and maps (`items.push`), the methods of the values of an enum (`c.name`) and the functions of
an enum (`Color::values`) can only be called; wrap the call in a function to pass it around. So is a variant
with data (`Shape::Circle`), which is called with its fields to make a value (`(r : real) => Shape::Circle(r)` as a
function).

### E0314 — not iterable

`for (x in value)` on a value that is not a list or a map, or a set or a deque, or a generator; also
`yield* value;`, which gives the same values. A heap is not iterated: its order is not the one of its elements
(`toList()` gives them sorted).

### E0315 — invalid format specification

The format specification of a placeholder (`$"{x:.2}"`) is not valid, or not valid for the type of the value:
the precision applies to reals and strings, `x`/`X`/`b`/`o` to ints, `e`/`f` to reals, `+` and `0` to numbers. The form
is `[[fill]align][+][0][width][.precision][kind]`, see [grammar.md](grammar.md).

```
const count = 3;
io::println($"{count:.2}");      // an int has no decimals: `{count}`, or `{count.toReal():.2}`
```

### E0316 — value that cannot be interpolated

A placeholder of an interpolated string takes the `printable` values, the ones that `io::println` shows: `none`,
`bool`, `int`, `real`, `string`, `bytes`, an enum, a tuple, an instance of a class declared `printable`, their lists,
maps, sets and deques, their unions and a `T : printable`; not a function, a heap, an `error`, an
instance of another class nor a type parameter without the constraint `printable`. `debug::inspect(value)` gives the
text of any value.

```
class Point {}
const points = [Point()];
io::println($"{points}");                     // a list<Point>: declare Point `#[derive(printable)]`
io::println($"{debug::inspect(points)}");     // [Point()]
```

### E0317 — members of a union that cannot be told apart

A union whose values could not be told apart at run time. The VM knows the kind of a value, the class of an
instance, the enum of the value of an enum and the type of a list, a map or a function that went into a
union with others of its kind (also the type arguments of an instance of a generic class and of a value of a
generic enum, `Box<int> | Box<string>`); but a type parameter can be any type, so two types of which one mentions a
type parameter can be the same type. A generator does not keep the type of its values, so two generator types
cannot be in one union.

```
fun f<T>(x : list<T> | list<int>) {}       // `T` can be `int`: wrap one of them in a class
fun g(x : list<int> | list<string>) {}     // fine
fun h<T>(x : Box<T> | Box<int>) {}         // `T` can be `int`
fun k(x : Box<int> | Box<string>) {}       // fine
```

### E0318 — `is` on a value that is not of a union

`x is T` tests the type of the value of a union; the type of a value of another type is always known. A class is
tested against its subclasses, an enum with data against its variants (`s is Shape::Circle`).

```
fun f(x : int) {
    if (x is int) {}                       // always true
}
```

### E0319 — `is` with a type that is not in the union

The type after `is` is one of the types of the union, or a union of some of them; not another type, nor the
whole union. For an enum with data, one of its variants (not a variant of another enum).

```
fun f(x : int | string) {
    if (x is real) {}                      // `real` is not one of the types of `int | string`
}
```

### E0320 — `?` on a value that cannot be both an error and something else

`x?` gives the value of `x` or returns its error: `x` is of a union type with `error` and another type
(`int | error`). On a value that is never an error the `?` is useless; on a value that is always an `error`, there is
no value to give: return it, or `panic` with it.

```text
error[E0320]: `?` on a value of type `int`, which is never an error
 --> error_handling/propagate_not_error.iki:6:23
  |
6 |     return (_count()?)? + 1;
  |            -----------^ `?` propagates an error
  |            |
  |            this is of type `int`
```

A `?` followed by a `.` on a value that can be `none` is the optional chaining (E0331 and E0332), and `??` is the
alternative of an optional value: a second propagation is written with parentheses.

### E0321 — `panic` with a value that is not a string or an error

`panic(value);` takes the message of a new error (a `string`) or an `error` to raise again.

### E0322 — cannot infer the type parameters

A type parameter of a generic function or method that no argument of the call gives, nor the expected type
of the call; or a generic function or method used as a value where no function type is expected. Write its type
arguments. Also a variant of a generic enum where no type is expected (`Option::None`, `Result::Ok(1)` without
the type of its errors). A variant without data where the expected type has several types of its enum
(`const o : Option<int> | Option<string> = Option::None;`): give it one of them first.

```
fun empty<T>() : list<T> { return []; }
const items = empty();              // empty<int>(), or `const items : list<int> = empty();`
fun id<T>(x : T) : T { return x; }
const f = id;                       // id<int>, or `const f : (int) -> int = id;`
```

### E0323 — conflicting types for a type parameter

The arguments of a call give a type parameter two types, neither of which contains the other. No union is
made silently: write it if it is meant.

```text
error[E0323]: conflicting types for the type parameter `T` of `first`: `int` and `string`
  --> generics/error_conflict.iki:10:23
   |
10 | const _bad = first(1, "a");
   |                    -  ^^^ `T` is `string` here
   |                    |
   |                    `T` is `int` here
   |
   = note: the type of `first` is `<T>(T, T) -> T`
   = help: if both are meant, give the type: `first<int | string>(...)`
```

### E0324 — a type that does not satisfy a constraint

The type given to a type parameter, inferred or written, does not allow what its constraint asks: `equatable`
(every type but the function types), `ordered` (`int`, `real`, `string`, the enums), `key` (`int`, `string`, `bool`,
the enums), `printable` (`none`, `bool`, `int`, `real`, `string`, the enums, their lists, maps, sets and deques, and their unions), `numeric` (`int`, `real`; not their unions).
The constraints of the operators (`int`, `real`, `string` for `add`, and the classes whose method of the operator
takes and returns an instance of the class); with several constraints, the first that the type does not satisfy; also the type arguments of a generic class, written (`Pair<list<int>, int>`) or inferred by its constructor. Also the
elements of a container for its collection functions: `ordered` for `sort()` without a function, `sorted()`, `min()`,
`max()` and the keys of `sortedKeys()` (and the keys of `sortBy`), `printable` for `join`, `key` for `counts`, and
`int` or `real` for `sum`.

```
fun max<T : ordered>(a : T, b : T) : T { ... }
max(true, false);
class Pair<K : key, V> { ... }
var p : Pair<list<int>, int>? = none;
```

### E0325 — wrong type arguments

Type arguments for a name that is not a generic function or a generic class (a variable, a class that is not
generic, a library function), or not as many as its type parameters. A generic class or enum is always named with
its type arguments (`Box<int>`, not `Box`), also in its own declaration. After a name, `<` starts type arguments when a `>` closes them and a `(`, `)`, `,`, `;`,
`]` or `}` follows: `g(a < b, c > (d))` calls `a<b, c>`; a comparison there needs parentheses. A variant of a
generic enum takes the type arguments of the value it is tested on (`o is Option::Some`); when the value can be of
several types of the enum (`Option<int> | Option<string>`) they are written: `Option<int>::Some`.

```
fun first<T>(a : T, b : T) : T { return a; }
first<int, int>(1, 2);
class Box<T> { ... }
var b : Box = Box(1);                      // `Box<int>`
fun f(o : Option<int> | Option<string>) : bool { return o is Option::Some; }   // `Option<int>::Some`
```

### E0326 — a type parameter tested at run time

The types given to a type parameter are erased: the program does not keep which one, so `x is T` (or a type that
contains `T`), a pattern of a `match` that tests it and the `typeof` of a union with a type parameter cannot be.
Test the other members of the union: a `T?` that is not `none` is a `T`.

```
fun check<T>(x : T?) : bool { return x is T; }      // `!(x is none)`
```

### E0327 — the type of a parameter of an anonymous function cannot be inferred

The types of the parameters of an anonymous function can be left out only where a function type with as many
parameters is expected: an argument of a parameter of a function type, a variable or a `return` with a declared type.
Write the type, or declare the type of the variable.

```
const twice = (x) => x * 2;                         // `(x : int) => x * 2`
const add : (int) -> int = (a, b) => a + b;         // one parameter expected
```

### E0328 — the values of an `if` or a `match` have different types

An `if` used as a value or a `match` has the type of its values, or the one of a value that contains the
others (`int` and `int?`: `int?`); no union is made without being written. Declare the type where the value goes.

```
const label = if (ok) 1 else "none";                 // `const label : int | string = ...`
```

### E0329 — `??` on a value that is never `none`

`a ?? b` gives `b` when `a` is `none`: on a value whose type has no `none` the alternative is never used.

```
const count = 3;
const n = count ?? 0;                                // `count` is an `int`: remove `?? 0`
```

### E0330 — the values of `??` have different types

`a ?? b` has the type of both values, `a` without its `none`, or the one of a value that contains the other (`int`
and `int?`: `int?`); no union is made without being written. Declare the type where the value goes.

```
const age : int? = none;
const shown = age ?? "unknown";                      // `const shown : int | string = ...`
```

### E0331 — `?.` on a value that can be an error and `none`

`x?.m` propagates the error of a value that can be an error and chains over the `none` of a value that can
be `none`: on a value that can be both, write which one comes first. `(x?)?.m` propagates the error, then gives `none`
when the value is `none`.

```
fun load(id : int) : User? | error { ... }
const name = load(1)?.name;                          // `(load(1)?)?.name`
```

### E0332 — `?.` on a value that is never `none` nor an error

`x?.m` needs a value that can be `none` (or an error); on another value write `x.m`. A value of type `none`
alone has no members to chain to.

```
const user = User("Hana");
const name = user?.name;                             // `user.name`
```

### E0333 — unknown parameter name

A named argument whose name is not a parameter of the called function; a close name is suggested.

```
fun greet(name : string, greeting : string = "hi") : string { return greeting + " " + name; }
greet("Ana", greting: "yo");        // `greeting`
```

### E0334 — parameter given more than one argument

A parameter given by position and by name, or by name twice.

```
fun f(a : int, b : int = 2) : int { return a + b; }
f(1, a: 2);
```

### E0335 — missing argument

A call with named arguments that gives no value to a parameter without a default value.

```
fun f(a : int, b : int, c : int = 3) : int { return a + b + c; }
f(1, c: 0);                         // `b`
```

### E0336 — named arguments for a function value

The type of a function value (`(int, int) -> int`) has no parameter names nor default values: only a call of a
function declared with `fun` (a function, a method, a constructor, a library function) can name its arguments. A
variant with data names its fields only when it declares them by name (`Rect { width : real }`), not by position.

```
fun f(a : int, b : int = 2) : int { return a + b; }
const g = f;
g(1, b: 2);                         // g(1, 2)
```

### E0337 — default values in an override

An override has the default values of the method it overrides: a call through the base class and a call through
the subclass give the same values. Remove them from the override.

```
class Shape { fun scaled(factor : real = 2.0) : real { return factor; } }
class Square : Shape { override fun scaled(factor : real = 3.0) : real { return factor; } }
```

### E0338 — `super` call with arguments left out

The default values of a method are computed by the calls through the instance, which then run the method of the class
of the instance: `super.m(...)` runs the method of the base class directly, so it gives every argument.
`super.init(...)` can leave them out.

```
override fun scaled(factor : real) : real { return super.scaled() * factor; }
```

### E0339 — default value beyond the 32nd parameter

A call tells the function which arguments it left out in 32 bits: a parameter with a default value is one of the
first 32 parameters (31 after `this` for a method).

### E0340 — names that do not fit a tuple

A destructuring (`const (a, b) = ...`, `for ((k, v) in ...)`, `(a, b) = ...`) gives one name per element of a
tuple: the value is not a tuple, or it has another number of elements. `_` takes an element without a name.

```
const (q, r) = 7;              // a value of type `int` is not a tuple
const (a, b) = (1, 2, 3);      // const (a, b, _) = (1, 2, 3);
```

### E0341 — a `match` that does not cover every value

A `match` must have an arm for every value of the type of the matched value: every member of a union, every
value of an enum, every variant of an enum with data (with every value of its fields), `true` and `false`. The message
lists the values left out. An arm with a guard (`if`) does not count, its guard can be false; an `int`, a `real` or a
`string` are covered only by `_`, a name or their type, never by literals.

```
enum Color { Red, Green, Blue }
const name = match (c) { Color::Red => "red" };     // add `Color::Green | Color::Blue => ...` or `_ => ...`
match (n) { 0 => {} }                                // `_ => {}` for the other values of `int`
```

### E0342 — a pattern that never matches

No value of the type of the matched value can match the pattern: a type that is not one of its types, a literal
of another type (an `int` literal for a `real`: write `0.0`), a tuple with another number of elements, a variant of
another enum.

```
fun f(x : int?) { match (x) { string => {} _ => {} } }   // `string` is not in `int?`
```

### E0343 — alternatives that give different names

The alternatives of a pattern (`a | b`) give the same names, with the same types: the value matched by any of them
is given them.

```
match (t) { (a, 0) | (0, b) => 1, _ => 0 }       // `(a, 0) | (0, a) => a`
```

### E0344 — the fields of a variant in a pattern

A variant of an enum with data is matched with its fields as it declares them: as many as it has by
position (`Shape::Circle(r)`), or some of them by name (`Shape::Rect { width }`, the others left out); each field once.
A variant without data is matched by its name alone (`Shape::Empty`), and only a variant has fields.

```
Shape::Circle(a, b) => ...          // `Shape::Circle(r)`
Shape::Rect(w, h) => ...            // `Shape::Rect { width: w, height: h }`
```

### E0345 — a name in a pattern that is not a type nor a constant

A qualified name in a pattern is a type (`geo::Point`), a value of an enum, a variant or a constant whose value
is known when compiling (`limits::low`). A variable or a function is compared in a guard instead.

```
match (n) { limits::high => ... }      // `k if k == limits::high => ...`
```

### E0346 — a pattern with too many alternatives

The alternatives in the parts of a tuple or of a variant multiply: `(1 | 2, 1 | 2)` has four. A pattern has at
most 256 of them: split the arm, or test a part in a guard.

### E0347 — a static member that uses a type parameter of its class

The static members of a generic class belong to the class, not to its instances: a `Box<int>` and a
`Box<string>` share them, so their types cannot use the type parameters of the class. A static function can declare
type parameters of its own.

```
class Box<T> {
    static fun make(value : T) : Box<T> { ... }        // `static fun make<U>(value : U) : Box<U>`
}
```

### E0348 — an enum without data with type parameters

The type parameters of an enum are the types of the fields of its variants: an enum whose values have no data has
nothing to use them for.

```
enum Flag<T> { On, Off }                   // `enum Option<T> { None, Some(T) }`
```

### E0349 — invalid element type of a heap

A heap gives its smallest element first: its elements are `ordered` (`int`, `real`, `string`, an enum, a class
declared `ordered`, a `T : ordered`).

```
var flags : heap<bool>;
```

### E0350 — type arguments that cannot be tested at run time

The type arguments of a generic class are erased: an instance knows its class and, when it went into a union
with other types of its class, the type it had there. A test of a subclass (`is`, a pattern of a `match`) from
one of its base classes knows the type arguments that the base class gives: when the subclass has a type parameter
that the base class does not determine, the test cannot be made. A test of a subclass whose type arguments are the ones
of its base class can (`class Named<T> : Box<T>`, `b is Named<int>` with `b : Box<int>`).

```
class Weird<T, U> : Box<T> { ... }
fun f(b : Box<int>) : bool { return b is Weird<int, bool>; }     // `U` is not known
fun g(w : Weird<int, bool> | Weird<int, string>) : bool { return w is Weird<int, bool>; }   // fine
```

### E0352 — invalid regular expression

The pattern given to `regex::Regex(...)` is not a regular expression ([stdlib.md](stdlib.md#regex)). The compiler
checks it when it knows its text: a literal, a constant; a pattern made while the program runs stops it with E0505. The
error points to the mistake inside a raw string, or a string without escape sequences. A pattern that comes from outside
the program is read by `regex::Regex::parse`, which returns an `error` (E0531).

```
const number = regex::Regex(r"(\d+");     // a parenthesis without the other one
const number = regex::Regex(r"(\d+)");    // valid
```

## Return

### E0351 — int literal that is not exact as a real

An int literal is a real where a `real` is expected, but above 2^53 (9007199254740992) not every int has a `real`
of the same value. Write a real literal when the nearest one is meant.

```
const x : real = 9007199254740993;      // it would be 9007199254740992
const y : real = 9007199254740993.0;    // valid: the nearest real
```

### E0400 — missing `return`

A function whose return type is not `none` must end with `return <value>` on every path. The analysis is
conservative: an `if` counts only with an `else` (its conditions are not evaluated), a loop only when it has no
`break` and it never ends (condition always `true`) or its `else` returns.

```
fun sign(x : int) : int {
    if (x > 0) { return 1; }
}
```

The compiler reports it as (from the tests in `tests/programs/errors`):

```text
error[E0400]: function `third` must return a value of type `int` on all paths
  --> errors/compile_errors_in_different_functions.iki:17:1
   |
15 | fun third() : int {
   |               --- expected `int` because of the return type
...
17 | }
   | ^ the end of the function can be reached without a `return`
   |
   = note: the check is conservative: an `if` counts only with an `else`, a loop only when its condition is always `true` and it has no `break`
   = help: add a `return` at the end of the function
```

### E0401 — return value of the wrong type

The value of `return` does not have the return type of the function (including a value in a `none`
function); also the value of a short anonymous function (`(x) => ...`) where the expected function type returns
another type.

```
fun f() : int { return 'one'; }
```

The compiler reports it as (from the tests in `tests/programs/errors`):

```text
error[E0401]: mismatched types
  --> errors/compile_errors_in_different_functions.iki:10:16
   |
 9 |     fun inner(x : int) : bool {
   |                          ---- expected `bool` because of the return type
10 |         return x;
   |                ^ expected `bool`, found `int`
```

### E0402 — `return` without value

`return;` in a function whose return type is not `none`.

The compiler reports it as (from the tests in `tests/programs/returns`):

```text
error[E0402]: `return` without a value in function `f`, which returns `int`
 --> returns/return_without_value.iki:5:5
  |
3 | fun f() : int
  |           --- expected `int` because of the return type
...
5 |     return;
  |     ^^^^^^ expected a value of type `int`
```

### E0403 — `init` with a return value

The constructor `init` returns the instance: it declares no return type and `return` has no value in it.

```text
error[E0403]: `init` cannot return a value
 --> classes/init_returns_value.iki:4:16
  |
4 |         return 1;
  |                ^ the constructor returns the instance
  |
  = help: remove the value: `return;`
```

### E0404 — leaving a `finally` block

A `finally` block always completes: `return`, `?` and a `break` or `continue` to a loop around it cannot leave it,
since they would hide the error or the `return` that is leaving the `try` statement. A loop inside the finally block
can use `break` and `continue`; `panic` is allowed (the new error replaces the one that was leaving).

```text
error[E0404]: `return` cannot leave a `finally` block
 --> error_handling/finally_exits.iki:9:9
  |
8 |     } finally {
  |       ------- the `finally` block starts here
9 |         return 2;
  |         ^^^^^^ this would leave the `finally` block
```

### E0405 — `?` in a function that cannot return an error

`x?` returns the error from the function: its return type must accept an `error` (`int | error`, `error?`). The
constructor `init` returns the instance, so it cannot use `?`. In the code of the script `?` panics instead.

```text
error[E0405]: `?` in a function that cannot return an error
 --> error_handling/propagate_without_error_return.iki:9:22
  |
8 | fun _total() : int {
  |                --- the return type `int` has no `error`
9 |     return parse("1")? + 1;
  |                      ^ this returns the error from the function
  |
  = help: add `error` to the return type: `error | int`
```

### E0406 — `yield` outside of a generator function

`yield` gives a value of a generator function: a function whose return type is `generator<T>`. It cannot be in a
function with another return type, in a function declared inside a generator function (a closure is not part of it),
nor in the code of the script.

```text
error[E0406]: `yield` in a function that does not return a generator
 --> generators/error_yield_outside.iki:4:5
  |
3 | fun _numbers() : list<int> {
  |                  --------- the return type is `list<int>`
4 |     yield 1;
  |     ^^^^^ the function does not return a `generator<T>`
  |
  = help: declare the return type of the generator: `: generator<int>` for the values of type `int`

error[E0406]: `yield` outside of a function
 --> generators/error_yield_outside.iki:8:1
  |
8 | yield 2;
  | ^^^^^ only a generator function gives values
  |
  = help: put the code in a generator function: `fun values() : generator<int> { yield 1; }`
```

### E0407 — value of `yield` of the wrong type

The value of `yield`, or the values of `yield*`, must have the type `T` of the values of the generator,
`generator<T>`.

```text
error[E0407]: mismatched types
 --> generators/error_yield_type.iki:4:11
  |
3 | fun _numbers() : generator<int> {
  |                  -------------- expected `int` because of the return type
4 |     yield "one";
  |           ^^^^^ expected `int`, found `string`

error[E0407]: mismatched types
 --> generators/error_yield_type.iki:5:12
  |
3 | fun _numbers() : generator<int> {
  |                  -------------- expected `int` because of the return type
...
5 |     yield* ["two"];
  |            ^^^^^^^ expected `int`, found `string`
```

### E0408 — `return` with a value in a generator function

A generator function gives its values with `yield`; it ends with its end or with `return;`, without a value.

```text
error[E0408]: a generator function cannot return a value
 --> generators/error_return_value.iki:6:16
  |
3 | fun _numbers(limit : int) : generator<int> {
  |                             -------------- expected `generator<int>` because of the return type
...
6 |         return 1;
  |                ^ a value returned
  |
  = help: give it with `yield` and end the function with `return;`
```

### E0409 — `yield` in a `finally` block

A generator that is closed (`close()`, or a `for` left before its end) while it waits at a `yield` runs the
`finally` blocks around it, and they must end: they cannot wait at a `yield`. A `yield` in a `try` or a `catch` block is
fine.

```text
error[E0409]: `yield` in a `finally` block
 --> generators/error_yield_in_finally.iki:8:13
  |
6 |     } finally {
  |       ------- the `finally` block starts here
...
8 |             yield i;
  |             ^^^^^ the generator cannot stop here
  |
  = note: a generator that is closed while it waits at a `yield` runs its `finally` blocks, which must end
```

## Warnings

Warnings do not stop the compilation. Options, written as on the command line (and in the
`// compile-flags:` directive of the tests): `-A <code>` disables a warning, `-W <code>` enables it again, `-W error`
turns every warning into an error. A program whose diagnostics are only warnings ends with a summary such as
``warning: `file.iki` generated 2 warnings``.

### W0001 — unused variable

A variable that is never read. An assignment is not a use: a variable that is only assigned is reported as "assigned to, but never used". A name that starts with `_` is not reported.

```text
warning[W0001]: unused variable `never`
  --> warnings/unused_names.iki:15:5
   |
15 | var never = 1;
   |     ^^^^^
   |
   = help: if this is intentional, prefix it with an underscore: `_never`
```

### W0002 — unused parameter

A parameter that the function never reads. A name that starts with `_` is not reported.

```text
warning[W0002]: unused parameter `unused`
  --> warnings/unused_names.iki:13:27
   |
13 | fun add(a : int, b : int, unused : int, _ignored : int) : int { return a + b; }
   |                           ^^^^^^
   |
   = help: if this is intentional, prefix it with an underscore: `_unused`
```

### W0003 — unused function

A function that is never used. A function used only inside its own body (recursion) is unused; two functions that use each other are used.

```text
warning[W0003]: function `countdown` is never used
 --> warnings/unused_names.iki:5:5
  |
5 | fun countdown(n : int) : int {
  |     ^^^^^^^^^
  |
  = note: calls inside the function itself (recursion) do not count
  = help: if this is intentional, prefix it with an underscore: `_countdown`
```

### W0004 — unreachable code

Statements after a statement that never completes: a `return`, a `break` or `continue`, an `if` whose branches
(with `else`) all do, a loop that never ends (condition always `true` and no `break`). Reported once per block; function declarations are not reported (they are declared on entering the block).

```text
warning[W0004]: unreachable statement
 --> warnings/unreachable_code.iki:7:5
  |
6 |     if (x < 0) { return -1; } else { return 1; }
  |     -------------------------------------------- any code following this statement is unreachable
7 |     print('never');
  |     ^^^^^^^^^^^^^^^ unreachable statement
```

### W0005 — assignment used as a condition

`if (ok = true)` is valid (the assignment has type `bool`) but is almost always a mistake for `==`. Parentheses, `if ((ok = true))`, mark the assignment as intended.

```text
warning[W0005]: assignment used as a condition
 --> warnings/assignment_as_condition.iki:6:5
  |
6 | if (ok = true) { print('assigned'); }
  |     ^^^^^^^^^ this assigns a value, it does not compare
  |
  = help: to compare two values use `==`
  = help: if the assignment is intended, put it in parentheses
```

### W0006 — constant condition

The condition of `if`, `elif`, `while` or `for` is known at compile time (a literal or an expression of constants), so a branch never runs or the loop never ends. `while (true)`, the idiom of an infinite loop or of a loop left with `break`, is not reported.

```text
warning[W0006]: this condition is always `false`
 --> warnings/constant_condition.iki:6:5
  |
6 | if (1 > 2) { print('never'); } else { print('always'); }
  |     ^^^^^  ------------------- this branch is never executed
  |
  = note: the operands are constants, so the compiler knows the result
```

### W0007 — variable never reassigned

A variable, declared with an initializer, that is never assigned afterwards: it can be a constant (`const`).
Variables declared without an initializer and constants are not reported.

```text
warning[W0007]: variable `limit` is never reassigned
 --> warnings/never_reassigned.iki:5:5
  |
5 | var limit : int = 1;
  |     ^^^^^
  |
  = help: declare it with `const`: `const limit = ...`
```

### W0008 — unused label

A loop label that no `break` or `continue` uses. Prefix it with an underscore (`@_name`) to keep it.

```text
warning[W0008]: unused label `@counting`
 --> warnings/unused_label.iki:5:1
  |
5 | @counting: while (n < 3) {
  | ^^^^^^^^^
  |
  = help: remove it, or prefix it with an underscore: `@_counting`
```

### W0009 — use of a deprecated name

The declaration is marked `#[deprecated]`: it still works, but it is going away. The label says what to use
instead (the note of the attribute), the secondary label points at the attribute, and the version since which it is
deprecated is noted. Every use is reported, also through a module, a `use` or a compiled library; the uses inside the
declaration itself are not. The language server marks the name as deprecated (the editors strike it through).

```text
warning[W0009]: use of the deprecated function `countdown`
 --> attributes/deprecated.iki:9:9
  |
9 | println(countdown(3));
  |         ^^^^^^^^^ use `area`
...
```

### W0010 — unreachable arm of a `match`

No value reaches the arm: the arms before it match all the values its pattern matches (an arm after `_`, a
type matched twice, a type contained in one matched before: `Dog` after `Mammal`); or one alternative of its pattern (`1 | 2 | 1`). Its code is still compiled. Remove it, or move it
before the arm that hides it.

```text
warning[W0010]: this arm is never reached
  --> match/unreachable.iki:13:9
   |
13 |         string => "never",
   |         ^^^^^^ no value reaches this pattern
   |
   = note: the arms before it match all its values
```

### W0011 — redundant `public`

The methods, the constructors and the static functions of a class are public by default: `public` written on
one of them says nothing. Remove it. The fields and the static variables and constants are private by default, so
`public var` is not redundant.

```text
warning[W0011]: `public` is redundant on a method
  --> warnings/redundant_public.iki:10:5
   |
10 |     public abstract fun area() : int;
   |     ^^^^^^ the methods are public by default
   |
   = help: remove `public`
```

### W0012 — a binding that does not follow what it reads

A binding of a component ([ikui.md](../../gui/docs/ikui.md)) computes its value again when a property that it reads
changes. A variable or a field (`var`) can change too, and the binding does not know: declare it as a property of the
component.

```text
warning[W0012]: the binding does not follow `hits`
 --> components/errors/not_followed.ikui:9:25
  |
9 |     ui::Text { text: $"{hits}"; }
  |                         ^^^^ read, but not followed
  |
  = note: a binding follows the properties of the components and of the items: when a variable or a field changes, the value is not computed again
  = help: declare it as a property of the component (`property hits : ...;`)
```

## Runtime

Runtime errors also report the stack trace (from the innermost frame to `<script>`). A `catch` block handles all
of them except E0503 (corrupted bytecode) and the limits on the time set by the application, E0504 and E0507: the caught
error is an `error` value whose `code` is the code below.

### E0500 — division by zero

`a / 0` with integers, `a / 0.0` with reals, and the remainder `a % 0` / `a % 0.0`. A constant expression
(`42 / (3 - 3)`) is evaluated by the compiler, so the error is reported when compiling; with variables it is reported
at run time.

### E0501 — integer overflow

The result of `+`, `-`, `*`, `/` or of unary `-` does not fit in `int` (signed 64 bits), and so for `math::pow` of
ints. For constant expressions the error is reported when compiling, otherwise at run time. `%` never overflows
(`(-9223372036854775807 - 1) % -1` is 0), and neither do the bitwise operators and `<<` (the bits that go out on the left
are dropped).

```
var big : int = 9223372036854775807;
big + 1;
```

### E0502 — stack overflow

More than 10 000 nested calls (the limit is configurable in the VM): usually an infinite recursion. Also
when the stack of the process is about to end, before that number: a comparison (`==`, `<`), a key of a map, a text or a
`toJson()` of a value nested thousands of levels deep, or that holds itself (`a.next = a`), and the recursion that goes
through a function called by the library or by the VM (the function given to `sort`, a method `equals`). How deep depends
on the size of the stack of the thread that runs the program: 8 MB for a tool on Linux, 1 MB on Windows. A `catch`
handles it.

### E0503 — invalid call

The bytecode calls a value that is not a function, or with a number of arguments different from the
parameters. The compiler prevents it: it happens only with corrupted or hand-written bytecode (`.ikb`
files).

### E0504 — step limit exceeded

The program ran more loop iterations and calls than the limit set by the host
(`VirtualMachine::setStepLimit`; no limit by default) or by `--max-steps` ([tools.md](tools.md), "Limits"). Used to
stop programs that may never end, e.g. untrusted code or the fuzz tests of corrupted `.ikb` files.

### E0505 — invalid argument

A library function received a value it does not accept: `math::sqrt` of a negative number, a range outside of
the string in `strings::substring`, a text that is not an integer in `strings::parseInt`, a template of
`strings::format` without the value of a placeholder, bounds out of order in `math::Random.nextInt`. The
function is the innermost frame of the stack trace. Also a step of 0 in `range(start, end, step)` (in a list or a
`for` loop) and a range too long for a list (more than 2^28 elements). A negative count in `g.take(count)` of a
generator. A value whose text is longer than 2^28 bytes, printed or inspected (a small value can have a huge text,
when its containers share their elements).

```text
error[E0505]: strings::substring: the range 2..2+5 is outside of a string of 4 character(s)
 --> stdlib/strings_substring_out_of_range.iki:3:9
  |
3 | var x = strings::substring("日本語!", 2, 5);
  |         ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
  |
  = note: stack trace (innermost call first):
            at strings::substring (native)
            at <script> (stdlib/strings_substring_out_of_range.iki:3)
```

### E0506 — memory limit exceeded

The objects of the program (strings, instances, closures, containers) use more memory than the limit set by the
application that runs it (`Options::memoryLimit` of the embedding API, `VirtualMachine::setMemoryLimit`) or by
`--max-memory` ([tools.md](tools.md), "Limits"). The size
is approximate (it counts the growth of the containers too); when it goes above the limit the garbage collector
frees everything unreachable, and the error is raised only if the program is still above it.

A `catch` handles it: the variables of the `try` block go with the error, so what the block was building (a
result too big) is freed and the program can go on; the limit holds anyway, the next allocation above it fails again
(also in the catch block, while something the program still holds keeps it above). Its `finally` blocks run.

### E0507 — interrupted

The application that runs the program stopped it (`Vm::interrupt()`, from any thread): for example a script
that takes too long. With `--timeout` ([tools.md](tools.md), "Limits"), or when the application gives the time that it
measured, the error says it:

```text
error[E0507]: time limit exceeded: the program ran for more than 5 seconds
```

A `catch` does not handle it and the `finally` blocks do not run.

### E0508 — error in the host

A function of the application that runs the program failed: it threw `HostError` with its message, or another
exception ("error in the host: ..."). The function is the innermost frame of the stack trace. Also a function of the
standard library whose Unicode data is missing from the ICU of the installation (collation, transliteration), or
that needs random numbers which the system does not give (`uuid::v4`).

### E0509 — index out of range

An index of a list outside of `0` to `length() - 1` (`insert` accepts `length()`), or `pop()` on an empty list.
Also an index of a deque, `pop()` and `popFront()` of an empty deque, `pop()` and `peek()` of an empty heap.
`min()` and `max()` of an empty list, deque or set, and the bounds of `slice(start, end)` (from 0 to `length()`, the
start not after the end). An index of bytes (`b[i]`), the bounds of their `slice` and the start of their `find`.

```text
error[E0509]: index 3 out of range for a list of length 2
 --> containers/index_out_of_range.iki:4:12
  |
4 |     return items[2 + 1];
  |            ^^^^^^^^^^^^
```

### E0510 — key not found

`map[key]` with a key that the map does not have; `contains(key)` and `get(key, default)` check first.

### E0511 — container changed during a loop

Elements added to or removed from a list or a map during a `for (... in ...)` over it. Assigning an element
(`list[i] = x`, the value of an existing key) is allowed. Also a map changed by the `equals` or the `hash` of its
keys (methods of a class declared `key`) while it looks for a key. Also a set or a deque during a `for` over it,
and a heap changed by the `compare` of its elements while it orders them. Also a container changed by the function
given to one of its collection functions (`xs.map(f)`, `filter`, `any`, `sortBy`...), and a list changed by the function
of `sort(compare)` or the `compare` of its elements while it is sorted (the list is then left as it was).

### E0512 — shift out of range

`a << n` or `a >> n` with `n` negative or greater than 63: a 64-bit `int` has bits 0 to 63. With constants the
error is reported when compiling, otherwise at run time.

```
var count = 64;
1 << count;
```

### E0513 — panic

`panic("message");` stopped the program, or `x?` in the code of the script on an error made by `error(...)`
(raised from the place where it was made; the note shows its own code, if it has one). A `catch` block can handle it.

```text
error[E0513]: the configuration is missing
 --> error_handling/panic_uncaught.iki:6:5
  |
6 |     panic("the configuration is missing");
  |     ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
  |
  = note: stack trace (innermost call first):
            at load (error_handling/panic_uncaught.iki:6)
            at <script> (error_handling/panic_uncaught.iki:9)
```

### E0514 — no more values

`next()` on a generator that has ended: ask `hasNext()` first, or read it with a `for` loop.

```text
error[E0514]: the generator has no more values
  --> generators/next_exhausted.iki:11:12
   |
11 | const _x = g.next();
   |            ^^^^^^^^
   |
   = note: stack trace (innermost call first):
             at <script> (generators/next_exhausted.iki:11)
```

### E0515 — generator already running

A generator asked for its own next value, or closed itself, while its body runs (through a variable that holds
it): it cannot give a value while it computes one.

```text
error[E0515]: the generator is already running: it cannot give its next value to itself
 --> generators/running_itself.iki:8:11
  |
8 |     yield holder[0].next();
  |           ^^^^^^^^^^^^^^^^
  |
  = note: stack trace (innermost call first):
            at selfish (generators/running_itself.iki:8)
            at <script> (generators/running_itself.iki:11)
```

### E0516 — function only declared

A function of a native module that the program was compiled with only through its declarations (`ikizamac
--natives`, `IKIZAMA_NATIVES`, a declarations file written by the application) was called outside of that application,
for example by `ikizama-dev run`: the tools know its signature, not its code. Run the program in the application that
defines the module (the `.ikb` made by `ikizamac` runs there, `Vm::loadFile()`).

```text
error[E0516]: 'stage::Actor::greet' is only declared (by stage.natives.json): the program runs in the application that defines its module
```

### E0517 — invalid UTF-8

Bytes that are not text in UTF-8: a byte that never belongs to UTF-8 (`\xc0`, `\xc1`, `\xf5` to `\xff`), a
continuation byte without its first byte, a sequence cut short, an overlong form, a surrogate (`\xed\xa0\x80`) or a
code point above `10FFFF`. It is the code of the `error` value that `b.toText()` returns (its message gives the byte and its
position), and a runtime error only in a `for` over the lines of a file (`fs::File.lines()`); `b.toTextLossy()` replaces each invalid part with `U+FFFD` instead.

```
const text = b"caf\xe9".toText();       // Latin-1, not UTF-8
if (text is error) {
    io::println(text.code);             // E0517
}
```

### E0518 — permission denied

A function of the standard library (or of the application) needed a permission that the program was not given:
reading or writing a file or a folder, an environment variable, the network, starting another program. The command-line
tools grant nothing by default: run the program again with the option that the message names (`--allow-read=<path>`,
`--allow-env=<name>`, ... or `--allow-all`; [tools.md](tools.md), "Permissions"); an application that embeds the VM
grants its permissions with `Options::permissions`. It is the code of the `error` value the function returns, before it
does anything; a function that cannot return an error stops the program with this runtime error, which a `catch` can
handle.

```text
error[E0518]: read access to "notes.txt" is not allowed: grant it with --allow-read=/home/me/notes.txt
```

### E0519 — the program exited

Not a failure: the program called `os::exit(code)`, which ends it at once. No `catch` handles it and the `finally`
blocks do not run. The tools exit with the code and print nothing; an application that embeds the VM gets
`Error::Kind::Exit` with `Error::exitCode` ([embedding.md](embedding.md)), and a debugger the end of the program.

```text
error[E0519]: the program exited with code 3
```

### E0520 — file closed or open the other way

A program used an `fs::File` after its `close()`, read a file open for writing or wrote a file open for reading
([stdlib.md](stdlib.md)), or moved the position of a file open for appending. A runtime error, a mistake of the program (a missing file is a value, E0521).

```text
error[E0520]: fs::File.readLine: the file "log.txt" is open for writing, not for reading
```

### E0521 — file not found

The code of the `error` value that a function of `fs` returns when the file, the folder or a folder of its path
does not exist: `fs::readFile`, `fs::openRead`, `fs::remove`, `fs::writeFile` in a folder that is missing...

```
const text = fs::readFile("notes.txt");
if (text is error) {
    io::println(text.code);           // E0521: cannot open "notes.txt": it does not exist
}
```

### E0522 — the system refused

The code of the `error` value that a function of `fs` (or `os::currentDirectory`) returns when the system refuses
what it asks for: the access is denied by the system (not by the permissions of the program, E0518), a folder where a
file is expected or the other way round, a folder that is not empty, a file larger than a string can hold, a full disk.
Its message gives the reason, in the words of the system when they are not one of these. It is a runtime error only when a
read fails in a `for` over the lines of a file (`fs::File.lines()`).

```text
cannot remove "photos": the folder is not empty
```

### E0523 — invalid command line

The code of the `error` value that `args::Parser.parse` returns for a command line that does not match its
declarations: an unknown option, an option without its value or with a value of the wrong type, a flag with a value, a
text that is not one of the choices of the option, an unknown command, a required argument missing, an argument too many.
Its message is ready to print, after the name of the command when it is about one (`add: the argument <title> is missing`); `parseOrExit` prints it with the usage
and ends the program with the exit code 2.

```text
wordcount: unknown option `--nope`
Usage: wordcount [options] [files...]
Run `wordcount --help` for the options.
```

### E0524 — invalid encoding

The code of the `error` value that `encoding::base64Decode`, `base32Decode`, `hexDecode` or `urlDecode` returns
for a text that is not an encoding: a character of another alphabet, a wrong length or padding, bits that are not 0 at the
end of base64 or base32, a `%` without its two digits, a decoded URL text that is not UTF-8.
Its message gives the reason and the position.

```text
invalid character in the base64 text at position 7
```

### E0525 — invalid JSON

The code of the `error` value that `json::parse` returns ([stdlib.md](stdlib.md)) for a text that is not JSON
(RFC 8259): a missing `,` or `:`, a comma before `]` or `}`, a name without quotes, a number with a leading zero or
beyond the range of a `real`, an unknown escape, a control character inside a string, text after the value, arrays and
objects nested deeper than 512 levels. Its message gives the line, the column (in characters) and the reason.

```
const value = json::parse("{\"a\" 1}");
if (value is error) {
    io::println(value.message);    // invalid JSON at line 1, column 6: expected ':'
}
```

### E0526 — JSON of another shape

The code of the `error` value that the `fromJson` of a class with `#[derive(json)]` returns for a value that
does not have the shape of its fields: not an object, a member missing (not a `T?` field), a value of another kind (a
string for an `int`, a real for an `int`), a name that is not a value of an enum, a text that is not a date, a
duration or a UUID. Its message gives the path of the
value (`$` is the value read, `.name` a member, `[2]` an element).

```text
cannot read a `Bag` from JSON: $.items[1] has no member "count" (the field `count` of `Item`)
```

### E0527 — assertion failed

`assert(condition)` or `assert(condition, message)` found its condition false. The message quotes the condition as
it is written, then the message given, and for a comparison of printable values the two values; a `catch` block can
handle it. test::snapshot fails with this code too when the text of the value is not the saved one, and test::fail
always does: the test runner reports these tests as failed, the other runtime errors as errors.

```text
error[E0527]: assertion `ratio(1, 0) > 0.0` failed
  left: 0
  right: 0
 --> testing/assert_uncaught.iki:8:5
  |
8 |     assert(ratio(1, 0) > 0.0);
  |     ^^^^^^^^^^^^^^^^^^^^^^^^^
  |
  = note: stack trace (innermost call first):
            at check (testing/assert_uncaught.iki:8)
            at <script> (testing/assert_uncaught.iki:11)
```

### E0528 — snapshot without the test runner

test::snapshot compares the text of a value with a file kept by the test runner: it works only in the tests that
`ikizama-dev test` (or Vm::runTests() of the embedding API) runs, where the snapshots have a place, next to the test
file (`<file>.snapshots/<name>.txt`). Also two snapshots with the same name in one run.

```text
error[E0528]: test::snapshot works only in the tests run by the test runner (`ikizama-dev test`): there is nowhere to keep the snapshot `report`
```

### E0529 — not a date, a time or a duration

The code of the `error` value that `time::Date::parse`, `time::DateTime::parse` and `time::Duration::parse` return
([stdlib.md](stdlib.md)) for a text of another form, or for a day or a time that does not exist. Its message tells the form
expected, or what does not exist. (A pattern, a zone or a language that is wrong is a mistake of the program: E0505.)

```
const day = time::Date::parse("2026-02-30");
if (day is error) {
    io::println(day.message);    // "2026-02-30" is not a date: the month 2 of 2026 has no day 30
}
```

### E0530 — not a UUID

The code of the `error` value that `uuid::Uuid::parse` returns ([stdlib.md](stdlib.md#uuid)) for a text that is not a
UUID in one of its forms, and `uuid::Uuid::fromBytes` for bytes that are not 16.

```
const id = uuid::Uuid::parse("f81d4fae");
if (id is error) {
    io::println(id.message);    // "f81d4fae" is not a UUID: expected the form f81d4fae-7dec-11d0-a765-00a0c91e6bf6
}
```

### E0531 — not a regular expression

The code of the `error` value that `regex::Regex::parse` returns ([stdlib.md](stdlib.md#regex)) for a text that is not
a regular expression. Its message tells what is wrong and where (an index of the pattern, from 0). A wrong pattern given to
`regex::Regex(...)` is a mistake of the program: E0352 when compiling, E0505 at run time.

```
const pattern = regex::Regex::parse("[a-z");
if (pattern is error) {
    io::println(pattern.message);    // "[a-z" is not a regular expression: a `[` without its `]` (at the index 0)
}
```

### E0532 — regular expression too complex for the text

A search of the library `regex` needs more than 64 MB for the ways it has still to try: a repeated group with
alternatives, such as `(a|b)*`, on a text of millions of characters. Write the repetition so that it has one way to match:
a set (`[ab]*`), or a possessive repetition (`(?:a|b)*+`), which never goes back.

## Linking

A program that imports compiled libraries ([libraries.md](libraries.md)) is linked to them before it runs: the
errors below stop it before anything runs (exit code 4 of `ikizama`, `Error::Kind::Link` of the embedding API).

### E0600 — library not found

The program, or a library it imports, needs a library that is not in the search path (`--lib-path`, `IKIZAMA_PATH`,
`lib/ikizama` of the installation; the libraries of the application that embeds the VM).

```text
error[E0600]: cannot find the library `geo`
  = note: the program imports it
  = note: looked for `<name>.ikl` in `libs`
```

### E0601 — incompatible library

The library was found, but it is not the one the program was compiled with: a name the program uses is not exported
any more, or with another kind (a variable became a constant) or type; a method changed its type; a class whose
instances or fields the program uses has other fields; an enum whose values or variants the program uses has other
ones. Compile the program again with the installed library, or
install a version that has what the program uses.

```text
error[E0601]: the library `geo` 2.0.0 exports `area` with type `(real, int) -> real`
  = note: the program was compiled with `geo` 1.0.0, where it has the type `(real, real) -> real`
  = note: compile it again with the version of the library that is installed
```

### E0602 — libraries that import each other

The libraries a program needs import each other (`b` imports `a`, and the installed `a` imports `b`): possible
only with versions compiled at different times. A library runs after the ones it imports, so they cannot form a
cycle.

### E0603 — invalid library

The file of a library cannot be used when the program is linked: as E0223, found when the program runs.

A `.ikb` file that is not valid (truncated, corrupted, wrong version, code rejected by the bytecode verifier) is
not a runtime error: it is refused when it is loaded, before running anything (`BytecodeFormatException`, see
[docs/bytecode-format.md](bytecode-format.md)).

## Projects

The errors of a project file (`project.iki`, [projects.md](projects.md)), found when `ikizama-build` evaluates it; the
other errors of the compiler and of the run can happen there too.

### E0800 — invalid declaration in a project file

A target or the project is declared with something that cannot be: a name that is not the one of a library or of a target, a
source that is not an Ikizama file of the project, a path that leaves its folder, no sources, no targets.

```text
error[E0800]: the source `src/app.iki` of `app` is not a file of the project
 --> project.iki:3:13
  |
3 | const app = build::executable(name: "app", main: "src/app.iki");
  |             ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
```

### E0801 — two targets with the same name

The name of a target is the one of its output and of the command line: the targets of a project, of any kind, have
different names.

```text
error[E0801]: two targets of the project have the name `app`
```

### E0802 — project declared twice

`build::project()` is called once, with all the targets.

### E0803 — no project declared

The project file ended without calling `build::project()`.

```text
error[E0803]: `project.iki` does not declare a project
  = help: call `build::project(name: "...", targets: [...]);` at the end of the file
```

### E0804 — a dependency that cannot be used

`build::path()` or `build::git()` names something that is not a project: a folder or a repository without `project.iki`, an
absolute path, a URL that git should not get, a range of versions that is not valid; or the project has errors in its
project file (shown first), has no library with that name, or uses the project that uses it.

```text
error[E0804]: there is no project in `../geometry` (no file `project.iki`)
 --> project.iki:3:18
  |
3 | const geometry = build::path("../geometry");
  |                  ^^^^^^^^^^^^^^^^^^^^^^^^^^
```

### E0805 — no version is good for everyone

A project is used in one version. No version is in the ranges asked for, by one project or by several: change a range, or
use another version of the project that asks for it ([projects.md](projects.md), "Versions").

```text
error[E0805]: no version of `https://example.com/geometry` is the one asked for:
  `project.iki` asks for version >=2
  `../shapes/project.iki` asks for version >=1.2, <2
```

### E0806 — a repository that cannot be downloaded

`git` is not installed or gave an error (shown), the repository has no such tag, branch or commit, the cache cannot be
written, or the files of a commit are not the ones that the lock file remembers: the repository was changed in a way that
must not go unnoticed (`ikizama-build update` accepts it).

```text
error[E0806]: the repository `https://example.com/geometry` has no tag v3.0.0
```

## Edit and continue

While a program runs, under the debugger (**Ikizama: Apply Changes**, or a file saved while the program is paused in VS
Code) or from the embedding API (`Vm::reload()`, [embedding.md](embedding.md)), its sources compiled again can replace
its functions: each function that changed runs its new code from its next call, the values of the program live
on. A change that those values depend on is refused, with nothing applied (`Error::Kind::Reload`): restart the program
to run it. The errors below are not reported by the compiler; each points at the declaration in the changed source.

```text
error[E0700]: the signature of `greet` changed
 --> main.iki:4:5
  |
4 | fun greet(name : string, times : int) : string {
  |     ^^^^^
  |
  = note: the running program keeps values that depend on it
  = help: restart the program to run it with this change
```

### E0700 — signature of a function changed

The parameters (their number or types) or the return type of a function changed: its closures and the code that calls
it, already made, pass the old arguments. The names of the parameters can change.

### E0701 — variables used by a function changed

A function uses other variables of the code around it (a variable of the enclosing function, a top-level variable), or
one of them has another type: the closures of the function already made hold the variables it used before.

### E0702 — top-level declarations changed

A top-level variable, constant or function is new, moved among the top-level declarations, became another kind of
declaration, or a variable or constant has another type. The top-level code ran once and does not run again: a new
variable would have no value, a moved one would read another.

### E0703 — class changed

The fields of a class (their names, types or order), its methods (new, removed or with another signature), its base
class, its type parameters or its constraints (`#[derive]`, `#[implements]`) changed, or the class is new: its
instances and its class object are already made. The bodies of the methods can change.

### E0704 — enum changed

The values of an enum, or the variants of an enum with data and the types of their fields, changed: the values already
made hold the old ones. A new enum is accepted.

### E0705 — imports of compiled libraries changed

The names that the program imports from compiled libraries changed (another library, another name, another type): the
program was linked to them when it started.
