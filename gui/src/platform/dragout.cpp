// U26: drags to other applications (platform/dragout.h). Linux only: X11 and Wayland; elsewhere none (after the 1.0 of the
// GUI: OLE's DoDragDrop on Windows, NSDraggingSession on macOS).
#include "platform/dragout.h"

#include <SDL3/SDL_platform.h>
#include <SDL3/SDL_video.h>

#if defined(SDL_PLATFORM_LINUX) && __has_include(<X11/Xlib.h>) && __has_include(<wayland-client.h>)
#define IKIZAMA_DRAG_OUT 1
#endif

#if IKIZAMA_DRAG_OUT

// libwayland-client is loaded at run time (dlopen): its functions and interfaces are pointers of ours, named by these
// macros before its headers declare them (SDL does the same).
#define wl_proxy_marshal_flags (*ikizama_wl_proxy_marshal_flags)
#define wl_proxy_get_version (*ikizama_wl_proxy_get_version)
#define wl_proxy_add_listener (*ikizama_wl_proxy_add_listener)
#define wl_proxy_destroy (*ikizama_wl_proxy_destroy)
#define wl_proxy_create_wrapper (*ikizama_wl_proxy_create_wrapper)
#define wl_proxy_wrapper_destroy (*ikizama_wl_proxy_wrapper_destroy)
#define wl_proxy_set_queue (*ikizama_wl_proxy_set_queue)
#define wl_display_create_queue (*ikizama_wl_display_create_queue)
#define wl_event_queue_destroy (*ikizama_wl_event_queue_destroy)
#define wl_display_roundtrip_queue (*ikizama_wl_display_roundtrip_queue)
#define wl_display_dispatch_queue_pending (*ikizama_wl_display_dispatch_queue_pending)
#define wl_display_prepare_read_queue (*ikizama_wl_display_prepare_read_queue)
#define wl_display_read_events (*ikizama_wl_display_read_events)
#define wl_display_cancel_read (*ikizama_wl_display_cancel_read)
#define wl_display_flush (*ikizama_wl_display_flush)
#define wl_display_get_fd (*ikizama_wl_display_get_fd)
#define wl_registry_interface (*ikizama_wl_registry_interface)
#define wl_seat_interface (*ikizama_wl_seat_interface)
#define wl_pointer_interface (*ikizama_wl_pointer_interface)
#define wl_data_device_manager_interface (*ikizama_wl_data_device_manager_interface)
#define wl_data_device_interface (*ikizama_wl_data_device_interface)
#define wl_data_source_interface (*ikizama_wl_data_source_interface)
#define wl_data_offer_interface (*ikizama_wl_data_offer_interface)

// The declarations of the headers become declarations of pointers, in parentheses.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wparentheses"
#pragma clang diagnostic ignored "-Wredundant-parens"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wparentheses"
#endif
#include <wayland-client.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>

// Xlib's macro None is the X11 resource none; DropAction::None is ours.
constexpr long XNone = None;
#undef None

#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_timer.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

const struct wl_interface* ikizama_wl_registry_interface = nullptr;
const struct wl_interface* ikizama_wl_seat_interface = nullptr;
const struct wl_interface* ikizama_wl_pointer_interface = nullptr;
const struct wl_interface* ikizama_wl_data_device_manager_interface = nullptr;
const struct wl_interface* ikizama_wl_data_device_interface = nullptr;
const struct wl_interface* ikizama_wl_data_source_interface = nullptr;
const struct wl_interface* ikizama_wl_data_offer_interface = nullptr;

namespace ikizama::gui::platform {

namespace {

// The names a format is offered by: the text by all of its names.
std::vector<std::string> offeredTypes(const MimeData& data)
{
    std::vector<std::string> types;

    for (const std::string& format : data.formats()) {
        if (MimeData::isText(format)) {
            for (const std::string& alias : MimeData::textAliases()) {
                types.push_back(alias);
            }
        }
        else {
            types.push_back(format);
        }
    }

    return types;
}

bool videoDriverIs(const char* name)
{
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver != nullptr && std::strcmp(driver, name) == 0;
}

// X11: the XDND protocol (freedesktop.org, version 5), the application being the source.

class X11Drag
{
public:
    static X11Drag& instance()
    {
        static X11Drag drag;
        return drag;
    }

    bool loaded()
    {
        if (m_library == nullptr && !m_failed) {
            load();
        }

        return m_library != nullptr;
    }

