// T50: the semantic model of the tools (symbols, references, scopes, members, signatures, incomplete code).

#include "semanticmodelsupport.h"

#include <ikizama/core/compiler/pipeline.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <limits>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::tests::semantic;

TEST(SemanticModelTests, DeclarationsAndReferences)
{
    const auto c = compile(R"(var total = 0;
fun add(x : int) : int {
    total = total + x;
    return total;
}
add(1);
)");
    ASSERT_TRUE(c.compilation.succeeded());

    const auto* total = c.symbolAt("total", 2);
    ASSERT_TRUE(total);
    EXPECT_EQ(total->kind, Kind::Variable);
    EXPECT_EQ(total->type, Type(VariableType::Int));
    ASSERT_TRUE(total->declaration);
    EXPECT_EQ(total->declaration->start, c.at("total"));

    // The declaration, the write, two reads.
    const auto references = c.model().references(total->id);
    ASSERT_EQ(references.size(), 4u);
    EXPECT_EQ(references[0].role, Role::Declaration);
    EXPECT_EQ(references[1].role, Role::Write);
    EXPECT_EQ(references[2].role, Role::Read);

    const auto definition = c.model().definition(0, c.at("total", 0, 3) + 2);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->start, c.at("total"));

    const auto* add = c.symbolAt("add(1)");
    ASSERT_TRUE(add);
    EXPECT_EQ(add->kind, Kind::Function);
    EXPECT_EQ(add->type->toString(), "(int) -> int");
    EXPECT_EQ(add->parameters, std::vector<std::string>{"x"});

    const auto* x = c.symbolAt("x;");
    ASSERT_TRUE(x);
    EXPECT_EQ(x->kind, Kind::Parameter);
    EXPECT_EQ(c.model().references(x->id).size(), 2u);
}

TEST(SemanticModelTests, CursorAtTheEndOfAName)
{
    const auto c = compile("var count = 1;\nvar other = count;\n");
    const auto occurrence = c.model().symbolAt(0, c.at("count;") + 5);
    ASSERT_TRUE(occurrence);
    EXPECT_EQ(c.model().symbol(occurrence->symbol).name, "count");
}

TEST(SemanticModelTests, VisibleNamesFollowTheScopes)
{
    const auto c = compile(R"(var a = 1;
fun f(b : int) {
    var c = 2;
    // here
    var d = 3;
    {
        var e = 4;
    }
}
)");
    const auto names = c.visibleAt(c.at("// here"));
    EXPECT_TRUE(contains(names, "a"));
    EXPECT_TRUE(contains(names, "b"));
    EXPECT_TRUE(contains(names, "c"));
    EXPECT_TRUE(contains(names, "f"));
    EXPECT_FALSE(contains(names, "d")); // declared later
    EXPECT_FALSE(contains(names, "e")); // in a block

    const auto inBlock = c.visibleAt(c.at("var e") + 10);
    EXPECT_TRUE(contains(inBlock, "e"));
    EXPECT_TRUE(contains(inBlock, "d"));

    // At the top level, after the function.
    const auto outside = c.visibleAt(static_cast<int32_t>(c.text.size()));
    EXPECT_TRUE(contains(outside, "a"));
    EXPECT_FALSE(contains(outside, "b"));
}

TEST(SemanticModelTests, ShadowedNamesAreTheInnermost)
{
    const auto c = compile(R"(var a = 1;
fun f() {
    var a = "text";
    // here
}
)");
    const auto visible = c.model().visibleSymbolsAt(0, c.at("// here"));
    const auto it = std::find_if(visible.begin(), visible.end(), [](const auto& v) { return v.name == "a"; });
    ASSERT_NE(it, visible.end());
    EXPECT_EQ(c.model().symbol(it->symbol).type, Type(VariableType::String));
    EXPECT_EQ(std::count_if(visible.begin(), visible.end(), [](const auto& v) { return v.name == "a"; }), 1);
}

TEST(SemanticModelTests, Namespaces)
{
    const auto c = compile(R"(namespace geo {
    fun area(w : real, h : real) : real {
        return w * h;
    }
    const PI = 3.14;
    namespace inner {
        var depth = 1;
    }
}
var a = geo::area(1.0, 2.0);
var d = geo::inner::depth;
)");
    ASSERT_TRUE(c.compilation.succeeded());

    // `geo::area`: the namespace, then the function.
    const auto* geo = c.symbolAt("geo::area");
    ASSERT_TRUE(geo);
    EXPECT_EQ(geo->kind, Kind::Namespace);
    const auto* area = c.symbolAt("area(1.0");
    ASSERT_TRUE(area);
    EXPECT_EQ(area->kind, Kind::Function);
    EXPECT_EQ(area->qualifiedName, "geo::area");
    ASSERT_TRUE(area->container);
    EXPECT_EQ(*area->container, geo->id);

    const auto* inner = c.symbolAt("inner::depth");
    ASSERT_TRUE(inner);
    EXPECT_EQ(inner->qualifiedName, "geo::inner");
    EXPECT_EQ(c.symbolAt("depth;")->qualifiedName, "geo::inner::depth");

    // Inside the namespace its members are visible by name.
    EXPECT_TRUE(contains(c.visibleAt(c.at("return w")), "PI"));
}

