// T84 (see foreignparser.cpp): the statements and the blocks as other languages write them.
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/parser.h>

#include "foreignsupport.h"

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::compiler::foreign;

std::shared_ptr<Stmt> Parser::foreignStatement()
{
    const auto first = peek();
    const auto word = wordAt(0);

    if (first->type() == TT::RESERVED) {
        return foreignTypeDeclaration();
    }

    if (first->type() != TT::IDENTIFIER && !typeKeyword(first->type())) {
        return nullptr;
    }

    const auto start = first->span().start;
    const auto next = tokenAt(1)->type();
    ForeignType type;

    if (typeBeforeNameAt(0, type) && tokenAt(type.end + 1)->type() == TT::LEFT_PAREN) {
        const auto close = closingAt(type.end + 1);

        if (close >= 0 && tokenAt(close + 1)->type() == TT::LEFT_BRACE) {
            typedFunction(type);
            return spanned(funDeclarationStatement(), start);
        }
    }

    if (first->type() == TT::IDENTIFIER) {
        const auto* keyword = foreign::declarationKeyword(word);

        if (keyword && std::string(keyword) == "fun" && foreignKeyword()) {
            return spanned(funDeclarationStatement(), start);
        }
    }

    if (auto variable = foreignVariable()) {
        return spanned(variable, start);
    }

    if (first->type() != TT::IDENTIFIER) {
        return nullptr;
    }

    if (next == TT::COLON && (tokenAt(2)->type() == TT::FOR || tokenAt(2)->type() == TT::WHILE)) {
        // `outer: for (...)`.
        auto diagnostic =
            make(STATEMENT, "a label starts with `@`: " + quoted("@" + word + ":"), first->span(), "a label");
        diagnostic.fixes.push_back(
            Fix{"write " + quoted("@" + word), {replace(startOf(first->span()), "@")}, Safety::Safe});
        reportForeign(std::move(diagnostic), first);
        (*m_tokens)[static_cast<std::size_t>(m_current)] = labelToken(first);
        return labeledLoop();
    }

    if (next == TT::COMMA) {
        return severalVariables();
    }

    if (word == "pub" && sameLineAt(1)) {
        const bool declares = next == TT::FUN || next == TT::CLASS || next == TT::ENUM || next == TT::CONST ||
                              next == TT::VAR || next == TT::RESERVED ||
                              (next == TT::IDENTIFIER && foreign::declarationKeyword(wordAt(1)));
        if (declares) {
            auto diagnostic = make(DECLARATION,
                                   "a declaration is given to the other files with `export`, not with `pub`",
                                   first->span(),
                                   "a keyword of another language");
            diagnostic.fixes.push_back(
                Fix::replace("change to `export`", first->span(), "pub", "export", Safety::Safe));
            reportForeign(std::move(diagnostic), first);
            std::ignore = advance();
            return exportedDeclaration();
        }
    }

    if ((word == "throw" || word == "raise") && sameLineAt(1) && startsValue(next) && next != TT::BANG) {
        auto diagnostic =
            make(STATEMENT,
                 "an error is returned with `return error(\"...\");`, or stops the program with `panic \"...\";`",
                 first->span(),
                 "there are no exceptions");
        diagnostic.fixes.push_back(Fix::replace("change to `panic`", first->span(), word, "panic", Safety::Maybe));
        reportForeign(std::move(diagnostic), first);
        std::ignore = advance();
        auto value = expression();
        endOfStatement("after the error");
        return std::make_shared<PanicStmt>(value, first);
    }

    if (auto import = foreignImport()) {
        return import;
    }

    return foreignBlock();
}

