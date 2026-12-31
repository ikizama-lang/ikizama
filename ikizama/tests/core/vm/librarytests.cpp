// T28: compiled libraries (.ikl): compiled once, imported by name by programs and other libraries, linked by the VM
// when the program runs.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/core/vm/linker.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::vm;

namespace {

const NativeRegistry& natives()
{
    return ikizama::core::stdlib::standardLibrary();
}

// The diagnostics of a failed compilation, one "code message" per line.
std::string errorsOf(const Compilation& compilation)
{
    std::string text;

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        if (diagnostic.severity == Severity::Error) {
            text += diagnostic.code + " " + diagnostic.message + "\n";
        }
    }

    return text;
}

// Compiles a library (its main file is <name>.iki; modules from files, when given).
std::vector<std::byte> compileLibrary(const std::string& name,
                                      const std::string& version,
                                      const std::string& source,
                                      const LibraryLoader* libraries = nullptr,
                                      const MemoryModuleLoader& files = {},
                                      std::vector<CompilationOptions::LibraryFile> more = {})
{
    CompilationOptions options;
    options.libraryFiles = std::move(more);
    options.natives = &natives();
    options.libraries = libraries;
    options.libraryName = name;
    const auto compilation = compileProgram(name + ".iki", name + ".iki", source, files, options);

    if (!compilation.succeeded()) {
        ADD_FAILURE() << "the library " << name << " does not compile:\n" << errorsOf(compilation);
        return {};
    }

    BytecodeWriter::Options writer{true, name + ".iki", {}, LibraryInfo{name, version}};

    for (std::size_t i = 1; i < compilation.sources.size(); ++i) {
        writer.otherSources.push_back(compilation.sources[i].name());
    }

    return BytecodeWriter(writer).write(*compilation.script);
}

struct Outcome
{
    // Empty when it compiled.
    std::string compileErrors;
    std::string output;
    // The code of the link or runtime error.
    std::string error;
    std::string message;
    std::vector<std::string> notes;
    std::string trace;
    // The .ikb form of the program.
    std::vector<std::byte> bytecode;
};

// Runs the bytes of a program (read back as the VM executable does), linked with the libraries.
void runBytecode(Outcome& outcome, std::span<const std::byte> bytes, const LibraryLoader& libraries, bool gcStress)
{
    const auto program = BytecodeReader(&natives()).read(bytes);
    std::ostringstream out;

    try {
        const auto linked = link(program.script, program.sourceNames, &libraries);
        VirtualMachine vm(out);
        vm.setGcStressMode(gcStress);
        std::ignore = vm.interpret(linked);
    } catch (const LinkError& e) {
        outcome.error = e.code();
        outcome.message = e.what();
        outcome.notes = e.notes();
    } catch (const VirtualMachineException& e) {
        outcome.error = e.code();
        std::string text;
        e.toString().toUTF8String(text);
        outcome.trace = text;
    }

    outcome.output = out.str();
}

// Compiles a program (main.iki, modules from files) with the libraries, then runs its .ikb form.
Outcome run(const std::string& source,
            const LibraryLoader& libraries,
            const MemoryModuleLoader& files = {},
            bool gcStress = false)
{
    Outcome outcome;
    CompilationOptions options;
    options.natives = &natives();
    options.libraries = &libraries;
    const auto compilation = compileProgram("main.iki", "main.iki", source, files, options);

    if (!compilation.succeeded()) {
        outcome.compileErrors = errorsOf(compilation);
        return outcome;
    }

    BytecodeWriter::Options writer{true, "main.iki", {}};

    for (std::size_t i = 1; i < compilation.sources.size(); ++i) {
        writer.otherSources.push_back(compilation.sources[i].name());
    }

    outcome.bytecode = BytecodeWriter(writer).write(*compilation.script);
    runBytecode(outcome, outcome.bytecode, libraries, gcStress);
    return outcome;
}

const char* const GEO = R"(
import io;
export var calls = 0;
export const UNIT : real = 1.0;
var hidden = 5;
export fun area(w : real, h : real) : real {
    calls = calls + 1;
    return w * h;
}
export fun count() : int { return calls + hidden - hidden; }
export namespace shapes {
    fun square(side : real) : real { return area(side, side); }
}
io::println("geo runs");
)";

} // namespace

TEST(LibraryTests, exportedNamesAndSharedState)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("geo", compileLibrary("geo", "1.0.0", GEO));
    const auto outcome = run(R"(
import io;
import geo;
use geo::shapes::square;
io::println(geo::area(2.0, 3.0));
io::println(square(3.0) + geo::UNIT);
io::println(geo::calls);
geo::calls = 10;
io::println(geo::count());
fun twice() : real { return geo::area(1.0, 1.0) * 2.0; }
io::println(twice());
io::println(geo::calls);
)",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, "geo runs\n6\n10\n2\n10\n2\n11\n");
}

