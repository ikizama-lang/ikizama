#include <ikizama/core/compiler/scanner.h>
#include "scannersupport.h"

#include <cstdint>
#include <map>
#include <algorithm>
#include <array>

#include <magic_enum/magic_enum.hpp>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

Scanner::Scanner(const UnicodeString& source, int32_t fileId)
    : m_source(source)
    , m_tokens(std::make_shared<std::vector<std::shared_ptr<Token>>>())
    , m_line(0)
    , m_startPosition(0)
    , m_position(0)
    , m_startColumn(0)
    , m_column(0)
{
    m_fileId = fileId;
}

Scanner::RetValue Scanner::scanTokens()
{
    reset();

    while (!isAtEnd()) {
        m_startPosition = m_position;
        m_startLine = m_line;
        m_startColumn = m_column;

        if (auto ret = scanToken(); ret.first != StatusType::OK) {
            if (!m_recovery) {
                return ret;
            }

            // The errors that are not recovered where they are found: an invalid character, which is skipped.
            m_errors.push_back(*ret.second);
            toNextChar();
        }
    }

    if (!m_interpolations.empty()) {
        if (auto result = closeInterpolations(); result.first != StatusType::OK) {
            return result;
        }
    }

    m_startPosition = m_position;
    m_startLine = m_line;
    m_startColumn = m_column;
    addToken(Token::TokenType::END_OF_FILE);

    if (!m_errors.empty()) {
        std::stable_sort(m_errors.begin(), m_errors.end(), [](const ErrorInfo& a, const ErrorInfo& b) {
            return a.position() < b.position();
        });
        return std::make_pair(m_errors.front().code(), m_errors.front());
    }

    return ok();
}

Scanner::RetValue Scanner::recovered(RetValue error)
{
    if (!m_recovery) {
        return error;
    }

    m_errors.push_back(*error.second);
    return ok();
}

const std::shared_ptr<std::vector<std::shared_ptr<Token>>>& Scanner::tokens() const
{
    return m_tokens;
}

Scanner::RetValue Scanner::error(StatusType code, const UnicodeString& message) const
{
    ErrorInfo info(code, m_line, m_column, m_position, m_source, message);
    info.m_fileId = m_fileId;
    return std::make_pair(code, info);
}

Scanner::RetValue Scanner::error(
    StatusType code, const UnicodeString& message, int32_t start, int32_t startColumn, int32_t end) const
{
    ErrorInfo info(code, m_line, startColumn, start, m_source, message);
    info.m_end = end;
    info.m_fileId = m_fileId;
    return std::make_pair(code, info);
}

Scanner::RetValue Scanner::ok() const
{
    return std::make_pair(StatusType::OK, std::nullopt);
}

bool Scanner::isAtEnd() const
{
    return m_position >= m_source.length();
}

// Offset (UTF-16 code units) of the character `distance` characters after the current one: positions move by code
// point, so a character outside the BMP (e.g. an emoji, two code units) is one character.
int32_t Scanner::offsetOf(int distance) const
{
    return m_source.moveIndex32(m_position, distance);
}

bool Scanner::hasNext(int distance) const
{
    if (distance <= 0) {
        return false;
    }

    return offsetOf(distance) < m_source.length();
}

