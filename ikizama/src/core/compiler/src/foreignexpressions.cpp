// T84 (see foreignparser.cpp): the operators and the expressions of other languages.
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/parser.h>

#include "foreignsupport.h"
#include "parserguards.h"

#include <algorithm>
#include <map>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::compiler::foreign;

namespace {

// Whether `.method()` can be written right after the expression.
bool takesMember(const Expr& expr)
{
    switch (expr.type()) {
        case Expr::Type::GROUPING:
        case Expr::Type::LITERAL:
        case Expr::Type::VARIABLE:
        case Expr::Type::CALL:
        case Expr::Type::GET:
        case Expr::Type::INDEX:
        case Expr::Type::LIST:
        case Expr::Type::INTERPOLATION:
            return true;
        default:
            return false;
    }
}

} // namespace

// `panic!("...")`.
void Parser::panicMacro()
{
    if (!check(TT::BANG) || !adjacentAt(0) || tokenAt(1)->type() != TT::LEFT_PAREN || !adjacentAt(1)) {
        return;
    }

    const auto bang = advance();
    auto diagnostic = make(EXPRESSION, "there are no macros: `panic \"...\";` is a statement", bang->span(), "a macro");
    diagnostic.fixes.push_back(Fix{"remove the `!`", {FixEdit{bang->span(), "", "!"}}, Safety::Safe});
    reportForeign(std::move(diagnostic), bang);
}

// ---- Expressions ----

bool Parser::ternaryFollows() const
{
    // At a `?` after a value: `f()?` is the propagation of an error, `x?.m` the optional chaining.
    if (tokenAt(0)->type() != TT::QUESTION) {
        return false;
    }

    const auto next = tokenAt(1)->type();

    if (startsValue(next)) {
        // `if (f()?) a`: the `)` is between. A value on the next line starts another statement whose `;` is missing.
        return sameLineAt(1) || tokenAt(0)->line() != tokenAt(-1)->line();
    }

    if ((next != TT::LEFT_PAREN && next != TT::LEFT_SQUARE && next != TT::MINUS) || m_readingKey) {
        return false;
    }

    // `f()? - 1` and `f()?(1)` are valid: a ternary has its `:`.
    for (int32_t i = 1; tokenAt(i)->type() != TT::END_OF_FILE; ++i) {
        switch (tokenAt(i)->type()) {
            case TT::LEFT_PAREN:
            case TT::LEFT_SQUARE:
            case TT::LEFT_BRACE:
                i = closingAt(i);

                if (i < 0) {
                    return false;
                }

                break;
            case TT::COLON:
                return true;
            case TT::RIGHT_PAREN:
            case TT::RIGHT_SQUARE:
            case TT::RIGHT_BRACE:
            case TT::SEMICOLON:
            case TT::COMMA:
            case TT::EQUAL:
            case TT::EQUAL_GREATER:
                return false;
            default:
                break;
        }
    }

    return false;
}

bool Parser::elvisFollows() const
{
    return tokenAt(0)->type() == TT::QUESTION && tokenAt(1)->type() == TT::COLON && adjacentAt(1) && !m_readingKey;
}

bool Parser::dottedRangeFollows() const
{
    return tokenAt(0)->type() == TT::DOT && tokenAt(1)->type() == TT::DOT && adjacentAt(1);
}

std::shared_ptr<Token> Parser::elvis()
{
    const auto question = advance();
    const auto colon = advance();
    const auto span = question->span().to(colon->span());
    auto diagnostic = make(
        EXPRESSION, "the value in the place of a `none` is written `x ?? value`", span, "not an operator of Ikizama");
    diagnostic.fixes.push_back(Fix::replace("change to `??`", span, "?:", "??", Safety::Safe));
    reportForeign(std::move(diagnostic), question);
    return std::make_shared<Token>(
        TT::QUESTION_QUESTION, question->line(), question->column(), span.start, Variant(), span);
}

// `a if c else b`.
bool Parser::conditionalFollows() const
{
    if (tokenAt(0)->type() != TT::IF || m_inHeader || m_inArmHead || !sameLineAt(0)) {
        return false;
    }

    for (int32_t i = 1; tokenAt(i)->type() != TT::END_OF_FILE; ++i) {
        switch (tokenAt(i)->type()) {
            case TT::ELSE:
                return true;
            case TT::LEFT_PAREN:
            case TT::LEFT_SQUARE:
                i = closingAt(i);

                if (i < 0) {
                    return false;
                }

                break;
            case TT::LEFT_BRACE:
            case TT::RIGHT_PAREN:
            case TT::RIGHT_SQUARE:
            case TT::RIGHT_BRACE:
            case TT::SEMICOLON:
                return false;
            default:
                break;
        }
    }

    return false;
}