// U20: the files of a library written in several files are one module.
TEST(LibraryTests, severalFiles)
{
    MemoryModuleLoader files;
    files.add("parts/units.iki", "export const SCALE = 10;\n");
    MemoryLibraryLoader libraries(&natives());
    libraries.add("shop",
                  compileLibrary("shop",
                                 "1.0.0",
                                 R"(
import io;
import "parts/units.iki";
export class Item {
    public var price : int;
    fun init(price : int) { this.price = price; }
    fun label() : string { return text(this); }
}
io::println("first");
)",
                                 nullptr,
                                 files,
                                 {{"parts/basket.iki", "parts/basket.iki", R"(
import io;
import "units.iki";
export class Basket {
    var items : list<Item> = [];
    fun add(price : int) { this.items.push(Item(price * units::SCALE)); }
    fun total() : int { var sum = 0; for (item in this.items) { sum += item.price; } return sum; }
}
io::println("second");
)"},
                                  {"text.iki", "text.iki", R"(
fun text(item : Item) : string { return $"{item.price} euros"; }
export fun basket() : Basket { return Basket(); }
)"}}));
    const auto outcome = run(R"(
import io;
import shop;
const b = shop::basket();
b.add(2);
b.add(3);
io::println(b.total());
io::println(shop::Item(7).label());
)",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, "first\nsecond\n50\n7 euros\n");
    // The names not exported stay private, whatever their file.
    EXPECT_NE(run("import shop;\nshop::text(shop::Item(1));\n", libraries).compileErrors, "");
    // The classes are named without their file: another file does not change the ones of the others.
    libraries.add(
        "plain",
        compileLibrary(
            "plain", "1.0.0", "export class A {}\n", nullptr, {}, {{"b.iki", "b.iki", "export class B : A {}\n"}}));
    const auto program = libraries.load("plain");
    ASSERT_TRUE(program);
    ASSERT_EQ(program->script->classes().size(), 2u);
    EXPECT_EQ(program->script->classes()[0].id, "%plain::A");
    EXPECT_EQ(program->script->classes()[1].id, "%plain::B");
}

TEST(LibraryTests, severalFilesErrors)
{
    const auto errors = [](const std::string& main, const std::string& other) {
        CompilationOptions options;
        options.natives = &natives();
        options.libraryName = "shop";
        options.libraryFiles = {{"other.iki", "other.iki", other}};
        return errorsOf(compileProgram("main.iki", "main.iki", main, MemoryModuleLoader(), options));
    };
    EXPECT_EQ(errors("export fun a() {}\n", "fun b() { a(); }\nb();\n"), "");
    // A name of two files is declared twice.
    EXPECT_EQ(errors("fun a() {}\n", "fun a() {}\n").substr(0, 5), "E0201");
    EXPECT_EQ(errors("import \"other.iki\";\n", "export fun a() {}\n"),
              "E0211 `other.iki` is a file of the library being compiled\n");
    EXPECT_EQ(errors("export fun a() {}\n", "import \"main.iki\";\n"),
              "E0211 `main.iki` is a file of the library being compiled\n");
    EXPECT_NE(errors("export fun a() {}\n", "fun b( {}\n"), "");
}

TEST(LibraryTests, typesAndPrivateNamesAreChecked)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("geo", compileLibrary("geo", "1.0.0", GEO));
    EXPECT_EQ(run("import geo;\nconst x : string = geo::area(1.0, 2.0);\n", libraries).compileErrors,
              "E0300 mismatched types\n");
    EXPECT_NE(run("import geo;\ngeo::hidden;\n", libraries).compileErrors, "");
    EXPECT_EQ(run("import geo;\ngeo::UNIT = 2.0;\n", libraries).compileErrors.substr(0, 5), "E0206");
    EXPECT_EQ(run("import geo;\ngeo::area = geo::area;\n", libraries).compileErrors.substr(0, 5), "E0202");
}

TEST(LibraryTests, classes)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("geo", compileLibrary("geo", "1.0.0", R"(
export class Point {
    public var x : real;
    public var y : real;
    fun init(x : real, y : real) { this.x = x; this.y = y; }
    fun sum() : real { return this.x + this.y; }
    fun moved(dx : real) : Point { return Point(this.x + dx, this.y); }
}
class Secret {
    public var code : int = 42;
    fun reveal() : int { return this.code; }
}
export fun origin() : Point { return Point(0.0, 0.0); }
export fun secret() : Secret { return Secret(); }
export fun total(p : Point) : real { return p.sum(); }
)"));
    const auto outcome = run(R"(
import io;
import geo;
const p : geo::Point = geo::Point(1.0, 2.0);
io::println(p.sum());
p.x = 5.0;
io::println(geo::total(p));
const m = p.moved;
io::println(m(1.0).x);
io::println(geo::origin().moved(2.0).sum());
io::println(geo::secret().reveal());
)",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, "3\n7\n6\n2\n42\n");
    EXPECT_NE(run("import geo;\ngeo::Secret();\n", libraries).compileErrors, "");
    EXPECT_EQ(run("import geo;\ngeo::Point(1.0, 2.0).z;\n", libraries).compileErrors,
              "E0216 the class `geo::Point` has no member `z`\n");
}

// T33: the generic functions of a library keep their type parameters and constraints in the .ikl file: the program
// infers them and checks the constraints.
TEST(LibraryTests, genericFunctions)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("algo", compileLibrary("algo", "1.0.0", R"(
import math;
import strings;
export fun largest<T : ordered>(items : list<T>) : T {
    var best = items[0];
    for (x in items) {
        if (x > best) {
            best = x;
        }
    }
    return best;
}
export fun apply<T, U>(x : T, f : (T) -> U) : U { return f(x); }
export fun show<T : printable>(x : T) : string { return $"<{x}>"; }
export fun widest<T : ordered>(a : T, b : T) : T { return math::max(a, b); }
export fun total<T : numeric>(items : list<T>, zero : T) : T {
    var sum = zero;
    for (x in items) { sum = sum + math::abs(x); }
    return sum;
}
export fun listed<T : printable>(items : list<T>) : string { return strings::join(items, "+"); }
)"));
    const auto outcome = run(R"(
import io;
import algo;
fun loud(x : int) : string { return $"{x}!"; }
io::println(algo::largest([3, 9, 4]));
io::println(algo::largest(["b", "a"]));
io::println(algo::apply(5, loud));
const r : string = algo::apply<int, string>(1, loud);
io::println(r);
const u : int | string = "u";
io::println(algo::show(u) + algo::show(2.5));
io::println($"{algo::widest("a", "b")} {algo::total([-1, 2], 0)} {algo::total([-0.5], 0.0)}");
io::println(algo::listed([1, 2]));
)",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, "9\nb\n5!\n1!\n<u><2.5>\nb 3 0.5\n1+2\n");
    EXPECT_EQ(run("import algo;\nalgo::largest([true]);\n", libraries).compileErrors,
              "E0324 `bool` is not ordered: it cannot be the type parameter `T` of `algo::largest`\n");
    // T33a: the constraint `printable` is kept too.
    EXPECT_EQ(run("import algo;\nalgo::show([() => 1]);\n", libraries).compileErrors,
              "E0324 `list<() -> int>` is not printable: it cannot be the type parameter `T` of `algo::show`\n");
    EXPECT_EQ(
        run("import algo;\nconst _x : string = algo::apply(1, algo::largest);\n", libraries).compileErrors.substr(0, 5),
        "E0322");
}

// T34: the classes of a library extended by the library, by another library and by the program; the methods of the
// library call the overrides of the program (the class objects hold the methods).
TEST(LibraryTests, inheritance)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("shapes", compileLibrary("shapes", "1.0.0", R"(
export abstract class Shape {
    protected var name : string;
    fun init(name : string) { this.name = name; }
    abstract fun area() : real;
    fun describe() : string { return this.name + " " + this.area(); }
}
export class Square : Shape {
    public var side : real = 1.0;
    override fun area() : real { return this.side * this.side; }
}
export fun total(shapes : list<Shape>) : real {
    var sum = 0.0;
    for (s in shapes) { sum = sum + s.area(); }
    return sum;
}
export fun square() : Shape { return Square("square"); }
)"));
    libraries.add("round",
                  compileLibrary("round",
                                 "1.0.0",
                                 R"(
import shapes;
export class Circle : shapes::Shape {
    public var r : real;
    fun init(r : real) { super.init("circle"); this.r = r; }
    override fun area() : real { return 3.0 * this.r * this.r; }
}
)",
                                 &libraries));
    const auto outcome = run(R"ikizama(
import io;
import shapes;
import round;
class Triangle : shapes::Shape {
    fun init() { super.init("triangle"); }
    override fun area() : real { return 0.5; }
    override fun describe() : string { return "a " + super.describe() + " (" + this.name + ")"; }
}
class Big : shapes::Square { override fun area() : real { return 100.0; } }
const all : list<shapes::Shape> = [Triangle(), round::Circle(1.0), shapes::square(), Big("big")];
for (s in all) { io::println(s.describe()); }
io::println(shapes::total(all));
const s : shapes::Shape = all[3];
if (s is shapes::Square) { io::println(s.side); }
)ikizama",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, "a triangle 0.5 (triangle)\ncircle 3\nsquare 1\nbig 100\n104.5\n1\n");

    EXPECT_EQ(run("import shapes;\nshapes::Shape(\"x\");\n", libraries).compileErrors,
              "E0238 the class `shapes::Shape` is abstract\n");
    EXPECT_EQ(run("import shapes;\nclass T : shapes::Shape { }\n", libraries).compileErrors,
              "E0237 the class `T` does not implement the abstract method `area`\n");
    EXPECT_EQ(run("import shapes;\nconst s = shapes::square();\ns.name;\n", libraries).compileErrors,
              "E0239 the field `name` of `shapes::Shape` is protected\n");
}