    bool start(SDL_Window* window,
               std::shared_ptr<const MimeData> data,
               DropActions actions,
               DropAction proposed,
               std::function<void(DropAction)> finished)
    {
        if (m_active || !loaded()) {
            return false;
        }

        const SDL_PropertiesID properties = SDL_GetWindowProperties(window);
        m_display =
            static_cast<Display*>(SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
        m_source = ::Window(SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));

        if (m_display == nullptr || m_source == 0) {
            return false;
        }

        internAtoms();
        m_data = std::move(data);
        m_types = offeredTypes(*m_data);
        m_actions = actions;
        m_proposed = proposed;
        m_finished = std::move(finished);
        m_target = 0;
        m_accepted = false;
        m_acceptedAction = DropAction::None;
        m_waitingStatus = false;
        m_pendingPosition = false;
        m_dropped = false;

        // The types, all of them (an XdndEnter has room for three).
        std::vector<Atom> types;

        for (const std::string& type : m_types) {
            types.push_back(m_XInternAtom(m_display, type.c_str(), False));
        }

        m_typeAtoms = types;
        m_XChangeProperty(m_display,
                          m_source,
                          m_XdndTypeList,
                          XA_ATOM,
                          32,
                          PropModeReplace,
                          reinterpret_cast<const unsigned char*>(types.data()),
                          int(types.size()));
        m_XSetSelectionOwner(m_display, m_XdndSelection, m_source, CurrentTime);

        if (m_cursor == 0) {
            m_cursor = m_XCreateFontCursor(m_display, XC_hand2);
        }

        const int grab = m_XGrabPointer(m_display,
                                        m_source,
                                        False,
                                        ButtonReleaseMask | PointerMotionMask,
                                        GrabModeAsync,
                                        GrabModeAsync,
                                        XNone,
                                        m_cursor,
                                        CurrentTime);

        if (grab != GrabSuccess) {
            return false;
        }

        m_XGrabKeyboard(m_display, m_source, False, GrabModeAsync, GrabModeAsync, CurrentTime);
        m_active = true;
        SDL_SetX11EventHook(&X11Drag::hook, this);

        // Where the pointer is now.
        ::Window root = 0;
        ::Window child = 0;
        int rootX = 0;
        int rootY = 0;
        int x = 0;
        int y = 0;
        unsigned int mask = 0;

        if (m_XQueryPointer(m_display, m_source, &root, &child, &rootX, &rootY, &x, &y, &mask) != 0) {
            moved(rootX, rootY, CurrentTime);
        }

        m_XFlush(m_display);
        return true;
    }

    void poll()
    {
        // A target that does not say it finished: done after a while.
        if (m_active && m_dropped && SDL_GetTicks() - m_dropTime > 5000) {
            end(m_acceptedAction);
        }
    }

private:
    X11Drag() = default;

    template <typename T>
    bool symbol(T& function, const char* name)
    {
        function = reinterpret_cast<T>(dlsym(m_library, name));
        return function != nullptr;
    }

    void load()
    {
        m_library = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);

        if (m_library == nullptr) {
            m_failed = true;
            return;
        }

        const bool all = symbol(m_XInternAtom, "XInternAtom") && symbol(m_XGetAtomName, "XGetAtomName") &&
                         symbol(m_XFree, "XFree") && symbol(m_XSetSelectionOwner, "XSetSelectionOwner") &&
                         symbol(m_XChangeProperty, "XChangeProperty") && symbol(m_XSendEvent, "XSendEvent") &&
                         symbol(m_XGrabPointer, "XGrabPointer") && symbol(m_XUngrabPointer, "XUngrabPointer") &&
                         symbol(m_XGrabKeyboard, "XGrabKeyboard") && symbol(m_XUngrabKeyboard, "XUngrabKeyboard") &&
                         symbol(m_XQueryPointer, "XQueryPointer") &&
                         symbol(m_XTranslateCoordinates, "XTranslateCoordinates") &&
                         symbol(m_XGetWindowProperty, "XGetWindowProperty") && symbol(m_XFlush, "XFlush") &&
                         symbol(m_XCreateFontCursor, "XCreateFontCursor") && symbol(m_XLookupKeysym, "XLookupKeysym");

        if (!all) {
            dlclose(m_library);
            m_library = nullptr;
            m_failed = true;
        }
    }

    void internAtoms()
    {
        const auto atom = [this](const char* name) {
            return m_XInternAtom(m_display, name, False);
        };
        m_XdndAware = atom("XdndAware");
        m_XdndSelection = atom("XdndSelection");
        m_XdndEnter = atom("XdndEnter");
        m_XdndPosition = atom("XdndPosition");
        m_XdndStatus = atom("XdndStatus");
        m_XdndLeave = atom("XdndLeave");
        m_XdndDrop = atom("XdndDrop");
        m_XdndFinished = atom("XdndFinished");
        m_XdndTypeList = atom("XdndTypeList");
        m_XdndActionCopy = atom("XdndActionCopy");
        m_XdndActionMove = atom("XdndActionMove");
        m_XdndActionLink = atom("XdndActionLink");
        m_TARGETS = atom("TARGETS");
    }

    [[nodiscard]] Atom actionAtom(DropAction action) const
    {
        switch (action) {
            case DropAction::Move:
                return m_XdndActionMove;
            case DropAction::Link:
                return m_XdndActionLink;
            default:
                return m_XdndActionCopy;
        }
    }

