#pragma once

#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/string.h>

#include <magic_enum/magic_enum.hpp>

#include <cassert>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// Kind of a type. Function types carry their parameters and return type in Type.
enum class VariableType {
    None,
    Bool,
    Int,
    Real,
    String,
    Function,
    // A class (T34a): a nominal type, identified by its name. Type carries the name.
    Class,
    // T35a: the built-in containers `list<T>` and `map<K, V>` (Type carries the element types).
    List,
    Map,
    // T31: an enum, a nominal type identified by its name (like a class); its values are ints in the VM.
    Enum,
    // T32: `A | B`, a value of one of the member types (Type carries them, normalized).
    Union,
    // T42: `error`, the values of `error(message, code)` and the runtime errors caught by `catch`.
    Error,
    // T33: a type parameter of a generic function (`T` in `fun first<T>(a : T) : T`), in its signature and body. Type
    // carries its unique name, its name and its constraint. The values are erased: the VM sees the values of the types
    // given to the parameter.
    TypeParameter,
    // T62: `(int, string)`, an immutable value of two or more elements (Type carries their types).
    Tuple,
    // T64: an enum with data (`enum Shape { Empty, Circle(real), Rect { width: real, height: real } }`), a nominal type
    // like a class: the enum (`Shape`) or one of its variants (`Shape::Circle`, assignable to `Shape`). Its values are
    // immutable objects in the VM (the fields of the variant, compared field by field). Type carries the unique name,
    // the variant and the layout of the variants (SumLayout).
    Sum,
    // T35: the containers `set<T>` (`T : key`, in the order of insertion), `deque<T>` (a list with both ends) and
    // `heap<T>` (`T : ordered`, the smallest first). Type carries the type of the elements, like a list.
    Set,
    Deque,
    Heap,
    // T43: `generator<T>`, the values of a generator function or of `map`/`filter`/`take` over another generator (Type
    // carries the type of the values, element()). Covariant, like tuples: its values are only read.
    Generator,
    // T65: `bytes`, an immutable sequence of bytes (binary data), compared and hashed by content like a string.
    Bytes
};

// T33: the constraint of a type parameter (`fun max<T : ordered>`): what the body can do with its values, what the
// types given to it must allow.
enum class TypeConstraint {
    // Passed, returned, stored in lists and maps.
    None,
    // Also `==` and `!=`: every type but the function types (and the unions with one).
    Equatable,
    // Also `<`, `<=`, `>`, `>=`: `int`, `real`, `string` and the enums.
    Ordered,
    // Also the keys of a map: `int`, `string`, `bool` and the enums.
    Key,
    // T33a: also printed (`io::println`, `strings::toString`) and interpolated (`$"{x}"`): `none`, `bool`, `int`,
    // `real`, `string` and their unions. Not the enums: their values are erased to an `int` (see T32b in the plan).
    Printable,
    // T33b: also the arithmetic operators (`+ - * / %`, the unary `-`): `int` and `real`, not their unions (that would
    // mix an int and a real). Implies `ordered` and `printable`, and the constraints of the operators.
    Numeric,
    // T34d: one operator each (`a + b`, `a - b`, `a * b`, `a / b`, `a % b`, `-a`) between two values of the type, giving
    // a value of the type: `int` and `real` (`add`: also `string`), and the classes that implement it with a method that
    // takes their own type (`#[implements(add)]`, `fun add(other : Vector) : Vector`).
    Add,
    Subtract,
    Multiply,
    Divide,
    Remainder,
    Negate
};

// T34d: the constraints of a type parameter (`'T : add + divide`): a set, empty for none. A single constraint converts
// to it.
class TypeConstraints
{
public:
    TypeConstraints() = default;
    // NOLINTNEXTLINE(google-explicit-constructor)
    TypeConstraints(TypeConstraint constraint)
    {
        insert(constraint);
    }

    [[nodiscard]] bool empty() const
    {
        return m_bits == 0;
    }
    [[nodiscard]] bool contains(TypeConstraint constraint) const
    {
        return constraint != TypeConstraint::None && (m_bits & bit(constraint)) != 0;
    }
    void insert(TypeConstraint constraint)
    {
        if (constraint != TypeConstraint::None) {
            m_bits |= bit(constraint);
        }
    }
    // In the order of TypeConstraint.
    [[nodiscard]] std::vector<TypeConstraint> list() const;

