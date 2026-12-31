# Ikizama for AI assistants

Everything needed to write Ikizama without having seen it before, in one file: load it at the start of a session. Ikizama is a statically
typed, interpreted language; it looks like TypeScript, Swift and Rust but it is none of them, so **do not guess: what is not here
does not exist or must be looked up** (`ikizamac --explain <code>`, [guide.md](guide.md)). `ikizama-dev reference` prints this file.

In the examples `x; // => v` means that `x` is equal to `v`, and `// prints:` is a line of the output. They are run by the tests.

## What surprises

| Habit | In Ikizama |
|---|---|
| `print(x)`, `console.log(x)` | `import io;` at the top of the file, then `io::println(x);` (or `use io::println;` after the imports) |
| `fun main() { ... }` | nothing calls it: the statements at the top level of the file are the program |
| `let x`, `x := 1` | `const x = 1;`, `var x = 1;` when it is assigned again. A `const` list can still change its elements |
| `float`, `double`, `str`, `boolean`, `void` | the types are `int real bool string bytes none`; no `void`: leave the return type out |
| `func`, `fn`, `def`, `function` | `fun f(x : int) : int { return x; }`; only `return` gives a value, never the last expression |
| `if x > 1 {` | parentheses always: `if (x > 1) { ... }`, `while (...)`, `for (...)`; `;` ends every statement |
| `c ? a : b` | `if (c) a else b` as a value |
| `x?` | returns the `error` of `x` from the function at once: not a ternary, not an optional |
| `i++` (and `--i`, which is `-(-i)`), `2 ** 3`, `"ab" * 3` | `i += 1`, `math::pow(2, 3)`, `"ab".repeat(3)` |
| `r * 2` with `r : real` | no implicit conversions: `r * 2.0`, `n.toReal() * r`, `r.round()`, `r.trunc()`. Only an int literal alone where a real goes is a real: `f(1)` |
| `7 / 2` | `3`: the division of ints truncates towards zero, `-7 % 2` is `-1`; an overflow or a division by 0 is a runtime error |
| `1e9` | no exponents in the literals: `1_000_000_000`, `0xff`, `0b101` |
| `null`, `nil`, `undefined`, `None` | `none`; a value can be none only if its type says so: `string?` (it is `string \| none`) |
| `s[0]`, `for (c in s)` | strings have no index: `s.substring(0, 1)`, `for (c in s.characters())`, a list of strings; `substring(start, count)`: **the second argument is a length** |
| `xs[-1]`, `xs[a:b]` | `xs.last()` (it is `T?`), `xs.slice(a, b)`; an index out of range is a runtime error |
| `range(n)` | `range(0, n)`: always the start and the end (excluded), then the step |
| `random.nextInt(1, 6)` | both ends included |
| `len(x)`, `x.length`, `x.size()` | `x.length()`, a method, for strings and containers |
| `xs.append(x)`, `xs.map(f).toString()` | `xs.push(x)`; the text of a list is `$"{xs}"` |
| `list<int>()`, `new Map()`, `const xs = [];` | the containers are literals, an empty one where its type is: `const xs : list<int> = [];`, `const m : map<string, int> = {};`, `{}` for a `set`, `[]` for a `deque` and a `heap` |
| `f"{x}"`, `` `${x}` `` | `$"{x}"`; a brace is written `{{`. There is no `$` before the braces: `$"${x}"` prints a `$` |
| `Point { x: 1 }`, `new Point(1)` | `Point(1)`, through `init`; without an `init` the constructor takes no arguments |
| `count` inside a method | `this.count`, always; also `this.m()` |
| `A.make()`, `Color.Red`, `math.PI` | `::` for what belongs to a class, an enum, a library or a namespace: `A::make()`, `Color::Red`, `math::PI` |
| `throw`, `raise`, exceptions | an expected failure is a value: `T \| error`; `panic("...")` for a bug |
| `switch`, `case`, `default =>` | `match (x) { 1 => "a", _ => "b" }`; a bare name in a pattern catches everything, unless it is the name of a constant: then it is its value |
| `(x) => x + 1` assigned to a variable | the types can be left out only where a function type is expected: `const f = (x : int) => x + 1;` |
| `(x) => { ... }` with statements | `fun (x) { ... }`; after `=>` there is only a value: `(x) => x + 1` |
| `f(a, b,)` | no comma after the last argument or parameter; it is allowed after the last element of a list, a map, an `enum` |
| `private var count = 0;` in a class | a field has its type written, always: `var count : int = 0;` |
| `for (a, b in pairs)` | on a list the first name is the index: `for ((a, b) in pairs)` takes the tuples apart |
| `a == b` for two instances | the same instance, unless the class is `#[derive(equatable)]`; lists, maps and tuples compare their content |

