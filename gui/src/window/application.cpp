#include "window/application.h"

#include "platform/desktop.h"
#include "platform/dragout.h"
#include "platform/menubar.h"
#include "platform/preferences.h"

#include "render/gpu.h"
#include "window/dialogsink.h"
#include "window/log.h"
#include "window/systemclipboard.h"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <variant>

namespace ikizama::gui {

namespace {

// Debug builds ask for the validation layers of the GPU API (ignored when they are not installed).
#ifdef NDEBUG
constexpr bool GpuDebugMode = false;
#else
constexpr bool GpuDebugMode = true;
#endif

// Headless the frames are 1/60 s apart.
constexpr double HeadlessFrameSeconds = 1.0 / 60.0;

// Live resize: how long the main thread waits for the frame of the new size.
constexpr auto LiveResizeTimeout = std::chrono::milliseconds(50);

std::atomic<SDL_ThreadID> g_mainThread{0};

} // namespace

Application::Application(ApplicationOptions options, std::unique_ptr<Logic> logic)
    : m_options(std::move(options))
    , m_logic(std::move(logic))
{
}

Application::~Application()
{
    shutdown();
}

Uint32 Application::wakeEventType()
{
    static const Uint32 type = SDL_RegisterEvents(1);
    return type;
}

bool Application::start(std::string& error)
{
    g_mainThread = SDL_GetCurrentThreadID();
    const bool headless = m_options.headless;

    if (headless && m_options.headlessMirror) {
        m_options.gpu = true;
        m_options.gpuOnDemand = false;
    }

    if (!headless) {
        // U22: the fields of text show what the input method composes; its list of candidates is the one of the system.
        SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");
    }

    const bool gpuAtStart = !headless || (m_options.gpu && !m_options.gpuOnDemand);

    if (gpuAtStart && !startVideo(error) && !headless) {
        return false;
    }

    if (!headless) {
        if (wakeEventType() == 0) {
            error = std::string("cannot register an event: ") + SDL_GetError();
            return false;
        }

        // The main callbacks call SDL_AppIterate only after events: zero work while nothing happens.
        SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "waitevent");
        // The click that activates a window is a click on what is under it too, as in the other toolkits (SDL
        // drops it by default: a button of an inactive window would need two clicks).
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    }

    m_startTicks = SDL_GetTicksNS();
    m_input = SdlInputTranslator(m_startTicks);

    if (!headless) {
        m_options.appearance.systemDark = SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK;
        // U15, U28: what the system asks for the accessibility.
        const platform::SystemPreferences preferences = platform::readSystemPreferences();
        m_options.appearance.systemReducedMotion = preferences.reducedMotion;
        m_options.appearance.systemHighContrast = preferences.highContrast;
        m_options.appearance.systemTextScale = preferences.textScale;
    }

    m_vmThread = std::make_unique<VmThread>(*m_logic, m_options, WindowId(m_options.windows.size() + 1), m_startTicks);

    if (!headless) {
        m_vmThread->exchange().setOnAnswer([this] { wake(); });
        m_vmThread->commands().setOnPush([this] { wake(); });
    }

    if (headless) {
        m_vmThread->setMainServices({[this](WindowId id) { return capture(id); },
                                     [this](WindowId id, float width, float height) {
                                         processCommands();
                                         resizeHeadless(id, width, height);
                                     }});
    }

    m_dialogSink = std::make_shared<DialogSink>();
    m_dialogSink->thread = m_vmThread.get();

    // U06: the VM thread first: the program is compiled and its top level runs while the GPU device is made (what it
    // asks of this thread waits in the queue of the commands until iterate()).
    if (!m_vmThread->start(error)) {
        return false;
    }

    if (!headless) {
        tellClipboard();
    }

    if (gpuAtStart && !startDevice(error) && !headless) {
        return false;
    }

    if (headless && m_options.headlessMirror && m_device == nullptr) {
        error = "the windows cannot be shown without a GPU device";
        return false;
    }

    for (std::size_t index = 0; index < m_options.windows.size(); ++index) {
        openWindow(WindowId(index + 1), m_options.windows[index]);
    }

    if (!headless && m_windows.empty() && !m_options.windows.empty()) {
        error = "cannot open the windows";
        return false;
    }

    return true;
}

bool Application::startGpu(std::string& error)
{
    return startVideo(error) && startDevice(error);
}

bool Application::startVideo(std::string& error)
{
    m_gpuStarted = true;
    const bool headless = m_options.headless;
    bool initialized = false;

    if (headless && !m_options.headlessMirror && SDL_WasInit(SDL_INIT_VIDEO) == 0) {
        // The GPU needs the video of SDL, not a display: the offscreen driver, the hint given back afterwards.
        const char* hint = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
        const std::optional<std::string> previous = hint != nullptr ? std::optional<std::string>(hint) : std::nullopt;
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        initialized = SDL_InitSubSystem(SDL_INIT_VIDEO);

        if (previous) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, previous->c_str());
        }
        else {
            SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        }
    }
    else {
        initialized = SDL_InitSubSystem(SDL_INIT_VIDEO);
    }

    if (!initialized) {
        if (!headless) {
            error = std::string("cannot initialize the video: ") + SDL_GetError();
            return false;
        }

        log(LogLevel::Warning, std::string("no video, no pixels: ") + SDL_GetError());
        return false;
    }

    m_videoInitialized = true;
    return true;
}

