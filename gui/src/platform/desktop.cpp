#include "platform/desktop.h"

// Windows: platform/desktopwindows.cpp.
#if !defined(_WIN32)

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>

#include <string>
#include <utility>

#if defined(__APPLE__)
#include <objc/message.h>
#include <objc/objc.h>
#include <objc/runtime.h>

#include <dlfcn.h>

#include <atomic>
#include <filesystem>
#include <mutex>
#include <system_error>
#elif defined(__unix__)
#include "platform/dbus.h"

#include <dlfcn.h>
#include <unistd.h>

#include <condition_variable>
#include <cstdarg>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <system_error>
#include <thread>
#endif

namespace ikizama::gui::platform {

namespace {

[[maybe_unused]] std::string applicationName()
{
    const char* name = SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_NAME_STRING);
    return name != nullptr && *name != '\0' ? name : "Ikizama";
}

} // namespace

#if defined(__APPLE__)

// UserNotifications through the runtime of Objective-C (as platform/menubar.cpp), without a file of Objective-C++; the
// framework is loaded at the first use. The blocks of its completion handlers are blocks of Clang (on by default on Apple).
namespace {

template <typename Result = id, typename... Arguments>
Result send(id receiver, const char* selector, Arguments... arguments)
{
    using Function = Result (*)(id, SEL, Arguments...);
    return reinterpret_cast<Function>(objc_msgSend)(receiver, sel_registerName(selector), arguments...);
}

id classNamed(const char* name)
{
    return reinterpret_cast<id>(objc_getClass(name));
}

id text(const std::string& value)
{
    return send(classNamed("NSString"), "stringWithUTF8String:", value.c_str());
}

std::string utf8(id value)
{
    const char* bytes = value != nullptr ? send<const char*>(value, "UTF8String") : nullptr;
    return bytes != nullptr ? bytes : "";
}

bool inBundle()
{
    id bundle = send(classNamed("NSBundle"), "mainBundle");
    id identifier = bundle != nullptr ? send(bundle, "bundleIdentifier") : nullptr;
    id path = bundle != nullptr ? send(bundle, "bundlePath") : nullptr;
    return identifier != nullptr && path != nullptr && send<signed char>(path, "hasSuffix:", text(".app")) != 0;
}

bool loadFramework()
{
    static const bool loaded =
        dlopen("/System/Library/Frameworks/UserNotifications.framework/UserNotifications", RTLD_LAZY) != nullptr &&
        classNamed("UNUserNotificationCenter") != nullptr;
    return loaded;
}

// The identifiers of the requests and of their buttons.
constexpr const char* RequestPrefix = "ikizama.notification.";
constexpr const char* ActionPrefix = "ikizama.action.";

// The delegate of the center calls the services that made it (one at a time: the application's).
std::mutex g_delegateMutex;
DesktopServices::Answered* g_answered = nullptr;

std::uint64_t requestId(id identifier)
{
    const std::string value = utf8(identifier);
    return value.starts_with(RequestPrefix) ? std::stoull(value.substr(std::string_view(RequestPrefix).size())) : 0;
}

void answer(std::uint64_t which, NotificationAnswer given)
{
    const std::lock_guard lock(g_delegateMutex);

    if (g_answered != nullptr && which != 0) {
        (*g_answered)(which, std::move(given));
    }
}

// userNotificationCenter:willPresentNotification:withCompletionHandler:: shown even while the application is in front.
void willPresent(id, SEL, id, id, void (^handler)(unsigned long))
{
    // Banner, list and sound.
    handler((1UL << 4) | (1UL << 3) | (1UL << 1));
}

// userNotificationCenter:didReceiveNotificationResponse:withCompletionHandler:.
void didReceive(id, SEL, id, id response, void (^handler)(void))
{
    id request = send(send(response, "notification"), "request");
    const std::string action = utf8(send(response, "actionIdentifier"));
    NotificationAnswer given;

    if (action.starts_with(ActionPrefix)) {
        given.kind = NotificationAnswer::Kind::Action;
        given.action = std::stoi(action.substr(std::string_view(ActionPrefix).size()));
    }
    else if (action == "com.apple.UNNotificationDefaultActionIdentifier") {
        given.kind = NotificationAnswer::Kind::Clicked;
    }

    answer(requestId(send(request, "identifier")), std::move(given));
    handler();
}

id delegate()
{
    static id made = [] {
        Class klass = objc_allocateClassPair(objc_getClass("NSObject"), "IkizamaNotificationDelegate", 0);

        if (klass != nullptr) {
            class_addMethod(klass,
                            sel_registerName("userNotificationCenter:willPresentNotification:withCompletionHandler:"),
                            reinterpret_cast<IMP>(&willPresent),
                            "v@:@@@?");
            class_addMethod(
                klass,
                sel_registerName("userNotificationCenter:didReceiveNotificationResponse:withCompletionHandler:"),
                reinterpret_cast<IMP>(&didReceive),
                "v@:@@@?");

            if (Protocol* protocol = objc_getProtocol("UNUserNotificationCenterDelegate"); protocol != nullptr) {
                class_addProtocol(klass, protocol);
            }

            objc_registerClassPair(klass);
        }
        else {
            klass = objc_getClass("IkizamaNotificationDelegate");
        }

        return send(send(reinterpret_cast<id>(klass), "alloc"), "init");
    }();
    return made;
}

id center()
{
    return send(classNamed("UNUserNotificationCenter"), "currentNotificationCenter");
}

id array(id object)
{
    return send(classNamed("NSArray"), "arrayWithObject:", object);
}

} // namespace

