// Scanner: the strings (raw, on several lines, interpolated, of bytes) and their escapes.
#include <ikizama/core/compiler/scanner.h>
#include "scannersupport.h"

#include <cstdint>
#include <algorithm>
#include <cstdlib>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

bool Scanner::scanForeignString()
{
    // Up to the closing backtick; `\`` is a backtick of the text.
    auto end = m_startPosition + 1;

    while (end < m_source.length() && m_source.charAt(end) != u'`') {
        end += m_source.charAt(end) == u'\\' ? 2 : 1;
    }

    if (end >= m_source.length()) {
        return false;
    }

    const Span span{m_startPosition, end + 1, m_fileId};
    const auto text = m_source.tempSubStringBetween(m_startPosition + 1, end);
    const bool interpolated = text.indexOf(u"${") >= 0;
    const bool multiline = text.indexOf(u'\n') >= 0;
    auto diagnostic =
        Diagnostic::error("E0015",
                          interpolated ? "an interpolated string is written `$\"...{x}...\"`, not between backticks"
                                       : "a string is written between quotes, `\"...\"`, not between backticks");
    diagnostic.primary = Label::at(span, "a string of another language");

    if (multiline) {
        diagnostic.help.push_back("a string of several lines is written between two lines with `\"\"\"`");
    }

    // The placeholders `${x}` are `{x}`; what would mean something else is left to the program.
    bool translatable = !multiline && text.indexOf(u'"') < 0 && text.indexOf(u'\\') < 0;
    std::vector<FixEdit> edits{FixEdit{Span{span.start, span.start + 1, m_fileId}, interpolated ? "$\"" : "\"", "`"}};

    for (int32_t i = 0; interpolated && i < text.length(); ++i) {
        if (text.charAt(i) == u'$' && i + 1 < text.length() && text.charAt(i + 1) == u'{') {
            const auto at = span.start + 1 + i;
            edits.push_back(FixEdit{Span{at, at + 1, m_fileId}, "", "$"});
            const auto close = text.indexOf(u'}', i);
            const auto next = text.indexOf(u'{', i + 2);
            translatable = translatable && close >= 0 && (next < 0 || next > close);
            i = close >= 0 ? close : text.length();
        }
        else if (text.charAt(i) == u'{' || text.charAt(i) == u'}') {
            translatable = false;
        }
    }

    edits.push_back(FixEdit{Span{end, end + 1, m_fileId}, "\"", "`"});

    if (translatable) {
        diagnostic.fixes.push_back(
            Fix{interpolated ? "write `$\"...\"`" : "write `\"...\"`", std::move(edits), Fix::Safety::Safe});
    }

    m_foreign.push_back(std::move(diagnostic));

    // Read as a plain string.
    while (m_position < end) {
        if (m_source.charAt(m_position) == u'\n') {
            newLine();
        }

        toNextChar();
    }

    addToken(Token::TokenType::STRING, Variant(text), end + 1);
    toNextChar();
    return true;
}

Scanner::StringForm Scanner::stringForm(const Char& delimiter, bool interpolated, bool raw)
{
    // The scanner on the (first) quote: three of them open a multi-line string.
    StringForm form;
    form.delimiter = delimiter;
    form.interpolated = interpolated;
    form.raw = raw;

    if (look(delimiter) && look(delimiter, 2)) {
        form.multiline = true;
        toNextChar();
        toNextChar();
    }

    return form;
}

Scanner::RetValue Scanner::scanString(StringForm form)
{
    form.start = m_startPosition;
    form.startColumn = m_startColumn;
    form.openingEnd = offsetOf(1);

    if (form.multiline) {
        if (auto result = openMultilineString(form); result.first != StatusType::OK) {
            return result;
        }
    }

    return scanText(form, true);
}

