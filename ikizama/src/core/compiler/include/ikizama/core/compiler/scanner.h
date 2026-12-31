#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/string.h>

#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

class Scanner
{
public:
    enum class StatusType {
        OK,
        ERROR_INVALID_CHARACTER,
        ERROR_UNTERMINATED_STRING,
        ERROR_INVALID_NUMBER,
        ERROR_INVALID_ESCAPE,
        // T44a: a `}` alone in the text of an interpolated string (`}}` is a `}`).
        ERROR_UNMATCHED_BRACE,
        // T57: `\u{...}` that is not a Unicode scalar value written with 1 to 6 hexadecimal digits.
        ERROR_INVALID_UNICODE_ESCAPE,
        // T57: a `/*` without its `*/`.
        ERROR_UNTERMINATED_COMMENT,
        // T57: a multi-line string without its closing `"""` (E0002, with its own explanation).
        ERROR_UNTERMINATED_MULTILINE_STRING,
        // T57: text after the opening `"""`, or a line not indented like the closing `"""`.
        ERROR_MULTILINE_STRING_LAYOUT,
        // T65: a character of a bytes literal that is not a byte: not ASCII, or a `\u{...}`.
        ERROR_NOT_A_BYTE,
        // T65: `\x` not followed by two hexadecimal digits in a bytes literal.
        ERROR_INVALID_BYTE_ESCAPE,
        // T89: a digit that is not one of the base of the literal (`0b102`, `0xfg`).
        ERROR_INVALID_DIGIT,
        // T89: `0x`, `0b` or `0o` without digits.
        ERROR_MISSING_DIGITS,
        // T89: a `_` that is not between two digits.
        ERROR_MISPLACED_SEPARATOR,
        // T89: a decimal int with zeros before its digits (`0755`, an octal in C).
        ERROR_LEADING_ZEROS
    };

    class ErrorInfo
    {
        friend class Scanner;

    public:
        ErrorInfo(StatusType code,
                  int32_t line,
                  int32_t column,
                  int32_t position,
                  const ::ikizama::core::common::UnicodeString& source,
                  const ::ikizama::core::common::UnicodeString& message);

        StatusType code() const;
        int32_t line() const;
        int32_t column() const;
        int32_t position() const;
        // End (exclusive) of the offending text: position() + 1 unless the error covers more (a string).
        int32_t end() const;
        // The index of the source file (T26).
        int32_t fileId() const
        {
            return m_fileId;
        }
        const ::ikizama::core::common::UnicodeString& source() const;
        const ::ikizama::core::common::UnicodeString& message() const;
        // T89: how to correct this error, when it depends on what is written; else empty.
        const ::ikizama::core::common::UnicodeString& help() const
        {
            return m_help;
        }

        ::ikizama::core::common::UnicodeString toString() const;

    private:
        StatusType m_code;
        int32_t m_line;
        int32_t m_column;
        int32_t m_position;
        int32_t m_end;
        int32_t m_fileId = 0;
        ::ikizama::core::common::UnicodeString m_source;
        ::ikizama::core::common::UnicodeString m_message;
        ::ikizama::core::common::UnicodeString m_help;
    };

    typedef std::pair<StatusType, std::optional<ErrorInfo>> RetValue;

    // fileId: the index of the source file, in the spans of the tokens and of the errors (T26).
    explicit Scanner(const ::ikizama::core::common::UnicodeString& source, int32_t fileId = 0);
    virtual ~Scanner() = default;

    // T55: the words that cannot be names: the keywords and the words reserved for a future version.
    [[nodiscard]] static bool isKeyword(const ::ikizama::core::common::UnicodeString& word);
    // T68: the keywords, or the words reserved for a future version, sorted.
    [[nodiscard]] static std::vector<std::string> keywords(bool reserved = false);

    // Scans the whole source. Without recovery the first error stops the scanner (the tokens are then incomplete).
    // With recovery (T50: the tools work on code being typed) every error is recorded in errors() and the scanner
    // goes on: an invalid character is skipped, an unterminated string ends at the end of the line, an unknown
    // escape is kept as its character, a wrong number is 0 (T89: or its
    // digits, when only a `_` or a zero is out of place); the result is the first error.
    [[nodiscard]] RetValue scanTokens();
    [[nodiscard]] const std::shared_ptr<std::vector<std::shared_ptr<Token>>>& tokens() const;

    void setRecovery(bool recovery)
    {
        m_recovery = recovery;
    }

