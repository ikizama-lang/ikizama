// T84 (see foreignparser.cpp): the declarations, the imports, the parameters and the members as other languages write them.
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/parser.h>

#include "foreignsupport.h"

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::compiler::foreign;

// `int x = 1;`, `List<int> xs;`, `int f(int x) { ... }`: the type before a name.
bool Parser::typeBeforeNameAt(int32_t offset, ForeignType& type) const
{
    const auto found = foreignTypeAt(offset);

    if (!found || !found->known || tokenAt(found->end)->type() != TT::IDENTIFIER || !sameLineAt(found->end)) {
        return false;
    }

    type = *found;
    return true;
}

std::shared_ptr<Stmt> Parser::typedDeclaration(const ForeignType& type, const char* keyword)
{
    const auto first = peek();
    const auto name = tokenAt(type.end);
    const auto text = name->lexeme().toString() + " : " + type.text;
    const auto whole = std::string(keyword ? keyword : "var") + " " + text;
    const bool isConstant = whole.starts_with("const");
    auto diagnostic = make(DECLARATION,
                           std::string("a ") + (isConstant ? "constant" : "variable") +
                               " is declared with its type after the name: " + quoted(whole),
                           first->span().to(name->span()),
                           "the type comes after the name");
    diagnostic.fixes.push_back(
        Fix{"write " + quoted(whole), {replace(first->span().to(name->span()), keyword ? text : whole)}, Safety::Safe});
    reportForeign(std::move(diagnostic), first);

    const auto typeNamesMark = m_typeNames.size();
    auto variableType = parseTypeSignature();
    const auto typeSpan = first->span().to(previous()->span());
    auto typeNames = typeNamesSince(typeNamesMark);
    std::ignore = expectName("variable name");
    auto initializer = match({TT::EQUAL}) ? expression() : nullptr;
    moreVariables(isConstant ? "const" : "var");
    endOfStatement("after the variable declaration");
    auto declaration = std::make_shared<VarDeclarationStmt>(name, variableType, initializer, isConstant);
    declaration->setTypeSpan(typeSpan);
    declaration->setTypeNames(std::move(typeNames));
    return declaration;
}

// `const [a, b] = pair;`, `var a, b = pair;`: the names of a tuple are in parentheses.
void Parser::foreignNames(const std::string& keyword)
{
    const auto first = peek();
    const auto parenthesis = [this](int32_t offset, TT type) {
        const auto& token = tokenAt(offset);
        return std::make_shared<Token>(
            type, token->line(), token->column(), token->span().start, Variant(), token->span());
    };

    if (check(TT::LEFT_SQUARE)) {
        const auto close = closingAt(0);

        if (close < 0 || tokenAt(close + 1)->type() != TT::EQUAL) {
            return;
        }

        auto diagnostic =
            make(DECLARATION,
                 "the elements of a tuple are taken with names in parentheses: " + quoted(keyword + " (a, b) = pair;"),
                 first->span().to(tokenAt(close)->span()),
                 "names in brackets");
        diagnostic.fixes.push_back(Fix{"write them in parentheses",
                                       {replace(first->span(), "("), replace(tokenAt(close)->span(), ")")},
                                       Safety::Safe});
        reportForeign(std::move(diagnostic), first);
        const auto at = m_tokens->begin() + m_current;
        *(at + close) = parenthesis(close, TT::RIGHT_PAREN);
        *at = parenthesis(0, TT::LEFT_PAREN);
        return;
    }

    int32_t end = 0;

    while (tokenAt(end)->type() == TT::IDENTIFIER && tokenAt(end + 1)->type() == TT::COMMA) {
        end += 2;
    }

    if (end == 0 || tokenAt(end)->type() != TT::IDENTIFIER || tokenAt(end + 1)->type() != TT::EQUAL) {
        return;
    }

    const auto last = tokenAt(end);
    auto diagnostic =
        make(DECLARATION,
             "the elements of a tuple are taken with names in parentheses: " + quoted(keyword + " (a, b) = pair;"),
             first->span().to(last->span()),
             "names without parentheses");
    std::vector<FixEdit> edits{replace(startOf(first->span()), "("), replace(endOf(last->span()), ")")};
    // `var a, b = 1, 2;`: the values too.
    int32_t semicolon = end + 2;
    bool several = false;

    while (tokenAt(semicolon)->type() != TT::SEMICOLON && tokenAt(semicolon)->type() != TT::END_OF_FILE &&
           semicolon > 0) {
        const auto type = tokenAt(semicolon)->type();
        several = several || type == TT::COMMA;

        if (type == TT::LEFT_PAREN || type == TT::LEFT_SQUARE || type == TT::LEFT_BRACE) {
            semicolon = closingAt(semicolon);

            if (semicolon < 0) {
                break;
            }
        }

        ++semicolon;
    }

    if (several && semicolon > 0) {
        edits.push_back(replace(startOf(tokenAt(end + 2)->span()), "("));
        edits.push_back(replace(endOf(tokenAt(semicolon - 1)->span()), ")"));
        m_tokens->insert(m_tokens->begin() + m_current + semicolon, parenthesis(semicolon - 1, TT::RIGHT_PAREN));
        m_tokens->insert(m_tokens->begin() + m_current + end + 2, parenthesis(end + 2, TT::LEFT_PAREN));
    }

    diagnostic.fixes.push_back(Fix{"write them in parentheses", std::move(edits), Safety::Safe});
    reportForeign(std::move(diagnostic), first);
    m_tokens->insert(m_tokens->begin() + m_current + end + 1, parenthesis(end, TT::RIGHT_PAREN));
    m_tokens->insert(m_tokens->begin() + m_current, parenthesis(0, TT::LEFT_PAREN));
}

