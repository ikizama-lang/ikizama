#include "render/readback.h"

#include <cstring>

namespace ikizama::gui {

Image readTexture(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, SDL_GPUTexture* texture, int width, int height)
{
    if (commands == nullptr) {
        commands = SDL_AcquireGPUCommandBuffer(device);

        if (commands == nullptr) {
            return {};
        }
    }

    const Uint32 size = Uint32(width) * Uint32(height) * 4;
    SDL_GPUTransferBufferCreateInfo bufferInfo{};
    bufferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    bufferInfo.size = size;
    SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(device, &bufferInfo);

    if (buffer == nullptr) {
        SDL_CancelGPUCommandBuffer(commands);
        return {};
    }

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion region{};
    region.texture = texture;
    region.w = Uint32(width);
    region.h = Uint32(height);
    region.d = 1;
    SDL_GPUTextureTransferInfo destination{};
    destination.transfer_buffer = buffer;
    SDL_DownloadFromGPUTexture(copy, &region, &destination);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);

    if (fence == nullptr) {
        SDL_ReleaseGPUTransferBuffer(device, buffer);
        return {};
    }

    SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);
    Image image{width, height, std::vector<std::uint8_t>(size)};

    if (const void* mapped = SDL_MapGPUTransferBuffer(device, buffer, false); mapped != nullptr) {
        std::memcpy(image.pixels.data(), mapped, size);
        SDL_UnmapGPUTransferBuffer(device, buffer);
    }
    else {
        image = {};
    }

    SDL_ReleaseGPUTransferBuffer(device, buffer);
    return image;
}

} // namespace ikizama::gui
