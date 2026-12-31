// U27: the notifications and the badge on Windows (platform/desktop.h): the toasts of WinRT through C++/WinRT (in the
// Windows SDK), the overlay icons of the taskbar through ITaskbarList3.
#include "platform/desktop.h"

#if defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <shobjidl.h>

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

#pragma warning(push, 0)
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>
#pragma warning(pop)

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace ikizama::gui::platform {

namespace {

using namespace winrt::Windows::UI::Notifications;
using winrt::Windows::Data::Xml::Dom::XmlDocument;

std::wstring wide(const std::string& value)
{
    if (value.empty()) {
        return {};
    }

    const int size = MultiByteToWideChar(CP_UTF8, 0, value.data(), int(value.size()), nullptr, 0);
    std::wstring result(std::size_t(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), int(value.size()), result.data(), size);
    return result;
}

std::string narrow(std::wstring_view value)
{
    if (value.empty()) {
        return {};
    }

    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), nullptr, 0, nullptr, nullptr);
    std::string result(std::size_t(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring xml(const std::string& value)
{
    std::wstring result;

    for (const wchar_t c : wide(value)) {
        switch (c) {
            case L'&':
                result += L"&amp;";
                break;
            case L'<':
                result += L"&lt;";
                break;
            case L'>':
                result += L"&gt;";
                break;
            case L'"':
                result += L"&quot;";
                break;
            default:
                result += c;
        }
    }

    return result;
}

std::string applicationName()
{
    const char* name = SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_NAME_STRING);
    return name != nullptr && *name != '\0' ? name : "Ikizama";
}

// The AppUserModelID of the toasts: the identifier of SDL's metadata, else one made from the name of the application.
std::wstring applicationModelId()
{
    if (const char* identifier = SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING);
        identifier != nullptr && *identifier != '\0') {
        return wide(identifier);
    }

    std::string id = "Ikizama.Gui.";

    for (const char c : applicationName()) {
        const auto byte = static_cast<unsigned char>(c);
        id += (byte < 0x80 && (std::isalnum(byte) != 0)) ? c : '_';
    }

    return wide(id);
}

// An unpackaged application shows toasts once its AppUserModelID is registered with a name (no shortcut needed).
bool registerModelId(const std::wstring& id, std::string& error)
{
    const std::wstring key = L"Software\\Classes\\AppUserModelId\\" + id;
    HKEY handle = nullptr;

    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &handle, nullptr) !=
        ERROR_SUCCESS) {
        error = "cannot register the application for the notifications";
        return false;
    }

    const std::wstring name = wide(applicationName());
    RegSetValueExW(handle,
                   L"DisplayName",
                   0,
                   REG_SZ,
                   reinterpret_cast<const BYTE*>(name.c_str()),
                   DWORD((name.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(handle);
    return true;
}

// The digits of the badge, 3 × 5.
constexpr std::array<std::uint16_t, 11> Digits = {
    0b111'101'101'101'111, // 0
    0b010'110'010'010'111, // 1
    0b111'001'111'100'111, // 2
    0b111'001'111'001'111, // 3
    0b101'101'111'001'001, // 4
    0b111'100'111'001'111, // 5
    0b111'100'111'101'111, // 6
    0b111'001'010'010'010, // 7
    0b111'101'111'101'111, // 8
    0b111'101'111'001'111, // 9
    0b000'010'111'010'000, // +
};

// A red disc with the count in white, 32 × 32: the overlay of the icon of a window in the taskbar.
HICON badgeIcon(int count)
{
    constexpr int Size = 32;
    const std::string label = count > 99 ? "99+" : std::to_string(count);
    std::array<std::uint32_t, Size * Size> pixels{};

    for (int y = 0; y < Size; ++y) {
        for (int x = 0; x < Size; ++x) {
            const float dx = float(x) + 0.5f - Size / 2.0f;
            const float dy = float(y) + 0.5f - Size / 2.0f;
            const float coverage = std::clamp(Size / 2.0f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
            const auto alpha = std::uint32_t(coverage * 255.0f);
            // Premultiplied BGRA: #d32f2f.
            pixels[std::size_t(y * Size + x)] =
                (alpha << 24) | ((0xd3 * alpha / 255) << 16) | ((0x2f * alpha / 255) << 8) | (0x2f * alpha / 255);
        }
    }

    const int scale = label.size() == 1 ? 4 : label.size() == 2 ? 3 : 2;
    const int width = int(label.size()) * 3 * scale + (int(label.size()) - 1) * scale;
    int left = (Size - width) / 2;
    const int top = (Size - 5 * scale) / 2;

    for (const char c : label) {
        const std::uint16_t glyph = Digits[c == '+' ? 10 : std::size_t(c - '0')];

        for (int row = 0; row < 5; ++row) {
            for (int column = 0; column < 3; ++column) {
                if (((glyph >> ((4 - row) * 3 + (2 - column))) & 1) == 0) {
                    continue;
                }

                for (int y = 0; y < scale; ++y) {
                    for (int x = 0; x < scale; ++x) {
                        pixels[std::size_t((top + row * scale + y) * Size + left + column * scale + x)] = 0xffffffff;
                    }
                }
            }
        }

        left += 4 * scale;
    }

    BITMAPV5HEADER header{};
    header.bV5Size = sizeof(header);
    header.bV5Width = Size;
    header.bV5Height = -Size;
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = BI_BITFIELDS;
    header.bV5RedMask = 0x00ff0000;
    header.bV5GreenMask = 0x0000ff00;
    header.bV5BlueMask = 0x000000ff;
    header.bV5AlphaMask = 0xff000000;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP color =
        CreateDIBSection(screen, reinterpret_cast<const BITMAPINFO*>(&header), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);

    if (color == nullptr) {
        return nullptr;
    }

    std::memcpy(bits, pixels.data(), sizeof(pixels));
    HBITMAP mask = CreateBitmap(Size, Size, 1, 1, nullptr);
    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = mask;
    HICON icon = CreateIconIndirect(&info);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
}

} // namespace

bool notificationsSupported()
{
    return true;
}

// What the events of the toasts reach, on other threads: alive while one of them may still come, closed by the services.
struct ToastState
{
    std::mutex mutex;
    DesktopServices::Answered answered;
    bool open = true;
    std::map<std::uint64_t, ToastNotification> shown;

    // Once: answered with the first event of the toast (under the mutex: the services are not gone meanwhile).
    void finish(std::uint64_t id, NotificationAnswer given)
    {
        const std::lock_guard lock(mutex);

        if (open && shown.erase(id) > 0) {
            answered(id, std::move(given));
        }
    }
};

struct DesktopServices::Impl
{
    std::shared_ptr<ToastState> state = std::make_shared<ToastState>();
    bool comInitialized = false;
    bool registered = false;
    std::wstring modelId;
    ToastNotifier notifier{nullptr};
    ITaskbarList3* taskbar = nullptr;
    HICON badge = nullptr;

    void fail(std::uint64_t id, std::string error)
    {
        const std::lock_guard lock(state->mutex);
        state->shown.erase(id);
        state->answered(id, {NotificationAnswer::Kind::Failed, -1, std::move(error)});
    }
};

DesktopServices::DesktopServices(Answered answered) : m_impl(std::make_unique<Impl>())
{
    m_impl->state->answered = std::move(answered);
    // SDL may have initialized COM on the main thread already (S_FALSE): balanced either way.
    const HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    m_impl->comInitialized = SUCCEEDED(result);
}

DesktopServices::~DesktopServices()
{
    {
        // The toasts hold the state through their handlers: emptied, nothing holds them.
        const std::lock_guard lock(m_impl->state->mutex);
        m_impl->state->open = false;
        m_impl->state->shown.clear();
    }
    m_impl->notifier = nullptr;

    if (m_impl->taskbar != nullptr) {
        m_impl->taskbar->Release();
    }

    if (m_impl->badge != nullptr) {
        DestroyIcon(m_impl->badge);
    }

    if (m_impl->comInitialized) {
        CoUninitialize();
    }
}

void DesktopServices::showNotification(std::uint64_t id, const NotificationRequest& request)
{
    Impl& impl = *m_impl;

    try {
        if (!impl.registered) {
            std::string error;
            impl.modelId = applicationModelId();

            if (!registerModelId(impl.modelId, error)) {
                impl.fail(id, error);
                return;
            }

            impl.notifier = ToastNotificationManager::CreateToastNotifier(impl.modelId);
            impl.registered = true;
        }

        std::wstring text = L"<toast launch=\"default\"><visual><binding template=\"ToastGeneric\"><text>" +
                            xml(request.title) + L"</text>";

        if (!request.body.empty()) {
            text += L"<text>" + xml(request.body) + L"</text>";
        }

        if (!request.icon.empty()) {
            std::error_code error;
            const auto path = std::filesystem::absolute(
                std::filesystem::path(std::u8string(request.icon.begin(), request.icon.end())), error);

            if (!error) {
                text += L"<image placement=\"appLogoOverride\" src=\"file:///" + xml(narrow(path.generic_wstring())) +
                        L"\"/>";
            }
        }

        text += L"</binding></visual>";

        if (!request.actions.empty()) {
            text += L"<actions>";

            for (std::size_t index = 0; index < request.actions.size(); ++index) {
                text += L"<action content=\"" + xml(request.actions[index]) + L"\" arguments=\"" +
                        std::to_wstring(index) + L"\" activationType=\"foreground\"/>";
            }

            text += L"</actions>";
        }

        text += L"</toast>";
        XmlDocument document;
        document.LoadXml(text);
        ToastNotification toast(document);
        toast.Tag(std::to_wstring(id));
        const std::weak_ptr<ToastState> owner = impl.state;
        toast.Activated([owner, id](const ToastNotification&, const winrt::Windows::Foundation::IInspectable& value) {
            NotificationAnswer given{NotificationAnswer::Kind::Clicked, -1, {}};

            if (const auto arguments = value.try_as<ToastActivatedEventArgs>()) {
                const std::string which = narrow(arguments.Arguments());

                if (which != "default" && !which.empty()) {
                    given.kind = NotificationAnswer::Kind::Action;
                    given.action = std::stoi(which);
                }
            }

            if (const auto state = owner.lock()) {
                state->finish(id, std::move(given));
            }
        });
        toast.Dismissed([owner, id](const ToastNotification&, const ToastDismissedEventArgs&) {
            if (const auto state = owner.lock()) {
                state->finish(id, {NotificationAnswer::Kind::Closed, -1, {}});
            }
        });
        toast.Failed([owner, id](const ToastNotification&, const ToastFailedEventArgs& failed) {
            if (const auto state = owner.lock()) {
                state->finish(id,
                              {NotificationAnswer::Kind::Failed,
                               -1,
                               "the toast failed (" + std::to_string(std::uint32_t(failed.ErrorCode().value)) + ")"});
            }
        });
        {
            const std::lock_guard lock(impl.state->mutex);
            impl.state->shown.emplace(id, toast);
        }
        impl.notifier.Show(toast);
    } catch (const winrt::hresult_error& error) {
        impl.fail(id, narrow(error.message()));
    }
}

void DesktopServices::closeNotification(std::uint64_t id)
{
    ToastNotification toast{nullptr};
    {
        const std::lock_guard lock(m_impl->state->mutex);
        const auto found = m_impl->state->shown.find(id);

        if (found == m_impl->state->shown.end()) {
            return;
        }

        toast = found->second;
        m_impl->state->shown.erase(found);
    }

    try {
        m_impl->notifier.Hide(toast);
    } catch (const winrt::hresult_error&) {
        // Gone already.
    }
}

void DesktopServices::setBadge(int count, const std::vector<SDL_Window*>& windows)
{
    Impl& impl = *m_impl;

    if (impl.taskbar == nullptr) {
        if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&impl.taskbar))) ||
            FAILED(impl.taskbar->HrInit())) {
            if (impl.taskbar != nullptr) {
                impl.taskbar->Release();
                impl.taskbar = nullptr;
            }

            return;
        }
    }

    HICON icon = count > 0 ? badgeIcon(count) : nullptr;
    const std::wstring description = count > 0 ? std::to_wstring(count) : std::wstring();

    for (SDL_Window* window : windows) {
        auto* handle = static_cast<HWND>(
            SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));

        if (handle != nullptr) {
            impl.taskbar->SetOverlayIcon(handle, icon, description.c_str());
        }
    }

    if (impl.badge != nullptr) {
        DestroyIcon(impl.badge);
    }

    impl.badge = icon;
}

} // namespace ikizama::gui::platform

#endif
