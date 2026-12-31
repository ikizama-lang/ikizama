// T65: the helpers of the `bytes` values (bytes.h).

#include <ikizama/core/common/bytes.h>

#include <gtest/gtest.h>

#include <string>

using namespace ::ikizama::core::common;

namespace {

std::string allBytes()
{
    std::string bytes;

    for (int i = 0; i < 256; ++i) {
        bytes += static_cast<char>(i);
    }

    return bytes;
}

} // namespace

TEST(BytesTests, literalOfTheBytes)
{
    EXPECT_EQ(bytesLiteral(""), "b\"\"");
    EXPECT_EQ(bytesLiteral("GIF89a"), "b\"GIF89a\"");
    EXPECT_EQ(bytesLiteral("\"\\\n\r\t'"), "b\"\\\"\\\\\\n\\r\\t'\"");
    EXPECT_EQ(bytesLiteral(std::string("\x00\x1f\x7f\x80\xff", 5)), "b\"\\x00\\x1f\\x7f\\x80\\xff\"");
    // Every byte has a form, and the printable ASCII characters are themselves.
    const auto literal = bytesLiteral(allBytes());
    EXPECT_NE(literal.find(" !\\\"#"), std::string::npos);
    EXPECT_NE(literal.find("0123456789"), std::string::npos);
    EXPECT_NE(literal.find("xyz{|}~\\x7f"), std::string::npos);
}

TEST(BytesTests, literalOfAText)
{
    EXPECT_EQ(stringLiteral(""), "\"\"");
    EXPECT_EQ(stringLiteral("\"\\\n\r\t'日本"), "\"\\\"\\\\\\n\\r\\t'日本\"");
    EXPECT_EQ(stringLiteral(std::string("\x00\x1b\x7f", 3)), "\"\\u{00}\\u{1b}\\u{7f}\"");
}

TEST(BytesTests, validUtf8)
{
    EXPECT_EQ(invalidUtf8(""), std::nullopt);
    EXPECT_EQ(invalidUtf8("plain"), std::nullopt);
    EXPECT_EQ(invalidUtf8("日本語 😀"), std::nullopt);
    // The largest code point, and the ones around the surrogates.
    EXPECT_EQ(invalidUtf8("\xf4\x8f\xbf\xbf"), std::nullopt);
    EXPECT_EQ(invalidUtf8("\xed\x9f\xbf\xee\x80\x80"), std::nullopt);
}

TEST(BytesTests, invalidUtf8)
{
    // A continuation byte alone, bytes that are never UTF-8, overlong forms, surrogates, above 10FFFF, truncated.
    EXPECT_EQ(invalidUtf8("a\x80"), 1u);
    EXPECT_EQ(invalidUtf8("\xc0\x80"), 0u);
    EXPECT_EQ(invalidUtf8("\xc1\xbf"), 0u);
    EXPECT_EQ(invalidUtf8("ok\xe0\x80\x80"), 2u);
    EXPECT_EQ(invalidUtf8("\xf0\x80\x80\x80"), 0u);
    EXPECT_EQ(invalidUtf8("\xed\xa0\x80"), 0u);
    EXPECT_EQ(invalidUtf8("\xf4\x90\x80\x80"), 0u);
    EXPECT_EQ(invalidUtf8("\xf5\x80\x80\x80"), 0u);
    EXPECT_EQ(invalidUtf8("\xff"), 0u);
    EXPECT_EQ(invalidUtf8("ab\xe6\x97"), 2u);
    EXPECT_EQ(invalidUtf8("\xe6\x97x"), 0u);
}

TEST(BytesTests, lossyUtf8ReplacesTheMaximalInvalidParts)
{
    const std::string replacement = "\xef\xbf\xbd";
    EXPECT_EQ(lossyUtf8("日本"), "日本");
    EXPECT_EQ(lossyUtf8("a\x80"
                        "b"),
              "a" + replacement + "b");
    // A truncated sequence is one part; a byte that cannot start one is a part of its own.
    EXPECT_EQ(lossyUtf8("\xe6\x97!"), replacement + "!");
    EXPECT_EQ(lossyUtf8("\xf0\x9f\x98"), replacement);
    EXPECT_EQ(lossyUtf8("\xed\xa0\x80"), replacement + replacement + replacement);
    EXPECT_EQ(lossyUtf8("\xc0\xaf"), replacement + replacement);
    EXPECT_EQ(lossyUtf8("\xf4\x90\x80\x80"), replacement + replacement + replacement + replacement);
    EXPECT_EQ(invalidUtf8(lossyUtf8(allBytes())), std::nullopt);
}
