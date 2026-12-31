#pragma once

// U27 (moved here by U28): libdbus-1 loaded at run time (dlopen, as SDL does: no headers, no link): its types as its ABI
// has them, its functions as pointers of ours. Linux only: the notifications and the badge (platform/desktop.cpp), the
// settings of the desktop (platform/preferences.cpp).
#if defined(__unix__) && !defined(__APPLE__)
#include <dlfcn.h>

#include <cstdint>

namespace ikizama::gui::platform {

namespace dbus {

using Bool = std::uint32_t;

struct Error
{
    const char* name;
    const char* message;
    unsigned int dummy1 : 1;
    unsigned int dummy2 : 1;
    unsigned int dummy3 : 1;
    unsigned int dummy4 : 1;
    unsigned int dummy5 : 1;
    void* padding1;
};

struct MessageIter
{
    void* dummy1;
    void* dummy2;
    std::uint32_t dummy3;
    int dummy4;
    int dummy5;
    int dummy6;
    int dummy7;
    int dummy8;
    int dummy9;
    int dummy10;
    int dummy11;
    int pad1;
    void* pad2;
    void* pad3;
};

struct Connection;
struct Message;

constexpr int TypeInvalid = 0;
constexpr int TypeString = 's';
constexpr int TypeUint32 = 'u';
constexpr int TypeInt32 = 'i';
constexpr int TypeInt64 = 'x';
constexpr int TypeBoolean = 'b';
constexpr int TypeDouble = 'd';
constexpr int TypeArray = 'a';
constexpr int TypeVariant = 'v';
constexpr int TypeDictEntry = 'e';
constexpr int BusSession = 0;

struct Library
{
    void* handle = nullptr;
    void (*error_init)(Error*) = nullptr;
    void (*error_free)(Error*) = nullptr;
    Bool (*error_is_set)(const Error*) = nullptr;
    Bool (*threads_init_default)() = nullptr;
    Connection* (*bus_get_private)(int, Error*) = nullptr;
    void (*bus_add_match)(Connection*, const char*, Error*) = nullptr;
    void (*connection_set_exit_on_disconnect)(Connection*, Bool) = nullptr;
    void (*connection_close)(Connection*) = nullptr;
    void (*connection_unref)(Connection*) = nullptr;
    Bool (*connection_send)(Connection*, Message*, std::uint32_t*) = nullptr;
    void (*connection_flush)(Connection*) = nullptr;
    Message* (*connection_send_with_reply_and_block)(Connection*, Message*, int, Error*) = nullptr;
    Bool (*connection_read_write)(Connection*, int) = nullptr;
    Message* (*connection_pop_message)(Connection*) = nullptr;
    Message* (*message_new_method_call)(const char*, const char*, const char*, const char*) = nullptr;
    Message* (*message_new_signal)(const char*, const char*, const char*) = nullptr;
    void (*message_unref)(Message*) = nullptr;
    Bool (*message_is_signal)(Message*, const char*, const char*) = nullptr;
    Bool (*message_get_args)(Message*, Error*, int, ...) = nullptr;
    void (*message_iter_init_append)(Message*, MessageIter*) = nullptr;
    Bool (*message_iter_append_basic)(MessageIter*, int, const void*) = nullptr;
    Bool (*message_iter_open_container)(MessageIter*, int, const char*, MessageIter*) = nullptr;
    Bool (*message_iter_close_container)(MessageIter*, MessageIter*) = nullptr;
    // U28: to read the replies.
    Bool (*message_iter_init)(Message*, MessageIter*) = nullptr;
    int (*message_iter_get_arg_type)(MessageIter*) = nullptr;
    void (*message_iter_recurse)(MessageIter*, MessageIter*) = nullptr;
    void (*message_iter_get_basic)(MessageIter*, void*) = nullptr;

    template <typename T>
    bool find(T& function, const char* name)
    {
        function = reinterpret_cast<T>(dlsym(handle, name));
        return function != nullptr;
    }

    bool load()
    {
        handle = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);

        if (handle == nullptr) {
            return false;
        }

        const bool found =
            find(error_init, "dbus_error_init") && find(error_free, "dbus_error_free") &&
            find(error_is_set, "dbus_error_is_set") && find(threads_init_default, "dbus_threads_init_default") &&
            find(bus_get_private, "dbus_bus_get_private") && find(bus_add_match, "dbus_bus_add_match") &&
            find(connection_set_exit_on_disconnect, "dbus_connection_set_exit_on_disconnect") &&
            find(connection_close, "dbus_connection_close") && find(connection_unref, "dbus_connection_unref") &&
            find(connection_send, "dbus_connection_send") && find(connection_flush, "dbus_connection_flush") &&
            find(connection_send_with_reply_and_block, "dbus_connection_send_with_reply_and_block") &&
            find(connection_read_write, "dbus_connection_read_write") &&
            find(connection_pop_message, "dbus_connection_pop_message") &&
            find(message_new_method_call, "dbus_message_new_method_call") &&
            find(message_new_signal, "dbus_message_new_signal") && find(message_unref, "dbus_message_unref") &&
            find(message_is_signal, "dbus_message_is_signal") && find(message_get_args, "dbus_message_get_args") &&
            find(message_iter_init_append, "dbus_message_iter_init_append") &&
            find(message_iter_append_basic, "dbus_message_iter_append_basic") &&
            find(message_iter_open_container, "dbus_message_iter_open_container") &&
            find(message_iter_close_container, "dbus_message_iter_close_container") &&
            find(message_iter_init, "dbus_message_iter_init") &&
            find(message_iter_get_arg_type, "dbus_message_iter_get_arg_type") &&
            find(message_iter_recurse, "dbus_message_iter_recurse") &&
            find(message_iter_get_basic, "dbus_message_iter_get_basic");

        if (!found) {
            dlclose(handle);
            handle = nullptr;
        }

        return found;
    }
};

} // namespace dbus

} // namespace ikizama::gui::platform
#endif