## Keywords

`abstract and as bool break catch class const continue elif else enum export false finally for fun if import in int is match
namespace none or override panic private protected public real return static string super this true try typename typeof use var
while yield`

Reserved, not usable as names: `async await defer impl interface macro module operator struct trait type where`.

## Values, operators, strings

```ikizama
import io;

const name = "Hana"; // the type is inferred, or written: const name : string = "Hana";
var count : int = 3;
count += 1;

7 / 2; // => 3
7.0 / 2.0; // => 3.5
count.toReal() * 1.5; // => 6.0
(6 & 3) | (1 << 3); // => 10
!(count > 3) or name == "Hana"; // => true
"n = " + count; // => "n = 4"
$"{name}: {3.14159:.2} [{count:4}] [{count:04}] [{name:<6}] [{255:x}] {{}}"; // => "Hana: 3.14 [   4] [0004] [Hana  ] [ff] {}"
r"C:\new"; // => "C:\\new"
"héllo".length(); // => 5
"a,b,c".split(","); // => ["a", "b", "c"]
"héllo".substring(1, 3); // => "éll"
"12".toInt() + 1; // => 13
"x".toIntOrNone() ?? 0; // => 0
(2.5).round(); // => 3
b"GIF\x89".length(); // => 4

io::println(name);
// prints: Hana
io::println($"{[1, 2]} {("a", 1.0)}");
// prints: [1, 2] ("a", 1)
```

`"12x".toInt()` stops the program: `toIntOrNone()`, `toRealOrNone()` give `none`. `"""` opens a string of several lines, without the
indentation of the line that closes it. Comments: `//`, `/* */`; `//` lines just above a declaration are its documentation.

## Control flow

```ikizama
import io;

fun size(n : int) : string {
    if (n > 100) {
        return "big";
    }
    elif (n > 10) {
        return "medium";
    }

    return "small";
}

size(50); // => "medium"

for (i in range(0, 3)) {
    io::print($"{i} ");
}

for (index, word in ["a", "b"]) {
    io::print($"{index}{word} ");
}

for (key, value in {"x": 1, "y": 2}) {
    io::print($"{key}={value} ");
}

var n = 0;

while (true) {
    n += 1;

    if (n > 5) {
        break;
    }
}

for (var i = n; i > 0; i -= 2) {
    io::print($"{i} ");
}

io::println("end");
// prints: 0 1 2 0a 1b x=1 y=2 6 4 2 end
```

`@outer: for (...) { ... break @outer; }` leaves two loops. A function with a return type must return on every path (E0400).

## Functions

```ikizama
fun greet(name : string, greeting : string = "Hello") : string {
    return $"{greeting}, {name}";
}

fun apply(f : (int) -> int, times : int, start : int) : int {
    var value = start;

    for (_ in range(0, times)) {
        value = f(value);
    }

    return value;
}

fun counter() : () -> int {
    var n = 0;

    return fun () : int {
        n += 1;
        return n;
    };
}

fun largest<T : ordered>(items : list<T>) : T {
    var best = items[0];

    for (item in items) {
        if (item > best) {
            best = item;
        }
    }

    return best;
}

greet("Ren", greeting: "Hi"); // => "Hi, Ren"
apply((x) => x * 2, 3, 1); // => 8
const next = counter();
next() + next(); // => 3
largest(["b", "c", "a"]); // => "c"
```

Functions can be called before their declaration; the variables of the top level must be declared before the functions that use them.
The constraints of a type parameter: `equatable`, `ordered`, `key` (of a map or a set), `printable`, `numeric`, `add`, ...
(`<T : key + printable>`).

## Containers

Built in, no import: `list<T>`, `map<K, V>`, `set<T>`, `deque<T>`, `heap<T>` (the smallest first). They are shared by reference
(`copy()`), and keep the order of insertion.

```ikizama
const xs = [3, 1, 2];
xs.push(5);
xs[0] = 4;
xs; // => [4, 1, 2, 5]
xs.sorted(); // => [1, 2, 4, 5]
xs.sorted((a, b) => b - a); // => [5, 4, 2, 1]
xs.filter((x) => x > 1).map((x) => x * 10).join(" "); // => "40 20 50"
xs.reduce(0, (total, x) => total + x); // => 12
xs.find((x) => x > 100); // => none
xs.slice(1, 3); // => [1, 2]
xs.contains(2) and !xs.isEmpty(); // => true

const ages : map<string, int> = {"Hana": 17};
ages["Ren"] = 19;
ages.contains("Mio"); // => false
ages.get("Mio", 0); // => 0
ages.getOrNone("Ren") ?? 0; // => 19
ages.keys(); // => ["Hana", "Ren"]

const groups : map<int, list<string>> = {};
groups.getOrInsert(1, []).push("a");
groups; // => {1: ["a"]}

const seen : set<int> = {1, 2};
seen.add(2); // => false

const (quotient, remainder) = (17 / 5, 17 % 5);
quotient * 10 + remainder; // => 32
const pairs = [("a", 1), ("b", 2)];
pairs[1].0; // => "b"
pairs.toMap(); // => {"a": 1, "b": 2}
```

