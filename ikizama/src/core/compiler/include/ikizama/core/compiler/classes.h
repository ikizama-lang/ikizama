#pragma once

#include <ikizama/core/common/function.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/common/types.h>
#include <ikizama/core/compiler/stmt.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

class Environment;
class Token;
struct Symbol;

// T34d: the contracts of the arithmetic operators (`#[implements(add)]`): the constraint, the method of the operator
// (`a + b` is `a.add(b)`) and the method for an operand of another type on the left (`2.0 * v` is
// `v.multiplyRight(2.0)`; none for `negate`). These methods can have overloads, by the type of their operand.
struct OperatorContract
{
    const char* name;
    ::ikizama::core::common::TypeConstraint constraint;
    const char* rightMethod;
};

inline constexpr OperatorContract OPERATOR_CONTRACTS[] = {
    {"add", ::ikizama::core::common::TypeConstraint::Add, "addRight"},
    {"subtract", ::ikizama::core::common::TypeConstraint::Subtract, "subtractRight"},
    {"multiply", ::ikizama::core::common::TypeConstraint::Multiply, "multiplyRight"},
    {"divide", ::ikizama::core::common::TypeConstraint::Divide, "divideRight"},
    {"remainder", ::ikizama::core::common::TypeConstraint::Remainder, "remainderRight"},
    {"negate", ::ikizama::core::common::TypeConstraint::Negate, nullptr},
};

// T34d: the contract of a constraint name (`add`), or nullptr.
[[nodiscard]] inline const OperatorContract* operatorContract(std::string_view name)
{
    for (const auto& contract : OPERATOR_CONTRACTS) {
        if (name == contract.name) {
            return &contract;
        }
    }

    return nullptr;
}

// T34d: the contract whose method (right: its method for the operand on the left) has this name as written, or nullptr.
[[nodiscard]] inline const OperatorContract* operatorContractOfMethod(std::string_view name, bool* right = nullptr)
{
    for (const auto& contract : OPERATOR_CONTRACTS) {
        if (name == contract.name || (contract.rightMethod && name == contract.rightMethod)) {
            if (right) {
                *right = name != contract.name;
            }

            return &contract;
        }
    }

    return nullptr;
}

// T34d: the name of a method as written: the second and next overloads of an operator method have a hidden name
// (`add#2`).
[[nodiscard]] inline ::ikizama::core::common::RawString writtenMethodName(
    const ::ikizama::core::common::RawString& name)
{
    const auto hash = name.find('#');
    return hash == ::ikizama::core::common::RawString::npos ? name : name.substr(0, hash);
}

// T78c: the hidden first field of the instances of a class of the program that extends a class of the host: its part of
// the host (ClassDescriptor::hostClass()).
inline constexpr const char* HOST_FIELD = "$host";

// What the compiler knows of a class (T34a): a class of the program (declaration) or of the host (host).
struct ClassInfo
{
    struct Field
    {
        ::ikizama::core::common::RawString name;
        // Empty while not resolved, or for the Error type (a type that names no class).
        std::optional<::ikizama::core::common::Type> type;
        std::shared_ptr<Token> token;
        std::optional<::ikizama::core::common::Span> typeSpan;
        std::shared_ptr<Expr> initializer;
        // T34: the class that declares it (the fields of the base classes come first), who can use it.
        ::ikizama::core::common::RawString owner;
        ::ikizama::core::common::Function::Visibility visibility =
            ::ikizama::core::common::Function::Visibility::Private;
        // T61: `const`: assigned once, by its value or by the `init` of its class.
        bool isConst = false;
        // U18: a property of a component (type is the class of its object, `ui::Property<int>`: the members of the
        // instances see the value), a signal (`ui::Signal<(int, int)>`) or an object of its tree.
        ::ikizama::core::common::Function::ComponentField component =
            ::ikizama::core::common::Function::ComponentField::None;
        // U18: the names of the values of a signal of the program.
        std::vector<::ikizama::core::common::RawString> signalParameters;
        // U21: a property `#[input]` of a component of the program: what the component writes keeps its binding.
        bool isInput = false;

        // U18: the type of the value of a property of a component.
        [[nodiscard]] std::optional<::ikizama::core::common::Type> valueType() const
        {
            return component == ::ikizama::core::common::Function::ComponentField::Property && type &&
                           type->typeArguments().size() == 1
                       ? std::optional(type->typeArguments().front())
                       : type;
        }
    };