bool Parser::foreignOperatorFollows() const
{
    switch (tokenAt(0)->type()) {
        case TT::QUESTION:
            return ternaryFollows();
        case TT::DOT:
            return dottedRangeFollows();
        case TT::IF:
            return conditionalFollows();
        default:
            return false;
    }
}

// What call() leaves after a whole expression because it is not a part of it: `a > b ? x : y`, `0..n`, `a if c else b`.
std::shared_ptr<Expr> Parser::foreignOperator(std::shared_ptr<Expr> left)
{
    const auto start = left->span().start;

    if (ternaryFollows()) {
        const auto question = advance();
        auto whenTrue = expression();
        auto diagnostic = make(EXPRESSION,
                               "a value chosen by a condition is `if (c) a else b`, not `c ? a : b`",
                               question->span(),
                               "not an operator of Ikizama");

        if (!check(TT::COLON)) {
            // In a placeholder of an interpolated string the `:` starts a format specification.
            reportForeign(std::move(diagnostic), question);
            m_statementFailed = true;
            return left;
        }

        const auto colon = advance();
        auto whenFalse = expression();
        const bool grouped = left->type() == Expr::Type::GROUPING;
        const Span gap{left->span().end, question->span().end, question->span().fileId};
        diagnostic.fixes.push_back(Fix{"write `if (c) a else b`",
                                       {replace(startOf(left->span()), grouped ? "if " : "if ("),
                                        replace(gap, grouped ? "" : ")"),
                                        replace(colon->span(), "else")},
                                       Safety::Maybe});
        reportForeign(std::move(diagnostic), question);
        const auto depth = std::max({left->depth(), whenTrue->depth(), whenFalse->depth()});
        return finish(std::make_shared<IfExpr>(
                          std::vector<IfExpr::Branch>{IfExpr::Branch{question, left, whenTrue}}, colon, whenFalse),
                      start,
                      depth);
    }

    if (dottedRangeFollows()) {
        const auto dots = peek();
        int32_t count = 2;
        // `...` of Swift and Ruby, `..=` of Rust, `..<` of Swift and Kotlin.
        const auto third = tokenAt(2)->type();
        const bool inclusive = adjacentAt(2) && (third == TT::EQUAL || third == TT::DOT);

        if (adjacentAt(2) && (inclusive || third == TT::LESS)) {
            count = 3;
        }

        const auto span = dots->span().to(tokenAt(count - 1)->span());
        m_current += count;
        auto right = operatorOr();
        auto diagnostic = make(EXPRESSION,
                               inclusive ? "the ints from `a` to `b`, included, are `range(a, b + 1)`"
                                         : "the ints from `a` up to `b`, excluded, are `range(a, b)`",
                               span,
                               "not an operator of Ikizama");
        const Span gap{left->span().end, right->span().start, span.fileId};
        diagnostic.fixes.push_back(Fix{inclusive ? "write `range(a, b + 1)`" : "write `range(a, b)`",
                                       {replace(startOf(left->span()), "range("),
                                        replace(gap, ", "),
                                        replace(endOf(right->span()), inclusive ? " + 1)" : ")")},
                                       Safety::Safe});
        reportForeign(std::move(diagnostic), dots);
        const auto name = std::make_shared<Token>(
            TT::IDENTIFIER, dots->line(), dots->column(), span.start, Variant(RawString("range")), dots->span());
        const auto depth = std::max(left->depth(), right->depth());
        auto arguments = std::make_shared<CallExpr::ArgumentsType>(CallExpr::ArgumentsType{left, right});
        auto callee = finish(std::make_shared<VariableExpr>(name), span.start, {});
        return finish(std::make_shared<CallExpr>(callee, dots, arguments), start, depth);
    }

    if (conditionalFollows()) {
        const auto keyword = advance();
        std::ignore = operatorOr();
        reportForeign(make(EXPRESSION,
                           "a value chosen by a condition is `if (c) a else b`, not `a if c else b`",
                           keyword->span(),
                           "the condition comes first"),
                      keyword);

        if (match({TT::ELSE})) {
            std::ignore = expression();
        }
    }

    return left;
}

// After a value: `x++`, `x--`, `x!`, `x!!`, `x as int`.
bool Parser::incrementFollows() const
{
    const auto type = tokenAt(0)->type();

    if ((type != TT::PLUS && type != TT::MINUS) || tokenAt(1)->type() != type || !adjacentAt(1)) {
        return false;
    }

    // `a --b` is `a - (-b)`.
    switch (tokenAt(2)->type()) {
        case TT::SEMICOLON:
        case TT::RIGHT_PAREN:
        case TT::RIGHT_SQUARE:
        case TT::RIGHT_BRACE:
        case TT::COMMA:
        case TT::END_OF_FILE:
            return true;
        default:
            return !sameLineAt(2) && type == TT::PLUS;
    }
}

