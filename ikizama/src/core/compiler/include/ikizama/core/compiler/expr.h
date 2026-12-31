#pragma once

#include <ikizama/core/compiler/collectionmethod.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/types.h>
#include <ikizama/core/common/variant.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

class ExprVisitor;
class Expr;
struct OperatorMethod;
class FunDeclarationStmt;
class Stmt;
struct ObjectNode;
} // namespace compiler
namespace common {
struct NativeFunction;
struct NativeProperty;
} // namespace common
namespace compiler {

// Destroys the left spine of a chain node with a loop (see leftSpine()); used by the destructors.
void releaseLeftSpine(std::shared_ptr<Expr>& left);

class Expr
{
public:
    enum class Type {
        BINARY,
        GROUPING,
        LITERAL,
        UNARY,
        VARIABLE,
        ASSIGNMENT,
        LOGICAL,
        CALL,
        // T34a: `object.name` and `object.name = value`.
        GET,
        SET,
        // T35a: `[a, b]`, `{k: v}`, `c[i]`, `c[i] = v`.
        LIST,
        MAP,
        INDEX,
        INDEX_SET,
        // T44a: `$"x = {x:.2}"`.
        INTERPOLATION,
        // T30: `typeof(expr)`.
        TYPEOF,
        // T32: `x is T`.
        IS,
        // T42: `f()?`.
        PROPAGATE,
        // T56: `fun (x : int) : int { ... }`, `(x) => x * 2` and `if (c) a else b`.
        FUNCTION,
        IF,
        // T57: a chain of calls and member accesses with a `?.` (`user?.manager?.name`).
        OPTIONAL_CHAIN,
        // T62: `(a, b)` and `(a, b) = value`.
        TUPLE,
        DESTRUCTURE,
        // T32a: `match (x) { pattern => value, }`.
        MATCH,
        // U18: a step of the code of a component, made by the compiler.
        COMPONENT,
        // T50: where the parser expected an expression and found none (code being typed, `var x = ;`). Only in the
        // trees of programs with syntax errors, which the tools analyze but never run.
        ERROR
    };

    virtual ~Expr() = default;

    [[nodiscard]] virtual bool operator==(const Expr& other) const;
    [[nodiscard]] virtual bool operator!=(const Expr& other) const;

    [[nodiscard]] Type type() const;
    [[nodiscard]] virtual ikisize_t line() const = 0;
    [[nodiscard]] virtual ikisize_t column() const = 0;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const = 0;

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

    // Annotations of the ExpressionAnalyzer (T16a): the static type of the expression and, when it is known
    // at compile time, its value. Set by every analysis of the enclosing root expression; not part of the
    // comparison operators. An analyzed expression without a type has the internal Error type (T16c): it
    // contains an error already reported, and it is compatible with everything so that the error does not
    // cascade.
    [[nodiscard]] const std::optional<::ikizama::core::common::Type>& analyzedType() const
    {
        return m_analyzedType;
    }

    [[nodiscard]] bool isAnalyzed() const
    {
        return m_analyzed;
    }

    [[nodiscard]] bool hasErrorType() const
    {
        return m_analyzed && !m_analyzedType.has_value();
    }

    void setErrorType() const
    {
        m_analyzed = true;
        m_analyzedType.reset();
        m_constantValue.reset();
    }

    [[nodiscard]] const std::optional<::ikizama::core::common::Variant>& constantValue() const
    {
        return m_constantValue;
    }

    void setAnalysis(::ikizama::core::common::Type type, std::optional<::ikizama::core::common::Variant> constant) const
    {
        m_analyzed = true;
        m_analyzedType = std::move(type);
        m_constantValue = std::move(constant);
    }

    // T32b: the type tags that the value takes where it goes (entryTags(): a list, a map or a function that goes into a
    // union with others of its kind), emitted after its code. Set by the analysis of the enclosing expression.
    [[nodiscard]] const std::vector<::ikizama::core::common::Type>& entryTags() const
    {
        return m_entryTags;
    }

    void setEntryTags(std::vector<::ikizama::core::common::Type> tags) const
    {
        m_entryTags = std::move(tags);
    }

    // U18: the expression that stands for this one, made by the analysis (`count` in a component is `this.count`); its
    // code is emitted instead. nullptr for the others.
    [[nodiscard]] const std::shared_ptr<Expr>& replacement() const
    {
        return m_replacement;
    }
    void setReplacement(std::shared_ptr<Expr> expr) const
    {
        m_replacement = std::move(expr);
    }

    // Recursion depth needed to walk the expression (1 for a leaf), computed by the parser to reject
    // expressions too deep for the recursive analyzer and compiler. Like the height of the tree, except that
    // the left operand of a chain node does not add a level when it is a chain node too, because chains are
    // walked with a loop (see leftSpine()). Not part of the comparison operators.
    [[nodiscard]] int depth() const
    {
        return m_depth;
    }

