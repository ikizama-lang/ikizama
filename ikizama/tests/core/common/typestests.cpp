#include <ikizama/core/common/types.h>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;

namespace {

// Specification of the operator rules (decision D2), written independently from the tables in types.cpp.
std::optional<VariableType> expectedBinary(OpBinaryOperatorType op, VariableType l, VariableType r)
{
    const bool numeric = l == r && (l == VariableType::Int || l == VariableType::Real);

    switch (op) {
        case OpBinaryOperatorType::Minus:
        case OpBinaryOperatorType::Slash:
        case OpBinaryOperatorType::Star:
        case OpBinaryOperatorType::Percent:
            return numeric ? std::optional(l) : std::nullopt;

        // T41: the bitwise operators and the shifts, ints only.
        case OpBinaryOperatorType::Ampersand:
        case OpBinaryOperatorType::Pipe:
        case OpBinaryOperatorType::Caret:
        case OpBinaryOperatorType::ShiftLeft:
        case OpBinaryOperatorType::ShiftRight:
            return l == VariableType::Int && r == VariableType::Int ? std::optional(l) : std::nullopt;

        case OpBinaryOperatorType::Plus: {
            if (numeric) {
                return l;
            }

            // String concatenation with the textual form of none/bool/int/real/string, on either side.
            const auto printable = [](VariableType t) {
                return t != VariableType::Function && t < VariableType::Class;
            };

            if ((l == VariableType::String && printable(r)) || (r == VariableType::String && printable(l))) {
                return VariableType::String;
            }

            // T65: bytes joined.
            if (l == VariableType::Bytes && r == VariableType::Bytes) {
                return VariableType::Bytes;
            }

            return std::nullopt;
        }

        case OpBinaryOperatorType::EqualEqual:
        case OpBinaryOperatorType::BangEqual:
            // Same kind only; none only with none; functions are not comparable; instances of classes by identity (T34a);
            // T43: nor generators.
            return l == r && l != VariableType::Function && l != VariableType::Generator
                       ? std::optional(VariableType::Bool)
                       : std::nullopt;

        case OpBinaryOperatorType::Greater:
        case OpBinaryOperatorType::GreaterEqual:
        case OpBinaryOperatorType::Less:
        case OpBinaryOperatorType::LessEqual:
            // Ordered kinds only (no bool, no none); T65: bytes.
            return l == r && (l == VariableType::Int || l == VariableType::Real || l == VariableType::String ||
                              l == VariableType::Bytes)
                       ? std::optional(VariableType::Bool)
                       : std::nullopt;

        // T34c: the identity of objects, checked by the analyzer (never by the tables).
        case OpBinaryOperatorType::Identical:
        case OpBinaryOperatorType::NotIdentical:
            return std::nullopt;
    }

    return std::nullopt;
}

std::optional<VariableType> expectedUnary(OpUnaryOperatorType op, VariableType t)
{
    switch (op) {
        case OpUnaryOperatorType::Bang:
            return t == VariableType::Bool ? std::optional(t) : std::nullopt;
        case OpUnaryOperatorType::Minus:
            return t == VariableType::Int || t == VariableType::Real ? std::optional(t) : std::nullopt;
        case OpUnaryOperatorType::Tilde:
            return t == VariableType::Int ? std::optional(t) : std::nullopt;
    }

    return std::nullopt;
}

std::string name(std::optional<VariableType> t)
{
    return t ? std::string(magic_enum::enum_name(*t)) : "<invalid>";
}

} // namespace

TEST(TypesTests, binaryOperatorTableMatchesTheRules)
{
    int checked = 0;

    for (auto op : magic_enum::enum_values<OpBinaryOperatorType>()) {
        for (auto l : magic_enum::enum_values<VariableType>()) {
            for (auto r : magic_enum::enum_values<VariableType>()) {
                EXPECT_EQ(name(binaryResultType(op, l, r)), name(expectedBinary(op, l, r)))
                    << magic_enum::enum_name(l) << " " << toString(op) << " " << magic_enum::enum_name(r);
                ++checked;
            }
        }
    }

    // T31: the enums are compared by the analysis (values of the same enum), not by this table.
    // T34c: 18 operators with `===` and `!==`. T35: 18 kinds (`set`, `deque`, `heap`); T43: 19 (`generator`); T65: 20
    // (`bytes`).
    EXPECT_EQ(checked, 18 * 20 * 20);
}