// `var a = 1, b = 2;`: a declaration each.
void Parser::moreVariables(const std::string& keyword)
{
    while (check(TT::COMMA) && tokenAt(1)->type() == TT::IDENTIFIER &&
           (tokenAt(2)->type() == TT::EQUAL || tokenAt(2)->type() == TT::COLON || tokenAt(2)->type() == TT::COMMA ||
            tokenAt(2)->type() == TT::SEMICOLON)) {
        const auto comma = advance();
        std::ignore = advance();
        auto diagnostic = make(DECLARATION,
                               "a declaration has one variable: " + quoted(keyword + " a = 1; " + keyword + " b = 2;"),
                               comma->span().to(previous()->span()),
                               "another variable");

        if (m_forHeader == 0) {
            diagnostic.fixes.push_back(
                Fix{"declare it on its own", {replace(comma->span(), "; " + keyword)}, Safety::Safe});
        }

        reportForeign(std::move(diagnostic), comma);

        if (match({TT::COLON})) {
            std::ignore = parseTypeSignature();
        }

        if (match({TT::EQUAL})) {
            std::ignore = expression();
        }
    }
}

// `var x int = 1;`: true, the type follows.
bool Parser::foreignVariableType(const std::shared_ptr<Token>& name, const std::string& keyword)
{
    const auto type = sameLineAt(0) ? foreignTypeAt(0) : std::nullopt;

    if (!type || !type->known ||
        (tokenAt(type->end)->type() != TT::EQUAL && tokenAt(type->end)->type() != TT::SEMICOLON)) {
        return false;
    }

    const auto written = keyword + " " + name->lexeme().toString() + " : " + type->text;
    auto diagnostic = make(DECLARATION,
                           "the type of a variable is written after a `:`: " + quoted(written),
                           name->span().to(tokenAt(type->end - 1)->span()),
                           "without the `:`");
    diagnostic.fixes.push_back(Fix{"add the `:`", {replace(endOf(name->span()), " :")}, Safety::Safe});
    reportForeign(std::move(diagnostic), peek());
    return true;
}

// `enum class Color`.
void Parser::foreignEnumClass()
{
    if (!check(TT::CLASS)) {
        return;
    }

    const auto keyword = advance();
    auto diagnostic = make(DECLARATION,
                           "an enum is declared with `enum` alone: `enum Color { Red, Green }`",
                           keyword->span(),
                           "not needed");
    diagnostic.fixes.push_back(
        Fix{"remove `class`", {FixEdit{keyword->span(), "", "class", FixEdit::Adjust::WithSpacesAfter}}, Safety::Safe});
    reportForeign(std::move(diagnostic), keyword);
}

