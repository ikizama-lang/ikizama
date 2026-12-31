#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/tests/global/printer.h>

#include <stmtvisitormock.h>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

constexpr ikisize_t INVALID_LINE = -1;
constexpr ikisize_t INVALID_COLUMN = -1;

class StmtTests : public Test
{
public:
    StmtVisitorMock stmtVisitorMock;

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

    [[nodiscard]] std::shared_ptr<ExpressionStmt> testStmt0() const
    {
        return std::make_shared<ExpressionStmt>(testExpr0());
    }

    [[nodiscard]] std::shared_ptr<ExpressionStmt> testStmt1() const
    {
        return std::make_shared<ExpressionStmt>(testExpr1());
    }

    [[nodiscard]] std::shared_ptr<ExpressionStmt> testStmt2() const
    {
        return std::make_shared<ExpressionStmt>(testExpr2());
    }

    [[nodiscard]] std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> testStatements0() const
    {
        auto v = std::make_shared<std::vector<std::shared_ptr<Stmt>>>();
        v->push_back(testStmt0());
        v->push_back(testStmt1());
        return v;
    }

    [[nodiscard]] std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> testStatements1() const
    {
        auto v = std::make_shared<std::vector<std::shared_ptr<Stmt>>>();
        v->push_back(testStmt1());
        v->push_back(testStmt0());
        return v;
    }

    [[nodiscard]] IfStmt::IfBranchesPtrType testIfBranches0() const
    {
        auto v = std::make_shared<IfStmt::IfBranchesType>();
        v->push_back(std::make_pair(testExpr0(), testStmt0()));
        v->push_back(std::make_pair(testExpr1(), testStmt1()));
        return v;
    }

    [[nodiscard]] IfStmt::IfBranchesPtrType testIfBranches1() const
    {
        auto v = std::make_shared<IfStmt::IfBranchesType>();
        v->push_back(std::make_pair(testExpr1(), testStmt1()));
        v->push_back(std::make_pair(testExpr0(), testStmt0()));
        return v;
    }

    [[nodiscard]] IfStmt::ElseBranchPtrType testElseBranch0() const
    {
        return testStmt0();
    }

    [[nodiscard]] IfStmt::ElseBranchPtrType testElseBranch1() const
    {
        return testStmt1();
    }
};

TEST_F(StmtTests, testExpressionStmtCompareOperator)
{
    ExpressionStmt stmt0(testExpr0());
    ExpressionStmt stmt1(testExpr0());
    ExpressionStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr0()->line());
    EXPECT_EQ(stmt1.column(), testExpr0()->column());
    EXPECT_EQ(stmt2.line(), testExpr0()->line());
    EXPECT_EQ(stmt2.column(), testExpr0()->column());

    stmt0 = ExpressionStmt(testExpr0());
    stmt1 = ExpressionStmt(testExpr1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr1()->line());
    EXPECT_EQ(stmt1.column(), testExpr1()->column());
}

TEST_F(StmtTests, testExpressionStmtCompareOperatorWithNullptr)
{
    ExpressionStmt stmt0(nullptr);
    ExpressionStmt stmt1(nullptr);
    ExpressionStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), INVALID_LINE);
    EXPECT_EQ(stmt1.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt2.line(), INVALID_LINE);
    EXPECT_EQ(stmt2.column(), INVALID_COLUMN);

    stmt0 = ExpressionStmt(nullptr);
    stmt1 = ExpressionStmt(testExpr1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), testExpr1()->line());
    EXPECT_EQ(stmt1.column(), testExpr1()->column());
}

TEST_F(StmtTests, testExpressionStmt)
{
    std::shared_ptr<Expr> expr = testExpr0();

    ExpressionStmt stmt(expr);

    EXPECT_EQ(stmt.type(), Stmt::Type::Expression);
    EXPECT_EQ(stmt.expr(), expr);
    EXPECT_EQ(stmt.line(), testExpr0()->line());
    EXPECT_EQ(stmt.column(), testExpr0()->column());
}

TEST_F(StmtTests, testExpressionStmtVisitor)
{
    ExpressionStmt stmt(testExpr0());

    EXPECT_CALL(stmtVisitorMock, visit(stmt)).Times(1);

    std::ignore = stmt.accept(stmtVisitorMock);
}

