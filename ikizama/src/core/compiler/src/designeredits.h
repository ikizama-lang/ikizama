#pragma once

// The visual editor (designer.h): the text of a file with its tokens, and the replacements that an operation makes in it.
#include <ikizama/core/common/source.h>
#include <ikizama/core/common/string.h>
#include <ikizama/core/compiler/token.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::core::compiler::designer {

using ::ikizama::core::common::Span;
using ::ikizama::core::common::UnicodeString;

// An operation that cannot be done: why.
struct Refused
{
    std::string reason;
};

std::string utf8(const UnicodeString& text);

UnicodeString utf16(const std::string& text);

bool isSpace(char16_t c);

// The text of a file with its tokens (and their comments), for the places of the members.
class Source
{
public:
    explicit Source(const std::string& text);
    [[nodiscard]] const UnicodeString& text() const;
    [[nodiscard]] int32_t length() const;
    [[nodiscard]] const UnicodeString& newline() const;
    [[nodiscard]] UnicodeString slice(int32_t start, int32_t end) const;
    [[nodiscard]] int32_t lineStart(int32_t offset) const;
    // The line break that ends the line of the offset (the end of the text on the last line).
    [[nodiscard]] int32_t lineEnd(int32_t offset) const;
    [[nodiscard]] int32_t nextLine(int32_t offset) const;
    [[nodiscard]] bool blankBefore(int32_t offset) const;
    [[nodiscard]] bool blankAfter(int32_t offset) const;
    // The line that starts at the offset has only spaces (not the end of the text).
    [[nodiscard]] bool blankLine(int32_t start) const;
    // The columns of the indentation of the line of the offset.
    [[nodiscard]] int indent(int32_t offset, int tab) const;
    [[nodiscard]] int newlinesBetween(int32_t start, int32_t end) const;
    [[nodiscard]] bool contains(int32_t start, int32_t end, char16_t c) const;

    // The first token that starts at the offset or after it (the end of the file when none).
    [[nodiscard]] const Token* tokenFrom(int32_t offset) const;
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& tokens() const;

private:
    UnicodeString m_text;
    UnicodeString m_newline;
    std::vector<std::shared_ptr<Token>> m_tokens;
};

// Where a member is written with its comments: the comments on their own lines right above it (no empty line between)
// and the one after it on its last line.
struct Extent
{
    int32_t start = 0;
    int32_t end = 0;
};

Extent extentOf(const Source& source, const Span& range);

// The replacements of the text made by an operation, in order and never overlapping; one of them can say where the
// object of the result is in its text (a mark).
class Rewrite
{
public:
    explicit Rewrite(const Source& source) : m_source(source)
    {
    }

    // [start, end) becomes text. absorb: the replacements inside it (also the insertions at its ends) were taken into
    // the text (text() of the same range); else only the insertions at its ends may be there. False when it overlaps.
    bool replace(int32_t start, int32_t end, UnicodeString text, std::optional<int32_t> mark, bool absorb);
    void must(int32_t start, int32_t end, UnicodeString text, std::optional<int32_t> mark = {}, bool absorb = false);

    // The text of [start, end) with the replacements inside it; mark: where the mark is in it.
    [[nodiscard]] UnicodeString text(int32_t start, int32_t end, std::optional<int32_t>* mark = nullptr) const;

    // Whether a replacement cuts a span (an error: a replacement of all of it is not), or is an insertion in it.
    [[nodiscard]] bool cuts(const Span& span) const;
    [[nodiscard]] bool empty() const;

private:
    struct Item
    {
        int32_t start = 0;
        int32_t end = 0;
        UnicodeString text;
        std::optional<int32_t> mark;
    };
    const Source& m_source;
    std::vector<Item> m_list;
};

} // namespace ikizama::core::compiler::designer
