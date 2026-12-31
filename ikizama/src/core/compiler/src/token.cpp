#include <ikizama/core/compiler/token.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

Token::Token(TokenType type,
             ikisize_t line,
             ikisize_t column,
             ikisize_t position,
             const Variant& lexeme,
             std::optional<Span> span)
    : m_type(type)
    , m_lexeme(lexeme)
    , m_line(line)
    , m_column(column)
    , m_position(position)
    , m_span(span.value_or(Span{position, position}))
{
}

std::shared_ptr<Token> Token::missing(ikisize_t line, ikisize_t column, ikisize_t position, int32_t fileId)
{
    auto token = std::make_shared<Token>(
        TokenType::IDENTIFIER, line, column, position, Variant(RawString()), Span{position, position, fileId});
    token->m_missing = true;
    return token;
}

const Span& Token::span() const
{
    return m_span;
}

Token::TokenType Token::type() const
{
    return m_type;
}

const Variant& Token::lexeme() const
{
    return m_lexeme;
}

ikisize_t Token::line() const
{
    return m_line;
}

ikisize_t Token::column() const
{
    return m_column;
}

ikisize_t Token::position() const
{
    return m_position;
}
