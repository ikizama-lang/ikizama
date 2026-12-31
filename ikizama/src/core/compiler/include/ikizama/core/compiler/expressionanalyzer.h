#pragma once

#include <ikizama/core/compiler/attributes.h>

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <vector>

#include <ikizama/core/compiler/classes.h>
#include <ikizama/core/compiler/environment.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/matchexpr.h>
#include <ikizama/core/compiler/exprvisitor.h>
#include <ikizama/core/compiler/semanticrecorder.h>
#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/types.h>

#include <memory>

namespace ikizama {
namespace core {
namespace compiler {

// Type checking and constant folding of an expression, in one pass over its tree (T16a). Every node gets its
// static type and, when its value is known at compile time, the value (Expr::setAnalysis); the compiler then
// emits code from these annotations. Errors (undefined names, incompatible types, constant expressions that
// fail such as `42 / 0`) are reported to the DiagnosticBag in source order and the analysis goes on (T16c): a
// node with an error has the Error type (Expr::hasErrorType()), which produces no further errors in the
// enclosing expressions. Only bugs of the compiler are thrown (InternalCompilerError, T16e).
class ExpressionAnalyzer : private ExprVisitor
{
public:
    // classes: the classes of the program and of the libraries (T34a), nullptr when there are none.
    // recorder: the recorder of the semantic model (T50), nullptr when there is none.
    ExpressionAnalyzer(const std::shared_ptr<const Environment>& env,
                       const std::shared_ptr<FunctionContext>& context,
                       ::ikizama::core::common::DiagnosticBag& diagnostics,
                       const ClassTable* classes = nullptr,
                       SemanticRecorder* recorder = nullptr);

    // T31: the enums of the program.
    void setEnums(const EnumTable* enums)
    {
        m_enums = enums;
    }

    // T58: the native libraries that give the methods of the basic types (`s.trim()` calls `strings::trim`); nullptr:
    // the standard library.
    void setNatives(const ::ikizama::core::common::NativeRegistry* natives)
    {
        m_natives = natives;
    }
    // U05: the source files of the compilation, for the paths of the resources (resolveResource()).
    void setSources(const std::vector<::ikizama::core::common::SourceFile>* sources)
    {
        m_sources = sources;
    }

    // T34b: the deprecated declarations, whose uses are warnings (W0009); nullptr for the analyses that only look at
    // an expression already analyzed (the facts of a condition).
    void setDeprecations(const Deprecations* deprecations)
    {
        m_deprecations = deprecations;
    }

    // T32: the narrowed types of the variables (`if (x is int)`), innermost frame last; owned by the compiler, which
    // pushes the frames of the statements (if, while, the code after an early return). A frame maps the declaration
    // of a variable to its type there.
    using NarrowingFrame = std::map<const Symbol*, ::ikizama::core::common::Type>;
    using Narrowings = std::vector<NarrowingFrame>;
    void setNarrowings(Narrowings* narrowings)
    {
        m_narrowings = narrowings;
    }
    // T32: the names that the variables assigned in nested functions have: never narrowed (a call could change them).
    // U29: in a program of modules, those of the module of the code analyzed (by the scope of the module, found among
    // the scopes around it); the others otherwise.
    void setUnstableNames(
        const std::set<::ikizama::core::common::RawString>* names,
        const std::map<const Environment*, std::set<::ikizama::core::common::RawString>>* byModule = nullptr)
    {
        m_unstableNames = names;
        m_moduleUnstableNames = byModule;
    }
    // T32: resolves a type written in an expression (`x is geo::Point`): classes, enums, aliases; empty after an error
    // (reported). names: the names in the type, for the semantic model.
    using TypeResolver =
        std::function<std::optional<::ikizama::core::common::Type>(const ::ikizama::core::common::Type&,
                                                                   const ::ikizama::core::common::Span&,
                                                                   const std::vector<std::shared_ptr<Token>>&)>;
    void setTypeResolver(TypeResolver resolver)
    {
        m_typeResolver = std::move(resolver);
    }
    // T56: compiles an anonymous function where it is analyzed (its body into a function of its own) and returns its
    // type, empty after an error (reported). expected: the expected type, if any; unknown: the type parameters of a
    // generic call being inferred, which the expected type mentions without knowing them yet (the return type of
    // `(T) -> U` when only `T` is known).
    using FunctionCompiler = std::function<std::optional<::ikizama::core::common::Type>(
        const FunctionExpr&,
        const std::optional<::ikizama::core::common::Type>&,
        const std::set<::ikizama::core::common::RawString>&)>;
    void setFunctionCompiler(FunctionCompiler compiler)
    {
        m_functionCompiler = std::move(compiler);
    }