bool notificationsSupported()
{
    static const bool supported = inBundle();
    return supported;
}

struct DesktopServices::Impl
{
    Answered answered;
    bool started = false;
    // The categories of the notifications with buttons (one each), all given to the center.
    id categories = nullptr;
};

DesktopServices::DesktopServices(Answered answered) : m_impl(std::make_unique<Impl>())
{
    m_impl->answered = std::move(answered);
}

DesktopServices::~DesktopServices()
{
    if (m_impl->started) {
        const std::lock_guard lock(g_delegateMutex);

        if (g_answered == &m_impl->answered) {
            g_answered = nullptr;
        }
    }
}

void DesktopServices::showNotification(std::uint64_t number, const NotificationRequest& request)
{
    if (!notificationsSupported() || !loadFramework()) {
        m_impl->answered(number,
                         {NotificationAnswer::Kind::Failed, -1, "the notifications need an application bundle"});
        return;
    }

    if (!m_impl->started) {
        m_impl->started = true;
        {
            const std::lock_guard lock(g_delegateMutex);
            g_answered = &m_impl->answered;
        }
        send<void>(center(), "setDelegate:", delegate());
        // Alert, sound and badge; the system asks the user once.
        send<void>(center(),
                   "requestAuthorizationWithOptions:completionHandler:",
                   (1UL << 2) | (1UL << 1) | 1UL,
                   ^(signed char, id){
                   });
        m_impl->categories = send(send(classNamed("NSMutableSet"), "alloc"), "init");
    }

    const std::string identifier = RequestPrefix + std::to_string(number);
    id content = send(send(classNamed("UNMutableNotificationContent"), "alloc"), "init");
    send<void>(content, "setTitle:", text(request.title));
    send<void>(content, "setBody:", text(request.body));
    send<void>(content, "setSound:", send(classNamed("UNNotificationSound"), "defaultSound"));

    if (!request.actions.empty()) {
        id actions = send(classNamed("NSMutableArray"), "array");

        for (std::size_t index = 0; index < request.actions.size(); ++index) {
            id action = send(classNamed("UNNotificationAction"),
                             "actionWithIdentifier:title:options:",
                             text(ActionPrefix + std::to_string(index)),
                             text(request.actions[index]),
                             // Foreground: the application comes in front.
                             1UL << 2);
            send<void>(actions, "addObject:", action);
        }

        id category = send(classNamed("UNNotificationCategory"),
                           "categoryWithIdentifier:actions:intentIdentifiers:options:",
                           text(identifier),
                           actions,
                           send(classNamed("NSArray"), "array"),
                           0UL);
        send<void>(m_impl->categories, "addObject:", category);
        send<void>(center(), "setNotificationCategories:", m_impl->categories);
        send<void>(content, "setCategoryIdentifier:", text(identifier));
    }

    // The system moves the file of an attachment into its store: a copy of it.
    if (!request.icon.empty()) {
        std::error_code error;
        const std::filesystem::path source(std::u8string(request.icon.begin(), request.icon.end()));
        const std::filesystem::path copy =
            std::filesystem::temp_directory_path(error) /
            ("ikizama-notification-" + std::to_string(number) + source.extension().string());

        if (!error &&
            std::filesystem::copy_file(source, copy, std::filesystem::copy_options::overwrite_existing, error)) {
            const auto name = copy.u8string();
            id url = send(classNamed("NSURL"), "fileURLWithPath:", text(std::string(name.begin(), name.end())));
            id attachment = send(classNamed("UNNotificationAttachment"),
                                 "attachmentWithIdentifier:URL:options:error:",
                                 text("icon"),
                                 url,
                                 static_cast<id>(nullptr),
                                 static_cast<id*>(nullptr));

            if (attachment != nullptr) {
                send<void>(content, "setAttachments:", array(attachment));
            }
        }
    }

    id pending = send(classNamed("UNNotificationRequest"),
                      "requestWithIdentifier:content:trigger:",
                      text(identifier),
                      content,
                      static_cast<id>(nullptr));
    send<void>(center(), "addNotificationRequest:withCompletionHandler:", pending, ^(id error) {
      if (error != nullptr) {
          answer(number, {NotificationAnswer::Kind::Failed, -1, utf8(send(error, "localizedDescription"))});
      }
    });
    // Made with alloc (no ARC here): the request holds it now.
    send<void>(content, "release");
}

