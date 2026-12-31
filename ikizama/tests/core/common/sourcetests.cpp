#include <ikizama/core/common/source.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;

namespace {

std::string toUtf8(const UnicodeString& str)
{
    std::string result;
    str.toUTF8String(result);
    return result;
}

} // namespace

TEST(SourceFileTests, linesWithLfAndCrLfAreTheSame)
{
    const auto lf = SourceFile::fromUtf8("lf.iki", "var a;\nprint a;\n\nend");
    const auto crlf = SourceFile::fromUtf8("crlf.iki", "var a;\r\nprint a;\r\n\r\nend");

    for (const auto* source : {&lf, &crlf}) {
        ASSERT_EQ(source->lineCount(), 4);
        EXPECT_EQ(toUtf8(source->lineText(0)), "var a;");
        EXPECT_EQ(toUtf8(source->lineText(1)), "print a;");
        EXPECT_EQ(toUtf8(source->lineText(2)), "");
        EXPECT_EQ(toUtf8(source->lineText(3)), "end");
        EXPECT_EQ(toUtf8(source->lineText(4)), "");
    }

    // The same character has the same line and column with both terminators.
    EXPECT_EQ(lf.position(lf.text().indexOf(u'p')), (SourcePosition{1, 0}));
    EXPECT_EQ(crlf.position(crlf.text().indexOf(u'p')), (SourcePosition{1, 0}));
    EXPECT_EQ(lf.position(lf.text().indexOf(u"end")), (SourcePosition{3, 0}));
    EXPECT_EQ(crlf.position(crlf.text().indexOf(u"end")), (SourcePosition{3, 0}));
}

TEST(SourceFileTests, columnsCountCharactersNotCodeUnits)
{
    // "😀" is two UTF-16 code units (and four UTF-8 bytes), "日本" two characters of one code unit each.
    const auto source = SourceFile::fromUtf8("unicode.iki", "print '😀日本' + x;");
    const auto x = source.text().indexOf(u'x');

    EXPECT_EQ(x, 15);
    EXPECT_EQ(source.position(x), (SourcePosition{0, 14}));
    EXPECT_EQ(toUtf8(source.text(Span{6, 12})), "'😀日本'");
}

TEST(SourceFileTests, offsetsOutOfRangeAreClamped)
{
    const auto source = SourceFile::fromUtf8("short.iki", "ab\ncd");

    EXPECT_EQ(source.position(-5), (SourcePosition{0, 0}));
    EXPECT_EQ(source.position(100), (SourcePosition{1, 2}));
    EXPECT_EQ(source.lineStart(1), 3);
    EXPECT_EQ(toUtf8(source.text(Span{4, 100})), "d");
}

TEST(SpanTests, toCoversBothSpans)
{
    EXPECT_EQ((Span{5, 8}.to(Span{2, 3})), (Span{2, 8}));
    EXPECT_EQ((Span{2, 8}.length()), 6);
}
