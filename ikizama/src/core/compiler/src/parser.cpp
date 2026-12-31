#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/internalerror.h>

#include "parserguards.h"
#include "tokentext.h"

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

Parser::Parser(const std::shared_ptr<std::vector<std::shared_ptr<Token>>>& tokens, Source source)
    : m_statements(std::make_shared<std::vector<std::shared_ptr<Stmt>>>())
    , m_tokens(tokens)
    , m_current(0)
    , m_source(source)
{
}

void Parser::parse()
{
    m_statements->clear();
    m_errors.clear();
    m_nesting = 0;
    m_blockDepth = 0;
    m_namespaceDepth = 0;
    m_importsAllowed = true;
    m_statementFailed = false;
    m_forHeader = 0;
    m_documentation.clear();
    m_documentationLines.clear();
    m_typeNames.clear();
    m_objects.clear();
    m_expressionStart = -1;
    m_inHeader = false;
    m_inArmHead = false;
    m_inTypeTest = false;
    m_readingKey = false;

    while (!isAtEnd() && m_errors.size() < MAX_ERRORS) {
        // The imports come first (T26).
        if (!check(Token::TokenType::IMPORT)) {
            m_importsAllowed = false;
        }

        if (auto stmt = declaration(); stmt) {
            m_statements->push_back(stmt);
        }
    }

    if (!m_errors.empty()) {
        throw m_errors.front();
    }
}

const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& Parser::statements() const
{
    return m_statements;
}

const std::vector<ParserException> Parser::errors() const
{
    return m_errors;
}

std::shared_ptr<Stmt> Parser::declaration()
{
    StatementGuard guard(*this);
    const auto first = peek();
    const auto start = first->span().start;
    const auto startToken = m_current;

    std::shared_ptr<Stmt> stmt;

    try {
        // T34b: what the attributes may be written before is checked by the compiler (attributes.h).
        auto declarationAttributes = attributes();

        if (!declarationAttributes.empty() && (isAtEnd() || check(Token::TokenType::RIGHT_BRACE))) {
            throw error(expected("declaration after the attribute"));
        }

        stmt = declarationAfterAttributes(start);

        if (stmt && !declarationAttributes.empty()) {
            stmt->setAttributes(std::move(declarationAttributes));
        }
    } catch (const ParserException& error) {
        // The statement is dropped (no error node in the AST). The compiler runs on programs with syntax errors only
        // for the semantic model of the tools (T50), whose diagnostics are not reported.
        if (!m_statementFailed) {
            report(error);
        }

        synchronize();

        if (m_current == startToken && !isAtEnd()) {
            std::ignore = advance(); // always make progress
        }

        return nullptr;
    }

    if (m_current == startToken && !isAtEnd()) {
        // An error recovered without consuming anything (T50): always make progress.
        std::ignore = advance();
    }

    if (stmt) {
        document(*first, *stmt);
    }

    return stmt;
}