void DesktopServices::closeNotification(std::uint64_t number)
{
    if (!m_impl->started) {
        return;
    }

    id identifiers = array(text(RequestPrefix + std::to_string(number)));
    send<void>(center(), "removeDeliveredNotificationsWithIdentifiers:", identifiers);
    send<void>(center(), "removePendingNotificationRequestsWithIdentifiers:", identifiers);
}

void DesktopServices::setBadge(int count, const std::vector<SDL_Window*>& /*windows*/)
{
    id application = send(classNamed("NSApplication"), "sharedApplication");
    id tile = application != nullptr ? send(application, "dockTile") : nullptr;

    if (tile != nullptr) {
        send<void>(tile, "setBadgeLabel:", count > 0 ? text(std::to_string(count)) : static_cast<id>(nullptr));
    }
}

#elif defined(__unix__)

namespace {

constexpr const char* NotificationsName = "org.freedesktop.Notifications";
constexpr const char* NotificationsPath = "/org/freedesktop/Notifications";
// How long the thread of D-Bus waits for the signals of the notifications shown before it looks at its requests.
constexpr int ReadTimeout = 100;

bool sessionBusExists()
{
    if (const char* address = std::getenv("DBUS_SESSION_BUS_ADDRESS"); address != nullptr && *address != '\0') {
        return true;
    }

    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    std::error_code error;
    return runtime != nullptr && std::filesystem::exists(std::filesystem::path(runtime) / "bus", error);
}

// The body of a notification may be read as markup.
std::string escaped(const std::string& value)
{
    std::string result;

    for (const char c : value) {
        switch (c) {
            case '&':
                result += "&amp;";
                break;
            case '<':
                result += "&lt;";
                break;
            case '>':
                result += "&gt;";
                break;
            default:
                result += c;
        }
    }

    return result;
}

// The identifier of the application for the docks: its .desktop file (SDL's application id).
std::string applicationId()
{
    if (const char* hint = SDL_GetHint(SDL_HINT_APP_ID); hint != nullptr && *hint != '\0') {
        return hint;
    }

    if (const char* identifier = SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING);
        identifier != nullptr && *identifier != '\0') {
        return identifier;
    }

