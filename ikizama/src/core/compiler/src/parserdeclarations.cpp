// Parser: the declarations: functions, variables, classes, enums, modules.
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/expr.h>

#include "parserguards.h"
#include "tokentext.h"

#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

// T88: the type of a literal, also with a minus before it; empty for the other expressions.
std::string literalType(const Expr* expr)
{
    if (expr && expr->type() == Expr::Type::UNARY) {
        const auto& unary = static_cast<const UnaryExpr&>(*expr);
        const auto type =
            unary.operatorToken()->type() == Token::TokenType::MINUS ? literalType(unary.rightExpr().get()) : "";
        return type == "int" || type == "real" ? type : "";
    }

    if (!expr || expr->type() != Expr::Type::LITERAL) {
        return "";
    }

    const auto& literal = *static_cast<const LiteralExpr&>(*expr).literal();

    if (literal.type() == Token::TokenType::BYTES) {
        return "bytes";
    }

    switch (literal.lexeme().variableType()) {
        case VariableType::Int:
            return "int";
        case VariableType::Real:
            return "real";
        case VariableType::String:
            return "string";
        case VariableType::Bool:
            return "bool";
        default:
            return "";
    }
}

} // namespace

std::shared_ptr<Stmt> Parser::funDeclarationStatement(bool abstractMethod)
{
    auto name = expectName("function name");
    // T33: a generic function.
    std::vector<FunDeclarationStmt::TypeParameter> typeParameters;

    if (match({Token::TokenType::LESS})) {
        typeParameters = typeParameterList();
    }

    const auto openParen = expect(Token::TokenType::LEFT_PAREN, "after the function name");
    const auto typeNamesMark = m_typeNames.size();

    FunDeclarationStmt::ParametersListPtrType parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();
    // T63: the default values, one per parameter (null without one).
    std::vector<std::shared_ptr<Expr>> defaults;
    std::shared_ptr<Token> firstDefault;

    std::ignore = foreignSelf();

    if (!check(Token::TokenType::RIGHT_PAREN)) {
        do {
            if (parameters->size() >= 255) {
                auto diagnostic = Diagnostic::error("E0102", "a function cannot have more than 255 parameters");
                diagnostic.primary = Label::at(peek()->span());
                throw ParserException(peek(), diagnostic);
            }

            // T84: `int x`, `x int`.
            const auto foreign = foreignParameter();
            const auto identifier = foreign ? foreign->first : expectName("parameter name");

            if (!foreign && !check(Token::TokenType::COLON)) {
                auto diagnostic = expected(quoted(Token::TokenType::COLON), "after the parameter name");
                diagnostic.help.push_back("parameters are declared with their type: `" +
                                          identifier->lexeme().toString() + " : int`");
                throw error(diagnostic);
            }

            if (foreign) {
                parameters->push_back(*foreign);
            }
            else {
                std::ignore = advance();
                parameters->push_back(FunDeclarationStmt::ParameterType(identifier, parseTypeSignature()));
            }

            if (match({Token::TokenType::EQUAL})) {
                defaults.push_back(expression());

                if (!firstDefault) {
                    firstDefault = identifier;
                }
            }
            else {
                defaults.push_back(nullptr);

                if (firstDefault) {
                    auto diagnostic = Diagnostic::error(
                        "E0122",
                        "parameter " + ("`" + identifier->lexeme().toString() + "`") + " needs a default value");
                    diagnostic.primary = Label::at(identifier->span(), "no default value");
                    diagnostic.secondary.push_back(
                        Label::at(firstDefault->span(),
                                  ("`" + firstDefault->lexeme().toString() + "`") + " has a default value"));
                    diagnostic.notes.push_back("the parameters with a default value come after the other ones");
                    diagnostic.help.push_back("give it a default value, or move it before " +
                                              ("`" + firstDefault->lexeme().toString() + "`"));
                    report(ParserException(identifier, diagnostic));
                }
            }
        } while (match({Token::TokenType::COMMA}) && !lastComma("parameter", "the parameters of a function"));
    }

    if (!firstDefault) {
        defaults.clear();
    }

    std::ignore = expect(Token::TokenType::RIGHT_PAREN, "to close the parameter list", openParen);

    Type returnType = Type(VariableType::None);
    std::optional<Span> returnTypeSpan;
    // T84: the body of Python, after a `:`, or the one of Kotlin, after a `=`.
    auto foreignBody = indentedBlock();

    if (!foreignBody && (match({Token::TokenType::COLON}) || foreignResult())) {
        const auto typeStart = peek()->span().start;
        returnType = parseTypeSignature();
        returnTypeSpan = Span{typeStart, previous()->span().end, previous()->span().fileId};
        foreignBody = indentedBlock();
    }

    const Span signatureSpan{name->span().start, previous()->span().end, name->span().fileId};
    auto typeNames = typeNamesSince(typeNamesMark);

    if (!foreignBody && !abstractMethod && check(Token::TokenType::EQUAL)) {
        foreignBody = expressionBody(returnTypeSpan.has_value());
    }

    // T34: an abstract method ends with `;`, the others have a body.
    if (foreignBody) {
        abstractMethod = false;
    }
    else if (abstractMethod && check(Token::TokenType::LEFT_BRACE)) {
        // Reported; the body is read (and dropped) so that the class goes on after it.
        auto diagnostic = Diagnostic::error("E0120", "an abstract method cannot have a body");
        diagnostic.primary = Label::at(peek()->span(), "a body");
        diagnostic.help.push_back("end the declaration with `;`, or remove `abstract` to implement it here");
        report(ParserException(peek(), diagnostic));
    }
    else if (abstractMethod) {
        endOfStatement("after the declaration of an abstract method");
        auto declaration = std::make_shared<FunDeclarationStmt>(name, parameters, returnType, nullptr);
        declaration->setDefaults(std::move(defaults));
        declaration->setTypeParameters(std::move(typeParameters));
        declaration->setSignatureSpans(signatureSpan, returnTypeSpan);
        declaration->setTypeNames(std::move(typeNames));
        return declaration;
    }

    if (!foreignBody && check(Token::TokenType::SEMICOLON) && m_classDepth > 0 && m_functionDepth == 0) {
        auto diagnostic = Diagnostic::error("E0120", "a method without a body must be abstract");
        diagnostic.primary = Label::at(peek()->span(), "no body");
        diagnostic.help.push_back("declare it `abstract fun " + name->lexeme().toString() +
                                  "(...);` in an abstract class, or give it a body");
        throw error(diagnostic);
    }

    // The body of a function is always a block (grammar: funDecl → ... blockStmt).
    if (!foreignBody && !check(Token::TokenType::LEFT_BRACE)) {
        auto diagnostic = expected(quoted(Token::TokenType::LEFT_BRACE), "before the function body");
        diagnostic.help.push_back("the body of a function is a block: `fun " + name->lexeme().toString() +
                                  "() { ... }`");
        throw error(diagnostic);
    }

    // `break` and `continue` in the body cannot refer to the loops around the declaration.
    const auto loopDepth = std::exchange(m_loopDepth, 0);
    const auto labelsStart = std::exchange(m_labelsStart, m_labels.size());
    ++m_functionDepth;
    // T43: whether the body has a `yield`.
    const auto sawYield = std::exchange(m_sawYield, false);
    std::shared_ptr<Stmt> body;

    try {
        body = foreignBody ? foreignBody : statement();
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
    const bool generator = std::exchange(m_sawYield, sawYield);

    auto declaration =
        std::make_shared<FunDeclarationStmt>(name, parameters, returnType, abstractMethod ? nullptr : body);
    if (generator) {
        declaration->setGenerator();
    }

    declaration->setDefaults(std::move(defaults));
    declaration->setTypeParameters(std::move(typeParameters));
    declaration->setSignatureSpans(signatureSpan, returnTypeSpan);
    declaration->setTypeNames(std::move(typeNames));
    return declaration;
}

std::shared_ptr<Stmt> Parser::varDeclarationStatement(bool isConstant, bool valueOptional)
{
    const std::string keyword = isConstant ? "const" : "var";
    const auto declarationKind = std::string(isConstant ? "constant" : "variable");

    // T84: `const int x = 1;`, `const [a, b] = pair;`, `var a, b = pair;`.
    if (ForeignType type;
        !check(Token::TokenType::LEFT_PAREN) && typeAt(1) != Token::TokenType::EQUAL &&
        typeAt(1) != Token::TokenType::COLON && typeBeforeNameAt(0, type) &&
        (typeAt(type.end + 1) == Token::TokenType::EQUAL || typeAt(type.end + 1) == Token::TokenType::SEMICOLON)) {
        return typedDeclaration(type, isConstant ? "const" : "var");
    }

    foreignNames(keyword);

    if (check(Token::TokenType::LEFT_PAREN)) {
        // T62: `const (q, r) = divmod(7, 2);`, also with a type: `var (a, b) : (int, real) = ...;`.
        auto pattern = parsePattern();
        const auto name = hiddenName("$tuple", pattern.span);
        Type variableType(VariableType::None);
        std::optional<Span> typeSpan;
        std::vector<std::shared_ptr<Token>> typeNames;

        if (match({Token::TokenType::COLON})) {
            const auto typeStart = peek()->span().start;
            const auto typeNamesMark = m_typeNames.size();
            variableType = parseTypeSignature();
            typeSpan = Span{typeStart, previous()->span().end, previous()->span().fileId};
            typeNames = typeNamesSince(typeNamesMark);
        }

        if (!check(Token::TokenType::EQUAL)) {
            auto diagnostic = expected("`=`", "after the names of the " + declarationKind + "s");
            diagnostic.help.push_back("the names take the elements of a tuple: `" + keyword + " " + pattern.shape() +
                                      " = ...;`");
            throw error(diagnostic);
        }

        std::ignore = advance();
        auto initializer = expression();
        endOfStatement("after the " + declarationKind + " declaration");
        auto declaration = std::make_shared<VarDeclarationStmt>(name, variableType, initializer, isConstant);
        declaration->setPattern(std::move(pattern));

        if (typeSpan) {
            declaration->setTypeSpan(*typeSpan);
            declaration->setTypeNames(std::move(typeNames));
        }

        return declaration;
    }

    auto name = expectName(isConstant ? "constant name" : "variable name");

    if (match({Token::TokenType::EQUAL})) {
        std::shared_ptr<Expr> initializer = expression();

        moreVariables(keyword);
        endOfStatement("after the " + declarationKind + " declaration");
        return std::make_shared<VarDeclarationStmt>(name, Type(VariableType::None), initializer, isConstant);
    }

    const bool typeWithoutColon = !check(Token::TokenType::COLON) && foreignVariableType(name, keyword);

    if (!typeWithoutColon && !check(Token::TokenType::COLON)) {
        auto diagnostic = expected("`:` or `=`", "after the " + declarationKind + " name");

        if (isConstant) {
            diagnostic.help.push_back("a constant is declared with its value: `const " + name->lexeme().toString() +
                                      " = 1;` or `const " + name->lexeme().toString() + " : int = 1;`");
        }
        else {
            diagnostic.help.push_back("declare the type with `var " + name->lexeme().toString() +
                                      " : int = 1;` or let it be inferred with `var " + name->lexeme().toString() +
                                      " = 1;`");
        }

        throw error(diagnostic);
    }

    if (!typeWithoutColon) {
        std::ignore = advance();
    }

    if (check(Token::TokenType::EQUAL)) {
        auto diagnostic = expected("type", "after `:`");
        diagnostic.help.push_back("to infer the type, remove the `:`: `" + keyword + " " + name->lexeme().toString() +
                                  " = ...`");
        throw error(diagnostic);
    }

    const auto typeStart = peek()->span().start;
    const auto typeNamesMark = m_typeNames.size();
    Type variableType = parseTypeSignature();
    const Span typeSpan{typeStart, previous()->span().end, previous()->span().fileId};
    auto typeNames = typeNamesSince(typeNamesMark);

    std::shared_ptr<Expr> initializer(nullptr);

    if (match({Token::TokenType::EQUAL})) {
        initializer = expression();
    }
    else if (isConstant && !valueOptional) {
        // T36: a constant has no default value.
        auto diagnostic = expected("`=`", "after the type of the constant");
        diagnostic.help.push_back("a constant must be initialized: `const " + name->lexeme().toString() + " : " +
                                  variableType.toString() + " = ...;`");
        throw error(diagnostic);
    }

    moreVariables(keyword);
    endOfStatement("after the " + declarationKind + " declaration");
    auto declaration = std::make_shared<VarDeclarationStmt>(name, variableType, initializer, isConstant);
    declaration->setTypeSpan(typeSpan);
    declaration->setTypeNames(std::move(typeNames));
    return declaration;
}

std::shared_ptr<Token> Parser::qualifiedName(const std::shared_ptr<Token>& first)
{
    if (!check(Token::TokenType::COLON_COLON)) {
        return first;
    }

    // `a::b::c` becomes one identifier token with the whole name and span (T25): the compiler resolves names by
    // their text.
    auto name = first->lexeme().toString();

    while (match({Token::TokenType::COLON_COLON})) {
        name += "::" + expectName("name after `::`")->lexeme().toString();
    }

    const auto end = previous()->span().end;
    return std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                   first->line(),
                                   first->column(),
                                   first->span().start,
                                   Variant(name),
                                   Span{first->span().start, end, first->span().fileId});
}