    bool operator==(const TypeConstraints& other) const = default;

private:
    static std::uint32_t bit(TypeConstraint constraint)
    {
        return 1u << static_cast<unsigned>(constraint);
    }
    std::uint32_t m_bits = 0;
};

// T34c: the constraints that a class declares with `#[derive(...)]` and `#[implements(...)]` (or inherits from its base
// classes): its instances are then printed with `toString`, compared with `equals` and `compare`, keys of maps with
// `hash`. Every class is `equatable` (without `equals`, `==` is the identity). Shared by the copies of the type of the
// class: the compiler fills them when it completes the classes.
struct ClassConstraints
{
    // `==` calls `equals`.
    bool equatable = false;
    bool ordered = false;
    bool key = false;
    bool printable = false;
    // T34d: the operators whose method takes an instance of the class and returns one (what a type parameter with the
    // constraint of the operator does): set by the compiler when it checks the contracts.
    bool add = false;
    bool subtract = false;
    bool multiply = false;
    bool divide = false;
    bool remainder = false;
    bool negate = false;
    // T34d: the operators that the class implements (`#[implements(add, negate)]`), whatever their operands.
    TypeConstraints operators;
};

// T34d: sets the flag of ClassConstraints of an operator constraint.
void setOperator(ClassConstraints& constraints, TypeConstraint constraint, bool value = true);
// T34d: the flag of ClassConstraints of an operator constraint.
[[nodiscard]] bool hasOperator(const ClassConstraints& constraints, TypeConstraint constraint);

// The name of a constraint as written in the source ("equatable"); empty for None.
[[nodiscard]] RawString typeConstraintName(TypeConstraint constraint);
// The constraint written with this name, if any.
[[nodiscard]] std::optional<TypeConstraint> typeConstraintNamed(std::string_view name);
// T34d: the names of the constraints of a set joined by the separator (`add + divide`); empty for none.
[[nodiscard]] RawString typeConstraintsName(const TypeConstraints& constraints, std::string_view separator = " + ");
// T34d: the constraints of the arithmetic operators (`add`, ..., `negate`), and the one of an operator (None for the
// other operators).
[[nodiscard]] bool isOperatorConstraint(TypeConstraint constraint);
[[nodiscard]] TypeConstraint operatorConstraint(OpBinaryOperatorType op);
// T33b: whether a type parameter with the constraint `have` can do what `want` allows (`numeric` is `ordered`, every
// constraint is `equatable`).
[[nodiscard]] bool implies(TypeConstraint have, TypeConstraint want);
// T34d: whether one of them does.
[[nodiscard]] bool implies(const TypeConstraints& have, TypeConstraint want);

// Name of a kind as written in the source ("int", "real", ...).
inline RawString variableTypeToRawString(VariableType type)
{
    switch (type) {
        case VariableType::None:
            return "none";
        case VariableType::Bool:
            return "bool";
        case VariableType::Int:
            return "int";
        case VariableType::Real:
            return "real";
        case VariableType::String:
            return "string";
        case VariableType::Function:
            return "function";
        case VariableType::Class:
            return "class";
        case VariableType::List:
            return "list";
        case VariableType::Map:
            return "map";
        case VariableType::Enum:
            return "enum";
        case VariableType::Union:
            return "union";
        case VariableType::Error:
            return "error";
        case VariableType::TypeParameter:
            return "type parameter";
        case VariableType::Tuple:
            return "tuple";
        case VariableType::Sum:
            return "enum";
        case VariableType::Set:
            return "set";
        case VariableType::Deque:
            return "deque";
        case VariableType::Heap:
            return "heap";
        case VariableType::Generator:
            return "generator";
        case VariableType::Bytes:
            return "bytes";
    }

    assert(false);
    return "";
}

class Type;