    std::error_code error;
    const auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
    return error ? std::string("ikizama-gui") : executable.filename().string();
}

} // namespace

bool notificationsSupported()
{
    static const bool supported = [] {
        if (!sessionBusExists()) {
            return false;
        }

        void* library = dlopen("libdbus-1.so.3", RTLD_LAZY | RTLD_LOCAL);

        if (library != nullptr) {
            dlclose(library);
        }

        return library != nullptr;
    }();
    return supported;
}

// A thread of ours owns a private connection to the session bus: it sends what the main thread asks, then reads the
// signals of the notifications (ActionInvoked, NotificationClosed) while some are shown, else it sleeps.
struct DesktopServices::Impl
{
    Answered answered;
    dbus::Library library;
    bool loaded = false;

    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::function<void()>> work;
    bool stopping = false;
    std::thread thread;

    // On the thread.
    dbus::Connection* connection = nullptr;
    bool failed = false;
    std::string failure;
    // By the id of the server, and ours.
    std::map<std::uint32_t, std::uint64_t> shown;
    std::map<std::uint64_t, std::uint32_t> ours;

    void post(std::function<void()> function)
    {
        {
            const std::lock_guard lock(mutex);
            work.push_back(std::move(function));

            if (!thread.joinable()) {
                thread = std::thread([this] { run(); });
            }
        }
        wake.notify_one();
    }

    void run()
    {
        for (;;) {
            std::deque<std::function<void()>> batch;
            {
                std::unique_lock lock(mutex);

                if (work.empty() && shown.empty()) {
                    wake.wait(lock, [&] { return stopping || !work.empty(); });
                }

                if (stopping) {
                    break;
                }

                batch.swap(work);
            }

            for (const auto& function : batch) {
                function();
            }

            if (connection != nullptr && !shown.empty()) {
                if (library.connection_read_write(connection, ReadTimeout) == 0) {
                    // Disconnected: what was shown is gone.
                    for (const auto& [server, id] : shown) {
                        answered(id, {NotificationAnswer::Kind::Closed, -1, {}});
                    }

                    shown.clear();
                    ours.clear();
                    continue;
                }

                while (dbus::Message* message = library.connection_pop_message(connection)) {
                    signal(message);
                    library.message_unref(message);
                }
            }
        }

        if (connection != nullptr) {
            library.connection_close(connection);
            library.connection_unref(connection);
            connection = nullptr;
        }
    }

    // The connection, made at the first use; nullptr when there is none (failure says why).
    dbus::Connection* connect()
    {
        if (connection != nullptr || failed) {
            return connection;
        }

        if (!loaded) {
            failed = true;
            failure = "libdbus-1 is not installed";
            return nullptr;
        }

        library.threads_init_default();
        dbus::Error error{};
        library.error_init(&error);
        connection = library.bus_get_private(dbus::BusSession, &error);

        if (connection == nullptr) {
            failed = true;
            failure = error.message != nullptr ? error.message : "no session bus";
            library.error_free(&error);
            return nullptr;
        }

        library.connection_set_exit_on_disconnect(connection, 0);
        const std::string rule =
            std::string("type='signal',interface='") + NotificationsName + "',path='" + NotificationsPath + "'";
        library.bus_add_match(connection, rule.c_str(), &error);
        library.error_free(&error);
        return connection;
    }

    void signal(dbus::Message* message)
    {
        dbus::Error error{};
        library.error_init(&error);
        std::uint32_t server = 0;

        if (library.message_is_signal(message, NotificationsName, "ActionInvoked") != 0) {
            const char* key = nullptr;

            if (library.message_get_args(
                    message, &error, dbus::TypeUint32, &server, dbus::TypeString, &key, dbus::TypeInvalid) != 0 &&
                key != nullptr) {
                const std::string action = key;
                NotificationAnswer given{NotificationAnswer::Kind::Clicked, -1, {}};

                if (action != "default") {
                    given.kind = NotificationAnswer::Kind::Action;
                    given.action = std::atoi(action.c_str());
                }

                finish(server, std::move(given));
            }
        }
        else if (library.message_is_signal(message, NotificationsName, "NotificationClosed") != 0) {
            std::uint32_t reason = 0;

            if (library.message_get_args(
                    message, &error, dbus::TypeUint32, &server, dbus::TypeUint32, &reason, dbus::TypeInvalid) != 0) {
                finish(server, {NotificationAnswer::Kind::Closed, -1, {}});
            }
        }

        library.error_free(&error);
    }

