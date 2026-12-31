# Standard library

The standard library is made of **native** libraries: functions implemented in C++ in the virtual machine
(`src/core/stdlib`). A program imports a library by name, without quotes, and calls its functions with the name of
the library:

```
import io;
import math;

io::println(math::sqrt(2.0));
```

`import math as m;` gives the library another name; `use io::println;` (at the top level of a file or in a namespace)
gives a short name to one of its functions: see [grammar.md](grammar.md). An application that embeds the VM can add
its own libraries next to these ones (`NativeRegistry`, `common/native.h`).

**Permissions.** The functions that read or write files, read the environment variables, use the network or start
other programs need a permission, which the command-line tools grant with `--allow-read`, `--allow-env`, ...
([tools.md](tools.md), "Permissions") and an application with `Options::permissions`; without it they return the `error`
E0518 before doing anything (the few that cannot return an error, such as `fs::exists`, stop with the runtime error
E0518, which a `catch` handles). Their description says which one: the functions of [`fs`](#fs), `os::env` and
`os::currentDirectory`. The console (`io`) and the other libraries of this page need none (`test::snapshot` reads
and writes its files outside of the permissions of the program).

**Modules.** `io` is the console, `fs` the files and folders, `os` the program and its environment: an
application can give its scripts the console without the disk by leaving `fs` and `os` out of its registry
(`addStandardLibrary(registry, {"io", "math", ...})`, [embedding.md](embedding.md)); `import fs;` is then E0214.

**Overloads.** A name can have several functions with different parameter types (`math::abs(int) -> int` and
`math::abs(real) -> real`). A call chooses the one whose parameters are the types of the arguments (E0307 when there is
none). A function used as a value (passed to a function, stored in a variable) needs a type that chooses the overload:
`var say : (string) -> none = io::println;` (E0308 otherwise); a name with one function needs nothing.

**Printable values.** `io::print`, `io::println` and `strings::toString` also take a value whose type is known
only at run time: a union of `none`, `bool`, `int`, `real`, `string`, the enums and the tuples of them (`int | string`,
`string?`, `Color | none`; `(int, string)`, written `(1, "a")`; the enums with data whose fields are printable,
written like their declaration, `Shape::Circle(1.5)`), an instance of a class declared `printable` (by its
`toString`), a list, a map, a set or a deque of printable values (`["a", "b"]`, `{"x": 1}`: the strings inside a
value are written as literals) or a `T : printable` of a generic function. When no overload takes the type of the argument, the
compiler converts the value to its text (as `io::print` writes it, an enum by its name: `Color::Red`) and calls the
overload of `string`. The generic functions (`strings::join`, `strings::format`) show the values of an enum by their
name too (an application's functions use `NativeContext::printableValue()`). An application marks its own functions the same way with
`NativeModule::convertToText()`. Only these functions take the value of an enum as its name (`Color::Red`); the
other functions that take a `string` do not (E0300, pass `c.toString()`).

**Generic overloads.** Some functions also have a generic overload for the values of a type parameter, with
the constraints of the generic functions (`math::max` has `<T : ordered>(T, T) -> T` next to `(int, int) -> int`). A call chooses an exact
overload first, then a generic one whose type parameters the arguments give and satisfy (`math::max("a", "b")`, or the
`T` of a generic function). The types are erased: one implementation looks at the values. A generic overload is only
called; a function value (`const f : (int, int) -> int = math::max;`) is one of the other overloads. The instances
of the classes declared `ordered` and `printable` go there too: `math::max(v1, v2)` calls their `compare`,
`strings::join(points, ", ")` their `toString`.

**Names and default values.** The parameters of the functions have names (the ones in the tables below), for
the named arguments: `strings::find(text, "b", from: 2)`, `math::Random(seed: 7).nextInt(low: 1, high: 6)`. Some have
a default value, given by the compiler when the argument is left out (`strings::find(text, needle, from : int = 0)`).
An application names the parameters of its own functions with the last argument of `NativeModule::add()` (or
`NativeModule::parameters()`, `NativeClass::method()`, `NativeClass::constructor()`, `embed::Library::function()`):
`{"text", {"start", Variant(ikiint64_t{0})}}`, a default value being a constant (`none`, `bool`, `int`, `real` or
`string`) of the type of its parameter, after the parameters without one.

**Errors.** A function that receives a value it does not accept stops the program with a runtime error, E0505 unless
noted: the function is the innermost frame of the stack trace (`at math::sqrt (native)`), the position is the call.

**Characters.** The functions of `strings` count characters (Unicode code points), not bytes: `"日本".length()`
is 2. The user-perceived characters (graphemes: `👍🏽`, or `か` + a combining mark) are in `utf8`.

**Constants.** A library can declare constants (`math::PI`): they are folded into the code that uses them.

## Methods of the basic types

Some functions are also methods of the values, called without an import: `"a,b".split(",")` is
`strings::split("a,b", ",")`. The method is the same function, with the value before the `.` as its first argument;
the other arguments, their names and default values are the ones of the function (`text.find("b", from: 2)`). A method
used as a value is bound to its value (`const size = text.length;`); `format` has several overloads and is only called.

| Type | Methods |
|---|---|
| `string` | `length`, `isEmpty`, `isBlank`, `substring`, `split`, `lines`, `characters`, `find`, `findLast`, `count`, `contains`, `startsWith`, `endsWith`, `replace`, `removePrefix`, `removeSuffix`, `trim`, `trimStart`, `trimEnd`, `padStart`, `padEnd`, `truncate`, `reversed`, `toUpper`, `toLower`, `capitalize`, `compare`, `equalsIgnoreCase`, `isLetter`, `isDigit`, `isWhitespace`, `isUpper`, `isLower`, `isAscii`, `repeat`, `format`, `toString`, `toBytes` (the functions of [`strings`](#strings) with the same name); `toInt()` (`strings::parseInt`), `toReal()` (`strings::parseReal`), `toIntOrNone()`, `toRealOrNone()` (`strings::parseIntOrNone`, `strings::parseRealOrNone`) |
| `int` | `toString()` (`strings::toString`), `toBase(base)` (`strings::toBase`), `toReal()` (`math::toReal`) |
| `real` | `toString()`, `round()` (`math::round`), `trunc()` (`math::trunc`) |
| `bool` | `toString()` |
| `bytes` | `length`, `isEmpty`, `slice`, `split`, `find`, `findLast`, `contains`, `startsWith`, `endsWith`, `replace`, `repeat`, `readInt`, `readReal`, `toText`, `toTextLossy`, `toList` (the functions of [`bytes`](#bytes) with the same name), `toString()` (their literal, `b"GIF\x00"`) |
| `none`, a union of printable types, a `T : printable` | `toString()` (the text of the value, as `io::print` writes it) |

The enums have `toInt()`, `name()` and `toString()` (the enums with data `name()` and, when their fields are
printable, `toString()`), the errors the fields `message`, `code` and `trace`.
The other functions of `math` (`abs`, `sqrt`, `min`...) and the functions of `utf8` are only functions. The methods come
from the registry of the compilation: an application that leaves out the library `strings` has no methods of the
strings (E0216), one without `bytes` no methods of the bytes.

## Containers

The methods of `list<T>` and `map<K, V>` and of `set<T>`, `deque<T>` and `heap<T>`, described in
[grammar.md](grammar.md): built into the language, called as `items.push(3)`; not values (E0313). Their parameters have
names (`items.insert(index: 0, value: x)`). The errors are runtime errors with the stack trace.

| `list<T>` | Description |
|---|---|
| `length() -> int` | number of elements |
| `push(value : T)` | adds an element at the end |
| `pop() -> T` | removes and returns the last element; on an empty list: E0509 |
| `insert(index : int, value : T)` | inserts at position `index` (0 to `length()`), E0509 otherwise |
| `removeAt(index : int) -> T` | removes and returns the element at position `index`, E0509 out of range |
| `contains(value : T) -> bool` | whether an element is `==` to `value` (the elements are `equatable`) |
| `indexOf(value : T) -> int` | the first position of an element `==` to `value`, -1 when there is none |
| `clear()` | removes all the elements |
| `pushAll(values : list<T>)` | adds all the elements of a list at the end |
| `remove(value : T) -> bool` | removes the first element `==` to `value`; whether there was one |
| `lastIndexOf(value : T) -> int` | the last position of an element `==` to `value`, -1 when there is none |
| `binarySearch(value : T) -> int` | in a sorted list (`T : ordered`), found by halves: the first position of an equal element, -1 when there is none; the answer means nothing when the list is not sorted |
| `insertionIndex(value : T) -> int` | where to `insert` a value in a sorted list to keep it sorted: after the equal elements |
| `fill(value : T)` | every element becomes `value` |
| `swap(i : int, j : int)` | exchanges two elements; E0509 out of range |

Every container also has `isEmpty() -> bool` and `copy()`, a new container of the same kind with the same elements
(the elements are not copied: two lists of instances share the instances).

| `map<K, V>` | Description |
|---|---|
| `length() -> int` | number of keys |
| `contains(key : K) -> bool` | whether the key is there |
| `get(key : K, default : V) -> V` | the value of the key, or `default` |
| `getOrInsert(key : K, default : V) -> V` | the value of the key; when it is not there, adds it with `default` first |
| `remove(key : K) -> bool` | removes the key; whether it was there |
| `keys() -> list<K>`, `values() -> list<V>` | new lists, in the order of insertion of the keys |
| `clear()` | removes all the keys |
| `getOrNone(key : K) -> V?` | the value of the key, `none` when it is not there: `ages.getOrNone("bo") ?? 0` |
| `setAll(other : map<K, V>)` | sets all the keys of the other map, whose values win |

| `set<T>` (`T : key`) | Description |
|---|---|
| `length() -> int` | number of elements |
| `contains(value : T) -> bool` | whether the element is there |
| `add(value : T) -> bool` | adds the element; whether it was not there before |
| `remove(value : T) -> bool` | removes the element; whether it was there |
| `union(other : set<T>) -> set<T>` | a new set with the elements of both (this one first, in order) |
| `intersection(other : set<T>) -> set<T>` | a new set with the elements of this one that are in `other` |
| `difference(other : set<T>) -> set<T>` | a new set with the elements of this one that are not in `other` |
| `toList() -> list<T>` | a new list of the elements, in the order of insertion |
| `clear()` | removes all the elements |
| `addAll(values : list<T>)` | adds all the elements of a list |
| `symmetricDifference(other : set<T>) -> set<T>` | a new set with the elements that only one of the two has |
| `isSubsetOf(other : set<T>) -> bool`, `isDisjoint(other : set<T>) -> bool` | whether all the elements of this one, or none of them, are in `other` |

| `deque<T>` | Description |
|---|---|
| `length() -> int` | number of elements |
| `push(value : T)`, `pushFront(value : T)` | adds an element at the end, at the beginning |
| `pop() -> T`, `popFront() -> T` | removes and returns the last, the first element; on an empty deque: E0509 |
| `contains(value : T) -> bool` | whether an element is `==` to `value` |
| `clear()` | removes all the elements |
| `peek() -> T`, `peekFront() -> T` | the last, the first element, kept; on an empty deque: E0509 |
| `pushAll(values : list<T>)`, `remove(value : T) -> bool`, `toList() -> list<T>` | as for the lists; a new list of the elements |

| `heap<T>` (`T : ordered`) | Description |
|---|---|
| `length() -> int` | number of elements |
| `push(value : T)` | adds an element |
| `pop() -> T` | removes and returns the smallest element; on an empty heap: E0509 |
| `peek() -> T` | the smallest element, kept; on an empty heap: E0509 |
| `toList() -> list<T>` | a new list of the elements, sorted (the heap is not changed) |
| `clear()` | removes all the elements |

```
const scores : map<string, int> = {"hana": 3};
scores["soa"] = 5;
for (name, score in scores) {
    io::println(name + ": " + score);   // hana: 3, then soa: 5
}
scores.get("ken", 0);                     // 0
const groups : map<string, list<string>> = {};
groups.getOrInsert("a", []).push("ann");  // the list of "a", made the first time
const tasks : heap<int> = [3, 1, 2];
tasks.pop();                              // 1
```

### Collection functions

More methods of the lists, and of the sets and deques where they make sense: the ones that take a function call it
once per element, in order (a lambda takes the types of its parameters from the elements: `xs.map((x) => x * 2)`); the
container must not get or lose elements meanwhile (E0511). The compiler writes them as loops in the code of the caller:
an error in the function has the stack trace of an ordinary call.

| Method | Of | Description |
|---|---|---|
| `sort(compare : (T, T) -> int = ascending)` | list | sorts the list in place, stable (equal elements keep their order); without a function by the order of the elements (`T : ordered`, E0324 otherwise; reals with NaN after the numbers), with one `a` before `b` when `compare(a, b)` is negative. A function that is not an order does not stop the sort: the elements are all kept. An error in it leaves the list as it was |
| `sortBy<K : ordered>(key : (T) -> K)` | list | sorts in place by the key of each element (computed once per element), stable |
| `sorted(compare = ascending) -> list<T>`, `sortedBy(key) -> list<T>` | list, deque, set | the same, in a new list |
| `reverse()` | list, deque | reverses the order in place |
| `reversed()` | list, deque | a new container of the same kind, in the reverse order |
| `slice(start : int, end : int = length()) -> list<T>` | list | a new list of the elements from `start` to `end` (excluded): positions from 0 to `length()`, the start not after the end (E0509) |
| `map<U>(transform : (T) -> U) -> list<U>` | list, deque, set | a new list of the results |
| `filter(predicate : (T) -> bool)` | list, deque, set | a new container of the same kind with the elements for which the function is true |
| `reduce<U>(initial : U, combine : (U, T) -> U) -> U` | list, deque, set | the value made by `combine` from `initial` and each element in turn |
| `any(predicate) -> bool`, `all(predicate) -> bool` | list, deque, set | whether the function is true for some, for every element (it stops at the first that decides; an empty container: `false`, `true`) |
| `count(predicate) -> int` | list, deque, set | how many elements the function is true for |
| `find(predicate) -> T?` | list, deque, set | the first element for which the function is true, `none` when there is none |
| `findIndex(predicate) -> int` | list, deque | its position, -1 when there is none |
| `min() -> T`, `max() -> T` | list, deque, set | the smallest, the largest element (the first of the equal ones; `NAN` when there is one; `T : ordered`); empty: E0509 |
| `sum() -> T` | list, deque, set | the sum of the `int` or `real` elements, 0 when empty; an `int` overflow is E0501 |
| `join(separator : string) -> string` | list, deque, set | the text of the elements (`T : printable`, as `io::print` writes them) with the separator between them |
| `counts() -> map<T, int>` | list, deque | how many times each element is there (`T : key`), in the order of their first appearance: the `Counter` of Python |
| `sortedKeys() -> list<K>` | map | the keys sorted (`K : ordered`) |
| `items() -> list<(K, V)>` | map | the keys with their values, in order: `for ((k, v) in m.items())` |

More of them:

| Method | Of | Description |
|---|---|---|
| `first() -> T?`, `last() -> T?` | list, deque, set | `none` when it is empty |
| `take(count : int) -> list<T>`, `drop(count : int) -> list<T>` | list, deque, set | the first `count` elements, all but the first `count`; a count past the end is not an error, a negative one is E0505 |
| `takeWhile(predicate) -> list<T>`, `dropWhile(predicate) -> list<T>` | list, deque, set | the elements before the first one for which the function is false; that one and the ones after it |
| `removeIf(predicate) -> int` | list, deque, set, map | removes the elements for which the function is true and gives their number; an error in the function leaves the container as it was. For a map the function takes the key and the value |
| `flatMap<U>(transform : (T) -> list<U>) -> list<U>` | list, deque, set | the elements of all the lists that the function gives |
| `flatten() -> T` | list of lists | the elements of its lists in one list (one level) |
| `distinct() -> list<T>`, `distinctBy<K : key>(key : (T) -> K) -> list<T>` | list, deque | each element once (`T : key`), or one for each key: the first of them, in order |
| `groupBy<K : key>(key : (T) -> K) -> map<K, list<T>>` | list, deque, set | the elements by their key, in order |
| `partition(predicate) -> (list<T>, list<T>)` | list, deque, set | the elements for which the function is true, and the others |
| `zip<U>(other : list<U>) -> list<(T, U)>` | list | the pairs of the elements at the same position, as many as the shorter list has |
| `chunked(size : int) -> list<list<T>>` | list | the elements in lists of `size`, the last one may be shorter; a size below 1: E0505 |
| `windowed(size : int, step : int = 1) -> list<list<T>>` | list | the lists of `size` elements that start at 0, `step`, 2 × `step`...; only whole ones |
| `minBy<K : ordered>(key : (T) -> K) -> T`, `maxBy(key) -> T` | list, deque, set | the element with the smallest, the largest key (the first of the equal ones); empty: E0509 |
| `sumBy(value : (T) -> int) -> int`, `sumBy(value : (T) -> real) -> real` | list, deque, set | the sum of the results, 0 when empty; an `int` overflow is E0501 |
| `average() -> real` | list, deque, set | the mean of the `int` or `real` elements; empty: E0509 |
| `toSet() -> set<T>` | list, deque | the elements once (`T : key`) |
| `toMap() -> map<K, V>` | list of pairs `(K, V)` | the map of the pairs, the opposite of `items()`; the last pair of a key wins |
| `mapValues<U>(transform : (V) -> U) -> map<K, U>` | map | the same keys with other values |
| `filter(predicate : (K, V) -> bool) -> map<K, V>` | map | the keys for which the function is true, with their values |

The generators have `drop(count)` and `takeWhile(predicate)`, lazy like `take`, and `reduce`, `any`, `all`, `count` and
`find`, which take the values of the generator up to the one that decides.

`range(start : int, end : int, step : int = 1) -> list<int>` is a built-in function (no import; a declaration of the
name `range` hides it): the ints from `start`, by `step`, before `end` (`range(0, 3)` is `[0, 1, 2]`, `range(3, 0, -1)`
is `[3, 2, 1]`); a step of 0 is E0505. In `for (i in range(...))` it is not a list: the loop counts.

```
const words = ["kiwi", "fig", "banana", "apple"];
words.map((w) => w.length());                   // [4, 3, 6, 5]
words.filter((w) => w.length() > 3);            // ["kiwi", "banana", "apple"]
words.sorted();                                  // ["apple", "banana", "fig", "kiwi"]
words.sortedBy((w) => w.length());              // ["fig", "kiwi", "apple", "banana"]
words.reduce(0, (total, w) => total + w.length());  // 18
[3, 1, 2].sorted((a, b) => b - a);               // [3, 2, 1]
words.groupBy((w) => w.length());                // {4: ["kiwi"], 3: ["fig"], 6: ["banana"], 5: ["apple"]}
words.maxBy((w) => w.length());                  // "banana"
words.zip(range(0, 4)).toMap();                  // {"kiwi": 0, "fig": 1, "banana": 2, "apple": 3}
[1, 2, 3, 4, 5].chunked(2);                      // [[1, 2], [3, 4], [5]]
["a", "b", "a"].counts();                        // {"a": 2, "b": 1}
for (i in range(0, 10, 2)) { ... }               // 0, 2, 4, 6, 8
```

## `io`

The console: the standard output, the standard error and the standard input of the program (when it is embedded, the
streams of the VM: `Options::output`, `errorOutput`, `input`). It needs no permission; the files are in [`fs`](#fs).

| Function | Description |
|---|---|
| `print(value) -> none` | writes the value, for `value` of type `none`, `bool`, `int`, `real` or `string` (one overload per type), a union of them or a `T : printable`, an enum (its name) |
| `println(value) -> none` | the same, followed by a new line |
| `println() -> none` | a new line |
| `eprint(value)`, `eprintln(value)`, `eprintln() -> none` | the same on the standard error: messages that are not the output of the program |
| `readLine() -> string?` | the next line of the standard input, without its end (`\n` or `\r\n`); `none` at the end of the input |
| `readAll() -> string` | the rest of the standard input, `""` at its end |
| `lines() -> generator<string>` | the lines of the standard input, each one read when the program asks for it: `for (line in io::lines())`. After a `break` the input goes on from the next line |
| `input(prompt : string = "") -> string?` | writes the prompt, without a new line, then reads a line as `readLine()` |
| `flush() -> none` | writes now what the output and the standard error keep in memory (`print` and the others already do) |
| `isTerminal() -> bool` | whether the standard output is a terminal, for colors and progress bars; `false` when it goes to a file, to another program, to the application that embeds the VM, or with `--deterministic` |

The input is UTF-8: a byte that is not UTF-8 becomes `U+FFFD` (`�`). An embedded VM has no input unless the
application gives one (`Options::input`): `readLine()` is then `none` at once.

```
io::print("total: ");
io::println(42);        // total: 42
io::eprintln("warning: no file given, reading the input");
for (line in io::lines()) {
    io::println(line.toUpper());
}
const name = io::input("What is your name? ") ?? "nobody";
```

## `math`

| Function | Description |
|---|---|
| `abs(int) -> int`, `abs(real) -> real`, `abs<T : numeric>(T) -> T` | absolute value; `abs` of the smallest `int` is an integer overflow (E0501) |
| `min(int, int) -> int`, `min(real, real) -> real`, `min<T : ordered>(T, T) -> T` | the smaller value (also of strings and enums); `NAN` when one of the two is |
| `max(int, int) -> int`, `max(real, real) -> real`, `max<T : ordered>(T, T) -> T` | the larger value (also of strings and enums); `NAN` when one of the two is |
| `sqrt(real) -> real` | square root; of a negative number: E0505 |
| `floor(real) -> real` | the largest integer value not greater than the argument |
| `ceil(real) -> real` | the smallest integer value not less than the argument |
| `pow(int, int) -> int`, `pow(real, real) -> real`, `pow<T : numeric>(T, T) -> T` | power; of ints: a negative exponent is E0505, a result that does not fit is E0501 |
| `toReal(int) -> real` | the same number as a `real` (above 2^53 the nearest `real`) |
| `trunc(real) -> int` | towards zero (`-2.9` is `-2`); a `real` that is not a number or does not fit in `int`: E0505 |
| `round(real) -> int` | the nearest int, halves away from zero (`2.5` is `3`, `-2.5` is `-3`); errors as `trunc` |
| `clamp(x, low, high)` for `int` and `real`, `clamp<T : ordered>(T, T, T) -> T` | `x` kept between the bounds; bounds out of order: E0505 |
| `sin`, `cos`, `tan`, `atan(real) -> real` | trigonometry, in radians |
| `asin`, `acos(real) -> real` | the argument between -1 and 1, otherwise E0505 |
| `atan2(y : real, x : real) -> real` | the angle of the point (x, y), from -π to π |
| `hypot(real, real) -> real` | the length of the hypotenuse, `sqrt(x² + y²)` without overflow |
| `exp(real) -> real` | e to the power of the argument |
| `log`, `log2`, `log10(real) -> real` | natural, base 2 and base 10 logarithms; of a number that is not positive: E0505 |
| `log(x : real, base : real) -> real` | the logarithm in a base greater than 0 and not 1 (otherwise E0505); exact for the powers of 2 and of 10 in their base |
| `cbrt(real) -> real` | cube root, also of a negative number |
| `sinh`, `cosh`, `tanh`, `asinh(real) -> real`, `acosh(real) -> real`, `atanh(real) -> real` | hyperbolic functions; `acosh` from 1 up, `atanh` between -1 and 1 excluded, otherwise E0505 |
| `toDegrees`, `toRadians(real) -> real` | an angle from radians to degrees, and back |
| `isNaN(real) -> bool`, `isInfinite(real) -> bool`, `isFinite(real) -> bool` | whether a real is not a number, infinite, or neither of them |
| `sign(int) -> int`, `sign(real) -> real`, `sign<T : numeric>(T) -> T` | -1, 0 or 1; of a real that is not a number, itself |
| `floorDiv(a : int, b : int) -> int`, `floorMod(a : int, b : int) -> int` | the quotient rounded towards minus infinity, and its remainder, with the sign of `b` (`/` rounds towards zero, `%` has the sign of `a`): `floorMod(i - 1, n)` goes around a list; `b` 0: E0500 |
| `gcd`, `lcm(a : int, b : int) -> int` | the greatest common divisor and the least common multiple, never negative; a result that does not fit: E0501 |
| `roundTo(x : real, digits : int) -> real` | the nearest real with `digits` decimals, halves away from zero; negative digits round to tens, hundreds... Decided on the exact value of `x`: the real written `0.15` is 0.1499999..., so `roundTo(0.15, 1)` is `0.1` |
| `isClose(a : real, b : real, tolerance : real = 1e-9) -> bool` | whether the difference is at most `tolerance`, multiplied by the larger magnitude when that is above 1; an infinity is close only to itself; a negative tolerance: E0505 |
| `lerp(a : real, b : real, t : real) -> real` | from `a` (`t` 0) to `b` (`t` 1), also beyond them |
| `bitCount`, `leadingZeros`, `trailingZeros(int) -> int` | the ones, the zeros before the first one and after the last one, in the 64 bits of an int |

| Constant | Value |
|---|---|
| `PI`, `TAU`, `E` (`real`) | π, 2π, e |
| `INFINITY` (`real`) | positive infinity (`-math::INFINITY` is the negative one) |
| `NAN` (`real`) | not a number: different from every number, itself included (`isNaN`) |
| `MAX_REAL`, `EPSILON` (`real`) | the largest finite real (about 1.8e308); the distance between 1.0 and the next real (about 2.2e-16) |
| `MAX_INT`, `MIN_INT` (`int`) | 9223372036854775807, -9223372036854775808 |

```
math::abs(-3);          // 3
math::max(1.5, 7.5);    // 7.5
math::sqrt(9.0);        // 3.0
math::floor(-2.5);      // -3.0
math::pow(2, 10);       // 1024
math::trunc(-2.9);      // -2
math::toReal(3) / 2.0;  // 1.5
math::clamp(12, 0, 10); // 10
math::sin(math::PI / 2.0);          // 1.0
math::atan2(1.0, 1.0);              // 0.785398... (π/4)
math::hypot(3.0, 4.0);              // 5.0
math::log2(1024.0);                 // 10.0
math::isNaN(math::INFINITY - math::INFINITY);  // true
math::floorMod(-1, 5);              // 4 (-1 % 5 is -1)
math::gcd(12, 18);                  // 6
math::roundTo(3.14159, 2);          // 3.14
math::isClose(0.1 + 0.2, 0.3);      // true (== is false)
math::log(81.0, 3.0);               // 4.0
```

The functions of the C library (`sin`, `exp`, `log`...) can differ in the last digit between platforms; format the
results that must be the same everywhere (`$"{x:.6}"`).

### Random numbers: `math::Random`

A class of the library: a generator of random numbers with a seed, the same sequence for the same seed on
every platform (algorithm xoshiro256**, its state filled from the seed by splitmix64; integer arithmetic only, and the
reals are made exactly from the integers). Every generator is independent: a game keeps one per system (combat,
loot) to replay the same sequence from a saved seed.

| Member | Description |
|---|---|
| `math::Random(seed : int)` | a new generator; any int is a seed (e.g. `time::now()` for a different sequence every time) |
| `nextInt(low : int, high : int) -> int` | uniform between `low` and `high`, both included (without the bias of a remainder); `low > high`: E0505 |
| `nextReal() -> real` | uniform in [0, 1) |
| `nextBool() -> bool` | true or false, with the same probability |
| `chance(p : real) -> bool` | true with probability `p` (from 0 to 1, otherwise E0505) |
| `permutation(n : int) -> list<int>` | the numbers 0 to n-1 in a random order (n at most 2^24) |
| `choice<T>(items : list<T>) -> T` | one of the elements, each with the same probability; of an empty list: E0505 |
| `shuffle<T>(items : list<T>)` | puts the elements of the list itself in a random order |
| `sample<T>(items : list<T>, count : int) -> list<T>` | `count` elements of different places, in a random order; the list does not change; more than its length: E0505 |
| `nextGaussian(mean : real = 0.0, deviation : real = 1.0) -> real` | a number of the normal distribution; a negative deviation: E0505. It uses the logarithm of the C library: its last digit can differ between platforms |

```
const rng = math::Random(42);
rng.nextInt(1, 6);          // 1: a die, the same first roll for the seed 42 on every platform
rng.nextReal();             // a real in [0, 1)
if (rng.chance(0.25)) { }   // one time in four
const deck = ["a", "b", "c"];
rng.shuffle(deck);          // the cards in a random order
rng.choice(deck);           // one of them
rng.sample(deck, 2);        // two different ones
rng.nextGaussian(170.0, 7.5);   // most of them between 155 and 185
```

## `strings`

The functions whose first parameter is a string are also its methods (`text.trim()`, see "Methods of the basic types"
above); `parseInt`, `parseReal`, `parseIntOrNone` and `parseRealOrNone` are the methods `toInt()`, `toReal()`,
`toIntOrNone()` and `toRealOrNone()`. A function with a default value takes that parameter too when it is used as a value:
`texts.map((t) => t.toInt())`, not `texts.map(strings::parseInt)`.

| Function | Description |
|---|---|
| `length(string) -> int` | number of characters |
| `isEmpty(string) -> bool`, `isBlank(string) -> bool` | whether there are no characters; no characters but Unicode spaces |
| `substring(text : string, start : int, count : int? = none) -> string` | `count` characters from the character `start` (0 is the first), without a count up to the end; a range outside of the string: E0505 |
| `toString(value) -> string` | the text of a `none`, `bool`, `int`, `real` or `string` value (a string is itself), a union of them or a `T : printable`, as `io::print` writes it |
| `toBytes(text : string) -> bytes` | the bytes of the text in UTF-8 (back with `toText()` of [`bytes`](#bytes)) |
| `parseInt(text : string, base : int = 10) -> int` | the integer written in the text: an optional sign and digits, nothing else (no spaces, no `0x`); otherwise, or out of the range of `int`: E0505. The base goes from 2 to 36, the letters in lower or upper case |
| `parseIntOrNone(text : string, base : int = 10) -> int?`, `parseRealOrNone(text : string) -> real?` | the same as `parseInt` and `parseReal`, but `none` for a text that is not a number or is out of range |
| `toBase(n : int, base : int) -> string` | the digits of an int in a base from 2 to 36, in lower case, with `-` before a negative one: the opposite of `parseInt(text, base)` (`$"{n:x}"`, `$"{n:b}"` and `$"{n:o}"` also pad) |
| `parseReal(string) -> real` | the number written in the text like a literal, with optional sign and exponent (`-1.5`, `2`, `3e-2`); no spaces, `inf` or `nan`; otherwise, or out of the range of `real`: E0505 (independent of the locale) |
| `split(text : string, separator : string, limit : int? = none) -> list<string>` | the parts between the separators (`"a,,b"` gives `"a"`, `""`, `"b"`); with a limit at most so many parts, the last one with the rest of the text; an empty separator, a limit below 1: E0505 |
| `lines(string) -> list<string>` | the lines without their ends, `\n` or `\r\n`; an end of line at the end of the text starts no other line, as in `fs::readLines` |
| `join(parts : list<string>, separator : string) -> string`, `join<T : printable>(list<T>, string) -> string` | the parts with the separator between them; the values of a `T` by their text, as `io::print` writes them |
| `characters(string) -> list<string>` | the characters (code points), to iterate on them: `for (c in strings::characters(t))` |
| `find(text, needle, from : int = 0) -> int` | the index of the first `needle` (from the character `from`), -1 when there is none |
| `findLast(text, needle) -> int` | the index of the last `needle`, -1 when there is none |
| `count(text, needle) -> int` | how many times `needle` is there, without overlaps (`"aaaa"` has two `"aa"`); an empty one: E0505 |
| `contains`, `startsWith`, `endsWith(text, part) -> bool` | whether the text contains, starts or ends with the part |
| `replace(text, old, new, count : int? = none) -> string` | every `old` replaced by `new`, or the first `count` ones; an empty `old`, a negative count: E0505 |
| `removePrefix(text, prefix)`, `removeSuffix(text, suffix) -> string` | without that start or end, when it has it |
| `trim`, `trimStart`, `trimEnd(string) -> string` | without the Unicode spaces (also the ideographic space U+3000) at both ends, at the start, at the end |
| `toUpper(text, language : string? = none)`, `toLower(...) -> string` | the Unicode case of the letters (`ß` becomes `SS`); with a language, a BCP 47 tag, with its rules (`"tr"`: `i` becomes `İ`); a tag that is not valid: E0505 |
| `capitalize(text, language : string? = none) -> string` | the first character in upper case, the others as they are |
| `padStart`, `padEnd(text, width : int, fill : string = " ") -> string` | filled at the start or at the end up to `width` characters; a longer text stays as it is; an empty `fill`: E0505 |
| `truncate(text, length : int, ellipsis : string = "…") -> string` | a text longer than `length` characters cut to that length, the ellipsis included (left out when it does not fit); a user-perceived character is never cut in two; a negative length: E0505 |
| `reversed(string) -> string` | the user-perceived characters from the last to the first |
| `isLetter`, `isDigit`, `isWhitespace`, `isUpper`, `isLower`, `isAscii(string) -> bool` | whether the text is not empty and all its characters are letters, decimal digits, spaces, upper case, lower case (by Unicode), ASCII |
| `equalsIgnoreCase(text, other) -> bool` | whether the texts are equal but for the case of the letters, by the case folding of Unicode (`straße` and `STRASSE`) |
| `compare(a, b, language : string? = none) -> int` | -1, 0 or 1, in the order of the code points; with a language, in the order of its dictionaries (`"fr"`: `é` before `f`) |
| `repeat(text : string, count : int) -> string` | the text `count` times; a negative count, or a result above 256 MB: E0505 |
| `format(template : string, values : list<string>) -> string`, `format<T : printable>(string, list<T>) -> string` | the template with `{0}`, `{1}`... (or `{}`, the next one) replaced by the values, formatted by the type of each value (`format("{0:.2}", [3.14159])` is `3.14`) |
| `format(template : string, values : map<string, string>) -> string`, `format<T : printable>(string, map<string, T>) -> string` | the template with `{name}` replaced by the value of the key `name` |

```
strings::length("テスト");             // 3
strings::substring("テスト文字列", 1, 3); // "スト文"
strings::toString(4.5);              // "4.5"
strings::parseInt("-42") + 1;        // -41
strings::parseInt("ff", 16);         // 255
strings::parseIntOrNone("ten");      // none
strings::toBase(255, 16);            // "ff"
strings::parseReal("2.5e1");         // 25.0
strings::split("a,b,,c", ",");        // ["a", "b", "", "c"]
strings::join(["a", "b"], ", ");      // "a, b"
strings::characters("日本");           // ["日", "本"]
strings::find("日本語の本", "本");       // 1
strings::find("日本語の本", "本", 2);    // 4
strings::find("日本語の本", "本", from: 2);   // 4
strings::contains("hello", "ell");    // true
strings::startsWith("hello", "he");   // true
strings::endsWith("hello", "lo");     // true
strings::replace("banana", "a", "-"); // "b-n-n-"
strings::trim("\t hi　");           // "hi"
strings::trimStart("  hi  ");         // "hi  "
strings::trimEnd("  hi  ");           // "  hi"
strings::toUpper("straße");           // "STRASSE"
strings::toUpper("istanbul", "tr");   // "İSTANBUL"
strings::toLower("ISTANBUL");         // "istanbul"
strings::compare("b", "a");           // 1
strings::compare("é", "f", "fr");     // -1 (by code point: 1)
strings::repeat("ab", 3);             // "ababab"
strings::split("key=a=b", "=", 2);    // ["key", "a=b"]
strings::lines("one\ntwo\n");         // ["one", "two"]
strings::padStart("7", 3, "0");       // "007"
strings::removeSuffix("a.iki", ".iki"); // "a"
strings::truncate("a long text", 7);  // "a long…"
strings::capitalize("hello");         // "Hello"
```

**Formatting.** In the code, the interpolated strings format the values with their types checked by the compiler:
`$"{name} has {hp:>3} HP"` ([grammar.md](grammar.md)). `strings::format` is for the templates that come from data, a
translation file for example: the values are strings (format the numbers with an interpolated string first), the
placeholders take the same format specifications (`{0:>8}`, `{name:.10}`), `{{` and `}}` are braces. A placeholder
without a value, or a template that is not valid, is E0505.

```
strings::format("{0} has {1} HP", ["Hana", "12"]);           // "Hana has 12 HP"
strings::format("{} and {}", ["a", "b"]);                     // "a and b"
const texts = {"ja": "{name}は{n}個のりんごを見つけた", "en": "{name} found {n} apples"};
strings::format(texts["en"], {"name": "Hana", "n": $"{3}"}); // "Hana found 3 apples"
strings::format("[{0:^7}]", ["ok"]);                          // "[  ok   ]"
```

`string + x` already concatenates the text of a `none`, `bool`, `int` or `real` value.

## `bytes`

The values of type `bytes`: immutable binary data, written `b"GIF89a\x00"` ([grammar.md](grammar.md)). The
functions whose first parameter is `bytes` are also their methods (`data.slice(0, 4)`); `b[i]` (a byte, an `int` from 0
to 255), `for (x in b)`, `+`, `==` and `<` are the operators of the language. The positions count bytes, from 0; a
position outside of the bytes is E0509, like the positions of the lists.

| Function | Description |
|---|---|
| `length(data : bytes) -> int` | the number of bytes |
| `slice(data : bytes, start : int)`, `slice(data : bytes, start : int, end : int) -> bytes` | the bytes from `start` to `end` (excluded; the end of the bytes when it is left out), the start not after the end (E0509) |
| `find(data : bytes, needle : bytes, from : int = 0) -> int` | the position of the first `needle` from the position `from`, -1 when there is none |
| `isEmpty(data : bytes) -> bool` | whether there are no bytes |
| `findLast(data : bytes, needle : bytes) -> int` | the position of the last `needle`, -1 when there is none |
| `split(data : bytes, separator : bytes, limit : int? = none) -> list<bytes>` | the parts between the separators, at most `limit`, as `strings::split`; an empty separator, a limit below 1: E0505 |
| `replace(data : bytes, old : bytes, new : bytes, count : int? = none) -> bytes` | every `old` replaced by `new`, or the first `count` ones, as `strings::replace`; an empty `old`, a negative count: E0505 |
| `readInt(data : bytes, position : int, size : int, signed : bool = true, bigEndian : bool = false) -> int` | the int written in the `size` bytes (1, 2, 4 or 8, otherwise E0505) from the position, the least significant byte first, or the most significant one with `bigEndian: true` (the order of the network); bytes that are not there: E0509; without a sign, a value above `math::MAX_INT`: E0501 |
| `readReal(data : bytes, position : int, size : int = 8, bigEndian : bool = false) -> real` | the same for a real of 8 or 4 bytes (IEEE 754) |
| `fromInt(value : int, size : int, bigEndian : bool = false) -> bytes` | the opposite of `readInt`: the bytes of a number with or without a sign (-128 to 255 in a byte); one that does not fit: E0505 |
| `fromReal(value : real, size : int = 8, bigEndian : bool = false) -> bytes` | the opposite of `readReal`; in 4 bytes the nearest value, a finite one that is too large: E0505 |
| `random(count : int) -> bytes` | random bytes from the system, which nobody can guess: tokens, keys (but with `--deterministic`, from its seed) |
| `contains`, `startsWith`, `endsWith(data : bytes, part : bytes) -> bool` | whether the part is in the bytes, at their start, at their end |
| `repeat(data : bytes, count : int) -> bytes` | the bytes `count` times (a negative count: E0505) |
| `toText(data : bytes) -> string \| error` | the text of the bytes in UTF-8, or an `error` with the code E0517 when they are not UTF-8 (its message gives the first invalid byte and its position) |
| `toTextLossy(data : bytes) -> string` | the text of the bytes, every invalid part of UTF-8 replaced by U+FFFD (`�`, one per maximal invalid part, as the Unicode standard recommends) |
| `toList(data : bytes) -> list<int>` | the bytes as ints |
| `fromList(values : list<int>) -> bytes` | the bytes of the ints; an int outside of 0 to 255: E0505 |
| `join(parts : list<bytes>)`, `join(parts : list<bytes>, separator : bytes) -> bytes` | the parts one after the other, with the separator between them |

```
import bytes;

const data = "日本".toBytes();         // b"\xe6\x97\xa5\xe6\x9c\xac"
data.length();                       // 6
data.slice(0, 3).toText();           // "日"
data.slice(0, 2).toText();           // an error, E0517
data.slice(0, 2).toTextLossy();      // "�"
data.find(b"\xe6", from: 1);         // 3
bytes::fromList([71, 73, 70]);       // b"GIF"
bytes::join([b"a", b"b"], b", ");    // b"a, b"
bytes::fromInt(258, 2);              // b"\x02\x01"
b"\x01\x02".readInt(0, 2, bigEndian: true);      // 258
encoding::hexEncode(bytes::random(16));          // a token of 32 digits
```

The encodings of binary data as text (base64, base32, hexadecimal) are in [`encoding`](#encoding), the hashes in [`hash`](#hash),
the binary files in [`fs`](#fs) (`fs::readBytes`, `fs::writeBytes`).

## `utf8`

Unicode text beyond the code points of `strings`: graphemes, normalization, the Japanese scripts. Made with ICU.

| Function | Description |
|---|---|
| `byteLength(string) -> int` | the number of bytes of the text in UTF-8 |
| `codePoints(string) -> list<int>` | the code points |
| `fromCodePoint(int) -> string`, `fromCodePoints(list<int>) -> string` | the text of code points; a value that is not a code point (negative, a surrogate 0xD800-0xDFFF, above 0x10FFFF): E0505 |
| `graphemes(string) -> list<string>` | the user-perceived characters (extended grapheme clusters) |
| `graphemeCount(string) -> int` | their number |
| `nfc`, `nfd`, `nfkc`, `nfkd(string) -> string` | the normalization forms: composed, decomposed, and their compatibility forms (`ｶ` becomes `カ`, `①` becomes `1`) |
| `isHiragana`, `isKatakana`, `isKanji(string) -> bool` | whether the text is not empty and every character is of the script (the prolonged sound mark `ー` counts as hiragana and katakana, the iteration mark `々` as kanji) |
| `toKatakana`, `toHiragana(string) -> string` | the kana of a script turned into the other (`ゔ` ↔ `ヴ`); the other characters are kept |
| `displayWidth(string) -> int` | the columns of the text in a terminal: 2 for the wide characters (kanji, kana, full-width forms, emoji), 0 for marks and controls (also a tab and a new line), 1 for the others; a user-perceived character counts once. The terminals do not agree on every emoji |
| `removeMarks(string) -> string` | the text without the accents of its letters, composed (NFC): for a search that ignores them. `が` and the vowels of the Indic scripts and of Thai stay, as the letters without a decomposition (`ø`, `ł`) |
| `words(text : string, language : string = "en") -> list<string>` | the words, without spaces and punctuation, by the rules of Unicode and of the language (a dictionary for Japanese, Chinese and Thai, which have no spaces); a tag that is not valid: E0505 |
| `sentences(text : string, language : string = "en") -> list<string>` | the sentences, without the spaces around them |
| `toFullWidth`, `toHalfWidth(string) -> string` | ASCII to full-width forms and half-width katakana to full-width (`A` → `Ａ`, space → U+3000), and back (`アイウ` → `ｱｲｳ`) |

```
utf8::byteLength("日本b");              // 7
utf8::codePoints("日本");               // [26085, 26412]
utf8::fromCodePoint(12354);            // "あ"
utf8::fromCodePoints([26085, 26412]);  // "日本"
const ga = utf8::fromCodePoints([12363, 12441]);  // か + the combining voiced mark
strings::length(ga);                   // 2
utf8::graphemeCount(ga);               // 1
utf8::graphemes("👍🏽x");                 // ["👍🏽", "x"]
utf8::nfc(ga) == "が";                  // true
utf8::nfd("が");                        // 2 code points
utf8::nfkc("ｶﾞ");                       // "ガ"
utf8::nfkd("①");                       // "1"
utf8::isHiragana("ひらがなー");          // true
utf8::isKatakana("カタかな");            // false
utf8::isKanji("日本々");                 // true
utf8::toKatakana("ひらがな");            // "ヒラガナ"
utf8::toHiragana("カタカナ");            // "かたかな"
utf8::toFullWidth("ABC 123");          // "ＡＢＣ　１２３"
utf8::toHalfWidth("ＡＢＣ アイウ");       // "ABC ｱｲｳ"
utf8::displayWidth("日本 ok");           // 7
utf8::removeMarks("perché");           // "perche"
utf8::words("私は学生です。", "ja");      // ["私", "は", "学生", "です"]
utf8::sentences("Hi. How are you?");   // ["Hi.", "How are you?"]
```

## `regex`

Regular expressions, with the engine of ICU. An expression is made once and used on any number of texts:

```
import io;
import regex;

const date = regex::Regex(r"(?<year>\d{4})-(\d\d)");
const text = "from 2026-04 to 2027-03";
date.contains(text);                                  // true: somewhere in the text
date.matches(text);                                   // false: the whole text is not a date
const first = date.find(text);                        // a Match, or none
if (first is regex::Match) {
    io::println($"{first.text} {first.start} {first.group("year")} {first.group(2)}");    // 2026-04 5 2026 04
}
date.findAll(text);                                   // [2026-04, 2027-03]
date.replace(text, "$2/${year}");                     // "from 04/2026 to 03/2027"
date.replace(text, (m) => m.text.replace("-", "."));  // "from 2026.04 to 2027.03"
regex::Regex(r"\s*,\s*").split("a , b,c");            // ["a", "b", "c"]
regex::Regex(r"\s*,\s*").split("a , b,c", limit: 2);  // ["a", "b,c"]
```

| `regex::Regex` | Description |
|---|---|
| `Regex(pattern : string, ignoreCase : bool = false, multiline : bool = false, dotAll : bool = false)` | the expression of a pattern. `ignoreCase`: upper and lower case are the same (Unicode: `ß` is `SS`); `multiline`: `^` and `$` are also the start and the end of each line; `dotAll`: `.` is also a line break |
| `Regex::parse(pattern, ignoreCase, multiline, dotAll) -> Regex \| error` | the same, for a pattern that comes from outside the program: the `error` E0531 when it is wrong |
| `pattern : string`, `groupCount : int` | the pattern as it was written, the number of its groups in parentheses |
| `contains(text : string) -> bool` | whether a part of the text matches |
| `matches(text : string) -> bool` | whether the whole text matches |
| `find(text : string, from : int = 0) -> Match?` | the first match that starts at the character `from` or after it (E0505 when `from` is outside of the text); `^` and the look-behinds still see the whole text |
| `findAll(text : string) -> list<Match>` | every match, from the first; they do not overlap |
| `replace(text : string, with : string \| (Match) -> string, count : int? = none) -> string` | every match replaced by a text (below) or by what the function gives for it; only the first `count` ones, as `strings::replace` |
| `split(text : string, limit : int? = none) -> list<string>` | the parts between the matches, also empty ones; an empty match separates two characters; at most `limit` parts, the last with the rest of the text, as `strings::split` |
| `toString() -> string` | its `pattern`; an expression is `printable` |

| `regex::Match` | Description |
|---|---|
| `text : string` | the part of the text that matches |
| `start : int`, `end : int` | the index of its first character, and of the character after its last one: `text.substring(m.start, m.end - m.start)` is `m.text` |
| `group(group : int \| string) -> string?` | a group of the pattern by its number (from 1; 0 is the whole match) or by its name; `none` when the group took no part in the match; E0505 when the pattern has no such group |
| `groups() -> list<string?>` | all the groups, from the group 1 |
| `toString() -> string` | its `text`; a match is `printable` |

| Function | Description |
|---|---|
| `regex::escape(text : string) -> string` | the pattern that matches exactly this text, to put it in a longer pattern: `regex::escape("a.b")` is `a\.b` |

**Wrong patterns.** A pattern written in the program is checked by the compiler, which points to the mistake (E0352); a
pattern computed at run time stops the program with E0505. `parse` is for the patterns of the users.

**The text that replaces a match.** `$1` is the group 1 (`${1}` before a digit), `${name}` a group by its name, `$0` the whole
match, `$$` a `$`; a group that took no part is empty. A group that does not exist, or a `$` before anything else, is E0505.
A text that comes from outside is safer in a function, which gives it as it is: `r.replace(text, (_m) => name)`.

**Syntax.** The one of ICU, close to Perl and Java
([its reference](https://unicode-org.github.io/icu/userguide/strings/regexp.html)):

| Pattern | Matches |
|---|---|
| `.` | any character but the line breaks |
| `[abc]`, `[^abc]`, `[a-z&&[^aeiou]]` | one of the characters, any other one, an intersection |
| `\d`, `\w`, `\s`, `\D`, `\W`, `\S` | a digit, a character of a word, a space, and the opposites; of every language (`\d` matches `٣`: write `[0-9]` for the ASCII digits) |
| `\p{L}`, `\p{Lu}`, `\p{Hiragana}`, `\P{L}` | a Unicode property: a letter, an upper case letter, a script; the opposite |
| `^`, `$`, `\b` | the start, the end (also before a last line break), the boundary of a word |
| `a*`, `a+`, `a?`, `a{2}`, `a{2,}`, `a{2,5}` | repetitions, as long as possible; with `?` after them as short as possible, with `+` without going back |
| `a\|b` | one or the other |
| `(...)`, `(?<name>...)`, `(?:...)` | a group, a group with a name (letters a-z and A-Z and digits), a group that is not kept |
| `\1`, `\k<name>` | the same text as a group |
| `(?=...)`, `(?!...)`, `(?<=...)`, `(?<!...)` | what follows or comes before (or does not), without taking it; the length of what comes before must have a limit |
| `(?i)`, `(?m)`, `(?s)`, `(?x)` | the options inside the pattern; `x` leaves out its spaces and the comments after `#` |
| `\\.`, `\Q...\E` | a character, a text as it is; an unknown escape sequence is an error |

The expressions work on code points: `が` written with a combining mark is two characters (`utf8::nfc` first).

**Limits.** The engine tries the ways to match one after the other, and some patterns have a great many on some texts:
`(a+)+b` on forty `a` does not end in a reasonable time. A search counts as steps of the program, so the step limit and
`Vm::interrupt()` ([embedding.md](embedding.md)) stop it; an application that takes patterns from its users should set them. A
search that needs too much memory is the runtime error E0532.

## `uuid`

UUIDs ([RFC 9562](https://www.rfc-editor.org/rfc/rfc9562)): identifiers of 16 bytes that a program makes without
asking anyone, and that are different from all the others. Which one:

- `v4()`, random: when in doubt;
- `v7()`, the time and then random numbers: the keys of a database or the names of files, sorted by when they were made;
- `v5(space, name)`, from a name: the same one every time, on every computer.

```
const id = uuid::v7();
io::println(id);                                                   // 01a2adee-3800-7a3c-…
io::println(uuid::v5(uuid::Namespace::Dns, "www.example.com"));    // 2ed6657d-e927-568b-95e1-2665a8aea6a2
const read = uuid::Uuid::parse("F81D4FAE-7DEC-11D0-A765-00A0C91E6BF6");
io::println(if (read is error) read.message else $"{read}");       // f81d4fae-7dec-11d0-a765-00a0c91e6bf6
```

| Function | Description |
|---|---|
| `v4(random : math::Random? = none) -> Uuid` | 122 random bits |
| `v7(random : math::Random? = none) -> Uuid` | the milliseconds since 1970, then random bits; each one is greater than the one before, also in the same millisecond |
| `v5(space : Uuid \| Namespace, name : string \| bytes) -> Uuid` | from a name (a string counts by its bytes in UTF-8), with SHA-1 |
| `v3(space : Uuid \| Namespace, name : string \| bytes) -> Uuid` | as `v5`, with MD5: only for the systems that ask for it |
| `v1() -> Uuid`, `v6() -> Uuid` | the time in steps of 100 ns and a node: only for the systems that ask for them; the ones of `v6` are sorted by time |

| `uuid::Uuid` | Description |
|---|---|
| `Uuid::parse(text : string) -> Uuid \| error` | from its text, in upper or lower case; also without hyphens (32 digits), as `{…}` or as `urn:uuid:…` |
| `Uuid::fromBytes(data : bytes) -> Uuid \| error` | from its 16 bytes |
| `Uuid::nil() -> Uuid`, `Uuid::max() -> Uuid` | every bit 0, every bit 1: before and after all the others |
| `version : int?` | how it was made, `4` for `v4()`; `none` when its variant is not `Rfc` |
| `variant : uuid::Variant` | who defines its bits: `Rfc` for the ones above, `Ncs` and `Microsoft` for old systems, `Future` |
| `timestamp : int?` | when it was made, in milliseconds since 1970 (`time::DateTime::fromTimestamp`), for the versions 1, 6 and 7 |
| `toString() -> string`, `toBytes() -> bytes` | its text, with hyphens and in lower case; its 16 bytes |

A `Uuid` never changes; it is printed, compared (`==`, `<`, by its bytes), sorted, and is a key of maps. The namespaces of
the RFC are `uuid::Namespace::Dns`, `Url`, `Oid` and `X500`; any other UUID is a namespace too. A text or bytes that are not
a UUID give the `error` E0530.

The random numbers come from the system and nobody can guess them (but with `--deterministic`, from its seed). With `random`, a `math::Random`, they come from its seed:
`v4` gives the same UUIDs at every run, for a test, and they can be guessed; `v7` still has the time. The versions 1, 6 and 7
tell when they were made to whoever reads them. The node of `v1` and `v6` is a random number, the same for the whole run:
never the address of the network card.

## `time`

| Function | Description |
|---|---|
| `clock() -> real` | seconds since an arbitrary point, from a monotonic clock: for measuring durations |
| `now() -> int` | milliseconds since 1970-01-01 00:00 UTC |
| `measure<T>(work : () -> T) -> real` | Calls the function once and gives the seconds it took (the clock of `clock`); its result is dropped, its runtime errors go on |
| `sleep(duration : time::Duration)` | Waits; 0 or a negative duration does not wait. What the program wrote is seen before the wait |

```
const start = time::clock();
work();
io::println(time::clock() - start);   // the seconds taken by work()
io::println(time::measure(work));     // the same
io::println(time::measure(() => fibonacci(25)));
```

While it waits the whole program is stopped: an application with windows uses `ui::after` instead, or its windows do not
answer. `Vm::interrupt()` ends a wait, and so does the step limit ([embedding.md](embedding.md)): a wait counts as a step
every hundredth of a second.

With `--deterministic` ([tools.md](tools.md), "Deterministic runs") the time starts from a fixed instant and moves with
the steps of the program, and the zone `"local"` is UTC: the same output at every run. `sleep` does not wait there: it only moves the time.

### Dates, times and durations

Three classes of values: they never change (their methods give new ones), they are printed, compared (`==`, `<`),
sorted, and are keys of maps.

- `time::Date`, a day of the calendar, without a time nor a time zone: a birthday, a deadline;
- `time::DateTime`, an instant, to the millisecond, seen in a time zone;
- `time::Duration`, an exact time, in milliseconds, also negative.

```
const meeting = time::DateTime(2026, 3, 28, 14, 30, zone: "Europe/Rome");
io::println(meeting);                                 // 2026-03-28T14:30:00+01:00
io::println(meeting.inZone("Asia/Tokyo"));            // 2026-03-28T22:30:00+09:00
io::println(meeting.plusDays(1));                     // 2026-03-29T14:30:00+02:00: the same time, 23 hours later
io::println(meeting + time::Duration::hours(24));     // 2026-03-29T15:30:00+02:00: 24 hours later
io::println(meeting.plusDays(1) - meeting);           // 23h
io::println(time::Date(2026, 1, 31).plusMonths(1));   // 2026-02-28
io::println(meeting.format("d MMMM yyyy", "it"));     // 28 marzo 2026
```

The calendar is the Gregorian one, also for the days before its introduction, for the years 1 to 9999. A day, a time or a
zone that does not exist, and a result out of the calendar, are the runtime error E0505; the functions `parse` give the
`error` E0529 instead, because a text usually comes from outside the program.

**Time zones.** A parameter `zone` takes a name of the IANA database (`"Europe/Rome"`, with its upper and lower case),
`"UTC"`, a fixed distance from UTC (`"+02:00"`) or `"local"`, the zone of the computer, which is the default. ICU has the
rules of the zones: their changes are known up to the version of ICU that Ikizama is built with. A program that must give
the same result on every computer writes the zone. A time that the clocks skip when they are put forward is moved forward by
as much (02:30 is 03:30); one that comes twice when they are put back is the first.

| Function | Description |
|---|---|
| `localZone() -> string` | the name of the zone of the computer (`"Europe/Rome"`); `"UTC"` when the system does not tell it |
| `zones() -> list<string>` | the names of the zones of the world, sorted, and `"UTC"` |

| `time::Date` | Description |
|---|---|
| `Date(year : int, month : int, day : int)` | a day |
| `Date::today(zone = "local") -> Date` | the day it is now in a zone |
| `Date::parse(text, pattern : string? = none, language = "en") -> Date \| error` | from `2026-11-27`, or as a pattern says |
| `year`, `month`, `day` | its parts (`int`), the months and the days from 1 |
| `weekday` (`time::Weekday`), `dayOfYear`, `daysInMonth` (`int`), `isLeapYear` (`bool`) | what the calendar says of it |
| `plusDays(int)`, `plusMonths(int)`, `plusYears(int) -> Date` | later, or before with a negative number; on the last day of a shorter month |
| `weekOfYear`, `weekYear` (`int`) | Its week, 1–53, and the year of the week, as ISO 8601: the week starts on Monday and is of the year that has its Thursday (2027-01-01 is in the week 53 of 2026) |
| `plusWeeks(int) -> Date` | The same day of another week |
| `daysUntil(Date) -> int` | the days to another one, negative when it is before |
| `monthsUntil(Date)`, `yearsUntil(Date) -> int` | The whole months and years to another one, negative when it is before: `birthday.yearsUntil(today)` is the age. A month is whole at the same day: from January 31 to February 28 there are 0 |
| `atTime(hour = 0, minute = 0, second = 0, zone = "local") -> DateTime` | a time of this day |
| `format(pattern : string \| time::Style, language = "en") -> string` | its text, see below |

| `time::DateTime` | Description |
|---|---|
| `DateTime(year, month, day, hour = 0, minute = 0, second = 0, millisecond = 0, zone = "local")` | the instant when the clocks of the zone show this time |
| `DateTime::now(zone = "local") -> DateTime` | this instant |
| `DateTime::fromTimestamp(milliseconds : int, zone = "local") -> DateTime` | from the milliseconds since 1970-01-01 00:00 UTC (`time::now()`) |
| `DateTime::parse(text, pattern : string? = none, zone = "local", language = "en") -> DateTime \| error` | from ISO 8601 (`2026-11-27T14:30:00+01:00`; a space for the `T`, without seconds, without a zone), or as a pattern says; `zone` is the one of a text that does not tell it |
| `year`, `month`, `day`, `weekday`, `dayOfYear` | as for `Date`, in its zone |
| `hour`, `minute`, `second`, `millisecond`, `timestamp` | its time (`int`), the milliseconds since 1970 |
| `date` (`Date`), `zone` (`string`), `offset` (`Duration`), `isDaylightTime` (`bool`) | its day, its zone, how much the zone is ahead of UTC |
| `t + duration`, `t - duration`, `end - start` | an instant later, before; the `Duration` between two |
| `plusDays(int)`, `plusWeeks(int)`, `plusMonths(int)`, `plusYears(int) -> DateTime` | the same time on another day |
| `inZone(string) -> DateTime` | the same instant in another zone |
| `format(pattern : string \| time::Style, language = "en") -> string` | its text, see below |

Two `DateTime` are equal, and sorted, by their instant, whatever their zones. The zone of a text with a distance from UTC
(`+01:00`) is that distance, not a place: `inZone()` gives it one.

| `time::Duration` | Description |
|---|---|
| `Duration::days(int)`, `hours(int)`, `minutes(int)`, `seconds(int \| real)`, `milliseconds(int) -> Duration` | a duration; a day is 24 hours |
| `Duration::parse(text) -> Duration \| error` | from its text: `2h 5m`, `90s`, `-1d 30s` |
| `totalDays`, `totalHours`, `totalMinutes`, `totalSeconds` (`real`), `totalMilliseconds` (`int`) | the whole duration in one unit |
| `daysPart`, `hoursPart`, `minutesPart`, `secondsPart`, `millisecondsPart` (`int`) | The parts of its text: 1 and 5 for the hours and the minutes of `1h 5m`; all negative (or 0) for a negative duration |
| `a + b`, `a - b`, `-a`, `a * 3`, `3 * a`, `a / 2`, `abs()` | arithmetic; a result too large is E0501 |

The text of a duration is `1d 2h 5m 30s 250ms`, without the parts that are 0 (`0s` for nothing).

**Patterns.** `format` and `parse` take the patterns of [ICU](https://unicode-org.github.io/icu/userguide/format_parse/datetime/):
`yyyy` the year, `MM` the month (`MMM` and `MMMM` its name), `dd` the day, `EEE` and `EEEE` the day of the week, `HH` the
hour (`h` with `a`, AM and PM), `mm` the minutes, `ss` the seconds, `SSS` the milliseconds, `xxx` the distance from UTC,
`VV` the zone; a single letter (`d`, `M`, `H`) is without the zero in front, a text goes between `'`. Mind the case: `MM` is the month
and `mm` the minutes, `YYYY` is the year of the week, not the year. The names are the ones of `language` (BCP 47: `"it"`,
`"ja-JP"`).

`format` also takes a style, `time::Style::Short`, `Medium`, `Long` or `Full`: the form that the people of that language
write (`11/27/26` to `Friday, November 27, 2026`; a `DateTime` adds the hours and the minutes). These texts are for people:
they can change with the version of ICU, so a program does not read them back.

## `fs`

Files and folders. Every function checks its permissions first (`--allow-read` of the paths it reads,
`--allow-write` of the paths it writes, creates or removes, [tools.md](tools.md)); without them it returns the `error`
E0518 and touches nothing. A relative path is relative to the current folder of the program. The failures of the system
are `error` values: **E0521** when the file or a folder of its path does not exist, **E0522** for the other ones (the
system denies the access, a folder where a file is expected, a folder that is not empty, a full disk; the message gives
the reason); a text that is not UTF-8 is **E0517**. Text is read and written in UTF-8 as it is: the lines read end with
`\n` or `\r\n`, the text written keeps its ends of line.

| Function | Permission | Description |
|---|---|---|
| `readFile(path : string) -> string \| error` | read | the text of the file (E0517 when it is not UTF-8) |
| `readBytes(path : string) -> bytes \| error` | read | the bytes of the file |
| `readLines(path : string) -> list<string> \| error` | read | the lines of the file, without their ends (a last line without an end too) |
| `writeFile(path : string, text : string) -> none \| error` | write | writes the text in the file, created or emptied first |
| `writeBytes(path : string, data : bytes) -> none \| error` | write | writes the bytes in the file, created or emptied first |
| `appendFile(path : string, text : string) -> none \| error` | write | adds the text at the end of the file, created when missing |
| `writeLines(path : string, lines : list<string>) -> none \| error` | write | writes each line and `\n`, in the file created or emptied first |
| `appendBytes(path : string, data : bytes) -> none \| error` | write | adds the bytes at the end of the file, created when missing |
| `openRead(path : string) -> fs::File \| error` | read | the file open for reading |
| `openWrite(path : string) -> fs::File \| error` | write | the file open for writing, created or emptied |
| `openAppend(path : string) -> fs::File \| error` | write | the file open for writing at its end, created when missing |
| `exists(path : string) -> bool` | read | whether a file or a folder is there (without the permission: the runtime error E0518) |
| `isFile`, `isDirectory(path : string) -> bool` | read | whether it is a file, a folder |
| `size(path : string) -> int \| error` | read | the size of the file in bytes |
| `list(path : string) -> list<string> \| error` | read | the names of the files and folders in the folder, sorted |
| `walk(path : string) -> list<string> \| error` | read | the paths (`path/...`) of the files and folders inside the folder, at every level, sorted: a folder, then what is in it |
| `glob(pattern : string) -> list<string> \| error` | read (the folder before the first wildcard) | the paths that match the pattern (below), in the order of `walk`; an empty list when there is none, or no such folder |
| `modifiedAt(path : string) -> int \| error` | read | when the file or the folder was changed, in milliseconds since 1970 (`time::DateTime::fromTimestamp()` makes a date) |
| `createDirectory(path : string) -> none \| error` | write | creates the folder and the ones of its path that are missing; nothing when it exists |
| `remove(path : string) -> none \| error` | write | removes a file or an empty folder (E0521 when there is none) |
| `removeAll(path : string) -> int \| error` | write | removes a file or a folder with everything in it; the number of files and folders removed (0 when there was nothing) |
| `rename(from : string, to : string) -> none \| error` | write (both) | moves a file or a folder, replacing a file at `to` |
| `move(from : string, to : string) -> none \| error` | write (both) | as `rename`, also to another disk: there it copies everything, then removes the original |
| `copy(from : string, to : string) -> none \| error` | read `from`, write `to` | copies a file, replacing a file at `to` |
| `copyAll(from : string, to : string) -> int \| error` | read `from`, write `to` | copies a file, or a folder with everything in it, into `to`: what is there stays, but the files with the same names, which are replaced; the number of files and folders copied. An error in the middle leaves what was already copied |
| `createTempFile(prefix : string = "", suffix : string = "") -> string \| error` | write (the temporary folder) | makes an empty file with a new name in the temporary folder of the system, that only the user can read; its path. The program removes it |
| `createTempDirectory(prefix : string = "") -> string \| error` | write (the temporary folder) | the same for a folder |

**Patterns** of `glob` and of [`path::matches`](#path): `*` is any characters of a name, `?` one character, `[abc]` and
`[a-z]` one of a set, `[!abc]` one out of it (`[*]` is the character `*`); `**` alone between two `/` is any number of folders,
also none, and at the end everything inside. `src/**/*.iki` are the `.iki` files in `src` at every level. The names that
start with a dot match like the others, the case of the letters counts on every platform. A pattern that is not valid is
E0505, as one with a `..` after a wildcard.

**Links.** `walk`, `glob` and `copyAll` name or copy a symbolic link as a link and never enter the folder it leads to: it can be
outside of what the program may read, or around the link itself.

**`fs::File`**, a file open by `openRead`, `openWrite` or `openAppend`. It is closed by `close()`, or when the
program no longer uses it and the garbage collector frees it (its last writes are written then: call `close()` to know
when, and to see its errors). Using a closed file, or reading a file open for writing (and the other way round), is the
runtime error **E0520**.

| Member | Description |
|---|---|
| `path : string` | the path given to open it (a property) |
| `readLine() -> string \| none \| error` | the next line without its end, `none` at the end of the file |
| `readAll() -> string \| error` | the rest of the file as text |
| `readLines() -> list<string> \| error` | the rest of the file as lines |
| `lines() -> generator<string>` | the rest of the lines, each one read when the program asks for it: `for (line in file.lines())`, for a file of any size. A read that fails, or a line that is not UTF-8, stops the program (E0522, E0517; a `catch` handles it). After a `break` the file goes on from the next line; it is not closed |
| `position() -> int \| error` | where the next read or write is, in bytes from the start |
| `seek(position : int) -> none \| error` | moves there; beyond the end there is nothing to read, and a write fills the hole with zeros. A negative position: E0505; a file open for appending is always written at its end: E0520 |
| `readBytes(count : int? = none) -> bytes \| error` | at most `count` bytes (fewer at the end of the file: empty there), all the rest without a count |
| `write(text : string) -> none \| error` | writes the text |
| `writeLine(text : string = "") -> none \| error` | writes the text and `\n` |
| `writeBytes(data : bytes) -> none \| error` | writes the bytes |
| `flush() -> none \| error` | writes now what the file keeps in memory |
| `close() -> none \| error` | closes the file (nothing when it is closed) |
| `isOpen() -> bool` | whether it is still open |

```
import fs;
import io;

const text = fs::readFile("notes.txt");
if (text is error) {
    io::eprintln(text.message);            // cannot open "notes.txt": it does not exist
}

const log = fs::openAppend("log.txt");
if (log is fs::File) {
    log.writeLine("started");
    log.close();
}

const input = fs::openRead("data.csv");
if (input is fs::File) {
    for (line in input.lines()) {
        io::println(line.split(",")[0]);
    }
    input.close();
}
```

## `os`

The program and its environment.

| Function | Permission | Description |
|---|---|---|
| `args() -> list<string>` | | the arguments of the program, without its name: `ikizama prog.ikb a b`, `ikizama-dev run prog.iki -- a b`, `Options::arguments` of an application ([tools.md](tools.md)) |
| `env(name : string) -> string \| none \| error` | env (the name) | the value of an environment variable, `none` when it is not set (or, with `--deterministic`, when `--allow-env` does not name it) |
| `exit(code : int = 0) -> none` | | ends the program at once with the exit code (0 to 255, else E0505): no `catch` handles it and the `finally` blocks do not run. The tools exit with the code and print nothing; an embedded VM ends the run with `Error::Kind::Exit` and the code (runtime error **E0519**) |
| `platform() -> string` | | `"linux"`, `"macos"`, `"windows"` (or `"other"`) |
| `currentDirectory() -> string \| error` | read (the folder) | the current folder, absolute |
| `homeDirectory() -> string \| error` | read (the folder) | the folder of the user |
| `envNames() -> list<string> \| error` | env (all of them) | the names of the environment variables, sorted (with `--deterministic`, only the ones that `--allow-env` names) |
| `tempDirectory() -> string \| error` | | the folder of the temporary files of the system (its name only: writing in it needs `--allow-write`) |

```
import os;
import io;

const home = os::env("HOME");               // with --allow-env=HOME
if (os::args().length() == 0) {
    io::eprintln("usage: greet <name>");
    os::exit(2);
}
```

## `path`

Paths as text: nothing is read from the disk, so no permission (except `toAbsolute(path)`, which reads the
current folder). `/` separates the elements of a path; on
Windows `\` too, and a path can start with a drive (`C:/`) or a server (`//server/share/`). The functions that build a
path write `/`, which every platform reads.

| Function | Description |
|---|---|
| `join(base : string, path : string) -> string` | `base/path`; `path` itself when it is absolute (or `base` is empty) |
| `join(parts : list<string>) -> string` | the parts joined one after the other |
| `dirname(path : string) -> string` | the path without its last element: `"a/b"` for `"a/b/c.txt"`, `"."` for `"c.txt"`, `"/"` for `"/a"` |
| `basename(path : string) -> string` | the last element: `"c.txt"` (`"b"` for `"a/b/"`, `""` for `"/"`) |
| `extension(path : string) -> string` | the extension of the last element with its dot: `".gz"` for `"a.tar.gz"`; `""` without one (also for `".profile"`) |
| `stem(path : string) -> string` | the last element without its extension: `"a.tar"` |
| `withExtension(path : string, extension : string) -> string` | the path with another extension (with or without its dot; `""` removes it); E0505 for a path without a file name (`/`, `..`) |
| `normalize(path : string) -> string` | without `.`, `..` after a name, repeated or last separators: `"/a/c"` for `"/a/./b/../c/"`; `"."` for an empty path |
| `isAbsolute(path : string) -> bool` | whether the path starts at a root (`/`, on Windows `C:/` or `//server/share`) |
| `toAbsolute(path : string) -> string \| error` | the path against the current folder, normalized; it needs to read the folder (`--allow-read`, error **E0518**) unless the path is already absolute |
| `toAbsolute(path : string, base : string) -> string` | the path against `base` (absolute, else E0505), normalized: `"/home/a/c"` for `("b/../c", "/home/a")` |
| `relative(path : string, base : string) -> string` | the path that leads from the folder `base` to `path`: `"../b"` for `("a/b", "a/c")`, `"."` for the same one. Both absolute or both relative, and a relative `base` that does not start above the other one, else E0505; on Windows, `path` itself when it is on another drive |
| `matches(path : string, pattern : string) -> bool` | whether the whole path matches a pattern of [`fs::glob`](#fs), by its text |
| `elements(path : string) -> list<string>` | the root (when there is one) and the elements: `["/", "usr", "lib"]` |

```
path::join("docs", "guide.md");           // "docs/guide.md"
path::join(["a", "b", "c.txt"]);         // "a/b/c.txt"
path::withExtension("notes.md", "html");  // "notes.html"
path::normalize("../a/../b/./c");         // "../b/c"
path::toAbsolute("out/x.txt", "/home/me"); // "/home/me/out/x.txt"
path::relative("/home/me/a.txt", "/home/you"); // "../me/a.txt"
path::matches("src/ui/main.iki", "src/**/*.iki"); // true
```

## `debug`

What a program is doing, for who looks for a mistake. It needs no permission.

| Function | Description |
|---|---|
| `inspect<T>(value : T) -> string` | the text of any value, also of the ones that cannot be printed |
| `trace() -> string` | the functions being called, a line for each one, innermost first (`f (main.iki:3)`): the text of the field `trace` of an `error` made here |

`inspect` writes a value as `io::println` does when it is `printable`, with two differences: a string is a literal, with
its quotes and escapes, and nothing is refused. The others:

| Value | Text |
|---|---|
| an instance of a class that is not `printable` | its fields, also the private ones: `Player(name: "Mio", hp: 3)` |
| a heap | its elements in the order in which it keeps them, the smallest first: `[1, 3, 2]` |
| an `error` | as it is made: `error("not found", "E0521")` |
| a function | `<function twice>`, `<function>` when it has no name |
| a generator | `<generator>` (its values are not computed) |
| an instance of a class of a library or of the application | `<math::Random>` |
| a value inside itself, or more than 500 levels deep | `[...]`, `{...}`, `Node(...)` |

The text is for people: it can change in a later version, a program should not read it back (`json` is for that).

```
import debug;

io::println(debug::inspect({"party": [mio, hana]}));   // {"party": [Player(name: "Mio", hp: 3), ...]}
io::println(debug::trace());                            // attack (battle.iki:12)
                                                        // <script> (battle.iki:40)
```

## `encoding`

Binary data as text: base64 and base32 (RFC 4648), hexadecimal; and the text of a URL. The functions that encode take `bytes` or a `string`
(its bytes in UTF-8); the ones that decode return what was encoded, or an `error` with the code **E0524** when the text is not
an encoding (its message gives the reason and the position).

| Function | Description |
|---|---|
| `base64Encode(data : bytes \| string, url : bool = false) -> string` | base64 with its padding `=`; `url: true`: the alphabet of URLs and file names (`-` and `_` for `+` and `/`), without padding |
| `base64Decode(text : string, url : bool = false) -> bytes \| error` | the bytes; the padding can be left out, written it must be right; the unused bits of the last character must be 0 |
| `base32Encode(data : bytes \| string) -> string` | base32 with its padding: only capital letters and digits from 2 to 7, easy to read aloud and to type |
| `base32Decode(text : string) -> bytes \| error` | the bytes; lower case letters too, the padding as in `base64Decode` |
| `urlEncode(text : string) -> string` | a part of a URL: every byte in UTF-8 as `%20`, but the letters and the digits of ASCII and `-`, `.`, `_`, `~` |
| `urlDecode(text : string) -> string \| error` | the text; a `+` stays a `+` |
| `hexEncode(data : bytes \| string) -> string` | two lowercase hexadecimal digits per byte |
| `hexDecode(text : string) -> bytes \| error` | the bytes of the digits (lowercase or uppercase), two per byte |

```
encoding::base64Encode("hello");                // "aGVsbG8="
encoding::base64Decode("aGVsbG8=");             // b"hello"
encoding::hexEncode(b"\x00\xff");               // "00ff"
encoding::base64Decode("aGVsbG8*");             // an error, E0524
encoding::base32Encode("hello");                // "NBSWY3DP"
encoding::urlEncode("caffè & tè");              // "caff%C3%A8%20%26%20t%C3%A8"
```

## `hash`

Hashes of bytes or of a `string` (its bytes in UTF-8), written in the library.

| Function | Description |
|---|---|
| `crc32(data : bytes \| string) -> int` | the CRC-32 of zip, PNG and the `.ikb` files: a check of the data, not a protection |
| `sha256(data : bytes \| string) -> bytes` | the SHA-256 digest (32 bytes) |
| `sha512(data : bytes \| string) -> bytes` | the SHA-512 digest (64 bytes) |
| `sha1`, `md5(data : bytes \| string) -> bytes` | the SHA-1 (20 bytes) and MD5 (16 bytes) digests, **only for what asks for them** (old formats and protocols): it is known how to make two texts with the same digest, so they protect nothing |
| `hmacSha256(key : bytes \| string, data : bytes \| string) -> bytes` | the signature of a message with a secret key (HMAC, RFC 2104; 32 bytes) |
| `sameDigest(a : bytes, b : bytes) -> bool` | whether two digests are equal, in a time that does not tell where they differ: to check a signature, instead of `==` |

```
hash::crc32("123456789");                          // 3421780262
encoding::hexEncode(hash::sha256("abc"));          // "ba7816bf8f01cfea…15ad"
hash::sameDigest(hash::hmacSha256(key, message), signature);   // whether who signed it has the key
```

## `json`

JSON (RFC 8259): a value is a `json::Value`, read by `json::parse`, written by `json::stringify`, made from the
values of the program by `json::of`, and a class reads and writes its instances with `#[derive(json)]`.

- A `json::Value` is null, a bool, an int, a real, a string, an array or an object; its kind is the enum `json::Kind`
  (`Null`, `Bool`, `Int`, `Real`, `String`, `Array`, `Object`). A number written without fraction or exponent that fits
  in an `int` is an int, the others are reals.
- The members of an object keep their order (the order of the text, or of `set`); a name written twice in a text keeps
  its last value.
- The values inside an array or an object are **shared**, not copied: the `json::Value` that `get` or `at` gives is the
  one inside, and `set`/`push` on it change the whole; `copy()` makes a value that shares nothing. A value put inside
  itself (directly or not) is a runtime error (E0505).
- `==` compares the content (the members of the objects in any order; `1` and `1.0` differ); `println(v)` and `$"{v}"`
  write the JSON text on one line.
- An invalid text is the `error` **E0525**, its message with the line and the column (in characters) and the reason:
  `invalid JSON at line 3, column 7: expected ':'`. Arrays and objects nested deeper than 512 levels are refused.

| Function | Description |
|---|---|
| `parse(text : string) -> json::Value \| error` | the value of a JSON text (spaces around it allowed), or E0525 |
| `stringify(value : json::Value, indent : int = 0) -> string` | the text: on one line, or a line per element and member indented by `indent` spaces (0–16); a real always has a fraction or an exponent (`1.0`) |
| `of(value : T) -> json::Value` | a value of the program: `none` is null, `bool`, `int`, `real` and `string` themselves, a list or a tuple an array, a map with string keys (or keys of an enum) an object, the value of an enum its name (`"Red"`), a `json::Value` itself (shared), an instance its `toJson()`, a `time::Date`, `DateTime` or `Duration` and a `uuid::Uuid` their text; another value (a function, `bytes`, a real NaN or infinite, an instance without `toJson`) is a runtime error (E0505) |
| `null() -> json::Value`, `array() -> json::Value`, `object() -> json::Value` | a new null value, empty array, empty object |

**`json::Value`**

| Method | Description |
|---|---|
| `kind() -> json::Kind` | its kind |
| `isNull()`, `isBool()`, `isInt()`, `isReal()`, `isNumber()`, `isString()`, `isArray()`, `isObject() -> bool` | whether it is of that kind (`isNumber`: an int or a real) |
| `asBool() -> bool?`, `asInt() -> int?`, `asString() -> string?` | the value, or `none` for another kind (`asInt` of a real is `none`) |
| `asReal() -> real?` | a number (an int too) as a real, or `none` |
| `asList() -> list<json::Value>?`, `asMap() -> map<string, json::Value>?` | the elements of an array, the members of an object, or `none` |
| `get(key : string) -> json::Value?` | the member of an object, `none` when there is none or the value is not an object |
| `at(index : int) -> json::Value?` | the element of an array, `none` outside of it or when the value is not an array |
| `has(key : string) -> bool`, `keys() -> list<string>` | whether an object has the member, the names of its members in order |
| `length() -> int` | the number of elements of an array or of members of an object; 0 for the others |
| `set(key : string, value : json::Value)` | sets a member of an object (added at the end when it is new); another kind is a runtime error (E0505) |
| `push(value : json::Value)` | adds an element at the end of an array; another kind is a runtime error (E0505) |
| `remove(key : string) -> bool` | removes a member of an object: whether there was one |
| `copy() -> json::Value` | a copy that shares nothing with the value |
| `toString() -> string` | the text on one line, `json::stringify(value)` |

```
import io;
import json;

const config = json::parse(fs::readFile("config.json")?)?;          // `import fs;` too
const width = config.get("window")?.get("width")?.asInt() ?? 800;   // `?.` through the missing members
const tags = json::array();
tags.push(json::of("new"));
config.set("tags", tags);
io::println(json::stringify(config, indent: 2));
io::println(json::of({"scores": [3, 5], "best": 5.5}));             // {"scores":[3,5],"best":5.5}
```

**`#[derive(json)]`.** A class that derives `json` gets the method `toJson() : json::Value` and the static function
`fromJson(value : json::Value) : C | error`, generated from its fields (also the inherited ones, first), by their names:

- `toJson()` writes each field as `json::of` converts it; a field that holds an instance of a class calls its
  `toJson()` (the class of the instance: a subclass that derives `json` writes its own fields too).
- `fromJson(value)` makes an instance from an object, **without running `init`**: every field is read from the member
  with its name (the members in any order, the other members ignored). A field `T?` takes `none` for a null or a missing
  member; any other missing member is an error. A `real` field takes an int too (`2` is `2.0`); an `int` field does not
  take a real. A value of another shape is the `error` **E0526**, its message with the path of the value:
  `cannot read a `Bag` from JSON: $.items[1] has no member "count" (the field `count` of `Item`)`.
- The types of the fields (checked by the compiler, E0249 otherwise): `bool`, `int`, `real`, `string`, `json::Value`
  (any value, kept as it is), `T?`, `list<T>`, `map<string, T>`, the enums without data (by the names of their values:
  `"Red"`), `time::Date`, `time::DateTime`, `time::Duration` and `uuid::Uuid` (below), and the classes of the program
  that derive `json` themselves (also the class itself: trees, lists of
  nodes). The class is not generic, not abstract and does not extend a class of the host.
- A date, a duration and a UUID are written as their texts (`"2026-12-25"`, `"2026-12-25T09:30:00+01:00"`, `"1h 5m"`,
  `"f81d4fae-..."`) and read as their `parse` reads them; a wrong text is E0526 with the reason: `cannot read a `Trip` from
  JSON: $.day: "25/12" is not a date: expected the form 2026-11-27`. The text of a `DateTime` must tell its zone (`Z`,
  `+01:00`), so that it is the same instant on every computer; the name of the zone is not kept, `inZone()` gives it back.
- A class writes `toJson` and `fromJson` itself (without `derive`) for another shape: other names, other types, values
  computed by `init`.

```
#[derive(json)]
class Point {
    public var x : int;
    public var y : int;
}

#[derive(json)]
class Route {
    public var name : string;
    public var stops : list<Point>;
    public var note : string?;
}

const text = """
    {"name": "home", "stops": [{"x": 1, "y": 2}]}
    """;
const route = Route::fromJson(json::parse(text)?)?;
io::println(route.stops[0].y);                 // 2
io::println(route.toJson());                   // {"name":"home","stops":[{"x":1,"y":2}],"note":null}
```

## `args`

The options of the command line of a program, declared on an `args::Parser` and read from `os::args()`.

- `--name`, `--name=value`, `--name value`; `-n`, `-nvalue`, `-n value`; flags together (`-vf`); `--` ends the options
  (what follows is positional, also when it starts with `-`); `-` alone is positional.
- An int or a real is written like the literals (`strings::parseInt`, `strings::parseReal`); a value that starts with
  `-` is taken (`--offset -5`).
- `--help` or `-h` anywhere before `--` asks for the help, whatever the rest of the line.
- An invalid command line (an unknown option, a value missing or of the wrong type, a flag with a value, an argument
  missing or too many) is the `error` **E0523**, its message ready to print (`unknown option `--nope``).
- A program with commands (`notes add -t home Tea`) declares each with `command`, which gives an `args::Parser` for
  what follows the name: the options before the name are the ones of the program, the ones after it the ones of the command.
  `--help` after the name asks for the help of the command. A line without a command is valid: `command()` is `none`.
- A wrong declaration (a name declared twice, `help` or `h`, a required argument after an optional one, an argument
  after `rest`, positional arguments and commands on the same parser, a choice without choices) and a getter called with a name not declared, or of another kind, are runtime errors (E0505).

**`args::Parser(program : string, description : string = "")`**

| Method | Description |
|---|---|
| `flag(name : string, short : string = "", help : string = "")` | `--name` (and `-short`, one letter or digit), no value |
| `intOption`, `realOption`, `stringOption(name : string, short : string = "", help : string = "")` | `--name <value>` of that type |
| `choiceOption(name : string, choices : list<string>, short : string = "", help : string = "")` | `--name <a\|b>`, one of these texts only (E0523) |
| `listOption(name : string, short : string = "", help : string = "")` | A text option that can be given again: `-I a -I b` |
| `command(name : string, help : string = "") -> args::Parser` | A command, with its own options and arguments (also commands) |
| `positional(name : string, help : string = "", required : bool = true)` | the next positional argument; the optional ones after the required ones |
| `rest(name : string, help : string = "")` | all the positional arguments left (last) |
| `parse(arguments : list<string>) -> args::Arguments \| error` | reads a command line (the declarations made until now) |
| `parseOrExit(arguments : list<string>) -> args::Arguments` | `parse`; for `--help` prints the help and ends the program with 0, for an invalid line prints the error and the usage on the standard error and ends it with 2 (`os::exit`) |
| `help() -> string`, `usage() -> string` | the help generated from the declarations, its first line |

**`args::Arguments`**

| Method | Description |
|---|---|
| `getFlag(name : string) -> bool` | whether the flag was given |
| `getInt(name : string) -> int?`, `getReal(name : string) -> real?` | the value of the option, `none` when it was not given |
| `getString(name : string) -> string?` | the value of a string or choice option, or of a positional argument, `none` when it was not given |
| `getList(name : string) -> list<string>` | the arguments of `rest`, or the values of a list option in their order |
| `has(name : string) -> bool` | whether it was given (`rest`: with at least one argument) |
| `command() -> string?`, `commandArguments() -> args::Arguments?` | The command of the line and its arguments, `none` without one |
| `helpRequested() -> bool` | whether the line asked for the help (`parse`), of the program or of its command |

```
import args;
import os;

const parser = args::Parser("resize", description: "Resizes pictures.");
parser.flag("verbose", short: "v", help: "print what it does");
parser.intOption("width", short: "w", help: "the width in pixels");
parser.rest("pictures", help: "the pictures to resize");
const options = parser.parseOrExit(os::args());   // resize -v -w 640 a.png b.png
const width = options.getInt("width") ?? 800;
for (picture in options.getList("pictures")) { ... }
```

The help of `resize --help`:

```text
Usage: resize [options] [pictures...]

Resizes pictures.

Arguments:
  [pictures...]      the pictures to resize

Options:
  -v, --verbose      print what it does
  -w, --width <int>  the width in pixels
  -h, --help         print this help
```

Commands:

```
const parser = args::Parser("notes");
const add = parser.command("add", help: "Adds a note.");
add.listOption("tag", short: "t", help: "a tag of the note");
add.positional("title");
parser.command("list", help: "Lists the notes.");

const options = parser.parseOrExit(os::args());   // notes add -t home -t shop Tea
const arguments = options.commandArguments();
if (options.command() == "add" and arguments is args::Arguments) {
    addNote(arguments.getString("title"), arguments.getList("tag"));   // Tea, ["home", "shop"]
}
```

## `test`

What the tests use besides the built-in `assert` ([grammar.md](grammar.md), "Tests"): the tests are `#[test]`
functions, run by `ikizama-dev test` ([tools.md](tools.md)) or by an application with `Vm::runTests()`
([embedding.md](embedding.md)). It needs no permission: the snapshots belong to the test, not to the program, and the
test runner keeps them whatever the permissions of the program.

| Function | Description |
|---|---|
| `snapshot<T : printable>(name : string, value : T)` | compares the text of the value (as `io::println` writes it, a class by its `toString`) with the snapshot saved under `name` next to the test file, `<file>.snapshots/<name>.txt` (the file name without `.iki`; the text with a line break at its end, `\r\n` read as `\n`). A new or different text fails the test (E0527, with the text or the difference line by line) until `ikizama-dev test --bless` (or `IKIZAMA_BLESS=1`) writes it: check the value, then bless. `name`: letters, digits, `_`, `-` and `.` (not first), at most 100 bytes (E0505); each name once in a run (E0528). Only in the tests run by the test runner (E0528 otherwise). The runner lists the files of the directory that no test compared (only when every test ran), without deleting them |
| `fail(message : string)` | fails the test with the message: the runtime error E0527, like a failed `assert` |

```
import test;

#[test]
fun report() {
    test::snapshot("report", makeReport(orders));   // compared with tests.snapshots/report.txt
}
```

