#include "render/gpu.h"

#include "render/shaders.h"

#include "ikizama/core/common/json.h"

#include <SDL3/SDL_error.h>

namespace ikizama::gui::gpu {

namespace json = ikizama::core::common::json;

SDL_GPUShader* createShader(SDL_GPUDevice* device, std::string_view name, SDL_GPUShaderStage stage, std::string& error)
{
    const shaders::EmbeddedShader* shader = shaders::find(name);

    if (shader == nullptr) {
        error = "missing shader " + std::string(name);
        return nullptr;
    }

    json::Value reflection;

    try {
        reflection = json::parse(shader->reflection);
    } catch (const json::ParseError& parseError) {
        error = "invalid reflection of the shader " + std::string(name) + ": " + parseError.what();
        return nullptr;
    }

    SDL_GPUShaderCreateInfo info{};
    info.stage = stage;
    info.num_samplers = static_cast<Uint32>(reflection["samplers"].asInteger());
    info.num_storage_textures = static_cast<Uint32>(reflection["storage_textures"].asInteger());
    info.num_storage_buffers = static_cast<Uint32>(reflection["storage_buffers"].asInteger());
    info.num_uniform_buffers = static_cast<Uint32>(reflection["uniform_buffers"].asInteger());

    const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);

    if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) != 0) {
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
        info.code = shader->spirv.data;
        info.code_size = shader->spirv.size;
        info.entrypoint = "main";
    }
    else if ((formats & SDL_GPU_SHADERFORMAT_DXIL) != 0) {
        info.format = SDL_GPU_SHADERFORMAT_DXIL;
        info.code = shader->dxil.data;
        info.code_size = shader->dxil.size;
        info.entrypoint = "main";
    }
    else if ((formats & SDL_GPU_SHADERFORMAT_MSL) != 0) {
        info.format = SDL_GPU_SHADERFORMAT_MSL;
        info.code = shader->msl.data;
        info.code_size = shader->msl.size;
        info.entrypoint = "main0";
    }
    else {
        error = "the GPU device takes no shader format of the library";
        return nullptr;
    }

    SDL_GPUShader* result = SDL_CreateGPUShader(device, &info);

    if (result == nullptr) {
        error = "cannot create the shader " + std::string(name) + ": " + SDL_GetError();
    }

    return result;
}

SDL_GPUColorTargetBlendState premultipliedBlend()
{
    SDL_GPUColorTargetBlendState blend{};
    blend.enable_blend = true;
    blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
    blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    return blend;
}

} // namespace ikizama::gui::gpu