TEST(TypesTests, unaryOperatorTableMatchesTheRules)
{
    for (auto op : magic_enum::enum_values<OpUnaryOperatorType>()) {
        for (auto t : magic_enum::enum_values<VariableType>()) {
            EXPECT_EQ(name(unaryResultType(op, t)), name(expectedUnary(op, t)))
                << toString(op) << " " << magic_enum::enum_name(t);
        }
    }
}

TEST(TypesTests, typesCompareStructurally)
{
    const Type i(VariableType::Int);
    const Type r(VariableType::Real);
    const auto f1 = Type::function({i, r}, Type(VariableType::Bool));
    const auto f2 = Type::function({i, r}, Type(VariableType::Bool));
    const auto f3 = Type::function({r, i}, Type(VariableType::Bool));
    const auto f4 = Type::function({i, r}, Type(VariableType::Int));
    const auto f5 = Type::function({i}, Type(VariableType::Bool));

    EXPECT_EQ(Type(), Type(VariableType::None));
    EXPECT_EQ(i, Type(VariableType::Int));
    EXPECT_NE(i, r);
    EXPECT_EQ(f1, f2);
    EXPECT_NE(f1, f3);
    EXPECT_NE(f1, f4);
    EXPECT_NE(f1, f5);
    EXPECT_NE(f1, Type(VariableType::Bool));
    EXPECT_EQ(Type::function({f1}, f1), Type::function({f2}, f2));

    EXPECT_TRUE(f1.isFunction());
    EXPECT_FALSE(i.isFunction());
    EXPECT_TRUE(i.parameters().empty());
    EXPECT_EQ(f1.parameters().size(), 2u);
    EXPECT_EQ(f1.returnType(), Type(VariableType::Bool));
}

TEST(TypesTests, textualForms)
{
    const auto inner = Type::function({Type(VariableType::Real)}, Type(VariableType::Bool));
    const auto outer = Type::function({Type(VariableType::Int), inner}, inner);

    EXPECT_EQ(Type(VariableType::String).toString(), "string");
    EXPECT_EQ(Type::function({}, Type()).toString(), "() -> none");
    EXPECT_EQ(outer.toString(), "(int, (real) -> bool) -> (real) -> bool");
    EXPECT_EQ(outer.signature(), "(int,(real)->bool)->(real)->bool");
}

TEST(TypesTests, parseIsTheInverseOfSignature)
{
    const auto inner = Type::function({Type(VariableType::Real)}, Type(VariableType::Bool));

    for (const auto& t : {Type(),
                          Type(VariableType::Bool),
                          Type(VariableType::Int),
                          Type(VariableType::Real),
                          Type(VariableType::String),
                          Type::function({}, Type()),
                          inner,
                          Type::function({Type(VariableType::Int), inner, Type(VariableType::String)}, inner)}) {
        const auto parsed = Type::parse(t.signature());
        ASSERT_TRUE(parsed.has_value()) << t.signature();
        EXPECT_EQ(*parsed, t) << t.signature();
        EXPECT_EQ(Type::parse(t.toString()), t) << t.toString();
    }
}

TEST(TypesTests, parseRejectsInvalidSignatures)
{
    for (const auto* s : {"",
                          "1abc",
                          "geo::",
                          "(int",
                          "()",
                          "int|",
                          "|int",
                          "(int)->",
                          "int->bool",
                          "(int,)->bool",
                          "(int)->bool extra",
                          "()->(",
                          "a-b"}) {
        EXPECT_FALSE(Type::parse(s).has_value()) << s;
    }
}

