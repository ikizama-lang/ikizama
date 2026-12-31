// T44a: the format specifications (interpolated strings, strings::format) and the templates of strings::format.

#include <ikizama/core/common/formatting.h>

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <map>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::common::formatting;

namespace {

std::string format(const Variant& value, const std::string& spec)
{
    return formatValue(value, parseSpec(spec), spec);
}

// The message of the FormatError of a call, or "" when there is none.
template <typename F>
std::string errorOf(F&& call)
{
    try {
        call();
    } catch (const FormatError& error) {
        return error.what();
    }

    return "";
}

} // namespace

TEST(FormattingTests, parsesTheParts)
{
    const auto spec = parseSpec("*^+10.3e");
    EXPECT_EQ(spec.fill, U'*');
    EXPECT_EQ(spec.align, '^');
    EXPECT_TRUE(spec.plus);
    EXPECT_FALSE(spec.zero);
    EXPECT_EQ(spec.width, 10);
    EXPECT_EQ(spec.precision, 3);
    EXPECT_EQ(spec.kind, 'e');
    EXPECT_TRUE(parseSpec("").empty());
    // A fill outside of ASCII.
    EXPECT_EQ(parseSpec("・<5").fill, U'・');
}

TEST(FormattingTests, zeroFlagAndWidth)
{
    const auto spec = parseSpec("+08");
    EXPECT_TRUE(spec.plus);
    EXPECT_TRUE(spec.zero);
    EXPECT_EQ(spec.width, 8);
}

TEST(FormattingTests, invalidSpecifications)
{
    EXPECT_NE(errorOf([] { std::ignore = parseSpec("zz"); }).find("unexpected `z`"), std::string::npos);
    EXPECT_NE(errorOf([] { std::ignore = parseSpec(".x"); }).find("without the digits"), std::string::npos);
    EXPECT_NE(errorOf([] { std::ignore = parseSpec("1000"); }).find("too large"), std::string::npos);
    EXPECT_NE(errorOf([] { std::ignore = parseSpec(".1000"); }).find("too large"), std::string::npos);
    EXPECT_NE(errorOf([] { std::ignore = parseSpec("<05"); }).find("both an alignment and `0`"), std::string::npos);
    // `5<` is a fill and an alignment; a third `>` is not.
    EXPECT_EQ(parseSpec("5<").fill, U'5');
    EXPECT_NE(errorOf([] { std::ignore = parseSpec(">>>"); }).find("unexpected `>`"), std::string::npos);
}

TEST(FormattingTests, specificationsThatDoNotApplyToTheType)
{
    EXPECT_EQ(errorOf([] { checkSpec(parseSpec(".2"), ".2", ValueKind::Int); }),
              "`.2` (the precision) does not apply to a value of type `int`");
    EXPECT_NE(errorOf([] { checkSpec(parseSpec("x"), "x", ValueKind::Real); }).find("`x`"), std::string::npos);
    EXPECT_NE(errorOf([] { checkSpec(parseSpec("e"), "e", ValueKind::Int); }).find("`e`"), std::string::npos);
    EXPECT_NE(errorOf([] { checkSpec(parseSpec("+"), "+", ValueKind::String); }).find("`+`"), std::string::npos);
    EXPECT_NE(errorOf([] { checkSpec(parseSpec("05"), "05", ValueKind::Bool); }).find("`0`"), std::string::npos);
    EXPECT_NE(errorOf([] { checkSpec(parseSpec(""), "", ValueKind::Other); }).find("cannot be formatted"),
              std::string::npos);
    EXPECT_EQ(errorOf([] { checkSpec(parseSpec(">8.2"), ">8.2", ValueKind::String); }), "");
    EXPECT_EQ(errorOf([] { checkSpec(parseSpec("^9"), "^9", ValueKind::None); }), "");
}

TEST(FormattingTests, defaultsAreTheTextOfPrint)
{
    EXPECT_EQ(format(Variant(), ""), "none");
    EXPECT_EQ(format(Variant(true), ""), "true");
    EXPECT_EQ(format(Variant(ikiint64_t{-42}), ""), "-42");
    EXPECT_EQ(format(Variant(2.5), ""), "2.5");
    EXPECT_EQ(format(Variant(2.0), ""), "2");
    EXPECT_EQ(format(Variant(RawString("日本")), ""), "日本");
}

TEST(FormattingTests, alignment)
{
    EXPECT_EQ(format(Variant(ikiint64_t{7}), "4"), "   7");   // numbers on the right
    EXPECT_EQ(format(Variant(RawString("ab")), "4"), "ab  "); // the rest on the left
    EXPECT_EQ(format(Variant(ikiint64_t{7}), "<4"), "7   ");
    EXPECT_EQ(format(Variant(RawString("ab")), ">4"), "  ab");
    EXPECT_EQ(format(Variant(RawString("ab")), "^5"), " ab  ");
    EXPECT_EQ(format(Variant(RawString("ab")), "*^6"), "**ab**");
    EXPECT_EQ(format(Variant(RawString("ab")), "・>4"), "・・ab");
    // Widths count characters, not bytes.
    EXPECT_EQ(format(Variant(RawString("日本")), ">4"), "  日本");
    // A value longer than the width is not cut.
    EXPECT_EQ(format(Variant(RawString("abcdef")), "3"), "abcdef");
    EXPECT_EQ(format(Variant(true), ">6"), "  true");
}

