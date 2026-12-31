#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/astprinter.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/tests/global/printer.h>

#include <exprvisitormock.h>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

TEST(AstPrinterTests, printTest0)
{
    ASSERT_EQ(static_cast<int>(Token::TokenType::END_OF_FILE), 102);

    BinaryExpr expr(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 1, 2, 3, RawString("42"))),
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 4, 5, 6, RawString("43"))),
        std::make_shared<Token>(Token::TokenType::PLUS, 4, 5, 6));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));
    std::cout << "OUT " << str << std::endl;

    EXPECT_EQ(str, u"(+ 42 43)");
}

TEST(AstPrinterTests, printComposition)
{
    BinaryExpr expr(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("42"))),
        std::make_shared<BinaryExpr>(
            std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("43"))),
            std::make_shared<GroupingExpr>(
                std::make_shared<UnaryExpr>(std::make_shared<LiteralExpr>(std::make_shared<Token>(
                                                Token::TokenType::NUMBER, 0, 0, 0, RawString("44"))),
                                            std::make_shared<Token>(Token::TokenType::STAR, 0, 0, 0))),
            std::make_shared<Token>(Token::TokenType::PLUS, 0, 0, 0)),
        std::make_shared<Token>(Token::TokenType::MINUS, 0, 0, 0));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));
    auto expect = UnicodeString("(- 42 (+ 43 (group (* 44))))");

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

class AstPrinterTests : public TestWithParam<std::pair<UnicodeString, Token::TokenType>>
{
};

TEST_P(AstPrinterTests, printExpressionStmt)
{
    ExpressionStmt stmt(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(stmt));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat("{0};", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

// FunDeclarationStmt tests

TEST_P(AstPrinterTests, printVarDeclarationStmt)
{
    VarDeclarationStmt stmt(
        std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first),
        Type(VariableType::Int),
        std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(stmt));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"{0} : int = {0};", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printBlockStmt)
{
    BlockStmt stmt(std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>(new std::vector<std::shared_ptr<Stmt>>{
        std::make_shared<ExpressionStmt>(
            std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first))),
        std::make_shared<ExpressionStmt>(
            std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)))}));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(stmt));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"'{'{0}; {0};'}'", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printIfStmt)
{
    auto ifBranches = std::make_shared<IfStmt::IfBranchesType>();
    ifBranches->push_back(IfStmt::IfBranchType(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)),
        std::make_shared<ExpressionStmt>(
            std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)))));
    ifBranches->push_back(IfStmt::IfBranchType(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)),
        std::make_shared<ExpressionStmt>(
            std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)))));

    IfStmt stmt(ifBranches,
                std::make_shared<ExpressionStmt>(std::make_shared<LiteralExpr>(
                    std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first))));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(stmt));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"if {0} {0}; elif {0} {0}; else {0};", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printWhileStmt)
{
    WhileStmt stmt(std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)),
                   std::make_shared<ExpressionStmt>(std::make_shared<LiteralExpr>(
                       std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first))),
                   std::make_shared<ExpressionStmt>(std::make_shared<LiteralExpr>(
                       std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first))));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(stmt));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"while {0} {0}; else {0};", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printForStmt)
{
    ForStmt stmt(
        std::make_shared<ExpressionStmt>(
            std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first))),
        std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)),
        std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)),
        std::make_shared<ExpressionStmt>(
            std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first))),
        std::make_shared<ExpressionStmt>(
            std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first))));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(stmt));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"for ({0}; {0}; {0}) {0}; else {0};", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printBinaryExpr)
{
    BinaryExpr expr(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("42"))),
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("43"))),
        std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"({0} 42 43)", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printLiteralExpr)
{
    LiteralExpr expr(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"{0}", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printGroupingExpr)
{
    GroupingExpr expr(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"(group {0})", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printUnaryExpr)
{
    UnaryExpr expr(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("42"))),
        std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));

    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"({0} 42)", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printVariableExpr)
{
    VariableExpr expr(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));

    auto val = GetParam().first;

    auto expect = stringFormat(u"(var {0})", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printAssignmentExpr)
{
    AssignmentExpr expr(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("42"))),
        std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));

    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"(= {0} 42)", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printLogicalExpr)
{
    LogicalExpr expr(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("42"))),
        std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("43"))),
        std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"({0} 42 43)", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

TEST_P(AstPrinterTests, printCallExpr)
{
    CallExpr expr(
        std::make_shared<LiteralExpr>(std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first)),
        std::make_shared<Token>(GetParam().second, 0, 0, 0, GetParam().first),
        std::make_shared<CallExpr::ArgumentsType>(CallExpr::ArgumentsType{
            std::make_shared<LiteralExpr>(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("42"))),
            std::make_shared<LiteralExpr>(
                std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("43")))}));

    auto str = UnicodeString::fromUTF8(AstPrinter().print(expr));
    auto val = GetParam().first;

    if (GetParam().second == Token::TokenType::STRING) {
        val = "'" + val + "'";
    }

    auto expect = stringFormat(u"({0} 42 43)", {val});

    if (expect != str) {
        std::cout << expect << std::endl;
        std::cout << str << std::endl;
    }

    EXPECT_EQ(str, expect);
}