TEST(SemanticModelTests, MembersOfANamespaceAfterColons)
{
    const auto c = compile(R"(namespace geo {
    fun area(w : real, h : real) : real {
        return w * h;
    }
    const PI = 3.14;
}
var x = geo::ar
)");
    // The program has a syntax error (no `;`): the model is still there.
    EXPECT_FALSE(c.compilation.succeeded());
    const auto names = c.visibleAt(c.at("geo::ar") + 7);
    EXPECT_EQ(names, (std::vector<std::string>{"area", "PI"}));
    // In the name of the namespace: the visible names.
    EXPECT_TRUE(contains(c.visibleAt(c.at("geo::ar") + 2), "geo"));
    // After a name that is not a namespace: nothing.
    const auto d = compile("var v = 1;\nvar w = v::");
    EXPECT_TRUE(d.visibleAt(static_cast<int32_t>(d.text.size())).empty());
}

// T61: the static members of a class after `Point::` (the ones that are not public only inside the class), never its
// fields and methods; they are symbols of the class, with their uses.
TEST(SemanticModelTests, StaticMembersAfterColons)
{
    const auto c = compile(R"(class Point {
    public var x : real = 0.0;
    static var made = 0;
    public static const ORIGIN : Point = Point();
    static fun count() : int { return Point::made; }
    fun length() : real { return this.x; }
    fun inside() : int { return Point::count(); }
}
const n = Point::count();
var p = Point::
)");
    EXPECT_FALSE(c.compilation.succeeded());
    EXPECT_EQ(c.visibleAt(static_cast<int32_t>(c.text.size()) - 1), (std::vector<std::string>{"count", "ORIGIN"}));
    // Inside the class, also the private ones.
    const auto inside = c.visibleAt(c.at("Point::count();") + 7);
    EXPECT_TRUE(contains(inside, "made")) << inside.size();
    EXPECT_FALSE(contains(inside, "x"));
    EXPECT_FALSE(contains(inside, "length"));

    const auto* count = c.symbolAt("count();", 1);
    ASSERT_TRUE(count);
    EXPECT_EQ(count->kind, Kind::Function);
    EXPECT_TRUE(count->isStatic);
    EXPECT_TRUE(count->isPublic);
    EXPECT_EQ(count->qualifiedName, "Point::count");
    // The occurrences are the name of the member (what a rename changes), not the name of the class.
    const auto references = c.model().references(count->id);
    EXPECT_EQ(references.size(), 3U);

    for (const auto& reference : references) {
        EXPECT_EQ(c.text.substr(static_cast<std::size_t>(reference.span.start),
                                static_cast<std::size_t>(reference.span.length())),
                  "count");
    }

    const auto* made = c.symbolAt("made;");
    ASSERT_TRUE(made);
    EXPECT_TRUE(made->isStatic);
    EXPECT_FALSE(made->isPublic);
}

// T34c: the methods derived by `#[derive(...)]` are members of the class, with their types; their names are not written
// in the source, so they have no declaration (a rename would change the name of the constraint).
TEST(SemanticModelTests, DerivedMethods)
{
    const auto c = compile(R"(#[derive(equatable, printable)]
class Point {
    public const x : int = 0;
}
const p = Point();
const same = p.equals(Point());
var q = p.
)");
    EXPECT_FALSE(c.compilation.succeeded());
    EXPECT_EQ(c.membersAt(c.at("p.\n") + 2), (std::vector<std::string>{"x", "equals", "toString"}));
    EXPECT_FALSE(c.model().definition(0, c.at("equals(") + 1));
    const auto* equals = c.symbolAt("equals(");
    ASSERT_TRUE(equals);
    EXPECT_EQ(equals->type->toString(), "(Point) -> bool");
}

