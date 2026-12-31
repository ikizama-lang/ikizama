// Parser: the statements.
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/suggestions.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/expr.h>

#include "parserguards.h"
#include "tokentext.h"

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

bool startsExpression(Token::TokenType type)
{
    switch (type) {
        case Token::TokenType::IDENTIFIER:
        case Token::TokenType::NUMBER:
        case Token::TokenType::STRING:
        case Token::TokenType::BYTES:
        case Token::TokenType::INTERPOLATION_START:
        case Token::TokenType::TYPEOF:
        case Token::TokenType::TRUE:
        case Token::TokenType::FALSE:
        case Token::TokenType::NONE:
        case Token::TokenType::LEFT_PAREN:
        case Token::TokenType::MINUS:
        case Token::TokenType::BANG:
        case Token::TokenType::FUN:
            return true;
        default:
            return false;
    }
}

} // namespace

std::shared_ptr<Stmt> Parser::expressionStatement()
{
    m_expressionStart = peek()->span().start;
    auto expr = expression();

    if (!check(Token::TokenType::SEMICOLON)) {
        auto diagnostic = expected(quoted(Token::TokenType::SEMICOLON), "after the expression");

        // U17: `component Counter : ui::Item { ... }` in a program.
        if (expr->type() == Expr::Type::VARIABLE && check(Token::TokenType::IDENTIFIER) &&
            static_cast<const VariableExpr&>(*expr).name()->lexeme().toString() == "component") {
            diagnostic.help.push_back(
                "the components are declared in files with the extension `.ikui`, which a program imports: `import "
                "\"counter.ikui\";`");
        }

        // `println 'x';`: the print statement of the versions before T27 looks like a name followed by a value.
        if (expr->type() == Expr::Type::VARIABLE && startsExpression(peek()->type())) {
            const auto name = std::static_pointer_cast<VariableExpr>(expr)->name()->lexeme().toString();

            for (const auto* function : {"println", "print"}) {
                if (editDistance(name, function) <= 2) {
                    diagnostic.help.push_back(std::string("printing is done by functions of the library `io`: `") +
                                              function + "(value);` after `import io;` and `use io::" + function +
                                              ";`, or `io::" + function + "(value);`");
                    break;
                }
            }
        }

        endOfStatement(std::move(diagnostic));
        return std::make_shared<ExpressionStmt>(expr);
    }

    std::ignore = advance();

    return std::make_shared<ExpressionStmt>(expr);
}

std::shared_ptr<Stmt> Parser::ifStatement()
{
    auto condition = parenthesizedCondition("if");

    IfStmt::IfBranchesPtrType ifBranches = std::make_shared<IfStmt::IfBranchesType>();
    IfStmt::ElseBranchPtrType elseBranch;

    ifBranches->push_back(IfStmt::IfBranchType(condition, bodyStatement()));

    while (match({Token::TokenType::ELIF}) || foreignElif()) {
        condition = parenthesizedCondition("elif");
        ifBranches->push_back(IfStmt::IfBranchType(condition, bodyStatement()));
    }

    if (match({Token::TokenType::ELSE})) {
        elseBranch = bodyStatement();
    }

    return std::make_shared<IfStmt>(ifBranches, elseBranch);
}

std::shared_ptr<Stmt> Parser::labeledLoop()
{
    const auto label = advance();
    std::ignore = expect(Token::TokenType::COLON, "after the label");

    if (match({Token::TokenType::WHILE})) {
        return whileStatement(label);
    }

    if (match({Token::TokenType::FOR})) {
        return forStatement(label);
    }

    auto diagnostic = expected("`while` or `for`", "after the label");
    diagnostic.notes.push_back("only loops can have a label");
    throw error(diagnostic);
}

void Parser::declareLabel(const std::shared_ptr<Token>& label)
{
    if (!label) {
        return;
    }

    // Labels of the enclosing loops of the same function: a loop cannot reuse one (`break @outer` would be
    // ambiguous for the reader).
    for (auto i = m_labelsStart; i < m_labels.size(); ++i) {
        if (labelName(m_labels[i]) == labelName(label)) {
            auto diagnostic =
                Diagnostic::error("E0108", "label `" + labelName(label) + "` already used by an enclosing loop");
            diagnostic.primary = Label::at(label->span(), "label already in use");
            diagnostic.secondary.push_back(Label::at(m_labels[i]->span(), "first declared here"));
            diagnostic.help.push_back("give the inner loop a different label");
            report(ParserException(label, diagnostic));
            return;
        }
    }
}

std::shared_ptr<Stmt> Parser::whileStatement(const std::shared_ptr<Token>& label)
{
    auto condition = parenthesizedCondition("while");

    declareLabel(label);
    auto body = loopBody(label);
    // The else branch runs when the loop ends without `break` (T23); a `break` in it exits an enclosing loop.
    auto elseBranch = match({Token::TokenType::ELSE}) ? statement() : nullptr;

    auto loop = std::make_shared<WhileStmt>(condition, body, elseBranch);
    loop->setLabel(label);
    return loop;
}