Scanner::RetValue Scanner::scanToken()
{
    const auto c = m_source.char32At(m_position);

    switch (c) {
        case ' ':
        case '\t':
        case '\r':
            break;
        case '\n':
            if (!m_interpolations.empty()) {
                if (auto result = closeInterpolations(); result.first != StatusType::OK) {
                    return result;
                }
            }

            toNextLine();
            return ok();
        case '(':
        case '[':
        case '{':
            if (!m_interpolations.empty()) {
                ++m_interpolations.back().depth;
            }

            addToken(c == '('   ? Token::TokenType::LEFT_PAREN
                     : c == '[' ? Token::TokenType::LEFT_SQUARE
                                : Token::TokenType::LEFT_BRACE);
            break;
        case ')':
        case ']':
        case '}':
            if (!m_interpolations.empty()) {
                // T44a: the `}` of a placeholder continues the text of its interpolated string.
                if (m_interpolations.back().depth == 0 && c == '}') {
                    return scanText(m_interpolations.back().form, false);
                }

                m_interpolations.back().depth = std::max(0, m_interpolations.back().depth - 1);
            }

            addToken(c == ')'   ? Token::TokenType::RIGHT_PAREN
                     : c == ']' ? Token::TokenType::RIGHT_SQUARE
                                : Token::TokenType::RIGHT_BRACE);
            break;
        case ',':
            addToken(Token::TokenType::COMMA);
            break;
        case '.':
            addToken(Token::TokenType::DOT);
            break;
        case ':':
            // T44a: the format specification of a placeholder.
            if (!m_interpolations.empty() && m_interpolations.back().depth == 0 && !look(':')) {
                return scanFormatSpec();
            }

            addToken(match(':') ? Token::TokenType::COLON_COLON : Token::TokenType::COLON);
            break;
        case ';':
            addToken(Token::TokenType::SEMICOLON);
            break;
        case '-':
            if (match('>')) {
                addToken(Token::TokenType::ARROW);
            }
            else {
                addToken(match('=') ? Token::TokenType::MINUS_EQUAL : Token::TokenType::MINUS);
            }

            break;
        case '+':
            addToken(match('=') ? Token::TokenType::PLUS_EQUAL : Token::TokenType::PLUS);
            break;
        case '*':
            addToken(match('=') ? Token::TokenType::STAR_EQUAL : Token::TokenType::STAR);
            break;
        case '/':
            if (match('=')) {
                addToken(Token::TokenType::SLASH_EQUAL);
            }
            else if (match('/')) {
                return scanComment();
            }
            else if (match('*')) {
                return scanBlockComment();
            }
            else {
                addToken(Token::TokenType::SLASH);
            }

            break;
        case '!':
            if (match('=')) {
                // T34c: `!==`.
                addToken(match('=') ? Token::TokenType::BANG_EQUAL_EQUAL : Token::TokenType::BANG_EQUAL);
            }
            else {
                addToken(Token::TokenType::BANG);
            }

            break;
        case '=':
            if (match('>')) {
                addToken(Token::TokenType::EQUAL_GREATER);
            }
            else {
                if (match('=')) {
                    // T34c: `===`.
                    addToken(match('=') ? Token::TokenType::EQUAL_EQUAL_EQUAL : Token::TokenType::EQUAL_EQUAL);
                }
                else {
                    addToken(Token::TokenType::EQUAL);
                }
            }

            break;
        case '<':
            if (match('<')) {
                addToken(match('=') ? Token::TokenType::LESS_LESS_EQUAL : Token::TokenType::LESS_LESS);
            }
            else {
                addToken(match('=') ? Token::TokenType::LESS_EQUAL : Token::TokenType::LESS);
            }

            break;
        case '>':
            // `>>` is split by the parser where it closes two type arguments (`list<list<int>>`).
            if (match('>')) {
                addToken(match('=') ? Token::TokenType::GREATER_GREATER_EQUAL : Token::TokenType::GREATER_GREATER);
            }
            else {
                addToken(match('=') ? Token::TokenType::GREATER_EQUAL : Token::TokenType::GREATER);
            }

            break;
        case '|':
            if (match('|')) {
                addToken(Token::TokenType::OR);
            }
            else {
                addToken(match('=') ? Token::TokenType::PIPE_EQUAL : Token::TokenType::PIPE);
            }

            break;
        case '&':
            if (match('&')) {
                addToken(Token::TokenType::AND);
            }
            else {
                addToken(match('=') ? Token::TokenType::AMPERSAND_EQUAL : Token::TokenType::AMPERSAND);
            }

            break;
        case '%':
            addToken(match('=') ? Token::TokenType::PERCENT_EQUAL : Token::TokenType::PERCENT);
            break;
        case '^':
            addToken(match('=') ? Token::TokenType::CARET_EQUAL : Token::TokenType::CARET);
            break;
        case '~':
            addToken(Token::TokenType::TILDE);
            break;
        case '?':
            addToken(match('?') ? Token::TokenType::QUESTION_QUESTION : Token::TokenType::QUESTION);
            break;
        case '\"':
        case '\'':
            return scanString(stringForm(c, false, false));
        case '$':
            // T44a: an interpolated string, `$"..."` or `$'...'`; T57: raw, `$r"..."`.
            if (look('"') || look('\'')) {
                toNextChar();
                return scanString(stringForm(m_source.char32At(m_position), true, false));
            }

            if (look('r') && (look('"', 2) || look('\'', 2))) {
                toNextChar();
                toNextChar();
                return scanString(stringForm(m_source.char32At(m_position), true, true));
            }

            return error(StatusType::ERROR_INVALID_CHARACTER,
                         UnicodeString(u"invalid character ").append(quoted(UnicodeString(c))));
        case '#':
            // T34b: `#[`, the start of an attribute; `#` alone is not a token.
            if (match('[')) {
                addToken(Token::TokenType::HASH_LEFT_SQUARE);
                break;
            }

            if (m_readsForeign) {
                return scanForeignComment();
            }

            return error(StatusType::ERROR_INVALID_CHARACTER,
                         UnicodeString(u"invalid character ").append(quoted(UnicodeString(c))));
        case '@':
            // A label (T37): `@` immediately followed by a name.
            if (hasNext() && isAlpha(m_source.char32At(offsetOf(1)))) {
                return scanLabel();
            }

            return error(StatusType::ERROR_INVALID_CHARACTER,
                         UnicodeString(u"invalid character ").append(quoted(UnicodeString(c))));
        default:
            if (isDigit(c)) {
                return scanNumber(c);
            }

            if (c == 'r' && (look('"') || look('\''))) {
                // T57: a raw string, `r"C:\dir"`.
                toNextChar();
                return scanString(stringForm(m_source.char32At(m_position), false, true));
            }

            if (c == 'b' && (look('"') || look('\''))) {
                // T65: a bytes literal, `b"GIF\x00"`.
                toNextChar();
                auto form = stringForm(m_source.char32At(m_position), false, false);
                form.bytes = true;
                return scanString(form);
            }
            else if (isAlpha(c)) {
                return scanIdentifier(c);
            }

            if (c == '`' && m_readsForeign && scanForeignString()) {
                return ok();
            }

            return error(StatusType::ERROR_INVALID_CHARACTER,
                         UnicodeString(u"invalid character ").append(quoted(UnicodeString(c))));
    }

    toNextChar();
    return ok();
}

