#pragma once

// T32a: the patterns and the arms of `match`, and `match` as a value (as a statement: MatchStmt in stmt.h).
#include <ikizama/core/compiler/expr.h>

namespace ikizama {
namespace core {
namespace compiler {

// T32a: a pattern of a `match` arm, as written.
struct MatchPattern
{
    enum class Kind {
        // `_`: any value.
        Wildcard,
        // A name alone (`n`, `Dog`, `geo::Point`, `Color::Red`, `Shape::Empty`, `LIMIT`): a type, a value (a value of
        // an enum, a variant, a constant) or else a new name for any value; told apart by the analysis.
        Name,
        // `n : int`: a new name for a value of the type.
        Binding,
        // A type written as a type (`int`, `none`, `list<int>`, `string?`): a value of the type.
        Type,
        // `0`, `-1`, `2.5`, `"yes"`, `true`, `false`: an equal value.
        Literal,
        // `Shape::Circle(r)`, `Shape::Rect { width: w }`: a value of the variant, its fields matched by the elements.
        Variant,
        // `(a, _)`: a tuple, its elements matched by the elements.
        Tuple,
        // `a | b`: a value matched by one of the elements.
        Alternatives
    };

    Kind kind = Kind::Wildcard;
    ::ikizama::core::common::Span span;
    // Name, Binding: the name; Variant: the (qualified) name of the variant; Wildcard: the `_`; Tuple: the `(`.
    std::shared_ptr<Token> token;
    // Type, Binding: the type as written (resolved by the analysis), its span and the names in it.
    ::ikizama::core::common::Type writtenType;
    ::ikizama::core::common::Span typeSpan;
    std::vector<std::shared_ptr<Token>> typeNames;
    // Literal: the value (a LiteralExpr, or a UnaryExpr `-` on a number).
    std::shared_ptr<Expr> literal;
    // Variant: written with `{ }` (the fields by name, fieldNames: one per element) or with `( )` (by position).
    bool named = false;
    std::vector<std::shared_ptr<Token>> fieldNames;
    // Tuple, Variant, Alternatives.
    std::vector<MatchPattern> elements;

    // The pattern as written (for the messages).
    [[nodiscard]] std::string text() const;
    [[nodiscard]] bool operator==(const MatchPattern& other) const;
};

// T32a: what the analysis found in the pattern of an arm, used by the code generation. The value of the `match` is in a
// slot; a path (indices of elements of tuples and fields of variants, `Tuple Get`) leads to a part of it.
struct MatchTest
{
    enum class Kind {
        // `TypeTest Is` on the part: a value of the type.
        Type,
        // `==` with the constant (of type `type`, after a test of that type when the part can be of another one).
        Value
    };
    Kind kind = Kind::Type;
    std::vector<std::size_t> path;
    ::ikizama::core::common::Type type;
    ::ikizama::core::common::Variant value;
};

struct MatchAlternative
{
    // In order: the tests of a part come after the tests of the parts that hold it.
    std::vector<MatchTest> tests;
    // The part of each name of the arm (MatchArmAnalysis::names), in the same order.
    std::vector<std::vector<std::size_t>> namePaths;
};

struct MatchArmAnalysis
{
    // One per alternative of the pattern (`a | (b | c)` has three), tried in order.
    std::vector<MatchAlternative> alternatives;
    // The names that the pattern gives (the same in every alternative), with their types (empty: an error reported).
    std::vector<std::shared_ptr<Token>> names;
    std::vector<std::optional<::ikizama::core::common::Type>> nameTypes;
    // The type of the values that reach the arm (for the narrowing of a variable matched), empty when unknown.
    std::optional<::ikizama::core::common::Type> narrowed;
    // No value reaches the arm (W0010): its code is still generated.
    bool unreachable = false;
    // The pattern has an error (reported): its names are not reported as unused.
    bool failed = false;
};

// T32a: an arm of a `match`: `pattern if guard => value` (an expression) or `=> body` (a statement: a block, or an
// expression statement).
struct MatchArm
{
    MatchPattern pattern;
    // `if` and the guard, or nullptr.
    std::shared_ptr<Token> ifKeyword;
    std::shared_ptr<Expr> guard;
    std::shared_ptr<Token> arrow;
    // The value, in a `match` expression; the body, in a `match` statement.
    std::shared_ptr<Expr> value;
    std::shared_ptr<Stmt> body;
    // From the pattern to the end of the value or body.
    ::ikizama::core::common::Span span;
    // T66: for the fix that adds the arms missing after it: whether a `,` follows it, and where it starts.
    bool commaAfter = false;
    ikisize_t line = 0;
    ikisize_t column = 0;

    // Set by the analysis of the patterns (every analysis sets it again).
    [[nodiscard]] const MatchArmAnalysis& analysis() const
    {
        return m_analysis;
    }
    void setAnalysis(MatchArmAnalysis analysis) const
    {
        m_analysis = std::move(analysis);
    }

private:
    mutable MatchArmAnalysis m_analysis;
};

// T32a: `match (subject) { pattern => value, ... }` as a value.
class MatchExpr : public Expr
{
public:
    explicit MatchExpr(const std::shared_ptr<Token>& keyword,
                       const std::shared_ptr<Expr>& subject,
                       std::vector<MatchArm> arms,
                       const std::shared_ptr<Token>& closingBrace);

    [[nodiscard]] bool operator==(const Expr& other) const override;
    [[nodiscard]] bool operator!=(const Expr& other) const override;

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

    [[nodiscard]] virtual ::ikizama::core::common::Variant accept(ExprVisitor& visitor) const override;
    [[nodiscard]] virtual ikisize_t line() const override;
    [[nodiscard]] virtual ikisize_t column() const override;

private:
    std::shared_ptr<Token> m_keyword;
    std::shared_ptr<Expr> m_subject;
    std::vector<MatchArm> m_arms;
    std::shared_ptr<Token> m_closingBrace;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