// The statements with a block: `switch (x) { ... }`, `foreach (...)`, `loop { ... }`, `do { ... } while (c);`, `unless`.
std::shared_ptr<Stmt> Parser::foreignBlock()
{
    const auto keyword = peek();
    const auto word = wordAt(0);
    const auto next = tokenAt(1)->type();
    const auto close = next == TT::LEFT_PAREN ? closingAt(1) : -1;
    const bool block = close >= 0 && tokenAt(close + 1)->type() == TT::LEFT_BRACE;

    if (word == "when" && block) {
        std::ignore = foreignMatch();
        return matchStatement();
    }

    if (word == "switch" && block) {
        return switchStatement();
    }

    if (word == "loop" && next == TT::LEFT_BRACE) {
        auto diagnostic = make(STATEMENT,
                               "a loop without end is `while (true) { ... }`",
                               keyword->span(),
                               "a keyword of another language");
        diagnostic.fixes.push_back(
            Fix::replace("change to `while (true)`", keyword->span(), word, "while (true)", Safety::Safe));
        reportForeign(std::move(diagnostic), keyword);
        std::ignore = advance();
        return loopBody(nullptr);
    }

    if (word == "do" && next == TT::LEFT_BRACE) {
        return doWhileStatement();
    }

    if (word == "unless" && block) {
        auto diagnostic = make(STATEMENT,
                               "the opposite of a condition is `if (!(...)) { ... }`",
                               keyword->span(),
                               "a keyword of another language");
        diagnostic.fixes.push_back(Fix{
            "write `if (!(...))`",
            {replace(keyword->span().to(tokenAt(1)->span()), "if (!("), replace(endOf(tokenAt(close)->span()), ")")},
            Safety::Safe});
        reportForeign(std::move(diagnostic), keyword);
        std::ignore = advance();
        return ifStatement();
    }

    if (word == "foreach" && close >= 0 && tokenAt(close + 1)->type() != TT::SEMICOLON) {
        bool loops = false;

        for (int32_t i = 2; i < close; ++i) {
            loops = loops || tokenAt(i)->type() == TT::IN;
        }

        if (loops) {
            auto diagnostic = make(STATEMENT,
                                   "a loop over the elements is `for (x in values) { ... }`",
                                   keyword->span(),
                                   "a keyword of another language");
            diagnostic.fixes.push_back(Fix::replace("change to `for`", keyword->span(), word, "for", Safety::Safe));
            reportForeign(std::move(diagnostic), keyword);
            std::ignore = advance();
            return forStatement();
        }
    }

    return nullptr;
}

// `when (x) { 1 -> a  else -> b }` is a `match`: its arms are corrected one by one (matchArm()).
std::shared_ptr<Token> Parser::foreignMatch()
{
    const auto keyword = advance();
    auto diagnostic = make(STATEMENT,
                           "the choice among values is `match (x) { 1 => a, _ => b }`",
                           keyword->span(),
                           "a keyword of another language");
    diagnostic.fixes.push_back(
        Fix::replace("change to `match`", keyword->span(), keyword->lexeme().toString(), "match", Safety::Safe));
    reportForeign(std::move(diagnostic), keyword);
    return keyword;
}

std::shared_ptr<Stmt> Parser::switchStatement()
{
    const auto keyword = advance();
    reportForeign(make(STATEMENT,
                       "the choice among values is `match (x) { 1 => ..., 2 | 3 => { ... } _ => ..., }`",
                       keyword->span(),
                       "there is no `switch`"),
                  keyword);
    const auto openParen = advance();
    auto statements = std::make_shared<std::vector<std::shared_ptr<Stmt>>>();
    statements->push_back(std::make_shared<ExpressionStmt>(expression()));
    std::ignore = expectClosing(TT::RIGHT_PAREN, "after the value", openParen);
    const auto openBrace = expect(TT::LEFT_BRACE, "after the value");
    // The statements of the cases are read, `break` included, so that their own errors are found.
    ++m_blockDepth;
    ++m_loopDepth;

    while (!check(TT::RIGHT_BRACE) && !isAtEnd() && m_errors.size() < MAX_ERRORS) {
        const bool isCase = wordAt(0) == "case" && tokenAt(1)->type() != TT::EQUAL;
        const bool isDefault =
            wordAt(0) == "default" && (tokenAt(1)->type() == TT::COLON || tokenAt(1)->type() == TT::ARROW);

        if (isCase || isDefault) {
            while (!isAtEnd() && !check(TT::COLON) && !check(TT::ARROW) && !check(TT::EQUAL_GREATER) &&
                   !check(TT::RIGHT_BRACE) && !check(TT::SEMICOLON)) {
                std::ignore = advance();
            }

            std::ignore = match({TT::COLON, TT::ARROW, TT::EQUAL_GREATER});
            continue;
        }

        if (auto statement = declaration()) {
            statements->push_back(statement);
        }
    }

    --m_loopDepth;
    --m_blockDepth;
    const auto closingBrace = expect(TT::RIGHT_BRACE, "to close the `switch`", openBrace);
    return std::make_shared<BlockStmt>(statements, closingBrace);
}

