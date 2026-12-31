// Parser: `match` and its patterns (T32a).
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/expr.h>

#include "parserguards.h"
#include "tokentext.h"

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

Parser::MatchParts Parser::matchParts(bool statement)
{
    // T32a: `match (subject) { pattern (if guard)? => value-or-body, ... }`, after the `match`.
    MatchParts parts;
    parts.keyword = previous();
    parts.subject = parenthesizedCondition("match");
    parts.depth = parts.subject->depth();
    const auto openBrace = expect(Token::TokenType::LEFT_BRACE, "to start the arms of the `match`");
    NestingGuard nesting(*this);

    while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd()) {
        const auto armStart = m_current;

        try {
            parts.arms.push_back(matchArm(statement, parts.depth));
        } catch (const ParserException& e) {
            // The arm is dropped; the next one starts after the `,` that ends it (or the match ends at its `}`), found
            // from the start of the arm (the error may be inside its parentheses or braces).
            if (!m_statementFailed) {
                report(e);
            }

            m_statementFailed = true;
            m_current = armStart;
            int depth = 0;

            while (!isAtEnd()) {
                const auto type = peek()->type();

                if (depth == 0 && (type == Token::TokenType::COMMA || type == Token::TokenType::RIGHT_BRACE)) {
                    break;
                }

                if (type == Token::TokenType::LEFT_PAREN || type == Token::TokenType::LEFT_SQUARE ||
                    type == Token::TokenType::LEFT_BRACE || type == Token::TokenType::HASH_LEFT_SQUARE) {
                    ++depth;
                }
                else if (type == Token::TokenType::RIGHT_PAREN || type == Token::TokenType::RIGHT_SQUARE ||
                         type == Token::TokenType::RIGHT_BRACE) {
                    --depth;
                }
                std::ignore = advance();
            }

            std::ignore = match({Token::TokenType::COMMA});
        }
    }

    parts.closingBrace = expect(Token::TokenType::RIGHT_BRACE, "to close the `match`", openBrace);
    return parts;
}

MatchArm Parser::matchArm(bool statement, int& depth)
{
    MatchArm arm;
    const auto start = peek()->span().start;
    arm.column = peek()->column();
    arm.line = peek()->line();
    {
        // T84: a `=>` after a type or a name is the arrow of the arm.
        const ArmHeadGuard head(*this);

        if (foreignArm()) {
            arm.pattern.kind = MatchPattern::Kind::Wildcard;
            arm.pattern.token = previous();
            arm.pattern.span = previous()->span();
        }
        else {
            arm.pattern = matchPattern();
        }

        if (match({Token::TokenType::IF})) {
            arm.ifKeyword = previous();
            arm.guard = expression();
            depth = std::max(depth, arm.guard->depth());
        }
    }

    foreignArmArrow();

    if (!check(Token::TokenType::EQUAL_GREATER)) {
        auto diagnostic = expected(quoted(Token::TokenType::EQUAL_GREATER), "after the pattern of the arm");
        diagnostic.help.push_back(statement ? "an arm is written `pattern => value,` or `pattern => { ... }`"
                                            : "an arm is written `pattern => value,`");
        throw error(diagnostic);
    }

    arm.arrow = advance();
    bool block = false;

    if (statement) {
        const auto bodyStart = peek()->span().start;

        if (match({Token::TokenType::LEFT_BRACE})) {
            arm.body = spanned(blockStatement(), bodyStart);
            block = true;
        }
        else {
            if (check(Token::TokenType::RETURN) || check(Token::TokenType::BREAK) ||
                check(Token::TokenType::CONTINUE) || check(Token::TokenType::PANIC)) {
                auto diagnostic = expected("expression or block", "after `=>`");
                const bool loop = check(Token::TokenType::BREAK) || check(Token::TokenType::CONTINUE);
                diagnostic.help.push_back(std::string("a statement is written in a block: `=> { ") +
                                          fixedText(peek()->type()) + (loop ? "; }`" : " ...; }`"));
                throw error(diagnostic);
            }

            m_expressionStart = bodyStart;
            auto value = expression();
            depth = std::max(depth, value->depth());
            arm.body = std::make_shared<ExpressionStmt>(value);
            arm.body->setSpan(value->span());
        }
    }
    else {
        // A block where a value is expected (a map would follow `{`): the statements belong in a `match` statement.
        if (check(Token::TokenType::LEFT_BRACE) && static_cast<std::size_t>(m_current) + 1 < m_tokens->size()) {
            switch ((*m_tokens)[static_cast<std::size_t>(m_current) + 1]->type()) {
                case Token::TokenType::VAR:
                case Token::TokenType::CONST:
                case Token::TokenType::RETURN:
                case Token::TokenType::IF:
                case Token::TokenType::WHILE:
                case Token::TokenType::FOR:
                case Token::TokenType::BREAK:
                case Token::TokenType::CONTINUE:
                case Token::TokenType::PANIC:
                case Token::TokenType::TRY:
                case Token::TokenType::RIGHT_BRACE: {
                    auto diagnostic = expected("value", "after `=>`");
                    diagnostic.help.push_back(
                        "the arms of a `match` that gives a value are values; arms with statements are written in a "
                        "`match` statement, which assigns or returns the value");
                    throw error(diagnostic);
                }
                default:
                    break;
            }
        }

        arm.value = expression();
        depth = std::max(depth, arm.value->depth());
    }

    arm.span = Span{start, previous()->span().end, previous()->span().fileId};

    // A comma after every arm but the last one (optional after a block).
    arm.commaAfter = match({Token::TokenType::COMMA});

    if (!arm.commaAfter && !block && !check(Token::TokenType::RIGHT_BRACE)) {
        auto diagnostic = expected("`,`", "after the arm");
        diagnostic.help.push_back("the arms of a `match` are separated by commas");

        // T84: an arm per line, as in Kotlin, Scala and Swift.
        if (peek()->line() == previous()->line() || isAtEnd()) {
            throw error(diagnostic);
        }

        const auto& last = previous()->span();
        diagnostic.fixes.push_back(
            Fix::insert("add `,`", Span{last.end, last.end, last.fileId}, ",", Fix::Safety::Safe));
        report(error(diagnostic));
    }

    return arm;
}

