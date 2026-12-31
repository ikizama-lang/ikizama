#pragma once

#include <ikizama/core/common/chunk.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/string.h>
#include <ikizama/core/common/types.h>
#include <ikizama/core/compiler/stmt.h>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>

namespace ikizama {
namespace core {
namespace compiler {

class Token;
class Environment;
class SemanticRecorder;

// T28: a name of a compiled library (`import geo;` of a .ikl file). It is not a slot of the program but an upvalue
// of the script, bound to the variable of the library when the program is linked; bind() registers it, at its first
// use, in the imports of the script (Function::imports()).
struct ExternalName
{
    std::shared_ptr<::ikizama::core::common::Function> script;
    // Index in script->imports().libraries.
    std::uint32_t library = 0;
    // The exported name, or the unique name of the class and the method for a method.
    ::ikizama::core::common::RawString name;
    ::ikizama::core::common::Function::Export::Kind kind = ::ikizama::core::common::Function::Export::Kind::Variable;
    ::ikizama::core::common::Type type;
    mutable std::optional<ikisize_t> upvalue;

    // The upvalue of the script.
    ikisize_t bind() const
    {
        if (!upvalue) {
            auto& symbols = script->imports().symbols;
            symbols.push_back(::ikizama::core::common::Function::Imports::Symbol{library, name, kind, type});
            upvalue = script->addUpvalue(false, static_cast<ikisize_t>(symbols.size() - 1), name);
        }

        return *upvalue;
    }
};

// A name declared in a scope. Variables, parameters and functions share one namespace (decision D3).
// Maximum number of variables a function can capture from the enclosing functions.
constexpr ikisize_t MAX_UPVALUES = 255;

struct Symbol
{
    enum class Kind {
        Variable,
        Parameter,
        // Declared with `fun`: an immutable binding of function type.
        Function,
        // Declared with `const` (T36): an immutable binding.
        Constant,
        // Declared with `namespace` (T25): not a value; its members are symbols named `<name>::<member>`.
        Namespace,
        // A function of a library (T27), with its overloads: a value only once an overload is chosen; no stack slot.
        Native,
        // Declared with `use` (T27): another name of the symbol aliasTarget, looked up from aliasScope. Lookups
        // (Environment::findName) return the target, never the alias.
        Alias,
        // T34a: a class (classId names it in the ClassTable of the compiler); not a value, called to create an
        // instance. Its members are declared in a scope with the name of the class as prefix: the fields (Field, no
        // slot: they are in the instances) and the methods (Function, with `this` as first parameter).
        Class,
        Field,
        // T30: `typename Name = type;`, another name of the type `type` (typeAlias: the declaration). Not a value.
        TypeAlias,
        // T31: an enum (enumId names it in the EnumTable of the compiler); a type, not a value. Its values are constants
        // in the scope namespaceEnv (`Color::Red`), with its functions (`Color::values`, EnumFunction).
        Enum,
        // T31: `Color::values()` and `Color::fromInt(i)` (enumFunction), only called.
        EnumFunction,
        // T33: a type parameter of a generic function, in the scope of the function (type: the parameter); not a value.
        TypeParameter,
        // T64: a variant of an enum with data (enumId, variantIndex), in the scope of the enum: a variant with data is
        // called to make a value (type: a function from its fields to the enum), a variant without data is a value
        // (type: the enum). Also the type of its values (`Shape::Circle`). No stack slot.
        Variant
    };

