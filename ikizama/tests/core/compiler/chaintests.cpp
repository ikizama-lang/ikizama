// T16b: chains of binary and logical operators are walked with a loop on their left spine, so that their length
// is not limited by the native stack. These tests cover the AST side (spine, depth, printer, equality,
// destruction); compilation and execution are covered by VmChainTests.

#include <ikizama/core/compiler/astprinter.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/tests/global/printer.h>

#include <gtest/gtest.h>

#include <string>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

namespace {

// The expression of a one-statement program, plus the parsed statements that keep it alive.
struct Parsed
{
    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> statements;
    std::shared_ptr<Expr> expr;
};

Parsed parseExpression(const std::string& code)
{
    Scanner scanner(UnicodeString::fromUTF8(code));
    EXPECT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    Parser parser(scanner.tokens());
    parser.parse();
    const auto statements = parser.statements();
    return Parsed{statements, std::static_pointer_cast<ExpressionStmt>(statements->front())->expr()};
}

// `x op x op ... op x` with `terms` operands.
std::string chain(int terms, const std::string& op = "+")
{
    std::string code = "x";

    for (int i = 1; i < terms; ++i) {
        code += " " + op + " x";
    }

    return code + ";";
}

std::shared_ptr<Expr> literal(const std::string& value)
{
    return std::make_shared<LiteralExpr>(
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString(value.c_str())));
}

std::shared_ptr<Token> plus()
{
    return std::make_shared<Token>(Token::TokenType::PLUS, 0, 0, 0);
}

// A left-deep chain built by hand, `0 + 1 + ... + (terms - 1)`.
std::shared_ptr<Expr> handChain(int terms)
{
    std::shared_ptr<Expr> expr = literal("0");

    for (int i = 1; i < terms; ++i) {
        expr = std::make_shared<BinaryExpr>(expr, literal(std::to_string(i)), plus());
    }

    return expr;
}

} // namespace

TEST(ChainTests, leftSpineFromTheInnermostNode)
{
    // `a == b and c or d`: or(and(==(a, b), c), d), a single spine of three nodes.
    const auto parsed = parseExpression("a == b and c or d;");
    const auto spine = leftSpine(*parsed.expr);

    ASSERT_EQ(spine.size(), 3u);
    EXPECT_EQ(chainOperator(*spine[0])->type(), Token::TokenType::EQUAL_EQUAL);
    EXPECT_EQ(chainOperator(*spine[1])->type(), Token::TokenType::AND);
    EXPECT_EQ(chainOperator(*spine[2])->type(), Token::TokenType::OR);
    EXPECT_EQ(spine[2], parsed.expr.get());
    EXPECT_EQ(chainLeft(*spine[0])->type(), Expr::Type::VARIABLE);
}

TEST(ChainTests, leftSpineStopsWhereFollowRefuses)
{
    // ((x + x) * x) - x: the walk stops before the `+`.
    const auto parsed = parseExpression("(x + x) * x - x;");
    EXPECT_EQ(leftSpine(*parsed.expr).size(), 2u); // the grouping ends the spine

    const auto all = parseExpression("x + x * x - x;"); // -(+(x, *(x, x)), x)
    EXPECT_EQ(leftSpine(*all.expr).size(), 2u);
    const auto refuseInner = leftSpine(*all.expr, [&](const Expr& node) { return &node == all.expr.get(); });
    ASSERT_EQ(refuseInner.size(), 1u);
    EXPECT_EQ(chainLeft(*refuseInner.front())->type(), Expr::Type::BINARY);

    EXPECT_TRUE(leftSpine(*parseExpression("-x;").expr).empty());
}

TEST(ChainTests, depthIgnoresTheLeftSpine)
{
    EXPECT_EQ(parseExpression("x;").expr->depth(), 1);
    EXPECT_EQ(parseExpression("x + x;").expr->depth(), 2);
    EXPECT_EQ(parseExpression(chain(10000)).expr->depth(), 2);
    EXPECT_EQ(parseExpression(chain(10000, "and")).expr->depth(), 2);
    // Right operands still count: x + (x * x) is walked with one recursion into `x * x`.
    EXPECT_EQ(parseExpression("x + x * x;").expr->depth(), 3);
    // A leftmost operand that is not a chain node is one level below the chain.
    EXPECT_EQ(parseExpression("-x + x + x;").expr->depth(), 3);
    EXPECT_EQ(parseExpression("(x + x) + x;").expr->depth(), 4);
}

TEST(ChainTests, printerMatchesTheRecursiveForm)
{
    EXPECT_EQ(AstPrinter().print(*parseExpression("1 + 2 * 3 - 4;").expr), "(- (+ 1 (* 2 3)) 4)");
    EXPECT_EQ(AstPrinter().print(*parseExpression("a == b and c or d;").expr),
              "(|| (&& (== (var a) (var b)) (var c)) (var d))");

    std::string expected = "(var x)";

    for (int i = 1; i < 10000; ++i) {
        expected = "(+ " + expected + " (var x))";
    }

    EXPECT_TRUE(AstPrinter().print(*parseExpression(chain(10000)).expr) == expected); // no huge output on failure
}

TEST(ChainTests, equalityOfLongChains)
{
    const auto a = parseExpression(chain(20000));
    const auto b = parseExpression(chain(20000));
    EXPECT_TRUE(*a.expr == *b.expr);

    // Different only in the leftmost operand, at the bottom of the spine.
    const auto c = parseExpression("y" + chain(20000).substr(1));
    EXPECT_FALSE(*a.expr == *c.expr);
    EXPECT_TRUE(*a.expr != *c.expr);

    // Different operator in the middle.
    auto code = chain(20000);
    code[code.find('+', code.size() / 2)] = '-';
    const auto d = parseExpression(code);
    EXPECT_FALSE(*a.expr == *d.expr);

    EXPECT_TRUE(*handChain(1000) == *handChain(1000));
    EXPECT_FALSE(*handChain(1000) == *handChain(999));
}

TEST(ChainTests, destructionOfLongChains)
{
    // Destroyed with a loop: a recursive destruction would overflow the stack.
    {
        const auto expr = handChain(300000);
    }

    // Shared parts of the spine survive their other owners.
    auto expr = handChain(20000);
    const auto inner = chainLeft(*chainLeft(*expr));
    expr.reset();
    ASSERT_EQ(leftSpine(*inner).size(), 19997u);
    EXPECT_EQ(AstPrinter().print(*chainRight(*inner)), "19997");
}
