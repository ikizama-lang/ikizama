#pragma once

// T77b: semantic versions (https://semver.org) and the ranges that the dependencies ask for.

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace project {

struct Version
{
    std::uint64_t major = 0;
    std::uint64_t minor = 0;
    std::uint64_t patch = 0;
    // The parts of `-beta.2`; empty for a release. What follows a `+` is not kept: it does not count.
    std::vector<std::string> prerelease;

    // `1.2.3`, `1.2.3-beta.2`; partial: also `1` and `1.2`, whose missing numbers are 0.
    [[nodiscard]] static std::optional<Version> parse(std::string_view text, bool partial = false);
    // The version of a tag: `v1.2.3` or `1.2.3`.
    [[nodiscard]] static std::optional<Version> ofTag(std::string_view tag);

    [[nodiscard]] std::strong_ordering operator<=>(const Version& other) const;
    [[nodiscard]] bool operator==(const Version& other) const = default;
};

// `>=1.2, <2`: conditions separated by commas, all of them true, each one with an operator (`>=`, `>`, `<=`, `<`, `=`).
class VersionRange
{
public:
    [[nodiscard]] static std::optional<VersionRange> parse(std::string_view text);

    // A pre-release is only in a range that names one of the same version (`>=2.0.0-beta`): `<2` has no `2.0.0-beta`.
    [[nodiscard]] bool contains(const Version& version) const;

private:
    struct Condition
    {
        std::string comparison;
        Version version;
    };
    std::vector<Condition> m_conditions;
};

} // namespace project
} // namespace ikizama
