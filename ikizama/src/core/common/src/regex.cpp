#include <ikizama/core/common/regex.h>

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;

namespace {

// The memory for the attempts of a search (bytes); ICU stops at 8 MB, some hundred thousand characters for `(a|b)*`.
constexpr std::int32_t STACK_LIMIT = 64 * 1024 * 1024;

icu::UnicodeString toIcu(std::string_view text)
{
    return icu::UnicodeString::fromUTF8(icu::StringPiece(text.data(), static_cast<std::int32_t>(text.size())));
}

std::string problemText(UErrorCode status)
{
    switch (status) {
        case U_REGEX_BAD_ESCAPE_SEQUENCE:
            return "unknown escape sequence";
        case U_REGEX_PROPERTY_SYNTAX:
            return "unknown Unicode property";
        case U_REGEX_UNIMPLEMENTED:
            return "this syntax is not supported";
        case U_REGEX_MISMATCHED_PAREN:
            return "a parenthesis without the other one";
        case U_REGEX_NUMBER_TOO_BIG:
            return "the number is too big";
        case U_REGEX_BAD_INTERVAL:
            return "a repetition is written `{2}`, `{2,}` or `{2,5}`";
        case U_REGEX_MAX_LT_MIN:
            return "the maximum of the repetition is less than its minimum";
        case U_REGEX_INVALID_BACK_REF:
            return "there is no such group";
        case U_REGEX_INVALID_FLAG:
            return "unknown option";
        case U_REGEX_LOOK_BEHIND_LIMIT:
            return "the length of a look-behind must have a limit (no `*` or `+` in it)";
        case U_REGEX_SET_CONTAINS_STRING:
            return "a set in brackets cannot contain strings";
        case U_REGEX_MISSING_CLOSE_BRACKET:
            return "a `[` without its `]`";
        case U_REGEX_INVALID_RANGE:
            return "the range ends before its start";
        case U_REGEX_INVALID_CAPTURE_GROUP_NAME:
            return "the name of a group has only the letters a-z and A-Z and digits, starts with a letter and is used once";
        case U_REGEX_PATTERN_TOO_BIG:
        case U_REGEX_STACK_OVERFLOW:
            return "the pattern is too big";
        default:
            return "syntax error";
    }
}

// The place of an error of ICU: a line, from 1, and a character in it, in code points.
std::int32_t problemOffset(const icu::UnicodeString& pattern, const UParseError& error)
{
    std::int32_t offset = 0;

    for (std::int32_t line = 1; line < error.line && offset < pattern.length();) {
        const auto c = pattern.char32At(offset);
        offset = pattern.moveIndex32(offset, 1);

        // The line terminators that the parser of ICU counts; `\r\n` is one.
        if (c == '\n' || c == 0x85 || c == 0x2028 || (c == '\r' && pattern.charAt(offset) != '\n')) {
            ++line;
        }
    }

    // The character that the parser has just read.
    return std::clamp(pattern.moveIndex32(offset, std::max(error.offset - 1, 0)), std::int32_t{0}, pattern.length());
}

// The innermost `(` or `[` that is never closed: ICU gives the end of the pattern instead.
std::optional<std::int32_t> unclosed(const icu::UnicodeString& pattern)
{
    std::vector<std::int32_t> open;

    for (std::int32_t i = 0; i < pattern.length(); ++i) {
        const auto c = pattern.charAt(i);
        const bool inSet = !open.empty() && pattern.charAt(open.back()) == '[';

        if (c == '\\') {
            // `\Q...\E` is a text as it is.
            if (const auto end = pattern.charAt(i + 1) == 'Q' ? pattern.indexOf(u"\\E", 2, i + 2) : -1; end >= 0) {
                i = end;
            }

            ++i;
        }
        else if (c == '[' || (c == '(' && !inSet)) {
            open.push_back(i);
        }
        else if (!open.empty() && ((c == ']' && inSet) || (c == ')' && !inSet))) {
            open.pop_back();
        }
    }

    return open.empty() ? std::nullopt : std::optional(open.back());
}

} // namespace

