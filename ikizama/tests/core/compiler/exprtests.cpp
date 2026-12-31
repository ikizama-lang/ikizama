#include <ikizama/core/compiler/expr.h>
#include <ikizama/tests/global/printer.h>

#include <exprvisitormock.h>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

constexpr ikisize_t INVALID_LINE = -1;
constexpr ikisize_t INVALID_COLUMN = -1;

class ExprTests : public Test
{
public:
    ExprVisitorMock exprVisitorMock;

    [[nodiscard]] std::shared_ptr<Expr> testExpr0() const
    {
        return std::make_shared<LiteralExpr>(testToken0());
    }

    [[nodiscard]] std::shared_ptr<Expr> testExpr1() const
    {
        return std::make_shared<LiteralExpr>(testToken1());
    }

    [[nodiscard]] std::shared_ptr<Expr> testExpr2() const
    {
        return std::make_shared<LiteralExpr>(testToken2());
    }

    [[nodiscard]] std::shared_ptr<Expr> testExpr3() const
    {
        return std::make_shared<LiteralExpr>(testToken3());
    }

    [[nodiscard]] std::shared_ptr<Token> testToken0() const
    {
        return std::make_shared<Token>(Token::TokenType::AND, 1, 2, 3);
    }

    [[nodiscard]] std::shared_ptr<Token> testToken1() const
    {
        return std::make_shared<Token>(Token::TokenType::OR, 4, 5, 6);
    }

    [[nodiscard]] std::shared_ptr<Token> testToken2() const
    {
        return std::make_shared<Token>(Token::TokenType::OR, 7, 8, 9);
    }

    [[nodiscard]] std::shared_ptr<Token> testToken3() const
    {
        return std::make_shared<Token>(Token::TokenType::OR, 10, 11, 12);
    }

    [[nodiscard]] CallExpr::ArgumentsPtrType testCallArguments0() const
    {
        auto v = std::make_shared<CallExpr::ArgumentsType>();
        v->push_back(testExpr0());
        v->push_back(testExpr1());
        return v;
    }

    [[nodiscard]] CallExpr::ArgumentsPtrType testCallArguments1() const
    {
        auto v = std::make_shared<CallExpr::ArgumentsType>();
        v->push_back(testExpr2());
        v->push_back(testExpr3());
        return v;
    }
};

TEST_F(ExprTests, testBinaryExprCompareOperator)
{
    BinaryExpr expr0(testExpr0(), testExpr1(), testToken0());
    BinaryExpr expr1(testExpr0(), testExpr1(), testToken0());
    BinaryExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = BinaryExpr(testExpr0(), testExpr1(), testToken0());
    expr1 = BinaryExpr(testExpr0(), testExpr1(), testToken1());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());
    EXPECT_EQ(expr1.line(), testToken1()->line());
    EXPECT_EQ(expr1.column(), testToken1()->column());

    expr0 = BinaryExpr(testExpr0(), testExpr1(), testToken0());
    expr1 = BinaryExpr(testExpr0(), testExpr0(), testToken0());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));

    expr0 = BinaryExpr(testExpr0(), testExpr1(), testToken0());
    expr1 = BinaryExpr(testExpr1(), testExpr1(), testToken0());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));
}

TEST_F(ExprTests, testBinaryExprCompareOperatorWithNullptr)
{
    BinaryExpr expr0(nullptr, nullptr, nullptr);
    BinaryExpr expr1(nullptr, nullptr, nullptr);
    BinaryExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);

    expr0 = BinaryExpr(nullptr, testExpr1(), testToken0());
    expr1 = BinaryExpr(nullptr, testExpr1(), testToken0());
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = BinaryExpr(testExpr0(), nullptr, testToken0());
    expr1 = BinaryExpr(testExpr0(), nullptr, testToken0());
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = BinaryExpr(testExpr0(), testExpr1(), nullptr);
    expr1 = BinaryExpr(testExpr0(), testExpr1(), nullptr);
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testBinaryExpr)
{
    std::shared_ptr<Expr> leftExpr = testExpr0();
    std::shared_ptr<Expr> rightExpr = testExpr1();
    std::shared_ptr<Token> operatorToken = testToken0();

    BinaryExpr expr(leftExpr, rightExpr, operatorToken);

    EXPECT_EQ(expr.type(), Expr::Type::BINARY);
    EXPECT_EQ(expr.leftExpr(), leftExpr);
    EXPECT_EQ(expr.rightExpr(), rightExpr);
    EXPECT_EQ(expr.operatorToken(), operatorToken);
    EXPECT_EQ(expr.line(), operatorToken->line());
    EXPECT_EQ(expr.column(), operatorToken->column());
}

