// Parser: the types.
#include <ikizama/core/compiler/parser.h>

#include "parserguards.h"
#include "tokentext.h"

#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

void Parser::closeTypeArguments(const std::string& context, const std::shared_ptr<Token>& opening)
{
    // `>>`, `>=`, `>>=`: the first `>` closes the arguments, the rest stays as the next token.
    Token::TokenType rest = Token::TokenType::END_OF_FILE;

    switch (peek()->type()) {
        case Token::TokenType::GREATER_GREATER:
            rest = Token::TokenType::GREATER;
            break;
        case Token::TokenType::GREATER_EQUAL:
            rest = Token::TokenType::EQUAL;
            break;
        case Token::TokenType::GREATER_GREATER_EQUAL:
            rest = Token::TokenType::GREATER_EQUAL;
            break;
        default:
            std::ignore = expect(Token::TokenType::GREATER, context, opening);
            return;
    }

    const auto token = peek();
    const auto& span = token->span();
    (*m_tokens)[static_cast<std::size_t>(m_current)] =
        std::make_shared<Token>(rest,
                                token->line(),
                                token->column() + 1,
                                token->position() + 1,
                                Variant(),
                                Span{span.start + 1, span.end, span.fileId});
}

std::vector<FunDeclarationStmt::TypeParameter> Parser::typeParameterList()
{
    const auto open = previous();
    std::vector<FunDeclarationStmt::TypeParameter> parameters;

    do {
        FunDeclarationStmt::TypeParameter parameter;
        parameter.name = expectName("type parameter name");

        if (match({Token::TokenType::COLON})) {
            // T34d: several, joined by `+`.
            do {
                parameter.constraints.push_back(
                    expectName("constraint (`equatable`, `ordered`, `key`, `printable`, `numeric` or an operator)"));
            } while (match({Token::TokenType::PLUS}));
        }

        parameters.push_back(std::move(parameter));
    } while (match({Token::TokenType::COMMA}));

    std::ignore = expectClosing(Token::TokenType::GREATER, "to close the type parameters", open);
    return parameters;
}

bool Parser::typeArgumentsFollow() const
{
    const auto at = [this](std::size_t index) {
        return index < m_tokens->size() ? (*m_tokens)[index]->type() : Token::TokenType::END_OF_FILE;
    };
    int depth = 0;
    // The parentheses of the function types: a `)` that closes one opened before the `<` ends the types
    // (`f(a < b) > (c)` is a comparison).
    int parentheses = 0;

    for (auto index = static_cast<std::size_t>(m_current); index < m_tokens->size(); ++index) {
        switch (at(index)) {
            case Token::TokenType::LESS:
                ++depth;
                continue;
            case Token::TokenType::LEFT_PAREN:
                ++parentheses;
                continue;
            case Token::TokenType::RIGHT_PAREN:
                if (--parentheses < 0) {
                    return false;
                }

                continue;
            case Token::TokenType::GREATER:
                --depth;
                break;
            case Token::TokenType::GREATER_GREATER:
                depth -= 2;
                break;
            case Token::TokenType::IDENTIFIER:
            case Token::TokenType::COLON_COLON:
            case Token::TokenType::BOOL_TYPE:
            case Token::TokenType::INT_TYPE:
            case Token::TokenType::REAL_TYPE:
            case Token::TokenType::STRING_TYPE:
            case Token::TokenType::NONE:
            case Token::TokenType::COMMA:
            case Token::TokenType::PIPE:
            case Token::TokenType::QUESTION:
            case Token::TokenType::ARROW:
                continue;
            default:
                return false;
        }

        if (depth < 0 || parentheses != 0) {
            return false;
        }

        if (depth == 0) {
            switch (at(index + 1)) {
                case Token::TokenType::LEFT_PAREN:
                case Token::TokenType::RIGHT_PAREN:
                case Token::TokenType::COMMA:
                case Token::TokenType::SEMICOLON:
                case Token::TokenType::RIGHT_SQUARE:
                case Token::TokenType::RIGHT_BRACE:
                    return true;
                default:
                    return false;
            }
        }
    }

    return false;
}

Type Parser::parseTypeSignature()
{
    // T32: `A | B | ...`, each one possibly optional (`T?` is `T | none`).
    NestingGuard nesting(*this);
    std::vector<Type> members;

    do {
        const auto first = peek();
        auto member = parseTypeAtom();
        foreignListSuffix(member, first);

        // T84: `x is int ? 1 : 2` is not the type `int?`.
        while (!(m_inTypeTest && ternaryFollows()) && match({Token::TokenType::QUESTION})) {
            member = Type::unionOf({member, Type(VariableType::None)});
            foreignListSuffix(member, first);
        }

        members.push_back(member);
    } while (match({Token::TokenType::PIPE}));

    return members.size() == 1 ? members.front() : Type::unionOf(std::move(members));
}