std::shared_ptr<Expr> Parser::matchExpression()
{
    auto parts = matchParts(false);
    const auto start = parts.keyword->span().start;
    return finish(std::make_shared<MatchExpr>(parts.keyword, parts.subject, std::move(parts.arms), parts.closingBrace),
                  start,
                  parts.depth);
}

std::shared_ptr<Stmt> Parser::matchStatement()
{
    auto parts = matchParts(true);
    return std::make_shared<MatchStmt>(parts.keyword, parts.subject, std::move(parts.arms), parts.closingBrace);
}

MatchPattern Parser::matchPattern()
{
    NestingGuard nesting(*this);
    auto first = matchPatternAlternative();

    if (!check(Token::TokenType::PIPE)) {
        return first;
    }

    MatchPattern alternatives;
    alternatives.kind = MatchPattern::Kind::Alternatives;
    alternatives.span = first.span;
    alternatives.elements.push_back(std::move(first));

    while (match({Token::TokenType::PIPE})) {
        alternatives.elements.push_back(matchPatternAlternative());
    }

    alternatives.span = alternatives.span.to(alternatives.elements.back().span);
    return alternatives;
}

MatchPattern Parser::matchPatternAlternative()
{
    NestingGuard nesting(*this);
    MatchPattern pattern;
    const auto start = peek()->span().start;
    const auto finishPattern = [&]() {
        pattern.span = Span{start, previous()->span().end, previous()->span().fileId};
        return pattern;
    };
    // A type written as a type (`int`, `none`, `list<int>`, `int?`), from the current token.
    const auto typePattern = [&]() {
        const auto typeNamesMark = m_typeNames.size();
        auto type = parseTypeAtom();

        while (match({Token::TokenType::QUESTION})) {
            type = Type::unionOf({type, Type(VariableType::None)});
        }

        pattern.kind = MatchPattern::Kind::Type;
        pattern.writtenType = std::move(type);
        pattern.typeSpan = Span{start, previous()->span().end, previous()->span().fileId};
        pattern.typeNames = typeNamesSince(typeNamesMark);
        return finishPattern();
    };

    // Literals: `0`, `-1`, `2.5`, `"yes"`, `true`, `false`.
    if (match({Token::TokenType::NUMBER, Token::TokenType::STRING, Token::TokenType::TRUE, Token::TokenType::FALSE})) {
        const auto token = previous();
        pattern.kind = MatchPattern::Kind::Literal;
        pattern.literal = finish(std::make_shared<LiteralExpr>(token), token->span().start, {});
        return finishPattern();
    }

    if (check(Token::TokenType::MINUS)) {
        const auto minus = advance();
        const auto number = expect(Token::TokenType::NUMBER, "after `-` in a pattern");
        auto literal = finish(std::make_shared<LiteralExpr>(number), number->span().start, {});
        pattern.kind = MatchPattern::Kind::Literal;
        pattern.literal = finish(std::make_shared<UnaryExpr>(literal, minus), minus->span().start, {literal.get()});
        return finishPattern();
    }

    if (check(Token::TokenType::NONE) || check(Token::TokenType::BOOL_TYPE) || check(Token::TokenType::INT_TYPE) ||
        check(Token::TokenType::REAL_TYPE) || check(Token::TokenType::STRING_TYPE)) {
        return typePattern();
    }

    // `(a, b)`, or a pattern in parentheses.
    if (check(Token::TokenType::LEFT_PAREN)) {
        const auto openParen = advance();

        if (check(Token::TokenType::RIGHT_PAREN)) {
            throw error(expected("pattern", "in the parentheses"));
        }

        auto first = matchPattern();

        if (!check(Token::TokenType::COMMA)) {
            std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the pattern", openParen);
            first.span = Span{start, previous()->span().end, previous()->span().fileId};
            return first;
        }

        pattern.kind = MatchPattern::Kind::Tuple;
        pattern.token = openParen;
        pattern.elements.push_back(std::move(first));

        while (match({Token::TokenType::COMMA})) {
            pattern.elements.push_back(matchPattern());
        }

        std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the tuple", openParen);
        return finishPattern();
    }

    if (check(Token::TokenType::IDENTIFIER)) {
        const auto mark = m_current;
        auto name = qualifiedName(advance());
        const auto text = name->lexeme().toString();
        const bool qualified = text.find("::") != std::string::npos;

        if (text == "_") {
            pattern.kind = MatchPattern::Kind::Wildcard;
            pattern.token = name;
            return finishPattern();
        }

        // `list<int>`, `map<string, int>`, `Point?`: a type.
        if ((!qualified &&
             (text == "list" || text == "map" || text == "set" || text == "deque" || text == "heap" ||
              text == "generator") &&
             check(Token::TokenType::LESS)) ||
            check(Token::TokenType::QUESTION)) {
            m_current = mark;
            return typePattern();
        }

        // T35b: `Box<int>`, `Option<int>::None`: a type with its type arguments; `Option<int>::Some(n)`: a variant of
        // a generic enum with them.
        if (check(Token::TokenType::LESS)) {
            m_current = mark;
            m_variantName.reset();
            const auto typeNamesMark = m_typeNames.size();
            auto type = parseTypeAtom();
            pattern.typeSpan = Span{start, previous()->span().end, previous()->span().fileId};
            pattern.typeNames = typeNamesSince(typeNamesMark);

            if (!m_variantName || !(check(Token::TokenType::LEFT_PAREN) || check(Token::TokenType::LEFT_BRACE))) {
                while (match({Token::TokenType::QUESTION})) {
                    type = Type::unionOf({type, Type(VariableType::None)});
                }

                pattern.kind = MatchPattern::Kind::Type;
                pattern.writtenType = std::move(type);
                pattern.typeSpan = Span{start, previous()->span().end, previous()->span().fileId};
                return finishPattern();
            }

            pattern.writtenType = std::move(type);
            name = m_variantName;
        }

        pattern.token = name;

        // `n : int`.
        if (!qualified && check(Token::TokenType::COLON)) {
            std::ignore = advance();
            const auto typeStart = peek()->span().start;
            const auto typeNamesMark = m_typeNames.size();
            pattern.kind = MatchPattern::Kind::Binding;
            pattern.writtenType = parseTypeSignature();
            pattern.typeSpan = Span{typeStart, previous()->span().end, previous()->span().fileId};
            pattern.typeNames = typeNamesSince(typeNamesMark);
            return finishPattern();
        }

        // `Shape::Circle(r)`.
        if (match({Token::TokenType::LEFT_PAREN})) {
            const auto openParen = previous();
            pattern.kind = MatchPattern::Kind::Variant;

            if (!check(Token::TokenType::RIGHT_PAREN)) {
                do {
                    pattern.elements.push_back(matchPattern());
                } while (match({Token::TokenType::COMMA}));
            }

            std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the fields of the variant", openParen);
            return finishPattern();
        }

        // `Shape::Rect { width: w, height }`.
        if (match({Token::TokenType::LEFT_BRACE})) {
            const auto openBrace = previous();
            pattern.kind = MatchPattern::Kind::Variant;
            pattern.named = true;

            while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd()) {
                const auto field = expectName("field name");
                pattern.fieldNames.push_back(field);

                if (match({Token::TokenType::COLON})) {
                    pattern.elements.push_back(matchPattern());
                }
                else {
                    // `{ width }` gives the field its own name.
                    MatchPattern shorthand;
                    shorthand.kind = MatchPattern::Kind::Name;
                    shorthand.token = field;
                    shorthand.span = field->span();
                    pattern.elements.push_back(std::move(shorthand));
                }

                if (!match({Token::TokenType::COMMA})) {
                    break;
                }
            }

            std::ignore = expect(Token::TokenType::RIGHT_BRACE, "to close the fields of the variant", openBrace);
            return finishPattern();
        }

        pattern.kind = MatchPattern::Kind::Name;
        return finishPattern();
    }

    auto diagnostic = expected("pattern");
    diagnostic.help.push_back(
        "a pattern is `_`, a name, a type such as `int`, a value such as `0` or `Color::Red`, a "
        "variant such as `Shape::Circle(r)`, a tuple such as `(a, _)`, or patterns joined by `|`");
    throw error(diagnostic);
}