std::shared_ptr<Stmt> Parser::importStatement()
{
    const auto keyword = previous();

    if (!m_importsAllowed || m_blockDepth > 0 || m_functionDepth > 0) {
        auto diagnostic = Diagnostic::error("E0111", "`import` must come before the other declarations of the file");
        diagnostic.primary = Label::at(keyword->span(), "too late for an import");
        diagnostic.help.push_back("move it to the beginning of the file");
        report(ParserException(keyword, diagnostic));
    }

    // T84: `import { a } from "x"`.
    if (foreignImportPath()) {
        return emptyStatement();
    }

    // `import "file.iki";` (T26) or `import io;`: a library (T27).
    const auto path = check(Token::TokenType::IDENTIFIER)
                          ? advance()
                          : expect(Token::TokenType::STRING, "after `import` (the path of a file or a library name)");
    const auto alias = match({Token::TokenType::AS}) ? expectName("module name after `as`") : nullptr;
    endOfStatement("after the import");
    return std::make_shared<ImportStmt>(keyword, path, alias);
}

std::shared_ptr<Stmt> Parser::useDeclaration()
{
    const auto keyword = previous();
    const auto first = expectName("name after `use`");

    if (!check(Token::TokenType::COLON_COLON)) {
        auto diagnostic = expected(quoted(Token::TokenType::COLON_COLON), "after the name");
        diagnostic.notes.push_back("`use` gives a name to a member of a namespace, a module or a library: `use " +
                                   first->lexeme().toString() + "::member;`");
        throw error(diagnostic);
    }

    const auto path = qualifiedName(first);

    // Like a namespace: only where its name lives as long as the script.
    const bool allowed = m_blockDepth == m_namespaceDepth && m_functionDepth == 0;

    if (!allowed) {
        auto diagnostic =
            Diagnostic::error("E0113", "`use` is allowed only at the top level of a file or inside a namespace");
        diagnostic.primary =
            Label::at(Span{keyword->span().start, path->span().end, path->span().fileId}, "not allowed here");
        diagnostic.help.push_back("move it to the top level, or write the qualified name `" +
                                  path->lexeme().toString() + "`");
        report(ParserException(keyword, diagnostic));
    }

    const auto alias = match({Token::TokenType::AS}) ? expectName("name after `as`") : nullptr;
    endOfStatement("after `use`");
    return std::make_shared<UseStmt>(keyword, path, alias);
}