std::shared_ptr<Stmt> Parser::foreignExported()
{
    auto declaration = foreignStatement();

    if (!declaration) {
        return nullptr;
    }

    switch (declaration->type()) {
        case Stmt::Type::FunDeclaration:
        case Stmt::Type::VarDeclaration:
        case Stmt::Type::Class:
        case Stmt::Type::TypeAlias:
            return declaration;
        default:
            // Reported already: nothing to export.
            m_statementFailed = true;
            return nullptr;
    }
}

void Parser::typedFunction(const ForeignType& type)
{
    const auto first = peek();
    const auto name = tokenAt(type.end)->lexeme().toString();
    const auto result = type.text == "none" ? std::string() : " : " + type.text;
    auto diagnostic = make(DECLARATION,
                           "a function is declared with `fun`, the type of its result after the parameters: " +
                               quoted("fun " + name + "(...)" + result),
                           first->span(),
                           "the type comes after the parameters");

    if (const auto close = closingAt(type.end + 1); close >= 0) {
        std::vector<FixEdit> edits{replace(first->span().to(tokenAt(type.end - 1)->span()), "fun")};

        if (!result.empty()) {
            edits.push_back(replace(endOf(tokenAt(close)->span()), result));
        }

        diagnostic.fixes.push_back(
            Fix{"write " + quoted("fun " + name + "(...)" + result), std::move(edits), Safety::Safe});
    }

    reportForeign(std::move(diagnostic), first);
    m_current += type.end;
}

// `let`, `fn`, `val mut`...: the word and what it stands for; the words are consumed. nullptr: not a declaration.
const char* Parser::foreignKeyword()
{
    const auto first = peek();
    const auto* keyword = first->type() == TT::IDENTIFIER ? foreign::declarationKeyword(wordAt(0)) : nullptr;

    if (!keyword || !sameLineAt(1)) {
        return nullptr;
    }

    const std::string written = wordAt(0);
    const bool isFunction = std::string(keyword) == "fun";
    // `let mut x`.
    const int32_t name = !isFunction && wordAt(1) == "mut" && tokenAt(2)->type() == TT::IDENTIFIER ? 2 : 1;
    const auto after = tokenAt(name + 1)->type();

    if (isFunction) {
        if (tokenAt(1)->type() != TT::IDENTIFIER || (after != TT::LEFT_PAREN && after != TT::LESS)) {
            return nullptr;
        }
    }
    else if (tokenAt(name)->type() == TT::LEFT_PAREN) {
        // `let (a, b) = f();`; `let(a, b)` alone is a call.
        const auto close = closingAt(name);

        if (close < 0 || (tokenAt(close + 1)->type() != TT::EQUAL && tokenAt(close + 1)->type() != TT::COLON)) {
            return nullptr;
        }
    }
    else if (tokenAt(name)->type() != TT::IDENTIFIER ||
             (after != TT::COLON && after != TT::EQUAL && after != TT::SEMICOLON && after != TT::COMMA &&
              after != TT::IDENTIFIER)) {
        return nullptr;
    }

    const std::string what = isFunction ? "a function" : std::string(keyword) == "const" ? "a constant" : "a variable";
    const auto span = first->span().to(tokenAt(name - 1)->span());
    const auto shown = name == 2 ? written + " mut" : written;
    auto diagnostic = make(DECLARATION,
                           what + " is declared with " + quoted(keyword) + ", not with " + quoted(shown),
                           span,
                           "a keyword of another language");
    diagnostic.fixes.push_back(Fix{"change to " + quoted(keyword), {replace(span, keyword)}, Safety::Safe});
    reportForeign(std::move(diagnostic), first);
    m_current += name;
    return keyword;
}

