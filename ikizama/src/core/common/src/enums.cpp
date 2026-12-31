#include <ikizama/core/common/enums.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <set>

using namespace ikizama::core::common;

namespace {

bool isName(std::string_view text)
{
    if (text.empty() || std::isdigit(static_cast<unsigned char>(text.front()))) {
        return false;
    }

    return std::all_of(text.begin(), text.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || (static_cast<unsigned char>(c) & 0x80) != 0;
    });
}

// `Empty`, `Circle(1)`, `Rect{width,height}`.
std::optional<EnumDescriptor::Variant> parseVariant(std::string_view line)
{
    EnumDescriptor::Variant variant;
    const auto open = line.find_first_of("({");

    if (!isName(line.substr(0, open))) {
        return std::nullopt;
    }

    variant.name = RawString(line.substr(0, open));

    if (open == std::string_view::npos) {
        return variant;
    }

    const auto inside = line.substr(open + 1, line.size() - open - 2);

    if (line.back() != (line[open] == '(' ? ')' : '}')) {
        return std::nullopt;
    }

    if (line[open] == '(') {
        const auto [ptr, error] = std::from_chars(inside.data(), inside.data() + inside.size(), variant.fieldCount);

        if (inside.empty() || error != std::errc() || ptr != inside.data() + inside.size() || variant.fieldCount == 0 ||
            variant.fieldCount > 255) {
            return std::nullopt;
        }

        return variant;
    }

    std::set<RawString> names;
    std::size_t start = 0;

    while (start <= inside.size()) {
        const auto end = std::min(inside.find(',', start), inside.size());
        const auto field = inside.substr(start, end - start);

        if (!isName(field) || !names.insert(RawString(field)).second) {
            return std::nullopt;
        }

        variant.fieldNames.emplace_back(field);
        start = end + 1;
    }

    variant.fieldCount = variant.fieldNames.size();

    if (variant.fieldCount > 255) {
        return std::nullopt;
    }

    return variant;
}

} // namespace

RawString EnumDescriptor::text() const
{
    RawString out = name;

    if (!id.empty()) {
        out += "\n@" + id;
    }

    for (const auto& [member, value] : members) {
        out += "\n" + member + "=" + std::to_string(value);
    }

    for (const auto& variant : variants) {
        out += "\n" + variant.name;

        if (!variant.fieldNames.empty()) {
            RawString fields;

            for (const auto& field : variant.fieldNames) {
                fields += (fields.empty() ? "" : ",") + field;
            }

            out += "{" + fields + "}";
        }
        else if (variant.fieldCount > 0) {
            out += "(" + std::to_string(variant.fieldCount) + ")";
        }
    }

    return out;
}

std::optional<EnumDescriptor> EnumDescriptor::parse(std::string_view text)
{
    EnumDescriptor descriptor;
    std::set<RawString> names;
    std::set<ikiint64_t> values;
    std::size_t start = 0;
    bool first = true;

    while (start <= text.size()) {
        const auto end = std::min(text.find('\n', start), text.size());
        const auto line = text.substr(start, end - start);
        start = end + 1;

        if (first) {
            if (line.empty()) {
                return std::nullopt;
            }

            descriptor.name = RawString(line);
            first = false;
            continue;
        }

        if (!line.empty() && line.front() == '@' && descriptor.id.empty() && descriptor.members.empty()) {
            descriptor.id = RawString(line.substr(1));

            if (descriptor.id.empty()) {
                return std::nullopt;
            }

            continue;
        }

        const auto equal = line.find('=');

        if (equal == std::string_view::npos) {
            // T64: a variant.
            auto variant = parseVariant(line);

            if (!variant || !descriptor.members.empty() || !names.insert(variant->name).second) {
                return std::nullopt;
            }

            descriptor.variants.push_back(std::move(*variant));
            continue;
        }

        if (equal == 0 || !descriptor.variants.empty()) {
            return std::nullopt;
        }

        ikiint64_t value = 0;
        const auto digits = line.substr(equal + 1);
        const auto [ptr, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);

        if (digits.empty() || error != std::errc() || ptr != digits.data() + digits.size()) {
            return std::nullopt;
        }

        RawString member(line.substr(0, equal));

        if (!names.insert(member).second || !values.insert(value).second) {
            return std::nullopt;
        }

        descriptor.members.emplace_back(std::move(member), value);
    }

    if (descriptor.members.empty() && descriptor.variants.empty()) {
        return std::nullopt;
    }

    return descriptor;
}

const RawString* EnumDescriptor::memberOf(ikiint64_t value) const
{
    for (const auto& [member, memberValue] : members) {
        if (memberValue == value) {
            return &member;
        }
    }

    return nullptr;
}

RawString EnumDescriptor::memberName(ikiint64_t value) const
{
    const auto* member = memberOf(value);
    return member ? *member : name + "(" + std::to_string(value) + ")";
}

RawString EnumDescriptor::qualifiedName(ikiint64_t value) const
{
    const auto* member = memberOf(value);
    return member ? name + "::" + *member : name + "(" + std::to_string(value) + ")";
}
