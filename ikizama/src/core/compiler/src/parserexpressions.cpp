// Parser: the expressions.
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/expr.h>

#include "parserguards.h"
#include "tokentext.h"

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

std::shared_ptr<Expr> Parser::finish(std::shared_ptr<Expr> node,
                                     int32_t start,
                                     std::initializer_list<const Expr*> children)
{
    int depth = 0;

    for (const auto* child : children) {
        if (child) {
            depth = std::max(depth, child->depth());
        }
    }

    return finish(std::move(node), start, depth);
}

std::shared_ptr<Expr> Parser::finish(std::shared_ptr<Expr> node, int32_t start, int childrenDepth)
{
    std::ignore = spanned(node, start);
    node->setDepth(childrenDepth + 1);

    if (node->depth() > MAX_EXPRESSION_DEPTH) {
        auto diagnostic = Diagnostic::error(
            "E0104",
            "the expression is too deeply nested (more than " + std::to_string(MAX_EXPRESSION_DEPTH) + " levels)");
        diagnostic.primary = Label::at(node->span());
        diagnostic.help.push_back("split it using intermediate variables");
        throw ParserException(previous(), diagnostic);
    }

    return node;
}

std::shared_ptr<Expr> Parser::finishChain(std::shared_ptr<Expr> node, int32_t start)
{
    // The left operand of a chain node does not add a level when it is a chain node too: chains are walked
    // with a loop (T16b, Expr::depth()).
    const auto& left = *chainLeft(*node);
    const int leftDepth = isChainNode(left) ? left.depth() - 1 : left.depth();
    const int childrenDepth = std::max(leftDepth, chainRight(*node)->depth());
    return finish(std::move(node), start, childrenDepth);
}

std::shared_ptr<Expr> Parser::expression()
{
    NestingGuard nesting(*this);
    return assignment();
}