std::shared_ptr<Stmt> Parser::declarationAfterAttributes(int32_t start)
{
    std::shared_ptr<Stmt> stmt;
    {
        const auto next = static_cast<std::size_t>(m_current + 1);
        if (check(Token::TokenType::FUN) && next < m_tokens->size() &&
            (*m_tokens)[next]->type() == Token::TokenType::LEFT_PAREN) {
            // T56: an anonymous function at the start of an expression statement (`fun () { ... }();`).
            stmt = statement();
        }
        else if (match({Token::TokenType::FUN})) {
            stmt = spanned(funDeclarationStatement(), start);
        }
        else if (match({Token::TokenType::VAR})) {
            stmt = spanned(varDeclarationStatement(false), start);
        }
        else if (match({Token::TokenType::CONST})) {
            stmt = spanned(varDeclarationStatement(true), start);
        }
        else if (match({Token::TokenType::NAMESPACE})) {
            stmt = spanned(namespaceDeclaration(), start);
        }
        else if (match({Token::TokenType::IMPORT})) {
            stmt = spanned(importStatement(), start);
        }
        else if (match({Token::TokenType::EXPORT})) {
            stmt = spanned(exportedDeclaration(), start);
        }
        else if (match({Token::TokenType::USE})) {
            stmt = spanned(useDeclaration(), start);
        }
        else if (match({Token::TokenType::CLASS})) {
            stmt = spanned(classDeclaration(), start);
        }
        else if (match({Token::TokenType::ABSTRACT})) {
            stmt = spanned(abstractDeclaration(), start);
        }
        else if (match({Token::TokenType::PUBLIC,
                        Token::TokenType::PRIVATE,
                        Token::TokenType::PROTECTED,
                        Token::TokenType::OVERRIDE,
                        Token::TokenType::STATIC})) {
            stmt = misplacedModifier();
        }
        else if (match({Token::TokenType::TYPENAME})) {
            stmt = spanned(typeAliasDeclaration(), start);
        }
        else if (match({Token::TokenType::ENUM})) {
            stmt = spanned(enumDeclaration(), start);
        }
        else if (m_source == Source::Components && m_functionDepth == 0 &&
                 checkWord("component", {Token::TokenType::IDENTIFIER})) {
            std::ignore = advance();
            stmt = spanned(componentDeclaration(), start);
        }
        else {
            if (m_source == Source::Components && m_functionDepth == 0 && m_blockDepth == m_namespaceDepth) {
                // T84: `let x = 1;` is a declaration.
                if (auto foreign = foreignStatement()) {
                    return spanned(foreign, start);
                }

                // U17: a file of components only declares: what it does is in the handlers and in the functions.
                auto diagnostic = Diagnostic::error("E0130", "a file of components has only declarations");
                diagnostic.primary = Label::at(peek()->span(), "a statement");
                diagnostic.notes.push_back(
                    "a `.ikui` file declares components, functions, classes, constants and variables; the statements go "
                    "in the functions and in the handlers");
                report(error(diagnostic));
            }

            stmt = statement();
        }
    }
    return stmt;
}

Attributes Parser::attributes()
{
    // T34b: `#[name]`, `#[name(value, name = value, ...)]`, one after the other.
    Attributes result;

    while (match({Token::TokenType::HASH_LEFT_SQUARE})) {
        Attribute attribute;
        attribute.hash = previous();
        attribute.name = expectName("attribute name after `#[`");

        // T78a: an attribute of a native module, `#[ui::preview]`.
        while (match({Token::TokenType::COLON_COLON})) {
            attribute.qualifier.push_back(attribute.name);
            attribute.name = expectName("attribute name after `::`");
        }

        if (match({Token::TokenType::LEFT_PAREN})) {
            const auto open = previous();
            attribute.parentheses = true;

            while (!check(Token::TokenType::RIGHT_PAREN)) {
                Attribute::Argument argument;
                const auto next = static_cast<std::size_t>(m_current + 1);

                if (check(Token::TokenType::IDENTIFIER) && next < m_tokens->size() &&
                    (*m_tokens)[next]->type() == Token::TokenType::EQUAL) {
                    argument.name = advance();
                    std::ignore = advance();
                }

                if (!match({Token::TokenType::IDENTIFIER,
                            Token::TokenType::STRING,
                            Token::TokenType::NUMBER,
                            Token::TokenType::TRUE,
                            Token::TokenType::FALSE})) {
                    throw error(
                        expected("an argument of the attribute (a name, a string, a number, `true` or `false`)"));
                }

                argument.value = previous();
                attribute.arguments.push_back(std::move(argument));

                if (!match({Token::TokenType::COMMA})) {
                    break;
                }
            }

            std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the arguments of the attribute", open);
        }

        const auto close = expectClosing(Token::TokenType::RIGHT_SQUARE, "to close the attribute", attribute.hash);
        attribute.span = Span{attribute.hash->span().start, close->span().end, close->span().fileId};
        result.push_back(std::move(attribute));
    }

    return result;
}

void Parser::document(const Token& first, const Stmt& declaration)
{
    switch (declaration.type()) {
        case Stmt::Type::FunDeclaration:
            document(first, static_cast<const FunDeclarationStmt&>(declaration).name());
            break;
        case Stmt::Type::VarDeclaration:
            document(first, static_cast<const VarDeclarationStmt&>(declaration).name());
            break;
        case Stmt::Type::Namespace:
            document(first, static_cast<const NamespaceStmt&>(declaration).name());
            break;
        case Stmt::Type::Class:
            document(first, static_cast<const ClassStmt&>(declaration).name());
            break;
        case Stmt::Type::TypeAlias:
            document(first, static_cast<const TypeAliasStmt&>(declaration).name());
            break;
        case Stmt::Type::Enum:
            document(first, static_cast<const EnumStmt&>(declaration).name());
            break;
        case Stmt::Type::Component:
            document(first, static_cast<const ComponentStmt&>(declaration).name());
            break;
        default:
            break;
    }
}