// T34a: classes are nominal types, compared by their unique name; a signature names them by it.
TEST(TypesTests, classTypes)
{
    const auto point = Type::classType("$1::geo::Point", "geo::Point");
    EXPECT_TRUE(point.isClass());
    EXPECT_EQ(point.toString(), "geo::Point");
    EXPECT_EQ(point.signature(), "$1::geo::Point");
    EXPECT_EQ(point, Type::classType("$1::geo::Point", "another name"));
    EXPECT_NE(point, Type::classType("$2::geo::Point", "geo::Point"));
    EXPECT_FALSE(point.isUnresolved());

    const auto parsed = Type::parse("($1::geo::Point,int)->stage::Actor");
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->parameters()[0], point);
    EXPECT_EQ(parsed->parameters()[0].toString(), "geo::Point");
    EXPECT_EQ(parsed->returnType(), Type::classType("stage::Actor", "stage::Actor"));

    // As written in the source, before the compiler resolves it.
    const auto written = Type::named("geo::Point");
    EXPECT_TRUE(written.isUnresolved());
    EXPECT_TRUE(Type::function({written}, Type()).isUnresolved());
    EXPECT_NE(written, Type::classType("geo::Point", "geo::Point"));
}

// T31: the enums are nominal types, like the classes; their signature is `#id`.
TEST(TypesTests, enums)
{
    const auto color = Type::enumType("$1::geo::Color", "geo::Color");
    EXPECT_TRUE(color.isEnum());
    EXPECT_FALSE(color.isClass());
    EXPECT_EQ(color.toString(), "geo::Color");
    EXPECT_EQ(color.signature(), "#$1::geo::Color");
    EXPECT_EQ(color, Type::enumType("$1::geo::Color", "other"));
    EXPECT_NE(color, Type::enumType("$2::geo::Color", "geo::Color"));
    EXPECT_NE(color, Type::classType("$1::geo::Color", "geo::Color"));
    const auto function = Type::function({color}, Type::list(color));
    const auto parsed = Type::parse(function.signature());
    ASSERT_TRUE(parsed);
    EXPECT_EQ(*parsed, function);
    EXPECT_TRUE(parsed->parameters()[0].isEnum());
    EXPECT_EQ(parsed->parameters()[0].className(), "geo::Color");
}

// T32: the unions are normalized: flattened, without duplicates, in a canonical order (`none` last).
TEST(TypesTests, unions)
{
    const Type i(VariableType::Int);
    const Type s(VariableType::String);
    const Type n(VariableType::None);
    const auto f = Type::function({i}, n);
    EXPECT_EQ(Type::unionOf({i, i}), i);
    const auto u = Type::unionOf({n, s, i});
    EXPECT_TRUE(u.isUnion());
    EXPECT_EQ(u, Type::unionOf({i, Type::unionOf({s, n}), i}));
    EXPECT_EQ(u.toString(), "int | string | none");
    EXPECT_EQ(Type::unionOf({s, n}).toString(), "string?");
    EXPECT_EQ(Type::unionOf({f, s}).toString(), "((int) -> none) | string");

    for (const auto& type :
         {u, Type::unionOf({f, s, n}), Type::function({u}, Type::unionOf({s, n})), Type::list(Type::unionOf({i, s}))}) {
        const auto parsed = Type::parse(type.signature());
        ASSERT_TRUE(parsed) << type.signature();
        EXPECT_EQ(*parsed, type) << type.signature();
    }

    EXPECT_TRUE(isAssignable(u, i));
    EXPECT_TRUE(isAssignable(u, Type::unionOf({s, n})));
    EXPECT_FALSE(isAssignable(Type::unionOf({s, n}), u));
    EXPECT_FALSE(isAssignable(Type::list(u), Type::list(i)));
    EXPECT_FALSE(indistinguishableMembers(u));
    // T32b: told apart by the tags of the values.
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({i, Type::enumType("Color", "Color")})));
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({Type::list(i), Type::list(s)})));
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({f, Type::function({}, n)})));
    const auto t = Type::typeParameter("T@1", "T");
    EXPECT_TRUE(indistinguishableMembers(Type::unionOf({Type::list(t), Type::list(s)})));
    EXPECT_TRUE(indistinguishableMembers(Type::unionOf({Type::function({t}, n), f})));
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({Type::list(t), Type::map(s, s)})));

    // T32b: the tags that a value takes in a union.
    const auto lists = Type::unionOf({Type::list(i), Type::list(s), n});
    EXPECT_EQ(entryTags(Type::list(i), lists), std::vector<Type>{Type::list(i)});
    EXPECT_EQ(entryTags(Type::unionOf({Type::list(i), n}), lists), std::vector<Type>{Type::list(i)});
    EXPECT_TRUE(entryTags(Type::list(i), Type::unionOf({Type::list(i), n})).empty());
    EXPECT_TRUE(entryTags(lists, lists).empty());
    EXPECT_TRUE(entryTags(i, lists).empty());
    const auto color = Type::enumType("Color", "Color");
    EXPECT_TRUE(foldsAs(color, color));
    EXPECT_FALSE(foldsAs(color, Type::unionOf({i, color})));
    EXPECT_TRUE(foldsAs(i, Type::unionOf({i, color})));
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({Type::classType("A", "A"), Type::classType("B", "B")})));
}

