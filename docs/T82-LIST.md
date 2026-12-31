# T82 — List of the functions (approved by the user on 25/12/2026, with the proposals D1–D7)

First step of T82 ([PLAN.md](PLAN.md)). After the 1.0 name, signature and behaviour of every function stay fixed until the 2.0;
adding others is always possible. In doubt, then, a function is among the excluded ones (at the end, with the reason).

Origin: **Py** Python, **Kt** Kotlin, **Go**, **Rs** Rust, **JS** JavaScript, **Lua**; **T** note of a previous task.
`= x` is a default value. Where nothing else is said, a wrong use (negative count, size 0) is E0505.

## Decisions

| # | Question | Proposal |
|---|---|---|
| D1 | Reading a number from a text that can be wrong. Today `"x".toInt()` stops the program | Add `toIntOrNone()` and `toRealOrNone()`; `toInt()` stays as it is. Alternative: change `toInt()` so that it gives `int?`, safer but it breaks the programs of today |
| D2 | Empty container or missing key | `first()`, `last()` and `getOrNone()` give `T?`, like `find`. `peek` of `deque` stops with E0509, like `pop` and like `heap.peek` |
| D3 | "Only the first n": `replaceFirst`, `splitOnce`... | No new function: a parameter `limit` in `split` and `count` in `replace`, the same in `strings` and `regex` |
| D4 | Reading a file or stdin one line at a time with `for` | Generators: `io::lines()` and `fs::File.lines()`. A new kind of generator in the VM is needed, made by a native function. A read error in the middle stops the program (it is caught with `try`) |
| D5 | Modification date of a file: `int` or `time::DateTime`? | `int`, in milliseconds like `time::now()`: `fs` stays usable in an application that does not give `time`. It is converted with `DateTime::fromTimestamp()` |
| D6 | A time without a day (`time::Time`) | Out: it is a new class, it can be added in the 1.x |
| D7 | Dates, durations and UUIDs in `#[derive(json)]` | Yes, as text (`"2026-12-25"`, `"1h 5m"`), with E0526 if the text is wrong |

## Containers

The names follow those of today (`push`, `add`, `contains`). "L D S" = list, deque, set.

| Signature | Of | Description | Origin |
|---|---|---|---|
| `isEmpty() -> bool` | all | `length() == 0` | Kt, Rs |
| `copy()` | all | a new container with the same elements (the elements are not copied) | Py, Kt |
| `first() -> T?`, `last() -> T?` | L D S | `none` if empty (D2) | Kt, Rs |
| `take(count) -> list<T>`, `drop(count) -> list<T>` | L D S | the first `count`, all except the first `count`; beyond the end is not an error | Kt, Rs |
| `takeWhile(predicate)`, `dropWhile(predicate) -> list<T>` | L D S | as long as the function is true, from when it no longer is | Kt, Py |
| `pushAll(values : list<T>)` | L D | adds all the elements at the end | Py `extend` |
| `addAll(values : list<T>)` | S | adds all the elements | Kt |
| `remove(value : T) -> bool` | L D | removes the first equal element; says whether it was there | Py, Kt |
| `removeIf(predicate) -> int` | L D S | removes the elements for which it is true; says how many | Kt, Rs |
| `lastIndexOf(value : T) -> int` | L | the last position, -1 if it is not there | JS, Kt |
| `binarySearch(value : T) -> int` | L | the position in a sorted list, -1 if it is not there | Go, Rs |
| `insertionIndex(value : T) -> int` | L | where to insert it to keep it sorted | Py `bisect` |
| `fill(value : T)`, `swap(i, j)` | L | all the elements equal to `value`; swaps two positions (E0509) | JS, Rs |
| `zip<U>(other : list<U>) -> list<(T, U)>` | L | the pairs, as long as the shorter one | Py, Kt |
| `flatMap<U>(transform : (T) -> list<U>) -> list<U>` | L D S | `map` and then `flatten` | Kt, JS |
| `flatten()` | L of lists | a single list, one level | Kt, JS |
| `distinct() -> list<T>`, `distinctBy(key)` | L D | without repetitions, in the order of the first one | Kt |
| `groupBy<K>(key : (T) -> K) -> map<K, list<T>>` | L D S | the elements by key | Kt, JS |
| `partition(predicate) -> (list<T>, list<T>)` | L D S | those for which it is true, and the others | Kt, Rs |
| `chunked(size) -> list<list<T>>`, `windowed(size, step = 1)` | L | in groups of `size` (the last one can be shorter); whole sliding windows | Kt, Rs |
| `minBy(key) -> T`, `maxBy(key) -> T` | L D S | according to a key; empty: E0509, like `min` | Kt, Py |
| `sumBy(value : (T) -> N) -> N` | L D S | the sum of the results, `int` or `real` | Kt |
| `average() -> real` | L D S | the average of `int` or `real`; empty: E0509 | Kt, Py |
| `toList()` | D | already in set and heap | Py |
| `toSet() -> set<T>` | L D | | Kt, Py |
| `toMap() -> map<K, V>` | L of pairs | the last one wins; the opposite of `items()` | Kt, Py |
| `peek() -> T`, `peekFront() -> T` | D | the last and the first, without removing them (D2) | Kt, Go |
| `getOrNone(key : K) -> V?` | map | (D2) | Rs, Kt |
| `mapValues<U>(transform : (V) -> U) -> map<K, U>` | map | same keys, other values | Kt |
| `filter(predicate : (K, V) -> bool) -> map<K, V>` | map | | Kt |
| `removeIf(predicate : (K, V) -> bool) -> int` | map | | Kt, Rs |
| `setAll(other : map<K, V>)` | map | copies all the keys of the other, whose values win | Py `update` |
| `symmetricDifference(other)`, `isSubsetOf(other)`, `isDisjoint(other)` | S | | Py, JS, Rs |
| `drop(count)`, `takeWhile(predicate)` | generator | lazy, like `take` | Rs, Kt |
| `reduce`, `any`, `all`, `count`, `find` | generator | like those of the lists; they consume the generator | Rs |

