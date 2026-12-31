# Getting started with Ikizama

This page is for who has never written a line of Ikizama. It goes from the installation to a small program made of more
files, with its tests: a program that keeps the expenses of a trip. You need to know what a program is, not another
language in particular; it takes about an hour if you try the examples, which is the best way to read them.

Every example is a complete program: copy it into a file, run it, change it. When you want the whole story of a topic, the
[language guide](guide.md) has a chapter for it.

## Contents

1. [Install](#1-install)
2. [The first program](#2-the-first-program)
3. [Values and names](#3-values-and-names)
4. [Decisions and repetitions](#4-decisions-and-repetitions)
5. [Functions](#5-functions)
6. [Lists and maps](#6-lists-and-maps)
7. [Types of your own](#7-types-of-your-own)
8. [When there is no answer](#8-when-there-is-no-answer)
9. [Files and the command line](#9-files-and-the-command-line)
10. [More files, tests and a project](#10-more-files-tests-and-a-project)
11. [Where to go next](#11-where-to-go-next)

## 1. Install

Take the archive of the tools for your system from the [releases](https://github.com/ikizama-lang/ikizama/releases), extract it in a
folder and add its `bin` folder to the `PATH`; or build them from the sources ([README](../README.md#build)). Then ask for
the version:

```text
$ ikizama-dev --version
```

On Windows, if it says that `VCRUNTIME140.dll` or `MSVCP140.dll` is missing, install the
[Visual C++ Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe) of Microsoft, which most computers already have.
On macOS the executables are not signed by a developer known to Apple, and the system stops the ones downloaded with a
browser: `xattr -dr com.apple.quarantine <folder>` lets those of the folder run.

`ikizama-dev` is the tool for writing programs: it runs them, tests them, formats them. The others are in
[tools.md](tools.md).

An editor helps a lot. The extension for [VS Code](../editors/vscode/README.md) shows the errors while you type, completes
the names, tells the type of what is under the mouse and runs the program step by step.

## 2. The first program

Write this in a file named `hello.iki`:

```ikizama
import io;

io::println("Hello, world!");
```

and run it:

```text
$ ikizama-dev run hello.iki
Hello, world!
```

`import io;` says that the program uses the library `io`, the one of the console; `io::println` is its function that writes
a line. A statement ends with `;`. What follows `//` is a comment, for people.

Now make a mistake on purpose: write `prinln` instead of `println`. The program does not start; the compiler shows the
place and, when it can, the correction:

```text
$ ikizama-dev run hello.iki
error[E0207]: library `io` has no member `prinln`
 --> hello.iki:3:1
  |
3 | io::prinln("Hello, world!");
  | ^^^^^^^^^^ not found in `io`
  |
  = help: did you mean `io::println`?
  = fix: change to `io::println`
```

Take your time with these messages: they say what the compiler expected and what it found. Each has a code, and
`ikizama-dev check --explain E0207` tells more about it.

## 3. Values and names

A name given with `const` keeps its value; one given with `var` can change:

```ikizama
import io;

const place = "Kyoto"; // a string: a text
const days = 4;        // an int: a whole number
const hotel = 85.5;    // a real: a number with decimals
var total = 0.0;

total = total + hotel * days.toReal();
total += 40.0; // the same as total = total + 40.0
io::println($"{days} days in {place}: {total:.2}");
```

It prints:

```text
4 days in Kyoto: 382.00
```

- Every value has a **type**, and so does every name: `place` is a `string` and stays one. The compiler finds the type from
  the value; you can write it too: `const days : int = 4;`.
- `$"..."` is a text with holes: what is between braces is computed and put there. `:.2` asks for two decimals.
- The types do not mix by themselves: `hotel * days` is an error, because one is a `real` and the other an `int`.
  `days.toReal()` converts it, where you can see it.

## 4. Decisions and repetitions

```ikizama
import io;

const budget = 100;
var spent = 0;

for (price in [35, 20, 60, 15]) {
    if (spent + price > budget) {
        io::println($"{price} is too much: {budget - spent} left");
        continue; // to the next price
    }
    spent += price;
}

if (spent == budget) {
    io::println("nothing left");
}
elif (spent > budget / 2) {
    io::println($"more than half: {spent}");
}
else {
    io::println("a cheap trip");
}
```

It prints:

```text
60 is too much: 45 left
more than half: 70
```

`for (price in ...)` takes the values one at a time. The condition of an `if` is between parentheses and is a `bool`, true or
false: `==` compares, `and`, `or` and `!` combine. There is also `while (condition) { ... }`, and
`for (i in range(0, 10))` counts from 0 to 9.

## 5. Functions

A function gives a name to a piece of work. The types of what it takes and of what it gives back are written:

```ikizama
import io;

// The part of each person, rounded up to the cent.
fun share(total : real, people : int = 2) : real {
    const cents = total * 100.0 / people.toReal();
    return (cents + 0.499).round().toReal() / 100.0;
}

io::println(share(25.0));            // for two
io::println(share(10.0, people: 3)); // an argument can be named
```

It prints:

```text
12.5
3.34
```

`people : int = 2` has a default value, for the calls that leave it out. The comment just before the function is its
documentation: the editor shows it where the function is used.

A function is also a value, that can be given to another function. A short one can be written on the spot,
`(price) => price * 2.0`: the next chapter uses it.

## 6. Lists and maps

A **list** keeps values in order, a **map** finds a value from a key:

```ikizama
import io;

const prices = [35.0, 20.0, 60.0];
prices.push(15.0);
io::println($"{prices.length()} expenses, the first {prices[0]}, all {prices.sum()}");
io::println(prices.filter((price) => price < 30.0)); // the cheap ones
io::println(prices.sorted());

const byDay : map<string, real> = {"monday": 55.0};
byDay["tuesday"] = 75.0;
for (day, spent in byDay) {
    io::println($"{day}: {spent}");
}
io::println(byDay.get("sunday", 0.0)); // a value for the keys that are not there
```

It prints:

```text
4 expenses, the first 35, all 130
[20, 15]
[15, 20, 35, 60]
monday: 55
tuesday: 75
0
```

The positions start from 0. The type of an empty list has to be written, because there is no value to see it from:
`const names : list<string> = [];`. All the methods are in [stdlib.md](stdlib.md), "Containers".

## 7. Types of your own

An **enum** is a type with a few values; a **class** puts together some values and the functions that work on them:

```ikizama
import io;

enum Category { Food, Travel, Fun }

class Expense {
    public const what : string;
    public const price : real;
    public const category : Category;

    fun init(what : string, price : real, category : Category) {
        this.what = what;
        this.price = price;
        this.category = category;
    }

    fun text() : string {
        const mark = match (this.category) {
            Category::Food => "*",
            Category::Travel => ">",
            Category::Fun => "!",
        };
        return $"{mark} {this.what:<8}{this.price:>7.2}";
    }
}

const expenses = [
    Expense("ramen", 9.5, Category::Food),
    Expense("train", 24.0, Category::Travel),
    Expense("museum", 12.0, Category::Fun),
    Expense("sushi", 31.0, Category::Food),
];
for (expense in expenses) {
    io::println(expense.text());
}
const food = expenses.filter((e) => e.category == Category::Food).sumBy((e) => e.price);
io::println($"food: {food}");
```

It prints:

```text
* ramen      9.50
> train     24.00
! museum    12.00
* sushi     31.00
food: 40.5
```

- `Expense("ramen", 9.5, Category::Food)` makes an object: `init` receives the arguments and fills the fields, which the
  functions of the class (its *methods*) reach through `this`.
- `match` chooses by the value. Add `Shopping` to the enum and forget it in the `match`: the compiler tells you.
- The fields are private unless they are `public`.

## 8. When there is no answer

Sometimes there is nothing to give back: no such key, a text that is not a number. Ikizama puts it in the type. `int?` is an
`int` or `none`, and the compiler does not let you use it as an `int` before you have looked:

```ikizama
import io;

fun cheapest(prices : list<real>) : real? {
    if (prices.isEmpty()) {
        return none;
    }
    return prices.min();
}

const found = cheapest([12.0, 9.5]);
if (found != none) {
    io::println(found + 1.0); // here it is a real
}
io::println(cheapest([]) ?? 0.0); // `??`: the value, or another one instead of none
```

It prints:

```text
10.5
0
```

When something can go wrong and the reason matters, the function gives back an `error`. The one who calls it looks with
`is`, or passes the error on with `?`:

```ikizama
import io;

fun readPrice(text : string) : real | error {
    const price = text.trim().toRealOrNone();
    if (price is none) {
        return error($"`{text}` is not a price");
    }
    return price;
}

fun sum(texts : list<string>) : real | error {
    var total = 0.0;
    for (text in texts) {
        total += readPrice(text)?; // an error leaves the function here
    }
    return total;
}

for (line in ["9.5, 20", "9.5, a lot"]) {
    const total = sum(line.split(","));
    if (total is error) {
        io::println("wrong: " + total.message);
    }
    else {
        io::println(total);
    }
}
```

It prints:

```text
29.5
wrong: ` a lot` is not a price
```

The mistakes of the program itself, such as a position outside a list, stop it with a message that tells where it was.

## 9. Files and the command line

The expenses should stay after the program ends. This program adds one to a file, `ramen 9.5`, and shows them all; what
follows `--` on the command line goes to the program:

```ikizama
import fs;
import io;
import os;

const FILE = "trip.txt";

const arguments = os::args();
if (arguments.length() == 2) {
    const written = fs::appendFile(FILE, arguments[0] + " " + arguments[1] + "\n");
    if (written is error) {
        io::eprintln(written.message);
    }
}

const lines = fs::readLines(FILE);
if (lines is error) {
    io::eprintln(lines.message);
}
else {
    for (i, line in lines) {
        io::println($"{i + 1}. {line}");
    }
}
```

```text
$ ikizama-dev run --allow-read=trip.txt --allow-write=trip.txt trip.iki -- ramen 9.5
1. ramen 9.5
```

A program reaches the files only when who runs it says so, with `--allow-read` and `--allow-write`: without them `readLines`
gives back an error that explains it. In this way you can try a program written by someone else, or by an assistant, and
decide what it can touch. For options such as `--list` there is the library `args` ([stdlib.md](stdlib.md)).

## 10. More files, tests and a project

A program that grows is divided into files. What the others can use is marked `export`; `import` with a path takes it:

```text
// expenses.iki
export fun total(prices : list<real>) : real {
    return prices.sum();
}

// main.iki
import io;
import "expenses.iki";

io::println(expenses::total([9.5, 24.0]));
```

A **test** is a function that checks that another one does what you think, today and after every change:

```ikizama
fun total(prices : list<real>) : real {
    return prices.sum();
}

#[test]
fun addsThePrices() {
    assert(total([9.5, 24.0]) == 33.5);
}

#[test]
fun nothingCostsNothing() {
    assert(total([]) == 0.0);
}
```

```text
$ ikizama-dev test expenses.iki
```

If one is wrong you see the two values that were compared. To start with everything in its place, let the tool make a
**project**: a folder with a program, its tests and the file `project.iki` that describes them.

```text
$ ikizama-build init trip
$ cd trip
$ ikizama-build run
$ ikizama-build test
```

`ikizama-build package` makes one file that runs on a computer without Ikizama ([projects.md](projects.md)).

## 11. Where to go next

- [guide.md](guide.md): the whole language, a chapter for each topic; [`examples/tour.iki`](../examples/tour.iki) is the same tour
  in one program to run and change.
- [stdlib.md](stdlib.md): files, JSON, dates, regular expressions, the command line...
- [`examples/`](../examples/): programs of a page or two.
- [tools.md](tools.md): the debugger, the formatter (`ikizama-dev fmt`), where a program spends its time.
- [The GUI library](../../gui/docs/guide.md): applications with windows, in the same language.

If you come from another language, these are the first surprises:

| You write | In Ikizama |
|---|---|
| `print(x)`, `console.log(x)` | `io::println(x)`, after `import io;` |
| `let x = 1`, `int x = 1;` | `var x = 1;`, or `const x = 1;` when it does not change |
| `null`, `nil`, `None`, `undefined` | `none`, only where the type says so: `string?` |
| `x == null ? a : b` | `if (x == none) a else b`, or `x ?? b` |
| `else if` | `elif` |
| `1 + 1.5` | an error: `1.0 + 1.5`, or `n.toReal() + 1.5` |
| `throw`, `raise` | `return error("...")`, or `panic("...")` for a mistake of the program |
| `f"{x}"`, `` `${x}` `` | `$"{x}"` |
| `len(xs)`, `xs.append(x)` | `xs.length()`, `xs.push(x)` |
| `self`, `new Point()` | `this`, `Point()` |
