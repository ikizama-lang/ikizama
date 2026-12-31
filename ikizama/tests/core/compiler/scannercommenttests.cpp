// T50: what the scanner keeps for the tools: the comments as trivia, the recovery from its errors.

#include <ikizama/core/compiler/scanner.h>

#include <gtest/gtest.h>

#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

TEST(ScannerCommentTests, CommentsAreKeptAsTrivia)
{
    Scanner scanner(UnicodeString::fromUTF8("// first\n// second\nvar a = 1; // after\n\n// last"));
    ASSERT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    const auto& tokens = *scanner.tokens();
    ASSERT_EQ(tokens.front()->comments().size(), 2u);
    EXPECT_EQ(tokens.front()->comments()[0].text, UnicodeString(u" first"));
    EXPECT_TRUE(tokens.front()->comments()[0].ownLine);
    EXPECT_EQ(tokens.front()->comments()[1].line, 1);
    // The end of file token gets the comments after the last token.
    const auto& last = tokens.back()->comments();
    ASSERT_EQ(last.size(), 2u);
    EXPECT_FALSE(last[0].ownLine);
    EXPECT_TRUE(last[1].ownLine);
    EXPECT_EQ(last[1].span.start, 40);
}

TEST(ScannerCommentTests, RecoveryGoesOn)
{
    Scanner scanner(UnicodeString::fromUTF8("var a = \"open\nvar b = # 99999999999999999999;\nvar c = 'x\\q';"));
    scanner.setRecovery(true);
    const auto [status, info] = scanner.scanTokens();
    EXPECT_EQ(status, Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    EXPECT_EQ(scanner.errors().size(), 4u);
    // Every declaration is there.
    std::size_t vars = 0;

    for (const auto& token : *scanner.tokens()) {
        vars += token->type() == Token::TokenType::VAR ? 1 : 0;
    }

    EXPECT_EQ(vars, 3u);
    EXPECT_EQ(scanner.tokens()->back()->type(), Token::TokenType::END_OF_FILE);
}

// T57: block comments are trivia too (never documentation); the tokens after a multi-line string or comment are on
// their lines.
TEST(ScannerCommentTests, BlockComments)
{
    Scanner scanner(
        UnicodeString::fromUTF8("/* one\n /* two */ */ var a = 1;\nvar s = \"\"\"\n    x\n    \"\"\";\nvar b = 2;"));
    ASSERT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    const auto& tokens = *scanner.tokens();
    ASSERT_EQ(tokens.front()->comments().size(), 1u);
    const auto& comment = tokens.front()->comments().front();
    EXPECT_TRUE(comment.block);
    EXPECT_EQ(comment.text, UnicodeString(u" one\n /* two */ "));
    EXPECT_EQ(comment.line, 0);
    EXPECT_EQ(comment.span.start, 0);
    EXPECT_EQ(comment.span.end, 20);
    // 0-based lines: `var a` on line 1, the string starts on line 2, `var b` is on line 5.
    EXPECT_EQ(tokens.front()->line(), 1);
    const auto string = std::find_if(
        tokens.begin(), tokens.end(), [](const auto& token) { return token->type() == Token::TokenType::STRING; });
    ASSERT_NE(string, tokens.end());
    EXPECT_EQ((*string)->line(), 2);
    EXPECT_EQ((*string)->lexeme(), Variant(UnicodeString(u"x")));
    EXPECT_EQ(tokens[tokens.size() - 6]->line(), 5);
}

TEST(ScannerCommentTests, RecoveryOfBlockCommentsAndStrings)
{
    Scanner scanner(UnicodeString::fromUTF8("var a = \"\\u{110000}\";\nvar b = \"\"\"\n    text\n"));
    scanner.setRecovery(true);
    const auto [status, info] = scanner.scanTokens();
    EXPECT_EQ(status, Scanner::StatusType::ERROR_INVALID_UNICODE_ESCAPE);
    ASSERT_EQ(scanner.errors().size(), 2u);
    EXPECT_EQ(scanner.errors()[1].code(), Scanner::StatusType::ERROR_UNTERMINATED_MULTILINE_STRING);
    EXPECT_EQ(scanner.tokens()->back()->type(), Token::TokenType::END_OF_FILE);

    Scanner comment(UnicodeString::fromUTF8("var a = 1; /* open /* nested */"));
    comment.setRecovery(true);
    EXPECT_EQ(comment.scanTokens().first, Scanner::StatusType::ERROR_UNTERMINATED_COMMENT);
    EXPECT_EQ(comment.tokens()->back()->comments().size(), 1u);
}