    Kind kind = Kind::Variable;
    // Empty for the internal Error type (T16c): a variable whose declaration has an error is still declared, so
    // that its uses do not report it as undefined, and its uses report nothing more.
    std::optional<::ikizama::core::common::Type> type;
    std::shared_ptr<Token> declToken;
    // For the diagnostics (T16d): the span of the type annotation, when the type was written; the declaration,
    // for the functions declared with `fun`.
    std::optional<::ikizama::core::common::Span> typeSpan;
    const FunDeclarationStmt* function = nullptr;
    // T66: where the declaration starts (semantic::declarationStart()), for the fixes that change it.
    std::optional<::ikizama::core::common::Span> declarationStart;
    // Stack slot, relative to the frame of the function that owns the scope.
    ikisize_t stackIndex = 0;
    bool isMutable = true;
    // Set by the analysis when the value is read (T17: unused-name warnings). A function used only inside its own
    // body (recursion) is not marked.
    mutable bool used = false;
    // For a constant whose initializer is known at compile time (T36): its value, folded into every use.
    std::optional<::ikizama::core::common::Variant> constantValue;
    // Declared with an initializer (W0007 applies only then).
    bool initialized = false;
    // Set for a function used inside its own body (for the note of W0003).
    mutable bool usedRecursively = false;
    // Set by the analysis when the variable is assigned after its declaration (T17: W0007).
    mutable bool reassigned = false;
    // U23: the element (or the index) of a view, a parameter of the function that makes its objects: the symbol is a value
    // of the class of the properties, whose name in the code is the value it holds, of this type.
    std::optional<::ikizama::core::common::Type> followedType;
    // T66: what `_` before the name of an unused symbol takes, for the names of the patterns.
    enum class Underscore {
        // Its declaration alone changes.
        Name,
        // `{ width }` is also the name of the field: `{ width: _width }`.
        Field,
        // The name is written more than once (the alternatives of a pattern, a redefinition).
        Several
    };
    mutable Underscore underscore = Underscore::Name;
    // Set when a nested function captures the symbol as an upvalue.
    mutable bool captured = false;
    // For a namespace (T25): the scope of its members (a view on the scope of the script, see Environment). Weak:
    // that scope refers to the scope that holds this symbol (the compiler owns it during the compilation).
    std::weak_ptr<Environment> namespaceEnv;
    // Declared with `export` at the top level of a module (T26): visible through the imports of the module.
    bool exported = false;
    // A namespace that is the name of an imported module (T26): only its exported members are visible.
    bool moduleAlias = false;
    // An imported library (T27, a moduleAlias too), for the messages.
    bool library = false;
    // For a native function (T27): its overloads, at least one.
    std::vector<const ::ikizama::core::common::NativeFunction*> overloads;
    // For an alias (T27): the (qualified) name of the target and the scope of the `use`; resolving guards against
    // aliases that refer to each other.
    ::ikizama::core::common::RawString aliasTarget;
    const Environment* aliasScope = nullptr;
    // For a type alias (T30): its declaration (the type is resolved by the compiler, Compiler::resolveAlias()).
    const TypeAliasStmt* typeAlias = nullptr;
    // T31: for an enum and its functions, the unique name of the enum; which function.
    ::ikizama::core::common::RawString enumId;
    enum class EnumFunction {
        Values,
        FromInt
    };
    EnumFunction enumFunction = EnumFunction::Values;
    // T64: for a variant, its index in the enum.
    std::size_t variantIndex = 0;
    mutable bool resolving = false;
    // For a class (T34a): its unique name.
    ::ikizama::core::common::RawString classId;
    // T61: a static member of a class (`static var`, `static const`, `static fun`, in the scope of the members of the
    // class): the unique name of the class, and who can use it. Reached only by its qualified name (`Point::origin`),
    // never by its name alone, not even in the class (Environment::findLocal()).
    ::ikizama::core::common::RawString staticOf;
    ::ikizama::core::common::Function::Visibility visibility = ::ikizama::core::common::Function::Visibility::Public;
    // The name under which the symbol is stored in its scope (with the prefix of its namespace).
    ::ikizama::core::common::RawString key;
    // T28: a name of a compiled library (no stack slot).
    std::shared_ptr<const ExternalName> external;
};

// A lexical scope. Scopes are chained; a function boundary stops the lookup of locals (names of enclosing
// functions are reached as upvalues, see resolve()).
class Environment : public std::enable_shared_from_this<Environment>
{
public:
    explicit Environment() = default;
    explicit Environment(const std::shared_ptr<Environment>& enclosingEnv);
    explicit Environment(const std::shared_ptr<Environment>& enclosingEnv, bool functionBoundary);
    // The scope of a namespace (T25): its members are declared in storage (the scope of the script, where they
    // live as long as the script) with the name prefix + name ("geo::area"), and the stack is the one of the
    // enclosing scope. Lookups try prefix + name first, then the enclosing scopes.
    explicit Environment(const std::shared_ptr<Environment>& enclosingEnv,
                         const ::ikizama::core::common::RawString& prefix,
                         Environment* storage);
    virtual ~Environment() = default;

    // Declares a name in this scope (type empty for the Error type); names of enclosing scopes are shadowed.
    // When the name is already declared in this same scope nothing is declared and the existing declaration is
    // returned (a redefinition, E0201, reported by the caller); otherwise the new symbol.
    struct Definition
    {
        Symbol* symbol = nullptr;
        const Symbol* previous = nullptr;
    };
    Definition define(Symbol::Kind kind,
                      const std::shared_ptr<Token>& token,
                      const std::optional<::ikizama::core::common::Type>& type,
                      ikisize_t stackIndex);

    // The symbols declared in this scope (for the unused-name warnings, T17).
    [[nodiscard]] const std::map<::ikizama::core::common::RawString, Symbol>& symbols() const
    {
        return m_symbols;
    }

    // The names visible from this scope, also through function boundaries (for "did you mean", T16d).
    [[nodiscard]] std::vector<std::string> visibleNames() const;
    // For the scope of a namespace: the names of its direct members, without the prefix.
    [[nodiscard]] std::vector<std::string> memberNames(bool exportedOnly = false) const;
    // For the scope of a namespace: "geo::" (empty for the other scopes).
    [[nodiscard]] const ::ikizama::core::common::RawString& prefix() const
    {
        return m_prefix;
    }