    void finish(std::uint32_t server, NotificationAnswer given)
    {
        const auto found = shown.find(server);

        if (found == shown.end()) {
            return;
        }

        const std::uint64_t id = found->second;
        shown.erase(found);
        ours.erase(id);
        answered(id, std::move(given));
    }

    void show(std::uint64_t id, const NotificationRequest& request)
    {
        dbus::Connection* bus = connect();

        if (bus == nullptr) {
            answered(id, {NotificationAnswer::Kind::Failed, -1, failure});
            return;
        }

        dbus::Message* message =
            library.message_new_method_call(NotificationsName, NotificationsPath, NotificationsName, "Notify");
        dbus::MessageIter arguments{};
        library.message_iter_init_append(message, &arguments);
        const std::string name = applicationName();
        const std::string icon = request.icon;
        const std::string body = escaped(request.body);
        const char* strings[] = {name.c_str()};
        std::uint32_t replaces = 0;
        library.message_iter_append_basic(&arguments, dbus::TypeString, &strings[0]);
        library.message_iter_append_basic(&arguments, dbus::TypeUint32, &replaces);

        for (const std::string* value : {&icon, &request.title, &body}) {
            const char* bytes = value->c_str();
            library.message_iter_append_basic(&arguments, dbus::TypeString, &bytes);
        }

        // The actions: a key and its label each; "default" is a click on the notification itself.
        dbus::MessageIter actions{};
        library.message_iter_open_container(&arguments, dbus::TypeArray, "s", &actions);
        std::vector<std::string> pairs = {"default", ""};

        for (std::size_t index = 0; index < request.actions.size(); ++index) {
            pairs.push_back(std::to_string(index));
            pairs.push_back(request.actions[index]);
        }

        for (const std::string& value : pairs) {
            const char* bytes = value.c_str();
            library.message_iter_append_basic(&actions, dbus::TypeString, &bytes);
        }

        library.message_iter_close_container(&arguments, &actions);
        dbus::MessageIter hints{};
        library.message_iter_open_container(&arguments, dbus::TypeArray, "{sv}", &hints);
        library.message_iter_close_container(&arguments, &hints);
        const std::int32_t timeout = -1;
        library.message_iter_append_basic(&arguments, dbus::TypeInt32, &timeout);

        dbus::Error error{};
        library.error_init(&error);
        dbus::Message* reply = library.connection_send_with_reply_and_block(bus, message, 5000, &error);
        library.message_unref(message);
        std::uint32_t server = 0;

        if (reply == nullptr ||
            library.message_get_args(reply, &error, dbus::TypeUint32, &server, dbus::TypeInvalid) == 0) {
            const std::string reason =
                error.message != nullptr ? error.message : "the server of the notifications did not answer";
            library.error_free(&error);

            if (reply != nullptr) {
                library.message_unref(reply);
            }

            answered(id, {NotificationAnswer::Kind::Failed, -1, reason});
            return;
        }

        library.message_unref(reply);
        library.error_free(&error);
        shown[server] = id;
        ours[id] = server;
    }

    void close(std::uint64_t id)
    {
        const auto found = ours.find(id);

        if (found == ours.end() || connection == nullptr) {
            return;
        }

        const std::uint32_t server = found->second;
        shown.erase(server);
        ours.erase(found);
        dbus::Message* message = library.message_new_method_call(
            NotificationsName, NotificationsPath, NotificationsName, "CloseNotification");
        dbus::MessageIter arguments{};
        library.message_iter_init_append(message, &arguments);
        library.message_iter_append_basic(&arguments, dbus::TypeUint32, &server);
        library.connection_send(connection, message, nullptr);
        library.connection_flush(connection);
        library.message_unref(message);
    }