INSTANTIATE_TEST_SUITE_P(AstPrinterVisitorTestsSuite,
                         AstPrinterTests,
                         Values(std::make_pair(u"(", Token::TokenType::LEFT_PAREN),
                                std::make_pair(u")", Token::TokenType::RIGHT_PAREN),
                                std::make_pair(u"{", Token::TokenType::LEFT_BRACE),
                                std::make_pair(u"}", Token::TokenType::RIGHT_BRACE),
                                std::make_pair(u"[", Token::TokenType::LEFT_SQUARE),
                                std::make_pair(u"]", Token::TokenType::RIGHT_SQUARE),
                                std::make_pair(u",", Token::TokenType::COMMA),
                                std::make_pair(u".", Token::TokenType::DOT),
                                std::make_pair(u":", Token::TokenType::COLON),
                                std::make_pair(u"::", Token::TokenType::COLON_COLON),
                                std::make_pair(u";", Token::TokenType::SEMICOLON),
                                std::make_pair(u"-", Token::TokenType::MINUS),
                                std::make_pair(u"-=", Token::TokenType::MINUS_EQUAL),
                                std::make_pair(u"+", Token::TokenType::PLUS),
                                std::make_pair(u"+=", Token::TokenType::PLUS_EQUAL),
                                std::make_pair(u"*", Token::TokenType::STAR),
                                std::make_pair(u"*=", Token::TokenType::STAR_EQUAL),
                                std::make_pair(u"/", Token::TokenType::SLASH),
                                std::make_pair(u"/=", Token::TokenType::SLASH_EQUAL),
                                std::make_pair(u"!", Token::TokenType::BANG),
                                std::make_pair(u"!=", Token::TokenType::BANG_EQUAL),
                                std::make_pair(u"=", Token::TokenType::EQUAL),
                                std::make_pair(u"==", Token::TokenType::EQUAL_EQUAL),
                                std::make_pair(u"<", Token::TokenType::LESS),
                                std::make_pair(u"<=", Token::TokenType::LESS_EQUAL),
                                std::make_pair(u">", Token::TokenType::GREATER),
                                std::make_pair(u">=", Token::TokenType::GREATER_EQUAL),
                                std::make_pair(u"%", Token::TokenType::PERCENT),
                                std::make_pair(u"%=", Token::TokenType::PERCENT_EQUAL),
                                std::make_pair(u"&", Token::TokenType::AMPERSAND),
                                std::make_pair(u"&=", Token::TokenType::AMPERSAND_EQUAL),
                                std::make_pair(u"|", Token::TokenType::PIPE),
                                std::make_pair(u"|=", Token::TokenType::PIPE_EQUAL),
                                std::make_pair(u"^", Token::TokenType::CARET),
                                std::make_pair(u"^=", Token::TokenType::CARET_EQUAL),
                                std::make_pair(u"~", Token::TokenType::TILDE),
                                std::make_pair(u"<<", Token::TokenType::LESS_LESS),
                                std::make_pair(u"<<=", Token::TokenType::LESS_LESS_EQUAL),
                                std::make_pair(u">>", Token::TokenType::GREATER_GREATER),
                                std::make_pair(u">>=", Token::TokenType::GREATER_GREATER_EQUAL),
                                std::make_pair(u"=>", Token::TokenType::EQUAL_GREATER),
                                std::make_pair(u"test", Token::TokenType::STRING),
                                std::make_pair(u"identifier", Token::TokenType::IDENTIFIER),
                                std::make_pair(u"42", Token::TokenType::NUMBER),
                                std::make_pair(u"@outer", Token::TokenType::LABEL),
                                std::make_pair(u"&&", Token::TokenType::AND),
                                std::make_pair(u"as", Token::TokenType::AS),
                                std::make_pair(u"break", Token::TokenType::BREAK),
                                std::make_pair(u"class", Token::TokenType::CLASS),
                                std::make_pair(u"const", Token::TokenType::CONST),
                                std::make_pair(u"continue", Token::TokenType::CONTINUE),
                                std::make_pair(u"elif", Token::TokenType::ELIF),
                                std::make_pair(u"else", Token::TokenType::ELSE),
                                std::make_pair(u"export", Token::TokenType::EXPORT),
                                std::make_pair(u"false", Token::TokenType::FALSE),
                                std::make_pair(u"fun", Token::TokenType::FUN),
                                std::make_pair(u"for", Token::TokenType::FOR),
                                std::make_pair(u"if", Token::TokenType::IF),
                                std::make_pair(u"import", Token::TokenType::IMPORT),
                                std::make_pair(u"in", Token::TokenType::IN),
                                std::make_pair(u"namespace", Token::TokenType::NAMESPACE),
                                std::make_pair(u"none", Token::TokenType::NONE),
                                std::make_pair(u"||", Token::TokenType::OR),
                                std::make_pair(u"return", Token::TokenType::RETURN),
                                std::make_pair(u"super", Token::TokenType::SUPER),
                                std::make_pair(u"this", Token::TokenType::THIS),
                                std::make_pair(u"true", Token::TokenType::TRUE),
                                std::make_pair(u"use", Token::TokenType::USE),
                                std::make_pair(u"var", Token::TokenType::VAR),
                                std::make_pair(u"while", Token::TokenType::WHILE),
                                std::make_pair(u"bool", Token::TokenType::BOOL_TYPE),
                                std::make_pair(u"int", Token::TokenType::INT_TYPE),
                                std::make_pair(u"real", Token::TokenType::REAL_TYPE),
                                std::make_pair(u"string", Token::TokenType::STRING_TYPE),
                                std::make_pair(u"EOF", Token::TokenType::END_OF_FILE)));