Scanner::RetValue Scanner::openMultilineString(StringForm& form)
{
    // Nothing but spaces after the opening quotes: the text starts on the next line.
    const auto quote = UnicodeString(form.delimiter).append(form.delimiter).append(form.delimiter);
    std::optional<int32_t> textStart;
    int32_t textColumn = 0;

    while (hasNext()) {
        const auto next = m_source.char32At(offsetOf(1));

        if (next == '\n') {
            break;
        }

        toNextChar();

        if (next != ' ' && next != '\t' && next != '\r' && !textStart) {
            textStart = m_position;
            textColumn = m_column;
        }
    }

    if (textStart) {
        if (auto result = recovered(error(StatusType::ERROR_MULTILINE_STRING_LAYOUT,
                                          UnicodeString(u"text after the opening ")
                                              .append(quoted(quote))
                                              .append(UnicodeString(u" of a multi-line string")),
                                          *textStart,
                                          textColumn,
                                          offsetOf(1)));
            result.first != StatusType::OK) {
            return result;
        }
    }

    if (!hasNext()) {
        toNextChar();
        return ok(); // unterminated, reported by scanText()
    }

    toNextChar(); // on the line feed

    // The closing line: spaces, then the three quotes (a line of the text cannot start with them: `\"""`).
    const auto length = m_source.length();
    auto lineStart = offsetOf(1);

    while (lineStart < length) {
        auto i = lineStart;

        while (i < length && (m_source.charAt(i) == ' ' || m_source.charAt(i) == '\t')) {
            ++i;
        }

        if (i + 2 < length && m_source.charAt(i) == form.delimiter && m_source.charAt(i + 1) == form.delimiter &&
            m_source.charAt(i + 2) == form.delimiter) {
            form.closingLine = lineStart;
            form.indentation = UnicodeString(m_source, lineStart, i - lineStart);
            break;
        }

        while (i < length && m_source.charAt(i) != '\n') {
            ++i;
        }

        lineStart = i + 1;
    }

    return ok();
}