std::shared_ptr<Stmt> Parser::typeAliasDeclaration()
{
    const auto keyword = previous();
    auto name = expectName("type name");
    std::ignore = expect(Token::TokenType::EQUAL, "after the name of the type");
    const auto typeStart = peek()->span().start;
    const auto typeNamesMark = m_typeNames.size();
    const auto type = parseTypeSignature();
    const Span typeSpan{typeStart, previous()->span().end, previous()->span().fileId};
    auto typeNames = typeNamesSince(typeNamesMark);
    endOfStatement("after the type alias");
    auto stmt = std::make_shared<TypeAliasStmt>(keyword, name, type, typeSpan);
    stmt->setTypeNames(std::move(typeNames));
    return stmt;
}

std::shared_ptr<Stmt> Parser::enumDeclaration()
{
    const auto keyword = previous();
    foreignEnumClass();
    const auto name = expectName("enum name");
    // T35: a generic enum, `enum Option<T>`.
    std::vector<FunDeclarationStmt::TypeParameter> typeParameters;

    if (match({Token::TokenType::LESS})) {
        typeParameters = typeParameterList();
    }

    // Like a class: only at the top level of the script or in a namespace.
    const bool allowed = m_blockDepth == m_namespaceDepth && m_functionDepth == 0;

    if (!allowed) {
        auto diagnostic =
            Diagnostic::error("E0117", "an enum can be declared only at the top level or inside a namespace");
        diagnostic.primary =
            Label::at(Span{keyword->span().start, name->span().end, name->span().fileId}, "not allowed here");
        report(ParserException(keyword, diagnostic));
    }

    const auto openBrace = expect(Token::TokenType::LEFT_BRACE, "after the enum name");
    std::vector<EnumStmt::Member> members;

    // At least one value; a `,` after the last one is allowed.
    do {
        if (!members.empty() && check(Token::TokenType::RIGHT_BRACE)) {
            break;
        }

        EnumStmt::Member member;
        const auto first = peek();
        member.attributes = attributes();
        member.name = expectName("enum value name");
        document(*first, member.name);

        if (match({Token::TokenType::EQUAL})) {
            // An int literal, possibly negative.
            const auto start = peek()->span().start;
            const bool negative = match({Token::TokenType::MINUS});
            const auto number = peek();

            if (!check(Token::TokenType::NUMBER) || number->lexeme().variableType() != VariableType::Int) {
                auto diagnostic = expected("an int literal", "after `=` (the value of an enum is an int)");
                throw error(diagnostic);
            }

            std::ignore = advance();
            const auto value = std::get<ikiint64_t>(number->lexeme());
            member.value = negative ? -value : value;
            member.valueSpan = Span{start, number->span().end, number->span().fileId};
        }
        else if (match({Token::TokenType::LEFT_PAREN, Token::TokenType::LEFT_BRACE})) {
            // T64: a variant with data, `Circle(real)` or `Rect { width : real, height : real }`.
            member.open = previous();
            const bool named = member.open->type() == Token::TokenType::LEFT_BRACE;
            const auto closing = named ? Token::TokenType::RIGHT_BRACE : Token::TokenType::RIGHT_PAREN;
            member.data = named ? EnumStmt::Data::Named : EnumStmt::Data::Positional;

            if (check(closing)) {
                auto diagnostic = Diagnostic::error("E0126", "a variant with data needs at least one field");
                diagnostic.primary =
                    Label::at(Span{member.open->span().start, peek()->span().end, peek()->span().fileId}, "no fields");
                diagnostic.help.push_back("a variant without data is written without " +
                                          std::string(named ? "braces" : "parentheses") + ": `" +
                                          member.name->lexeme().toString() + "`");
                throw error(diagnostic);
            }

            do {
                if (check(closing) && !member.fields.empty()) {
                    break;
                }

                if (member.fields.size() >= 255) {
                    auto diagnostic = Diagnostic::error("E0102", "a variant cannot have more than 255 fields");
                    diagnostic.primary = Label::at(peek()->span());
                    throw error(diagnostic);
                }

                EnumStmt::Field field;

                if (named) {
                    field.name = expectName("field name");
                    std::ignore = expect(Token::TokenType::COLON, "after the name of the field");
                }

                const auto typeStart = peek()->span().start;
                const auto typeNamesMark = m_typeNames.size();
                field.type = parseTypeSignature();

                if (!named && check(Token::TokenType::COLON)) {
                    auto diagnostic = expected("`)`", "to close the fields of the variant", member.open);
                    diagnostic.help.push_back("fields with names are written in braces: `" +
                                              member.name->lexeme().toString() + " { " +
                                              previous()->lexeme().toString() + " : ... }`");
                    throw error(diagnostic);
                }

                field.typeSpan = Span{typeStart, previous()->span().end, previous()->span().fileId};
                field.typeNames = typeNamesSince(typeNamesMark);
                member.fields.push_back(std::move(field));
            } while (match({Token::TokenType::COMMA}));

            std::ignore = expectClosing(closing, "to close the fields of the variant", member.open);
        }

        members.push_back(std::move(member));
    } while (match({Token::TokenType::COMMA}));

    const auto closingBrace = expectClosing(Token::TokenType::RIGHT_BRACE, "to close the enum", openBrace);
    auto enumStmt = std::make_shared<EnumStmt>(keyword, name, std::move(members), closingBrace);
    enumStmt->setTypeParameters(std::move(typeParameters));
    return enumStmt;
}

