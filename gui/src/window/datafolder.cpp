#include "window/datafolder.h"

#include "ikizama/core/common/json.h"

#include <SDL3/SDL.h>

#include <fstream>
#include <random>
#include <sstream>
#include <system_error>

namespace ikizama::gui {

namespace json = core::common::json;

namespace {

constexpr const char* WindowsFile = "windows.json";

std::filesystem::path fromUtf8(const std::string& text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string toUtf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

} // namespace

DataFolder::DataFolder(DataFolderOptions options) : m_options(std::move(options))
{
}

DataFolder::~DataFolder()
{
    if (m_options.folder.empty() && m_options.temporary && !m_path.empty()) {
        std::error_code ignored;
        std::filesystem::remove_all(m_path, ignored);
    }
}

std::filesystem::path DataFolder::path(std::string* error)
{
    const std::lock_guard lock(m_mutex);
    resolve();

    if (error != nullptr) {
        *error = m_error;
    }

    return m_path;
}

void DataFolder::resolve()
{
    if (!m_resolved) {
        m_resolved = true;
        std::error_code failure;

        if (!m_options.folder.empty()) {
            std::filesystem::create_directories(m_options.folder, failure);

            if (failure) {
                m_error = "cannot make the folder " + toUtf8(m_options.folder) + ": " + failure.message();
            }
            else {
                m_path = std::filesystem::absolute(m_options.folder, failure);
            }
        }
        else if (m_options.temporary) {
            const std::filesystem::path base = std::filesystem::temp_directory_path(failure);
            std::random_device device;

            for (int attempt = 0; !failure && attempt < 16 && m_path.empty(); ++attempt) {
                std::ostringstream name;
                name << "ikizama-gui-data-" << std::hex << device() << device();

                if (std::filesystem::create_directory(base / name.str(), failure)) {
                    m_path = base / name.str();
                }
            }

            if (m_path.empty()) {
                m_error = "cannot make a temporary folder" + (failure ? ": " + failure.message() : std::string());
            }
        }
        else {
            std::string name = m_options.name;

            if (name.empty()) {
                const char* given = SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_NAME_STRING);
                name = given != nullptr ? given : "";
            }

            if (name.empty()) {
                m_error = "the application has no name";
            }
            else if (char* folder = SDL_GetPrefPath(m_options.organization.c_str(), name.c_str()); folder != nullptr) {
                m_path = fromUtf8(folder);
                SDL_free(folder);
            }
            else {
                m_error = SDL_GetError();
            }
        }
    }
}

bool DataFolder::made() const
{
    const std::lock_guard lock(m_mutex);
    return !m_path.empty();
}

void DataFolder::loadWindows()
{
    if (m_windowsLoaded) {
        return;
    }

    m_windowsLoaded = true;
    std::ifstream file(m_path / WindowsFile, std::ios::binary);

    if (!file) {
        return;
    }

    std::ostringstream text;
    text << file.rdbuf();

    try {
        const json::Value document = json::parse(text.str());

        if (!document.isObject()) {
            return;
        }

        for (const auto& [name, value] : document.asObject()) {
            if (!value.isObject()) {
                continue;
            }

            RememberedWindow window;
            window.width = float(value["width"].asDouble());
            window.height = float(value["height"].asDouble());
            window.maximized = value["maximized"].asBool();

            if (value["x"].isNumber() && value["y"].isNumber()) {
                window.position = Point{float(value["x"].asDouble()), float(value["y"].asDouble())};
            }

            // A file changed by hand: what is not a size is forgotten.
            if (window.width >= 1 && window.height >= 1 && window.width < 1e5f && window.height < 1e5f) {
                m_windows[name] = window;
            }
        }
    } catch (const json::ParseError&) {
        // A broken file is forgotten (and written again at the next close).
    }
}

std::optional<RememberedWindow> DataFolder::window(const std::string& name)
{
    const std::lock_guard lock(m_mutex);

    // Reading makes no folder that was not there (a temporary one not made yet is empty); the one of the system is made
    // by SDL when asked, as it will be when the window closes.
    if (!m_resolved && (m_options.temporary || !m_options.folder.empty())) {
        std::error_code ignored;

        if (m_options.folder.empty() || !std::filesystem::is_directory(m_options.folder, ignored)) {
            return std::nullopt;
        }
    }

    resolve();

    if (m_path.empty()) {
        return std::nullopt;
    }

    loadWindows();
    const auto found = m_windows.find(name);
    return found != m_windows.end() ? std::optional(found->second) : std::nullopt;
}

void DataFolder::rememberWindow(const std::string& name, const RememberedWindow& window)
{
    const std::lock_guard lock(m_mutex);
    resolve();

    if (m_path.empty()) {
        return;
    }

    loadWindows();

    if (const auto found = m_windows.find(name); found != m_windows.end() && found->second == window) {
        return;
    }

    m_windows[name] = window;
    json::Value document = json::Value::makeObject();

    for (const auto& [key, value] : m_windows) {
        json::Value entry = json::Value::makeObject({{"width", double(value.width)}, {"height", double(value.height)}});

        if (value.position) {
            entry.set("x", double(value.position->x));
            entry.set("y", double(value.position->y));
        }

        entry.set("maximized", value.maximized);
        document.set(key, std::move(entry));
    }

    // Written aside, then moved over the old one: a crash never leaves half a file.
    const std::filesystem::path target = m_path / WindowsFile;
    const std::filesystem::path written = m_path / (std::string(WindowsFile) + ".new");
    {
        std::ofstream file(written, std::ios::binary | std::ios::trunc);
        file << document.dump() << '\n';

        if (!file) {
            return;
        }
    }
    std::error_code ignored;
    std::filesystem::rename(written, target, ignored);
}

} // namespace ikizama::gui