std::shared_ptr<Stmt> Parser::foreignVariable()
{
    ForeignType type;

    if (check(TT::IDENTIFIER) && tokenAt(1)->type() == TT::COLON && tokenAt(2)->type() == TT::EQUAL && adjacentAt(2)) {
        // `x := 1`.
        const auto name = advance();
        const auto colon = advance();
        const auto equal = advance();
        auto diagnostic =
            make(DECLARATION,
                 "a variable is declared with `var`: " + quoted("var " + name->lexeme().toString() + " = ...;"),
                 colon->span().to(equal->span()),
                 "not an operator of Ikizama");
        diagnostic.fixes.push_back(Fix{"declare it with `var`",
                                       {replace(startOf(name->span()), "var "), replace(colon->span(), "")},
                                       Safety::Safe});
        reportForeign(std::move(diagnostic), colon);
        auto value = expression();
        endOfStatement("after the variable declaration");
        return std::make_shared<VarDeclarationStmt>(name, Type(VariableType::None), value, false);
    }

    if (check(TT::IDENTIFIER) && tokenAt(1)->type() == TT::COLON) {
        // `x: int = 1`.
        const auto written = foreignTypeAt(2);

        if (written && written->known &&
            (tokenAt(written->end)->type() == TT::EQUAL || tokenAt(written->end)->type() == TT::SEMICOLON)) {
            const auto name = peek();
            auto diagnostic = make(DECLARATION,
                                   "a variable is declared with `var`: " +
                                       quoted("var " + name->lexeme().toString() + " : " + written->text),
                                   name->span(),
                                   "declared without `var`");
            diagnostic.fixes.push_back(
                Fix{"declare it with `var`", {replace(startOf(name->span()), "var ")}, Safety::Safe});
            reportForeign(std::move(diagnostic), name);
            return varDeclarationStatement(false);
        }

        return nullptr;
    }

    if (typeBeforeNameAt(0, type) &&
        (tokenAt(type.end + 1)->type() == TT::EQUAL || tokenAt(type.end + 1)->type() == TT::SEMICOLON)) {
        return typedDeclaration(type);
    }

    if (const auto* keyword = foreignKeyword()) {
        return std::string(keyword) == "fun" ? funDeclarationStatement()
                                             : varDeclarationStatement(std::string(keyword) == "const");
    }

    return nullptr;
}

// `struct`, `type`, `interface`, `trait`: words reserved for a future version, whose meaning in the other languages has
// another form today.
std::shared_ptr<Stmt> Parser::foreignTypeDeclaration()
{
    const auto keyword = peek();
    const auto word = wordAt(0);

    if (tokenAt(1)->type() != TT::IDENTIFIER || !sameLineAt(1)) {
        return nullptr;
    }

    const auto name = wordAt(1);

    if (word == "struct" && (tokenAt(2)->type() == TT::LEFT_BRACE || tokenAt(2)->type() == TT::LESS)) {
        auto diagnostic =
            make(DECLARATION,
                 "a type with fields is declared with `class`: " + quoted("class " + name + " { var x : int; }"),
                 keyword->span(),
                 "a keyword of another language");
        diagnostic.fixes.push_back(Fix::replace("change to `class`", keyword->span(), word, "class", Safety::Safe));
        reportForeign(std::move(diagnostic), keyword);
        std::ignore = advance();
        return classDeclaration();
    }

    if (word == "type" && tokenAt(2)->type() == TT::EQUAL) {
        auto diagnostic =
            make(DECLARATION,
                 "another name for a type is declared with `typename`: " + quoted("typename " + name + " = ...;"),
                 keyword->span(),
                 "a keyword of another language");
        diagnostic.fixes.push_back(
            Fix::replace("change to `typename`", keyword->span(), word, "typename", Safety::Safe));
        reportForeign(std::move(diagnostic), keyword);
        std::ignore = advance();
        return typeAliasDeclaration();
    }

    if (word == "interface" || word == "trait") {
        reportForeign(make(DECLARATION,
                           "there are no interfaces: an abstract class has the methods to implement, `abstract class " +
                               name + " { abstract fun area() : real; }`",
                           keyword->span(),
                           "a keyword of another language"),
                      keyword);
        m_statementFailed = true;
        return reservedWordStatement();
    }

    return nullptr;
}