// T61: the static members of the exported classes (public and protected) and the `const` fields are in the .ikl;
// the importers read and assign the static variables of the library (one state), call its static functions.
TEST(LibraryTests, staticMembersAndConstFields)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("geo", compileLibrary("geo", "1.0.0", R"ikizama(
export class Point {
    public const x : real;
    public static var made = 0;
    public static const ORIGIN : Point = Point(0.0);
    protected static const SCALE = 10.0;
    static var secret = 1;
    #[deprecated("use `ORIGIN`")] static fun zero() : Point { return Point::ORIGIN; }
    static fun make(x : real = 1.0) : Point { return Point(x); }
    static fun peek() : int { return Point::secret; }
    fun init(x : real) { this.x = x; Point::made += 1; }
}
export namespace shapes {
    class Square { public static const SIDES = 4; }
}
export fun made() : int { return Point::made; }
)ikizama"));
    const auto outcome = run(R"ikizama(
import io;
import geo;
class Big : geo::Point {
    fun init() { super.init(2.0); }
    fun scaled() : real { return this.x * geo::Point::SCALE; }
}
io::println(geo::Point::made);
io::println(geo::Point::make().x + geo::Point::make(x: 3.0).x);
geo::Point::made += 10;
io::println(geo::made());
io::println(Big().scaled());
io::println(geo::Point::ORIGIN.x);
io::println(geo::shapes::Square::SIDES + geo::Point::peek());
const f = geo::Point::make;
io::println(f(5.0).x);
)ikizama",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "") << outcome.message << outcome.trace;
    EXPECT_EQ(outcome.output, "1\n4\n13\n20\n0\n5\n5\n");

    EXPECT_EQ(run("import geo;\ngeo::Point::secret;\n", libraries).compileErrors,
              "E0207 class `geo::Point` has no static member `secret`\n");
    EXPECT_EQ(run("import geo;\ngeo::Point::SCALE;\n", libraries).compileErrors,
              "E0239 the static constant `SCALE` of `geo::Point` is protected\n");
    EXPECT_EQ(run("import geo;\nconst p = geo::Point(1.0);\np.x = 2.0;\n", libraries).compileErrors,
              "E0206 cannot assign to the constant field `x`\n");
    EXPECT_EQ(run("import geo;\ngeo::Point::ORIGIN = geo::Point(1.0);\n", libraries).compileErrors,
              "E0206 cannot assign to constant `geo::Point::ORIGIN`\n");
    EXPECT_EQ(run("import geo;\ngeo::Point::x;\n", libraries).compileErrors, "E0217 the field `x` needs an instance\n");
}

