#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/exprutils.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/environment.h>
#include <ikizama/tests/global/printer.h>

#include <exprvisitormock.h>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;
using namespace ::ikizama::core::compiler::exprutils;

class ExprUtilsExpressionTypeTests : public TestWithParam<std::tuple<UnicodeString, std::optional<Type>>>
{
};

TEST_P(ExprUtilsExpressionTypeTests, expressionType)
{
    const auto code = std::get<0>(GetParam());
    const auto variableType = std::get<1>(GetParam());

    Scanner s(code);
    auto ret = s.scanTokens();

    ASSERT_EQ(ret.first, Scanner::StatusType::OK);

    Parser p(s.tokens());

    try {
        p.parse();

        const auto& statements = p.statements();
        const auto& errors = p.errors();

        ASSERT_TRUE(errors.empty());
        ASSERT_TRUE(!!statements);
        ASSERT_EQ(statements->size(), 1);
        ASSERT_TRUE(!!statements->front());
        ASSERT_EQ(statements->front()->type(), Stmt::Type::Expression);

        auto stmt = dynamic_cast<ExpressionStmt*>(statements->front().get());

        ASSERT_TRUE(!!stmt);

        auto env = std::make_shared<::ikizama::core::compiler::Environment>();
        std::ignore = env->define(Symbol::Kind::Variable,
                                  std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("varNone")),
                                  Type(VariableType::None),
                                  0);
        std::ignore = env->define(Symbol::Kind::Variable,
                                  std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("varBool")),
                                  Type(VariableType::Bool),
                                  0);
        std::ignore = env->define(Symbol::Kind::Variable,
                                  std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("varInt")),
                                  Type(VariableType::Int),
                                  0);
        std::ignore = env->define(Symbol::Kind::Variable,
                                  std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("varReal")),
                                  Type(VariableType::Real),
                                  0);
        std::ignore =
            env->define(Symbol::Kind::Variable,
                        std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("varString")),
                        Type(VariableType::String),
                        0);
        std::ignore =
            env->define(Symbol::Kind::Variable,
                        std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("varFunction")),
                        Type::function({}, Type(VariableType::Int)),
                        0);

        auto currentContext = std::make_shared<FunctionContext>();

        auto type = expressionType(*stmt->expr(), env, currentContext);

        ASSERT_EQ(type.has_value(), variableType.has_value());
        EXPECT_EQ(type, variableType);
    } catch (...) {
        EXPECT_TRUE(false);
    }
}

INSTANTIATE_TEST_SUITE_P(CodeSuiteExpressionsStatement,
                         ExprUtilsExpressionTypeTests,
                         Values(std::make_tuple("varBool + varString + 10.0;", Type(VariableType::String)),
                                std::make_tuple("0;", Type(VariableType::Int)),
                                std::make_tuple("1;", Type(VariableType::Int)),
                                std::make_tuple("10 * 1;", Type(VariableType::Int)),
                                std::make_tuple("10 * 1.0;", std::nullopt),
                                std::make_tuple("10 - varNone;", std::nullopt),
                                std::make_tuple("10 / varBool;", std::nullopt),
                                std::make_tuple("10 * varInt;", Type(VariableType::Int)),
                                std::make_tuple("10 - varReal;", std::nullopt),
                                std::make_tuple("10 + varString;", Type(VariableType::String)),
                                std::make_tuple("!varNone;", std::nullopt),
                                std::make_tuple("!varBool;", Type(VariableType::Bool)),
                                std::make_tuple("!varInt;", std::nullopt),
                                std::make_tuple("!varReal;", std::nullopt),
                                std::make_tuple("-varBool;", std::nullopt),
                                std::make_tuple("varInt == varReal;", std::nullopt),
                                std::make_tuple("varBool != varNone;", std::nullopt),
                                std::make_tuple("varBool == varNone;", std::nullopt),
                                std::make_tuple("varBool > varString;", std::nullopt),
                                std::make_tuple("varInt < varReal;", std::nullopt),
                                std::make_tuple("varString >= varString;", Type(VariableType::Bool)),
                                std::make_tuple("varBool <= varReal;", std::nullopt),
                                std::make_tuple("varInt == varReal;", std::nullopt),
                                std::make_tuple("varString == varString;", Type(VariableType::Bool)),
                                std::make_tuple("varInt == varInt;", Type(VariableType::Bool)),
                                std::make_tuple("varInt != varInt;", Type(VariableType::Bool)),
                                std::make_tuple("varReal == varReal;", Type(VariableType::Bool)),
                                std::make_tuple("varReal != varReal;", Type(VariableType::Bool)),
                                std::make_tuple("varReal != varReal;", Type(VariableType::Bool)),
                                std::make_tuple("varBool == varBool;", Type(VariableType::Bool)),
                                std::make_tuple("varBool != varBool;", Type(VariableType::Bool)),
                                std::make_tuple("varString == varString;", Type(VariableType::Bool)),
                                std::make_tuple("varString != varString;", Type(VariableType::Bool)),
                                std::make_tuple("unknownFunc();", std::nullopt)));

class ExprUtilsExpressionTypeFunctionCallTests
    : public TestWithParam<std::tuple<UnicodeString, Type, std::optional<Type>>>
{
};

TEST_P(ExprUtilsExpressionTypeFunctionCallTests, expressionTypeFunctionCall)
{
    const auto code = std::get<0>(GetParam());
    const auto fnReturnType = std::get<1>(GetParam());
    const auto expected = std::get<2>(GetParam());

    Scanner s(code);
    auto ret = s.scanTokens();

    ASSERT_EQ(ret.first, Scanner::StatusType::OK);

    Parser p(s.tokens());

    try {
        p.parse();

        const auto& statements = p.statements();
        const auto& errors = p.errors();

        ASSERT_TRUE(errors.empty());
        ASSERT_TRUE(!!statements);
        ASSERT_EQ(statements->size(), 1);
        ASSERT_TRUE(!!statements->front());
        ASSERT_EQ(statements->front()->type(), Stmt::Type::Expression);

        auto stmt = dynamic_cast<ExpressionStmt*>(statements->front().get());

        ASSERT_TRUE(!!stmt);

        auto env = std::make_shared<::ikizama::core::compiler::Environment>();
        std::ignore = env->define(Symbol::Kind::Function,
                                  std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("myFunc")),
                                  Type::function({}, fnReturnType),
                                  0);

        auto currentContext = std::make_shared<FunctionContext>();

        auto type = expressionType(*stmt->expr(), env, currentContext);

        ASSERT_EQ(type.has_value(), expected.has_value());
        EXPECT_EQ(type, expected);
    } catch (...) {
        EXPECT_TRUE(false);
    }
}

INSTANTIATE_TEST_SUITE_P(CodeSuiteFunctionCall,
                         ExprUtilsExpressionTypeFunctionCallTests,
                         Values(std::make_tuple("myFunc();", Type(VariableType::Int), Type(VariableType::Int)),
                                std::make_tuple("myFunc();", Type(VariableType::Bool), Type(VariableType::Bool)),
                                std::make_tuple("myFunc();", Type(VariableType::Real), Type(VariableType::Real)),
                                std::make_tuple("myFunc();", Type(VariableType::String), Type(VariableType::String)),
                                std::make_tuple("myFunc();",
                                                Type::function({}, Type(VariableType::Int)),
                                                Type::function({}, Type(VariableType::Int))),
                                std::make_tuple("myFunc();", Type(VariableType::None), Type(VariableType::None))));
