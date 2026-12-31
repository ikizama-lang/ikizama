#pragma once

#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/stmt.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// U17: the syntax tree of the components (the `.ikui` files, gui/docs/ikui.md): a ComponentStmt declares the properties,
// the signals, the fields and the functions of a component, and the tree of objects it makes. Every node keeps its exact
// source range, also in an incomplete file: the visual editor (DU15) changes the text of the nodes. The compiler turns a
// component into a class (U18).

namespace ikizama {
namespace core {
namespace compiler {

// A member of an object of the tree (or of the component itself, its root object), in source order.
struct ObjectMember
{
    enum class Kind {
        // `id: name;` (ObjectId).
        Id,
        // `width: 100.0;`, `anchors.fill: parent;` (PropertyAssignment).
        Assignment,
        // `onClicked { ... }`, `onMoved(event) { ... }` (HandlerMember).
        Handler,
        // `ui::Text { ... }` (ObjectNode).
        Object,
        // `for (x in items) ui::Text { ... }` (RepeatMember).
        Repeat,
        // `if (c) ui::Text { ... } else ...` (ConditionMember).
        Condition,
        // U15: `behavior opacity: ui::Ease(150);` (BehaviorMember).
        Behavior,
        // U16: `states { pressed when (area.pressed) { scale: 0.97; } }` (StatesMember).
        States,
        // U16: `transitions { * -> pressed { scale: ui::Ease(80); } }` (TransitionsMember).
        Transitions
    };

    virtual ~ObjectMember() = default;

    Kind kind;
    // From the first to the last token.
    ::ikizama::core::common::Span span;

protected:
    explicit ObjectMember(Kind memberKind) : kind(memberKind)
    {
    }
};

using ObjectMembers = std::vector<std::shared_ptr<ObjectMember>>;

struct ObjectId final : ObjectMember
{
    ObjectId() : ObjectMember(Kind::Id)
    {
    }
    std::shared_ptr<Token> keyword;
    std::shared_ptr<Token> name;
};

// The value of a property: a literal (or another constant: the value is given once) or a binding (the value follows
// what the expression reads); the compiler tells them apart, isLiteral() only looks at the syntax.
struct PropertyAssignment final : ObjectMember
{
    PropertyAssignment() : ObjectMember(Kind::Assignment)
    {
    }
    // `width`, or `anchors`, `fill` for a grouped property; at least one.
    std::vector<std::shared_ptr<Token>> path;
    std::shared_ptr<Token> colon;
    std::shared_ptr<Expr> value;

    // `anchors.fill`.
    [[nodiscard]] std::string name() const;
    // DU15: a value that the visual editor changes in a form: a literal, also negative.
    [[nodiscard]] bool isLiteral() const;
};

// U15: every change of the property is animated with the motion the expression gives (a value, or a binding when it reads
// properties: `ui::Ease(theme.duration, theme.curve)`).
struct BehaviorMember final : ObjectMember
{
    BehaviorMember() : ObjectMember(Kind::Behavior)
    {
    }
    std::shared_ptr<Token> keyword;
    // `opacity`, or the parts of a grouped property; at least one.
    std::vector<std::shared_ptr<Token>> path;
    std::shared_ptr<Token> colon;
    std::shared_ptr<Expr> value;

    // `opacity`.
    [[nodiscard]] std::string name() const;
};

// U16: the states of an object: the values that some properties have while a state holds (gui/docs/ikui.md, "States").
struct StatesMember final : ObjectMember
{
    StatesMember() : ObjectMember(Kind::States)
    {
    }
    // `pressed when (area.pressed) { scale: 0.97; label.color: accent; }`.
    struct State
    {
        std::shared_ptr<Token> name;
        // Both nullptr for a state that only the program chooses.
        std::shared_ptr<Token> when;
        std::shared_ptr<Expr> condition;
        std::shared_ptr<Token> openBrace;
        // nullptr when missing (a file being typed).
        std::shared_ptr<Token> closingBrace;
        // PropertyAssignments only; the first name of a path can be the one of an object of the component (`label.color`).
        ObjectMembers values;
        ::ikizama::core::common::Span span;
    };
    std::shared_ptr<Token> keyword;
    std::shared_ptr<Token> openBrace;
    std::shared_ptr<Token> closingBrace;
    std::vector<State> states;
};

// U16: how the properties go from a state to another.
struct TransitionsMember final : ObjectMember
{
    TransitionsMember() : ObjectMember(Kind::Transitions)
    {
    }
    // `* -> pressed { scale: ui::Ease(80); }`.
    struct Transition
    {
        // The name of a state, or `*` (any state, and none).
        std::shared_ptr<Token> from;
        std::shared_ptr<Token> arrow;
        std::shared_ptr<Token> to;
        std::shared_ptr<Token> openBrace;
        std::shared_ptr<Token> closingBrace;
        // PropertyAssignments only, whose values are motions; the paths as those of the states.
        ObjectMembers motions;
        ::ikizama::core::common::Span span;

        // `* -> pressed`.
        [[nodiscard]] std::string name() const;
    };
    std::shared_ptr<Token> keyword;
    std::shared_ptr<Token> openBrace;
    std::shared_ptr<Token> closingBrace;
    std::vector<Transition> transitions;
};

struct HandlerMember final : ObjectMember
{
    HandlerMember() : ObjectMember(Kind::Handler)
    {
    }
    std::shared_ptr<Token> name;
    // The parameters (their types can be left out) and the body, as an anonymous function that starts at the name.
    std::shared_ptr<FunctionExpr> function;
};

struct ObjectNode final : ObjectMember
{
    ObjectNode() : ObjectMember(Kind::Object)
    {
    }
    // The class (`ui::Text`, one token with the qualified name); nullptr for the root object, the component itself.
    std::shared_ptr<Token> type;
    std::shared_ptr<Token> openBrace;
    ObjectMembers members;
    // nullptr when missing (a file being typed).
    std::shared_ptr<Token> closingBrace;
    // The object that has it as a child in the source (through the repeaters and the conditions); nullptr for the root.
    const ObjectNode* parent = nullptr;
    // Its index in the component, in source order: 0 the root.
    int index = 0;

