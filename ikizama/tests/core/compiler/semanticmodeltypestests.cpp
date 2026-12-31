// T50: the semantic model of the types of the language (enums, tuples, generics, containers, generators, the narrowing).

#include "semanticmodelsupport.h"

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::tests::semantic;

// T58: the methods of the basic types after `s.`, their signatures (also of an overload chosen by the arguments), the
// types of the calls.
TEST(SemanticModelTests, MethodsOfBasicTypes)
{
    const auto c = compile(
        "var s = \" a \";\nvar n = s.trim().length();\nvar r = 2.5;\nvar t = r.round().toString();\n"
        "var f = \"{0}\".format([1]);\nvar i = s.find(\"a\", from: 1);\n");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto text = c.model().membersAt(0, c.at("s.trim") + 2);
    ASSERT_TRUE(text);
    const auto find = std::find_if(text->begin(), text->end(), [](const auto& m) { return m.name == "find"; });
    ASSERT_NE(find, text->end());
    EXPECT_EQ(find->type->toString(), "(string, int) -> int");
    EXPECT_EQ(find->parameters, (std::vector<std::string>{"needle", "from"}));
    EXPECT_TRUE(contains(c.membersAt(c.at("s.trim") + 2), "toInt"));
    EXPECT_FALSE(contains(c.membersAt(c.at("s.trim") + 2), "parseInt"));
    EXPECT_EQ(c.membersAt(c.at("r.round") + 2), (std::vector<std::string>{"round", "toString", "trunc"}));
    EXPECT_EQ(c.membersAt(c.at(").toString") + 2), (std::vector<std::string>{"toBase", "toReal", "toString"}));
    EXPECT_EQ(c.model().typeAt(0, c.at("length"))->toString(), "() -> int");
    EXPECT_EQ(c.model().signatureAt(0, c.at("\"a\", from"))->signatures[0].label(),
              "find(needle : string, from : int = 0) : int");
    const auto format = c.model().signatureAt(0, c.at("[1]"));
    ASSERT_TRUE(format);
    EXPECT_EQ(format->signatures.size(), 4u);
    EXPECT_EQ(format->signatures[format->activeSignature].label(), "format(values : list<T>) : string");
}

// T65: the methods of bytes after `b.`, the type of a bytes literal and of `b[i]`.
TEST(SemanticModelTests, Bytes)
{
    const auto c = compile("var b = b\"GIF\";\nvar n = b.slice(1).length() + b[0];\nvar t = \"x\".toBytes();\n");
    ASSERT_TRUE(c.compilation.succeeded());
    EXPECT_EQ(c.membersAt(c.at("b.slice") + 2),
              (std::vector<std::string>{"contains",
                                        "endsWith",
                                        "find",
                                        "findLast",
                                        "isEmpty",
                                        "length",
                                        "readInt",
                                        "readReal",
                                        "repeat",
                                        "replace",
                                        "slice",
                                        "split",
                                        "startsWith",
                                        "toList",
                                        "toString",
                                        "toText",
                                        "toTextLossy"}));
    EXPECT_EQ(c.model().typeAt(0, c.at("b\"GIF"))->toString(), "bytes");
    EXPECT_EQ(c.model().typeAt(0, c.at("b[0]"))->toString(), "bytes");
    EXPECT_EQ(c.model().typeAt(0, c.at("toBytes"))->toString(), "() -> bytes");
    EXPECT_TRUE(contains(c.membersAt(c.at("toBytes")), "toBytes"));
}

// T62: the elements of a tuple after `t.`; the names of a destructuring are symbols, with their references.
TEST(SemanticModelTests, Tuples)
{
    const auto c = compile(
        "var t = (1, \"a\");\nvar n = t.0;\nconst (q, (r, _)) = (1, (2, 3));\nvar s = q + r;\n"
        "for ((k, v) in [(1, 2)]) {\n    s = k + v;\n}\n(n, s) = (s, n);\n");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto members = c.model().membersAt(0, c.at("t.0") + 2);
    ASSERT_TRUE(members);
    ASSERT_EQ(members->size(), 2u);
    EXPECT_EQ((*members)[0].name, "0");
    EXPECT_EQ((*members)[1].type->toString(), "string");
    EXPECT_EQ(c.model().typeAt(0, c.at("t.0"))->toString(), "(int, string)");
    const auto* q = c.symbolAt("q, (r");
    ASSERT_TRUE(q);
    EXPECT_EQ(q->kind, Kind::Constant);
    EXPECT_EQ(c.model().references(q->id).size(), 2u);
    const auto* k = c.symbolAt("k, v)");
    ASSERT_TRUE(k);
    EXPECT_EQ(c.model().references(k->id).size(), 2u);
    const auto* n = c.symbolAt("n = t.0");
    ASSERT_TRUE(n);
    EXPECT_EQ(c.model().references(n->id).size(), 3u);
    // The hidden values of the patterns are not symbols.
    const auto visible = c.visibleAt(static_cast<int32_t>(c.text.size()));
    EXPECT_TRUE(
        std::none_of(visible.begin(), visible.end(), [](const std::string& name) { return name.starts_with("$"); }));
    EXPECT_TRUE(contains(visible, "q"));
}