    // The signal of the Unity launcher API: the docks show the count on the icon of the application. The connection
    // stays open: when it closes, the docks forget the count.
    void badge(int count)
    {
        dbus::Connection* bus = connect();

        if (bus == nullptr) {
            return;
        }

        const std::string path = "/com/canonical/unity/launcherentry/" + std::to_string(getpid());
        dbus::Message* message =
            library.message_new_signal(path.c_str(), "com.canonical.Unity.LauncherEntry", "Update");
        dbus::MessageIter arguments{};
        library.message_iter_init_append(message, &arguments);
        const std::string uri = "application://" + applicationId() + ".desktop";
        const char* bytes = uri.c_str();
        library.message_iter_append_basic(&arguments, dbus::TypeString, &bytes);
        dbus::MessageIter properties{};
        library.message_iter_open_container(&arguments, dbus::TypeArray, "{sv}", &properties);
        const std::int64_t number = count;
        const dbus::Bool visible = count > 0 ? 1 : 0;
        const auto add = [&](const char* key, int type, const char* signature, const void* value) {
            dbus::MessageIter entry{};
            dbus::MessageIter variant{};
            library.message_iter_open_container(&properties, dbus::TypeDictEntry, nullptr, &entry);
            library.message_iter_append_basic(&entry, dbus::TypeString, &key);
            library.message_iter_open_container(&entry, dbus::TypeVariant, signature, &variant);
            library.message_iter_append_basic(&variant, type, value);
            library.message_iter_close_container(&entry, &variant);
            library.message_iter_close_container(&properties, &entry);
        };
        add("count", dbus::TypeInt64, "x", &number);
        add("count-visible", dbus::TypeBoolean, "b", &visible);
        library.message_iter_close_container(&arguments, &properties);
        library.connection_send(bus, message, nullptr);
        library.connection_flush(bus);
        library.message_unref(message);
    }
};

DesktopServices::DesktopServices(Answered answered) : m_impl(std::make_unique<Impl>())
{
    m_impl->answered = std::move(answered);
    m_impl->loaded = sessionBusExists() && m_impl->library.load();
}

DesktopServices::~DesktopServices()
{
    {
        const std::lock_guard lock(m_impl->mutex);
        m_impl->stopping = true;
    }
    m_impl->wake.notify_one();

    if (m_impl->thread.joinable()) {
        m_impl->thread.join();
    }

    if (m_impl->library.handle != nullptr) {
        dlclose(m_impl->library.handle);
    }
}

void DesktopServices::showNotification(std::uint64_t id, const NotificationRequest& request)
{
    m_impl->post([impl = m_impl.get(), id, request] { impl->show(id, request); });
}

void DesktopServices::closeNotification(std::uint64_t id)
{
    m_impl->post([impl = m_impl.get(), id] { impl->close(id); });
}

void DesktopServices::setBadge(int count, const std::vector<SDL_Window*>& /*windows*/)
{
    m_impl->post([impl = m_impl.get(), count] { impl->badge(count); });
}

#else

bool notificationsSupported()
{
    return false;
}

struct DesktopServices::Impl
{
    Answered answered;
};

DesktopServices::DesktopServices(Answered answered) : m_impl(std::make_unique<Impl>())
{
    m_impl->answered = std::move(answered);
}

DesktopServices::~DesktopServices() = default;

void DesktopServices::showNotification(std::uint64_t id, const NotificationRequest& /*request*/)
{
    m_impl->answered(id, {NotificationAnswer::Kind::Failed, -1, "this system has no notifications"});
}

void DesktopServices::closeNotification(std::uint64_t /*id*/)
{
}

void DesktopServices::setBadge(int /*count*/, const std::vector<SDL_Window*>& /*windows*/)
{
}

#endif

} // namespace ikizama::gui::platform

#endif