// T33: the type parameters, nominal (by their unique name), and the types of the generic functions.
TEST(TypesTests, genericFunctions)
{
    const Type i(VariableType::Int);
    const Type s(VariableType::String);
    const auto t = Type::typeParameter("T@1", "T");
    const auto u = Type::typeParameter("U@2", "U", TypeConstraint::Ordered);
    EXPECT_TRUE(t.isTypeParameter());
    EXPECT_EQ(t.toString(), "T");
    EXPECT_EQ(t.signature(), "'T");
    EXPECT_EQ(u.constraints(), TypeConstraints(TypeConstraint::Ordered));
    EXPECT_NE(t, Type::typeParameter("T@3", "T"));
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({t, i})));

    const auto generic = Type::genericFunction({t, u}, {t, Type::list(u)}, Type::unionOf({t, Type()}));
    EXPECT_TRUE(generic.isGeneric());
    EXPECT_TRUE(generic.containsTypeParameter());
    EXPECT_EQ(generic.toString(), "<T, U : ordered>(T, list<U>) -> T?");
    EXPECT_EQ(generic.signature(), "<'T,'U:ordered>('T,list<'U>)->'T|none");
    const auto parsed = Type::parse(generic.signature());
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->signature(), generic.signature());
    EXPECT_EQ(parsed->parameters()[1].element().constraints(), TypeConstraints(TypeConstraint::Ordered));
    // T34d: several constraints.
    TypeConstraints both(TypeConstraint::Add);
    both.insert(TypeConstraint::Divide);
    const auto average = Type::genericFunction({Type::typeParameter("T", "T", both)},
                                               {Type::list(Type::typeParameter("T", "T", both))},
                                               Type::typeParameter("T", "T", both));
    EXPECT_EQ(average.toString(), "<T : add + divide>(list<T>) -> T");
    EXPECT_EQ(average.signature(), "<'T:add+divide>(list<'T>)->'T");
    const auto reparsed = Type::parse(average.signature());
    ASSERT_TRUE(reparsed);
    EXPECT_EQ(reparsed->typeParameters().front().constraints(), both);
    EXPECT_TRUE(satisfies(Type(VariableType::Int), both));
    EXPECT_FALSE(satisfies(s, both));
    EXPECT_TRUE(satisfies(s, TypeConstraint::Add));
    EXPECT_TRUE(implies(TypeConstraints(TypeConstraint::Numeric), TypeConstraint::Negate));
    EXPECT_FALSE(implies(both, TypeConstraint::Multiply));
    EXPECT_EQ(Type::parse("'T"), Type::typeParameter("T", "T"));

    for (const auto* invalid : {"<>()->int", "<T>(T)->T", "<'T>int", "<'T:sorted>('T)->'T", "<'T>('T)"}) {
        EXPECT_FALSE(Type::parse(invalid)) << invalid;
    }

    // Instantiated: the parameters replaced once (a replacement is not replaced again).
    const auto instantiated = generic.substituted({{"T@1", i}, {"U@2", s}});
    EXPECT_FALSE(instantiated.isGeneric());
    EXPECT_FALSE(instantiated.containsTypeParameter());
    EXPECT_EQ(instantiated, Type::function({i, Type::list(s)}, Type::unionOf({i, Type()})));
    EXPECT_EQ(Type::function({t}, u).substituted({{"T@1", u}, {"U@2", t}}), Type::function({u}, t));
    EXPECT_EQ(generic.substituted({{"T@1", i}}).toString(), "<U : ordered>(int, list<U>) -> int?");
    EXPECT_EQ(Type::unionOf({t, i}).substituted({{"T@1", i}}), i);
}