TEST_F(StmtTests, testFunDeclarationStmtCompareOperator)
{
    const auto parameters = [this](VariableType type) {
        auto result = std::make_shared<FunDeclarationStmt::ParametersListType>();
        result->emplace_back(testToken1(), Type(type));
        return result;
    };
    const FunDeclarationStmt stmt(testToken0(), parameters(VariableType::Int), Type(VariableType::Int), testStmt0());
    const FunDeclarationStmt same(testToken0(), parameters(VariableType::Int), Type(VariableType::Int), testStmt0());
    const FunDeclarationStmt name(testToken1(), parameters(VariableType::Int), Type(VariableType::Int), testStmt0());
    const FunDeclarationStmt parameter(
        testToken0(), parameters(VariableType::Real), Type(VariableType::Int), testStmt0());
    const FunDeclarationStmt result(testToken0(), parameters(VariableType::Int), Type(VariableType::Real), testStmt0());
    const FunDeclarationStmt body(testToken0(), parameters(VariableType::Int), Type(VariableType::Int), testStmt1());

    EXPECT_TRUE(stmt == same);
    EXPECT_FALSE(stmt != same);

    for (const auto* other : {&name, &parameter, &result, &body}) {
        EXPECT_FALSE(stmt == *other);
        EXPECT_TRUE(stmt != *other);
    }
}

TEST_F(StmtTests, testFunDeclarationStmtVisitor)
{
    FunDeclarationStmt stmt(testToken0(),
                            std::make_shared<FunDeclarationStmt::ParametersListType>(),
                            Type(VariableType::None),
                            testStmt0());

    EXPECT_CALL(stmtVisitorMock, visit(stmt)).Times(1);

    std::ignore = stmt.accept(stmtVisitorMock);
}

TEST_F(StmtTests, testVarDeclarationStmtCompareOperator)
{
    VarDeclarationStmt stmt0(testToken0(), Type(VariableType::Int), testExpr0());
    VarDeclarationStmt stmt1(testToken0(), Type(VariableType::Int), testExpr0());
    VarDeclarationStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testToken0()->line());
    EXPECT_EQ(stmt0.column(), testToken0()->column());
    EXPECT_EQ(stmt1.line(), testToken0()->line());
    EXPECT_EQ(stmt1.column(), testToken0()->column());
    EXPECT_EQ(stmt2.line(), testToken0()->line());
    EXPECT_EQ(stmt2.column(), testToken0()->column());

    stmt0 = VarDeclarationStmt(testToken0(), Type(VariableType::Int), testExpr0());
    stmt1 = VarDeclarationStmt(testToken0(), Type(VariableType::Int), testExpr1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testToken0()->line());
    EXPECT_EQ(stmt0.column(), testToken0()->column());
    EXPECT_EQ(stmt1.line(), testToken0()->line());
    EXPECT_EQ(stmt1.column(), testToken0()->column());

    stmt0 = VarDeclarationStmt(testToken0(), Type(VariableType::Int), testExpr0());
    stmt1 = VarDeclarationStmt(testToken1(), Type(VariableType::Int), testExpr0());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testToken0()->line());
    EXPECT_EQ(stmt0.column(), testToken0()->column());
    EXPECT_EQ(stmt1.line(), testToken1()->line());
    EXPECT_EQ(stmt1.column(), testToken1()->column());
}

TEST_F(StmtTests, testVarDeclarationStmtCompareOperatorWithNullptr)
{
    VarDeclarationStmt stmt0(nullptr, Type(VariableType::Int), testExpr0());
    VarDeclarationStmt stmt1(nullptr, Type(VariableType::Int), testExpr0());
    VarDeclarationStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), INVALID_LINE);
    EXPECT_EQ(stmt1.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt2.line(), INVALID_LINE);
    EXPECT_EQ(stmt2.column(), INVALID_COLUMN);

    stmt0 = VarDeclarationStmt(nullptr, Type(VariableType::Int), testExpr0());
    stmt1 = VarDeclarationStmt(nullptr, Type(VariableType::Int), testExpr1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), INVALID_LINE);
    EXPECT_EQ(stmt1.column(), INVALID_COLUMN);

    stmt0 = VarDeclarationStmt(testToken0(), Type(VariableType::Int), nullptr);
    stmt1 = VarDeclarationStmt(testToken1(), Type(VariableType::Int), nullptr);

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testToken0()->line());
    EXPECT_EQ(stmt0.column(), testToken0()->column());
    EXPECT_EQ(stmt1.line(), testToken1()->line());
    EXPECT_EQ(stmt1.column(), testToken1()->column());
}

