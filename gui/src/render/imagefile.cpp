#include "render/imagefile.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_surface.h>
#include <SDL3_image/SDL_image.h>

#include <cstddef>
#include <cstring>

namespace ikizama::gui {

bool writePng(const Image& image, const std::string& path, std::string& error)
{
    if (image.empty()) {
        error = "the image is empty";
        return false;
    }

    SDL_Surface* surface = SDL_CreateSurfaceFrom(image.width,
                                                 image.height,
                                                 SDL_PIXELFORMAT_ABGR8888,
                                                 const_cast<std::uint8_t*>(image.pixels.data()),
                                                 image.width * 4);
    if (surface == nullptr) {
        error = SDL_GetError();
        return false;
    }

    const bool saved = IMG_SavePNG(surface, path.c_str());

    if (!saved) {
        error = SDL_GetError();
    }

    SDL_DestroySurface(surface);
    return saved;
}

std::optional<std::vector<std::uint8_t>> encodePng(const Image& image, std::string& error)
{
    if (image.empty()) {
        error = "the image is empty";
        return std::nullopt;
    }

    SDL_Surface* surface = SDL_CreateSurfaceFrom(image.width,
                                                 image.height,
                                                 SDL_PIXELFORMAT_ABGR8888,
                                                 const_cast<std::uint8_t*>(image.pixels.data()),
                                                 image.width * 4);
    SDL_IOStream* stream = surface != nullptr ? SDL_IOFromDynamicMem() : nullptr;
    std::optional<std::vector<std::uint8_t>> bytes;

    if (stream != nullptr && IMG_SavePNG_IO(surface, stream, false)) {
        const Sint64 size = SDL_TellIO(stream);
        const auto* data = static_cast<const std::uint8_t*>(
            SDL_GetPointerProperty(SDL_GetIOProperties(stream), SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, nullptr));
        if (data != nullptr && size > 0) {
            bytes.emplace(data, data + size);
        }
    }

    if (!bytes) {
        error = SDL_GetError();
    }

    if (stream != nullptr) {
        SDL_CloseIO(stream);
    }

    if (surface != nullptr) {
        SDL_DestroySurface(surface);
    }

    return bytes;
}

std::optional<Image> readPng(const std::string& path, std::string& error)
{
    SDL_Surface* loaded = IMG_Load(path.c_str());
    SDL_Surface* surface = loaded != nullptr ? SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ABGR8888) : nullptr;

    if (loaded != nullptr) {
        SDL_DestroySurface(loaded);
    }

    if (surface == nullptr) {
        error = SDL_GetError();
        return std::nullopt;
    }

    const std::size_t row = std::size_t(surface->w) * 4;
    Image image{surface->w, surface->h, std::vector<std::uint8_t>(row * std::size_t(surface->h))};

    for (int y = 0; y < surface->h; ++y) {
        std::memcpy(image.pixels.data() + std::size_t(y) * row,
                    static_cast<const std::uint8_t*>(surface->pixels) + std::size_t(y) * std::size_t(surface->pitch),
                    row);
    }

    SDL_DestroySurface(surface);
    return image;
}

} // namespace ikizama::gui