// T33: what the constraints allow.
TEST(TypesTests, constraints)
{
    const Type i(VariableType::Int);
    const Type r(VariableType::Real);
    const Type s(VariableType::String);
    const Type b(VariableType::Bool);
    const auto color = Type::enumType("Color", "Color");
    const auto point = Type::classType("Point", "Point");
    const auto f = Type::function({i}, Type());
    using C = TypeConstraint;
    // T35: a list by its elements (a list of functions is not: `==` compares the elements).
    EXPECT_FALSE(satisfies(Type::list(f), C::Equatable));
    EXPECT_TRUE(satisfies(Type::map(s, Type::set(i)), C::Equatable));
    EXPECT_FALSE(satisfies(Type::heap(i), C::Equatable));
    EXPECT_FALSE(satisfies(Type::list(i), C::Ordered));

    for (const auto& type : {i, r, s, b, color, point, Type(), Type::list(i), Type::unionOf({i, s})}) {
        EXPECT_TRUE(satisfies(type, C::None)) << type.toString();
        EXPECT_TRUE(satisfies(type, C::Equatable)) << type.toString();
    }

    EXPECT_TRUE(satisfies(f, C::None));
    EXPECT_FALSE(satisfies(f, C::Equatable));
    EXPECT_FALSE(satisfies(Type::unionOf({f, i}), C::Equatable));

    for (const auto& type : {i, r, s, color}) {
        EXPECT_TRUE(satisfies(type, C::Ordered)) << type.toString();
    }

    for (const auto& type : {b, point, Type(), Type::unionOf({i, r})}) {
        EXPECT_FALSE(satisfies(type, C::Ordered)) << type.toString();
    }

    for (const auto& type : {i, s, b, color}) {
        EXPECT_TRUE(satisfies(type, C::Key)) << type.toString();
    }

    for (const auto& type : {r, point, Type::unionOf({i, s})}) {
        EXPECT_FALSE(satisfies(type, C::Key)) << type.toString();
    }

    // A type parameter: its own constraint (`ordered` and `key` are `equatable`).
    EXPECT_FALSE(satisfies(Type::typeParameter("T", "T"), C::Equatable));
    EXPECT_TRUE(satisfies(Type::typeParameter("T", "T", C::Ordered), C::Equatable));
    EXPECT_TRUE(satisfies(Type::typeParameter("T", "T", C::Key), C::Key));
    EXPECT_FALSE(satisfies(Type::typeParameter("T", "T", C::Key), C::Ordered));
    EXPECT_EQ(typeConstraintNamed("ordered"), C::Ordered);
    EXPECT_FALSE(typeConstraintNamed("sortable"));
    EXPECT_EQ(typeConstraintName(C::Key), "key");
}