TEST_F(StmtTests, testVarDeclarationStmt)
{
    std::shared_ptr<Token> token = testToken0();
    std::shared_ptr<Expr> expr = testExpr0();

    VarDeclarationStmt stmt(token, Type(VariableType::Real), expr);

    EXPECT_EQ(stmt.type(), Stmt::Type::VarDeclaration);
    EXPECT_EQ(stmt.name(), token);
    EXPECT_EQ(stmt.variableType().kind(), VariableType::Real);
    EXPECT_EQ(stmt.expr(), expr);
    EXPECT_EQ(stmt.line(), testToken0()->line());
    EXPECT_EQ(stmt.column(), testToken0()->column());
}

TEST_F(StmtTests, testVarDeclarationStmtVisitor)
{
    VarDeclarationStmt stmt(testToken0(), Type(VariableType::Int), testExpr0());

    EXPECT_CALL(stmtVisitorMock, visit(stmt)).Times(1);

    std::ignore = stmt.accept(stmtVisitorMock);
}

// T27: `use a::b (as c)?;`.
TEST_F(StmtTests, testUseStmt)
{
    const auto keyword = std::make_shared<Token>(Token::TokenType::USE, 0, 0, 0, Variant(), Span{0, 3});
    const auto path =
        std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 4, 4, Variant(RawString("io::println")), Span{4, 15});
    const auto alias =
        std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 19, 19, Variant(RawString("say")), Span{19, 22});

    UseStmt plain(keyword, path, nullptr);
    EXPECT_EQ(plain.type(), Stmt::Type::Use);
    EXPECT_EQ(plain.path(), path);
    EXPECT_EQ(plain.alias(), nullptr);
    // The declared name is the last part of the path, with its span.
    EXPECT_EQ(plain.name()->lexeme().toString(), "println");
    EXPECT_EQ(plain.name()->span().start, 8);
    EXPECT_EQ(plain.name()->span().end, 15);

    UseStmt aliased(keyword, path, alias);
    EXPECT_EQ(aliased.name(), alias);
    EXPECT_NE(plain, aliased);
    EXPECT_EQ(plain, UseStmt(keyword, path, nullptr));
    EXPECT_EQ(plain.line(), 0);

    EXPECT_CALL(stmtVisitorMock, visit(plain)).Times(1);
    std::ignore = plain.accept(stmtVisitorMock);
}

TEST_F(StmtTests, testBlockStmtCompareOperator)
{
    BlockStmt stmt0(testStatements0());
    BlockStmt stmt1(testStatements0());
    BlockStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testStatements0()->front()->line());
    EXPECT_EQ(stmt0.column(), testStatements0()->front()->column());
    EXPECT_EQ(stmt1.line(), testStatements0()->front()->line());
    EXPECT_EQ(stmt1.column(), testStatements0()->front()->column());
    EXPECT_EQ(stmt2.line(), testStatements0()->front()->line());
    EXPECT_EQ(stmt2.column(), testStatements0()->front()->column());

    stmt0 = BlockStmt(testStatements0());
    stmt1 = BlockStmt(testStatements1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testStatements0()->front()->line());
    EXPECT_EQ(stmt0.column(), testStatements0()->front()->column());
    EXPECT_EQ(stmt1.line(), testStatements1()->front()->line());
    EXPECT_EQ(stmt1.column(), testStatements1()->front()->column());
}

