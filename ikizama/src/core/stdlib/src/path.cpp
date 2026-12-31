// The `path` module of the standard library (T44b): docs/stdlib.md. Paths as text, without the disk: `/` separates
// their elements (on Windows `\` too, and a path can start with a drive `C:` or a server `//server/share`). The
// functions that build a path write `/`, which every platform reads.

#include "paths.h"
#include "support.h"

#include <ikizama/core/common/platform.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

bool isSeparator(char c)
{
    return c == '/' || (platform::WINDOWS_PATHS && c == '\\');
}

// Only for the drives of Windows.
[[maybe_unused]] bool isLetter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// The length of the root of a path: `/`; on Windows also `C:`, `C:/` and `//server/share/`. 0 for a relative path.
std::size_t rootLength(std::string_view path)
{
    if constexpr (platform::WINDOWS_PATHS) {
        if (path.size() >= 2 && isLetter(path[0]) && path[1] == ':') {
            return path.size() >= 3 && isSeparator(path[2]) ? 3 : 2;
        }

        if (path.size() >= 2 && isSeparator(path[0]) && isSeparator(path[1])) {
            // `//server/share/`: the server and the share are part of the root.
            std::size_t i = 2;

            for (int element = 0; element < 2 && i < path.size(); ++element) {
                while (i < path.size() && !isSeparator(path[i])) {
                    ++i;
                }

                if (i < path.size()) {
                    ++i;
                }
            }

            return i;
        }
    }

    return !path.empty() && isSeparator(path[0]) ? 1 : 0;
}

bool isAbsolute(std::string_view path)
{
    const auto root = rootLength(path);
    // `C:` alone is relative to the current folder of its drive.
    return root > 0 && isSeparator(path[root - 1]);
}

// The root written with `/`.
std::string rootOf(std::string_view path)
{
    std::string root(path.substr(0, rootLength(path)));

    for (auto& c : root) {
        if (isSeparator(c)) {
            c = '/';
        }
    }

    return root;
}

// The elements after the root, without the empty ones.
std::vector<std::string_view> elements(std::string_view path)
{
    std::vector<std::string_view> result;
    std::size_t i = rootLength(path);

    while (i < path.size()) {
        auto end = i;

        while (end < path.size() && !isSeparator(path[end])) {
            ++end;
        }

        if (end > i) {
            result.push_back(path.substr(i, end - i));
        }

        i = end + 1;
    }

    return result;
}

std::string join(std::string_view base, std::string_view path)
{
    if (base.empty() || rootLength(path) > 0) {
        return std::string(path);
    }

    if (path.empty()) {
        return std::string(base);
    }

    std::string result(base);

    if (!isSeparator(result.back())) {
        result += '/';
    }

    result += path;
    return result;
}

std::string_view basename(std::string_view path)
{
    const auto parts = elements(path);
    return parts.empty() ? std::string_view() : parts.back();
}

std::string dirname(std::string_view path)
{
    const auto root = rootOf(path);
    auto parts = elements(path);

    if (parts.empty()) {
        return root.empty() ? "." : root;
    }

    parts.pop_back();

    if (parts.empty()) {
        return root.empty() ? "." : root;
    }

    // The text up to the end of the element before the last one, as written.
    const auto& last = parts.back();
    const auto end = static_cast<std::size_t>(last.data() + last.size() - path.data());
    return std::string(path.substr(0, end));
}

// The position of the dot of the extension in a file name, npos without one (a name that starts with a dot, such as
// `.profile`, has none).
std::size_t extensionDot(std::string_view name)
{
    const auto dot = name.rfind('.');

    if (dot == std::string_view::npos || name.find_first_not_of('.') == std::string_view::npos) {
        return std::string_view::npos;
    }

    if (name.find_first_not_of('.') > dot) {
        return std::string_view::npos;
    }

    return dot;
}

std::string normalize(std::string_view path)
{
    const auto root = rootOf(path);
    std::vector<std::string_view> result;

    for (const auto element : elements(path)) {
        if (element == ".") {
            continue;
        }

        if (element == "..") {
            if (!result.empty() && result.back() != "..") {
                result.pop_back();
                continue;
            }

            if (!root.empty()) {
                // Above the root is the root.
                continue;
            }
        }

        result.push_back(element);
    }

    std::string text = root;

    for (std::size_t i = 0; i < result.size(); ++i) {
        if (i > 0) {
            text += '/';
        }

        text += result[i];
    }

    return text.empty() ? "." : text;
}