    [[nodiscard]] DropAction actionOf(Atom atom) const
    {
        if (atom == m_XdndActionMove) {
            return DropAction::Move;
        }

        if (atom == m_XdndActionLink) {
            return DropAction::Link;
        }

        return atom == XNone ? DropAction::None : DropAction::Copy;
    }

    // The XDND version of the window, 0 when it takes no drops.
    int awareVersion(::Window window)
    {
        Atom type = XNone;
        int format = 0;
        unsigned long count = 0;
        unsigned long remaining = 0;
        unsigned char* value = nullptr;
        int version = 0;

        if (m_XGetWindowProperty(m_display,
                                 window,
                                 m_XdndAware,
                                 0,
                                 1,
                                 False,
                                 AnyPropertyType,
                                 &type,
                                 &format,
                                 &count,
                                 &remaining,
                                 &value) == Success &&
            value != nullptr) {
            if (count > 0 && format == 32) {
                version = int(*reinterpret_cast<unsigned long*>(value));
            }

            m_XFree(value);
        }

        return version;
    }

    // The innermost window under the point that takes drops.
    ::Window targetAt(int rootX, int rootY, int& version)
    {
        const ::Window root = DefaultRootWindow(m_display);
        ::Window window = root;

        for (int depth = 0; depth < 16; ++depth) {
            if (window != root) {
                version = awareVersion(window);

                if (version >= 3) {
                    return window;
                }
            }

            ::Window child = 0;
            int x = 0;
            int y = 0;

            if (m_XTranslateCoordinates(m_display, root, window, rootX, rootY, &x, &y, &child) == 0 || child == 0) {
                return 0;
            }

            window = child;
        }

        return 0;
    }

    void send(::Window window, Atom type, long l0, long l1, long l2, long l3, long l4)
    {
        XEvent event{};
        event.xclient.type = ClientMessage;
        event.xclient.display = m_display;
        event.xclient.window = window;
        event.xclient.message_type = type;
        event.xclient.format = 32;
        event.xclient.data.l[0] = l0;
        event.xclient.data.l[1] = l1;
        event.xclient.data.l[2] = l2;
        event.xclient.data.l[3] = l3;
        event.xclient.data.l[4] = l4;
        m_XSendEvent(m_display, window, False, NoEventMask, &event);
    }

    void moved(int rootX, int rootY, Time time)
    {
        int version = 0;
        const ::Window target = targetAt(rootX, rootY, version);

        if (target != m_target) {
            if (m_target != 0) {
                send(m_target, m_XdndLeave, long(m_source), 0, 0, 0, 0);
            }

            m_target = target;
            m_version = std::min(version, 5);
            m_accepted = false;
            m_waitingStatus = false;

            if (m_target != 0) {
                const long more = m_typeAtoms.size() > 3 ? 1 : 0;
                const auto type = [this](std::size_t index) {
                    return index < m_typeAtoms.size() ? long(m_typeAtoms[index]) : 0L;
                };
                send(m_target, m_XdndEnter, long(m_source), (long(m_version) << 24) | more, type(0), type(1), type(2));
            }
        }

        if (m_target == 0) {
            return;
        }

        m_positionX = rootX;
        m_positionY = rootY;
        m_positionTime = time;

        // One position at a time: the next one after its status.
        if (m_waitingStatus) {
            m_pendingPosition = true;
            return;
        }

        sendPosition();
    }

    void sendPosition()
    {
        m_pendingPosition = false;
        m_waitingStatus = true;
        send(m_target,
             m_XdndPosition,
             long(m_source),
             0,
             (long(m_positionX) << 16) | (long(m_positionY) & 0xffff),
             long(m_positionTime),
             long(actionAtom(m_proposed)));
    }

    void released()
    {
        if (m_target == 0 || !m_accepted) {
            if (m_target != 0) {
                send(m_target, m_XdndLeave, long(m_source), 0, 0, 0, 0);
            }

            end(DropAction::None);
            return;
        }

        send(m_target, m_XdndDrop, long(m_source), 0, long(CurrentTime), 0, 0);
        m_dropped = true;
        m_dropTime = SDL_GetTicks();
        // The pointer and the keys are not ours any more; the answer comes later.
        m_XUngrabPointer(m_display, CurrentTime);
        m_XUngrabKeyboard(m_display, CurrentTime);
    }