void Parser::document(const Token& first, const std::shared_ptr<Token>& name)
{
    if (!name) {
        return;
    }

    // `// text` and `/// text` give `text`.
    const auto clean = [](const UnicodeString& comment) {
        std::string text;
        comment.toUTF8String(text);

        if (text.starts_with("/")) {
            text.erase(0, 1);
        }

        if (text.starts_with(" ")) {
            text.erase(0, 1);
        }

        while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
            text.pop_back();
        }

        return text;
    };

    // The comments on their own lines right before the declaration, without empty lines in between (T57: `//` comments;
    // a block comment is never documentation).
    std::vector<std::string> lines;
    std::vector<Span> spans;
    auto nextLine = first.line();
    const auto& comments = first.comments();

    for (auto it = comments.rbegin(); it != comments.rend() && it->ownLine && !it->block && it->line + 1 == nextLine;
         ++it) {
        lines.insert(lines.begin(), clean(it->text));
        spans.insert(spans.begin(), it->span);
        nextLine = it->line;
    }

    // Else a comment after the declaration, on its last line.
    if (lines.empty() && m_current > 0 && !peek()->comments().empty()) {
        const auto& comment = peek()->comments().front();

        if (!comment.ownLine && !comment.block && comment.line == previous()->line()) {
            lines.push_back(clean(comment.text));
            spans.push_back(comment.span);
        }
    }

    if (lines.empty()) {
        return;
    }

    std::string text;

    for (const auto& line : lines) {
        text += (text.empty() ? "" : "\n") + line;
    }

    m_documentation[name.get()] = text;
    m_documentationLines[name.get()] = std::move(spans);
}

std::shared_ptr<Stmt> Parser::statement()
{
    NestingGuard nesting(*this);
    const auto start = peek()->span().start;
    return spanned(statementWithoutSpan(), start);
}

std::shared_ptr<Stmt> Parser::statementWithoutSpan()
{
    if (match({Token::TokenType::CLASS})) {
        // Not where a declaration is allowed: classDeclaration() reports E0114.
        return classDeclaration();
    }

    if (match({Token::TokenType::ABSTRACT})) {
        return abstractDeclaration();
    }

    if (match({Token::TokenType::LEFT_BRACE})) {
        return blockStatement();
    }
    else if (match({Token::TokenType::IF})) {
        return ifStatement();
    }
    else if (match({Token::TokenType::WHILE})) {
        return whileStatement();
    }
    else if (match({Token::TokenType::FOR})) {
        return forStatement();
    }
    else if (match({Token::TokenType::RETURN})) {
        return returnStatement();
    }
    else if (match({Token::TokenType::BREAK, Token::TokenType::CONTINUE})) {
        return loopControlStatement();
    }
    else if (match({Token::TokenType::TRY})) {
        return tryStatement();
    }
    else if (match({Token::TokenType::PANIC})) {
        return panicStatement();
    }
    else if (match({Token::TokenType::YIELD})) {
        return yieldStatement();
    }
    else if (match({Token::TokenType::MATCH})) {
        return matchStatement();
    }
    else if (check(Token::TokenType::LABEL)) {
        return labeledLoop();
    }

    // T84: what who comes from another language writes.
    if (auto foreign = foreignStatement()) {
        return foreign;
    }

    if (check(Token::TokenType::RESERVED)) {
        return reservedWordStatement();
    }

    return expressionStatement();
}

std::shared_ptr<Stmt> Parser::reservedWordStatement()
{
    recover(expected("statement"));
    // Up to the `;` or the block that ends it: probably a construct of a future version, whose parts would otherwise
    // be reported one by one.
    const auto first = peek();

    while (!isAtEnd() && !check(Token::TokenType::RIGHT_BRACE)) {
        if (check(Token::TokenType::LEFT_BRACE)) {
            skipBlock();
            break;
        }

        if (advance()->type() == Token::TokenType::SEMICOLON) {
            break;
        }
    }

    return std::make_shared<BlockStmt>(std::make_shared<std::vector<std::shared_ptr<Stmt>>>(), first);
}

