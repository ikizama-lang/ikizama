#include "designeredits.h"

#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>
#include <memory>

namespace ikizama::core::compiler::designer {

std::string utf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

UnicodeString utf16(const std::string& text)
{
    return UnicodeString::fromUTF8(text);
}

bool isSpace(char16_t c)
{
    return c == u' ' || c == u'\t' || c == u'\r';
}

Source::Source(const std::string& text) : m_text(utf16(text))
{
    Scanner scanner(m_text);
    scanner.setRecovery(true);
    std::ignore = scanner.scanTokens();

    if (scanner.tokens()) {
        m_tokens = *scanner.tokens();
    }

    m_newline = UnicodeString(text.find("\r\n") != std::string::npos ? u"\r\n" : u"\n");
}

const UnicodeString& Source::text() const
{
    return m_text;
}

int32_t Source::length() const
{
    return m_text.length();
}

const UnicodeString& Source::newline() const
{
    return m_newline;
}

UnicodeString Source::slice(int32_t start, int32_t end) const
{
    return UnicodeString(m_text, start, end - start);
}

int32_t Source::lineStart(int32_t offset) const
{
    while (offset > 0 && m_text.charAt(offset - 1) != u'\n') {
        --offset;
    }

    return offset;
}

int32_t Source::lineEnd(int32_t offset) const
{
    while (offset < length() && m_text.charAt(offset) != u'\n') {
        ++offset;
    }

    return offset;
}

int32_t Source::nextLine(int32_t offset) const
{
    const auto end = lineEnd(offset);
    return end < length() ? end + 1 : end;
}

bool Source::blankBefore(int32_t offset) const
{
    for (auto i = lineStart(offset); i < offset; ++i) {
        if (!isSpace(m_text.charAt(i))) {
            return false;
        }
    }

    return true;
}

bool Source::blankAfter(int32_t offset) const
{
    for (auto i = offset; i < lineEnd(offset); ++i) {
        if (!isSpace(m_text.charAt(i))) {
            return false;
        }
    }

    return true;
}

bool Source::blankLine(int32_t start) const
{
    return start < length() && blankAfter(start);
}

int Source::indent(int32_t offset, int tab) const
{
    int columns = 0;

    for (auto i = lineStart(offset); i < length(); ++i) {
        const auto c = m_text.charAt(i);

        if (c == u' ') {
            ++columns;
        }
        else if (c == u'\t') {
            columns += tab;
        }
        else {
            break;
        }
    }

    return columns;
}

int Source::newlinesBetween(int32_t start, int32_t end) const
{
    int count = 0;

    for (auto i = start; i < end; ++i) {
        count += m_text.charAt(i) == u'\n' ? 1 : 0;
    }

    return count;
}

bool Source::contains(int32_t start, int32_t end, char16_t c) const
{
    for (auto i = start; i < end; ++i) {
        if (m_text.charAt(i) == c) {
            return true;
        }
    }

    return false;
}

const Token* Source::tokenFrom(int32_t offset) const
{
    const auto it = std::lower_bound(m_tokens.begin(), m_tokens.end(), offset, [](const auto& token, int32_t at) {
        return token->span().start < at;
    });
    return it == m_tokens.end() ? nullptr : it->get();
}

const std::vector<std::shared_ptr<Token>>& Source::tokens() const
{
    return m_tokens;
}

Extent extentOf(const Source& source, const Span& range)
{
    Extent extent{range.start, range.end};

    if (const auto* first = source.tokenFrom(range.start); first && first->span().start == range.start) {
        const auto& comments = first->comments();
        auto next = range.start;

        for (auto it = comments.rbegin(); it != comments.rend(); ++it) {
            if (!it->ownLine || source.newlinesBetween(it->span.end, next) > 1) {
                break;
            }

            extent.start = it->span.start;
            next = it->span.start;
        }
    }

    if (const auto* after = source.tokenFrom(range.end)) {
        const auto& comments = after->comments();

        if (!comments.empty() && !comments.front().ownLine &&
            source.newlinesBetween(range.end, comments.front().span.start) == 0) {
            extent.end = comments.front().span.end;
        }
    }

    return extent;
}

bool Rewrite::replace(int32_t start, int32_t end, UnicodeString text, std::optional<int32_t> mark, bool absorb)
{
    const bool insertion = start == end;

    for (const auto& other : m_list) {
        const bool otherInsertion = other.start == other.end;

        if (insertion) {
            if (other.start < start && start < other.end) {
                return false;
            }

            continue;
        }

        const bool inside = other.start >= start && other.end <= end;

        if (inside) {
            if (!absorb && !(otherInsertion && (other.start == start || other.start == end))) {
                return false;
            }

            continue;
        }

        if (other.end > start && other.start < end) {
            return false;
        }
    }

    if (absorb) {
        std::erase_if(m_list, [&](const Item& other) { return other.start >= start && other.end <= end; });
    }

    m_list.push_back(Item{start, end, std::move(text), mark});
    // In order; an insertion before a replacement that starts at the same place, the insertions at one place in the
    // order they were made.
    std::stable_sort(m_list.begin(), m_list.end(), [](const Item& a, const Item& b) {
        if (a.start != b.start) {
            return a.start < b.start;
        }

        return a.start == a.end && b.start != b.end;
    });
    return true;
}

void Rewrite::must(int32_t start, int32_t end, UnicodeString text, std::optional<int32_t> mark, bool absorb)
{
    if (!replace(start, end, std::move(text), mark, absorb)) {
        throw Refused{"the operation changes the same text twice"};
    }
}

UnicodeString Rewrite::text(int32_t start, int32_t end, std::optional<int32_t>* mark) const
{
    UnicodeString result;
    auto position = start;

    for (const auto& item : m_list) {
        if (item.start < start || item.end > end) {
            continue;
        }

        result += m_source.slice(position, item.start);

        if (item.mark && mark != nullptr) {
            *mark = result.length() + *item.mark;
        }

        result += item.text;
        position = item.end;
    }

    result += m_source.slice(position, end);
    return result;
}

bool Rewrite::cuts(const Span& span) const
{
    const auto end = std::max(span.end, span.start + 1);
    return std::any_of(m_list.begin(), m_list.end(), [&](const Item& item) {
        if (item.start == item.end) {
            return span.start < item.start && item.start < end;
        }

        const bool overlaps = item.start < end && span.start < item.end;
        return overlaps && !(item.start <= span.start && end <= item.end);
    });
}

bool Rewrite::empty() const
{
    return m_list.empty();
}

} // namespace ikizama::core::compiler::designer