TEST(SemanticModelTests, Libraries)
{
    const auto c = compile(R"(import io;
use io::println;
println("a");
io::print("b");
io::
)");
    const auto* io = c.symbolAt("io;");
    ASSERT_TRUE(io);
    EXPECT_EQ(io->kind, Kind::Library);

    const auto* println = c.symbolAt("println(\"a\")");
    ASSERT_TRUE(println);
    EXPECT_EQ(println->kind, Kind::NativeFunction);
    EXPECT_EQ(println->library, "io");
    EXPECT_EQ(println->qualifiedName, "io::println");
    EXPECT_FALSE(println->declaration); // no source
    EXPECT_FALSE(println->overloads.empty());

    // The alias is a visible name, and it is the function.
    const auto visible = c.model().visibleSymbolsAt(0, c.at("println(\"a\")"));
    const auto it = std::find_if(visible.begin(), visible.end(), [](const auto& v) { return v.name == "println"; });
    ASSERT_NE(it, visible.end());
    EXPECT_EQ(it->symbol, println->id);

    const auto members = c.visibleAt(static_cast<int32_t>(c.text.size()) - 1);
    EXPECT_TRUE(contains(members, "println"));
    EXPECT_TRUE(contains(members, "print"));
}

TEST(SemanticModelTests, ClassesAndMembers)
{
    const auto c = compile(R"(class Point {
    /// The horizontal position.
    public var x : real = 0.0;
    public var y : real = 0.0; // the vertical position
    fun length(scale : real) : real {
        return this.x * scale;
    }
}
var p = Point();
var l = p.length(2.0);
p.x = 1.0;
)");
    ASSERT_TRUE(c.compilation.succeeded());

    const auto* point = c.symbolAt("Point()");
    ASSERT_TRUE(point);
    EXPECT_EQ(point->kind, Kind::Class);
    EXPECT_EQ(point->declaration->start, c.at("Point"));

    const auto members = c.membersAt(c.at("p.length") + 2);
    EXPECT_EQ(members, (std::vector<std::string>{"x", "y", "length"}));

    const auto* length = c.symbolAt("length(2.0)");
    ASSERT_TRUE(length);
    EXPECT_EQ(length->kind, Kind::Method);
    EXPECT_EQ(length->type->toString(), "(real) -> real");
    EXPECT_EQ(length->parameters, std::vector<std::string>{"scale"});
    EXPECT_EQ(length->qualifiedName, "Point::length");

    const auto* x = c.symbolAt("x = 1.0");
    ASSERT_TRUE(x);
    EXPECT_EQ(x->kind, Kind::Field);
    EXPECT_EQ(x->type, Type(VariableType::Real));
    EXPECT_EQ(x->documentation, "The horizontal position.");
    EXPECT_EQ(c.symbolAt("y :")->documentation, "the vertical position");
    // The declaration, `this.x`, the assignment.
    EXPECT_EQ(c.model().references(x->id).size(), 3u);
    EXPECT_EQ(c.model().references(x->id).back().role, Role::Write);
}

TEST(SemanticModelTests, MembersWhileTyping)
{
    const auto c = compile(R"(class Point {
    public var x : real = 0.0;
    fun norm() : real {
        return this.x;
    }
}
var p = Point();
var q = p.
var r = 1;
)");
    EXPECT_FALSE(c.compilation.succeeded());
    EXPECT_EQ(c.membersAt(c.at("p.\n") + 2), (std::vector<std::string>{"x", "norm"}));

    // A part of the name, in a condition.
    const auto d = compile("class A {\n    public var value : int = 0;\n}\nvar a = A();\nif (a.va");
    EXPECT_EQ(d.membersAt(static_cast<int32_t>(d.text.size())), (std::vector<std::string>{"value"}));

    // Not after a `.`: no members.
    EXPECT_FALSE(c.model().membersAt(0, c.at("var p")).has_value());
}

TEST(SemanticModelTests, MembersOfListsAndMaps)
{
    const auto c = compile("var items = [1, 2];\nvar scores = {\"a\": 1};\nitems.push(3);\nscores.get(\"a\", 0);\n");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto list = c.model().membersAt(0, c.at("items.push") + 6);
    ASSERT_TRUE(list);
    const auto push = std::find_if(list->begin(), list->end(), [](const auto& m) { return m.name == "push"; });
    ASSERT_NE(push, list->end());
    EXPECT_EQ(push->type->toString(), "(int) -> none");
    EXPECT_TRUE(contains(c.membersAt(c.at("scores.get") + 7), "keys"));
}