std::shared_ptr<Expr> Parser::increment(std::shared_ptr<Expr> target)
{
    const auto first = advance();
    const auto second = advance();
    incrementDiagnostic(*target, first, second, Span{target->span().end, second->span().end, second->span().fileId});
    return target;
}

void Parser::incrementDiagnostic(const Expr& target,
                                 const std::shared_ptr<Token>& first,
                                 const std::shared_ptr<Token>& second,
                                 const Span& replaced)
{
    const std::string op = first->type() == TT::PLUS ? "+" : "-";
    auto diagnostic = make(EXPRESSION,
                           "a variable is " + std::string(op == "+" ? "incremented" : "decremented") + " with " +
                               quoted("x " + op + "= 1") + ": there is no " + quoted(op + op),
                           first->span().to(second->span()),
                           "not an operator of Ikizama");
    // As a statement: its value is not used.
    const auto statement = std::min(target.span().start, first->span().start) == m_expressionStart &&
                           (check(TT::SEMICOLON) || check(TT::RIGHT_PAREN) || check(TT::COMMA) ||
                            check(TT::RIGHT_BRACE) || !sameLineAt(0));

    if (statement) {
        std::vector<FixEdit> edits;

        if (first->span().start < target.span().start) {
            edits.push_back(replace(replaced, ""));
            edits.push_back(replace(endOf(target.span()), " " + op + "= 1"));
        }
        else {
            edits.push_back(replace(replaced, " " + op + "= 1"));
        }

        diagnostic.fixes.push_back(Fix{"write " + quoted(op + "= 1"), std::move(edits), Safety::Safe});
    }
    else {
        diagnostic.help.push_back("write it as a statement of its own, before or after this one");
    }

    reportForeign(std::move(diagnostic), first);
}

// `++i`, `not x`, `new T()`, `|x| x + 1`, `lambda x: x`, `x => x + 1`, `(int) x`, `int(x)`, `&x`, `f"..."`, `type(x)`:
// nullptr when the expression is not one of them.
std::shared_ptr<Expr> Parser::foreignPrefix()
{
    const auto first = peek();
    const auto start = first->span().start;

    switch (first->type()) {
        case TT::PLUS:
            if (tokenAt(1)->type() == TT::PLUS && adjacentAt(1)) {
                const NestingGuard nesting(*this);
                std::ignore = advance();
                const auto second = advance();
                auto target = call();
                incrementDiagnostic(
                    *target, first, second, Span{first->span().start, target->span().start, first->span().fileId});
                return target;
            }

            return nullptr;
        case TT::AMPERSAND: {
            if (tokenAt(1)->type() != TT::IDENTIFIER && tokenAt(1)->type() != TT::LEFT_SQUARE) {
                return nullptr;
            }

            const NestingGuard nesting(*this);
            std::ignore = advance();
            const bool isMutable = wordAt(0) == "mut" && tokenAt(1)->type() == TT::IDENTIFIER;

            if (isMutable) {
                std::ignore = advance();
            }

            auto diagnostic = make(EXPRESSION,
                                   "there are no references to take: lists, maps and instances are passed as they are",
                                   first->span(),
                                   "not needed");
            diagnostic.fixes.push_back(
                Fix{"remove it", {replace(Span{start, peek()->span().start, first->span().fileId}, "")}, Safety::Safe});
            reportForeign(std::move(diagnostic), first);
            return unary();
        }
        case TT::PIPE:
        case TT::OR:
            return pipeFunction();
        case TT::BOOL_TYPE:
        case TT::INT_TYPE:
        case TT::REAL_TYPE:
        case TT::STRING_TYPE:
            return typeConversion();
        case TT::LEFT_PAREN:
            // `(int) x`.
            if (typeKeyword(tokenAt(1)->type()) && tokenAt(2)->type() == TT::RIGHT_PAREN) {
                const NestingGuard nesting(*this);
                const auto type = tokenAt(1);
                m_current += 3;
                auto value = unary();
                conversionDiagnostic(*value,
                                     type->type(),
                                     type,
                                     first->span().to(tokenAt(-1)->span()),
                                     {replace(Span{start, value->span().start, first->span().fileId}, "")});
                return value;
            }

            return nullptr;
        case TT::RESERVED:
            if (wordAt(0) == "type" && tokenAt(1)->type() == TT::LEFT_PAREN) {
                std::ignore = advance();
                auto diagnostic = make(EXPRESSION,
                                       "the type of a value, as a text, is `typeof(x)`",
                                       first->span(),
                                       "a function of another language");
                diagnostic.fixes.push_back(
                    Fix::replace("change to `typeof`", first->span(), "type", "typeof", Safety::Safe));
                reportForeign(std::move(diagnostic), first);
                (*m_tokens)[static_cast<std::size_t>(m_current - 1)] = std::make_shared<Token>(
                    TT::TYPEOF, first->line(), first->column(), start, Variant(), first->span());
                --m_current;
                return call();
            }

            return nullptr;
        case TT::IDENTIFIER:
            return foreignWord();
        default:
            return nullptr;
    }
}