TEST_F(StmtTests, testBlockStmtCompareOperatorWithNullptr)
{
    BlockStmt stmt0(nullptr);
    BlockStmt stmt1(nullptr);
    BlockStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), INVALID_LINE);
    EXPECT_EQ(stmt1.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt2.line(), INVALID_LINE);
    EXPECT_EQ(stmt2.column(), INVALID_COLUMN);

    stmt0 = BlockStmt(nullptr);
    stmt1 = BlockStmt(testStatements1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), testStatements1()->front()->line());
    EXPECT_EQ(stmt1.column(), testStatements1()->front()->column());
}

TEST_F(StmtTests, testBlockStmt)
{
    auto statements = testStatements0();

    BlockStmt stmt(statements);

    EXPECT_EQ(stmt.type(), Stmt::Type::Block);
    EXPECT_EQ(stmt.statements(), statements);
    EXPECT_EQ(stmt.line(), testStatements0()->front()->line());
    EXPECT_EQ(stmt.column(), testStatements0()->front()->column());
}

TEST_F(StmtTests, testBlockStmtVisitor)
{
    BlockStmt stmt(testStatements0());

    EXPECT_CALL(stmtVisitorMock, visit(stmt)).Times(1);

    std::ignore = stmt.accept(stmtVisitorMock);
}

TEST_F(StmtTests, testIfStmtCompareOperator)
{
    IfStmt stmt0(testIfBranches0(), testElseBranch0());
    IfStmt stmt1(testIfBranches0(), testElseBranch0());
    IfStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testIfBranches0()->front().first->line());
    EXPECT_EQ(stmt0.column(), testIfBranches0()->front().first->column());
    EXPECT_EQ(stmt1.line(), testIfBranches0()->front().first->line());
    EXPECT_EQ(stmt1.column(), testIfBranches0()->front().first->column());
    EXPECT_EQ(stmt2.line(), testIfBranches0()->front().first->line());
    EXPECT_EQ(stmt2.column(), testIfBranches0()->front().first->column());

    stmt0 = IfStmt(testIfBranches0(), testElseBranch0());
    stmt1 = IfStmt(testIfBranches0(), testElseBranch1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testIfBranches0()->front().first->line());
    EXPECT_EQ(stmt0.column(), testIfBranches0()->front().first->column());
    EXPECT_EQ(stmt1.line(), testIfBranches0()->front().first->line());
    EXPECT_EQ(stmt1.column(), testIfBranches0()->front().first->column());

    stmt0 = IfStmt(testIfBranches0(), testElseBranch0());
    stmt1 = IfStmt(testIfBranches1(), testElseBranch0());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testIfBranches0()->front().first->line());
    EXPECT_EQ(stmt0.column(), testIfBranches0()->front().first->column());
    EXPECT_EQ(stmt1.line(), testIfBranches1()->front().first->line());
    EXPECT_EQ(stmt1.column(), testIfBranches1()->front().first->column());
}

TEST_F(StmtTests, testIfStmtCompareOperatorWithNullptr)
{
    IfStmt stmt0(nullptr, testElseBranch0());
    IfStmt stmt1(nullptr, testElseBranch0());
    IfStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testElseBranch0()->line());
    EXPECT_EQ(stmt0.column(), testElseBranch0()->column());
    EXPECT_EQ(stmt1.line(), testElseBranch0()->line());
    EXPECT_EQ(stmt1.column(), testElseBranch0()->column());
    EXPECT_EQ(stmt2.line(), testElseBranch0()->line());
    EXPECT_EQ(stmt2.column(), testElseBranch0()->column());

    stmt0 = IfStmt(nullptr, testElseBranch0());
    stmt1 = IfStmt(nullptr, testElseBranch1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testElseBranch0()->line());
    EXPECT_EQ(stmt0.column(), testElseBranch0()->column());
    EXPECT_EQ(stmt1.line(), testElseBranch1()->line());
    EXPECT_EQ(stmt1.column(), testElseBranch1()->column());

    stmt0 = IfStmt(testIfBranches0(), nullptr);
    stmt1 = IfStmt(testIfBranches1(), nullptr);

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testIfBranches0()->front().first->line());
    EXPECT_EQ(stmt0.column(), testIfBranches0()->front().first->column());
    EXPECT_EQ(stmt1.line(), testIfBranches1()->front().first->line());
    EXPECT_EQ(stmt1.column(), testIfBranches1()->front().first->column());
}