TEST(SemanticModelTests, SignatureHelp)
{
    const auto c = compile(R"(/// The area of a rectangle.
fun area(w : real, h : real) : real {
    return w * h;
}
var a = area(1.0,
)");
    const auto help = c.model().signatureAt(0, static_cast<int32_t>(c.text.size()) - 1);
    ASSERT_TRUE(help);
    ASSERT_EQ(help->signatures.size(), 1u);
    EXPECT_EQ(help->signatures[0].label(), "area(w : real, h : real) : real");
    EXPECT_EQ(help->signatures[0].documentation, "The area of a rectangle.");
    EXPECT_EQ(help->activeParameter, 1u);

    // Inside a complete call; nested calls.
    const auto d = compile("fun f(a : int, b : int) : int {\n    return a;\n}\nvar x = f(f(1, 2), 3);\n");
    const auto outer = d.model().signatureAt(0, d.at("3)"));
    ASSERT_TRUE(outer);
    EXPECT_EQ(outer->activeParameter, 1u);
    const auto inner = d.model().signatureAt(0, d.at("2)"));
    ASSERT_TRUE(inner);
    EXPECT_EQ(inner->activeParameter, 1u);
    EXPECT_FALSE(d.model().signatureAt(0, d.at(";\n", 0, 1)).has_value());

    // The overloads of a native function.
    const auto e = compile("import io;\nio::println(1);\n");
    const auto overloads = e.model().signatureAt(0, e.at("1)"));
    ASSERT_TRUE(overloads);
    EXPECT_GT(overloads->signatures.size(), 1u);
    EXPECT_EQ(overloads->signatures[overloads->activeSignature].parameters[0].type, Type(VariableType::Int));

    // A constructor and a method.
    const auto f = compile(
        "class P {\n    public var v : int = 0;\n    fun init(v : int) {\n        this.v = v;\n    }\n    fun add(n : int) : int "
        "{\n        return this.v + n;\n    }\n}\nvar p = P(1);\nvar s = p.add(2);\n");
    EXPECT_EQ(f.model().signatureAt(0, f.at("1);"))->signatures[0].label(), "P(v : int) : P");
    EXPECT_EQ(f.model().signatureAt(0, f.at("2);"))->signatures[0].label(), "add(n : int) : int");
}

// T63: the default values in the signatures, the parameter of a named argument; a parameter used in a default value
// of a method (compiled in its hidden method `$m`) is one symbol.
TEST(SemanticModelTests, DefaultValuesAndNamedArguments)
{
    const auto c = compile(R"(fun range(start : int, end : int = start + 10) : int {
    return end;
}
var a = range(1, end: 2);
var b = range(end: 3, start: 4);
)");
    const auto help = c.model().signatureAt(0, c.at("2);"));
    ASSERT_TRUE(help);
    EXPECT_EQ(help->signatures[0].label(), "range(start : int, end : int = start + 10) : int");
    EXPECT_EQ(help->activeParameter, 1u);
    EXPECT_EQ(c.model().signatureAt(0, c.at("3,"))->activeParameter, 1u);
    EXPECT_EQ(c.model().signatureAt(0, c.at("4)"))->activeParameter, 0u);
    const auto* start = c.symbolAt("start");
    ASSERT_TRUE(start);
    EXPECT_EQ(c.model().references(start->id).size(), 2u);

    const auto m = compile(R"(class P {
    fun init() {}
    fun move(dx : int, dy : int = dx) : int {
        return dx + dy;
    }
}
var p = P().move(1);
)");
    const auto* dx = m.symbolAt("dx");
    ASSERT_TRUE(dx);
    EXPECT_EQ(m.model().references(dx->id).size(), 3u);
    EXPECT_EQ(m.model().signatureAt(0, m.at("1);"))->signatures[0].label(), "move(dx : int, dy : int = dx) : int");

    // A native function.
    const auto n = compile("import strings;\nvar i = strings::find(\"ab\", \"b\");\n");
    EXPECT_EQ(n.model().signatureAt(0, n.at("\"b\")"))->signatures[0].label(),
              "find(text : string, needle : string, from : int = 0) : int");
}

TEST(SemanticModelTests, Labels)
{
    const auto c = compile("@outer: while (true) {\n    while (true) {\n        break @outer;\n    }\n}\n");
    const auto* label = c.symbolAt("@outer;");
    ASSERT_TRUE(label);
    EXPECT_EQ(label->kind, Kind::Label);
    EXPECT_EQ(c.model().references(label->id).size(), 2u);
    EXPECT_EQ(c.model().definition(0, c.at("@outer;"))->start, 0);
}

TEST(SemanticModelTests, TypesOfExpressions)
{
    const auto c = compile("var a = 1;\nvar b = (a + 2) * 3.0;\n");
    EXPECT_EQ(c.model().typeAt(0, c.at("a + 2")), Type(VariableType::Int));
    EXPECT_EQ(c.model().typeAt(0, c.at("+ 2")), Type(VariableType::Int));
}