    // T62: the names of a pattern (not `_`) with the path of indices of their element and its type (empty when the type
    // is not known or the shape does not match: reported, E0340). where: the value, for the label of the errors.
    using PatternLeaf = std::function<void(const Pattern& leaf,
                                           const std::vector<std::size_t>& path,
                                           const std::optional<::ikizama::core::common::Type>& type)>;
    static void matchPattern(const Pattern& pattern,
                             const std::optional<::ikizama::core::common::Type>& type,
                             const ::ikizama::core::common::Span& where,
                             ::ikizama::core::common::DiagnosticBag& diagnostics,
                             const PatternLeaf& leaf);

    // T32a: the patterns of the arms of a `match` on a value of type subject (empty: a value with an error; subject: the
    // expression of the value, keyword: the `match`, for the messages). Sets the analysis of every arm (its tests, its
    // names, the narrowed type: MatchArm::analysis()) and reports the patterns that cannot match (E0342, E0344, E0345),
    // the names of the alternatives (E0343), the values that no arm matches (E0341) and the arms that no value reaches
    // (W0010, through the warner). Returns false after an error. Does not analyze the guards nor the values.
    // closingBrace: the end of the `match`, for the fix that adds the arms that are missing (T66).
    bool analyzeMatchPatterns(const std::vector<MatchArm>& arms,
                              const std::optional<::ikizama::core::common::Type>& subject,
                              const Expr& subjectExpr,
                              const Token& keyword,
                              const Token* closingBrace);
    // T32a: a pattern analyzed against the type of the values it matches (matchanalysis.cpp).
    struct PatternNode;
    // T32a: the narrowing of the matched value in an arm (analyzed): the type of the values that reach it, when the value
    // is a variable that can be narrowed.
    [[nodiscard]] NarrowingFrame armNarrowing(const Expr& subject, const MatchArm& arm);
    // T32a: where the warnings go (the compiler, which may disable them); by default, the diagnostics.
    void setWarner(std::function<void(::ikizama::core::common::Diagnostic)> warner)
    {
        m_warner = std::move(warner);
    }
    // T32a: the scope of the names of an arm of a `match` expression while its guard and value are analyzed (defined
    // by the compiler from MatchArm::analysis(), the scope where the anonymous functions of the arm are compiled too);
    // leave() goes back. Without them, a scope of the analysis.
    struct ArmScopes
    {
        std::function<std::shared_ptr<const Environment>(const MatchArm&)> enter;
        std::function<void()> leave;
    };
    void setArmScopes(ArmScopes scopes)
    {
        m_armScopes = std::move(scopes);
    }

    // T32: what an analyzed condition says of the types of the variables: when it is true, when it is false.
    struct Facts
    {
        NarrowingFrame whenTrue;
        NarrowingFrame whenFalse;
    };
    [[nodiscard]] Facts conditionFacts(const Expr& condition);

    // Analyzes the expression and all its subexpressions; returns its type, empty for the Error type.
    const std::optional<::ikizama::core::common::Type>& analyze(const Expr& expr);
    // The same, where a value of the expected type is required (the declared type of a variable, a parameter, a
    // return type): it chooses among the overloads of a library function used as a value (T27).
    const std::optional<::ikizama::core::common::Type>& analyze(
        const Expr& expr, const std::optional<::ikizama::core::common::Type>& expected);

