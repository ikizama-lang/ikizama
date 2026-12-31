#pragma once

#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/common/string.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

// A compile error transported by an exception, turned into a Diagnostic by toDiagnostic() (see diagnostics.h).
// code is the catalog code (docs/errors.md). The user errors are built directly as Diagnostic
// (semanticdiagnostics.h, T16d) and reported without exceptions (T16c); this class is left for the upvalue limit
// of resolve() (E0204, caught right away by the compiler). Bugs of the compiler are InternalCompilerError.
class CompileException : public std::exception
{
public:
    explicit CompileException(const char* code,
                              const std::shared_ptr<Token>& token,
                              const ::ikizama::core::common::UnicodeString& message)
        : std::exception()
        , m_code(code)
        , m_token(token)
        , m_message(message)
    {
        if (token) {
            m_line = token->line();
        }
    }

    explicit CompileException(const char* code, ikisize_t line, const ::ikizama::core::common::UnicodeString& message)
        : std::exception()
        , m_code(code)
        , m_line(line)
        , m_message(message)
    {
    }

    virtual ~CompileException() = default;

    const std::string& code() const
    {
        return m_code;
    }

    ikisize_t line() const
    {
        return m_line;
    }

    const std::shared_ptr<Token>& token() const
    {
        return m_token;
    }

    const ::ikizama::core::common::UnicodeString& message() const
    {
        return m_message;
    }

    // The source range of the error, when more precise than the token (e.g. a whole expression).
    CompileException& withSpan(const ::ikizama::core::common::Span& span)
    {
        m_span = span;
        return *this;
    }

    const std::optional<::ikizama::core::common::Span>& span() const
    {
        return m_span;
    }

    CompileException& withHelp(std::string help)
    {
        m_help.push_back(std::move(help));
        return *this;
    }

    const std::vector<std::string>& help() const
    {
        return m_help;
    }

private:
    std::string m_code;
    ikisize_t m_line = 0;
    std::shared_ptr<Token> m_token;
    ::ikizama::core::common::UnicodeString m_message;
    std::optional<::ikizama::core::common::Span> m_span;
    std::vector<std::string> m_help;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