TEST(SemanticModelTests, AnonymousFunctions)
{
    // T56: the parameters of an anonymous function, with the types given by the expected type, and its scope.
    const auto c = compile(R"(fun apply(x : int, f : (int) -> int) : int { return f(x); }
var total = 1;
apply(2, (value) => value + total);
apply(3, fun (item) {
    const doubled = item * 2;
    return doubled;
});
const choice = if (total > 0) "yes" else "no";
)");
    ASSERT_TRUE(c.compilation.succeeded());

    const auto* value = c.symbolAt("value + total");
    ASSERT_TRUE(value);
    EXPECT_EQ(value->kind, Kind::Parameter);
    EXPECT_EQ(value->type, Type(VariableType::Int));
    EXPECT_EQ(c.model().references(value->id).size(), 2u);
    EXPECT_EQ(c.model().typeAt(0, c.at("value + total")), Type(VariableType::Int));

    // The parameter and the locals of the body are visible in it, not after it.
    const auto inside = c.visibleAt(c.at("return doubled"));
    EXPECT_TRUE(contains(inside, "item"));
    EXPECT_TRUE(contains(inside, "doubled"));
    EXPECT_TRUE(contains(inside, "total"));
    const auto after = c.visibleAt(c.at("const choice"));
    EXPECT_FALSE(contains(after, "item"));
    EXPECT_FALSE(contains(after, "value"));

    const auto* choice = c.symbolAt("choice");
    ASSERT_TRUE(choice);
    EXPECT_EQ(choice->type, Type(VariableType::String));
}

TEST(SemanticModelTests, DocumentSymbols)
{
    const auto c = compile(R"(namespace geo {
    fun area(w : real, h : real) : real {
        fun twice(v : real) : real {
            return 2.0 * v;
        }
        return twice(w * h);
    }
}
class Point {
    public var x : real = 0.0;
    fun norm() : real {
        return this.x;
    }
}
const LIMIT = 10;
)");
    const auto symbols = c.model().documentSymbols(0);
    ASSERT_EQ(symbols.size(), 3u);
    EXPECT_EQ(symbols[0].name, "geo");
    EXPECT_EQ(symbols[0].kind, Kind::Namespace);
    ASSERT_EQ(symbols[0].children.size(), 1u);
    EXPECT_EQ(symbols[0].children[0].detail, "(real, real) -> real");
    ASSERT_EQ(symbols[0].children[0].children.size(), 1u);
    EXPECT_EQ(symbols[0].children[0].children[0].name, "twice");
    EXPECT_EQ(symbols[1].kind, Kind::Class);
    ASSERT_EQ(symbols[1].children.size(), 2u);
    EXPECT_EQ(symbols[1].children[0].kind, Kind::Field);
    EXPECT_EQ(symbols[1].children[0].detail, "real");
    EXPECT_EQ(symbols[1].children[1].kind, Kind::Method);
    EXPECT_EQ(symbols[2].kind, Kind::Constant);
    EXPECT_EQ(symbols[2].detail, "int");
    EXPECT_EQ(symbols[2].selection.start, c.at("LIMIT"));
}

TEST(SemanticModelTests, Modules)
{
    MemoryModuleLoader loader;
    loader.add("util/geo.iki",
               "export fun area(w : real, h : real) : real {\n    return w * h;\n}\nfun hidden() {\n}\n");
    const std::string main = "import \"util/geo.iki\";\nvar a = geo::area(1.0, 2.0);\ngeo::\n";
    CompilationOptions options;
    options.semanticModel = true;
    const auto compilation = compileProgram("main.iki", "main.iki", main, loader, options);
    ASSERT_TRUE(compilation.model);
    const auto& model = *compilation.model;

    const auto at = [&](const std::string& needle) {
        return static_cast<int32_t>(main.find(needle));
    };
    const auto geo = model.symbolAt(0, at("geo::area"));
    ASSERT_TRUE(geo);
    EXPECT_EQ(model.symbol(geo->symbol).kind, Kind::Module);
    // The definition of a module is its file.
    EXPECT_EQ(model.definition(0, at("geo::area"))->fileId, 1);

    // `area` is declared in the other file.
    const auto area = model.symbolAt(0, at("area("));
    ASSERT_TRUE(area);
    EXPECT_EQ(model.symbol(area->symbol).declaration->fileId, 1);
    EXPECT_EQ(model.references(area->symbol).size(), 2u);

    // Only the exported members.
    std::vector<std::string> names;

    for (const auto& visible : model.visibleSymbolsAt(0, static_cast<int32_t>(main.size()) - 1)) {
        names.push_back(visible.name);
    }

    EXPECT_EQ(names, std::vector<std::string>{"area"});
    // The structure of the module.
    EXPECT_EQ(model.documentSymbols(1).size(), 2u);
}