bool Scanner::match(const Char& c)
{
    if (!hasNext()) {
        return false;
    }

    if (m_source.char32At(offsetOf(1)) != c) {
        return false;
    }

    toNextChar();
    return true;
}

bool Scanner::look(const Char& c, int distance)
{
    if (distance <= 0) {
        return false;
    }

    if (!hasNext(distance)) {
        return false;
    }

    if (m_source.char32At(offsetOf(distance)) != c) {
        return false;
    }

    return true;
}

bool Scanner::lookDigit(int distance)
{
    if (distance <= 0) {
        return false;
    }

    if (!hasNext(distance)) {
        return false;
    }

    if (!isDigit(m_source.char32At(offsetOf(distance)))) {
        return false;
    }

    return true;
}

std::optional<Char> Scanner::peek(const Char& c)
{
    if (!hasNext()) {
        return std::nullopt;
    }

    if (c != '\0' && m_source.char32At(offsetOf(1)) != c) {
        return std::nullopt;
    }

    toNextChar();
    return m_source.char32At(m_position);
}

std::optional<Char> Scanner::peekAlphaNumeric()
{
    if (!hasNext()) {
        return std::nullopt;
    }

    if (!isAlphaNumeric(m_source.char32At(offsetOf(1)))) {
        return std::nullopt;
    }

    toNextChar();
    return m_source.char32At(m_position);
}

