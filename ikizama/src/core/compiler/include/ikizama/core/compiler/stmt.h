#pragma once

#include <ikizama/core/common/function.h>
#include <ikizama/core/common/variant.h>
#include <ikizama/core/common/types.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/attribute.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/matchexpr.h>
#include <algorithm>

#include <memory>
#include <optional>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

class StmtVisitor;
class Expr;
class Token;

class Stmt
{
public:
    enum class Type {
        Expression,
        FunDeclaration,
        VarDeclaration,
        Block,
        If,
        While,
        For,
        Return,
        // LoopControlStmt (T23).
        Break,
        Continue,
        // NamespaceStmt (T25).
        Namespace,
        // ImportStmt (T26).
        Import,
        // UseStmt (T27).
        Use,
        // ClassStmt (T34a).
        Class,
        // TypeAliasStmt (T30).
        TypeAlias,
        // EnumStmt (T31).
        Enum,
        // TryStmt and PanicStmt (T42).
        Try,
        Panic,
        // MatchStmt (T32a).
        Match,
        // YieldStmt (T43).
        Yield,
        // ComponentStmt (U17, component.h).
        Component
    };

    virtual ~Stmt() = default;

    [[nodiscard]] virtual bool operator==(const Stmt& other) const;
    [[nodiscard]] virtual bool operator!=(const Stmt& other) const;

    [[nodiscard]] Type type() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const = 0;

    [[nodiscard]] virtual ikisize_t line() const = 0;
    [[nodiscard]] virtual ikisize_t column() const = 0;

    // Source range of the node, from its first to its last token (set by the parser; empty for nodes built by
    // hand). Not part of the comparison operators.
    [[nodiscard]] const ::ikizama::core::common::Span& span() const
    {
        return m_span;
    }

    void setSpan(const ::ikizama::core::common::Span& span)
    {
        m_span = span;
    }

    // A declaration marked with `export` at the top level of a module (T26): visible to the modules that import it.
    // Not part of the comparison operators.
    [[nodiscard]] bool isExported() const
    {
        return m_exported;
    }

    void setExported(bool exported)
    {
        m_exported = exported;
    }

    // T51: the names of classes written in the types of a declaration (of a variable, of the parameters and of the
    // return type of a function), with their spans: the semantic model records them as uses of the classes. Set by
    // the parser; not part of the comparison operators.
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& typeNames() const
    {
        return m_typeNames;
    }

    void setTypeNames(std::vector<std::shared_ptr<Token>> names)
    {
        m_typeNames = std::move(names);
    }

    // T34b: the attributes written before a declaration (`#[deprecated("...")]`). Set by the parser; not part of the
    // comparison operators.
    [[nodiscard]] const Attributes& attributes() const
    {
        return m_attributes;
    }

    void setAttributes(Attributes attributes)
    {
        m_attributes = std::move(attributes);
    }

protected:
    explicit Stmt() = delete;
    explicit Stmt(Type type);

private:
    Type m_type;
    ::ikizama::core::common::Span m_span;
    bool m_exported = false;
    std::vector<std::shared_ptr<Token>> m_typeNames;
    Attributes m_attributes;
};

class ExpressionStmt : public Stmt
{
public:
    explicit ExpressionStmt(const std::shared_ptr<Expr>& expr);
    virtual ~ExpressionStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;
    [[nodiscard]] bool operator==(const ExpressionStmt& other) const;
    [[nodiscard]] bool operator!=(const ExpressionStmt& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& expr() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    explicit ExpressionStmt() = delete;

    std::shared_ptr<Expr> m_expr;
};

class FunDeclarationStmt : public Stmt
{
public:
    typedef std::pair<std::shared_ptr<Token>, ::ikizama::core::common::Type> ParameterType;
    typedef std::vector<ParameterType> ParametersListType;
    typedef std::shared_ptr<ParametersListType> ParametersListPtrType;

    explicit FunDeclarationStmt(const std::shared_ptr<Token>& name,
                                const ParametersListPtrType& parameters,
                                const ::ikizama::core::common::Type& returnType,
                                const std::shared_ptr<Stmt>& body);
    virtual ~FunDeclarationStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;
    [[nodiscard]] bool operator==(const FunDeclarationStmt& other) const;
    [[nodiscard]] bool operator!=(const FunDeclarationStmt& other) const;

    [[nodiscard]] const std::shared_ptr<Token>& name() const;
    [[nodiscard]] const ParametersListPtrType& parameters() const;
    [[nodiscard]] const ::ikizama::core::common::Type& returnType() const;
    [[nodiscard]] const std::shared_ptr<Stmt>& body() const;