TEST(SemanticModelTests, IncompleteCode)
{
    // Each of them has a syntax error at the end: the model still knows the rest.
    for (const auto* text : {"var a = 1;\nvar b = ",
                             "var a = 1;\nvar b = a +",
                             "var a = 1;\nfun f(x : int) : int {\n    return x",
                             "var a = 1;\nvar s = \"unterminated",
                             "var a = 1;\nvar s = \"bad \\q escape\";\nvar t = a",
                             "var a = 1;\n#\nvar t = a",
                             "var a = 1;\nif (a == 1",
                             "var a = 1;\nwhile (",
                             "var a = 1;\nbreak;\nvar c = a",
                             "var a = 1;\n{\n    import io;\n    namespace n {}\n}\nvar c = a"}) {
        const auto c = compile(text);
        EXPECT_FALSE(c.compilation.succeeded()) << text;
        const auto* a = c.symbolAt("a = 1");
        ASSERT_TRUE(a) << text;
        EXPECT_EQ(a->kind, Kind::Variable) << text;
        EXPECT_TRUE(contains(c.visibleAt(static_cast<int32_t>(c.text.size())), "a")) << text;
    }
}

TEST(SemanticModelTests, TheModelDoesNotChangeTheDiagnostics)
{
    for (const auto* text : {"var a = 1;\nvar b = a +;\nprint(c);\n",
                             "var a = 1\nvar b = 2;\n",
                             "fun f() : int {\n}\nvar x : string = 1;\n",
                             "var s = \"abc\nvar t = 1 2 3;\n",
                             "var p = q.;\nf(1, ;\n"}) {
        CompilationOptions withModel;
        withModel.semanticModel = true;
        const auto plain = compileSource(UnicodeString::fromUTF8(text));
        const auto modeled = compileSource(UnicodeString::fromUTF8(text), withModel);
        ASSERT_EQ(plain.diagnostics.diagnostics().size(), modeled.diagnostics.diagnostics().size()) << text;

        for (std::size_t i = 0; i < plain.diagnostics.diagnostics().size(); ++i) {
            EXPECT_EQ(plain.diagnostics.diagnostics()[i].message, modeled.diagnostics.diagnostics()[i].message) << text;
        }

        EXPECT_EQ(plain.failedStage, modeled.failedStage) << text;
        EXPECT_FALSE(plain.model);
    }
}

TEST(SemanticModelTests, Positions)
{
    const auto c = compile("var a = 1;\r\nvar s = \"\xF0\x9F\x98\x80\";\nvar b = a;\n");
    // LSP positions count UTF-16 code units: the emoji is two.
    const auto offset = c.model().offsetOf(0, 2, 8);
    EXPECT_EQ(c.model().positionOf(0, offset), std::pair(2, 8));
    EXPECT_EQ(c.model().symbol(c.model().symbolAt(0, offset)->symbol).name, "a");
    EXPECT_EQ(c.model().offsetOf(0, 0, 100), 10); // clamped to the end of the line
    // The end of the line as some editors write it.
    EXPECT_EQ(c.model().offsetOf(0, 2, std::numeric_limits<int32_t>::max()), c.model().offsetOf(0, 2, 1000));
}

TEST(SemanticModelTests, ClassNamesInTypes)
{
    const auto c = compile(R"(class Point {
    public var next : list<Point> = [];
}
fun origin(p : Point, f : (Point) -> Point) : Point {
    return f(p);
}
var q : Point = Point();
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* point = c.symbolAt("Point {");
    ASSERT_TRUE(point);
    // The declaration, the field, four in the signature, the variable and the constructor.
    EXPECT_EQ(c.model().references(point->id).size(), 8u);
    EXPECT_EQ(c.symbolAt("Point = ")->id, point->id);
    EXPECT_TRUE(c.model().symbol(c.symbolAt("q :")->id).type.has_value());
    EXPECT_FALSE(c.model().symbol(c.symbolAt("q :")->id).inferred);
}

TEST(SemanticModelTests, ParseCacheReusesUnchangedFiles)
{
    MemoryModuleLoader loader;
    loader.add("shapes.iki", "export class Shape {\n    public var size : int = 1;\n}\n");
    const std::string main =
        "import \"shapes.iki\";\nfun area(s : shapes::Shape) : int {\n    return s.size;\n}\nvar a = area(shapes::Shape());\n";
    ParseCache cache;
    CompilationOptions options;
    options.semanticModel = true;
    options.cache = &cache;

    const auto first = compileProgram("main.iki", "main.iki", main, loader, options);
    ASSERT_TRUE(first.succeeded());
    EXPECT_EQ(cache.hits(), 0u);
    const auto second = compileProgram("main.iki", "main.iki", main, loader, options);
    ASSERT_TRUE(second.succeeded());
    EXPECT_EQ(cache.hits(), 2u);
    EXPECT_EQ(second.model->occurrences().size(), first.model->occurrences().size());
    EXPECT_EQ(second.statements, first.statements); // the same tree

    // The module changes, the main file is reused: its types are resolved again (the field is now a string).
    loader.add("shapes.iki", "export class Shape {\n    public var size : string = \"\";\n}\n");
    const auto third = compileProgram("main.iki", "main.iki", main, loader, options);
    EXPECT_EQ(third.statements, first.statements);
    ASSERT_FALSE(third.succeeded());
    EXPECT_EQ(third.diagnostics.diagnostics().front().code, "E0401");

    // The class disappears: the type of the parameter is undefined.
    loader.add("shapes.iki", "export var other = 1;\n");
    const auto fourth = compileProgram("main.iki", "main.iki", main, loader, options);
    ASSERT_FALSE(fourth.succeeded());
    EXPECT_EQ(fourth.diagnostics.diagnostics().front().code, "E0200");

    // Back to the first version: the same results as the first time.
    loader.add("shapes.iki", "export class Shape {\n    public var size : int = 1;\n}\n");
    const auto fifth = compileProgram("main.iki", "main.iki", main, loader, options);
    EXPECT_TRUE(fifth.succeeded());
    EXPECT_TRUE(fifth.script);
}

