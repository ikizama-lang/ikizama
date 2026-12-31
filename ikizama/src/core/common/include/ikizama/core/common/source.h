#pragma once

#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/string.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// A range of source text: [start, end) offsets in UTF-16 code units of SourceFile::text() (the scanner works on
// an ICU UnicodeString). Columns shown to users are computed by SourceFile and count characters (code points),
// not code units: an emoji is one column, not two.
struct Span
{
    int32_t start = 0;
    int32_t end = 0;
    // Index of the source file; 0 while there is only one file per compilation.
    int32_t fileId = 0;

    [[nodiscard]] constexpr int32_t length() const
    {
        return end - start;
    }

    // The smallest span that covers both.
    [[nodiscard]] constexpr Span to(const Span& other) const
    {
        return Span{std::min(start, other.start), std::max(end, other.end), fileId};
    }

    constexpr bool operator==(const Span&) const = default;
};

// 0-based line and column (in characters) of an offset.
struct SourcePosition
{
    ikisize_t line = 0;
    ikisize_t column = 0;

    constexpr bool operator==(const SourcePosition&) const = default;
};

// A source file with its line table. Both "\n" and "\r\n" end a line (D7): lineText() never contains the
// terminator.
class SourceFile
{
public:
    SourceFile(std::string name, UnicodeString text);

    [[nodiscard]] static SourceFile fromUtf8(std::string name, const std::string& text);

    [[nodiscard]] const std::string& name() const
    {
        return m_name;
    }

    [[nodiscard]] const UnicodeString& text() const
    {
        return m_text;
    }

    [[nodiscard]] ikisize_t lineCount() const
    {
        return static_cast<ikisize_t>(m_lineStarts.size());
    }

    // Offset of the first character of a 0-based line.
    [[nodiscard]] int32_t lineStart(ikisize_t line) const;

    // Line and column of an offset (an offset past the end is on the last line).
    [[nodiscard]] SourcePosition position(int32_t offset) const;

    // Text of a 0-based line, without the line terminator; empty for a line out of range.
    [[nodiscard]] UnicodeString lineText(ikisize_t line) const;

    // The text covered by a span.
    [[nodiscard]] UnicodeString text(const Span& span) const;

private:
    std::string m_name;
    UnicodeString m_text;
    std::vector<int32_t> m_lineStarts;
};

} // namespace common
} // namespace core
} // namespace ikizama
