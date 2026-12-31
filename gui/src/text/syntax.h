#pragma once

// U29: the colors of the syntax of a text being edited (docs/textedit.md, "Styles"): a small lexer described by data
// (the words, the comments, the strings of a language), run a line at a time. What a line leaves open (a comment of more
// lines, a string of more lines) is its state at the end, the state at the start of the next line: an editor highlights a
// paragraph from the state of the one before, and after a change only what follows until the states are the same again.
// No regular expressions: a word, a number, a comment, a string or an attribute is found by its first characters.
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ikizama::gui {

enum class SyntaxKind : std::uint8_t {
    Keyword,
    Type,
    Constant,
    Number,
    String,
    Comment,
    Function,
    Attribute,
};

inline constexpr std::size_t SYNTAX_KINDS = 8;

struct SyntaxRules
{
    // Words of their kind (compared as they are written).
    std::vector<std::string> keywords;
    std::vector<std::string> types;
    std::vector<std::string> constants;
    // A comment to the end of the line (`//`, `#`); empty: none.
    std::string lineComment;
    // A comment of more lines (`/*`, `*/`); empty: none. Nested: a `/*` inside opens one more (as in Ikizama and Rust).
    std::string blockCommentStart;
    std::string blockCommentEnd;
    bool nestedComments = false;
    // The delimiters of the strings on one line (`"`, `'`): the same one closes it; after the escape (`\`) a character
    // is part of the string.
    std::vector<std::string> strings;
    // The delimiters of the strings of more lines (`"""`), tried before the others.
    std::vector<std::string> multilineStrings;
    // Written just before a delimiter, part of the string (`r"..."`, `b"..."`, `$"..."`).
    std::vector<std::string> stringPrefixes;
    std::string escape = "\\";
    // A number starts with a digit (and goes on with letters, digits, `_` and `.` followed by a digit: `0x1F`, `1_000`,
    // `2.5e3`).
    bool numbers = true;
    // A name that starts with a capital letter is a type.
    bool capitalizedTypes = false;
    // A name followed by `(` is a function.
    bool functions = false;
    // An attribute, from these characters to the `]` that closes them (`#[`); empty: none.
    std::string attributeStart;

    [[nodiscard]] bool operator==(const SyntaxRules&) const = default;
};

// A piece of a line of a kind, in bytes of the line.
struct SyntaxRun
{
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    SyntaxKind kind = SyntaxKind::Keyword;

    friend bool operator==(const SyntaxRun&, const SyntaxRun&) = default;
};

// What is open at the end of a line: 0 nothing; a comment of more lines (its depth); a string of more lines (the index
// of its delimiter).
using SyntaxState = std::uint32_t;

class SyntaxHighlighter
{
public:
    explicit SyntaxHighlighter(SyntaxRules rules);
    // (The sets of the words point into the rules.)
    SyntaxHighlighter(const SyntaxHighlighter&) = delete;
    SyntaxHighlighter& operator=(const SyntaxHighlighter&) = delete;

    [[nodiscard]] const SyntaxRules& rules() const
    {
        return m_rules;
    }

    // The runs of the line (UTF-8, without its line feed), in order, added to `runs`, after the state of the line
    // before; returns the state at its end.
    SyntaxState highlight(std::string_view line, SyntaxState state, std::vector<SyntaxRun>& runs) const;

private:
    // Inside a comment of more lines from `at`: where it ends (the line's size when it does not) and the depth then.
    std::size_t blockCommentEnd(std::string_view line, std::size_t at, SyntaxState& depth) const;
    // Inside a string whose delimiter is `close` from `at`: after its end (npos when it does not end on the line).
    [[nodiscard]] std::size_t stringEnd(std::string_view line, std::size_t at, std::string_view close) const;

    SyntaxRules m_rules;
    std::unordered_set<std::string_view> m_keywords;
    std::unordered_set<std::string_view> m_types;
    std::unordered_set<std::string_view> m_constants;
};

} // namespace ikizama::gui