// T64: an enum with data and its variants.
TEST(TypesTests, enumsWithData)
{
    auto layout = std::make_shared<SumLayout>();
    const auto shape = Type::sumType("$1::Shape", "Shape", {}, layout);
    const auto circle = shape.variantType("Circle");
    const auto rect = shape.variantType("Rect");
    layout->variants = {{"Circle", false, {""}, {Type(VariableType::Real)}},
                        {"Rect", true, {"width", "height"}, {Type(VariableType::Int), Type(VariableType::Int)}}};
    layout->complete = true;

    EXPECT_EQ(shape.toString(), "Shape");
    EXPECT_EQ(circle.toString(), "Shape::Circle");
    EXPECT_EQ(circle.sumOfVariant(), shape);
    EXPECT_NE(circle, shape);
    EXPECT_NE(circle, rect);
    EXPECT_TRUE(isAssignable(shape, circle));
    EXPECT_FALSE(isAssignable(circle, shape));
    EXPECT_FALSE(isAssignable(circle, rect));
    EXPECT_TRUE(isAssignable(shape, Type::unionOf({circle, rect})));
    EXPECT_EQ(Type::unionOf({shape, circle}), shape);

    EXPECT_EQ(shape.signature(), "+$1::Shape");
    EXPECT_EQ(circle.signature(), "+$1::Shape.Circle");
    EXPECT_EQ(Type::parse("+$1::Shape.Circle"), circle);
    EXPECT_EQ(Type::parse("+$1::Shape|none"), Type::unionOf({shape, Type(VariableType::None)}));
    EXPECT_FALSE(Type::parse("+$1::Shape."));

    // Field by field: the reals are not keys; no order.
    EXPECT_TRUE(satisfies(shape, TypeConstraint::Equatable));
    EXPECT_TRUE(satisfies(shape, TypeConstraint::Printable));
    EXPECT_FALSE(satisfies(shape, TypeConstraint::Key));
    EXPECT_TRUE(satisfies(rect, TypeConstraint::Key));
    EXPECT_FALSE(satisfies(shape, TypeConstraint::Ordered));

    // A recursive enum.
    auto treeLayout = std::make_shared<SumLayout>();
    const auto tree = Type::sumType("Tree", "Tree", {}, treeLayout);
    treeLayout->variants = {{"Leaf", false, {}, {}}, {"Node", false, {"", ""}, {tree, Type(VariableType::Int)}}};
    treeLayout->complete = true;
    EXPECT_TRUE(satisfies(tree, TypeConstraint::Key));

    // Told apart at run time by their enum and variant.
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({circle, rect})));
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({shape, tree})));
}