bool Application::startDevice(std::string& error)
{
    const bool headless = m_options.headless;

    if (m_videoInitialized) {
        m_device = SDL_CreateGPUDevice(gpu::ShaderFormats, GpuDebugMode, nullptr);

        if (m_device == nullptr) {
            if (!headless) {
                error = std::string("cannot create the GPU device: ") + SDL_GetError();
                return false;
            }

            log(LogLevel::Info, std::string("no GPU device, no pixels: ") + SDL_GetError());
        }
        else {
            std::string rendererError;
            m_renderer = Renderer::create(m_device, rendererError);

            if (!m_renderer) {
                if (!headless) {
                    error = "cannot create the renderer: " + rendererError;
                    return false;
                }

                log(LogLevel::Warning, "no renderer, no pixels: " + rendererError);
                SDL_DestroyGPUDevice(m_device);
                m_device = nullptr;
            }
        }
    }

    return m_device != nullptr;
}

void Application::shutdown()
{
    if (m_dialogSink) {
        const std::lock_guard lock(m_dialogSink->mutex);
        m_dialogSink->thread = nullptr;
    }

    // The VM first (the logic may still ask for things), then the GPU.
    if (m_vmThread) {
        m_vmThread->exchange().close();
        m_vmThread->join();
        m_statistics.framesBuilt = m_vmThread->framesBuilt();
        m_vmThread.reset();
    }

    // U27: the docks forget the badge when its connection closes; the notifications shown stay (the system has them).
    m_desktop.reset();

    for (SystemTray& tray : m_trays) {
        SDL_DestroyTray(tray.tray);
    }

    m_trays.clear();

    if (m_wakeTimer != 0) {
        SDL_RemoveTimer(m_wakeTimer);
        m_wakeTimer = 0;
    }

    if (m_device != nullptr) {
        SDL_WaitForGPUIdle(m_device);
    }

    // U24: the last ones first: SDL destroys a window with those that belong to it.
    while (!m_windows.empty()) {
        m_windows.pop_back();
    }

    m_renderer.reset();

    if (m_device != nullptr) {
        SDL_DestroyGPUDevice(m_device);
        m_device = nullptr;
    }

    for (SDL_Cursor* cursor : m_cursors) {
        if (cursor != nullptr) {
            SDL_DestroyCursor(cursor);
        }
    }

    m_cursors.clear();

    if (m_videoInitialized) {
        platform::shutdownDragOut();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        m_videoInitialized = false;
    }
}

bool Application::iterate()
{
    if (m_done || !m_vmThread) {
        return false;
    }

    m_wakePending.store(false);
    platform::pollDragOut();

    // U27: what happened to the notifications.
    if (m_desktopAnswered.exchange(false)) {
        std::vector<std::pair<std::uint64_t, NotificationAnswer>> answers;
        {
            const std::lock_guard lock(m_desktopMutex);
            answers.swap(m_desktopAnswers);
        }

        for (auto& [id, answer] : answers) {
            if (answer.kind == NotificationAnswer::Kind::Failed) {
                log(LogLevel::Warning, "the system did not show a notification: " + answer.error);
            }

            m_vmThread->postNotificationAnswer(id, std::move(answer));
        }
    }

    if (m_quitRequested.exchange(false)) {
        m_vmThread->post(events::QuitRequested{});
    }

    processCommands();
    FrameExchange& exchange = m_vmThread->exchange();

    if (m_options.headless) {
        if (!m_done) {
            sendTick();

            if (!waitHeadless()) {
                log(LogLevel::Error, "the VM thread did not answer the frame in time");
                m_done = true;
                m_exitCode = 1;
                return false;
            }

            m_tickWaiting = false;
            processCommands();
            draw();

            if (m_options.headlessMirror) {
                handleMirrorEvents();
            }
        }

        if (m_options.frames && m_tick >= *m_options.frames) {
            m_done = true;
        }

        return !m_done;
    }

    if (m_tickWaiting && exchange.answeredTick() >= m_tick) {
        m_tickWaiting = false;
    }

    // U10: a timer of the VM thread is due: a tick, frame or not (an early wake-up of SDL waits again).
    if (m_wakeAt >= 0) {
        if (now() >= m_wakeAt) {
            m_wakeAt = -1;
            m_frameRequested = true;
        }
        else if (m_wakeTimerFired.exchange(false)) {
            armWakeTimer();
        }
    }

    draw();

    if (!m_done && !m_tickWaiting && m_frameRequested) {
        sendTick();
    }

    // A window was not ready: another turn draws it (waiting for it, it goes first).
    if (m_late) {
        wake();
    }

    if (m_options.frames && m_statistics.framesDrawn >= *m_options.frames) {
        m_done = true;
    }

    return !m_done;
}