// T64: the variants of an enum with data after `Shape::`, their fields after `s.` once narrowed, the methods of the
// values, the signature of a variant with data, the types of the variants.
TEST(SemanticModelTests, EnumsWithData)
{
    const auto c = compile(
        "enum Shape { Empty, Circle(real), Rect { width : real, height : real } }\n"
        "fun f(s : Shape) : real {\n"
        "    if (s is Shape::Rect) {\n"
        "        return s.width;\n"
        "    }\n"
        "    return 0.0;\n"
        "}\n"
        "const c = Shape::Rect(width: 1.0, height: 2.0);\n"
        "const n = c.name();\n");
    ASSERT_TRUE(c.compilation.succeeded());
    EXPECT_EQ(c.membersAt(c.at("s.width") + 2), (std::vector<std::string>{"width", "height", "name", "toString"}));
    EXPECT_EQ(c.membersAt(c.at("c.name") + 2), (std::vector<std::string>{"name", "toString"}));
    EXPECT_EQ(c.model().typeAt(0, c.at("s.width"))->toString(), "Shape::Rect");
    EXPECT_EQ(c.model().typeAt(0, c.at("c.name"))->toString(), "Shape");
    const auto* rect = c.symbolAt("Rect {");
    ASSERT_TRUE(rect);
    EXPECT_EQ(rect->kind, Kind::Function);
    EXPECT_EQ(c.model().references(rect->id).size(), 3u);
    const auto* empty = c.symbolAt("Empty,");
    ASSERT_TRUE(empty);
    EXPECT_EQ(empty->kind, Kind::Constant);
    const auto help = c.model().signatureAt(0, c.at("height: 2.0"));
    ASSERT_TRUE(help);
    EXPECT_EQ(help->signatures[0].label(), "Rect(width : real, height : real) : Shape");
    // T32c: a field by name is a symbol of its variant, `s.width` refers to it.
    const auto* width = c.symbolAt("width;");
    ASSERT_TRUE(width);
    EXPECT_EQ(width->kind, Kind::Field);
    EXPECT_EQ(width->qualifiedName, "Shape::Rect::width");
    ASSERT_TRUE(width->type);
    EXPECT_EQ(width->type->toString(), "real");
    ASSERT_TRUE(width->container);
    EXPECT_EQ(*width->container, rect->id);
    EXPECT_EQ(c.model().references(width->id).size(), 2u);
    EXPECT_EQ(c.symbolAt("width : real"), width);
}