Scanner::RetValue Scanner::scanText(const StringForm& form, bool first)
{
    // A string ends on its quote, on the same line; a multi-line one at the start of its closing line. Escapes (none in
    // a raw string): \n \r \t \\ \' \" \u{...}; an interpolated string ends its text at a `{` (`{{` and `}}` for the
    // braces).
    UnicodeString lexeme;
    std::optional<Char> nextChar;
    // A multi-line string from its opening line: the scanner on the line feed (or at the end of the source).
    bool atLineStart = false;

    if (first && form.multiline) {
        if (isAtEnd()) {
            nextChar = std::nullopt;
        }
        else {
            newLine();
            nextChar = peek();
            atLineStart = true;
        }
    }
    else {
        nextChar = peek();
    }

    enum class End {
        Quote,
        Placeholder,
        Unterminated
    } ending = End::Unterminated;

    while (nextChar.has_value()) {
        auto c = nextChar.value();

        if (atLineStart) {
            atLineStart = false;

            if (m_position == form.closingLine) {
                // The closing quotes.
                while (m_source.char32At(m_position) != form.delimiter) {
                    toNextChar();
                }

                toNextChar();
                toNextChar();
                ending = End::Quote;
                break;
            }

            // The indentation of the closing line, which every line of the text has (a line of spaces can have less).
            int32_t matched = 0;

            while (matched < form.indentation.length() && (c == ' ' || c == '\t') &&
                   c == form.indentation.charAt(matched)) {
                ++matched;
                nextChar = peek();

                if (!nextChar.has_value()) {
                    break;
                }

                c = nextChar.value();
            }

            if (!nextChar.has_value()) {
                break;
            }

            if (matched < form.indentation.length()) {
                // Spaces until the end of the line: an empty line.
                auto i = m_position;

                while (i < m_source.length() &&
                       (m_source.charAt(i) == ' ' || m_source.charAt(i) == '\t' || m_source.charAt(i) == '\r')) {
                    ++i;
                }

                if (i >= m_source.length() || m_source.charAt(i) == '\n') {
                    while (m_position < i && nextChar.has_value()) {
                        nextChar = peek();
                    }

                    if (!nextChar.has_value()) {
                        break;
                    }
                }
                else {
                    const auto lineStart = m_position - matched;

                    if (auto result = recovered(error(StatusType::ERROR_MULTILINE_STRING_LAYOUT,
                                                      u"a line of a multi-line string less indented than its closing "
                                                      u"quotes",
                                                      lineStart,
                                                      0,
                                                      std::max(m_position, lineStart + 1)));
                        result.first != StatusType::OK) {
                        return result;
                    }
                }
            }

            continue;
        }

        if (c == '\r' && form.multiline && hasNext() && m_source.char32At(offsetOf(1)) == '\n') {
            // `\r\n` in the text of a multi-line string: a line feed, like `\n`.
            nextChar = peek();
            continue;
        }

        if (c == '\n' || c == '\r' || c == '\0') {
            if (!form.multiline || c != '\n') {
                if (!form.multiline) {
                    break;
                }

                lexeme.append(c);
                nextChar = peek();
                continue;
            }

            // A line feed of the text, except the one before the closing line.
            newLine();

            if (offsetOf(1) != form.closingLine) {
                lexeme.append('\n');
            }

            nextChar = peek();
            atLineStart = true;
            continue;
        }

        if (!form.multiline && c == form.delimiter) {
            ending = End::Quote;
            break;
        }

        if (c == '\\' && !form.raw) {
            bool lineEnd = false;

            if (form.bytes && (look('x') || look('u'))) {
                // T65: `\xNN`, a byte; `\u{...}` is a character, not a byte.
                const auto escapeStart = m_position;
                const auto escapeColumn = m_column;
                const bool unicode = look('u');
                nextChar = peek();
                if (unicode) {
                    UnicodeString character;

                    if (auto result = scanUnicodeEscape(character, escapeStart, escapeColumn);
                        result.first != StatusType::OK) {
                        return result;
                    }

                    if (auto result = recovered(error(StatusType::ERROR_NOT_A_BYTE,
                                                      u"a Unicode escape in a bytes literal",
                                                      escapeStart,
                                                      escapeColumn,
                                                      offsetOf(1)));
                        result.first != StatusType::OK) {
                        return result;
                    }
                }
                else if (auto result = scanByteEscape(lexeme, escapeStart, escapeColumn);
                         result.first != StatusType::OK) {
                    return result;
                }
                nextChar = peek();
                continue;
            }

            if (auto result = scanEscape(lexeme, nextChar, lineEnd); result.first != StatusType::OK) {
                return result;
            }

            if (lineEnd) {
                if (!form.multiline || !nextChar.has_value()) {
                    break; // unterminated string, reported below
                }

                // A backslash at the end of a line of a multi-line string: the text goes on without a line feed.
                if (nextChar.value() == '\r' && hasNext() && m_source.char32At(offsetOf(1)) == '\n') {
                    nextChar = peek();
                }

                if (nextChar.value() == '\n') {
                    newLine();
                    nextChar = peek();
                    atLineStart = true;
                }
                else {
                    nextChar = peek();
                }

                continue;
            }
        }
        else if (form.interpolated && c == '{') {
            if (!look('{')) {
                ending = End::Placeholder;
                break;
            }

            toNextChar();
            lexeme.append(c);
        }
        else if (form.interpolated && c == '}') {
            if (look('}')) {
                toNextChar();
            }
            else if (auto result = recovered(error(StatusType::ERROR_UNMATCHED_BRACE,
                                                   u"single `}` in an interpolated string",
                                                   m_position,
                                                   m_column,
                                                   offsetOf(1)));
                     result.first != StatusType::OK) {
                return result;
            }
            lexeme.append(c);
        }
        else {
            if (form.bytes && c > 0x7F) {
                // T65.
                if (auto result = recovered(error(StatusType::ERROR_NOT_A_BYTE,
                                                  UnicodeString(u"the character ")
                                                      .append(quoted(UnicodeString(c)))
                                                      .append(u" in a bytes literal"),
                                                  m_position,
                                                  m_column,
                                                  offsetOf(1)));
                    result.first != StatusType::OK) {
                    return result;
                }
            }

            lexeme.append(c);
        }

        nextChar = peek();
    }

    // T65: the bytes of a bytes literal (its characters, each one a byte after the errors above).
    const auto textLexeme = [&]() -> Variant {
        if (!form.bytes) {
            return Variant(lexeme);
        }

        RawString bytes;
        bytes.reserve(static_cast<std::size_t>(lexeme.length()));

        for (int32_t i = 0; i < lexeme.length(); ++i) {
            bytes += static_cast<char>(static_cast<std::uint8_t>(lexeme.charAt(i)));
        }

        return Variant(std::move(bytes));
    };
    const auto textToken = [&](bool last) {
        if (form.bytes) {
            return Token::TokenType::BYTES;
        }

        if (!form.interpolated) {
            return Token::TokenType::STRING;
        }

        if (last) {
            return first ? Token::TokenType::STRING : Token::TokenType::INTERPOLATION_END;
        }

        return first ? Token::TokenType::INTERPOLATION_START : Token::TokenType::INTERPOLATION_MIDDLE;
    };

    if (ending == End::Placeholder) {
        addToken(textToken(false), lexeme);

        if (first) {
            m_interpolations.push_back(Interpolation{form, 0});
        }

        toNextChar();
        return ok();
    }

    if (ending == End::Quote) {
        addToken(textToken(true), textLexeme());

        if (!first) {
            m_interpolations.pop_back();
        }

        toNextChar();
        return ok();
    }

    // Not closed: a string on its line (the error covers it from its start to the end of the line), a multi-line
    // string at the end of the source (the error is on its opening quotes).
    const auto end = nextChar.has_value() ? m_position : m_source.length();
    auto result =
        form.multiline
            ? recovered(error(StatusType::ERROR_UNTERMINATED_MULTILINE_STRING,
                              "unterminated multi-line string",
                              form.start,
                              form.startColumn,
                              form.openingEnd))
            : recovered(error(
                  StatusType::ERROR_UNTERMINATED_STRING, "unterminated string", form.start, form.startColumn, end));
    if (result.first == StatusType::OK) {
        // Recovered: a string up to the end of the line (or of the source), which the scanner reads next.
        addToken(textToken(true), textLexeme(), end);

        if (!first) {
            m_interpolations.pop_back();
        }

        // The enclosing interpolated strings end here too.
        while (!m_interpolations.empty()) {
            m_interpolations.pop_back();
            m_startPosition = end;
            m_startLine = m_line;
            addToken(Token::TokenType::INTERPOLATION_END, UnicodeString(), end);
        }

        if (!nextChar.has_value()) {
            toNextChar();
        }
    }

    return result;
}