// The path made absolute against base (absolute), normalized.
std::string toAbsolute(std::string_view path, std::string_view base)
{
    if (isAbsolute(path)) {
        return normalize(path);
    }

    if (rootLength(path) == 0) {
        return normalize(join(base, path));
    }

    // Only on Windows: `/x` is on the drive of base, `C:x` in the current folder of its drive (base when it is on it).
    const auto baseRoot = rootOf(base);

    if (isSeparator(path[0])) {
        return normalize(baseRoot + std::string(path.substr(1)));
    }

    const auto lower = [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    };

    if (baseRoot.size() >= 2 && baseRoot[1] == ':' && lower(baseRoot[0]) == lower(path[0])) {
        return normalize(join(base, path.substr(2)));
    }

    return normalize(std::string(path.substr(0, 2)) + "/" + std::string(path.substr(2)));
}

std::string_view text(const Constant& c)
{
    return asString(c);
}

// T82: the path that leads from the folder base to path, both by their text.
std::string relative(const std::string& path, const std::string& base)
{
    const auto lower = [](std::string root) {
        for (auto& c : root) {
            c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        }

        return root;
    };

    if (isAbsolute(path) != isAbsolute(base)) {
        invalidArgument("path::relative: one of " + quote(path) + " and " + quote(base) +
                        " is absolute and the other one is not");
    }

    // On Windows, another drive: no path leads there but its own.
    if (lower(rootOf(path)) != lower(rootOf(base))) {
        return path;
    }

    auto to = elements(path);
    auto from = elements(base);
    // An empty path is `.`.
    std::erase(to, ".");
    std::erase(from, ".");
    std::size_t common = 0;

    while (common < to.size() && common < from.size() && to[common] == from[common]) {
        ++common;
    }

    std::string result;

    for (auto i = common; i < from.size(); ++i) {
        if (from[i] == "..") {
            invalidArgument("path::relative: the way back from " + quote(base) +
                            " depends on where it is (path::toAbsolute gives absolute paths)");
        }

        result = join(result, "..");
    }

    for (auto i = common; i < to.size(); ++i) {
        result = join(result, to[i]);
    }

    return result.empty() ? "." : result;
}

} // namespace

std::string ikizama::core::stdlib::support::pathRoot(std::string_view path)
{
    return rootOf(path);
}

std::vector<std::string_view> ikizama::core::stdlib::support::pathElements(std::string_view path)
{
    return elements(path);
}

std::string ikizama::core::stdlib::support::joinPaths(std::string_view base, std::string_view path)
{
    return join(base, path);
}

std::string ikizama::core::stdlib::support::normalizePath(std::string_view path)
{
    return normalize(path);
}

