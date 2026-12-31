# The Ikizama language reference

The rules of the language, by topic: the grammar, what the compiler checks (with the codes of [errors.md](errors.md)) and
what a program does when it runs. To learn the language start from [getting-started.md](getting-started.md) and
[guide.md](guide.md); the functions of the libraries are in [stdlib.md](stdlib.md); what stays the same in the next
versions is in [compatibility.md](compatibility.md).

Notation: `→` defines a rule, `|` separates alternatives, `?` means optional, `*` zero or more
repetitions; quoted strings are literal tokens; what is between parentheses at the end of a line is a comment.

## Contents

- [Lexical structure](#lexical-structure): [Source text, names and comments](#source-text-names-and-comments), [Keywords](#keywords), [Numbers](#numbers), [Strings](#strings), [Multi-line strings](#multi-line-strings), [Raw strings](#raw-strings), [Bytes literals](#bytes-literals), [Interpolated strings](#interpolated-strings)
- [Programs and declarations](#programs-and-declarations): [The script and its value](#the-script-and-its-value), [Variables, constants and scopes](#variables-constants-and-scopes), [Modules](#modules), [Libraries](#libraries), [Namespaces](#namespaces), [`use`](#use), [Attributes](#attributes), [Examples in the documentation](#examples-in-the-documentation), [Tests](#tests)
- [Types](#types): [Basic types](#basic-types), [Int literals as reals](#int-literals-as-reals), [Bytes](#bytes), [Tuples](#tuples), [Unions](#unions), [Containers](#containers), [Enums](#enums), [Enums with data](#enums-with-data), [Type aliases](#type-aliases), [`typeof`](#typeof)
- [Functions](#functions): [Declarations and calls](#declarations-and-calls), [Default values and named arguments](#default-values-and-named-arguments), [Anonymous functions](#anonymous-functions), [Generic functions](#generic-functions)
- [Classes](#classes): [Static members and `const` fields](#static-members-and-const-fields), [Inheritance](#inheritance), [Printable, comparable and hashable classes](#printable-comparable-and-hashable-classes), [Arithmetic operators of classes](#arithmetic-operators-of-classes), [Generic classes](#generic-classes), [Classes that extend a class of the host](#classes-that-extend-a-class-of-the-host)
- [Expressions](#expressions): [Precedence](#precedence), [Operators](#operators), [`if` as an expression](#if-as-an-expression), [`match`](#match), [Optional values](#optional-values), [Methods of the basic types](#methods-of-the-basic-types)
- [Statements](#statements): [Loops](#loops), [Errors](#errors), [Generators](#generators)
- [Components](#components)
- [Runtime errors and limits](#runtime-errors-and-limits)

## Lexical structure

### Source text, names and comments

A source file is a text in UTF-8. Spaces and line breaks only separate the tokens. A name (`IDENTIFIER`) is made of ASCII
letters, digits and `_`, and does not start with a digit: `[A-Za-z_][A-Za-z0-9_]*`. Upper and lower case are different. A
name that starts with `_` is never reported as unused.

Comments start with `//` and end at the end of the line, or are between `/*` and `*/`, on any number of lines and
**nested**: `/* a /* b */ c */` is one comment, so code that holds a block comment can be commented out (a `/*` without its
`*/`: E0007). The `//` comments just before a declaration are its documentation (see [Examples in the
documentation](#examples-in-the-documentation)); a block comment never is.

### Keywords

These words cannot be names (of variables, constants, parameters, functions, classes, fields, methods, enum values,
namespaces, type aliases):

```
abstract and as bool break catch class const continue elif else enum export false finally for fun if import in
int is match namespace none or override panic private protected public real return static string super this true
try typename typeof use var while yield
```

The words reserved for a future version of the language cannot be names either, although they mean nothing yet:

```
async await defer impl interface macro module operator struct trait type where
```

They leave room for concurrency, interfaces and traits, scopes, operators, macros, types and modules in the next versions. A
statement that starts with a reserved word is skipped whole (E0100).

`list`, `map`, `set`, `deque`, `heap`, `generator`, `error` and `bytes` are not keywords: they are recognized by their place
(a type, a call), and can be names; so are the built-in functions `range` and `assert`. A reserved word can be a label
(`@async`).

### Numbers

`NUMBER` is an int or a real:

```
NUMBER   → DIGITS                                   (an int in base 10, without leading zeros: E0014)
         | ( "0x" | "0X" ) HEX_DIGITS               (base 16, `a`-`f` or `A`-`F`)
         | ( "0b" | "0B" ) BINARY_DIGITS
         | ( "0o" | "0O" ) OCTAL_DIGITS
         | DIGITS "." DIGITS ;                      (a real)
DIGITS   → DIGIT ( "_"? DIGIT )* ;                  (the same for the digits of the other bases)
```

A `_` between two digits has no meaning but to read them better (`1_000_000`, `0xff_ff`, `3.141_592`); elsewhere in a
number it is E0013. A digit out of the base is E0011, a prefix without digits E0012, an int above `9223372036854775807`
in any base E0003 (`0xffffffffffffffff` is not `-1`). After a `.` a number is the element of a tuple: only decimal
digits.

### Strings

A string is delimited by `'` or `"`, ends on the same line (E0002) and supports the escapes `\n`, `\r`, `\t`, `\\`, `\'`, `\"`
and `\u{...}`, a character by its code point in 1 to 6 hexadecimal digits (`"\u{1F600}"`; above `10FFFF` or a surrogate
`D800`-`DFFF`: E0006).

### Multi-line strings

Three quotes, `"""` or `'''`, open a string whose text starts on the next line (only
spaces after the opening quotes, E0008 otherwise) and ends at the line of the closing quotes, which are the first thing
on their line. The indentation of the closing line is removed from every line of the text, so the string is indented
with the code; a line with less indentation is E0008 (spaces and tabs must match), a line of spaces is empty. The line
break before the closing line is not in the text, and `\r\n` is `\n`. Escapes work as in the other strings, and a
backslash at the end of a line joins it to the next one (without the line break). Unterminated: E0002.

```
const help = """
    usage: tool <file>
      -v  verbose
    """;                       // "usage: tool <file>\n  -v  verbose"
```

### Raw strings

`r"..."` and `r'...'` have no escapes: a backslash is a backslash (`r"C:\dir\new"`,
`r"\d+\.\d*"`); a quote of the other kind goes in (`r'say "hi"'`). `r"""..."""` is a raw multi-line string,
`$r"..."` a raw interpolated one (its braces are still placeholders, `{{` and `}}`).

### Bytes literals

`b"..."` and `b'...'` (`b"""..."""` on several lines, like the strings) are values of
type `bytes`: their characters are ASCII (E0009 otherwise), each one a byte, with the escapes of the strings but
`\u{...}` (E0009) and with `\xNN`, a byte by its two hexadecimal digits (`b"GIF89a\x00\xff"`; E0010 otherwise).
There is no raw or interpolated form. `b` followed by anything else than a quote is a name.

### Interpolated strings

A string prefixed by `$` holds placeholders: `$"{name} has {hp} HP"`. A placeholder
is an expression between braces, of a `printable` type (see [Generic functions](#generic-functions): `none`, `bool`, `int`, `real`, `string`, an enum, by its name, a
list of them, ...; E0316 otherwise), shown as `io::println` shows it; `{{` and `}}` are braces in the text (a `}` alone is E0005). The expression can be any
expression, other interpolated strings included; the string ends on its line, also inside a placeholder (E0002;
`$"""..."""` is a multi-line interpolated string, each placeholder on one line). The
type is `string`; a string made only of constants is a constant (`const title = $"v{MAJOR}.{MINOR}";`).

After the expression, a `:` starts a **format specification**, checked by the compiler for the type of the value
(E0315):

```
spec  → ( fill? align )? "+"? "0"? width? ( "." precision )? kind? ;
align → "<" | ">" | "^" ;          (left, right, center; fill: any character, a space by default)
kind  → "x" | "X" | "b" | "o"      (int: hexadecimal, binary, octal)
      | "e" | "f" ;                (real: scientific, fixed)
```

Width and precision have at most 3 digits; widths count characters. Numbers are aligned on the right by default, the
other values on the left. `+` shows the sign of positive numbers, `0` pads a number with zeros after its sign (not
with an alignment). The precision is the number of decimals of a real (rounded, `{x:.2}`) and the maximum number of
characters of a string (`{name:.10}`); it does not apply to an int. Examples, with `n = 7`, `x = 3.14159`,
`name = "Hana"`:

| Placeholder | Text | Placeholder | Text |
|---|---|---|---|
| `{n:4}` | `   7` | `{x:.2}` | `3.14` |
| `{n:<4}` | `7   ` | `{x:8.3}` | `   3.142` |
| `{n:04}` | `0007` | `{x:+.1}` | `+3.1` |
| `{n:+}` | `+7` | `{x:.1e}` | `3.1e+00` |
| `{255:x}`, `{255:X}` | `ff`, `FF` | `{name:>6}` | `  Hana` |
| `{n:b}` | `111` | `{name:*^8}` | `**Hana**` |

The same specifications are used by `strings::format` for the templates that come from data (translations,
[stdlib.md](stdlib.md)).

## Programs and declarations

```
program        → importDecl* declaration* EOF ;
importDecl     → "import" ( STRING | IDENTIFIER ) ( "as" IDENTIFIER )? ";" ;  (a file, or a library)

declaration    → attribute* "export"? ( funDecl | varDecl | constDecl | namespaceDecl | classDecl | enumDecl | typeDecl )
                                                           ("export": top level only)
               | useDecl                                   (top level or namespace only)
               | statement ;

funDecl        → "fun" IDENTIFIER typeParameters? "(" parameters? ")" ( ":" type )? blockStmt ;
typeParameters → "<" typeParameter ( "," typeParameter )* ">" ;   (a generic function)
typeParameter  → IDENTIFIER ( ":" IDENTIFIER ( "+" IDENTIFIER )* )? ;   (the constraints, `equatable`, `ordered`, `key`, `printable`, `numeric`, `add`, `subtract`, `multiply`, `divide`, `remainder`, `negate`)
parameters     → parameter ( "," parameter )* ;            (at most 255)
parameter      → IDENTIFIER ":" type ( "=" expression )? ;   (a default value, only after the others)

varDecl        → "var" IDENTIFIER ":" type ( "=" expression )? ";"
               | "var" IDENTIFIER "=" expression ";"       (inferred type)
               | "var" pattern ( ":" type )? "=" expression ";" ;   (destructuring)
constDecl      → "const" ( IDENTIFIER | pattern ) ( ":" type )? "=" expression ";" ;
pattern        → "(" patternItem ( "," patternItem )+ ")" ;          (`(a, (b, _))`)
patternItem    → IDENTIFIER | pattern ;                    (`_` ignores the element)
namespaceDecl  → "namespace" IDENTIFIER "{" ( funDecl | varDecl | constDecl | namespaceDecl | useDecl | classDecl
                 | enumDecl | typeDecl )* "}" ;
typeDecl       → "typename" IDENTIFIER "=" type ";" ;      (a type alias)
enumDecl       → "enum" IDENTIFIER typeParameters? "{" enumValue ( "," enumValue )* ","? "}" ;  (top level or namespace; a generic enum with data)
enumValue      → attribute* IDENTIFIER ( "=" "-"? NUMBER     (an int)
                 | "(" type ( "," type )* ","? ")"           (a variant with fields by position)
                 | "{" field ( "," field )* ","? "}" )? ;    (a variant with fields by name)
field          → IDENTIFIER ":" type ;
classDecl      → "abstract"? "class" IDENTIFIER typeParameters? ( ":" classType )? "{" member* "}" ;  (top level or namespace; a generic class)
classType      → qualifiedName typeArguments? ;
typeArguments  → "<" type ( "," type )* ">" ;              (`Box<int>`)
member         → attribute* modifier* ( fieldDecl | funDecl | abstractDecl ) ;
modifier       → "public" | "protected" | "private" | "override" | "abstract" | "static" ;   (each at most once)
fieldDecl      → "var" IDENTIFIER ":" type ( "=" expression )? ";"
               | "const" IDENTIFIER ":" type ( "=" expression )? ";"     (without a value, assigned by `init`)
               | "var" IDENTIFIER "=" expression ";"                    (after `static` only)
               | "const" IDENTIFIER ( ":" type )? "=" expression ";" ;  (after `static` only)
abstractDecl   → "fun" IDENTIFIER "(" parameters? ")" ( ":" type )? ";" ;          (after `abstract`)
useDecl        → "use" IDENTIFIER ( "::" IDENTIFIER )+ ( "as" IDENTIFIER )? ";" ;
qualifiedName  → IDENTIFIER ( "::" IDENTIFIER )* ;
attribute      → "#[" qualifiedName ( "(" ( argument ( "," argument )* )? ")" )? "]" ;   (qualified: of a module of the host)
argument       → ( IDENTIFIER "=" )? ( IDENTIFIER | STRING | NUMBER | "true" | "false" ) ;
```

### The script and its value

A program is a file run from top to bottom. An expression statement discards its value; if it is the last top-level statement of
the script, its value is the value of the script. Functions return only through `return`; without
`return` they return `none`. A top-level `return` is allowed with a value of any type and ends the script.

### Variables, constants and scopes

- **Variables.** `var` declares a variable, with its type written or inferred from its value. Without a value it starts with the
  default of its type ([Basic types](#basic-types)); a type without a default needs a value (E0205).
- **Constants.** `const` declares an immutable binding, always initialized, with the same scope rules
  as variables. The value may be computed at run time (`const r = f(x);`); when it is known at compile time
  (an expression of literals and other such constants) every use is replaced by the value, so an
  expression of constants that fails (`1 / zero` with `const zero = 0`) is a compile error.
- **Names.** Variables, constants, parameters and functions share one namespace; a redefinition in the same
  scope is an error, the innermost declaration shadows the outer ones. The parameters and the body of a
  function are the same scope. The variable declared in the initializer of a `for` is visible only in
  the loop.

### Modules

Every file is a module with its own scope. `import "util/geo.iki";` (path relative to the
importing file, `..` allowed) makes the module available as `geo` (the file name, which must then be a valid
name: E0213) or, with `import "util/geo.iki" as g;`, as `g`; its members are used as `geo::area(...)`. Rules:

- the imports come first in the file (E0111); a missing file is E0210, a cycle of imports E0211;
- only the declarations marked `export` (at the top level of the module, E0112) are visible to the importing
  modules (E0212 otherwise); exporting a namespace exports all its members;
- a module runs once, before the modules that import it (in the order of the imports, depth first), however many
  modules import it: they share its variables;
- the name of an imported module is a namespace of the importing module (it conflicts with a variable or a
  function of the same name, E0201);
- the whole program is compiled into one `.ikb` file; the names are resolved at compile time.

### Libraries

`import io;` (a name without quotes) imports a library of the native standard library (catalog
in [stdlib.md](stdlib.md)): `io`, `fs`, `os`, `math`, `strings`, ...; an application that embeds the VM can add its own. Its
functions are used as `io::println(...)`; `import io as out;` gives it another name. A name that is not a native
library is a **compiled library** (a `.ikl` file found in the search path: [libraries.md](libraries.md)), whose
exported names and classes are used the same way (`geo::area(...)`, `geo::Point(...)`). An unknown library is E0214.
The classes of a native library (classes of the host) can have properties, read and assigned like fields
(`r.width = 100`; a read-only one is E0251), and a base class of the host (`ui::Rectangle` is a `ui::Item`); a native
library can declare enums (`ui::Align::Center`), used like the enums of the program. A class of the host can be
generic (`ui::Property<int>`, inferred from its constructor: `ui::Property(0)`), with generic bases
(`ui::IntModel : ui::ListModel<int>`), written and used like the generic classes of the program. A class of the
program can extend a class of the host that has a constructor (`class Counter : ui::Item { ... }`, see
[Classes that extend a class of the host](#classes-that-extend-a-class-of-the-host)).
Printing is done by `io::print` and `io::println` (there is no `print` statement). A library function can have
several **overloads** (functions with the same name and different parameter types, like `math::abs(int) -> int` and
`math::abs(real) -> real`): a call chooses the one whose parameters are the types of the arguments (E0307 when there
is none); used as a value, the only overload or the one of the expected type (the declared type of the variable, the
type of the parameter, the return type) is chosen, otherwise E0308: `var f : (int) -> none = io::println;`.

### Namespaces

A namespace groups declarations under a name: `namespace geo { fun area(...) ... }`, used
as `geo::area(...)` from outside and as `area(...)` inside (and inside the namespaces nested in it). Rules:

- only at the top level of the script or in another namespace (E0109), and only declarations (and `use`) in it
  (E0110):
  its members live as long as the script, like the top-level variables;
- a namespace can be reopened: `namespace geo { ... }` again adds members to the same namespace;
- inside a namespace a name is looked up in the namespace, then in the enclosing namespaces, then at the top
  level; a local variable shadows them all. The top-level `x` and `geo::x` are different names;
- a namespace is a name of its scope like variables and functions (`var geo` and `namespace geo` in the same
  scope conflict, E0201) but it is not a value (E0209); `x::y` needs a namespace `x` (E0208) with a member `y`
  (E0207);
- the functions of all the namespaces are hoisted together with those of the top level: they can call each
  other in any order (mutual recursion across namespaces), with the same check on the captured variables (E0203).

### `use`

`use a::b;` declares `b` as another name of the member `a::b` of a namespace, of an imported module
(only its exported members) or of a library; `use a::b as c;` names it `c`. Rules:

- only at the top level of a file or in a namespace (E0113), after the imports;
- the name belongs to the scope of the `use` (it conflicts with the other names of the scope, E0201); in a
  namespace it is a member of the namespace;
- like the functions, the name is declared when the scope starts (a function can use it before the `use`); the
  target must exist at the point of the `use`: a function or a namespace anywhere, a variable or a constant only
  when declared before;
- the alias and the target are the same thing: assigning a variable through its alias changes the variable.

### Attributes

`#[name]` or `#[name(arguments)]` before a declaration tells the compiler something about it,
without a keyword: ``#[deprecated("use `area`")] fun surface(...)``. One or more, each on its own or on the line of the
declaration, before `export` and the modifiers of a member. The arguments are names and literals, alone (in the order
of the parameters of the attribute) or as `name = value`. The parser accepts any name; the compiler knows the
attributes below, and reports an unknown one (E0242, with "did you mean"), one in a place it does not apply to (E0243:
an attribute before a statement that declares nothing, a namespace, a `use`), wrong arguments (E0244) and an attribute
written twice (E0245). There are no attributes defined by the programs. `#` alone is not a token. A native
module of the application that embeds the VM can declare attributes ([embedding.md](embedding.md)), written qualified
by the name of its import where it is imported (`import ui;` then `#[ui::preview(300, title = "Main")]`), checked the
same way; their arguments can also be ints, numbers and `true`/`false`, and some can be required. The attributes of
the language are never qualified.

| Attribute | Before | Arguments |
|---|---|---|
| `#[deprecated]` | a function, a method, a class, a field, an enum, a value of an enum, a variable, a constant, a type alias | `note` (a string, also without its name), `since` (a string): ``#[deprecated(note = "use `area`", since = "1.2")]`` |
| `#[derive]` | a class | one or more of `equatable`, `ordered`, `key`, `printable`, `json`, each once: `#[derive(equatable, key)]` |
| `#[implements]` | a class | the same: `#[implements(printable)]` |
| `#[test]` | a function at the top level or in a namespace | `name` (a string, also without its name): `#[test("adds two numbers")]` |
| `#[container]` | a component of a `.ikui` file ([ikui.md](../../gui/docs/ikui.md#containers)) | `id` (a name): the object of its tree that holds the ones written in its instances, `#[container(content)]` |
| `#[input]` | a property of a component ([ikui.md](../../gui/docs/ikui.md#the-values-that-the-user-changes)) | none |

A **deprecated** declaration still works, but every use of it is a warning (W0009, with the note), also the uses that
come before the declaration and those in the programs that import it from a module or from a compiled library (the
`.ikl` keeps the deprecations); the uses inside the declaration itself (a recursive call, the methods of a deprecated
class) are not. A deprecated enum or class is reported also before `::` (`Color::Red`).

### Examples in the documentation

The code between two lines of three backquotes in the documentation of a
declaration is an example: `ikizama-dev test` compiles it and runs it ([tools.md](tools.md)), and the editors show it as
code. The opening line is ```` ``` ```` or ```` ```ikizama ````, followed by `no-run` for code that is only compiled; a block
of any other language (```` ```text ````) is not an example.

```ikizama
// The area of a rectangle.
// ```
// import io;
// geometry::area(2.0, 3.0); // => 6.0
// io::println(geometry::area(1.0, 1.5)); // prints: 1.5
// ```
export fun area(w : real, h : real) : real {
    return w * h;
}
```

- An example is a program of its own, next to the documented file, which it **imports without writing it**: the names are
  the ones that another module sees (`geometry::area` in `geometry.iki`), so they must be exported. A file whose name is not a
  valid module name has it with `_` in the place of the other characters (`my-file.iki`: `my_file`); an example that
  imports its file itself (`import "geometry.iki" as g;`) gives it the name it wants. The other libraries are imported
  as in any program.
- `// => value` after an expression (a statement that starts its line, on any number of lines) says what it gives:
  `value` is an expression too, compared with `==`, so its type is checked.
- `// prints: text` is a line that the example prints. When there is one, the lines are the whole output, in order (the
  spaces at the end of a line do not count).
- For the language these are comments like the others: a program with wrong examples compiles.

### Tests

- **`assert(condition)`** and **`assert(condition, message)`** (a `bool` and a `string`, named `condition` and `message`)
  is a built-in function, not a keyword: a declaration named `assert` hides it, and it is not a value (`const f = assert;`
  is E0200). When the condition is false it stops with the runtime error E0527, which a `catch` can catch; the message
  is computed only then. The message of the error quotes the condition as it is written (on one line), adds the message
  given, and for a comparison (`==`, `!=`, `<`, `<=`, `>`, `>=`, `===`, `!==`) of printable values not folded to a constant
  shows the two values (strings between quotes): `` assertion `total(xs) == 10` failed: the sum``, then `  left: 6` and
  `  right: 10`. The operands are computed once.
- **`#[test]`** marks a function as a test: declared at the top level or in a namespace, without parameters or type
  parameters, returning `none` or `error?` (E0253 otherwise). It is an ordinary function (never reported as unused): a
  run of the program does not call it. The test runner (`ikizama-dev test`, [tools.md](tools.md); `Vm::runTests()` of
  the embedding API) runs the top-level code of the file, then each test of the file (not the ones of the modules it
  imports), in the order of their declarations, in the same program: a test passes when it returns (without an error),
  fails with E0527 (an assertion, `test::snapshot`, `test::fail`), and is an error with any other runtime error or an
  error returned.
- The module **`test`** ([stdlib.md](stdlib.md)): `test::snapshot(name, value)` compares the text of a printable value
  with the file `<file>.snapshots/<name>.txt` next to the test file (E0527 with the difference when it differs or is
  new; `ikizama-dev test --bless` writes it), only under the test runner (E0528 otherwise); `test::fail(message)`.

## Types

```
type           → member ( "|" member )* ;                  (a union)
member         → atom "?"* ;                               (`T?` is `T | none`)
atom           → "none" | "bool" | "int" | "real" | "string"
               | "error"                                   (the built-in type of the errors)
               | "bytes"                                   (binary data, see below)
               | functionType
               | "list" "<" type ">" | "map" "<" type "," type ">"
               | "generator" "<" type ">"                  (the values of a generator function)
               | qualifiedName                             (a class, an enum, a variant of an enum with
                                                            data, a type alias, or a type parameter)
               | qualifiedName typeArguments               (a generic class or enum with its type arguments, `Box<int>`)
               | qualifiedName typeArguments "::" IDENTIFIER   (a variant of a generic enum, `Option<int>::Some`)
               | "(" type ")"                             (a parenthesized type: `((int) -> none) | string`)
               | "(" type ( "," type )+ ")" ;             (a tuple, `(int, string)`: no `->` after it)
functionType   → "(" ( type ( "," type )* )? ")" "->" type ;
```

`->` is right-associative: `(int) -> (int) -> int` is a function that returns a function. A function
type used as a parameter must be parenthesized: `((int) -> int) -> (int) -> int`.

### Basic types

| Type | Values | Default |
|---|---|---|
| `none` | only `none` | `none` |
| `bool` | `true`, `false` | `false` |
| `int` | the signed integers of 64 bits | `0` |
| `real` | the floating point numbers of 64 bits (IEEE 754) | `0.0` |
| `string` | an immutable text in Unicode, measured in characters (code points) | `""` |
| `bytes` | an immutable sequence of bytes | `b""` |

A container starts empty and a union with `none` as `none`; the classes, the enums, the tuples, the functions, `error`,
`generator<T>` and the type parameters have no default. There are no implicit conversions between types.

### Int literals as reals

An int literal, also negative (`-1`), between parentheses or in another base, is a
`real` where the expected type is `real`, or a union with `real` and without `int` (`real?`): a declaration with its type,
an assignment, a field or a property, an argument, a default value, a `return` or `yield`, the elements of a list, map,
set or tuple, the values of an `if`, a `match` and of `??`, the body of an anonymous function. In a list or a call whose
type is not written, the elements and arguments before give the type (`[0.5, 1]` is a `list<real>`; `[1, 0.5]` is
E0300). It is only the literal: an int value, an expression (`1 + 2`) and the operand of an operator (`r * 2`: E0302,
write `r * 2.0`) are not converted, nor is a pattern of a `match`. A native function with several overloads takes the
exact one first (`math::abs(-5)` is an int), else the only one that fits with the literals as reals
(`math::max(1, 0.5)`); a type parameter inferred from an int literal is `int`. A literal that has no exact `real` (above
2^53) is E0351.

### Bytes

`bytes` is an immutable sequence of bytes (binary data: the contents of a file, a hash, an encoding),
made by a literal `b"..."`, by `s.toBytes()` (the text in UTF-8) and by the module `bytes` ([stdlib.md](stdlib.md#bytes)).
Like `error`, `bytes` is not a keyword: it names the type where a type is written, and a pattern `bytes` of a `match`
tests it. Rules:

- `b[i]` is the byte at the position `i`, an `int` from 0 to 255 (outside of the bytes: E0509); it is never assigned
  (E0202: bytes are values like strings); `for (x in b)` gives the bytes, `for (i, x in b)` with their positions;
- `==`, `!=`, `<`, `<=`, `>`, `>=` compare the bytes one by one (as unsigned numbers, a shorter prefix first), `+` joins
  two bytes values; there is no conversion from or to `string` (`"a" + b"b"` and `b"a" == "a"`: E0302): `s.toBytes()`
  and `b.toText()` (`string | error`, E0517 when the bytes are not UTF-8) convert;
- `bytes` is `equatable`, `ordered`, `key` (keys of maps, elements of sets) and `printable`: `println(b)` and `$"{b}"`
  write their literal, `b"GIF\x00"`; a variable of type `bytes` declared without a value is empty (`b""`);
- the methods are the functions of the module `bytes` that take bytes first (`b.slice(0, 4)` is `bytes::slice(b, 0, 4)`,
  like the methods of the strings).

### Tuples

`(int, string)` is the type of an immutable value of two or more elements, made by `(1, "a")` (a
single element is not a tuple: `(x)` is `x`, `(x,)` is E0124). The elements are read with `t.0`, `t.1`... (a number,
checked by the compiler: E0216 out of the tuple; `t.0.1` is the element 1 of the element 0), never assigned (E0202:
make another tuple). Rules:

- a tuple is assignable to a tuple with as many elements whose elements take its elements (`(int, string)` is a
  `(int?, string)`: tuples are immutable, unlike lists); a variable of a tuple type has no default value (E0205);
- `==` and `!=` compare the elements (when they can be compared: not functions); `<`, `<=`, `>`, `>=` the first
  element that differs (when the elements are ordered: no unions); the constraints `equatable`, `ordered`, `key` and
  `printable` hold when every element satisfies them, so a tuple of keys is a key of a map (`map<(int, int), string>`)
  and a printable tuple is printed and interpolated as `(1, "a")` (the strings inside a value are written as literals);
- in a union, two tuples are told apart by their number of elements or by an element that is told apart (E0317 when
  a type parameter makes them the same);
- **destructuring**: `const (q, r) = divmod(7, 2);`, `var (a, (b, _)) = ...;` (one name per element, E0340; `_`
  ignores one; nested), `for ((name, age) in people)`, `for (i, (a, b) in pairs)`, `for (k, (x, y) in map)`;
  `(a, b) = (b, a);` assigns existing variables (only variables and `_`, E0125; the value of the expression is the
  tuple, evaluated before any assignment).

### Unions

`int | string` is the type of a value that is an `int` or a `string`; `string?` is `string | none`
(an optional value). A union is normalized: the order does not matter, a type repeated (or reached through an alias) is
one member, a union in a union is flattened. Rules:

- a value of a member type, or of a union of some of the members, can be stored where the union is expected
  (`var x : int | none = 5;`, an `int` argument for an `int?` parameter); the containers and the function types are
  not covariant (`list<int>` is not a `list<int | string>`). A variable of a union with `none` starts as `none`;
- the members are told apart at run time: the values of an enum carry their enum (`int | Color`, `Color | Size`),
  a list, a map or a function takes its type when it goes into a union with others of its kind (`list<int> |
  list<string>`, `((int) -> int) | ((string) -> int)`, also when it was made by a generic function); classes are always
  distinct; an instance of a generic class or a value of a generic enum takes its type when it goes into a
  union with other types of its class or enum (`Box<int> | Box<string>`, `Option<int> | Option<string>`; see "Generic
  classes"). Only two types of which one mentions a type parameter cannot be (E0317: `list<T> | list<int>`, `T` can be
  `int`). `==` between an int and the value of an enum in a union is `false`;
- **`x is T`** (a `bool`) tests the type of the value of a union: `x` must be of a union type (E0318; or of a
  class, `T` a subclass), `T` one of its
  members or a union of some of them (E0319);
- **narrowing**: where a condition with `is` holds, the variable has the narrowed type: in the branch of `if (x is int)`
  `x` is an `int`, in the `else` (and in the following `elif`) the rest of the union; also `x == none` and `x != none`,
  `!`, the right operand of `and` (where the left one is true) and of `or` (where it is false), the body of `while`, and
  the code after an `if` whose branches all end with `return`, `break` or `continue`
  (`if (x is none) { return; }`). Only the variables, parameters and constants of the current function are
  narrowed; an assignment ends the narrowing (and so does a loop that assigns the variable), and a variable assigned
  by a function that does not declare it (a variable of the script assigned by a function, a captured variable) is
  never narrowed, since a call could change it;
- on a union not narrowed only `==` and `!=` with a type in common are allowed (`x == none`); the other operators need
  the narrowing (E0302). An interpolated string, `io::print`, `io::println` and `strings::toString` show a union of `none`, `bool`, `int`, `real` and `string` by the type of its value (not a union with an enum, which is an `int` at run time);
- `typeof(x)` of a union evaluates `x` and gives the type of its value (`"int"`), see [`typeof`](#typeof).

### Containers

`list<T>`, `map<K, V>`, `set<T>`, `deque<T>` and `heap<T>` are built-in containers (not classes, for the speed of their instructions):

- literals `[1, 2, 3]`, `{"a": 1, "b": 2}` and `{1, 2}` for a set (no `:` after its first element; `{}` is an empty
  map, or an empty set where a set and no map is expected). A list literal makes a deque or a heap where one is
  expected (`const q : deque<int> = [1, 2];`). Their type comes from the elements or, when the literal is empty or the
  elements need it, from the type where the value goes (`var names : list<string> = [];`, E0310 otherwise); all the
  elements, keys and values have one type (E0300);
- the keys of a map and the elements of a set are `int`, `string`, `bool`, enums, tuples of them, classes declared
  `key` or a `T : key` (E0311); the elements of a heap are `ordered` (E0349): a heap gives its smallest element
  first (a min-heap);
- `c[i]` reads an element of a list or a deque (an `int` from 0, E0509 out of range) or the value of a key of a map
  (E0510 when the key is absent); `c[i] = v` assigns it (for a map, adds the key when it is new). A set, a heap and the
  other values cannot be indexed (E0312);
- methods, only called (E0313), with names for their parameters (catalog in [stdlib.md](stdlib.md)): lists `length()`,
  `push(value)`, `pop()`, `insert(index, value)`, `removeAt(index)`, `contains(value)`, `indexOf(value)`, `clear()`;
  maps `length()`, `contains(key)`, `get(key, default)`, `getOrInsert(key, default)`, `remove(key)`, `keys()`,
  `values()`, `clear()`; sets `length()`, `contains(value)`, `add(value)`, `remove(value)`, `union(other)`,
  `intersection(other)`, `difference(other)`, `toList()`, `clear()`; deques `length()`, `push(value)`, `pop()`,
  `pushFront(value)`, `popFront()`, `contains(value)`, `clear()`; heaps `length()`, `push(value)`, `pop()`, `peek()`,
  `toList()` (sorted), `clear()`; all of them `isEmpty()` and `copy()`; lists and deques `pushAll(values)`,
  `remove(value)`; lists `lastIndexOf(value)`, `binarySearch(value)`, `insertionIndex(value)`, `fill(value)`,
  `swap(i, j)`; maps `getOrNone(key)`, `setAll(other)`; sets `addAll(values)`, `symmetricDifference(other)`,
  `isSubsetOf(other)`, `isDisjoint(other)`; deques `peek()`, `peekFront()`, `toList()`;
- The collection functions, methods too: lists `sort(compare = ascending)`, `sortBy(key)`, `sorted(...)`,
  `sortedBy(key)`, `reverse()`, `reversed()`, `slice(start, end = length())`, `map(transform)`, `filter(predicate)`,
  `reduce(initial, combine)`, `any`, `all`, `count`, `find`, `findIndex(predicate)`, `min()`, `max()`, `sum()`,
  `join(separator)`, `counts()`; deques the same but `sort`, `sortBy` and `slice`; sets the ones that do not depend on
  positions (`map`, `filter`, `reduce`, `any`, `all`, `count`, `find`, `sorted`, `sortedBy`, `min`, `max`, `sum`,
  `join`); maps `sortedKeys()`, `items()`. `map`, `reduce` and `sortBy` are generic (`xs.map<string>(f)`); the elements
  must be `ordered` for `sort()` without a function, `min`, `max`, `sortedKeys`, `printable` for `join`, `key` for
  `counts`, `int` or `real` for `sum` (E0324). The functions are called as ordinary calls by loops that the compiler
  writes; the container must not change length meanwhile (E0511). Lists, deques and sets also `first()`, `last()`,
  `take(count)`, `drop(count)`, `takeWhile`, `dropWhile`, `removeIf(predicate)`, `flatMap(transform)`, `groupBy(key)`,
  `partition(predicate)`, `minBy(key)`, `maxBy(key)`, `sumBy(value)`, `average()`; lists and deques `distinct()`,
  `distinctBy(key)`, `toSet()`; lists `zip(other)`, `chunked(size)`, `windowed(size, step = 1)`, and `flatten()` when
  their elements are lists, `toMap()` when they are pairs; maps `mapValues(transform)`, `filter(predicate)` and
  `removeIf(predicate)`, whose function takes the key and the value;
- they are values by reference, like instances: `===` compares the identity; `==` and `!=` compare the content of
  two containers of the same type when their elements are `equatable`: lists and deques element by element, maps and
  sets whatever their order (a heap is never `equatable`: E0302). A variable or a field of a container type without a
  value starts with an empty container;
- a map and a set keep their keys and elements in the order in which they were added;
- `for (x in list)` goes over the elements (also of a set or a deque), `for (i, x in list)` with their position; `for
  (k in map)` over the keys, `for (k, v in map)` with their values. The variables are new in each iteration (closures
  keep their values); `break`, `continue`, labels and `else` work as in the other loops; adding or removing elements
  during the loop stops the program (E0511), assigning `list[i]` does not. A heap (its order is not the one of its
  elements: `toList()`) and anything else cannot be iterated (E0314);
- A list, a map, a set or a deque is `printable` when its elements (the keys and the values) are, so it is
  printed and interpolated, always on one line: `[1, 2]`, `{"a": 1}`, `{1, 2}`, a deque like a list. The strings inside
  it are written as literals (`["a, b", "c"]`; a string alone as it is), as inside a tuple, an enum with data and the
  `toString` of `#[derive(printable)]`; a value inside itself is `[...]`, `{...}`, `Node(...)`, as one more than 500
  levels deep. A heap is not `printable` (its order is not the one of its elements: print its `toList()`).

### Enums

`enum Color { Red, Green = 5, Blue }` declares a type whose values are `Color::Red`, `Color::Green`
and `Color::Blue`. Rules:

- at the top level of a file or in a namespace (E0117), `export` like a class; usable before the declaration;
- every value is an `int`: the one written after `=` (a literal, possibly negative), else the previous one plus 1 (the
  first is 0): Red is 0, Green 5, Blue 6. Names and values are all different (E0201, E0227);
- an enum is a **nominal** type: `Color` is not `int` nor another enum. The values of one enum are compared with
  `==`, `!=` and, by their ints, `<`, `<=`, `>`, `>=` (E0302 with another type); no other operator. A value of an enum
  can be a map key;
- the text of a value is its qualified name, `Color::Red`: `io::println(c)`, `$"{c}"` (with the format specifications
  of the strings) and the functions of the libraries that print a value (`io::print`, `io::println`, `strings::toString`; not
  the other functions that take a `string`, `strings::length(c)` is E0300) show it. `string + c` is not allowed (  use `$"..."`);
- the methods of a value: `c.toInt()` (its int), `c.name()` (`"Red"`), `c.toString()` (`"Color::Red"`); the functions of
  the enum: `Color::values()` (a `list<Color>` in the order of the declaration: `for (c in Color::values())`) and
  `Color::fromInt(i)` (the value whose int is `i`, a runtime error E0505 when there is none). They are only called
  (E0313);
- a variable or a field of an enum type has no default value: it is initialized.

In the VM a value of an enum is its int (no object); the names are known through the `Enum` instruction
([bytecode-format.md](bytecode-format.md)). An application that embeds the VM sees the int.

### Enums with data

When a value of an enum has data, every value of the enum is a *variant*, with or without
fields: `enum Shape { Empty, Circle(real), Rect { width : real, height : real } }`. Rules:

- the fields of a variant are written by position (`Circle(real)`) or by name (`Rect { width : real }`), at least one
  (E0126), at most 255 (E0102), the names all different (E0201); the variants have no int (`= value` is E0246) and the
  enum has no `values()` nor `fromInt()`. A field can be of the enum itself (`enum Tree { Leaf, Node(Tree, int, Tree) }`);
- a value is made by calling the variant with its fields, `Shape::Circle(1.5)`, by name too when they have names
  (`Shape::Rect(width: 2.0, height: 3.0)`, in any order: the arguments are evaluated in the order in which they are
  written); a variant without data is a value, `Shape::Empty`. A variant with data is only called (E0313). The value is
  of the type of the enum, `Shape`;
- every variant is also a type, `Shape::Circle`, written like the other types: a value of a variant is a value of the
  enum (`Shape::Circle` is assignable to `Shape`, not the other way round);
- `is` tells the variant of a value (`s is Shape::Circle`, E0319 for a variant of another enum) and narrows the variable
  like the unions: in the branch `s` is a `Shape::Circle`, after `else` the variants left (`Shape::Empty |
  Shape::Rect`; one variant when one is left). In a union with other types, `x is Shape` is true for every variant;
- the fields of a variant are read after the narrowing: `s.0` (by position), `s.width` (by name); a field of the enum is
  E0216, with the variants that have it. The values are immutable: a field cannot be assigned (E0202);
- the methods of a value: `s.name()` (`"Circle"`) and, when its fields are printable, `s.toString()`; they are only
  called (E0313). A field named `name` or `toString` hides the method;
- `==` and `!=` compare the variant, then the fields one by one (when every field is `equatable`); no order. The
  constraints `equatable`, `key` (the keys of a map) and `printable` hold when every field of every variant has them;
- the text of a value is written like its declaration: `Shape::Empty`, `Shape::Circle(1.5)`,
  `Shape::Rect { width: 2, height: 3 }` (the fields as `io::println` writes them);
- **generic enums**: `enum Option<T> { None, Some(T) }`, `enum Result<T, E : printable> { ... }`: type parameters
  (with constraints) for the types of the fields, only for an enum with data (E0348). The enum is named with its type
  arguments, `Option<int>` (E0325, E0324), its variants too (`Option<int>::Some`); a variant with data is a generic
  function, `Option::Some(1)` an `Option<int>` (the expected type first: the type arguments are invariant), a variant
  without data takes them from the expected type, `const n : Option<int> = Option::None;` (E0322 without one), also on
  the right of `==` and `!=`. `is`, the patterns of `match` and the fields take the type arguments of the value
  (`o is Option::Some` with `o : Option<int>` narrows to `Option<int>::Some`, whose `o.0` is an `int`). Erased, but a
  value takes its type when it goes into a union with other types of its enum: `Option<int> | Option<string>`
  is tested with the type arguments written, `o is Option<int>::Some`, `Option<string>::Some(s) => ...` (E0325 without
  them); a variant without data needs one of the types (`const n : Option<int> = Option::None;`, E0322 where the
  expected type has several).

In the VM the value of an enum with data is an immutable object (the one of the tuples) with its enum, its variant
and its fields; the values of a variant without data are made once. The `Variant` instruction makes them, with the
names of the enum, of its variants and of their fields in its descriptor ([bytecode-format.md](bytecode-format.md)).
An application that embeds the VM sees an opaque value, which it can give back to the program.

### Type aliases

`typename Callback = (int) -> none;` gives another name to a type. An alias is the type it
names, interchangeable with it everywhere (`var f : Callback = show;` with `fun show(x : int)`); the messages show the
alias as written (`expected `Callback`, found `int``). Rules:

- at the top level of a file, in a namespace (`geo::Coordinates`) or in a block; it is a name of its scope (it
  conflicts with the other names of the scope, E0201). An alias of the top level or of a namespace can be used before
  its declaration (like the classes); an alias of a block is visible in the whole block;
- an alias can name any type, other aliases included, but not itself (E0226: `typename Tree = list<Tree>;`, also
  through other aliases; a recursive structure is a class whose fields are of the class);
- `export typename` makes it visible to the modules that import the file (`hero::Party`). The compiled libraries
  (`.ikl`) do not export their aliases: their functions show the types the aliases name;
- an alias is not a value (E0225), and the constructor of a class is called through the name of the class.

### `typeof`

`typeof(expression)` is the type of the expression as a `string`, known to the compiler: the
structure of the type without the aliases (`"int"`, `"list<string>"`, `"(int) -> none"`, the name of a class). It is a
constant and the expression is not evaluated (like `sizeof` in C): `typeof(make())` does not call `make`. For an
expression of a union type the expression is evaluated and `typeof` gives the type of its value, one of the
members (`"string"` for a `string?` that holds a string).

## Functions

### Declarations and calls

- **Return.** In a function whose return type is not `none`, every path must end with
  `return <value>` of the declared type. The analysis is conservative: a block returns if one of its
  statements returns, an `if` only if it has an `else` and all its branches return (its conditions are
  not evaluated), a loop only when it has no `break` and it never ends (its condition is always `true`) or
  its `else` returns; a nested function does not count for the enclosing one. In a `none` function `return;`
  and `return none;` are allowed, `return <value>` of another type is not. A top-level `return` is allowed with a value of any type and ends the script.
- **Function hoisting.** A function is visible in the whole block where it is declared: it can be
  called before its declaration and the functions of a block can be mutually recursive. A function
  that captures variables of the same block can be used only after the declaration of the last of
  them, also indirectly (through the functions of the block it uses):
  `f(); var x = 1; fun f() { io::println(x); }` is a compile error. The check is conservative: a reference
  inside a function nested in a statement of the block counts as a use, even if that function is not
  called right away.
- **Closures.** A function captures variables by reference (it sees later changes) and the capture
  outlives the block or function that declares them. In loops every iteration has its own variables,
  including the one declared in the initializer of a `for`: closures created in different iterations
  see different values.
- **Calls.** The callee can be any expression of function type (`makeAdder(1)(2)`, `((x : int) => x)(1)`); the number
  and the types of the arguments must match the type.

Without `: type` the return type of a function is `none`.

### Default values and named arguments

A parameter can have a default value, `fun greet(name : string,
greeting : string = "hi", times : int = 1)`, and a call can name its arguments, `greet("Ana", times: 2)`. Rules:

- the parameters with a default value come after the other ones (E0122); a default value is any expression of the type
  of the parameter (E0300), computed **at each call** that leaves the argument out, by the function itself: it sees
  the parameters before it (`fun range(start : int, end : int = start + 10)`), the names around the declaration
  (globals, captured locals, `this` in a method), and `[]` is a new list every time;
- the named arguments come after the positional ones (E0121) and are in any order; any parameter can be named; an
  unknown name (E0333, with "did you mean"), a parameter given twice (E0334) and a parameter without a value (E0335) are
  errors, as a wrong number of positional arguments (E0304: "at least", "at most"). The arguments are evaluated in
  the order in which they are written, also when the names put them in another order;
- the **function types** know neither names nor default values: a function used as a value (`const g = greet;`) is
  called with every argument, in order (E0336 for a name); an anonymous function cannot have default values (E0123);
- **methods**: `init` can have default values (`Point(y: 4)`); an **override** has the default values of the method it
  overrides and cannot declare its own (E0337), but its own parameter names (the names of a call are the ones of the
  declaration of the type of the object); `super.m(...)` must give every argument (E0338; `super.init(...)` can leave
  them out, and is implicit when every parameter of the base `init` has a default value); a subclass without `init`
  gets the parameters of the base `init` with their default values (not the ones of a class of a compiled library,
  which has only their names: they are required then); an abstract method can have default values;
- the **library functions** have names and default values too (`strings::find(text, needle, from : int = 0)`, named
  `strings::find(needle: "b", text: t)`), also the ones of a compiled library (in its `.ikl`) and of the host;
- the call tells the function which arguments it left out in 32 bits: a parameter with a default value must be one of
  the first 32 (E0339; `this` counts for a method).

### Anonymous functions

A function written as a value: `fun (x : int) : int { return x * 2; }`, with a block
like a declaration, or `(x : int) => x * 2`, whose body is a value. They are closures like the nested functions (the
captures are by reference, see Closures) and their name in the stack traces is `<lambda>`.

- The **types of the parameters** can be left out where a function type is expected: the argument of a parameter of
  a function type (`apply(5, (x) => x + 1)` with `f : (int) -> int`), the value of a variable, a constant, a field or
  a `return` with a declared type, an argument of a library function whose overloads all have the same function type
  there. In a call of a generic function the types known from the arguments before count (`convert(4, (x) => $"{x}")`
  with `convert<T, U>(x : T, f : (T) -> U) : U` gives `T = int`, and the value of the function gives `U = string`).
  Where a function type or `none` is expected (`((int) -> string)?`), it is the one of the function.
  Elsewhere a parameter without a type is E0327. The number of parameters must be the one of the expected type.
- The **return type** of the long form is the one written, else the one of the expected type, else `none`; the one of
  the short form is the one of the expected type, else the type of its value. Where a function that returns `none` is
  expected, the value of the short form is dropped (`each(xs, (x) => io::println(x))`). A wrong value is E0401, a
  long form that can end without a `return` is E0400.
- The short form starts at a `(` followed by `)` and `=>`, by a name and `)` and `=>`, or by a name and `,` or `:`;
  after `=>` a `{` is not allowed (a block is written with `fun`; a map in parentheses, `(x) => ({"a": x})`).
  `(x) => (y) => x + y` is a function that returns a function.
- An anonymous function is never generic (it can use the type parameters of the function around it). At the start of
  a statement `fun (` is an anonymous function, `fun name(` a declaration.

### Generic functions

`fun first<T>(a : T, b : T) : T` declares a function with a **type parameter** `T`, a type
of its signature and of its body (and of the functions nested in it). Every use gives types to the type parameters:

- **inferred** from the arguments of a call: `first(1, 2)` is a `first` with `T = int`. The arguments are analyzed in
  order and each one with the type of its parameter when the arguments before it gave its type parameters (so
  `fill(xs, none)` knows the type of `none`). A `T?` parameter given an `int?` or an `int` gives `T = int`; a `list<T>`
  given a `list<string>` gives `T = string`, and so does a `list<T> | set<T>` (each type of the argument goes to the one of
  its kind); a type parameter given two types takes the one that contains the other
  (`int` and `int?`: `int?`), otherwise it is an error (E0323): no union is made without being written. A type
  parameter that no argument gives is taken from the expected type of the call (`const xs : list<int> = empty();`),
  else E0322;
- **written** after the name: `first<int?>(1, none)`, `empty<string>()`, as many as the type parameters (E0325). After a
  name, `<` starts type arguments when a list of types closed by `>` is followed by `(`, `)`, `,`, `;`, `]` or `}`;
  otherwise it is a comparison (`a < b == c > d`, `g(a < b, c > d)`). The only form read differently is
  `g(a < b, c > (d))`, a call of `a<b, c>`: a comparison needs its parentheses there, `g((a < b), c > (d))`;
- a generic function used as a **value** needs its type arguments (`const f = id<int>;`) or a place where a function
  type is expected (`const f : (int) -> int = id;`, an argument of a parameter of a function type), else E0322.

Then the arguments are checked against the parameters with the types given (`expected `list<int?>`, found `list<int>``,
with the note `T = int?`) and the call has the return type with them.

In the body the values of a type parameter can be of any type: they are passed, returned, stored in variables, lists
and maps, and tested with `is` against the other members of a union (`x is none` for a `T?`: the rest is `T`). A
**constraint** allows more and limits the types that can be given to the parameter (E0324):

| Constraint | Allows | The types that satisfy it |
| --- | --- | --- |
| (none) | the operations above | every type |
| `equatable` | also `==` and `!=` | every type but the function types (and the unions with one); the classes (by identity, or `equals`); the containers whose elements are (not the heaps) |
| `ordered` | also `<`, `<=`, `>`, `>=` | `int`, `real`, `string`, the enums and the classes declared `ordered` |
| `key` | also the keys of a map (`map<T, int>`) | `int`, `string`, `bool`, the enums and the classes declared `key` |
| `printable` | also printed (`io::println`, `strings::toString`) and interpolated (`$"{x}"`) | `none`, `bool`, `int`, `real`, `string`, the enums, the classes declared `printable`, their lists, maps, sets and deques and their unions |
| `numeric` | also `+`, `-`, `*`, `/`, `%` and the unary `-`, which give a `T` | `int` and `real`, not their unions |
| `add` | also `+`, which gives a `T` | `int`, `real`, `string` and the classes whose `add` takes and returns an instance |
| `subtract`, `multiply`, `divide`, `remainder` | also `-`, `*`, `/`, `%` (one each), which give a `T` | `int`, `real` and the classes whose method of the operator takes and returns an instance |
| `negate` | also the unary `-`, which gives a `T` | `int`, `real` and the classes whose `negate` returns an instance |

A type parameter can have several constraints, joined by `+`: `fun average<T : add + divide>(a : T, b : T, two :
T) : T`; it allows what each of them allows, and the types given to it must satisfy all of them.

A `T : printable` is printed by the type of its value at run time (`fun show<T : printable>(x : T) { println(x); }`);
the value of an enum by its name (`Color::Red`: the values carry their enum). `numeric` is also `ordered` and `printable` (and every constraint of an operator); the operators of a `T : numeric` work as for its type at run time (the
division of two ints is an int division). `ordered`, `key`, `printable` and `numeric` are `equatable` too; a type parameter given to another one satisfies the constraints that its own
implies. Two type parameters are two types (`a == b` with `a : T`, `b : U` is E0302). Not allowed (the types given to a
type parameter are **erased**: the program has one function, whatever the types, and the compiler checked them):
`x is T` and `typeof` of a union with a type parameter (E0326), the other operators and the interpolation of a `T`
that is not `printable` (E0302, E0316: declare it `printable` or take a function that gives the text), a variable of type `T` without a value (E0205), `T` as a value
(E0225), an unknown constraint (E0228). A method can be generic too (`fun map<U>(f : (T) -> U) : Box<U>`, also in
a generic class, whose type parameters it sees), called with its type arguments inferred or written
(`box.map<string>(f)`); an override of a generic method has as many type parameters, in the same order, with the same
constraints (E0234). The function types written in the source (`(int) -> int`)
are not generic. The generic functions are exported by the modules and by the compiled libraries (`.ikl`) like the
other functions; an application that embeds the VM does not call them (they have no types it can check).

## Classes

`class Point { var x : real; fun init(x : real) { this.x = x; } fun length() : real { ... } }`
declares a type with fields and methods. Rules:

- only at the top level of a file or in a namespace (E0114), with fields and methods only (E0115); exported with
  `export class`; a class is a name of its scope and a type (`var p : Point`, `geo::Point`), not a value (E0215);
- `Point(1.0)` creates an instance: a new object whose fields get their values (the value written in the declaration,
  otherwise the default of the type, as for `var`), then `init` runs with the arguments. `init` is optional (without
  it the class is created with `Point()`), declares no return type and returns no value (E0403);
- every field has a type (E0116). A field of a class or function type has no default value: it needs a value or an
  assignment `this.f = ...;` at the beginning of `init`, before any other use of `this` (E0219, E0220);
- the members are reached with `.` (`p.x`, `p.x = 2.0`, `p.length()`, E0216 for a name that is not a member, E0309 on
  a value that is not an instance); inside the methods always through `this` (`this.x`, `this.length()`): the
  members are not names of the body of the methods. `this` exists only in the methods (E0218) and cannot be assigned;
- a method used as a value (`var f = p.length;`) is bound to its instance: `f()` calls `p.length()`;
- instances are values by reference (a variable or a field refers to the instance; an assignment shares it); `==`
  and `!=` compare the identity, only between instances of the same class, unless the class is `equatable`
  (then they call `equals`); `===` and `!==` always compare the identity; the other operators need the
  constraints of the class;
- classes are hoisted like functions: a class can be used before its declaration;
- an application that embeds Ikizama can declare **classes of the host** in its libraries (`stage::Actor`): their
  methods are native functions; scripts use them like the other classes, but cannot see their data, and create them
  only if the host gives them a constructor (E0221); they extend them through that constructor (see
  "Inheritance").

### Static members and `const` fields

`static var count : int = 0;`, `static const ORIGIN = Point(0.0, 0.0);`
and `static fun make(...) { ... }` declare members of the class, not of its instances. Rules:

- they are reached by the qualified name of the class, `Point::make(...)`, `geo::Point::count`, also inside the class
  (never by their name alone, E0200 with a help), and through `use geo::Point::make;`; the fields and the methods are
  not reached this way (E0217); `this` does not exist in a static function (E0218);
- they are variables, constants and functions of the scope of the class (like the members of a namespace): their type
  can be inferred, a static constant known at compile time is folded, a static function is a function value and can be
  generic; their values are computed where the class is declared, in the order of the declarations (a function that
  uses one before is E0203);
- **visibility**: the static variables and constants are private by default (the methods, the static functions and the
  values of the static members of the class use them), the static functions public; `protected` (also its
  subclasses), `public` (everywhere); E0239. A static function of a class uses the private members of its instances;
- they are **not inherited**: `Circle::count` is an error (E0207, with the class that declares it); a subclass writes
  `Shape::count`;
- `static` is not allowed with `override` or `abstract`, nor on `init`, nor outside a class (E0119);
- the classes of the host have static functions (with overloads) and constants (`NativeClass::staticFunction()`,
  `NativeClass::constant()`); a compiled library keeps the public and protected static members of its exported classes;
- a **`const` field** (`const id : int;`, `const kind : string = "user";`, its type written) gets its value once: by its
  value, or by the first assignment `this.id = ...;` at the top level of the `init` of its class, before any `return`
  (E0219 when there is none). Any other assignment is an error (E0206): again in `init`, in a branch, a loop, a function,
  a method, the `init` of a subclass, outside the class.

### Inheritance

`class Circle : Shape { ... }`: single inheritance, the members of `Shape` are members of
`Circle`. Rules:

- the base is a class of the program, of a module or of a compiled library (E0230 for another type), never the class
  itself through its bases (E0231), or a class of the host with a constructor (E0230 without one), see
  [below](#classes-that-extend-a-class-of-the-host);
- **visibility**: the fields are **private** by default (only the methods of the class that declares them use them),
  the methods and `init` **public** (`public` written on them is redundant, W0011); `private`, `protected` (also
  the methods of its subclasses, on any instance), `public` (everywhere); E0239 otherwise. A `protected fun init` is
  used only through `super.init`;
- **override**: a method with the name of a method of a base class replaces it and is written `override fun`
  (E0232 without it, E0233 when there is nothing to override); it takes the same parameters, returns the same type or
  a subclass of it, and is not less visible (E0234); a private method cannot be overridden (E0234), a field cannot have
  the name of an inherited member (E0235). Every method is virtual: a call `s.area()` runs the method of the class of
  the instance (also from the methods of the base class: `this.area()`), through the table of the methods of its
  class;
- **`super.m(...)`** calls the method of the base class (not the override), in the methods of a subclass (E0240:
  outside them, on a field, on an abstract method); `super.m` is also a method bound to `this`;
- **constructors**: the `init` of a subclass calls the one of its base class with `super.init(...)`, a statement at
  the top level of `init` that only the assignments of the fields of the class itself can precede (E0241: missing
  when the base `init` has parameters, too late, elsewhere); the assignments before it are the fields of class and
  function types (E0219, E0220), which the methods of the base class may use. Without parameters it is called
  implicitly; a subclass without `init` gets the parameters of the `init` of its base class (`Circle(…)` passes them on);
  the values of the fields of the subclass are given before;
- **`abstract class`**: cannot be instantiated (E0238); it can declare `abstract fun area() : real;` (no body, E0120;
  not private, E0236; only in an abstract class, E0236), which a concrete subclass implements (E0237 lists the missing
  ones);
- a subclass is assignable to its base classes (variables, parameters, unions: `Shape | Circle` is `Shape`; lists and
  maps stay invariant), `==` compares a class with its subclasses, and `x is Circle` tests an instance (`x` of a class
  type or a union) with the narrowing of the type in the branch; `typeof` gives the static type (the member of a union);
- the modifiers are written at most once, one visibility per member, only in a class (E0119).

### Printable, comparable and hashable classes

A class satisfies the constraints of the type parameters
(`equatable`, `ordered`, `key`, `printable`, see "Generic functions") when it declares them with an attribute: with
`#[derive(...)]` the compiler generates their methods from the fields, with `#[implements(...)]` the class writes them.
A method is never special for its name alone: only the attribute makes it the method of a constraint.

```
#[derive(equatable, key)]          // equals and hash generated field by field
#[implements(printable, ordered)]  // toString and compare written by the class
class Point {
    public const x : int;
    public const y : int;
    fun toString() : string { return $"({this.x}, {this.y})"; }
    fun compare(other : Point) : int { return if (this.x != other.x) this.x - other.x else this.y - other.y; }
}
```

| Constraint | Method | Used by |
| --- | --- | --- |
| `equatable` | `equals(other : C) : bool` | `==`, `!=`, `contains` and `indexOf` of the lists, the tuples and enums with data that hold an instance |
| `ordered` | `compare(other : C) : int` (negative, zero, positive) | `<`, `<=`, `>`, `>=`, `math::min`/`max`/`clamp`, a `T : ordered`; also `equatable` |
| `key` | `hash() : int` | the keys of the maps (`map<Point, string>`), a `T : key`; also `equatable` |
| `printable` | `toString() : string` | `io::println`, `$"{p}"`, `strings::join`, a `T : printable` |

Rules:

- **implements**: the class writes the method (or inherits it) with that type, `other` of the class or of one of its
  base classes, public (E0247: missing, of another type, `private` or `protected`); `ordered` and `key` need `equals`
  too (`equatable` written in the same attribute or not);
- **derive**: the methods are generated, public, callable like the others (`p.equals(q)`, `p.toString()`), at the name of
  the constraint (they have no declaration in the source): `equals` compares the fields with `==` (the containers by
  content) and is true only for two instances of the **same class at run time**; `compare` compares the fields in
  their order, the first different one decides; `hash` combines the hashes of the fields; `toString` is
  `Point(x: 1, y: 2)`, with the name of the class of the instance (strings as they are, like the tuples). Every field
  of the class, also the inherited ones, must satisfy the constraint (E0249); the fields of a derived `key` are all
  `const` (E0249: a key that changes inside a map is never found again). `ordered` and `key` derive `equatable` too;
- a constraint is derived or implemented, not both, and a derived method is not also written (E0248); a derived
  `ordered` or `key` needs a derived `equatable` (E0248: a derived `compare` or `hash` would not agree with an `equals`
  written by hand);
- **json** is not a constraint: `#[derive(json)]` generates the method `toJson() : json::Value` and the static
  function `fromJson(value : json::Value) : C | error` from the fields, by their names, for the module `json`
  ([stdlib.md](stdlib.md), "json"): the fields of types that JSON holds (E0249), the class not generic, not abstract and
  not extending a class of the host (E0249); `toJson` or `fromJson` also written is E0248;
- **inheritance**: the constraints and their methods are inherited; a subclass can repeat `#[derive(...)]` (the
  methods are generated again, with its own fields too, as overrides without `override`) or override them by hand
  (`override fun equals(other : Animal) : bool`, with `super.equals(other)`);
- `==` of a class that is not `equatable` is the identity; `===` and `!==` are the identity for every class (and for the
  lists and maps), also `equatable` ones: `p === q`, `x !== none` (narrows like `!= none`; E0302 between values that
  are not objects, or that can never be the same object);
- a runtime error in one of these methods goes through the operator that called it (catchable); a map changed by the
  `equals` or `hash` of its keys while it looks for one is E0511;
- the classes of the compiled libraries keep their constraints (`.ikl` 4.9); the classes of the host declare them with
  `NativeClass::implements()` and native methods ([embedding.md](embedding.md)).

### Arithmetic operators of classes

A class takes `+`, `-`, `*`, `/`, `%` and the unary `-` when it implements
them with `#[implements(...)]` (never `derive`) and writes their methods; the name of the constraint, of the contract
and of the method is the same verb:

```
#[implements(add, multiply, negate)]
class Vector {
    fun add(other : Vector) : Vector { ... }       // v + w
    fun multiply(k : real) : Vector { ... }        // v * 2.0
    fun multiply(other : Vector) : real { ... }    // v * w (an overload)
    fun multiplyRight(k : real) : Vector { ... }   // 2.0 * v
    fun negate() : Vector { ... }                  // -v
}
```

| Constraint | Operator | Methods |
| --- | --- | --- |
| `add` | `a + b` | `add(other)`, `addRight(other)` |
| `subtract` | `a - b` | `subtract(other)`, `subtractRight(other)` |
| `multiply` | `a * b` | `multiply(other)`, `multiplyRight(other)` |
| `divide` | `a / b` | `divide(other)`, `divideRight(other)` |
| `remainder` | `a % b` | `remainder(other)`, `remainderRight(other)` |
| `negate` | `-a` | `negate()` |

Rules:

- `a + b` with `a` an instance calls `a.add(b)`; when the class of `a` has no `add` for `b` (or `a` is not an
  instance: `2.0 * v`), `b.addRight(a)`; the operands are evaluated from left to right in both cases. Commutativity is
  never assumed: `2.0 * v` needs `multiplyRight`;
- the method of an operator takes one parameter, the other operand, of any type (`negate` none), returns a value of
  any type, is public and not generic, without default values (E0247); `#[implements(multiply)]` needs `multiply` or
  `multiplyRight`, or both (E0247);
- **overloads**: the methods of an operator that the class implements (also by inheritance) can be written more than
  once, with operands of different types (E0201 for two with the same operand, or for an operator the class does not
  implement); the compiler chooses by the static type of the operand: the overload of exactly that type, else the most
  specific one that takes it (E0302 when none, or several, does: a direct call `v.multiply(x)` chooses the same way,
  E0307/E0308);
- the compound assignments use the operator: `v += w` is `v = v + w` (a field, an element: the object and the index
  are evaluated once); there is no separate in-place method;
- **inheritance**: the methods are inherited; an `override` replaces the overload with the same operand types, a
  subclass can add overloads;
- **type parameters**: a class takes a type parameter with the constraint of an operator (`<T : add>`, see "Generic
  functions") when the method of the operator takes an instance of the class and returns one (`add(other : Vector) :
  Vector`; the other overloads do not count); `-x` of a `T : negate` calls `negate`. At run time `Binary` and `Unary`
  call the method from the class of the left instance (like the methods of the other constraints);
- a runtime error in one of these methods goes through the operator that called it (catchable);
- the classes of the compiled libraries keep their operators (`.ikl` 4.10); the classes of the host declare them with
  `NativeClass::implements(TypeConstraint::Add)` and native methods `add`/`addRight` (one method per name, no
  overloads).

### Generic classes

`class Box<T> { public var value : T; ... }` declares a class with type parameters (with
constraints, as for the functions: `class Pair<K : key, V>`), types of its fields and of its methods (and of the
functions in them). Its type is written with its type arguments, as many as its type parameters (E0325: `Box` alone
is an error, also in the class itself, where `this` is a `Box<T>`), each satisfying its constraints (E0324). The members
of a `Box<int>` have `T` as `int` (`b.value` is an `int`, `b.get()` returns an `int`). The constructor is a generic
function: `Box(1)` is a `Box<int>` (the type arguments inferred from the arguments of `init`), `Box<int?>(none)` writes
them, and the expected type gives them first (`const b : Box<int?> = Box(1);`: `Box(1)` alone would be a `Box<int>`).
Rules:

- the type arguments are **invariant**: a `Box<int>` is not a `Box<int?>` (it could be given a `none`), like the lists;
- **inheritance**: a class extends a generic class with its type arguments (`class IntBox : Box<int>`, `class Named<T> :
  Box<T>`): the inherited members have the types it gives (the fields and methods of `Box` in an `IntBox` take and give
  `int`), an override takes them (`override fun get() : int`), a subclass is its base with those arguments (an `IntBox`
  is a `Box<int>`, not a `Box<string>`), and a subclass without `init` takes the parameters of the constructor of its
  base with them;
- the **static members** belong to the class, not to its instances: they do not see its type parameters (E0347; a
  static function can have type parameters of its own);
- a field of a type parameter has no default value: `init` assigns it (E0219; a `T?` starts with `none`);
- **erased**, like the generic functions: one class at run time, whatever the types given to it. A value of a union is
  tested by its class (`x is Box<int>` in `Box<int> | string`). An instance takes its type when it goes into a
  union with other types of its class, so `Box<int> | Box<string>` is told apart by `is`, `match` and `typeof`, also
  with subclasses (`Named<int>` and `IntBox : Box<int>` are `Box<int>`s; an instance keeps the most specific type it
  was given). The VM reads the type arguments of the base classes in the class: a test of a subclass from its base
  class needs the type arguments of the subclass to be given by the base class (`class Named<T> : Box<T>`, not `class
  Weird<T, U> : Box<T>` from a `Box<int>`: E0350). Only a type with a type parameter is not told apart (`Box<T> |
  Box<int>`: E0317);
- the generic classes are exported by the modules and by the compiled libraries (`.ikl` 4.11: their type parameters and
  the type arguments of their base).

### Classes that extend a class of the host

`class Counter : ui::Item { ... }` (also a generic base,
`class Rows : ui::Model<Row>`, and a class of the host that extends another): no new syntax, the rules of inheritance
with these differences:

- the instance holds the data of the host, made by the constructor of the class of the host that its `init` calls
  with `super.init(...)` (E0241 when it is missing and the constructor has parameters; a subclass without `init` takes
  the parameters of the constructor of the host, with their names and default values), and the fields of the class;
  the class of the host must have a constructor (E0230);
- the properties and the methods of the class of the host are members of the class (`this.width`, `c.describe()`); a
  field cannot have the name of one of them, a method cannot have the name of a property (E0235);
- the host declares which of its methods the scripts can override (the methods it calls on the instances, such as the
  drawing of an item): an override is `override fun`, public, with the type of the method of the host (E0232, E0234);
  the other methods cannot be overridden (E0252), nor the properties. A call of an overridable method, from a script
  (also through the class of the host: `const it : ui::Item = c; it.describe()`) or from the host, runs the override;
  `super.describe()` runs the method of the host (`super` on a property is E0240);
- the host sees the instance as an instance of its class (its data); `is`, the narrowing and `match` work as for the
  other classes; the constraints of the class of the host (`equatable`, `ordered`, `key`, `printable`: its methods) are
  the class's, and `#[derive(...)]` uses them for the data of the host (E0249 when the class of the host does not have
  the constraint); the operators of the class of the host are not inherited;
- a compiled library can export such a class (its `.ikl` names the class of the host as the base).

## Expressions

```
expression     → assignment ;
assignment     → ( qualifiedName | call "." IDENTIFIER | call "[" expression "]" )
                 ( "=" | "+=" | "-=" | "*=" | "/=" | "%=" | "&=" | "|=" | "^=" | "<<=" | ">>=" ) assignment
               | pattern "=" assignment                    (`(a, b) = (b, a)`, existing variables)
               | logic_or ;
logic_or       → logic_and ( ( "or" | "||" ) logic_and )* ;
logic_and      → equality ( ( "and" | "&&" ) equality )* ;
equality       → comparison ( ( "!=" | "==" | "!==" | "===" ) comparison )* ;   (`===`, `!==`: identity)
comparison     → coalesce ( ( ">" | ">=" | "<" | "<=" ) coalesce | "is" type )* ;
coalesce       → bit_or ( "??" bit_or )* ;
bit_or         → bit_xor ( "|" bit_xor )* ;
bit_xor        → bit_and ( "^" bit_and )* ;
bit_and        → shift ( "&" shift )* ;
shift          → term ( ( "<<" | ">>" ) term )* ;
term           → factor ( ( "-" | "+" ) factor )* ;
factor         → unary ( ( "/" | "*" | "%" ) unary )* ;
unary          → ( "!" | "-" | "~" ) unary | call ;
call           → primary ( "(" arguments? ")" | "." ( IDENTIFIER | NUMBER ) | "[" expression "]" | "?" )* ;
                                                           (`?`: an error goes back; `?.`: optional chaining; `.0`: an element of a tuple)
arguments      → argument ( "," argument )* ;               (at most 255)
argument       → ( IDENTIFIER ":" )? expression ;          (named, after the positional ones)
primary        → "true" | "false" | "none"
               | NUMBER | STRING
               | BYTES                                                                   (`b"..."`)
               | "$" STRING_WITH_PLACEHOLDERS
               | "(" expression ")"
               | "(" expression ( "," expression )+ ")"                                  (a tuple)
               | "typeof" "(" expression ")"                                             (a constant string)
               | "this"
               | "fun" "(" anonymousParams? ")" ( ":" type )? blockStmt
               | "(" anonymousParams? ")" "=>" expression                                (the short form)
               | "if" "(" expression ")" expression ( "elif" "(" expression ")" expression )* "else" expression
               | "match" "(" expression ")" "{" ( exprArm ( "," exprArm )* ","? )? "}"
               | "[" ( expression ( "," expression )* ","? )? "]"                        (a list)
               | "{" ( expression ":" expression ( "," expression ":" expression )* ","? )? "}"  (a map)
               | qualifiedName typeArguments? ;
typeArguments  → "<" type ( "," type )* ">" ;   (only when `(`, `)`, `,`, `;`, `]` or `}` follows, see Generic functions)
anonymousParams → IDENTIFIER ( ":" type )? ( "," IDENTIFIER ( ":" type )? )* ;
exprArm        → matchPattern ( "if" expression )? "=>" expression ;
matchPattern   → patternAlt ( "|" patternAlt )* ;
patternAlt     → "_"
               | IDENTIFIER                                  (a new name, or a type or constant of that name)
               | IDENTIFIER ":" type                         (a new name for a value of the type)
               | qualifiedName                               (a type, a value of an enum, a variant, a constant)
               | qualifiedName typeArguments ( "::" IDENTIFIER )? "?"*     (`Box<int>`, `Option<int>::None`)
               | variantName "(" ( matchPattern ( "," matchPattern )* )? ")"       (a variant, its fields by position)
               | variantName "{" ( field ( "," field )* ","? )? "}"               (a variant, its fields by name)
               | "none" | "bool" | "int" | "real" | "string" | "list" "<" ... ">" | "map" "<" ... ">" | name "?"
               | NUMBER | "-" NUMBER | STRING | "true" | "false"
               | "(" matchPattern ")"
               | "(" matchPattern ( "," matchPattern )+ ")" ;                     (a tuple)
field          → IDENTIFIER ( ":" matchPattern )? ;
variantName    → qualifiedName | qualifiedName typeArguments "::" IDENTIFIER ;  (`Option<int>::Some`)
```

### Precedence

From the highest: the postfix calls, `.`, `[]`, `?` and `?.`; unary `!` `-` `~`;
`*` `/` `%`; `+` `-`; `<<` `>>`; `&`; `^`; `|`; `??`; `<` `<=` `>` `>=`; `==` `!=` `===` `!==`; `and`; `or`; the
assignments (right-associative).
Unlike C, the bitwise operators bind more than the comparisons: `x & 1 == 0` is `(x & 1) == 0`. `&&` and `||` are other spellings of `and` and `or`;
a single `&` or `|` is the bitwise operator.

### Operators

- **No conversions.** There are no implicit conversions (`r * 2` is written `r * 2.0`); `and`/`or` require `bool` and evaluate the second
  operand only when needed; `==`/`!=` only between operands of the same type (`none` only with
  `none`, functions are not comparable); `<`/`<=`/`>`/`>=` for `int`, `real`, `string`;
  `string + x` and `x + string` concatenate the textual form of `none`/`bool`/`int`/`real`;
  `===`/`!==` tell whether two objects (instances, lists, maps) are the same.
  The textual form of a `real` is the shortest one that reads back as the same value (`0.1`, `2.5`, `1` for `1.0`),
  `inf` and `-inf` for the infinities, and `nan` for every NaN, whatever its sign (the same text on every platform).
- **Integers.** `int` is a signed 64-bit integer. Overflow of `+`, `-`, `*`, `/` (`INT64_MIN / -1`) and
  of unary `-` is a runtime error, like a division by zero (also for `real`). `/` of ints truncates towards zero and
  `%` has the sign of the dividend, so that `a == (a / b) * b + a % b` (`-7 % 2` is `-1`); for reals `%` is the
  remainder of `fmod`. The bitwise operators `&`, `|`, `^`, `~` and the shifts `<<`, `>>` take ints; a shift by a
  count outside of 0–63 is an error (E0512), `<<` drops the bits that go out on the left, `>>` keeps the sign
  (`-16 >> 2` is `-4`). Powers and the conversions between `int` and `real` are functions of `math` (`pow`, `toReal`,
  `trunc`, `round`, [stdlib.md](stdlib.md)). When the operands are
  constants the expression is evaluated by the compiler, and the same failure is a compile error. An integer literal above
  `9223372036854775807` is a scanner error: the minimum is written `-9223372036854775807 - 1`.
- **Assignment.** It is an expression and its value is the assigned value (`a = b = 1`). A function
  declared with `fun` and a constant cannot be assigned.
- **Compound assignments.** . `t op= v` is `t = t op v` for every binary operator except the comparisons and
  `and`/`or`; the target is a variable, a field or an element, and its object (and index) are evaluated once:
  `items[next()] += 1` calls `next` once. The value of the expression is the new value. The result of the operator
  must have the type of the target (`text += 1` concatenates; `count += 1.5` is E0300). In a type, `>>` closes two
  type arguments (`list<list<int>>`).

### `if` as an expression

`if (a > b) a else b` is a value; the `else` is required, `elif` can be repeated, and
the values are expressions (without braces). Only the chosen value is evaluated. Each condition is a `bool` (E0301)
and narrows the types of the values like the `if` statement (`if (x is int) x + 1 else 0`). The type is the expected one
when every value has it (`const n : int? = if (ok) 1 else none;`), else the type of a value that contains the others
(`int` and `int?` give `int?`); otherwise E0328: no union is made without being written, as for the generic functions.
The value after `else` goes as far as an expression can: `if (c) 1 else 2 + 3` is `if (c) 1 else (2 + 3)`. At the start
of a statement `if` is the statement.

### `match`

`match (value) { pattern => result, ... }` compares the value with the patterns of its arms, in
order: the first that matches gives the result (the value is evaluated once). At the start of a statement it is a
statement, whose arms are blocks (`=> { ... }`, the comma after them optional) or expressions (`=> f(x),`, the value
dropped; a `return`, `break`, `continue` or `panic` goes in a block); elsewhere it is an expression, whose arms are
values, with one type as for the `if` expression (E0328). The patterns:

| pattern | matches | gives |
|---|---|---|
| `_` | any value | |
| `n` | any value | `n`, the value |
| `n : int` | a value of the type | `n`, of the type |
| `int`, `none`, `Dog`, `list<int>`, `string?`, `error`, `Box<int>` | a value of the type | |
| `0`, `-1`, `2.5`, `"yes"`, `true`, `LIMIT`, `Color::Red` | an equal value (a constant of the same type) | |
| `Shape::Empty`, `Shape::Circle` | a value of the variant (its fields not looked at) | |
| `Shape::Circle(r)`, `Shape::Rect { width, height: h }`, `Option<int>::Some(n)` | a value of the variant whose fields match | the names of the fields |
| `(a, _)` | a tuple whose elements match | the names of the elements |
| `a \| b` | a value that matches one of them (tried in order) | the same names in each |

- A name alone is a type when a type has that name, a constant when a constant known when compiling has it, else a new
  name (which may hide another one in the arm). A qualified name is a type, a value of an enum, a variant or a constant
  (E0345 otherwise). A pattern that no value of the type can match is E0342; the fields of a variant are matched as it
  declares them (E0344): all of them by position, some of them by name (`{ width }` gives the field its own name).
- The names of an arm are constants of the arm, visible in its guard and body; each one is given once (E0201), by every
  alternative with the same type (E0343).
- `pattern if condition => ...`: the arm is taken only when the guard (a `bool`, E0301) is true, else the next arm is
  tried.
- **Every value is covered** (E0341, with the values left out): every member of a union, value of an enum, variant of an
  enum with data with every value of its fields, `true` and `false`. The arms with a guard do not count, nor the
  literals of an `int`, `real` or `string` (only `_`, a name or the type cover them), nor a subclass (only its class
  or `_`). An arm that no value reaches (after `_`, a type matched twice, a type contained in one matched before: a
  subclass after its class, `(int, int)` after `(int | string, int)`) is a warning (W0010), and so is an alternative.
- **Narrowing**: when the matched value is a variable that can be narrowed (as for `is`), it has in each arm the
  type of the values that reach the arm (`int => x + 1`); `_` and a name have the types that the arms before have not
  matched whole. The guard narrows the body like a condition.
- For the analysis of the returns (E0400) a `match` statement returns when every arm does.

### Optional values

`a ?? b` is the value of `a`, or the value of `b` when `a` is `none`; `b` is evaluated only
then, `a` once. The left operand can be `none` (E0329 otherwise); the type is the type of both values, `a` without its
`none` (`int?` and `int` give `int`), the expected one when both have it, else the one that contains the other (E0330
otherwise, as for the `if` expression). The right operand gets the expected type, else the type of `a` without `none`
(`items ?? []`). `??` binds less than the arithmetic and the bitwise operators and more than the comparisons:
`count ?? 0 + 1` is `count ?? (0 + 1)`, `count ?? 0 < limit` is `(count ?? 0) < limit`; `a ?? b ?? c` is the first
value that is not `none`.

`x?.m` is the **optional chaining**, chosen by the type of `x` (the `?` of `x?` followed by a `.`):

| type of `x` | `x?.m` | type |
|---|---|---|
| can be an error, not `none` (`User \| error`) | the error propagated (`x?` then `.m`) | the type of `m` |
| can be `none`, not an error (`User?`), or `error?` | `none` when `x` is `none`, else `x.m` | the type of `m`, with `none` |
| can be both (`User? \| error`) | E0331: write `(x?)?.m`, the error propagated, then `none` chained | |
| neither (`User`), or always `none` | E0332 | |

When a `?.` meets `none`, the **rest of the chain** of calls, members and indexes is not evaluated and the chain is
`none` (`user?.manager?.name`, `user?.greet()`, `list?.length()`); its type is the type of the chain with `none`, also
when one of its parts already has it. `x` is evaluated once. An assignment at the end of a chain is skipped too:
`user?.name = "Kai";` assigns only when `user` is not `none` (its value is then `none`). `x.m` on a `T?` is E0309, with
the suggestion of `?.`. There is no `x?[i]` nor `f?(...)`.

### Methods of the basic types

`value.name(...)` on a `string`, `int`, `real` or `bool` calls a function of the
standard library with the value as its first argument, without an import: the functions of `strings` on the strings
(`s.trim()` is `strings::trim(s)`; `s.toInt()` and `s.toReal()` are `strings::parseInt` and `strings::parseReal`),
`toString()` on every type, `n.toReal()` and `n.toBase(16)` on the ints, `r.round()` and `r.trunc()` on the reals (catalog in
[stdlib.md](stdlib.md)). `toString()` is also a method of the values whose type is known only at run time and can be
printed: `none`, a union of printable types, a `T : printable`. The calls take named arguments and default values like
the functions (`s.find("a", from: 2)`); a method is a value bound to its value (`const size = s.length;`), except
`format`, whose overloads are chosen by the arguments of a call (E0308). An unknown method is E0216; a value that can
be `none` has only `toString()` (E0309: `s?.length()`). The functions come from the registry of the compilation: an
application without the library `strings` has no methods of the strings.

## Statements

```
statement      → exprStmt
               | ifStmt
               | labeledLoop
               | whileStmt
               | forStmt
               | returnStmt
               | yieldStmt
               | breakStmt
               | continueStmt
               | tryStmt
               | panicStmt
               | matchStmt
               | blockStmt ;

exprStmt       → expression ";" ;
tryStmt        → "try" blockStmt
                 ( "catch" ( "(" IDENTIFIER ")" )? blockStmt )?
                 ( "finally" blockStmt )? ;                                       (a catch, a finally or both)
panicStmt      → "panic" expression ";" ;
matchStmt      → "match" "(" expression ")" "{" ( stmtArm )* "}" ;
stmtArm        → matchPattern ( "if" expression )? "=>" ( blockStmt ","? | expression ( "," | before "}" ) ) ;
returnStmt     → "return" expression? ";" ;
yieldStmt      → "yield" "*"? expression ";" ;
breakStmt      → "break" LABEL? ";" ;
continueStmt   → "continue" LABEL? ";" ;
blockStmt      → "{" declaration* "}" ;

ifStmt         → "if" "(" expression ")" statement
                 ( "elif" "(" expression ")" statement )*
                 ( "else" statement )? ;

labeledLoop    → LABEL ":" ( whileStmt | forStmt ) ;
whileStmt      → "while" "(" expression ")" statement ( "else" statement )? ;
forStmt        → "for" "(" ( varDecl | exprStmt | ";" )
                 expression? ";"
                 expression? ")" statement ( "else" statement )?
               | "for" "(" loopVariable ( "," loopVariable )? "in" expression ")" statement ( "else" statement )? ;
loopVariable   → IDENTIFIER | pattern ;                    (`for ((k, v) in pairs)`)
```

### Loops

- `break` leaves the innermost loop, `continue` goes to its next iteration (in a `for`, the increment runs
  first). Both are allowed only inside the body of a loop of the same function: a function declared in a loop
  is not part of it, and neither is the `else` of a loop, where `break`/`continue` refer to the enclosing
  loop (E0106 otherwise).
- The `else` of a loop runs when the loop ends because its condition is false, not when it is left with
  `break` (as in Python). A `for` without condition never runs its `else`. In a `for`, the variable declared
  by the initializer is visible in the `else` (with the value that ended the loop).
- **Labels.** A loop may have a label, `@` followed by a name (`LABEL`, e.g. `@outer`): `break @outer;`
  and `continue @outer;` act on that loop from any loop nested in it, leaving the inner loops (and skipping the
  `else` of the labeled loop, like a `break`). A label is visible only in the body of its loop, in the same
  function (E0107 otherwise); an inner loop cannot reuse the label of an enclosing one (E0108); an unused label
  is a warning (W0008, silenced by `@_name`). Labels are a namespace of their own: `@i` and a variable `i` do
  not conflict. Only loops can have a label.
- Each iteration of a `for` has its own copy of the loop variable (closures keep the value of their iteration),
  also when the iteration ends with `continue`.
- **`range`** is a built-in function, not a keyword: `range(start, end)` and `range(start, end, step)` (ints,
  the step 1 when left out, named `start`, `end`, `step`) give the `list<int>` from `start` by `step` before `end`; a
  step of 0 is a runtime error (E0505). A declaration of the name `range` hides it. `for (i in range(...))` with one
  variable does not make the list: the loop counts (the arguments computed once, before the loop).

### Errors

The errors that a program expects (a missing file, a text that is not a number) are **values** of the type
`error`, returned in a union `T | error` and propagated with `?`; the **runtime errors** of the VM and the panics are
stopped by `try`/`catch`.

- **`error`** is a built-in type, not a keyword. `error(message)` and `error(message, code)` (strings) make one, with
  the stack trace of the place where it is made; a declaration named `error` hides this constructor. Its fields are
  read-only strings (E0202 for an assignment): `message`, `code` (the one given, `""` without one; `"E0500"` and the
  other codes of [errors.md](errors.md) for a runtime error that a catch caught, `"E0513"` for a panic with a message)
  and `trace` (the stack trace, one frame per line, `f (main.iki:3)`, innermost first). Errors are compared by
  identity; a variable of type `error` has no default value (E0205). The union `T | error` is tested with `is error`,
  which narrows its type like the other unions.
- **`x?`** (a postfix operator, like a call): when the value of `x`, of a type `T | error`, is an error, the function
  returns it at once (running the `finally` blocks around); otherwise it is the value, of type `T`
  (`const n = parse(text)?;`). The type of `x` must be a union with `error` and something else (E0320), and the return
  type of the function must accept `error` (E0405; `init` cannot). In the code of the script (outside of the
  functions) `x?` on an error is `panic(x)`: the program stops with it.
- **`panic(value);`** stops with a runtime error that a catch can catch: a `string` is the message of a new error
  E0513; an `error` is raised again with its code, message and stack trace (`catch (e) { ...; panic(e); }`). Any
  other type is E0321. It never completes, like `return`: a function may end with it, the code after it is unreachable
  (W0004).
- **`try { ... } catch (e) { ... }`** runs the catch block when a runtime error happens in the block, also in the
  functions it calls: their frames are dropped, the variables of the block too (closures keep the values they
  captured), and `e` (an `error` of the scope of the catch block; `catch { ... }` without a name) is the error. Every
  runtime error is caught except the limits on the time set by the application that runs the program (E0504 steps,
  E0507 interrupt) and E0503 (corrupted bytecode); the memory limit (E0506) is caught. An error in the catch block goes to the enclosing `try`. A `try`
  needs a catch or a finally (E0118).
- **`finally { ... }`** runs however the block before it ends: at its end, after the catch block, with an error (which
  goes on after the finally block: to the enclosing `try`, or it stops the program), with `return` (the value is
  computed before the finally block), with `?`, with `break` and `continue` (also to a loop outside of several `try`
  statements, whose finally blocks all run, innermost first). A finally block always completes: `return`, `?` and a
  `break`/`continue` to a loop around it cannot leave it (E0404; a loop inside it is fine, and so is a panic, which
  replaces the error that was leaving).
- For the analysis of the returns a `try` returns when its block and its catch block return, or its finally block
  does; `panic` returns.

### Generators

- A **generator function** is a function (a declaration, a method or an anonymous function) whose return type
  is `generator<T>` and whose body has a `yield`. A call runs nothing: it computes the default values of the parameters,
  then returns a new generator, which runs the body when a value is asked for, up to the next `yield`, and waits there
  with its variables (closures share them, as in any function). The body ends with its end or with `return;`: a
  generator function never returns a value (E0408) and does not need a `return` (no E0400).
- **`yield value;`** gives a value of type `T` (E0407 otherwise). It is allowed only in the body of a generator function,
  not in a function declared inside it (E0406: also in a function whose return type is not a generator, and outside of
  the functions), anywhere in it (loops, `try`, `catch`), except a `finally` block (E0409: closing a generator runs them,
  and must end). **`yield* values;`** gives the values of another generator one by one (and closes it when the
  generator that delegates is closed), or the elements of a list, a set or a deque, or the keys of a map (E0314
  otherwise); it is a loop `for (v in values) yield v;`.
- **`generator<T>`** is a built-in type, not a keyword; it is covariant (a `generator<Dog>` is a
  `generator<Animal>`), has no default value (E0205), is compared only by identity (`===`; `==` is E0302) and is not a
  key nor printable. Two generator types in a union cannot be told apart at run time (E0317).
- Its methods: `hasNext()` (runs the body up to the next `yield` when no value waits, `false` at the end), `next()` (the
  value that waits, else the next one; E0514 at the end), `close()`, and the lazy `map(transform)`,
  `filter(predicate)`, `take(count)` (E0505 for a negative count), which make a new generator that asks the first one
  only for the values it needs, and `toList()`, which takes all of them. `for (x in g)` and `for (i, x in g)` (the
  index) take its values; `else` runs when the generator ends.
- **Closing.** `g.close()` ends a generator: if it waits at a `yield` inside a `try`, its `finally` blocks run from
  there (a `catch` does not), then it is over (`hasNext()` is `false`); closing one that has ended, or not started, does
  nothing. A `for` over a generator closes it when the loop is left before its end: `break` (also to an outer label),
  `return`, `?`, an error. A generator dropped without being closed is collected by the garbage collector **without**
  running its `finally` blocks.
- A runtime error in the body goes to the code that asked for the value (with the frame of the generator in the stack
  trace) and ends the generator. A generator that asks itself for a value while it runs, or closes itself, is E0515.
- A generator keeps no type of its values at run time; the host gets it as an opaque object (`embedding.md`), and a
  native function cannot `yield`.

## Components

The `.ikui` files declare the components of the graphical interfaces: the grammar of this page, with the declaration
`component Name : Base { ... }` at the top level and no statements there. Their syntax is in
[ikui.md](../../gui/docs/ikui.md); its words (`component`, `property`, `signal`, `id`, ...) are recognized by their place
in those files only, and are names everywhere else. A program or a module imports a `.ikui` file by its path, as a
module (`import "counter.ikui";`). A component is a class, whose properties, signals, bindings and handlers are
compiled against the items of a module of the host.

## Runtime errors and limits

- **Runtime errors.** They report the message, the position and the stack trace (from the innermost
  frame to `<script>`); identical consecutive frames of a recursion are collapsed. A library function that fails
  (`math::sqrt(-1.0)`, E0505) is the innermost frame, `at math::sqrt (native)`; the position is its call. `try`/`catch`
  handles them (see Statements).
- **Limits.** At most 255 parameters, 255 arguments and 255 captured variables per function; at most
  10 000 nested calls (configurable in the VM), beyond that a runtime "stack overflow" error.
- **Nesting.** At most 100 nested levels of parentheses, unary operators, call arguments, blocks and
  types, and expression trees at most 256 levels deep (E0104).