void Application::handleEvent(const SDL_Event& event)
{
    // The main callbacks call SDL_AppEvent on the thread that pushed the event: only the main thread's are handled
    // (the wake-up events of the VM thread only wake the loop).
    if (SDL_GetCurrentThreadID() != g_mainThread.load() || event.type == wakeEventType() || !m_vmThread) {
        return;
    }

    switch (event.type) {
        case SDL_EVENT_QUIT:
            m_vmThread->post(events::QuitRequested{});
            break;
        case SDL_EVENT_SYSTEM_THEME_CHANGED:
            postSystemScheme(SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK);
            break;
        case SDL_EVENT_CLIPBOARD_UPDATE:
            tellClipboard();
            break;
        case SDL_EVENT_DROP_BEGIN:
        case SDL_EVENT_DROP_POSITION:
        case SDL_EVENT_DROP_FILE:
        case SDL_EVENT_DROP_TEXT:
        case SDL_EVENT_DROP_COMPLETE:
            systemDrop(event.drop);
            break;
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            if (const Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                m_vmThread->post(events::WindowCloseRequested{window->id()});
            }

            break;
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            if (Window* window = windowOfSdl(event.window.windowID); window != nullptr && window->refreshGeometry()) {
                m_vmThread->post(events::WindowChanged{window->id(), window->geometry()});
            }

            if (Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                tellScreen(*window);
                window->accessibilityPlaced();
                notePlacement(*window);
            }

            break;
        case SDL_EVENT_WINDOW_MOVED:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            if (Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                tellScreen(*window);
                window->accessibilityPlaced();
                notePlacement(*window);
            }

            break;
        case SDL_EVENT_WINDOW_EXPOSED:
            if (Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                window->damage();

                if (window->refreshGeometry()) {
                    m_vmThread->post(events::WindowChanged{window->id(), window->geometry()});
                }

                // Windows and macOS block the loop of the events while the user resizes a window: the frame of the new
                // size is built and drawn here, in the expose of the live resize.
                if (event.window.data1 == 1) {
                    drawSynchronously(LiveResizeTimeout);
                }
            }

            break;
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_SHOWN:
        case SDL_EVENT_WINDOW_MAXIMIZED:
            if (Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                window->damage();
                m_vmThread->post(events::WindowVisibility{window->id(), false});
                notePlacement(*window);
            }

            break;
        case SDL_EVENT_WINDOW_MINIMIZED:
        case SDL_EVENT_WINDOW_HIDDEN:
            // U15: its animations wait.
            if (const Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                m_vmThread->post(events::WindowVisibility{window->id(), true});
            }

            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            // U25: the bar of the system shows the menus of the key window.
            if (Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                platform::showMenuBarOf(window->sdlWindow());
                window->accessibilityFocus(true);
            }

            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if (Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                window->accessibilityFocus(false);
            }

            break;
        case SDL_EVENT_WINDOW_MOUSE_ENTER:
            if (const Window* window = windowOfSdl(event.window.windowID); window != nullptr) {
                applyCursor(*window);
            }

            break;
        default:
            break;
    }

    // U09: the input of a window.
    if (const SDL_WindowID sdlWindow = SdlInputTranslator::windowOf(event); sdlWindow != 0) {
        if (const Window* window = windowOfSdl(sdlWindow); window != nullptr) {
            const WindowGeometry& geometry = window->geometry();
            m_input.translate(event, window->toLogical(), {geometry.logicalWidth, geometry.logicalHeight}, m_inputs);

            for (const InputEvent& input : m_inputs) {
                m_vmThread->post(events::Input{window->id(), input});
            }
        }
    }
}

void Application::postInput(WindowId id, InputEvent input)
{
    if (m_vmThread) {
        m_vmThread->post(events::Input{id, std::move(input)});
    }
}

void Application::systemDrop(const SDL_DropEvent& event)
{
    const Window* window = windowOfSdl(event.windowID);

    if (window == nullptr) {
        return;
    }

    const float scale = window->toLogical();

    if (!m_systemDrop || m_systemDrop->window != window->id()) {
        if (m_systemDrop) {
            m_vmThread->post(events::Input{m_systemDrop->window, DropInput{DropInput::Kind::Leave, {}, 0, -1}});
        }

        m_systemDrop = SystemDrop{window->id(), {}, {}, {}};
    }

    SystemDrop& drop = *m_systemDrop;

    switch (event.type) {
        case SDL_EVENT_DROP_POSITION:
            drop.position = {event.x * scale, event.y * scale};
            m_vmThread->post(events::Input{drop.window, DropInput{DropInput::Kind::Move, drop.position, 0, -1}});
            break;
        case SDL_EVENT_DROP_FILE:
            if (event.data != nullptr) {
                drop.files.emplace_back(event.data);
            }

            break;
        case SDL_EVENT_DROP_TEXT:
            // X11 gives a text line by line.
            if (event.data != nullptr) {
                drop.text += drop.text.empty() ? "" : "\n";
                drop.text += event.data;
            }

            break;
        case SDL_EVENT_DROP_COMPLETE: {
            const WindowId target = drop.window;

            if (drop.files.empty() && drop.text.empty()) {
                // It left the window.
                m_vmThread->post(events::Input{target, DropInput{DropInput::Kind::Leave, {}, 0, -1}});
            }
            else {
                MimeData data;

                if (!drop.files.empty()) {
                    data.setFiles(drop.files);
                }

                if (!drop.text.empty()) {
                    data.setText(drop.text);
                }

                const std::uint64_t id = m_vmThread->offerDropData(std::move(data));
                m_vmThread->post(events::Input{target, DropInput{DropInput::Kind::Drop, drop.position, id, -1}});
            }

            m_systemDrop.reset();
            break;
        }
        default:
            break;
    }
}