    // Source ranges for the diagnostics (T16d), set by the parser and not part of the comparison operators:
    // the signature, from the name to the return type (or the closing parenthesis), and the return type
    // annotation, absent when the return type is the implicit `none`.
    [[nodiscard]] const std::optional<::ikizama::core::common::Span>& signatureSpan() const
    {
        return m_signatureSpan;
    }

    [[nodiscard]] const std::optional<::ikizama::core::common::Span>& returnTypeSpan() const
    {
        return m_returnTypeSpan;
    }

    void setSignatureSpans(const ::ikizama::core::common::Span& signature,
                           const std::optional<::ikizama::core::common::Span>& returnType)
    {
        m_signatureSpan = signature;
        m_returnTypeSpan = returnType;
    }

    // The return type with the classes resolved by the compiler (T34a: the types written in the source name the
    // classes, see Type::named()); the parameter types are changed through parameters().
    void setReturnType(const ::ikizama::core::common::Type& type) const
    {
        m_returnType = type;
    }

    // T51: the types as written (given to the constructor), from which every compilation resolves the classes again:
    // a tree kept between compilations (ParseCache) must not keep the classes of an earlier one.
    [[nodiscard]] const ::ikizama::core::common::Type& writtenReturnType() const
    {
        return m_writtenReturnType;
    }
    [[nodiscard]] const std::vector<::ikizama::core::common::Type>& writtenParameterTypes() const
    {
        return m_writtenParameterTypes;
    }

    // T33: the type parameters of a generic function (`fun max<T : ordered>`), set by the parser: the name and the
    // constraint as written (null without one).
    struct TypeParameter
    {
        std::shared_ptr<Token> name;
        // T34d: `'T : add + divide`, in the order written (empty: none).
        std::vector<std::shared_ptr<Token>> constraints;
    };
    [[nodiscard]] const std::vector<TypeParameter>& typeParameters() const
    {
        return m_typeParameters;
    }
    void setTypeParameters(std::vector<TypeParameter> parameters)
    {
        m_typeParameters = std::move(parameters);
    }
    // T33: their types (Type::typeParameter()), made by each compilation (Compiler::resolveTypes()), in the same order.
    [[nodiscard]] const std::vector<::ikizama::core::common::Type>& typeParameterTypes() const
    {
        return m_typeParameterTypes;
    }
    void setTypeParameterTypes(std::vector<::ikizama::core::common::Type> types) const
    {
        m_typeParameterTypes = std::move(types);
    }

    // T34a: a method of a class (declared by the compiler from the class, with `this` as first parameter): the
    // unique name of the class; empty for the other functions. The constructor `init` returns the instance.
    [[nodiscard]] const ::ikizama::core::common::RawString& methodOf() const
    {
        return m_methodOf;
    }
    [[nodiscard]] bool isMethod() const
    {
        return !m_methodOf.empty();
    }
    [[nodiscard]] bool isInitializer() const
    {
        return m_initializer;
    }
    void setMethodOf(const ::ikizama::core::common::RawString& classId, bool initializer)
    {
        m_methodOf = classId;
        m_initializer = initializer;
    }
    // T61: a static function of a class (`static fun`): the unique name of the class, set by the compiler (no `this`;
    // the private members of the class are visible to it); empty for the other functions.
    [[nodiscard]] const ::ikizama::core::common::RawString& staticOf() const
    {
        return m_staticOf;
    }
    [[nodiscard]] bool isStaticMember() const
    {
        return !m_staticOf.empty();
    }
    void setStaticOf(const ::ikizama::core::common::RawString& classId)
    {
        m_staticOf = classId;
    }
    // T34a, T61: the class whose members the function can use (a method or a static function), or empty.
    [[nodiscard]] const ::ikizama::core::common::RawString& memberOf() const
    {
        return m_methodOf.empty() ? m_staticOf : m_methodOf;
    }

    // T34: the modifiers of a method, as written (nullptr when absent); the parser checks that they are allowed. A
    // method without `public`, `protected` or `private` is private (`init`: public).
    struct Modifiers
    {
        std::shared_ptr<Token> visibility;
        std::shared_ptr<Token> abstractKeyword;
        std::shared_ptr<Token> overrideKeyword;
        // T61: `static fun`.
        std::shared_ptr<Token> staticKeyword;
        // T66: the `fun` after them.
        std::shared_ptr<Token> funKeyword;
    };
    [[nodiscard]] const Modifiers& modifiers() const
    {
        return m_modifiers;
    }
    void setModifiers(Modifiers modifiers)
    {
        m_modifiers = std::move(modifiers);
    }
    [[nodiscard]] bool isAbstract() const
    {
        return m_modifiers.abstractKeyword != nullptr;
    }
    [[nodiscard]] bool isOverride() const
    {
        return m_modifiers.overrideKeyword != nullptr;
    }

