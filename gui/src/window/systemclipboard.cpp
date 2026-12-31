#include "window/systemclipboard.h"

#include <SDL3/SDL_clipboard.h>

#include <memory>
#include <utility>

namespace ikizama::gui {

namespace {

// U26: the data given to the clipboard of the system, until it is replaced (SDL calls the cleanup then).
struct OfferedClipboard
{
    MimeData data;
    std::vector<std::string> types;
};

const void* SDLCALL offeredClipboardData(void* userdata, const char* type, size_t* size)
{
    const auto* offered = static_cast<const OfferedClipboard*>(userdata);
    const std::string* bytes = offered->data.get(type);
    *size = bytes != nullptr ? bytes->size() : 0;
    return bytes != nullptr ? bytes->data() : nullptr;
}

void SDLCALL releaseOfferedClipboard(void* userdata)
{
    delete static_cast<OfferedClipboard*>(userdata);
}

} // namespace

bool setSystemClipboard(ClipboardKind kind, MimeData data)
{
    if (kind == ClipboardKind::Primary) {
        return SDL_SetPrimarySelectionText(data.text().value_or("").c_str());
    }

    if (data.empty()) {
        return SDL_ClearClipboardData();
    }

    auto offered = std::make_unique<OfferedClipboard>();

    for (const std::string& format : data.formats()) {
        if (MimeData::isText(format)) {
            // Every name that the other applications ask the text by.
            for (const std::string& alias : MimeData::textAliases()) {
                offered->types.push_back(alias);
            }
        }
        else {
            offered->types.push_back(format);
        }
    }

    offered->data = std::move(data);
    std::vector<const char*> types;
    types.reserve(offered->types.size());

    for (const std::string& type : offered->types) {
        types.push_back(type.c_str());
    }

    OfferedClipboard* userdata = offered.release();
    return SDL_SetClipboardData(offeredClipboardData, releaseOfferedClipboard, userdata, types.data(), types.size());
}

MimeData readSystemClipboard(ClipboardKind kind, const std::vector<std::string>& formats)
{
    MimeData data;

    if (kind == ClipboardKind::Primary) {
        char* text = SDL_GetPrimarySelectionText();

        if (text != nullptr && *text != '\0') {
            data.setText(text);
        }

        SDL_free(text);
        return data;
    }

    std::vector<std::string> asked = formats;

    if (asked.empty()) {
        std::size_t count = 0;

        if (char** types = SDL_GetClipboardMimeTypes(&count); types != nullptr) {
            for (std::size_t index = 0; index < count; ++index) {
                asked.emplace_back(types[index]);
            }

            SDL_free(static_cast<void*>(types));
        }

        if (asked.empty() && SDL_HasClipboardText()) {
            asked.emplace_back(formats::Text);
        }
    }

    for (const std::string& format : asked) {
        if (data.has(format)) {
            continue;
        }

        if (MimeData::isText(format)) {
            char* text = SDL_GetClipboardText();

            if (text != nullptr && *text != '\0') {
                data.setText(text);
            }

            SDL_free(text);
            continue;
        }

        std::size_t size = 0;

        if (void* bytes = SDL_GetClipboardData(format.c_str(), &size); bytes != nullptr) {
            data.set(format, std::string(static_cast<const char*>(bytes), size));
            SDL_free(bytes);
        }
    }

    return data;
}

} // namespace ikizama::gui