// T64: the variants of an enum with data and the names and types of their fields, filled by the compiler once it has
// resolved the types of the fields (the types that name the enum are made before). Shared by the types of the enum and
// of its variants through a weak pointer (a field can be of the enum itself): owned by the compiler.
struct SumLayout
{
    struct Variant
    {
        RawString name;
        // Written by name (`Rect { width: real }`): the names of the fields; by position (`Circle(real)`): empty names.
        bool named = false;
        std::vector<RawString> fieldNames;
        std::vector<Type> fieldTypes;
    };
    std::vector<Variant> variants;
    // The types of the fields are resolved (before, the constraints are assumed to hold).
    bool complete = false;
    // T35: the type parameters of a generic enum (`enum Option<T>`), which the types of the fields use.
    std::vector<Type> typeParameters;

    // The index of the variant with this name, or empty.
    [[nodiscard]] std::optional<std::size_t> variantIndex(const RawString& name) const;
};

// T35: what the compiler knows of the generic classes, for their types: the type parameters of a class (`T` of
// `class Box<T>`) and its base classes as types, the nearest first (in the order of Type::ancestors()), with their type
// arguments written with the type parameters of the class (`Box<T>` for `class Named<T> : Box<T>`, `Box<int>` for
// `class IntBox : Box<int>`). Shared by the types of the class through a weak pointer (an ancestor can name the class
// itself, `class Item : Comparable<Item>`): owned by the compiler.
struct ClassGenerics
{
    std::vector<Type> typeParameters;
    std::vector<Type> ancestors;
};

// Immutable structured type: a kind plus, for functions, the parameter types and the return type, for classes the
// name. Copies are cheap (the data is shared). Equality is structural for functions, by name for classes.
class Type
{
public:
    // The `none` type.
    Type() = default;
    // A non-function type of the given kind.
    explicit Type(VariableType kind);

    [[nodiscard]] static Type function(std::vector<Type> parameters, Type returnType);
    // T33: the type of a generic function: its type parameters (typeParameter() types), used by its parameters and
    // return type. Every use instantiates it (substituted()).
    [[nodiscard]] static Type genericFunction(std::vector<Type> typeParameters,
                                              std::vector<Type> parameters,
                                              Type returnType);
    // T33: a type parameter. id: unique in the compilation (two functions can both have a `T`); name: as written.
    [[nodiscard]] static Type typeParameter(const RawString& id,
                                            const RawString& name,
                                            TypeConstraints constraints = {});
    // A class (T34a). id: the unique name of the class (with the prefix of its module, `$1::geo::Point`, or the
    // qualified name of a class of the host, `stage::Actor`); name: the name shown in the messages (`geo::Point`).
    // T34: ancestors: the unique names of its base classes, the nearest first (a subclass is assignable to them). They
    // are shared by the copies of the type: the compiler fills them once it knows the bases of the classes, after the
    // types that name the class are made (nullptr: none).
    // T34c: constraints: what the class declares (nullptr: nothing).
    // T35: generics: its type parameters and its base classes as types (empty: not known, then a subclass is not its
    // generic base class with arguments).
    [[nodiscard]] static Type classType(const RawString& id,
                                        const RawString& name,
                                        std::shared_ptr<const std::vector<RawString>> ancestors = nullptr,
                                        std::shared_ptr<const ClassConstraints> constraints = nullptr,
                                        std::weak_ptr<const ClassGenerics> generics = {});
    // The name of a class for the messages, from its unique name: without the prefixes of the modules (`$1::`) and
    // the mark of a compiled library (T28: `%geo::$1::Point` is `geo::Point`).
    [[nodiscard]] static RawString shownClassName(const RawString& id);
    // A class as written in the source (`geo::Point`), before the compiler resolves it into classType(); T35: with the
    // type arguments written after it (`Box<int>`); T35b: and the variant of a generic enum written after them
    // (`Option<int>::Some`: name `Option`, variant `Some`).
    [[nodiscard]] static Type named(const RawString& name,
                                    std::vector<Type> typeArguments = {},
                                    const RawString& variant = {});
    // T35b: the variant written after the type arguments of a type as written (named()); empty otherwise.
    [[nodiscard]] const RawString& writtenVariant() const;
    // T35a: `list<element>` and `map<key, value>`.
    [[nodiscard]] static Type list(Type element);
    [[nodiscard]] static Type map(Type key, Type value);
    // T35: `set<element>`, `deque<element>`, `heap<element>`; a container of one of these kinds (or a list).
    [[nodiscard]] static Type set(Type element);
    [[nodiscard]] static Type deque(Type element);
    [[nodiscard]] static Type heap(Type element);
    // T43: `generator<element>`.
    [[nodiscard]] static Type generator(Type element);
    [[nodiscard]] static Type sequence(VariableType kind, Type element);
    // T62: `(int, string)`, at least two elements.
    [[nodiscard]] static Type tuple(std::vector<Type> elements);
    // T32: the union of types, normalized: the unions among them are flattened, the duplicates removed, the members
    // sorted (the order is irrelevant; `none` last); a single member is that type. `T?` is `T | none`.
    [[nodiscard]] static Type unionOf(std::vector<Type> members);
    // T31: an enum; id and name as for classType() (its signature is `#id`).
    [[nodiscard]] static Type enumType(const RawString& id, const RawString& name);
    // T64: an enum with data (variant empty) or one of its variants; id and name as for enumType(). Its signature is
    // `+id`, `+id.Variant`. The layout may be empty (a type read from a signature).
    [[nodiscard]] static Type sumType(const RawString& id,
                                      const RawString& name,
                                      const RawString& variant = {},
                                      std::weak_ptr<const SumLayout> layout = {});

