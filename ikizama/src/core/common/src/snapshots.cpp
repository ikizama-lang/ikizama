#include <ikizama/core/common/snapshots.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace ikizama::core::common;

bool ikizama::core::common::isValidSnapshotName(const std::string& name)
{
    if (name.empty() || name.size() > 100 || name.front() == '.' || name.front() == '-') {
        return false;
    }

    return std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
               c == '.';
    });
}

namespace {

std::vector<std::string> linesOf(const std::string& text)
{
    std::vector<std::string> lines;
    std::size_t start = 0;

    while (start <= text.size()) {
        const auto end = text.find('\n', start);

        if (end == std::string::npos) {
            if (start < text.size()) {
                lines.push_back(text.substr(start));
            }

            break;
        }

        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }

    return lines;
}

} // namespace

std::string ikizama::core::common::lineDifference(const std::string& expected, const std::string& actual)
{
    if (expected == actual) {
        return {};
    }

    const auto a = linesOf(expected);
    const auto b = linesOf(actual);
    // The lines in common at the start and at the end; the longest common subsequence of the rest (bounded: past it,
    // the rest is shown as removed and added).
    std::size_t prefix = 0;

    while (prefix < a.size() && prefix < b.size() && a[prefix] == b[prefix]) {
        ++prefix;
    }

    std::size_t suffix = 0;

    while (suffix < a.size() - prefix && suffix < b.size() - prefix &&
           a[a.size() - 1 - suffix] == b[b.size() - 1 - suffix]) {
        ++suffix;
    }

    const auto n = a.size() - prefix - suffix;
    const auto m = b.size() - prefix - suffix;

    // Each line with its mark: ' ' kept, '-' removed, '+' added.
    std::vector<std::pair<char, const std::string*>> script;

    for (std::size_t i = 0; i < prefix; ++i) {
        script.emplace_back(' ', &a[i]);
    }

    constexpr std::size_t MAX_CELLS = std::size_t{4} << 20;

    if (n > 0 && m > 0 && (n + 1) * (m + 1) <= MAX_CELLS) {
        // lengths[i][j]: the longest common subsequence of a[prefix + i..] and b[prefix + j..].
        std::vector<std::vector<std::uint32_t>> lengths(n + 1, std::vector<std::uint32_t>(m + 1, 0));

        for (std::size_t i = n; i-- > 0;) {
            for (std::size_t j = m; j-- > 0;) {
                lengths[i][j] = a[prefix + i] == b[prefix + j] ? lengths[i + 1][j + 1] + 1
                                                               : std::max(lengths[i + 1][j], lengths[i][j + 1]);
            }
        }

        std::size_t i = 0;
        std::size_t j = 0;

        while (i < n || j < m) {
            if (i < n && j < m && a[prefix + i] == b[prefix + j]) {
                script.emplace_back(' ', &a[prefix + i]);
                ++i;
                ++j;
            }
            else if (i < n && (j == m || lengths[i + 1][j] >= lengths[i][j + 1])) {
                script.emplace_back('-', &a[prefix + i]);
                ++i;
            }
            else {
                script.emplace_back('+', &b[prefix + j]);
                ++j;
            }
        }
    }
    else {
        for (std::size_t i = 0; i < n; ++i) {
            script.emplace_back('-', &a[prefix + i]);
        }

        for (std::size_t j = 0; j < m; ++j) {
            script.emplace_back('+', &b[prefix + j]);
        }
    }

    for (std::size_t i = a.size() - suffix; i < a.size(); ++i) {
        script.emplace_back(' ', &a[i]);
    }

    // Texts that differ only by the line break at their end.
    if (std::all_of(script.begin(), script.end(), [](const auto& line) { return line.first == ' '; })) {
        return expected.ends_with('\n') ? "- (a line break at the end)\n" : "+ (a line break at the end)\n";
    }

    // The changed lines with two lines of context.
    constexpr std::size_t CONTEXT = 2;
    std::vector<bool> shown(script.size(), false);

    for (std::size_t k = 0; k < script.size(); ++k) {
        if (script[k].first != ' ') {
            const auto from = k >= CONTEXT ? k - CONTEXT : 0;
            const auto to = std::min(script.size(), k + CONTEXT + 1);
            std::fill(shown.begin() + static_cast<std::ptrdiff_t>(from),
                      shown.begin() + static_cast<std::ptrdiff_t>(to),
                      true);
        }
    }

    std::string result;
    bool skipped = false;

    for (std::size_t k = 0; k < script.size(); ++k) {
        if (!shown[k]) {
            skipped = true;
            continue;
        }

        if (skipped) {
            result += "  ...\n";
            skipped = false;
        }

        result += script[k].first;
        result += ' ';
        result += *script[k].second;
        result += '\n';
    }

    if (skipped) {
        result += "  ...\n";
    }

    return result;
}