    // T63: the default values of the parameters (`greeting : string = "hi"`), set by the parser: one per parameter, null
    // for a parameter without one (empty when no parameter has one). Evaluated by the function itself at each call
    // that leaves the argument out (the prologue of Compiler::compileFunctionBody()), in the scope of the parameters
    // before it.
    [[nodiscard]] const std::vector<std::shared_ptr<Expr>>& defaults() const
    {
        return m_defaults;
    }
    void setDefaults(std::vector<std::shared_ptr<Expr>> defaults)
    {
        m_defaults = std::move(defaults);
    }
    // T63: a declaration made for a method of a compiled library knows only which parameters have a default (the
    // library computes them).
    void setDeclaredDefaults(std::vector<bool> declared)
    {
        m_declaredDefaults = std::move(declared);
    }
    // Whether the parameter with this index (`this` included for a method) has a default value.
    [[nodiscard]] bool hasDefault(std::size_t parameter) const
    {
        return (parameter < m_defaults.size() && m_defaults[parameter]) ||
               (parameter < m_declaredDefaults.size() && m_declaredDefaults[parameter]);
    }
    [[nodiscard]] bool hasDefaults() const
    {
        for (std::size_t i = 0; i < std::max(m_defaults.size(), m_declaredDefaults.size()); ++i) {
            if (hasDefault(i)) {
                return true;
            }
        }

        return false;
    }
    // T63: the hidden method that a call of a method with arguments left out calls (Compiler::flattenClass()): it
    // computes the defaults, then calls the method through the table of the class (the overrides inherit the
    // defaults). Set on that method; the hidden method itself is marked as such.
    [[nodiscard]] const FunDeclarationStmt* defaultsMethod() const
    {
        return m_defaultsMethod;
    }
    void setDefaultsMethod(const FunDeclarationStmt* method) const
    {
        m_defaultsMethod = method;
    }
    [[nodiscard]] bool isDefaultsMethod() const
    {
        return m_isDefaultsMethod;
    }
    void setIsDefaultsMethod()
    {
        m_isDefaultsMethod = true;
    }

    // T34c: a method generated by `#[derive(...)]`: its body (empty) is the Derive instruction.
    [[nodiscard]] const std::optional<::ikizama::core::common::DeriveOperation>& derived() const
    {
        return m_derived;
    }
    void setDerived(::ikizama::core::common::DeriveOperation operation)
    {
        m_derived = operation;
    }

    // T44d: a function generated by `#[derive(json)]` (the method `toJson`, the static function `fromJson`): its body
    // (empty) is a call of a hidden function of the module `json` (Compiler::compileJsonMethod()).
    enum class JsonMethod {
        ToJson,
        FromJson
    };
    [[nodiscard]] const std::optional<JsonMethod>& jsonMethod() const
    {
        return m_jsonMethod;
    }
    void setJsonMethod(JsonMethod method)
    {
        m_jsonMethod = method;
    }

    // T56: the function of an anonymous function (FunctionExpr), named `<lambda>`.
    [[nodiscard]] bool isAnonymous() const
    {
        return m_anonymous;
    }
    void setAnonymous()
    {
        m_anonymous = true;
    }

    // U23: the function that makes the objects of an element of a view: its parameters are values of the class of the
    // properties, whose names in the code are what they hold (Symbol::followedType), set by the analysis of the `for`.
    [[nodiscard]] bool hasFollowedParameters() const
    {
        return m_followedParameters;
    }
    void setFollowedParameters(bool followed) const
    {
        m_followedParameters = followed;
    }

    // T43: a generator function: a `yield` in its body (not in the functions declared in it), set by the parser.
    [[nodiscard]] bool isGenerator() const
    {
        return m_generator;
    }
    void setGenerator()
    {
        m_generator = true;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    explicit FunDeclarationStmt() = delete;

    std::optional<::ikizama::core::common::Span> m_signatureSpan;
    std::optional<::ikizama::core::common::Span> m_returnTypeSpan;

    std::shared_ptr<Token> m_name;
    ParametersListPtrType m_parameters;
    mutable ::ikizama::core::common::Type m_returnType;
    ::ikizama::core::common::Type m_writtenReturnType;
    std::vector<::ikizama::core::common::Type> m_writtenParameterTypes;
    ::ikizama::core::common::RawString m_methodOf;
    ::ikizama::core::common::RawString m_staticOf;
    bool m_initializer = false;
    bool m_anonymous = false;
    mutable bool m_followedParameters = false;
    bool m_generator = false;
    std::shared_ptr<Stmt> m_body;
    std::vector<TypeParameter> m_typeParameters;
    mutable std::vector<::ikizama::core::common::Type> m_typeParameterTypes;
    Modifiers m_modifiers;
    std::vector<std::shared_ptr<Expr>> m_defaults;
    std::vector<bool> m_declaredDefaults;
    mutable const FunDeclarationStmt* m_defaultsMethod = nullptr;
    bool m_isDefaultsMethod = false;
    std::optional<::ikizama::core::common::DeriveOperation> m_derived;
    std::optional<JsonMethod> m_jsonMethod;
};

class VarDeclarationStmt : public Stmt
{
public:
    // isConstant: declared with `const` (T36), an immutable binding; its initializer is mandatory.
    explicit VarDeclarationStmt(const std::shared_ptr<Token>& name,
                                const ::ikizama::core::common::Type& variableType,
                                const std::shared_ptr<Expr>& expr,
                                bool isConstant = false);
    virtual ~VarDeclarationStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;
    [[nodiscard]] bool operator==(const VarDeclarationStmt& other) const;
    [[nodiscard]] bool operator!=(const VarDeclarationStmt& other) const;