void Application::tellClipboard()
{
    if (!m_vmThread || !m_videoInitialized) {
        return;
    }

    std::vector<std::string> clipboard;
    bool text = false;
    std::size_t count = 0;

    if (char** types = SDL_GetClipboardMimeTypes(&count); types != nullptr) {
        for (std::size_t index = 0; index < count; ++index) {
            const std::string_view type = types[index];

            if (MimeData::isText(type)) {
                // The text once, under its name, where the system put its first name.
                if (!text) {
                    clipboard.emplace_back(formats::Text);
                    text = true;
                }
            }
            else if (std::find(clipboard.begin(), clipboard.end(), type) == clipboard.end()) {
                clipboard.emplace_back(type);
            }
        }

        SDL_free(static_cast<void*>(types));
    }

    if (!text && SDL_HasClipboardText()) {
        clipboard.insert(clipboard.begin(), std::string(formats::Text));
    }

    std::vector<std::string> primary;

    if (SDL_HasPrimarySelectionText()) {
        primary.emplace_back(formats::Text);
    }

    m_vmThread->postClipboardFormats(std::move(clipboard), std::move(primary));
}

void Application::postSystemScheme(bool dark)
{
    if (m_vmThread) {
        m_vmThread->post(events::SystemScheme{dark});
    }
}

CursorShape Application::cursor(WindowId id) const
{
    const Window* target = window(id);
    return target != nullptr ? target->cursor : CursorShape::Arrow;
}

bool Application::textInputEnabled(WindowId id) const
{
    const Window* target = window(id);
    return target != nullptr && target->textInput();
}

void Application::applyCursor(const Window& window)
{
    if (window.headless() || !m_videoInitialized) {
        return;
    }

    static constexpr SDL_SystemCursor Cursors[] = {
        SDL_SYSTEM_CURSOR_DEFAULT,     // Inherit (never asked)
        SDL_SYSTEM_CURSOR_DEFAULT,     // Arrow
        SDL_SYSTEM_CURSOR_TEXT,        // IBeam
        SDL_SYSTEM_CURSOR_WAIT,        // Wait
        SDL_SYSTEM_CURSOR_CROSSHAIR,   // Crosshair
        SDL_SYSTEM_CURSOR_PROGRESS,    // Progress
        SDL_SYSTEM_CURSOR_POINTER,     // PointingHand
        SDL_SYSTEM_CURSOR_MOVE,        // OpenHand (SDL has no hands)
        SDL_SYSTEM_CURSOR_MOVE,        // ClosedHand
        SDL_SYSTEM_CURSOR_MOVE,        // Move
        SDL_SYSTEM_CURSOR_NOT_ALLOWED, // NotAllowed
        SDL_SYSTEM_CURSOR_EW_RESIZE,   // ResizeHorizontal
        SDL_SYSTEM_CURSOR_NS_RESIZE,   // ResizeVertical
        SDL_SYSTEM_CURSOR_NWSE_RESIZE, // ResizeDiagonal
        SDL_SYSTEM_CURSOR_NESW_RESIZE, // ResizeAntiDiagonal
    };
    const auto index = std::size_t(window.cursor);

    if (index >= std::size(Cursors)) {
        return;
    }

    if (m_cursors.empty()) {
        m_cursors.resize(std::size(Cursors), nullptr);
    }

    if (m_cursors[index] == nullptr) {
        m_cursors[index] = SDL_CreateSystemCursor(Cursors[index]);
    }

    if (m_cursors[index] != nullptr) {
        SDL_SetCursor(m_cursors[index]);
    }
}