// `a, b = b, a;`.
std::shared_ptr<Stmt> Parser::severalVariables()
{
    int32_t end = 0;

    while (tokenAt(end)->type() == TT::IDENTIFIER && tokenAt(end + 1)->type() == TT::COMMA) {
        end += 2;
    }

    if (tokenAt(end)->type() != TT::IDENTIFIER || tokenAt(end + 1)->type() != TT::EQUAL) {
        return nullptr;
    }

    const auto first = peek();
    const auto last = tokenAt(end);
    m_current += end + 2;
    const auto valuesStart = peek();
    auto value = expression();
    bool several = false;

    while (match({TT::COMMA})) {
        several = true;
        std::ignore = expression();
    }

    auto diagnostic = make(STATEMENT,
                           "several variables are assigned together as a tuple: `(a, b) = (b, a);`",
                           first->span().to(last->span()),
                           "names without parentheses");
    std::vector<FixEdit> edits{replace(startOf(first->span()), "("), replace(endOf(last->span()), ")")};

    if (several) {
        edits.push_back(replace(startOf(valuesStart->span()), "("));
        edits.push_back(replace(endOf(previous()->span()), ")"));
    }

    diagnostic.fixes.push_back(Fix{"put them in parentheses", std::move(edits), Safety::Safe});
    reportForeign(std::move(diagnostic), first);
    endOfStatement("after the values");
    return std::make_shared<ExpressionStmt>(value);
}

// `from io import println;`, `using io;`, `package main;`, `mod geo;`.
std::shared_ptr<Stmt> Parser::foreignImport()
{
    const auto first = peek();
    const auto word = wordAt(0);
    const auto next = tokenAt(1)->type();

    if (!sameLineAt(1) || (next != TT::IDENTIFIER && next != TT::STRING)) {
        return nullptr;
    }

    int32_t end = 1;

    while (sameLineAt(end + 1) && tokenAt(end + 1)->type() != TT::SEMICOLON) {
        ++end;
    }

    if (word == "from") {
        int32_t import = 2;

        while (import <= end && tokenAt(import)->type() != TT::IMPORT) {
            ++import;
        }

        if (import > end) {
            return nullptr;
        }

        auto diagnostic = foreignImportDiagnostic(first->span().to(tokenAt(import)->span()));
        const auto after = tokenAt(end + 2);

        // The imports come before the `use`: the fix is for the last one.
        if (next == TT::IDENTIFIER && import == 2 && end == 3 && tokenAt(3)->type() == TT::IDENTIFIER &&
            tokenAt(4)->type() == TT::SEMICOLON && after->type() != TT::IMPORT &&
            !(after->type() == TT::IDENTIFIER && after->lexeme().toString() == "from")) {
            const auto library = tokenAt(1);
            diagnostic.fixes.push_back(
                Fix{"write " + quoted("import " + wordAt(1) + "; use " + wordAt(1) + "::" + wordAt(3) + ";"),
                    {FixEdit{first->span(), "import", "from"},
                     replace(Span{library->span().end, tokenAt(3)->span().start, library->span().fileId},
                             "; use " + wordAt(1) + "::")},
                    Safety::Safe});
        }

        reportForeign(std::move(diagnostic), first);
    }
    else if (word == "using" || word == "package" || word == "mod") {
        if (word == "using") {
            reportForeign(foreignImportDiagnostic(first->span()), first);
        }
        else {
            auto diagnostic =
                make(IMPORT,
                     "a file is a module without declaring it: another file imports it with `import \"file.iki\";`",
                     first->span(),
                     "a keyword of another language");
            reportForeign(std::move(diagnostic), first);
        }
    }
    else {
        return nullptr;
    }

    m_current += end + 1;
    std::ignore = match({TT::SEMICOLON});
    // The imports that follow are not late.
    m_importsAllowed = m_blockDepth == 0;
    return emptyStatement();
}

Diagnostic Parser::foreignImportDiagnostic(const Span& at) const
{
    auto diagnostic = make(IMPORT,
                           "a library is imported with `import io;`, a file with `import \"file.iki\";`",
                           at,
                           "an import of another language");
    diagnostic.help.push_back(
        "`use io::println;` after the imports gives a short name; without it, `io::println(...)`");
    return diagnostic;
}

