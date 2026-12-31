// The windows of a VmThread: their state, what changes in them, the ones that belong to others.
#include "window/vmthread.h"

#include "items/popup.h"
#include "window/log.h"

#include <algorithm>
#include <string>
#include <utility>

namespace ikizama::gui {

WindowId VmThread::openWindow(const WindowOptions& options)
{
    const WindowId id = m_nextWindowId++;
    addWindow(id, WindowGeometry::fromLogical(options.width, options.height, 1));
    WindowState& state = *findWindow(id);
    state.title = options.title;
    state.resizable = options.resizable;
    state.minimum = {options.minimumWidth, options.minimumHeight};
    state.untold = true;
    state.parent = options.parent;
    state.modal = options.modal;
    state.kind = options.kind;
    state.area = {options.x, options.y, options.width, options.height};
    return id;
}

void VmThread::tellWindows()
{
    for (WindowState& state : m_windows) {
        if (state.untold) {
            state.untold = false;
            WindowOptions options;
            options.title = state.title;
            options.width = state.isPopup() ? state.area.width : state.geometry.logicalWidth;
            options.height = state.isPopup() ? state.area.height : state.geometry.logicalHeight;
            options.resizable = state.resizable;
            options.minimumWidth = state.minimum.width;
            options.minimumHeight = state.minimum.height;
            options.parent = state.parent;
            options.modal = state.modal;
            options.kind = state.kind;
            options.x = state.area.x;
            options.y = state.area.y;
            options.remember = state.remember;

            // U29: where it was the last time, and its size then.
            if (const auto remembered = !state.isPopup() && !state.remember.empty() && m_dataFolder != nullptr
                                            ? m_dataFolder->window(state.remember)
                                            : std::nullopt;
                remembered) {
                state.geometry = WindowGeometry::fromLogical(remembered->width, remembered->height, 1);
                state.scene->setSize({remembered->width, remembered->height});
                options.width = remembered->width;
                options.height = remembered->height;
                options.position = remembered->position;
                options.maximized = remembered->maximized;
            }

            m_commands.push(commands::OpenWindow{state.id, std::move(options)});

            // U27: set before the main thread knew the window.
            if (state.progress != TaskbarProgress::None) {
                commands::UpdateWindow update;
                update.window = state.id;
                update.progress = std::pair(state.progress, state.progressValue);
                m_commands.push(std::move(update));
            }
        }
    }
}

void VmThread::setRemember(WindowId window, std::string name)
{
    if (WindowState* state = findWindow(window); state != nullptr) {
        state->remember = std::move(name);
    }
}

void VmThread::rememberWindow(const WindowState& state)
{
    if (state.remember.empty() || state.isPopup() || state.untold || m_dataFolder == nullptr) {
        return;
    }

    // Headless (or before the main thread said where it is) the size that this thread knows.
    RememberedWindow placement = state.placement.value_or(RememberedWindow{});

    if (!state.placement) {
        placement.width = state.geometry.logicalWidth;
        placement.height = state.geometry.logicalHeight;
    }

    m_dataFolder->rememberWindow(state.remember, placement);
}

void VmThread::grantAccess(const std::vector<std::string>& paths, bool write)
{
    if (m_vm == nullptr || paths.empty()) {
        return;
    }

    embed::Permissions permissions = m_vm->permissions();

    for (const std::string& path : paths) {
        // (An empty target would grant the whole kind.)
        if (path.empty()) {
            continue;
        }

        permissions.allow(core::common::PermissionKind::Read, path);

        if (write) {
            permissions.allow(core::common::PermissionKind::Write, path);
        }
    }

    m_vm->setPermissions(std::move(permissions));
}

void VmThread::setTitle(WindowId window, const std::string& title)
{
    WindowState* state = findWindow(window);

    if (state == nullptr || state->title == title) {
        return;
    }

    state->title = title;

    if (!state->untold) {
        m_commands.push(commands::UpdateWindow{window, title, {}, {}, {}, {}, {}});
    }
}

void VmThread::setSize(WindowId window, float width, float height)
{
    WindowState* state = findWindow(window);

    if (state == nullptr) {
        return;
    }

    if (state->untold) {
        state->geometry = WindowGeometry::fromLogical(width, height, 1);
        state->scene->setSize({width, height});
        return;
    }

    // The system decides: a WindowChanged tells the new size.
    m_commands.push(commands::UpdateWindow{window, {}, std::pair(width, height), {}, {}, {}, {}});
}

void VmThread::setResizable(WindowId window, bool resizable)
{
    WindowState* state = findWindow(window);

    if (state == nullptr || state->resizable == resizable) {
        return;
    }

    state->resizable = resizable;

    if (!state->untold) {
        m_commands.push(commands::UpdateWindow{window, {}, {}, resizable, {}, {}, {}});
    }
}

void VmThread::setMinimumSize(WindowId window, float width, float height)
{
    WindowState* state = findWindow(window);

    if (state == nullptr || state->minimum == Size{width, height}) {
        return;
    }

    state->minimum = {width, height};

    if (!state->untold) {
        m_commands.push(commands::UpdateWindow{window, {}, {}, {}, std::pair(width, height), {}, {}});
    }
}

// U24: the windows of a window.

void VmThread::setParent(WindowId window, WindowId parent, bool modal)
{
    WindowState* state = findWindow(window);

    if (state == nullptr || (state->parent == parent && state->modal == modal)) {
        return;
    }

    state->parent = parent;
    state->modal = modal;

    if (!state->untold) {
        commands::UpdateWindow update;
        update.window = window;
        update.parent = std::pair(parent, modal);
        m_commands.push(std::move(update));
    }
}

void VmThread::raiseWindow(WindowId window)
{
    if (findWindow(window) != nullptr) {
        tellWindows();
        m_commands.push(commands::RaiseWindow{window});
    }
}

WindowId VmThread::applicationWindow(WindowId id) const
{
    const WindowState* state = window(id);

    while (state != nullptr && state->isPopup()) {
        id = state->parent;
        state = window(id);
    }

    return id;
}

WindowId VmThread::blockedBy(WindowId id) const
{
    id = applicationWindow(id);
    // The windows it belongs to, and itself.
    std::vector<WindowId> family;

    for (const WindowState* state = window(id); state != nullptr && family.size() <= m_windows.size();
         state = window(state->parent)) {
        family.push_back(state->id);
    }

    // The last opened first: the one the user can use.
    for (auto state = m_windows.rbegin(); state != m_windows.rend(); ++state) {
        if (!state->modal || std::find(family.begin(), family.end(), state->id) != family.end()) {
            continue;
        }

        if (state->parent == 0) {
            return state->id;
        }

        // Of the window it belongs to, and of those that one belongs to.
        for (const WindowState* around = window(state->parent); around != nullptr; around = window(around->parent)) {
            if (around->id == id) {
                return state->id;
            }

            if (around->parent == around->id) {
                break;
            }
        }
    }

    return 0;
}

bool VmThread::blocks(WindowId window, const InputEvent& input) const
{
    if (m_windows.size() < 2) {
        return false;
    }

    // What was going on ends (a release, the pointer that leaves, the keyboard that goes).
    bool begins = std::holds_alternative<WheelInput>(input) || std::holds_alternative<PinchInput>(input) ||
                  std::holds_alternative<TextInput>(input) || std::holds_alternative<CompositionInput>(input);
    if (const auto* pointer = std::get_if<PointerInput>(&input); pointer != nullptr) {
        begins = pointer->kind == PointerInput::Kind::Press ||
                 (pointer->kind == PointerInput::Kind::Move && pointer->buttons == buttons::None);
    }

    if (const auto* key = std::get_if<KeyInput>(&input); key != nullptr) {
        begins = key->pressed;
    }

    return begins && blockedBy(window) != 0;
}

Point VmThread::popupOffset(WindowId id) const
{
    Point offset;

    for (const WindowState* state = window(id); state != nullptr && state->isPopup(); state = window(state->parent)) {
        offset.x += state->area.x;
        offset.y += state->area.y;
    }

    return offset;
}

void VmThread::closeChildren(WindowId window)
{
    // Each closing may close others.
    for (;;) {
        const auto child = std::find_if(m_windows.begin(), m_windows.end(), [window](const WindowState& state) {
            return state.parent == window && state.id != window;
        });

        if (child == m_windows.end()) {
            return;
        }

        PopupBase* popup = child->scene->owner();
        const WindowId id = child->id;

        if (popup != nullptr) {
            popup->setOpened(false);
        }

        // An application window, or one its popup did not close.
        closeWindow(id);
    }
}

void VmThread::closeWindow(WindowId window)
{
    if (findWindow(window) == nullptr) {
        return;
    }

    closeChildren(window);

    // A handler of theirs may have closed it.
    if (findWindow(window) == nullptr) {
        return;
    }

    const bool told = !findWindow(window)->untold;
    rememberWindow(*findWindow(window));
    forgetWindow(window);

    if (told) {
        m_commands.push(commands::CloseWindow{window});
    }

    // U27: an application with a tray icon lives on without windows.
    if (m_windows.empty() && m_trays.empty() && m_options.quitOnLastWindowClosed) {
        quit(0);
    }
}

void VmThread::forgetWindow(WindowId window)
{
    ++m_windowChanges;

    for (WindowState& state : m_windows) {
        if (state.id == window) {
            m_closedScenes.push_back(std::move(state.scene));
        }
    }

    const WindowState* state = findWindow(window);
    const bool application = state != nullptr && !state->isPopup();
    std::erase_if(m_windows, [&](const WindowState& other) { return other.id == window; });

    if (application && m_onWindowClosed) {
        m_onWindowClosed(window);
    }
}

void VmThread::addWindow(WindowId id, const WindowGeometry& geometry)
{
    ++m_windowChanges;
    WindowState state;
    state.id = id;
    state.geometry = geometry;
    state.content = {id, 1, {}, {}};
    state.scene = std::make_unique<Scene>(&fonts(), m_references);
    state.scene->setWindow(state.id);
    state.scene->setOnChange([this] { sceneChanged(); });
    state.scene->setGraph(m_graph.get());
    state.scene->setOnWarning([this](std::string_view message) { log(LogLevel::Warning, message); });
    state.scene->input().setOnCursor([this, id](CursorShape cursor) {
        tellWindows();
        m_commands.push(commands::SetCursor{id, cursor});
    });
    state.scene->setHost(m_host.get());
    state.scene->input().setOnTextInput([this, id](const TextInputState& input) {
        tellWindows();
        m_commands.push(commands::SetTextInput{applicationWindow(id), input});
    });
    state.scene->input().setOnTextInputArea([this, id](const Rect& area) {
        tellWindows();
        const Point offset = popupOffset(id);
        m_commands.push(commands::SetTextInputArea{applicationWindow(id),
                                                   {area.x + offset.x, area.y + offset.y, area.width, area.height}});
    });
    state.scene->setSize({geometry.logicalWidth, geometry.logicalHeight});
    // In the order of the ids (the order of the windows in the snapshots).
    const auto position =
        std::lower_bound(m_windows.begin(), m_windows.end(), id, [](const WindowState& other, WindowId value) {
            return other.id < value;
        });
    m_windows.insert(position, std::move(state));
}

Scene* VmThread::scene(WindowId window)
{
    WindowState* state = findWindow(window);
    return state != nullptr ? state->scene.get() : nullptr;
}

const WindowState* VmThread::window(WindowId window) const
{
    for (const WindowState& state : m_windows) {
        if (state.id == window) {
            return &state;
        }
    }

    return nullptr;
}

WindowState* VmThread::findWindow(WindowId window)
{
    return const_cast<WindowState*>(static_cast<const VmThread*>(this)->window(window));
}

void VmThread::setBackground(WindowId window, const Color& color)
{
    WindowState* state = findWindow(window);

    if (state == nullptr || state->content.background == color) {
        return;
    }

    state->content.background = color;
    ++state->content.version;

    // A change made while the frame is built is in it.
    if (!m_building) {
        requestFrame();
    }
}

} // namespace ikizama::gui