TEST_F(StmtTests, testIfStmt)
{
    auto ifBranches = testIfBranches0();
    auto elseBranch = testElseBranch0();

    IfStmt stmt(ifBranches, elseBranch);

    EXPECT_EQ(stmt.type(), Stmt::Type::If);
    EXPECT_EQ(stmt.ifBranches(), ifBranches);
    EXPECT_EQ(stmt.elseBranch(), elseBranch);
    EXPECT_EQ(stmt.line(), testIfBranches0()->front().first->line());
    EXPECT_EQ(stmt.column(), testIfBranches0()->front().first->column());
}

TEST_F(StmtTests, testIfStmtVisitor)
{
    IfStmt stmt(testIfBranches0(), testElseBranch0());

    EXPECT_CALL(stmtVisitorMock, visit(stmt)).Times(1);

    std::ignore = stmt.accept(stmtVisitorMock);
}

TEST_F(StmtTests, testWhileStmtCompareOperator)
{
    WhileStmt stmt0(testExpr0(), testStmt0(), testStmt1());
    WhileStmt stmt1(testExpr0(), testStmt0(), testStmt1());
    WhileStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr0()->line());
    EXPECT_EQ(stmt1.column(), testExpr0()->column());
    EXPECT_EQ(stmt2.line(), testExpr0()->line());
    EXPECT_EQ(stmt2.column(), testExpr0()->column());

    stmt0 = WhileStmt(testExpr0(), testStmt0(), testStmt0());
    stmt1 = WhileStmt(testExpr0(), testStmt0(), testStmt1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr0()->line());
    EXPECT_EQ(stmt1.column(), testExpr0()->column());

    stmt0 = WhileStmt(testExpr0(), testStmt1(), testStmt0());
    stmt1 = WhileStmt(testExpr0(), testStmt0(), testStmt0());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr0()->line());
    EXPECT_EQ(stmt1.column(), testExpr0()->column());

    stmt0 = WhileStmt(testExpr0(), testStmt1(), testStmt0());
    stmt1 = WhileStmt(testExpr1(), testStmt1(), testStmt0());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr1()->line());
    EXPECT_EQ(stmt1.column(), testExpr1()->column());
}

TEST_F(StmtTests, testWhileStmtCompareOperatorWithNullptr)
{
    WhileStmt stmt0(nullptr, nullptr, nullptr);
    WhileStmt stmt1(nullptr, nullptr, nullptr);
    WhileStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), INVALID_LINE);
    EXPECT_EQ(stmt1.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt2.line(), INVALID_LINE);
    EXPECT_EQ(stmt2.column(), INVALID_COLUMN);

    stmt0 = WhileStmt(nullptr, testStmt0(), testStmt0());
    stmt1 = WhileStmt(nullptr, testStmt0(), testStmt0());
    stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), INVALID_LINE);
    EXPECT_EQ(stmt1.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt2.line(), INVALID_LINE);
    EXPECT_EQ(stmt2.column(), INVALID_COLUMN);

    stmt0 = WhileStmt(testExpr0(), nullptr, testStmt0());
    stmt1 = WhileStmt(testExpr0(), nullptr, testStmt0());
    stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr0()->line());
    EXPECT_EQ(stmt1.column(), testExpr0()->column());
    EXPECT_EQ(stmt2.line(), testExpr0()->line());
    EXPECT_EQ(stmt2.column(), testExpr0()->column());

    stmt0 = WhileStmt(testExpr0(), testStmt0(), nullptr);
    stmt1 = WhileStmt(testExpr0(), testStmt0(), nullptr);
    stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr0()->line());
    EXPECT_EQ(stmt1.column(), testExpr0()->column());
    EXPECT_EQ(stmt2.line(), testExpr0()->line());
    EXPECT_EQ(stmt2.column(), testExpr0()->column());
}