    // T84: the comments (`#`) and the strings (between backticks) of other languages are read as what they are and
    // recorded in foreign(), whatever the recovery: they are errors that do not stop the scanner nor the parser. Without
    // it they are invalid characters.
    void setForeign(bool foreign)
    {
        m_readsForeign = foreign;
    }
    [[nodiscard]] const std::vector<::ikizama::core::common::Diagnostic>& foreign() const
    {
        return m_foreign;
    }

    // The errors found with recovery, in source order.
    [[nodiscard]] const std::vector<ErrorInfo>& errors() const
    {
        return m_errors;
    }

private:
    [[nodiscard]] RetValue error(StatusType code, const ::ikizama::core::common::UnicodeString& message) const;
    // An error covering [start, end) of the source (start: offset, line and column of the first character).
    [[nodiscard]] RetValue error(StatusType code,
                                 const ::ikizama::core::common::UnicodeString& message,
                                 int32_t start,
                                 int32_t startColumn,
                                 int32_t end) const;
    [[nodiscard]] RetValue ok() const;
    // With recovery: records the error and returns ok() (the caller has recovered from it); else the error.
    [[nodiscard]] RetValue recovered(RetValue error);
    [[nodiscard]] bool isAtEnd() const;
    [[nodiscard]] int32_t offsetOf(int distance) const;
    [[nodiscard]] bool hasNext(int distance = 1) const;
    [[nodiscard]] RetValue scanToken();
    [[nodiscard]] bool match(const ::ikizama::core::common::Char& c);
    [[nodiscard]] bool look(const ::ikizama::core::common::Char& c, int distance = 1);
    [[nodiscard]] bool lookDigit(int distance = 1);
    [[nodiscard]] std::optional<::ikizama::core::common::Char> peek(const ::ikizama::core::common::Char& c = '\0');
    [[nodiscard]] std::optional<::ikizama::core::common::Char> peekAlphaNumeric();
    [[nodiscard]] RetValue scanComment();
    // T84: `# ...` up to the end of the line; a string between backticks, false (nothing read) when it is not closed.
    [[nodiscard]] RetValue scanForeignComment();
    [[nodiscard]] bool scanForeignString();
    // T57: `/* ... */`, nested, the scanner on the `*`.
    [[nodiscard]] RetValue scanBlockComment();