    // Parses the compact form produced by signature(). Meant for the binary format: source code types are
    // built by the parser. Returns empty on syntax errors.
    [[nodiscard]] static std::optional<Type> parse(std::string_view signature);

    [[nodiscard]] VariableType kind() const
    {
        return m_kind;
    }

    [[nodiscard]] bool isFunction() const
    {
        return m_kind == VariableType::Function;
    }

    [[nodiscard]] bool isClass() const
    {
        return m_kind == VariableType::Class;
    }

    [[nodiscard]] bool isEnum() const
    {
        return m_kind == VariableType::Enum;
    }

    // T64: an enum with data, or one of its variants.
    [[nodiscard]] bool isSum() const
    {
        return m_kind == VariableType::Sum;
    }
    // T64: the variant of an enum with data (`Circle` of `Shape::Circle`); empty for the enum and the other kinds.
    [[nodiscard]] const RawString& variant() const;
    // T64: the enum of a variant (the type itself for the enum).
    [[nodiscard]] Type sumOfVariant() const;
    // T64: the type of a variant of this enum with data.
    [[nodiscard]] Type variantType(const RawString& variant) const;
    // T64: the layout of an enum with data, nullptr when unknown (a type read from a signature, a compilation that ended).
    [[nodiscard]] std::shared_ptr<const SumLayout> layout() const;

    [[nodiscard]] bool isUnion() const
    {
        return m_kind == VariableType::Union;
    }

    [[nodiscard]] bool isTypeParameter() const
    {
        return m_kind == VariableType::TypeParameter;
    }

    // T33: the constraints of a type parameter (none for the other types; T34d: a set).
    [[nodiscard]] TypeConstraints constraints() const;
    // T33: the type parameters of a generic function type; empty for the other types.
    [[nodiscard]] const std::vector<Type>& typeParameters() const;
    [[nodiscard]] bool isGeneric() const
    {
        return !typeParameters().empty();
    }
    // T33: whether a type parameter appears in the type (a generic function type counts its own ones).
    [[nodiscard]] bool containsTypeParameter() const;
    // T33: the type with the type parameters replaced (by their unique name, once: the replacements are not replaced
    // again); a generic function type loses the type parameters that are replaced.
    [[nodiscard]] Type substituted(const std::map<RawString, Type>& replacements) const;

    // T32: the members of a union; the type itself for the other types.
    [[nodiscard]] std::vector<Type> members() const;

    [[nodiscard]] bool isContainer() const
    {
        return m_kind == VariableType::List || m_kind == VariableType::Map || isSequence(m_kind);
    }
    // T35: a container with elements of one type, other than a list: a set, a deque, a heap.
    [[nodiscard]] static bool isSequence(VariableType kind)
    {
        return kind == VariableType::Set || kind == VariableType::Deque || kind == VariableType::Heap;
    }
    // T35: a container with elements of one type (element()): a list, a set, a deque, a heap.
    [[nodiscard]] bool hasElements() const
    {
        return m_kind == VariableType::List || isSequence(m_kind);
    }

