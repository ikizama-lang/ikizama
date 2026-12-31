#include <ikizama/core/compiler/scanner.h>
#include <ikizama/tests/global/printer.h>

#include <gtest/gtest.h>

#include <limits>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

class ScannerTests : public Test
{
public:
    GarbageObjectsListType objects;

    void TearDown() override
    {
        clearGargabeObjectsList(objects);
    }
};

TEST_F(ScannerTests, scanSingleCharacterTokens)
{
    Scanner scanner("(){}[],.-+;*:");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::LEFT_PAREN, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::RIGHT_PAREN, 0, 1, 1),
                                                 std::make_shared<Token>(Token::TokenType::LEFT_BRACE, 0, 2, 2),
                                                 std::make_shared<Token>(Token::TokenType::RIGHT_BRACE, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::LEFT_SQUARE, 0, 4, 4),
                                                 std::make_shared<Token>(Token::TokenType::RIGHT_SQUARE, 0, 5, 5),
                                                 std::make_shared<Token>(Token::TokenType::COMMA, 0, 6, 6),
                                                 std::make_shared<Token>(Token::TokenType::DOT, 0, 7, 7),
                                                 std::make_shared<Token>(Token::TokenType::MINUS, 0, 8, 8),
                                                 std::make_shared<Token>(Token::TokenType::PLUS, 0, 9, 9),
                                                 std::make_shared<Token>(Token::TokenType::SEMICOLON, 0, 10, 10),
                                                 std::make_shared<Token>(Token::TokenType::STAR, 0, 11, 11),
                                                 std::make_shared<Token>(Token::TokenType::COLON, 0, 12, 12),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 13, 13)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanSingleCharacterTokensWithSpaces0)
{
    Scanner scanner("( )");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::LEFT_PAREN, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::RIGHT_PAREN, 0, 2, 2),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 3, 3)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanSingleCharacterTokensWithSpaces1)
{
    Scanner scanner("  [    } ");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::LEFT_SQUARE, 0, 2, 2),
                                                 std::make_shared<Token>(Token::TokenType::RIGHT_BRACE, 0, 7, 7),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 9, 9)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanSingleCharacterTokensWithTabs)
{
    Scanner scanner(".\t.");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::DOT, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::DOT, 0, 2, 2),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 3, 3)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanSingleCharacterTokensWithTabsAndSpaces)
{
    Scanner scanner("\t ; \t\t , ");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::SEMICOLON, 0, 2, 2),
                                                 std::make_shared<Token>(Token::TokenType::COMMA, 0, 7, 7),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 9, 9)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanSingleCharacterTokensWithUnixNewLines)
{
    Scanner scanner("\t ; \t\t , \n () \n");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::SEMICOLON, 0, 2, 2),
                                                 std::make_shared<Token>(Token::TokenType::COMMA, 0, 7, 7),
                                                 std::make_shared<Token>(Token::TokenType::LEFT_PAREN, 1, 1, 11),
                                                 std::make_shared<Token>(Token::TokenType::RIGHT_PAREN, 1, 2, 12),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 2, 0, 15)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanSingleCharacterTokensWithWin32NewLines)
{
    Scanner scanner("\t ; \t\t , \r\n () \n\r");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::SEMICOLON, 0, 2, 2),
                                                 std::make_shared<Token>(Token::TokenType::COMMA, 0, 7, 7),
                                                 std::make_shared<Token>(Token::TokenType::LEFT_PAREN, 1, 1, 12),
                                                 std::make_shared<Token>(Token::TokenType::RIGHT_PAREN, 1, 2, 13),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 2, 1, 17)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanTokensMinusAndMinusEqual)
{
    Scanner scanner("-= -");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::MINUS_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::MINUS, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanTokensPlusAndPlusEqual)
{
    Scanner scanner("+= +");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::PLUS_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::PLUS, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanTokensStarAndStarEqual)
{
    Scanner scanner("*= *");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::STAR_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::STAR, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanTokensSlashAndSlashEqual)
{
    Scanner scanner("/= /");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::SLASH_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::SLASH, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanTokensBangAndBangEqual)
{
    Scanner scanner("!= !");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::BANG_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::BANG, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanTokensEqualAndEqualEqual)
{
    Scanner scanner("== =");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::EQUAL_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::EQUAL, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanTokensLessAndLessEqual)
{
    Scanner scanner("<= <");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::LESS_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::LESS, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanTokensGreaterAndGreaterEqual)
{
    Scanner scanner(">= >");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::GREATER_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::GREATER, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanSlashSlashComments)
{
    Scanner scanner("/= / // comment test   // // /");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::SLASH_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::SLASH, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 30, 30)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanSlashSlashCommentsWithNewLine)
{
    Scanner scanner("/= / // comment test   // // /\n/=");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::SLASH_EQUAL, 0, 0, 0),
                                                 std::make_shared<Token>(Token::TokenType::SLASH, 0, 3, 3),
                                                 std::make_shared<Token>(Token::TokenType::SLASH_EQUAL, 1, 0, 31),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 1, 2, 33)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanStringWithDoubleQuotes)
{
    Scanner scanner("\"test string\"");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::STRING, 0, 0, 0, UnicodeString("test string")),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 13, 13)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanUnterminatedStringWithDoubleQuotes)
{
    Scanner scanner("\"test string");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    ASSERT_NE(info, std::nullopt);
    EXPECT_EQ(info.value().line(), 0);
    EXPECT_EQ(info.value().column(), 0);
    EXPECT_EQ(info.value().position(), 0);
    // The error covers the string from its opening quote to the end of the line.
    EXPECT_EQ(info.value().end(), 12);
    EXPECT_EQ(info.value().code(), Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    EXPECT_FALSE(info.value().source().isEmpty());
    EXPECT_FALSE(info.value().message().isEmpty());
}

TEST_F(ScannerTests, scanInvalidStringWithLineBreaks0)
{
    Scanner scanner("\"test string\n\"");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    ASSERT_NE(info, std::nullopt);
    EXPECT_EQ(info.value().line(), 0);
    EXPECT_EQ(info.value().column(), 0);
    EXPECT_EQ(info.value().position(), 0);
    // The error covers the string from its opening quote to the end of the line.
    EXPECT_EQ(info.value().end(), 12);
    EXPECT_EQ(info.value().code(), Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    EXPECT_FALSE(info.value().source().isEmpty());
    EXPECT_FALSE(info.value().message().isEmpty());
}

TEST_F(ScannerTests, scanInvalidStringWithLineBreaks1)
{
    Scanner scanner("\"test string\r\"");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    ASSERT_NE(info, std::nullopt);
    EXPECT_EQ(info.value().line(), 0);
    EXPECT_EQ(info.value().column(), 0);
    EXPECT_EQ(info.value().position(), 0);
    // The error covers the string from its opening quote to the end of the line.
    EXPECT_EQ(info.value().end(), 12);
    EXPECT_EQ(info.value().code(), Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    EXPECT_FALSE(info.value().source().isEmpty());
    EXPECT_FALSE(info.value().message().isEmpty());
}

TEST_F(ScannerTests, scanEmptyStringWithDoubleQuotes)
{
    Scanner scanner("\"\"");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::STRING, 0, 0, 0, UnicodeString("")),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 2, 2)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanUnterminatedEmptyStringWithDoubleQuotes)
{
    Scanner scanner("\"");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    ASSERT_NE(info, std::nullopt);
    EXPECT_EQ(info.value().line(), 0);
    EXPECT_EQ(info.value().column(), 0);
    EXPECT_EQ(info.value().position(), 0);
    // The error covers the string from its opening quote to the end of the line.
    EXPECT_EQ(info.value().end(), 1);
    EXPECT_EQ(info.value().code(), Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    EXPECT_FALSE(info.value().source().isEmpty());
    EXPECT_FALSE(info.value().message().isEmpty());
}

TEST_F(ScannerTests, scanIntegerNumber)
{
    Scanner scanner("12345");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, Variant(12345)),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 5, 5)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanInteger64Number)
{
    Scanner scanner("2147483648");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, Variant(2147483648LL)),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 10, 10)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

