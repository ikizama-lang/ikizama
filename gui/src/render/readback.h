#pragma once

// U02: the pixels of a texture of the GPU, read back (screenshots, tests).
#include "render/image.h"

#include <SDL3/SDL_gpu.h>

namespace ikizama::gui {

// Copies the texture (R8G8B8A8, width × height pixels) into memory: the commands given (nullptr: new ones) end with
// the copy, are submitted and waited for. An empty image on failure (SDL_GetError() tells why).
[[nodiscard]] Image readTexture(
    SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, SDL_GPUTexture* texture, int width, int height);

} // namespace ikizama::gui