std::shared_ptr<Expr> Parser::foreignWord()
{
    const auto first = peek();
    const auto start = first->span().start;
    const auto next = tokenAt(1)->type();

    // Most of the names are followed by an operator.
    switch (next) {
        case TT::EQUAL_GREATER:
        case TT::BANG:
        case TT::LEFT_BRACE:
        case TT::LEFT_PAREN:
        case TT::COLON:
            break;
        default:
            if (!startsValue(next) && !typeKeyword(next)) {
                return nullptr;
            }

            break;
    }

    if (next == TT::EQUAL_GREATER && !m_inArmHead) {
        // `x => x * 2`.
        const auto name = advance();
        const auto arrow = advance();
        auto diagnostic = make(EXPRESSION,
                               "the parameters of an anonymous function are in parentheses: " +
                                   quoted("(" + name->lexeme().toString() + ") => ..."),
                               name->span(),
                               "without parentheses");
        diagnostic.fixes.push_back(Fix{"add the parentheses",
                                       {replace(startOf(name->span()), "("), replace(endOf(name->span()), ")")},
                                       Safety::Safe});
        reportForeign(std::move(diagnostic), name);
        return shortFunction(first, {name}, arrow);
    }

    if (!sameLineAt(1)) {
        return nullptr;
    }

    const NestingGuard nesting(*this);

    if (next == TT::LEFT_PAREN) {
        // `const name = when (x) { ... };`.
        if (isWordAt(0, "when")) {
            if (const auto close = closingAt(1); close >= 0 && tokenAt(close + 1)->type() == TT::LEFT_BRACE) {
                std::ignore = foreignMatch();
                return matchExpression();
            }
        }

        return nullptr;
    }

    if (next == TT::BANG && adjacentAt(1) && adjacentAt(2) &&
        (tokenAt(2)->type() == TT::LEFT_PAREN || tokenAt(2)->type() == TT::LEFT_SQUARE)) {
        // `println!("...")`, `vec![1, 2]`.
        const auto name = wordAt(0);
        const bool list = tokenAt(2)->type() == TT::LEFT_SQUARE;
        auto diagnostic = make(EXPRESSION,
                               list ? "there are no macros: a list is written `[1, 2]`"
                                    : "there are no macros: a function is called without `!`",
                               first->span().to(tokenAt(1)->span()),
                               "a macro");

        if (list) {
            diagnostic.fixes.push_back(
                Fix{"write only the list", {replace(first->span().to(tokenAt(1)->span()), "")}, Safety::Safe});
        }
        else {
            diagnostic.fixes.push_back(Fix{"remove the `!`", {FixEdit{tokenAt(1)->span(), "", "!"}}, Safety::Safe});
        }

        reportForeign(std::move(diagnostic), first);

        if (list) {
            m_current += 2;
        }
        else {
            m_tokens->erase(m_tokens->begin() + m_current + 1);
        }

        return call();
    }

    const auto word = wordAt(0);

    if (word.size() == 1 && (word == "f" || word == "F") && next == TT::STRING && adjacentAt(1)) {
        auto diagnostic =
            make(EXPRESSION, "an interpolated string is written `$\"...{x}...\"`", first->span(), "write `$`");
        diagnostic.fixes.push_back(Fix::replace("change to `$`", first->span(), word, "$", Safety::Safe));
        reportForeign(std::move(diagnostic), first);
        std::ignore = advance();
        return call();
    }

    if (word == "new" && (next == TT::IDENTIFIER || typeKeyword(next))) {
        auto diagnostic = make(EXPRESSION,
                               "an instance is made by calling its class, without `new`: " +
                                   quoted((typeKeyword(next) ? std::string(typeKeyword(next)) : wordAt(1)) + "(...)"),
                               first->span(),
                               "a keyword of another language");
        diagnostic.fixes.push_back(
            Fix{"remove `new`", {FixEdit{first->span(), "", "new", FixEdit::Adjust::WithSpacesAfter}}, Safety::Safe});
        reportForeign(std::move(diagnostic), first);
        std::ignore = advance();
        return call();
    }

    if (word == "not" && startsValue(next) && next != TT::FUN) {
        const auto keyword = advance();
        // It is weaker than a comparison: `not a == b`.
        auto value = equality();
        const bool grouped = value->type() == Expr::Type::BINARY || value->type() == Expr::Type::IS ||
                             value->type() == Expr::Type::LOGICAL;
        auto diagnostic =
            make(EXPRESSION, "the negation is `!`, not `not`", keyword->span(), "not an operator of Ikizama");
        std::vector<FixEdit> edits{
            replace(Span{start, value->span().start, first->span().fileId}, grouped ? "!(" : "!")};

        if (grouped) {
            edits.push_back(replace(endOf(value->span()), ")"));
        }

        diagnostic.fixes.push_back(Fix{"change to `!`", std::move(edits), Safety::Safe});
        reportForeign(std::move(diagnostic), keyword);
        return value;
    }

    if (word == "lambda" && (next == TT::IDENTIFIER || next == TT::COLON)) {
        std::ignore = advance();
        std::vector<std::shared_ptr<Token>> names;

        while (check(TT::IDENTIFIER)) {
            names.push_back(advance());

            if (!match({TT::COMMA})) {
                break;
            }
        }

        const auto colon = peek();
        auto diagnostic = make(EXPRESSION,
                               "an anonymous function is `(x) => ...`, not `lambda x: ...`",
                               first->span(),
                               "a keyword of another language");

        if (!check(TT::COLON)) {
            throw ParserException(first, diagnostic);
        }

        const auto parameters = names.empty() ? colon->span().start : names.front()->span().start;
        diagnostic.fixes.push_back(
            Fix{"write `(x) => ...`",
                {replace(Span{start, parameters, first->span().fileId}, "("), replace(colon->span(), ") =>")},
                Safety::Safe});
        reportForeign(std::move(diagnostic), first);
        return shortFunction(first, names, advance());
    }

    if (next == TT::LEFT_BRACE && tokenAt(2)->type() == TT::IDENTIFIER && tokenAt(3)->type() == TT::COLON &&
        !m_inHeader && m_source == Source::Program) {
        return structLiteral();
    }

    return nullptr;
}