// T89: the bases, the separators, and the text kept when it is not the one of the value.
TEST_F(ScannerTests, scanNumbersInOtherForms)
{
    const std::vector<std::pair<std::string, Variant>> cases{
        {"0xff", Variant(255)},
        {"0XaB", Variant(171)},
        {"0b1010", Variant(10)},
        {"0B1", Variant(1)},
        {"0o755", Variant(493)},
        {"0O7", Variant(7)},
        {"0x00", Variant(0)},
        {"1_000_000", Variant(1000000)},
        {"0xff_ff", Variant(65535)},
        {"0x7fffffffffffffff", Variant(std::numeric_limits<ikiint64_t>::max())},
        {"3.141_592", Variant(3.141592)},
        {"1_0.5", Variant(10.5)},
        {"01.5", Variant(1.5)},
    };

    for (const auto& [text, value] : cases) {
        SCOPED_TRACE(text);
        Scanner scanner(UnicodeString::fromUTF8(text));
        EXPECT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
        ASSERT_EQ(scanner.tokens()->size(), 2u);
        const auto& token = *scanner.tokens()->front();
        EXPECT_EQ(token.type(), Token::TokenType::NUMBER);
        EXPECT_EQ(token.lexeme(), value);
        EXPECT_EQ(token.written(), text);
        EXPECT_EQ(token.span().end, static_cast<int32_t>(text.size()));
    }

    Scanner plain("255");
    EXPECT_EQ(plain.scanTokens().first, Scanner::StatusType::OK);
    EXPECT_EQ(plain.tokens()->front()->written(), "");
}