    // T34: what the class says of a method it declares (written, or read from a compiled library).
    struct MethodFlags
    {
        ::ikizama::core::common::Function::Visibility visibility =
            ::ikizama::core::common::Function::Visibility::Private;
        bool isAbstract = false;
        bool isOverride = false;
        // T34c: generated by `#[derive(...)]`: it overrides the method of a base class without `override`.
        bool isDerived = false;
    };

    // T34: a method of the table of the class (dynamic dispatch): the ones of the base class first, then the methods
    // the class adds; `init` is not there.
    struct VirtualMethod
    {
        ::ikizama::core::common::RawString name;
        // The function that the instances of the class run (written in the class or inherited); nullptr for an
        // abstract method.
        const FunDeclarationStmt* implementation = nullptr;
        // The class that implements it, the class that introduced it (its first declaration).
        ::ikizama::core::common::RawString implementedBy;
        ::ikizama::core::common::RawString owner;
        // The declaration in the class that implements it, or the abstract one (for the type and the messages).
        const FunDeclarationStmt* declaration = nullptr;
        ::ikizama::core::common::Function::Visibility visibility =
            ::ikizama::core::common::Function::Visibility::Private;
    };

    // Type::classId() and the type itself.
    ::ikizama::core::common::RawString id;
    ::ikizama::core::common::Type type;
    std::vector<Field> fields;
    // The methods of a class of the program, by name, as the compiler declares them: functions with `this` as first
    // parameter. `init` is always there (written or generated): it assigns the fields and returns the instance. T34:
    // the methods declared in the class (the inherited ones are in vtable), with their flags.
    std::map<::ikizama::core::common::RawString, const FunDeclarationStmt*> methods;
    std::map<::ikizama::core::common::RawString, MethodFlags> methodFlags;
    // T35: the type parameters of a generic class (empty for the others), and what its types know of its generics
    // (shared with them, weakly: the compiler owns it).
    std::vector<::ikizama::core::common::Type> typeParameters;
    std::shared_ptr<::ikizama::core::common::ClassGenerics> generics =
        std::make_shared<::ikizama::core::common::ClassGenerics>();
    // T35: the base class with its type arguments, written with the type parameters of this class (`Box<T>`).
    std::optional<::ikizama::core::common::Type> baseType;
    // T34: the base class (its unique name, empty without one), where it is written, the base classes (the nearest
    // first, shared with the type), whether it is abstract, the table of the methods.
    ::ikizama::core::common::RawString base;
    std::optional<::ikizama::core::common::Span> baseSpan;
    std::shared_ptr<std::vector<::ikizama::core::common::RawString>> ancestors =
        std::make_shared<std::vector<::ikizama::core::common::RawString>>();
    bool isAbstract = false;
    // U18: a component.
    bool isComponent = false;
    std::vector<VirtualMethod> vtable;
    // T34c: the constraints written in `#[derive(...)]` and `#[implements(...)]` (`equatable`, `ordered`, `key`,
    // `printable`), with the token of their name (nullptr for a class of a compiled library), `equatable` added when
    // `ordered` or `key` needs it; and the constraints of the class, also the inherited ones (shared with its type,
    // computed by Compiler::resolveConstraints()).
    std::map<::ikizama::core::common::RawString, std::shared_ptr<Token>> derives;
    std::map<::ikizama::core::common::RawString, std::shared_ptr<Token>> implements;
    std::shared_ptr<::ikizama::core::common::ClassConstraints> constraints =
        std::make_shared<::ikizama::core::common::ClassConstraints>();
    bool constraintsResolved = false;
    // T34: the inherited fields and the table are complete (Compiler::completeClass()).
    bool completed = false;
    // T34: the number of statements that flattenClass() puts at the beginning of `init` (the values of the fields).
    std::size_t prologueSize = 0;
    // The `init` written in the class (nullptr without one), for the checks of the fields.
    const FunDeclarationStmt* userInit = nullptr;
    // T61: the assignment that gives its value to each `const` field of the class without a value (`this.id = ...;`,
    // the first one at the top level of `init`, before any `return`); any other assignment of a `const` field is an
    // error (E0206).
    std::map<::ikizama::core::common::RawString, const SetExpr*> constAssignments;
    // T61: the assignments of the values of the fields made by the compiler at the beginning of `init`.
    std::set<const SetExpr*> fieldValues;
    const ClassStmt* declaration = nullptr;
    // The scope of the members (prefix `Point::`): the functions of the methods are declared there.
    std::shared_ptr<Environment> scope;
    // T34: the symbol of the class, whose slot holds the class object (a top-level variable; an external name for a
    // class of a compiled library); nullptr for an abstract class or a class that cannot be named.
    Symbol* objectSymbol = nullptr;
    // A class of the host.
    const ::ikizama::core::common::NativeClass* host = nullptr;
    // T78c: the class of the host that a class of the program extends (the nearest of its ancestors that is one), or
    // nullptr. Its instances hold the data of the host in their first field (HOST_FIELD), made by `super.init(...)`.
    const ::ikizama::core::common::NativeClass* hostBase = nullptr;
    // T28: a class of a compiled library: the index of the library in the imports of the script, and whether its
    // layout is already recorded there (Function::Imports::Class).
    std::optional<std::uint32_t> library;
    mutable bool layoutUsed = false;