TEST(SemanticModelTests, CancelledCompilation)
{
    std::atomic<bool> cancel = true;
    CompilationOptions options;
    options.semanticModel = true;
    options.cancel = &cancel;
    EXPECT_THROW(std::ignore = compileSource(UnicodeString::fromUTF8("var a = 1;\n"), options), CompilationCancelled);
    cancel = false;
    EXPECT_TRUE(compileSource(UnicodeString::fromUTF8("var a = 1;\n"), options).succeeded());
}

// T44a: the placeholders of the interpolated strings are expressions like the others: their names are references,
// the members and the names complete there, also while the string is being typed.
TEST(SemanticModelTests, InterpolatedStrings)
{
    const auto c = compile(R"(import math;
class Hero { public var name : string; fun init(n : string) { this.name = n; } }
const hero = Hero("Hana");
const hp = 7;
const text = $"{hero.name} has {hp:>3} HP, {math::PI:.2}";
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* hp = c.symbolAt("hp:");
    ASSERT_TRUE(hp);
    EXPECT_EQ(hp->kind, Kind::Constant);
    EXPECT_EQ(c.model().references(hp->id).size(), 2u);
    EXPECT_TRUE(c.symbolAt("hero.name"));
    EXPECT_EQ(c.model().typeAt(0, c.at("$\"")), Type(VariableType::String));
    EXPECT_TRUE(contains(c.membersAt(c.at("name} has")), "name"));
    // A library constant (T44a).
    const auto* pi = c.symbolAt("PI");
    ASSERT_TRUE(pi);
    EXPECT_EQ(pi->type, Type(VariableType::Real));

    // Being typed: the placeholder is not closed, the string neither.
    const auto typing = compile(
        "class Hero { public var name : string; fun init(n : string) { this.name = n; } }\nconst hero = Hero(\"Hana\");\nconst text = $\"{hero.");
    EXPECT_FALSE(typing.compilation.succeeded());
    EXPECT_TRUE(contains(typing.membersAt(static_cast<int32_t>(typing.text.size())), "name"));
    const auto names = compile("const hp = 1;\nconst text = $\"a {h");
    EXPECT_TRUE(contains(names.visibleAt(static_cast<int32_t>(names.text.size())), "hp"));
}

// T33: the type parameters are symbols of the function (in its signature and body, also in the functions nested in
// it); a call shows the generic function instantiated.
// T34: the inherited members, the members that are not public only after `this.`, `super.m` and the base class.
TEST(SemanticModelTests, Inheritance)
{
    const auto c = compile(R"(abstract class Shape {
    protected var name : string = "";
    abstract fun area() : real;
    fun describe() : string {
        return this.name;
    }
}
class Circle : Shape {
    public var r : real = 1.0;
    override fun area() : real {
        return this.r;
    }
    override fun describe() : string {
        return super.describe();
    }
}
const c = Circle();
c.area();
)");
    ASSERT_TRUE(c.compilation.succeeded());

    const auto outside = c.membersAt(c.at("c.area") + 2);
    EXPECT_EQ(outside, (std::vector<std::string>{"r", "area", "describe"}));
    const auto inside = c.membersAt(c.at("this.r") + 5);
    EXPECT_EQ(inside, (std::vector<std::string>{"name", "r", "area", "describe"}));

    const auto* shape = c.symbolAt("Shape {", 0);
    ASSERT_TRUE(shape);
    const auto* base = c.symbolAt("Shape {", 1);
    ASSERT_TRUE(base);
    EXPECT_EQ(base->id, shape->id);

    const auto* describe = c.symbolAt("describe();");
    ASSERT_TRUE(describe);
    EXPECT_EQ(describe->qualifiedName, "Shape::describe");
}