void Application::processCommands()
{
    m_vmThread->commands().takeAll(m_commands);

    for (Command& command : m_commands) {
        std::visit(
            [this](auto& value) {
                using Type = std::decay_t<decltype(value)>;

                if constexpr (std::is_same_v<Type, commands::OpenWindow>) {
                    openWindow(value.window, value.options);
                }
                else if constexpr (std::is_same_v<Type, commands::UpdateWindow>) {
                    updateWindow(value);
                }
                else if constexpr (std::is_same_v<Type, commands::CloseWindow>) {
                    closeWindow(value.window);
                }
                else if constexpr (std::is_same_v<Type, commands::RaiseWindow>) {
                    if (const Window* target = window(value.window); target != nullptr && !target->headless()) {
                        SDL_RestoreWindow(target->sdlWindow());
                        SDL_RaiseWindow(target->sdlWindow());
                    }
                }
                else if constexpr (std::is_same_v<Type, commands::ShowDialog>) {
                    showDialog(value.id, value.request);
                }
                else if constexpr (std::is_same_v<Type, commands::RequestFrame>) {
                    m_frameRequested = true;
                }
                else if constexpr (std::is_same_v<Type, commands::WakeAt>) {
                    m_wakeAt = value.seconds;
                    armWakeTimer();
                }
                else if constexpr (std::is_same_v<Type, commands::Quit>) {
                    if (!m_done) {
                        m_done = true;
                        m_exitCode = value.exitCode;
                    }
                }
                else if constexpr (std::is_same_v<Type, commands::SetCursor>) {
                    if (Window* target = window(value.window); target != nullptr) {
                        target->cursor = value.cursor;

                        // SDL has one cursor: it is the window's while the mouse is over it.
                        if (!target->headless() && SDL_GetMouseFocus() == target->sdlWindow()) {
                            applyCursor(*target);
                        }
                    }
                }
                else if constexpr (std::is_same_v<Type, commands::SetTextInput>) {
                    if (Window* target = window(value.window); target != nullptr) {
                        target->setTextInput(value.state);
                    }
                }
                else if constexpr (std::is_same_v<Type, commands::SetTextInputArea>) {
                    if (Window* target = window(value.window); target != nullptr) {
                        target->setTextInputArea(value.area);
                    }
                }
                else if constexpr (std::is_same_v<Type, commands::SetClipboard>) {
                    if (!setSystemClipboard(value.kind, std::move(value.data))) {
                        log(LogLevel::Warning, std::string("cannot set the clipboard: ") + SDL_GetError());
                    }
                }
                else if constexpr (std::is_same_v<Type, commands::RequestClipboard>) {
                    m_vmThread->postClipboardData(value.id, readSystemClipboard(value.kind, value.formats));
                }
                else if constexpr (std::is_same_v<Type, commands::DeliverImages>) {
                    m_vmThread->post(events::ImagesLoaded{});
                }
                else if constexpr (std::is_same_v<Type, commands::StartDrag>) {
                    // U26: the end of the drag may come on another thread, after the application ended.
                    const Window* target = window(value.window);
                    const std::shared_ptr<DialogSink> sink = m_dialogSink;
                    const auto finished = [sink](DropAction action) {
                        const std::lock_guard lock(sink->mutex);

                        if (sink->thread != nullptr) {
                            sink->thread->post(events::SystemDragFinished{action});
                        }
                    };

                    if (target == nullptr || target->headless() ||
                        !platform::startDragOut(
                            target->sdlWindow(), std::move(value.data), value.actions, value.proposed, finished)) {
                        m_vmThread->post(events::SystemDragFinished{DropAction::None});
                    }
                }
                else if constexpr (std::is_same_v<Type, commands::SetTray>) {
                    setTray(value.tray, std::move(value.data));
                }
                else if constexpr (std::is_same_v<Type, commands::ShowNotification>) {
                    desktop().showNotification(value.id, *value.request);
                }
                else if constexpr (std::is_same_v<Type, commands::CloseNotification>) {
                    desktop().closeNotification(value.id);
                }
                else if constexpr (std::is_same_v<Type, commands::SetBadge>) {
                    setBadge(value.count);
                }
                else if constexpr (std::is_same_v<Type, commands::SetMenuBar>) {
                    if (const Window* target = window(value.window); target != nullptr && !target->headless()) {
                        const WindowId id = value.window;
                        platform::setMenuBar(target->sdlWindow(), *value.menus, [this, id](std::uint64_t entry) {
                            m_vmThread->post(events::MenuChosen{id, entry});
                        });
                    }
                }
            },
            command);
    }
}

void Application::openWindow(WindowId id, const WindowOptions& options)
{
    std::unique_ptr<Window> window;

    if (m_options.headless) {
        window = Window::createHeadless(m_device, id, options, m_options.headlessScale);

        // (The popups are not mirrored.)
        if (std::string error; m_options.headlessMirror && options.kind == WindowOptions::Kind::Normal &&
                               !window->showMirror(options.title, error)) {
            log(LogLevel::Warning, "the window is not shown: " + error);
        }
    }
    else {
        std::string error;
        const Window* parent = this->window(options.parent);

        // U28: the screen readers come and act on the VM thread (from the main thread, or a thread of AccessKit).
        platform::AccessibilityBridge::Handlers handlers;
        // IKIZAMA_GUI_ACCESSIBILITY=0 leaves them out, =1 lets them in also with the drivers of the tests (to check the
        // bridge with the API of a screen reader, docs/accessibility.md).
        const char* driver = SDL_GetCurrentVideoDriver();
        const char* forced = SDL_getenv("IKIZAMA_GUI_ACCESSIBILITY");
        const bool testDriver =
            driver == nullptr || std::string_view(driver) == "offscreen" || std::string_view(driver) == "dummy";
        const bool readers = forced != nullptr && *forced != 0 ? std::string_view(forced) != "0"
                                                               : m_options.accessibility && !testDriver;

        if (readers) {
            handlers.activation = [this, id](bool active) {
                postCall([id, active](VmThread& thread) { thread.setAccessibilityActive(id, active); });
            };
            handlers.action = [this, id](const AccessibleActionRequest& request) {
                // What cannot be done (a node gone meanwhile) is ignored, as a click that misses.
                postCall([id, request](VmThread& thread) {
                    std::string error;
                    thread.performAccessibleAction(id, request, error);
                });
            };
        }

        if (options.kind == WindowOptions::Kind::Normal) {
            window = Window::create(m_device, id, options, parent, error, readers ? &handlers : nullptr);
        }
        else if (parent != nullptr) {
            window = Window::createPopup(m_device, id, *parent, options, error, readers ? &handlers : nullptr);
        }

        if (!window) {
            log(options.kind == WindowOptions::Kind::Normal ? LogLevel::Error : LogLevel::Info, error);
            m_vmThread->post(events::WindowClosed{id});
            return;
        }
    }

    m_vmThread->post(events::WindowChanged{id, window->geometry()});
    tellScreen(*window);
    notePlacement(*window);

    // U26: the drags to other applications start from the presses in the windows of the application.
    if (!m_options.headless && options.kind == WindowOptions::Kind::Normal) {
        platform::prepareDragOut(window->sdlWindow());

        // U27: the badge goes on the new window too (Windows).
        if (m_badge > 0) {
            desktop().setBadge(m_badge, {window->sdlWindow()});
        }
    }

    // U26: a node of a window may show a node of another one (the image of a drag).
    window->setGraphs([this](std::uint32_t other) -> const SceneGraph* {
        const Window* found = this->window(other);
        return found != nullptr ? &found->sceneGraph() : nullptr;
    });

    m_windows.push_back(std::move(window));
}