Scanner::RetValue Scanner::scanEscape(UnicodeString& lexeme, std::optional<Char>& nextChar, bool& lineEnd)
{
    const auto escapeStart = m_position;
    const auto escapeColumn = m_column;
    nextChar = peek();

    if (!nextChar.has_value() || nextChar.value() == '\n' || nextChar.value() == '\r' || nextChar.value() == '\0') {
        lineEnd = true;
        return ok();
    }

    switch (nextChar.value()) {
        case 'n':
            lexeme.append('\n');
            break;
        case 'r':
            lexeme.append('\r');
            break;
        case 't':
            lexeme.append('\t');
            break;
        case '\\':
        case '\'':
        case '"':
            lexeme.append(nextChar.value());
            break;
        case 'u':
            return scanUnicodeEscape(lexeme, escapeStart, escapeColumn);
        default:
            if (auto result = recovered(error(StatusType::ERROR_INVALID_ESCAPE,
                                              UnicodeString(u"unknown escape sequence ")
                                                  .append(quoted(UnicodeString(u"\\").append(nextChar.value()))),
                                              escapeStart,
                                              escapeColumn,
                                              offsetOf(1)));
                result.first != StatusType::OK) {
                return result;
            }

            lexeme.append(nextChar.value());
            break;
    }

    return ok();
}