    // T43: a generator (element() is the type of its values).
    [[nodiscard]] bool isGenerator() const
    {
        return m_kind == VariableType::Generator;
    }

    // T35a: the type of the elements of a list (T35: of a set, a deque, a heap; T43: of the values of a generator), the
    // type of the keys and of the values of a map.
    [[nodiscard]] const Type& element() const;
    [[nodiscard]] const Type& key() const;
    [[nodiscard]] const Type& value() const;
    // T62: the types of the elements of a tuple; empty for the other kinds.
    [[nodiscard]] const std::vector<Type>& elements() const;
    [[nodiscard]] bool isTuple() const
    {
        return m_kind == VariableType::Tuple;
    }

    // For a class, an enum or a type parameter (T33): its unique name, and its name for the messages (T64: of an enum
    // with data and of its variants, the name of the enum); empty for the other kinds.
    [[nodiscard]] const RawString& classId() const;
    [[nodiscard]] const RawString& className() const;
    // A class type as written in the source, not resolved yet (named()); also any type that contains one.
    [[nodiscard]] bool isUnresolved() const;
    // T34: the unique names of the base classes of a class, the nearest first; empty for the other kinds.
    [[nodiscard]] const std::vector<RawString>& ancestors() const;
    // T34c: of a class (nullptr when it declares nothing).
    [[nodiscard]] const ClassConstraints* classConstraints() const;
    // T35: the type arguments of a generic class (`int` of `Box<int>`; the class itself has its own type parameters as
    // arguments, `Box<T>`) or of a generic enum with data (`Option<int>`, also its variants); empty for the other types.
    [[nodiscard]] const std::vector<Type>& typeArguments() const;
    // T35: the same class, class as written or enum with data, with these type arguments.
    [[nodiscard]] Type withTypeArguments(std::vector<Type> arguments) const;
    // T35: what the compiler knows of the generics of a class (nullptr when unknown: a type read from a signature, a
    // compilation that ended).
    [[nodiscard]] std::shared_ptr<const ClassGenerics> generics() const;
    // T35: the type parameters of the class (or of the enum with data) given by the type arguments, by their unique
    // names (for substituted()).
    [[nodiscard]] std::map<RawString, Type> typeBindings() const;
    // T35: this class, or one of its base classes (`id`), with its type arguments as this type gives them (`Named<int>`
    // as `Box` is `Box<int>`); empty when it is not one of them (or the generics are unknown).
    [[nodiscard]] std::optional<Type> asClass(const RawString& id) const;
    // T34: whether this class is the class `id` or one of its subclasses.
    [[nodiscard]] bool isClassOrSubclassOf(const RawString& id) const;

    // Parameter types of a function type; empty for the other kinds.
    [[nodiscard]] const std::vector<Type>& parameters() const;
    // Return type of a function type. Must only be called on function types.
    [[nodiscard]] const Type& returnType() const;

    // Human readable form used in messages: "int", "(int, real) -> bool"; with the names of the aliases (T30) that
    // name the type or its parts ("Callback", "list<Point2>").
    [[nodiscard]] RawString toString() const;
    // The same without the aliases: the structure of the type ("(int) -> none" for a Callback), the text of typeof.
    [[nodiscard]] RawString structuralString() const;

    // T30: the same type, named by an alias (`typename Callback = (int) -> none;`): only for the messages, an alias is
    // the type it names (the comparisons and signature() ignore it).
    [[nodiscard]] Type withAlias(const RawString& name) const;
    // The name of the alias, empty when the type is not named by one.
    [[nodiscard]] const RawString& alias() const;
    // Compact form used by the serialization and the AST printer: "int", "(int,real)->bool".
    [[nodiscard]] RawString signature() const;

    [[nodiscard]] bool operator==(const Type& other) const;
    [[nodiscard]] bool operator!=(const Type& other) const
    {
        return !(*this == other);
    }

private:
    struct FunctionData;
    struct ClassData;

    VariableType m_kind = VariableType::None;
    std::shared_ptr<const FunctionData> m_function;
    std::shared_ptr<const ClassData> m_class;
    std::shared_ptr<const RawString> m_alias;