void Parser::skipBlock()
{
    // From the `{` to its `}`, both included (or to the end of the file).
    int depth = 0;

    while (!isAtEnd()) {
        const auto type = advance()->type();

        if (type == Token::TokenType::LEFT_BRACE) {
            ++depth;
        }
        else if (type == Token::TokenType::RIGHT_BRACE && --depth == 0) {
            return;
        }
    }
}

bool Parser::match(std::initializer_list<Token::TokenType> types)
{
    for (auto type : types) {
        if (check(type)) {
            std::ignore = advance();
            return true;
        }
    }

    return false;
}

bool Parser::check(Token::TokenType type)
{
    if (isAtEnd()) {
        return false;
    }

    if (auto token = peek(); token) {
        return token->type() == type;
    }
    else {
        return false;
    }
}

std::shared_ptr<Token> Parser::advance()
{
    if (!isAtEnd()) {
        m_current++;
    }

    return previous();
}

bool Parser::isAtEnd() const
{
    if (auto token = peek(); token) {
        return token->type() == Token::TokenType::END_OF_FILE;
    }

    throw InternalCompilerError("parser", "the token list does not end with END_OF_FILE");
}

std::shared_ptr<Token> Parser::peek() const
{
    if (!m_tokens->empty() && m_tokens->size() > static_cast<std::size_t>(m_current)) {
        return m_tokens->at(m_current);
    }
    else {
        return nullptr;
    }
}

std::shared_ptr<Token> Parser::previous() const
{
    if (m_current > 0 && m_tokens->size() > static_cast<std::size_t>(m_current - 1)) {
        return m_tokens->at(m_current - 1);
    }
    else {
        return peek();
    }
}

std::shared_ptr<Token> Parser::expect(Token::TokenType type,
                                      const std::string& context,
                                      const std::shared_ptr<Token>& opening)
{
    if (check(type)) {
        return advance();
    }

    auto diagnostic = expected(quoted(type), context, opening);
    addMissingToken(diagnostic, type);
    throw error(std::move(diagnostic));
}

std::shared_ptr<Token> Parser::expectName(const std::string& what)
{
    if (check(Token::TokenType::IDENTIFIER)) {
        // U17: in the tree of a component these words are objects (not after `::`: a member of a namespace).
        if (const auto name = m_objects.empty() || previous()->type() == Token::TokenType::COLON_COLON
                                  ? std::string()
                                  : peek()->lexeme().toString();
            name == "self" || name == "parent") {
            auto diagnostic = Diagnostic::error("E0129", "`" + name + "` cannot be declared in a tree of objects");
            diagnostic.primary = Label::at(peek()->span(), "declared here");
            diagnostic.notes.push_back(name == "self" ? "`self` is the object being described"
                                                      : "`parent` is the object around the one being described");
            diagnostic.help.push_back("choose another name");
            report(ParserException(peek(), diagnostic));
        }

        return advance();
    }

    auto diagnostic = expected(what);
    const auto token = peek();

    if (isKeyword(token->type())) {
        if (token->type() != Token::TokenType::RESERVED) {
            // `expected()` explains the reserved words.
            diagnostic.help.push_back(notANameHelp(*token));
        }

        // The keyword is used as a name, it does not start a statement: skip it, so that the recovery does not
        // parse it as one (e.g. `var if = 1;` would also report "expected `(` after `if`").
        std::ignore = advance();
    }

    throw ParserException(token, diagnostic);
}