TEST_F(ExprTests, testBinaryExprVisitor)
{
    BinaryExpr expr(testExpr0(), testExpr1(), testToken0());

    EXPECT_CALL(exprVisitorMock, visit(expr)).Times(1);

    std::ignore = expr.accept(exprVisitorMock);
}

TEST_F(ExprTests, testGroupingExprCompareOperator)
{
    GroupingExpr expr0(testExpr0());
    GroupingExpr expr1(testExpr0());
    GroupingExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testExpr0()->line());
    EXPECT_EQ(expr0.column(), testExpr0()->column());

    expr0 = GroupingExpr(testExpr0());
    expr1 = GroupingExpr(testExpr1());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));
}

TEST_F(ExprTests, testGroupingExprCompareOperatorWithNullptr)
{
    GroupingExpr expr0(nullptr);
    GroupingExpr expr1(nullptr);
    GroupingExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testGroupingExpr)
{
    std::shared_ptr<Expr> exprValue = testExpr0();

    GroupingExpr expr(exprValue);

    EXPECT_EQ(expr.type(), Expr::Type::GROUPING);
    EXPECT_EQ(expr.expr(), exprValue);
    EXPECT_EQ(expr.line(), exprValue->line());
    EXPECT_EQ(expr.column(), exprValue->column());
}

TEST_F(ExprTests, testGroupingExprVisitor)
{
    GroupingExpr expr(testExpr0());

    EXPECT_CALL(exprVisitorMock, visit(expr)).Times(1);

    std::ignore = expr.accept(exprVisitorMock);
}

TEST_F(ExprTests, testLiteralExprCompareOperator)
{
    LiteralExpr expr0(testToken0());
    LiteralExpr expr1(testToken0());
    LiteralExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = LiteralExpr(testToken0());
    expr1 = LiteralExpr(testToken1());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));
}

TEST_F(ExprTests, testLiteralExprCompareOperatorWithNullptr)
{
    LiteralExpr expr0(nullptr);
    LiteralExpr expr1(nullptr);
    LiteralExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testLiteralExpr)
{
    std::shared_ptr<Token> token;

    LiteralExpr expr(token);

    EXPECT_EQ(expr.type(), Expr::Type::LITERAL);
    EXPECT_EQ(expr.literal(), token);
    EXPECT_EQ(expr.line(), INVALID_LINE);
    EXPECT_EQ(expr.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testLiteralExprVisitor)
{
    LiteralExpr expr(testToken0());

    EXPECT_CALL(exprVisitorMock, visit(expr)).Times(1);

    std::ignore = expr.accept(exprVisitorMock);
}

TEST_F(ExprTests, testUnaryExprCompareOperator)
{
    UnaryExpr expr0(testExpr0(), testToken0());
    UnaryExpr expr1(testExpr0(), testToken0());
    UnaryExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = UnaryExpr(testExpr0(), testToken0());
    expr1 = UnaryExpr(testExpr1(), testToken0());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));

    expr0 = UnaryExpr(testExpr0(), testToken0());
    expr1 = UnaryExpr(testExpr0(), testToken1());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));
}

TEST_F(ExprTests, testUnaryExprCompareOperatorWithNullptr)
{
    UnaryExpr expr0(nullptr, nullptr);
    UnaryExpr expr1(nullptr, nullptr);
    UnaryExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);

    expr0 = UnaryExpr(nullptr, testToken0());
    expr1 = UnaryExpr(nullptr, testToken0());
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = UnaryExpr(testExpr0(), nullptr);
    expr1 = UnaryExpr(testExpr0(), nullptr);
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testUnaryExpr)
{
    std::shared_ptr<Expr> rightExpr = testExpr1();
    std::shared_ptr<Token> operatorToken;

    UnaryExpr expr(rightExpr, operatorToken);

    EXPECT_EQ(expr.type(), Expr::Type::UNARY);
    EXPECT_EQ(expr.rightExpr(), rightExpr);
    EXPECT_EQ(expr.operatorToken(), operatorToken);
    EXPECT_EQ(expr.line(), INVALID_LINE);
    EXPECT_EQ(expr.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testUnaryExprVisitor)
{
    UnaryExpr expr(testExpr0(), testToken0());

    EXPECT_CALL(exprVisitorMock, visit(expr)).Times(1);

    std::ignore = expr.accept(exprVisitorMock);
}

TEST_F(ExprTests, testVariableExprCompareOperator)
{
    VariableExpr expr0(testToken0());
    VariableExpr expr1(testToken0());
    VariableExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = VariableExpr(testToken0());
    expr1 = VariableExpr(testToken1());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));
}