    [[nodiscard]] const std::shared_ptr<Token>& name() const;
    [[nodiscard]] const ::ikizama::core::common::Type& variableType() const;
    // The type with the classes resolved by the compiler (T34a).
    // T51: the type as written (see FunDeclarationStmt::writtenReturnType()).
    [[nodiscard]] const ::ikizama::core::common::Type& writtenType() const
    {
        return m_writtenType;
    }

    void setVariableType(const ::ikizama::core::common::Type& type) const
    {
        m_variableType = type;
    }
    [[nodiscard]] const std::shared_ptr<Expr>& expr() const;

    [[nodiscard]] bool isConstant() const
    {
        return m_isConstant;
    }

    // Source range of the type annotation, absent when the type is inferred (T16d); set by the parser and not
    // part of the comparison operators.
    [[nodiscard]] const std::optional<::ikizama::core::common::Span>& typeSpan() const
    {
        return m_typeSpan;
    }

    void setTypeSpan(const ::ikizama::core::common::Span& span)
    {
        m_typeSpan = span;
    }

    // T62: `const (q, r) = divmod(7, 2);`: the pattern whose names the declaration gives (name() is then a hidden name,
    // `$tuple`, for the value); part of the comparison.
    void setPattern(Pattern pattern)
    {
        m_pattern = std::move(pattern);
    }
    [[nodiscard]] const std::optional<Pattern>& pattern() const
    {
        return m_pattern;
    }
    // The names that the declaration gives: its name, or the names of its pattern.
    [[nodiscard]] std::vector<std::shared_ptr<Token>> names() const
    {
        return m_pattern ? m_pattern->names() : std::vector<std::shared_ptr<Token>>{name()};
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    explicit VarDeclarationStmt() = delete;

    std::optional<::ikizama::core::common::Span> m_typeSpan;
    std::optional<Pattern> m_pattern;

    std::shared_ptr<Token> m_name;
    mutable ::ikizama::core::common::Type m_variableType;
    ::ikizama::core::common::Type m_writtenType;
    std::shared_ptr<Expr> m_expr;
    bool m_isConstant = false;
};

class BlockStmt : public Stmt
{
public:
    // closingBrace is only used for source positions (it is ignored by the comparison operators).
    explicit BlockStmt(const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements,
                       const std::shared_ptr<Token>& closingBrace = nullptr);
    virtual ~BlockStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;
    [[nodiscard]] bool operator==(const BlockStmt& other) const;
    [[nodiscard]] bool operator!=(const BlockStmt& other) const;

    [[nodiscard]] const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements() const;
    [[nodiscard]] const std::shared_ptr<Token>& closingBrace() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    explicit BlockStmt() = delete;

    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> m_statements;
    std::shared_ptr<Token> m_closingBrace;
};

class IfStmt : public Stmt
{
public:
    typedef std::pair<std::shared_ptr<Expr>, std::shared_ptr<Stmt>> IfBranchType;
    typedef std::vector<IfBranchType> IfBranchesType;
    typedef std::shared_ptr<IfBranchesType> IfBranchesPtrType;
    typedef Stmt ElseBranchType;
    typedef std::shared_ptr<ElseBranchType> ElseBranchPtrType;

    explicit IfStmt(const IfBranchesPtrType& ifBranches, const ElseBranchPtrType& elseBranch);
    virtual ~IfStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;
    [[nodiscard]] bool operator==(const IfStmt& other) const;
    [[nodiscard]] bool operator!=(const IfStmt& other) const;

    [[nodiscard]] const IfBranchesPtrType& ifBranches() const;
    [[nodiscard]] const ElseBranchPtrType& elseBranch() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    explicit IfStmt() = delete;