TEST_F(ScannerTests, scanWrongNumbers)
{
    using Status = Scanner::StatusType;

    struct Case
    {
        std::string text;
        Status status;
        int32_t start;
        int32_t end;
        // The value with recovery.
        ikiint64_t value;
    };

    const std::vector<Case> cases{
        {"0b102", Status::ERROR_INVALID_DIGIT, 4, 5, 0},
        {"0o8", Status::ERROR_INVALID_DIGIT, 2, 3, 0},
        {"0xfg1", Status::ERROR_INVALID_DIGIT, 3, 4, 0},
        {"0x", Status::ERROR_MISSING_DIGITS, 0, 2, 0},
        {"0b_", Status::ERROR_MISSING_DIGITS, 0, 3, 0},
        {"0x_ff", Status::ERROR_MISPLACED_SEPARATOR, 0, 5, 255},
        {"0xff_", Status::ERROR_MISPLACED_SEPARATOR, 0, 5, 255},
        {"1__0", Status::ERROR_MISPLACED_SEPARATOR, 0, 4, 10},
        {"1_", Status::ERROR_MISPLACED_SEPARATOR, 0, 2, 1},
        {"0755", Status::ERROR_LEADING_ZEROS, 0, 4, 755},
        {"00", Status::ERROR_LEADING_ZEROS, 0, 2, 0},
        {"0x8000000000000000", Status::ERROR_INVALID_NUMBER, 0, 18, 0},
        {"0xffffffffffffffffff", Status::ERROR_INVALID_NUMBER, 0, 20, 0},
        {"9223372036854775808", Status::ERROR_INVALID_NUMBER, 0, 19, 0},
    };

    for (const auto& test : cases) {
        SCOPED_TRACE(test.text);
        const auto source = UnicodeString::fromUTF8(test.text + ";");
        Scanner scanner(source);
        const auto [status, info] = scanner.scanTokens();
        EXPECT_EQ(status, test.status);
        ASSERT_TRUE(info);
        EXPECT_EQ(info->position(), test.start);
        EXPECT_EQ(info->column(), test.start);
        EXPECT_EQ(info->end(), test.end);

        // One error, and the tokens that follow.
        Scanner tolerant(source);
        tolerant.setRecovery(true);
        EXPECT_EQ(tolerant.scanTokens().first, test.status);
        EXPECT_EQ(tolerant.errors().size(), 1u);
        ASSERT_EQ(tolerant.tokens()->size(), 3u);
        EXPECT_EQ(tolerant.tokens()->front()->lexeme(), Variant(test.value));
        EXPECT_EQ(tolerant.tokens()->at(1)->type(), Token::TokenType::SEMICOLON);
    }
}

