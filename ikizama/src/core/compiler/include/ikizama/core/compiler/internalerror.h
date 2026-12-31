#pragma once

#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/source.h>

#include <exception>
#include <memory>
#include <optional>
#include <string>

namespace ikizama {
namespace core {
namespace compiler {

// A bug of the compiler (T16e): an invariant of the implementation does not hold. It is never caused by the
// program being compiled, whose errors are diagnostics with a catalog code (docs/errors.md). It stops the
// compilation and propagates to the caller of Parser::parse() or Compiler::compile(), which turns it into a
// diagnostic with toDiagnostic() (diagnostics.h): "internal compiler error: ...", with the phase and a request
// to report the bug.
class InternalCompilerError : public std::exception
{
public:
    // phase: "parser", "type checking", "code generation", ... Positioned on token when there is one.
    InternalCompilerError(std::string phase, std::string message, const std::shared_ptr<Token>& token = nullptr)
        : m_phase(std::move(phase))
        , m_message(std::move(message))
        , m_what("internal compiler error: " + m_message)
    {
        if (token) {
            m_span = token->span();
            m_line = token->line();
        }
    }

    [[nodiscard]] const char* what() const noexcept override
    {
        return m_what.c_str();
    }

    [[nodiscard]] const std::string& phase() const
    {
        return m_phase;
    }

    [[nodiscard]] const std::string& message() const
    {
        return m_message;
    }

    [[nodiscard]] const std::optional<::ikizama::core::common::Span>& span() const
    {
        return m_span;
    }

    // 0-based line of the token, when there is one.
    [[nodiscard]] const std::optional<ikisize_t>& line() const
    {
        return m_line;
    }

private:
    std::string m_phase;
    std::string m_message;
    std::string m_what;
    std::optional<::ikizama::core::common::Span> m_span;
    std::optional<ikisize_t> m_line;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