// `Point { x: 1, y: 2 }`.
std::shared_ptr<Expr> Parser::structLiteral()
{
    const auto name = advance();
    const auto brace = advance();
    auto arguments = std::make_shared<CallExpr::ArgumentsType>();
    std::vector<std::shared_ptr<Token>> names;
    int depth = 0;

    while (check(TT::IDENTIFIER) && tokenAt(1)->type() == TT::COLON) {
        names.push_back(advance());
        std::ignore = advance();
        arguments->push_back(expression());
        depth = std::max(depth, arguments->back()->depth());

        if (!match({TT::COMMA})) {
            break;
        }
    }

    const auto comma = previous();
    const auto close = expect(TT::RIGHT_BRACE, "to close the fields", brace);
    const auto written = name->lexeme().toString() + "(" + names.front()->lexeme().toString() + ": ...)";
    auto diagnostic = make(EXPRESSION,
                           "an instance is made by calling its class: " + quoted(written),
                           name->span().to(brace->span()),
                           "the fields are given to its `init`");
    std::vector<FixEdit> edits{replace(Span{name->span().end, names.front()->span().start, name->span().fileId}, "("),
                               replace(Span{comma->type() == TT::COMMA ? comma->span().start : comma->span().end,
                                            close->span().end,
                                            close->span().fileId},
                                       ")")};
    diagnostic.fixes.push_back(Fix{"write " + quoted(written), std::move(edits), Safety::Maybe});
    reportForeign(std::move(diagnostic), name);
    auto callee = finish(std::make_shared<VariableExpr>(name), name->span().start, {});
    auto node = std::make_shared<CallExpr>(callee, close, arguments);
    node->setArgumentNames(std::move(names));
    return callOf(finish(node, name->span().start, depth));
}

// `|x, y| x + y`, `|| 1`.
std::shared_ptr<Expr> Parser::pipeFunction()
{
    const auto open = peek();
    std::vector<std::shared_ptr<Token>> names;
    int32_t close = 0;

    if (open->type() == TT::PIPE) {
        // Only names between the bars.
        close = 1;

        while (tokenAt(close)->type() == TT::IDENTIFIER) {
            names.push_back(tokenAt(close));
            ++close;

            if (tokenAt(close)->type() != TT::COMMA) {
                break;
            }

            ++close;
        }

        if (tokenAt(close)->type() != TT::PIPE) {
            return nullptr;
        }
    }

    const auto bar = tokenAt(close);
    m_current += close + 1;
    auto diagnostic = make(EXPRESSION,
                           "an anonymous function is `(x) => ...`, not `|x| ...`",
                           open->span().to(bar->span()),
                           "the parameters go in parentheses");
    const bool block = check(TT::LEFT_BRACE);

    if (!block) {
        diagnostic.fixes.push_back(
            Fix{"write `(x) => ...`",
                close == 0 ? std::vector<FixEdit>{replace(open->span(), "() =>")}
                           : std::vector<FixEdit>{replace(open->span(), "("), replace(bar->span(), ") =>")},
                Safety::Safe});
    }
    else {
        diagnostic.help.push_back("a body of statements is written with `fun`: `fun (x) { ... }`");
    }

    reportForeign(std::move(diagnostic), open);
    return shortFunction(open, names, bar);
}