TEST_F(ExprTests, testVariableExprCompareOperatorWithNullptr)
{
    VariableExpr expr0(nullptr);
    VariableExpr expr1(nullptr);
    VariableExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testVariableExpr)
{
    std::shared_ptr<Token> token;

    VariableExpr expr(token);

    EXPECT_EQ(expr.type(), Expr::Type::VARIABLE);
    EXPECT_EQ(expr.name(), token);
    EXPECT_EQ(expr.line(), INVALID_LINE);
    EXPECT_EQ(expr.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testVariableExprVisitor)
{
    VariableExpr expr(testToken0());

    EXPECT_CALL(exprVisitorMock, visit(expr)).Times(1);

    std::ignore = expr.accept(exprVisitorMock);
}

TEST_F(ExprTests, testAssignmentExprCompareOperator)
{
    AssignmentExpr expr0(testExpr0(), testToken0());
    AssignmentExpr expr1(testExpr0(), testToken0());
    AssignmentExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = AssignmentExpr(testExpr0(), testToken0());
    expr1 = AssignmentExpr(testExpr1(), testToken0());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));

    expr0 = AssignmentExpr(testExpr0(), testToken0());
    expr1 = AssignmentExpr(testExpr0(), testToken1());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));
}

TEST_F(ExprTests, testAssignmentExprCompareOperatorWithNullptr)
{
    AssignmentExpr expr0(nullptr, nullptr);
    AssignmentExpr expr1(nullptr, nullptr);
    AssignmentExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);

    expr0 = AssignmentExpr(nullptr, testToken0());
    expr1 = AssignmentExpr(nullptr, testToken0());
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = AssignmentExpr(testExpr0(), nullptr);
    expr1 = AssignmentExpr(testExpr0(), nullptr);
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testAssignmentExpr)
{
    std::shared_ptr<Expr> rightExpr = testExpr1();
    std::shared_ptr<Token> operatorToken;

    AssignmentExpr expr(rightExpr, operatorToken);

    EXPECT_EQ(expr.type(), Expr::Type::ASSIGNMENT);
    EXPECT_EQ(expr.value(), rightExpr);
    EXPECT_EQ(expr.name(), operatorToken);
    EXPECT_EQ(expr.line(), INVALID_LINE);
    EXPECT_EQ(expr.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testAssignmentExprVisitor)
{
    AssignmentExpr expr(testExpr0(), testToken0());

    EXPECT_CALL(exprVisitorMock, visit(expr)).Times(1);

    std::ignore = expr.accept(exprVisitorMock);
}

TEST_F(ExprTests, testLogicalExprCompareOperator)
{
    LogicalExpr expr0(testExpr0(), testExpr1(), testToken0());
    LogicalExpr expr1(testExpr0(), testExpr1(), testToken0());
    LogicalExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = LogicalExpr(testExpr0(), testExpr1(), testToken0());
    expr1 = LogicalExpr(testExpr0(), testExpr1(), testToken1());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());
    EXPECT_EQ(expr1.line(), testToken1()->line());
    EXPECT_EQ(expr1.column(), testToken1()->column());

    expr0 = LogicalExpr(testExpr0(), testExpr1(), testToken0());
    expr1 = LogicalExpr(testExpr0(), testExpr0(), testToken0());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));

    expr0 = LogicalExpr(testExpr0(), testExpr1(), testToken0());
    expr1 = LogicalExpr(testExpr1(), testExpr1(), testToken0());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));
}

TEST_F(ExprTests, testLogicalExprCompareOperatorWithNullptr)
{
    LogicalExpr expr0(nullptr, nullptr, nullptr);
    LogicalExpr expr1(nullptr, nullptr, nullptr);
    LogicalExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);

    expr0 = LogicalExpr(nullptr, testExpr1(), testToken0());
    expr1 = LogicalExpr(nullptr, testExpr1(), testToken0());
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = LogicalExpr(testExpr0(), nullptr, testToken0());
    expr1 = LogicalExpr(testExpr0(), nullptr, testToken0());
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = LogicalExpr(testExpr0(), testExpr1(), nullptr);
    expr1 = LogicalExpr(testExpr0(), testExpr1(), nullptr);
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);
}