// T63: the names of the parameters and their default values are in the .ikl: the importers call with names and leave
// arguments out, the functions of the library compute the defaults (also for the overrides in the program).
TEST(LibraryTests, contracts)
{
    // T34c: the constraints of the classes of a library: its derived and implemented methods called by the operators,
    // the maps and the text of a script; a subclass in the script inherits them or derives them again.
    MemoryLibraryLoader libraries(&natives());
    libraries.add("geo", compileLibrary("geo", "1.0.0", R"ikizama(
#[derive(ordered, key, printable)]
export class Point {
    public const x : int;
    public const y : int;
    fun init(x : int, y : int) { this.x = x; this.y = y; }
}
#[implements(printable, equatable)]
export class Name {
    const text : string;
    fun init(text : string) { this.text = text; }
    fun toString() : string { return "<" + this.text + ">"; }
    fun equals(other : Name) : bool { return this.text.toLower() == other.text.toLower(); }
}
export fun origin() : Point { return Point(0, 0); }
)ikizama"));
    const auto outcome = run(R"ikizama(
import io;
import math;
import geo;
#[derive(equatable, printable)]
class Labeled : geo::Point {
    public const label : string;
    fun init(label : string) { super.init(1, 2); this.label = label; }
}
io::println(geo::origin());
io::println(geo::Point(1, 2) == geo::Point(1, 2));
io::println(math::max(geo::Point(1, 2), geo::Point(0, 9)));
const seen : map<geo::Point, int> = {geo::origin(): 1};
io::println(seen[geo::Point(0, 0)]);
io::println($"{geo::Name("Ann")} {geo::Name("Ann") == geo::Name("ANN")}");
io::println(Labeled("a"));
io::println(Labeled("a") == Labeled("b"));
io::println(Labeled("a") < geo::Point(1, 3));
)ikizama",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "") << outcome.message << outcome.trace;
    EXPECT_EQ(
        outcome.output,
        "Point(x: 0, y: 0)\ntrue\nPoint(x: 1, y: 2)\n1\n<Ann> true\nLabeled(x: 1, y: 2, label: \"a\")\nfalse\ntrue\n");
}

TEST(LibraryTests, operators)
{
    // T34d: the operators of the classes of a library: their overloads and right-hand methods called by the operators of
    // a script, a type parameter that takes the class, a subclass in the script that overrides an overload.
    MemoryLibraryLoader libraries(&natives());
    libraries.add("geo", compileLibrary("geo", "1.0.0", R"ikizama(
#[derive(printable)]
#[implements(add, multiply, negate)]
export class Vector {
    public const x : int;
    public const y : int;
    fun init(x : int, y : int) { this.x = x; this.y = y; }
    fun add(other : Vector) : Vector { return Vector(this.x + other.x, this.y + other.y); }
    fun multiply(k : int) : Vector { return Vector(this.x * k, this.y * k); }
    fun multiply(other : Vector) : int { return this.x * other.x + this.y * other.y; }
    fun multiplyRight(k : int) : Vector { return Vector(k * this.x, k * this.y); }
    fun negate() : Vector { return Vector(-this.x, -this.y); }
}
export fun sum<T : add>(a : T, b : T) : T { return a + b; }
)ikizama"));
    const auto outcome = run(R"ikizama(
import io;
import geo;
class Scaled : geo::Vector {
    fun init(x : int, y : int) { super.init(x, y); }
    override fun multiply(k : int) : geo::Vector { return geo::Vector(this.x * k * 10, this.y * k * 10); }
}
const v = geo::Vector(1, 2);
io::println(v + geo::Vector(3, 4));
io::println(v * geo::Vector(3, 4));
io::println(2 * v);
io::println(-v);
io::println(geo::sum(v, v));
io::println(geo::sum(1, 2));
io::println(Scaled(1, 2) * 3);
io::println(v.multiply(5));
)ikizama",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "") << outcome.message << outcome.trace;
    EXPECT_EQ(outcome.output,
              "Vector(x: 4, y: 6)\n11\nVector(x: 2, y: 4)\nVector(x: -1, y: -2)\nVector(x: 2, y: 4)\n3\nVector(x: "
              "30, y: 60)\nVector(x: 5, y: 10)\n");
}

TEST(LibraryTests, genericClasses)
{
    // T35: the generic classes of a library: their type parameters and constraints, a generic base class with its type
    // arguments, used and extended by a script.
    MemoryLibraryLoader libraries(&natives());
    libraries.add("boxes", compileLibrary("boxes", "1.0.0", R"ikizama(
export class Box<T> {
    public var value : T;
    fun init(value : T) { this.value = value; }
    fun get() : T { return this.value; }
}
export class Named<T : printable> : Box<T> {
    public var name : string;
    fun init(name : string, value : T) { super.init(value); this.name = name; }
    fun text() : string { return $"{this.name}={this.value}"; }
}
export class Ints : Box<int> {
    fun init() { super.init(7); }
}
export fun wrap<T>(x : T) : Box<T> { return Box(x); }
export abstract class Visitable {
    abstract fun accept<R>(visit : (Visitable) -> R) : R;
    fun map<U>(f : (int) -> U) : U { return f(1); }
}
)ikizama"));
    const auto outcome = run(R"ikizama(
import io;
import boxes;
class Counter : boxes::Named<int> {
    fun init(count : int) { super.init("count", count); }
    override fun get() : int { return this.value + 100; }
}
const b = boxes::wrap(41);
io::println(b.get() + 1);
const c = Counter(5);
io::println(c.text());
io::println(c.get());
const box : boxes::Box<int> = c;
io::println(box.get() + boxes::Ints().get());
const s : boxes::Box<string?> = boxes::Box("x");
io::println(s.value ?? "-");
class Leaf : boxes::Visitable {
    override fun accept<R>(visit : (boxes::Visitable) -> R) : R { return visit(this); }
}
io::println(Leaf().accept((_v) => "visited") + Leaf().map((x) => x + 1).toString());
)ikizama",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "") << outcome.message << outcome.trace;
    EXPECT_EQ(outcome.output, "42\ncount=5\n105\n112\nx\nvisited2\n");
    // The constraints and the type arguments are checked against the library.
    EXPECT_EQ(run("import boxes;\nvar _n : boxes::Named<list<() -> int>>? = none;\nvar _b : boxes::Box<int> = "
                  "boxes::Box(\"a\");\n",
                  libraries)
                  .compileErrors,
              "E0324 `list<() -> int>` is not printable: it cannot be the type parameter `T` of `boxes::Named`\n"
              "E0323 conflicting types for the type parameter `T` of `boxes::Box`: `int` and `string`\n");
}

TEST(LibraryTests, genericInstancesToldApart)
{
    // T35b: the instances of a generic class of a library (and of its subclasses, of the script too), told apart in the
    // unions of the library and of the script.
    MemoryLibraryLoader libraries(&natives());
    libraries.add("boxes", compileLibrary("boxes", "1.0.0", R"ikizama(
export class Box<T> {
    public var value : T;
    fun init(value : T) { this.value = value; }
}
export class Named<T> : Box<T> {
    fun init(value : T) { super.init(value); }
}
export fun kind(b : Box<int> | Box<string>) : string {
    return if (b is Box<int>) "int" else "string";
}
)ikizama"));
    const auto outcome = run(R"ikizama(
import io;
import boxes;
class Labeled<T> : boxes::Named<T> {
    fun init(value : T) { super.init(value); }
}
class Ints : boxes::Box<int> {
    fun init() { super.init(1); }
}
io::println(boxes::kind(boxes::Box(1)) + " " + boxes::kind(boxes::Named("a")) + " " + boxes::kind(Labeled("b")) + " " +
            boxes::kind(Ints()));
const b : boxes::Box<int> | boxes::Box<string> = Labeled(2);
io::println(b is boxes::Named<int>);
io::println(b is Labeled<string>);
io::println(typeof(b));
)ikizama",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "") << outcome.message << outcome.trace;
    EXPECT_EQ(outcome.output, "int string string int\ntrue\nfalse\nboxes::Box<int>\n");
}

TEST(LibraryTests, defaultValuesAndNamedArguments)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("ui", compileLibrary("ui", "1.0.0", R"(
const prefix = "#";
export fun label(text : string, size : int = 12, bold : bool = size > 20) : string {
    return prefix + text + " " + size + (if (bold) " bold" else "");
}
export class Button {
    public var text : string;
    fun init(text : string = "ok") { this.text = text; }
    fun render(width : int = 10, border : string = "|") : string {
        return border + this.text + " " + width + border;
    }
}
export abstract class Widget {
    abstract fun draw(scale : int = 2) : string;
}
export fun drawAll(widget : Widget) : string { return widget.draw(); }
)"));
    const auto outcome = run(R"ikizama(
import io;
import ui;
io::println(ui::label("a"));
io::println(ui::label(size: 30, text: "b"));
io::println(ui::label("c", bold: true));
const button = ui::Button();
io::println(button.render(border: "*"));
class Fancy : ui::Button {
    fun init() { super.init(text: "fancy"); }
    override fun render(w : int, b : string) : string { return "[" + this.text + " " + w + b + "]"; }
}
const fancy : ui::Button = Fancy();
io::println(fancy.render());
class Dot : ui::Widget {
    fun init() {}
    override fun draw(scale : int) : string { return "dot " + scale; }
}
io::println(Dot().draw());
io::println(ui::drawAll(Dot()));
)ikizama",
                             libraries);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "") << outcome.message << outcome.trace;
    EXPECT_EQ(outcome.output, "#a 12\n#b 30 bold\n#c 12 bold\n*ok 10*\n[fancy 10|]\ndot 2\ndot 2\n");

    EXPECT_EQ(run("import ui;\nui::label(txt: \"x\");\n", libraries).compileErrors,
              "E0333 function `ui::label` has no parameter `txt`\n");
    EXPECT_EQ(run("import ui;\nui::label();\n", libraries).compileErrors,
              "E0304 function `ui::label` takes at least 1 argument but 0 arguments were supplied\n");
}

// A library that imports another one; the program imports both: the inner one runs once, its state is shared.
// T34b: the deprecations of a compiled library are kept in its .ikl, and the uses in the importers are warnings.
TEST(LibraryTests, deprecations)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("old", compileLibrary("old", "1.0.0", R"(
#[deprecated("use `area`")]
export fun surface(w : real) : real { return w * w; }
export fun area(w : real) : real { return surface(w); }
#[deprecated(since = "1.2")]
export const UNIT : real = 1.0;
export class Point {
    #[deprecated("read `x`")] public var y : real = 0.0;
    public var x : real = 0.0;
    #[deprecated] fun length() : real { return this.x; }
    fun init() {}
}
#[deprecated("use `Point`")]
export class Vector {
    public var x : real = 0.0;
}
)"));
    CompilationOptions options;
    options.natives = &natives();
    options.libraries = &libraries;
    const auto compilation =
        compileProgram("main.iki",
                       "main.iki",
                       "import old;\n"
                       "const p = old::Point();\n"
                       "const v : old::Vector = old::Vector();\n"
                       "const total = old::surface(1.0) + old::area(1.0) + old::UNIT + p.y + p.x +\n"
                       "    p.length() + v.x;\n"
                       "total;\n",
                       MemoryModuleLoader{},
                       options);
    ASSERT_TRUE(compilation.succeeded()) << errorsOf(compilation);
    std::string warnings;

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        if (diagnostic.code == "W0009") {
            warnings += diagnostic.message + " | " + (diagnostic.primary ? diagnostic.primary->message : "") +
                        (diagnostic.notes.empty() ? "" : " | " + diagnostic.notes.front()) + "\n";
        }
    }

    EXPECT_EQ(
        warnings,
        "use of the deprecated class `old::Vector` | use `Point`\n"
        "use of the deprecated class `old::Vector` | use `Point`\n"
        "use of the deprecated function `old::surface` | use `area`\n"
        "use of the deprecated constant `old::UNIT` | deprecated | constant `old::UNIT` is deprecated since 1.2\n"
        "use of the deprecated field `old::Point.y` | read `x`\n"
        "use of the deprecated method `old::Point.length` | deprecated | method `old::Point.length` is deprecated\n");
}

TEST(LibraryTests, librariesOfLibrariesRunOnce)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("counter", compileLibrary("counter", "1.0.0", R"(
import io;
export var value = 0;
export fun next() : int { value = value + 1; return value; }
export class Box { public var n : int; fun get() : int { return this.n; } }
io::println("counter runs");
)"));
    libraries.add("ids",
                  compileLibrary("ids",
                                 "2.1.0",
                                 R"(
import io;
import counter;
export fun id(prefix : string) : string { return prefix + counter::next(); }
export fun box() : counter::Box { const b = counter::Box(); b.n = 7; return b; }
io::println("ids runs");
)",
                                 &libraries));
    MemoryModuleLoader files;
    files.add("names.iki", "import ids;\nexport fun first() : string { return ids::id(\"n\"); }\n");
    const auto outcome = run(R"(
import io;
import "names.iki";
import ids;
import counter;
io::println(names::first());
io::println(ids::id("x"));
io::println(counter::value);
io::println(ids::box().get());
)",
                             libraries,
                             files);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, "counter runs\nids runs\nn1\nx2\n2\n7\n");
}

