#pragma once

// T52: the formatter walks the syntax tree to know the structure of the code (statements, blocks, lists, operators),
// and writes the tokens of the source in their order, with a cursor: every token is written once, with its own text and
// its comments. Only the spaces and the line breaks between them are its choice. The text is checked at the end: scanned
// again, it must give the same tokens and comments.
#include "formatdoc.h"

#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/token.h>

#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::core::compiler::format {

using namespace common;
using TT = Token::TokenType;

// Where tokens are written without a dedicated layout: the code, or a type (where `<` and `>` are brackets and `:` has a
// space on both sides, as in `<T : ordered>`).
enum class Context {
    Code,
    Type
};

// Comments on one line (or a block comment and what follows it on its last line), written together.
struct CommentRun
{
    std::string text;
    int line = 0;
    int endLine = 0;
    // Nothing before it on its line.
    bool ownLine = false;
    // Nothing after it on its line.
    bool endsLine = false;
    // An empty line before it.
    bool blankBefore = false;
};

struct TokenInfo
{
    std::string text;
    int line = 0;
    int endLine = 0;
    // The comments before the token, and the ones after it on its line (taken from the next token, which the scanner
    // gives them to).
    std::vector<CommentRun> leading;
    std::vector<CommentRun> trailing;
    // An empty line between the token and what is before it (a comment or a token).
    bool blankBefore = false;
    bool leadingWritten = false;
};

std::string utf8(const UnicodeString& source, int32_t start, int32_t end);

class Formatter
{
public:
    Formatter(const UnicodeString& source, std::vector<std::shared_ptr<Token>> tokens);
    Doc program(const std::vector<std::shared_ptr<Stmt>>& statements);

    // U19: the members of the only component of the source, or of its only object, without what is around them.
    Doc members(const ComponentStmt& component, const ObjectNode& object);

private:
    // --- Tokens and comments ---------------------------------------------------------------------------------------

    void prepare();
    [[noreturn]] void fail(const std::string& what) const;
    [[nodiscard]] const Token& peek(std::size_t ahead = 0) const;
    [[nodiscard]] TT peekType(std::size_t ahead = 0) const;
    [[nodiscard]] int32_t peekStart() const;
    [[nodiscard]] bool at(TT type) const;

    // The comments before a token (written once: a list writes the ones of its closing bracket inside it).
    // dangling: the comments before a closing bracket, written after the last item, before its line break: one after
    // code goes at the end of the line.
    Doc leadingComments(std::size_t index, bool dangling = false);
    Doc tokenDoc(std::size_t index);
    Doc takeAny();
    Doc take(TT type);
    Doc takeIf(TT type);

    // The tokens that start before a position, spaced by spaceBetween().
    Doc glue(int32_t end, Context context);

    // The tokens up to one of the stops outside brackets (`<` and `>` are brackets in a type).
    Doc glueUntil(std::initializer_list<TT> stops, Context context);

    // Whether the last type written ended with the `=` of a value (`list<int>= []`).
    [[nodiscard]] bool typeTookEquals() const;
    Doc glueToken(bool first, Context context);

    // The words before a declaration (modifiers), and a space after them.
    static Doc spaced(Doc words);

    // --- Statements ------------------------------------------------------------------------------------------------

    // Statements, one per line, with the empty lines of the source between them (one at most).
    Doc statementList(const std::vector<std::shared_ptr<Stmt>>& statements);

    // Whether the source has an empty line before the next token or its first comment.
    [[nodiscard]] bool blankBeforeNext() const;

    // The line break between two statements; a space in a handler written on one line (U19).
    [[nodiscard]] Doc nextLine(bool blank = false) const;

    // `{`, the items one per line, `}`: an empty block is `{}`.
    Doc braced(const std::function<Doc()>& items, bool empty);
    Doc block(const Stmt& stmt);

    // The body of `if`, `while`, `for`: a block after a space, another statement on the same line when it fits.
    Doc body(const Stmt& stmt);

    // `#[...]` before a declaration, each on its own line; before a value of an enum (sameLine), on its line.
    Doc attributes(const Attributes& list, bool sameLine = false);
    Doc statement(const Stmt& stmt);
    Doc statementBody(const Stmt& stmt);

    // `@outer: ` before a loop.
    Doc label();

    // `(condition)` of `if`, `while`, `match`.
    Doc condition(const Expr& expr);
    Doc elseBranch(const std::shared_ptr<Stmt>& branch);
    Doc ifStatement(const IfStmt& stmt);
    Doc forStatement(const ForStmt& stmt);
    Doc tryStatement(const TryStmt& stmt);

    // `var x : T = value;`, `const (a, b) = value;` (also the static fields of a class).
    Doc variable(const VarDeclarationStmt& stmt);

    // ` : type`, up to what follows the type.
    Doc typeAnnotation();

    // The value after `=` or `return`: after a space; a value that does not break inside moves to the next line
    // when it does not fit.
    Doc assigned(const Expr& expr);
    Doc function(const FunDeclarationStmt& stmt);

    // `(name : type = default, ...)` of a function or a lambda.
    Doc parameters(const FunDeclarationStmt& stmt);