    void answerRequest(const XSelectionRequestEvent& request)
    {
        XEvent reply{};
        reply.xselection.type = SelectionNotify;
        reply.xselection.display = request.display;
        reply.xselection.requestor = request.requestor;
        reply.xselection.selection = request.selection;
        reply.xselection.target = request.target;
        reply.xselection.time = request.time;
        reply.xselection.property = XNone;
        const Atom property = request.property != XNone ? request.property : request.target;

        if (request.target == m_TARGETS) {
            std::vector<Atom> targets = m_typeAtoms;
            targets.push_back(m_TARGETS);
            m_XChangeProperty(m_display,
                              request.requestor,
                              property,
                              XA_ATOM,
                              32,
                              PropModeReplace,
                              reinterpret_cast<const unsigned char*>(targets.data()),
                              int(targets.size()));
            reply.xselection.property = property;
        }
        else if (char* name = m_XGetAtomName(m_display, request.target); name != nullptr) {
            const std::string* bytes = m_data != nullptr ? m_data->get(name) : nullptr;
            m_XFree(name);

            if (bytes != nullptr) {
                m_XChangeProperty(m_display,
                                  request.requestor,
                                  property,
                                  request.target,
                                  8,
                                  PropModeReplace,
                                  reinterpret_cast<const unsigned char*>(bytes->data()),
                                  int(bytes->size()));
                reply.xselection.property = property;
            }
        }

        m_XSendEvent(m_display, request.requestor, False, NoEventMask, &reply);
        m_XFlush(m_display);
    }

    void end(DropAction action)
    {
        if (!m_active) {
            return;
        }

        m_active = false;
        SDL_SetX11EventHook(nullptr, nullptr);
        m_XUngrabPointer(m_display, CurrentTime);
        m_XUngrabKeyboard(m_display, CurrentTime);
        m_XFlush(m_display);
        const auto finished = std::move(m_finished);
        m_finished = nullptr;

        if (finished) {
            finished(action);
        }
    }

    // On the thread of the events of X11 (the main thread): what is of the drag is taken.
    bool handle(XEvent& event)
    {
        if (!m_active) {
            return true;
        }

        switch (event.type) {
            case MotionNotify:
                if (!m_dropped) {
                    moved(event.xmotion.x_root, event.xmotion.y_root, event.xmotion.time);
                    m_XFlush(m_display);
                }

                return false;
            case ButtonRelease:
                if (!m_dropped) {
                    released();
                    m_XFlush(m_display);
                }

                return false;
            case KeyPress:
                if (!m_dropped && m_XLookupKeysym(&event.xkey, 0) == XK_Escape) {
                    if (m_target != 0) {
                        send(m_target, m_XdndLeave, long(m_source), 0, 0, 0, 0);
                    }

                    end(DropAction::None);
                }

                return false;
            case KeyRelease:
                return false;
            case SelectionRequest:
                if (event.xselectionrequest.selection == m_XdndSelection) {
                    answerRequest(event.xselectionrequest);
                    return false;
                }

                return true;
            case ClientMessage:
                if (event.xclient.window != m_source) {
                    return true;
                }

                if (event.xclient.message_type == m_XdndStatus) {
                    m_waitingStatus = false;
                    m_accepted = (event.xclient.data.l[1] & 1) != 0;
                    m_acceptedAction = m_accepted ? actionOf(Atom(event.xclient.data.l[4])) : DropAction::None;

                    if (m_pendingPosition && !m_dropped) {
                        sendPosition();
                        m_XFlush(m_display);
                    }

                    return false;
                }

                if (event.xclient.message_type == m_XdndFinished) {
                    const bool success = m_version < 5 || (event.xclient.data.l[1] & 1) != 0;
                    const DropAction action =
                        m_version >= 5 ? actionOf(Atom(event.xclient.data.l[2])) : m_acceptedAction;
                    end(success ? action : DropAction::None);
                    return false;
                }

                return true;
            default:
                return true;
        }
    }

    static bool SDLCALL hook(void* userdata, XEvent* event)
    {
        return static_cast<X11Drag*>(userdata)->handle(*event);
    }

    void* m_library = nullptr;
    bool m_failed = false;
    decltype(&::XInternAtom) m_XInternAtom = nullptr;
    decltype(&::XGetAtomName) m_XGetAtomName = nullptr;
    decltype(&::XFree) m_XFree = nullptr;
    decltype(&::XSetSelectionOwner) m_XSetSelectionOwner = nullptr;
    decltype(&::XChangeProperty) m_XChangeProperty = nullptr;
    decltype(&::XSendEvent) m_XSendEvent = nullptr;
    decltype(&::XGrabPointer) m_XGrabPointer = nullptr;
    decltype(&::XUngrabPointer) m_XUngrabPointer = nullptr;
    decltype(&::XGrabKeyboard) m_XGrabKeyboard = nullptr;
    decltype(&::XUngrabKeyboard) m_XUngrabKeyboard = nullptr;
    decltype(&::XQueryPointer) m_XQueryPointer = nullptr;
    decltype(&::XTranslateCoordinates) m_XTranslateCoordinates = nullptr;
    decltype(&::XGetWindowProperty) m_XGetWindowProperty = nullptr;
    decltype(&::XFlush) m_XFlush = nullptr;
    decltype(&::XCreateFontCursor) m_XCreateFontCursor = nullptr;
    decltype(&::XLookupKeysym) m_XLookupKeysym = nullptr;