`ages["Mio"]` of a missing key is a runtime error (E0510). A container must not change while a `for` goes over it (E0511).

- all: `length isEmpty contains clear copy`
- list: `push pop insert(index, value) removeAt remove(value) indexOf lastIndexOf pushAll fill swap binarySearch insertionIndex sort sortBy
  reverse slice(start, end) zip chunked windowed flatten toMap`; also of the deques and the sets when it makes sense: `map filter
  reduce(initial, f) any all count find findIndex min max sum average join sorted sortedBy reversed first last take drop takeWhile dropWhile
  removeIf flatMap distinct distinctBy groupBy partition minBy maxBy sumBy counts toSet toList`
- map: `get(key, default) getOrNone getOrInsert(key, default) remove keys values items sortedKeys setAll mapValues filter((k, v) => ...)
  removeIf`
- set: `add addAll remove union intersection difference symmetricDifference isSubsetOf isDisjoint`
- deque: `push pushFront pop popFront peek peekFront`; heap: `push pop peek`. The heap takes values with an order (a tuple element by element:
  `heap<(int, string)>`), and cannot be printed nor iterated

`pop()` and `peek()` give a `T`, never `none`: on an empty container they are a runtime error, so test `isEmpty()` first.

## None, unions, `is`

```ikizama
fun describe(value : int | string | none) : string {
    if (value is int) {
        return $"int {value + 1}";
    }

    if (value == none) {
        return "nothing";
    }

    return "string " + value.toUpper();
}

describe(1); // => "int 2"
describe("a"); // => "string A"

class Person {
    public var nickname : string? = none;
}

const person = Person();
const nickname = person.nickname;

if (nickname != none) {
    nickname.length();
}

person.nickname ?? "?"; // => "?"
person.nickname?.length() ?? 0; // => 0
```

**Only variables are narrowed, not fields nor elements**: copy `person.nickname` or `xs[i]` in a `const` first, then test it. `x is T`
is the only test: there are no casts (`as` is only for the imports).

## Errors

```ikizama
import io;

fun parse(text : string) : int | error {
    const value = text.toIntOrNone();

    if (value == none) {
        return error($"not a number: {text}", "parse"); // the message, and a code
    }

    return value;
}

fun total(texts : list<string>) : int | error {
    var sum = 0;

    for (text in texts) {
        sum += parse(text)?; // an error is returned at once, else the int
    }

    return sum;
}

total(["1", "2"]); // => 3
const failed = total(["1", "x"]);

if (failed is error) {
    io::println($"{failed.code}: {failed.message}");
}
// prints: parse: not a number: x

try {
    const empty : list<int> = [];
    io::println(empty[0]);
}
catch (e) {
    io::println(e.code);
}
finally {
    io::println("done");
}
// prints: E0509
// prints: done
```

`?` at the top level ends the program with the error. `try`/`catch` is for the runtime errors and `panic("...")`; it does not see the
`error` values that a function returns. An `error` that nobody looks at is lost without a warning.
A value that can be an `error` or a class that is not `printable` cannot be printed nor interpolated: test it first (`if (x is error)`), or
`debug::inspect(x)`, after `import debug;`, gives the text of any value.

## Enums and `match`

```ikizama
enum Color { Red, Green }

enum Shape {
    Empty,
    Circle(real),
    Rect { width : real, height : real },
}

fun area(shape : Shape) : real {
    return match (shape) {
        Shape::Empty => 0.0,
        Shape::Circle(r) => 3.0 * r * r,
        Shape::Rect { width, height } if width == height => width * width,
        Shape::Rect { width: w, height: h } => w * h,
    };
}

area(Shape::Circle(2.0)); // => 12.0
area(Shape::Rect(width: 2.0, height: 3.0)); // => 6.0
Color::Red.name(); // => "Red"
Color::values().length(); // => 2

const n = "7".toInt();
match (n) {
    0 => "zero",
    1 | 2 => "few",
    x if x < 0 => "negative",
    _ => "many",
}; // => "many"
```

A `match` must cover every value (E0341). The arms of a statement are blocks, without commas: `match (n) { 0 => { ... } _ => { ... } }`. Patterns:
`_`, a name, `n : int` (a type), literals, `Color::Red`, `(a, _)`, `a | b`, a guard `if`.

## Classes