    void setDepth(int depth)
    {
        m_depth = depth;
    }

protected:
    explicit Expr() = delete;
    explicit Expr(Type type);

private:
    Type m_type;
    ::ikizama::core::common::Span m_span;
    int m_depth = 1;
    mutable bool m_analyzed = false;
    mutable std::optional<::ikizama::core::common::Type> m_analyzedType;
    mutable std::optional<::ikizama::core::common::Variant> m_constantValue;
    mutable std::vector<::ikizama::core::common::Type> m_entryTags;
    mutable std::shared_ptr<Expr> m_replacement;
};

class BinaryExpr : public Expr
{
public:
    explicit BinaryExpr(const std::shared_ptr<Expr>& leftExpr,
                        const std::shared_ptr<Expr>& rightExpr,
                        const std::shared_ptr<Token>& operatorToken);
    ~BinaryExpr() override;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;
    [[nodiscard]] bool operator==(const BinaryExpr& other) const;
    [[nodiscard]] bool operator!=(const BinaryExpr& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& leftExpr() const;
    [[nodiscard]] const std::shared_ptr<Expr>& rightExpr() const;
    [[nodiscard]] const std::shared_ptr<Token>& operatorToken() const;

    // T34d: an arithmetic operator applied by the method of a class, chosen by the analysis from the static types
    // (each analysis sets it again); nullptr for the other operators.
    [[nodiscard]] const std::shared_ptr<const OperatorMethod>& operatorMethod() const
    {
        return m_operatorMethod;
    }
    void setOperatorMethod(std::shared_ptr<const OperatorMethod> method) const
    {
        m_operatorMethod = std::move(method);
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    explicit BinaryExpr() = delete;
    friend void releaseLeftSpine(std::shared_ptr<Expr>& left);

    std::shared_ptr<Expr> m_leftExpr;
    std::shared_ptr<Expr> m_rightExpr;
    std::shared_ptr<Token> m_operatorToken;
    mutable std::shared_ptr<const OperatorMethod> m_operatorMethod;
};

class GroupingExpr : public Expr
{
public:
    explicit GroupingExpr(const std::shared_ptr<Expr>& expr);
    virtual ~GroupingExpr() = default;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;
    [[nodiscard]] bool operator==(const GroupingExpr& other) const;
    [[nodiscard]] bool operator!=(const GroupingExpr& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& expr() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    explicit GroupingExpr() = delete;
    std::shared_ptr<Expr> m_expr;
};

class LiteralExpr : public Expr
{
public:
    explicit LiteralExpr(const std::shared_ptr<Token>& literal);
    virtual ~LiteralExpr() = default;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;
    [[nodiscard]] bool operator==(const LiteralExpr& other) const;
    [[nodiscard]] bool operator!=(const LiteralExpr& other) const;

    [[nodiscard]] const std::shared_ptr<Token>& literal() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    explicit LiteralExpr() = delete;
    std::shared_ptr<Token> m_literal;
};

class UnaryExpr : public Expr
{
public:
    explicit UnaryExpr(const std::shared_ptr<Expr>& rightExpr, const std::shared_ptr<Token>& operatorToken);
    virtual ~UnaryExpr() = default;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;
    [[nodiscard]] bool operator==(const UnaryExpr& other) const;
    [[nodiscard]] bool operator!=(const UnaryExpr& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& rightExpr() const;
    [[nodiscard]] const std::shared_ptr<Token>& operatorToken() const;

    // T34d: an arithmetic operator applied by the method of a class, chosen by the analysis from the static types
    // (each analysis sets it again); nullptr for the other operators.
    [[nodiscard]] const std::shared_ptr<const OperatorMethod>& operatorMethod() const
    {
        return m_operatorMethod;
    }
    void setOperatorMethod(std::shared_ptr<const OperatorMethod> method) const
    {
        m_operatorMethod = std::move(method);
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    explicit UnaryExpr() = delete;

    std::shared_ptr<Expr> m_rightExpr;
    std::shared_ptr<Token> m_operatorToken;
    mutable std::shared_ptr<const OperatorMethod> m_operatorMethod;
};

class VariableExpr : public Expr
{
public:
    explicit VariableExpr(const std::shared_ptr<Token>& name);
    virtual ~VariableExpr() = default;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;
    [[nodiscard]] bool operator==(const VariableExpr& other) const;
    [[nodiscard]] bool operator!=(const VariableExpr& other) const;

    [[nodiscard]] const std::shared_ptr<Token>& name() const;

    // U23: a name of the compiler: the object of a followed element (Symbol::followedType) itself, not what it holds.
    [[nodiscard]] bool isHolder() const
    {
        return m_holder;
    }
    void setHolder()
    {
        m_holder = true;
    }

    // Set by the analysis when the name is a function of a library (T27): the chosen overload, whose value the
    // compiler emits as a constant.
    [[nodiscard]] const ::ikizama::core::common::NativeFunction* native() const
    {
        return m_native;
    }
    void setNative(const ::ikizama::core::common::NativeFunction* native) const
    {
        m_native = native;
    }

    // Set by the analysis when the name is a class called to create an instance (T34a): its unique name.
    [[nodiscard]] const ::ikizama::core::common::RawString& constructedClass() const
    {
        return m_constructedClass;
    }
    void setConstructedClass(const ::ikizama::core::common::RawString& classId) const
    {
        m_constructedClass = classId;
    }

    // T31: set by the analysis when the name is a function of an enum that is called (`Color::values()`): the unique
    // name of the enum (empty otherwise) and whether it is `fromInt` (else `values`).
    [[nodiscard]] const ::ikizama::core::common::RawString& enumFunctionOf() const
    {
        return m_enumFunctionOf;
    }
    [[nodiscard]] bool isFromInt() const
    {
        return m_fromInt;
    }
    void setEnumFunction(const ::ikizama::core::common::RawString& enumId, bool fromInt) const
    {
        m_enumFunctionOf = enumId;
        m_fromInt = fromInt;
    }

    // T64: set by the analysis when the name is a variant of an enum with data, a value without data or called with
    // its fields (`Shape::Empty`, `Shape::Circle(1.0)`): the unique name of the enum (empty otherwise), the variant.
    [[nodiscard]] const ::ikizama::core::common::RawString& variantOf() const
    {
        return m_variantOf;
    }
    [[nodiscard]] std::size_t variantIndex() const
    {
        return m_variantIndex;
    }
    void setVariant(const ::ikizama::core::common::RawString& enumId, std::size_t index) const
    {
        m_variantOf = enumId;
        m_variantIndex = index;
    }

    // T42: set by the analysis when the name is the built-in `error` called to make an error (`error("message")`, no
    // other declaration of the name being visible).
    [[nodiscard]] bool isErrorConstructor() const
    {
        return m_errorConstructor;
    }
    void setErrorConstructor(bool value) const
    {
        m_errorConstructor = value;
    }

    // T44e: set by the analysis when the name is the built-in `range` (`range(0, 10)`, no other declaration of the name
    // being visible).
    [[nodiscard]] bool isRange() const
    {
        return m_range;
    }
    void setRange(bool value) const
    {
        m_range = value;
    }

    // T44f: set by the analysis when the name is the built-in `assert` (`assert(x > 0)`, no other declaration of the
    // name being visible).
    [[nodiscard]] bool isAssert() const
    {
        return m_assert;
    }
    void setAssert(bool value) const
    {
        m_assert = value;
    }

    // U17: `self` or `parent` in the tree of objects of a component, set by the parser: the object it names (a node of
    // the same tree); nullptr for any other name.
    [[nodiscard]] const ObjectNode* object() const
    {
        return m_object;
    }
    void setObject(const ObjectNode* object)
    {
        m_object = object;
    }

    // T33: the type arguments written after the name (`first<int>`), set by the parser: the types as written, the
    // span from `<` to `>` and the names of classes in them (for the semantic model). Empty without `<...>`.
    [[nodiscard]] const std::vector<::ikizama::core::common::Type>& typeArguments() const
    {
        return m_typeArguments;
    }
    [[nodiscard]] const std::optional<::ikizama::core::common::Span>& typeArgumentsSpan() const
    {
        return m_typeArgumentsSpan;
    }
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& typeArgumentNames() const
    {
        return m_typeArgumentNames;
    }
    void setTypeArguments(std::vector<::ikizama::core::common::Type> types,
                          const ::ikizama::core::common::Span& span,
                          std::vector<std::shared_ptr<Token>> names)
    {
        m_typeArguments = std::move(types);
        m_typeArgumentsSpan = span;
        m_typeArgumentNames = std::move(names);
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    explicit VariableExpr() = delete;
    std::vector<::ikizama::core::common::Type> m_typeArguments;
    std::optional<::ikizama::core::common::Span> m_typeArgumentsSpan;
    std::vector<std::shared_ptr<Token>> m_typeArgumentNames;
    std::shared_ptr<Token> m_name;
    const ObjectNode* m_object = nullptr;
    mutable const ::ikizama::core::common::NativeFunction* m_native = nullptr;
    bool m_holder = false;
    mutable ::ikizama::core::common::RawString m_constructedClass;
    mutable ::ikizama::core::common::RawString m_enumFunctionOf;
    mutable bool m_fromInt = false;
    mutable bool m_errorConstructor = false;
    mutable bool m_range = false;
    mutable bool m_assert = false;
    mutable ::ikizama::core::common::RawString m_variantOf;
    mutable std::size_t m_variantIndex = 0;
};

// What a member access refers to (T34a), set by the analysis.
struct MemberAccess
{
    enum class Kind {
        None,
        // A field of an instance of a class of the program: its index.
        Field,
        // A method of a class of the program: its declaration (with `this` as first parameter; T34: the one that the
        // class of the static type has, written or inherited) and its index in the table of the methods (the call
        // takes the function from the class of the instance), or, for `super.m`, called directly (virtual false).
        Method,
        // A method of a class of the host.
        NativeMethod,
        // T78a: a property of a class of the host (property: read through its getter, assigned through its setter).
        NativeProperty,
        // T35a: a method of a list or a map (an operation of the Container instruction).
        Container,
        // T31: a method of an enum value (enumId: the enum; enumOperation: the operation of the Enum instruction, T32b:
        // `ToInt` for `toInt()`, which removes the tag of the enum).
        Enum,
        // T42: a field of an error (`e.message`): errorOperation is the operation of the Error instruction.
        ErrorField,
        // T62: an element of a tuple (`t.0`): field is its index.
        TupleElement,
        // T64: a field of a value of a variant of an enum with data (`c.0`, `r.width`): field is its index.
        VariantField,
        // T64: a method of a value of an enum with data: `name()` (the Name operation of the Variant instruction,
        // enumId: the enum) or `toString()` (variantText: the value as text).
        VariantMethod,
        // U18: a signal of a component called with its values (`moved(1, 2)`): field is its index, native the `emit` of
        // its class.
        Signal
    };
    Kind kind = Kind::None;
    // U18: a NativeProperty that is a property of a component: the value of the property object in the field `field` of
    // the instance.
    bool throughField = false;
    // U21: a property `#[input]` written by its component: the hidden function `$input` instead of the setter.
    bool input = false;
    // U18: a Field that never changes (`const`, an object of a component).
    bool constantField = false;
    ::ikizama::core::common::ContainerOperation operation = ::ikizama::core::common::ContainerOperation::Length;
    // T44e: a Container method written by the compiler (operation is then not used alone).
    CollectionMethod collection = CollectionMethod::None;
    std::optional<::ikizama::core::common::EnumOperation> enumOperation;
    ::ikizama::core::common::ErrorOperation errorOperation = ::ikizama::core::common::ErrorOperation::Message;
    ::ikizama::core::common::RawString enumId;
    // T64: `toString()` of a value of an enum with data.
    bool variantText = false;
    ikisize_t field = 0;
    const FunDeclarationStmt* method = nullptr;
    // T34.
    ikisize_t methodIndex = 0;
    bool isVirtual = true;
    const ::ikizama::core::common::NativeFunction* native = nullptr;
    // T78a.
    const ::ikizama::core::common::NativeProperty* property = nullptr;
    // T58: a method of a basic type (`"{0}".format(...)`) whose function has several overloads, chosen by the arguments
    // of the call (then native is the chosen one).
    std::vector<const ::ikizama::core::common::NativeFunction*> overloads;
};

// T34d: an arithmetic operator applied by the method of a class: `a + b` is `a.add(b)`, `2.0 * v` is
// `v.multiplyRight(2.0)` (right: the receiver is the right operand), `-v` is `v.negate()`. member is a Method (virtual,
// from the table of the class of the receiver) or a NativeMethod (a class of the host).
struct OperatorMethod
{
    MemberAccess member;
    bool right = false;
};

// `object.name` (T34a): a field, or a method used as a value (bound to the instance) or called.
class GetExpr : public Expr
{
public:
    explicit GetExpr(const std::shared_ptr<Expr>& object, const std::shared_ptr<Token>& name);
    virtual ~GetExpr() = default;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Expr>& object() const;
    [[nodiscard]] const std::shared_ptr<Token>& name() const;

    [[nodiscard]] const MemberAccess& member() const
    {
        return m_member;
    }
    void setMember(const MemberAccess& member) const
    {
        m_member = member;
    }

    // T34: `super.name`: the keyword (nullptr otherwise). The object is then `this` (a VariableExpr made by the parser
    // at the keyword): the member is the one of the base class, called directly.
    [[nodiscard]] const std::shared_ptr<Token>& superKeyword() const
    {
        return m_super;
    }
    void setSuperKeyword(const std::shared_ptr<Token>& keyword)
    {
        m_super = keyword;
    }
    // T34: set by the compiler on the `super.init(...)` of a constructor where it is allowed (each compilation).
    [[nodiscard]] bool isAllowedSuperInit() const
    {
        return m_allowedSuperInit;
    }
    void setAllowedSuperInit(bool allowed) const
    {
        m_allowedSuperInit = allowed;
    }

    // T35: the type arguments of a generic method written after its name (`box.map<string>(f)`), as for
    // VariableExpr::typeArguments(). Empty without `<...>`.
    [[nodiscard]] const std::vector<::ikizama::core::common::Type>& typeArguments() const
    {
        return m_typeArguments;
    }
    [[nodiscard]] const std::optional<::ikizama::core::common::Span>& typeArgumentsSpan() const
    {
        return m_typeArgumentsSpan;
    }
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& typeArgumentNames() const
    {
        return m_typeArgumentNames;
    }
    void setTypeArguments(std::vector<::ikizama::core::common::Type> types,
                          const ::ikizama::core::common::Span& span,
                          std::vector<std::shared_ptr<Token>> names)
    {
        m_typeArguments = std::move(types);
        m_typeArgumentsSpan = span;
        m_typeArgumentNames = std::move(names);
    }

    // U15: made by the compiler: a property of a component read as its object, the ui::Property in its field
    // (`target: phase;`), not as its value.
    [[nodiscard]] bool readsPropertyObject() const
    {
        return m_propertyObject;
    }
    void setReadsPropertyObject()
    {
        m_propertyObject = true;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Expr> m_object;
    std::shared_ptr<Token> m_name;
    std::shared_ptr<Token> m_super;
    bool m_propertyObject = false;
    mutable MemberAccess m_member;
    mutable bool m_allowedSuperInit = false;
    std::vector<::ikizama::core::common::Type> m_typeArguments;
    std::optional<::ikizama::core::common::Span> m_typeArgumentsSpan;
    std::vector<std::shared_ptr<Token>> m_typeArgumentNames;
};

// `object.name = value` (T34a): assignment of a field.
class SetExpr : public Expr
{
public:
    explicit SetExpr(const std::shared_ptr<Expr>& object,
                     const std::shared_ptr<Token>& name,
                     const std::shared_ptr<Expr>& value);
    virtual ~SetExpr() = default;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Expr>& object() const;
    [[nodiscard]] const std::shared_ptr<Token>& name() const;
    [[nodiscard]] const std::shared_ptr<Expr>& value() const;

    [[nodiscard]] const MemberAccess& member() const
    {
        return m_member;
    }
    void setMember(const MemberAccess& member) const
    {
        m_member = member;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

    // T41: a compound assignment (`p.x += v`, `c[i] += v`): the value is the operator applied to the member or element
    // (a node whose object, and index, are the ones of this node, evaluated once by the compiler).
    [[nodiscard]] bool isCompound() const
    {
        return m_compound;
    }
    void setCompound(bool compound)
    {
        m_compound = compound;
    }

private:
    std::shared_ptr<Expr> m_object;
    std::shared_ptr<Token> m_name;
    std::shared_ptr<Expr> m_value;
    mutable MemberAccess m_member;
    bool m_compound = false;
};

class AssignmentExpr : public Expr
{
public:
    explicit AssignmentExpr(const std::shared_ptr<Expr>& value, const std::shared_ptr<Token>& name);
    virtual ~AssignmentExpr() = default;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;
    [[nodiscard]] bool operator==(const AssignmentExpr& other) const;
    [[nodiscard]] bool operator!=(const AssignmentExpr& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& value() const;
    [[nodiscard]] const std::shared_ptr<Token>& name() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    explicit AssignmentExpr() = delete;

    std::shared_ptr<Expr> m_value;
    std::shared_ptr<Token> m_name;
};

class LogicalExpr : public Expr
{
public:
    explicit LogicalExpr(const std::shared_ptr<Expr>& leftExpr,
                         const std::shared_ptr<Expr>& rightExpr,
                         const std::shared_ptr<Token>& operatorToken);
    ~LogicalExpr() override;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;
    [[nodiscard]] bool operator==(const LogicalExpr& other) const;
    [[nodiscard]] bool operator!=(const LogicalExpr& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& leftExpr() const;
    [[nodiscard]] const std::shared_ptr<Expr>& rightExpr() const;
    [[nodiscard]] const std::shared_ptr<Token>& operatorToken() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    explicit LogicalExpr() = delete;
    friend void releaseLeftSpine(std::shared_ptr<Expr>& left);

    std::shared_ptr<Expr> m_leftExpr;
    std::shared_ptr<Expr> m_rightExpr;
    std::shared_ptr<Token> m_operatorToken;
};

class CallExpr : public Expr
{
public:
    typedef std::vector<std::shared_ptr<Expr>> ArgumentsType;
    typedef std::shared_ptr<ArgumentsType> ArgumentsPtrType;

    explicit CallExpr(const std::shared_ptr<Expr>& callee,
                      const std::shared_ptr<Token>& paren,
                      const ArgumentsPtrType& arguments);
    virtual ~CallExpr() = default;

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;
    [[nodiscard]] bool operator==(const CallExpr& other) const;
    [[nodiscard]] bool operator!=(const CallExpr& other) const;

    [[nodiscard]] const std::shared_ptr<Expr>& callee() const;
    [[nodiscard]] const std::shared_ptr<Token>& paren() const;
    [[nodiscard]] const ArgumentsPtrType& arguments() const;

    // T63: the names of the arguments (`greet("Hana", greeting: "yo")`), set by the parser: one per argument, null for
    // a positional one (empty when no argument has a name). The named ones come after the positional ones.
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& argumentNames() const
    {
        return m_argumentNames;
    }
    void setArgumentNames(std::vector<std::shared_ptr<Token>> names)
    {
        m_argumentNames = std::move(names);
    }
    [[nodiscard]] const std::shared_ptr<Token>& argumentName(std::size_t argument) const
    {
        static const std::shared_ptr<Token> none;
        return argument < m_argumentNames.size() ? m_argumentNames[argument] : none;
    }
    [[nodiscard]] bool hasNamedArguments() const
    {
        for (const auto& name : m_argumentNames) {
            if (name) {
                return true;
            }
        }

        return false;
    }

    // T63, set by the analysis: for each parameter of the called function (without `this` for a method), the index of
    // the argument that gives it, or NO_ARGUMENT when the default value is used; empty when the arguments are the
    // parameters in order (no name, none left out).
    static constexpr int NO_ARGUMENT = -1;
    [[nodiscard]] const std::vector<int>& parameterArguments() const
    {
        return m_parameterArguments;
    }
    void setParameterArguments(std::vector<int> arguments) const
    {
        m_parameterArguments = std::move(arguments);
    }

    // U18: an object of the tree of a component, made by the compiler: its `onCompleted` waits for the whole tree.
    [[nodiscard]] bool isInTree() const
    {
        return m_inTree;
    }
    void setInTree()
    {
        m_inTree = true;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;

    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    explicit CallExpr() = delete;

    std::shared_ptr<Expr> m_callee;
    std::shared_ptr<Token> m_paren;
    ArgumentsPtrType m_arguments;
    std::vector<std::shared_ptr<Token>> m_argumentNames;
    mutable std::vector<int> m_parameterArguments;
    bool m_inTree = false;
};

// T62: the left side of a destructuring (`const (q, r) = ...`, `for ((k, v) in ...)`, `(a, b) = ...`): a name (`_`
// ignores the value) or a tuple of patterns.
struct Pattern
{
    // A name (a leaf), or nullptr for a tuple.
    std::shared_ptr<Token> name;
    // The `(` of a tuple.
    std::shared_ptr<Token> paren;
    std::vector<Pattern> elements;
    ::ikizama::core::common::Span span;

    [[nodiscard]] bool isTuple() const
    {
        return !name;
    }
    // `_`.
    [[nodiscard]] bool isIgnored() const;
    // The names that the pattern gives (not `_`), in order.
    [[nodiscard]] std::vector<std::shared_ptr<Token>> names() const;
    // The pattern as written, `(a, (b, _))` (for the messages).
    [[nodiscard]] std::string shape() const;
    [[nodiscard]] bool operator==(const Pattern& other) const;
};

// `[a, b, c]` (T35a): a new list.
class ListExpr : public Expr
{
public:
    explicit ListExpr(const std::shared_ptr<Token>& bracket, std::vector<std::shared_ptr<Expr>> elements);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& bracket() const;
    [[nodiscard]] const std::vector<std::shared_ptr<Expr>>& elements() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_bracket;
    std::vector<std::shared_ptr<Expr>> m_elements;
};

// T62: `(a, b)`, a new tuple (at least two elements).
class TupleExpr : public Expr
{
public:
    explicit TupleExpr(const std::shared_ptr<Token>& paren, std::vector<std::shared_ptr<Expr>> elements);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& paren() const;
    [[nodiscard]] const std::vector<std::shared_ptr<Expr>>& elements() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_paren;
    std::vector<std::shared_ptr<Expr>> m_elements;
};

// T62: `(a, b) = value`: the variables of the pattern (existing ones; `_` ignores an element) take the elements of the
// tuple value, which is the value of the expression.
class DestructureExpr : public Expr
{
public:
    explicit DestructureExpr(Pattern target, const std::shared_ptr<Token>& equals, const std::shared_ptr<Expr>& value);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const Pattern& target() const;
    [[nodiscard]] const std::shared_ptr<Token>& equals() const;
    [[nodiscard]] const std::shared_ptr<Expr>& value() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    Pattern m_target;
    std::shared_ptr<Token> m_equals;
    std::shared_ptr<Expr> m_value;
};

// `{k1: v1, k2: v2}` (T35a): a new map.
class MapExpr : public Expr
{
public:
    using Entry = std::pair<std::shared_ptr<Expr>, std::shared_ptr<Expr>>;

    explicit MapExpr(const std::shared_ptr<Token>& brace, std::vector<Entry> entries);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& brace() const;
    // T35: also a set, `{1, 2}`: its entries have no value (`{}` is a map, or an empty set where one is expected).
    [[nodiscard]] const std::vector<Entry>& entries() const;
    [[nodiscard]] bool isSet() const
    {
        return !m_entries.empty() && !m_entries.front().second;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_brace;
    std::vector<Entry> m_entries;
};

// `container[index]` (T35a), and with a value `container[index] = value`.
class IndexExpr : public Expr
{
public:
    // value: nullptr for a read.
    explicit IndexExpr(const std::shared_ptr<Expr>& object,
                       const std::shared_ptr<Token>& bracket,
                       const std::shared_ptr<Expr>& index,
                       const std::shared_ptr<Expr>& value = nullptr);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Expr>& object() const;
    [[nodiscard]] const std::shared_ptr<Token>& bracket() const;
    [[nodiscard]] const std::shared_ptr<Expr>& index() const;
    [[nodiscard]] const std::shared_ptr<Expr>& value() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

    // T41: a compound assignment (`p.x += v`, `c[i] += v`): the value is the operator applied to the member or element
    // (a node whose object, and index, are the ones of this node, evaluated once by the compiler).
    [[nodiscard]] bool isCompound() const
    {
        return m_compound;
    }
    void setCompound(bool compound)
    {
        m_compound = compound;
    }

private:
    std::shared_ptr<Expr> m_object;
    std::shared_ptr<Token> m_bracket;
    std::shared_ptr<Expr> m_index;
    std::shared_ptr<Expr> m_value;
    bool m_compound = false;
};

// T44a: an interpolated string, `$"{name} has {hp:>3} HP"`: texts and placeholders alternate, starting and ending with a
// text (texts().size() == placeholders().size() + 1; the texts can be empty).
class InterpolationExpr : public Expr
{
public:
    struct Placeholder
    {
        std::shared_ptr<Expr> value;
        // The FORMAT_SPEC token (its lexeme is the text after `:`), or nullptr.
        std::shared_ptr<Token> spec;
    };

    explicit InterpolationExpr(const std::shared_ptr<Token>& start,
                               std::vector<::ikizama::core::common::RawString> texts,
                               std::vector<Placeholder> placeholders);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    // The INTERPOLATION_START token.
    [[nodiscard]] const std::shared_ptr<Token>& start() const;
    [[nodiscard]] const std::vector<::ikizama::core::common::RawString>& texts() const;
    [[nodiscard]] const std::vector<Placeholder>& placeholders() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_start;
    std::vector<::ikizama::core::common::RawString> m_texts;
    std::vector<Placeholder> m_placeholders;
};

// T30: `typeof(expr)`, the type of the expression as a string ("int", "list<string>", "(int) -> none"), known to the
// compiler: a constant, the expression is not evaluated (like `sizeof` in C).
class TypeofExpr : public Expr
{
public:
    explicit TypeofExpr(const std::shared_ptr<Token>& keyword, const std::shared_ptr<Expr>& operand);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;
    [[nodiscard]] const std::shared_ptr<Expr>& operand() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Expr> m_operand;
};

// T32: `operand is T`, whether the value of the operand (of a union type) is of the type T, a member of the union.
class IsExpr : public Expr
{
public:
    explicit IsExpr(const std::shared_ptr<Expr>& operand,
                    const std::shared_ptr<Token>& keyword,
                    const ::ikizama::core::common::Type& writtenType,
                    const ::ikizama::core::common::Span& typeSpan,
                    std::vector<std::shared_ptr<Token>> typeNames);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Expr>& operand() const;
    [[nodiscard]] const std::shared_ptr<Token>& keyword() const;
    // The type as written (classes, enums and aliases are resolved by the analysis: testedType()).
    [[nodiscard]] const ::ikizama::core::common::Type& writtenType() const;
    [[nodiscard]] const ::ikizama::core::common::Span& typeSpan() const;
    // The names of classes, enums and aliases in the type (for the semantic model).
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& typeNames() const;

    // Set by the analysis: the type resolved.
    [[nodiscard]] const std::optional<::ikizama::core::common::Type>& testedType() const
    {
        return m_testedType;
    }
    void setTestedType(std::optional<::ikizama::core::common::Type> type) const
    {
        m_testedType = std::move(type);
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Expr> m_operand;
    std::shared_ptr<Token> m_keyword;
    ::ikizama::core::common::Type m_writtenType;
    ::ikizama::core::common::Span m_typeSpan;
    std::vector<std::shared_ptr<Token>> m_typeNames;
    mutable std::optional<::ikizama::core::common::Type> m_testedType;
};

// T42: `operand?`: when the value of the operand (of a type `T | error`) is an error, the function returns it (the
// script panics with it); otherwise the value, of type `T`.
class PropagateExpr : public Expr
{
public:
    explicit PropagateExpr(const std::shared_ptr<Expr>& operand, const std::shared_ptr<Token>& question);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Expr>& operand() const;
    [[nodiscard]] const std::shared_ptr<Token>& question() const;

    // T57: `x?.m`, a `?` followed by a `.` (set by the parser), inside an OptionalChainExpr: by the type of x, the
    // propagation of its error (T42) or, when x can be `none`, the optional chaining (isChaining(), set by every
    // analysis): `none` ends the chain with `none`, another value goes on with it.
    [[nodiscard]] bool isChainable() const
    {
        return m_chainable;
    }
    void setChainable(bool chainable)
    {
        m_chainable = chainable;
    }
    [[nodiscard]] bool isChaining() const
    {
        return m_chaining;
    }
    void setChaining(bool chaining) const
    {
        m_chaining = chaining;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Expr> m_operand;
    std::shared_ptr<Token> m_question;
    bool m_chainable = false;
    mutable bool m_chaining = false;
};

// T57: a chain of calls, member accesses and indexes (a postfix expression) with at least one `x?.m`: where an `x` with
// the optional chaining is `none`, the whole chain is `none` (`user?.manager?.name`: a `string?`, `none` when the user
// or the manager is `none`); its type is the type of the chain, with `none` when a `?.` is an optional chaining.
class OptionalChainExpr : public Expr
{
public:
    explicit OptionalChainExpr(const std::shared_ptr<Expr>& chain);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Expr>& chain() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Expr> m_chain;
};

// T56: an anonymous function, `fun (x : int) : int { return x * 2; }` or `(x) => x * 2`: a function value (a closure,
// like a nested function). The types of the parameters and the return type can be left out where the expected type
// gives them (an argument of a parameter of a function type, a declared variable); the short form takes its return type
// from its expression.
class FunctionExpr : public Expr
{
public:
    // start: `fun`, or the `(` of the short form; declaration: the parameters (an omitted type is `none` there, see
    // typedParameters()), the written return type and, for the long form, the body (nullptr for the short form);
    // expression: the body of the short form (nullptr for the long one).
    explicit FunctionExpr(const std::shared_ptr<Token>& start,
                          const std::shared_ptr<FunDeclarationStmt>& declaration,
                          std::vector<bool> typedParameters,
                          bool typedReturn,
                          const std::shared_ptr<Token>& arrow,
                          const std::shared_ptr<Expr>& expression);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& start() const
    {
        return m_start;
    }
    [[nodiscard]] const std::shared_ptr<FunDeclarationStmt>& declaration() const
    {
        return m_declaration;
    }
    // Whether the type of each parameter is written.
    [[nodiscard]] const std::vector<bool>& typedParameters() const
    {
        return m_typedParameters;
    }
    [[nodiscard]] bool typedReturn() const
    {
        return m_typedReturn;
    }
    // The `=>` of the short form (nullptr for the long one).
    [[nodiscard]] const std::shared_ptr<Token>& arrow() const
    {
        return m_arrow;
    }
    [[nodiscard]] bool isShort() const
    {
        return m_expression != nullptr;
    }
    [[nodiscard]] const std::shared_ptr<Expr>& expression() const
    {
        return m_expression;
    }
    // U18: the function of a binding, made by the compiler: what its value is given to, for the messages ("the property
    // `width` of `ui::Text`"); empty for the functions written.
    [[nodiscard]] const std::string& boundTo() const
    {
        return m_boundTo;
    }
    void setBoundTo(std::string what)
    {
        m_boundTo = std::move(what);
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_start;
    std::shared_ptr<FunDeclarationStmt> m_declaration;
    std::vector<bool> m_typedParameters;
    bool m_typedReturn = false;
    std::shared_ptr<Token> m_arrow;
    std::shared_ptr<Expr> m_expression;
    std::string m_boundTo;
};

// U18: a step of the code of a component (compilercomponents.cpp makes the `init` of its class with them; the analysis is
// in componentanalysis.cpp): what has no expression in the language, with its operands. Its value is none.
class ComponentExpr : public Expr
{
public:
    enum class Operation {
        // `property count : int = 0;`: the object of the property in its field (value: as written, or nullptr).
        Property,
        // `signal moved(x : int);`: the object of the signal in its field.
        Signal,
        // `width: value;`: the value given once, or the binding (initial: of a property of the component, declared with it).
        Assign,
        // `onClicked { ... }`: function 0 is the handler.
        Handler,
        // An object just made: its name (its `id`) and where it is written.
        Object,
        // A child (value) added to the target.
        Add,
        // `for (x in value) ...`: function 0 makes the objects of an element (the index, the element).
        Repeat,
        // `if (value) ...`: value is the index of the branch, the functions make the objects of each one.
        Select,
        // The program of a file of components: the component is shown.
        Show,
        // U15: `behavior opacity: motion;`: the motion given once, or followed (as a binding).
        Behavior,
        // U16: `states { ... }`: the names of the states and their conditions (values, nullptr without one), in order.
        States,
        // U16: `scale: value;` in the state of the index of the group, given or followed while it holds.
        Change,
        // U16: `transitions { ... }`: the names of the states of each one, from and to (path: their tokens).
        Transitions,
        // U16: `scale: motion;` in the transition of the index of the group; the motion is computed when it starts.
        Animate
    };

    // at: the token of the step, for the messages and the line.
    explicit ComponentExpr(Operation operation, const std::shared_ptr<Token>& at, const std::shared_ptr<Expr>& target);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] Operation operation() const
    {
        return m_operation;
    }
    [[nodiscard]] const std::shared_ptr<Token>& at() const
    {
        return m_at;
    }
    // The object it works on.
    [[nodiscard]] const std::shared_ptr<Expr>& target() const
    {
        return m_target;
    }

    // The operands, set by the compiler when it makes the node.
    // The property or the handler (`anchors`, `fill`), the property or the signal declared.
    std::vector<std::shared_ptr<Token>> path;
    std::shared_ptr<Expr> value;
    std::vector<std::shared_ptr<FunctionExpr>> functions;
    // Object: the name of the object and its place in the source.
    std::string name;
    std::string origin;
    // Assign: the value of a declaration (`property total : int = count * 2;`), given when it is not constant.
    bool initial = false;
    // Repeat: the index is used.
    bool indexed = false;
    // U23. Repeat: written inside a `for` of the same object (`for (row in rows) { for (tag in row.tags) ... }`); after
    // another one of the object.
    bool nested = false;
    bool repeated = false;
    // U16. Change, Animate: the object with the states (the target is the one whose property is changed) and the index.
    std::shared_ptr<Expr> group;
    int index = 0;
    // States, Transitions: the names; States: the conditions; Transitions: the states written in the same object.
    std::vector<std::string> names;
    std::vector<std::shared_ptr<Expr>> values;
    std::vector<std::string> known;

    // What the analysis found (each one sets it again).
    struct Dependency
    {
        std::shared_ptr<Expr> object;
        // A property of a component: the field that holds it; else its name.
        std::optional<ikisize_t> field;
        ::ikizama::core::common::RawString name;
    };
    struct Analysis
    {
        // Nothing to do (a child that is not an item, a value given by the declaration).
        bool skipped = false;
        // Handler: `onCompleted`.
        bool completed = false;
        // U23. Repeat: the objects of a view, made where they are seen.
        bool view = false;
        // The object of the property (`label`, `label.anchors`), and the field of a property of a component.
        Dependency target;
        // Property: the value is the constant of value (else given later, or the default value).
        bool constant = false;
        std::shared_ptr<Expr> defaultValue;
        std::optional<::ikizama::core::common::Type> type;
        // The function of the binding, of the handler, of the elements or of the branch.
        std::shared_ptr<FunctionExpr> function;
        // The properties a binding depends on; nothing when they are known only when it runs.
        std::optional<std::vector<Dependency>> dependencies;
        // U16. States: the functions of the conditions (nullptr without one).
        std::vector<std::shared_ptr<FunctionExpr>> functions;
    };
    [[nodiscard]] const Analysis& analysis() const
    {
        return m_analysis;
    }
    void setAnalysis(Analysis analysis) const
    {
        m_analysis = std::move(analysis);
    }
    using Expr::setAnalysis;
    // The functions made by the analysis, kept also after an error (the compiler knows the functions it compiled by their
    // nodes).
    mutable std::vector<std::shared_ptr<FunctionExpr>> made;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    Operation m_operation;
    std::shared_ptr<Token> m_at;
    std::shared_ptr<Expr> m_target;
    mutable Analysis m_analysis;
};

// T56: `if (c) a elif (d) b else c`, a value chosen by conditions (the `else` is required); the branches are
// expressions. Its type is the type of the branches, or the one that contains the others, or the expected type.
class IfExpr : public Expr
{
public:
    struct Branch
    {
        // `if` or `elif`.
        std::shared_ptr<Token> keyword;
        std::shared_ptr<Expr> condition;
        std::shared_ptr<Expr> value;
    };

    explicit IfExpr(std::vector<Branch> branches,
                    const std::shared_ptr<Token>& elseKeyword,
                    const std::shared_ptr<Expr>& elseValue);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    [[nodiscard]] const std::vector<Branch>& branches() const
    {
        return m_branches;
    }
    [[nodiscard]] const std::shared_ptr<Token>& elseKeyword() const
    {
        return m_elseKeyword;
    }
    [[nodiscard]] const std::shared_ptr<Expr>& elseValue() const
    {
        return m_elseValue;
    }

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::vector<Branch> m_branches;
    std::shared_ptr<Token> m_elseKeyword;
    std::shared_ptr<Expr> m_elseValue;
};

// T50: a missing expression (see Expr::Type::ERROR); its span is empty, at the token where the expression was expected.
class ErrorExpr : public Expr
{
public:
    explicit ErrorExpr(const std::shared_ptr<Token>& at);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

    // The token found where the expression was expected.
    [[nodiscard]] const std::shared_ptr<Token>& at() const;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_at;
};

// Chains of binary and logical operators (T16b). Left-associative operators build trees that grow along the
// left operand (`a + b + c` is `(a + b) + c`; `a == b and c` is `and(==(a, b), c)`): code that walks
// expressions follows this "left spine" with a loop and recurses only into the right operands, so that a
// chain of any length (typical of generated code) does not exhaust the native stack.

// True for the nodes that form chains: BinaryExpr and LogicalExpr.
[[nodiscard]] bool isChainNode(const Expr& expr);

// Operands and operator of a chain node.
[[nodiscard]] const std::shared_ptr<Expr>& chainLeft(const Expr& expr);
[[nodiscard]] const std::shared_ptr<Expr>& chainRight(const Expr& expr);
[[nodiscard]] const std::shared_ptr<Token>& chainOperator(const Expr& expr);

// The chain nodes on the left spine of `root`, from the innermost to `root`: the walk goes down the left
// operands while they are chain nodes accepted by `follow` (all of them when it is empty). The left operand
// of the first node is the leftmost operand of the chain. Empty when `root` is not a chain node or is not
// accepted.
[[nodiscard]] std::vector<const Expr*> leftSpine(const Expr& root, const std::function<bool(const Expr&)>& follow = {});

} // namespace compiler
} // namespace core
} // namespace ikizama
