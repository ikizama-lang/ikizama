#pragma once

// U27: the notifications of the system and the badge of the icon of the application (window/desktop.h), which SDL does
// not have (its tray and the progress in the taskbar it has: window/application.cpp uses them):
// - Linux: D-Bus, libdbus-1 loaded at run time as SDL does: org.freedesktop.Notifications for the notifications, the
//   signal com.canonical.Unity.LauncherEntry for the badge (KDE, the docks of GNOME);
// - Windows: the toasts of WinRT (C++/WinRT of the Windows SDK), the AppUserModelID of the application registered by its
//   name under HKCU\Software\Classes\AppUserModelId at the first notification; the badge is an overlay of the icon of
//   each window in the taskbar (ITaskbarList3);
// - macOS: UNUserNotificationCenter, only inside an application bundle (a process without one has no identity there:
//   notificationsSupported() is false); the badge is the label of the tile of the dock.
// The name of the application is the one of SDL's metadata (SDL_PROP_APP_METADATA_NAME_STRING, set by ikizama-gui to
// the name of the program), its identifier SDL_PROP_APP_METADATA_IDENTIFIER_STRING.
#include "window/desktop.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

struct SDL_Window;

namespace ikizama::gui::platform {

// The system can show notifications for this process. Any thread; cheap (no connection is made).
[[nodiscard]] bool notificationsSupported();

// Main thread. The answers come on any thread (the system's).
class DesktopServices
{
public:
    using Answered = std::function<void(std::uint64_t, NotificationAnswer)>;

    explicit DesktopServices(Answered answered);
    ~DesktopServices();
    DesktopServices(const DesktopServices&) = delete;
    DesktopServices& operator=(const DesktopServices&) = delete;

    // Answered once: clicked, a button, closed, or failed.
    void showNotification(std::uint64_t id, const NotificationRequest& request);
    // Taken back by the program: no answer.
    void closeNotification(std::uint64_t id);
    // 0: none. The windows of the application (the overlays of Windows go on each).
    void setBadge(int count, const std::vector<SDL_Window*>& windows);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace ikizama::gui::platform