void Application::updateWindow(const commands::UpdateWindow& update)
{
    Window* target = window(update.window);

    if (target == nullptr) {
        return;
    }

    if (update.minimum) {
        target->setMinimumSize(update.minimum->first, update.minimum->second);
    }

    if (update.parent) {
        target->setParent(window(update.parent->first), update.parent->second);
    }

    if (update.area) {
        target->setArea(*update.area);
        m_vmThread->post(events::WindowChanged{target->id(), target->geometry()});
    }

    // U27: the taskbar of the system (nothing headless).
    if (update.progress && !target->headless()) {
        static constexpr SDL_ProgressState States[] = {SDL_PROGRESS_STATE_NONE,
                                                       SDL_PROGRESS_STATE_INDETERMINATE,
                                                       SDL_PROGRESS_STATE_NORMAL,
                                                       SDL_PROGRESS_STATE_PAUSED,
                                                       SDL_PROGRESS_STATE_ERROR};
        SDL_SetWindowProgressState(target->sdlWindow(), States[std::size_t(update.progress->first)]);
        SDL_SetWindowProgressValue(target->sdlWindow(), update.progress->second);
    }

    if (target->headless()) {
        // Its title is the one the VM thread knows.
        if (update.size) {
            resizeHeadless(update.window, update.size->first, update.size->second);
        }

        return;
    }

    SDL_Window* sdl = target->sdlWindow();

    if (update.title) {
        SDL_SetWindowTitle(sdl, update.title->c_str());
    }

    if (update.resizable) {
        SDL_SetWindowResizable(sdl, *update.resizable);
    }

    if (update.size) {
        // The event of SDL tells the new geometry.
        const float factor = target->toLogical();
        SDL_SetWindowSize(
            sdl, int(std::lround(update.size->first / factor)), int(std::lround(update.size->second / factor)));
    }
}

void Application::tellScreen(Window& window)
{
    if (const auto screen = window.screenChanged()) {
        m_vmThread->post(events::WindowPlaced{window.id(), *screen});
    }
}

void Application::closeWindow(WindowId id)
{
    for (;;) {
        const auto child = std::find_if(m_windows.begin(), m_windows.end(), [id](const auto& window) {
            return window->parentId() == id && window->id() != id;
        });

        if (child == m_windows.end()) {
            break;
        }

        closeWindow((*child)->id());
    }

    if (const Window* closing = window(id); closing != nullptr && !closing->headless()) {
        platform::removeMenuBar(closing->sdlWindow());
    }

    std::erase_if(m_windows, [&](const std::unique_ptr<Window>& window) { return window->id() == id; });
}

