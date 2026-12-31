#pragma once

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

// Edit distance (insertions, deletions, substitutions and, U18, swaps of two neighbours: `widht` is one edit from
// `width`; of bytes, the names are ASCII).
[[nodiscard]] inline std::size_t editDistance(std::string_view a, std::string_view b)
{
    // The rows of i, i - 1 and i - 2.
    std::vector<std::size_t> row(b.size() + 1);
    std::vector<std::size_t> above(b.size() + 1);
    std::vector<std::size_t> second(b.size() + 1);

    for (std::size_t j = 0; j <= b.size(); ++j) {
        row[j] = j;
    }

    for (std::size_t i = 1; i <= a.size(); ++i) {
        std::swap(second, above);
        std::swap(above, row);
        row[0] = i;

        for (std::size_t j = 1; j <= b.size(); ++j) {
            row[j] = std::min({above[j] + 1, row[j - 1] + 1, above[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});

            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
                row[j] = std::min(row[j], second[j - 2] + 1);
            }
        }
    }

    return row[b.size()];
}

// The candidate closest to name, for "did you mean ...?" (T16d): at most one edit every three characters (at
// least one), as rustc does; on a tie, the first candidate. Empty when nothing is close enough.
struct Suggestion
{
    std::string name;
    // T66: a slip of the keyboard and nothing else, so that a tool can correct it by itself: a name of at least four
    // characters, one edit away (or only its case is wrong), no other candidate as close, the same digits (`item1` is not
    // a mistake for `item2`).
    bool certain = false;
};

[[nodiscard]] inline std::optional<Suggestion> closestSuggestion(std::string_view name,
                                                                 const std::vector<std::string>& candidates)
{
    const std::size_t maxDistance = std::max<std::size_t>(1, name.size() / 3);
    std::optional<Suggestion> best;
    std::size_t bestDistance = maxDistance + 1;
    bool tie = false;

    for (const auto& candidate : candidates) {
        if (candidate == name) {
            continue;
        }

        const auto distance = editDistance(name, candidate);

        if (distance < bestDistance) {
            best = Suggestion{candidate};
            bestDistance = distance;
            tie = false;
        }
        else if (best && distance == bestDistance && candidate != best->name) {
            tie = true;
        }
    }

    if (best) {
        const auto lower = [](std::string_view text) {
            std::string result(text);
            std::transform(result.begin(), result.end(), result.begin(), [](char c) {
                return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
            });
            return result;
        };
        const auto digits = [](std::string_view text) {
            std::string result;
            std::copy_if(
                text.begin(), text.end(), std::back_inserter(result), [](char c) { return c >= '0' && c <= '9'; });
            return result;
        };
        best->certain = !tie && name.size() >= 4 && (bestDistance == 1 || lower(name) == lower(best->name)) &&
                        digits(name) == digits(best->name);
    }

    return best;
}

[[nodiscard]] inline std::optional<std::string> closestName(std::string_view name,
                                                            const std::vector<std::string>& candidates)
{
    const auto suggestion = closestSuggestion(name, candidates);
    return suggestion ? std::optional(suggestion->name) : std::nullopt;
}

} // namespace compiler
} // namespace core
} // namespace ikizama
