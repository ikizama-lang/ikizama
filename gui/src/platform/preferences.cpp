#include "platform/preferences.h"

#include "platform/motion.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
#else
#include "platform/dbus.h"

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <system_error>
#include <variant>
#endif

#include <algorithm>

namespace ikizama::gui::platform {

namespace {

#if defined(__unix__) && !defined(__APPLE__)

// A value of the settings portal (xdg-desktop-portal), which the desktops fill from their own settings.
using Setting = std::variant<std::monostate, bool, std::uint32_t, double>;

class Portal
{
public:
    Portal()
    {
        const char* address = std::getenv("DBUS_SESSION_BUS_ADDRESS");
        const char* runtime = std::getenv("XDG_RUNTIME_DIR");
        std::error_code error;
        const bool bus = (address != nullptr && *address != '\0') ||
                         (runtime != nullptr && std::filesystem::exists(std::filesystem::path(runtime) / "bus", error));

        if (!bus || !m_library.load()) {
            return;
        }

        dbus::Error failure;
        m_library.error_init(&failure);
        m_connection = m_library.bus_get_private(dbus::BusSession, &failure);

        if (m_library.error_is_set(&failure)) {
            m_library.error_free(&failure);
            m_connection = nullptr;
            return;
        }

        m_library.connection_set_exit_on_disconnect(m_connection, 0);
    }

    ~Portal()
    {
        if (m_connection != nullptr) {
            m_library.connection_close(m_connection);
            m_library.connection_unref(m_connection);
        }

        if (m_library.handle != nullptr) {
            dlclose(m_library.handle);
        }
    }

    Portal(const Portal&) = delete;
    Portal& operator=(const Portal&) = delete;

    Setting read(const char* space, const char* key)
    {
        if (m_connection == nullptr) {
            return {};
        }

        dbus::Message* call = m_library.message_new_method_call("org.freedesktop.portal.Desktop",
                                                                "/org/freedesktop/portal/desktop",
                                                                "org.freedesktop.portal.Settings",
                                                                "ReadOne");
        if (call == nullptr) {
            return {};
        }

        dbus::MessageIter arguments;
        m_library.message_iter_init_append(call, &arguments);
        m_library.message_iter_append_basic(&arguments, dbus::TypeString, &space);
        m_library.message_iter_append_basic(&arguments, dbus::TypeString, &key);
        dbus::Error failure;
        m_library.error_init(&failure);
        // Not longer than this at the start of an application (a portal that does not answer).
        constexpr int Timeout = 250;
        dbus::Message* reply = m_library.connection_send_with_reply_and_block(m_connection, call, Timeout, &failure);
        m_library.message_unref(call);

        if (reply == nullptr || m_library.error_is_set(&failure)) {
            m_library.error_free(&failure);
            return {};
        }

        Setting result;
        dbus::MessageIter iterator;

        if (m_library.message_iter_init(reply, &iterator) &&
            m_library.message_iter_get_arg_type(&iterator) == dbus::TypeVariant) {
            dbus::MessageIter inside;
            m_library.message_iter_recurse(&iterator, &inside);

            // An older portal answers Read with a variant in a variant.
            if (m_library.message_iter_get_arg_type(&inside) == dbus::TypeVariant) {
                dbus::MessageIter deeper;
                m_library.message_iter_recurse(&inside, &deeper);
                inside = deeper;
            }

            switch (m_library.message_iter_get_arg_type(&inside)) {
                case dbus::TypeBoolean: {
                    dbus::Bool value = 0;
                    m_library.message_iter_get_basic(&inside, &value);
                    result = value != 0;
                    break;
                }
                case dbus::TypeUint32: {
                    std::uint32_t value = 0;
                    m_library.message_iter_get_basic(&inside, &value);
                    result = value;
                    break;
                }
                case dbus::TypeDouble: {
                    double value = 0;
                    m_library.message_iter_get_basic(&inside, &value);
                    result = value;
                    break;
                }
                default:
                    break;
            }
        }

        m_library.message_unref(reply);
        return result;
    }

private:
    dbus::Library m_library;
    dbus::Connection* m_connection = nullptr;
};

#endif

} // namespace

SystemPreferences readSystemPreferences()
{
    SystemPreferences preferences;
#if defined(_WIN32)
    HIGHCONTRASTW contrast{};
    contrast.cbSize = UINT(sizeof contrast);

    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, UINT(sizeof contrast), &contrast, 0) != 0) {
        preferences.highContrast = (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    }

    // The "Text size" of the settings of accessibility, in percent (100–225): what UISettings::TextScaleFactor() reads,
    // without the COM of WinRT on the main thread.
    DWORD percent = 0;
    DWORD size = DWORD(sizeof percent);

    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Accessibility",
                     L"TextScaleFactor",
                     RRF_RT_REG_DWORD,
                     nullptr,
                     &percent,
                     &size) == ERROR_SUCCESS &&
        percent > 0) {
        preferences.textScale = float(percent) / 100;
    }

    preferences.reducedMotion = systemReducesMotion();
#elif defined(__APPLE__)
    // [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldIncreaseContrast], through the runtime of Objective-C.
    if (Class workspaceClass = objc_getClass("NSWorkspace"); workspaceClass != nullptr) {
        using GetObject = id (*)(id, SEL);
        using GetFlag = BOOL (*)(id, SEL);
        id workspace = reinterpret_cast<GetObject>(objc_msgSend)(reinterpret_cast<id>(workspaceClass),
                                                                 sel_registerName("sharedWorkspace"));
        SEL increase = sel_registerName("accessibilityDisplayShouldIncreaseContrast");

        if (workspace != nullptr && class_respondsToSelector(object_getClass(workspace), increase)) {
            preferences.highContrast = reinterpret_cast<GetFlag>(objc_msgSend)(workspace, increase) != NO;
        }
    }

    preferences.reducedMotion = systemReducesMotion();
#else
    Portal portal;

    if (const Setting contrast = portal.read("org.freedesktop.appearance", "contrast");
        std::holds_alternative<std::uint32_t>(contrast)) {
        preferences.highContrast = std::get<std::uint32_t>(contrast) == 1;
    }
    else if (const Setting high = portal.read("org.gnome.desktop.a11y.interface", "high-contrast");
             std::holds_alternative<bool>(high)) {
        preferences.highContrast = std::get<bool>(high);
    }

    if (const Setting scale = portal.read("org.gnome.desktop.interface", "text-scaling-factor");
        std::holds_alternative<double>(scale)) {
        preferences.textScale = float(std::get<double>(scale));
    }

    if (const Setting animations = portal.read("org.gnome.desktop.interface", "enable-animations");
        std::holds_alternative<bool>(animations)) {
        preferences.reducedMotion = !std::get<bool>(animations);
    }
#endif
    // A scale nobody would ask for is a mistake of the system.
    preferences.textScale = std::clamp(preferences.textScale, 0.5f, 4.0f);
    return preferences;
}

} // namespace ikizama::gui::platform