TEST(SemanticModelTests, DeclarationsForTheOutlines)
{
    // T67: what the declarations say, for `ikizama-dev query`.
    const auto c = compile(R"(#[derive(equatable)]
#[implements(printable)]
export class Point {
    public const x : int = 1;
    var hidden : int = 0;

    fun init(x : int, y : int = 2) {}

    fun toString() : string {
        return "point";
    }
}

export abstract class Shape {
    /// Its area.
    abstract fun area(key : int = 3) : real;

    protected fun sides() : int {
        return 4;
    }
}

export class Square : Shape {
    #[deprecated(note = "use size", since = "1.2")]
    override fun area(key : int) : real {
        return 1.0;
    }
}

const LIMIT = 10;
const shape : Shape = Square();
shape.area();
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* point = c.symbolAt("Point");
    ASSERT_TRUE(point);
    EXPECT_EQ(point->derives, std::vector<std::string>{"equatable"});
    EXPECT_EQ(point->implements, std::vector<std::string>{"printable"});
    EXPECT_FALSE(point->isAbstract);
    EXPECT_FALSE(point->isHost);
    ASSERT_EQ(point->signatures.size(), 1U);
    EXPECT_EQ(point->signatures[0].label(), "Point(x : int, y : int = 2) : Point");
    const auto* shape = c.symbolAt("Shape");
    ASSERT_TRUE(shape);
    EXPECT_TRUE(shape->isAbstract);
    const auto* limit = c.symbolAt("LIMIT");
    ASSERT_TRUE(limit);
    EXPECT_EQ(limit->value, "10");

    const auto member = [&c](const SemanticModel::SymbolInfo& klass, const std::string& name) {
        for (auto& each : c.model().membersOf(*klass.type)) {
            if (each.name == name) {
                return each;
            }
        }

        ADD_FAILURE() << name;
        return SemanticModel::Member{};
    };
    EXPECT_TRUE(member(*point, "x").isConst);
    EXPECT_FALSE(member(*point, "hidden").isPublic);
    EXPECT_FALSE(member(*point, "hidden").isProtected);
    EXPECT_TRUE(member(*point, "equals").isDerived);
    EXPECT_FALSE(member(*point, "toString").isDerived);

    // An abstract method has no symbol: its declaration is found all the same.
    const auto area = member(*shape, "area");
    EXPECT_TRUE(area.isAbstract);
    EXPECT_FALSE(area.symbol);
    EXPECT_EQ(area.documentation, "Its area.");
    EXPECT_EQ(area.defaults, std::vector<std::string>{"3"});
    const auto definition = c.model().definition(0, c.at("shape.area") + 7);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->start, c.at("area(key"));

    const auto* square = c.symbolAt("Square");
    ASSERT_TRUE(square);
    const auto overriding = member(*square, "area");
    EXPECT_TRUE(overriding.isOverride);
    EXPECT_EQ(overriding.owner, "Square");
    EXPECT_EQ(overriding.deprecation, "deprecated since 1.2: use size");
    const auto* declared = c.symbolAt("area(key", 1);
    ASSERT_TRUE(declared);
    EXPECT_EQ(declared->deprecationNote, "use size");
    EXPECT_TRUE(member(*square, "sides").isProtected);
    EXPECT_EQ(member(*square, "sides").owner, "Shape");
}

TEST(SemanticModelTests, NoMemberWhereNothingIsWritten)
{
    // T67: the `this` of the initial value of a field is not in the source.
    const auto c = compile("class Point {\n    public var x : real = 0.0;\n}\n\nPoint().x;\n");
    ASSERT_TRUE(c.compilation.succeeded());
    EXPECT_FALSE(c.model().memberAt(0, 0));
    EXPECT_TRUE(c.model().memberAt(0, c.at("().x") + 3));
}

TEST(SemanticModelTests, HabitsOfOtherLanguages)
{
    // T84: a construct of another language is an error, and the program is still understood.
    const auto c = compile(
        "class Point {\n    public var x : int = 0;\n}\n"
        "let p = new Point();\n"
        "fn twice(n: int) -> int { return n * 2; }\n"
        "const s = p.x > 0 ? \"a\" : \"b\";\n"
        "if p.x > 1 { twice(p.x); }\n");
    EXPECT_FALSE(c.compilation.succeeded());
    ASSERT_TRUE(c.compilation.model);
    const auto* p = c.symbolAt("p = new");
    ASSERT_TRUE(p);
    ASSERT_TRUE(p->type);
    EXPECT_EQ(p->type->toString(), "Point");
    EXPECT_EQ(c.membersAt(c.at("p.x > 1") + 2), std::vector<std::string>{"x"});
    const auto* s = c.symbolAt("s = p.x");
    ASSERT_TRUE(s);
    ASSERT_TRUE(s->type);
    EXPECT_EQ(s->type->toString(), "string");
    const auto definition = c.model().definition(0, c.at("twice(p.x)"));
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->start, c.at("twice(n"));
}
