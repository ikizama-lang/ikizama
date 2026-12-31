#include "platform/fontfolders.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <string_view>

namespace ikizama::gui::platform {

namespace {

#if !defined(__APPLE__)
std::string environment(const char* name)
{
    const char* value = SDL_getenv(name);
    return value != nullptr ? value : "";
}
#endif

// A folder joined with a relative path, with the separator of the platform.
std::string join(std::string folder, std::string_view path)
{
#ifdef _WIN32
    constexpr char Separator = '\\';
#else
    constexpr char Separator = '/';
#endif
    if (!folder.empty() && folder.back() != '/' && folder.back() != '\\') {
        folder.push_back(Separator);
    }

    folder.append(path);
    return folder;
}

} // namespace

std::vector<std::string> fontFolders()
{
    std::vector<std::string> folders;
    const char* homeFolder = SDL_GetUserFolder(SDL_FOLDER_HOME);
    const std::string home = homeFolder != nullptr ? homeFolder : "";
#if defined(_WIN32)
    std::string windows = environment("WINDIR");

    if (windows.empty()) {
        windows = environment("SystemRoot");
    }

    if (windows.empty()) {
        windows = "C:\\Windows";
    }

    folders.push_back(join(windows, "Fonts"));

    if (const std::string local = environment("LOCALAPPDATA"); !local.empty()) {
        folders.push_back(join(local, "Microsoft\\Windows\\Fonts"));
    }
#elif defined(__APPLE__)
    folders.emplace_back("/System/Library/Fonts");
    folders.emplace_back("/Library/Fonts");

    if (!home.empty()) {
        folders.push_back(join(home, "Library/Fonts"));
    }
#else
    std::string dataHome = environment("XDG_DATA_HOME");

    if (dataHome.empty() && !home.empty()) {
        dataHome = join(home, ".local/share");
    }

    if (!dataHome.empty()) {
        folders.push_back(join(dataHome, "fonts"));
    }

    if (!home.empty()) {
        folders.push_back(join(home, ".fonts"));
    }

    std::string dataDirectories = environment("XDG_DATA_DIRS");

    if (dataDirectories.empty()) {
        dataDirectories = "/usr/local/share:/usr/share";
    }

    std::string_view rest = dataDirectories;

    while (!rest.empty()) {
        const std::size_t colon = rest.find(':');
        const std::string_view directory = rest.substr(0, colon);

        if (!directory.empty()) {
            folders.push_back(join(std::string(directory), "fonts"));
        }

        rest = colon == std::string_view::npos ? std::string_view{} : rest.substr(colon + 1);
    }
#endif
    return folders;
}

std::vector<std::string> monospaceFamilies()
{
#if defined(_WIN32)
    return {"Cascadia Mono", "Consolas", "Lucida Console", "Courier New"};
#elif defined(__APPLE__)
    return {"SF Mono", "Menlo", "Monaco", "Courier New"};
#else
    return {"DejaVu Sans Mono",
            "Noto Sans Mono",
            "Liberation Mono",
            "Ubuntu Mono",
            "Cascadia Mono",
            "Source Code Pro",
            "FreeMono"};
#endif
}

} // namespace ikizama::gui::platform