TEST(LibraryTests, gcStress)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("geo", compileLibrary("geo", "1.0.0", R"(
export class Node { public var next : Node; public var n : int; fun init(n : int) { this.next = this; this.n = n; } }
export var nodes : list<Node>;
export fun add(n : int) { nodes.push(Node(n)); }
)"));
    const auto outcome = run(R"(
import io;
import geo;
var i = 0;
while (i < 20) { geo::add(i); i = i + 1; }
var sum = 0;
for (node in geo::nodes) { sum = sum + node.next.n; }
io::println(sum);
)",
                             libraries,
                             {},
                             true);
    EXPECT_EQ(outcome.compileErrors, "");
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, "190\n");
}

TEST(LibraryTests, missingLibrary)
{
    MemoryLibraryLoader libraries(&natives());
    EXPECT_EQ(run("import geo;\n", libraries).compileErrors, "E0214 unknown library `geo`\n");

    // Compiled with the library, run without it.
    libraries.add("geo", compileLibrary("geo", "1.0.0", GEO));
    const auto compiled = run("import geo;\ngeo::area(1.0, 1.0);\n", libraries);
    ASSERT_EQ(compiled.error, "");
    Outcome outcome;
    const MemoryLibraryLoader empty(&natives());
    runBytecode(outcome, compiled.bytecode, empty, false);
    EXPECT_EQ(outcome.error, "E0600");
    EXPECT_EQ(outcome.message, "cannot find the library `geo`");
    EXPECT_EQ(outcome.output, "");
}