// T32a: the names of the arms of a `match` (a statement, an expression) are visible in their arm only; the variants, the
// types and the constants of the patterns are references; a name takes the type of its part.
TEST(SemanticModelTests, Match)
{
    const auto c = compile(
        "enum Shape { Empty, Circle(real), Rect { width : real, height : real } }\n"
        "const LIMIT = 3;\n"
        "fun f(s : Shape, x : int | string) : real {\n"
        "    match (x) {\n"
        "        n : int if n > LIMIT => { return 1.0; }\n"
        "        _ => {}\n"
        "    }\n"
        "    return match (s) {\n"
        "        Shape::Circle(r) => r * r,\n"
        "        Shape::Rect { width, height: h } => width * h,\n"
        "        Shape::Empty => 0.0,\n"
        "    };\n"
        "}\n");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* n = c.symbolAt("n : int");
    ASSERT_TRUE(n);
    EXPECT_EQ(n->kind, Kind::Constant);
    EXPECT_EQ(c.model().references(n->id).size(), 2u);
    const auto* r = c.symbolAt("r) =>");
    ASSERT_TRUE(r);
    EXPECT_EQ(c.model().references(r->id).size(), 3u);
    EXPECT_EQ(c.model().typeAt(0, c.at("r * r"))->toString(), "real");
    const auto* h = c.symbolAt("h }");
    ASSERT_TRUE(h);
    EXPECT_EQ(c.model().references(h->id).size(), 2u);
    const auto* width = c.symbolAt("width, height:");
    ASSERT_TRUE(width);
    EXPECT_EQ(width->kind, Kind::Constant);
    EXPECT_EQ(c.model().references(width->id).size(), 2u);
    // T32c: a field written by name refers to the field (`height:`); `{ width }` is the name given by the arm only.
    const auto* height = c.symbolAt("height: h");
    ASSERT_TRUE(height);
    EXPECT_EQ(height->kind, Kind::Field);
    EXPECT_EQ(height, c.symbolAt("height : real"));
    EXPECT_EQ(c.model().references(height->id).size(), 2u);
    const auto* widthField = c.symbolAt("width : real");
    ASSERT_TRUE(widthField);
    EXPECT_EQ(c.model().references(widthField->id).size(), 1u);
    EXPECT_TRUE(contains(c.visibleAt(c.at("r * r")), "r"));
    EXPECT_FALSE(contains(c.visibleAt(c.at("width * h")), "r"));
    EXPECT_TRUE(contains(c.visibleAt(c.at("width * h")), "h"));
    EXPECT_FALSE(contains(c.visibleAt(c.at("return match")), "n"));
    const auto* limit = c.symbolAt("LIMIT =");
    ASSERT_TRUE(limit);
    EXPECT_EQ(c.model().references(limit->id).size(), 2u);
    const auto* circle = c.symbolAt("Circle(real)");
    ASSERT_TRUE(circle);
    EXPECT_EQ(c.model().references(circle->id).size(), 2u);
    const auto* empty = c.symbolAt("Empty,");
    ASSERT_TRUE(empty);
    EXPECT_EQ(c.model().references(empty->id).size(), 2u);
}

// T57: after `?.` the members of the type without none; the type of the chain has none.
TEST(SemanticModelTests, OptionalChaining)
{
    const auto c = compile(R"(class User {
    public var name : string;
    fun init(name : string) {
        this.name = name;
    }
}
const user : User? = none;
const name = user?.name;
const fallback = name ?? "nobody";
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto members = c.membersAt(c.at("?.name") + 2);
    EXPECT_TRUE(contains(members, "name"));
    const auto user = c.model().typeAt(0, c.at("user?."));
    ASSERT_TRUE(user);
    EXPECT_EQ(user->toString(), "User?");
    const auto* name = c.symbolAt("name = user");
    ASSERT_TRUE(name);
    EXPECT_EQ(name->type, Type::unionOf({Type(VariableType::String), Type(VariableType::None)}));
    const auto* fallback = c.symbolAt("fallback");
    ASSERT_TRUE(fallback);
    EXPECT_EQ(fallback->type, Type(VariableType::String));
}

// T30: the type aliases are symbols: their uses in the types are references (also for the aliases of a block, which
// become symbols when their block is compiled), their type is the type they name.
TEST(SemanticModelTests, TypeAliases)
{
    const auto c = compile(R"(typename Count = int;
typename Callback = (Count) -> none;
fun f(n : Count) {
    typename Local = list<Count>;
    const items : Local = [n];
    items.length();
}
f(1);
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* count = c.symbolAt("Count");
    ASSERT_TRUE(count);
    EXPECT_EQ(count->kind, Kind::TypeAlias);
    EXPECT_EQ(count->type, Type(VariableType::Int));
    // The declaration, in Callback, in the parameter, in Local.
    EXPECT_EQ(c.model().references(count->id).size(), 4u);

    const auto* callback = c.symbolAt("Callback");
    ASSERT_TRUE(callback);
    EXPECT_EQ(callback->type->structuralString(), "(int) -> none");

    const auto* local = c.symbolAt("Local", 1);
    ASSERT_TRUE(local);
    EXPECT_EQ(local->kind, Kind::TypeAlias);
    EXPECT_EQ(c.model().references(local->id).size(), 2u);
    const auto definition = c.model().definition(0, c.at("Local", 0, 1));
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->start, c.at("Local"));
    // Visible in the block only.
    EXPECT_TRUE(contains(c.visibleAt(c.at("items.length")), "Local"));
    EXPECT_FALSE(contains(c.visibleAt(c.at("f(1)")), "Local"));
    EXPECT_TRUE(contains(c.visibleAt(c.at("f(1)")), "Callback"));

    // The type of a variable declared with an alias shows the alias.
    const auto* items = c.symbolAt("items");
    ASSERT_TRUE(items);
    EXPECT_EQ(items->type->toString(), "Local");
    EXPECT_EQ(items->type->structuralString(), "list<int>");
}

