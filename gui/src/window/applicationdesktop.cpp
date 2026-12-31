// What an application shows outside its windows: the dialogs of the system, the tray, the badge (main thread).
#include "window/application.h"

#include "platform/desktop.h"

#include "window/dialogsink.h"
#include "window/log.h"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_tray.h>

#include <algorithm>
#include <memory>
#include <mutex>

namespace ikizama::gui {

void Application::showDialog(std::uint64_t id, const std::shared_ptr<const DialogRequest>& request)
{
    const Window* target = window(request->window);
    SDL_Window* around = target != nullptr ? target->sdlWindow() : nullptr;

    if (request->isMessage()) {
        // Shown and answered here: the windows wait meanwhile (the thread of the VM goes on).
        std::vector<SDL_MessageBoxButtonData> buttons;

        for (std::size_t index = 0; index < request->buttons.size(); ++index) {
            SDL_MessageBoxButtonFlags flags = 0;

            if (index == 0) {
                flags |= SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
            }

            if (index + 1 == request->buttons.size()) {
                flags |= SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
            }

            buttons.push_back({flags, int(index), request->buttons[index].c_str()});
        }

        static constexpr SDL_MessageBoxFlags Levels[] = {
            SDL_MESSAGEBOX_INFORMATION, SDL_MESSAGEBOX_WARNING, SDL_MESSAGEBOX_ERROR};
        const SDL_MessageBoxData data{Levels[std::size_t(request->level)],
                                      around,
                                      request->title.c_str(),
                                      request->text.c_str(),
                                      int(buttons.size()),
                                      buttons.data(),
                                      nullptr};
        int chosen = -1;
        DialogAnswer answer;

        if (!SDL_ShowMessageBox(&data, &chosen)) {
            answer.error = SDL_GetError();
        }
        else if (chosen >= 0 && std::size_t(chosen) < request->buttons.size()) {
            answer.values.push_back(request->buttons[std::size_t(chosen)]);
        }

        m_dialogSink->answer(id, std::move(answer));
        return;
    }

    // What SDL reads until the answer, on whatever thread it comes.
    struct Asked
    {
        std::shared_ptr<DialogSink> sink;
        std::uint64_t id = 0;
        std::shared_ptr<const DialogRequest> request;
        std::vector<std::string> patterns;
        std::vector<SDL_DialogFileFilter> filters;
    };
    auto asked = std::make_unique<Asked>();
    asked->sink = m_dialogSink;
    asked->id = id;
    asked->request = request;
    asked->patterns.reserve(request->filters.size());

    for (const auto& [name, extensions] : request->filters) {
        std::string pattern;

        for (const std::string& extension : extensions) {
            pattern += (pattern.empty() ? "" : ";") + extension;
        }

        asked->patterns.push_back(pattern.empty() ? "*" : pattern);
        asked->filters.push_back({name.c_str(), asked->patterns.back().c_str()});
    }

    const SDL_PropertiesID properties = SDL_CreateProperties();

    if (!asked->filters.empty()) {
        SDL_SetPointerProperty(properties, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, asked->filters.data());
        SDL_SetNumberProperty(properties, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, Sint64(asked->filters.size()));
    }

    if (around != nullptr) {
        SDL_SetPointerProperty(properties, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, around);
    }

    if (!request->location.empty()) {
        SDL_SetStringProperty(properties, SDL_PROP_FILE_DIALOG_LOCATION_STRING, request->location.c_str());
    }

    if (!request->title.empty()) {
        SDL_SetStringProperty(properties, SDL_PROP_FILE_DIALOG_TITLE_STRING, request->title.c_str());
    }

    SDL_SetBooleanProperty(
        properties, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN, request->kind == DialogRequest::Kind::OpenFiles);
    const SDL_FileDialogType type = request->kind == DialogRequest::Kind::SaveFile ? SDL_FILEDIALOG_SAVEFILE
                                    : request->kind == DialogRequest::Kind::Folder ? SDL_FILEDIALOG_OPENFOLDER
                                                                                   : SDL_FILEDIALOG_OPENFILE;
    SDL_ShowFileDialogWithProperties(
        type,
        [](void* data, const char* const* files, int /*filter*/) {
            const std::unique_ptr<Asked> owned(static_cast<Asked*>(data));
            DialogAnswer answer;

            if (files == nullptr) {
                answer.error = SDL_GetError();
            }

            for (; files != nullptr && *files != nullptr; ++files) {
                answer.values.emplace_back(*files);
            }

            owned->sink->answer(owned->id, std::move(answer));
        },
        asked.release(),
        properties);
    SDL_DestroyProperties(properties);
}

// U27: the desktop outside the windows.

platform::DesktopServices& Application::desktop()
{
    if (!m_desktop) {
        m_desktop = std::make_unique<platform::DesktopServices>([this](std::uint64_t id, NotificationAnswer answer) {
            {
                const std::lock_guard lock(m_desktopMutex);
                m_desktopAnswers.emplace_back(id, std::move(answer));
            }
            m_desktopAnswered.store(true);
            wake();
        });
    }

    return *m_desktop;
}

void Application::setBadge(int count)
{
    m_badge = count;
    std::vector<SDL_Window*> windows;

    for (const auto& window : m_windows) {
        if (!window->headless() && !window->isPopup()) {
            windows.push_back(window->sdlWindow());
        }
    }

    desktop().setBadge(count, windows);
}

void Application::setTray(TrayId id, std::shared_ptr<const TrayData> data)
{
    auto found = std::find_if(m_trays.begin(), m_trays.end(), [id](const SystemTray& tray) { return tray.id == id; });

    if (!data) {
        if (found != m_trays.end()) {
            SDL_DestroyTray(found->tray);
            m_trays.erase(found);
        }

        return;
    }

    if (!m_videoInitialized) {
        return;
    }

    // Straight RGBA, as SDL wants it.
    SDL_Surface* icon = nullptr;

    if (data->icon && !data->icon->empty()) {
        icon = SDL_CreateSurfaceFrom(data->icon->width,
                                     data->icon->height,
                                     SDL_PIXELFORMAT_RGBA32,
                                     const_cast<std::uint8_t*>(data->icon->pixels.data()),
                                     data->icon->width * 4);
    }

    if (found == m_trays.end()) {
        SDL_Tray* tray = SDL_CreateTray(icon, data->toolTip.empty() ? nullptr : data->toolTip.c_str());

        if (tray == nullptr) {
            log(LogLevel::Warning, std::string("the system has no tray for the icon: ") + SDL_GetError());
            SDL_DestroySurface(icon);
            return;
        }

        m_trays.push_back({id, tray, nullptr, {}});
        found = std::prev(m_trays.end());
    }
    else {
        if (found->data->icon != data->icon) {
            SDL_SetTrayIcon(found->tray, icon);
        }

        if (found->data->toolTip != data->toolTip) {
            SDL_SetTrayTooltip(found->tray, data->toolTip.c_str());
        }
    }

    SDL_DestroySurface(icon);

    if (found->data == nullptr || found->data->menu != data->menu) {
        SDL_TrayMenu* menu = SDL_GetTrayMenu(found->tray);

        if (menu == nullptr && !data->menu.empty()) {
            menu = SDL_CreateTrayMenu(found->tray);
        }

        if (menu != nullptr) {
            int count = 0;
            const SDL_TrayEntry* const* entries = SDL_GetTrayEntries(menu, &count);
            const std::vector<const SDL_TrayEntry*> before(entries, entries + std::max(count, 0));

            for (const SDL_TrayEntry* entry : before) {
                SDL_RemoveTrayEntry(const_cast<SDL_TrayEntry*>(entry));
            }

            found->choices.clear();
            buildTrayMenu(menu, data->menu, *found);
        }
    }

    found->data = std::move(data);
}

void Application::buildTrayMenu(SDL_TrayMenu* menu, const std::vector<SystemMenuEntry>& entries, SystemTray& tray)
{
    for (const SystemMenuEntry& line : entries) {
        if (line.kind == SystemMenuEntry::Kind::Separator) {
            SDL_InsertTrayEntryAt(menu, -1, nullptr, SDL_TRAYENTRY_BUTTON);
            continue;
        }

        SDL_TrayEntryFlags flags = line.kind == SystemMenuEntry::Kind::Menu ? SDL_TRAYENTRY_SUBMENU
                                   : line.checkable                         ? SDL_TRAYENTRY_CHECKBOX
                                                                            : SDL_TRAYENTRY_BUTTON;

        if (!line.enabled) {
            flags |= SDL_TRAYENTRY_DISABLED;
        }

        if (line.checkable && line.checked && line.kind != SystemMenuEntry::Kind::Menu) {
            flags |= SDL_TRAYENTRY_CHECKED;
        }

        SDL_TrayEntry* entry = SDL_InsertTrayEntryAt(menu, -1, line.text.c_str(), flags);

        if (entry == nullptr) {
            continue;
        }

        if (line.kind == SystemMenuEntry::Kind::Menu) {
            if (SDL_TrayMenu* submenu = SDL_CreateTraySubmenu(entry); submenu != nullptr) {
                buildTrayMenu(submenu, line.entries, tray);
            }

            continue;
        }

        tray.choices.push_back(std::make_unique<TrayChoice>(TrayChoice{this, tray.id, line.id}));
        SDL_SetTrayEntryCallback(
            entry,
            [](void* data, SDL_TrayEntry*) {
                const auto* choice = static_cast<const TrayChoice*>(data);

                if (choice->application->m_vmThread) {
                    choice->application->m_vmThread->post(events::TrayChosen{choice->tray, choice->entry});
                }
            },
            tray.choices.back().get());
    }
}

} // namespace ikizama::gui