// After `import`: `import { a } from "x"`, `import * as x from "y"`, `import a.b`, `import std::io`, `import a from "x"`.
bool Parser::foreignImportPath()
{
    const auto keyword = previous();
    const auto type = peek()->type();
    const auto next = tokenAt(1)->type();
    const bool path = type == TT::IDENTIFIER;

    if (type != TT::LEFT_BRACE && type != TT::STAR &&
        !(path && (next == TT::DOT || next == TT::COLON_COLON || next == TT::COMMA ||
                   (next == TT::IDENTIFIER && wordAt(1) == "from")))) {
        return false;
    }

    auto diagnostic = foreignImportDiagnostic(path ? peek()->span().to(tokenAt(1)->span()) : peek()->span());

    if (path && wordAt(0) == "std" && tokenAt(2)->type() == TT::IDENTIFIER && tokenAt(3)->type() == TT::SEMICOLON) {
        diagnostic.fixes.push_back(Fix{"write " + quoted("import " + wordAt(2) + ";"),
                                       {replace(peek()->span().to(tokenAt(1)->span()), "")},
                                       Safety::Safe});
    }

    reportForeign(std::move(diagnostic), keyword);

    if (type == TT::LEFT_BRACE) {
        skipBlock();
    }

    while (!isAtEnd() && peek()->line() == previous()->line() && !check(TT::SEMICOLON)) {
        std::ignore = advance();
    }

    std::ignore = match({TT::SEMICOLON});
    return true;
}

// The parameters `self` and `this` of a method.
bool Parser::foreignSelf()
{
    int32_t at = check(TT::AMPERSAND) ? 1 : 0;

    if (at == 1 && wordAt(1) == "mut") {
        at = 2;
    }

    const auto after = tokenAt(at + 1)->type();

    if (m_classDepth == 0 || m_functionDepth > 0 || (wordAt(at) != "self" && tokenAt(at)->type() != TT::THIS) ||
        (after != TT::COMMA && after != TT::RIGHT_PAREN)) {
        return false;
    }

    const auto first = peek();
    const auto span = first->span().to(tokenAt(at)->span());
    auto diagnostic =
        make(DECLARATION, "the instance is `this` in a method, and it is not a parameter", span, "not a parameter");
    const auto end = after == TT::COMMA ? tokenAt(at + 2)->span().start : span.end;
    diagnostic.fixes.push_back(
        Fix{"remove the parameter", {replace(Span{span.start, end, span.fileId}, "")}, Safety::Safe});
    reportForeign(std::move(diagnostic), first);
    m_current += at + 1 + (after == TT::COMMA ? 1 : 0);
    return true;
}

// `int x` and `x int`: a parameter with its type on the wrong side, or without the `:`.
std::optional<FunDeclarationStmt::ParameterType> Parser::foreignParameter()
{
    if (tokenAt(1)->type() == TT::COLON) {
        return std::nullopt;
    }

    ForeignType type;
    const auto ends = [this](int32_t at) {
        const auto after = tokenAt(at)->type();
        return after == TT::COMMA || after == TT::RIGHT_PAREN || after == TT::EQUAL;
    };
    const auto first = peek();

    if (typeBeforeNameAt(0, type) && ends(type.end + 1)) {
        const auto name = tokenAt(type.end);
        const auto written = name->lexeme().toString() + " : " + type.text;
        const auto span = first->span().to(name->span());
        auto diagnostic = make(DECLARATION,
                               "a parameter is its name, then its type: " + quoted(written),
                               span,
                               "the type comes after the name");
        diagnostic.fixes.push_back(Fix{"write " + quoted(written), {replace(span, written)}, Safety::Safe});
        reportForeign(std::move(diagnostic), first);
        auto parameterType = parseTypeSignature();
        return FunDeclarationStmt::ParameterType(expectName("parameter name"), parameterType);
    }

    if (check(TT::IDENTIFIER)) {
        if (const auto after = foreignTypeAt(1); after && after->known && sameLineAt(1) && ends(after->end)) {
            const auto name = advance();
            const auto written = name->lexeme().toString() + " : " + after->text;
            auto diagnostic = make(DECLARATION,
                                   "the type of a parameter is written after a `:`: " + quoted(written),
                                   name->span().to(tokenAt(after->end - 2)->span()),
                                   "without the `:`");
            diagnostic.fixes.push_back(Fix{"add the `:`", {replace(endOf(name->span()), " :")}, Safety::Safe});
            reportForeign(std::move(diagnostic), first);
            return FunDeclarationStmt::ParameterType(name, parseTypeSignature());
        }
    }

    return std::nullopt;
}