Diagnostic Parser::expected(const std::string& what,
                            const std::string& context,
                            const std::shared_ptr<Token>& opening) const
{
    const auto found = peek();
    const auto last = m_current > 0 ? previous() : nullptr;

    auto diagnostic = Diagnostic::error(
        SYNTAX_ERROR_CODE, "expected " + what + (context.empty() ? "" : " " + context) + ", found " + describe(*found));

    if (last && found->line() > last->line() && found->type() != Token::TokenType::RESERVED) {
        // Something missing at the end of a line (typically `;`): point right after the last token, and show
        // the token found on the next line.
        diagnostic.primary =
            Label::at(Span{last->span().end, last->span().end, last->span().fileId}, "expected " + what);
        if (found->type() != Token::TokenType::END_OF_FILE) {
            diagnostic.secondary.push_back(Label::at(found->span(), "unexpected " + describe(*found)));
        }
    }
    else {
        diagnostic.primary = Label::at(found->span(), "expected " + what);
    }

    if (opening) {
        diagnostic.secondary.push_back(Label::at(opening->span(), "unclosed delimiter"));
    }

    // T55: a reserved word is never right anywhere: it was meant as a name.
    if (found->type() == Token::TokenType::RESERVED) {
        diagnostic.help.push_back(notANameHelp(*found));
    }

    return diagnostic;
}

bool Parser::lastComma(const std::string& what, const std::string& things)
{
    if (!check(Token::TokenType::RIGHT_PAREN)) {
        return false;
    }

    const auto comma = previous();
    auto diagnostic = Diagnostic::error("E0100", "expected another " + what + " after `,`, found `)`");
    diagnostic.primary = Label::at(comma->span(), "a comma after the last " + what);
    diagnostic.notes.push_back(things + " end without a comma, unlike the elements of a list");
    diagnostic.fixes.push_back(Fix{"remove the comma", {FixEdit{comma->span(), "", ","}}, Fix::Safety::Safe});
    report(error(std::move(diagnostic)));
    return true;
}

void Parser::addMissingToken(Diagnostic& diagnostic, Token::TokenType type) const
{
    const auto isClosing = [](Token::TokenType t) {
        return t == Token::TokenType::RIGHT_PAREN || t == Token::TokenType::RIGHT_SQUARE;
    };

    if (m_current == 0 || (type != Token::TokenType::SEMICOLON && !isClosing(type))) {
        return;
    }

    const auto found = peek();
    const auto last = previous();
    const bool endOfLine = found->line() > last->line() || found->type() == Token::TokenType::END_OF_FILE;
    bool likely = false;

    switch (found->type()) {
        // What starts a statement or ends the block: something else is wrong before the others (`x` and then `= 1`).
        case Token::TokenType::IDENTIFIER:
        case Token::TokenType::LABEL:
        case Token::TokenType::THIS:
        case Token::TokenType::SUPER:
        case Token::TokenType::HASH_LEFT_SQUARE:
            likely = endOfLine;
            break;
        case Token::TokenType::RIGHT_BRACE:
        case Token::TokenType::END_OF_FILE:
        case Token::TokenType::VAR:
        case Token::TokenType::CONST:
        case Token::TokenType::RETURN:
        case Token::TokenType::BREAK:
        case Token::TokenType::CONTINUE:
        case Token::TokenType::WHILE:
        case Token::TokenType::PANIC:
        case Token::TokenType::TRY:
        case Token::TokenType::YIELD:
        case Token::TokenType::TYPENAME:
        case Token::TokenType::ENUM:
        case Token::TokenType::CLASS:
        case Token::TokenType::ABSTRACT:
        case Token::TokenType::NAMESPACE:
        case Token::TokenType::IMPORT:
        case Token::TokenType::EXPORT:
        case Token::TokenType::USE:
        case Token::TokenType::OVERRIDE:
        case Token::TokenType::PRIVATE:
        case Token::TokenType::PROTECTED:
        case Token::TokenType::PUBLIC:
        case Token::TokenType::STATIC:
            likely = true;
            break;
        case Token::TokenType::FUN:
        case Token::TokenType::IF:
        case Token::TokenType::FOR:
        case Token::TokenType::MATCH:
            likely = endOfLine;
            break;
        case Token::TokenType::SEMICOLON:
        case Token::TokenType::LEFT_BRACE:
        case Token::TokenType::RIGHT_PAREN:
        case Token::TokenType::RIGHT_SQUARE:
            likely = isClosing(type);
            break;
        default:
            break;
    }

    if (!likely) {
        return;
    }

    const auto end = last->span().end;
    // Where a parenthesis had to be closed is a guess: `f((1 + 2 * 3;`.
    diagnostic.fixes.push_back(Fix::insert("add " + quoted(type),
                                           Span{end, end, last->span().fileId},
                                           fixedText(type),
                                           isClosing(type) ? Fix::Safety::Maybe : Fix::Safety::Safe));
}