std::shared_ptr<Stmt> Parser::doWhileStatement()
{
    const auto keyword = advance();
    auto body = loopBody(nullptr);
    const auto brace = previous();
    auto diagnostic = make(STATEMENT,
                           "a loop that tests its condition at the end is `while (true) { ...; if (!(c)) { break; } }`",
                           keyword->span(),
                           "a keyword of another language");

    if (!check(TT::WHILE)) {
        reportForeign(std::move(diagnostic), keyword);
        return body;
    }

    const auto whileKeyword = advance();
    const auto openParen = expect(TT::LEFT_PAREN, "after `while`");
    auto condition = expression();
    std::ignore = expectClosing(TT::RIGHT_PAREN, "after the condition", openParen);

    if (check(TT::SEMICOLON)) {
        // A `continue` in the body would not reach the condition: to review.
        diagnostic.fixes.push_back(Fix{"write it with `while (true)`",
                                       {replace(keyword->span(), "while (true)"),
                                        replace(brace->span(), ""),
                                        replace(whileKeyword->span().to(openParen->span()), "if (!("),
                                        replace(peek()->span(), ") { break; } }")},
                                       Safety::Maybe});
    }

    reportForeign(std::move(diagnostic), keyword);
    endOfStatement("after the condition");
    return std::make_shared<WhileStmt>(condition, body, nullptr);
}

// The condition of `if`, `elif` and `while`, with its parentheses; `if x > 0 {` is the habit of Rust, Go, Swift, Python.
std::shared_ptr<Expr> Parser::parenthesizedCondition(const std::string& keyword)
{
    const auto word = previous();
    const auto context = "after " + quoted(keyword);
    const bool isMatch = keyword == "match";
    bool bare = !check(TT::LEFT_PAREN);

    if (!bare) {
        // `if (a) and (b) {`: what follows cannot start a statement.
        const auto close = closingAt(0);

        switch (close >= 0 ? tokenAt(close + 1)->type() : TT::END_OF_FILE) {
            case TT::AND:
            case TT::OR:
            case TT::EQUAL_EQUAL:
            case TT::BANG_EQUAL:
            case TT::LESS_EQUAL:
            case TT::GREATER_EQUAL:
            case TT::GREATER:
            case TT::PLUS:
            case TT::DOT:
                bare = true;
                break;
            default:
                break;
        }
    }

    if (bare && peek()->line() == word->line() && !isAtEnd()) {
        const auto mark = m_current;
        const auto errors = m_errors.size();
        const bool failed = m_statementFailed;
        const bool inHeader = m_inHeader;
        const auto first = peek();

        try {
            if (wordAt(0) == "let" && tokenAt(1)->type() == TT::IDENTIFIER) {
                reportForeign(
                    make(STATEMENT,
                         "a value that can be `none` is tested with `is`: `if (x is none) { ... } else { ... }`",
                         first->span(),
                         "a pattern of another language"),
                    first);

                while (!isAtEnd() && !check(TT::LEFT_BRACE) && sameLineAt(1)) {
                    std::ignore = advance();
                }

                if (check(TT::LEFT_BRACE)) {
                    m_statementFailed = true;
                    return finish(std::make_shared<VariableExpr>(first), first->span().start, {});
                }
            }
            else {
                m_inHeader = true;
                auto condition = expression();
                m_inHeader = inHeader;

                if (m_statementFailed == failed && (check(TT::LEFT_BRACE) || indentedBlockFollows())) {
                    if (check(TT::LEFT_BRACE)) {
                        auto diagnostic = make(STATEMENT,
                                               std::string("the ") + (isMatch ? "value" : "condition") + " of " +
                                                   quoted(keyword) + " is written in parentheses",
                                               condition->span(),
                                               "without parentheses");
                        diagnostic.fixes.push_back(
                            Fix{"add the parentheses",
                                {replace(startOf(condition->span()), "("), replace(endOf(condition->span()), ")")},
                                Safety::Safe});
                        reportForeign(std::move(diagnostic), first);
                    }

                    return condition;
                }
            }
        } catch (const ParserException&) {
            // Not a condition: the usual error.
            m_inHeader = inHeader;
        }

        m_current = mark;
        m_errors.erase(m_errors.begin() + static_cast<std::ptrdiff_t>(errors), m_errors.end());
        m_statementFailed = failed;
    }

    const auto openParen = expect(TT::LEFT_PAREN, context);
    auto condition = expression();
    std::ignore =
        expectClosing(TT::RIGHT_PAREN, isMatch ? "after the value of the `match`" : "after the condition", openParen);
    return condition;
}

