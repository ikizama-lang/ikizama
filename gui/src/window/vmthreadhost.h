#pragma once

#include "window/vmthread.h"

#include "items/drag.h"
#include "items/flickable.h"
#include "items/itemview.h"
#include "items/mousearea.h"
#include "items/treedump.h"
#include "platform/dragout.h"

#include "items/menu.h"
#include "items/popup.h"
#include "platform/menubar.h"
#include "platform/desktop.h"
#include "window/log.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_platform_defines.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
#include <string>
#include <type_traits>
#include <utility>

namespace ikizama::gui {

// U22: what the items ask of the system. Headless the clipboard is the one in memory and the conventions those of the
// tests (SceneHost).
class VmThread::Host final : public SceneHost
{
public:
    explicit Host(VmThread& thread) : m_thread(thread)
    {
    }

    [[nodiscard]] EditingConventions conventions() const override
    {
        if (m_thread.m_options.headless) {
            return SceneHost::conventions();
        }

        EditingConventions conventions;
#if defined(SDL_PLATFORM_APPLE)
        conventions.mac = true;
#endif
#if defined(SDL_PLATFORM_APPLE) || defined(SDL_PLATFORM_WINDOWS)
        conventions.primarySelection = false;
#endif
        conventions.caretBlink = 0.53;
        return conventions;
    }

    [[nodiscard]] std::optional<double> now() const override
    {
        return m_thread.now();
    }

    [[nodiscard]] bool reducedMotion() const override
    {
        return m_thread.appearance().reducedMotion();
    }

    void setClipboardData(ClipboardKind kind, MimeData data) override
    {
        if (m_thread.m_options.headless) {
            SceneHost::setClipboardData(kind, std::move(data));
            return;
        }

        // Known at once: the system tells it again later (events::ClipboardChanged).
        clipboardState(kind).setFormats(data.formats());
        m_thread.m_commands.push(commands::SetClipboard{kind, std::move(data)});
    }
    void requestClipboardData(ClipboardKind kind,
                              std::vector<std::string> formats,
                              std::function<void(const MimeData&)> function) override
    {
        if (m_thread.m_options.headless) {
            SceneHost::requestClipboardData(kind, std::move(formats), std::move(function));
            return;
        }

        const std::uint64_t id = m_thread.m_nextClipboardRequest++;
        m_thread.m_clipboardRequests.emplace_back(id, std::move(function));
        m_thread.m_commands.push(commands::RequestClipboard{kind, id, std::move(formats)});
    }

    std::uint64_t offerDropData(MimeData data) override
    {
        return m_thread.offerDropData(std::move(data));
    }
    void grantAccess(const std::vector<std::string>& paths, bool write) override
    {
        m_thread.grantAccess(paths, write);
    }
    [[nodiscard]] std::optional<MimeData> takeDropData(std::uint64_t id) override
    {
        const std::lock_guard lock(m_thread.m_clipboardMutex);
        auto& drops = m_thread.m_drops;
        const auto found =
            std::find_if(drops.begin(), drops.end(), [id](const auto& entry) { return entry.first == id; });
        if (found == drops.end()) {
            return std::nullopt;
        }

        MimeData data = std::move(found->second);
        drops.erase(found);
        return data;
    }

    std::uint64_t startTimer(double delay, std::function<void()> function) override
    {
        return m_thread.startTimer(delay, std::move(function), false, true);
    }
    void stopTimer(std::uint64_t timer) override
    {
        m_thread.stopTimer(timer);
    }

    [[nodiscard]] Rect screenArea(const Scene& scene) const override
    {
        for (const WindowState& window : m_thread.m_windows) {
            if (window.scene.get() != &scene) {
                continue;
            }

            const Size size = scene.size();

            if (window.isPopup()) {
                // The one of the window around it, from its corner.
                const WindowState* parent = m_thread.window(window.parent);
                Rect area = parent != nullptr ? screenArea(*parent->scene) : Rect{0, 0, size.width, size.height};
                area.x -= window.area.x;
                area.y -= window.area.y;
                return area;
            }

            if (window.screen) {
                return *window.screen;
            }

            const auto& options = m_thread.m_options;
            const float width = std::max(size.width, options.headlessScreenWidth);
            const float height = std::max(size.height, options.headlessScreenHeight);
            return {std::round((size.width - width) / 2), std::round((size.height - height) / 2), width, height};
        }

        return SceneHost::screenArea(scene);
    }

    bool showMenuBar(Scene& scene, const std::vector<SystemMenuEntry>& menus) override
    {
        if (m_thread.m_options.headless || !platform::hasSystemMenuBar()) {
            return false;
        }

        for (const WindowState& window : m_thread.m_windows) {
            if (!window.isPopup() && window.scene.get() == &scene) {
                m_thread.m_commands.push(
                    commands::SetMenuBar{window.id, std::make_shared<const std::vector<SystemMenuEntry>>(menus)});
                return true;
            }
        }

        return false;
    }

