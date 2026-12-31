#include <ikizama/core/compiler/matchexpr.h>

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/exprvisitor.h>
#include <ikizama/core/common/utils.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::common::utils;

constexpr ikisize_t INVALID_LINE = -1;
constexpr ikisize_t INVALID_COLUMN = -1;

namespace {

std::string literalText(const Expr& expr)
{
    if (const auto* unary = dynamic_cast<const UnaryExpr*>(&expr)) {
        // Only `-` before a number (the parser of the patterns).
        return "-" + literalText(*unary->rightExpr());
    }

    if (const auto* literal = dynamic_cast<const LiteralExpr*>(&expr)) {
        const auto& token = *literal->literal();

        if (token.type() == Token::TokenType::BYTES) {
            return bytesLiteral(token.lexeme().toString());
        }

        if (!token.written().empty()) {
            return token.written();
        }

        return token.type() == Token::TokenType::STRING ? "\"" + token.lexeme().toString() + "\""
                                                        : token.lexeme().toString();
    }

    return "?";
}

} // namespace

std::string MatchPattern::text() const
{
    const auto list = [this](const char* separator) {
        std::string result;

        for (std::size_t i = 0; i < elements.size(); ++i) {
            if (i > 0) {
                result += separator;
            }

            if (named && i < fieldNames.size()) {
                const auto field = fieldNames[i]->lexeme().toString();
                const auto& element = elements[i];
                const bool shorthand =
                    element.kind == Kind::Name && element.token && element.token->lexeme().toString() == field;
                result += shorthand ? field : field + ": " + element.text();
            }
            else {
                result += elements[i].text();
            }
        }

        return result;
    };

    switch (kind) {
        case Kind::Wildcard:
            return "_";
        case Kind::Name:
            return token ? token->lexeme().toString() : "?";
        case Kind::Binding:
            return (token ? token->lexeme().toString() : "?") + " : " + writtenType.toString();
        case Kind::Type:
            return writtenType.toString();
        case Kind::Literal:
            return literal ? literalText(*literal) : "?";
        case Kind::Variant: {
            // T35b: `Option<int>::Some(n)`, with the type arguments written.
            const auto name = writtenType.isUnresolved() ? writtenType.toString()
                              : token                    ? token->lexeme().toString()
                                                         : "?";
            return named ? name + " { " + list(", ") + " }" : name + "(" + list(", ") + ")";
        }
        case Kind::Tuple:
            return "(" + list(", ") + ")";
        case Kind::Alternatives:
            return list(" | ");
    }

    return "?";
}

bool MatchPattern::operator==(const MatchPattern& other) const
{
    if (kind != other.kind || named != other.named || !checkPtrs(token, other.token) ||
        writtenType != other.writtenType || !checkPtrs(literal, other.literal) || elements != other.elements ||
        fieldNames.size() != other.fieldNames.size()) {
        return false;
    }

    for (std::size_t i = 0; i < fieldNames.size(); ++i) {
        if (!checkPtrs(fieldNames[i], other.fieldNames[i])) {
            return false;
        }
    }

    return true;
}

MatchExpr::MatchExpr(const std::shared_ptr<Token>& keyword,
                     const std::shared_ptr<Expr>& subject,
                     std::vector<MatchArm> arms,
                     const std::shared_ptr<Token>& closingBrace)
    : Expr(Expr::Type::MATCH)
    , m_keyword(keyword)
    , m_subject(subject)
    , m_arms(std::move(arms))
    , m_closingBrace(closingBrace)
{
}

bool MatchExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& match = static_cast<const MatchExpr&>(other);

    if (!checkPtrs(m_subject, match.m_subject) || m_arms.size() != match.m_arms.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_arms.size(); ++i) {
        const auto& a = m_arms[i];
        const auto& b = match.m_arms[i];

        if (!(a.pattern == b.pattern) || !checkPtrs(a.guard, b.guard) || !checkPtrs(a.value, b.value)) {
            return false;
        }
    }

    return true;
}

bool MatchExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

Variant MatchExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t MatchExpr::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t MatchExpr::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}
