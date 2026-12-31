#include <ikizama/core/common/permissions.h>
#include <ikizama/core/common/platform.h>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <stdexcept>
#include <system_error>

namespace ikizama {
namespace core {
namespace common {

namespace {

constexpr std::array<std::string_view, PERMISSION_KINDS> NAMES = {"read", "write", "env", "net", "run"};

bool isPathKind(PermissionKind kind)
{
    return kind == PermissionKind::Read || kind == PermissionKind::Write;
}

std::string toUtf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

// Whether path is base or below it, element by element (`/data` does not contain `/database`).
bool contains(const std::string& baseText, const std::string& pathText)
{
    const std::filesystem::path base(std::u8string(baseText.begin(), baseText.end()));
    const std::filesystem::path path(std::u8string(pathText.begin(), pathText.end()));
    auto b = base.begin();
    auto p = path.begin();

    for (; b != base.end(); ++b, ++p) {
        if (b->empty() && std::next(b) == base.end()) {
            // A trailing separator (`/data/`) is an empty last element.
            break;
        }

        if (p == path.end() || *b != *p) {
            return false;
        }
    }

    return true;
}

bool sameName(const std::string& a, const std::string& b)
{
    if constexpr (platform::ENVIRONMENT_NAMES_IGNORE_CASE) {
        const auto upper = [](char c) {
            return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
        };
        return std::ranges::equal(a, b, [&](char x, char y) { return upper(x) == upper(y); });
    }
    else {
        return a == b;
    }
}

// The host of `host:port` (`[::1]:80` → `[::1]`); the whole text without a port.
std::string_view hostOf(std::string_view target)
{
    if (target.starts_with('[')) {
        const auto end = target.find(']');
        return end == std::string_view::npos ? target : target.substr(0, end + 1);
    }

    const auto colon = target.find(':');

    if (colon != std::string_view::npos && target.find(':', colon + 1) == std::string_view::npos) {
        return target.substr(0, colon);
    }

    return target;
}

bool matches(PermissionKind kind, const std::string& granted, const std::string& requested)
{
    switch (kind) {
        case PermissionKind::Env:
            return sameName(granted, requested);
        case PermissionKind::Net:
            // A host grants any of its ports; a host with a port only that port.
            return granted == requested || (hostOf(granted) == granted && hostOf(requested) == granted);
        default:
            return granted == requested;
    }
}

std::string joined(const std::vector<std::string>& parts)
{
    std::string text;

    for (const auto& part : parts) {
        if (!text.empty()) {
            text += ',';
        }

        text += part;
    }

    return text;
}

} // namespace

std::string_view permissionName(PermissionKind kind)
{
    return NAMES[static_cast<std::size_t>(kind)];
}

std::optional<std::string> resolvePermissionPath(const std::string& path)
{
    if (path.empty() || path.find('\0') != std::string::npos) {
        return std::nullopt;
    }

    std::error_code error;
    const auto absolute =
        std::filesystem::absolute(std::filesystem::path(std::u8string(path.begin(), path.end())), error);
    if (error) {
        return std::nullopt;
    }

    // The symbolic links of the part that exists are resolved, the rest is normalized (`..` removed) as text.
    auto resolved = std::filesystem::weakly_canonical(absolute, error);

    if (error) {
        return std::nullopt;
    }

    return toUtf8(resolved.lexically_normal());
}

std::string Permission::option() const
{
    std::string text = "--allow-" + std::string(permissionName(kind));

    if (target.empty()) {
        return text;
    }

    if (isPathKind(kind)) {
        if (const auto resolved = resolvePermissionPath(target)) {
            return text + "=" + *resolved;
        }
    }

    return text + "=" + target;
}

std::string Permission::deniedMessage() const
{
    std::string what;

    switch (kind) {
        case PermissionKind::Read:
            what = "read access to";
            break;
        case PermissionKind::Write:
            what = "write access to";
            break;
        case PermissionKind::Env:
            what = "access to the environment variable";
            break;
        case PermissionKind::Net:
            what = "network access to";
            break;
        case PermissionKind::Run:
            what = "running the program";
            break;
    }

    if (target.empty()) {
        switch (kind) {
            case PermissionKind::Read:
                what = "read access to the files";
                break;
            case PermissionKind::Write:
                what = "write access to the files";
                break;
            case PermissionKind::Env:
                what = "access to the environment variables";
                break;
            case PermissionKind::Net:
                what = "network access";
                break;
            case PermissionKind::Run:
                what = "running other programs";
                break;
        }
    }
    else {
        what += " \"" + target + "\"";
    }

    return what + " is not allowed: grant it with " + option();
}

Permissions Permissions::all()
{
    Permissions permissions;

    for (auto& grant : permissions.m_grants) {
        grant.all = true;
    }

    return permissions;
}

Permissions& Permissions::allow(PermissionKind kind)
{
    auto& grant = m_grants[static_cast<std::size_t>(kind)];
    grant.all = true;

    if (kind != PermissionKind::Env) {
        grant.targets.clear();
    }

    return *this;
}

Permissions& Permissions::allow(PermissionKind kind, const std::string& target)
{
    if (target.empty()) {
        return allow(kind);
    }

    auto& grant = m_grants[static_cast<std::size_t>(kind)];

    if (grant.all && kind != PermissionKind::Env) {
        return *this;
    }

    if (isPathKind(kind)) {
        const auto resolved = resolvePermissionPath(target);

        if (!resolved) {
            throw std::invalid_argument("the path \"" + target + "\" cannot be resolved");
        }

        grant.targets.push_back(*resolved);
    }
    else {
        grant.targets.push_back(target);
    }

    return *this;
}

bool Permissions::allows(const Permission& permission) const
{
    return m_grants[static_cast<std::size_t>(permission.kind)].all || names(permission);
}

bool Permissions::names(const Permission& permission) const
{
    const auto& grant = m_grants[static_cast<std::size_t>(permission.kind)];

    if (permission.target.empty()) {
        return false;
    }

    if (isPathKind(permission.kind)) {
        if (grant.targets.empty()) {
            return false;
        }

        const auto resolved = resolvePermissionPath(permission.target);
        return resolved &&
               std::ranges::any_of(grant.targets, [&](const auto& base) { return contains(base, *resolved); });
    }

    return std::ranges::any_of(
        grant.targets, [&](const auto& granted) { return matches(permission.kind, granted, permission.target); });
}

bool Permissions::empty() const
{
    return std::ranges::all_of(m_grants, [](const Grant& grant) { return !grant.all && grant.targets.empty(); });
}

std::vector<std::string> Permissions::options() const
{
    if (std::ranges::all_of(m_grants, [](const Grant& grant) { return grant.all; })) {
        return {"--allow-all"};
    }

    std::vector<std::string> options;

    for (std::size_t i = 0; i < PERMISSION_KINDS; ++i) {
        const auto& grant = m_grants[i];
        const auto option = "--allow-" + std::string(NAMES[i]);

        if (grant.all) {
            options.push_back(option);
            continue;
        }

        if (!grant.targets.empty()) {
            options.push_back(option + "=" + joined(grant.targets));
        }
    }

    return options;
}

bool Permissions::parseOption(std::string_view option)
{
    constexpr std::string_view PREFIX = "--allow-";

    if (!option.starts_with(PREFIX)) {
        return false;
    }

    const auto rest = option.substr(PREFIX.size());
    const auto equals = rest.find('=');
    const auto name = rest.substr(0, equals);

    if (name == "all") {
        if (equals != std::string_view::npos) {
            throw std::invalid_argument("the option --allow-all takes no value");
        }

        for (const auto kind : {PermissionKind::Read,
                                PermissionKind::Write,
                                PermissionKind::Env,
                                PermissionKind::Net,
                                PermissionKind::Run}) {
            allow(kind);
        }

        return true;
    }

    const auto found = std::ranges::find(NAMES, name);

    if (found == NAMES.end()) {
        throw std::invalid_argument("unknown option " + std::string(option.substr(0, PREFIX.size() + name.size())) +
                                    " (the permissions are --allow-read, --allow-write, --allow-env, --allow-net, "
                                    "--allow-run and --allow-all)");
    }

    const auto kind = static_cast<PermissionKind>(found - NAMES.begin());

    if (equals == std::string_view::npos) {
        allow(kind);
        return true;
    }

    auto list = rest.substr(equals + 1);

    if (list.empty()) {
        throw std::invalid_argument("the option --allow-" + std::string(name) +
                                    "= needs a value: a list separated by commas, or no `=` for everything");
    }

    while (true) {
        const auto comma = list.find(',');
        const auto target = list.substr(0, comma);

        if (target.empty()) {
            throw std::invalid_argument("an empty element in the list of --allow-" + std::string(name));
        }

        allow(kind, std::string(target));

        if (comma == std::string_view::npos) {
            break;
        }

        list = list.substr(comma + 1);
    }

    return true;
}

} // namespace common
} // namespace core
} // namespace ikizama
