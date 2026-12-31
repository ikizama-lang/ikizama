#pragma once

// U29: the folder of the data of an application (ui::applicationFolder(), docs/desktop.md): the one of the system for its
// name (SDL_GetPrefPath(): `~/.local/share/<organization>/<name>/`, `%APPDATA%\<organization>\<name>\`,
// `~/Library/Application Support/<organization>/<name>/`), one given, or a temporary one (headless and the tests, DU14:
// every run starts from an empty folder). It is made when first used, never before: a program that does not use it leaves
// nothing on the disk.
//
// It also keeps the places and sizes of the windows that are remembered (`ui::Window.remember`), in `windows.json`: the VM
// thread reads them when it tells a window to the main thread, and writes them when the window closes (and at the end),
// with what the main thread told of the window (events::WindowPlacement). Every function takes its lock: the main thread
// may ask for the folder too.
#include "render/geometry.h"

#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>

namespace ikizama::gui {

struct DataFolderOptions
{
    // This folder (made when missing).
    std::filesystem::path folder;
    // Without a folder: a new temporary one, removed with the DataFolder.
    bool temporary = false;
    // Without either: the folder of the system for the organization and the name (UTF-8); an empty name is the one of
    // the application for SDL (SDL_PROP_APP_METADATA_NAME_STRING), and without that there is no folder.
    std::string organization;
    std::string name;
};

// The place and size of a window when it closed.
struct RememberedWindow
{
    // Logical units.
    float width = 0;
    float height = 0;
    // Its top left corner on the screen, in the coordinates of the system; none when the system does not say (Wayland,
    // headless).
    std::optional<Point> position;
    bool maximized = false;

    friend bool operator==(const RememberedWindow&, const RememberedWindow&) = default;
};

class DataFolder
{
public:
    explicit DataFolder(DataFolderOptions options);
    ~DataFolder();
    DataFolder(const DataFolder&) = delete;
    DataFolder& operator=(const DataFolder&) = delete;

    // The folder, made at the first call; empty when it cannot be made (the reason in `error`).
    [[nodiscard]] std::filesystem::path path(std::string* error = nullptr);
    // Whether it was made (by path()).
    [[nodiscard]] bool made() const;

    // The window remembered under the name (read from `windows.json` at the first call).
    [[nodiscard]] std::optional<RememberedWindow> window(const std::string& name);
    // Remembers it and writes the file (a failure is ignored: the window is not remembered).
    void rememberWindow(const std::string& name, const RememberedWindow& window);

private:
    // With the lock taken.
    void resolve();
    void loadWindows();

    mutable std::mutex m_mutex;
    DataFolderOptions m_options;
    std::filesystem::path m_path;
    bool m_resolved = false;
    std::string m_error;
    bool m_windowsLoaded = false;
    std::map<std::string, RememberedWindow> m_windows;
};

} // namespace ikizama::gui
