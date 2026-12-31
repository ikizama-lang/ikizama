#include <ikizama/core/common/source.h>

#include <iterator>

using namespace ikizama::core::common;

SourceFile::SourceFile(std::string name, UnicodeString text) : m_name(std::move(name)), m_text(std::move(text))
{
    m_lineStarts.push_back(0);

    for (int32_t i = 0; i < m_text.length(); ++i) {
        if (m_text.charAt(i) == u'\n') {
            m_lineStarts.push_back(i + 1);
        }
    }
}

SourceFile SourceFile::fromUtf8(std::string name, const std::string& text)
{
    return SourceFile(std::move(name), UnicodeString::fromUTF8(text));
}

int32_t SourceFile::lineStart(ikisize_t line) const
{
    if (line < 0 || line >= lineCount()) {
        return m_text.length();
    }

    return m_lineStarts[static_cast<std::size_t>(line)];
}

SourcePosition SourceFile::position(int32_t offset) const
{
    offset = std::clamp(offset, 0, m_text.length());

    // The last line start <= offset.
    const auto it = std::upper_bound(m_lineStarts.begin(), m_lineStarts.end(), offset);
    const auto line = static_cast<ikisize_t>(std::distance(m_lineStarts.begin(), it) - 1);
    const auto start = m_lineStarts[static_cast<std::size_t>(line)];

    return SourcePosition{line, m_text.countChar32(start, offset - start)};
}

UnicodeString SourceFile::lineText(ikisize_t line) const
{
    if (line < 0 || line >= lineCount()) {
        return {};
    }

    const auto start = lineStart(line);
    auto end = line + 1 < lineCount() ? lineStart(line + 1) - 1 : m_text.length(); // without "\n"

    if (end > start && m_text.charAt(end - 1) == u'\r') {
        --end;
    }

    return UnicodeString(m_text, start, end - start);
}

UnicodeString SourceFile::text(const Span& span) const
{
    const auto start = std::clamp(span.start, 0, m_text.length());
    const auto end = std::clamp(span.end, start, m_text.length());
    return UnicodeString(m_text, start, end - start);
}