TEST_F(StmtTests, testWhileStmt)
{
    std::shared_ptr<Expr> condition = testExpr0();
    std::shared_ptr<Stmt> body = testStmt0();
    std::shared_ptr<Stmt> elseBranch = testStmt1();

    WhileStmt stmt(condition, body, elseBranch);

    EXPECT_EQ(stmt.type(), Stmt::Type::While);
    EXPECT_EQ(stmt.condition(), condition);
    EXPECT_EQ(stmt.body(), body);
    EXPECT_EQ(stmt.elseBranch(), elseBranch);
    EXPECT_EQ(stmt.line(), testExpr0()->line());
    EXPECT_EQ(stmt.column(), testExpr0()->column());
}

TEST_F(StmtTests, testWhileStmtVisitor)
{
    WhileStmt stmt(testExpr0(), testStmt0(), testStmt1());

    EXPECT_CALL(stmtVisitorMock, visit(stmt)).Times(1);

    std::ignore = stmt.accept(stmtVisitorMock);
}

TEST_F(StmtTests, testForStmtCompareOperator)
{
    ForStmt stmt0(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt2());
    ForStmt stmt1(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt2());
    ForStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());
    EXPECT_EQ(stmt2.line(), testStmt0()->line());
    EXPECT_EQ(stmt2.column(), testStmt0()->column());

    stmt0 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt2());
    stmt1 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());

    stmt0 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt2());
    stmt1 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt0(), testStmt2());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());

    stmt0 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt2());
    stmt1 = ForStmt(testStmt0(), testExpr0(), testExpr0(), testStmt1(), testStmt2());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());

    stmt0 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt2());
    stmt1 = ForStmt(testStmt0(), testExpr1(), testExpr1(), testStmt1(), testStmt2());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());

    stmt0 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt2());
    stmt1 = ForStmt(testStmt1(), testExpr0(), testExpr1(), testStmt1(), testStmt2());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt1()->line());
    EXPECT_EQ(stmt1.column(), testStmt1()->column());
}

TEST_F(StmtTests, testForStmtCompareOperatorWithNullptr)
{
    ForStmt stmt0(nullptr, nullptr, nullptr, nullptr, nullptr);
    ForStmt stmt1(nullptr, nullptr, nullptr, nullptr, nullptr);
    ForStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), INVALID_LINE);
    EXPECT_EQ(stmt1.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt2.line(), INVALID_LINE);
    EXPECT_EQ(stmt2.column(), INVALID_COLUMN);

    stmt0 = ForStmt(nullptr, testExpr0(), testExpr1(), testStmt1(), testStmt2());
    stmt1 = ForStmt(nullptr, testExpr0(), testExpr1(), testStmt1(), testStmt2());
    stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr0()->line());
    EXPECT_EQ(stmt1.column(), testExpr0()->column());
    EXPECT_EQ(stmt2.line(), testExpr0()->line());
    EXPECT_EQ(stmt2.column(), testExpr0()->column());

    stmt0 = ForStmt(testStmt0(), nullptr, testExpr1(), testStmt1(), testStmt2());
    stmt1 = ForStmt(testStmt0(), nullptr, testExpr1(), testStmt1(), testStmt2());
    stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());
    EXPECT_EQ(stmt2.line(), testStmt0()->line());
    EXPECT_EQ(stmt2.column(), testStmt0()->column());

    stmt0 = ForStmt(testStmt0(), testExpr0(), nullptr, testStmt1(), testStmt2());
    stmt1 = ForStmt(testStmt0(), testExpr0(), nullptr, testStmt1(), testStmt2());
    stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());
    EXPECT_EQ(stmt2.line(), testStmt0()->line());
    EXPECT_EQ(stmt2.column(), testStmt0()->column());

    stmt0 = ForStmt(testStmt0(), testExpr0(), testExpr1(), nullptr, testStmt2());
    stmt1 = ForStmt(testStmt0(), testExpr0(), testExpr1(), nullptr, testStmt2());
    stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());
    EXPECT_EQ(stmt2.line(), testStmt0()->line());
    EXPECT_EQ(stmt2.column(), testStmt0()->column());

    stmt0 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), nullptr);
    stmt1 = ForStmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), nullptr);
    stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testStmt0()->line());
    EXPECT_EQ(stmt0.column(), testStmt0()->column());
    EXPECT_EQ(stmt1.line(), testStmt0()->line());
    EXPECT_EQ(stmt1.column(), testStmt0()->column());
    EXPECT_EQ(stmt2.line(), testStmt0()->line());
    EXPECT_EQ(stmt2.column(), testStmt0()->column());
}