// T31: an enum is a symbol whose members are its values and its functions (completion after `Color::`); its values
// have the methods of the enums (completion after `c.`).
TEST(SemanticModelTests, Enums)
{
    const auto c = compile(R"(enum Color { Red, Green = 5 }
const c = Color::Green;
const n = c.toInt();
const all = Color::values();
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* color = c.symbolAt("Color");
    ASSERT_TRUE(color);
    EXPECT_EQ(color->kind, Kind::Enum);
    // The declaration, `Color::Green` and `Color::values` (the qualified names refer to the enum too).
    EXPECT_GE(c.model().references(color->id).size(), 1u);

    const auto* green = c.symbolAt("Green;");
    ASSERT_TRUE(green);
    EXPECT_EQ(green->kind, Kind::Constant);
    EXPECT_EQ(green->type->toString(), "Color");
    const auto members = c.visibleAt(c.at("Color::Green") + 7);
    EXPECT_TRUE(contains(members, "Red"));
    EXPECT_TRUE(contains(members, "Green"));
    EXPECT_TRUE(contains(members, "values"));
    EXPECT_TRUE(contains(members, "fromInt"));
    const auto methods = c.membersAt(c.at("c.toInt") + 2);
    EXPECT_TRUE(contains(methods, "toInt"));
    EXPECT_TRUE(contains(methods, "name"));
    EXPECT_TRUE(contains(methods, "toString"));
    const auto* all = c.symbolAt("all");
    ASSERT_TRUE(all);
    EXPECT_EQ(all->type, Type::list(*green->type));
}

// T32: the types narrowed by `is` are the types of the uses (hover), and `is` records the names of its type.
TEST(SemanticModelTests, Narrowing)
{
    const auto c = compile(R"(class Point { public var x : int = 0; }
fun f(value : Point | int | none) : int {
    if (value is Point) {
        return value.x;
    }
    if (value == none) {
        return 0;
    }
    return value;
}
f(none);
)");
    ASSERT_TRUE(c.compilation.succeeded());
    EXPECT_EQ(c.model().typeAt(0, c.at("value.x"))->toString(), "Point");
    EXPECT_EQ(c.model().typeAt(0, c.at("value;"))->toString(), "int");
    EXPECT_EQ(c.model().typeAt(0, c.at("value is"))->toString(), "Point | int | none");
    EXPECT_TRUE(contains(c.membersAt(c.at("value.x") + 6), "x"));
    const auto* point = c.symbolAt("Point");
    ASSERT_TRUE(point);
    // The declaration, in the parameter, after `is`.
    EXPECT_EQ(c.model().references(point->id).size(), 3u);
}

// T42: the variable of a catch (an `error`, in the scope of its block), the fields of the errors after `e.`, the type
// of `x?`.
TEST(SemanticModelTests, ErrorHandling)
{
    const auto c = compile(R"(fun parse(text : string) : int | error {
    return error(text, "parse");
}
fun twice(text : string) : int | error {
    const n = parse(text)?;
    return n * 2;
}
try {
    panic("stop");
} catch (problem) {
    const m = problem.message;
} finally {
    const after = 1;
}
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* problem = c.symbolAt("problem)");
    ASSERT_TRUE(problem);
    EXPECT_EQ(problem->kind, Kind::Variable);
    EXPECT_EQ(problem->type, Type(VariableType::Error));
    EXPECT_EQ(c.model().references(problem->id).size(), 2u);
    const auto fields = c.membersAt(c.at("problem.message") + 8);
    EXPECT_EQ(fields, (std::vector<std::string>{"message", "code", "trace"}));
    EXPECT_EQ(c.model().typeAt(0, c.at("problem.message") + 8), Type(VariableType::String));
    // Not visible outside of its block.
    EXPECT_TRUE(contains(c.visibleAt(c.at("const m")), "problem"));
    EXPECT_FALSE(contains(c.visibleAt(c.at("const after")), "problem"));
    // Right after `?` (at its start: the end of the call) and between the arguments of `error(...)`.
    EXPECT_EQ(c.model().typeAt(0, c.at("?;", 1)), Type(VariableType::Int));
    EXPECT_EQ(c.model().typeAt(0, c.at(", \"parse\"", 1)), Type(VariableType::Error));
}

TEST(SemanticModelTests, Generics)
{
    const auto c = compile(R"(fun pick<T : ordered>(a : T, b : T) : T {
    const best : T = a;
    if (b > best) {
        return b;
    }
    return best;
}
fun wrap<T>(x : T) : list<T> {
    fun inner(y : T) : T {
        return y;
    }
    return [inner(x)];
}
const n = pick(1, 2);
const w = wrap<string>("a");
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* t = c.symbolAt("T :");
    ASSERT_TRUE(t);
    EXPECT_EQ(t->kind, Kind::TypeParameter);
    ASSERT_TRUE(t->type);
    EXPECT_EQ(t->type->constraints(), TypeConstraints(TypeConstraint::Ordered));
    // The declaration, the two parameters, the return type, the constant.
    EXPECT_EQ(c.model().references(t->id).size(), 5u);
    const auto definition = c.model().definition(0, c.at("T = a"));
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->start, c.at("T :"));
    EXPECT_TRUE(contains(c.visibleAt(c.at("return best")), "T"));
    EXPECT_FALSE(contains(c.visibleAt(c.at("const n")), "T"));

    // The T of wrap, also in inner.
    const auto* wrapT = c.symbolAt("T>(x");
    ASSERT_TRUE(wrapT);
    EXPECT_NE(wrapT->id, t->id);
    EXPECT_EQ(c.model().references(wrapT->id).size(), 5u);

    const auto* pick = c.symbolAt("pick(1");
    ASSERT_TRUE(pick);
    EXPECT_EQ(pick->type->toString(), "<T : ordered>(T, T) -> T");
    const Type i(VariableType::Int);
    EXPECT_EQ(c.model().typeAt(0, c.at("pick(1") + 1), Type::function({i, i}, i));
    EXPECT_EQ(c.model().typeAt(0, c.at("(1, 2)") + 1), i);
    EXPECT_EQ(c.model().typeAt(0, c.at("wrap<", 1, 1)),
              Type::function({Type(VariableType::String)}, Type::list(Type(VariableType::String))));
}