```ikizama
abstract class Animal {
    protected const name : string; // the fields are private if nothing is written, the methods public
    static var made = 0;

    fun init(name : string) {
        this.name = name;
        Animal::made += 1;
    }

    abstract fun sound() : string;

    fun speak() : string {
        return $"{this.name}: {this.sound()}";
    }

    static fun count() : int {
        return Animal::made;
    }
}

class Dog : Animal {
    fun init(name : string) {
        super.init(name);
    }

    override fun sound() : string {
        return "woof";
    }
}

#[derive(equatable, key, printable)]
#[implements(add)]
class Point {
    public const x : int;
    public const y : int;

    fun init(x : int, y : int = 0) {
        this.x = x;
        this.y = y;
    }

    fun add(other : Point) : Point {
        return Point(this.x + other.x, this.y + other.y);
    }
}

class Box<T> {
    public var value : T;

    fun init(value : T) {
        this.value = value;
    }
}

const animals : list<Animal> = [Dog("Rex")];
animals[0].speak(); // => "Rex: woof"
animals[0] is Dog; // => true
Animal::count(); // => 1
Point(1, 2) + Point(3); // => Point(4, 2)
$"{Point(1, 2)}"; // => "Point(x: 1, y: 2)"
Box("a").value; // => "a"
```

Single inheritance, no interfaces. `#[derive(...)]` writes the methods from the fields, `#[implements(...)]` says that the class writes them:
`equatable` (`equals(other) : bool`), `ordered` (`compare(other) : int`), `key` (`hash() : int`), `printable` (`toString() : string`), the
operators (`add`, `subtract`, `multiply`, `divide`, `negate`, ...). An instance is printed only when its class is `printable`.

## Generators, aliases, modules

```ikizama
typename Scores = map<string, int>;

namespace numbers {
    const LIMIT = 3;

    fun evens() : generator<int> {
        var n = 0;

        while (true) {
            yield n;
            n += 2;
        }
    }
}

const scores : Scores = {"a": numbers::LIMIT};
scores["a"]; // => 3
numbers::evens().filter((n) => n > 0).take(3).toList(); // => [2, 4, 6]
```

```text
// shapes.iki: only what is exported can be used outside
export fun area(side : real) : real { return side * side; }

// main.iki: the imports come first; a file in quotes, a library without
import "shapes.iki";            // its names after shapes::, or: import "lib/shapes.iki" as geometry;
import io;
use shapes::area;
io::println(area(2.0));
```

## The tools

```text
ikizama-dev run main.iki -- a b      compile and run; a b are os::args()
ikizama-dev check main.iki           the errors and the warnings, nothing is run
ikizama-dev run --fix main.iki       apply the certain corrections of the diagnostics, then run
ikizama-dev test main.iki            run its #[test] functions (--format=json, --filter <text>)
ikizama-dev fmt main.iki             format the file
ikizama-dev query type main.iki:3:7  also: definition, references, members, signature, symbols; outline <file or library>
ikizama-dev run --print "main.iki:12=total" --break "20:i > 3" --trace-calls=area --on-error main.iki   (the debugger)
ikizamac --explain E0302             what an error means, with an example
```

A program has no access to the disk, the environment and the network unless it is given: `--allow-read=data`, `--allow-write=out`,
`--allow-env=HOME`; without it the functions of `fs` give an `error`. Against a program that never ends: `--timeout 5`, `--max-steps
1000000`. Diagnostics as JSON: `check --diagnostics-format=json`, `run --errors-format=json`. Exit codes: 1 it does not compile, 2 a
runtime error, 5 a limit.

```ikizama
fun double(n : int) : int {
    return n * 2;
}

#[test]
fun doublesNumbers() {
    assert(double(2) == 4, "two times two");
}
```

Work in this order: write, `check`, read the `help` and `fix` of the first error (they are precise), `fmt`, `test`. The warnings are worth
fixing: an unused name starts with `_`, a `var` never assigned again is a `const`.

The errors met most often: E0200 a name that does not exist (`this.` or `import` missing), E0216 no such method, E0300 and E0302 the types do not
match (`int` and `real`, a value that can be `none`), E0304 the number of the arguments, E0341 a `match` without a case, E0400 a path
without `return`; when it runs, E0500 division by 0, E0501 overflow, E0505 a wrong argument, E0509 index out of range, E0510 no such key.

## The standard library

`import <name>;` for each one. The functions of `strings` and `bytes` are also methods of their first argument, which need no import:
`strings::split(text, separator)` is `text.split(separator)`. `parseInt`, `parseReal`, `parseIntOrNone` and `parseRealOrNone` are the methods
`toInt()`, `toReal()`, `toIntOrNone()`, `toRealOrNone()`. `math` has only functions. Written with `::` they need the import:
`strings::compare(a, b)`.