TEST_F(StmtTests, testForStmt)
{
    std::shared_ptr<Stmt> initializer = testStmt0();
    std::shared_ptr<Expr> condition = testExpr0();
    std::shared_ptr<Expr> increment = testExpr1();
    std::shared_ptr<Stmt> body = testStmt1();
    std::shared_ptr<Stmt> elseBranch = testStmt2();

    ForStmt stmt(initializer, condition, increment, body, elseBranch);

    EXPECT_EQ(stmt.type(), Stmt::Type::For);
    EXPECT_EQ(stmt.initializer(), initializer);
    EXPECT_EQ(stmt.condition(), condition);
    EXPECT_EQ(stmt.increment(), increment);
    EXPECT_EQ(stmt.body(), body);
    EXPECT_EQ(stmt.elseBranch(), elseBranch);
    EXPECT_EQ(stmt.line(), initializer->line());
    EXPECT_EQ(stmt.column(), initializer->column());
}

TEST_F(StmtTests, testForStmtVisitor)
{
    ForStmt stmt(testStmt0(), testExpr0(), testExpr1(), testStmt1(), testStmt2());

    EXPECT_CALL(stmtVisitorMock, visit(stmt)).Times(1);

    std::ignore = stmt.accept(stmtVisitorMock);
}

TEST_F(StmtTests, testReturnStmtCompareOperator)
{
    ReturnStmt stmt0(testExpr0());
    ReturnStmt stmt1(testExpr0());
    ReturnStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr0()->line());
    EXPECT_EQ(stmt1.column(), testExpr0()->column());
    EXPECT_EQ(stmt2.line(), testExpr0()->line());
    EXPECT_EQ(stmt2.column(), testExpr0()->column());

    stmt0 = ReturnStmt(testExpr0());
    stmt1 = ReturnStmt(testExpr1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), testExpr0()->line());
    EXPECT_EQ(stmt0.column(), testExpr0()->column());
    EXPECT_EQ(stmt1.line(), testExpr1()->line());
    EXPECT_EQ(stmt1.column(), testExpr1()->column());
}

TEST_F(StmtTests, testReturnStmtCompareOperatorWithNullptr)
{
    ReturnStmt stmt0(nullptr);
    ReturnStmt stmt1(nullptr);
    ReturnStmt stmt2 = stmt0;

    EXPECT_EQ(stmt0, stmt1);
    EXPECT_EQ(stmt0, stmt2);
    EXPECT_EQ(stmt1, stmt2);

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), INVALID_LINE);
    EXPECT_EQ(stmt1.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt2.line(), INVALID_LINE);
    EXPECT_EQ(stmt2.column(), INVALID_COLUMN);

    stmt0 = ReturnStmt(nullptr);
    stmt1 = ReturnStmt(testExpr1());

    EXPECT_NE(stmt0, stmt1);
    EXPECT_NE(static_cast<const Stmt&>(stmt0), static_cast<const Stmt&>(stmt1));

    EXPECT_EQ(stmt0.line(), INVALID_LINE);
    EXPECT_EQ(stmt0.column(), INVALID_COLUMN);
    EXPECT_EQ(stmt1.line(), testExpr1()->line());
    EXPECT_EQ(stmt1.column(), testExpr1()->column());
}

TEST_F(StmtTests, testReturnStmt)
{
    std::shared_ptr<Expr> expr = testExpr0();

    ReturnStmt stmt(expr);

    EXPECT_EQ(stmt.type(), Stmt::Type::Return);
    EXPECT_EQ(stmt.value(), expr);
    EXPECT_EQ(stmt.line(), testExpr0()->line());
    EXPECT_EQ(stmt.column(), testExpr0()->column());
}

TEST_F(StmtTests, testReturnStmtVisitor)
{
    ReturnStmt stmt(testExpr0());

    EXPECT_CALL(stmtVisitorMock, visit(stmt)).Times(1);

    std::ignore = stmt.accept(stmtVisitorMock);
}