    // Number of nodes visited so far (each node of an analyzed tree exactly once).
    [[nodiscard]] std::size_t visitedNodes() const
    {
        return m_visitedNodes;
    }

private:
    ::ikizama::core::common::Variant visit(const BinaryExpr& expr) override;
    ::ikizama::core::common::Variant visit(const GroupingExpr& expr) override;
    ::ikizama::core::common::Variant visit(const LiteralExpr& expr) override;
    ::ikizama::core::common::Variant visit(const UnaryExpr& expr) override;
    ::ikizama::core::common::Variant visit(const VariableExpr& expr) override;
    ::ikizama::core::common::Variant visit(const AssignmentExpr& expr) override;
    ::ikizama::core::common::Variant visit(const LogicalExpr& expr) override;
    ::ikizama::core::common::Variant visit(const CallExpr& expr) override;
    ::ikizama::core::common::Variant visit(const GetExpr& expr) override;
    ::ikizama::core::common::Variant visit(const SetExpr& expr) override;
    ::ikizama::core::common::Variant visit(const ListExpr& expr) override;
    ::ikizama::core::common::Variant visit(const MapExpr& expr) override;
    ::ikizama::core::common::Variant visit(const IndexExpr& expr) override;
    ::ikizama::core::common::Variant visit(const InterpolationExpr& expr) override;
    ::ikizama::core::common::Variant visit(const TypeofExpr& expr) override;
    ::ikizama::core::common::Variant visit(const IsExpr& expr) override;
    ::ikizama::core::common::Variant visit(const ErrorExpr& expr) override;
    ::ikizama::core::common::Variant visit(const PropagateExpr& expr) override;
    ::ikizama::core::common::Variant visit(const FunctionExpr& expr) override;
    ::ikizama::core::common::Variant visit(const IfExpr& expr) override;
    ::ikizama::core::common::Variant visit(const OptionalChainExpr& expr) override;
    ::ikizama::core::common::Variant visit(const TupleExpr& expr) override;
    ::ikizama::core::common::Variant visit(const DestructureExpr& expr) override;
    ::ikizama::core::common::Variant visit(const MatchExpr& expr) override;
    ::ikizama::core::common::Variant visit(const ComponentExpr& expr) override;

    // U18 (componentanalysis.cpp).
    // The module of the host whose classes the components use, nullptr without one.
    [[nodiscard]] const ::ikizama::core::common::NativeModule* componentsModule() const;
    // The component whose method (or a function in it) is being analyzed, nullptr elsewhere.
    [[nodiscard]] const ClassInfo* currentComponent() const;
    // A name declared inside the method being analyzed (or the functions in it).
    [[nodiscard]] bool isLocalName(const ::ikizama::core::common::RawString& name) const;
    // `count` in a component: `this.count`, when it names a member that the component declares and nothing nearer has
    // the name; nullptr otherwise.
    [[nodiscard]] std::shared_ptr<Expr> componentMember(const std::shared_ptr<Token>& name) const;
    // An error (E0220) when the member of the component used by its name is not there yet: in the value of a field, which
    // is computed before the properties, the signals and the objects are made, only the fields before it are.
    void checkInFieldValue(const std::shared_ptr<Token>& name);
    // U23: `element.value` for the name of a followed element (Symbol::followedType).
    [[nodiscard]] static std::shared_ptr<Expr> followedElement(const std::shared_ptr<Token>& name);
    [[nodiscard]] const ClassInfo* hostedClass(const std::optional<::ikizama::core::common::Type>& type) const;
    [[nodiscard]] bool isItem(const ClassInfo& klass) const;
    // The object of a node of the tree, where it is named (`self`, `parent`); the object that holds its children (the
    // content of a window).
    [[nodiscard]] std::shared_ptr<Expr> objectExpr(const ObjectNode& node, const Token& at) const;
    [[nodiscard]] const ClassInfo* objectClass(const ObjectNode& node) const;
    [[nodiscard]] std::shared_ptr<Expr> containerOf(const std::shared_ptr<Expr>& object, const Token& at);
    // U21: the field of the object of the component that holds the objects written in an instance (`#[container]`),
    // nullptr without one. own: the component itself, whose tree goes around its container and into the one of its base.
    [[nodiscard]] static const ClassInfo::Field* containerField(const ClassInfo& klass, bool own);
    // The class of what containerOf() gives.
    [[nodiscard]] const ClassInfo* containerClass(const ClassInfo* klass, bool own) const;
    // U21: the assignment is one of a component to its own property `#[input]`.
    [[nodiscard]] bool writesOwnInput(const SetExpr& expr, const MemberAccess& member) const;
    // The analysis of an expression is the one of another that stands for it (Expr::replacement()).
    void replace(const Expr& expr,
                 std::shared_ptr<Expr> replacement,
                 const std::optional<::ikizama::core::common::Type>& expected);
    // A value that never changes, by its form and its names (before its analysis): given once, not bound. objects: the
    // objects of the tree exist already.
    [[nodiscard]] bool isConstantValue(const Expr& expr, bool objects) const;
    class Dependencies;
    void warnNotFollowed(const std::vector<std::shared_ptr<Token>>& names);
    // `() => value`.
    [[nodiscard]] std::shared_ptr<FunctionExpr> valueFunction(const ComponentExpr& expr,
                                                              const std::shared_ptr<Expr>& value,
                                                              const std::shared_ptr<Token>& name,
                                                              std::string boundTo);
    // The handler of a step with a parameter for each value of the signal (asTuple: one, their tuple); nullptr after
    // reporting a wrong one.
    [[nodiscard]] std::shared_ptr<FunctionExpr> handlerFunction(
        const ComponentExpr& expr, const std::vector<::ikizama::core::common::Type>& values, bool asTuple);
    [[nodiscard]] std::vector<::ikizama::core::common::Type> signalValues(
        const ::ikizama::core::common::Type& signal) const;
    void analyzeProperty(const ComponentExpr& expr);
    void analyzeAssign(const ComponentExpr& expr);
    // U15: `behavior opacity: ui::Ease(150);`.
    void analyzeBehavior(const ComponentExpr& expr);
    // U16: `states { ... }` and `transitions { ... }`: E0265 for an object without states, E0264 for a state that does not
    // exist; the value of a property in a state, the motion of a property in a transition.
    void analyzeStates(const ComponentExpr& expr);
    void analyzeChange(const ComponentExpr& expr);
    void analyzeAnimate(const ComponentExpr& expr);
    // The property that a step gives a value to or animates: its object, how it is accessed, its type.
    struct StepProperty
    {
        std::shared_ptr<Expr> object;
        std::optional<::ikizama::core::common::Type> objectType;
        MemberAccess access;
        std::optional<::ikizama::core::common::Type> type;
        // A property, and one that can be written.
        bool found = false;
        bool writable = false;
    };
    // animated: a motion, not a value (example: what the message shows then).
    [[nodiscard]] StepProperty stepProperty(const ComponentExpr& expr, const char* example = nullptr);
    // Where the step works, for the code (the object, the field or the name).
    static void setTarget(ComponentExpr::Analysis& analysis, const ComponentExpr& expr, const StepProperty& property);
    // E0262 when the values of the property cannot be animated.
    [[nodiscard]] bool checkAnimated(const Token& name, const ::ikizama::core::common::Type& type, const char* what);
    // `() -> ui::Motion?`, nothing without motions in the module.
    [[nodiscard]] std::optional<::ikizama::core::common::Type> motionFunctionType() const;
    // U15: the object of a tree is not an item but one of the objects of the module (an animation).
    [[nodiscard]] bool isTreeObject(const ClassInfo& klass) const;
    // U15: a property given where a ui::Property is expected (`target: ring.rotation;`): the expression of the property
    // itself (`ring.properties.rotation`, or the field of a property of a component), analyzed; nullptr otherwise.
    // failed: the value has an error, reported (the caller does not analyze it again).
    [[nodiscard]] std::shared_ptr<Expr> propertyReference(const Expr& value,
                                                          const ::ikizama::core::common::Type& expected,
                                                          bool& failed);
    void analyzeHandler(const ComponentExpr& expr);
    void analyzeTreeStep(const ComponentExpr& expr);
    [[nodiscard]] bool checkWritable(const Token& name, const ::ikizama::core::common::NativeProperty& property);