`io::print` and `io::println` (and `eprint`, `eprintln`) take every value that an interpolated string takes, not only the types of their
overloads: `io::println([1, 2]);`.

Written here without `fun`, with the fields of a class (all `const` but `var`) on its first line; several lines with a name are its overloads.

<!-- The rest is written by the test QueryTests.TheReferenceForAssistantsHasTheLibraries (IKIZAMA_BLESS=1). -->
<!-- signatures -->

### `args`

```text
class Arguments {
  command(): string?
  commandArguments(): args::Arguments?
  getFlag(name: string): bool
  getInt(name: string): int?
  getList(name: string): list<string>
  getReal(name: string): real?
  getString(name: string): string?
  has(name: string): bool
  helpRequested(): bool
}
class Parser {
  init(program: string, description: string = "")
  choiceOption(name: string, choices: list<string>, short: string = "", help: string = "")
  command(name: string, help: string = ""): args::Parser
  flag(name: string, short: string = "", help: string = "")
  help(): string
  intOption(name: string, short: string = "", help: string = "")
  listOption(name: string, short: string = "", help: string = "")
  parse(arguments: list<string>): args::Arguments | error
  parseOrExit(arguments: list<string>): args::Arguments
  positional(name: string, help: string = "", required: bool = true)
  realOption(name: string, short: string = "", help: string = "")
  rest(name: string, help: string = "")
  stringOption(name: string, short: string = "", help: string = "")
  usage(): string
}
```

### `bytes`

```text
contains(data: bytes, part: bytes): bool
endsWith(data: bytes, part: bytes): bool
find(data: bytes, needle: bytes, from: int = 0): int
findLast(data: bytes, needle: bytes): int
fromInt(value: int, size: int, bigEndian: bool = false): bytes
fromList(values: list<int>): bytes
fromReal(value: real, size: int = 8, bigEndian: bool = false): bytes
isEmpty(data: bytes): bool
join(parts: list<bytes>): bytes
join(parts: list<bytes>, separator: bytes): bytes
length(data: bytes): int
random(count: int): bytes
readInt(data: bytes, position: int, size: int, signed: bool = true, bigEndian: bool = false): int
readReal(data: bytes, position: int, size: int = 8, bigEndian: bool = false): real
repeat(data: bytes, count: int): bytes
replace(data: bytes, old: bytes, new: bytes, count: int? = none): bytes
slice(data: bytes, start: int): bytes
slice(data: bytes, start: int, end: int): bytes
split(data: bytes, separator: bytes, limit: int? = none): list<bytes>
startsWith(data: bytes, part: bytes): bool
toList(data: bytes): list<int>
toText(data: bytes): error | string
toTextLossy(data: bytes): string
```

### `debug`

```text
inspect<T>(value: T): string
trace(): string
```

### `encoding`

```text
base32Decode(text: string): bytes | error
base32Encode(data: bytes): string
base32Encode(data: string): string
base64Decode(text: string, url: bool = false): bytes | error
base64Encode(data: bytes, url: bool = false): string
base64Encode(data: string, url: bool = false): string
hexDecode(text: string): bytes | error
hexEncode(data: bytes): string
hexEncode(data: string): string
urlDecode(text: string): error | string
urlEncode(text: string): string
```

### `fs`

```text
appendBytes(path: string, data: bytes): error?
appendFile(path: string, text: string): error?
copy(from: string, to: string): error?
copyAll(from: string, to: string): error | int
createDirectory(path: string): error?
createTempDirectory(prefix: string = ""): error | string
createTempFile(prefix: string = "", suffix: string = ""): error | string
exists(path: string): bool
glob(pattern: string): error | list<string>
isDirectory(path: string): bool
isFile(path: string): bool
list(path: string): error | list<string>
modifiedAt(path: string): error | int
move(from: string, to: string): error?
openAppend(path: string): error | fs::File
openRead(path: string): error | fs::File
openWrite(path: string): error | fs::File
readBytes(path: string): bytes | error
readFile(path: string): error | string
readLines(path: string): error | list<string>
remove(path: string): error?
removeAll(path: string): error | int
rename(from: string, to: string): error?
size(path: string): error | int
walk(path: string): error | list<string>
writeBytes(path: string, data: bytes): error?
writeFile(path: string, text: string): error?
writeLines(path: string, lines: list<string>): error?
class File {
  const path: string
  close(): error?
  flush(): error?
  isOpen(): bool
  lines(): generator<string>
  position(): error | int
  readAll(): error | string
  readBytes(count: int? = none): bytes | error
  readLine(): error | string | none
  readLines(): error | list<string>
  seek(position: int): error?
  write(text: string): error?
  writeBytes(data: bytes): error?
  writeLine(text: string = ""): error?
}
```