std::shared_ptr<Stmt> Parser::loopBody(const std::shared_ptr<Token>& label)
{
    ++m_loopDepth;

    if (label) {
        m_labels.push_back(label);
    }

    const auto leave = [&] {
        --m_loopDepth;

        if (label) {
            m_labels.pop_back();
        }
    };

    try {
        auto body = bodyStatement();
        leave();
        return body;
    } catch (...) {
        leave();
        throw;
    }
}

std::shared_ptr<Stmt> Parser::loopControlStatement()
{
    const auto keyword = previous();
    const auto isBreak = keyword->type() == Token::TokenType::BREAK;
    foreignLabel();
    const auto label = match({Token::TokenType::LABEL}) ? previous() : nullptr;

    if (m_loopDepth == 0) {
        // Reported, and the statement is kept: the rest of the program is still checked.
        const auto text = std::string(isBreak ? "break" : "continue");
        auto diagnostic = Diagnostic::error("E0106", "`" + text + "` outside of a loop");
        diagnostic.primary = Label::at(keyword->span(), "cannot `" + text + "` outside of a loop");

        if (m_functionDepth > 0) {
            diagnostic.notes.push_back("a function body is not part of the loops around its declaration");
        }

        report(ParserException(keyword, diagnostic));
    }
    else if (label) {
        checkLabelUse(label);
    }

    endOfStatement(label ? "after the label" : "after `" + std::string(isBreak ? "break" : "continue") + "`");
    return std::make_shared<LoopControlStmt>(isBreak ? Stmt::Type::Break : Stmt::Type::Continue, keyword, label);
}

void Parser::checkLabelUse(const std::shared_ptr<Token>& label)
{
    std::vector<std::string> visible;

    for (auto i = m_labelsStart; i < m_labels.size(); ++i) {
        if (labelName(m_labels[i]) == labelName(label)) {
            return;
        }

        visible.push_back(labelName(m_labels[i]));
    }

    const auto name = labelName(label);
    auto diagnostic = Diagnostic::error("E0107", "undeclared label `" + name + "`");
    diagnostic.primary = Label::at(label->span(), "not a label of an enclosing loop");
    const bool outside = std::any_of(m_labels.begin(),
                                     m_labels.begin() + static_cast<std::ptrdiff_t>(m_labelsStart),
                                     [&](const auto& outer) { return labelName(outer) == name; });
    if (outside) {
        diagnostic.notes.push_back("the loops around a function declaration are not visible in its body");
    }
    else {
        semantic::suggestName(diagnostic, name, visible);
    }

    report(ParserException(label, diagnostic));
}

