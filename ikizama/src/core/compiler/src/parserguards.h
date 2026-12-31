#pragma once

// What the files of the parser share (internal): the guards of the nesting and of the errors of a statement.
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/parserexception.h>

#include <string>
#include <utility>

namespace ikizama {
namespace core {
namespace compiler {

// Counts one level of nesting for its lifetime; throws E0104 beyond Parser::MAX_NESTING.
class Parser::NestingGuard
{
public:
    explicit NestingGuard(Parser& parser) : m_parser(parser)
    {
        if (m_parser.m_nesting >= MAX_NESTING) {
            auto diagnostic = ::ikizama::core::common::Diagnostic::error(
                "E0104", "the code is nested too deeply (more than " + std::to_string(MAX_NESTING) + " levels)");
            diagnostic.primary = ::ikizama::core::common::Label::at(m_parser.peek()->span(), "too deeply nested");
            diagnostic.help.push_back("move the inner part to a variable or a function");
            throw ParserException(m_parser.peek(), diagnostic);
        }

        ++m_parser.m_nesting;
    }

    ~NestingGuard()
    {
        --m_parser.m_nesting;
    }

    NestingGuard(const NestingGuard&) = delete;
    NestingGuard& operator=(const NestingGuard&) = delete;

private:
    Parser& m_parser;
};

// T50: the errors of one statement; the enclosing statement gets its state back at the end.
class Parser::StatementGuard
{
public:
    explicit StatementGuard(Parser& parser) : m_parser(parser), m_outer(std::exchange(parser.m_statementFailed, false))
    {
    }

    ~StatementGuard()
    {
        m_parser.m_statementFailed = m_outer;
    }

    StatementGuard(const StatementGuard&) = delete;
    StatementGuard& operator=(const StatementGuard&) = delete;

private:
    Parser& m_parser;
    bool m_outer;
};

// T84: the pattern and the guard of an arm of a `match`, up to its `=>`.
class Parser::ArmHeadGuard
{
public:
    explicit ArmHeadGuard(Parser& parser) : m_parser(parser), m_outer(std::exchange(parser.m_inArmHead, true))
    {
    }

    ~ArmHeadGuard()
    {
        m_parser.m_inArmHead = m_outer;
    }

    ArmHeadGuard(const ArmHeadGuard&) = delete;
    ArmHeadGuard& operator=(const ArmHeadGuard&) = delete;

private:
    Parser& m_parser;
    bool m_outer;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