TEST_F(ScannerTests, scanIntegerNumbers)
{
    Scanner scanner("123 45");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, Variant(123)),
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 4, 4, Variant(45)),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 6, 6)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanDecimalNumber)
{
    Scanner scanner("12345.0");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, Variant(12345.0)),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 7, 7)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanDecimalNumberWithDecimals)
{
    Scanner scanner("12345.678443345");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, Variant(12345.678443345)),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 15, 15)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }

    EXPECT_EQ(scanner.tokens()->at(0)->lexeme().toConstant(objects).p.data.as.ikiReal64, 12345.678443345);
}

TEST_F(ScannerTests, scanBorderCaseDecimalNumbers)
{
    Scanner scanner("12345.0.0");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, Variant(12345.0)),
        std::make_shared<Token>(Token::TokenType::DOT, 0, 7, 7),
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 8, 8, Variant(0)),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 9, 9)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanBorderCaseDecimalNumberWithEqual)
{
    Scanner scanner("12345.=");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, Variant(12345)),
        std::make_shared<Token>(Token::TokenType::DOT, 0, 5, 5),
        std::make_shared<Token>(Token::TokenType::EQUAL, 0, 6, 6),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 7, 7)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanBorderCaseDecimalNumberWithSpace)
{
    Scanner scanner("12345. 6");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, Variant(12345)),
        std::make_shared<Token>(Token::TokenType::DOT, 0, 5, 5),
        std::make_shared<Token>(Token::TokenType::NUMBER, 0, 7, 7, Variant(6)),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 8, 8)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanValidIdentifier)
{
    Scanner scanner("name");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, UnicodeString("name")),
        std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 4, 4)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanInvalidIdentifier)
{
    Scanner scanner("name$");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::ERROR_INVALID_CHARACTER);
    ASSERT_NE(info, std::nullopt);
    EXPECT_EQ(info.value().line(), 0);
    EXPECT_EQ(info.value().column(), 4);
    EXPECT_EQ(info.value().position(), 4);
    EXPECT_EQ(info.value().code(), Scanner::StatusType::ERROR_INVALID_CHARACTER);
    EXPECT_FALSE(info.value().source().isEmpty());
    EXPECT_FALSE(info.value().message().isEmpty());
}

TEST_F(ScannerTests, scanBool)
{
    Scanner scanner("true false");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::TRUE, 0, 0, 0, true),
                                                 std::make_shared<Token>(Token::TokenType::FALSE, 0, 5, 5, false),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 10, 10)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST_F(ScannerTests, scanArrowMinusAndMinusEqual)
{
    Scanner scanner("-> - -= - >");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);

    std::vector<Token::TokenType> types;

    for (const auto& token : *scanner.tokens()) {
        types.push_back(token->type());
    }

    EXPECT_EQ(types,
              (std::vector<Token::TokenType>{Token::TokenType::ARROW,
                                             Token::TokenType::MINUS,
                                             Token::TokenType::MINUS_EQUAL,
                                             Token::TokenType::MINUS,
                                             Token::TokenType::GREATER,
                                             Token::TokenType::END_OF_FILE}));
}