std::shared_ptr<Stmt> Parser::exportedDeclaration()
{
    const auto keyword = previous();

    if (m_blockDepth > 0 || m_functionDepth > 0 || m_namespaceDepth > 0) {
        auto diagnostic = Diagnostic::error("E0112", "`export` is allowed only at the top level of a file");
        diagnostic.primary = Label::at(keyword->span(), "not at the top level");
        diagnostic.notes.push_back("exporting a namespace exports all its members");
        report(ParserException(keyword, diagnostic));
    }

    std::shared_ptr<Stmt> declaration;
    const auto start = peek()->span().start;

    if (match({Token::TokenType::FUN})) {
        declaration = spanned(funDeclarationStatement(), start);
    }
    else if (match({Token::TokenType::VAR})) {
        declaration = spanned(varDeclarationStatement(false), start);
    }
    else if (match({Token::TokenType::CONST})) {
        declaration = spanned(varDeclarationStatement(true), start);
    }
    else if (match({Token::TokenType::NAMESPACE})) {
        declaration = spanned(namespaceDeclaration(), start);
    }
    else if (match({Token::TokenType::CLASS})) {
        declaration = spanned(classDeclaration(), start);
    }
    else if (match({Token::TokenType::ABSTRACT})) {
        declaration = spanned(abstractDeclaration(), start);
    }
    else if (match({Token::TokenType::TYPENAME})) {
        declaration = spanned(typeAliasDeclaration(), start);
    }
    else if (match({Token::TokenType::ENUM})) {
        declaration = spanned(enumDeclaration(), start);
    }
    else if (m_source == Source::Components && checkWord("component", {Token::TokenType::IDENTIFIER})) {
        std::ignore = advance();
        declaration = spanned(componentDeclaration(), start);
    }
    else if (auto foreign = foreignExported()) {
        declaration = spanned(foreign, start);
    }
    else {
        throw error(expected("`fun`, `var`, `const`, `namespace`, `class`, `enum` or `typename`", "after `export`"));
    }

    declaration->setExported(true);
    return declaration;
}

