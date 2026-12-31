// T84: the constructs that who comes from another language writes by habit. The parser recognizes them where their tokens
// mean nothing in Ikizama (`let x` is two names in a row), says in one line what to write, with the fix, and goes on as if
// that had been written: one compilation reports them all, and the semantic model of the tools has the rest of the code.
// A word that is not reserved stays a name: `let = 2;` is an assignment.

#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/parser.h>

#include "foreignsupport.h"

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::compiler::foreign;

const std::shared_ptr<Token>& Parser::tokenAt(int32_t offset) const
{
    const auto index = static_cast<std::size_t>(std::max(0, m_current + offset));
    return index < m_tokens->size() ? (*m_tokens)[index] : m_tokens->back();
}

std::string Parser::wordAt(int32_t offset) const
{
    const auto& token = tokenAt(offset);
    return token->type() == TT::IDENTIFIER || token->type() == TT::RESERVED ? token->lexeme().toString()
                                                                            : std::string();
}

bool Parser::isWordAt(int32_t offset, std::string_view word) const
{
    // Without making a string: asked before every operator.
    const auto& token = tokenAt(offset);

    if (token->type() != TT::IDENTIFIER && token->type() != TT::RESERVED) {
        return false;
    }

    const auto& span = token->span();
    return span.end - span.start == static_cast<int32_t>(word.size()) && token->lexeme().toString() == word;
}

bool Parser::adjacentAt(int32_t offset) const
{
    return tokenAt(offset - 1)->span().end == tokenAt(offset)->span().start;
}

bool Parser::sameLineAt(int32_t offset) const
{
    return tokenAt(offset)->type() != TT::END_OF_FILE && tokenAt(offset - 1)->line() == tokenAt(offset)->line();
}

int32_t Parser::closingAt(int32_t offset) const
{
    int depth = 0;

    for (auto i = offset; tokenAt(i)->type() != TT::END_OF_FILE; ++i) {
        switch (tokenAt(i)->type()) {
            case TT::LEFT_PAREN:
            case TT::LEFT_SQUARE:
            case TT::LEFT_BRACE:
            case TT::HASH_LEFT_SQUARE:
                ++depth;
                break;
            case TT::RIGHT_PAREN:
            case TT::RIGHT_SQUARE:
            case TT::RIGHT_BRACE:
                if (--depth <= 0) {
                    return i;
                }

                break;
            default:
                break;
        }
    }

    return -1;
}

void Parser::reportForeign(Diagnostic diagnostic, const std::shared_ptr<Token>& at)
{
    if (!m_statementFailed) {
        report(ParserException(at, std::move(diagnostic)));
    }
}

// `break outer;`.
void Parser::foreignLabel()
{
    if (!check(TT::IDENTIFIER) || !sameLineAt(0)) {
        return;
    }

    const auto name = peek();
    const auto text = "@" + name->lexeme().toString();
    auto diagnostic = make(STATEMENT, "a label starts with `@`: " + quoted(text), name->span(), "a label");
    diagnostic.fixes.push_back(Fix{"write " + quoted(text), {replace(startOf(name->span()), "@")}, Safety::Safe});
    reportForeign(std::move(diagnostic), name);
    (*m_tokens)[static_cast<std::size_t>(m_current)] = labelToken(name);
}

std::shared_ptr<Stmt> Parser::emptyStatement() const
{
    return std::make_shared<BlockStmt>(std::make_shared<std::vector<std::shared_ptr<Stmt>>>(), previous());
}