    // The form of a string literal (T57): its quote, raw (`r"..."`: no escapes), multi-line (`"""`, the indentation of
    // its closing line removed from every line), and where it starts (its `$` or `r`, for the errors).
    struct StringForm
    {
        ::ikizama::core::common::Char delimiter = '"';
        bool interpolated = false;
        bool raw = false;
        bool multiline = false;
        // T65: `b"..."`, a BYTES token (ASCII characters and `\xNN` escapes).
        bool bytes = false;
        int32_t start = 0;
        int32_t startColumn = 0;
        // The end of the opening quotes (the span of the error of an unterminated multi-line string).
        int32_t openingEnd = 0;
        // Multi-line: the offset of the start of the closing line (-1: not found), and its indentation.
        int32_t closingLine = -1;
        ::ikizama::core::common::UnicodeString indentation;
    };
    // The form of the string whose quote is the next character (its `$` and `r` already read): moves to its last quote.
    [[nodiscard]] StringForm stringForm(const ::ikizama::core::common::Char& delimiter, bool interpolated, bool raw);
    // A string, the scanner on the last character of its opening quotes (`"`, `"""`, after `$` and `r`).
    [[nodiscard]] RetValue scanString(StringForm form);
    // T57: the rest of the line of an opening `"""` and the closing line of the string (form.closingLine, form
    // indentation); the scanner ends on the line terminator of the opening line (or at the end of the source).
    [[nodiscard]] RetValue openMultilineString(StringForm& form);
    // The character after a backslash (the scanner is on the backslash), appended to lexeme; lineEnd when the line ends
    // there instead (nextChar is then the line end, or empty at the end of the source).
    [[nodiscard]] RetValue scanEscape(::ikizama::core::common::UnicodeString& lexeme,
                                      std::optional<::ikizama::core::common::Char>& nextChar,
                                      bool& lineEnd);
    // T65: `\xNN` in a bytes literal, the scanner on the `x`.
    [[nodiscard]] RetValue scanByteEscape(::ikizama::core::common::UnicodeString& lexeme,
                                          int32_t escapeStart,
                                          int32_t escapeColumn);
    // T57: `\u{...}`, the scanner on the `u`.
    [[nodiscard]] RetValue scanUnicodeEscape(::ikizama::core::common::UnicodeString& lexeme,
                                             int32_t escapeStart,
                                             int32_t escapeColumn);
    // The text of a string up to its next placeholder (T44a, an interpolated string) or its end, from the opening quote
    // (first) or from the `}` that closes a placeholder.
    [[nodiscard]] RetValue scanText(const StringForm& form, bool first);
    // T44a: the format specification of a placeholder, from its `:` to the `}`.
    [[nodiscard]] RetValue scanFormatSpec();
    // T44a: the line (or the source) ends inside the placeholder of an interpolated string: an error, and the end
    // tokens of the open interpolated strings (recovery).
    [[nodiscard]] RetValue closeInterpolations();
    [[nodiscard]] RetValue scanNumber(const ::ikizama::core::common::Char& c);
    // T89: `0xff`, `0b1010`, `0o755`, the scanner on the `0`.
    [[nodiscard]] RetValue scanBasedNumber(int base);
    // `1e5`, `1.5e-3`: the exponent of other languages, the scanner on the last digit before it; with setForeign() the
    // literal is read as the real that it means (E0016, in foreign()).
    [[nodiscard]] bool exponentFollows();
    [[nodiscard]] RetValue scanExponent(const std::string& digits, const std::string& decimals);
    // The int of the digits (without separators) of the literal that ends at the current character, as a token.
    [[nodiscard]] RetValue addInteger(const std::string& digits, int base);
    [[nodiscard]] RetValue addReal(const std::string& text);
    // A `_` only between two digits, in each group of digits of a literal.
    [[nodiscard]] RetValue checkSeparators(const std::vector<std::string>& groups);
    // The current token, from its first character to the current one.
    [[nodiscard]] ::ikizama::core::common::UnicodeString writtenToken() const;
    // An error that covers the current token, recovered (see recovered()).
    [[nodiscard]] RetValue numberError(StatusType code,
                                       const ::ikizama::core::common::UnicodeString& message,
                                       const ::ikizama::core::common::UnicodeString& help);
    // A NUMBER token, with its text when it is not the one of the value.
    void addNumber(const ::ikizama::core::common::Variant& value);
    [[nodiscard]] RetValue scanIdentifier(const ::ikizama::core::common::Char& c);
    // `@name` (T37), the scanner on the `@`.
    [[nodiscard]] RetValue scanLabel();
    [[nodiscard]] bool isDigit(const ::ikizama::core::common::Char& c) const;
    [[nodiscard]] bool isAlpha(const ::ikizama::core::common::Char& c) const;
    [[nodiscard]] bool isAlphaNumeric(const ::ikizama::core::common::Char& c) const;

    void reset();
    void toNextChar();
    void toNextLine();
    // T57: the scanner is on a line feed inside a token (a block comment, a multi-line string): the next character,
    // read by peek(), is the first of the next line.
    void newLine();
    void addToken(Token::TokenType tokenType,
                  const ::ikizama::core::common::Variant& lexeme = ::ikizama::core::common::Variant());
    // A token ending at end (exclusive).
    void addToken(Token::TokenType tokenType, const ::ikizama::core::common::Variant& lexeme, int32_t end);

private:
    ::ikizama::core::common::UnicodeString m_source;
    std::shared_ptr<std::vector<std::shared_ptr<Token>>> m_tokens;

    int32_t m_line;
    // T57: the line of the first character of the token (a multi-line string ends on another line).
    int32_t m_startLine = 0;
    int32_t m_startPosition;
    int32_t m_position;
    int32_t m_fileId = 0;
    int32_t m_startColumn;
    int32_t m_column;
    bool m_recovery = false;
    std::vector<ErrorInfo> m_errors;
    bool m_readsForeign = false;
    std::vector<::ikizama::core::common::Diagnostic> m_foreign;
    // T84: the line of the last comment in foreign(): the ones on consecutive lines are one problem.
    int32_t m_foreignCommentLine = -2;
    // The comments read since the last token (T50), and the line of the last token.
    std::vector<Token::Comment> m_comments;
    int32_t m_lastTokenLine = -1;
    // T44a: the interpolated strings whose placeholder is being scanned, innermost last.
    struct Interpolation
    {
        // The string (its start: its `$`, for the errors).
        StringForm form;
        // The brackets open in the placeholder: its `}` and `:` are the ones at depth 0.
        int depth = 0;
    };
    std::vector<Interpolation> m_interpolations;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
