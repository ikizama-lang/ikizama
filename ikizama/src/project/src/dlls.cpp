#include "dlls.h"

#include <algorithm>
#include <functional>
#include <set>

namespace {

char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string lowerCase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), lower);
    return text;
}

// The names, in lower case, that the text of an executable contains.
std::set<std::string> namesIn(std::span<const std::byte> bytes, const std::set<std::string>& names)
{
    std::string text(bytes.size(), '\0');
    std::transform(bytes.begin(), bytes.end(), text.begin(), [](std::byte b) { return lower(static_cast<char>(b)); });
    std::set<std::string> found;

    for (const auto& name : names) {
        // With the zero at its end.
        const std::boyer_moore_horspool_searcher searcher(name.c_str(), name.c_str() + name.size() + 1);

        for (auto it = text.cbegin(); (it = std::search(it, text.cend(), searcher)) != text.cend(); ++it) {
            // Not the end of a longer name.
            const auto before = it == text.cbegin() ? '\0' : it[-1];

            if (!((before >= 'a' && before <= 'z') || (before >= '0' && before <= '9') || before == '_' ||
                  before == '-' || before == '.')) {
                found.insert(name);
                break;
            }
        }
    }

    return found;
}

} // namespace

std::vector<std::string> ikizama::project::neededDlls(std::span<const std::byte> executable,
                                                      const std::map<std::string, std::vector<std::byte>>& libraries)
{
    std::map<std::string, std::string> files;
    std::set<std::string> left;

    for (const auto& [file, bytes] : libraries) {
        files[lowerCase(file)] = file;
        left.insert(lowerCase(file));
    }

    std::vector<std::string> needed;
    std::vector<std::span<const std::byte>> waiting{executable};

    while (!waiting.empty()) {
        const auto bytes = waiting.back();
        waiting.pop_back();

        for (const auto& name : namesIn(bytes, left)) {
            left.erase(name);
            needed.push_back(files[name]);
            waiting.emplace_back(libraries.at(files[name]));
        }
    }

    std::sort(needed.begin(), needed.end());
    return needed;
}