    // T32a (matchanalysis.cpp).
    [[nodiscard]] PatternNode analyzePattern(const MatchPattern& pattern,
                                             const std::optional<::ikizama::core::common::Type>& column);
    // T35: column: the type of the values matched (a variant of a generic enum takes its type arguments).
    [[nodiscard]] std::optional<::ikizama::core::common::Type> resolvePatternType(
        const ::ikizama::core::common::Type& written,
        const ::ikizama::core::common::Span& span,
        const std::vector<std::shared_ptr<Token>>& names,
        const std::optional<::ikizama::core::common::Type>& column);
    void warn(::ikizama::core::common::Diagnostic diagnostic);

    // T44e: E0324 when the elements of a container do not satisfy what a method of it needs.
    [[nodiscard]] bool checkElementConstraint(const ::ikizama::core::common::Type& container,
                                              const ::ikizama::core::common::Type& element,
                                              const Token& member,
                                              ::ikizama::core::common::TypeConstraint constraint);
    // T35a: the method of a list or a map, and its type; kind None after reporting an unknown name.
    std::pair<MemberAccess, std::optional<::ikizama::core::common::Type>> containerMember(
        const ::ikizama::core::common::Type& container, const Token& member);
    // E0311 when a type cannot be the key of a map (T35: or an element of a set: what names them in the message).
    bool checkKeyType(const ::ikizama::core::common::Type& key, const Expr& where, const char* what);