// `if x:` and the indentation: the colon ends its line.
bool Parser::indentedBlockFollows() const
{
    if (tokenAt(0)->type() != TT::COLON || tokenAt(1)->line() == tokenAt(0)->line()) {
        return false;
    }

    // `fun f() :` with its type on the next line.
    if (tokenAt(1)->type() == TT::LEFT_PAREN || tokenAt(1)->type() == TT::NONE) {
        return false;
    }

    const auto type = foreignTypeAt(1);

    if (!type) {
        return true;
    }

    const auto after = tokenAt(type->end)->type();
    return after != TT::LEFT_BRACE && after != TT::PIPE && !(type->known && after == TT::SEMICOLON);
}

std::shared_ptr<Stmt> Parser::indentedBlock()
{
    if (!indentedBlockFollows()) {
        return nullptr;
    }

    const auto colon = peek();
    reportForeign(make(STATEMENT,
                       "a block is written between braces, `{ ... }`, not with `:` and the indentation",
                       colon->span(),
                       "the block starts here"),
                  colon);
    // Its lines are not looked at: every one would miss its `;`.
    m_statementFailed = true;
    int32_t first = 0;

    while (m_current + first > 0 && tokenAt(first - 1)->line() == colon->line()) {
        --first;
    }

    const auto column = tokenAt(first)->column();
    std::ignore = advance();

    while (!isAtEnd() && peek()->column() > column) {
        const auto line = peek()->line();

        while (!isAtEnd() && peek()->line() == line) {
            std::ignore = advance();
        }
    }

    return emptyStatement();
}

// The body of `if`, `while` and `for`: a statement, or the block of Python.
std::shared_ptr<Stmt> Parser::bodyStatement()
{
    if (auto block = indentedBlock()) {
        return block;
    }

    return statement();
}

bool Parser::foreignElif()
{
    const auto word = wordAt(0);

    if ((word != "elsif" && word != "elseif" && word != "elseIf") || tokenAt(1)->type() != TT::LEFT_PAREN) {
        return false;
    }

    const auto close = closingAt(1);

    if (close < 0 || tokenAt(close + 1)->type() != TT::LEFT_BRACE) {
        return false;
    }

    const auto keyword = advance();
    auto diagnostic = make(STATEMENT,
                           "another condition is `elif (...)`, or `else if (...)`",
                           keyword->span(),
                           "a keyword of another language");
    diagnostic.fixes.push_back(Fix::replace("change to `elif`", keyword->span(), word, "elif", Safety::Safe));
    reportForeign(std::move(diagnostic), keyword);
    return true;
}