std::shared_ptr<Expr> Parser::assignment()
{
    auto expr = operatorOr();

    if (foreignOperatorFollows()) {
        return foreignOperator(expr);
    }

    // T57: `user?.name = v`: the assignment is the end of the chain (nothing is assigned when the chain stops).
    std::shared_ptr<Expr> chain;

    if (expr->type() == Expr::Type::OPTIONAL_CHAIN &&
        (check(Token::TokenType::EQUAL) || check(Token::TokenType::PLUS_EQUAL) ||
         check(Token::TokenType::MINUS_EQUAL) || check(Token::TokenType::STAR_EQUAL) ||
         check(Token::TokenType::SLASH_EQUAL) || check(Token::TokenType::PERCENT_EQUAL) ||
         check(Token::TokenType::AMPERSAND_EQUAL) || check(Token::TokenType::PIPE_EQUAL) ||
         check(Token::TokenType::CARET_EQUAL) || check(Token::TokenType::LESS_LESS_EQUAL) ||
         check(Token::TokenType::GREATER_GREATER_EQUAL))) {
        chain = expr;
        expr = std::static_pointer_cast<OptionalChainExpr>(expr)->chain();
    }

    const auto chained = [&chain](std::shared_ptr<Expr> node) -> std::shared_ptr<Expr> {
        if (!chain) {
            return node;
        }

        auto wrapped = std::make_shared<OptionalChainExpr>(node);
        wrapped->setSpan(node->span());
        wrapped->setDepth(node->depth());
        return wrapped;
    };

    if (match({Token::TokenType::EQUAL})) {
        auto equals = previous();
        // Right-associative (`a = b = c`): each `=` is a level of recursion, here and in the compiler.
        NestingGuard nesting(*this);
        auto value = assignment();

        if (expr->type() == Expr::Type::VARIABLE &&
            labelName(std::static_pointer_cast<VariableExpr>(expr)->name()) != "this") {
            auto name = std::static_pointer_cast<VariableExpr>(expr)->name();
            return finish(std::make_shared<AssignmentExpr>(value, name), expr->span().start, {value.get()});
        }

        if (expr->type() == Expr::Type::TUPLE && !chain) {
            // T62: `(a, b) = (b, a)`.
            return finish(
                std::make_shared<DestructureExpr>(patternOf(*expr), equals, value), expr->span().start, {value.get()});
        }

        if (expr->type() == Expr::Type::INDEX) {
            // T35a: an element of a list or a map.
            const auto index = std::static_pointer_cast<IndexExpr>(expr);
            return chained(finish(std::make_shared<IndexExpr>(index->object(), index->bracket(), index->index(), value),
                                  expr->span().start,
                                  {index->object().get(), index->index().get(), value.get()}));
        }

        if (expr->type() == Expr::Type::GET) {
            // T34a: a field.
            const auto get = std::static_pointer_cast<GetExpr>(expr);
            return chained(finish(std::make_shared<SetExpr>(get->object(), get->name(), value),
                                  expr->span().start,
                                  {get->object().get(), value.get()}));
        }

        auto diagnostic = Diagnostic::error("E0103", "invalid left-hand side of assignment");
        diagnostic.primary = Label::at(equals->span());
        diagnostic.secondary.push_back(Label::at(expr->span(), "cannot assign to this expression"));
        diagnostic.help.push_back("only variables can be assigned; to compare two values use `==`");
        throw ParserException(equals, diagnostic);
    }

    // T41: `x op= v` is `x = x op v`, the target evaluated once.
    if (match({Token::TokenType::PLUS_EQUAL,
               Token::TokenType::MINUS_EQUAL,
               Token::TokenType::STAR_EQUAL,
               Token::TokenType::SLASH_EQUAL,
               Token::TokenType::PERCENT_EQUAL,
               Token::TokenType::AMPERSAND_EQUAL,
               Token::TokenType::PIPE_EQUAL,
               Token::TokenType::CARET_EQUAL,
               Token::TokenType::LESS_LESS_EQUAL,
               Token::TokenType::GREATER_GREATER_EQUAL})) {
        const auto compound = previous();
        NestingGuard nesting(*this);
        auto value = assignment();
        // The binary operator, with the span of the compound one.
        Token::TokenType binary = Token::TokenType::PLUS;

        switch (compound->type()) {
            case Token::TokenType::MINUS_EQUAL:
                binary = Token::TokenType::MINUS;
                break;
            case Token::TokenType::STAR_EQUAL:
                binary = Token::TokenType::STAR;
                break;
            case Token::TokenType::SLASH_EQUAL:
                binary = Token::TokenType::SLASH;
                break;
            case Token::TokenType::PERCENT_EQUAL:
                binary = Token::TokenType::PERCENT;
                break;
            case Token::TokenType::AMPERSAND_EQUAL:
                binary = Token::TokenType::AMPERSAND;
                break;
            case Token::TokenType::PIPE_EQUAL:
                binary = Token::TokenType::PIPE;
                break;
            case Token::TokenType::CARET_EQUAL:
                binary = Token::TokenType::CARET;
                break;
            case Token::TokenType::LESS_LESS_EQUAL:
                binary = Token::TokenType::LESS_LESS;
                break;
            case Token::TokenType::GREATER_GREATER_EQUAL:
                binary = Token::TokenType::GREATER_GREATER;
                break;
            default:
                break;
        }

        const auto op = std::make_shared<Token>(
            binary, compound->line(), compound->column(), compound->position(), Variant(), compound->span());
        const auto start = expr->span().start;
        const auto isThis = expr->type() == Expr::Type::VARIABLE &&
                            labelName(std::static_pointer_cast<VariableExpr>(expr)->name()) == "this";
        if ((expr->type() == Expr::Type::VARIABLE && !isThis) || expr->type() == Expr::Type::INDEX ||
            expr->type() == Expr::Type::GET) {
            // The current value (the target read) and the operator applied to it.
            auto operation = finishChain(std::make_shared<BinaryExpr>(expr, value, op), start);

            if (expr->type() == Expr::Type::VARIABLE) {
                const auto name = std::static_pointer_cast<VariableExpr>(expr)->name();
                return finish(std::make_shared<AssignmentExpr>(operation, name), start, {operation.get()});
            }

            if (expr->type() == Expr::Type::INDEX) {
                const auto index = std::static_pointer_cast<IndexExpr>(expr);
                auto node = std::make_shared<IndexExpr>(index->object(), index->bracket(), index->index(), operation);
                node->setCompound(true);
                return chained(finish(node, start, {operation.get()}));
            }

            const auto get = std::static_pointer_cast<GetExpr>(expr);
            auto node = std::make_shared<SetExpr>(get->object(), get->name(), operation);
            node->setCompound(true);
            return chained(finish(node, start, {operation.get()}));
        }

        auto diagnostic = Diagnostic::error("E0103", "invalid left-hand side of assignment");
        diagnostic.primary = Label::at(compound->span());
        diagnostic.secondary.push_back(Label::at(expr->span(), "cannot assign to this expression"));
        diagnostic.help.push_back("only variables, fields and elements can be assigned");
        throw ParserException(compound, diagnostic);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::equality()
{
    auto expr = comparison();

    while (match({Token::TokenType::BANG_EQUAL,
                  Token::TokenType::EQUAL_EQUAL,
                  Token::TokenType::BANG_EQUAL_EQUAL,
                  Token::TokenType::EQUAL_EQUAL_EQUAL})) {
        const auto token = previous();
        const auto start = expr->span().start;
        auto right = comparison();
        expr = finishChain(std::make_shared<BinaryExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::comparison()
{
    auto expr = coalesce();

    while (true) {
        // T84: `x in values`, `x instanceof T`.
        if (membershipFollows()) {
            expr = membership(expr);
            continue;
        }

        const bool isTest = instanceofFollows();

        if (!isTest && !match({Token::TokenType::GREATER,
                               Token::TokenType::GREATER_EQUAL,
                               Token::TokenType::LESS,
                               Token::TokenType::LESS_EQUAL,
                               Token::TokenType::IS})) {
            break;
        }

        const auto token = isTest ? instanceofKeyword() : previous();
        const auto start = expr->span().start;

        if (token->type() == Token::TokenType::IS) {
            // T32: `x is T`.
            const auto typeStart = peek()->span().start;
            const auto typeNamesMark = m_typeNames.size();
            const auto inTypeTest = std::exchange(m_inTypeTest, true);
            const auto type = parseTypeSignature();
            m_inTypeTest = inTypeTest;
            const Span typeSpan{typeStart, previous()->span().end, previous()->span().fileId};
            expr = finish(std::make_shared<IsExpr>(expr, token, type, typeSpan, typeNamesSince(typeNamesMark)),
                          start,
                          {expr.get()});
            continue;
        }

        auto right = coalesce();
        expr = finishChain(std::make_shared<BinaryExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::coalesce()
{
    // T57: `a ?? b`, between the comparisons and the bitwise operators (`count ?? 0 < limit` compares the value).
    auto expr = bitOr();

    while (elvisFollows() || match({Token::TokenType::QUESTION_QUESTION})) {
        // T84: `a ?: b`.
        const auto token = elvisFollows() ? elvis() : previous();
        const auto start = expr->span().start;
        auto right = bitOr();
        expr = finishChain(std::make_shared<LogicalExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::bitOr()
{
    auto expr = bitXor();

    while (match({Token::TokenType::PIPE})) {
        const auto token = previous();
        const auto start = expr->span().start;
        auto right = bitXor();
        expr = finishChain(std::make_shared<BinaryExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::bitXor()
{
    auto expr = bitAnd();

    while (match({Token::TokenType::CARET})) {
        const auto token = previous();
        const auto start = expr->span().start;
        auto right = bitAnd();
        expr = finishChain(std::make_shared<BinaryExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::bitAnd()
{
    auto expr = shift();

    while (match({Token::TokenType::AMPERSAND})) {
        const auto token = previous();
        const auto start = expr->span().start;
        auto right = shift();
        expr = finishChain(std::make_shared<BinaryExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::shift()
{
    auto expr = term();

    while (match({Token::TokenType::LESS_LESS, Token::TokenType::GREATER_GREATER})) {
        const auto token = previous();
        const auto start = expr->span().start;
        auto right = term();
        expr = finishChain(std::make_shared<BinaryExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::term()
{
    auto expr = factor();

    while (match({Token::TokenType::MINUS, Token::TokenType::PLUS})) {
        const auto token = previous();
        const auto start = expr->span().start;
        auto right = factor();
        expr = finishChain(std::make_shared<BinaryExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::factor()
{
    auto expr = unary();

    while (match({Token::TokenType::SLASH, Token::TokenType::STAR, Token::TokenType::PERCENT})) {
        const auto token = previous();
        const auto start = expr->span().start;
        // T84: `a ** b`.
        const bool power = token->type() == Token::TokenType::STAR && check(Token::TokenType::STAR) && adjacentAt(0);
        auto right = power ? powerOperand(token) : unary();
        expr = finishChain(std::make_shared<BinaryExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::unary()
{
    if (auto foreign = foreignPrefix()) {
        return foreign;
    }

    if (match({Token::TokenType::BANG, Token::TokenType::MINUS, Token::TokenType::TILDE})) {
        const auto token = previous();
        NestingGuard nesting(*this);
        auto right = unary();
        return finish(std::make_shared<UnaryExpr>(right, token), token->span().start, {right.get()});
    }

    return call();
}

std::shared_ptr<Expr> Parser::call()
{
    return callOf(primary());
}

std::shared_ptr<Expr> Parser::callOf(std::shared_ptr<Expr> callee)
{
    // T57: a `?.` in the chain makes it an OptionalChainExpr.
    bool chained = false;

    // Calls and member accesses (T34a) can be chained: f(1)(2) calls the function returned by f(1), a.b.c() calls
    // the method c of the field b of a.
    while (true) {
        // T84: the operators of other languages; what is not a part of the call is left to the callers.
        if (ternaryFollows() || elvisFollows() || dottedRangeFollows()) {
            break;
        }

        if (incrementFollows()) {
            callee = increment(callee);
            break;
        }

        if (assertionFollows()) {
            noneAssertion();
            continue;
        }

        if (check(Token::TokenType::AS)) {
            callee = asConversion(callee);
            continue;
        }

        if (match({Token::TokenType::DOT})) {
            // T62: `t.0`, an element of a tuple (a number: the scanner reads only its digits after a `.`).
            const auto name =
                check(Token::TokenType::IDENTIFIER) || check(Token::TokenType::NUMBER) ? advance() : missingMember();
            const auto start = callee->span().start;
            const auto depth = callee->depth();
            auto get = std::make_shared<GetExpr>(callee, name);

            // T35: `box.map<string>(f)`.
            if (name->type() == Token::TokenType::IDENTIFIER && check(Token::TokenType::LESS) &&
                typeArgumentsFollow()) {
                typeArguments(*get);
                callee = finish(get, start, depth);
                callee->setSpan(Span{start, get->typeArgumentsSpan()->end, get->typeArgumentsSpan()->fileId});
                continue;
            }

            callee = finish(get, start, depth);
            continue;
        }

        if (match({Token::TokenType::LEFT_SQUARE})) {
            // T35a: `container[index]`.
            const auto bracket = previous();

            if (auto slice = foreignSlice(callee, bracket)) {
                callee = slice;
                continue;
            }

            auto index = expression();
            std::ignore = expectClosing(Token::TokenType::RIGHT_SQUARE, "to close the index", bracket);
            const auto start = callee->span().start;
            const auto depth = std::max(callee->depth(), index->depth());
            callee = finish(std::make_shared<IndexExpr>(callee, bracket, index), start, depth);
            continue;
        }

        if (match({Token::TokenType::QUESTION})) {
            // T42: `f()?`; T57: `x?.m`, the propagation or the optional chaining.
            const auto start = callee->span().start;
            const auto depth = callee->depth();
            auto propagate = std::make_shared<PropagateExpr>(callee, previous());

            if (check(Token::TokenType::DOT)) {
                propagate->setChainable(true);
                chained = true;
            }

            callee = finish(propagate, start, depth);
            continue;
        }

        if (!match({Token::TokenType::LEFT_PAREN})) {
            break;
        }

        const auto openParen = previous();
        CallExpr::ArgumentsPtrType arguments = std::make_shared<CallExpr::ArgumentsType>();
        // T63: `name: value`, after the positional arguments.
        std::vector<std::shared_ptr<Token>> names;
        std::shared_ptr<Token> firstName;

        if (!check(Token::TokenType::RIGHT_PAREN)) {
            do {
                if (arguments->size() >= 255) {
                    auto diagnostic = Diagnostic::error("E0102", "a call cannot have more than 255 arguments");
                    diagnostic.primary = Label::at(peek()->span());
                    throw ParserException(peek(), diagnostic);
                }

                const auto next = static_cast<std::size_t>(m_current + 1);
                std::shared_ptr<Token> name;

                if (check(Token::TokenType::IDENTIFIER) && next < m_tokens->size() &&
                    (*m_tokens)[next]->type() == Token::TokenType::COLON) {
                    name = advance();
                    std::ignore = advance();

                    if (!firstName) {
                        firstName = name;
                    }
                }

                const auto start = peek();
                arguments->push_back(expression());

                if (!name && firstName) {
                    auto diagnostic =
                        Diagnostic::error("E0121", "a positional argument cannot follow a named argument");
                    diagnostic.primary = Label::at(start->span().to(previous()->span()), "a positional argument");
                    diagnostic.secondary.push_back(Label::at(firstName->span(), "the first named argument"));
                    diagnostic.help.push_back(
                        "give its name too (`name: value`), or move it before the named arguments");
                    report(ParserException(start, diagnostic));
                }

                names.push_back(name);
            } while (match({Token::TokenType::COMMA}) && !lastComma("argument", "the arguments of a call"));
        }

        auto paren = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the argument list", openParen);

        const auto start = callee->span().start;
        auto node = std::make_shared<CallExpr>(callee, paren, arguments);

        if (firstName) {
            node->setArgumentNames(std::move(names));
        }

        int depth = callee->depth();

        for (const auto& argument : *arguments) {
            depth = std::max(depth, argument->depth());
        }

        callee = finish(node, start, depth);
    }

    if (chained) {
        const auto start = callee->span().start;
        const auto depth = callee->depth();
        return finish(std::make_shared<OptionalChainExpr>(callee), start, depth);
    }

    return callee;
}

std::shared_ptr<Expr> Parser::interpolation()
{
    // T44a: the scanner closes every interpolated string with an INTERPOLATION_END, also when it is not terminated.
    const auto start = previous();
    std::vector<RawString> texts{start->lexeme().toString()};
    std::vector<InterpolationExpr::Placeholder> placeholders;
    int depth = 0;

    while (true) {
        InterpolationExpr::Placeholder placeholder;
        placeholder.value = expression();
        depth = std::max(depth, placeholder.value->depth());

        if (match({Token::TokenType::FORMAT_SPEC})) {
            placeholder.spec = previous();
        }

        placeholders.push_back(std::move(placeholder));

        if (!check(Token::TokenType::INTERPOLATION_MIDDLE) && !check(Token::TokenType::INTERPOLATION_END)) {
            recover(expected("`}`", "to close the placeholder", start));
            // Skipped up to the end of the placeholder (of this string: the nested ones are skipped whole).
            int nested = 0;

            while (!isAtEnd() && (nested > 0 || (!check(Token::TokenType::INTERPOLATION_MIDDLE) &&
                                                 !check(Token::TokenType::INTERPOLATION_END)))) {
                if (check(Token::TokenType::INTERPOLATION_START)) {
                    ++nested;
                }
                else if (check(Token::TokenType::INTERPOLATION_END)) {
                    --nested;
                }

                std::ignore = advance();
            }

            if (isAtEnd()) {
                texts.emplace_back();
                break;
            }
        }

        const auto text = advance();
        texts.push_back(text->lexeme().toString());

        if (text->type() == Token::TokenType::INTERPOLATION_END) {
            break;
        }
    }

    return finish(std::make_shared<InterpolationExpr>(start, std::move(texts), std::move(placeholders)),
                  start->span().start,
                  depth);
}

std::shared_ptr<Expr> Parser::primary()
{
    if (match({Token::TokenType::FALSE,
               Token::TokenType::TRUE,
               Token::TokenType::NONE,
               Token::TokenType::NUMBER,
               Token::TokenType::STRING,
               // T65.
               Token::TokenType::BYTES})) {
        const auto token = previous();
        return finish(std::make_shared<LiteralExpr>(token), token->span().start, {});
    }

    if (match({Token::TokenType::INTERPOLATION_START})) {
        return interpolation();
    }

    if (match({Token::TokenType::TYPEOF})) {
        // T30: `typeof(expr)`.
        const auto keyword = previous();

        if (auto operand = bareTypeof(keyword)) {
            return finish(std::make_shared<TypeofExpr>(keyword, operand), keyword->span().start, {operand.get()});
        }

        const auto openParen = expect(Token::TokenType::LEFT_PAREN, "after `typeof`");
        auto operand = expression();
        std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close `typeof(`", openParen);
        return finish(std::make_shared<TypeofExpr>(keyword, operand), keyword->span().start, {operand.get()});
    }

    if (match({Token::TokenType::FUN})) {
        // T56: `fun (x : int) : int { ... }`.
        return functionExpression(previous(), false);
    }

    if (match({Token::TokenType::IF})) {
        // T56: `if (c) a else b`.
        return ifExpression();
    }

    if (match({Token::TokenType::MATCH})) {
        // T32a: `match (x) { pattern => value, }`.
        return matchExpression();
    }

    if (check(Token::TokenType::LEFT_PAREN) && shortFunctionFollows()) {
        // T56: `(x) => x * 2`.
        return functionExpression(advance(), true);
    }

    if (match({Token::TokenType::LEFT_PAREN})) {
        const auto openParen = previous();
        auto expr = expression();

        if (match({Token::TokenType::COMMA})) {
            // T62: `(a, b)`, a tuple.
            std::vector<std::shared_ptr<Expr>> elements{expr};
            int depth = expr->depth();

            if (check(Token::TokenType::RIGHT_PAREN)) {
                auto diagnostic = Diagnostic::error("E0124", "a tuple needs at least two elements");
                diagnostic.primary = Label::at(previous()->span(), "nothing after the `,`");
                diagnostic.help.push_back("a single value is written without the `,`: `(x)` is `x`");
                throw ParserException(peek(), diagnostic);
            }

            do {
                if (elements.size() >= 255) {
                    auto diagnostic = Diagnostic::error("E0102", "a tuple cannot have more than 255 elements");
                    diagnostic.primary = Label::at(peek()->span());
                    throw ParserException(peek(), diagnostic);
                }

                elements.push_back(expression());
                depth = std::max(depth, elements.back()->depth());
            } while (match({Token::TokenType::COMMA}));

            std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the tuple", openParen);
            return finish(std::make_shared<TupleExpr>(openParen, std::move(elements)), openParen->span().start, depth);
        }

        std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the parenthesis", openParen);
        return finish(std::make_shared<GroupingExpr>(expr), openParen->span().start, {expr.get()});
    }

    if (match({Token::TokenType::IDENTIFIER})) {
        const auto token = qualifiedName(previous());
        auto variable = std::make_shared<VariableExpr>(token);

        if (!m_objects.empty()) {
            // U17: in the tree of a component, the object being described and the one around it.
            const auto name = token->lexeme().toString();

            if (name == "self") {
                variable->setObject(m_objects.back());
            }
            else if (name == "parent") {
                if (m_objects.back()->isRoot()) {
                    auto diagnostic = Diagnostic::error("E0129", "the component has no `parent` in its own tree");
                    diagnostic.primary = Label::at(token->span(), "the component itself is the root");
                    diagnostic.help.push_back("the item that holds it, once it has one, is `this.parent`");
                    report(ParserException(token, diagnostic));
                }

                variable->setObject(m_objects.back()->parent);
            }
        }

        // T33: `first<int>`.
        if (check(Token::TokenType::LESS) && typeArgumentsFollow()) {
            typeArguments(*variable);
            auto node = finish(variable, token->span().start, {});
            // To the `>`, also when it was the first half of a `>>`.
            node->setSpan(token->span().to(*variable->typeArgumentsSpan()));
            return node;
        }

        return finish(variable, token->span().start, {});
    }

    if (match({Token::TokenType::LEFT_SQUARE})) {
        // T35a: `[a, b, c]`.
        const auto bracket = previous();
        std::vector<std::shared_ptr<Expr>> elements;
        int depth = 0;

        if (!check(Token::TokenType::RIGHT_SQUARE)) {
            do {
                elements.push_back(expression());
                depth = std::max(depth, elements.back()->depth());
            } while (match({Token::TokenType::COMMA}) && !check(Token::TokenType::RIGHT_SQUARE));
        }

        std::ignore = expect(Token::TokenType::RIGHT_SQUARE, "to close the list", bracket);
        return finish(std::make_shared<ListExpr>(bracket, std::move(elements)), bracket->span().start, depth);
    }

    if (match({Token::TokenType::LEFT_BRACE})) {
        // T35a: `{key: value, ...}` (a block is a statement: here only an expression is expected); T35: `{a, b}`, a set
        // (its first element tells: no `:` after it).
        const auto brace = previous();
        std::vector<MapExpr::Entry> entries;
        int depth = 0;
        bool set = false;

        if (!check(Token::TokenType::RIGHT_BRACE)) {
            do {
                const auto readingKey = std::exchange(m_readingKey, true);
                auto key = expression();
                m_readingKey = readingKey;

                if (entries.empty() && !check(Token::TokenType::COLON)) {
                    set = true;
                }

                if (set) {
                    depth = std::max(depth, key->depth());
                    entries.emplace_back(key, nullptr);
                    continue;
                }

                std::ignore = expect(Token::TokenType::COLON, "after the key");
                auto value = expression();
                depth = std::max({depth, key->depth(), value->depth()});
                entries.emplace_back(key, value);
            } while (match({Token::TokenType::COMMA}) && !check(Token::TokenType::RIGHT_BRACE));
        }

        std::ignore = expect(Token::TokenType::RIGHT_BRACE, set ? "to close the set" : "to close the map", brace);
        return finish(std::make_shared<MapExpr>(brace, std::move(entries)), brace->span().start, depth);
    }

    if (match({Token::TokenType::SUPER})) {
        // T34: `super.name`: a member of the base class, on `this` (a name at the keyword).
        const auto keyword = previous();
        const auto self = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                  keyword->line(),
                                                  keyword->column(),
                                                  keyword->span().start,
                                                  Variant(RawString("this")),
                                                  keyword->span());
        auto object = finish(std::make_shared<VariableExpr>(self), keyword->span().start, {});

        if (!match({Token::TokenType::DOT})) {
            auto diagnostic = expected("`.`", "after `super`");
            diagnostic.help.push_back("`super` calls a method of the base class: `super.name(...)`");
            throw error(diagnostic);
        }

        const auto name = check(Token::TokenType::IDENTIFIER) ? advance() : missingMember();
        auto get = std::make_shared<GetExpr>(object, name);
        get->setSuperKeyword(keyword);
        return finish(get, keyword->span().start, {object.get()});
    }

    if (match({Token::TokenType::THIS})) {
        // T34a: the instance in a method, a name for the compiler (the first parameter of the methods).
        const auto keyword = previous();
        const auto token = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                   keyword->line(),
                                                   keyword->column(),
                                                   keyword->span().start,
                                                   Variant(RawString("this")),
                                                   keyword->span());
        return finish(std::make_shared<VariableExpr>(token), token->span().start, {});
    }

    // T50: recovered with an ErrorExpr, an empty span at the token found.
    recover(expected("expression"));
    const auto at = peek();
    auto node = std::make_shared<ErrorExpr>(at);
    node->setSpan(Span{at->span().start, at->span().start, at->span().fileId});
    return node;
}

std::shared_ptr<Token> Parser::missingMember()
{
    // `p.` with nothing after it is the normal state of code being typed (T50): an empty name.
    const auto dot = previous();
    const auto found = peek();
    auto diagnostic = expected("member name after `.`");

    if (isKeyword(found->type()) && found->line() == dot->line()) {
        if (found->type() != Token::TokenType::RESERVED) {
            // `expected()` explains the reserved words.
            diagnostic.help.push_back(notANameHelp(*found));
        }

        std::ignore = advance();
    }

    recover(std::move(diagnostic), found);
    return Token::missing(dot->line(), dot->column() + 1, dot->span().end, dot->span().fileId);
}

std::shared_ptr<Expr> Parser::operatorOr()
{
    auto expr = operatorAnd();

    while (match({Token::TokenType::OR})) {
        auto token = previous();
        const auto start = expr->span().start;
        auto right = operatorAnd();
        expr = finishChain(std::make_shared<LogicalExpr>(expr, right, token), start);
    }

    return expr;
}

std::shared_ptr<Expr> Parser::operatorAnd()
{
    auto expr = equality();

    while (match({Token::TokenType::AND})) {
        auto token = previous();
        const auto start = expr->span().start;
        auto right = equality();
        expr = finishChain(std::make_shared<LogicalExpr>(expr, right, token), start);
    }

    return expr;
}

template <typename Node>
void Parser::typeArguments(Node& variable)
{
    const auto open = advance();
    const auto mark = m_typeNames.size();
    std::vector<Type> types;

    do {
        types.push_back(parseTypeSignature());
    } while (match({Token::TokenType::COMMA}));

    // The `>`: the first character of the current token (a `>>` is split by closeTypeArguments()).
    const auto end = peek()->span().start + 1;
    closeTypeArguments("to close the type arguments", open);
    variable.setTypeArguments(
        std::move(types), Span{open->span().start, end, open->span().fileId}, typeNamesSince(mark));
}

bool Parser::shortFunctionFollows() const
{
    const auto at = [this](std::size_t index) {
        return index < m_tokens->size() ? (*m_tokens)[index]->type() : Token::TokenType::END_OF_FILE;
    };
    const auto open = static_cast<std::size_t>(m_current);

    // `() =>`, `(x) =>`; `(x,` and `(x :` are never a parenthesized expression.
    if (at(open + 1) == Token::TokenType::RIGHT_PAREN) {
        return at(open + 2) == Token::TokenType::EQUAL_GREATER;
    }

    if (at(open + 1) != Token::TokenType::IDENTIFIER) {
        return false;
    }

    switch (at(open + 2)) {
        case Token::TokenType::RIGHT_PAREN:
            return at(open + 3) == Token::TokenType::EQUAL_GREATER;
        case Token::TokenType::COLON:
            return true;
        case Token::TokenType::COMMA:
            // T62: `(a, b) => ...`, not the tuple `(a, b)`: names and commas, then `) =>` (or a `:`, a type).
            for (auto i = open + 3;; ++i) {
                switch (at(i)) {
                    case Token::TokenType::IDENTIFIER:
                    case Token::TokenType::COMMA:
                        continue;
                    case Token::TokenType::COLON:
                    case Token::TokenType::EQUAL:
                        return true;
                    case Token::TokenType::RIGHT_PAREN:
                        return at(i + 1) == Token::TokenType::EQUAL_GREATER;
                    default:
                        return false;
                }
            }
        default:
            return false;
    }
}

std::shared_ptr<Expr> Parser::functionExpression(const std::shared_ptr<Token>& start, bool isShort)
{
    // The `(` of the parameters: the current token after `fun`, the start itself in the short form.
    const auto openParen = isShort ? start : expect(Token::TokenType::LEFT_PAREN, "after `fun`");
    const auto typeNamesMark = m_typeNames.size();
    auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();
    std::vector<bool> typedParameters;

    if (!check(Token::TokenType::RIGHT_PAREN)) {
        do {
            if (parameters->size() >= 255) {
                auto diagnostic = Diagnostic::error("E0102", "a function cannot have more than 255 parameters");
                diagnostic.primary = Label::at(peek()->span());
                throw ParserException(peek(), diagnostic);
            }

            const auto foreign = foreignParameter();
            const auto identifier = foreign ? foreign->first : expectName("parameter name");
            // The type can be left out: the compiler takes it from the expected type.
            Type parameterType = foreign ? foreign->second : Type(VariableType::None);
            const bool typed = foreign || match({Token::TokenType::COLON});

            if (typed && !foreign) {
                parameterType = parseTypeSignature();
            }

            // T63: an anonymous function is called through a function type, which knows no default values.
            if (check(Token::TokenType::EQUAL)) {
                const auto equal = advance();
                std::ignore = expression();
                auto diagnostic = Diagnostic::error("E0123", "an anonymous function cannot have default values");
                diagnostic.primary = Label::at(equal->span().to(previous()->span()), "a default value");
                diagnostic.notes.push_back("a function value is called with all its arguments: its type, `(" +
                                           std::string(typed ? parameterType.toString() : "...") +
                                           ") -> ...`, has no default values");
                diagnostic.help.push_back("remove the default value, or declare the function with `fun` and a name");
                report(ParserException(equal, diagnostic));
            }

            parameters->push_back(FunDeclarationStmt::ParameterType(identifier, parameterType));
            typedParameters.push_back(typed);
        } while (match({Token::TokenType::COMMA}) && !lastComma("parameter", "the parameters of a function"));
    }

    std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the parameter list", openParen);

    Type returnType = Type(VariableType::None);
    std::optional<Span> returnTypeSpan;

    if (isShort) {
        shortFunctionResult();
    }
    else if (match({Token::TokenType::COLON}) || foreignResult()) {
        const auto typeStart = peek()->span().start;
        returnType = parseTypeSignature();
        returnTypeSpan = Span{typeStart, previous()->span().end, previous()->span().fileId};
    }

    const Span signatureSpan{start->span().start, previous()->span().end, start->span().fileId};
    auto typeNames = typeNamesSince(typeNamesMark);
    std::shared_ptr<Token> arrow;
    bool block = !isShort;

    if (isShort) {
        if (!match({Token::TokenType::EQUAL_GREATER})) {
            auto diagnostic = expected("`=>`", "after the parameters");
            diagnostic.help.push_back("a short anonymous function is `(x) => x * 2`");
            throw error(diagnostic);
        }

        arrow = previous();

        if (check(Token::TokenType::LEFT_BRACE)) {
            // A block would read as a map: the body of the short form is a value.
            auto diagnostic = expected("expression", "after `=>`");
            diagnostic.help.push_back("a body of statements is written with `fun`: `fun (x) { ... }`");
            diagnostic.help.push_back("to return a map, put it in parentheses: `(x) => ({\"a\": x})`");

            // T84: the habit of JavaScript.
            if (!blockFollows()) {
                throw error(diagnostic);
            }

            if (const auto close = returnOnlyBlock(); close > 0) {
                const auto value = tokenAt(2)->span();
                const auto semicolon = tokenAt(close - 1)->span();
                diagnostic.fixes.push_back(
                    Fix{"write the value after `=>`",
                        {FixEdit{Span{peek()->span().start, value.start, value.fileId}, "", {}},
                         FixEdit{Span{semicolon.start, tokenAt(close)->span().end, value.fileId}, "", {}}},
                        Fix::Safety::Safe});
            }
            else {
                diagnostic.fixes.push_back(
                    Fix{"write it with `fun`",
                        {FixEdit{Span{start->span().start, start->span().start, start->span().fileId}, "fun ", {}},
                         FixEdit{arrow->span(), "", "=>", FixEdit::Adjust::WithSpacesAfter}},
                        Fix::Safety::Safe});
            }

            reportForeign(std::move(diagnostic), peek());
            block = true;
        }
    }
    else if (!check(Token::TokenType::LEFT_BRACE)) {
        auto diagnostic = expected(quoted(Token::TokenType::LEFT_BRACE), "before the body of the function");
        diagnostic.help.push_back(
            "the body of `fun (...)` is a block: `fun (x : int) : int { return x * 2; }`; or "
            "write it as `(x) => x * 2`");
        throw error(diagnostic);
    }

    return functionBody(start,
                        parameters,
                        std::move(typedParameters),
                        returnType,
                        returnTypeSpan,
                        arrow,
                        signatureSpan,
                        std::move(typeNames),
                        block);
}

std::shared_ptr<Expr> Parser::functionBody(const std::shared_ptr<Token>& start,
                                           const FunDeclarationStmt::ParametersListPtrType& parameters,
                                           std::vector<bool> typedParameters,
                                           const Type& returnType,
                                           const std::optional<Span>& returnTypeSpan,
                                           const std::shared_ptr<Token>& arrow,
                                           const Span& signatureSpan,
                                           std::vector<std::shared_ptr<Token>> typeNames,
                                           bool block)
{
    // The name of the function in the stack traces and in the messages.
    const auto name = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                              start->line(),
                                              start->column(),
                                              start->span().start,
                                              Variant(RawString("<lambda>")),
                                              start->span());

    std::shared_ptr<Expr> expression;
    std::shared_ptr<Stmt> body;

    // `break` and `continue` in the body cannot refer to the loops around the expression.
    const auto loopDepth = std::exchange(m_loopDepth, 0);
    const auto labelsStart = std::exchange(m_labelsStart, m_labels.size());
    ++m_functionDepth;
    const auto sawYield = std::exchange(m_sawYield, false);

    try {
        if (block) {
            body = statement();
        }
        else {
            expression = this->expression();
        }
    } catch (...) {
        m_loopDepth = loopDepth;
        m_labelsStart = labelsStart;
        --m_functionDepth;
        m_sawYield = sawYield;
        throw;
    }

    m_loopDepth = loopDepth;
    m_labelsStart = labelsStart;
    --m_functionDepth;

    auto declaration = std::make_shared<FunDeclarationStmt>(name, parameters, returnType, body);
    declaration->setAnonymous();

    if (std::exchange(m_sawYield, sawYield)) {
        declaration->setGenerator();
    }

    declaration->setSignatureSpans(signatureSpan, returnTypeSpan);
    declaration->setTypeNames(std::move(typeNames));
    std::ignore = spanned(declaration, start->span().start);
    auto node = std::make_shared<FunctionExpr>(start,
                                               declaration,
                                               std::move(typedParameters),
                                               returnTypeSpan.has_value(),
                                               block ? nullptr : arrow,
                                               expression);
    return finish(node, start->span().start, expression ? expression->depth() : 0);
}

std::shared_ptr<Expr> Parser::ifExpression()
{
    std::vector<IfExpr::Branch> branches;
    auto keyword = previous();
    int depth = 0;

    while (true) {
        const auto openParen = expect(Token::TokenType::LEFT_PAREN, "after " + quoted(keyword->type()));
        auto condition = expression();
        std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "after the condition", openParen);
        auto value = expression();
        depth = std::max({depth, condition->depth(), value->depth()});
        branches.push_back(IfExpr::Branch{keyword, condition, value});

        if (!match({Token::TokenType::ELIF})) {
            break;
        }

        keyword = previous();
    }

    if (!match({Token::TokenType::ELSE})) {
        auto diagnostic = expected("`else`", "after the value of the `if`");
        diagnostic.help.push_back("an `if` that gives a value needs an `else`: `if (a > b) a else b`");
        throw error(diagnostic);
    }

    const auto elseKeyword = previous();
    auto elseValue = expression();
    depth = std::max(depth, elseValue->depth());
    const auto start = branches.front().keyword->span().start;
    return finish(std::make_shared<IfExpr>(std::move(branches), elseKeyword, elseValue), start, depth);
}