Scanner::RetValue Scanner::scanComment()
{
    std::optional<Char> nextChar = std::nullopt;

    do {
        nextChar = peek();
    } while (nextChar.has_value() && nextChar != '\n');

    // T50: kept as trivia of the next token. The end of the comment: before the line terminator (`\n` or `\r\n`).
    auto end = nextChar.has_value() ? m_position : m_source.length();

    if (end > m_startPosition && m_source.charAt(end - 1) == '\r') {
        --end;
    }

    Token::Comment comment;
    comment.span = Span{m_startPosition, end, m_fileId};
    comment.text = UnicodeString(m_source, m_startPosition + 2, std::max(0, end - m_startPosition - 2));
    comment.line = m_line;
    comment.ownLine = m_lastTokenLine < m_line;
    m_comments.push_back(std::move(comment));

    if (nextChar.has_value()) {
        toNextLine();
        return ok();
    }
    else {
        toNextChar();
        return ok();
    }
}

Scanner::RetValue Scanner::scanForeignComment()
{
    const auto start = m_startPosition;
    const auto line = m_line;
    const bool ownLine = m_lastTokenLine < line;
    // A comment as trivia, like the others.
    auto result = scanComment();
    std::string text;
    m_comments.back().text.toUTF8String(text);
    const auto edit = FixEdit{Span{start, start + 1, m_fileId}, "//", "#"};

    if (ownLine && m_foreignCommentLine == line - 1) {
        m_foreign.back().fixes.front().edits.push_back(edit);
        m_foreignCommentLine = line;
        return result;
    }

    // scanComment() leaves out two characters.
    static constexpr std::array<const char*, 6> DIRECTIVES{"nclude", "efine", "ndef", "ragma", "fdef", "f "};
    const bool directive = ownLine && std::any_of(DIRECTIVES.begin(), DIRECTIVES.end(), [&text](const char* name) {
                               return text.starts_with(name);
                           });
    auto diagnostic = Diagnostic::error("E0015",
                                        directive ? "there is no preprocessor: a library is imported with `import io;`"
                                                  : "a comment starts with `//`, not with `#`");
    diagnostic.primary =
        Label::at(Span{start, start + 1, m_fileId}, directive ? "a directive" : "the comment starts here");

    if (directive) {
        diagnostic.help.push_back("a file is imported with `import \"file.iki\";`");
    }
    else {
        diagnostic.fixes.push_back(Fix{"write `//`", {edit}, Fix::Safety::Safe});
        m_foreignCommentLine = ownLine ? line : -2;
    }

    m_foreign.push_back(std::move(diagnostic));
    return result;
}

Scanner::RetValue Scanner::scanBlockComment()
{
    // T57: up to the `*/` that closes it: a `/*` inside opens a nested comment. Kept as trivia, like `//` (T50).
    const auto startLine = m_line;
    int depth = 1;
    std::optional<Char> nextChar = peek();

    while (nextChar.has_value()) {
        const auto c = nextChar.value();

        if (c == '*' && look('/')) {
            toNextChar();

            if (--depth == 0) {
                break;
            }
        }
        else if (c == '/' && look('*')) {
            toNextChar();
            ++depth;
        }
        else if (c == '\n') {
            newLine();
        }

        nextChar = peek();
    }

    const bool closed = depth == 0;
    const auto end = closed ? offsetOf(1) : m_source.length();
    Token::Comment comment;
    comment.span = Span{m_startPosition, end, m_fileId};
    comment.text = UnicodeString(m_source, m_startPosition + 2, std::max(0, end - m_startPosition - (closed ? 4 : 2)));
    comment.line = startLine;
    comment.ownLine = m_lastTokenLine < startLine;
    comment.block = true;
    m_comments.push_back(std::move(comment));
    toNextChar();

    if (!closed) {
        // The error is on the `/*`.
        return recovered(error(StatusType::ERROR_UNTERMINATED_COMMENT,
                               u"unterminated block comment",
                               m_startPosition,
                               m_startColumn,
                               m_startPosition + 2));
    }

    return ok();
}