    Display* m_display = nullptr;
    ::Window m_source = 0;
    Cursor m_cursor = 0;
    Atom m_XdndAware = XNone;
    Atom m_XdndSelection = XNone;
    Atom m_XdndEnter = XNone;
    Atom m_XdndPosition = XNone;
    Atom m_XdndStatus = XNone;
    Atom m_XdndLeave = XNone;
    Atom m_XdndDrop = XNone;
    Atom m_XdndFinished = XNone;
    Atom m_XdndTypeList = XNone;
    Atom m_XdndActionCopy = XNone;
    Atom m_XdndActionMove = XNone;
    Atom m_XdndActionLink = XNone;
    Atom m_TARGETS = XNone;

    bool m_active = false;
    std::shared_ptr<const MimeData> m_data;
    std::vector<std::string> m_types;
    std::vector<Atom> m_typeAtoms;
    DropActions m_actions = dropActions::Copy;
    DropAction m_proposed = DropAction::Copy;
    std::function<void(DropAction)> m_finished;
    ::Window m_target = 0;
    int m_version = 5;
    bool m_accepted = false;
    DropAction m_acceptedAction = DropAction::None;
    bool m_waitingStatus = false;
    bool m_pendingPosition = false;
    int m_positionX = 0;
    int m_positionY = 0;
    Time m_positionTime = CurrentTime;
    bool m_dropped = false;
    Uint64 m_dropTime = 0;
};

// Wayland: a wl_data_source dragged on the seat; its own event queue served by a thread of ours (SDL reads the data of a
// drop on the main thread, waiting: the source must answer from elsewhere, when the drop is on a window of ours).

class WaylandDrag
{
public:
    static WaylandDrag& instance()
    {
        static WaylandDrag drag;
        return drag;
    }

    ~WaylandDrag()
    {
        shutdown();
    }

    bool loaded()
    {
        if (m_library == nullptr && !m_failed) {
            load();
        }

        return m_library != nullptr;
    }

    void prepare(SDL_Window* window)
    {
        if (m_display != nullptr || !loaded()) {
            return;
        }

        const SDL_PropertiesID properties = SDL_GetWindowProperties(window);
        m_display = static_cast<wl_display*>(
            SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr));

        if (m_display == nullptr) {
            return;
        }

        m_queue = wl_display_create_queue(m_display);
        m_wrapper = static_cast<wl_display*>(wl_proxy_create_wrapper(m_display));
        wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(m_wrapper), m_queue);
        m_registry = wl_display_get_registry(m_wrapper);
        static const wl_registry_listener registryListener = {&WaylandDrag::global, &WaylandDrag::globalRemove};
        wl_registry_add_listener(m_registry, &registryListener, this);
        // The globals, then the pointer of the seat.
        wl_display_roundtrip_queue(m_display, m_queue);
        wl_display_roundtrip_queue(m_display, m_queue);

        if (::pipe2(m_wake, O_CLOEXEC | O_NONBLOCK) != 0) {
            m_wake[0] = m_wake[1] = -1;
        }

        m_thread = std::thread([this] { run(); });
    }

    bool start(SDL_Window* window,
               std::shared_ptr<const MimeData> data,
               DropActions actions,
               DropAction proposed,
               std::function<void(DropAction)> finished)
    {
        prepare(window);
        auto* surface = static_cast<wl_surface*>(
            SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr));

        if (m_display == nullptr || m_manager == nullptr || m_seat == nullptr || surface == nullptr ||
            m_pressSerial.load() == 0) {
            return false;
        }

        {
            const std::lock_guard lock(m_mutex);

            if (m_active) {
                return false;
            }

            m_active = true;
            m_tasks.push_back(
                [this, surface, data = std::move(data), actions, proposed, finished = std::move(finished)] {
                    begin(surface, data, actions, proposed, finished);
                });
        }

        wake();
        return true;
    }

    void shutdown()
    {
        if (!m_thread.joinable()) {
            return;
        }

        m_stop = true;
        wake();
        m_thread.join();

        for (const int fd : m_wake) {
            if (fd >= 0) {
                ::close(fd);
            }
        }

        m_wake[0] = m_wake[1] = -1;
    }