// The anonymous function whose parameters, without types, are already read.
std::shared_ptr<Expr> Parser::shortFunction(const std::shared_ptr<Token>& start,
                                            const std::vector<std::shared_ptr<Token>>& names,
                                            const std::shared_ptr<Token>& arrow)
{
    auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();

    for (const auto& name : names) {
        parameters->push_back(FunDeclarationStmt::ParameterType(name, Type(VariableType::None)));
    }

    return functionBody(start,
                        parameters,
                        std::vector<bool>(names.size(), false),
                        Type(VariableType::None),
                        std::nullopt,
                        arrow,
                        start->span().to(arrow->span()),
                        {},
                        check(TT::LEFT_BRACE));
}

// `(x: int): int => x`.
void Parser::shortFunctionResult()
{
    if (!check(TT::COLON)) {
        return;
    }

    const auto colon = advance();
    const auto close = tokenAt(-2);
    const auto inArmHead = std::exchange(m_inArmHead, true);
    std::ignore = parseTypeSignature();
    m_inArmHead = inArmHead;
    auto diagnostic = make(EXPRESSION,
                           "the result of a short function has no type: it is the one of its value",
                           colon->span().to(previous()->span()),
                           "not needed");
    diagnostic.fixes.push_back(Fix{"remove the type",
                                   {replace(Span{close->span().end, previous()->span().end, colon->span().fileId}, "")},
                                   Safety::Safe});
    reportForeign(std::move(diagnostic), colon);
}

// `{ return x * 2; }`: the position of its `}`, or -1.
int32_t Parser::returnOnlyBlock() const
{
    const auto close = closingAt(0);

    if (tokenAt(1)->type() != TT::RETURN || close < 4 || tokenAt(close - 1)->type() != TT::SEMICOLON) {
        return -1;
    }

    for (int32_t i = 2; i < close - 1; ++i) {
        if (tokenAt(i)->type() == TT::SEMICOLON) {
            return -1;
        }
    }

    return close;
}

bool Parser::blockFollows() const
{
    switch (tokenAt(1)->type()) {
        case TT::VAR:
        case TT::CONST:
        case TT::RETURN:
        case TT::IF:
        case TT::FOR:
        case TT::WHILE:
        case TT::PANIC:
        case TT::TRY:
        case TT::BREAK:
        case TT::CONTINUE:
        case TT::RIGHT_BRACE:
            return true;
        default:
            break;
    }

    // A `;` between its braces.
    const auto close = closingAt(0);

    for (int32_t i = 1; i < close; ++i) {
        const auto type = tokenAt(i)->type();

        if (type == TT::SEMICOLON) {
            return true;
        }

        if (type == TT::LEFT_PAREN || type == TT::LEFT_SQUARE || type == TT::LEFT_BRACE) {
            i = std::max(i, closingAt(i));
        }
    }

    return false;
}

// `typeof x`: the value, nullptr when it is in parentheses.
std::shared_ptr<Expr> Parser::bareTypeof(const std::shared_ptr<Token>& keyword)
{
    if (!startsValue(peek()->type()) || !sameLineAt(0)) {
        return nullptr;
    }

    const NestingGuard nesting(*this);
    auto operand = unary();
    auto diagnostic = make(EXPRESSION,
                           "the value of `typeof` is written in parentheses",
                           keyword->span().to(operand->span()),
                           "without parentheses");
    diagnostic.fixes.push_back(
        Fix{"add the parentheses",
            {replace(Span{keyword->span().end, operand->span().start, keyword->span().fileId}, "("),
             replace(endOf(operand->span()), ")")},
            Safety::Safe});
    reportForeign(std::move(diagnostic), keyword);
    return operand;
}

// `int(x)`, `string(x)`; a type alone is not a value.
std::shared_ptr<Expr> Parser::typeConversion()
{
    const auto type = peek();

    if (tokenAt(1)->type() != TT::LEFT_PAREN || closingAt(1) <= 2) {
        return nullptr;
    }

    std::ignore = advance();
    const auto open = advance();

    auto value = expression();
    std::vector<FixEdit> edits;

    if (check(TT::RIGHT_PAREN)) {
        // The parentheses stay around what needs them.
        edits = takesMember(*value)
                    ? std::vector<FixEdit>{replace(type->span().to(open->span()), ""), replace(peek()->span(), "")}
                    : std::vector<FixEdit>{replace(type->span(), "")};
    }

    while (match({TT::COMMA})) {
        std::ignore = expression();
        edits.clear();
    }

    const auto end = expectClosing(TT::RIGHT_PAREN, "to close the argument list", open);
    auto node = finish(std::make_shared<GroupingExpr>(value), type->span().start, {value.get()});
    conversionDiagnostic(*value, type->type(), type, type->span().to(end->span()), std::move(edits));
    return callOf(node);
}