Type Parser::parseTypeAtom()
{
    NestingGuard nesting(*this);
    referenceType();

    if (match({Token::TokenType::BOOL_TYPE})) {
        return Type(VariableType::Bool);
    }

    if (match({Token::TokenType::INT_TYPE})) {
        return Type(VariableType::Int);
    }

    if (match({Token::TokenType::REAL_TYPE})) {
        return Type(VariableType::Real);
    }

    if (match({Token::TokenType::STRING_TYPE})) {
        return Type(VariableType::String);
    }

    if (match({Token::TokenType::NONE})) {
        return Type(VariableType::None);
    }

    if (Type type; foreignListType(type)) {
        return type;
    }

    foreignFunctionType();

    if (match({Token::TokenType::LEFT_PAREN})) {
        const auto openParen = previous();
        std::vector<Type> parameterTypes;

        if (!check(Token::TokenType::RIGHT_PAREN)) {
            do {
                namedTypeParameter();
                parameterTypes.push_back(parseTypeSignature());
            } while (match({Token::TokenType::COMMA}));
        }

        std::ignore = expect(Token::TokenType::RIGHT_PAREN, "to close the parameter types", openParen);

        // T32: a parenthesized type, `((int) -> none) | string` (not when a type follows: `(int) int` misses `->`).
        const bool typeFollows = check(Token::TokenType::IDENTIFIER) || check(Token::TokenType::BOOL_TYPE) ||
                                 check(Token::TokenType::INT_TYPE) || check(Token::TokenType::REAL_TYPE) ||
                                 check(Token::TokenType::STRING_TYPE) || check(Token::TokenType::NONE) ||
                                 check(Token::TokenType::LEFT_PAREN) || check(Token::TokenType::MINUS);
        const bool foreignArrow = foreignFunctionArrow();

        if (!foreignArrow && !check(Token::TokenType::ARROW) && parameterTypes.size() == 1 && !typeFollows) {
            return parameterTypes.front();
        }

        // T62: `(int, string)`, a tuple.
        if (!foreignArrow && !check(Token::TokenType::ARROW) && parameterTypes.size() >= 2 && !typeFollows) {
            return Type::tuple(std::move(parameterTypes));
        }

        if (!foreignArrow) {
            if (!check(Token::TokenType::ARROW)) {
                auto diagnostic =
                    expected(quoted(Token::TokenType::ARROW), "after the parameter types of a function type");
                diagnostic.help.push_back("function types are written `(int, real) -> bool`");
                throw error(diagnostic);
            }

            std::ignore = advance();
        }

        Type returnType = parseTypeSignature();

        return Type::function(parameterTypes, returnType);
    }

    if (match({Token::TokenType::IDENTIFIER})) {
        const auto token = qualifiedName(previous());
        const auto name = token->lexeme().toString();
        // T35a: `list<T>`, `map<K, V>`; T35: `set<T>`, `deque<T>`, `heap<T>`.
        const auto sequence = name == "list"    ? std::optional(VariableType::List)
                              : name == "set"   ? std::optional(VariableType::Set)
                              : name == "deque" ? std::optional(VariableType::Deque)
                              : name == "heap"  ? std::optional(VariableType::Heap)
                              // T43.
                              : name == "generator" ? std::optional(VariableType::Generator)
                                                    : std::nullopt;

        if (Type type; foreignTypeArguments(token, type)) {
            return type;
        }

        if ((sequence || name == "map") && match({Token::TokenType::LESS})) {
            const auto open = previous();
            auto first = parseTypeSignature();

            if (sequence) {
                closeTypeArguments("to close the element type", open);
                return Type::sequence(*sequence, first);
            }

            std::ignore = expect(Token::TokenType::COMMA, "after the key type of the map");
            auto second = parseTypeSignature();
            closeTypeArguments("to close the types of the map", open);
            return Type::map(first, second);
        }

        // T42: the built-in type of the errors.
        if (name == "error") {
            return Type(VariableType::Error);
        }

        // T65.
        if (name == "bytes") {
            return Type(VariableType::Bytes);
        }

        // A class (T34a), resolved by the compiler.
        m_typeNames.push_back(token);

        // T35: `Box<int>`, a generic class with its type arguments.
        if (match({Token::TokenType::LESS})) {
            const auto open = previous();
            std::vector<Type> arguments;

            do {
                arguments.push_back(parseTypeSignature());
            } while (match({Token::TokenType::COMMA}));

            closeTypeArguments("to close the type arguments", open);

            // T35b: `Option<int>::Some`, a variant of a generic enum with the type arguments of the enum.
            if (match({Token::TokenType::COLON_COLON})) {
                const auto variant = expectName("variant name after `::`");
                const auto variantName = variant->lexeme().toString();
                m_variantName = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                        variant->line(),
                                                        variant->column(),
                                                        variant->span().start,
                                                        Variant(name + "::" + variantName),
                                                        variant->span());
                m_typeNames.push_back(m_variantName);
                return Type::named(name, std::move(arguments), variantName);
            }

            return Type::named(name, std::move(arguments));
        }

        return Type::named(name);
    }

    auto diagnostic = expected("type");
    diagnostic.help.push_back(
        "the types are `none`, `bool`, `int`, `real`, `string`, function types such as "
        "`(int) -> bool`, `list<T>`, `map<K, V>`, `set<T>`, `deque<T>`, `heap<T>`, `error`, classes (`Box<int>` for "
        "a generic one), enums, aliases and unions such as `int | string` or `string?`");
    throw error(diagnostic);
}