// T35: the type parameters of a generic class are symbols seen by its members; the members of a `Box<int>` (also the
// inherited ones) have `T` as `int`.
TEST(SemanticModelTests, GenericClasses)
{
    const auto c = compile(R"(class Box<T> {
    public var value : T;
    fun init(value : T) {
        this.value = value;
    }
    fun get() : T {
        const kept : T = this.value;
        return kept;
    }
    fun map<V>(f : (T) -> V) : Box<V> {
        return Box(f(this.value));
    }
}
class Named<U> : Box<U> {
    fun init(value : U) {
        super.init(value);
    }
}
const b = Box(1);
const n = b.get();
const m = Named("a");
const s = m.value;
const t = b.map((x) => x > 0);
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* t = c.symbolAt("T> {");
    ASSERT_TRUE(t);
    EXPECT_EQ(t->kind, Kind::TypeParameter);
    // The declaration, the field, the parameter of `init`, the return type of `get`, the constant in its body, the
    // parameter of `map`.
    EXPECT_EQ(c.model().references(t->id).size(), 6u);
    const auto definition = c.model().definition(0, c.at("T = this"));
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->start, c.at("T> {"));

    const auto members = c.model().membersAt(0, c.at("b.get") + 2);
    ASSERT_TRUE(members);
    const auto get = std::find_if(members->begin(), members->end(), [](const auto& m) { return m.name == "get"; });
    ASSERT_NE(get, members->end());
    EXPECT_EQ(get->type->toString(), "() -> int");
    const auto inherited = c.model().membersAt(0, c.at("m.value") + 2);
    ASSERT_TRUE(inherited);
    const auto value =
        std::find_if(inherited->begin(), inherited->end(), [](const auto& m) { return m.name == "value"; });
    ASSERT_NE(value, inherited->end());
    EXPECT_EQ(value->type->toString(), "string");
    EXPECT_EQ(c.model().typeAt(0, c.at("b.get") + 3)->toString(), "() -> int");
    EXPECT_EQ(c.symbolAt("b = Box")->type->toString(), "Box<int>");
    EXPECT_EQ(c.symbolAt("s = m")->type->toString(), "string");
    // The U of Named: the declaration, the base, the parameter of `init`.
    const auto* u = c.symbolAt("U> :");
    ASSERT_TRUE(u);
    EXPECT_EQ(c.model().references(u->id).size(), 3u);
    // The V of the generic method `map`: the declaration, its parameter, its return type.
    const auto* v = c.symbolAt("V>(f");
    ASSERT_TRUE(v);
    EXPECT_EQ(v->kind, Kind::TypeParameter);
    EXPECT_EQ(c.model().references(v->id).size(), 3u);
    EXPECT_EQ(c.symbolAt("t = b")->type->toString(), "Box<bool>");
    EXPECT_EQ(c.model().typeAt(0, c.at("b.map") + 3)->toString(), "((int) -> bool) -> Box<bool>");
}