// `x as int`.
std::shared_ptr<Expr> Parser::asConversion(std::shared_ptr<Expr> value)
{
    const auto keyword = advance();
    const auto type = peek();
    const auto written = foreignTypeAt(0);
    std::ignore = parseTypeSignature();
    const Span removed{value->span().end, previous()->span().end, keyword->span().fileId};
    static const std::map<std::string, TT> kinds{
        {"int", TT::INT_TYPE}, {"real", TT::REAL_TYPE}, {"string", TT::STRING_TYPE}, {"bool", TT::BOOL_TYPE}};
    const auto kind = written ? kinds.find(written->text) : kinds.end();

    if (kind == kinds.end()) {
        reportForeign(
            make(EXPRESSION,
                 "the type of a value is tested with `is`, and is that one where the test holds: `if (x is T) { ... }`",
                 keyword->span().to(previous()->span()),
                 "there is no `as` between types"),
            keyword);
        return value;
    }

    conversionDiagnostic(*value, kind->second, type, keyword->span().to(previous()->span()), {replace(removed, "")});
    return value;
}

// A conversion is a method of the value: the edits take away what was written, the call is added at the end.
void Parser::conversionDiagnostic(
    const Expr& value, TT type, const std::shared_ptr<Token>& at, const Span& span, std::vector<FixEdit> edits)
{
    std::vector<std::string> methods;
    std::string message = "a conversion is a method of the value: ";
    auto safety = Safety::Safe;

    switch (type) {
        case TT::INT_TYPE:
            // Of a string, of a real.
            methods = {"trunc", "toInt"};
            message += "`x.trunc()` or `x.round()` of a real, `s.toInt()` of a string";
            safety = Safety::Maybe;
            break;
        case TT::REAL_TYPE:
            methods = {"toReal"};
            message += "`x.toReal()`";
            break;
        case TT::STRING_TYPE:
            methods = {"toString"};
            message += "`x.toString()`";
            break;
        default:
            message = "a value becomes a `bool` with a comparison: `n != 0`, `s != \"\"`";
            break;
    }

    auto diagnostic = make(EXPRESSION, message, span, "a conversion of another language");

    if (!edits.empty()) {
        for (const auto& method : methods) {
            auto all = edits;
            const auto call = "." + method + "()";
            const bool simple = takesMember(value);

            // At the end of the value: where something is taken away already, there.
            const auto last = std::find_if(all.begin(), all.end(), [&](const FixEdit& edit) {
                return edit.span.start >= value.span().end && edit.span.start != edit.span.end;
            });

            if (last != all.end()) {
                last->text = (simple ? "" : ")") + call;
            }
            else {
                all.push_back(replace(endOf(value.span()), (simple ? "" : ")") + call));
            }

            if (!simple) {
                const auto front = std::find_if(
                    all.begin(), all.end(), [&](const FixEdit& edit) { return edit.span.end == value.span().start; });

                if (front != all.end()) {
                    front->text = "(";
                }
                else {
                    all.push_back(replace(startOf(value.span()), "("));
                }
            }

            diagnostic.fixes.push_back(Fix{"convert it with " + quoted(call), std::move(all), safety});
        }
    }

    reportForeign(std::move(diagnostic), at);
}

// After a value, in call(): `x!`, `x!!`, `x!.name`.
bool Parser::assertionFollows() const
{
    if (tokenAt(0)->type() != TT::BANG || !adjacentAt(0)) {
        return false;
    }

    const auto after = tokenAt(tokenAt(1)->type() == TT::BANG ? 2 : 1)->type();
    return after == TT::SEMICOLON || after == TT::RIGHT_PAREN || after == TT::COMMA || after == TT::DOT ||
           after == TT::RIGHT_SQUARE || after == TT::LEFT_SQUARE;
}

void Parser::noneAssertion()
{
    const auto first = advance();
    const auto last = check(TT::BANG) ? advance() : first;
    reportForeign(
        make(EXPRESSION,
             "a value that can be `none` is given another one with `x ?? value`, or tested: `if (x is none) { ... }`",
             first->span().to(last->span()),
             "not an operator of Ikizama"),
        first);
}