TEST_F(ExprTests, testLogicalExpr)
{
    std::shared_ptr<Expr> leftExpr = testExpr0();
    std::shared_ptr<Expr> rightExpr = testExpr1();
    std::shared_ptr<Token> operatorToken = testToken0();

    LogicalExpr expr(leftExpr, rightExpr, operatorToken);

    EXPECT_EQ(expr.type(), Expr::Type::LOGICAL);
    EXPECT_EQ(expr.leftExpr(), leftExpr);
    EXPECT_EQ(expr.rightExpr(), rightExpr);
    EXPECT_EQ(expr.operatorToken(), operatorToken);
    EXPECT_EQ(expr.line(), operatorToken->line());
    EXPECT_EQ(expr.column(), operatorToken->column());
}

TEST_F(ExprTests, testLogicalExprVisitor)
{
    LogicalExpr expr(testExpr0(), testExpr1(), testToken0());

    EXPECT_CALL(exprVisitorMock, visit(expr)).Times(1);

    std::ignore = expr.accept(exprVisitorMock);
}

TEST_F(ExprTests, testCallExprCompareOperator)
{
    CallExpr expr0(testExpr0(), testToken0(), testCallArguments0());
    CallExpr expr1(testExpr0(), testToken0(), testCallArguments0());
    CallExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = CallExpr(testExpr0(), testToken0(), testCallArguments0());
    expr1 = CallExpr(testExpr0(), testToken0(), testCallArguments1());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());
    EXPECT_EQ(expr1.line(), testToken0()->line());
    EXPECT_EQ(expr1.column(), testToken0()->column());

    expr0 = CallExpr(testExpr0(), testToken0(), testCallArguments0());
    expr1 = CallExpr(testExpr0(), testToken1(), testCallArguments0());

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());
    EXPECT_EQ(expr1.line(), testToken1()->line());
    EXPECT_EQ(expr1.column(), testToken1()->column());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));

    expr0 = CallExpr(testExpr0(), testToken0(), testCallArguments0());
    expr1 = CallExpr(testExpr1(), testToken0(), testCallArguments0());

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());
    EXPECT_EQ(expr1.line(), testToken0()->line());
    EXPECT_EQ(expr1.column(), testToken0()->column());

    EXPECT_NE(expr0, expr1);
    EXPECT_NE(static_cast<const Expr&>(expr0), static_cast<const Expr&>(expr1));
}

TEST_F(ExprTests, testCallExprCompareOperatorWithNullptr)
{
    CallExpr expr0(nullptr, nullptr, nullptr);
    CallExpr expr1(nullptr, nullptr, nullptr);
    CallExpr expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);

    expr0 = CallExpr(nullptr, testToken0(), testCallArguments0());
    expr1 = CallExpr(nullptr, testToken0(), testCallArguments0());
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());

    expr0 = CallExpr(testExpr0(), nullptr, testCallArguments0());
    expr1 = CallExpr(testExpr0(), nullptr, testCallArguments0());
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), INVALID_LINE);
    EXPECT_EQ(expr0.column(), INVALID_COLUMN);

    expr0 = CallExpr(testExpr0(), testToken0(), nullptr);
    expr1 = CallExpr(testExpr0(), testToken0(), nullptr);
    expr2 = expr0;

    EXPECT_EQ(expr0, expr1);
    EXPECT_EQ(expr0, expr2);
    EXPECT_EQ(expr1, expr2);

    EXPECT_EQ(expr0.line(), testToken0()->line());
    EXPECT_EQ(expr0.column(), testToken0()->column());
}

TEST_F(ExprTests, testCallExpr)
{
    std::shared_ptr<Expr> callee = testExpr0();
    std::shared_ptr<Token> paren = testToken0();
    CallExpr::ArgumentsPtrType arguments = testCallArguments0();

    CallExpr expr(callee, paren, arguments);

    EXPECT_EQ(expr.type(), Expr::Type::CALL);
    EXPECT_EQ(expr.callee(), callee);
    EXPECT_EQ(expr.paren(), paren);
    EXPECT_EQ(expr.arguments(), arguments);
    EXPECT_EQ(expr.line(), paren->line());
    EXPECT_EQ(expr.column(), paren->column());
}

TEST_F(ExprTests, testCallExprVisitor)
{
    CallExpr expr(testExpr0(), testToken0(), testCallArguments0());

    EXPECT_CALL(exprVisitorMock, visit(expr)).Times(1);

    std::ignore = expr.accept(exprVisitorMock);
}