private:
    WaylandDrag() = default;

    template <typename T>
    bool symbol(T& target, const char* name)
    {
        target = reinterpret_cast<T>(dlsym(m_library, name));
        return target != nullptr;
    }

    void load()
    {
        m_library = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);

        if (m_library == nullptr) {
            m_failed = true;
            return;
        }

        const bool all = symbol(ikizama_wl_proxy_marshal_flags, "wl_proxy_marshal_flags") &&
                         symbol(ikizama_wl_proxy_get_version, "wl_proxy_get_version") &&
                         symbol(ikizama_wl_proxy_add_listener, "wl_proxy_add_listener") &&
                         symbol(ikizama_wl_proxy_destroy, "wl_proxy_destroy") &&
                         symbol(ikizama_wl_proxy_create_wrapper, "wl_proxy_create_wrapper") &&
                         symbol(ikizama_wl_proxy_wrapper_destroy, "wl_proxy_wrapper_destroy") &&
                         symbol(ikizama_wl_proxy_set_queue, "wl_proxy_set_queue") &&
                         symbol(ikizama_wl_display_create_queue, "wl_display_create_queue") &&
                         symbol(ikizama_wl_event_queue_destroy, "wl_event_queue_destroy") &&
                         symbol(ikizama_wl_display_roundtrip_queue, "wl_display_roundtrip_queue") &&
                         symbol(ikizama_wl_display_dispatch_queue_pending, "wl_display_dispatch_queue_pending") &&
                         symbol(ikizama_wl_display_prepare_read_queue, "wl_display_prepare_read_queue") &&
                         symbol(ikizama_wl_display_read_events, "wl_display_read_events") &&
                         symbol(ikizama_wl_display_cancel_read, "wl_display_cancel_read") &&
                         symbol(ikizama_wl_display_flush, "wl_display_flush") &&
                         symbol(ikizama_wl_display_get_fd, "wl_display_get_fd") &&
                         symbol(ikizama_wl_registry_interface, "wl_registry_interface") &&
                         symbol(ikizama_wl_seat_interface, "wl_seat_interface") &&
                         symbol(ikizama_wl_pointer_interface, "wl_pointer_interface") &&
                         symbol(ikizama_wl_data_device_manager_interface, "wl_data_device_manager_interface") &&
                         symbol(ikizama_wl_data_device_interface, "wl_data_device_interface") &&
                         symbol(ikizama_wl_data_source_interface, "wl_data_source_interface") &&
                         symbol(ikizama_wl_data_offer_interface, "wl_data_offer_interface");

        if (!all) {
            dlclose(m_library);
            m_library = nullptr;
            m_failed = true;
        }
    }

    void wake()
    {
        if (m_wake[1] >= 0) {
            const char byte = 1;
            (void)!::write(m_wake[1], &byte, 1);
        }
    }

    // The thread of the queue.
    void run()
    {
        const int fd = wl_display_get_fd(m_display);

        while (!m_stop) {
            runTasks();

            while (wl_display_prepare_read_queue(m_display, m_queue) != 0) {
                wl_display_dispatch_queue_pending(m_display, m_queue);
            }

            wl_display_flush(m_display);
            pollfd fds[2] = {{fd, POLLIN, 0}, {m_wake[0], POLLIN, 0}};
            const int ready = ::poll(fds, m_wake[0] >= 0 ? 2 : 1, 200);

            if (ready > 0 && (fds[0].revents & POLLIN) != 0) {
                wl_display_read_events(m_display);
            }
            else {
                wl_display_cancel_read(m_display);
            }

            if (ready > 0 && m_wake[0] >= 0 && (fds[1].revents & POLLIN) != 0) {
                char buffer[64];

                while (::read(m_wake[0], buffer, sizeof buffer) > 0) {
                }
            }

            wl_display_dispatch_queue_pending(m_display, m_queue);
        }

        // Its objects go on its thread.
        if (m_source != nullptr) {
            wl_data_source_destroy(m_source);
            m_source = nullptr;
        }

        for (wl_data_offer* offer : m_offers) {
            wl_data_offer_destroy(offer);
        }

        m_offers.clear();

        if (m_device != nullptr) {
            wl_data_device_destroy(m_device);
        }

        if (m_pointer != nullptr) {
            wl_pointer_destroy(m_pointer);
        }

        if (m_seat != nullptr) {
            wl_seat_destroy(m_seat);
        }

        if (m_manager != nullptr) {
            wl_data_device_manager_destroy(m_manager);
        }

        wl_registry_destroy(m_registry);
        wl_proxy_wrapper_destroy(m_wrapper);
        wl_display_flush(m_display);
        wl_event_queue_destroy(m_queue);
    }

    void runTasks()
    {
        std::deque<std::function<void()>> tasks;

        {
            const std::lock_guard lock(m_mutex);
            tasks.swap(m_tasks);
        }

        for (const auto& task : tasks) {
            task();
        }
    }

    void begin(wl_surface* surface,
               const std::shared_ptr<const MimeData>& data,
               DropActions actions,
               DropAction proposed,
               const std::function<void(DropAction)>& finished)
    {
        if (m_device == nullptr) {
            m_device = wl_data_device_manager_get_data_device(m_manager, m_seat);
            static const wl_data_device_listener deviceListener = {&WaylandDrag::dataOffer,
                                                                   &WaylandDrag::deviceEnter,
                                                                   &WaylandDrag::deviceLeave,
                                                                   &WaylandDrag::deviceMotion,
                                                                   &WaylandDrag::deviceDrop,
                                                                   &WaylandDrag::selection};
            wl_data_device_add_listener(m_device, &deviceListener, this);
        }

        m_data = data;
        m_finished = finished;
        m_chosen = DropAction::None;
        m_source = wl_data_device_manager_create_data_source(m_manager);
        static const wl_data_source_listener sourceListener = {&WaylandDrag::sourceTarget,
                                                               &WaylandDrag::sourceSend,
                                                               &WaylandDrag::sourceCancelled,
                                                               &WaylandDrag::sourceDropPerformed,
                                                               &WaylandDrag::sourceFinished,
                                                               &WaylandDrag::sourceAction};
        wl_data_source_add_listener(m_source, &sourceListener, this);

        for (const std::string& type : offeredTypes(*data)) {
            wl_data_source_offer(m_source, type.c_str());
        }

        // Copy and move, as the source allows (Wayland has no link).
        std::uint32_t allowed = 0;

        if ((actions & dropActions::Copy) != 0 || (actions & dropActions::Link) != 0) {
            allowed |= WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY;
        }

        if ((actions & dropActions::Move) != 0) {
            allowed |= WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE;
        }

        if (wl_proxy_get_version(reinterpret_cast<wl_proxy*>(m_source)) >= 3) {
            wl_data_source_set_actions(m_source, allowed);
        }

        (void)proposed;
        wl_data_device_start_drag(m_device, m_source, surface, nullptr, m_pressSerial.load());
        wl_display_flush(m_display);
    }

    void end(DropAction action)
    {
        if (m_source != nullptr) {
            wl_data_source_destroy(m_source);
            m_source = nullptr;
        }

        m_data.reset();
        const auto finished = std::move(m_finished);
        m_finished = nullptr;

        {
            const std::lock_guard lock(m_mutex);
            m_active = false;
        }

        if (finished) {
            finished(action);
        }
    }

    static void global(
        void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version)
    {
        auto& self = *static_cast<WaylandDrag*>(data);

        if (std::strcmp(interface, "wl_seat") == 0 && self.m_seat == nullptr) {
            self.m_seat = static_cast<wl_seat*>(
                wl_registry_bind(registry, name, &wl_seat_interface, std::min<std::uint32_t>(version, 3)));
            static const wl_seat_listener seatListener = {&WaylandDrag::capabilities, &WaylandDrag::seatName};
            wl_seat_add_listener(self.m_seat, &seatListener, data);
        }
        else if (std::strcmp(interface, "wl_data_device_manager") == 0 && self.m_manager == nullptr) {
            self.m_manager = static_cast<wl_data_device_manager*>(wl_registry_bind(
                registry, name, &wl_data_device_manager_interface, std::min<std::uint32_t>(version, 3)));
        }
    }

    static void globalRemove(void*, wl_registry*, std::uint32_t)
    {
    }

    static void capabilities(void* data, wl_seat* seat, std::uint32_t capabilities)
    {
        auto& self = *static_cast<WaylandDrag*>(data);

        if ((capabilities & WL_SEAT_CAPABILITY_POINTER) != 0 && self.m_pointer == nullptr) {
            self.m_pointer = wl_seat_get_pointer(seat);
            static const wl_pointer_listener pointerListener = {&WaylandDrag::pointerEnter,
                                                                &WaylandDrag::pointerLeave,
                                                                &WaylandDrag::pointerMotion,
                                                                &WaylandDrag::pointerButton,
                                                                &WaylandDrag::pointerAxis};
            wl_pointer_add_listener(self.m_pointer, &pointerListener, data);
        }
    }

    static void seatName(void*, wl_seat*, const char*)
    {
    }

    static void pointerEnter(void*, wl_pointer*, std::uint32_t, wl_surface*, wl_fixed_t, wl_fixed_t)
    {
    }

    static void pointerLeave(void*, wl_pointer*, std::uint32_t, wl_surface*)
    {
    }

    static void pointerMotion(void*, wl_pointer*, std::uint32_t, wl_fixed_t, wl_fixed_t)
    {
    }

    // The serial of the last press: a drag starts from the implicit grab of the button held.
    static void pointerButton(
        void* data, wl_pointer*, std::uint32_t serial, std::uint32_t, std::uint32_t, std::uint32_t state)
    {
        if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
            static_cast<WaylandDrag*>(data)->m_pressSerial = serial;
        }
    }

    static void pointerAxis(void*, wl_pointer*, std::uint32_t, std::uint32_t, wl_fixed_t)
    {
    }

    // The offers that the data device of ours is given (SDL has its own): not used, destroyed.
    static void dataOffer(void* data, wl_data_device*, wl_data_offer* offer)
    {
        static_cast<WaylandDrag*>(data)->m_offers.push_back(offer);
    }

    static void deviceEnter(void*, wl_data_device*, std::uint32_t, wl_surface*, wl_fixed_t, wl_fixed_t, wl_data_offer*)
    {
    }

    static void deviceLeave(void* data, wl_data_device*)
    {
        static_cast<WaylandDrag*>(data)->dropOffers(nullptr);
    }

    static void deviceMotion(void*, wl_data_device*, std::uint32_t, wl_fixed_t, wl_fixed_t)
    {
    }

    static void deviceDrop(void* data, wl_data_device*)
    {
        static_cast<WaylandDrag*>(data)->dropOffers(nullptr);
    }

    static void selection(void* data, wl_data_device*, wl_data_offer* offer)
    {
        static_cast<WaylandDrag*>(data)->dropOffers(offer);
    }

    void dropOffers(wl_data_offer* keep)
    {
        for (wl_data_offer* offer : m_offers) {
            if (offer != keep) {
                wl_data_offer_destroy(offer);
            }
        }

        m_offers.clear();

        if (keep != nullptr) {
            m_offers.push_back(keep);
        }
    }

    static void sourceTarget(void*, wl_data_source*, const char*)
    {
    }

    // A receiver asks for the data: written on this thread.
    static void sourceSend(void* data, wl_data_source*, const char* type, std::int32_t fd)
    {
        auto& self = *static_cast<WaylandDrag*>(data);
        const std::string* bytes = self.m_data != nullptr ? self.m_data->get(type) : nullptr;

        if (bytes != nullptr) {
            const int flags = ::fcntl(fd, F_GETFL);
            ::fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
            std::size_t written = 0;

            while (written < bytes->size()) {
                const ssize_t count = ::write(fd, bytes->data() + written, bytes->size() - written);

                if (count < 0 && errno == EINTR) {
                    continue;
                }

                if (count <= 0) {
                    break;
                }

                written += std::size_t(count);
            }
        }

        ::close(fd);
    }

    static void sourceCancelled(void* data, wl_data_source*)
    {
        static_cast<WaylandDrag*>(data)->end(DropAction::None);
    }

    static void sourceDropPerformed(void*, wl_data_source*)
    {
    }

    static void sourceFinished(void* data, wl_data_source*)
    {
        auto& self = *static_cast<WaylandDrag*>(data);
        self.end(self.m_chosen == DropAction::None ? DropAction::Copy : self.m_chosen);
    }

    static void sourceAction(void* data, wl_data_source*, std::uint32_t action)
    {
        auto& self = *static_cast<WaylandDrag*>(data);
        self.m_chosen = (action & WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE) != 0   ? DropAction::Move
                        : (action & WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY) != 0 ? DropAction::Copy
                                                                                 : DropAction::None;
    }

    void* m_library = nullptr;
    bool m_failed = false;
    wl_display* m_display = nullptr;
    wl_display* m_wrapper = nullptr;
    wl_event_queue* m_queue = nullptr;
    wl_registry* m_registry = nullptr;
    wl_seat* m_seat = nullptr;
    wl_pointer* m_pointer = nullptr;
    wl_data_device_manager* m_manager = nullptr;
    wl_data_device* m_device = nullptr;
    std::vector<wl_data_offer*> m_offers;
    std::atomic<std::uint32_t> m_pressSerial{0};
    std::thread m_thread;
    std::atomic<bool> m_stop{false};
    int m_wake[2] = {-1, -1};
    std::mutex m_mutex;
    std::deque<std::function<void()>> m_tasks;
    bool m_active = false;
    // On the thread.
    wl_data_source* m_source = nullptr;
    std::shared_ptr<const MimeData> m_data;
    std::function<void(DropAction)> m_finished;
    DropAction m_chosen = DropAction::None;
};

} // namespace