// A new version of a library: what the program uses must be there with the same kind and type; the rest may change
// without compiling the program again.
TEST(LibraryTests, versions)
{
    MemoryLibraryLoader v1(&natives());
    v1.add("geo", compileLibrary("geo", "1.0.0", R"(
export var count = 1;
export fun area(w : real, h : real) : real { return w * h; }
export class Point { public var x : real; fun get() : real { return this.x; } }
)"));
    const auto compiled = run(R"(
import io;
import geo;
io::println(geo::area(2.0, 3.0));
io::println(geo::count);
)",
                              v1);
    ASSERT_EQ(compiled.compileErrors, "");
    ASSERT_EQ(compiled.output, "6\n1\n");
    const auto withClass = run("import io;\nimport geo;\nconst p = geo::Point();\nio::println(p.get() + p.x);\n", v1);
    ASSERT_EQ(withClass.output, "0\n");

    const auto runWith = [&](const std::vector<std::byte>& program, const std::string& source) {
        MemoryLibraryLoader v2(&natives());
        v2.add("geo", compileLibrary("geo", "2.0.0", source));
        Outcome outcome;
        runBytecode(outcome, program, v2, false);
        return outcome;
    };

    // Compatible: other bodies, new names, a reordered file.
    auto outcome = runWith(compiled.bytecode, R"(
export fun perimeter(w : real, h : real) : real { return 2.0 * (w + h); }
export fun area(w : real, h : real) : real { return w * h * 10.0; }
export var count = 2;
)");
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, "60\n2\n");

    outcome =
        runWith(compiled.bytecode, "export fun area(w : real, h : int) : real { return w; }\nexport var count = 1;\n");
    EXPECT_EQ(outcome.error, "E0601");
    EXPECT_EQ(outcome.message, "the library `geo` 2.0.0 exports `area` with type `(real, int) -> real`");
    ASSERT_EQ(outcome.notes.size(), 2u);
    EXPECT_EQ(outcome.notes[0],
              "the program was compiled with `geo` 1.0.0, where it has the type `(real, real) -> real`");

    outcome = runWith(compiled.bytecode, "export fun area(w : real, h : real) : real { return w; }\n");
    EXPECT_EQ(outcome.error, "E0601");
    EXPECT_EQ(outcome.message, "the library `geo` 2.0.0 does not export `count`");

    outcome = runWith(compiled.bytecode,
                      "export fun area(w : real, h : real) : real { return w; }\nexport const count = 1;\n");
    EXPECT_EQ(outcome.message, "the library `geo` 2.0.0 exports `count` as a constant, not a variable");

    outcome = runWith(
        withClass.bytecode,
        "export class Point { public var y : int; public var x : real; fun get() : real { return this.x; } }\n");
    EXPECT_EQ(outcome.error, "E0601");
    EXPECT_EQ(outcome.message, "the library `geo` 2.0.0 has a class `geo::Point` with other fields");

    outcome =
        runWith(withClass.bytecode, "export class Point { public var x : real; fun get() : int { return 1; } }\n");
    EXPECT_EQ(outcome.message,
              "the library `geo` 2.0.0 has the method `get` of `geo::Point` with type `(geo::Point) -> int`");

    outcome = runWith(withClass.bytecode, "export class Point { public var x : real; }\n");
    EXPECT_EQ(outcome.message, "the library `geo` 2.0.0 has no method `get` in the class `geo::Point`");
}

TEST(LibraryTests, invalidLibraries)
{
    MemoryLibraryLoader libraries(&natives());
    auto bytes = compileLibrary("geo", "1.0.0", GEO);
    bytes.back() = std::byte{0x7F};
    libraries.add("geo", bytes);
    auto outcome = run("import geo;\n", libraries);
    EXPECT_EQ(outcome.compileErrors, "E0223 cannot use the library `geo`\n");

    // Another library under that name.
    libraries.add("geo", compileLibrary("shapes", "1.0.0", GEO));
    EXPECT_EQ(run("import geo;\n", libraries).compileErrors, "E0223 cannot use the library `geo`\n");

    try {
        std::ignore = libraries.load("geo");
        FAIL() << "a library with another name was loaded";
    } catch (const LibraryLoadError& e) {
        EXPECT_STREQ(e.what(), "`geo.ikl` is the library `shapes`, not `geo`");
    }

    // A program is not a library.
    CompilationOptions options;
    options.natives = &natives();
    const auto program = compileProgram("main.iki", "main.iki", "1;", MemoryModuleLoader(), options);
    libraries.add("geo", BytecodeWriter(BytecodeWriter::Options{true, "main.iki", {}}).write(*program.script));
    EXPECT_EQ(run("import geo;\n", libraries).compileErrors, "E0223 cannot use the library `geo`\n");

    // A library that imports itself.
    CompilationOptions self;
    self.natives = &natives();
    self.libraries = &libraries;
    self.libraryName = "geo";
    EXPECT_EQ(errorsOf(compileProgram("geo.iki", "geo.iki", "import geo;\n", MemoryModuleLoader(), self)),
              "E0224 the library `geo` imports itself\n");

    // A library broken after the program was compiled.
    libraries.add("geo", compileLibrary("geo", "1.0.0", GEO));
    const auto compiled = run("import geo;\ngeo::area(1.0, 1.0);\n", libraries);
    ASSERT_EQ(compiled.error, "");
    MemoryLibraryLoader broken(&natives());
    broken.add("geo", {std::byte{1}, std::byte{2}});
    outcome = Outcome{};
    runBytecode(outcome, compiled.bytecode, broken, false);
    EXPECT_EQ(outcome.error, "E0603");
}