std::shared_ptr<Stmt> Parser::namespaceDeclaration()
{
    NestingGuard nesting(*this);
    const auto keyword = previous();
    const auto name = expectName("namespace name");

    // Only at the top level of the script or in another namespace: its members live as long as the script.
    const bool allowed = m_blockDepth == m_namespaceDepth && m_functionDepth == 0;

    if (!allowed) {
        auto diagnostic =
            Diagnostic::error("E0109", "a namespace can be declared only at the top level or inside a namespace");
        diagnostic.primary =
            Label::at(Span{keyword->span().start, name->span().end, name->span().fileId}, "not allowed here");
        report(ParserException(keyword, diagnostic));
    }

    const auto openBrace = expect(Token::TokenType::LEFT_BRACE, "after the namespace name");
    auto members = std::make_shared<std::vector<std::shared_ptr<Stmt>>>();

    ++m_blockDepth;
    ++m_namespaceDepth;

    while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd() && m_errors.size() < MAX_ERRORS) {
        const auto next = peek();
        const bool isDeclaration =
            check(Token::TokenType::FUN) || check(Token::TokenType::VAR) || check(Token::TokenType::CONST) ||
            check(Token::TokenType::NAMESPACE) || check(Token::TokenType::EXPORT) || check(Token::TokenType::USE) ||
            check(Token::TokenType::CLASS) || check(Token::TokenType::TYPENAME) || check(Token::TokenType::ENUM);
        const bool attributes = check(Token::TokenType::HASH_LEFT_SQUARE);
        auto member = declaration();
        // T34b: after its attributes, what was parsed says whether it is a declaration.
        const auto declared = [&member] {
            switch (member->type()) {
                case Stmt::Type::FunDeclaration:
                case Stmt::Type::VarDeclaration:
                case Stmt::Type::Namespace:
                case Stmt::Type::Use:
                case Stmt::Type::Class:
                case Stmt::Type::TypeAlias:
                case Stmt::Type::Enum:
                    return true;
                default:
                    return false;
            }
        };

        if (attributes ? member && !declared() : !isDeclaration) {
            // Code that runs belongs to the script, not to a namespace (whose members can be used from anywhere).
            auto diagnostic = Diagnostic::error("E0110", "only declarations are allowed in a namespace");
            diagnostic.primary =
                Label::at(member ? member->span() : next->span(),
                          "not a declaration (`fun`, `var`, `const`, `class`, `enum`, `typename`, `namespace`, `use`)");
            diagnostic.help.push_back("move it out of the namespace");
            report(ParserException(next, diagnostic));
            continue;
        }

        if (member) {
            members->push_back(member);
        }
    }

    --m_namespaceDepth;
    --m_blockDepth;

    std::ignore = expect(Token::TokenType::RIGHT_BRACE, "to close the namespace", openBrace);
    return std::make_shared<NamespaceStmt>(name, members);
}