// T35: a generic enum with data: its type parameters are symbols seen by the types of its fields; the fields of a
// variant of an `Option<int>` have `T` as `int`.
TEST(SemanticModelTests, GenericEnums)
{
    const auto c = compile(R"(enum Option<T> {
    None,
    Some { value : T },
}
fun f(o : Option<string>) : string {
    if (o is Option::Some) {
        return o.value;
    }
    return "";
}
const s = Option::Some(value: 1);
const n : Option<real> = Option::None;
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* t = c.symbolAt("T> {");
    ASSERT_TRUE(t);
    EXPECT_EQ(t->kind, Kind::TypeParameter);
    // The declaration, the field.
    EXPECT_EQ(c.model().references(t->id).size(), 2u);
    const auto members = c.model().membersAt(0, c.at("o.value") + 2);
    ASSERT_TRUE(members);
    ASSERT_FALSE(members->empty());
    EXPECT_EQ(members->front().name, "value");
    EXPECT_EQ(members->front().type->toString(), "string");
    EXPECT_EQ(c.model().typeAt(0, c.at("o.value"))->toString(), "Option<string>::Some");
    EXPECT_EQ(c.symbolAt("s = Option")->type->toString(), "Option<int>");
    EXPECT_EQ(c.symbolAt("n : Option")->type->toString(), "Option<real>");
}

// T35b: the types of a generic class and of a generic enum told apart in a union: the variants written after the type
// arguments, the types narrowed by `is` and by the patterns.
TEST(SemanticModelTests, GenericTypesToldApart)
{
    const auto c = compile(R"(enum Option<T> {
    None,
    Some(T),
}
class Box<T> {
    public var value : T;
    fun init(value : T) { this.value = value; }
}
fun f(o : Option<int> | Option<string>) : int {
    return match (o) {
        Option<int>::Some(n) => n,
        Option<string>::Some(text) => text.length(),
        _ => 0,
    };
}
fun g(b : Box<int> | Box<string>) : int {
    if (b is Box<int>) {
        return b.value;
    }
    return 0;
}
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* some = c.symbolAt("Some(n)");
    ASSERT_TRUE(some);
    EXPECT_EQ(some, c.symbolAt("Some(T)"));
    EXPECT_EQ(c.symbolAt("Some(text)"), some);
    const auto* option = c.symbolAt("Option<int>::Some(n)");
    ASSERT_TRUE(option);
    EXPECT_EQ(option->kind, Kind::Enum);
    EXPECT_EQ(c.symbolAt("n) =>")->type->toString(), "int");
    EXPECT_EQ(c.symbolAt("text) =>")->type->toString(), "string");
    EXPECT_EQ(c.model().typeAt(0, c.at("b.value"))->toString(), "Box<int>");
}