std::shared_ptr<Stmt> Parser::forStatement(const std::shared_ptr<Token>& label)
{
    // T84: `for x in values { ... }`, `for (const x of values)`.
    std::shared_ptr<Stmt> foreignLoop;
    const bool bareHeader = foreignForHeader(foreignLoop);

    if (foreignLoop) {
        return foreignLoop;
    }

    const auto header = peek();
    const auto openParen = bareHeader ? header : expect(Token::TokenType::LEFT_PAREN, "after `for`");

    // T35a: `for (x in container)`, `for (a, b in container)`.
    const auto tokenAt = [this](int32_t offset) {
        const auto index = static_cast<std::size_t>(m_current + offset);
        return index < m_tokens->size() ? (*m_tokens)[index]->type() : Token::TokenType::END_OF_FILE;
    };
    // T62: a variable can be a pattern, `for ((k, v) in pairs)`, `for (i, (a, b) in pairs)`.
    const auto afterVariable = [&](int32_t at) -> int32_t {
        if (tokenAt(at) == Token::TokenType::IDENTIFIER) {
            return at + 1;
        }

        if (tokenAt(at) != Token::TokenType::LEFT_PAREN) {
            return -1;
        }

        int depth = 0;

        for (auto i = at;; ++i) {
            switch (tokenAt(i)) {
                case Token::TokenType::LEFT_PAREN:
                    ++depth;
                    break;
                case Token::TokenType::RIGHT_PAREN:
                    if (--depth == 0) {
                        return i + 1;
                    }

                    break;
                case Token::TokenType::IDENTIFIER:
                case Token::TokenType::COMMA:
                    break;
                default:
                    return -1;
            }
        }
    };
    const auto first = afterVariable(0);
    const auto second = first >= 0 && tokenAt(first) == Token::TokenType::COMMA ? afterVariable(first + 1) : -1;

    if ((first >= 0 && tokenAt(first) == Token::TokenType::IN) ||
        (second >= 0 && tokenAt(second) == Token::TokenType::IN)) {
        std::vector<std::shared_ptr<Token>> variables;
        std::vector<std::optional<Pattern>> patterns;
        const auto variable = [&] {
            if (check(Token::TokenType::LEFT_PAREN)) {
                auto pattern = parsePattern();
                variables.push_back(hiddenName("$element", pattern.span));
                patterns.emplace_back(std::move(pattern));
            }
            else {
                variables.push_back(advance());
                patterns.emplace_back();
            }
        };
        variable();

        if (match({Token::TokenType::COMMA})) {
            variable();
        }

        std::ignore = expect(Token::TokenType::IN, "after the loop variables");
        const auto inHeader = std::exchange(m_inHeader, bareHeader);
        auto iterable = expression();
        m_inHeader = inHeader;

        if (bareHeader) {
            bareForHeader(header);
        }
        else {
            std::ignore = expect(Token::TokenType::RIGHT_PAREN, "after the list or map of the loop", openParen);
        }

        declareLabel(label);
        auto body = loopBody(label);
        auto elseBranch = match({Token::TokenType::ELSE}) ? statement() : nullptr;

        auto loop = std::make_shared<ForStmt>(nullptr, nullptr, nullptr, body, elseBranch);
        loop->setLabel(label);
        loop->setIn(std::move(variables), iterable, std::move(patterns));
        return loop;
    }

    std::shared_ptr<Stmt> initializer;
    std::shared_ptr<Expr> condition;
    std::shared_ptr<Expr> increment;

    if (!match({Token::TokenType::SEMICOLON})) {
        // The `;` that ends the initializer is not recovered (T50): it is part of the header.
        ++m_forHeader;

        try {
            initializer = declarationOrExpression();
        } catch (...) {
            --m_forHeader;
            throw;
        }

        --m_forHeader;
    }

    if (!match({Token::TokenType::SEMICOLON})) {
        condition = expression();

        std::ignore = expect(Token::TokenType::SEMICOLON, "after the loop condition");
    }

    if (!match({Token::TokenType::RIGHT_PAREN})) {
        m_expressionStart = peek()->span().start;
        increment = expression();

        std::ignore = expect(Token::TokenType::RIGHT_PAREN, "after the loop increment", openParen);
    }

    declareLabel(label);
    auto body = loopBody(label);
    auto elseBranch = match({Token::TokenType::ELSE}) ? statement() : nullptr;

    auto loop = std::make_shared<ForStmt>(initializer, condition, increment, body, elseBranch);
    loop->setLabel(label);
    return loop;
}

Pattern Parser::parsePattern()
{
    // T62: `(a, (b, _))`.
    NestingGuard nesting(*this);
    Pattern pattern;
    pattern.paren = expect(Token::TokenType::LEFT_PAREN, "to start the names");

    do {
        if (check(Token::TokenType::LEFT_PAREN)) {
            pattern.elements.push_back(parsePattern());
        }
        else {
            Pattern leaf;
            leaf.name = expectName("name (or `_`)");
            leaf.span = leaf.name->span();
            pattern.elements.push_back(std::move(leaf));
        }
    } while (match({Token::TokenType::COMMA}));

    const auto close = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the names", pattern.paren);
    pattern.span = pattern.paren->span().to(close->span());

    if (pattern.elements.size() < 2) {
        auto diagnostic = Diagnostic::error("E0124", "a tuple of names needs at least two of them");
        diagnostic.primary = Label::at(pattern.span, "one name");
        diagnostic.help.push_back("a single name is written without parentheses");
        report(ParserException(pattern.paren, diagnostic));
    }

    return pattern;
}

Pattern Parser::patternOf(const Expr& expr)
{
    // T62: the left side of `(a, b) = value`: variables, `_` and tuples of them.
    Pattern pattern;
    pattern.span = expr.span();

    if (const auto* variable = dynamic_cast<const VariableExpr*>(&expr);
        variable && labelName(variable->name()) != "this" && variable->typeArguments().empty()) {
        pattern.name = variable->name();
        return pattern;
    }

    if (const auto* tuple = dynamic_cast<const TupleExpr*>(&expr)) {
        pattern.paren = tuple->paren();

        for (const auto& element : tuple->elements()) {
            pattern.elements.push_back(patternOf(*element));
        }

        return pattern;
    }

    auto diagnostic = Diagnostic::error("E0125", "only variables can take the elements of a tuple");
    diagnostic.primary = Label::at(expr.span(), "not a variable");
    diagnostic.help.push_back("assign it on its own: `(a, b) = t;` then `x.field = b;`");
    throw ParserException(previous(), diagnostic);
}