    IfBranchesPtrType m_ifBranches;
    ElseBranchPtrType m_elseBranch;
};

class WhileStmt : public Stmt
{
public:
    explicit WhileStmt(const std::shared_ptr<Expr>& condition,
                       const std::shared_ptr<Stmt>& body,
                       const std::shared_ptr<Stmt>& elseBranch);
    virtual ~WhileStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;
    [[nodiscard]] bool operator==(const WhileStmt& other) const;
    [[nodiscard]] bool operator!=(const WhileStmt& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& condition() const;
    [[nodiscard]] const std::shared_ptr<Stmt>& body() const;
    [[nodiscard]] const std::shared_ptr<Stmt>& elseBranch() const;

    // The label of the loop (`@outer: while ...`, T37), nullptr without one. Part of the comparison (by name).
    void setLabel(const std::shared_ptr<Token>& label);
    [[nodiscard]] const std::shared_ptr<Token>& label() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    explicit WhileStmt() = delete;

    std::shared_ptr<Expr> m_condition;
    std::shared_ptr<Stmt> m_body;
    std::shared_ptr<Stmt> m_elseBranch;
    std::shared_ptr<Token> m_label;
};

class ForStmt : public Stmt
{
public:
    explicit ForStmt(const std::shared_ptr<Stmt>& initializer,
                     const std::shared_ptr<Expr>& condition,
                     const std::shared_ptr<Expr>& increment,
                     const std::shared_ptr<Stmt>& body,
                     const std::shared_ptr<Stmt>& elseBranch);
    virtual ~ForStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;
    [[nodiscard]] bool operator==(const ForStmt& other) const;
    [[nodiscard]] bool operator!=(const ForStmt& other) const;

    [[nodiscard]] const std::shared_ptr<Stmt>& initializer() const;
    [[nodiscard]] const std::shared_ptr<Expr>& condition() const;
    [[nodiscard]] const std::shared_ptr<Expr>& increment() const;
    [[nodiscard]] const std::shared_ptr<Stmt>& body() const;
    [[nodiscard]] const std::shared_ptr<Stmt>& elseBranch() const;

    // The label of the loop (`@outer: while ...`, T37), nullptr without one. Part of the comparison (by name).
    void setLabel(const std::shared_ptr<Token>& label);
    [[nodiscard]] const std::shared_ptr<Token>& label() const;

