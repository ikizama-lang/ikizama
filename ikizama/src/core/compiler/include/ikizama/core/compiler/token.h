#pragma once

#include <ikizama/core/common/variant.h>
#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/source.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

class Token
{
public:
    enum class TokenType {
        // Single-character tokens
        LEFT_PAREN,
        RIGHT_PAREN,
        LEFT_BRACE,
        RIGHT_BRACE,
        LEFT_SQUARE,
        RIGHT_SQUARE,
        COMMA,
        DOT,
        COLON,
        // `::` (T25): qualified names, `geo::area`.
        COLON_COLON,
        SEMICOLON,

        // One or two character tokens
        MINUS,
        MINUS_EQUAL,
        ARROW,
        PLUS,
        PLUS_EQUAL,
        STAR,
        STAR_EQUAL,
        SLASH,
        SLASH_EQUAL,
        BANG,
        BANG_EQUAL,
        EQUAL,
        EQUAL_EQUAL,
        // T34c: `===` and `!==`, the identity of two objects (`==` of a class `equatable` calls its `equals`).
        EQUAL_EQUAL_EQUAL,
        BANG_EQUAL_EQUAL,
        LESS,
        LESS_EQUAL,
        GREATER,
        GREATER_EQUAL,
        // T41: remainder, bitwise operators and shifts, and their compound assignments.
        PERCENT,
        PERCENT_EQUAL,
        AMPERSAND,
        AMPERSAND_EQUAL,
        PIPE,
        PIPE_EQUAL,
        CARET,
        CARET_EQUAL,
        TILDE,
        // T32: `T?` (an optional type).
        QUESTION,
        LESS_LESS,
        LESS_LESS_EQUAL,
        // T34b: `#[`, the start of an attribute (`#[deprecated("use g")]`).
        HASH_LEFT_SQUARE,
        GREATER_GREATER,
        GREATER_GREATER_EQUAL,
        // T56: `=>`, the body of a short anonymous function (`(x) => x * 2`).
        EQUAL_GREATER,
        // T57: `??`, the value or an alternative (`name ?? "anonymous"`).
        QUESTION_QUESTION,

        // Literals
        STRING,
        // T65: `b"GIF\x00"`, a bytes literal; the lexeme is a RawString of the bytes.
        BYTES,
        IDENTIFIER,
        NUMBER,
        // `@name`: the label of a loop (T37); the lexeme includes the `@`.
        LABEL,
        // T44a: an interpolated string `$"x = {x:.2}!"` is INTERPOLATION_START (`$"x = {`, lexeme "x = "), the
        // tokens of the expression, FORMAT_SPEC (`:.2`, lexeme ".2", optional), and INTERPOLATION_END (`}!"`, lexeme
        // "!"), with INTERPOLATION_MIDDLE (`} and {`) between two placeholders. Without placeholders it is a STRING.
        INTERPOLATION_START,
        INTERPOLATION_MIDDLE,
        INTERPOLATION_END,
        FORMAT_SPEC,

        // Keywords
        AND,
        AS,
        BREAK,
        // T42: `try { } catch (e) { } finally { }`.
        CATCH,
        CLASS,
        CONST,
        CONTINUE,
        ELIF,
        ELSE,
        // T31: `enum Color { Red, Green }`.
        ENUM,
        EXPORT,
        FALSE,
        FINALLY,
        FUN,
        FOR,
        IF,
        IMPORT,
        // `for (x in list)` (T35a).
        IN,
        // T32: `x is int`.
        IS,
        // T32a: `match (x) { pattern => value, }`.
        MATCH,
        NAMESPACE,
        NONE,
        OR,
        // T42: `panic(value);`.
        PANIC,
        RETURN,
        SUPER,
        THIS,
        TRUE,
        TRY,
        // T30: `typename Name = type;` and `typeof(expr)`.
        TYPENAME,
        TYPEOF,
        // `use a::b;` (T27): a local name for a member of a namespace or module.
        USE,
        VAR,
        WHILE,
        // T43: `yield value;`, `yield* values;` in a generator function.
        YIELD,
        // T34: `abstract class`, `override fun`, the visibility of the members.
        ABSTRACT,
        OVERRIDE,
        PRIVATE,
        PROTECTED,
        PUBLIC,
        // T61: `static var`, `static const`, `static fun` in a class.
        STATIC,
        BOOL_TYPE,
        INT_TYPE,
        REAL_TYPE,
        STRING_TYPE,
        // T55: a word reserved for a future version of the language (`yield`, `static`, ...): never a name; the
        // lexeme is the word.
        RESERVED,

        END_OF_FILE
    };