Regex::Compiled Regex::compile(const icu::UnicodeString& pattern, const RegexOptions& options)
{
    std::uint32_t flags = UREGEX_ERROR_ON_UNKNOWN_ESCAPES;
    flags |= options.ignoreCase ? UREGEX_CASE_INSENSITIVE : 0;
    flags |= options.multiline ? UREGEX_MULTILINE : 0;
    flags |= options.dotAll ? UREGEX_DOTALL : 0;

    UParseError place{};
    UErrorCode status = U_ZERO_ERROR;
    auto regex = std::make_shared<Regex>();
    regex->m_pattern.reset(icu::RegexPattern::compile(pattern, flags, place, status));

    if (U_FAILURE(status) || !regex->m_pattern) {
        const auto open = status == U_REGEX_MISMATCHED_PAREN || status == U_REGEX_MISSING_CLOSE_BRACKET
                              ? unclosed(pattern)
                              : std::nullopt;
        return RegexProblem{problemText(status), open ? *open : problemOffset(pattern, place)};
    }

    const std::unique_ptr<icu::RegexMatcher> matcher(regex->m_pattern->matcher(status));

    if (U_FAILURE(status)) {
        return RegexProblem{problemText(status), 0};
    }

    regex->m_groupCount = matcher->groupCount();
    pattern.toUTF8String(regex->m_text);
    return std::shared_ptr<const Regex>(std::move(regex));
}

Regex::Compiled Regex::compile(std::string_view pattern, const RegexOptions& options)
{
    return compile(toIcu(pattern), options);
}

std::optional<std::int32_t> Regex::groupNumber(std::string_view name) const
{
    UErrorCode status = U_ZERO_ERROR;
    const auto number = m_pattern->groupNumberFromName(toIcu(name), status);
    return U_SUCCESS(status) && number > 0 ? std::optional(number) : std::nullopt;
}

RegexSearch::RegexSearch(std::shared_ptr<const Regex> regex, std::string_view text, std::function<void()> step)
    : m_regex(std::move(regex))
    , m_text(toIcu(text))
    , m_step(std::move(step))
{
    UErrorCode status = U_ZERO_ERROR;
    m_matcher.reset(m_regex->pattern().matcher(m_text, status));

    if (U_SUCCESS(status)) {
        m_matcher->setStackLimit(STACK_LIMIT, status);
    }

    if (U_SUCCESS(status) && m_step) {
        m_matcher->setMatchCallback(&RegexSearch::onStep, this, status);
    }

    check(status);
}

// ICU has no exceptions: what the function throws waits for the end of the search.
UBool U_CALLCONV RegexSearch::onStep(const void* context, std::int32_t)
{
    auto& search = *const_cast<RegexSearch*>(static_cast<const RegexSearch*>(context));

    try {
        search.m_step();
        return true;
    } catch (...) {
        search.m_stopped = std::current_exception();
        return false;
    }
}

void RegexSearch::check(UErrorCode status)
{
    if (m_stopped) {
        std::rethrow_exception(std::exchange(m_stopped, nullptr));
    }

    if (status == U_REGEX_STACK_OVERFLOW) {
        throw RegexTooComplex("the search needs too much memory: the pattern has too many ways to match this text");
    }

    if (U_FAILURE(status)) {
        throw std::runtime_error(std::string("the search failed: ") + u_errorName(status));
    }
}

bool RegexSearch::find()
{
    UErrorCode status = U_ZERO_ERROR;
    const bool found = m_matcher->find(status);
    check(status);
    return found;
}

bool RegexSearch::findFrom(std::int32_t position)
{
    UErrorCode status = U_ZERO_ERROR;
    const bool found = m_matcher->find(position, status);
    check(status);
    return found;
}