    // T35: whether the class is generic.
    [[nodiscard]] bool isGeneric() const
    {
        return !typeParameters.empty();
    }
    // T35: the type parameter of the class with this name, or nullptr.
    [[nodiscard]] const ::ikizama::core::common::Type* typeParameter(
        const ::ikizama::core::common::RawString& name) const
    {
        for (const auto& parameter : typeParameters) {
            if (parameter.className() == name) {
                return &parameter;
            }
        }

        return nullptr;
    }

    // T34: the index of a method in the table.
    [[nodiscard]] std::optional<std::size_t> methodIndex(const ::ikizama::core::common::RawString& name) const
    {
        for (std::size_t i = 0; i < vtable.size(); ++i) {
            if (vtable[i].name == name) {
                return i;
            }
        }

        return std::nullopt;
    }

    // T34d: the index in the table of the method whose declaration (or implementation) this is.
    [[nodiscard]] std::optional<std::size_t> slotOf(const FunDeclarationStmt* method) const
    {
        for (std::size_t i = 0; i < vtable.size(); ++i) {
            if (vtable[i].declaration == method || vtable[i].implementation == method) {
                return i;
            }
        }

        return std::nullopt;
    }

    // T34d: the indexes in the table of the methods with this name as written (the overloads of an operator method).
    [[nodiscard]] std::vector<std::size_t> overloadSlots(const ::ikizama::core::common::RawString& written) const
    {
        std::vector<std::size_t> slots;

        for (std::size_t i = 0; i < vtable.size(); ++i) {
            if (writtenMethodName(vtable[i].name) == written) {
                slots.push_back(i);
            }
        }

        return slots;
    }

    // T34: whether the class is `id` or one of its subclasses.
    [[nodiscard]] bool isOrDerivesFrom(const ::ikizama::core::common::RawString& other) const
    {
        return id == other || std::find(ancestors->begin(), ancestors->end(), other) != ancestors->end();
    }

    // The last one (T34: a field with the name of a field of a base class is an error, E0235, but it is the field of
    // the subclass).
    [[nodiscard]] std::optional<std::size_t> fieldIndex(const ::ikizama::core::common::RawString& name) const
    {
        for (std::size_t i = fields.size(); i > 0; --i) {
            if (fields[i - 1].name == name) {
                return i - 1;
            }
        }

        return std::nullopt;
    }

    // The names of the fields and of the methods (for "did you mean"); `init` is not a member.
    [[nodiscard]] std::vector<std::string> memberNames() const
    {
        std::vector<std::string> names;

        for (const auto& field : fields) {
            // T78c: not the hidden part of the host.
            if (field.name != HOST_FIELD) {
                names.push_back(field.name);
            }
        }

        // T78c: also the members of the class of the host that a class of the program extends.
        if (const auto* klass = host ? host : hostBase) {
            for (const auto& name : klass->methodNames()) {
                names.push_back(name);
            }

            // T78a.
            for (const auto& name : klass->propertyNames()) {
                names.push_back(name);
            }
        }

        for (const auto& method : vtable) {
            // T34d: an operator method with overloads once.
            if (method.name.find('#') == ::ikizama::core::common::RawString::npos) {
                names.push_back(method.name);
            }
        }

        return names;
    }
};

// The classes of a compilation, by unique name.
using ClassTable = std::map<::ikizama::core::common::RawString, ClassInfo>;

// T34c: the constraints of ClassInfo::derives or implements as the bits of Function::ClassExport (bit 0 `equatable`, 1
// `ordered`, 2 `key`, 3 `printable`), and back (without tokens).
inline constexpr const char* CONSTRAINT_BITS[] = {"equatable", "ordered", "key", "printable"};