// Libraries that import each other (possible with versions compiled at different times).
TEST(LibraryTests, cycle)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("a", compileLibrary("a", "1.0.0", "export fun f() : int { return 1; }\n"));
    libraries.add("b",
                  compileLibrary("b", "1.0.0", "import a;\nexport fun g() : int { return a::f(); }\n", &libraries));
    const auto compiled = run("import b;\nb::g();\n", libraries);
    ASSERT_EQ(compiled.error, "");
    libraries.add("a", compileLibrary("a", "2.0.0", "import b;\nexport fun f() : int { return 1; }\n", &libraries));
    Outcome outcome;
    runBytecode(outcome, compiled.bytecode, libraries, false);
    EXPECT_EQ(outcome.error, "E0602");
    EXPECT_EQ(outcome.message, "the libraries import each other: `b` -> `a` -> `b`");
}

TEST(LibraryTests, runtimeErrorInALibrary)
{
    MemoryLibraryLoader libraries(&natives());
    MemoryModuleLoader files;
    files.add("math/ops.iki", "export fun div(a : int, b : int) : int {\n    return a / b;\n}\n");
    libraries.add(
        "calc",
        compileLibrary("calc",
                       "1.0.0",
                       "import \"math/ops.iki\";\nexport fun half(n : int, d : int) : int { return ops::div(n, d); }\n",
                       nullptr,
                       files));
    const auto outcome = run("import calc;\nfun run() : int {\n    return calc::half(1, 0);\n}\nrun();\n", libraries);
    EXPECT_EQ(outcome.error, "E0500");
    EXPECT_EQ(outcome.trace,
              "runtime error: integer division by 0\n"
              "  at div (math/ops.iki:2)\n"
              "  at half (calc.iki:2)\n"
              "  at run (main.iki:3)\n"
              "  at <script> (main.iki:5)");

    // An error in the top-level code of a library.
    libraries.add("boom",
                  compileLibrary("boom", "1.0.0", "fun zero() : int { return 0; }\nexport const X = 1 / zero();\n"));
    EXPECT_EQ(run("import boom;\nboom::X;\n", libraries).trace,
              "runtime error: integer division by 0\n  at <boom> (boom.iki:2)");
}