### `hash`

```text
crc32(data: bytes): int
crc32(data: string): int
hmacSha256(key: bytes, data: bytes): bytes
hmacSha256(key: string, data: bytes): bytes
hmacSha256(key: bytes, data: string): bytes
hmacSha256(key: string, data: string): bytes
md5(data: bytes): bytes
md5(data: string): bytes
sameDigest(a: bytes, b: bytes): bool
sha1(data: bytes): bytes
sha1(data: string): bytes
sha256(data: bytes): bytes
sha256(data: string): bytes
sha512(data: bytes): bytes
sha512(data: string): bytes
```

### `io`

```text
eprint(value: none)
eprint(value: bool)
eprint(value: int)
eprint(value: real)
eprint(value: string)
eprintln(value: none)
eprintln(value: bool)
eprintln(value: int)
eprintln(value: real)
eprintln(value: string)
eprintln()
flush()
input(prompt: string = ""): string?
isTerminal(): bool
lines(): generator<string>
print(value: none)
print(value: bool)
print(value: int)
print(value: real)
print(value: string)
println(value: none)
println(value: bool)
println(value: int)
println(value: real)
println(value: string)
println()
readAll(): string
readLine(): string?
```

### `json`

```text
array(): json::Value
null(): json::Value
object(): json::Value
of<T>(p1: T): json::Value
parse(p1: string): error | json::Value
stringify(value: json::Value, indent: int = 0): string
enum Kind { Null = 0, Bool = 1, Int = 2, Real = 3, String = 4, Array = 5, Object = 6 }
class Value {
  asBool(): bool?
  asInt(): int?
  asList(): list<json::Value>?
  asMap(): map<string, json::Value>?
  asReal(): real?
  asString(): string?
  at(index: int): json::Value?
  copy(): json::Value
  equals(p1: json::Value): bool
  get(key: string): json::Value?
  has(key: string): bool
  isArray(): bool
  isBool(): bool
  isInt(): bool
  isNull(): bool
  isNumber(): bool
  isObject(): bool
  isReal(): bool
  isString(): bool
  keys(): list<string>
  kind(): json::Kind
  length(): int
  push(value: json::Value)
  remove(key: string): bool
  set(key: string, value: json::Value)
  toString(): string
}
```

### `math`

```text
abs(x: int): int
abs(x: real): real
abs<T: numeric>(x: T): T
acos(x: real): real
acosh(x: real): real
asin(x: real): real
asinh(x: real): real
atan(x: real): real
atan2(y: real, x: real): real
atanh(x: real): real
bitCount(x: int): int
cbrt(x: real): real
ceil(x: real): real
clamp(x: int, low: int, high: int): int
clamp(x: real, low: real, high: real): real
clamp<T: ordered>(x: T, low: T, high: T): T
cos(x: real): real
cosh(x: real): real
exp(x: real): real
floor(x: real): real
floorDiv(a: int, b: int): int
floorMod(a: int, b: int): int
gcd(a: int, b: int): int
hypot(x: real, y: real): real
isClose(a: real, b: real, tolerance: real = 1e-09): bool
isFinite(x: real): bool
isInfinite(x: real): bool
isNaN(x: real): bool
lcm(a: int, b: int): int
leadingZeros(x: int): int
lerp(a: real, b: real, t: real): real
log(x: real): real
log(x: real, base: real): real
log10(x: real): real
log2(x: real): real
max(a: int, b: int): int
max(a: real, b: real): real
max<T: ordered>(a: T, b: T): T
min(a: int, b: int): int
min(a: real, b: real): real
min<T: ordered>(a: T, b: T): T
pow(base: int, exponent: int): int
pow(base: real, exponent: real): real
pow<T: numeric>(base: T, exponent: T): T
round(x: real): int
roundTo(x: real, digits: int): real
sign(x: int): int
sign(x: real): real
sign<T: numeric>(x: T): T
sin(x: real): real
sinh(x: real): real
sqrt(x: real): real
tan(x: real): real
tanh(x: real): real
toDegrees(x: real): real
toRadians(x: real): real
toReal(x: int): real
trailingZeros(x: int): int
trunc(x: real): int
const E: real = 2.718281828459045
const EPSILON: real = 2.220446049250313e-16
const INFINITY: real = inf
const MAX_INT: int = 9223372036854775807
const MAX_REAL: real = 1.7976931348623157e+308
const MIN_INT: int = -9223372036854775808
const NAN: real = nan
const PI: real = 3.141592653589793
const TAU: real = 6.283185307179586
class Random {
  init(seed: int)
  chance(p: real): bool
  choice<T>(items: list<T>): T
  nextBool(): bool
  nextGaussian(mean: real = 0, deviation: real = 1): real
  nextInt(low: int, high: int): int
  nextReal(): real
  permutation(n: int): list<int>
  sample<T>(items: list<T>, count: int): list<T>
  shuffle<T>(items: list<T>)
}
```