namespace {

const std::map<UnicodeString, Token::TokenType>& keywordTable()
{
    static const std::map<UnicodeString, Token::TokenType> table = {
        {"and", Token::TokenType::AND},
        {"as", Token::TokenType::AS},
        {"break", Token::TokenType::BREAK},
        {"catch", Token::TokenType::CATCH},
        {"class", Token::TokenType::CLASS},
        {"const", Token::TokenType::CONST},
        {"continue", Token::TokenType::CONTINUE},
        {"elif", Token::TokenType::ELIF},
        {"else", Token::TokenType::ELSE},
        {"enum", Token::TokenType::ENUM},
        {"export", Token::TokenType::EXPORT},
        {"false", Token::TokenType::FALSE},
        {"finally", Token::TokenType::FINALLY},
        {"for", Token::TokenType::FOR},
        {"fun", Token::TokenType::FUN},
        {"if", Token::TokenType::IF},
        {"import", Token::TokenType::IMPORT},
        {"in", Token::TokenType::IN},
        {"is", Token::TokenType::IS},
        {"namespace", Token::TokenType::NAMESPACE},
        {"none", Token::TokenType::NONE},
        {"or", Token::TokenType::OR},
        {"panic", Token::TokenType::PANIC},
        {"return", Token::TokenType::RETURN},
        {"super", Token::TokenType::SUPER},
        {"this", Token::TokenType::THIS},
        {"true", Token::TokenType::TRUE},
        {"try", Token::TokenType::TRY},
        {"typename", Token::TokenType::TYPENAME},
        {"typeof", Token::TokenType::TYPEOF},
        {"use", Token::TokenType::USE},
        {"var", Token::TokenType::VAR},
        {"while", Token::TokenType::WHILE},
        {"abstract", Token::TokenType::ABSTRACT},
        {"override", Token::TokenType::OVERRIDE},
        {"private", Token::TokenType::PRIVATE},
        {"protected", Token::TokenType::PROTECTED},
        {"public", Token::TokenType::PUBLIC},
        {"static", Token::TokenType::STATIC},
        {"bool", Token::TokenType::BOOL_TYPE},
        {"int", Token::TokenType::INT_TYPE},
        {"real", Token::TokenType::REAL_TYPE},
        {"string", Token::TokenType::STRING_TYPE},
        // T55: reserved for a future version of the language. The 1.0 tasks: `match` (T32a), `yield` (T43), `static`
        // (T61), now keywords; after 1.0: concurrency, interfaces and traits, scopes, operators and macros, types and modules.
        {"match", Token::TokenType::MATCH},
        {"yield", Token::TokenType::YIELD},
        {"async", Token::TokenType::RESERVED},
        {"await", Token::TokenType::RESERVED},
        {"interface", Token::TokenType::RESERVED},
        {"trait", Token::TokenType::RESERVED},
        {"impl", Token::TokenType::RESERVED},
        {"defer", Token::TokenType::RESERVED},
        {"operator", Token::TokenType::RESERVED},
        {"macro", Token::TokenType::RESERVED},
        {"type", Token::TokenType::RESERVED},
        {"module", Token::TokenType::RESERVED},
        {"where", Token::TokenType::RESERVED},
        {"struct", Token::TokenType::RESERVED}};
    return table;
}

} // namespace

bool Scanner::isKeyword(const UnicodeString& word)
{
    return keywordTable().contains(word);
}

std::vector<std::string> Scanner::keywords(bool reserved)
{
    std::vector<std::string> result;

    for (const auto& [word, type] : keywordTable()) {
        if ((type == Token::TokenType::RESERVED) == reserved) {
            word.toUTF8String(result.emplace_back());
        }
    }

    return result;
}