## `strings` and methods of the strings

| Signature | Description | Origin |
|---|---|---|
| `isEmpty()`, `isBlank() -> bool` | empty; empty or made only of Unicode spaces | Kt |
| `toIntOrNone(base = 10) -> int?`, `toRealOrNone() -> real?` | (D1) | Kt |
| `toInt(base = 10) -> int` | the base from 2 to 36; without a prefix (`"ff"`, not `"0xff"`) | Py, JS, T89 |
| `substring(start, count : int? = none)` | without `count` up to the end | JS, Py |
| `split(separator, limit : int? = none)` | at most `limit` parts, the last one with all the rest (D3) | Go, Rs |
| `replace(old, new, count : int? = none)` | only the first `count` (D3) | Py |
| `lines() -> list<string>` | the lines, end of line `\n` or `\r\n`; like `fs::readLines` | Kt, Rs, Py |
| `findLast(needle) -> int`, `count(needle) -> int` | the last position or -1; how many times, without overlaps | Py, Go |
| `padStart(width, fill = " ")`, `padEnd(width, fill = " ")` | up to `width` characters | JS, Kt |
| `removePrefix(prefix)`, `removeSuffix(suffix)` | if it is there, otherwise the text as it is | Py, Kt |
| `truncate(length, ellipsis = "…")` | at most `length` characters, the dots included; it does not break a grapheme | — |
| `reversed()` | by graphemes: a composed emoji stays whole | Kt |
| `capitalize(language : string? = none)` | the first letter uppercase, the rest as it is | Kt |
| `equalsIgnoreCase(other) -> bool` | with the Unicode rules (`ß` and `SS`) | Kt, Go |
| `isLetter()`, `isDigit()`, `isWhitespace()`, `isUpper()`, `isLower()`, `isAscii() -> bool` | not empty and every character is one, like `utf8::isKanji`; Unicode | Py, Kt |

## `int`, `math`, `math::Random`