### `os`

```text
args(): list<string>
currentDirectory(): error | string
env(name: string): error | string | none
envNames(): error | list<string>
exit(code: int = 0)
homeDirectory(): error | string
platform(): string
tempDirectory(): error | string
```

### `path`

```text
basename(path: string): string
dirname(path: string): string
elements(path: string): list<string>
extension(path: string): string
isAbsolute(path: string): bool
join(base: string, path: string): string
join(parts: list<string>): string
matches(path: string, pattern: string): bool
normalize(path: string): string
relative(path: string, base: string): string
stem(path: string): string
toAbsolute(path: string): error | string
toAbsolute(path: string, base: string): string
withExtension(path: string, extension: string): string
```

### `regex`

```text
escape(text: string): string
class Match {
  const end: int; const start: int; const text: string
  group(group: int | string): string?
  groups(): list<string?>
  toString(): string
}
class Regex {
  const groupCount: int; const pattern: string
  init(pattern: string, ignoreCase: bool = false, multiline: bool = false, dotAll: bool = false)
  contains(text: string): bool
  find(text: string, from: int = 0): regex::Match?
  findAll(text: string): list<regex::Match>
  matches(text: string): bool
  replace(text: string, with: ((regex::Match) -> string) | string, count: int? = none): string
  split(text: string, limit: int? = none): list<string>
  toString(): string
  static parse(pattern: string, ignoreCase: bool = false, multiline: bool = false, dotAll: bool = false): error | regex::Regex
}
```

### `strings`

```text
capitalize(text: string, language: string? = none): string
characters(text: string): list<string>
compare(a: string, b: string, language: string? = none): int
contains(text: string, part: string): bool
count(text: string, needle: string): int
endsWith(text: string, part: string): bool
equalsIgnoreCase(text: string, other: string): bool
find(text: string, needle: string, from: int = 0): int
findLast(text: string, needle: string): int
format(template: string, values: list<string>): string
format(template: string, values: map<string, string>): string
format<T: printable>(template: string, values: list<T>): string
format<T: printable>(template: string, values: map<string, T>): string
isAscii(text: string): bool
isBlank(text: string): bool
isDigit(text: string): bool
isEmpty(text: string): bool
isLetter(text: string): bool
isLower(text: string): bool
isUpper(text: string): bool
isWhitespace(text: string): bool
join(parts: list<string>, separator: string): string
join<T: printable>(parts: list<T>, separator: string): string
length(text: string): int
lines(text: string): list<string>
padEnd(text: string, width: int, fill: string = " "): string
padStart(text: string, width: int, fill: string = " "): string
parseInt(text: string, base: int = 10): int
parseIntOrNone(text: string, base: int = 10): int?
parseReal(text: string): real
parseRealOrNone(text: string): real?
removePrefix(text: string, prefix: string): string
removeSuffix(text: string, suffix: string): string
repeat(text: string, count: int): string
replace(text: string, old: string, new: string, count: int? = none): string
reversed(text: string): string
split(text: string, separator: string, limit: int? = none): list<string>
startsWith(text: string, part: string): bool
substring(text: string, start: int, count: int? = none): string
toBase(n: int, base: int): string
toBytes(text: string): bytes
toLower(text: string, language: string? = none): string
toString(value: none): string
toString(value: bool): string
toString(value: int): string
toString(value: real): string
toString(value: string): string
toUpper(text: string, language: string? = none): string
trim(text: string): string
trimEnd(text: string): string
trimStart(text: string): string
truncate(text: string, length: int, ellipsis: string = "…"): string
```

### `test`

```text
fail(message: string)
snapshot<T: printable>(name: string, value: T)
```

### `time`