void Application::draw()
{
    // U06: the frame timed (ApplicationOptions::profile).
    const ProfileOptions& profiling = m_options.profile;
    const std::uint64_t allocationsBefore = profiling.allocations != nullptr ? profiling.allocations() : 0;
    Stopwatch stopwatch;
    FrameProfile profile;
    const FrameSnapshot* received = nullptr;

    if (FrameSnapshot* snapshot = m_vmThread->exchange().take(); snapshot != nullptr) {
        // U07: the windows opened by the VM before it published the frame exist before their first delta.
        processCommands();
        stopwatch.lap();

        for (WindowContent& content : snapshot->windows) {
            if (Window* window = this->window(content.window); window != nullptr) {
                window->receive(content);
            }
        }

        profile.main.receive = stopwatch.lap();
        received = snapshot;
    }

    // U15: also a frame the main thread draws alone (the animations of the render thread): without the part of the VM.
    bool drewAlone = false;
    const auto report = [&] {
        if ((received == nullptr && !drewAlone) || !profiling.enabled()) {
            return;
        }

        profile.tick = received != nullptr ? received->time.frame : m_tick;
        profile.vm = received != nullptr ? received->profile : VmFrameProfile{};
        profile.main.allocations = profiling.allocations != nullptr ? profiling.allocations() - allocationsBefore : 0;
        profile.built = received != nullptr;

        if (profiling.onFrame) {
            profiling.onFrame(profile);
        }

        if (profiling.watch) {
            profiling.watch->drawn(profile);
        }
    };

    if (m_renderer == nullptr) {
        report();
        return;
    }

    // The windows late in the last frame first: the one acquisition that waits (the first) is theirs.
    m_drawOrder.clear();

    for (const std::unique_ptr<Window>& window : m_windows) {
        if (window->late) {
            m_drawOrder.push_back(window.get());
        }
    }

    for (const std::unique_ptr<Window>& window : m_windows) {
        if (!window->late) {
            m_drawOrder.push_back(window.get());
        }
    }

    // U15: the time of the frame, for the animations of the render thread: the one of the last tick headless (virtual).
    // (The last tick answered: a capture of a test draws while the next one waits, at the time the VM thread is at.)
    const std::uint64_t answered = std::min(m_vmThread->exchange().answeredTick(), m_tick);
    const double frameTime =
        m_options.headless ? double(std::max<std::uint64_t>(answered, 1) - 1) * HeadlessFrameSeconds : now();
    SDL_GPUCommandBuffer* commands = nullptr;
    std::uint64_t drawn = 0;
    bool waited = false;
    m_late = false;
    m_popupsDrawn.clear();

    for (Window* window : m_drawOrder) {
        window->late = false;

        if (!window->needsDrawing()) {
            continue;
        }

        if (commands == nullptr) {
            commands = SDL_AcquireGPUCommandBuffer(m_device);

            if (commands == nullptr) {
                log(LogLevel::Error, std::string("cannot acquire a GPU command buffer: ") + SDL_GetError());
                return;
            }
        }

        std::string error;

        const auto result = window->draw(commands, *m_renderer, !waited, error, frameTime);
        profile.main.wait += std::uint64_t(window->waitTime().count());

        switch (result) {
            case Window::DrawResult::Drawn: {
                ++drawn;

                if (window->isPopup()) {
                    m_popupsDrawn.push_back(window);
                }

                const Renderer::Statistics& statistics = m_renderer->statistics();
                profile.main.flatten += std::uint64_t(window->flattenTime().count());
                profile.main.prepare += std::uint64_t(statistics.prepareTime.count());
                ++profile.render.windows;
                profile.render.instances += statistics.instances;
                profile.render.batches += statistics.batches;
                profile.render.steps += statistics.steps;
                profile.render.targets += statistics.targets;
                profile.render.atlasBytes += statistics.atlasBytes;
                profile.render.imageUploads += statistics.imageUploads;
                break;
            }
            case Window::DrawResult::NotReady:
                window->late = true;
                m_late = true;
                break;
            case Window::DrawResult::Failed:
                log(LogLevel::Error, error);
                break;
            case Window::DrawResult::Nothing:
                break;
        }

        waited = waited || (!window->headless() && !window->isPopup());
    }

    // The windows drawn: what is not flattening or preparing is recording.
    profile.main.record = stopwatch.lap() - profile.main.flatten - profile.main.prepare - profile.main.wait;

    if (commands != nullptr) {
        if (profiling.waitForGpu && profiling.onFrame) {
            SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);

            if (fence == nullptr) {
                log(LogLevel::Error, std::string("cannot submit the GPU commands: ") + SDL_GetError());
            }
            else {
                profile.main.submit = stopwatch.lap();
                SDL_WaitForGPUFences(m_device, true, &fence, 1);
                SDL_ReleaseGPUFence(m_device, fence);
                profile.main.gpu = stopwatch.lap();
            }
        }
        else if (!SDL_SubmitGPUCommandBuffer(commands)) {
            log(LogLevel::Error, std::string("cannot submit the GPU commands: ") + SDL_GetError());
        }
        else {
            profile.main.submit = stopwatch.lap();
        }
    }

    // U24: the popups, from their targets into their windows.
    for (Window* window : m_popupsDrawn) {
        window->present();
    }

    if (drawn > 0) {
        ++m_statistics.framesDrawn;
        m_statistics.windowsDrawn += drawn;
    }

    drewAlone = drawn > 0;

    // U15: the animations of the render thread go on at the next frame, without the VM thread.
    if (!m_options.headless) {
        for (const std::unique_ptr<Window>& window : m_windows) {
            if (window->animating()) {
                m_late = true;
                break;
            }
        }
    }

    report();
}

void Application::sendTick()
{
    ++m_tick;
    const double seconds = m_options.headless ? double(m_tick - 1) * HeadlessFrameSeconds : now();
    m_vmThread->post(events::Tick{FrameTime{m_tick, seconds, 0}});
    m_tickWaiting = true;
    m_frameRequested = false;
    ++m_statistics.ticks;
}

void Application::handleMirrorEvents()
{
    bool expose = false;
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || event.type == SDL_EVENT_QUIT) {
            if (m_options.onMirrorClosed) {
                m_options.onMirrorClosed();
            }
        }

        expose = expose || event.type == SDL_EVENT_WINDOW_EXPOSED || event.type == SDL_EVENT_WINDOW_RESIZED ||
                 event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || event.type == SDL_EVENT_WINDOW_SHOWN;
    }

    if (expose && m_device != nullptr) {
        if (SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(m_device); commands != nullptr) {
            for (const std::unique_ptr<Window>& window : m_windows) {
                window->presentMirror(commands);
            }

            SDL_SubmitGPUCommandBuffer(commands);
        }
    }
}