ParserException Parser::error(Diagnostic diagnostic) const
{
    return ParserException(peek(), std::move(diagnostic));
}

void Parser::report(const ParserException& error)
{
    // Two errors on the same token are one problem seen twice.
    if (!m_errors.empty() && m_errors.back().token() == error.token()) {
        return;
    }

    m_errors.push_back(error);
}

std::vector<std::shared_ptr<Token>> Parser::typeNamesSince(std::size_t mark)
{
    mark = std::min(mark, m_typeNames.size());
    std::vector<std::shared_ptr<Token>> names(m_typeNames.begin() + static_cast<std::ptrdiff_t>(mark),
                                              m_typeNames.end());
    m_typeNames.resize(mark);
    return names;
}

void Parser::recover(Diagnostic diagnostic, const std::shared_ptr<Token>& at)
{
    if (!m_statementFailed) {
        report(ParserException(at ? at : peek(), std::move(diagnostic)));
    }

    m_statementFailed = true;
}

void Parser::endOfStatement(const std::string& context)
{
    if (check(Token::TokenType::SEMICOLON)) {
        std::ignore = advance();
        return;
    }

    endOfStatement(expected(quoted(Token::TokenType::SEMICOLON), context));
}

void Parser::endOfStatement(Diagnostic missing)
{
    if (match({Token::TokenType::SEMICOLON})) {
        return;
    }

    addMissingToken(missing, Token::TokenType::SEMICOLON);

    if (m_forHeader > 0) {
        throw error(std::move(missing));
    }

    // At the end of a line the next line starts the next statement; on the same line something unexpected follows.
    const bool endOfLine = m_current > 0 && peek()->line() > previous()->line();
    recover(std::move(missing));

    if (!endOfLine) {
        synchronize();
    }
}

std::shared_ptr<Token> Parser::expectClosing(Token::TokenType type,
                                             const std::string& context,
                                             const std::shared_ptr<Token>& opening)
{
    if (check(type)) {
        return advance();
    }

    auto diagnostic = expected(quoted(type), context, opening);
    addMissingToken(diagnostic, type);
    recover(std::move(diagnostic));
    return previous();
}

void Parser::synchronize()
{
    // Skip to the start of the next statement: after a `;`, before a keyword that starts a statement, or before
    // the `}` that closes the current block (it belongs to the block, which then ends normally).
    while (!isAtEnd()) {
        const auto token = peek();

        switch (token->type()) {
            case Token::TokenType::CLASS:
            case Token::TokenType::ABSTRACT:
            case Token::TokenType::OVERRIDE:
            case Token::TokenType::PRIVATE:
            case Token::TokenType::PROTECTED:
            case Token::TokenType::PUBLIC:
            case Token::TokenType::STATIC:
            case Token::TokenType::FUN:
            case Token::TokenType::VAR:
            case Token::TokenType::CONST:
            case Token::TokenType::FOR:
            case Token::TokenType::IF:
            case Token::TokenType::MATCH:
            case Token::TokenType::WHILE:
            case Token::TokenType::USE:
            case Token::TokenType::TYPENAME:
            case Token::TokenType::ENUM:
            case Token::TokenType::RETURN:
            case Token::TokenType::BREAK:
            case Token::TokenType::CONTINUE:
            case Token::TokenType::TRY:
            case Token::TokenType::PANIC:
            case Token::TokenType::YIELD:
            case Token::TokenType::LABEL:
            case Token::TokenType::NAMESPACE:
            case Token::TokenType::IMPORT:
            case Token::TokenType::EXPORT:
                return;
            case Token::TokenType::RIGHT_BRACE:
                if (m_blockDepth > 0) {
                    return;
                }

                break;
            case Token::TokenType::LEFT_BRACE:
                // T55: a block of the broken statement (the body of `fun type() { ... }`) is skipped whole: its
                // statements are not statements of the enclosing block. T56: what follows on the same line is still
                // the broken statement (`f(fun (x { ... }));`, `(x) => { ... };`).
                skipBlock();

                if (!isAtEnd() && peek()->line() == previous()->line()) {
                    continue;
                }

                return;
            default:
                break;
        }

        std::ignore = advance();

        if (previous()->type() == Token::TokenType::SEMICOLON) {
            return;
        }
    }
}