bool dragOutAvailable()
{
    return videoDriverIs("x11") || videoDriverIs("wayland");
}

void prepareDragOut(SDL_Window* window)
{
    if (videoDriverIs("wayland")) {
        WaylandDrag::instance().prepare(window);
    }
}

bool startDragOut(SDL_Window* window,
                  std::shared_ptr<const MimeData> data,
                  DropActions actions,
                  DropAction proposed,
                  std::function<void(DropAction)> finished)
{
    if (window == nullptr || data == nullptr) {
        return false;
    }

    if (videoDriverIs("x11")) {
        return X11Drag::instance().start(window, std::move(data), actions, proposed, std::move(finished));
    }

    if (videoDriverIs("wayland")) {
        return WaylandDrag::instance().start(window, std::move(data), actions, proposed, std::move(finished));
    }

    return false;
}

void pollDragOut()
{
    if (videoDriverIs("x11")) {
        X11Drag::instance().poll();
    }
}

void shutdownDragOut()
{
    if (videoDriverIs("wayland")) {
        WaylandDrag::instance().shutdown();
    }
}

} // namespace ikizama::gui::platform

#else

namespace ikizama::gui::platform {

bool dragOutAvailable()
{
    return false;
}

void prepareDragOut(SDL_Window* /*window*/)
{
}

bool startDragOut(SDL_Window* /*window*/,
                  std::shared_ptr<const MimeData> /*data*/,
                  DropActions /*actions*/,
                  DropAction /*proposed*/,
                  std::function<void(DropAction)> /*finished*/)
{
    return false;
}

void pollDragOut()
{
}

void shutdownDragOut()
{
}

} // namespace ikizama::gui::platform

#endif