    [[nodiscard]] std::vector<Scene*> applicationScenes() const override
    {
        std::vector<Scene*> scenes;

        for (const WindowState& window : m_thread.m_windows) {
            if (!window.isPopup() && window.scene != nullptr) {
                scenes.push_back(window.scene.get());
            }
        }

        return scenes;
    }

    Scene* openPopupWindow(Scene& around, PopupBase& /*popup*/, const Rect& area, bool passive) override
    {
        if (m_popupsRefused) {
            return nullptr;
        }

        for (const WindowState& window : m_thread.m_windows) {
            if (window.scene.get() == &around) {
                WindowOptions options;
                options.title = window.title;
                options.width = area.width;
                options.height = area.height;
                options.resizable = false;
                options.parent = window.id;
                options.kind = passive ? WindowOptions::Kind::ToolTip : WindowOptions::Kind::Popup;
                options.x = area.x;
                options.y = area.y;
                const WindowId id = m_thread.openWindow(options);
                m_thread.setBackground(id, Color::transparent());
                return m_thread.scene(id);
            }
        }

        return nullptr;
    }
    bool placePopupWindow(Scene& popup, const Rect& area) override
    {
        for (WindowState& window : m_thread.m_windows) {
            if (window.scene.get() == &popup) {
                if (window.area == area) {
                    return false;
                }

                window.area = area;
                window.scene->setSize({area.width, area.height});

                if (!window.untold) {
                    commands::UpdateWindow update;
                    update.window = window.id;
                    update.area = area;
                    m_thread.m_commands.push(std::move(update));
                }

                return true;
            }
        }

        return false;
    }
    void closePopupWindow(Scene& popup) override
    {
        for (const WindowState& window : m_thread.m_windows) {
            if (window.scene.get() == &popup) {
                window.scene->setOwner(nullptr);
                m_thread.closeWindow(window.id);
                return;
            }
        }
    }
    // U26: the windows of the application where the system tells where they are (not headless: a drag stays in its window).
    [[nodiscard]] std::optional<Point> screenPosition(const Scene& scene) const override
    {
        if (m_thread.m_options.headless) {
            return std::nullopt;
        }

        for (const WindowState& window : m_thread.m_windows) {
            if (window.scene.get() == &scene && window.screen) {
                return Point{-window.screen->x, -window.screen->y};
            }
        }

        return std::nullopt;
    }

    // U26: the image of a drag in a window like the one of a tooltip (the pointer goes through it).
    Scene* openDragWindow(Scene& around, const Rect& area) override
    {
        if (m_popupsRefused || m_thread.m_options.headless) {
            return nullptr;
        }

        for (const WindowState& window : m_thread.m_windows) {
            if (window.scene.get() == &around) {
                WindowOptions options;
                options.title = window.title;
                options.width = std::max(area.width, 1.0f);
                options.height = std::max(area.height, 1.0f);
                options.resizable = false;
                options.parent = window.id;
                options.kind = WindowOptions::Kind::ToolTip;
                options.x = area.x;
                options.y = area.y;
                const WindowId id = m_thread.openWindow(options);
                m_thread.setBackground(id, Color::transparent());
                return m_thread.scene(id);
            }
        }

        return nullptr;
    }

    [[nodiscard]] bool canDragOut(const Scene& /*scene*/) const override
    {
        return !m_thread.m_options.headless && platform::dragOutAvailable();
    }

    bool startSystemDrag(Scene& scene,
                         std::shared_ptr<const MimeData> data,
                         DropActions actions,
                         DropAction proposed) override
    {
        for (const WindowState& window : m_thread.m_windows) {
            if (window.scene.get() == &scene) {
                m_thread.m_commands.push(commands::StartDrag{window.id, std::move(data), actions, proposed});
                return true;
            }
        }

        return false;
    }

    void placeDragWindow(Scene& window, const Rect& area) override
    {
        (void)placePopupWindow(window, area);
    }

    void closeDragWindow(Scene& window) override
    {
        closePopupWindow(window);
    }

    // The system does not open the windows of the popups: they stay in the windows of their items.
    void refusePopups()
    {
        m_popupsRefused = true;
    }

    void loadImage(const std::string& path, bool asynchronous, std::function<void(ImageResult)> function) override
    {
        // Headless at once: the frames of a test, or of `--headless --frames`, show their images (DU14).
        if (m_thread.m_options.headless || !asynchronous) {
            SceneHost::loadImage(path, asynchronous, std::move(function));
            return;
        }

        if (!m_thread.m_loader) {
            CommandQueue& commands = m_thread.m_commands;
            m_thread.m_loader =
                std::make_unique<ImageLoader>([&commands] { commands.push(commands::DeliverImages{}); });
        }

        m_thread.m_loader->load(path, std::move(function));
    }

private:
    VmThread& m_thread;
    bool m_popupsRefused = false;
};

} // namespace ikizama::gui