    // Innermost declaration of name in the scopes of the current function (up to the function boundary). A
    // qualified name (`a::b::c`, T25) is resolved part by part: `a` as an unqualified name, then the members of the
    // namespaces; through an imported module (T26) only its exported members are found. T61: the members of a class
    // (its fields and static members) are not names of its scope: findLocal() skips them, unless the token is their
    // declaration; through the name of the class (`Point::origin`) only its static members are found.
    [[nodiscard]] const Symbol* findLocal(const std::shared_ptr<Token>& token) const;
    [[nodiscard]] const Symbol* findName(const ::ikizama::core::common::RawString& name) const;
    // For the scope of a namespace: its member with the given (possibly qualified) name; nullptr when there is none
    // or, with exportedOnly, when it is not exported.
    [[nodiscard]] const Symbol* findMember(const ::ikizama::core::common::RawString& name, bool exportedOnly) const;
    // The alias declared with this (unqualified) name in this scope (T27), not followed; nullptr when there is none.
    [[nodiscard]] const Symbol* findAlias(const ::ikizama::core::common::RawString& name) const;

    [[nodiscard]] bool isFunctionBoundary() const;

    // The enclosing scope (nullptr for the scope of the script).
    [[nodiscard]] const std::shared_ptr<Environment>& enclosing() const
    {
        return m_enclosingEnv;
    }

    // True when symbol is declared in this scope or in an enclosing one of the same function (T34a).
    [[nodiscard]] bool holdsInFrame(const Symbol* symbol) const;

    [[nodiscard]] ikisize_t stackSize() const;

    void incStack(const ::ikizama::core::common::Chunk& chunk, ikisize_t v = 1);
    void decStack(const ::ikizama::core::common::Chunk& chunk, ikisize_t v = 1);

    // T50: told of every symbol declared in this scope and in the scopes created inside it (they inherit it);
    // nullptr: none. The scope must be owned by a shared_ptr.
    void setRecorder(SemanticRecorder* recorder)
    {
        m_recorder = recorder;
    }

private:
    // findName(); with skipMembers, the members of a class found by their name alone are skipped, except the one
    // declared by the token declaration.
    [[nodiscard]] const Symbol* findNameImpl(const ::ikizama::core::common::RawString& name,
                                             bool skipMembers,
                                             const Token* declaration) const;
    Definition defineNamed(const ::ikizama::core::common::RawString& name,
                           Symbol::Kind kind,
                           const std::shared_ptr<Token>& token,
                           const std::optional<::ikizama::core::common::Type>& type,
                           ikisize_t stackIndex);

    ::ikizama::core::common::RawString m_prefix;
    Environment* m_storage = nullptr;
    ikisize_t m_stackSize = 0;
    std::map<::ikizama::core::common::RawString, Symbol> m_symbols;
    std::shared_ptr<Environment> m_enclosingEnv;
    bool m_functionBoundary = false;
    SemanticRecorder* m_recorder = nullptr;
};

// Compilation context of a function: the function being compiled, the scope where it is declared and the
// context of the enclosing function (empty at the top level of the script).
struct FunctionContext
{
    std::shared_ptr<::ikizama::core::common::Function> function;
    std::shared_ptr<Environment> enclosingEnv;
    std::shared_ptr<FunctionContext> enclosing;
    // The declaration of the function (to recognize recursive uses, T17).
    const FunDeclarationStmt* declaration = nullptr;
};

struct Resolution
{
    enum class Kind {
        // A slot of the current frame: index is the stack index.
        Local,
        // A variable of an enclosing function: index is the upvalue index of the current function.
        Upvalue,
        NotFound
    };

    Kind kind = Kind::NotFound;
    // Empty when kind is NotFound.
    std::optional<Symbol> symbol;
    // The declaration itself (symbol is a copy), for the flags set by the analysis (used, reassigned).
    const Symbol* declaration = nullptr;
    ikisize_t index = 0;
};

// Resolves a name used in scope env of the function described by context: the innermost declaration wins.
// When capture is true (code generation) names of enclosing functions are registered as upvalues of every
// function in between and the symbol is marked as used; when false the lookup has no side effects (type
// queries) and the upvalue index is not meaningful.
[[nodiscard]] Resolution resolve(const std::shared_ptr<Token>& name,
                                 const std::shared_ptr<const Environment>& env,
                                 const std::shared_ptr<FunctionContext>& context,
                                 bool capture);

// The same for a known declaration instead of a name (T34a: the function of a method, called through an instance
// where its name is not visible). name: for the errors (E0204).
[[nodiscard]] Resolution resolveSymbol(const Symbol& symbol,
                                       const std::shared_ptr<Token>& name,
                                       const std::shared_ptr<const Environment>& env,
                                       const std::shared_ptr<FunctionContext>& context,
                                       bool capture);

} // namespace compiler
} // namespace core
} // namespace ikizama