bool RegexSearch::matches()
{
    UErrorCode status = U_ZERO_ERROR;
    const bool matched = m_matcher->matches(status);
    check(status);
    return matched;
}

std::string RegexSearch::text(std::int32_t start, std::int32_t end) const
{
    std::string out;
    m_text.tempSubStringBetween(start, end).toUTF8String(out);
    return out;
}

std::int32_t RegexSearch::start(std::int32_t group) const
{
    UErrorCode status = U_ZERO_ERROR;
    return m_matcher->start(group, status);
}

std::int32_t RegexSearch::end(std::int32_t group) const
{
    UErrorCode status = U_ZERO_ERROR;
    return m_matcher->end(group, status);
}

std::optional<std::string> RegexSearch::group(std::int32_t number) const
{
    const auto from = start(number);
    return from < 0 ? std::nullopt : std::optional(text(from, end(number)));
}

std::variant<RegexReplacement, std::string> RegexReplacement::parse(std::string_view text, const Regex& regex)
{
    RegexReplacement replacement;
    std::string literal;
    const auto addGroup = [&](std::int32_t number) {
        if (!literal.empty()) {
            replacement.m_parts.emplace_back(std::exchange(literal, {}));
        }

        replacement.m_parts.emplace_back(number);
    };
    const auto isDigit = [](char c) {
        return c >= '0' && c <= '9';
    };
    const auto count = regex.groupCount();
    const auto missing = [count](std::string_view group) {
        return "there is no group `" + std::string(group) + "`: the pattern has " + std::to_string(count) + " group(s)";
    };

    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '$') {
            literal += text[i];
            continue;
        }

        const char next = i + 1 < text.size() ? text[i + 1] : '\0';

        if (next == '$') {
            literal += '$';
            ++i;
        }
        else if (isDigit(next)) {
            // As many digits as there are groups: with one group `$10` is the group 1 before a 0.
            std::int32_t number = next - '0';
            ++i;

            if (number > count) {
                return missing(text.substr(i, 1));
            }

            while (number > 0 && i + 1 < text.size() && isDigit(text[i + 1]) &&
                   std::int64_t{number} * 10 + (text[i + 1] - '0') <= count) {
                number = number * 10 + (text[i + 1] - '0');
                ++i;
            }

            addGroup(number);
        }
        else if (const auto close = next == '{' ? text.find('}', i) : std::string_view::npos;
                 close != std::string_view::npos) {
            const auto name = text.substr(i + 2, close - i - 2);
            std::optional<std::int32_t> number;

            if (!name.empty() && name.size() < 9 && std::all_of(name.begin(), name.end(), isDigit)) {
                const auto written = std::stoi(std::string(name));
                number = written <= count ? std::optional(written) : std::nullopt;
            }
            else {
                number = regex.groupNumber(name);
            }

            if (!number) {
                return missing(name);
            }

            addGroup(*number);
            i = close;
        }
        else {
            return "a `$` is followed by the number of a group (`$1`), by its name (`${name}`) or by another `$` (`$$`, "
                   "a `$` in the text)";
        }
    }

    if (!literal.empty()) {
        replacement.m_parts.emplace_back(std::move(literal));
    }

    return replacement;
}

void RegexReplacement::append(std::string& out, const RegexSearch& search) const
{
    for (const auto& part : m_parts) {
        if (const auto* literal = std::get_if<std::string>(&part)) {
            out += *literal;
        }
        else {
            out += search.group(std::get<std::int32_t>(part)).value_or(std::string());
        }
    }
}

std::string ikizama::core::common::escapeRegex(std::string_view text)
{
    std::string out;
    out.reserve(text.size());

    for (const char c : text) {
        if (std::string_view(R"(\^$.|?*+()[]{}-&#)").find(c) != std::string_view::npos) {
            out += '\\';
        }

        out += c;
    }

    return out;
}