// Compiled on one platform, run on all of them (D7): reference files written by the compiler, checked by the CI on
// Windows, Linux and macOS. IKIZAMA_BLESS=1 writes them again (after a change of the format or of IKIZAMA_VERSION).
TEST(LibraryTests, referenceFiles)
{
    const std::filesystem::path directory = IKIZAMA_TEST_LIBRARIES_DIR;
    const auto read = [&](const char* name) {
        std::ifstream in(directory / name, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    const bool bless = platform::environmentVariable("IKIZAMA_BLESS").value_or("0") == "1";

    MemoryLibraryLoader compiledNow(&natives());
    const auto library = compileLibrary("shapes", "1.2.0", read("shapes.iki"));
    compiledNow.add("shapes", library);
    const auto program = run(read("app.iki"), compiledNow);
    ASSERT_EQ(program.compileErrors, "");

    if (bless) {
        writeBytecodeFile(directory / "shapes.ikl", library);
        writeBytecodeFile(directory / "app.ikb", program.bytecode);
    }

    EXPECT_EQ(readBytecodeFile(directory / "shapes.ikl"), library)
        << "the compiler output differs from shapes.ikl (run with IKIZAMA_BLESS=1 to update it)";
    EXPECT_EQ(readBytecodeFile(directory / "app.ikb"), program.bytecode)
        << "the compiler output differs from app.ikb (run with IKIZAMA_BLESS=1 to update it)";

    // The files, as another platform wrote them.
    const FileLibraryLoader files({directory}, &natives());
    Outcome outcome;
    runBytecode(outcome, readBytecodeFile(directory / "app.ikb"), files, false);
    EXPECT_EQ(outcome.error, "");
    EXPECT_EQ(outcome.output, read("app.stdout"));
}

// T28b: the enums of a library (with and without data, generic, not exported) are in its .ikl: the importers use their
// values, variants, fields and functions; a library that uses the enum of another one passes it on.
TEST(LibraryTests, enums)
{
    MemoryLibraryLoader libraries(&natives());
    libraries.add("geo", compileLibrary("geo", "1.0.0", R"ikizama(
export enum Color { Red, Green = 5 }
export enum Shape { Empty, Circle(real), Rect { width: real, height: real } }
export enum Option<T> { None, Some(T) }
enum Hidden { A, B }
export namespace kinds {
    enum Kind { Small, Large }
}
export fun color() : Color { return Color::Green; }
export fun area(s : Shape) : real {
    return match (s) {
        Shape::Empty => 0.0,
        Shape::Circle(r) => 3.0 * r * r,
        Shape::Rect { width: w, height: h } => w * h,
    };
}
export fun hidden() : string { return $"{Hidden::B}"; }
export fun first(xs : list<int>) : Option<int> {
    if (xs.length() > 0) {
        return Option::Some(xs[0]);
    }
    return Option::None;
}
)ikizama"));
    libraries.add("draw",
                  compileLibrary("draw",
                                 "1.0.0",
                                 R"ikizama(
import geo;
export fun big(s : geo::Shape) : geo::Shape {
    if (s is geo::Shape::Circle) {
        return geo::Shape::Circle(s.0 * 10.0);
    }
    return s;
}
export fun warm() : geo::Color { return geo::Color::Red; }
)ikizama",
                                 &libraries));
    const auto source = R"ikizama(
import io;
import geo;
import draw;
io::println(geo::color());
const c : geo::Color = geo::Color::Red;
io::println($"{c} {c.toInt()} {geo::Color::Green.toInt()} {geo::Color::values().length()}");
io::println(geo::Color::fromInt(5) == geo::color());
const s = geo::Shape::Rect(width: 2.0, height: 3.0);
io::println($"{geo::area(s)} {geo::area(geo::Shape::Circle(1.0))} {geo::area(geo::Shape::Empty)}");
io::println(s);
const text = match (s) {
    geo::Shape::Rect { width: w } => $"rect {w}",
    geo::Shape::Circle(r) => $"circle {r}",
    geo::Shape::Empty => "empty",
};
io::println(text);
if (s is geo::Shape::Rect) {
    io::println(s.height);
}
io::println(geo::hidden());
const o = geo::first([4, 5]);
if (o is geo::Option::Some) {
    io::println(o.0);
}
const nothing : geo::Option<string> = geo::Option::None;
io::println(nothing == geo::Option::None);
const k = geo::kinds::Kind::Large;
io::println(k);
io::println(draw::big(geo::Shape::Circle(1.0)));
io::println(draw::warm() == geo::Color::Red);
const colors : map<geo::Color, int> = {geo::Color::Red: 1};
io::println(colors[draw::warm()]);
)ikizama";
    for (const bool gcStress : {false, true}) {
        const auto outcome = run(source, libraries, {}, gcStress);
        EXPECT_EQ(outcome.compileErrors, "");
        EXPECT_EQ(outcome.error, "") << outcome.message << outcome.trace;
        EXPECT_EQ(outcome.output,
                  "geo::Color::Green\n"
                  "geo::Color::Red 0 5 2\n"
                  "true\n"
                  "6 3 0\n"
                  "geo::Shape::Rect { width: 2, height: 3 }\n"
                  "rect 2\n"
                  "3\n"
                  "Hidden::B\n"
                  "4\n"
                  "true\n"
                  "geo::kinds::Kind::Large\n"
                  "geo::Shape::Circle(10)\n"
                  "true\n"
                  "1\n");
    }

    // The type checks and the coverage of a match.
    EXPECT_EQ(run("import geo;\nconst c : geo::Color = 1;\n", libraries).compileErrors, "E0300 mismatched types\n");
    EXPECT_EQ(run("import geo;\ngeo::Hidden::A;\n", libraries).compileErrors.substr(0, 5), "E0200");
    EXPECT_EQ(run("import geo;\ngeo::Color::Blue;\n", libraries).compileErrors.substr(0, 5), "E0207");
    EXPECT_EQ(
        run("import geo;\nfun f(s : geo::Shape) : int { return match (s) { geo::Shape::Empty => 1 }; }\n", libraries)
            .compileErrors.substr(0, 5),
        "E0341");
    EXPECT_EQ(run("import geo;\nconst s = geo::Shape::Circle(\"r\");\n", libraries).compileErrors.substr(0, 5),
              "E0300");
}

// T28b: the deprecated enums and values of a library, and the enums whose values a program uses checked when it is
// linked (a change in an enum it does not use is compatible).
TEST(LibraryTests, enumsDeprecatedAndChanged)
{
    MemoryLibraryLoader libraries(&natives());
    const auto v1 = R"ikizama(
export enum Color { Red, #[deprecated("use `Red`")] Crimson, Green }
#[deprecated]
export enum Old { A }
export enum Size { Small, Big }
export enum Shape { Circle(real), Square(real) }
)ikizama";
    libraries.add("geo", compileLibrary("geo", "1.0.0", v1));
    CompilationOptions options;
    options.natives = &natives();
    options.libraries = &libraries;
    const auto compilation = compileProgram(
        "main.iki", "main.iki", "import geo;\ngeo::Color::Crimson;\ngeo::Old::A;\n", MemoryModuleLoader{}, options);
    ASSERT_TRUE(compilation.succeeded()) << errorsOf(compilation);
    std::string warnings;

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        if (diagnostic.code == "W0009") {
            warnings += diagnostic.message + "\n";
        }
    }

    EXPECT_EQ(warnings,
              "use of the deprecated value `geo::Color::Crimson`\n"
              "use of the deprecated enum `geo::Old`\n");

    const auto program = run(R"ikizama(
import io;
import geo;
io::println(geo::Color::Green);
io::println(geo::Shape::Circle(1.0));
)ikizama",
                             libraries);
    ASSERT_EQ(program.error, "");
    const auto runWith = [&](const std::string& source) {
        MemoryLibraryLoader v2(&natives());
        v2.add("geo", compileLibrary("geo", "2.0.0", source));
        Outcome outcome;
        runBytecode(outcome, program.bytecode, v2, false);
        return outcome;
    };
    // Compatible: `Size` is not used by the program, the order of the declarations is free.
    auto outcome = runWith(R"ikizama(
export enum Shape { Circle(real), Square(real) }
export enum Size { Small, Medium, Big }
export enum Color { Red, Crimson, Green }
export enum Old { A }
)ikizama");
    EXPECT_EQ(outcome.error, "") << outcome.message;
    EXPECT_EQ(outcome.output, "geo::Color::Green\ngeo::Shape::Circle(1)\n");

    outcome = runWith(R"ikizama(
export enum Color { Red, Green, Crimson }
export enum Shape { Circle(real), Square(real) }
)ikizama");
    EXPECT_EQ(outcome.error, "E0601");
    EXPECT_EQ(outcome.message, "the library `geo` 2.0.0 has an enum `geo::Color` with other values or variants");

    outcome = runWith("export enum Color { Red, Crimson, Green }\nexport enum Shape { Circle(int), Square(real) }\n");
    EXPECT_EQ(outcome.message, "the library `geo` 2.0.0 has an enum `geo::Shape` with other values or variants");

    outcome = runWith("export enum Shape { Circle(real), Square(real) }\n");
    EXPECT_EQ(outcome.message, "the library `geo` 2.0.0 has no enum `geo::Color`");
}