std::shared_ptr<Stmt> Parser::abstractDeclaration()
{
    const auto keyword = previous();

    if (!match({Token::TokenType::CLASS})) {
        auto diagnostic = Diagnostic::error("E0119", "`abstract` can only declare a class or a method of a class");
        diagnostic.primary = Label::at(keyword->span(), "not before `class`");
        diagnostic.help.push_back("declare an abstract class with `abstract class Name { ... }`");
        throw error(diagnostic);
    }

    return classDeclaration(keyword);
}

std::shared_ptr<Stmt> Parser::misplacedModifier()
{
    const auto modifier = previous();
    const auto text = quoted(modifier->type());
    auto diagnostic = Diagnostic::error("E0119", text + " can only be written before a member of a class");
    diagnostic.primary = Label::at(modifier->span(), "outside a class");

    if (modifier->type() == Token::TokenType::STATIC) {
        diagnostic.notes.push_back(
            "a static member belongs to a class; outside a class, a variable or a function of the "
            "module or of a namespace is one already");
    }
    else {
        diagnostic.notes.push_back(
            "the declarations of a module are private to it unless they are exported with `export`");
    }

    report(ParserException(modifier, diagnostic));

    if (isAtEnd()) {
        return nullptr;
    }

    return declaration();
}

void Parser::classMember(std::vector<ClassStmt::Field>& fields,
                         std::vector<std::shared_ptr<FunDeclarationStmt>>& methods,
                         ComponentStmt* component)
{
    const auto first = peek();
    const auto start = first->span().start;
    // T34b: the attributes come before the modifiers.
    auto memberAttributes = attributes();
    // T34: the modifiers, in any order, each at most once.
    FunDeclarationStmt::Modifiers modifiers;

    while (match({Token::TokenType::PUBLIC,
                  Token::TokenType::PRIVATE,
                  Token::TokenType::PROTECTED,
                  Token::TokenType::ABSTRACT,
                  Token::TokenType::OVERRIDE,
                  Token::TokenType::STATIC})) {
        const auto modifier = previous();
        const bool visibility = modifier->type() != Token::TokenType::ABSTRACT &&
                                modifier->type() != Token::TokenType::OVERRIDE &&
                                modifier->type() != Token::TokenType::STATIC;
        auto& slot = visibility                                       ? modifiers.visibility
                     : modifier->type() == Token::TokenType::ABSTRACT ? modifiers.abstractKeyword
                     : modifier->type() == Token::TokenType::STATIC   ? modifiers.staticKeyword
                                                                      : modifiers.overrideKeyword;
        if (slot) {
            auto diagnostic = Diagnostic::error(
                "E0119",
                visibility && slot->type() != modifier->type()
                    ? "a member has one visibility: " + quoted(slot->type()) + " and " + quoted(modifier->type())
                    : quoted(modifier->type()) + " is written twice");
            diagnostic.primary = Label::at(modifier->span(), "again");
            diagnostic.secondary.push_back(Label::at(slot->span(), "already here"));
            report(ParserException(modifier, diagnostic));
            continue;
        }

        slot = modifier;
    }

    const auto misplaced = [&](const std::shared_ptr<Token>& modifier, const std::string& what) {
        if (modifier) {
            auto diagnostic = Diagnostic::error("E0119", quoted(modifier->type()) + " " + what);
            diagnostic.primary = Label::at(modifier->span(), "not allowed here");
            report(ParserException(modifier, diagnostic));
        }
    };
    // U17: the functions and the fields of a component are outside of its tree.
    const auto outerObjects = std::exchange(m_objects, {});
    struct Objects
    {
        Parser& parser;
        const std::vector<const ObjectNode*>& outer;
        ~Objects()
        {
            parser.m_objects = outer;
        }
    } objects{*this, outerObjects};

    if (component && (checkWord("property", {Token::TokenType::IDENTIFIER}) ||
                      checkWord("signal", {Token::TokenType::IDENTIFIER}))) {
        const bool isProperty = peek()->lexeme().toString() == "property";
        const std::string what = isProperty ? "a property" : "a signal";
        misplaced(modifiers.abstractKeyword, "is not allowed on " + what);
        misplaced(modifiers.overrideKeyword, "is not allowed on " + what);
        misplaced(modifiers.staticKeyword, "is not allowed on " + what + ": each instance has its own");
        std::ignore = advance();

        if (isProperty) {
            // Its value is in the tree: it can use `self`, the component.
            m_objects = outerObjects;
            auto property = propertyDeclaration(start);
            property.visibility = modifiers.visibility;
            property.attributes = std::move(memberAttributes);
            document(*first, property.name);
            component->properties.push_back(std::move(property));
        }
        else {
            auto signal = signalDeclaration(start);
            signal.visibility = modifiers.visibility;
            signal.attributes = std::move(memberAttributes);
            document(*first, signal.name);
            component->signals.push_back(std::move(signal));
        }

        return;
    }

    // T84: a member without `var` or `fun`, or with the keywords of another language.
    ForeignType foreignType;
    const auto foreign = component ? ForeignMember::None : foreignMember(foreignType);

    if ((foreign != ForeignMember::None && foreign != ForeignMember::Function) ||
        match({Token::TokenType::VAR, Token::TokenType::CONST})) {
        const bool isConstant = foreign != ForeignMember::None ? foreign == ForeignMember::Constant
                                                               : previous()->type() == Token::TokenType::CONST;
        const auto constKeyword = isConstant ? previous() : nullptr;
        const bool isStatic = modifiers.staticKeyword != nullptr;
        misplaced(modifiers.abstractKeyword, "is not allowed on a field: only methods can be abstract");
        misplaced(modifiers.overrideKeyword, "is not allowed on a field: only methods can be overridden");
        // T61: a `const` field without a value is assigned by `init`; a static constant has its value.
        const auto field = std::static_pointer_cast<VarDeclarationStmt>(
            spanned(foreign == ForeignMember::Typed
                        ? typedDeclaration(foreignType)
                        : varDeclarationStatement(isConstant, isConstant && !isStatic && !component),
                    start));
        document(*first, *field);

        if (field->pattern()) {
            auto diagnostic = Diagnostic::error("E0115", "a field of a class declares one name");
            diagnostic.primary = Label::at(field->pattern()->span, "a pattern");
            diagnostic.help.push_back("declare one field per name");
            report(ParserException(first, diagnostic));
        }
        else if (!field->typeSpan() && !isStatic) {
            // T34a: the type of a field is part of the interface of the class.
            const auto type = literalType(field->expr().get());
            auto diagnostic = Diagnostic::error("E0116", "a field needs a type");
            diagnostic.primary = Label::at(field->name()->span(), "no type");
            diagnostic.help.push_back(std::string("declare it: `") + (isConstant ? "const " : "var ") +
                                      field->name()->lexeme().toString() + " : " + (type.empty() ? "int" : type) +
                                      " = ...;`");

            if (!type.empty()) {
                const auto& name = field->name()->span();
                diagnostic.fixes.push_back(Fix::insert(
                    "write the type", Span{name.end, name.end, name.fileId}, " : " + type, Fix::Safety::Safe));
            }

            report(ParserException(field->name(), diagnostic));
        }

        if (isStatic) {
            field->setAttributes(memberAttributes);
        }

        fields.push_back(ClassStmt::Field{field->name(),
                                          field->variableType(),
                                          field->typeSpan(),
                                          field->expr(),
                                          field->typeNames(),
                                          modifiers.visibility,
                                          std::move(memberAttributes),
                                          modifiers.staticKeyword,
                                          constKeyword,
                                          field});
    }
    else if (foreign == ForeignMember::Function || match({Token::TokenType::FUN})) {
        modifiers.funKeyword = previous();
        const bool isInit = check(Token::TokenType::IDENTIFIER) && peek()->lexeme().toString() == "init";

        if (component && (isInit || modifiers.abstractKeyword)) {
            auto diagnostic = Diagnostic::error(
                "E0127", isInit ? "a component has no `init`" : "a component has no abstract functions");
            diagnostic.primary = isInit ? Label::at(peek()->span(), "a constructor")
                                        : Label::at(modifiers.abstractKeyword->span(), "not allowed here");
            diagnostic.notes.push_back(
                isInit ? "a component is made from its declaration: its properties, then its objects"
                       : "a component is always whole: it can be made where its name is written");
            report(ParserException(peek(), diagnostic));
        }

        if (isInit) {
            misplaced(modifiers.abstractKeyword, "is not allowed on `init`: a constructor has a body");
            misplaced(modifiers.overrideKeyword,
                      "is not allowed on `init`: a constructor calls the one of the base class with "
                      "`super.init(...)`");
            modifiers.abstractKeyword = nullptr;
            modifiers.overrideKeyword = nullptr;
        }

        if (modifiers.staticKeyword) {
            // T61: a static function has no instance: nothing to override, nothing to implement.
            if (isInit) {
                misplaced(modifiers.staticKeyword, "is not allowed on `init`: a constructor makes an instance");
                modifiers.staticKeyword = nullptr;
            }

            misplaced(modifiers.abstractKeyword,
                      "is not allowed with `static`: a static function is not called on an instance");
            misplaced(modifiers.overrideKeyword,
                      "is not allowed with `static`: a static function is not called on an instance");
            modifiers.overrideKeyword = nullptr;

            // Parsed as an abstract method (without a body).
            if (modifiers.abstractKeyword) {
                modifiers.staticKeyword = nullptr;
            }
        }

        if (modifiers.abstractKeyword && modifiers.overrideKeyword) {
            misplaced(modifiers.overrideKeyword,
                      "is not allowed with `abstract`: an abstract method has no implementation");
            modifiers.overrideKeyword = nullptr;
        }

        methods.push_back(std::static_pointer_cast<FunDeclarationStmt>(
            spanned(funDeclarationStatement(modifiers.abstractKeyword != nullptr), start)));
        methods.back()->setModifiers(std::move(modifiers));
        methods.back()->setAttributes(std::move(memberAttributes));
        document(*first, *methods.back());
    }
    else if (component) {
        auto diagnostic = expected("a declaration", "after the modifiers");
        diagnostic.code = "E0127";
        diagnostic.help.push_back("a component declares `property`, `signal`, `var`, `const` and `fun`");
        throw error(diagnostic);
    }
    else {
        auto diagnostic = Diagnostic::error("E0115", "only fields and methods are allowed in a class");
        diagnostic.primary = Label::at(peek()->span(), "not a `var`, a `const` or a `fun`");
        diagnostic.help.push_back("declare a field with `var name : type;` and a method with `fun name() { ... }`");
        throw ParserException(peek(), diagnostic);
    }
}