    // T34a: the class of an instance of the given type, or nullptr (after reporting E0309 for another type).
    const ClassInfo* classOf(const Expr& object, const ::ikizama::core::common::Type& type, const Token& member);
    // The member of a class: what it is and its type (for a method, without `this`); kind None after reporting
    // E0216 for a name that is not a member.
    // T35: receiver: the type of the instance (a class or a subclass of klass), which gives the type parameters of the
    // class that declares the member.
    std::pair<MemberAccess, std::optional<::ikizama::core::common::Type>> findMember(
        const ClassInfo& klass, const Token& member, const ::ikizama::core::common::Type& receiver);
    // The type of the constructor of a class (`init` without `this`), or empty after reporting E0221 for a class of
    // the host without constructor.
    std::optional<::ikizama::core::common::Type> constructorType(const ClassInfo& klass, const Token& name);
    // T34: the class of the method being analyzed (also around a nested function), or nullptr.
    const ClassInfo* currentClass() const;
    // T61: E0206 for an assignment of a `const` field (the field `index` of the class) that does not give its value.
    void checkConstField(const SetExpr& expr, const ClassInfo& klass, std::size_t index);
    // T78a: E0251 for an assignment of a read-only property of a class of the host.
    bool checkWritableProperty(const SetExpr& expr, const ::ikizama::core::common::NativeProperty& property);
    // T34: whether the code here can use a member of a class (its visibility, the class that declares it); reports
    // E0239 when it cannot.
    bool checkAccess(const ClassInfo& klass,
                     const Token& member,
                     const ::ikizama::core::common::RawString& owner,
                     ::ikizama::core::common::Function::Visibility visibility,
                     const std::optional<::ikizama::core::common::Span>& declaredAt,
                     const char* what);
    // T34: `super.name`.
    void analyzeSuper(const GetExpr& expr, bool callee);