    [[nodiscard]] RawString text(bool aliases) const;
};

struct Type::FunctionData
{
    std::vector<Type> parameters;
    Type returnType;
    // T33: of a generic function.
    std::vector<Type> typeParameters;
};

struct Type::ClassData
{
    RawString id;
    RawString name;
    bool resolved = true;
    // T34: of a class, the nearest first (nullptr: none).
    std::shared_ptr<const std::vector<RawString>> ancestors;
    // T33: of a type parameter.
    TypeConstraints typeConstraints;
    // T64: of an enum with data: the variant (empty: the enum) and the layout.
    RawString variant;
    std::weak_ptr<const SumLayout> layout;
    // T34c: of a class.
    std::shared_ptr<const ClassConstraints> constraints;
    // T35: of a class.
    std::weak_ptr<const ClassGenerics> generics;
};

// T32: whether a value of type `from` can be stored where a value of type `to` is expected: the same type, or a type
// whose values are all values of the union `to` (`int` and `int | none` in `int | string | none`). Containers and
// functions are invariant. T34: a subclass where its base class is expected.
[[nodiscard]] bool isAssignable(const Type& to, const Type& from);

// T32: two members of a union that the VM cannot tell apart (an int and an enum, two enums, two lists, two maps, two
// function types), or empty. The values are tagged with their kind only (and instances with their class).
[[nodiscard]] std::optional<std::pair<Type, Type>> indistinguishableMembers(const Type& type);

// T32b: the type tags that a value of type `from` takes when it goes where a value of type `to` is expected: the members
// of `from` that are lists, maps or functions when `to` is a union with other members of their kind (the value then
// carries its type, TypeTest Tag). Empty when nothing is needed.
[[nodiscard]] std::vector<Type> entryTags(const Type& from, const Type& to);

// T35b: matches a type written with type parameters (`Box<'T>`, a base class of a generic class) with a type without
// them (`Box<int>`), adding the types given to the type parameters to `bindings` (a type parameter already there must be
// given the same type). False when the type is not of that form.
[[nodiscard]] bool bindTypeParameters(const Type& pattern, const Type& type, std::map<RawString, Type>& bindings);

// T35b: a member of `tested`, an instance of a generic class, that a value of type `operand` cannot be tested to be at
// run time because one of the members of `operand` is a base class of it that does not determine its type arguments
// (`Weird<int, bool>` from a `Box<int>`, with `class Weird<T, U> : Box<T>`): that member and the base class.
[[nodiscard]] std::optional<std::pair<Type, Type>> undeterminedTest(const Type& operand, const Type& tested);

// T32b: whether a constant of type `from` can be folded where a value of type `to` is expected: not the value of an enum
// where its enum is not the type (an `int | Color`, a `Color?`), because the folded value is an int without its tag.
[[nodiscard]] bool foldsAs(const Type& from, const Type& to);

// T35: whether testing at run time that a value is of this type (`is`, a pattern of `match`) needs the types given to
// type parameters, which are erased: a type parameter, a list, a map or a function type that mentions one (their tags
// are whole types), a union or a tuple with such a member. Not the type arguments of a class or of an enum with data:
// the VM tests the class of an instance, the enum and the variant of a value.
[[nodiscard]] bool testsTypeParameter(const Type& type);

// T33: whether the values of a type allow what a constraint asks (a type parameter: when its own constraint implies it;
// a union: when every member does).
[[nodiscard]] bool satisfies(const Type& type, TypeConstraint constraint);
// T34d: all of them.
[[nodiscard]] bool satisfies(const Type& type, const TypeConstraints& constraints);

// Type rules of the operators (decision D2: no implicit conversions; `string + x` concatenates the textual
// form of a none/bool/int/real/string value). Empty when the operation is not allowed.
[[nodiscard]] std::optional<VariableType> binaryResultType(OpBinaryOperatorType op,
                                                           VariableType left,
                                                           VariableType right);
[[nodiscard]] std::optional<VariableType> unaryResultType(OpUnaryOperatorType op, VariableType operand);

} // namespace common
} // namespace core
} // namespace ikizama