```text
clock(): real
localZone(): string
measure<T>(work: () -> T): real
now(): int
sleep(duration: time::Duration)
zones(): list<string>
enum Style { Short = 0, Medium = 1, Long = 2, Full = 3 }
enum Weekday { Monday = 1, Tuesday = 2, Wednesday = 3, Thursday = 4, Friday = 5, Saturday = 6, Sunday = 7 }
class Date {
  const day: int; const dayOfYear: int; const daysInMonth: int; const isLeapYear: bool; const month: int; const weekOfYear: int; const weekYear: int; const weekday: time::Weekday; const year: int
  init(year: int, month: int, day: int)
  atTime(hour: int = 0, minute: int = 0, second: int = 0, zone: string = "local"): time::DateTime
  compare(other: time::Date): int
  daysUntil(other: time::Date): int
  equals(other: time::Date): bool
  format(pattern: time::Style | string, language: string = "en"): string
  hash(): int
  monthsUntil(other: time::Date): int
  plusDays(count: int): time::Date
  plusMonths(count: int): time::Date
  plusWeeks(count: int): time::Date
  plusYears(count: int): time::Date
  toString(): string
  yearsUntil(other: time::Date): int
  static parse(text: string, pattern: string? = none, language: string = "en"): error | time::Date
  static today(zone: string = "local"): time::Date
}
class DateTime {
  const date: time::Date; const day: int; const dayOfYear: int; const hour: int; const isDaylightTime: bool; const millisecond: int; const minute: int; const month: int; const offset: time::Duration; const second: int; const timestamp: int; const weekday: time::Weekday; const year: int; const zone: string
  init(year: int, month: int, day: int, hour: int = 0, minute: int = 0, second: int = 0, millisecond: int = 0, zone: string = "local")
  add(duration: time::Duration): time::DateTime
  compare(other: time::DateTime): int
  equals(other: time::DateTime): bool
  format(pattern: time::Style | string, language: string = "en"): string
  hash(): int
  inZone(zone: string): time::DateTime
  plusDays(count: int): time::DateTime
  plusMonths(count: int): time::DateTime
  plusWeeks(count: int): time::DateTime
  plusYears(count: int): time::DateTime
  subtract(other: time::DateTime): time::Duration
  toString(): string
  static fromTimestamp(milliseconds: int, zone: string = "local"): time::DateTime
  static now(zone: string = "local"): time::DateTime
  static parse(text: string, pattern: string? = none, zone: string = "local", language: string = "en"): error | time::DateTime
}
class Duration {
  const daysPart: int; const hoursPart: int; const millisecondsPart: int; const minutesPart: int; const secondsPart: int; const totalDays: real; const totalHours: real; const totalMilliseconds: int; const totalMinutes: real; const totalSeconds: real
  abs(): time::Duration
  add(other: time::Duration): time::Duration
  compare(other: time::Duration): int
  divide(divisor: int): time::Duration
  equals(other: time::Duration): bool
  hash(): int
  multiply(factor: int): time::Duration
  multiplyRight(factor: int): time::Duration
  negate(): time::Duration
  subtract(other: time::Duration): time::Duration
  subtractRight(from: time::DateTime): time::DateTime
  toString(): string
  static days(count: int): time::Duration
  static hours(count: int): time::Duration
  static milliseconds(count: int): time::Duration
  static minutes(count: int): time::Duration
  static parse(text: string): error | time::Duration
  static seconds(count: int): time::Duration
  static seconds(count: real): time::Duration
}
```

### `utf8`

```text
byteLength(text: string): int
codePoints(text: string): list<int>
displayWidth(text: string): int
fromCodePoint(codePoint: int): string
fromCodePoints(codePoints: list<int>): string
graphemeCount(text: string): int
graphemes(text: string): list<string>
isHiragana(text: string): bool
isKanji(text: string): bool
isKatakana(text: string): bool
nfc(text: string): string
nfd(text: string): string
nfkc(text: string): string
nfkd(text: string): string
removeMarks(text: string): string
sentences(text: string, language: string = "en"): list<string>
toFullWidth(text: string): string
toHalfWidth(text: string): string
toHiragana(text: string): string
toKatakana(text: string): string
words(text: string, language: string = "en"): list<string>
```

### `uuid`

```text
v1(): uuid::Uuid
v3(space: uuid::Uuid, name: string): uuid::Uuid
v3(space: uuid::Namespace, name: string): uuid::Uuid
v3(space: uuid::Uuid, name: bytes): uuid::Uuid
v3(space: uuid::Namespace, name: bytes): uuid::Uuid
v4(random: math::Random? = none): uuid::Uuid
v5(space: uuid::Uuid, name: string): uuid::Uuid
v5(space: uuid::Namespace, name: string): uuid::Uuid
v5(space: uuid::Uuid, name: bytes): uuid::Uuid
v5(space: uuid::Namespace, name: bytes): uuid::Uuid
v6(): uuid::Uuid
v7(random: math::Random? = none): uuid::Uuid
enum Namespace { Dns = 0, Url = 1, Oid = 2, X500 = 3 }
enum Variant { Ncs = 0, Rfc = 1, Microsoft = 2, Future = 3 }
class Uuid {
  const timestamp: int?; const variant: uuid::Variant; const version: int?
  compare(other: uuid::Uuid): int
  equals(other: uuid::Uuid): bool
  hash(): int
  toBytes(): bytes
  toString(): string
  static fromBytes(data: bytes): error | uuid::Uuid
  static max(): uuid::Uuid
  static nil(): uuid::Uuid
  static parse(text: string): error | uuid::Uuid
}
```