    // Chains of binary and logical operators, walked with a loop (T16b). The checks of an operator node run
    // once its operands are analyzed.
    // expected: the expected type of the root (T57: the right operands of `??` get it).
    void analyzeChain(const Expr& root, const std::optional<::ikizama::core::common::Type>& expected = std::nullopt);
    void checkBinary(const BinaryExpr& expr);
    // T34d: the method of an operator of a class that takes the operand (right: the method for an operand on the left,
    // `multiplyRight`; operand empty: `negate`), chosen among its overloads (the exact type of the operand first, then
    // the most specific one); nothing when the class does not implement the operator or no overload takes it.
    struct OperatorChoice
    {
        std::shared_ptr<const OperatorMethod> method;
        ::ikizama::core::common::Type result;
        // The class implements the operator (else method is empty).
        bool implemented = false;
        // Several overloads take it, none more specific.
        bool ambiguous = false;
        // The types that the overloads take (for the messages).
        std::vector<::ikizama::core::common::Type> operands;
    };
    [[nodiscard]] OperatorChoice chooseOperatorMethod(
        const ::ikizama::core::common::Type& receiver,
        const std::string& name,
        ::ikizama::core::common::TypeConstraint constraint,
        bool right,
        const std::optional<::ikizama::core::common::Type>& operand) const;
    void checkOperatorMethod(const BinaryExpr& expr,
                             ::ikizama::core::common::OpBinaryOperatorType op,
                             const ::ikizama::core::common::Type& left,
                             const ::ikizama::core::common::Type& right);
    // T34d: `v.multiply(x)` when the method has overloads: chosen by the type of the argument. False when the call is
    // not one (then analyzed as any other call).
    bool analyzeOverloadedMethodCall(const CallExpr& expr, const GetExpr& callee);
    // T34c: `===`, `!==`.
    void checkIdentity(const BinaryExpr& expr,
                       const ::ikizama::core::common::Type& left,
                       const ::ikizama::core::common::Type& right);
    // T57: `a ?? b`, its operands analyzed.
    void checkCoalesce(const LogicalExpr& expr, const std::optional<::ikizama::core::common::Type>& expected);
    // T57: the `?` of `x?.m` when x can be none (no error): the optional chaining.
    void analyzeChaining(const PropagateExpr& expr, const ::ikizama::core::common::Type& operandType);
    void checkLogicalOperand(const LogicalExpr& expr,
                             const Expr& operand,
                             const ::ikizama::core::common::UnicodeString& side);
    void checkLogical(const LogicalExpr& expr);
    void analyzeArguments(const CallExpr& expr);
    // T63: the parameters of a called function as a call sees them (without `this` for a method): their names (empty
    // when the function is a value, which has none) and which ones have a default value.
    struct CallParameters
    {
        std::vector<std::string> names;
        std::vector<bool> defaults;
        // The label on the declaration in the messages (`` `f` is declared here``).
        std::string declaredLabel = "declared here";
        [[nodiscard]] std::size_t required() const
        {
            return static_cast<std::size_t>(std::count(defaults.begin(), defaults.end(), false));
        }
    };
    // From the declaration of a function (offset 1 for a method; T63: an override has the defaults of the method it
    // overrides, its own names) or of a native one; else only the number of parameters.
    // T63: the declaration whose default values a call of this one uses: the first declaration of the method that an
    // override overrides, else itself.
    [[nodiscard]] const FunDeclarationStmt* defaultsDeclaration(const FunDeclarationStmt* declaration) const;
    [[nodiscard]] CallParameters callParameters(const FunDeclarationStmt* declaration,
                                                std::size_t offset,
                                                const ::ikizama::core::common::NativeFunction* native,
                                                std::size_t arity) const;
    // T63: for each parameter, the argument that gives it (CallExpr::NO_ARGUMENT for its default value). Reports what
    // is wrong when report is true (E0304, E0333–E0336; calleeName as in the messages: "function `f`", declaration
    // for the labels), and returns nothing then.
    [[nodiscard]] std::optional<std::vector<int>> bindArguments(const CallExpr& expr,
                                                                const CallParameters& parameters,
                                                                const std::string& calleeName,
                                                                const FunDeclarationStmt* declaration,
                                                                const ::ikizama::core::common::Type& calleeType,
                                                                bool report);
    // T90: the literals of an argument, analyzed before its parameter was known, where a value of that type is expected.
    void expectLiteral(const Expr& argument, const ::ikizama::core::common::Type& type);
    // T41: `object.name op= value`.
    void analyzeCompoundSet(const SetExpr& expr);
    // A call of a library function with several overloads (T27): the arguments choose one.
    void analyzeOverloadedCall(const CallExpr& expr, const VariableExpr& callee, const Symbol& symbol);
    // The same for a function given by its overloads: callee is the called expression, name its name; method: the
    // functions are called as methods of a basic type (T58: their first parameter is the value before the `.`, not an
    // argument). chosen receives the chosen overload and the type of the callee, or nullptr after an error (reported).
    void analyzeOverloadedCall(const CallExpr& expr,
                               const Expr& callee,
                               const std::shared_ptr<Token>& name,
                               const std::vector<const ::ikizama::core::common::NativeFunction*>& overloads,
                               bool method,
                               const std::function<void(const ::ikizama::core::common::NativeFunction*,
                                                        const ::ikizama::core::common::Type&)>& chosen);
    // T58: `value.name` for a value of a basic type (basicMethods()); false when the type has no such method (nothing
    // reported: the caller reports it).
    bool analyzeBasicMethod(const GetExpr& expr, const ::ikizama::core::common::Type& objectType, bool callee);
    // T35b: E0325 when `type` is a variant (or the enum) of a generic enum written without its type arguments
    // (withArgumentsOf() gives them) and `subject` has several types of the enum; false when it was reported.
    bool checkImplicitArguments(const ::ikizama::core::common::Type& type,
                                const ::ikizama::core::common::Type& subject,
                                const ::ikizama::core::common::Span& at);
    // T35b: E0350 when `tested` is a generic subclass whose type arguments a value of type `operand` does not determine
    // (undeterminedTest()); false when it was reported.
    bool checkDeterminedTest(const ::ikizama::core::common::Type& operand,
                             const ::ikizama::core::common::Type& tested,
                             const ::ikizama::core::common::Span& at);
    // T64: the members of a union that are variants of the enum with data `tested` (empty when there are none, or when
    // tested is not an enum with data).
    [[nodiscard]] static std::optional<::ikizama::core::common::Type> testedMembers(
        const ::ikizama::core::common::Type& type, const ::ikizama::core::common::Type& tested);
    // T64: the enum with data of a union of some of its variants (empty for other types).
    [[nodiscard]] static std::optional<::ikizama::core::common::Type> variantsOf(
        const ::ikizama::core::common::Type& type);
    // T64: `s.0`, `s.width`, `s.name()`, `s.toString()` on a value of an enum with data.
    void analyzeVariantMember(const GetExpr& expr, const ::ikizama::core::common::Type& objectType, bool callee);
    // T32: the narrowed type of a variable in the current frames, if any.
    [[nodiscard]] const ::ikizama::core::common::Type* narrowed(const Symbol* declaration) const;
    // T32: the declaration of a variable whose type can be narrowed (a local of the current function, of a union
    // type, not assigned by nested functions), and its current type; nullptr otherwise.
    [[nodiscard]] std::pair<const Symbol*, std::optional<::ikizama::core::common::Type>> narrowable(const Expr& expr);
    // T32: the facts of a node of a chain (not following its operands).
    [[nodiscard]] Facts nodeFacts(const Expr& expr);