// The header of a `for` without parentheses, or with the words of another language in them; the tokens are left as those
// of `for (x in values)`. Returns true when the header has no parentheses; body: the loop is already read.
bool Parser::foreignForHeader(std::shared_ptr<Stmt>& loop)
{
    const auto keyword = previous();

    // `for (i, x) in pairs {`.
    if (const auto close = check(TT::LEFT_PAREN) ? closingAt(0) : -1;
        close > 0 && tokenAt(close + 1)->type() == TT::IN) {
        return true;
    }

    if (!check(TT::LEFT_PAREN)) {
        if (!sameLineAt(0)) {
            return false;
        }

        if (check(TT::LEFT_BRACE)) {
            // `for { ... }`.
            auto diagnostic = make(
                STATEMENT, "a loop without end is `while (true) { ... }`", keyword->span(), "a loop without a header");
            diagnostic.fixes.push_back(
                Fix::replace("change to `while (true)`", keyword->span(), "for", "while (true)", Safety::Safe));
            reportForeign(std::move(diagnostic), keyword);
            loop = loopBody(nullptr);
            return false;
        }

        // `for x in values {`, `for i, x in values:`.
        int32_t in = 0;

        while (tokenAt(in)->type() == TT::IDENTIFIER && tokenAt(in + 1)->type() == TT::COMMA) {
            in += 2;
        }

        if (tokenAt(in)->type() == TT::IDENTIFIER && tokenAt(in + 1)->type() == TT::IN) {
            return true;
        }

        int32_t brace = 0;

        while (sameLineAt(brace) && tokenAt(brace)->type() != TT::LEFT_BRACE) {
            ++brace;
        }

        if (brace > 0 && tokenAt(brace)->type() == TT::LEFT_BRACE && sameLineAt(brace)) {
            reportForeign(make(STATEMENT,
                               "the header of a `for` is in parentheses: `for (x in values)`, `for (i in range(0, n))`",
                               peek()->span().to(tokenAt(brace - 1)->span()),
                               "a loop of another language"),
                          keyword);
            m_current += brace;
            loop = loopBody(nullptr);
        }

        return false;
    }

    // `for (const x of values)`, `for (var x in values)`, `for (int x : values)`.
    int32_t name = 1;
    ForeignType type;

    if (tokenAt(1)->type() == TT::VAR || tokenAt(1)->type() == TT::CONST ||
        (tokenAt(1)->type() == TT::IDENTIFIER && foreign::declarationKeyword(wordAt(1)) &&
         (tokenAt(2)->type() == TT::IDENTIFIER || tokenAt(2)->type() == TT::LEFT_SQUARE ||
          tokenAt(2)->type() == TT::LEFT_PAREN))) {
        name = 2;
    }

    if (typeBeforeNameAt(name, type)) {
        name = type.end;
    }

    // `[k, v]` of JavaScript.
    const bool brackets = tokenAt(name)->type() == TT::LEFT_SQUARE;
    auto last = brackets || tokenAt(name)->type() == TT::LEFT_PAREN ? closingAt(name) : name;

    while (last > 0 && tokenAt(last)->type() == TT::IDENTIFIER && tokenAt(last + 1)->type() == TT::COMMA &&
           tokenAt(last + 2)->type() == TT::IDENTIFIER) {
        last += 2;
    }

    if (last < 0 || (tokenAt(name)->type() != TT::IDENTIFIER && last == name)) {
        return false;
    }

    const auto separator = tokenAt(last + 1);
    const bool of = wordAt(last + 1) == "of";
    bool colon = separator->type() == TT::COLON;

    // `for (var i : int = 0; ...)`: the type of the variable.
    for (auto i = last + 2; colon && tokenAt(i)->type() != TT::END_OF_FILE; ++i) {
        const auto after = tokenAt(i)->type();

        if (after == TT::RIGHT_PAREN) {
            break;
        }

        colon = after != TT::SEMICOLON && after != TT::EQUAL;

        if (after == TT::LEFT_PAREN || after == TT::LEFT_SQUARE || after == TT::LEFT_BRACE) {
            i = std::max(i, closingAt(i));
        }
    }

    if (!of && !colon && !(separator->type() == TT::IN && name > 1)) {
        return false;
    }

    auto diagnostic = make(STATEMENT,
                           "a loop over the elements is `for (x in values)`, without a declaration",
                           tokenAt(1)->span().to(separator->span()),
                           "the header of another language");
    std::vector<FixEdit> edits;
    const auto variable = tokenAt(brackets ? name + 1 : name);

    if (variable != tokenAt(1)) {
        edits.push_back(replace(Span{tokenAt(1)->span().start, variable->span().start, variable->span().fileId}, ""));
    }

    if (brackets) {
        edits.push_back(replace(tokenAt(last)->span(), ""));
    }

    if (of || colon) {
        edits.push_back(replace(separator->span(), "in"));
        (*m_tokens)[static_cast<std::size_t>(m_current + last + 1)] = std::make_shared<Token>(
            TT::IN, separator->line(), separator->column(), separator->span().start, Variant(), separator->span());
    }

    // `[a, b]`: the key and the value of a map, or the parts of an element.
    diagnostic.fixes.push_back(
        Fix{"write `for (x in values)`", std::move(edits), brackets ? Safety::Maybe : Safety::Safe});
    reportForeign(std::move(diagnostic), keyword);

    const auto erase = [this](int32_t from, int32_t to) {
        m_tokens->erase(m_tokens->begin() + m_current + from, m_tokens->begin() + m_current + to);
    };

    if (brackets) {
        erase(last, last + 1);
    }

    erase(1, brackets ? name + 1 : name);
    return false;
}

