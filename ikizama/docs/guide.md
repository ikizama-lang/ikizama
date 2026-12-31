# The Ikizama language guide

Ikizama is a statically typed language compiled to bytecode and run by a virtual machine. It is meant for command-line
scripts and for scripting inside an application (a game, a tool). This guide goes through the whole language, one
topic at a time, with examples. If you have never written a program in Ikizama, start from
[getting-started.md](getting-started.md).

Where to go for more:

- [grammar.md](grammar.md): the reference of the language, the grammar and every rule in detail, with the error codes;
- [stdlib.md](stdlib.md): every function of the standard library;
- [errors.md](errors.md): every error and warning, with examples (also `ikizamac --explain E0300`);
- [tools.md](tools.md): the command-line tools; [projects.md](projects.md): projects; [libraries.md](libraries.md): compiled libraries;
  [embedding.md](embedding.md): Ikizama inside a C++ application;
- [`examples/tour.iki`](../examples/tour.iki): a runnable tour of the language, in the order of this guide.

Every code example of this guide is a complete program (the `ikizama` blocks are compiled and run by a check of the
guide); blocks marked `text` show code that does not compile, with the error it gives.

## Contents

1. [Getting started](#1-getting-started)
2. [Programs, statements and comments](#2-programs-statements-and-comments)
3. [Values, variables and constants](#3-values-variables-and-constants)
4. [Operators](#4-operators)
5. [Strings](#5-strings)
6. [Control flow](#6-control-flow)
7. [Functions](#7-functions)
8. [Lists, maps and tuples](#8-lists-maps-and-tuples)
9. [Unions and optional values](#9-unions-and-optional-values)
10. [Type aliases and `typeof`](#10-type-aliases-and-typeof)
11. [Enums](#11-enums)
12. [`match`](#12-match)
13. [Generic functions](#13-generic-functions)
14. [Classes](#14-classes)
15. [Inheritance](#15-inheritance)
16. [Errors](#16-errors)
17. [Generators](#17-generators)
18. [Namespaces, modules and libraries](#18-namespaces-modules-and-libraries)
19. [Attributes](#19-attributes)
20. [The standard library](#20-the-standard-library)
21. [Tests](#21-tests)
22. [Diagnostics and warnings](#22-diagnostics-and-warnings)
23. [Versions and compatibility](#23-versions-and-compatibility)
24. [Quick reference](#24-quick-reference)

## 1. Getting started

```ikizama
import io;

io::println("Hello, world!");
```

Save it as `hello.iki` and run it:

```text
$ ikizama-dev run hello.iki          # compile and run in one step
Hello, world!

$ ikizamac hello.iki                 # compile to hello.ikb
$ ikizama hello.ikb                  # run the compiled program
Hello, world!
```

`ikizamac` checks the whole program before anything runs: a type error is reported at compile time, with the position
and an explanation, in the style of the Rust compiler. The `.ikb` file runs on every platform. The VS Code extension
(`editors/vscode`) adds highlighting, completion, hover, go to definition, rename and the diagnostics while typing.

There is no `print` statement: printing is a function of the standard library, `io::println`. `use io::println;`
gives it a short name:

```ikizama
import io;
use io::println;

println("short");
```

## 2. Programs, statements and comments

A program is a file of declarations and statements, run from top to bottom. The imports come first. Statements end
with `;`, blocks are between braces.

```ikizama
// A line comment.
/* A block comment: on any number of lines, /* and nested */, so code with comments can be commented out. */
import io;

const answer = 6 * 7;
io::println(answer);
```

The `//` comments just before a declaration are its documentation (shown by the editor when hovering its name).

Names are ASCII: letters, digits and `_`, not starting with a digit. The keywords and the words reserved for later
versions cannot be names (list in the [quick reference](#24-quick-reference)). A name starting with `_` silences the
warnings about unused names.

If the last statement of the script is an expression, its value is the value of the script (`ikizama-dev run` shows
it); otherwise expression statements discard their values.

## 3. Values, variables and constants

The basic types:

| Type | Values |
|---|---|
| `bool` | `true`, `false` |
| `int` | 64-bit signed integers: `42`, `-7`, `0` |
| `real` | 64-bit floating point: `3.14`, `2.0`, `0.001` (there is no notation with an exponent) |
| `string` | Unicode text: `"hello"`, `'single quotes too'` |
| `none` | the single value `none` (no value) |

`var` declares a variable, `const` a constant (which cannot be assigned again). The type is written after `:` or
inferred from the value:

```ikizama
import io;

var count : int = 3; // written type
var name = "Hana";   // inferred: string
const pi = 3.14159;  // a constant
var total : int;     // without a value: the default of its type (0)
count = count + 1;
name = name + "!";
total += count;
io::println($"{count} {name} {pi} {total}");
```

The defaults are `false`, `0`, `0.0`, `""` and `none`; empty lists and maps for containers. A variable of a class,
function, enum or `error` type has no default: it must be given a value.

An `int` literal is a `real` where a `real` is expected:

```ikizama
import io;

fun area(width : real, height : real) : real {
    return width * height;
}

const side : real = 3; // 3.0
const sizes : list<real> = [1, 2.5];
io::println(area(side, 2) + sizes[0]); // 7
```

Only a literal: there are **no implicit conversions** of values, and an operator takes operands of one type, so
`side * 2` is a compile error (write `side * 2.0`). Conversions are methods of the values:

```ikizama
import io;

const n = 7;
const x = n.toReal() / 2.0;      // 3.5
io::println(x.round());          // 4: the nearest int (`x.trunc()` towards zero)
io::println("42".toInt() + 1);   // 43 (`"2.5".toReal()` for a real)
io::println(n.toString() + "!"); // "7!"
```

A `string` plus any basic value concatenates its text: `"count: " + 3` is `"count: 3"`.

A constant whose value is known at compile time is replaced by its value in the code; an expression of constants that
fails (a division by a constant zero) is then a compile error, not a runtime one.

## 4. Operators

From the highest precedence to the lowest:

| Operators | Meaning |
|---|---|
| `f(x)` `a.b` `a[i]` `x?` `x?.m` | call, member, index, error propagation, optional chaining |
| `!` `-` `~` | not, negation, bitwise not |
| `*` `/` `%` | multiplication, division, remainder |
| `+` `-` | addition (and string concatenation), subtraction |
| `<<` `>>` | shifts |
| `&` | bitwise and |
| `^` | bitwise xor |
| `\|` | bitwise or |
| `??` | the value, or an alternative when it is `none` |
| `<` `<=` `>` `>=` `is` | comparisons, type test |
| `==` `!=` `===` `!==` | equality, identity (the same object) |
| `and` (`&&`) | logical and |
| `or` (`\|\|`) | logical or |
| `=` `+=` `-=` `*=` `/=` `%=` `&=` `\|=` `^=` `<<=` `>>=` | assignments (right-associative) |

```ikizama
import io;

io::println(7 / 2);       // 3: the division of ints truncates towards zero
io::println(-7 % 2);      // -1: the remainder has the sign of the dividend
io::println(7.0 / 2.0);   // 3.5
io::println(2 + 3 * 4);   // 14
io::println((5 & 3) | 8); // 9
io::println(1 << 4);      // 16
io::println(3 > 2 and !(1 == 2));
var total = 10;
total += 5;
total *= 2;
io::println(total); // 30
```

Rules worth knowing:

- arithmetic works on two `int` or two `real`, never mixed; an `int` overflow and a division by zero are runtime
  errors (never a silent wrap-around); shifts by less than 0 or more than 63 are errors too;
- `==` and `!=` compare two values of the same type (`none` only with `none`); functions are not comparable; lists,
  maps and the other containers by their content; instances of classes by identity, unless the class compares its
  values (`#[derive(equatable)]`, [Classes that compare and print](#classes-that-compare-and-print)); `===` and `!==`
  always tell whether two objects are the same one;
- `<`, `<=`, `>`, `>=` compare `int`, `real`, `string`, the values of an enum and the instances of a class declared
  `ordered`;
- `and` and `or` take `bool` and evaluate the right operand only when needed;
- unlike C, the bitwise operators bind more than the comparisons: `x & 1 == 0` is `(x & 1) == 0`;
- an assignment is an expression whose value is the assigned value (`a = b = 1`); in a compound assignment the target is
  evaluated once (`items[next()] += 1` calls `next` once).

**Ways to write a number.** An `int` can be written in hexadecimal, binary or octal, and `_` can separate the digits of
any number:

```ikizama
import io;

const color = 0x3366ff;
const flags = 0b1010 | 0b0001;
const permissions = 0o755;
const population = 125_400_000;
io::println($"{color} {flags} {permissions} {population}"); // 3368703 11 493 125400000
io::println($"{color:x} {flags:b}");                        // 3366ff 1011
```

A decimal `int` has no leading zeros: `0755`, an octal number in C, is an error. A literal is never negative by itself:
the largest one is `0x7fffffffffffffff`.

Powers, absolute values and the other functions of numbers are in `math` (`math::pow`, `math::abs`...); the
conversions are methods (`n.toReal()`, `x.round()`, `x.trunc()`).

## 5. Strings

Strings are between `"` or `'`, on one line, with the escapes `\n`, `\r`, `\t`, `\\`, `\'`, `\"` and `\u{...}` (a
character by its code point):

```ikizama
import io;

io::println("tab:\tdone, smile: \u{1F600}");
io::println('say "hi"');
io::println(r"C:\games\new"); // raw: no escapes
io::println("""
    a multi-line string,
      indented as the code: the indentation of the closing line is removed
    """);
```

**Interpolation.** `$"..."` holds expressions between braces; `{{` and `}}` are braces in the text. After the
expression, `:` starts a format specification:

```ikizama
import io;

const name = "Hana";
const hp = 42;
const ratio = 0.756;
io::println($"{name} has {hp} HP ({ratio * 100.0:.1}%)");
io::println($"[{hp:5}] [{hp:<5}] [{hp:05}] [{255:x}] [{name:*^8}] [{ratio:+.2}]");
```

The specification is `[[fill]align][+][0][width][.precision][kind]`: alignment `<` `>` `^`, `+` for the sign, `0` to
pad numbers with zeros, the width and precision (decimals of a real, maximum characters of a string), the kind `x`
`X` `b` `o` (ints in hexadecimal, binary or octal) or `e` `f` (reals). The compiler checks it against the type of the value. The
same specifications are used by `format` for templates that come from data:
`"{0} of {1:.2}".format([0.5, 2.0])`.

**Methods.** A string has the methods of the text: no import is needed.

```ikizama
import io;

const line = "  apples, pears,plums ";
const fruits = line.trim().split(",");
io::println(fruits.length());                       // 3
io::println(fruits[1].trim().toUpper());            // PEARS
io::println(line.contains("pear"));                 // true
io::println("konnichiwa".find("chi"));              // 5
io::println("konnichiwa".find("i", from: 5));       // 7
io::println("a-b-c".replace("-", "+"));             // a+b+c
io::println("ab".repeat(3));                        // ababab
io::println("{0:.2} + {1:.2}".format([1.5, 2.25])); // 1.50 + 2.25
```

They are the functions of the library `strings` ([stdlib.md](stdlib.md)), with the string as first argument
(`strings::trim(line)` is `line.trim()`). A method is also a value, bound to its string: `const size = line.length;`.

`toInt()` and `toReal()` stop the program when the text is not a number; for a text that comes from outside,
`toIntOrNone()` and `toRealOrNone()` give `none`. Others take a text apart or lay it out:

```ikizama
import io;

const setting = "color = red = 0xff";
const parts = setting.split("=", limit: 2);
io::println(parts[1].trim());                      // red = 0xff
io::println("one\ntwo\n".lines());                 // ["one", "two"]
io::println("12a".toIntOrNone() ?? 0);             // 0
io::println("ff".toInt(base: 16));                 // 255
io::println((255).toBase(2));                      // 11111111
io::println("7".padStart(3, "0"));                 // 007
io::println("name".padEnd(8, ".") + "Hana");       // name....Hana
io::println("report.txt".removeSuffix(".txt"));    // report
io::println("a very long title".truncate(10));     // a very lo…
io::println("hello".capitalize());                 // Hello
io::println("Straße".equalsIgnoreCase("STRASSE")); // true
```

The methods count **characters** (code points), not bytes: `"日本".length()` is 2. The user-perceived characters
(graphemes) and the Japanese scripts are in `utf8`.

### Bytes

Binary data (the contents of a file, a hash, a network message) is `bytes`: an immutable sequence of bytes, written
`b"..."` with ASCII characters and `\xNN` escapes. `b[i]` is a byte, an `int` from 0 to 255; bytes compare byte by
byte, join with `+`, and are keys of maps like strings. They are not text: `s.toBytes()` gives the bytes of a string in
UTF-8, `b.toText()` the text of bytes, or an `error` when they are not UTF-8.

```ikizama
import io;
import bytes;

const header = b"GIF89a\x01\x00";
io::println(header);                    // b"GIF89a\x01\x00"
io::println(header.length());           // 8
io::println(header[0]);                 // 71, the byte of `G`
io::println(header.startsWith(b"GIF")); // true
io::println(header.slice(0, 3) + b"!"); // b"GIF!"
var sum = 0;
for (byte in header) {
    sum += byte;
}
io::println(sum);

const encoded = "日本".toBytes(); // UTF-8: three bytes per character
io::println(encoded.length());    // 6
const text = encoded.slice(0, 3).toText();
if (text is string) {
    io::println(text); // 日
}
const broken = encoded.slice(0, 2).toText();
if (broken is error) {
    io::println(broken.code); // E0517: a character cut in two
}
io::println(encoded.slice(0, 2).toTextLossy()); // the replacement character, U+FFFD
io::println(bytes::fromList([72, 105]));        // b"Hi"
```

The numbers in binary data are read and written with their size in bytes; `bigEndian: true` for the most significant
byte first:

```ikizama
import bytes;
import io;

const message = b"PT" + bytes::fromInt(640, size: 2) + bytes::fromReal(0.5);
io::println(message.readInt(2, size: 2));                      // 640
io::println(message.readReal(4));                              // 0.5
io::println(b"\x02\x80".readInt(0, size: 2, bigEndian: true)); // 640
io::println(bytes::random(16).length());                       // 16 bytes that nobody can guess: a token, a key
```

The methods are the functions of the module `bytes` ([stdlib.md](stdlib.md)): `length`, `slice`, `split`, `find`,
`contains`, `replace`, `repeat`, `toText`, `toList`, ...; the module also has `bytes::fromList` (a list of ints) and
`bytes::join`.

## 6. Control flow

```ikizama
import io;
import math;

const hp = math::abs(-30); // computed at run time (a constant condition would be a warning)
if (hp > 50) {
    io::println("strong");
}
elif (hp > 20) {
    io::println("fine");
}
else {
    io::println("weak");
}

// `if` is also an expression: the `else` is required, the values have one type.
const state = if (hp > 50) "full" elif (hp > 0) "hurt" else "down";
io::println(state);
```

Conditions are `bool`: `if (count)` with an `int` is an error.

**Loops.** `while`, a C-style `for`, and `for ... in` over lists, maps and `Enum::values()`:

```ikizama
import io;

var n = 0;
while (n < 3) {
    n += 1;
}

for (var i = 0; i < 6; i += 1) {
    if (i % 2 == 0) {
        continue; // to the next iteration
    }
    if (i > 4) {
        break; // out of the loop
    }
    io::println(i);
}

for (name in ["Hana", "Ren"]) {
    io::println(name);
}
for (index, name in ["Hana", "Ren"]) {
    io::println($"{index}: {name}");
}
```

A loop can have an `else`, which runs when the loop ends because its condition became false, not when it is left
with `break` (as in Python) — useful for searches:

```ikizama
import io;

const items = [3, 8, 5];
for (x in items) {
    if (x > 7) {
        io::println($"found {x}");
        break;
    }
}
else {
    io::println("nothing above 7");
}
```

**Labels.** A loop can have a label, `@` and a name; `break @outer` and `continue @outer` act on that loop from a
loop inside it:

```ikizama
import io;

@outer: for (var row = 0; row < 3; row += 1) {
    for (var column = 0; column < 3; column += 1) {
        if (row * column == 2) {
            io::println($"{row} x {column} = 2");
            break @outer;
        }
    }
}
```

Every iteration has its own loop variable: a closure made in an iteration keeps the value of that iteration.

## 7. Functions

```ikizama
import io;

fun area(w : real, h : real) : real {
    return w * h;
}

fun greet(name : string) { // no return type: it returns `none`
    io::println("hi " + name);
}

io::println(area(2.0, 3.5));
greet("Hana");
```

The parameters and the return type are written; a function with a return type must return a value on every path (the
compiler checks it). Functions are **hoisted**: they can be called before their declaration, and the functions of a
block can call each other (mutual recursion). Functions can be declared inside other functions and blocks.

**Default values and named arguments.** A parameter can have a default value, an expression computed at each call
that leaves the argument out; it can use the parameters before it. The arguments can be named, after the positional
ones, in any order:

```ikizama
import io;

fun greet(name : string, greeting : string = "Hello", times : int = 1) : string {
    var text = "";
    for (var i = 0; i < times; i += 1) {
        text += greeting + ", " + name + "! ";
    }
    return text;
}

fun range(start : int, end : int = start + 10) : string {
    return $"{start}..{end}";
}

io::println(greet("Hana"));
io::println(greet("Hana", "Hi"));
io::println(greet("Hana", times: 2));
io::println(greet(times: 3, name: "Ren", greeting: "Yo"));
io::println(range(1));
```

The parameters with a default value come after the others. The arguments are evaluated in the order they are written,
whatever the order of the names. The functions of the standard library have names and default values too:
`text.find("b", from: 2)`.

**Functions are values.** A function type is written `(int, string) -> bool`; a function can be stored, passed and
returned:

```ikizama
import io;

fun twice(f : (int) -> int, x : int) : int {
    return f(f(x));
}
fun addThree(x : int) : int {
    return x + 3;
}
const op : (int) -> int = addThree;
io::println(twice(op, 1)); // 7
```

A function value has no parameter names nor default values: it is called with every argument, in order.

**Anonymous functions.** `fun (x : int) : int { ... }` with a block, or `(x) => value` for a single value. Where a
function type is expected (an argument, a variable with a type) the types of the parameters can be left out:

```ikizama
import io;

fun twice(f : (int) -> int, x : int) : int {
    return f(f(x));
}
io::println(twice((x) => x * 10, 2)); // 200
io::println(twice(fun (x) {
    const doubled = x * 2;
    return doubled + 1;
}, 1)); // 7
const add = (a : int, b : int) => a + b;
io::println(add(2, 3));
```

**Closures.** A function captures the variables around it **by reference**: it sees their later changes, and they live
as long as the function does:

```ikizama
import io;

fun makeCounter(step : int) : () -> int {
    var count = 0;
    fun next() : int {
        count += step;
        return count;
    }
    return next;
}
const byTen = makeCounter(10);
byTen();
io::println(byTen()); // 20
```

A function can be called from any expression of function type: `makeAdder(1)(2)`, `((x : int) => x)(1)`.

Limits: 255 parameters, 255 arguments and 255 captured variables per function; at most 10 000 nested calls (a "stack
overflow" runtime error beyond).

## 8. Lists, maps and tuples

`list<T>` and `map<K, V>` are the main built-in containers (with `set<T>`, `deque<T>` and `heap<T>`, below):

```ikizama
import io;

const primes : list<int> = [2, 3, 5, 7];
primes.push(11);
io::println(primes.length()); // 5
io::println(primes[0]);       // 2
primes[0] = 1;
io::println(primes.contains(5)); // true
io::println(primes.pop());       // 11

const ages : map<string, int> = {"Hana": 17, "Ren": 19};
ages["Mio"] = 16; // adds the key
io::println(ages["Ren"]);
io::println(ages.get("Nobody", 0));
for (who, age in ages) {
    io::println($"{who} is {age}");
}
io::println(primes);                 // [1, 3, 5, 7]
io::println($"the ages are {ages}"); // the ages are {"Hana": 17, "Ren": 19, "Mio": 16}
```

A container is printed when its elements can be, on one line; the strings inside it are between quotes, so that
`["a, b"]` and `["a", "b"]` do not look the same.

- The type of a literal comes from its elements, or from where it goes when it is empty
  (`var names : list<string> = [];`).
- Lists: `length()`, `push(x)`, `pop()`, `insert(i, x)`, `removeAt(i)`, `contains(x)`, `indexOf(x)`, `clear()`. Maps:
  `length()`, `contains(k)`, `get(k, default)`, `getOrInsert(k, default)`, `remove(k)`, `keys()`, `values()`,
  `clear()`. The parameters have names: `primes.insert(index: 0, value: 1)`.
- Reading an index out of range, or a key that is not there, is a runtime error; `get` gives a default instead, and
  `getOrInsert` adds it.
- The keys of a map are `int`, `string`, `bool`, an enum or a tuple of them; a map keeps its keys in the order they
  were added.
- Lists and maps are **references**: an assignment shares them; `==` compares their content, `===` tells whether they
  are the same one.
- `for (x in list)`, `for (i, x in list)`, `for (k in map)`, `for (k, v in map)`. Adding or removing elements while
  iterating stops the program with an error.

**Sets, deques and heaps.** Three more containers, written like a list or a map:

```ikizama
import io;

const seen : set<string> = {"tea", "rice"};
io::println(seen.add("tea"));       // false: already there
io::println(seen.contains("rice")); // true
const other : set<string> = {"rice", "miso"};
io::println(seen.intersection(other).toList()[0]); // rice

const line : deque<string> = ["Hana", "Ren"]; // a list literal where a deque goes
line.pushFront("Mio");
io::println(line.popFront()); // Mio: from the front
io::println(line.pop());      // Ren: from the back

const tasks : heap<int> = [5, 1, 3];
tasks.push(2);
io::println(tasks.pop());  // 1: the smallest first
io::println(tasks.peek()); // 2
```

- A **set** has each element once, in the order they were added; `{a, b}` makes one (`{}` is an empty map, or an
  empty set where a set goes). Its elements are keys, like the ones of a map. `union`, `intersection` and
  `difference` make new sets.
- A **deque** is a list that grows and shrinks at both ends (`push`/`pop` at the back, `pushFront`/`popFront` at the
  front); `q[i]` reads and writes its elements.
- A **heap** gives its smallest element first (`pop`, `peek`); its elements are `ordered`. It is not iterated with
  `for` (its order is not the one of its elements): `toList()` gives them sorted.

**Collection functions.** Lists, deques and sets have the usual functions as methods; the ones that take a function
are made for lambdas (chapter 7), whose parameters take the type of the elements:

```ikizama
import io;

const words = ["kiwi", "fig", "banana", "apple"];
io::println(words.map((w) => w.length()).join(" "));            // 4 3 6 5
io::println(words.filter((w) => w.length() > 3).join(" "));     // kiwi banana apple
io::println(words.sorted().join(" "));                          // apple banana fig kiwi
io::println(words.sortedBy((w) => w.length()).join(" "));       // fig kiwi apple banana
io::println(words.reduce(0, (total, w) => total + w.length())); // 18
io::println(words.any((w) => w.startsWith("b")));               // true
io::println(words.find((w) => w.length() == 5));                // apple
io::println(words.slice(1, 3).join(" "));                       // fig banana

const scores = [7, 3, 9, 3];
scores.sort((a, b) => b - a);                                 // in place, largest first
io::println(scores.join(" "));                                // 9 7 3 3
io::println($"{scores.min()} {scores.max()} {scores.sum()}"); // 3 9 22
for (n, times in scores.counts()) {
    io::println($"{n}: {times}"); // 9: 1, 7: 1, 3: 2
}

var total = 0;
for (i in range(0, 10, 2)) { // 0 2 4 6 8
    total += i;
}
io::println(total); // 20
```

- `sort()`, `sortBy(key)` and `reverse()` change the list; `sorted()`, `sortedBy(key)` and `reversed()` make a new one.
  Sorting is stable (equal elements keep their order); without a function it uses `<` (the elements are `ordered`),
  with `sort((a, b) => ...)` `a` goes first when the function gives a negative number.
- `map` gives a list, `filter` a container of the same kind; `any`, `all`, `count`, `find` (`none` when there is
  none), `findIndex` (-1) test the elements with a function; `reduce(initial, f)` combines them.
- `min()`, `max()`, `sum()`, `join(separator)` and `counts()` (how many times each element is there) need elements
  that can be compared, added, printed or used as keys. A map has `sortedKeys()` and `items()` (its pairs as tuples).
- `range(start, end, step = 1)` gives the ints from `start` before `end`; `for (i in range(...))` counts without
  making a list. `range` is not a keyword: a declaration of the name hides it.
- The function must not add or remove elements of the container it goes over (a runtime error, as in a `for`).

Some more, to take a container apart and put it together again:

```ikizama
import io;

const words = ["kiwi", "fig", "banana", "apple", "avocado"];
io::println(words.take(2));                                // ["kiwi", "fig"]
io::println(words.first() ?? "nothing");                   // kiwi
io::println(words.groupBy((w) => w.substring(0, 1))["a"]); // ["apple", "avocado"]
io::println(words.maxBy((w) => w.length()));               // avocado
io::println(words.sumBy((w) => w.length()));               // 25
const (short, long) = words.partition((w) => w.length() < 5);
io::println($"{short} {long}");                   // ["kiwi", "fig"] ["banana", "apple", "avocado"]
io::println(["ann", "bo"].zip([31, 25]).toMap()); // {"ann": 31, "bo": 25}
io::println([1, 2, 3, 4, 5].chunked(2));          // [[1, 2], [3, 4], [5]]

const ages = {"ann": 31, "bo": 25};
io::println(ages.getOrNone("cy") ?? 0);                   // 0
io::println(ages.filter((_name, age) => age > 30));       // {"ann": 31}
io::println(ages.removeIf((name, _age) => name == "bo")); // 1: how many were removed
```

`first()`, `last()` and `getOrNone(key)` give `none` when there is nothing; `isEmpty()` and `copy()` are in every
container. The whole list is in [stdlib.md](stdlib.md), "Containers".

**Tuples.** `(int, string)` is a fixed group of values, written `(1, "a")`: a function returns several values in one,
and the names take them apart (**destructuring**):

```ikizama
import io;

fun divmod(a : int, b : int) : (int, int) {
    return (a / b, a % b);
}

const (q, r) = divmod(17, 5);
io::println($"{q} {r}"); // 3 2
const result = divmod(9, 4);
io::println(result.0 + result.1); // 3: the elements are .0, .1...
io::println(result);              // (2, 1)

const people : list<(string, int)> = [("Hana", 17), ("Ren", 19)];
for ((name, age) in people) {
    io::println($"{name} is {age}");
}
const (first, _) = people[0]; // `_` leaves an element out
io::println(first);

var a = 1;
var b = 2;
(a, b) = (b, a);         // a swap
io::println($"{a} {b}"); // 2 1

const distances : map<(string, string), int> = {("Tokyo", "Osaka"): 500};
io::println(distances[("Tokyo", "Osaka")]);
io::println((1, "b") < (2, "a")); // true: the first different element decides
```

- A tuple has at least two elements and cannot be changed (`t.0 = 1` is an error: make another tuple).
- `==` compares the elements; `<` and the others compare the first element that differs; a tuple of keys is a key of
  a map, a tuple of printable values is printed and interpolated.
- Destructuring nests (`const (a, (b, c)) = ...`) and works in `for`: `for (i, (a, b) in pairs)`.

## 9. Unions and optional values

`int | string` is the type of a value that is an `int` or a `string`. `T?` is `T | none`: an optional value.

```ikizama
import io;

fun describe(value : int | string | none) : string {
    if (value is int) {
        return "the int " + (value + 1); // here `value` is an int
    }
    elif (value is string) {
        return "the string " + value.toUpper();
    }
    return "nothing";
}
io::println(describe(7));
io::println(describe("abc"));
io::println(describe(none));
```

`x is T` tests the type of the value, and the compiler **narrows** the type where the test holds: in the branch, in the
`else` (the other members), after `if (x is none) { return; }`, on the right of `and`/`or`. `x == none` and
`x != none` narrow too. Before a test only `==` and `!=` can be used on a union: the compiler asks for the test.
Assigning the variable ends the narrowing.

**Optional values.** `a ?? b` is `a`, or `b` when `a` is `none` (`b` is evaluated only then). `x?.m` is `none` when
`x` is `none`, otherwise the member: the rest of the chain is skipped, also a call or an assignment at its end:

```ikizama
import io;

class User {
    public var name : string;
    public var manager : User? = none;
    fun init(name : string) {
        this.name = name;
    }
}
const nickname : string? = none;
io::println(nickname ?? "anonymous");

const hana = User("Hana");
io::println(hana.manager?.name ?? "no manager");
hana.manager = User("Ren");
io::println(hana.manager?.name ?? "no manager");
```

A union is printed, interpolated and converted by `toString()` by the type of its value.

**Any types can be mixed.** An `int` and the values of enums, lists or maps of different types, functions of
different types: every value knows its type at run time, so `is` and `typeof` tell them apart:

```ikizama
import io;

enum Color { Red, Green }

fun describe(value : int | Color | list<int> | list<string>) : string {
    if (value is Color) {
        return "the color " + value.name();
    }
    elif (value is int) {
        return "the int " + value;
    }
    elif (value is list<int>) {
        return "ints: " + value.length();
    }
    return "strings: " + value.length();
}
io::println(describe(0));            // the int 0
io::println(describe(Color::Green)); // the color Green
io::println(describe([1, 2, 3]));    // ints: 3
io::println(describe(["a"]));        // strings: 1
const either : int | Color = Color::Red;
io::println(either); // Color::Red
```

Only a type parameter of a generic function cannot be told apart from another type: `list<T> | list<int>` is an error,
because `T` can be `int`.

## 10. Type aliases and `typeof`

`typename` gives a name to a type; the alias is that type, interchangeable with it:

```ikizama
import io;

typename Score = int;
typename Scores = map<string, Score>;
typename Transform = (Score) -> Score;

const scores : Scores = {"Hana": 90};
const bonus : Transform = (s) => s + 5;
io::println(bonus(scores["Hana"]));
```

`typeof(expression)` is the type as a `string`, known to the compiler (the expression is not evaluated), or the type
of the value for a union:

```ikizama
import io;

const mixed : int | real = 2.5;
io::println(typeof(mixed));  // real
io::println(typeof([1, 2])); // list<int>
```

## 11. Enums

```ikizama
import io;

enum Weather { Sunny, Rainy, Snowy = 10 }

const today = Weather::Rainy;
io::println(today);         // Weather::Rainy
io::println(today.name());  // Rainy
io::println(today.toInt()); // 1
io::println(today == Weather::Rainy);
io::println(Weather::fromInt(10).name()); // Snowy
for (w in Weather::values()) {
    io::println(w.name());
}
const umbrella : map<Weather, bool> = {Weather::Sunny: false, Weather::Rainy: true};
io::println(umbrella[today]);
```

Each value is an `int` (0, 1, 2... or the one written), but an enum is its own type: not an `int`, not another enum.
Its values are compared (`==`, and `<` by their ints), used as map keys, printed and interpolated by their names.

### Enums with data

A value of an enum can carry data: its fields, written by position or by name. Every value is then a *variant*, with
or without fields:

```ikizama
import io;

enum Shape {
    Empty,
    Circle(real),
    Rect { width : real, height : real },
}

fun area(s : Shape) : real {
    if (s is Shape::Circle) {
        return 3.14 * s.0 * s.0; // here `s` is a `Shape::Circle`
    }
    if (s is Shape::Rect) {
        return s.width * s.height;
    }
    return 0.0;
}

const shapes = [Shape::Empty, Shape::Circle(1.0), Shape::Rect(width: 2.0, height: 3.0)];
for (s in shapes) {
    io::println($"{s}: {area(s)}");
}
io::println(Shape::Circle(1.0) == Shape::Circle(1.0)); // true
io::println(shapes[2].name());                         // Rect
```

A variant with fields is called to make a value; the fields named in the declaration can be named in the call too.
The fields are read only after `is` has told the variant (`s.width` of a `Shape` is an error: it could be a circle),
and they cannot be changed. Each variant is also a type (`fun scale(c : Shape::Circle)`), and after `else` the
variable has the variants left. Two values are equal when they are of the same variant with equal fields; a value is
printed like its declaration (`Shape::Rect { width: 2, height: 3 }`). A field can be of the enum itself, for trees and
lists:

```ikizama
import io;

enum Tree { Leaf, Node(Tree, int, Tree) }

fun sum(t : Tree) : int {
    if (t is Tree::Node) {
        return sum(t.0) + t.1 + sum(t.2);
    }
    return 0;
}

const tree = Tree::Node(Tree::Node(Tree::Leaf, 1, Tree::Leaf), 2, Tree::Leaf);
io::println(sum(tree)); // 3
```

An enum with data can have type parameters, the types of its fields, like a generic class:

```ikizama
import io;

enum Option<T> {
    None,
    Some(T),
}

fun find(names : list<string>, name : string) : Option<int> {
    for (i, n in names) {
        if (n == name) {
            return Option::Some(i); // an Option<int>
        }
    }
    return Option::None; // the return type gives its type
}

const found = find(["ann", "bob"], "bob");
if (found is Option::Some) {
    io::println(found.0); // 1: `found.0` is an int
}
io::println(find([], "x") == Option::None); // true
```

A variant without data needs to know its types from where it goes (`const n : Option<int> = Option::None;`).
Like the instances of a generic class, the values keep their types in a union with other types of their enum: there
the variants are written with them, `Option<int>::Some`:

```ikizama
import io;

enum Option<T> {
    None,
    Some(T),
}

fun show(o : Option<int> | Option<string>) : string {
    return match (o) {
        Option<int>::Some(n) => $"the number {n}",
        Option<string>::Some(text) => $"the text {text}",
        Option<int>::None | Option<string>::None => "nothing",
    };
}

io::println(show(Option::Some(3)));   // the number 3
io::println(show(Option::Some("a"))); // the text a
const missing : Option<string> = Option::None;
io::println(show(missing)); // nothing
```

## 12. `match`

`match` compares a value with the **patterns** of its arms, in order: the first arm that matches runs. As a statement,
an arm is a block or an expression; anywhere else `match` is an expression, and each arm gives a value:

```ikizama
import io;

enum Shape {
    Empty,
    Circle(real),
    Rect { width : real, height : real },
}

fun area(s : Shape) : real {
    return match (s) {
        Shape::Empty => 0.0,
        Shape::Circle(r) => 3.14 * r * r,
        Shape::Rect { width, height } => width * height,
    };
}

fun describe(value : int | string | none) {
    match (value) {
        int => io::println($"the int {value + 1}"), // here `value` is an int
        string => {
            io::println("a string of " + value.length());
        }
        none => io::println("nothing"),
    }
}

io::println(area(Shape::Rect(width: 2.0, height: 3.0))); // 6
describe(41);
describe("abc");
describe(none);
```

The compiler checks that **every value has an arm**: a `match` on a `Shape` without an arm for `Shape::Empty`, or on an
`int | string` without `string`, is an error that lists the values left out. `_` matches any value; an `int` or a
`string` matched by literals needs it.

A pattern can be:

- `_` (any value), or a **name** (any value, given that name in the arm);
- a **type**: `int`, `none`, `error`, a class (its subclasses too), `n : int` (a value of the type, named `n`);
- a **value**: a literal (`0`, `-1`, `"yes"`, `true`), a value of an enum (`Color::Red`), a constant;
- a **variant** with patterns for its fields: `Shape::Circle(r)`, `Shape::Rect { width: w }` (the fields left out are
  not looked at), or `Shape::Circle` alone;
- a **tuple** of patterns: `(0, y)`;
- **alternatives**: `1 | 2 | 3`, each giving the same names.

An arm can have a **guard**, `if` and a condition: the arm is taken only when it is true.

```ikizama
import io;

fun place(point : (int, int)) : string {
    return match (point) {
        (0, 0) => "the origin",
        (x, 0) | (0, x) => $"on an axis, at {x}",
        (x, y) if x == y => "on the diagonal",
        (_, y) => $"somewhere, at height {y}",
    };
}

fun size(n : int) : string {
    return match (n) {
        0 => "none",
        1 | 2 | 3 => "a few",
        k if k < 0 => "less than none",
        _ => "many",
    };
}

io::println(place((0, 0)));
io::println(place((0, 5)));
io::println(place((2, 2)));
io::println(size(2));
io::println(size(10));
```

When the matched value is a variable, it is narrowed in each arm like after `is`; `_` and a name have the types that
the arms before have not taken. An arm that no value can reach (after `_`, a type matched twice, or a subclass after
its class: `Dog` after `Mammal`) is a warning. The
values of a `match` expression have one type, as for the `if` expression.

## 13. Generic functions

A **type parameter** stands for any type; the types are inferred from the arguments, or written after the name:

```ikizama
import io;

fun first<T>(items : list<T>, otherwise : T) : T {
    if (items.length() == 0) {
        return otherwise;
    }
    return items[0];
}
fun largest<T : ordered>(items : list<T>) : T {
    var best = items[0];
    for (x in items) {
        if (x > best) {
            best = x;
        }
    }
    return best;
}
io::println(first([5, 6], 0));
io::println(first<string>([], "empty"));
io::println(largest(["pear", "apple", "plum"]));
```

A **constraint** says what a type parameter can do:

| Constraint | Allows | Types |
|---|---|---|
| (none) | pass, store, return, `is` against the other members of a union | every type |
| `equatable` | `==`, `!=` | every type but functions |
| `ordered` | also `<`, `<=`, `>`, `>=` | `int`, `real`, `string`, enums |
| `key` | keys of a map | `int`, `string`, `bool`, enums |
| `printable` | printing and interpolation | `none`, `bool`, `int`, `real`, `string`, enums, their lists, maps, sets, deques, tuples and unions |
| `numeric` | `+`, `-`, `*`, `/`, `%`, unary `-` | `int`, `real` |
| `add` | `+` | `int`, `real`, `string`, classes with `add` |
| `subtract`, `multiply`, `divide`, `remainder` | `-`, `*`, `/`, `%` (one each) | `int`, `real`, classes with the method |
| `negate` | unary `-` | `int`, `real`, classes with `negate` |

Several constraints are joined by `+`: `fun average<T : add + divide>(a : T, b : T, two : T) : T`.

The types are checked by the compiler and then erased: one function runs for every type. Methods and classes can be
generic too (see [Generic classes](#generic-classes)). A generic function used as a value needs its types: `const f =
first<int>;`.

## 14. Classes

```ikizama
import io;

class Account {
    public var owner : string;
    var balance : int = 0; // private: only the methods of Account see it

    fun init(owner : string, balance : int = 0) {
        this.owner = owner;
        this.balance = balance;
    }

    fun deposit(amount : int) {
        this.balance += amount;
    }

    fun text() : string {
        return $"{this.owner}: {this.balance}";
    }
}

const account = Account("Hana", 100);
account.deposit(50);
io::println(account.text());
io::println(Account("Ren").text());

const same = account; // instances are shared by reference
same.deposit(1);
io::println(account.text());  // Hana: 151
io::println(same == account); // true: the same instance

const show = account.text; // a method as a value stays bound to its instance
io::println(show());
```

- `Account(...)` creates an instance: the fields get their values (the one written, else the default of the type),
  then `init` runs with the arguments. Without `init` a class is created with `Account()`.
- Inside the methods the members are always reached through `this` (`this.balance`).
- Fields are **private** by default, methods and `init` **public**: write `public var` for a field visible
  everywhere, `private fun` for a method only the class uses, `protected` for the subclasses. Writing `public` on a
  method is redundant (warning W0011).
- A field of a class or function type has no default: it gets a value in its declaration or at the beginning of
  `init`.
- Classes are hoisted like functions and live at the top level of a file or in a namespace.
- An application can give its scripts **classes of the host** (`stage::Actor`), used like the others.

### Static members and `const` fields

```ikizama
import io;

class Ticket {
    public const number : int; // assigned once, by `init`
    public const kind : string = "standard";
    static var issued = 0; // one variable for the class, private
    public static const LIMIT = 3;

    fun init() {
        Ticket::issued += 1;
        this.number = Ticket::issued;
    }

    static fun issue() : Ticket | none {
        return if (Ticket::issued < Ticket::LIMIT) Ticket() else none;
    }
    static fun count() : int {
        return Ticket::issued;
    }
}

const first = Ticket();
Ticket::issue();
io::println($"{first.number} {first.kind} {Ticket::count()} of {Ticket::LIMIT}");
const count = Ticket::count; // a static function is a function value
io::println(count());
```

- `static var`, `static const` and `static fun` declare members of the class itself, not of its instances: one
  variable for the whole program. They are reached through the name of the class, `Ticket::count()`, also inside the
  class (like `this.` for the members of the instances), through a module (`geo::Point::origin()`) or `use`.
- Their values are computed where the class is declared, in order: a function that uses one cannot be called before
  that point (E0203). Their types can be inferred.
- Static variables and constants are private by default, static functions public, like fields and methods; a static
  function sees the private
  members of the class, also of its instances. A static function has no `this`, cannot be `override` or `abstract`, and
  can be generic.
- They are **not inherited**: a subclass uses `Base::count`, not `Derived::count`.
- A `const` field is assigned once: by its value, or by one assignment `this.f = ...;` at the top level of the `init`
  of its class (not in a branch, a loop or a function, not by a subclass). Any other assignment is an error (E0206).
- The classes of the host can have static functions and constants too (`stage::Actor::find("mio")`).

## 15. Inheritance

Single inheritance, with virtual methods:

```ikizama
import io;
import math;

abstract class Shape {
    protected var label : string;

    fun init(label : string) {
        this.label = label;
    }

    abstract fun area() : real;

    fun describe() : string {
        return $"{this.label} with area {this.area():.2}"; // calls the override
    }
}

class Circle : Shape {
    var radius : real;

    fun init(radius : real) {
        super.init("circle");
        this.radius = radius;
    }

    override fun area() : real {
        return math::PI * this.radius * this.radius;
    }
}

class Square : Shape {
    public var side : real;

    fun init(side : real) {
        super.init("square");
        this.side = side;
    }

    override fun area() : real {
        return this.side * this.side;
    }

    override fun describe() : string {
        return "a " + super.describe();
    }
}

const shapes : list<Shape> = [Circle(1.0), Square(2.0)];
for (shape in shapes) {
    io::println(shape.describe());
    if (shape is Square) {
        io::println($"side {shape.side}"); // narrowed to Square
    }
}
```

- `class Circle : Shape` inherits the fields and methods of `Shape` (also of a class of a module or of a compiled
  library).
- A method that replaces one of the base class is written `override fun`, with the same parameters and a return type
  that is the same or a subclass of it. Every method is virtual: the call runs the method of the class of the
  instance.
- `super.m(...)` calls the method of the base class; `super.init(...)` calls its constructor, first in `init`
  (implicit when it takes no arguments). A subclass without `init` takes the parameters of the base `init`.
- An `abstract class` cannot be instantiated; its `abstract fun` methods (no body) are implemented by the concrete
  subclasses.
- An override has the default values of the method it overrides (it cannot declare its own).
- A subclass instance can be used where the base class is expected; `x is Circle` tests and narrows.

### Classes that compare and print

A class says what its instances can do with the attributes `#[derive(...)]` (the compiler writes the methods from the
fields) and `#[implements(...)]` (the class writes them): `equatable` (`==` calls `equals`), `ordered` (`<` calls
`compare`), `key` (keys of maps, through `hash`) and `printable` (`println`, `$"{x}"` call `toString`). They are the
constraints of the generic functions: such instances go to `math::max`, `strings::join` and to a `T : ordered`.

```ikizama
import io;
import math;

#[derive(equatable, key, printable)]
class Point {
    public const x : int;
    public const y : int;

    fun init(x : int, y : int) {
        this.x = x;
        this.y = y;
    }
}

#[implements(ordered, printable)]
class Version {
    const major : int;
    const minor : int;

    fun init(major : int, minor : int) {
        this.major = major;
        this.minor = minor;
    }

    fun equals(other : Version) : bool {
        return this.compare(other) == 0;
    }

    fun compare(other : Version) : int {
        return if (this.major != other.major) this.major - other.major else this.minor - other.minor;
    }

    fun toString() : string {
        return $"v{this.major}.{this.minor}";
    }
}

const a = Point(1, 2);
io::println(a == Point(1, 2));  // true: field by field
io::println(a === Point(1, 2)); // false: two objects
io::println(a);                 // Point(x: 1, y: 2)

const names : map<Point, string> = {a: "home"};
io::println(names[Point(1, 2)]); // home

io::println(Version(1, 2) < Version(1, 10));          // true
io::println(math::max(Version(2, 0), Version(1, 9))); // v2.0
```

- `#[derive(...)]`: `equals` compares the fields with `==` (two instances of different classes are never equal),
  `compare` the fields in their order (the first different one decides), `hash` mixes them, `toString` writes
  `Point(x: 1, y: 2)`. Every field must allow it (a function can be neither compared nor printed), and the
  fields of a derived `key` are `const`: a key that changes inside a map would be lost. `ordered` and `key` derive
  `equatable` too.
- `#[implements(...)]`: the class writes `equals(other : C) : bool`, `compare(other : C) : int` (negative, zero or
  positive), `hash() : int` and `toString() : string`; `ordered` and `key` need `equals`. Equal values must have the
  same hash.
- The methods are public and can be called (`a.equals(b)`, `a.toString()`); a subclass inherits them, overrides them,
  or repeats `#[derive(...)]` to include its own fields.
- `===` and `!==` compare the identity of instances, lists and maps; `p === none` narrows like `p == none`.

### Classes with operators

`#[implements(...)]` also gives a class the arithmetic operators, through methods with the same names: `add` (`+`),
`subtract` (`-`), `multiply` (`*`), `divide` (`/`), `remainder` (`%`) and `negate` (the unary `-`).

```ikizama
import io;

#[derive(printable)]
#[implements(add, multiply, negate)]
class Vector {
    public const x : real;
    public const y : real;

    fun init(x : real, y : real) {
        this.x = x;
        this.y = y;
    }

    fun add(other : Vector) : Vector {
        return Vector(this.x + other.x, this.y + other.y);
    }

    fun multiply(k : real) : Vector {
        return Vector(this.x * k, this.y * k);
    }

    // An overload: the dot product.
    fun multiply(other : Vector) : real {
        return this.x * other.x + this.y * other.y;
    }

    // `2.0 * v`: the number is on the left.
    fun multiplyRight(k : real) : Vector {
        return this * k;
    }

    fun negate() : Vector {
        return Vector(-this.x, -this.y);
    }
}

fun sum<T : add>(values : list<T>, zero : T) : T {
    var total = zero;
    for (value in values) {
        total += value;
    }
    return total;
}

var v = Vector(1.0, 2.0);
const w = Vector(3.0, 4.0);
io::println(v + w);                         // Vector(x: 4, y: 6)
io::println(v * w);                         // 11
io::println(2.0 * v);                       // Vector(x: 2, y: 4)
io::println(-v);                            // Vector(x: -1, y: -2)
v += w;                                     // v = v + w
io::println(sum([v, w], Vector(0.0, 0.0))); // Vector(x: 7, y: 10)
io::println(sum([1, 2, 3], 0));             // 6
```

- `a + b` calls `a.add(b)`; when the class of `a` has no `add` for `b`, or `a` is not an instance (`2.0 * v`), it calls
  `b.addRight(a)`. The order is never swapped by itself: `2.0 * v` needs `multiplyRight`.
- A method of an operator takes the other operand (`negate` none) and returns any type; it can be written several
  times for operands of different types, and the compiler picks the one of the operand's type.
- `+=` and the other compound assignments use the operator.
- A type parameter with the constraint `add` (or `subtract`, ...) takes the classes whose method takes and returns an
  instance of the class, like `add(other : Vector) : Vector`.

### Generic classes

A class can have type parameters, like a function: its fields and methods use them, and every instance has types for
them, written after the name of the class (`Stack<string>`) or inferred by the constructor:

```ikizama
import io;

class Node<T> {
    public var value : T;
    public var next : Node<T>? = none;
    fun init(value : T) {
        this.value = value;
    }
}

class Stack<T> {
    var top : Node<T>? = none;
    fun push(value : T) {
        const node = Node(value); // a Node<T>
        node.next = this.top;
        this.top = node;
    }
    fun pop() : T? {
        const top = this.top;
        if (top is none) {
            return none;
        }
        this.top = top.next;
        return top.value;
    }
}

const words = Stack<string>();
words.push("first");
words.push("second");
io::println(words.pop() ?? "empty"); // second

class Pair<K : key, V> { // constraints, as for the functions
    public var key : K;
    public var value : V;
    fun init(key : K, value : V) {
        this.key = key;
        this.value = value;
    }
}
const p = Pair("age", 30); // a Pair<string, int>
io::println($"{p.key} = {p.value}");

class Labeled : Pair<string, string> { // extends it with its types
    fun describe() : string {
        return this.key + ": " + this.value;
    }
}
io::println(Labeled("name", "Ada").describe());
```

- A generic class is always named with its types: `Pair<string, int>`, not `Pair`. They are fixed: a `Pair<string,
  int>` is not a `Pair<string, int?>`. `const b : Box<int?> = Box(1);` takes them from the declared type.
- A subclass gives types to its base class (`Labeled : Pair<string, string>`) or passes its own on (`class Named<T> :
  Box<T>`); its inherited members take them.
- A method can have type parameters of its own, besides the ones of its class: `fun map<U>(f : (T) -> U) : Box<U>`,
  called as `box.map((x) => x.toString())` or `box.map<string>(...)`.
- The static members belong to the class, not to its instances: they cannot use its type parameters.
- As for the functions, the types are checked by the compiler and then erased, but an instance keeps its types when
  it goes into a union with other types of its class: `Box<int> | Box<string>` is told apart by `is`, `match` and
  `typeof`, also for the instances of the subclasses.

```ikizama
import io;

class Box<T> {
    public var value : T;
    fun init(value : T) {
        this.value = value;
    }
}

class Named<T> : Box<T> {
    public var name : string;
    fun init(name : string, value : T) {
        this.name = name;
        super.init(value);
    }
}

fun describe(b : Box<int> | Box<string>) : string {
    return match (b) {
        Named<int> => "a named number",
        x : Box<int> => $"the number {x.value}",
        x : Box<string> => $"the text {x.value}",
    };
}

io::println(describe(Box(1)));        // the number 1
io::println(describe(Box("a")));      // the text a
io::println(describe(Named("n", 2))); // a named number
const b : Box<int> | Box<string> = Box("z");
io::println(typeof(b)); // Box<string>
```

A subclass is tested from its base class when the base class gives all its types: from a `Box<int>`, `is Named<int>`
works (`Named<T> : Box<T>`), but a `class Weird<T, U> : Box<T>` cannot be tested, because nothing in a `Box<int>` says
what its `U` is. Only a type with a type parameter of a generic function cannot be told apart: `Box<T> | Box<int>` is
an error.

## 16. Errors

Ikizama has two kinds of errors.

**Expected errors are values.** A function that can fail returns `T | error`; `error(message)` or
`error(message, code)` makes one (with the stack trace of where it was made: `e.message`, `e.code`, `e.trace`). The
caller tests it with `is error`, or propagates it with the postfix `?`, which returns the error at once:

```ikizama
import io;

fun parseAge(text : string) : int | error {
    if (text.length() == 0) {
        return error("no text", "empty");
    }
    return text.toInt();
}

fun nextYear(text : string) : int | error {
    const age = parseAge(text)?; // an error goes back to the caller here
    return age + 1;
}

const result = nextYear("16");
if (result is error) {
    io::println("error: " + result.message);
}
else {
    io::println(result); // 17
}
const failed = nextYear("");
if (failed is error) {
    io::println($"error: {failed.message} ({failed.code})");
}
```

**Runtime errors and panics** stop the program, with the message and the stack trace, unless a `try`/`catch` catches
them. `panic(message)` (or `panic(e)` with an `error`, to raise it again) is a runtime error of the program.
`finally` runs however the block ends (normally, with an error, with `return`, `break` or `continue`):

```ikizama
import io;

fun risky(divisor : int) : int {
    return 10 / divisor;
}
try {
    io::println(risky(2));
    io::println(risky(0)); // a runtime error: integer division by 0
    io::println("not reached");
}
catch (e) {
    io::println("caught " + e.code + ": " + e.message);
}
finally {
    io::println("finally runs every time");
}

try {
    panic("something went wrong");
}
catch (e) {
    io::println("caught the panic: " + e.message);
}
```

The error codes are in [errors.md](errors.md) (`E0500` for an integer division by zero, `E0513` for a panic). The
limits that an application sets on the time of a program (steps, interrupt) cannot be caught; its memory limit (`E0506`)
can: what the `try` block was building goes with its variables, and the limit holds anyway.

## 17. Generators

A **generator function** gives its values one at a time: its return type is `generator<T>` and its body has `yield`
statements. Calling it runs nothing yet; it returns a generator, which runs the body up to the next `yield` each time a
value is asked for, and waits there with its variables until the next one. A `for` loop takes the values one by one;
`hasNext()` tells whether there is one more, `next()` gives it:

```ikizama
import io;

fun countdown(from : int) : generator<int> {
    var n = from;
    while (n > 0) {
        yield n;
        n -= 1;
    }
    io::println("liftoff"); // runs when the next value is asked for after 1
}

for (n in countdown(3)) {
    io::println(n); // 3, 2, 1, then liftoff
}

const g = countdown(2);
io::println(g.next());    // 2
io::println(g.hasNext()); // true
io::println(g.next());    // 1
io::println(g.hasNext()); // false (after liftoff)
```

The generator ends at the end of its body or at a `return;` (a generator function never returns a value). `next()` on a
generator that has ended is a runtime error (`E0514`): ask `hasNext()` first. Generators are objects: they are shared by
reference and compared only with `===`; a `generator<Dog>` can be used where a `generator<Animal>` is expected.

A generator computes only the values that are asked for, so it can go on forever. `map`, `filter` and `take` make a
new generator from one, still lazy; `toList()` collects the values. `yield* values;` gives every value of another
generator, or every element of a list, a set or a deque (the keys of a map), which makes recursive generators simple.
Methods and anonymous functions can be generators too:

```ikizama
import io;

fun naturals() : generator<int> {
    var n = 0;
    while (true) {
        yield n;
        n += 1;
    }
}

// The odd squares, three of them: naturals() runs only up to 5.
const oddSquares = naturals().map((n) => n * n).filter((n) => n % 2 == 1).take(3);
io::println(oddSquares.toList().join(" ")); // 1 9 25

class Tree {
    public var value : int;
    public var children : list<Tree>;

    fun init(value : int, children : list<Tree> = []) {
        this.value = value;
        this.children = children;
    }

    // Every value of the tree, depth first.
    fun values() : generator<int> {
        yield this.value;
        for (child in this.children) {
            yield* child.values();
        }
    }
}

const tree = Tree(1, [Tree(2, [Tree(3)]), Tree(4)]);
io::println(tree.values().toList().join(" ")); // 1 2 3 4

const letters = fun () : generator<string> {
    yield* ["a", "b"];
    yield "c";
};
for (i, letter in letters()) {
    io::println($"{i}: {letter}"); // 0: a, 1: b, 2: c
}
```

A generator can stop at a `yield` inside a `try`. When a `for` loop leaves it before its end (with `break`, `return`
or an error), the loop **closes** it: the generator ends where it waits, and its `finally` blocks run, so that what it
opened is closed. `close()` does the same by hand:

```ikizama
import io;

fun lines() : generator<string> {
    io::println("open the file");
    try {
        yield "first";
        yield "second";
        yield "third";
    }
    finally {
        io::println("close the file");
    }
}

for (line in lines()) {
    io::println(line);
    if (line == "second") {
        break; // close the file runs here
    }
}

const reader = lines();
io::println(reader.next());    // open the file, first
reader.close();                // close the file
io::println(reader.hasNext()); // false
```

A generator that is dropped before its end, without a `for` or a `close()`, is collected like any other object,
**without** running its `finally` blocks. A `finally` block cannot `yield` (`E0409`), because closing must end; a
`yield` outside of a generator function is `E0406`.

## 18. Namespaces, modules and libraries

**Namespaces** group declarations under a name, reached with `::`:

```ikizama
import io;

namespace geometry {
    const UNIT = 1.0;

    fun square(side : real) : real {
        return side * side * UNIT; // inside, the names of the namespace are visible
    }

    namespace circles {
        fun circumference(r : real) : real {
            return 2.0 * 3.14159 * r;
        }
    }
}
io::println(geometry::square(4.0));
io::println(geometry::circles::circumference(1.0));
```

**Modules.** Every file is a module. `import "util/geo.iki";` (a path relative to the importing file) makes its
**exported** declarations available as `geo::...`; `import "util/geo.iki" as g;` names it `g`:

```text
// util/geo.iki
export fun area(w : real, h : real) : real {
    return w * h;
}
export const UNIT = 1.0;
fun helper() {}                     // not exported: private to the module

// main.iki
import io;
import "util/geo.iki";

io::println(geo::area(2.0, 3.0));
```

A module runs once, before the modules that import it, and they share its variables. A cycle of imports is an error.
The whole program is compiled into one `.ikb` file.

**Libraries.** `import io;` (a name, without quotes) imports a library: a module of the native standard library, a
library of the application that embeds Ikizama, or a **compiled library** (`.ikl`), found in the search path:

```text
$ ikizamac --lib geo --lib-version 1.0.0 geo.iki     # writes geo.ikl
$ ikizamac --lib-path libs main.iki                  # main.iki has `import geo;`
$ ikizama --lib-path libs main.ikb
```

**Projects.** A program with its libraries and tests is a project: a file `project.iki`, in Ikizama, declares them with the
module `build`, and `ikizama-build` compiles what changed:

```text
import build;

const geo = build::library(name: "geo", version: "1.0.0", sources: ["geo.iki"]);
const app = build::executable(name: "app", main: "main.iki", libraries: [geo]);
const tests = build::test(name: "tests", sources: build::files("tests/*.iki"), libraries: [geo]);

build::project(name: "app", targets: [geo, app, tests]);
```

`ikizama-build init` creates a project, `ikizama-build run` compiles and runs its program, `ikizama-build test` runs its
tests. The libraries of another project are used with `build::path("../geometry").library("geometry")`, or with
`build::git(url, version: ">=1.2, <2")` from a git repository; `ikizama-build package` makes one executable file with the
program, its libraries and the virtual machine ([projects.md](projects.md)).

**`use`** gives a short name to a member of a namespace, of a module or of a library:

```ikizama
import io;
import math;
use io::println;
use math::sqrt as root;

println(root(16.0));
```

## 19. Attributes

An attribute before a declaration tells the compiler something about it. `#[derive(...)]` and `#[implements(...)]`
declare what the instances of a class can do ([Classes that compare and print](#classes-that-compare-and-print)),
`#[test]` marks a test ([Tests](#21-tests)).
With `#[deprecated]` the declaration still works, but every use of it is a warning (W0009), also from the programs that
import it:

```ikizama
import io;

#[deprecated("use `area` instead", since = "1.2")]
export fun surface(w : real, h : real) : real {
    return w * h;
}
fun area(w : real, h : real) : real {
    return w * h;
}
io::println(area(1.0, 2.0));
```

## 20. The standard library

The native modules, imported by name ([stdlib.md](stdlib.md) has every function). Some of their functions are also
methods of the basic types, without an import: the ones of `strings` on the strings (`s.trim()`), the ones of `bytes`
on the bytes (`b.slice(0, 4)`), `toString()` on
every value that can be printed, `n.toReal()` on the ints, `r.round()` and `r.trunc()` on the reals.

| Module | Contents |
|---|---|
| `args` | the options of the command line: `args::Parser` (flags, options, positional arguments, commands, the help), `args::Arguments` |
| `bytes` | the methods of the bytes (`length`, `slice`, `find`, `toText`, ...), `fromList`, `join` |
| `debug` | `inspect(value)`: the text of any value, `trace()`: the functions being called |
| `encoding` | `base64Encode`, `base64Decode`, and the same for `base32`, `hex` and `url` (`%20`) |
| `fs` | files and folders: `readFile`, `writeFile`, `readLines`, `list`, `walk`, `glob`, `exists`, `createDirectory`, `remove`, `move`, `copyAll`, ...; the class `fs::File` |
| `hash` | `crc32`, `sha256`, `sha512`, `hmacSha256` and `sameDigest` (signatures); `md5` and `sha1` for old formats |
| `io` | the console: `print`, `println`, `eprint`, `eprintln` (the standard error), `readLine`, `lines`, `input`, `readAll` (the standard input) |
| `json` | JSON: `parse`, `stringify`, `of`, the class `json::Value`; `#[derive(json)]` reads and writes the instances of a class |
| `os` | `args()`, `env(name)`, `exit(code)`, `platform()`, `currentDirectory()`, `homeDirectory()`, `tempDirectory()` |
| `path` | paths as text: `join`, `dirname`, `basename`, `extension`, `stem`, `withExtension`, `normalize`, `relative`, `matches`, `isAbsolute` |
| `math` | `abs`, `min`, `max`, `clamp`, `pow`, `sqrt`, `floor`, `ceil`, `round`, `trunc`, `roundTo`, `isClose`, `sign`, `floorDiv`, `floorMod`, `gcd`, `lcm`, `lerp`, `toReal`, trigonometry, logarithms, bits, `PI`, `E`, `INFINITY`, `MAX_INT`; the class `math::Random` (seeded, reproducible: `nextInt`, `choice`, `shuffle`, `sample`, ...) |
| `regex` | regular expressions: the class `regex::Regex` (`contains`, `matches`, `find`, `findAll`, `replace`, `split`) and its `regex::Match`; `escape` |
| `strings` | the methods of the strings as functions (`length`, `substring`, `split`, `trim`, `padStart`, `parseInt`, `parseIntOrNone`, ...) and `join`, `toString`, `toBase` |
| `utf8` | bytes and code points, graphemes, normalization (`nfc`...), hiragana/katakana/kanji tests and conversions, full/half width, `removeMarks` (accents), `words`, `sentences`, `displayWidth` (columns in a terminal) |
| `uuid` | identifiers that are all different: `v4()` (random), `v7()` (sorted by time), `v5(space, name)` (from a name); the class `uuid::Uuid` |
| `time` | the classes `time::Date`, `time::DateTime` (with time zones) and `time::Duration`; `clock()` (a monotonic clock in seconds), `now()` (milliseconds since 1970), `measure(f)` (the seconds a function takes), `sleep(duration)` |

```ikizama
import io;
import math;
import strings;

const random = math::Random(seed: 2026);
io::println(random.nextInt(1, 6) <= 6);
io::println($"{math::sqrt(2.0):.4}");
io::println(strings::join("a,b,c".split(","), " | "));
io::println(strings::find("konnichiwa", "chi"));
io::println("{0:.2} of {1}".format([0.25, 1.0]));
```

### Files, the console and the command line

`fs` reads and writes files, `io` the console, `os` gives the arguments of the program and its environment, `args`
reads its options. What can fail outside of the program is an `error` value: a missing file (E0521), a file the
system refuses (E0522), a permission the program was not given (E0518). The tools give a program no access to the disk
or the environment unless asked: `ikizama-dev run --allow-read=data --allow-write=out prog.iki -- <arguments>`
([tools.md](tools.md), "Permissions"); the console is always allowed. A program that may never end, or grow too much, is
run with a limit: `--timeout 5` (seconds), `--max-steps 1000000`, `--max-memory 64M` ([tools.md](tools.md), "Limits").

```ikizama
import args;
import fs;
import io;
import os;
import path;

const parser = args::Parser("notes", description: "Keeps notes in a folder.");
parser.flag("list", short: "l", help: "print the notes");
parser.stringOption("folder", short: "f", help: "where the notes are");
parser.rest("words", help: "the note to add");
const options = parser.parseOrExit(os::args()); // --help prints the help and ends the program

const folder = options.getString("folder") ?? "notes";
const file = path::join(folder, "notes.txt");
const words = options.getList("words");
if (words.length() > 0) {
    const created = fs::createDirectory(folder);
    const added = fs::appendFile(file, words.join(" ") + "\n");
    if (created is error || added is error) {
        io::eprintln("cannot write the note: run with --allow-write=" + folder);
    }
}
if (options.getFlag("list")) {
    const lines = fs::readLines(file);
    if (lines is error) {
        io::eprintln(lines.message); // E0518 without --allow-read, E0521 without notes
        os::exit(1);                 // the exit code of the program
    }
    else {
        for (i, line in lines) {
            io::println($"{i + 1}. {line}");
        }
    }
}
```

`io::readLine()` reads a line of the standard input (`none` at its end), `io::input("Name? ")` asks a question first,
`io::readAll()` reads all of it. An `fs::File` (`fs::openRead`, `fs::openWrite`, `fs::openAppend`) reads or writes a file a
piece at a time and is closed by `close()` or when it is no longer used. `io::lines()` and the `lines()` of a file give a
line at a time to a `for`, however long the file is:

```ikizama
import fs;
import io;

const paths = fs::glob("logs/**/*.log"); // the files that match, at every level
if (paths is error) {
    io::println(paths.code); // E0518 without --allow-read=logs
}
else {
    for (path in paths) {
        const file = fs::openRead(path);
        if (file is fs::File) {
            for (line in file.lines()) {
                if (line.contains("ERROR")) {
                    io::println($"{path}: {line}");
                }
            }
            file.close();
        }
    }
}
```

`fs::walk` gives everything in a folder, `fs::copyAll` copies it, `fs::move` moves it, `fs::createTempFile` makes a new file
for what does not have to stay. `encoding` (base64, base32, hexadecimal, URLs) and `hash` (CRC-32, SHA-256, HMAC) work
on bytes and strings.
The example `examples/wordcount.iki` puts them together.

A program with commands, such as `notes add -t home Tea`, declares each with `parser.command(name)`: it gives a parser for
the options and the arguments of that command, which has its own `--help`. `choiceOption` takes one of some texts,
`listOption` can be given again:

```ikizama
import args;
import io;

const parser = args::Parser("notes");
parser.choiceOption("color", ["auto", "never"], help: "the colors");
const add = parser.command("add", help: "Adds a note.");
add.listOption("tag", short: "t", help: "a tag of the note");
add.positional("title");

// os::args() in a real program.
const options = parser.parseOrExit(["--color", "never", "add", "-t", "home", "-t", "shop", "Tea"]);
const arguments = options.commandArguments();
if (options.command() == "add" && arguments is args::Arguments) {
    io::println($"{arguments.getString("title")} {arguments.getList("tag")}"); // Tea ["home", "shop"]
}
```

### JSON

`json::parse` reads a JSON text into a `json::Value` (an invalid text is the `error` E0525, with its line and column),
`json::stringify` writes one, `json::of` makes one from a value of the program. The methods of a `json::Value` give its
parts as optional values, so `?.` and `??` walk through the members that may be missing. A class with
`#[derive(json)]` gets `toJson()` and `Point::fromJson(value)`, which read and write its fields by their names: a value
of another shape is the `error` E0526, with the path of the part that does not fit.

```ikizama
import io;
import json;

enum Level { Beginner, Advanced }

#[derive(json)]
class Settings {
    public var player : string = "";
    public var level : Level = Level::Beginner;
    public var volume : real = 0.8;
    public var shortcuts : map<string, string> = {};
    public var lastSave : string? = none;
}

const text = """
    {"player": "Mio", "level": "Advanced", "volume": 1, "shortcuts": {"save": "F5"}}
    """;
const settings = Settings::fromJson(json::parse(text)?)?;
io::println($"{settings.player} {settings.level} {settings.volume}"); // Mio Level::Advanced 1
io::println(settings.lastSave ?? "never saved");

settings.shortcuts["load"] = "F9";
io::println(json::stringify(settings.toJson(), indent: 2));

const raw = json::parse("""
    {"window": {"width": 1280}, "recent": ["a.iki", "b.iki"]}
    """)?;
io::println(raw.get("window")?.get("width")?.asInt() ?? 800);  // 1280
io::println(raw.get("window")?.get("height")?.asInt() ?? 720); // 720: no such member
for (file in raw.get("recent")?.asList() ?? []) {
    io::println(file.asString() ?? "?");
}
const wrong = Settings::fromJson(json::parse("{\"player\": 7}")?);
if (wrong is error) {
    io::println(wrong.message); // cannot read a `Settings` from JSON: $.player is an int, not a string
}
```

The values inside a `json::Value` are shared, not copied: `raw.get("window")?.set("height", json::of(720))` changes
`raw` too; `copy()` makes a value of its own. The example `examples/catalog.iki` reads and writes a catalog of books.
Dates, durations and UUIDs are written as their texts (`"2026-12-25"`,
`"1h 5m"`). [stdlib.md](stdlib.md) has every method and the types that `#[derive(json)]` takes.

### Dates and times

`time::Date` is a day of the calendar, `time::DateTime` an instant seen in a time zone, `time::Duration` the time between
two instants. They are values: `plusDays` and the others give a new one.

```ikizama
import io;
import time;

const start = time::DateTime(2026, 3, 28, 9, 30, zone: "Europe/Rome");
const end = start + time::Duration::hours(2) + time::Duration::minutes(5);
io::println($"{end.hour}:{end.minute:02}, {end - start}"); // 11:35, 2h 5m
io::println(start.inZone("America/New_York"));             // 2026-03-28T04:30:00-04:00

// The clocks change that night: a day later is the same time, not 24 hours.
io::println(start.plusDays(1) - start); // 23h

const rent = time::Date(2026, 1, 31);
io::println(rent.plusMonths(1));                         // 2026-02-28
io::println(rent.format("EEEE d MMMM", language: "it")); // sabato 31 gennaio
if (rent.weekday == time::Weekday::Saturday) {
    io::println(rent.daysUntil(time::Date(2026, 2, 2))); // 2
}
io::println(time::Date(1990, 5, 20).yearsUntil(rent));                       // 35: the age that day
io::println($"week {rent.weekOfYear}, {(end - start).minutesPart} minutes"); // week 5, 5 minutes

// A text from outside may not be a date: the result is a `Date` or an `error`.
const read = time::Date::parse("30/02/2026", "dd/MM/yyyy");
io::println(if (read is error) "not a day" else $"{read}"); // not a day
```

`time::sleep(time::Duration::seconds(2))` waits; in an application with windows `ui::after` does it without stopping them.

Without `zone` the time zone is the one of the computer (`"local"`): `time::DateTime::now()` is the time on its clock.
Write `"UTC"`, or a place, in a program that must give the same result everywhere. The patterns and the styles of the
languages are in [stdlib.md](stdlib.md#time).

### Regular expressions

`regex::Regex(pattern)` searches a text for what a pattern describes. A raw string (`r"..."`) keeps the `\` of the
pattern as they are; the compiler tells at once when the pattern is wrong:

```ikizama
import io;
import regex;

const date = regex::Regex(r"(?<year>\d{4})-(?<month>\d\d)");
const text = "from 2026-04 to 2027-03";

const first = date.find(text);                  // a regex::Match, or none
io::println(first?.group("year") ?? "no date"); // 2026

for (found in date.findAll(text)) {
    io::println($"{found.text} at {found.start}"); // 2026-04 at 5, 2027-03 at 16
}

// In the text that replaces a match `$1` and `${name}` are its groups; a function computes the text.
io::println(date.replace(text, "${month}/${year}"));                         // from 04/2026 to 03/2027
io::println(date.replace(text, (found) => "?".repeat(found.text.length()))); // from ??????? to ???????

io::println(regex::Regex(r"\s*[,;]\s*").split("tea, rice ;salt")); // ["tea", "rice", "salt"]
io::println(regex::Regex(r"\d+").replace(text, "?", count: 1));    // from ?-04 to 2027-03: only the first one
```

`contains(text)` looks for a match anywhere, `matches(text)` wants the whole text to be one. A pattern written by the user
of the program goes to `regex::Regex::parse(text)`, which returns the expression or an `error`. For a text that is always
the same, `text.contains("tea")` and `text.split(",")` are simpler and faster. The syntax of the patterns is in
[stdlib.md](stdlib.md#regex).

### Identifiers

A UUID identifies something without asking anyone for a number: an order, a file, a player. `uuid::v4()` is random,
`uuid::v7()` starts with the time, so that the ones made later come after, `uuid::v5()` is always the same for a name:

```ikizama
import io;
import uuid;

const first = uuid::v7();
const second = uuid::v7();
io::println(first < second); // true

const shop = uuid::v5(uuid::Namespace::Dns, "shop.example.com");
const stock : map<uuid::Uuid, int> = {uuid::v5(shop, "tea"): 12};
io::println(stock[uuid::v5(shop, "tea")]); // 12

// A text from outside may not be a UUID: the result is a `Uuid` or an `error`.
const read = uuid::Uuid::parse("not a uuid");
io::println(if (read is error) read.code else $"{read}"); // E0530
```

[stdlib.md](stdlib.md#uuid) has the other versions and what a UUID says of itself.

### Looking for a mistake

`debug::inspect(value)` gives the text of any value, also of the ones that `println` refuses: the instances with their
fields, private ones included, the functions by their name, `...` where a value is inside itself. `debug::trace()` tells
who called the function that is running, `time::measure` how many seconds a function takes:

```ikizama
import debug;
import io;
import time;

class Player {
    var name : string;
    var friends : list<Player> = [];

    fun init(name : string) {
        this.name = name;
    }

    fun meet(other : Player) {
        this.friends.push(other);
        other.friends.push(this);
    }
}

fun checkpoint() {
    io::println(debug::trace()); // checkpoint (main.iki:20), then its caller
}

const mio = Player("Mio");
mio.meet(Player("Hana"));
io::println(debug::inspect(mio));
// Player(name: "Mio", friends: [Player(name: "Hana", friends: [Player(...)])])
checkpoint();
const seconds = time::measure(() => range(0, 1000).sum());
io::println(seconds < 60.0);
```

To stop the program and look around, use the debugger of the editor ([tools.md](tools.md)).

To know why a program is slow, do not guess: `ikizama-dev run --profile report.cpuprofile report.iki` lists the
functions and the lines where it spends its time, and writes a file that VS Code opens, with the tree of the calls. In VS
Code **Ikizama: Profile File** does it, and shows the times beside the lines ([tools.md](tools.md), "The profile of the time").
`--profile-memory report.heapprofile` tells in the same way who allocates the memory, and what is still in use at the end.

## 21. Tests

`assert(condition)` checks something the program takes for granted. When the condition is false it stops with an error
(E0527, which a `catch` can catch) whose message quotes the condition as you wrote it, then the message you give, if any;
for a comparison it also shows the two values, so you rarely need to print anything to see what went wrong:

```ikizama
import io;

fun average(xs : list<int>) : int {
    var total = 0;
    for (x in xs) {
        total += x;
    }
    return total / xs.length();
}

assert(average([2, 4]) == 3);
try {
    assert(average([1, 2]) == 2, "rounded up");
}
catch (e) {
    io::println(e.message);
}
```

prints

```text
assertion `average([1, 2]) == 2` failed: rounded up
  left: 1
  right: 2
```

The message is computed only when the assertion fails, so an interpolated message costs nothing while all is well.

A **test** is a function marked `#[test]`, at the top level or in a namespace, without parameters, returning nothing or
`error?` (a test that returns an error fails, so `?` works inside it). Running the program does not call the tests;
`ikizama-dev test` does: it runs the top-level code of the file, then every test, and tells which passed, which failed
(an assertion) and which stopped with another error, with the stack trace and what the test printed. Give it a
directory and it tests every file with tests in it.

```ikizama
import strings;
import test;

fun slug(title : string) : string {
    return strings::join(strings::split(strings::toLower(strings::trim(title)), " "), "-");
}

#[test("titles become lowercase words joined by dashes")]
fun slugs() {
    assert(slug("Hello World") == "hello-world");
    assert(slug("  Trimmed ") == "trimmed");
}

#[test]
fun manyTitles() {
    const titles = ["A Day", "Two  Spaces"];
    test::snapshot("slugs", strings::join(titles.map(slug), "\n"));
}
```

```text
$ ikizama-dev test slugs.iki
slugs.iki
  ok      titles become lowercase words joined by dashes
  FAILED  manyTitles
  ...
  error[E0527]: the snapshot `slugs` is new (slugs.snapshots/slugs.txt): check the value, then write it with `ikizama-dev test --bless`
    + a-day
    + two--spaces
```

`test::snapshot(name, value)` compares the text of a value with the one saved in `slugs.snapshots/slugs.txt`, next to
the test: useful for a long text (a report, a JSON document) you would not write in an `assert`. The first time there is
nothing saved and the test fails showing the value; when it is right, `ikizama-dev test --bless` saves it, and from then
on any change fails the test with the lines that differ. (Here the snapshot shows a bug: two spaces make an empty word.)
`test::fail(message)` fails a test on purpose. `--filter <text>` runs some tests, `--list` lists them, and
`--format=json` gives the results to tools ([tools.md](tools.md)).

**Examples in the documentation.** The best documentation of a function is a line of code that uses it. Write it in the
comments before the declaration, between two lines of three backquotes, with the value it gives after `// =>` and what it
prints after `// prints:`; the editor shows it when hovering the name, and `ikizama-dev test` runs it, so it never lies:

```ikizama
// The words of a title, joined by dashes.
// ```
// import io;
// titles::slug("Hello World"); // => "hello-world"
// io::println(titles::slug("A Day")); // prints: a-day
// ```
export fun slug(title : string) : string {
    return title.toLower().replace(" ", "-");
}
```

An example is a small program that uses the file, here `titles.iki`, as another module would: the file is imported for
you, the libraries are not. After the opening backquotes, `no-run` asks to compile the example without running it, and the
name of another language (`text`) says that the block is not an example.

## 22. Diagnostics and warnings

The compiler reports every error it finds, with the source, labels and hints:

```text
error[E0300]: mismatched types
 --> main.iki:3:21
  |
3 | const total : int = 1.5;
  |               ---   ^^^ expected `int`, found `real`
  |               |
  |               expected due to this
  |
  = help: there are no implicit conversions between `int` and `real`: convert the real, `x.round()` or `x.trunc()`
```

`ikizamac --explain E0300` prints the entry of the catalog. Warnings point at unused variables, parameters, functions
and labels, unreachable code, constant conditions, assignments used as conditions, variables never reassigned (use
`const`) and deprecated names; a name starting with `_` is never "unused". `-W error` turns warnings into errors,
`-W <code>` enables one, `-A <code>` disables one. `--diagnostics-format=json` gives them to tools.

`ikizama-dev fmt file.iki` (or a directory) lays the code out the way of this guide: four spaces of indentation, a
statement per line, the lines that do not fit broken at their brackets and operators; the comments and the empty lines
(one at most) stay. It changes only spaces and line breaks; `--check` lists the files that are not formatted, and the
editors format through the language server ([tools.md](tools.md#formatting)).

## 23. Versions and compatibility

From the 1.0 on a valid program stays valid, with the same behavior, in every 1.x: the next versions add to the
language and to the libraries, they do not change what is there. What is deprecated gives a warning (W0009) and is removed
only by a 2.0. The compiled files, `.ikb` and `.ikl`, are not part of the promise: compile the sources again with each
version. [compatibility.md](compatibility.md) has the details, with what is promised for the tools and for the C++ API.

## 24. Quick reference

**Keywords:**
`abstract and as bool break catch class const continue elif else enum export false finally for fun if import in int
is match namespace none or override panic private protected public real return static string super this true try
typename typeof use var while yield`.

**Reserved** for later versions (not names): `async await defer impl interface macro module operator struct trait type
where`. `list`, `map`, `generator`, `error`, `bytes`, `range` and `assert` are not keywords.

**Declarations:**

```text
var x : int = 1;            var y = 2;           const Z = 3;           const (q, r) = pair;
fun f(a : int, b : int = 2) : int { return a + b; }
fun g<T : ordered>(a : T, b : T) : T { ... }
fun values() : generator<int> { yield 1; yield* [2, 3]; }
class C : Base { public var f : int; fun init() { ... } override fun m() { ... } }
class K { const id : int; static var n = 0; public static const MAX = 9; static fun make() : K { ... } }
abstract class A { abstract fun m() : int; }
class Box<T> { public var v : T; }    class IntBox : Box<int> {}    Box(1)    Box<int?>(none)
enum E { A, B = 5 }          enum S { Empty, Circle(real), Rect { w : real, h : real } }
enum Option<T> { None, Some(T) }
typename Alias = map<string, list<int>>;
namespace n { ... }
import io;   import "path/file.iki" as name;   use io::println;   export fun ...
#[deprecated("note")]        #[derive(equatable, key, printable)]        #[implements(ordered)]        #[test]
```

**Types:** `none bool int real string error bytes`, `list<T>`, `map<K, V>`, `set<T>`, `deque<T>`, `heap<T>`, `generator<T>`, `(A, B)` (a tuple), `(A, B) -> R`, `A | B`, `T?`,
classes, generic classes (`Box<int>`), enums, variants of an enum with data (`S::Circle`),
aliases, type parameters.

**Expressions:** literals `42 3.14 "s" 's' r"raw" """multi""" $"{x:.2}" b"\x00" true none [1, 2] {"k": 1}`, calls
`f(x, name: y)`, `a.b`, `s.length()`, `a[i]`, `(a, b)`, `t.0`, `x?`, `x?.m`, `a ?? b`, `a === b`, `x is T`, `typeof(x)`, `if (c) a else b`, `match (x) { p => a, _ => b }`, `(x) => x + 1`,
`fun (x : int) : int { ... }`, `this`, `super.m()`, `xs.map((x) => x * 2)`, `xs.sorted()`, `range(0, n)`,
`assert(x > 0, "message")`.

**Statements:** `if/elif/else`, `while ... else`, `for (init; cond; step)`, `for (x in xs)`, `for (k, v in m)`,
`for ((a, b) in pairs)`, `(a, b) = (b, a);`,
`match (x) { p => { ... } }`, `break`, `continue`, `@label:`, `return`, `yield x;`, `yield* xs;`, `try/catch/finally`, `panic(...)`, blocks `{ }`.

**Patterns** (`match`): `_`, `n`, `n : int`, `int`, `bytes`, `0`, `"a"`, `Color::Red`, `S::Circle(r)`, `S::Rect { w }`, `(a, _)`,
`a | b`, and a guard `pattern if cond`.