TEST(FormattingTests, numbers)
{
    EXPECT_EQ(format(Variant(ikiint64_t{42}), "+"), "+42");
    EXPECT_EQ(format(Variant(ikiint64_t{-42}), "+"), "-42");
    EXPECT_EQ(format(Variant(ikiint64_t{0}), "+"), "+0");
    EXPECT_EQ(format(Variant(ikiint64_t{-42}), "06"), "-00042");
    EXPECT_EQ(format(Variant(ikiint64_t{42}), "+06"), "+00042");
    EXPECT_EQ(format(Variant(ikiint64_t{255}), "x"), "ff");
    EXPECT_EQ(format(Variant(ikiint64_t{255}), "X"), "FF");
    EXPECT_EQ(format(Variant(ikiint64_t{-255}), "x"), "-ff");
    EXPECT_EQ(format(Variant(ikiint64_t{5}), "08b"), "00000101");
    EXPECT_EQ(format(Variant(std::numeric_limits<ikiint64_t>::min()), "x"), "-8000000000000000");
    EXPECT_EQ(format(Variant(std::numeric_limits<ikiint64_t>::min()), ""), "-9223372036854775808");
}

TEST(FormattingTests, reals)
{
    EXPECT_EQ(format(Variant(3.14159), ".2"), "3.14");
    EXPECT_EQ(format(Variant(2.5), ".0"), "2"); // to even
    EXPECT_EQ(format(Variant(3.5), ".0"), "4");
    EXPECT_EQ(format(Variant(-0.004), ".2"), "-0.00");
    EXPECT_EQ(format(Variant(1.0), "f"), "1");
    EXPECT_EQ(format(Variant(1.0), ".3f"), "1.000");
    EXPECT_EQ(format(Variant(1234.5), "e"), "1.2345e+03");
    EXPECT_EQ(format(Variant(1234.5), ".1e"), "1.2e+03");
    EXPECT_EQ(format(Variant(3.14159), "+8.2"), "   +3.14");
    EXPECT_EQ(format(Variant(-3.14159), "08.2"), "-0003.14");
    EXPECT_EQ(format(Variant(1e300), ".1").size(), 303u);
    EXPECT_EQ(format(Variant(std::numeric_limits<double>::infinity()), ".2"), "inf");
    EXPECT_EQ(format(Variant(std::nan("")), "+"), "nan");
}

TEST(FormattingTests, stringsArePrecisionTruncated)
{
    EXPECT_EQ(format(Variant(RawString("abcdef")), ".3"), "abc");
    EXPECT_EQ(format(Variant(RawString("ひらがな")), ".2"), "ひら");
    EXPECT_EQ(format(Variant(RawString("ab")), ".5"), "ab");
    EXPECT_EQ(format(Variant(RawString("ひらがな")), ">4.2"), "  ひら");
}

TEST(FormattingTests, templates)
{
    const std::map<std::string, RawString> values{{"0", "Hana"}, {"1", "12"}, {"name", "Soa"}};
    const auto lookup = [&](const std::string& key) -> RawString {
        const auto it = values.find(key);

        if (it == values.end()) {
            throw FormatError("no " + key);
        }

        return it->second;
    };
    EXPECT_EQ(formatTemplate("{0} has {1} HP", lookup), "Hana has 12 HP");
    EXPECT_EQ(formatTemplate("{} has {} HP", lookup), "Hana has 12 HP");
    EXPECT_EQ(formatTemplate("[{name:>5}] [{1:^6}]", lookup), "[  Soa] [  12  ]");
    EXPECT_EQ(formatTemplate("{{{0}}}", lookup), "{Hana}");
    EXPECT_EQ(formatTemplate("", lookup), "");
    EXPECT_EQ(formatTemplate("日本 {0}", lookup), "日本 Hana");
    EXPECT_EQ(errorOf([&] { std::ignore = formatTemplate("{2}", lookup); }), "no 2");
    EXPECT_NE(errorOf([&] { std::ignore = formatTemplate("a } b", lookup); }).find("`}` without its `{`"),
              std::string::npos);
    EXPECT_NE(errorOf([&] { std::ignore = formatTemplate("a { b", lookup); }).find("`{` without its `}`"),
              std::string::npos);
    EXPECT_NE(errorOf([&] { std::ignore = formatTemplate("{a b}", lookup); }).find("is not valid"), std::string::npos);
    EXPECT_NE(errorOf([&] { std::ignore = formatTemplate("{0:+}", lookup); }).find("`+`"), std::string::npos);
}

TEST(FormattingTests, kinds)
{
    EXPECT_EQ(kindOf(Type(VariableType::Int)), ValueKind::Int);
    EXPECT_EQ(kindOf(Type::list(Type(VariableType::Int))), ValueKind::Other);
    EXPECT_EQ(kindOf(Variant(UnicodeString(u"x"))), ValueKind::String);
    EXPECT_EQ(codePointCount("日本a"), 3);
}