Scanner::RetValue Scanner::scanByteEscape(UnicodeString& lexeme, int32_t escapeStart, int32_t escapeColumn)
{
    // `\x41`: exactly two hexadecimal digits, a byte from 00 to ff.
    const auto hexAt = [&](int distance) {
        if (!hasNext(distance)) {
            return -1;
        }

        const auto c = m_source.char32At(offsetOf(distance));
        return c >= '0' && c <= '9'   ? static_cast<int>(c - '0')
               : c >= 'a' && c <= 'f' ? static_cast<int>(c - 'a' + 10)
               : c >= 'A' && c <= 'F' ? static_cast<int>(c - 'A' + 10)
                                      : -1;
    };
    const auto high = hexAt(1);
    const auto low = high < 0 ? -1 : hexAt(2);

    if (high < 0 || low < 0) {
        if (high >= 0) {
            toNextChar();
        }

        return recovered(error(StatusType::ERROR_INVALID_BYTE_ESCAPE,
                               u"invalid byte escape: `\\x` must be followed by two hexadecimal digits",
                               escapeStart,
                               escapeColumn,
                               offsetOf(1)));
    }

    toNextChar();
    toNextChar();
    lexeme.append(static_cast<UChar32>(high * 16 + low));
    return ok();
}

Scanner::RetValue Scanner::scanUnicodeEscape(UnicodeString& lexeme, int32_t escapeStart, int32_t escapeColumn)
{
    // `\u{1F600}`: 1 to 6 hexadecimal digits, a Unicode scalar value (at most 10FFFF, not a surrogate).
    const auto invalid = [&](const UnicodeString& message) {
        return recovered(error(StatusType::ERROR_INVALID_UNICODE_ESCAPE,
                               message,
                               escapeStart,
                               escapeColumn,
                               std::max(offsetOf(1), escapeStart + 2)));
    };

    if (!look('{')) {
        return invalid(u"`\\u` must be followed by the code of a character in braces, like `\\u{1F600}`");
    }

    toNextChar();
    UnicodeString digits;

    while (hasNext()) {
        const auto next = m_source.char32At(offsetOf(1));
        const bool hex = (next >= '0' && next <= '9') || (next >= 'a' && next <= 'f') || (next >= 'A' && next <= 'F');

        if (!hex) {
            break;
        }

        toNextChar();
        digits.append(next);
    }

    if (!look('}')) {
        return invalid(UnicodeString(u"invalid Unicode escape: expected hexadecimal digits and `}` after `\\u{`"));
    }

    toNextChar();
    const auto escape = UnicodeString(m_source, escapeStart, offsetOf(1) - escapeStart);

    if (digits.isEmpty() || digits.length() > 6) {
        return invalid(UnicodeString(u"invalid Unicode escape ")
                           .append(quoted(escape))
                           .append(UnicodeString(u": write 1 to 6 hexadecimal digits")));
    }

    std::string text;
    digits.toUTF8String(text);
    const auto value = std::strtol(text.c_str(), nullptr, 16);

    if (value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
        return invalid(UnicodeString(u"invalid Unicode escape ")
                           .append(quoted(escape))
                           .append(UnicodeString(value > 0x10FFFF ? u": the largest code point is 10FFFF"
                                                                  : u": a surrogate is not a character")));
    }

    lexeme.append(static_cast<UChar32>(value));
    return ok();
}

Scanner::RetValue Scanner::scanFormatSpec()
{
    // Everything up to the `}` (checked by the compiler, which knows the type of the value).
    UnicodeString lexeme;

    while (hasNext()) {
        const auto next = m_source.char32At(offsetOf(1));

        if (next == '}' || next == '\n' || next == '\r') {
            break;
        }

        toNextChar();
        lexeme.append(next);
    }

    addToken(Token::TokenType::FORMAT_SPEC, lexeme);
    toNextChar();
    return ok();
}

Scanner::RetValue Scanner::closeInterpolations()
{
    const auto& outer = m_interpolations.front();
    const auto end = std::min(m_position, m_source.length());
    auto result = recovered(error(
        StatusType::ERROR_UNTERMINATED_STRING, "unterminated string", outer.form.start, outer.form.startColumn, end));
    if (result.first == StatusType::OK) {
        m_startPosition = end;
        m_startLine = m_line;
        m_startColumn = m_column;

        for (std::size_t i = 0; i < m_interpolations.size(); ++i) {
            addToken(Token::TokenType::INTERPOLATION_END, UnicodeString(), end);
        }
    }

    m_interpolations.clear();
    return result;
}
