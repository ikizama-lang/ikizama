#include <ikizama/core/compiler/scanner.h>
#include <ikizama/tests/global/printer.h>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

class ScannerReservedIdentifiersTests : public TestWithParam<std::pair<UnicodeString, Token::TokenType>>
{
};

TEST_P(ScannerReservedIdentifiersTests, scanReservedIdentifier)
{
    Scanner scanner(GetParam().first);

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{
        std::make_shared<Token>(GetParam().second,
                                0,
                                0,
                                0,
                                GetParam().second == Token::TokenType::TRUE
                                    ? true
                                    : (GetParam().second == Token::TokenType::FALSE ? false : Variant())),
        std::make_shared<Token>(
            Token::TokenType::END_OF_FILE, 0, GetParam().first.length(), GetParam().first.length())};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

INSTANTIATE_TEST_SUITE_P(ReservedIdentifiers,
                         ScannerReservedIdentifiersTests,
                         Values(std::make_pair("and", Token::TokenType::AND),
                                std::make_pair("as", Token::TokenType::AS),
                                std::make_pair("break", Token::TokenType::BREAK),
                                std::make_pair("class", Token::TokenType::CLASS),
                                std::make_pair("const", Token::TokenType::CONST),
                                std::make_pair("continue", Token::TokenType::CONTINUE),
                                std::make_pair("elif", Token::TokenType::ELIF),
                                std::make_pair("else", Token::TokenType::ELSE),
                                std::make_pair("export", Token::TokenType::EXPORT),
                                std::make_pair("false", Token::TokenType::FALSE),
                                std::make_pair("for", Token::TokenType::FOR),
                                std::make_pair("fun", Token::TokenType::FUN),
                                std::make_pair("if", Token::TokenType::IF),
                                std::make_pair("import", Token::TokenType::IMPORT),
                                std::make_pair("in", Token::TokenType::IN),
                                std::make_pair("namespace", Token::TokenType::NAMESPACE),
                                std::make_pair("none", Token::TokenType::NONE),
                                std::make_pair("or", Token::TokenType::OR),
                                std::make_pair("return", Token::TokenType::RETURN),
                                std::make_pair("super", Token::TokenType::SUPER),
                                std::make_pair("this", Token::TokenType::THIS),
                                std::make_pair("true", Token::TokenType::TRUE),
                                std::make_pair("use", Token::TokenType::USE),
                                std::make_pair("var", Token::TokenType::VAR),
                                std::make_pair("while", Token::TokenType::WHILE),
                                std::make_pair("bool", Token::TokenType::BOOL_TYPE),
                                std::make_pair("int", Token::TokenType::INT_TYPE),
                                std::make_pair("real", Token::TokenType::REAL_TYPE),
                                std::make_pair("string", Token::TokenType::STRING_TYPE)));

TEST(ScannerLogicalOperatorsTests, scanLogicalOperatorOr)
{
    Scanner scanner("or");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::OR, 0, 0, 0, Variant()),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 2, 2)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST(ScannerLogicalOperatorsTests, scanLogicalOperatorOrCLike)
{
    Scanner scanner("||");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::OR, 0, 0, 0, Variant()),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 2, 2)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

// T41: a single `|` is the bitwise operator (it was an invalid character before).
TEST(ScannerLogicalOperatorsTests, scanLogicalOperatorOrSingle)
{
    Scanner scanner("| |");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), 3u);
    EXPECT_EQ(scanner.tokens()->at(0)->type(), Token::TokenType::PIPE);
    EXPECT_EQ(scanner.tokens()->at(1)->type(), Token::TokenType::PIPE);
    EXPECT_EQ(scanner.tokens()->at(1)->position(), 2);
}

TEST(ScannerLogicalOperatorsTests, scanLogicalOperatorAnd)
{
    Scanner scanner("and");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::AND, 0, 0, 0, Variant()),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 3, 3)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

TEST(ScannerLogicalOperatorsTests, scanLogicalOperatorAndCLike)
{
    Scanner scanner("&&");

    auto [ret, info] = scanner.scanTokens();

    std::vector<std::shared_ptr<Token>> expected{std::make_shared<Token>(Token::TokenType::AND, 0, 0, 0, Variant()),
                                                 std::make_shared<Token>(Token::TokenType::END_OF_FILE, 0, 2, 2)};

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(*scanner.tokens()->at(i).get(), *expected.at(i).get());
    }
}

// T41: a single `&` is the bitwise operator (it was an invalid character before).
TEST(ScannerLogicalOperatorsTests, scanLogicalOperatorAndSingle)
{
    Scanner scanner("& &");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    EXPECT_EQ(info, std::nullopt);
    ASSERT_EQ(scanner.tokens()->size(), 3u);
    EXPECT_EQ(scanner.tokens()->at(0)->type(), Token::TokenType::AMPERSAND);
    EXPECT_EQ(scanner.tokens()->at(1)->type(), Token::TokenType::AMPERSAND);
    EXPECT_EQ(scanner.tokens()->at(1)->position(), 2);
}

// T37: `@name` is a label token (lexeme with the `@`); a lone `@` or `@` before a digit is an invalid character.
TEST(ScannerLabelTests, label)
{
    Scanner scanner("@outer_1:");

    auto [ret, info] = scanner.scanTokens();

    EXPECT_EQ(ret, Scanner::StatusType::OK);
    ASSERT_EQ(scanner.tokens()->size(), 3u);
    EXPECT_EQ(scanner.tokens()->at(0)->type(), Token::TokenType::LABEL);
    EXPECT_EQ(scanner.tokens()->at(0)->lexeme().toString(), "@outer_1");
    EXPECT_EQ(scanner.tokens()->at(0)->span().start, 0);
    EXPECT_EQ(scanner.tokens()->at(0)->span().end, 8);
    EXPECT_EQ(scanner.tokens()->at(1)->type(), Token::TokenType::COLON);
}

TEST(ScannerLabelTests, invalidLabels)
{
    for (const auto* source : {"@", "@ outer", "@1"}) {
        Scanner scanner(source);
        auto [ret, info] = scanner.scanTokens();
        EXPECT_EQ(ret, Scanner::StatusType::ERROR_INVALID_CHARACTER) << source;
    }
}

// T25: `::` is one token; `: :` are two colons; `::` in a string is text.
TEST(ScannerQualifiedNamesTests, colonColon)
{
    const auto types = [](const char* source) {
        Scanner scanner(source);
        EXPECT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK) << source;
        std::vector<Token::TokenType> result;

        for (const auto& token : *scanner.tokens()) {
            result.push_back(token->type());
        }

        return result;
    };

    EXPECT_EQ(types("a::b"),
              (std::vector{Token::TokenType::IDENTIFIER,
                           Token::TokenType::COLON_COLON,
                           Token::TokenType::IDENTIFIER,
                           Token::TokenType::END_OF_FILE}));
    EXPECT_EQ(types("a : : b"),
              (std::vector{Token::TokenType::IDENTIFIER,
                           Token::TokenType::COLON,
                           Token::TokenType::COLON,
                           Token::TokenType::IDENTIFIER,
                           Token::TokenType::END_OF_FILE}));
    EXPECT_EQ(types("':::'"), (std::vector{Token::TokenType::STRING, Token::TokenType::END_OF_FILE}));
}
