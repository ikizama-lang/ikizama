#pragma once

// U03: helpers of SDL_GPU.
#include <SDL3/SDL_gpu.h>

#include <string>
#include <string_view>

namespace ikizama::gui::gpu {

// The shader formats the library has (the device must take one of them).
inline constexpr SDL_GPUShaderFormat ShaderFormats =
    SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_MSL;

// The embedded shader <name> (e.g. "box.vert") in the format the device takes; nullptr on failure (error set).
[[nodiscard]] SDL_GPUShader* createShader(SDL_GPUDevice* device,
                                          std::string_view name,
                                          SDL_GPUShaderStage stage,
                                          std::string& error);

// Premultiplied alpha: source + destination × (1 − source alpha).
[[nodiscard]] SDL_GPUColorTargetBlendState premultipliedBlend();

} // namespace ikizama::gui::gpu
