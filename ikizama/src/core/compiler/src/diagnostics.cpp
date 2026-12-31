#include <ikizama/core/compiler/diagnostics.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

std::string toUtf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

// The primary label of an error: the span of its token, or its line when there is no token.
std::optional<Label> labelOf(const std::shared_ptr<Token>& token, ikisize_t line)
{
    if (token) {
        return Label::at(token->span());
    }

    if (line >= 0) {
        return Label::atLine(line);
    }

    return std::nullopt;
}

Diagnostic make(const std::string& code,
                const UnicodeString& message,
                const std::shared_ptr<Token>& token,
                ikisize_t line)
{
    auto diagnostic = Diagnostic::error(code, toUtf8(message));
    diagnostic.primary = labelOf(token, line);
    return diagnostic;
}

} // namespace

Diagnostic ikizama::core::compiler::toDiagnostic(const Scanner::ErrorInfo& error)
{
    const char* code = "E0001";

    switch (error.code()) {
        case Scanner::StatusType::ERROR_UNTERMINATED_STRING:
        case Scanner::StatusType::ERROR_UNTERMINATED_MULTILINE_STRING:
            code = "E0002";
            break;
        case Scanner::StatusType::ERROR_INVALID_UNICODE_ESCAPE:
            code = "E0006";
            break;
        case Scanner::StatusType::ERROR_UNTERMINATED_COMMENT:
            code = "E0007";
            break;
        case Scanner::StatusType::ERROR_MULTILINE_STRING_LAYOUT:
            code = "E0008";
            break;
        case Scanner::StatusType::ERROR_INVALID_NUMBER:
            code = "E0003";
            break;
        case Scanner::StatusType::ERROR_INVALID_ESCAPE:
            code = "E0004";
            break;
        case Scanner::StatusType::ERROR_UNMATCHED_BRACE:
            code = "E0005";
            break;
        case Scanner::StatusType::ERROR_NOT_A_BYTE:
            code = "E0009";
            break;
        case Scanner::StatusType::ERROR_INVALID_BYTE_ESCAPE:
            code = "E0010";
            break;
        case Scanner::StatusType::ERROR_INVALID_DIGIT:
            code = "E0011";
            break;
        case Scanner::StatusType::ERROR_MISSING_DIGITS:
            code = "E0012";
            break;
        case Scanner::StatusType::ERROR_MISPLACED_SEPARATOR:
            code = "E0013";
            break;
        case Scanner::StatusType::ERROR_LEADING_ZEROS:
            code = "E0014";
            break;
        default:
            break;
    }

    auto diagnostic = Diagnostic::error(code, toUtf8(error.message()));
    diagnostic.primary = Label::at(Span{error.position(), std::max(error.end(), error.position() + 1), error.fileId()});

    switch (error.code()) {
        case Scanner::StatusType::ERROR_UNTERMINATED_STRING:
            diagnostic.primary->message = "the string starts here and is not closed on this line";
            diagnostic.help.push_back(
                "close the string with the quote it starts with; a line break inside a string "
                "is written `\\n`, or the string is a multi-line one between `\"\"\"` lines");
            break;
        case Scanner::StatusType::ERROR_UNTERMINATED_MULTILINE_STRING:
            diagnostic.primary->message = "the multi-line string starts here and is never closed";
            diagnostic.help.push_back("close it with the same three quotes at the start of a line of their own");
            break;
        case Scanner::StatusType::ERROR_UNTERMINATED_COMMENT:
            diagnostic.primary->message = "the comment starts here";
            diagnostic.help.push_back(
                "close it with `*/` (a `/*` inside it opens a nested comment, which needs its own)");
            break;
        case Scanner::StatusType::ERROR_MULTILINE_STRING_LAYOUT:
            diagnostic.help.push_back(
                "the text of a multi-line string starts on the line after the opening `\"\"\"`, and every line has "
                "at least the indentation of the closing `\"\"\"`, which is removed");
            break;
        case Scanner::StatusType::ERROR_UNMATCHED_BRACE:
            diagnostic.help.push_back(
                "a `}` in the text of an interpolated string is written `}}` (and a `{` is `{{`)");
            break;
        case Scanner::StatusType::ERROR_NOT_A_BYTE:
            diagnostic.primary->message = "not a byte";
            diagnostic.help.push_back(
                "a bytes literal holds ASCII characters and `\\xNN` escapes; the bytes of a text in UTF-8 are "
                "`\"...\".toBytes()`");
            break;
        case Scanner::StatusType::ERROR_INVALID_BYTE_ESCAPE:
            diagnostic.help.push_back("a byte is written `\\x00` to `\\xff`");
            break;
        case Scanner::StatusType::ERROR_INVALID_ESCAPE:
            diagnostic.help.push_back(
                "the escapes are `\\n`, `\\r`, `\\t`, `\\\\`, `\\'`, `\\\"` and `\\u{...}`; a raw string "
                "(`r\"...\"`) has none");
            break;
        default:
            break;
    }

    if (!error.help().isEmpty()) {
        diagnostic.help.push_back(toUtf8(error.help()));
    }

    return diagnostic;
}

Diagnostic ikizama::core::compiler::toDiagnostic(const ParserException& error)
{
    return error.diagnostic();
}

Diagnostic ikizama::core::compiler::toDiagnostic(const CompileException& error)
{
    auto diagnostic = make(error.code(), error.message(), error.token(), error.line());

    if (error.span().has_value()) {
        diagnostic.primary = Label::at(*error.span());
    }

    diagnostic.help = error.help();
    return diagnostic;
}

Diagnostic ikizama::core::compiler::toDiagnostic(const InternalCompilerError& error)
{
    auto diagnostic = Diagnostic::error("", error.what());

    if (error.span()) {
        diagnostic.primary = Label::at(*error.span(), "while compiling this");
    }

    diagnostic.notes.push_back("this is a bug in the Ikizama compiler, not in the program: please report it");
    diagnostic.notes.push_back("phase: " + error.phase());
    return diagnostic;
}