// The operators written with words, and `**`, after an operand: `x instanceof T`, `x in values`, `x not in values`.
bool Parser::instanceofFollows() const
{
    return isWordAt(0, "instanceof") && sameLineAt(0) && sameLineAt(1);
}

std::shared_ptr<Token> Parser::instanceofKeyword()
{
    const auto keyword = advance();
    auto diagnostic = make(EXPRESSION,
                           "the type of a value is tested with `is`: `x is int`",
                           keyword->span(),
                           "a keyword of another language");
    diagnostic.fixes.push_back(Fix::replace("change to `is`", keyword->span(), "instanceof", "is", Safety::Safe));
    reportForeign(std::move(diagnostic), keyword);
    return std::make_shared<Token>(
        TT::IS, keyword->line(), keyword->column(), keyword->span().start, Variant(), keyword->span());
}

std::shared_ptr<Expr> Parser::membership(std::shared_ptr<Expr> value)
{
    const auto first = peek();
    const bool negated = !check(TT::IN);

    if (negated) {
        std::ignore = advance();
    }

    const auto in = advance();
    const auto container = coalesce();
    auto diagnostic = make(EXPRESSION,
                           negated ? "whether a value is not in a container is `!values.contains(x)`"
                                   : "whether a value is in a container is `values.contains(x)`",
                           first->span().to(in->span()),
                           "not an operator of Ikizama");

    if (container->type() == Expr::Type::VARIABLE) {
        const auto call = (negated ? "!" : "") +
                          static_cast<const VariableExpr&>(*container).name()->lexeme().toString() + ".contains(";
        diagnostic.fixes.push_back(
            Fix{"write " + quoted(call + "...)"),
                {replace(startOf(value->span()), call),
                 replace(Span{value->span().end, container->span().end, in->span().fileId}, ")")},
                Safety::Safe});
    }

    reportForeign(std::move(diagnostic), first);
    return value;
}

bool Parser::membershipFollows() const
{
    if (m_forHeader > 0 || !sameLineAt(0)) {
        return false;
    }

    return tokenAt(0)->type() == TT::IN || (isWordAt(0, "not") && tokenAt(1)->type() == TT::IN);
}

std::shared_ptr<Expr> Parser::powerOperand(const std::shared_ptr<Token>& star)
{
    const auto second = advance();
    auto right = unary();
    reportForeign(make(EXPRESSION,
                       "a power is `math::pow(a, b)`, after `import math;`",
                       star->span().to(second->span()),
                       "not an operator of Ikizama"),
                  star);
    return right;
}

// `xs[0:2]`, `xs[1..3]`: a part of a list.
std::shared_ptr<Expr> Parser::foreignSlice(const std::shared_ptr<Expr>& object, const std::shared_ptr<Token>& bracket)
{
    // The `:` or `..` of the brackets, not one inside others.
    int32_t separator = 0;

    while (true) {
        const auto type = tokenAt(separator)->type();

        if (type == TT::COLON || (type == TT::DOT && tokenAt(separator + 1)->type() == TT::DOT)) {
            break;
        }

        if (type == TT::QUESTION || type == TT::RIGHT_SQUARE || type == TT::SEMICOLON || type == TT::END_OF_FILE ||
            type == TT::COMMA || type == TT::RIGHT_PAREN || type == TT::RIGHT_BRACE) {
            return nullptr;
        }

        if (type == TT::LEFT_PAREN || type == TT::LEFT_SQUARE || type == TT::LEFT_BRACE) {
            separator = closingAt(separator);

            if (separator < 0) {
                return nullptr;
            }
        }

        ++separator;
    }

    const auto first = tokenAt(separator);
    const bool dots = first->type() == TT::DOT;
    const bool inclusive = dots && tokenAt(separator + 2)->type() == TT::EQUAL;
    const int32_t length = dots ? (inclusive ? 3 : 2) : 1;
    const auto close = closingAt(-1);

    if (close < 0 || close <= separator) {
        return nullptr;
    }

    const bool hasStart = separator > 0;
    const bool hasEnd = close > separator + length;
    const auto closing = tokenAt(close);
    auto diagnostic = make(EXPRESSION,
                           "a part of a list is `values.slice(start, end)`, of a string `s.substring(start, count)`",
                           bracket->span().to(closing->span()),
                           "a slice of another language");
    std::vector<FixEdit> edits{replace(bracket->span(), hasStart ? ".slice(" : ".slice(0"),
                               replace(first->span().to(tokenAt(separator + length - 1)->span()), hasEnd ? ", " : ""),
                               replace(closing->span(), inclusive && hasEnd ? " + 1)" : ")")};
    diagnostic.fixes.push_back(Fix{"write `.slice(start, end)`", std::move(edits), Safety::Maybe});
    reportForeign(std::move(diagnostic), bracket);
    m_current += close + 1;
    return object;
}