bool Application::waitHeadless()
{
    FrameExchange& exchange = m_vmThread->exchange();
    const auto timeout = m_options.headlessFrameTimeout;

    if (!m_options.headlessWaiting && !m_options.headlessMirror && timeout.count() > 0) {
        return exchange.waitForTick(m_tick, timeout);
    }

    constexpr auto Slice = std::chrono::milliseconds(50);
    const auto start = std::chrono::steady_clock::now();

    for (;;) {
        if (exchange.waitForTick(m_tick, Slice)) {
            return true;
        }

        if (m_options.headlessMirror) {
            handleMirrorEvents();
        }

        if (m_options.headlessWaiting) {
            m_options.headlessWaiting();
        }

        if (timeout.count() > 0 && std::chrono::steady_clock::now() - start >= timeout) {
            return false;
        }
    }
}

void Application::drawSynchronously(std::chrono::nanoseconds timeout)
{
    FrameExchange& exchange = m_vmThread->exchange();
    processCommands();

    if (m_tickWaiting) {
        if (!exchange.waitForTick(m_tick, timeout)) {
            draw();
            return;
        }

        m_tickWaiting = false;
    }

    // The events of the new geometry are before the tick in the queue: the VM asks for a frame, then builds it.
    sendTick();

    if (exchange.waitForTick(m_tick, timeout)) {
        m_tickWaiting = false;
    }

    processCommands();
    draw();
}

void Application::armWakeTimer()
{
    if (m_wakeTimer != 0) {
        SDL_RemoveTimer(m_wakeTimer);
        m_wakeTimer = 0;
    }

    if (m_wakeAt < 0 || m_options.headless) {
        return;
    }

    const double delay = std::max(m_wakeAt - now(), 0.0);
    m_wakeTimer = SDL_AddTimerNS(
        Uint64(delay * 1e9) + 1,
        [](void* self, SDL_TimerID, Uint64) -> Uint64 {
            auto* application = static_cast<Application*>(self);
            application->m_wakeTimerFired.store(true);
            application->wake();
            return 0;
        },
        this);
}

void Application::interrupt()
{
    if (m_vmThread) {
        m_vmThread->interrupt();
    }
}

void Application::postCall(std::function<void(VmThread&)> function)
{
    if (m_vmThread) {
        m_vmThread->postCall(std::move(function));
    }
}

void Application::requestQuit()
{
    m_quitRequested.store(true);

    if (!m_options.headless) {
        wake();
    }
}

void Application::wake()
{
    if (!m_wakePending.exchange(true)) {
        SDL_Event event{};
        event.type = wakeEventType();
        SDL_PushEvent(&event);
    }
}

Application::Statistics Application::statistics() const
{
    Statistics statistics = m_statistics;

    if (m_vmThread) {
        statistics.framesBuilt = m_vmThread->framesBuilt();
    }

    return statistics;
}

std::string Application::gpuDescription() const
{
    if (m_device == nullptr) {
        return {};
    }

    std::string description = SDL_GetGPUDeviceDriver(m_device);
    const SDL_PropertiesID properties = SDL_GetGPUDeviceProperties(m_device);

    if (const char* name = SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_NAME_STRING, nullptr);
        name != nullptr && *name != 0) {
        description += ", ";
        description += name;
    }

    return description;
}

Window* Application::window(WindowId id) const
{
    for (const std::unique_ptr<Window>& window : m_windows) {
        if (window->id() == id) {
            return window.get();
        }
    }

    return nullptr;
}

std::vector<WindowId> Application::windowIds() const
{
    std::vector<WindowId> ids;

    for (const std::unique_ptr<Window>& window : m_windows) {
        ids.push_back(window->id());
    }

    return ids;
}

Window* Application::windowOfSdl(SDL_WindowID id) const
{
    for (const std::unique_ptr<Window>& window : m_windows) {
        if (window->sdlId() == id) {
            return window.get();
        }
    }

    return nullptr;
}

Image Application::readPixels(WindowId id)
{
    Window* target = window(id);
    return target != nullptr ? target->readPixels() : Image{};
}

Image Application::capture(WindowId id)
{
    processCommands();

    if (!m_gpuStarted && m_options.gpu) {
        std::string error;

        if (startGpu(error)) {
            for (const std::unique_ptr<Window>& window : m_windows) {
                window->setDevice(m_device);
            }
        }
    }

    draw();
    return readPixels(id);
}

void Application::resizeHeadless(WindowId id, float logicalWidth, float logicalHeight)
{
    Window* target = window(id);

    if (target == nullptr || !target->headless() || !m_vmThread) {
        return;
    }

    target->resizeHeadless(logicalWidth, logicalHeight);
    m_vmThread->post(events::WindowChanged{id, target->geometry()});
}

void Application::notePlacement(Window& window)
{
    if (window.notePlacement()) {
        m_vmThread->post(events::WindowPlacement{window.id(), window.remembered()});
    }
}

double Application::now() const
{
    return double(SDL_GetTicksNS() - m_startTicks) / 1e9;
}

void Application::log(LogLevel level, std::string_view message) const
{
    logMessage(m_options.log, level, message);
}

} // namespace ikizama::gui