std::shared_ptr<Token> Parser::hiddenName(const char* name, const Span& span) const
{
    // A name that the source cannot write (`$`): the value of a pattern (T62).
    // Unique in its scope: with the offset of the pattern.
    const auto& at = peek();
    return std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                   at->line(),
                                   at->column(),
                                   span.start,
                                   Variant(RawString(name) + std::to_string(span.start)),
                                   span);
}

std::shared_ptr<Stmt> Parser::returnStatement()
{
    const auto keyword = previous();
    std::shared_ptr<Expr> value;

    if (!check(Token::TokenType::SEMICOLON)) {
        value = expression();
    }

    endOfStatement(value ? "after the return value" : "after `return`");
    return std::make_shared<ReturnStmt>(value, keyword);
}

std::shared_ptr<Stmt> Parser::tryStatement()
{
    const auto keyword = previous();
    const auto block = [&](const std::string& context) {
        const auto start = peek()->span().start;
        std::ignore = expect(Token::TokenType::LEFT_BRACE, context);
        return spanned(blockStatement(), start);
    };

    auto body = block("after `try`");

    std::shared_ptr<Token> catchKeyword;
    std::shared_ptr<Token> catchName;
    std::shared_ptr<Stmt> catchBody;

    if (match({Token::TokenType::CATCH})) {
        catchKeyword = previous();

        if (match({Token::TokenType::LEFT_PAREN})) {
            const auto openParen = previous();
            catchName = foreignCatch();

            if (!catchName) {
                catchName = expectName("name of the error");
            }

            std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "after the name of the error", openParen);
        }

        catchBody = block("after `catch`");
    }

    std::shared_ptr<Token> finallyKeyword;
    std::shared_ptr<Stmt> finallyBody;

    if (match({Token::TokenType::FINALLY})) {
        finallyKeyword = previous();
        finallyBody = block("after `finally`");
    }

    if (!catchBody && !finallyBody) {
        auto diagnostic = expected("`catch` or `finally`", "after the block of `try`");
        diagnostic.code = "E0118";
        diagnostic.message = "`try` without `catch` or `finally`";
        diagnostic.secondary.push_back(Label::at(keyword->span(), "this `try` catches nothing"));
        diagnostic.help.push_back("add `catch (e) { ... }` to handle the runtime errors, or `finally { ... }`");
        throw error(diagnostic);
    }

    return std::make_shared<TryStmt>(keyword, body, catchKeyword, catchName, catchBody, finallyKeyword, finallyBody);
}

std::shared_ptr<Stmt> Parser::panicStatement()
{
    const auto keyword = previous();
    panicMacro();
    auto value = expression();
    endOfStatement("after the value of `panic`");
    return std::make_shared<PanicStmt>(value, keyword);
}

std::shared_ptr<Stmt> Parser::yieldStatement()
{
    // T43: `yield value;`, `yield* values;` (a `for` over the values that yields each one).
    const auto keyword = previous();
    m_sawYield = true;
    const auto star = match({Token::TokenType::STAR}) ? previous() : nullptr;
    auto value = expression();
    endOfStatement(star ? "after the values of `yield*`" : "after the value of `yield`");

    if (!star) {
        return std::make_shared<YieldStmt>(value, keyword);
    }

    const auto element = hiddenName("$yield", star->span());
    auto variable = std::make_shared<VariableExpr>(element);
    variable->setSpan(value->span());
    auto inner = std::make_shared<YieldStmt>(variable, keyword);
    inner->setSpan(Span{keyword->span().start, value->span().end, keyword->span().fileId});
    auto loop = std::make_shared<ForStmt>(nullptr, nullptr, nullptr, inner, nullptr);
    loop->setIn({element}, value);
    loop->setSpan(inner->span());
    return std::make_shared<YieldStmt>(value, keyword, star, loop);
}

std::shared_ptr<Stmt> Parser::blockStatement()
{
    const auto openBrace = previous();
    auto statements = std::make_shared<std::vector<std::shared_ptr<Stmt>>>();

    ++m_blockDepth;

    while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd() && m_errors.size() < MAX_ERRORS) {
        // A statement with a syntax error is dropped: no null statements in the AST.
        if (auto stmt = declaration(); stmt) {
            statements->push_back(stmt);
        }
    }

    --m_blockDepth;

    const auto closingBrace = expect(Token::TokenType::RIGHT_BRACE, "to close the block", openBrace);
    return std::make_shared<BlockStmt>(statements, closingBrace);
}

std::shared_ptr<Stmt> Parser::declarationOrExpression()
{
    // Initializer of a `for`: errors propagate to the enclosing declaration(), which drops the whole loop.
    const auto start = peek()->span().start;

    if (match({Token::TokenType::VAR})) {
        return spanned(varDeclarationStatement(false), start);
    }

    if (auto foreign = foreignVariable()) {
        return spanned(foreign, start);
    }

    return spanned(expressionStatement(), start);
}