    static inline std::optional<::ikizama::core::common::OpBinaryOperatorType> opBinaryFromTokenType(TokenType v)
    {
        switch (v) {
            case Token::TokenType::BANG_EQUAL:
                return ::ikizama::core::common::OpBinaryOperatorType::BangEqual;
            case Token::TokenType::EQUAL_EQUAL:
                return ::ikizama::core::common::OpBinaryOperatorType::EqualEqual;
            case Token::TokenType::EQUAL_EQUAL_EQUAL:
                return ::ikizama::core::common::OpBinaryOperatorType::Identical;
            case Token::TokenType::BANG_EQUAL_EQUAL:
                return ::ikizama::core::common::OpBinaryOperatorType::NotIdentical;
            case Token::TokenType::GREATER:
                return ::ikizama::core::common::OpBinaryOperatorType::Greater;
            case Token::TokenType::GREATER_EQUAL:
                return ::ikizama::core::common::OpBinaryOperatorType::GreaterEqual;
            case Token::TokenType::LESS:
                return ::ikizama::core::common::OpBinaryOperatorType::Less;
            case Token::TokenType::LESS_EQUAL:
                return ::ikizama::core::common::OpBinaryOperatorType::LessEqual;
            case Token::TokenType::MINUS:
                return ::ikizama::core::common::OpBinaryOperatorType::Minus;
            case Token::TokenType::SLASH:
                return ::ikizama::core::common::OpBinaryOperatorType::Slash;
            case Token::TokenType::STAR:
                return ::ikizama::core::common::OpBinaryOperatorType::Star;
            case Token::TokenType::PLUS:
                return ::ikizama::core::common::OpBinaryOperatorType::Plus;
            case Token::TokenType::PERCENT:
                return ::ikizama::core::common::OpBinaryOperatorType::Percent;
            case Token::TokenType::AMPERSAND:
                return ::ikizama::core::common::OpBinaryOperatorType::Ampersand;
            case Token::TokenType::PIPE:
                return ::ikizama::core::common::OpBinaryOperatorType::Pipe;
            case Token::TokenType::CARET:
                return ::ikizama::core::common::OpBinaryOperatorType::Caret;
            case Token::TokenType::LESS_LESS:
                return ::ikizama::core::common::OpBinaryOperatorType::ShiftLeft;
            case Token::TokenType::GREATER_GREATER:
                return ::ikizama::core::common::OpBinaryOperatorType::ShiftRight;
            default:
                return std::nullopt;
        }
    }

    static inline std::optional<::ikizama::core::common::OpUnaryOperatorType> opUnaryFromTokenType(TokenType v)
    {
        switch (v) {
            case Token::TokenType::BANG:
                return ::ikizama::core::common::OpUnaryOperatorType::Bang;
            case Token::TokenType::MINUS:
                return ::ikizama::core::common::OpUnaryOperatorType::Minus;
            case Token::TokenType::TILDE:
                return ::ikizama::core::common::OpUnaryOperatorType::Tilde;
            default:
                return std::nullopt;
        }
    }

    // line and column are 0-based (the column counts characters); position and span are offsets in UTF-16 code
    // units of the source. Without a span, the token is the empty span at its position.
    explicit Token(TokenType type,
                   ikisize_t line,
                   ikisize_t column,
                   ikisize_t position,
                   const ::ikizama::core::common::Variant& lexeme = ::ikizama::core::common::Variant(),
                   std::optional<::ikizama::core::common::Span> span = std::nullopt);
    Token(const Token& other) = default;
    // Compares type, lexeme and start position; the end of the span is not compared (tests build tokens by hand
    // without it; spans have their own tests).
    bool operator==(const Token& other) const
    {
        return m_type == other.m_type && m_lexeme == other.m_lexeme && m_line == other.m_line &&
               m_column == other.m_column && m_position == other.m_position;
    }

    TokenType type() const;
    const ::ikizama::core::common::Variant& lexeme() const;
    ikisize_t line() const;
    ikisize_t column() const;
    ikisize_t position() const;
    const ::ikizama::core::common::Span& span() const;

    // A `//` comment (T50), kept by the scanner as trivia of the token that follows it (the end of file token for
    // the last ones): the documentation of the declarations, and the formatter (T52).
    struct Comment
    {
        // From the first `/` to the end of the line (the line terminator excluded); a block comment (T57): from `/*`
        // to its `*/`.
        ::ikizama::core::common::Span span;
        // The text after `//` (a block comment: between `/*` and `*/`).
        ::ikizama::core::common::UnicodeString text;
        // 0-based line (a block comment: of its `/*`).
        ikisize_t line = 0;
        // T57: `/* ... */`, which is never documentation.
        bool block = false;
        // Nothing but spaces before it on its line (otherwise it follows code: `x = 1; // note`).
        bool ownLine = true;
    };

    // T89: a number as the source writes it, when that is not the text of its value (`0xff`, `1_000`); else empty.
    [[nodiscard]] const std::string& written() const
    {
        return m_written;
    }

    void setWritten(std::string written)
    {
        m_written = std::move(written);
    }

    // The comments between the previous token and this one, in source order.
    [[nodiscard]] const std::vector<Comment>& comments() const
    {
        return m_comments;
    }

    void setComments(std::vector<Comment> comments)
    {
        m_comments = std::move(comments);
    }

    // A missing name (T50): the parser recovered from a syntax error by making up an empty identifier, e.g. the
    // member of `p.` while the code is being typed.
    [[nodiscard]] bool isMissing() const
    {
        return m_missing;
    }
    // An empty identifier at a position (an empty span).
    [[nodiscard]] static std::shared_ptr<Token> missing(ikisize_t line,
                                                        ikisize_t column,
                                                        ikisize_t position,
                                                        int32_t fileId);

private:
    TokenType m_type;
    ::ikizama::core::common::Variant m_lexeme;
    ikisize_t m_line;
    ikisize_t m_column;
    ikisize_t m_position;
    ::ikizama::core::common::Span m_span;
    std::vector<Comment> m_comments;
    std::string m_written;
    bool m_missing = false;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
