#pragma once

#include <unicode/regex.h>
#include <unicode/unistr.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// T44: the regular expressions of the module `regex`, on the engine of ICU: used by the library and by the compiler, which
// checks the patterns written in a program.

struct RegexOptions
{
    // Upper and lower case are the same.
    bool ignoreCase = false;
    // `^` and `$` are also the start and the end of each line.
    bool multiline = false;
    // `.` is also a line terminator.
    bool dotAll = false;
};

// Why a pattern is not a regular expression.
struct RegexProblem
{
    std::string message;
    // Where, in UTF-16 code units of the pattern (at most its length).
    std::int32_t offset = 0;
};

// Thrown by a search whose attempts need more memory than the engine may use.
class RegexTooComplex : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// A regular expression, which never changes.
class Regex
{
public:
    using Compiled = std::variant<std::shared_ptr<const Regex>, RegexProblem>;

    [[nodiscard]] static Compiled compile(const icu::UnicodeString& pattern, const RegexOptions& options = {});
    [[nodiscard]] static Compiled compile(std::string_view pattern, const RegexOptions& options = {});

    [[nodiscard]] const icu::RegexPattern& pattern() const
    {
        return *m_pattern;
    }

    // The pattern as it was written, in UTF-8.
    [[nodiscard]] const std::string& text() const
    {
        return m_text;
    }

    // The groups in parentheses, without the whole match.
    [[nodiscard]] std::int32_t groupCount() const
    {
        return m_groupCount;
    }

    // The number of the group `(?<name>...)`; nullopt when there is none.
    [[nodiscard]] std::optional<std::int32_t> groupNumber(std::string_view name) const;

private:
    std::unique_ptr<icu::RegexPattern> m_pattern;
    std::string m_text;
    std::int32_t m_groupCount = 0;
};

// The matches of a regular expression in a text, one after the other. The positions are in UTF-16 code units.
class RegexSearch
{
public:
    // step is called from time to time by a search that tries many ways (about every STEP_ATTEMPTS attempts): what it throws
    // ends the search and goes on to the caller.
    static constexpr int STEP_ATTEMPTS = 10'000;

    RegexSearch(std::shared_ptr<const Regex> regex, std::string_view text, std::function<void()> step = {});
    RegexSearch(const RegexSearch&) = delete;
    RegexSearch& operator=(const RegexSearch&) = delete;

    // The next match, after the last one.
    [[nodiscard]] bool find();
    // The first match that starts at a position or after it.
    [[nodiscard]] bool findFrom(std::int32_t position);
    // Whether the whole text is a match.
    [[nodiscard]] bool matches();

    [[nodiscard]] const icu::UnicodeString& text() const
    {
        return m_text;
    }

    // A part of the text, in UTF-8.
    [[nodiscard]] std::string text(std::int32_t start, std::int32_t end) const;

    // Of the last match: a group by its number, 0 for the whole match; the start is -1 for a group that took no part in it.
    [[nodiscard]] std::int32_t start(std::int32_t group = 0) const;
    [[nodiscard]] std::int32_t end(std::int32_t group = 0) const;
    [[nodiscard]] std::optional<std::string> group(std::int32_t number) const;

private:
    std::shared_ptr<const Regex> m_regex;
    icu::UnicodeString m_text;
    std::unique_ptr<icu::RegexMatcher> m_matcher;
    std::function<void()> m_step;
    std::exception_ptr m_stopped;

    static UBool U_CALLCONV onStep(const void* context, std::int32_t steps);
    void check(UErrorCode status);
};

// What replaces a match: a text where `$1` or `${1}` is a group, `${name}` a group by its name, `$0` the whole match and
// `$$` a `$`.
class RegexReplacement
{
public:
    // The parts of the template, or what is wrong with it.
    [[nodiscard]] static std::variant<RegexReplacement, std::string> parse(std::string_view text, const Regex& regex);

    // Adds what replaces the last match of a search.
    void append(std::string& out, const RegexSearch& search) const;

private:
    // A text, or the number of a group.
    std::vector<std::variant<std::string, std::int32_t>> m_parts;
};

// The text with a `\` before each character that means something in a pattern.
[[nodiscard]] std::string escapeRegex(std::string_view text);

} // namespace common
} // namespace core
} // namespace ikizama