    [[nodiscard]] bool isRoot() const
    {
        return parent == nullptr;
    }
    // Its `id: name;`, or nullptr.
    [[nodiscard]] const ObjectId* id() const;
    // The name of the variable that holds it in the code of the component: its id, else a hidden name (`$3`); `this` for
    // the root.
    [[nodiscard]] std::string variable() const;
};

// What a repeater or a branch of a condition makes: one object (or repeater, or condition), or several in braces.
struct ObjectBlock
{
    // nullptr without braces.
    std::shared_ptr<Token> openBrace;
    std::shared_ptr<Token> closingBrace;
    // Objects, repeaters and conditions only.
    ObjectMembers members;
};

struct RepeatMember final : ObjectMember
{
    RepeatMember() : ObjectMember(Kind::Repeat)
    {
    }
    std::shared_ptr<Token> keyword;
    // `x`, or `i, x` (the index first), as in the loops.
    std::vector<std::shared_ptr<Token>> variables;
    std::shared_ptr<Expr> iterable;
    ObjectBlock body;
};

struct ConditionMember final : ObjectMember
{
    ConditionMember() : ObjectMember(Kind::Condition)
    {
    }
    struct Branch
    {
        // `if` or `elif`.
        std::shared_ptr<Token> keyword;
        std::shared_ptr<Expr> condition;
        ObjectBlock body;
    };
    std::vector<Branch> branches;
    // nullptr without an `else`.
    std::shared_ptr<Token> elseKeyword;
    ObjectBlock otherwise;
};

// `export component Counter : ui::Item { ... }`.
class ComponentStmt : public Stmt
{
public:
    // `property count : int = 0;`.
    struct Property
    {
        std::shared_ptr<Token> keyword;
        std::shared_ptr<Token> name;
        ::ikizama::core::common::Type type;
        ::ikizama::core::common::Span typeSpan;
        std::vector<std::shared_ptr<Token>> typeNames;
        // nullptr without `= value`: the default value of the type.
        std::shared_ptr<Expr> value;
        std::shared_ptr<Token> visibility;
        Attributes attributes;
        ::ikizama::core::common::Span span;
    };
    // `signal moved(x : int, y : int);`.
    struct Signal
    {
        struct Parameter
        {
            std::shared_ptr<Token> name;
            ::ikizama::core::common::Type type;
            ::ikizama::core::common::Span typeSpan;
            std::vector<std::shared_ptr<Token>> typeNames;
        };
        std::shared_ptr<Token> keyword;
        std::shared_ptr<Token> name;
        std::vector<Parameter> parameters;
        std::shared_ptr<Token> visibility;
        Attributes attributes;
        ::ikizama::core::common::Span span;
    };

    explicit ComponentStmt(const std::shared_ptr<Token>& keyword,
                           const std::shared_ptr<Token>& name,
                           std::optional<ClassStmt::Base> base);

    [[nodiscard]] bool operator==(const Stmt& other) const override;
    [[nodiscard]] bool operator!=(const Stmt& other) const override;

    [[nodiscard]] const std::shared_ptr<Token>& keyword() const
    {
        return m_keyword;
    }
    [[nodiscard]] const std::shared_ptr<Token>& name() const
    {
        return m_name;
    }
    // Nothing for a component without objects (`component Settings { property dark : bool; }`).
    [[nodiscard]] const std::optional<ClassStmt::Base>& base() const
    {
        return m_base;
    }

    // The declarations, filled by the parser.
    std::vector<Property> properties;
    std::vector<Signal> signals;
    std::vector<ClassStmt::Field> fields;
    std::vector<std::shared_ptr<FunDeclarationStmt>> methods;
    // The component itself: its braces, its assignments, handlers and children.
    std::shared_ptr<ObjectNode> root;

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(StmtVisitor& visitor) const override;

    [[nodiscard]] ikisize_t line() const override;
    [[nodiscard]] ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Token> m_name;
    std::optional<ClassStmt::Base> m_base;
};

// The same members, as written (the comparison of two trees).
[[nodiscard]] bool sameMembers(const ObjectMembers& a, const ObjectMembers& b);

// Calls visit for every expression of the objects (the values, the handlers, what the repeaters repeat, the conditions),
// in source order.
void forEachObjectExpression(const ObjectMembers& members,
                             const std::function<void(const std::shared_ptr<Expr>&)>& visit);

// U31: calls visit for every object inside the members (through the repeaters and the conditions), in source order, with
// the object that has it as a child (ObjectNode::parent).
void forEachObject(const ObjectMembers& members, const std::function<void(const ObjectNode&)>& visit);

// U31 (DU15): where each object of the component is, by its index (ObjectNode::index; 0 the root, the name of the
// component): `Counter/Column/Text`, the last part of the name of each class from the component down, and `#2`, `#3`, ...
// after a path that an object before it in the source has. The objects that the code of the component makes say it (their
// origin, `source=` in the textual tree), the hot reload finds them by it.
[[nodiscard]] std::vector<std::string> componentObjectPaths(const ComponentStmt& component);

// Whether a file is a file of components (`.ikui`), by its name.
[[nodiscard]] bool isComponentFile(const std::string& name);

} // namespace compiler
} // namespace core
} // namespace ikizama
