#pragma once

// T71: what a deterministic run starts from (the run itself: determinism.h).

#include <cstdint>
#include <optional>
#include <string_view>

namespace ikizama {
namespace core {
namespace common {

// What a deterministic run starts from (`--now`, `--seed`; embed: Options::deterministic).
struct DeterministicOptions
{
    // 2026-01-01T00:00:00Z.
    static constexpr std::int64_t DEFAULT_NOW = 1'767'225'600'000;

    // When the program starts, in milliseconds since 1970-01-01 00:00 UTC.
    std::int64_t now = DEFAULT_NOW;
    // Of the random numbers that the system would give (`uuid::v4()`).
    std::uint64_t seed = 0;
};

// An instant as `--now` takes it, in milliseconds since 1970: a day (`2026-01-01`, its midnight in UTC), or a day and a time
// with `Z` or a distance from UTC (`2026-01-01T09:30:00Z`, `2026-01-01T09:30+01:00`, `2026-01-01T09:30:00.250Z`), in the
// years 1 to 9999; nullopt for another text.
[[nodiscard]] std::optional<std::int64_t> parseInstant(std::string_view text);

} // namespace common
} // namespace core
} // namespace ikizama