| Signature | Description | Origin |
|---|---|---|
| `n.toBase(base : int) -> string` | base from 2 to 36, lowercase, without a prefix | Kt, JS |
| `$"{n:o}"` | octal, next to `x` and `b` | Py, Rs, T89 |
| `sign(x)` | -1, 0, 1, for `int` and `real` | Kt |
| `floorDiv(a, b)`, `floorMod(a, b) -> int` | downwards: `floorMod(-7, 3)` is 2 (`-7 % 3` is -1) | Kt, Rs |
| `gcd(a, b)`, `lcm(a, b) -> int` | never negative; beyond `int`: E0501 | Py, Rs |
| `roundTo(x : real, digits : int) -> real` | rounds to `digits` decimals | Py |
| `isClose(a, b, tolerance = 1e-9) -> bool` | relative difference within the tolerance (absolute below 1) | Py |
| `lerp(a, b, t : real) -> real` | `a` for `t` 0, `b` for 1 | Rs, Kt |
| `cbrt`, `sinh`, `cosh`, `tanh`, `asinh`, `acosh`, `atanh` | | all |
| `log(x, base : real)` | overload of `log(x)` | Py, Lua |
| `toDegrees`, `toRadians`, `isFinite` | | Py, Rs |
| `bitCount`, `leadingZeros`, `trailingZeros(int) -> int` | on the 64 bits | Kt, Go, Rs |
| `NAN`, `MAX_REAL`, `EPSILON` | no `MIN_REAL`: elsewhere it is now the most negative, now the smallest positive | Rs |
| `Random.nextGaussian(mean = 0.0, deviation = 1.0) -> real` | | Py |
| `Random.choice<T>(items : list<T>) -> T` | empty list: E0505 | Py |
| `Random.shuffle<T>(items : list<T>)`, `sample<T>(items, count) -> list<T>` | shuffles in place; `count` different elements | Py, Rs |

## `bytes`

| Signature | Description | Origin |
|---|---|---|
| `isEmpty()`, `findLast(needle)`, `split(separator)`, `replace(old, new)` | like those of the strings | Py, Go |
| `readInt(position, size, signed = true, bigEndian = false) -> int` | `size` 1, 2, 4 or 8; unsigned beyond `int`: E0501; out of the bytes: E0509 | Py, Go |
| `readReal(position, size = 8, bigEndian = false) -> real` | `size` 4 or 8 | Go |
| `bytes::fromInt(value, size, bigEndian = false)`, `bytes::fromReal(value, size = 8, bigEndian = false)` | the opposite; a value that does not fit: E0505 | Py, Go |
| `bytes::random(count) -> bytes` | random ones that nobody can guess (tokens, keys); with `--deterministic` from the seed | Py `secrets` |

## `utf8`

NFC, NFD, NFKC and NFKD are already there.

| Signature | Description | Origin |
|---|---|---|
| `displayWidth(text) -> int` | the columns in a terminal: 2 for the wide characters (`日本` is 4) | Go, Rs (libraries) |
| `removeMarks(text) -> string` | without accents (`perché` → `perche`), for the searches; `が` stays `が` | Go (library) |
| `words(text, language = "en")`, `sentences(text, language = "en") -> list<string>` | with ICU, also Japanese, which has no spaces | JS `Intl.Segmenter` |

## `io`

| Signature | Description | Origin |
|---|---|---|
| `input(prompt : string = "") -> string?` | writes the question, reads a line | Py |
| `lines() -> generator<string>` | `for (line in io::lines())` (D4) | Rs, Lua, Kt |
| `flush()` | writes at once the output in memory | Py, Rs |
| `isTerminal() -> bool` | whether the output goes to a terminal (colours, bars); `false` with `--deterministic` and embedded | Py, Rs |

## `fs`

Errors as values (E0518, E0521, E0522) and permissions like the functions of today. `isFile` and `isDirectory` are already there.

| Signature | Permission | Description | Origin |
|---|---|---|---|
| `walk(path) -> list<string> \| error` | read | the paths of files and folders inside, at every level, sorted; it does not follow the links to the folders | Py, Go, Kt |
| `glob(pattern) -> list<string> \| error` | read | `*`, `?`, `[abc]`, `**` | Py, Go |
| `modifiedAt(path) -> int \| error` | read | milliseconds since 1970 (D5) | all |
| `move(from, to) -> none \| error` | write | like `rename`, but also between disks (it copies, then removes) | Py |
| `copyAll(from, to) -> int \| error` | read, write | a folder with everything; how many files, like `removeAll` | Py, Kt |
| `appendBytes(path, data)`, `writeLines(path, lines)` | write | | Kt |
| `createTempFile(prefix = "", suffix = "")`, `createTempDirectory(prefix = "") -> string \| error` | write | with a new name in the temporary folder; the path | Py, Go, Rs |
| `File.lines() -> generator<string>` | | (D4) | Py, Rs |
| `File.position() -> int \| error`, `File.seek(position) -> none \| error` | | in bytes from the start | all |

## `os`, `path`

