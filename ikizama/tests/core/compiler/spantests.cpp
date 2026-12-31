#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/stmt.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

namespace {

std::string toUtf8(const UnicodeString& str)
{
    std::string result;
    str.toUTF8String(result);
    return result;
}

struct Parsed
{
    SourceFile source;
    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> statements;
};

Parsed parse(const std::string& code)
{
    Parsed parsed{SourceFile::fromUtf8("test.iki", code), nullptr};
    Scanner scanner(parsed.source.text());
    EXPECT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    Parser parser(scanner.tokens());
    parser.parse();
    parsed.statements = parser.statements();
    return parsed;
}

std::shared_ptr<Expr> expressionOf(const std::shared_ptr<Stmt>& stmt)
{
    return std::static_pointer_cast<ExpressionStmt>(stmt)->expr();
}

} // namespace

TEST(SpanTests, multiByteTokens)
{
    const auto source = SourceFile::fromUtf8("test.iki", "'😀日本' + nome == 12.5");
    Scanner scanner(source.text());
    ASSERT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);

    const auto& tokens = *scanner.tokens();
    ASSERT_EQ(tokens.size(), 6u);

    // The string token covers its quotes: 6 code units (the emoji is 2), 5 characters.
    EXPECT_EQ(tokens[0]->span(), (Span{0, 6}));
    EXPECT_EQ(toUtf8(source.text(tokens[0]->span())), "'😀日本'");
    EXPECT_EQ(tokens[1]->span(), (Span{7, 8}));
    EXPECT_EQ(toUtf8(source.text(tokens[2]->span())), "nome");
    EXPECT_EQ(tokens[3]->span(), (Span{14, 16}));
    EXPECT_EQ(toUtf8(source.text(tokens[4]->span())), "12.5");

    // Columns count characters: the string is 5 characters, so '+' is at column 6 (offset 7).
    EXPECT_EQ(tokens[1]->column(), 6);
    EXPECT_EQ(source.position(tokens[1]->span().start).column, 6);

    // END_OF_FILE is an empty span at the end.
    EXPECT_EQ(tokens[5]->span(), (Span{source.text().length(), source.text().length()}));
}

TEST(SpanTests, nestedExpressions)
{
    const auto parsed = parse("1 + (2 * f(3, 4)) - -x;");
    ASSERT_EQ(parsed.statements->size(), 1u);

    const auto& stmt = parsed.statements->front();
    EXPECT_EQ(toUtf8(parsed.source.text(stmt->span())), "1 + (2 * f(3, 4)) - -x;");

    // ((1 + (group)) - (-x))
    const auto minus = std::static_pointer_cast<BinaryExpr>(expressionOf(stmt));
    EXPECT_EQ(toUtf8(parsed.source.text(minus->span())), "1 + (2 * f(3, 4)) - -x");
    EXPECT_EQ(toUtf8(parsed.source.text(minus->rightExpr()->span())), "-x");

    const auto plus = std::static_pointer_cast<BinaryExpr>(minus->leftExpr());
    EXPECT_EQ(toUtf8(parsed.source.text(plus->span())), "1 + (2 * f(3, 4))");

    const auto group = std::static_pointer_cast<GroupingExpr>(plus->rightExpr());
    EXPECT_EQ(toUtf8(parsed.source.text(group->span())), "(2 * f(3, 4))");

    const auto times = std::static_pointer_cast<BinaryExpr>(group->expr());
    EXPECT_EQ(toUtf8(parsed.source.text(times->span())), "2 * f(3, 4)");

    const auto call = std::static_pointer_cast<CallExpr>(times->rightExpr());
    EXPECT_EQ(toUtf8(parsed.source.text(call->span())), "f(3, 4)");
    EXPECT_EQ(toUtf8(parsed.source.text(call->arguments()->at(1)->span())), "4");
}

TEST(SpanTests, statementsOnSeveralLines)
{
    for (const std::string newline : {"\n", "\r\n"}) {
        const auto parsed =
            parse("var total : int =" + newline + "    1 +" + newline + "    2;" + newline + "if (total > 2) {" +
                  newline + "    total = total and" + newline + "        false;" + newline + "}");
        ASSERT_EQ(parsed.statements->size(), 2u);

        const auto& var = parsed.statements->at(0);
        EXPECT_EQ(parsed.source.position(var->span().start), (SourcePosition{0, 0}));
        EXPECT_EQ(parsed.source.position(var->span().end), (SourcePosition{2, 6}));

        const auto& ifStmt = parsed.statements->at(1);
        EXPECT_EQ(parsed.source.position(ifStmt->span().start), (SourcePosition{3, 0}));
        EXPECT_EQ(parsed.source.position(ifStmt->span().end), (SourcePosition{6, 1}));

        const auto body = std::static_pointer_cast<IfStmt>(ifStmt)->ifBranches()->front().second;
        const auto assignment = std::static_pointer_cast<BlockStmt>(body)->statements()->front();
        EXPECT_EQ(parsed.source.position(assignment->span().start), (SourcePosition{4, 4}));
        EXPECT_EQ(parsed.source.position(assignment->span().end), (SourcePosition{5, 14}));
    }
}

TEST(SpanTests, functionDeclarationCoversTheBody)
{
    const auto parsed = parse("fun f(a : int) : int {\n  return a;\n}\nf(1);");
    ASSERT_EQ(parsed.statements->size(), 2u);
    EXPECT_EQ(parsed.source.position(parsed.statements->at(0)->span().end), (SourcePosition{2, 1}));
    EXPECT_EQ(toUtf8(parsed.source.text(parsed.statements->at(1)->span())), "f(1);");
}