[[nodiscard]] inline std::uint8_t constraintBits(
    const std::map<::ikizama::core::common::RawString, std::shared_ptr<Token>>& constraints)
{
    std::uint8_t bits = 0;

    for (std::size_t i = 0; i < std::size(CONSTRAINT_BITS); ++i) {
        if (constraints.contains(CONSTRAINT_BITS[i])) {
            bits = static_cast<std::uint8_t>(bits | (1u << i));
        }
    }

    return bits;
}

[[nodiscard]] inline std::map<::ikizama::core::common::RawString, std::shared_ptr<Token>> constraintsOfBits(
    std::uint8_t bits)
{
    std::map<::ikizama::core::common::RawString, std::shared_ptr<Token>> constraints;

    for (std::size_t i = 0; i < std::size(CONSTRAINT_BITS); ++i) {
        if (bits & (1u << i)) {
            constraints.emplace(CONSTRAINT_BITS[i], nullptr);
        }
    }

    return constraints;
}

// T34d: the operators of ClassInfo::implements as the bits of Function::ClassExport::operators (in the order of
// OPERATOR_CONTRACTS), and back.
[[nodiscard]] inline std::uint8_t operatorBits(
    const std::map<::ikizama::core::common::RawString, std::shared_ptr<Token>>& implements)
{
    std::uint8_t bits = 0;

    for (std::size_t i = 0; i < std::size(OPERATOR_CONTRACTS); ++i) {
        if (implements.contains(OPERATOR_CONTRACTS[i].name)) {
            bits = static_cast<std::uint8_t>(bits | (1u << i));
        }
    }

    return bits;
}

[[nodiscard]] inline std::map<::ikizama::core::common::RawString, std::shared_ptr<Token>> operatorsOfBits(
    std::uint8_t bits)
{
    std::map<::ikizama::core::common::RawString, std::shared_ptr<Token>> operators;

    for (std::size_t i = 0; i < std::size(OPERATOR_CONTRACTS); ++i) {
        if (bits & (1u << i)) {
            operators.emplace(OPERATOR_CONTRACTS[i].name, nullptr);
        }
    }

    return operators;
}

// T31: what the compiler knows of an enum.
struct EnumInfo
{
    // The unique name (with the prefix of its module, like a class) and the type.
    ::ikizama::core::common::RawString id;
    ::ikizama::core::common::Type type;
    const EnumStmt* declaration = nullptr;
    // The values, in the order of the declaration.
    std::vector<std::pair<::ikizama::core::common::RawString, ikiint64_t>> members;
    // The scope of its members (`Color::Red`, `Color::values`).
    std::shared_ptr<Environment> scope;
    // T64: an enum with data: the variants (in the order of the declaration, with their symbols) and their layout
    // (shared with the types of the enum); the scope of the declaration (where the types of the fields are resolved).
    bool hasData = false;
    std::shared_ptr<::ikizama::core::common::SumLayout> layout;
    std::vector<Symbol*> variantSymbols;
    // T32c: the symbols of the fields of each variant (by the index of the variant, then of the field; nullptr for the
    // fields by position), declared in a scope per variant (the namespaceEnv of the variant's symbol).
    std::vector<std::vector<Symbol*>> variantFields;
    std::shared_ptr<Environment> declarationScope;
    // T35: a generic enum with data: its type parameters (also in the layout) and the scope where they are types (the
    // types of the fields are resolved there).
    std::vector<::ikizama::core::common::Type> typeParameters;
    std::shared_ptr<Environment> typeScope;
    // T78a: an enum of a native module.
    const ::ikizama::core::common::NativeEnum* native = nullptr;
    // T28b: an enum of a compiled library (its index in the imports of the script; declaration is null), and whether the
    // code of the script uses its values or variants (Compiler::enumDescriptor(), the analysis of the patterns): then
    // its shape is recorded in the imports, checked when the program is linked.
    std::optional<std::uint32_t> library;
    mutable bool used = false;

    // For the Enum instruction (EnumDescriptor::text()).
    [[nodiscard]] ::ikizama::core::common::RawString descriptor() const;
    // The name of a value ("Red"), empty when it is not a value of the enum.
    [[nodiscard]] ::ikizama::core::common::RawString memberName(ikiint64_t value) const;
};

// The enums of a compilation, by unique name.
using EnumTable = std::map<::ikizama::core::common::RawString, EnumInfo>;

} // namespace compiler
} // namespace core
} // namespace ikizama
