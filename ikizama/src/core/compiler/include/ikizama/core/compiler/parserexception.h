#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/string.h>

#include <memory>
#include <optional>
#include <string>

namespace ikizama {
namespace core {
namespace compiler {

// Code of the syntax errors that have no more specific code (docs/errors.md).
constexpr const char* SYNTAX_ERROR_CODE = "E0100";

// A syntax error. It carries the complete diagnostic (labels, help) built by the parser; the token is the
// one where the error was detected.
class ParserException : public std::exception
{
public:
    explicit ParserException(const std::shared_ptr<Token>& token,
                             const ::ikizama::core::common::UnicodeString& message,
                             const char* code = SYNTAX_ERROR_CODE)
        : std::exception()
        , m_token(token)
    {
        std::string text;
        message.toUTF8String(text);
        m_diagnostic = ::ikizama::core::common::Diagnostic::error(code, text);

        if (token) {
            m_diagnostic.primary = ::ikizama::core::common::Label::at(token->span());
        }
    }

    explicit ParserException(const std::shared_ptr<Token>& token, ::ikizama::core::common::Diagnostic diagnostic)
        : std::exception()
        , m_token(token)
        , m_diagnostic(std::move(diagnostic))
    {
    }

    virtual ~ParserException() = default;

    const std::string& code() const
    {
        return m_diagnostic.code;
    }

    const std::shared_ptr<Token>& token() const
    {
        return m_token;
    }

    ::ikizama::core::common::UnicodeString message() const
    {
        return ::ikizama::core::common::UnicodeString::fromUTF8(m_diagnostic.message);
    }

    const ::ikizama::core::common::Diagnostic& diagnostic() const
    {
        return m_diagnostic;
    }

private:
    std::shared_ptr<Token> m_token;
    ::ikizama::core::common::Diagnostic m_diagnostic;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