void Parser::bareForHeader(const std::shared_ptr<Token>& first)
{
    if (indentedBlockFollows()) {
        return;
    }

    const auto header = first->span().to(previous()->span());
    auto diagnostic = make(STATEMENT, "the header of a `for` is written in parentheses", header, "without parentheses");
    diagnostic.fixes.push_back(
        Fix{"add the parentheses", {replace(startOf(header), "("), replace(endOf(header), ")")}, Safety::Safe});
    reportForeign(std::move(diagnostic), first);
}

// `catch (e: Error)`, `catch (Exception e)`: the name of the error, nullptr when it is written as in Ikizama.
std::shared_ptr<Token> Parser::foreignCatch()
{
    ForeignType type;
    std::shared_ptr<Token> name;
    std::optional<ForeignType> written;
    Span removed;

    if (check(TT::IDENTIFIER) && tokenAt(1)->type() == TT::COLON && (written = foreignTypeAt(2))) {
        name = peek();
        removed = Span{name->span().end, tokenAt(written->end - 1)->span().end, name->span().fileId};
    }
    else if (typeBeforeNameAt(0, type)) {
        written = type;
        name = tokenAt(type.end);
        removed = Span{peek()->span().start, name->span().start, name->span().fileId};
        ++written->end;
    }

    if (!name || tokenAt(written->end)->type() != TT::RIGHT_PAREN) {
        return nullptr;
    }

    auto diagnostic = make(STATEMENT,
                           "`catch (" + name->lexeme().toString() + ")` takes every error, without a type",
                           removed,
                           "the type is always `error`");
    // Any other type chose the errors to catch.
    diagnostic.fixes.push_back(Fix{"remove the type",
                                   {replace(removed, "")},
                                   written->text == "error" || type.text == "error" ? Safety::Safe : Safety::Maybe});
    reportForeign(std::move(diagnostic), peek());
    m_current += written->end;
    return name;
}

// The arms of a `match`: `case 1 =>`, `else ->`; the pattern follows, or true for `else`, already read.
bool Parser::foreignArm()
{
    if (wordAt(0) == "case" && tokenAt(1)->type() != TT::EQUAL_GREATER && tokenAt(1)->type() != TT::COMMA &&
        tokenAt(1)->type() != TT::PIPE && tokenAt(1)->type() != TT::IF && tokenAt(1)->type() != TT::LEFT_PAREN &&
        tokenAt(1)->type() != TT::COLON_COLON && tokenAt(1)->type() != TT::QUESTION && tokenAt(1)->type() != TT::LESS &&
        tokenAt(1)->type() != TT::LEFT_BRACE) {
        const auto word = advance();
        auto diagnostic = make(STATEMENT,
                               "an arm starts with its pattern, without `case`: `1 => ...,`",
                               word->span(),
                               "a keyword of another language");
        diagnostic.fixes.push_back(
            Fix{"remove `case`", {FixEdit{word->span(), "", "case", FixEdit::Adjust::WithSpacesAfter}}, Safety::Safe});
        reportForeign(std::move(diagnostic), word);
        return false;
    }

    if (check(TT::ELSE) && (tokenAt(1)->type() == TT::EQUAL_GREATER || tokenAt(1)->type() == TT::ARROW)) {
        const auto word = advance();
        auto diagnostic = make(
            STATEMENT, "the arm of all the other values is `_ => ...`", word->span(), "a keyword of another language");
        diagnostic.fixes.push_back(Fix::replace("change to `_`", word->span(), "else", "_", Safety::Safe));
        reportForeign(std::move(diagnostic), word);
        return true;
    }

    return false;
}

void Parser::foreignArmArrow()
{
    if (!check(TT::ARROW)) {
        return;
    }

    const auto arrow = peek();
    auto diagnostic =
        make(STATEMENT, "the value of an arm is written after `=>`, not after `->`", arrow->span(), "write `=>`");
    diagnostic.fixes.push_back(Fix::replace("change to `=>`", arrow->span(), "->", "=>", Safety::Safe));
    reportForeign(std::move(diagnostic), arrow);
    (*m_tokens)[static_cast<std::size_t>(m_current)] = std::make_shared<Token>(
        TT::EQUAL_GREATER, arrow->line(), arrow->column(), arrow->span().start, Variant(), arrow->span());
}