// T44a: an interpolated string is split into its texts and the tokens of its placeholders.
TEST_F(ScannerTests, scanInterpolatedString)
{
    Scanner scanner(R"($"a {x:>8} b {f({1: 2}[1])} {{c}}" $'d')");

    auto [ret, info] = scanner.scanTokens();
    EXPECT_EQ(ret, Scanner::StatusType::OK);

    std::vector<std::pair<Token::TokenType, std::string>> tokens;

    for (const auto& token : *scanner.tokens()) {
        tokens.emplace_back(token->type(), token->lexeme().toString());
    }

    using T = Token::TokenType;
    const std::vector<std::pair<Token::TokenType, std::string>> expected{
        {T::INTERPOLATION_START, "a "},
        {T::IDENTIFIER, "x"},
        {T::FORMAT_SPEC, ">8"},
        {T::INTERPOLATION_MIDDLE, " b "},
        {T::IDENTIFIER, "f"},
        {T::LEFT_PAREN, "none"},
        {T::LEFT_BRACE, "none"},
        {T::NUMBER, "1"},
        {T::COLON, "none"}, // inside a nested brace: not a format specification
        {T::NUMBER, "2"},
        {T::RIGHT_BRACE, "none"},
        {T::LEFT_SQUARE, "none"},
        {T::NUMBER, "1"},
        {T::RIGHT_SQUARE, "none"},
        {T::RIGHT_PAREN, "none"},
        {T::INTERPOLATION_END, " {c}"},
        {T::STRING, "d"}, // without placeholders: a string
        {T::END_OF_FILE, "none"},
    };
    EXPECT_EQ(tokens, expected);
    // The spans: the start covers `$"a {`, the end `} {{c}}"`.
    EXPECT_EQ(scanner.tokens()->front()->span().start, 0);
    EXPECT_EQ(scanner.tokens()->front()->span().end, 5);
    EXPECT_EQ(scanner.tokens()->at(15)->span().end, 34);
}

TEST_F(ScannerTests, scanUnterminatedInterpolatedStringRecovers)
{
    // The line ends inside a placeholder (of a nested interpolated string): one error, and an end for every string.
    Scanner scanner("$\"a {$\"{x\nvar");
    scanner.setRecovery(true);
    auto [ret, info] = scanner.scanTokens();
    EXPECT_EQ(ret, Scanner::StatusType::ERROR_UNTERMINATED_STRING);
    EXPECT_EQ(scanner.errors().size(), 1u);
    std::vector<Token::TokenType> types;

    for (const auto& token : *scanner.tokens()) {
        types.push_back(token->type());
    }

    using T = Token::TokenType;
    EXPECT_EQ(types,
              (std::vector<T>{T::INTERPOLATION_START,
                              T::INTERPOLATION_START,
                              T::IDENTIFIER,
                              T::INTERPOLATION_END,
                              T::INTERPOLATION_END,
                              T::VAR,
                              T::END_OF_FILE}));
}

TEST_F(ScannerTests, scanSingleBraceInInterpolatedString)
{
    Scanner scanner("$\"a } b\"");
    auto [ret, info] = scanner.scanTokens();
    EXPECT_EQ(ret, Scanner::StatusType::ERROR_UNMATCHED_BRACE);
    ASSERT_TRUE(info);
    EXPECT_EQ(info->position(), 4);
}

TEST_F(ScannerTests, scanForeignCommentsAndStrings)
{
    // T84: `#` and backticks are errors that do not stop the scanner, only when it is asked to read them.
    const auto* source = "# one\n# two\nvar x = `a`; # three\n#[deprecated]";
    Scanner plain(source);
    EXPECT_NE(plain.scanTokens().first, Scanner::StatusType::OK);
    EXPECT_TRUE(plain.foreign().empty());

    Scanner scanner(source);
    scanner.setForeign(true);
    EXPECT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);

    // The comments of consecutive lines are one problem, with a fix for each.
    ASSERT_EQ(scanner.foreign().size(), 3u);

    for (const auto& diagnostic : scanner.foreign()) {
        EXPECT_EQ(diagnostic.code, "E0015");
        EXPECT_FALSE(diagnostic.fixes.empty());
    }

    ASSERT_GE(scanner.tokens()->size(), 6u);
    EXPECT_EQ(scanner.tokens()->at(3)->lexeme().toString(), Variant(RawString("a")).toString());
    EXPECT_EQ(scanner.tokens()->at(5)->type(), Token::TokenType::HASH_LEFT_SQUARE);
}