std::shared_ptr<Stmt> Parser::classDeclaration(const std::shared_ptr<Token>& abstractKeyword)
{
    const auto keyword = previous();
    const auto name = expectName("class name");

    // Like a namespace: only at the top level of the script or in a namespace (its methods live as long as the
    // script).
    const bool allowed = m_blockDepth == m_namespaceDepth && m_functionDepth == 0;

    if (!allowed) {
        auto diagnostic =
            Diagnostic::error("E0114", "a class can be declared only at the top level or inside a namespace");
        diagnostic.primary = Label::at(
            Span{(abstractKeyword ? abstractKeyword : keyword)->span().start, name->span().end, name->span().fileId},
            "not allowed here");
        report(ParserException(keyword, diagnostic));
    }

    // T35: a generic class, `class Box<T>`.
    std::vector<FunDeclarationStmt::TypeParameter> typeParameters;

    if (match({Token::TokenType::LESS})) {
        typeParameters = typeParameterList();
    }

    // T34: `class Circle : Shape`.
    std::optional<ClassStmt::Base> base;
    // T84: the members of Python, after a `:`.
    bool foreignBody = indentedBlock() != nullptr;

    if (!foreignBody && (match({Token::TokenType::COLON}) || foreignBase())) {
        const auto typeNamesMark = m_typeNames.size();
        const auto typeStart = peek()->span().start;
        auto type = parseTypeSignature();
        base = ClassStmt::Base{
            type, Span{typeStart, previous()->span().end, previous()->span().fileId}, typeNamesSince(typeNamesMark)};
        otherBases();
        foreignBody = indentedBlock() != nullptr;
    }

    std::vector<ClassStmt::Field> fields;
    std::vector<std::shared_ptr<FunDeclarationStmt>> methods;

    if (foreignBody) {
        auto classStmt = std::make_shared<ClassStmt>(name, std::move(fields), std::move(methods), previous());
        classStmt->setBase(std::move(base));
        classStmt->setAbstractKeyword(abstractKeyword);
        classStmt->setTypeParameters(std::move(typeParameters));
        return classStmt;
    }

    const auto openBrace = expect(Token::TokenType::LEFT_BRACE, "after the class name");

    ++m_blockDepth;
    ++m_classDepth;

    while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd() && m_errors.size() < MAX_ERRORS) {
        StatementGuard guard(*this);
        const auto first = peek();
        const auto startToken = m_current;

        try {
            classMember(fields, methods, nullptr);
        } catch (const ParserException& e) {
            if (!m_statementFailed) {
                report(e);
            }

            synchronize();
        }

        if (m_current == startToken && !isAtEnd()) {
            std::ignore = advance(); // always make progress
        }
    }

    --m_classDepth;
    --m_blockDepth;

    const auto closingBrace = expect(Token::TokenType::RIGHT_BRACE, "to close the class", openBrace);
    auto classStmt = std::make_shared<ClassStmt>(name, std::move(fields), std::move(methods), closingBrace);
    classStmt->setBase(std::move(base));
    classStmt->setAbstractKeyword(abstractKeyword);
    classStmt->setTypeParameters(std::move(typeParameters));
    return classStmt;
}
