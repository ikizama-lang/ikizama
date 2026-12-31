#include "text/syntax.h"

#include <algorithm>

namespace ikizama::gui {

namespace {

// The state of a string of more lines: its delimiter's index above this.
constexpr SyntaxState InString = 0x10000;

bool isWordStart(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80;
}

bool isDigit(unsigned char c)
{
    return c >= '0' && c <= '9';
}

bool isWordCharacter(unsigned char c)
{
    return isWordStart(c) || isDigit(c);
}

bool startsAt(std::string_view line, std::size_t at, std::string_view text)
{
    return !text.empty() && line.substr(at, text.size()) == text;
}

void add(std::vector<SyntaxRun>& runs, std::size_t start, std::size_t end, SyntaxKind kind)
{
    if (end <= start) {
        return;
    }

    // A run that goes on the one before it (a string after its prefix).
    if (!runs.empty() && runs.back().kind == kind && runs.back().end == start) {
        runs.back().end = std::uint32_t(end);
        return;
    }

    runs.push_back({std::uint32_t(start), std::uint32_t(end), kind});
}

} // namespace

SyntaxHighlighter::SyntaxHighlighter(SyntaxRules rules) : m_rules(std::move(rules))
{
    for (const std::string& word : m_rules.keywords) {
        m_keywords.insert(word);
    }

    for (const std::string& word : m_rules.types) {
        m_types.insert(word);
    }

    for (const std::string& word : m_rules.constants) {
        m_constants.insert(word);
    }
}

std::size_t SyntaxHighlighter::blockCommentEnd(std::string_view line, std::size_t at, SyntaxState& depth) const
{
    while (at < line.size()) {
        if (startsAt(line, at, m_rules.blockCommentEnd)) {
            at += m_rules.blockCommentEnd.size();

            if (--depth == 0) {
                return at;
            }
        }
        else if (m_rules.nestedComments && startsAt(line, at, m_rules.blockCommentStart)) {
            at += m_rules.blockCommentStart.size();
            ++depth;
        }
        else {
            ++at;
        }
    }

    return line.size();
}

std::size_t SyntaxHighlighter::stringEnd(std::string_view line, std::size_t at, std::string_view close) const
{
    while (at < line.size()) {
        if (startsAt(line, at, m_rules.escape)) {
            at += m_rules.escape.size() + 1;
        }
        else if (startsAt(line, at, close)) {
            return at + close.size();
        }
        else {
            ++at;
        }
    }

    return std::string_view::npos;
}

SyntaxState SyntaxHighlighter::highlight(std::string_view line, SyntaxState state, std::vector<SyntaxRun>& runs) const
{
    std::size_t at = 0;

    // What the line before left open.
    if (state >= InString) {
        const std::size_t index = state - InString;

        if (index >= m_rules.multilineStrings.size()) {
            state = 0;
        }
        else {
            const std::size_t end = stringEnd(line, 0, m_rules.multilineStrings[index]);

            if (end == std::string_view::npos) {
                add(runs, 0, line.size(), SyntaxKind::String);
                return state;
            }

            add(runs, 0, end, SyntaxKind::String);
            at = end;
            state = 0;
        }
    }
    else if (state > 0) {
        if (m_rules.blockCommentEnd.empty()) {
            state = 0;
        }
        else {
            at = blockCommentEnd(line, 0, state);
            add(runs, 0, at, SyntaxKind::Comment);

            if (state > 0) {
                return state;
            }
        }
    }

    // The string that starts at `from` with one of the delimiters, after `after` characters of a prefix; false when
    // none does.
    const auto string = [&](std::size_t from, std::size_t after) -> bool {
        const std::size_t open = from + after;

        for (std::size_t index = 0; index < m_rules.multilineStrings.size(); ++index) {
            const std::string& delimiter = m_rules.multilineStrings[index];

            if (startsAt(line, open, delimiter)) {
                const std::size_t end = stringEnd(line, open + delimiter.size(), delimiter);

                if (end == std::string_view::npos) {
                    add(runs, from, line.size(), SyntaxKind::String);
                    at = line.size();
                    state = InString + SyntaxState(index);
                }
                else {
                    add(runs, from, end, SyntaxKind::String);
                    at = end;
                }

                return true;
            }
        }

        for (const std::string& delimiter : m_rules.strings) {
            if (startsAt(line, open, delimiter)) {
                // Not closed on its line: to its end.
                const std::size_t end = std::min(stringEnd(line, open + delimiter.size(), delimiter), line.size());
                add(runs, from, end, SyntaxKind::String);
                at = end;
                return true;
            }
        }

        return false;
    };

    while (at < line.size()) {
        const auto c = static_cast<unsigned char>(line[at]);

        if (startsAt(line, at, m_rules.lineComment)) {
            add(runs, at, line.size(), SyntaxKind::Comment);
            break;
        }

        if (startsAt(line, at, m_rules.blockCommentStart) && !m_rules.blockCommentEnd.empty()) {
            const std::size_t start = at;
            state = 1;
            at = blockCommentEnd(line, at + m_rules.blockCommentStart.size(), state);
            add(runs, start, at, SyntaxKind::Comment);

            if (state > 0) {
                break;
            }

            continue;
        }

        if (startsAt(line, at, m_rules.attributeStart)) {
            // To the bracket that closes it (the brackets inside it counted), or to the end of the line.
            std::size_t end = at + m_rules.attributeStart.size();
            int depth = 1;

            for (; end < line.size() && depth > 0; ++end) {
                depth += line[end] == '[' ? 1 : line[end] == ']' ? -1 : 0;
            }

            add(runs, at, end, SyntaxKind::Attribute);
            at = end;
            continue;
        }

        if (string(at, 0)) {
            continue;
        }

        // A prefix glued to a string (not the end of a longer name).
        bool prefixed = false;

        if (at == 0 || !isWordCharacter(static_cast<unsigned char>(line[at - 1]))) {
            for (const std::string& prefix : m_rules.stringPrefixes) {
                if (startsAt(line, at, prefix) && string(at, prefix.size())) {
                    prefixed = true;
                    break;
                }
            }
        }

        if (prefixed) {
            continue;
        }

        if (m_rules.numbers && isDigit(c)) {
            std::size_t end = at + 1;

            while (end < line.size()) {
                const auto next = static_cast<unsigned char>(line[end]);

                if (isWordCharacter(next) ||
                    (next == '.' && end + 1 < line.size() && isDigit(static_cast<unsigned char>(line[end + 1])))) {
                    ++end;
                }
                else if ((next == '+' || next == '-') && (line[end - 1] == 'e' || line[end - 1] == 'E') &&
                         end + 1 < line.size() && isDigit(static_cast<unsigned char>(line[end + 1])) && isDigit(c) &&
                         line.substr(at, 2) != "0x" && line.substr(at, 2) != "0X") {
                    // An exponent with its sign (2.5e-3), not a hexadecimal number minus something.
                    ++end;
                }
                else {
                    break;
                }
            }

            add(runs, at, end, SyntaxKind::Number);
            at = end;
            continue;
        }

        if (isWordStart(c)) {
            std::size_t end = at + 1;

            while (end < line.size() && isWordCharacter(static_cast<unsigned char>(line[end]))) {
                ++end;
            }

            const std::string_view word = line.substr(at, end - at);

            if (m_keywords.contains(word)) {
                add(runs, at, end, SyntaxKind::Keyword);
            }
            else if (m_constants.contains(word)) {
                add(runs, at, end, SyntaxKind::Constant);
            }
            else if (m_types.contains(word) || (m_rules.capitalizedTypes && c >= 'A' && c <= 'Z')) {
                add(runs, at, end, SyntaxKind::Type);
            }
            else if (m_rules.functions) {
                std::size_t next = end;

                while (next < line.size() && line[next] == ' ') {
                    ++next;
                }

                if (next < line.size() && line[next] == '(') {
                    add(runs, at, end, SyntaxKind::Function);
                }
            }

            at = end;
            continue;
        }

        ++at;
    }

    return state;
}

} // namespace ikizama::gui