    // `open item, item close`: on one line, or one item per line when it does not fit (always with a trailing comma,
    // which is kept).
    Doc list(TT open, TT close, std::size_t count, const std::function<Doc(std::size_t)>& item);

    // A list in brackets: broken by a trailing comma or by a comment inside, which does not break the groups around it
    // (the call around it keeps it on its line: `f([` ... `])`).
    static Doc bracketed(Doc content, bool trailingComma);
    Doc classDeclaration(const ClassStmt& stmt);
    Doc field(const ClassStmt::Field& field);

    // `var name : type = value;`, `property name : type = value;`.
    Doc fieldWithValue(const std::shared_ptr<Expr>& value);

    // --- Components (U19) ------------------------------------------------------------------------------------------

    // A member of an object, or a declaration of the component, where it starts.
    struct Member
    {
        int32_t position;
        std::function<Doc()> doc;
    };

    Doc component(const ComponentStmt& stmt);
    std::vector<Member> membersOf(const ComponentStmt& stmt);
    std::vector<Member> membersOf(const ObjectMembers& written);
    Doc signal(const ComponentStmt::Signal& signal);

    // The members, one per line with the empty lines of the source between them, or on one line.
    Doc membersList(const std::vector<Member>& members, bool oneLine);

    // The token that closes the brace at the next token.
    [[nodiscard]] std::size_t closingBrace() const;

    // Whether the source has the braces that open at the next token on one line.
    [[nodiscard]] bool bracesOnOneLine() const;

    // What write() writes, up to a token, with the comments after that token at the end of the line and outside of it: they
    // do not break a group on one line.
    Doc withCommentsAfter(std::size_t last, const std::function<Doc()>& write);

    // `{ members }`: on one line when the source has them so and they fit, else one per line; a component always.
    Doc objectBraces(const std::vector<Member>& members, bool component = false);
    Doc objectMember(const ObjectMember& member);
    Doc objectBlock(const ObjectBlock& block);

    // `if (a) ui::Text { } else ui::Text { }`: on one line when the source has it so and it fits, else each branch on its
    // own line.
    Doc objectCondition(const ConditionMember& member);

    // `onMoved(event) { ... }`: its block is on one line when the source has it so and it fits.
    Doc handler(const HandlerMember& member);

    // The block on one line (the cursor stays before it), or nullptr when it cannot be: a comment, a list that its
    // trailing comma breaks, a `match` statement.
    Doc blockOnOneLine(const Stmt& body);

    // `enum Name { A, B }`: on one line when it fits, one value per line otherwise or after a trailing comma.
    Doc enumDeclaration(const EnumStmt& stmt);

    // --- Expressions -----------------------------------------------------------------------------------------------

    // indented: a chain of operators indents its next lines (not when the value already starts a line of its own).
    Doc expression(const Expr& expr, bool indented = true);
    Doc expressionBody(const Expr& expr, bool indented);

    // `a + b + c`: the operands of a chain of operators of the same precedence break after their operator.
    Doc operatorChain(const Expr& expr, bool indented);

    // `x = value`, `p.x += 1`, `a[i] = value`; a compound assignment is a binary operation on the target in the tree.
    Doc assignmentDoc(const Expr& expr, const std::shared_ptr<Expr>& value, const Expr* object);
    Doc indexDoc(const IndexExpr& index);
    Doc call(const CallExpr& call);

    // `(a, name: b)` of a call.
    Doc arguments(const CallExpr& call);

    // `words.filter(...).sorted().join(" ")`: a chain of at least three method calls breaks before each `.` when it
    // does not fit (the property accesses at its start stay with the value: `this.items.filter(...)`). nullptr for a
    // shorter chain.
    Doc memberChain(const CallExpr& outer);
    Doc interpolation(const InterpolationExpr& expr);
    Doc lambda(const FunctionExpr& expr);

    // `if (a) x else y`: on one line when it fits, else a line per branch (`else if` goes on with the same chain), the
    // value on the line of its condition when it fits there.
    Doc ifExpression(const IfExpr& expr);
    Doc branchValue(const Expr& value);

    // `match (value) { arms }`: one arm per line; a `match` expression stays on one line when it fits and its last
    // arm has no comma.
    Doc matchDoc(const Expr& subject, const std::vector<MatchArm>& arms, bool isExpression);
    Doc arm(const MatchArm& arm);

    // Where the pattern itself starts, after the parentheses around it.
    static int32_t patternStart(const MatchPattern& pattern);
    Doc pattern(const MatchPattern& pattern);

    // `{ width: w, height }` of a variant pattern.
    Doc variantFields(const MatchPattern& pattern);

    const UnicodeString& m_source;
    std::vector<std::shared_ptr<Token>> m_tokens;
    std::vector<TokenInfo> m_info;
    std::size_t m_next = 0;
    // The last token written, and whether it is a prefix operator (glue()).
    TT m_lastType = TT::END_OF_FILE;
    bool m_unary = false;
    // U19: writing the block of a handler on one line.
    bool m_oneLine = false;
};

} // namespace ikizama::core::compiler::format