// T35: the generic classes: their type arguments (invariant), their signature, the view of a subclass as its generic
// base class (through the generics that the compiler owns).
TEST(TypesTests, genericClasses)
{
    const Type i(VariableType::Int);
    const Type s(VariableType::String);
    const auto t = Type::typeParameter("T@1", "T");
    const auto u = Type::typeParameter("U@2", "U");
    // `class Box<T>`, `class Named<U> : Box<U>`, `class IntNamed : Named<int>`.
    auto boxGenerics = std::make_shared<ClassGenerics>(ClassGenerics{{t}, {}});
    const auto box = Type::classType("Box", "Box", nullptr, nullptr, boxGenerics).withTypeArguments({t});
    auto namedAncestors = std::make_shared<std::vector<RawString>>(std::vector<RawString>{"Box"});
    auto namedGenerics = std::make_shared<ClassGenerics>(ClassGenerics{{u}, {box.withTypeArguments({u})}});
    const auto named = Type::classType("Named", "Named", namedAncestors, nullptr, namedGenerics).withTypeArguments({u});
    auto intAncestors = std::make_shared<std::vector<RawString>>(std::vector<RawString>{"Named", "Box"});
    auto intGenerics =
        std::make_shared<ClassGenerics>(ClassGenerics{{}, {named.withTypeArguments({i}), box.withTypeArguments({i})}});
    const auto intNamed = Type::classType("IntNamed", "IntNamed", intAncestors, nullptr, intGenerics);

    const auto boxInt = box.withTypeArguments({i});
    EXPECT_EQ(boxInt.toString(), "Box<int>");
    EXPECT_EQ(boxInt.signature(), "Box<int>");
    EXPECT_EQ(box.withTypeArguments({Type::map(s, i)}).signature(), "Box<map<string,int>>");
    EXPECT_TRUE(box.containsTypeParameter());
    EXPECT_FALSE(boxInt.containsTypeParameter());
    EXPECT_EQ(box.substituted({{"T@1", i}}), boxInt);
    EXPECT_EQ(boxInt.typeBindings().at("T@1"), i);
    EXPECT_NE(boxInt, box.withTypeArguments({s}));
    EXPECT_EQ(Type::parse("Box<int,list<'T>>")->typeArguments().size(), 2u);
    EXPECT_EQ(Type::parse("Box<int>")->signature(), "Box<int>");
    EXPECT_FALSE(Type::parse("Box<int"));
    EXPECT_TRUE(Type::named("Box", {Type::named("Point")}).isUnresolved());

    // Invariant; a subclass with its type arguments.
    EXPECT_FALSE(isAssignable(box.withTypeArguments({Type::unionOf({i, Type()})}), boxInt));
    EXPECT_EQ(intNamed.asClass("Box"), boxInt);
    EXPECT_EQ(named.withTypeArguments({s}).asClass("Box"), box.withTypeArguments({s}));
    EXPECT_TRUE(isAssignable(boxInt, intNamed));
    EXPECT_FALSE(isAssignable(box.withTypeArguments({s}), intNamed));
    EXPECT_TRUE(isAssignable(named.withTypeArguments({i}), intNamed));
    // T35b: two types of one class in a union are told apart (by the type tags of the instances), not with a type
    // parameter; a subclass with the same arguments is its base.
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({boxInt, box.withTypeArguments({s})})));
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({boxInt, named.withTypeArguments({s})})));
    EXPECT_TRUE(indistinguishableMembers(Type::unionOf({boxInt, box})));
    EXPECT_EQ(Type::unionOf({boxInt, intNamed}), boxInt);
    EXPECT_EQ(Type::unionOf({intNamed, box.withTypeArguments({s}), boxInt}),
              Type::unionOf({boxInt, box.withTypeArguments({s})}));
    // The tags: an instance goes into a union with other types of its class.
    const auto either = Type::unionOf({boxInt, box.withTypeArguments({s})});
    EXPECT_EQ(entryTags(named.withTypeArguments({i}), either), std::vector<Type>{named.withTypeArguments({i})});
    EXPECT_TRUE(entryTags(intNamed, either).empty());
    EXPECT_TRUE(entryTags(boxInt, Type::unionOf({boxInt, s})).empty());
    EXPECT_TRUE(entryTags(either, Type::unionOf({boxInt, box.withTypeArguments({s}), Type()})).empty());
    // Tests of a subclass: `Named<int>` from a `Box<int>` (its type arguments are the ones of the base class).
    EXPECT_FALSE(undeterminedTest(boxInt, named.withTypeArguments({i})));
    EXPECT_FALSE(undeterminedTest(either, intNamed));

    // The type parameters of a type matched with a type.
    std::map<RawString, Type> bindings;
    EXPECT_TRUE(bindTypeParameters(box.withTypeArguments({Type::map(t, Type::unionOf({u, Type()}))}),
                                   box.withTypeArguments({Type::map(i, Type::unionOf({s, Type()}))}),
                                   bindings));
    EXPECT_EQ(bindings.at("T@1"), i);
    EXPECT_EQ(bindings.at("U@2"), s);
    EXPECT_FALSE(bindTypeParameters(box.withTypeArguments({t}), box.withTypeArguments({s}), bindings));
    EXPECT_FALSE(bindTypeParameters(box.withTypeArguments({t}), named.withTypeArguments({i}), bindings));
    EXPECT_TRUE(bindTypeParameters(Type::function({t}, u), Type::function({i}, s), bindings));
}

