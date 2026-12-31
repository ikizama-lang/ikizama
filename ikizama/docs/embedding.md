# Embedding Ikizama

Ikizama can be the scripting language of an application, the way Lua is: the application compiles or loads scripts,
gives them its own functions and objects, calls the functions of the scripts and reads their variables. The API is
the C++ header `ikizama/embed.h` (library `ikizama::embed`); a C API is planned with the native extensions.

A complete example is in [examples/embedding](../examples/embedding): an application with a library `stage` and a
class of the host `stage::Actor`, which runs a scene written in Ikizama.

## Building against Ikizama

Inside this repository, link the target `ikizama::embed`. From another project, install Ikizama and use its CMake
package:

```
cmake --install out/build/linux-gcc-release --prefix /opt/ikizama
```

```cmake
find_package(ikizama 0.9 CONFIG REQUIRED)   # with CMAKE_PREFIX_PATH=/opt/ikizama
target_link_libraries(app PRIVATE ikizama::embed)
```

The package needs ICU and magic_enum (with vcpkg, the ports of this project's `vcpkg.json`).

## A first program

```cpp
#include <ikizama/embed.h>

using namespace ikizama::embed;

Vm vm;
auto program = vm.compile("export fun add(a : int, b : int) : int { return a + b; }", "math.iki");
if (!program) {
    std::cerr << program.error().text;   // rendered diagnostics, as ikizamac prints them
    return;
}
vm.run(program.value());
auto sum = vm.call("add", {40, 2});      // Result<Value>
std::cout << sum.value().asInt();        // 42
```

- **Nothing throws through the API.** Every operation returns a `Result<T>` (a value or an `Error`) or an
  `std::optional<Error>`. An `Error` has a kind (`Compile`, `Load`, `Link`, `Runtime`, `Usage`), the catalog code
  ([errors.md](errors.md)), a one-line message, the rendered text with the source and the stack trace, and the
  diagnostics.
- **The host sees the exports of the main file**: `export var`, `export const`, `export fun`, and the members of an
  exported namespace with their qualified name (`geo::area`), the public static members of the exported classes
  (`Point::origin`). `Program::exports()` lists them with their types;
  `Vm::get()`/`Vm::set()` read and assign the variables, `Vm::call()` calls the functions.
- **Arguments are checked** against the signature: `vm.call("add", {1, "two"})` is a `Usage` error, not a crash. The
  host passes every argument, in order: the default values of a function of the script are for its scripts
  (`vm.call("greet", {"Ana"})` of `greet(name : string, greeting : string = "hi")` is a `Usage` error).
- **A generic function** (`export fun first<T>(...)`) is not called by the host (`Usage` error): the types of its
  values are known only to the compiler. Export a function with concrete types that calls it.
- **A runtime error** in a call (`a / 0`) is returned with its stack trace (`at <host> (native)` marks the call of the
  host); the VM goes on and the program can be called again. A runtime error of the top-level code leaves the
  program unusable (`Usage` errors on the next calls).

## Values

`Value` is none, bool, int (`std::int64_t`), real (`double`), string (`std::string`, UTF-8), bytes (`Bytes`, a
`std::vector<std::uint8_t>`; `Value::Kind::Bytes`, `asBytes()`, also a parameter or result of `Library::function()`
through `TypeOf<Bytes>`), a function or an instance. Functions and instances belong to their VM: while a `Value` refers to them they are roots of the garbage
collector; when the VM is destroyed they expire (`isExpired()`). A function value returned by a script is called
with `vm.invoke(function, {arguments})`. The data of an instance of the host holds values of the scripts as `Traced`,
not as `Value` ("Values held by the host"). `Value::functionName()` gives the name of a function value (`intro`, `io::println` for a native
one, empty for a lambda): the host can name the functions it received in its messages and its saves.

An `error` value of a script (`error("message")`) reaches the host as an opaque value (`Value::Kind::Object`, type
`error`), which it can give back to the script; a panic that the script does not catch is a runtime error of the call
(`Error::code` E0513, or the code of the error raised again).

## Functions and classes of the host

The scripts import the libraries of a `NativeRegistry`. An application builds its own, with all or some modules
of the standard library ([stdlib.md](stdlib.md)) and its own modules:

```cpp
NativeRegistry registry;
ikizama::core::stdlib::addStandardLibrary(registry, {"math", "strings"});   // a sandbox: no `io`, `fs`, `os`
Library(registry, "game")
    .function("score", [](std::int64_t level, double bonus) { return level * 100 + std::int64_t(bonus); })
    .function("log", [](std::string text) { std::clog << text << '\n'; });

Vm vm(Options{.natives = &registry});
```

`Library::function()` derives the Ikizama signature from the C++ types (`bool`, `std::int64_t`, `double`,
`std::string`, `void` as result). A last argument names the parameters, with their default values (constants of
their type, after the parameters without one), for the named arguments of the scripts:
`.function("bonus", [](std::int64_t level, std::int64_t extra) { ... }, {"level", {"extra", Variant(std::int64_t{5})}})`
is called `game::bonus(3)` or `game::bonus(extra: 1, level: 3)`. A function that throws `HostError("message")` stops the script with the runtime
error E0508; any other `std::exception` becomes E0508 too ("error in the host: ..."): an exception never crosses the
VM. A script can catch E0508 with `try`/`catch`, like its own runtime errors.

Functions with other types (function values, instances) are declared with `NativeModule::add()` and an explicit
`Type`; their implementation receives a `NativeContext` (output stream, strings, lists and instances of the VM:
`makeString()`, `makeBytes()`, `makeList()`, `makeMap()`, `makeInstance()`; `makeEnumValue(descriptor, value)` a value of an enum of the program, `makeObject(classObject, fields)` an instance of a class of the program without its `init`; `makeError(code, message)` makes an
`error` value of the scripts, with the stack trace of the call, for a function that returns `T | error`) and the arguments as `Constant`, converted with
`TypeOf<T>::from()`/`to()` or `Value::fromConstant()`. The value of an enum reaches the host as its `int`, and an `int` given by the host for an enum (an argument of
`Vm::call`, `Vm::set`) comes back as the value of the enum (it carries its enum, printed by its name); a tuple and
the value of an enum with data are opaque values, like a list (the host can give them back to the program); a
parameter of a union type takes a value of any of its types. A module can also declare constants,
`module.constant("MAX_LEVEL", Variant(ikiint64_t{99}))`: the compiler folds them into the scripts. Such a function can call
back into the program (`vm.invoke(...)` with a function it received): host → script → host → script nests to any
depth, and an error inside is reported with the whole stack trace.

A generator reaches the host as an opaque value too: the host gives it back to functions of the script, which
read it (`g.next()`, a `for` loop); it keeps its place between the calls, and the step and memory limits apply to the
body it runs. A native function cannot `yield` (only the code of a script is a generator function), and a generator
that the host drops without closing it is collected without running its `finally` blocks.

**Classes of the host** are types of the scripts whose data belongs to the application:

```cpp
auto& actor = registry.module("stage").addClass("Actor");
actor.constructor({Type(VariableType::String)}, [&actor](NativeContext& context, std::span<const Constant> args) {
    return context.makeInstance(actor, std::make_shared<Actor>(TypeOf<std::string>::from(args[0])));
});
actor.method("move", Type::function({Type(VariableType::Int)}, Type()),
             [](NativeContext&, std::span<const Constant> args) {
                 hostData<Actor>(args[0])->x += TypeOf<std::int64_t>::from(args[1]);
                 return createConstant();
             });
```

The scripts write `var hana = stage::Actor("Hana"); hana.move(3);`. The data is a `std::shared_ptr<void>`: its deleter
is the finalizer, called when the garbage collector frees the instance (or with the VM). The application can create
instances itself (`vm.newInstance(actor, data)`) and pass them to the script. Without a constructor, scripts get
instances only from the functions of the library.

A class of the host also has **static functions** (with overloads, like the functions of a module) and **static
constants**, reached through the name of the class:

```cpp
actor.staticFunction("find", Type::function({Type(VariableType::String)}, actor.type()),
                     [&actor](NativeContext& context, std::span<const Constant> args) { /* ... */ });
actor.constant("MAX", Variant(std::int64_t{8}));
```

The scripts write `stage::Actor::find("Hana")` and `stage::Actor::MAX`.

A class of the host satisfies the **constraints** of the classes (`printable`, `equatable`, `ordered`, `key`,
see [grammar.md](grammar.md)) with its native methods, declared first with the types of the constraints:

```cpp
tag.method("toString", Type::function({}, Type(VariableType::String)), /* ... */);
tag.method("equals", Type::function({tag.type()}, Type(VariableType::Bool)), /* ... */);
tag.method("compare", Type::function({tag.type()}, Type(VariableType::Int)), /* ... */);
tag.method("hash", Type::function({}, Type(VariableType::Int)), /* ... */);
tag.implements(TypeConstraint::Printable).implements(TypeConstraint::Ordered).implements(TypeConstraint::Key);
```

The scripts then print its instances (`$"{t}"`), compare them with `==` and `<`, use them as keys of maps and give them
to the generic functions (`math::max`). `ordered` and `key` need `equals` too; a method missing or of another type is
an assertion of the host.

The **arithmetic operators** the same way: `implements(TypeConstraint::Add)` after a method `add` (`a + b`) and/or
`addRight` (`x + a`, an operand of another type on the left), likewise `Subtract`, `Multiply`, `Divide`, `Remainder`,
and `Negate` with `negate` (`-a`). One method per name (no overloads in a class of the host); a type parameter `T : add`
takes the class when its `add` takes an instance and returns one:

```cpp
tag.method("add", Type::function({tag.type()}, tag.type()), /* joins the names */);
tag.method("multiplyRight", Type::function({Type(VariableType::Int)}, tag.type()), /* 3 * t */);
tag.implements(TypeConstraint::Add).implements(TypeConstraint::Multiply);
``` A native function that compares or prints values of a type parameter calls
`NativeContext::lessThan()`, `NativeContext::printableValue()` and `NativeContext::inspect()` (any value), which call the methods of the instances of the classes
(of the scripts and of the host).

### Properties, hierarchies, enums and attributes

A class of the host can have **properties**, read and written by the scripts like fields (`r.width`, `r.width = 100`,
`r.width += 10`, `r?.width`), and a **base class** of the host (single inheritance, also from another module of the
same registry): its instances are instances of the base (`list<ui::Item>` holds `ui::Rectangle`s; `is`, the narrowing,
`match`), it inherits the members of the base and redefines its methods and properties with the same types (a
read-only property may be redefined with a more specific type: a subclass of the base's, as `ui::Text::properties`); a
call through the base runs the redefinition of the class with which `makeInstance` made the instance. `Library::klass<T>()`
declares them with C++ types (the data of the instances is a `T`; the data of a subclass derives from the data of its
base, as its first base, or is the same type):

```cpp
struct Item { std::int64_t width = 0; virtual ~Item() = default; };
struct Rectangle : Item { std::int64_t height = 0; };

Library ui(registry, "ui");
auto item = ui.klass<Item>("Item")                         // abstract: no constructor
                .property("width", [](const Item& i) { return i.width; },
                                   [](Item& i, std::int64_t w) { i.width = w; }, "The width, in pixels.")
                .method("describe", [](const Item& i) { return "item " + std::to_string(i.width); });
ui.klass<Rectangle>("Rectangle")
    .base(item)
    .constructor([](std::int64_t w, std::int64_t h) { Rectangle r; r.width = w; r.height = h; return r; })
    .property("height", [](const Rectangle& r) { return r.height; })    // read-only
    .method("describe", [](const Rectangle& r) { return std::to_string(r.width) + "x" + std::to_string(r.height); });
```

With Ikizama types, `NativeClass::property(name, type, getter, setter)` (without setter: read-only, an assignment is the
compilation error E0251) and `NativeClass::base(other)`, called before the members of the class and after the base of
the base. A property costs a call of a native method (its accessors are native functions, `ui::Item::width` of type
`(ui::Item) -> int` and `(ui::Item, int) -> int`); the hover and the completion of the language server show it with its
documentation. A script extends a class of the host that has a constructor: see [below](#classes-of-the-scripts-that-extend-a-class-of-the-host).

A module declares **enums**, used by the scripts like their own (`ui::Align::Center`, `match` with the coverage,
`values()`, `fromInt()`, printed by their name):

```cpp
const auto& align = ui.enumeration("Align", {"Start", "Center", "End"});       // 0, 1, 2
ui.enumeration("Weight", {{"Light", 300}, {"Bold", 700}});
```

Its type is `align.type()`. A native function receives the `int` of a value; it can return the `int` when its result is
the enum (the compiler gives it its enum), and makes the values it puts in a list with `NativeContext::makeEnum(align,
value)`. A function or property of a module that uses the enum of another module needs that module imported too. Enums
with data cannot be declared by a module.

A module declares **attributes**, written qualified where the module is imported and checked by the compiler like the
attributes of the language (E0242–E0245):

```cpp
using Parameter = NativeAttribute::Parameter;
ui.attribute({"preview", "Shows the declaration in the designer.",
              AttributeTarget::Class | AttributeTarget::Function,
              {{"width", Parameter::Kind::Int, /* positional */ true, /* required */ true},
               {"title", Parameter::Kind::String}}});
```

```
#[ui::preview(300, title = "Main")]
export fun main() : ui::Item { ... }
```

The arguments are strings, names, ints, numbers (`Real`) or `true`/`false`. The attributes of the modules written before
the exported declarations are kept with the exports (`Export::attributes`, and in a compiled library the ones of the
classes, of their fields and of their methods: `Function::ClassExport`), as their name with the module (`ui::preview`)
and their arguments as written, also in the `.ikb` and `.ikl` files: the tools of the application read them there.
A `.ikb` file records the classes of the host with their bases and the enums of the modules it imports; the reader
refuses it when the registry has other ones (other bases, other values).

### Generic classes of the host

A class of the host can have **type parameters** (`ui::Property<T>`, `ui::ListModel<T>`), like the generic classes of
the scripts: the scripts write `ui::Property<int>`, or let the constructor infer it (`ui::Property(0)` is a
`ui::Property<int>`, `ui::Property<int?>(none)` gives it), and the members are typed with the type arguments of the
instance (`p.get()` is an `int`, `p.set("x")` is E0300). The type parameters are erased: the native code receives
values, whatever the type arguments. They are declared first, `Type::typeParameter("T", "T")` (the unique name is the
name, as for the generic native functions; with constraints when the class needs them: `ui::Sorted<'T : ordered>`, a
type argument that is not ordered is E0324), and the members use them, written with the type of the class
(`klass.type()` is `ui::Property<'T>`):

```cpp
const auto t = Type::typeParameter("T", "T");
auto& property = ui.module().addClass("Property");
property.typeParameters({t})
    .constructor({t}, [&property](NativeContext& context, auto args) { ... })    // `<T>(T) -> ui::Property<T>`
    .method("get", Type::function({}, t), [](NativeContext& context, auto args) { ... })
    .property("value", t, getter, setter);
auto& listModel = ui.module().addClass("ListModel");
listModel.typeParameters({t}).base(model);                                       // `ListModel<T> : Model`
ui.module().addClass("IntModel").base(listModel, {Type(VariableType::Int)});      // `IntModel : ListModel<int>`
```

`NativeClass::base(other, typeArguments)` gives the type arguments of a generic base (the type parameters of the class or
other types): an `IntModel` is a `ui::ListModel<int>`, its inherited `at(int) : T` returns an `int`. A method can be
generic itself (`Type::genericFunction({u}, ...)`, inferred at each call). The type arguments can be functions and tuples:
a signal with a handler, `connect(handler : (T) -> none)`, takes several values as a tuple (`ui::Signal<(int, string)>`,
the handler `(p) => ... p.0 ... p.1`); a handler kept by the host is a `Value` (`Value::fromConstant(vm, argument,
type)`), called with `Vm::invoke()` (from a call of the host into the program, not from its top-level code), whose
arguments of a type parameter can be any value. A `Value` of an enum is its `int`: a host that gives back to the program
values whose type it does not know (the value of a `ui::Property<T>`, of a signal) keeps them as `TracedValue`s and
calls with `Vm::invokeConstant(function, constants)`, which passes the constants as they are and returns a
constant, or the error. Instances are tagged with their type arguments where they go into a
union, so `ui::Property<int> | ui::Property<string>` are told apart by `is` and `match` (as the generic classes of the
scripts; a test that the type does not determine is E0350: `m is ui::ListModel<int>` for a `ui::Model`). With the
typed API, `ClassBuilder::typeParameters()` and `base(builder, typeArguments)`; the members that use the type parameters
are declared through `native()`. A `.ikb` file records the type parameters of the generic classes of the host and the
bases with their type arguments (4.20): the reader refuses it when they changed.

A value of a script kept in the data of the host (a handler of a signal) is held as a `Traced` value: see "Values held
by the host" below.

### Classes of the scripts that extend a class of the host

A class of the host with a constructor can be extended by the scripts (a component written in Ikizama on top of an item
of the host):

```ikizama
import ui;

class Counter : ui::Item {
    var count : int = 0;
    fun init(name : string) {
        super.init(name); // the constructor of ui::Item makes the data of the host
        this.width = 40;  // the properties and methods of ui::Item are members
    }
    override fun paint(times : int) : string {
        return "counter " + super.paint(times);
    }
}
```

The instance is one object of the VM: the fields of the script and, in a hidden first field, the data that the
constructor of the host made. While `super.init(...)` runs the constructor, its `NativeContext::makeInstance()` of the
class gives the data to the instance of the script and returns that instance (the first instance of the class that the
constructor makes): the constructor sees the object the script will use. The host sees the instance as an instance of
its class: its methods and properties get it as their first argument and read the data with `hostData<T>()` (also
`Value::hostData<T>()`); the finalizer of the data runs when the instance is collected.

The host declares the methods that the scripts can override, after declaring them: `NativeClass::overridable({"paint"})`
(`ClassBuilder::overridable()`; a redefinition of one by a subclass of the host is overridable too). Every call of such
a method on an instance of a class of the scripts that overrides it runs the override: from the scripts, also through
the class of the host (`const it : ui::Item = c; it.paint(2)`), and from the host, which calls a method by its name with
`NativeContext::callMethod(instance, "paint", arguments)` in a native function or `Vm::callMethod(value, "paint", {2})`
(the arguments checked against the method of the host). `super.paint(...)` in the script runs the method of the host.
The other methods and the properties always run the code of the host (a script cannot override them: E0252). The
constraints of the class of the host (`equals`, `compare`, `hash`, `toString`) apply to the instances of the subclasses
too, its operators do not.

A class of the host without constructor cannot be extended (E0230). A `.ikb` file names the class of the host among the
bases of the class of the script (4.21): the reader refuses it when the class of the host or its bases changed.

## Compiled libraries

Scripts can import compiled libraries ([libraries.md](libraries.md)) given by the application:

```cpp
using ::ikizama::core::common::MemoryLibraryLoader;

MemoryLibraryLoader libraries(&registry);             // the same natives as the VM
Vm vm(Options{.natives = &registry, .libraries = &libraries});
auto bytes = vm.compileLibrary(source, "greetings", "1.0.0", "greetings.iki");   // or the bytes of a .ikl file
libraries.add("greetings", bytes.value());
auto program = vm.compile("import greetings;\n...");
vm.run(program.value());
```

`FileLibraryLoader({directories}, &registry)` reads the `.ikl` files of directories instead. `run()` links the program
to its libraries first: a library that is missing or incompatible with the version the program was compiled with is
an error of kind `Link` (E0600–E0603), and nothing runs. The libraries run once, before the program; the host sees the
exports of the program, not the ones of its libraries.

## Declarations of the native modules

The tools of Ikizama (`ikizamac`, `ikizama-dev`, `ikizama-lsp`, `ikizama-dap`, the VS Code extension) know the standard
library, not the modules of an application: a script with `import stage;` does not compile with them, and the editor
shows it full of errors. The application gives them the **declarations** of its modules: a JSON file with their
signatures (functions with their overloads, parameters and default values; classes with their type parameters, base,
constructor, methods, overridable ones, properties, static functions and constants, the constraints they implement;
enums; constants; attributes) and their documentation, written from its registry at build time.

**With CMake**, one line: `ikizama_natives()` (given by the package, `find_package(ikizama)`, and by this project) builds a
small program that calls the function the application already has to fill its registry, and writes the file. Nothing
changes in the code of the application: the function only needs to be in a library, or in sources that can be listed.

```cmake
find_package(ikizama CONFIG REQUIRED)

add_library(stage STATIC stage.cpp)               # const NativeClass& stage::addStage(NativeRegistry&)
target_link_libraries(stage PUBLIC ikizama::embed)
add_executable(game main.cpp)
target_link_libraries(game PRIVATE stage)

ikizama_natives(stage                              # writes <build>/stage.natives.json
    FUNCTION stage::addStage                      # called with an ikizama::embed::NativeRegistry&
    HEADER stage.h                                # where it is declared
    LIBRARIES stage                               # where it is defined (or SOURCES ...)
    TARGET game                                   # building the game writes the declarations too
    INSTALL_DESTINATION ${CMAKE_INSTALL_DATADIR}/ikizama/natives)
```

The other arguments: `MODULES` (the modules written; default: every module the function adds except the ones of the
standard library), `OUTPUT` (the file), `SOURCES` (compiled into the generator). The target `<name>-natives` holds the
path in its property `IKIZAMA_NATIVES_FILE`. The generator runs at build time (through `CMAKE_CROSSCOMPILING_EMULATOR`
when cross-compiling). The example [examples/embedding](../examples/embedding) uses it.

**Without CMake**, the same file from C++: `writeNativeDeclarations(registry, {"stage"})`
(`ikizama/core/common/nativedeclarations.h`) returns its text.

**The documentation** shown by the tools (hover, completion, signature help) is given with `document()`:

```cpp
Library stage(registry, "stage");
auto actor = stage.klass<Actor>("Actor").method("greet", ...)
                 .document({}, "Someone on the stage.")          // the class
                 .document("greet", "What the actor says first."); // a method, property, static function, constant, `init`
stage.document({}, "The stage of the scenes.").document("Mood", "How an actor feels."); // the module, a function, ...
```

(the properties also take it as their last argument).

**The tools** read the declarations given with `--natives <file or directory>` (repeatable; a directory: its `.json`
files), then the ones of the paths in the environment variable `IKIZAMA_NATIVES`, then the ones in
`share/ikizama/natives` of their installation (`<prefix>/bin/ikizamac` reads `<prefix>/share/ikizama/natives`, where
`INSTALL_DESTINATION` above puts them); the first declaration of a module wins. In VS Code: the setting
`ikizama.natives`.

```
ikizamac --natives build/stage.natives.json scene.iki     # scene.ikb, run by the application: vm.loadFile("scene.ikb")
```

The `.ikb` compiled with the declarations is the same as the one compiled by the application (its native functions are
named by name and type, resolved by the application when it loads the file). The tools have no code of the functions:
`ikizama-dev run` (and `ikizama-dap`) of a program that calls one stops it with E0516.

**Debugging in the application**: `ikizama::dap::Session` (the debug adapter without its input and output, `ikizama/dap/session.h`:
the library `ikizama::dap` of the package; `ikizama-gui` is made this way)
takes the registry of the application (`Options::natives`) and the way the program runs
(`Options::run`: called with the function that runs it, which the application calls on the thread it chooses, its main
thread for example, while another thread passes the messages of the client to `handle()`). An application whose
program goes on after its top level (an event loop) has three more hooks: `Options::prepare` receives the VM made for the
program before it compiles (to attach the natives that need their VM), `Options::afterTopLevel` runs on the thread of the
program after a top level without errors and before its end is reported (the event loop there: its handlers stop at the
breakpoints too), and `Options::stop` is called when the session stops the program (to end that loop; the GUI quits its
application). A runner of the application
started with an option like `--dap` is then the debug adapter of its scripts: in VS Code, `"debugAdapter":
["ikizama-gui", "--dap"]` in `launch.json`, or the settings `ikizama.debugAdapter.path` and `ikizama.debugAdapter.arguments`.

**The format** (version 1), for the curious and for the other tools: an object `{"ikizama-natives": 1, "modules": [...]}`;
each module has a `name` and, when it has them, `documentation`, `enums` (`name`, `members` as `[name, int]` pairs),
`classes` (`name`, `typeParameters` such as `'T:ordered`, `base` as a type, `implements`, `constructor` with its
`parameterTypes`, `properties` with `readOnly` and `tracking`, `methods` with `overridable`, `staticFunctions`,
`constants`, `container`, `immutable`), `functions` (`name`, `type`, `parameters` with their `default` values, `convertsToText`,
`pure`), `constants` (`name`, `value`), `attributes` (`name`, `targets`, `parameters` with `kind`, `positional`,
`required`) and `components`. Types are written in the compact
form of the bytecode (`(string,int)->none`, `list<stage::Prop>`, `#stage::Mood` for an enum, `'T` for a type parameter);
the bases of a class come before it. A file that cannot be read stops `ikizamac` (exit code 66) with the reason.

**Components.** The files of components (`.ikui`, [gui/docs/ikui.md](../../gui/docs/ikui.md)) are compiled
against a module of the host that declares its items, `NativeModule::components({item, property, signal})`: the root
class of the items, the generic class of the properties (`Property<T>`, a constructor `(value, name)` and a property
`value`) and of the signals (`Signal<T>`, a constructor without arguments, `connect(handler)` and `emit(value)`), and the
hidden functions that the code of the components calls (`$object`, `$bind`, `$onChanged`, `$touched`, `$input`, `$add`, `$repeat`,
`$select`, `$show`, `$completed`, `$mark`, `$complete`; their types and meanings are in the module `ui` of the GUI,
`gui/src/module/components.cpp`, and in a smaller form in `ikizama/tests/core/global/src/componentsmodule.cpp`). What
the compiler needs to know besides: how a binding follows each property (`NativeClass::tracking()`: `Followed` by its
name, `Constant` never changes, `Dynamic` known only when it runs, the default), the functions that read no property
(`NativeModule::pure()`, `NativeClass::pure()`: a value made with them alone is constant; the standard library is
pure), the classes of values whose methods are pure too (`NativeClass::immutable()`: `theme.accent.withAlpha(0.1)`
follows `theme.accent` alone), the property of a class that holds the objects written inside it (`NativeClass::container()`, the `content` of a
window). All of it is in the declarations, so `ikizamac --natives` compiles the components of an application.

## Limits and sandbox

`Options` sets:

- `natives`: the libraries the scripts can import (no `io` for untrusted scripts);
- `libraries`: the compiled libraries the scripts can import (above);
- `stepLimit`: loop iterations and calls of each run and of each call from the host (E0504), so that a script in an
  endless loop does not block the application;
- `memoryLimit`: approximate bytes of the objects of the program (strings, instances, closures, the growth of the
  containers); above it the garbage collector frees everything unreachable, and if the program is still above it the
  run fails with E0506, which a script can catch;
- `maxCallDepth`: nested calls (E0502);
- `onOutput` or `output`: where `io::print` writes (a callback is called at each print);
- `onErrorOutput` or `errorOutput`: where `io::eprint` writes (`std::cerr` by default);
- `input`: what `io::readLine` and `io::readAll` read: none by default, so a script cannot block the application
  waiting for a console it does not have; a console application passes `&std::cin`;
- `arguments`: the arguments of the program, `os::args()` (`Vm::setArguments()` changes them later);
- `permissions`: what the scripts may access outside the VM (below);
- `deterministic`: a `DeterministicOptions` (`now`, milliseconds since 1970; `seed`) makes the runs deterministic
  ([tools.md](tools.md), "Deterministic runs"): the time moves with the steps of the program, the random numbers come from
  the seed, the zone is UTC, the environment has only the variables that `permissions` names. Every `run()` starts from the
  options again, a `call()` goes on from there. A function of the application that asks for the time or for random numbers
  finds them in `NativeContext::determinism()` (`now()`, `elapsed()`, `random()`), `nullptr` in an ordinary run;
- `compilerOptions`: warnings, warnings as errors; `shownComponent`, the component that a file of components run as
  a program shows instead of its last exported one (the preview of the GUI; E0267 when there is no such component).
  `Vm::setCompilerOptions()` changes them for the next compilations. `Program::components()` lists the components of
  the main file (name, base, exported, the attributes of the modules written before them, the line and column), as
  compiled from its sources.

**`os::exit`.** A script that calls `os::exit(code)` ends at once (no `catch`, no `finally`): `run()` or
`call()` returns the error `Error::Kind::Exit` (code E0519) with `Error::exitCode`, and nothing is printed. A console
application exits with the code; another one decides what it means (the end of a script, not a failure when it is 0).

```cpp
auto result = vm.run(program);
if (!result && result.error().kind == Error::Kind::Exit) {
    return result.error().exitCode;
}
```

**Permissions.** Leaving a module out of `natives` keeps all of it from the scripts (`fs` and `os` reach the
disk and the environment, `io` only the console); the permissions are finer: the
functions that read or write files, the environment variables, the network or start programs check them, and a VM
grants **nothing** by default (as the command-line tools, [tools.md](tools.md), "Permissions"). The console needs no
permission.

```cpp
Permissions permissions;
permissions.allow(PermissionKind::Read, "saves");          // the folder, with everything below it
permissions.allow(PermissionKind::Env, "LANG");            // one variable
Options options;
options.permissions = std::move(permissions);              // or Permissions::all()
Vm vm(std::move(options));
vm.setPermissions(Permissions::all());                     // changed later, between runs or calls
```

`Permissions::parseOption("--allow-read=saves")` reads the options of the command line, `options()` writes them back.
A missing permission makes the function return the `error` E0518 with the option to grant in its message (a runtime
error when it cannot return an error). The functions of the application use the same mechanism:

```cpp
// A whole kind, whatever the arguments: checked by the VM before the call.
Library(registry, "secrets").function("token", [] { return std::int64_t{42}; }).permission("token", PermissionKind::Env);

// A target that depends on the arguments: checked by the function before it does anything (no partial access).
module.add("read", Type::function({STRING}, Type::unionOf({STRING, ERROR})),
           [](NativeContext& context, std::span<const Constant> args) {
               const auto& path = *args[0].p.data.as.ikiObject->toRawStringPtr();
               if (auto denied = context.require(Permission::read(path))) {
                   return *denied;                            // the error value E0518
               }
               return context.makeString(readFile(path));
           });
```

A path is made absolute against the current directory, normalized and its symbolic links resolved, both when it is
granted and when it is checked: `saves/../config` and a link inside `saves` that points outside are refused.

`Vm::interrupt()` is thread-safe: another thread stops the running code at its next loop iteration or call (E0507).
An application that measures the time gives it, `interrupt(5s)`, and the error says that the program ran for longer than
that. An interruption that comes when the run has just ended stops the next one: `Vm::cancelInterrupt()`, once the
clock is stopped, forgets it.
A script cannot catch the limits on its time (E0504, E0507) with `try`/`catch`; its `finally` blocks do not run
either. The memory limit (E0506) is an ordinary runtime error: a script can catch it and let go of data.

## Values held by the host

A `Value` pins its function or instance: it is a root of the garbage collector until the `Value` goes. That is right for
the values the application itself holds (a callback of the engine, the root of a tree), but not inside the data of an
instance of the host: an item that holds the closure of its handler, which captures the item, would be a cycle that is
never collected. The data holds such values as `Traced`, and its class lists them in a trace function:

```cpp
struct Button
{
    Traced onClick;
    std::vector<Traced> listeners;
    Weak watched;
};

const auto handler = Type::function({}, Type());
auto button = ui.klass<Button>("Button")
                  .constructor([] { return Button(); })
                  .trace([](const Button& b, Tracer& tracer) {
                      tracer(b.onClick);
                      for (const auto& listener : b.listeners) {
                          tracer(listener);
                      }
                  });
button.native().method("onClick", Type::function({handler}, Type()), [handler](NativeContext& context, auto args) {
    hostData<Button>(args[0])->onClick.set(context, args[1], handler);
    return createConstant();
});
// Later, on a click: vm.invoke(data.onClick.get(vm)), or vm.machine().call(data.onClick.get(), {}) while a native
// function runs.
```

- **Traced** (`TracedValue` in `native.h`): alive while an instance of the host whose data holds it is alive. The
  marking of the instance calls the trace functions of its class and of its bases (`NativeClass::trace()`,
  `ClassBuilder::trace()`), which list the traced values with `tracer(value)`; so a cycle host ↔ script is collected
  when nothing else reaches it. Also in the data of an instance of a class of the scripts that extends the class.
- **Weak** (`WeakValue`): never keeps its value alive; once the garbage collector frees it, the handle is empty
  (`empty()`, `get()` returns none). The values that are not objects (none, bool, int, real, string copies) are never
  emptied. A `Weak` cannot be given to a tracer (a compile error).
- `set(vm, value)` takes a `Value`, `set(context, constant, type)` an argument of a native function; `get(vm)` returns
  a `Value` (which pins the value while it lives), `get()` the `Constant`. The host writes the handles only through
  `set()`, copies and assignments (a copy is another handle to the same value): there the incremental garbage collector
shades the value of a `Traced` while it is marking (its write barrier), so the instance that holds it can be
  traced already. What a trace function lists can also change without writing a handle (a vector of `Traced` moves to
  another instance, a child enters a tree): the trace functions run again at the end of the marking, so they are quick and
  list what the data holds at that moment.
- A collection empties every handle whose value it found unreachable, before it frees anything. A handle never refers
  to a freed object: a `Traced` that the trace function forgot, or held by data that outlived its instance (the host
  kept a `std::shared_ptr` of the data after the script dropped the instance), reads none after the next collection;
  data that must keep a value alive by itself holds a `Value`. When the VM is destroyed its handles become empty;
  destroying them later is safe.

**Finalizers.** The deleter of the data of an instance is its finalizer: it runs when a collection frees the instance
(or when the VM is destroyed, or when the host drops the last `std::shared_ptr` of data it shares). In a collection:

- the finalizers run after the marking, in no particular order, also inside a cycle: the objects of a cycle are freed
  by the same collection, and when a finalizer runs its handles to them are already empty;
- an object cannot be resurrected: the handles to the objects of the collection are empty, and the VM refuses to run
  or allocate during a collection (`run()`, `call()`, `invoke()`, `callMethod()` return a Usage error, `newInstance()`
  a none value, `collectGarbage()` does nothing; `NativeContext::makeString()`, `VirtualMachine::call()`, ... throw
  `std::logic_error`);
- a finalizer must not throw; a trace function must not call the VM nor change the handles.

**Threads.** The handles belong to the thread that runs their VM (the one that started its last run or call from the
host): setting, reading, copying or destroying a handle on another thread is a bug, checked by an assertion in Debug
builds.

## Garbage collection

The garbage collector of a VM is incremental: a cycle is spread over small steps that run while the scripts allocate
(a step after about 16 KB of allocations), so a script pauses for a step, never for a whole collection, whatever the
size of its heap. A cycle starts when the heap holds twice the bytes that were alive after the last one; its steps do
four times the work of what was allocated meanwhile, so it ends before the heap grows much. The steps run on the
thread of the VM, inside the runs and calls of its scripts: never on another thread.

`Vm::collectGarbage()` finishes the cycle in progress and runs a whole one (everything unreachable now is freed): for
a moment where a pause does not matter (a level loaded, a test). `vm.machine().gcStatistics()` gives the cycles, the
steps, the time spent and the longest step (`ikizama-dev run --gc-stats` prints them for a script).

The values of the scripts that the host holds (`Value`, `Traced`, `Weak`) need nothing more: a `Value` is a root,
and the handles go through their write barrier.

## Threads

A VM has no global state: different VMs can run in different threads at the same time; one VM is used by one thread
at a time. A `Program` is immutable and can be run by several VMs, also in different threads. A program can be
compiled once and saved (`Program::bytecode()`, the `.ikb` format) to be loaded later without the compiler
(`Vm::load()`).

A thread that compiles needs a stack of at least 1 MB, the one of the main thread on Windows: macOS gives 512 KB to the
threads made without asking for more (`std::thread`), less than the nesting that the compiler accepts. To run a program any stack is
enough: near its end the program stops with a "stack overflow" (E0502).

## Debugging

`ikizama/debugger.h` debugs the scripts of a VM: `ikizama::embed::Debugger` attaches to a `Vm` until it is
destroyed. The debug adapter `ikizama-dap` ([tools.md](tools.md)) is built on it; an application can use it for its own
debugging tools.

```cpp
#include <ikizama/debugger.h>

ikizama::embed::Vm vm;
auto program = vm.compileFile("game.iki");
ikizama::embed::Debugger debugger(vm);
debugger.setProgram(program.value());
debugger.setBreakpoints("game.iki", {{12}, {20, "score > 100"}});
debugger.onStop = [&](const ikizama::embed::Debugger::Stop& stop) {
    for (const auto& frame : debugger.frames()) {
        // frame.name, frame.location.file, .line, .column; debugger.scopes(frame.id), debugger.variables(...)
    }
    auto value = debugger.evaluate("player.health", 0);
    return ikizama::embed::Debugger::Resume::StepOver;
};
vm.run(program.value());
```

- The program stops on the thread that runs it: `onStop` is called there (with the reason: a breakpoint, a step, a
  pause, a runtime error before it unwinds) and the program goes on when it returns, as the returned `Resume` says
  (`Continue`, `StepIn`, `StepOver`, `StepOut`). While it is stopped, `frames()`, `scopes()`, `variables()`,
  `evaluate()` and `setVariable()` describe and change it; their ids are valid until `onStop` returns.
- A step in or over that would leave a function with a return type (not an initializer) stops first at its end (the
  closing brace, or the expression of `(x) => x + 1`), before its frame goes: `Stop::returnValue` is the value it
  returns, also the first variable of its `Locals`, `(return value)` (read-only). The next step goes on in the caller.
- `setBreakpoints(file, ...)` replaces the breakpoints of a file: a line (the first statement at it or after it, or the
  closing brace of a function: it stops when the function returns, with `Stop::returnValue`), a condition, a hit condition (`5`, `>= 5`,
  `% 5`, ...) or a log message (`onLog` receives it, the program does not stop). `setErrorFilter()` chooses the runtime
  errors that stop the program (`Uncaught`, the default, `All`, `None`), `pause()` stops it at its next statement
  (before a run: at its first one). These three can be called from any thread.
- `evaluate(expression, frame)` compiles the expression (or an assignment) into the program at the place of the frame
  and runs it there, with the names visible at that place: it needs the sources of the program, so a program loaded
  from a `.ikb` file can be stopped and inspected but not evaluated.
- `checkExpression()` says whether an expression, or a condition, compiles at a breakpoint without running anything;
  `functions()` and `hasFile()` what the program has. `traceCalls(names)` gives the calls of the functions to `onCall`
  (with the arguments) and `onReturn` (with the value) without stopping the program.
- The compiler writes the debug information of every function (its id, the names and lifetimes of its locals, the
  names of its upvalues, the places of its statements) into the `.ikb` and `.ikl` files (format 4.17,
  [bytecode-format.md](bytecode-format.md)); without a debugger the VM runs its usual loop and never looks at it.
- `restartFrame()` and the frames that run old code after `Vm::reload()`: see "Edit and continue" below.

## Edit and continue

`Vm::reload(program)` replaces the program of a VM, while its values live on, with the same program compiled
again from its changed sources: an application reloads its scripts when their files change, a debugger applies the
changes of the files saved while the program is paused.

```cpp
auto changed = vm.compileFile("game.iki");          // the sources as they are now
if (changed) {
    auto reloaded = vm.reload(changed.value());
    if (!reloaded) {
        log(reloaded.error().text);                 // the changes that cannot be applied: nothing changed
    }
}
```

- The functions are matched by their place in the program (the module, the enclosing functions, the name; for an
  anonymous function its order in the enclosing one). A function whose code changed keeps its identity and runs the new
  code from its next call: the closures already made (with what they captured), the methods of the classes, the
  functions that the host holds (`Value`) and the exports. The new functions are reached through the code that changed.
  The top-level code does not run again: the top-level variables keep their values.
- The changes that the values of the program depend on are refused (`Error::Kind::Reload`, a diagnostic for each, codes
  E0700–E0705 of [errors.md](errors.md)): the signature of a function, the variables it captures, the top-level
  variables and functions (new, moved, another type), the classes (fields, methods, base, constraints), the enums, the
  names imported from compiled libraries. Nothing is applied then.
- A frame that runs a changed function goes on with the old code until it returns (as do the generators already
  started); `Reloaded::changed` lists the changed functions, `Reloaded::oldFrames` the frames left on the old code, and
  `Reloaded::topLevel` says that the top-level code changed: a host that wants it to run runs the program again
  (`vm.run(program)`, the hot reload of the GUI does it).
- `Program::paths()` gives the path of each source file, as the module loader identified it: the files to watch.
  A host that writes the constants of its natives outside of a call of theirs (the values it carries from one program to
  the next) has the VM as their context, `Vm::context()`.
- Both programs must be compiled from their sources (a program loaded from a `.ikb` file has no description of its
  declarations: `Usage` error). On success `program` refers to the running functions and becomes the program of the VM.
- Call it between runs and calls, from a debugger's `onStop`, or from a native function (the frames that run keep
  their code).

Under the debugger, the frames that run old code have `Frame::oldCode` (their variables are shown, nothing can be
evaluated there), and `Debugger::restartFrame(frame)` starts a frame again from the start of its function, with its new
code: the frames above it go (their `finally` blocks do not run, their generators end), the parameters keep their
current values (an assignment to a parameter is kept, as in the JVM), and when `onStop` returns the program runs to the
first statement of the function and stops there (`StopReason::Restart`). The script, a generator once started, and a
frame below a native function that called the program (or below a method that an instruction called, like `equals` for
`==`) cannot be restarted (`Frame::canRestart`); a frame stopped at a runtime error can, which retries the call after a
fix.

## Profiling

`Vm::startProfile()` records where the scripts spend their time, from the next run or call on, and `stopProfile()` gives
what was recorded: the tree of the calls as plain data, in `Profile`.

```cpp
vm.startProfile();                   // ProfileOptions: the interval of the samples, or every call measured
vm.run(program);
vm.call("update", 0.016);
const auto profile = vm.stopProfile();

const auto summary = summarize(profile);     // the times of the functions and of the lines, the waits
std::cerr << profileText(profile);           // the summary as text
std::ofstream("scripts.cpuprofile") << cpuProfile(profile);   // the file that VS Code opens
```

The time between two calls of the application is not recorded; the one of a host function called by a script is, under the
name of the function. The code that a host function runs in the same `Vm` is in the tree below it. A module that has
functions that only wait says so with `NativeModule::waits(name)`: their time is kept apart. Without a profile the scripts run at
their full speed; while one is recorded there is one more thread, which only wakes up at each interval. The format of the file and what
the times mean are in [tools.md](tools.md), "The profile of the time".

The memory is recorded with `ProfileOptions::memoryInterval`, the bytes between two samples; `time = false` leaves the times out:

```cpp
ikizama::embed::ProfileOptions options;
options.memoryInterval = ikizama::embed::ProfileOptions::DEFAULT_MEMORY_INTERVAL;   // 64 KB
vm.startProfile(options);
vm.run(program);
const auto profile = vm.stopProfile();     // profile.memory: the memory in the time, the samples and when they were freed

const auto summary = summarizeMemory(profile);   // by function, by line, by type
std::cerr << memoryText(profile);
std::ofstream("scripts.heapprofile") << heapProfile(profile);
```

`stopProfile()` collects the garbage first, so that what is in use at the end is really in use (not when a function called by the script
stops it). `ProfileOptions::onProgress` is called while the scripts run, every `progressInterval`, with the profile so far and the
latest points of the memory (`progressLine()` writes them as `--profile-live`): it must not use the `Vm`. `Vm::memoryByType()` counts the
objects in use now, with or without a profile.

An application whose event loop is a function that the script calls (`ui::run()` of the GUI) declares it with
`NativeModule::waits(name)` and calls `Vm::profileApplication(false)` before it waits for an event and `profileApplication(true)`
after: its own work between two waits is then `(application)`, not a wait. While a profile is recorded `Vm::profile()` is what there is so
far and `profileTime()` the time on its clock; `profileProgress()` calls `onProgress` now, at a moment that suits the application.
`Vm::placeOf(function)` says where a function of the script is written, for the messages about a callback. The last parameter of
`cpuProfile()` and of `progressLine()` adds members of the application to the JSON.

## Tests of the scripts

`Vm::runTests(program, options)` runs the tests of a program compiled from its sources: the `#[test]` functions of
its main file ([grammar.md](grammar.md), "Tests"). It is the runner of `ikizama-dev test` ([tools.md](tools.md)); an
application runs the tests of its scripts with its own natives (a GUI runner gives them its headless window):

```cpp
ikizama::embed::Vm vm(options);                       // the natives, permissions and output of the application
auto program = vm.compileFile("tests/menu.iki");
for (const auto& test : program.value().tests()) {   // without running: name, function, file, line, column
    std::cout << test.name << "\n";
}
ikizama::embed::TestOptions testing;
testing.updateSnapshots = bless;                     // write the snapshots that are new or different
testing.filter = [](const ikizama::embed::TestCase& test) { return test.name.starts_with("menu"); };
testing.onResult = [](const ikizama::embed::TestResult& result) { /* progress */ };
auto report = vm.runTests(program.value(), testing);
if (report && report.value().passed()) { /* every test passed */ }
```

- The top-level code runs first (as `run()`: the program becomes the program of the VM); if it fails, `TestReport::error`
  says why and no test runs. Then each test, in the order of the declarations, in the same VM: they share the variables
  of the program. `onStart` and `onResult` are called around each one (the output of a test is what `Options::onOutput`
  receives between them).
- `TestResult::outcome`: `Passed` (the test returned, without an error for a test declared `error?`), `Failed` (E0527:
  `assert`, `test::snapshot`, `test::fail`) or `Error` (another runtime error, or an error returned: its message starts
  with `the test returned an error: `); `error` is the error with its stack trace.
- The snapshots of `test::snapshot` are kept in `TestOptions::snapshotDirectory`, by default
  `<main file without extension>.snapshots` next to the main file (when it is a file of the disk), one `<name>.txt` each;
  the runner reads and writes them whatever `Options::permissions` says. Without a directory (a program compiled from a
  string) `test::snapshot` fails with E0528. `TestResult::writtenSnapshots` lists the ones written by `updateSnapshots`,
  `TestReport::unusedSnapshots` the files that no test compared (when every test ran).
- A test fails (`Outcome::Failed`) on the errors of the assertions, `E0527`; any other runtime error is an `Error`. The
  host adds the codes of its own assertions with `TestOptions::failureCodes` (`ui::test` fails with `U0006`).
- An application that runs each test in a VM of its own (`TestOptions::filter`) keeps the snapshots itself, so that a
  name used twice and the files nobody compares are seen across the runs: `SnapshotFiles::forProgram(program, {},
  bless)`, given to each run as `TestOptions::snapshots`; `unused()` at the end. `setUpdateCommand()` is the command that
  the message of a new snapshot names, `claim(file)` and `addWritten(name)` count the files that the application compares
  itself in the folder (the images of `ikizama-gui test`).
- A program loaded from a `.ikb` file has no list of its tests (`Program::tests()` is empty, `runTests()` a `Usage`
  error). `Program::sources()` gives the source files of a compiled program, to render the diagnostics of the errors
  with `DiagnosticRenderer` (with colors, as `ikizama-dev test` does).

## The GUI

An application whose interface is written in Ikizama with the widgets of the GUI (`import ui;`, `.ikui` files) uses the
C++ API of the GUI, `ikizama/gui.h` (`find_package(ikizama COMPONENTS gui)`), over this one: its own items drawn in C++,
models for the views, surfaces drawn with SDL_GPU ([../../gui/docs/embedding.md](../../gui/docs/embedding.md)).

## Compatibility

From the 1.0 on the API is compatible at the level of the sources in every 1.x ([compatibility.md](compatibility.md#the-c-api)): compile the
application again with each version.

## What there is not

A C API (with the native extensions); values of the host other than instances (the lists and maps of the scripts are made by the natives of `native.h`,
`NativeContext::makeList()`/`makeMap()`, not by this API);
asynchronous calls; reading a generator from the host directly (the host calls a function of the script that does).