    // T35a: `for (x in container)` or `for (a, b in container)`: the variables and the container; no initializer,
    // condition or increment.
    // T62: a variable can be a pattern (`for ((k, v) in pairs)`): its token is then a hidden name (`$element`).
    void setIn(std::vector<std::shared_ptr<Token>> variables,
               const std::shared_ptr<Expr>& iterable,
               std::vector<std::optional<Pattern>> patterns = {})
    {
        m_variables = std::move(variables);
        m_iterable = iterable;
        m_patterns = std::move(patterns);
        m_patterns.resize(m_variables.size());
    }
    [[nodiscard]] const std::vector<std::optional<Pattern>>& patterns() const
    {
        return m_patterns;
    }
    // The names of the variables of the loop (T62: the names of the patterns).
    [[nodiscard]] std::vector<std::shared_ptr<Token>> variableNames() const
    {
        std::vector<std::shared_ptr<Token>> names;

        for (std::size_t i = 0; i < m_variables.size(); ++i) {
            if (i < m_patterns.size() && m_patterns[i]) {
                const auto inner = m_patterns[i]->names();
                names.insert(names.end(), inner.begin(), inner.end());
            }
            else {
                names.push_back(m_variables[i]);
            }
        }

        return names;
    }
    [[nodiscard]] bool isForIn() const
    {
        return m_iterable != nullptr;
    }
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& variables() const
    {
        return m_variables;
    }
    [[nodiscard]] const std::shared_ptr<Expr>& iterable() const
    {
        return m_iterable;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    explicit ForStmt() = delete;

    std::vector<std::shared_ptr<Token>> m_variables;
    std::vector<std::optional<Pattern>> m_patterns;
    std::shared_ptr<Expr> m_iterable;

    std::shared_ptr<Stmt> m_initializer;
    std::shared_ptr<Expr> m_condition;
    std::shared_ptr<Expr> m_increment;
    std::shared_ptr<Stmt> m_body;
    std::shared_ptr<Stmt> m_elseBranch;
    std::shared_ptr<Token> m_label;
};

class ReturnStmt : public Stmt
{
public:
    // keyword is only used for source positions (it is ignored by the comparison operators).
    explicit ReturnStmt(const std::shared_ptr<Expr>& value, const std::shared_ptr<Token>& keyword = nullptr);
    virtual ~ReturnStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;
    [[nodiscard]] bool operator==(const ReturnStmt& other) const;
    [[nodiscard]] bool operator!=(const ReturnStmt& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& value() const;
    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    explicit ReturnStmt() = delete;

    std::shared_ptr<Expr> m_value;
    std::shared_ptr<Token> m_keyword;
};

// `break;` (type Break) or `continue;` (type Continue), always inside a loop of the same function (the parser
// reports E0106 otherwise), possibly with the label of an enclosing loop (`break @outer;`, T37: the parser checks
// that the label exists).
class LoopControlStmt : public Stmt
{
public:
    // keyword is only used for source positions (it is ignored by the comparison operators), the label by name.
    explicit LoopControlStmt(Stmt::Type type,
                             const std::shared_ptr<Token>& keyword = nullptr,
                             const std::shared_ptr<Token>& label = nullptr);
    virtual ~LoopControlStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] bool isBreak() const;
    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;
    // nullptr: the innermost loop.
    [[nodiscard]] const std::shared_ptr<Token>& label() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Token> m_label;
};

// `namespace name { members }` (T25): only at the top level or in another namespace; the members are
// declarations (fun, var, const, namespace).
class NamespaceStmt : public Stmt
{
public:
    explicit NamespaceStmt(const std::shared_ptr<Token>& name,
                           const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& members);
    virtual ~NamespaceStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& name() const;
    [[nodiscard]] const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& members() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_name;
    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> m_members;
};

// `import "path.iki" (as name)?;` (T26) or `import name (as name)?;` (a library, T27), only at the beginning of a file.
class ImportStmt : public Stmt
{
public:
    // path: the string token (its lexeme is the path, without quotes) or, for a library, the identifier token of its
    // name; alias: nullptr without `as`.
    explicit ImportStmt(const std::shared_ptr<Token>& keyword,
                        const std::shared_ptr<Token>& path,
                        const std::shared_ptr<Token>& alias);
    virtual ~ImportStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;
    [[nodiscard]] const std::shared_ptr<Token>& path() const;
    [[nodiscard]] const std::shared_ptr<Token>& alias() const;
    // `import io;`: a library (a native module of T27), not a file.
    [[nodiscard]] bool isLibrary() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Token> m_path;
    std::shared_ptr<Token> m_alias;
};

// `use a::b (as name)?;` (T27): declares name (by default the last part of the path, `b`) as another name of a member
// of a namespace, of an imported module or of a library. Only at the top level of a file or in a namespace.
class UseStmt : public Stmt
{
public:
    // path: the qualified name (one identifier token, T25); alias: nullptr without `as`.
    explicit UseStmt(const std::shared_ptr<Token>& keyword,
                     const std::shared_ptr<Token>& path,
                     const std::shared_ptr<Token>& alias);
    virtual ~UseStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;
    [[nodiscard]] const std::shared_ptr<Token>& path() const;
    [[nodiscard]] const std::shared_ptr<Token>& alias() const;
    // The declared name: the alias, or a token with the last part of the path (and its span).
    [[nodiscard]] const std::shared_ptr<Token>& name() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Token> m_path;
    std::shared_ptr<Token> m_alias;
    std::shared_ptr<Token> m_name;
};

// `typename Name = type;` (T30): an alias, another name of a type. At the top level, in a namespace (hoisted like the
// classes: usable before the declaration) or in a block (from the start of the block).
class TypeAliasStmt : public Stmt
{
public:
    explicit TypeAliasStmt(const std::shared_ptr<Token>& keyword,
                           const std::shared_ptr<Token>& name,
                           const ::ikizama::core::common::Type& writtenType,
                           const ::ikizama::core::common::Span& typeSpan);
    virtual ~TypeAliasStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;
    [[nodiscard]] const std::shared_ptr<Token>& name() const;
    // The type as written (classes and aliases not resolved: the compiler resolves it).
    [[nodiscard]] const ::ikizama::core::common::Type& writtenType() const;
    [[nodiscard]] const ::ikizama::core::common::Span& typeSpan() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Token> m_name;
    ::ikizama::core::common::Type m_writtenType;
    ::ikizama::core::common::Span m_typeSpan;
};

// `enum Color { Red, Green = 5, Blue }` (T31), only at the top level of a file or in a namespace. A value without `=` is
// the previous one plus 1 (the first one is 0).
class EnumStmt : public Stmt
{
public:
    // T64: a field of a variant with data, by position (`Circle(real)`: no name) or by name (`Rect { width: real }`).
    struct Field
    {
        // nullptr for a field by position.
        std::shared_ptr<Token> name;
        // As written (Type::named() for the names of classes, enums and aliases), resolved by the compiler.
        ::ikizama::core::common::Type type;
        ::ikizama::core::common::Span typeSpan;
        // T51: the names of classes in the type.
        std::vector<std::shared_ptr<Token>> typeNames;
    };

    // T64: how the data of a value is written: none (a plain value, or a variant without data), by position, by name.
    enum class Data {
        None,
        Positional,
        Named
    };

    struct Member
    {
        std::shared_ptr<Token> name;
        // Written with `= value`.
        std::optional<ikiint64_t> value;
        std::optional<::ikizama::core::common::Span> valueSpan;
        // T34b.
        Attributes attributes;
        // T64: the fields of a variant with data, and the `(` or `{` that opens them.
        Data data = Data::None;
        std::vector<Field> fields;
        std::shared_ptr<Token> open;
    };

