#include "versions.h"

#include <algorithm>
#include <array>
#include <charconv>

using namespace ::ikizama::project;

namespace {

bool isDigits(std::string_view text)
{
    return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// A number without leading zeros, of a reasonable size.
std::optional<std::uint64_t> number(std::string_view text)
{
    std::uint64_t value = 0;

    if (!isDigits(text) || (text.size() > 1 && text.front() == '0') ||
        std::from_chars(text.data(), text.data() + text.size(), value).ec != std::errc()) {
        return std::nullopt;
    }

    return value;
}

std::vector<std::string_view> split(std::string_view text, char separator)
{
    std::vector<std::string_view> parts;

    for (;;) {
        const auto end = text.find(separator);
        parts.push_back(text.substr(0, end));

        if (end == std::string_view::npos) {
            return parts;
        }

        text.remove_prefix(end + 1);
    }
}

std::string_view trim(std::string_view text)
{
    const auto start = text.find_first_not_of(" \t");

    if (start == std::string_view::npos) {
        return {};
    }

    return text.substr(start, text.find_last_not_of(" \t") - start + 1);
}

} // namespace

std::optional<Version> Version::parse(std::string_view text, bool partial)
{
    Version version;
    text = text.substr(0, text.find('+'));

    if (const auto dash = text.find('-'); dash != std::string_view::npos) {
        for (const auto part : split(text.substr(dash + 1), '.')) {
            const auto valid = !part.empty() && std::all_of(part.begin(), part.end(), [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-';
            });

            if (!valid) {
                return std::nullopt;
            }

            version.prerelease.emplace_back(part);
        }

        text = text.substr(0, dash);
        partial = false;
    }

    const auto parts = split(text, '.');

    if (parts.size() > 3 || (parts.size() < 3 && !partial)) {
        return std::nullopt;
    }

    const std::array<std::uint64_t*, 3> numbers{&version.major, &version.minor, &version.patch};

    for (std::size_t i = 0; i < parts.size(); ++i) {
        const auto value = number(parts[i]);

        if (!value) {
            return std::nullopt;
        }

        *numbers[i] = *value;
    }

    return version;
}

std::optional<Version> Version::ofTag(std::string_view tag)
{
    return parse(tag.starts_with('v') ? tag.substr(1) : tag);
}

std::strong_ordering Version::operator<=>(const Version& other) const
{
    if (const auto order = major <=> other.major; order != 0) {
        return order;
    }

    if (const auto order = minor <=> other.minor; order != 0) {
        return order;
    }

    if (const auto order = patch <=> other.patch; order != 0) {
        return order;
    }

    // A release comes after its pre-releases.
    if (prerelease.empty() || other.prerelease.empty()) {
        return prerelease.empty() <=> other.prerelease.empty();
    }

    for (std::size_t i = 0; i < std::min(prerelease.size(), other.prerelease.size()); ++i) {
        const auto& a = prerelease[i];
        const auto& b = other.prerelease[i];
        const auto x = number(a);
        const auto y = number(b);

        // Numbers by value, before the names; names by their characters.
        const auto order = x && y                           ? *x <=> *y
                           : x.has_value() != y.has_value() ? y.has_value() <=> x.has_value()
                                                            : a <=> b;

        if (order != 0) {
            return order;
        }
    }

    return prerelease.size() <=> other.prerelease.size();
}

std::optional<VersionRange> VersionRange::parse(std::string_view text)
{
    VersionRange range;

    for (auto part : split(text, ',')) {
        part = trim(part);
        Condition condition;

        for (const std::string_view comparison : {">=", "<=", ">", "<", "="}) {
            if (part.starts_with(comparison)) {
                condition.comparison = comparison;
                break;
            }
        }

        const auto version = Version::parse(trim(part.substr(condition.comparison.size())), true);

        if (condition.comparison.empty() || !version) {
            return std::nullopt;
        }

        condition.version = *version;
        range.m_conditions.push_back(std::move(condition));
    }

    return range;
}

bool VersionRange::contains(const Version& version) const
{
    const auto holds = [&](const Condition& condition) {
        const auto order = version <=> condition.version;

        if (condition.comparison == ">=") {
            return order >= 0;
        }

        if (condition.comparison == "<=") {
            return order <= 0;
        }

        if (condition.comparison == ">") {
            return order > 0;
        }

        return condition.comparison == "<" ? order < 0 : order == 0;
    };
    const auto named = [&](const Condition& condition) {
        return !condition.version.prerelease.empty() && condition.version.major == version.major &&
               condition.version.minor == version.minor && condition.version.patch == version.patch;
    };
    return std::all_of(m_conditions.begin(), m_conditions.end(), holds) &&
           (version.prerelease.empty() || std::any_of(m_conditions.begin(), m_conditions.end(), named));
}