// T35: the methods of the sets, deques and heaps after `.`; the parameters of the methods of the containers have names.
TEST(SemanticModelTests, Containers)
{
    const auto c = compile(R"(const s : set<int> = {1};
const added = s.add(2);
const q : deque<string> = [];
q.pushFront("a");
const h : heap<real> = [2.0];
const top = h.peek();
const items = [1];
items.insert(index: 0, value: 3);
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto set = c.membersAt(c.at("s.add") + 2);
    EXPECT_TRUE(contains(set, "union"));
    EXPECT_TRUE(contains(set, "toList"));
    EXPECT_TRUE(contains(c.membersAt(c.at("q.pushFront") + 2), "popFront"));
    EXPECT_TRUE(contains(c.membersAt(c.at("h.peek") + 2), "peek"));
    EXPECT_EQ(c.model().typeAt(0, c.at("h.peek") + 3)->toString(), "() -> real");
    const auto help = c.model().signatureAt(0, c.at("value: 3"));
    ASSERT_TRUE(help);
    EXPECT_EQ(help->signatures[0].label(), "insert(index : int, value : int)");
}

TEST(SemanticModelTests, Generators)
{
    // T43: the methods of a generator, the values in the loops over it and the names of `yield*`.
    const auto c = compile(R"(fun numbers(limit : int) : generator<int> {
    for (n in range(0, limit)) {
        yield n;
    }
    yield* [limit];
}
const g = numbers(3);
const first = g.next();
const texts = g.map((n) => n.toString()).take(2);
for (value in numbers(2)) {
    first + value;
}
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto members = c.membersAt(c.at("g.next") + 2);
    EXPECT_EQ(members,
              (std::vector<std::string>{"hasNext",
                                        "next",
                                        "close",
                                        "map",
                                        "filter",
                                        "take",
                                        "toList",
                                        "drop",
                                        "takeWhile",
                                        "reduce",
                                        "any",
                                        "all",
                                        "count",
                                        "find"}));
    const auto typeAt = [&](const std::string& text, std::size_t offset) {
        const auto type = c.model().typeAt(0, c.at(text) + static_cast<std::int32_t>(offset));
        return type ? type->toString() : std::string("(none)");
    };
    EXPECT_EQ(typeAt("g.next", 0), "generator<int>");
    EXPECT_EQ(typeAt("g.next", 2), "() -> int");
    EXPECT_EQ(typeAt("take(2)", 0), "(int) -> generator<string>");
    EXPECT_EQ(typeAt("value;", 0), "int");
    EXPECT_EQ(typeAt("n.toString", 0), "int");

    // The loop of `yield*` is hidden.
    for (const auto& symbol : c.model().documentSymbols(0)) {
        EXPECT_NE(symbol.name.substr(0, 1), "$");
    }
}

TEST(SemanticModelTests, CollectionFunctions)
{
    // T44e: the collection functions are methods of the containers, with their types made from the arguments, and
    // `range` is a function.
    const auto c = compile(R"(const xs = [3, 1, 2];
const texts = xs.map((x) => x.toString());
const part = xs.slice(1);
const total = xs.reduce(0.5, (sum, x) => sum + x.toReal());
const s = {1, 2};
const evens = s.filter((x) => x % 2 == 0);
const numbers = range(0, 10);
)");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto list = c.membersAt(c.at("xs.map") + 3);
    EXPECT_TRUE(contains(list, "sortedBy"));
    EXPECT_TRUE(contains(list, "findIndex"));
    EXPECT_FALSE(contains(c.membersAt(c.at("s.filter") + 2), "findIndex"));
    const auto typeAt = [&](const std::string& text, std::size_t offset) {
        const auto type = c.model().typeAt(0, c.at(text) + static_cast<std::int32_t>(offset));
        return type ? type->toString() : std::string("(none)");
    };
    EXPECT_EQ(typeAt("xs.map", 3), "((int) -> string) -> list<string>");
    EXPECT_EQ(typeAt("xs.reduce", 3), "(real, (real, int) -> real) -> real");
    EXPECT_EQ(typeAt("s.filter", 2), "((int) -> bool) -> set<int>");
    EXPECT_EQ(typeAt("range", 0), "(int, int, int) -> list<int>");
    // The parameter of the function from the type of the elements.
    EXPECT_EQ(typeAt("x.toString", 0), "int");
    const auto slice = c.model().signatureAt(0, c.at("1);"));
    ASSERT_TRUE(slice);
    EXPECT_EQ(slice->signatures[0].label(), "slice(start : int, end : int = length()) : list<int>");
    const auto range = c.model().signatureAt(0, c.at("10);"));
    ASSERT_TRUE(range);
    EXPECT_EQ(range->signatures[0].label(), "range(start : int, end : int, step : int = 1) : list<int>");
}