Scanner::RetValue Scanner::scanIdentifier(const Char& c)
{
    UnicodeString lexeme = c;

    do {
        std::optional<Char> nextChar = peekAlphaNumeric();

        if (!nextChar.has_value()) {
            break;
        }

        lexeme.append(nextChar.value());
    } while (true);

    const auto& keywords = keywordTable();

    if (auto it = keywords.find(lexeme); it != keywords.end()) {
        if (it->second == Token::TokenType::TRUE) {
            addToken(it->second, static_cast<ikibool_t>(true));
        }
        else if (it->second == Token::TokenType::FALSE) {
            addToken(it->second, static_cast<ikibool_t>(false));
        }
        else if (it->second == Token::TokenType::RESERVED) {
            addToken(it->second, lexeme);
        }
        else {
            addToken(it->second);
        }
    }
    else {
        addToken(Token::TokenType::IDENTIFIER, lexeme);
    }

    toNextChar();
    return ok();
}

Scanner::RetValue Scanner::scanLabel()
{
    UnicodeString lexeme(u"@");

    while (const auto next = peekAlphaNumeric()) {
        lexeme.append(*next);
    }

    addToken(Token::TokenType::LABEL, lexeme);

    toNextChar();
    return ok();
}

bool Scanner::isDigit(const Char& c) const
{
    return c >= '0' && c <= '9';
}

bool Scanner::isAlpha(const Char& c) const
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool Scanner::isAlphaNumeric(const Char& c) const
{
    return isDigit(c) != isAlpha(c);
}

void Scanner::reset()
{
    m_tokens->clear();
    m_errors.clear();
    m_foreign.clear();
    m_foreignCommentLine = -2;
    m_comments.clear();
    m_lastTokenLine = -1;
    m_interpolations.clear();

    m_line = 0;
    m_startLine = 0;
    m_startPosition = 0;
    m_position = 0;
    m_startColumn = 0;
    m_column = 0;
}

void Scanner::toNextChar()
{
    m_column++;
    m_position = offsetOf(1);
}

void Scanner::toNextLine()
{
    m_line++;
    m_column = 0;
    m_position = offsetOf(1);
}

void Scanner::newLine()
{
    m_line++;
    m_column = -1;
}

void Scanner::addToken(Token::TokenType tokenType, const Variant& lexeme)
{
    // The scanner is on the last character of the token (on the end of the source for END_OF_FILE).
    const auto end = isAtEnd() ? m_position : offsetOf(1);
    addToken(tokenType, lexeme, end);
}

void Scanner::addToken(Token::TokenType tokenType, const Variant& lexeme, int32_t end)
{
    auto token = std::make_shared<Token>(
        tokenType, m_startLine, m_startColumn, m_startPosition, lexeme, Span{m_startPosition, end, m_fileId});
    if (!m_comments.empty()) {
        token->setComments(std::exchange(m_comments, {}));
    }

    m_lastTokenLine = m_line;
    m_tokens->push_back(std::move(token));
}

Scanner::ErrorInfo::ErrorInfo(StatusType code,
                              int32_t line,
                              int32_t column,
                              int32_t position,
                              const UnicodeString& source,
                              const UnicodeString& message)
    : m_code(code)
    , m_line(line)
    , m_column(column)
    , m_position(position)
    , m_end(position + 1)
    , m_source(source)
    , m_message(message)
{
}

Scanner::StatusType Scanner::ErrorInfo::code() const
{
    return m_code;
}

int32_t Scanner::ErrorInfo::line() const
{
    return m_line;
}

int32_t Scanner::ErrorInfo::column() const
{
    return m_column;
}

int32_t Scanner::ErrorInfo::position() const
{
    return m_position;
}

int32_t Scanner::ErrorInfo::end() const
{
    return m_end;
}

const UnicodeString& Scanner::ErrorInfo::source() const
{
    return m_source;
}

const UnicodeString& Scanner::ErrorInfo::message() const
{
    return m_message;
}

UnicodeString Scanner::ErrorInfo::toString() const
{
    return stringFormat("[l{0,number,#}:c{1,number,#}:p{2,number,#}][{3}] {4}",
                        {m_line, m_column, m_position, magic_enum::enum_name(m_code).data(), m_message});
}
