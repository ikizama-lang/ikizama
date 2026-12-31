#include <ikizama/core/compiler/scanner.h>
#include <ikizama/tests/global/printer.h>

#include <gtest/gtest.h>

#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

class ScannerStringEscapeTests : public TestWithParam<std::pair<UnicodeString, UnicodeString>>
{
};

TEST(ScannerStringDelimiterEscapeTests, scanSingleQuoteCharacterWithoutEscape)
{
    Scanner scanner("'\''");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::ERROR_UNTERMINATED_MULTILINE_STRING);
    ASSERT_NE(info, std::nullopt);
    EXPECT_EQ(info.value().line(), 0);
    // T57: three quotes open a multi-line string, which is never closed.
    EXPECT_EQ(info.value().column(), 0);
    EXPECT_EQ(info.value().position(), 0);
    EXPECT_EQ(info.value().end(), 3);
    EXPECT_EQ(info.value().code(), Scanner::StatusType::ERROR_UNTERMINATED_MULTILINE_STRING);
    EXPECT_FALSE(info.value().source().isEmpty());
    EXPECT_FALSE(info.value().message().isEmpty());
}

TEST(ScannerStringDelimiterEscapeTests, scanSingleQuoteCharacterWithEscape)
{
    Scanner scanner("'\\''");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::STRING, 0, 0, 0, UnicodeString("'")),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);

    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_P(ScannerStringEscapeTests, scanEscapeCharacter)
{
    Scanner scanner("'" + GetParam().first + "'");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::STRING, 0, 0, 0, GetParam().second),
        std::make_shared<Token>(
            Token::TokenType::END_OF_FILE, 0, GetParam().first.length() + 2, GetParam().first.length() + 2)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

INSTANTIATE_TEST_SUITE_P(EscapeCharacter,
                         ScannerStringEscapeTests,
                         Values(std::make_pair<UnicodeString, UnicodeString>("\\n", "\n"),
                                std::make_pair<UnicodeString, UnicodeString>("\\r", "\r"),
                                std::make_pair<UnicodeString, UnicodeString>("\\\\", "\\")));

// T65: a bytes literal is a BYTES token whose lexeme is a RawString of its bytes.
TEST(ScannerBytesTests, bytesLiteral)
{
    for (const auto& [source, bytes] : std::vector<std::pair<UnicodeString, std::string>>{
             {u"b\"GIF\"", "GIF"},
             {u"b'it\\'s'", "it's"},
             {u"b\"\\x00\\x7F\\x80\\xff\\n\\\\\"", std::string("\x00\x7f\x80\xff\n\\", 6)},
             {u"b\"\"", ""}}) {
        Scanner scanner(source);
        auto [ret, info] = scanner.scanTokens();
        ASSERT_EQ(ret, Scanner::StatusType::OK) << source;
        ASSERT_EQ(scanner.tokens()->size(), 2u);
        const auto& token = *scanner.tokens()->front();
        EXPECT_EQ(token.type(), Token::TokenType::BYTES);
        EXPECT_EQ(token.lexeme().toString(), bytes);
        EXPECT_EQ(token.span().end, source.length());
    }

    // `b` alone, or followed by something else, is a name.
    Scanner scanner(u"b + bx");
    ASSERT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    EXPECT_EQ(scanner.tokens()->front()->type(), Token::TokenType::IDENTIFIER);
}

TEST(ScannerBytesTests, notBytes)
{
    for (const auto& [source, code, position] : std::vector<std::tuple<UnicodeString, Scanner::StatusType, int32_t>>{
             {u"b\"café\"", Scanner::StatusType::ERROR_NOT_A_BYTE, 5},
             {u"b\"\\u{41}\"", Scanner::StatusType::ERROR_NOT_A_BYTE, 2},
             {u"b\"\\x4\"", Scanner::StatusType::ERROR_INVALID_BYTE_ESCAPE, 2},
             {u"b\"\\xg0\"", Scanner::StatusType::ERROR_INVALID_BYTE_ESCAPE, 2}}) {
        Scanner scanner(source);
        auto [ret, info] = scanner.scanTokens();
        EXPECT_EQ(ret, code) << source;
        ASSERT_NE(info, std::nullopt);
        EXPECT_EQ(info->position(), position) << source;
    }
}