// The type of the result written `-> int`, or without anything before it; true: the type follows.
bool Parser::foreignResult()
{
    if (check(TT::ARROW)) {
        const auto arrow = advance();
        auto diagnostic = make(
            DECLARATION, "the type of the result is written after a `:`, not after `->`", arrow->span(), "write `:`");
        diagnostic.fixes.push_back(Fix::replace("change to `:`", arrow->span(), "->", ":", Safety::Safe));
        reportForeign(std::move(diagnostic), arrow);
        return true;
    }

    if (const auto type = foreignTypeAt(0);
        type && type->known && sameLineAt(0) && tokenAt(type->end)->type() == TT::LEFT_BRACE) {
        const auto first = peek();
        auto diagnostic = make(DECLARATION,
                               "the type of the result is written after a `:`: " + quoted(") : " + type->text),
                               first->span().to(tokenAt(type->end - 1)->span()),
                               "without the `:`");
        diagnostic.fixes.push_back(Fix{"add the `:`", {replace(startOf(first->span()), ": ")}, Safety::Safe});
        reportForeign(std::move(diagnostic), first);
        return true;
    }

    return false;
}

// `fun f(x : int) : int = x + 1;`.
std::shared_ptr<Stmt> Parser::expressionBody(bool hasResult)
{
    const auto equal = advance();
    auto value = expression();
    auto diagnostic = make(
        DECLARATION, "the body of a function is a block: `{ return ...; }`", equal->span(), "a body without braces");

    if (hasResult && check(TT::SEMICOLON)) {
        diagnostic.fixes.push_back(Fix{"write `{ return ...; }`",
                                       {replace(equal->span(), "{ return"), replace(endOf(peek()->span()), " }")},
                                       Safety::Maybe});
    }

    reportForeign(std::move(diagnostic), equal);
    endOfStatement("after the value");
    auto statements = std::make_shared<std::vector<std::shared_ptr<Stmt>>>();
    statements->push_back(std::make_shared<ReturnStmt>(value, equal));
    return std::make_shared<BlockStmt>(statements, previous());
}

// `class B extends A`, `class B implements A`, `class B(A):`: true when the base follows.
bool Parser::foreignBase()
{
    const auto word = wordAt(0);

    if ((word == "extends" || word == "implements") && tokenAt(1)->type() == TT::IDENTIFIER) {
        const auto keyword = advance();
        auto diagnostic = make(DECLARATION,
                               "the base of a class is written after a `:`: " + quoted("class B : " + wordAt(0)),
                               keyword->span(),
                               "a keyword of another language");
        diagnostic.fixes.push_back(Fix::replace(
            "change to `:`", keyword->span(), word, ":", word == "extends" ? Safety::Safe : Safety::Maybe));
        reportForeign(std::move(diagnostic), keyword);
        return true;
    }

    if (check(TT::LEFT_PAREN) && tokenAt(1)->type() == TT::RIGHT_PAREN) {
        // `class A():`.
        const auto open = advance();
        const auto span = open->span().to(advance()->span());
        auto diagnostic = make(DECLARATION, "a class without a base has no parentheses", span, "not needed");
        diagnostic.fixes.push_back(Fix{"remove the parentheses", {replace(span, "")}, Safety::Safe});
        reportForeign(std::move(diagnostic), open);
        return false;
    }

    if (check(TT::LEFT_PAREN) && tokenAt(1)->type() == TT::IDENTIFIER && tokenAt(2)->type() == TT::RIGHT_PAREN) {
        const auto open = advance();
        auto diagnostic = make(DECLARATION,
                               "the base of a class is written after a `:`: " + quoted("class B : " + wordAt(0)),
                               open->span().to(tokenAt(1)->span()),
                               "the base class");
        diagnostic.fixes.push_back(
            Fix{"write it after a `:`", {replace(open->span(), " : "), replace(tokenAt(1)->span(), "")}, Safety::Safe});
        reportForeign(std::move(diagnostic), open);
        // The `)` goes.
        m_tokens->erase(m_tokens->begin() + m_current + 1);
        return true;
    }

    return false;
}