    void report(::ikizama::core::common::Diagnostic diagnostic);
    // T50: a name resolved to a symbol, for the semantic model.
    void record(const Token& name, const Resolution& resolution, SemanticRecorder::Role role);
    // T50: `object.name`, for the semantic model (klass: the class of the object, when it is one; T32c: member, the
    // symbol of the member when it is known).
    void recordMember(const Expr& object,
                      const Token& name,
                      const ::ikizama::core::common::Type& objectType,
                      const ClassInfo* klass,
                      SemanticRecorder::Role role,
                      const Symbol* member = nullptr);
    // T32c: the symbol of a field by name of a variant of an enum with data (nullptr for a field by position).
    [[nodiscard]] const Symbol* variantFieldSymbol(const ::ikizama::core::common::Type& variant,
                                                   std::size_t field) const;
    // T32b: the value goes where a value of type `to` is expected (Expr::entryTags()).
    void converted(const Expr& value, const ::ikizama::core::common::Type& to) const;
    // U05: a string literal given to a resource (a parameter or a property of the host, NativeParameter::resource) in a
    // file other than the main one: its value relative to the folder of the program (resourcePath()).
    void resolveResource(const Expr& value) const;
    // T44: E0352 when the text of a value given to a NativeParameter::regex is known and is not a regular expression.
    void checkRegex(const Expr& value);
    // Marks a resolved name as read (T17), except a function inside its own body.
    void markRead(const Resolution& resolution) const;
    // Resolves a name used as a value (what: "variable" or "function", for the messages). Reports a name that is
    // not found (E0200, or E0207/E0208 for a qualified name, T25) and a namespace used as a value (E0209), and
    // returns NotFound for both. context: the call whose callee is the name, or the assignment to it.
    [[nodiscard]] Resolution resolveValue(const std::shared_ptr<Token>& name,
                                          const std::string& what,
                                          const Expr* context = nullptr);
    // T84: what a name that was not found means in other languages (foreign.h), or the library that has it.
    void explainName(::ikizama::core::common::Diagnostic& diagnostic,
                     const std::shared_ptr<Token>& name,
                     const Expr* context,
                     bool inMethod) const;
    void explainLibrary(::ikizama::core::common::Diagnostic& diagnostic,
                        const std::shared_ptr<Token>& name,
                        bool isCall) const;
    void explainDot(::ikizama::core::common::Diagnostic& diagnostic, const std::shared_ptr<Token>& name) const;
    // The folded value, or nothing (after reporting the error) when the constant operation fails.
    std::optional<::ikizama::core::common::Variant> fold(const Expr& expr,
                                                         const ::ikizama::core::common::RawString& error,
                                                         const ::ikizama::core::common::Constant& result);

    // T33: the generic functions. The type of a generic function given type arguments (`first<int>`) or used as a value
    // of the expected function type; reports why it cannot be (empty then).
    // T35: also a generic method (a GetExpr).
    template <typename Node>
    [[nodiscard]] std::optional<::ikizama::core::common::Type> instantiate(
        const Node& expr,
        const ::ikizama::core::common::Type& generic,
        const std::optional<::ikizama::core::common::Type>& expected);
    // The type of a generic function called without type arguments, from the types of the arguments (analyzed here, in
    // order, each one with the type of its parameter when it is known already) and else from the expected type of the
    // call; the type parameters found in bindings (by their unique names). Reports why it cannot be (empty then).
    // parameterOf: the parameter of each argument (T63). expectedFirst (T35): the expected type gives the type parameters
    // before the arguments (a generic class, whose type arguments are invariant).
    [[nodiscard]] std::optional<::ikizama::core::common::Type> inferCall(
        const CallExpr& expr,
        const std::string& name,
        const ::ikizama::core::common::Type& generic,
        const std::optional<::ikizama::core::common::Type>& expected,
        std::map<::ikizama::core::common::RawString, ::ikizama::core::common::Type>& bindings,
        const std::vector<std::size_t>& parameterOf,
        bool expectedFirst = false);
    // Reports the types given to type parameters that do not satisfy their constraint (where: a label on what gave the
    // type to a parameter, by its unique name); false when there is one.
    bool checkConstraints(
        const ::ikizama::core::common::Type& generic,
        const std::map<::ikizama::core::common::RawString, ::ikizama::core::common::Type>& bindings,
        const std::string& calleeName,
        const std::function<::ikizama::core::common::Label(const ::ikizama::core::common::RawString&)>& where);