// T35b: `class Weird<T, U> : Box<T>`: a `Box<int>` does not tell `U`.
TEST(TypesTests, undeterminedTests)
{
    const Type i(VariableType::Int);
    const Type s(VariableType::String);
    const auto t = Type::typeParameter("T@1", "T");
    const auto wt = Type::typeParameter("T@2", "T");
    const auto wu = Type::typeParameter("U@3", "U");
    auto boxGenerics = std::make_shared<ClassGenerics>(ClassGenerics{{t}, {}});
    const auto box = Type::classType("Box", "Box", nullptr, nullptr, boxGenerics);
    auto weirdAncestors = std::make_shared<std::vector<RawString>>(std::vector<RawString>{"Box"});
    auto weirdGenerics = std::make_shared<ClassGenerics>(ClassGenerics{{wt, wu}, {box.withTypeArguments({wt})}});
    const auto weird = Type::classType("Weird", "Weird", weirdAncestors, nullptr, weirdGenerics);

    const auto tested = weird.withTypeArguments({i, s});
    const auto found = undeterminedTest(box.withTypeArguments({i}), tested);
    ASSERT_TRUE(found);
    EXPECT_EQ(found->first, tested);
    EXPECT_EQ(found->second, box.withTypeArguments({i}));
    // Never a `Weird<int, string>` from a `Box<string>`; told apart in a union of its own types.
    EXPECT_FALSE(undeterminedTest(box.withTypeArguments({s}), tested));
    EXPECT_FALSE(undeterminedTest(Type::unionOf({tested, weird.withTypeArguments({i, i})}), tested));
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({tested, weird.withTypeArguments({i, i})})));
}

// T35: a generic enum with data: its type arguments (also of its variants), the fields with them.
TEST(TypesTests, genericEnums)
{
    const Type i(VariableType::Int);
    const Type s(VariableType::String);
    const auto t = Type::typeParameter("T@1", "T");
    auto layout = std::make_shared<SumLayout>();
    layout->variants = {{"None", false, {}, {}}, {"Some", false, {""}, {t}}};
    layout->typeParameters = {t};
    layout->complete = true;
    const auto option = Type::sumType("Option", "Option", {}, layout).withTypeArguments({t});
    const auto ints = option.withTypeArguments({i});
    const auto some = ints.variantType("Some");

    EXPECT_EQ(ints.toString(), "Option<int>");
    EXPECT_EQ(some.toString(), "Option<int>::Some");
    EXPECT_EQ(some.signature(), "+Option.Some<int>");
    EXPECT_EQ(Type::parse("+Option.Some<int>")->signature(), "+Option.Some<int>");
    EXPECT_EQ(some.sumOfVariant(), ints);
    EXPECT_EQ(option.substituted({{"T@1", s}}), option.withTypeArguments({s}));
    EXPECT_EQ(ints.typeBindings().at("T@1"), i);
    EXPECT_TRUE(isAssignable(ints, some));
    EXPECT_FALSE(isAssignable(option.withTypeArguments({s}), some));
    EXPECT_EQ(Type::unionOf({ints, some}), ints);
    // T35b: told apart by the type tags of the values, not with a type parameter.
    EXPECT_FALSE(indistinguishableMembers(Type::unionOf({ints, option.withTypeArguments({s})})));
    EXPECT_TRUE(indistinguishableMembers(Type::unionOf({ints, option})));
    EXPECT_EQ(entryTags(some, Type::unionOf({ints, option.withTypeArguments({s})})), std::vector<Type>{some});
    // The fields with the type arguments: `Option<int>` is equatable, `Option<(int) -> int>` is not.
    EXPECT_TRUE(satisfies(ints, TypeConstraint::Equatable));
    EXPECT_FALSE(satisfies(option.withTypeArguments({Type::function({i}, i)}), TypeConstraint::Equatable));
    // A run-time test of a variant does not need its type arguments.
    EXPECT_FALSE(testsTypeParameter(option));
    EXPECT_TRUE(testsTypeParameter(Type::list(t)));
}