    explicit EnumStmt(const std::shared_ptr<Token>& keyword,
                      const std::shared_ptr<Token>& name,
                      std::vector<Member> members,
                      const std::shared_ptr<Token>& closingBrace);
    virtual ~EnumStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;
    [[nodiscard]] const std::shared_ptr<Token>& name() const;
    [[nodiscard]] const std::vector<Member>& members() const;
    // T64: whether a value has data (an enum with data: every value is a variant, with or without data).
    [[nodiscard]] bool hasData() const;
    // T35: the type parameters of a generic enum (`enum Option<T>`), as written.
    [[nodiscard]] const std::vector<FunDeclarationStmt::TypeParameter>& typeParameters() const
    {
        return m_typeParameters;
    }
    void setTypeParameters(std::vector<FunDeclarationStmt::TypeParameter> parameters)
    {
        m_typeParameters = std::move(parameters);
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Token> m_name;
    std::vector<Member> m_members;
    std::shared_ptr<Token> m_closingBrace;
    std::vector<FunDeclarationStmt::TypeParameter> m_typeParameters;
};

// `class Name { fields and methods }` (T34a), only at the top level of a file or in a namespace.
class ClassStmt : public Stmt
{
public:
    struct Field
    {
        std::shared_ptr<Token> name;
        // Type::None when not written (inferred from the initializer).
        ::ikizama::core::common::Type type;
        std::optional<::ikizama::core::common::Span> typeSpan;
        // nullptr without `= value`.
        std::shared_ptr<Expr> initializer;
        // T51: the names of classes in the type (Stmt::typeNames()).
        std::vector<std::shared_ptr<Token>> typeNames;
        // T34: `public`, `protected` or `private` (nullptr: private).
        std::shared_ptr<Token> visibility;
        // T34b.
        Attributes attributes;
        // T61: `static var` and `static const` (members of the class, not of its instances: the declaration is the
        // statement as written, compiled like a variable of a namespace), `const` (a field assigned once: by its
        // value or by `init`).
        std::shared_ptr<Token> staticKeyword;
        std::shared_ptr<Token> constKeyword;
        std::shared_ptr<VarDeclarationStmt> declaration;
        // U18: a field of the class of a component: what it holds.
        ::ikizama::core::common::Function::ComponentField component =
            ::ikizama::core::common::Function::ComponentField::None;
        // U18: a signal: the names and the types of its values (the type is their tuple).
        std::vector<std::shared_ptr<Token>> signalParameters;
        // U21: a property `#[input]`.
        bool isInput = false;

        [[nodiscard]] bool isStatic() const
        {
            return staticKeyword != nullptr;
        }
    };

    // T34: `class Circle : Shape`: the base class as written (a class type as written, Type::named()), its span and
    // its names (T51).
    struct Base
    {
        ::ikizama::core::common::Type type;
        ::ikizama::core::common::Span span;
        std::vector<std::shared_ptr<Token>> typeNames;
    };

    explicit ClassStmt(const std::shared_ptr<Token>& name,
                       std::vector<Field> fields,
                       std::vector<std::shared_ptr<FunDeclarationStmt>> methods,
                       const std::shared_ptr<Token>& closingBrace);