    std::shared_ptr<const Environment> m_env;
    std::shared_ptr<FunctionContext> m_context;
    ::ikizama::core::common::DiagnosticBag& m_diagnostics;
    std::size_t m_visitedNodes = 0;
    // The expected type of the node being visited (see analyze()); only the root of an analyze() call has one.
    std::optional<::ikizama::core::common::Type> m_expected;
    const ClassTable* m_classes = nullptr;
    // T31: the enums of the program (names of the values, for the constants), nullptr when there are none.
    const EnumTable* m_enums = nullptr;
    SemanticRecorder* m_recorder = nullptr;
    const Deprecations* m_deprecations = nullptr;
    const ::ikizama::core::common::NativeRegistry* m_natives = nullptr;
    // T84: the access whose object is being analyzed, when it is a name (`Color.Red`); the key of a map, likewise.
    const GetExpr* m_accessed = nullptr;
    const Expr* m_mapKey = nullptr;
    const std::vector<::ikizama::core::common::SourceFile>* m_sources = nullptr;
    // T35a: the GetExpr being analyzed is the callee of a call (the methods of lists and maps can only be called).
    bool m_callee = false;
    // T32.
    Narrowings* m_narrowings = nullptr;
    const std::set<::ikizama::core::common::RawString>* m_unstableNames = nullptr;
    const std::map<const Environment*, std::set<::ikizama::core::common::RawString>>* m_moduleUnstableNames = nullptr;
    TypeResolver m_typeResolver;
    // T56.
    FunctionCompiler m_functionCompiler;
    // The type parameters not known yet in the expected type of the anonymous function being analyzed (see
    // FunctionCompiler), nullptr for none.
    const std::set<::ikizama::core::common::RawString>* m_unknownTypeParameters = nullptr;
    // T57: the OptionalChainExprs being analyzed, innermost last: whether a `?.` of the chain is an optional chaining.
    std::vector<bool> m_chainings;
    // T32a.
    std::function<void(::ikizama::core::common::Diagnostic)> m_warner;
    ArmScopes m_armScopes;
};

// T56, T57: the type of values of which one is the result (the values of an `if`, the operands of `??`): the expected
// type when every value is of it, else the type of a value that contains the others; none when there is no such type.
[[nodiscard]] std::optional<::ikizama::core::common::Type> commonType(
    const std::vector<::ikizama::core::common::Type>& types,
    const std::optional<::ikizama::core::common::Type>& expected);

// T90: an int literal (also negative, or between parentheses): its token, else nullptr.
[[nodiscard]] const Token* intLiteral(const Expr& expr);
// T90: whether an int literal is a real where a value of this type is expected: `real`, or a union with `real` and
// without `int` (`real?`).
[[nodiscard]] bool takesIntLiteralAsReal(const ::ikizama::core::common::Type& expected);
// T90: the real with the same value as an int, none when there is none (above 2^53 not every int has one).
[[nodiscard]] std::optional<ikireal64_t> exactReal(ikiint64_t value);

// T35: a variant (or the enum) of a generic enum written without its type arguments (`Option::Some`, whose type
// arguments are the type parameters of the enum) with the type arguments of the member of `subject` of that enum
// (`x is Option::Some` with x an `Option<int>`); the type itself otherwise.
[[nodiscard]] ::ikizama::core::common::Type withArgumentsOf(const ::ikizama::core::common::Type& type,
                                                            const ::ikizama::core::common::Type& subject);

// T32, T32a: the rest of a union without some members (empty: none left). T64: an enum with data without some of its
// variants is the union of the others.
[[nodiscard]] std::optional<::ikizama::core::common::Type> withoutMembers(const ::ikizama::core::common::Type& type,
                                                                          const ::ikizama::core::common::Type& removed);

} // namespace compiler
} // namespace core
} // namespace ikizama