// `: A, B`, `extends A implements B`: a class has one base.
void Parser::otherBases()
{
    if (!check(TT::COMMA) && !isWordAt(0, "implements")) {
        return;
    }

    const auto first = peek();

    while (!isAtEnd() && !check(TT::LEFT_BRACE) && !check(TT::SEMICOLON) && !check(TT::COLON)) {
        std::ignore = advance();
    }

    auto diagnostic = make(DECLARATION, "a class has one base", first->span().to(previous()->span()), "another base");
    diagnostic.help.push_back("what the classes have in common goes in an abstract class, or in a field");
    reportForeign(std::move(diagnostic), first);
}

// A member of a class without `var` or `fun`, or with the keywords of another language: what it is; the tokens are left at
// its name (Kind::Typed: at its type).
Parser::ForeignMember Parser::foreignMember(ForeignType& type)
{
    const auto first = peek();

    if (first->type() != TT::IDENTIFIER && !typeKeyword(first->type())) {
        return ForeignMember::None;
    }

    const auto word = wordAt(0);
    const auto next = tokenAt(1)->type();

    if (const auto* keyword = foreignKeyword()) {
        if (std::string(keyword) != "fun") {
            return std::string(keyword) == "const" ? ForeignMember::Constant : ForeignMember::Variable;
        }

        if (wordAt(0) == "__init__" || wordAt(0) == "constructor") {
            constructorName(wordAt(0), "init");
        }

        return ForeignMember::Function;
    }

    if (typeBeforeNameAt(0, type)) {
        const auto after = tokenAt(type.end + 1)->type();

        if (after == TT::LEFT_PAREN) {
            typedFunction(type);
            return ForeignMember::Function;
        }

        if (after == TT::SEMICOLON || after == TT::EQUAL) {
            return ForeignMember::Typed;
        }
    }

    if (next == TT::COLON) {
        auto diagnostic = make(DECLARATION,
                               "a field is declared with `var`: " + quoted("var " + word + " : ...;"),
                               first->span(),
                               "declared without `var`");
        diagnostic.fixes.push_back(
            Fix{"declare it with `var`", {replace(startOf(first->span()), "var ")}, Safety::Safe});
        reportForeign(std::move(diagnostic), first);
        return ForeignMember::Variable;
    }

    if (next == TT::LEFT_PAREN) {
        if (word == "constructor") {
            constructorName(word, "fun init");
            return ForeignMember::Function;
        }

        auto diagnostic = make(DECLARATION,
                               "a method is declared with `fun`: " + quoted("fun " + word + "(...)"),
                               first->span(),
                               "declared without `fun`");
        diagnostic.fixes.push_back(
            Fix{"declare it with `fun`", {replace(startOf(first->span()), "fun ")}, Safety::Safe});
        reportForeign(std::move(diagnostic), first);
        return ForeignMember::Function;
    }

    return ForeignMember::None;
}

// The current token is the name of a constructor in another language.
void Parser::constructorName(const std::string& written, const std::string& replacement)
{
    const auto name = peek();
    auto diagnostic =
        make(DECLARATION, "the constructor of a class is `fun init(...)`", name->span(), "the constructor");
    diagnostic.fixes.push_back(
        Fix::replace("change to " + quoted(replacement), name->span(), written, replacement, Safety::Safe));
    reportForeign(std::move(diagnostic), name);
    (*m_tokens)[static_cast<std::size_t>(m_current)] = std::make_shared<Token>(
        TT::IDENTIFIER, name->line(), name->column(), name->span().start, Variant(RawString("init")), name->span());
}