| Signature | Description | Origin |
|---|---|---|
| `os::homeDirectory() -> string \| error` | read permission of the folder, like `currentDirectory` | Py, Go |
| `os::envNames() -> list<string> \| error` | permission for the whole environment | Py, Go |
| `path::relative(path, base) -> string` | from `base` to `path` (`"../b"`), the order of `toAbsolute(path, base)` | Py, Go |
| `path::matches(path, pattern) -> bool` | the patterns of `fs::glob`, without reading the disk | Py, Go |

## `time`

| Signature | Description | Origin |
|---|---|---|
| `sleep(duration : time::Duration)` | waits; `interrupt()` stops it; with `--deterministic` it only moves the time. In the GUI it blocks the program: there one has `ui::after` | all |
| `Duration.daysPart`, `hoursPart`, `minutesPart`, `secondsPart`, `millisecondsPart : int` | the parts of the text (`1h 5m`: 1 and 5); not `hours`, already the name of the function that creates it | Kt, T44g |
| `plusWeeks(int)` of `Date` and `DateTime` | | Kt, T44g |
| `Date.weekOfYear`, `Date.weekYear : int` | the ISO week and its year | Py, Go, T44g |
| `Date.monthsUntil(Date)`, `yearsUntil(Date) -> int` | whole months and years (the age) | Kt |

## `encoding`, `hash`

| Signature | Description | Origin |
|---|---|---|
| `urlEncode(text) -> string`, `urlDecode(text) -> string \| error` | `%20` for every byte that is not `A-Z a-z 0-9 - . _ ~`; a `+` stays `+` | JS, Go |
| `base32Encode(data) -> string`, `base32Decode(text) -> bytes \| error` | RFC 4648 | Py, Go |
| `sha1`, `sha512`, `md5(data) -> bytes` | `sha1` and `md5` documented as not safe, only for compatibility | all, T83 |
| `hmacSha256(key, data) -> bytes` | the signature of a message | Py, Go |
| `sameDigest(a, b : bytes) -> bool` | in a time that does not reveal where they differ: to check a signature | Py, Go |

## `args`, `regex`

| Signature | Description | Origin |
|---|---|---|
| `Parser.command(name, help = "") -> args::Parser` | a subcommand with its options (`git commit -m`) | Py, Go |
| `Arguments.command() -> string?`, `commandArguments() -> args::Arguments?` | which one, and its arguments | Py |
| `Parser.choiceOption(name, choices : list<string>, short = "", help = "")` | only those values, written in the help; otherwise E0523 | Py |
| `Parser.listOption(name, short = "", help = "")` | it can be repeated (`-I a -I b`), it is read with `getList` | Py |
| `Regex.split(text, limit = none)`, `Regex.replace(text, with, count = none)` | (D3) | Py, T44 |

`uuid`, `json`, `debug` and `test` do not change, except for D7.

## Excluded

| What | Why |
|---|---|
| `os::pid`, `cpuCount`, `hostname` | they serve with processes and threads (T44i, T44j) |
| `path::expandHome` | `path::join(os::homeDirectory()?, ...)`; `path` reads nothing from the system |
| `withIndex` | there is `for (i, x in xs)` |
| `entries` of the maps, `merge`, `extend`, `splitOnce`, `replaceFirst` | synonyms of `items`, `setAll`, `pushAll`, `split(limit: 2)`, `replace(count: 1)` |
| `forEach` | there is `for` |
| `heap` with a comparison | `heap<(int, string)>` already sorts by priority |
| default of an option from an environment variable | `options.getString("x") ?? ...`; inside `args` it would hide a permission |
| normalization in `utf8`, `isFile`, `isDirectory`, concatenation and `join` of `bytes` | they are already there |
| permissions of the files, symbolic links | too different between Windows and Unix |
| combinations, permutations, statistics, distance between texts | not common; they can be added without breaking anything |

## Order of work

A commit per group, each with tests, declarations for the tools and documentation: (1) containers, **done on
25/12/2026**; (2) `strings`, `int`, `math`,
`Random`, **done on 25/12/2026**; (3) `bytes`, `utf8`, `encoding`,
`hash`, **done on 27/12/2026**; (4) `io`, `fs`, `os`, `path` with the native generators,
**done on 27/12/2026**; (5) `time`, `args`, `regex`,
JSON of the dates, **done on 27/12/2026**.

Verified: `Random.choice<T>`, a generic method of a non-generic class of the host, works, so `choice`, `shuffle` and
`sample` are methods of the generator.