    // T34.
    [[nodiscard]] const std::optional<Base>& base() const
    {
        return m_base;
    }
    void setBase(std::optional<Base> base)
    {
        m_base = std::move(base);
    }
    // T35: the type parameters of a generic class (`class Box<T : equatable>`), as written.
    [[nodiscard]] const std::vector<FunDeclarationStmt::TypeParameter>& typeParameters() const
    {
        return m_typeParameters;
    }
    void setTypeParameters(std::vector<FunDeclarationStmt::TypeParameter> parameters)
    {
        m_typeParameters = std::move(parameters);
    }
    // `abstract class`: the keyword (nullptr otherwise).
    [[nodiscard]] const std::shared_ptr<Token>& abstractKeyword() const
    {
        return m_abstract;
    }
    void setAbstractKeyword(const std::shared_ptr<Token>& keyword)
    {
        m_abstract = keyword;
    }
    // U18: the class that the compiler makes of a component (`component Counter : ui::Item { ... }`).
    [[nodiscard]] bool isComponent() const
    {
        return m_component;
    }
    void setComponent()
    {
        m_component = true;
    }
    virtual ~ClassStmt() = default;

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& name() const;
    [[nodiscard]] const std::vector<Field>& fields() const;
    [[nodiscard]] const std::vector<std::shared_ptr<FunDeclarationStmt>>& methods() const;
    [[nodiscard]] const std::shared_ptr<Token>& closingBrace() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_name;
    std::vector<Field> m_fields;
    std::vector<std::shared_ptr<FunDeclarationStmt>> m_methods;
    std::shared_ptr<Token> m_closingBrace;
    std::optional<Base> m_base;
    std::shared_ptr<Token> m_abstract;
    bool m_component = false;
    std::vector<FunDeclarationStmt::TypeParameter> m_typeParameters;
};

// T42: `try { body } catch (name) { handler } finally { cleanup }`, with a catch, a finally or both; the name of the
// catch is optional (`catch { }`). The parser checks that there is at least one of them.
class TryStmt : public Stmt
{
public:
    // The keywords are only used for source positions (they are ignored by the comparison operators).
    explicit TryStmt(const std::shared_ptr<Token>& keyword,
                     const std::shared_ptr<Stmt>& body,
                     const std::shared_ptr<Token>& catchKeyword,
                     const std::shared_ptr<Token>& catchName,
                     const std::shared_ptr<Stmt>& catchBody,
                     const std::shared_ptr<Token>& finallyKeyword,
                     const std::shared_ptr<Stmt>& finallyBody);

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;
    // Blocks.
    [[nodiscard]] const std::shared_ptr<Stmt>& body() const;
    // nullptr without a catch.
    [[nodiscard]] const std::shared_ptr<Token>& catchKeyword() const;
    // nullptr without a catch or without a name.
    [[nodiscard]] const std::shared_ptr<Token>& catchName() const;
    [[nodiscard]] const std::shared_ptr<Stmt>& catchBody() const;
    // nullptr without a finally.
    [[nodiscard]] const std::shared_ptr<Token>& finallyKeyword() const;
    [[nodiscard]] const std::shared_ptr<Stmt>& finallyBody() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Stmt> m_body;
    std::shared_ptr<Token> m_catchKeyword;
    std::shared_ptr<Token> m_catchName;
    std::shared_ptr<Stmt> m_catchBody;
    std::shared_ptr<Token> m_finallyKeyword;
    std::shared_ptr<Stmt> m_finallyBody;
};

// T42: `panic(value);`: stops the program with a runtime error that a `catch` can catch (a string: a new error E0513;
// an `error`: raised again).
class PanicStmt : public Stmt
{
public:
    explicit PanicStmt(const std::shared_ptr<Expr>& value, const std::shared_ptr<Token>& keyword = nullptr);

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Expr>& value() const;
    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Expr> m_value;
    std::shared_ptr<Token> m_keyword;
};

// T43: `yield value;` in a generator function: its next value. `yield* values;` (star: the `*`) gives the values of a
// generator, or the elements of a list, a set or a deque, one by one: the parser makes loop(), `for ($yield in values)
// yield $yield;`, which the compiler compiles in its place (the walkers of the tree see value(), the values).
class YieldStmt : public Stmt
{
public:
    explicit YieldStmt(const std::shared_ptr<Expr>& value,
                       const std::shared_ptr<Token>& keyword,
                       const std::shared_ptr<Token>& star = nullptr,
                       const std::shared_ptr<Stmt>& loop = nullptr);

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Expr>& value() const
    {
        return m_value;
    }
    [[nodiscard]] const std::shared_ptr<Token>& keyword() const
    {
        return m_keyword;
    }
    [[nodiscard]] const std::shared_ptr<Token>& star() const
    {
        return m_star;
    }
    [[nodiscard]] bool isDelegation() const
    {
        return m_star != nullptr;
    }
    [[nodiscard]] const std::shared_ptr<Stmt>& loop() const
    {
        return m_loop;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Expr> m_value;
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Token> m_star;
    std::shared_ptr<Stmt> m_loop;
};

// T32a: `match (subject) { pattern => body, ... }` as a statement: each body is a block or an expression statement.
class MatchStmt : public Stmt
{
public:
    explicit MatchStmt(const std::shared_ptr<Token>& keyword,
                       const std::shared_ptr<Expr>& subject,
                       std::vector<MatchArm> arms,
                       const std::shared_ptr<Token>& closingBrace);

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& keyword() const
    {
        return m_keyword;
    }
    [[nodiscard]] const std::shared_ptr<Expr>& subject() const
    {
        return m_subject;
    }
    [[nodiscard]] const std::vector<MatchArm>& arms() const
    {
        return m_arms;
    }
    [[nodiscard]] const std::shared_ptr<Token>& closingBrace() const
    {
        return m_closingBrace;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Expr> m_subject;
    std::vector<MatchArm> m_arms;
    std::shared_ptr<Token> m_closingBrace;
};

// The name of a label token (`@outer`), empty for nullptr.
[[nodiscard]] ::ikizama::core::common::RawString labelName(const std::shared_ptr<Token>& label);

} // namespace compiler
} // namespace core
} // namespace ikizama