void ikizama::core::stdlib::support::addPath(NativeRegistry& registry)
{
    auto& path = registry.module("path");
    path.add("join",
             fn({STRING, STRING}, STRING),
             [](NativeContext& context, Args args) { return context.makeString(join(text(args[0]), text(args[1]))); },
             {"base", "path"});
    path.add("join",
             fn({STRING_LIST}, STRING),
             [](NativeContext& context, Args args) {
                 std::string result;

                 for (const auto& part : asList(args[0])) {
                     result = join(result, text(part));
                 }

                 return context.makeString(std::move(result));
             },
             {"parts"});
    path.add("dirname",
             fn({STRING}, STRING),
             [](NativeContext& context, Args args) { return context.makeString(dirname(text(args[0]))); },
             {"path"});
    path.add("basename",
             fn({STRING}, STRING),
             [](NativeContext& context, Args args) { return context.makeString(RawString(basename(text(args[0])))); },
             {"path"});
    path.add("extension",
             fn({STRING}, STRING),
             [](NativeContext& context, Args args) {
                 const auto name = basename(text(args[0]));
                 const auto dot = extensionDot(name);
                 return context.makeString(dot == std::string_view::npos ? RawString() : RawString(name.substr(dot)));
             },
             {"path"});
    path.add("stem",
             fn({STRING}, STRING),
             [](NativeContext& context, Args args) {
                 const auto name = basename(text(args[0]));
                 return context.makeString(RawString(name.substr(0, extensionDot(name))));
             },
             {"path"});
    path.add("withExtension",
             fn({STRING, STRING}, STRING),
             [](NativeContext& context, Args args) {
                 const auto path = text(args[0]);
                 auto extension = std::string(text(args[1]));

                 if (!extension.empty() && extension[0] != '.') {
                     extension.insert(0, 1, '.');
                 }

                 const auto name = basename(path);

                 if (name.empty() || name == "." || name == "..") {
                     invalidArgument("path::withExtension: the path \"" + std::string(path) + "\" has no file name");
                 }

                 const auto dot = extensionDot(name);
                 const auto nameStart = static_cast<std::size_t>(name.data() - path.data());
                 const auto stemEnd = nameStart + (dot == std::string_view::npos ? name.size() : dot);
                 return context.makeString(std::string(path.substr(0, stemEnd)) + extension);
             },
             {"path", "extension"});
    path.add("normalize",
             fn({STRING}, STRING),
             [](NativeContext& context, Args args) { return context.makeString(normalize(text(args[0]))); },
             {"path"});
    path.add("isAbsolute",
             fn({STRING}, BOOL),
             [](NativeContext&, Args args) { return scalar(static_cast<ikibool_t>(isAbsolute(text(args[0])))); },
             {"path"});
    // Against the current folder: it needs to read it (`--allow-read` of the folder), like `os::currentDirectory()`,
    // unless the path is already absolute.
    path.add("toAbsolute",
             fn({STRING}, orError(STRING)),
             [](NativeContext& context, Args args) {
                 const auto path = text(args[0]);

                 if (isAbsolute(path)) {
                     return context.makeString(normalize(path));
                 }

                 std::error_code error;
                 const auto current = std::filesystem::current_path(error);

                 if (error) {
                     return context.makeError("E0522", "the current folder cannot be read: " + error.message());
                 }

                 const auto base = utf8Of(current);

                 if (auto denied = context.require(Permission::read(base))) {
                     return *denied;
                 }

                 return context.makeString(toAbsolute(path, base));
             },
             {"path"});
    path.add("toAbsolute",
             fn({STRING, STRING}, STRING),
             [](NativeContext& context, Args args) {
                 const auto base = text(args[1]);

                 if (!isAbsolute(base)) {
                     invalidArgument("path::toAbsolute: the base \"" + std::string(base) + "\" is not absolute");
                 }

                 return context.makeString(toAbsolute(text(args[0]), base));
             },
             {"path", "base"});
    path.add("relative",
             fn({STRING, STRING}, STRING),
             [](NativeContext& context, Args args) {
                 return context.makeString(relative(normalize(text(args[0])), normalize(text(args[1]))));
             },
             {"path", "base"});
    // T82: by the text alone, with the patterns of fs::glob.
    path.add("matches",
             fn({STRING, STRING}, BOOL),
             [](NativeContext&, Args args) {
                 const auto path = normalize(text(args[0]));
                 const auto written = text(args[1]);

                 if (written.empty()) {
                     invalidArgument("path::matches: the pattern is empty");
                 }

                 const PathPattern pattern("path::matches", elements(written));

                 if (rootOf(path) != rootOf(written)) {
                     return scalar(ikibool_t{false});
                 }

                 auto states = pattern.start();

                 for (const auto element : elements(path)) {
                     if (element != ".") {
                         states = pattern.next(states, element);
                     }
                 }

                 return scalar(static_cast<ikibool_t>(pattern.matched(states)));
             },
             {"path", "pattern"});
    path.add("elements",
             fn({STRING}, STRING_LIST),
             [](NativeContext& context, Args args) {
                 const auto path = text(args[0]);
                 std::vector<RawString> parts;

                 if (const auto root = rootOf(path); !root.empty()) {
                     parts.push_back(root);
                 }

                 for (const auto element : elements(path)) {
                     parts.emplace_back(element);
                 }

                 return makeStringList(context, parts);
             },
             {"path"});
}
