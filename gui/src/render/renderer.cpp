#include "render/renderer.h"

#include "render/gpu.h"
#include "render/gpusurface.h"

#include <SDL3/SDL_error.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <span>

namespace ikizama::gui {

namespace {

constexpr std::uint32_t MinimumInstances = 256;
constexpr std::uint32_t MinimumStops = 64;
// The offsets of the texture data in the transfer buffer (D3D12 wants 512).
constexpr std::uint32_t TextureAlignment = 512;

std::uint32_t aligned(std::uint32_t value, std::uint32_t alignment)
{
    return (value + alignment - 1) / alignment * alignment;
}

// U05: the offscreen targets.
constexpr SDL_GPUTextureFormat OffscreenFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
// The offscreen textures not used by the last frames are released.
constexpr std::uint64_t KeepTargets = 60;

SDL_GPUTexture* createTexture(SDL_GPUDevice* device,
                              int width,
                              int height,
                              SDL_GPUTextureUsageFlags usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
                              int levels = 1)
{
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = usage;
    info.width = Uint32(width);
    info.height = Uint32(height);
    info.layer_count_or_depth = 1;
    info.num_levels = Uint32(levels);
    return SDL_CreateGPUTexture(device, &info);
}

int mipLevels(int width, int height)
{
    int levels = 1;

    for (int side = std::max(width, height); side > 1; side /= 2) {
        ++levels;
    }

    return levels;
}

// The capacity, doubled until it holds the count.
std::uint32_t grown(std::uint32_t capacity, std::uint32_t count, std::uint32_t minimum)
{
    capacity = std::max(capacity, minimum);

    while (capacity < count) {
        capacity *= 2;
    }

    return capacity;
}

SDL_GPUBuffer* createBuffer(SDL_GPUDevice* device, SDL_GPUBufferUsageFlags usage, std::uint32_t size)
{
    SDL_GPUBufferCreateInfo info{};
    info.usage = usage;
    info.size = size;
    return SDL_CreateGPUBuffer(device, &info);
}

} // namespace

RenderSurface::~RenderSurface()
{
    if (m_stencil != nullptr) {
        SDL_ReleaseGPUTexture(m_device, m_stencil);
    }
}

std::unique_ptr<Renderer> Renderer::create(SDL_GPUDevice* device, std::string& error)
{
    std::unique_ptr<Renderer> renderer(new Renderer(device));

    if (!renderer->initialize(error)) {
        return nullptr;
    }

    return renderer;
}

Renderer::Renderer(SDL_GPUDevice* device) : m_device(device)
{
}

Renderer::~Renderer()
{
    for (std::size_t i = m_surfaces.size(); i-- > 0;) {
        releaseSurface(i);
    }

    for (const PipelineEntry& entry : m_pipelines) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, entry.pipeline);
    }

    SDL_ReleaseGPUShader(m_device, m_vertexShader);
    SDL_ReleaseGPUShader(m_device, m_fragmentShader);
    SDL_ReleaseGPUBuffer(m_device, m_instances);
    SDL_ReleaseGPUBuffer(m_device, m_stops);
    SDL_ReleaseGPUTransferBuffer(m_device, m_transfer);

    for (SDL_GPUTexture* texture : m_pageTextures) {
        SDL_ReleaseGPUTexture(m_device, texture);
    }

    for (SDL_GPUTexture* texture : m_slotTextures) {
        if (texture != nullptr) {
            SDL_ReleaseGPUTexture(m_device, texture);
        }
    }

    for (const Pooled& pooled : m_pool) {
        SDL_ReleaseGPUTexture(m_device, pooled.color);

        if (pooled.stencil != nullptr) {
            SDL_ReleaseGPUTexture(m_device, pooled.stencil);
        }
    }

    if (m_effectPipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_effectPipeline);
    }

    SDL_ReleaseGPUShader(m_device, m_effectVertexShader);
    SDL_ReleaseGPUShader(m_device, m_effectFragmentShader);
    SDL_ReleaseGPUTexture(m_device, m_blank);

    for (SDL_GPUSampler* sampler : m_samplers) {
        SDL_ReleaseGPUSampler(m_device, sampler);
    }
}

bool Renderer::initialize(std::string& error)
{
    m_vertexShader = gpu::createShader(m_device, "box.vert", SDL_GPU_SHADERSTAGE_VERTEX, error);

    if (m_vertexShader == nullptr) {
        return false;
    }

    m_fragmentShader = gpu::createShader(m_device, "box.frag", SDL_GPU_SHADERSTAGE_FRAGMENT, error);

    if (m_fragmentShader == nullptr) {
        return false;
    }

    // Without a stencil format the clips that need it clip to their bounding box.
    for (const SDL_GPUTextureFormat format :
         {SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT, SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT}) {
        if (SDL_GPUTextureSupportsFormat(
                m_device, format, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
            m_stencilFormat = format;
            break;
        }
    }

    // The stops are bound even when no gradient is drawn.
    m_stopCapacity = MinimumStops;
    m_stops = createBuffer(m_device, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, m_stopCapacity * sizeof(GpuStop));

    if (m_stops == nullptr) {
        error = std::string("cannot create the buffer of the gradients: ") + SDL_GetError();
        return false;
    }

    // U04: the glyphs: bilinear, clamped (a page has empty pixels around every glyph). U05: the images, filtered
    // (trilinear: the mipmaps of the bitmaps drawn smaller) or the nearest pixel, clamped or repeated.
    for (std::size_t i = 0; i < SamplerCount; ++i) {
        const auto kind = Sampler(i);
        const bool nearest = kind == Sampler::Nearest || kind == Sampler::NearestRepeat;
        const bool repeat = kind == Sampler::LinearRepeat || kind == Sampler::NearestRepeat;
        SDL_GPUSamplerCreateInfo sampler{};
        sampler.min_filter = nearest ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
        sampler.mag_filter = nearest ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
        sampler.mipmap_mode = nearest ? SDL_GPU_SAMPLERMIPMAPMODE_NEAREST : SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        const SDL_GPUSamplerAddressMode address =
            repeat ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler.address_mode_u = address;
        sampler.address_mode_v = address;
        sampler.address_mode_w = address;
        sampler.max_lod = 1000;
        m_samplers[i] = SDL_CreateGPUSampler(m_device, &sampler);

        if (m_samplers[i] == nullptr) {
            error = std::string("cannot create a sampler of the renderer: ") + SDL_GetError();
            return false;
        }
    }

    m_blank = createTexture(m_device, 1, 1);

    if (m_blank == nullptr) {
        error = std::string("cannot create a texture of the renderer: ") + SDL_GetError();
        return false;
    }

    m_effectVertexShader = gpu::createShader(m_device, "effect.vert", SDL_GPU_SHADERSTAGE_VERTEX, error);

    if (m_effectVertexShader == nullptr) {
        return false;
    }

    m_effectFragmentShader = gpu::createShader(m_device, "effect.frag", SDL_GPU_SHADERSTAGE_FRAGMENT, error);
    return m_effectFragmentShader != nullptr;
}

bool Renderer::ensureSlotTextures(std::string& error)
{
    for (const std::uint32_t slot : m_rasters.takeReleased()) {
        if (slot < m_slotTextures.size() && m_slotTextures[slot] != nullptr) {
            SDL_ReleaseGPUTexture(m_device, m_slotTextures[slot]);
            m_slotTextures[slot] = nullptr;
        }
    }

    const auto& slots = m_rasters.slots();

    if (m_slotTextures.size() < slots.size()) {
        m_slotTextures.resize(slots.size(), nullptr);
    }

    for (std::size_t i = 0; i < slots.size(); ++i) {
        const RasterCache::Slot& slot = slots[i];

        if (!slot.used || !slot.pending || m_slotTextures[i] != nullptr) {
            continue;
        }

        const int levels = slot.mipmaps ? mipLevels(slot.width, slot.height) : 1;
        SDL_GPUTextureUsageFlags usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;

        if (levels > 1) {
            // The mipmaps are made by blits into the levels.
            usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        }

        m_slotTextures[i] = createTexture(m_device, slot.width, slot.height, usage, levels);

        if (m_slotTextures[i] == nullptr) {
            error = std::string("cannot create the texture of an image: ") + SDL_GetError();
            return false;
        }
    }

    return true;
}

bool Renderer::uploadSlots(SDL_GPUCommandBuffer* commands, std::string& error)
{
    const auto& slots = m_rasters.slots();
    std::uint32_t bytes = 0;

    for (const RasterCache::Slot& slot : slots) {
        if (slot.used && slot.pending) {
            bytes = aligned(bytes, TextureAlignment) + std::uint32_t(slot.width) * std::uint32_t(slot.height) * 4;
        }
    }

    m_statistics.imageUploads = 0;

    if (bytes == 0) {
        return true;
    }

    // A transfer buffer of its own, released now (SDL keeps it until the commands are done): a large image does not
    // keep a large buffer.
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = bytes;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(m_device, &info);

    if (transfer == nullptr) {
        error = std::string("cannot create the transfer buffer of the images: ") + SDL_GetError();
        return false;
    }

    auto* mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(m_device, transfer, false));

    if (mapped == nullptr) {
        SDL_ReleaseGPUTransferBuffer(m_device, transfer);
        error = std::string("cannot map the transfer buffer of the images: ") + SDL_GetError();
        return false;
    }

    std::uint32_t offset = 0;

    for (const RasterCache::Slot& slot : slots) {
        if (!slot.used || !slot.pending) {
            continue;
        }

        offset = aligned(offset, TextureAlignment);
        const Image& pixels = slot.bitmap ? static_cast<const Bitmap&>(*slot.bitmap).pixels() : slot.pixels;
        const std::size_t size = std::size_t(slot.width) * std::size_t(slot.height) * 4;

        if (pixels.pixels.size() >= size) {
            std::memcpy(mapped + offset, pixels.pixels.data(), size);
        }
        else {
            std::memset(mapped + offset, 0, size);
        }

        offset += std::uint32_t(size);
    }

    SDL_UnmapGPUTransferBuffer(m_device, transfer);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    std::vector<std::size_t> mipmapped;
    offset = 0;

    for (std::size_t i = 0; i < slots.size(); ++i) {
        const RasterCache::Slot& slot = slots[i];

        if (!slot.used || !slot.pending) {
            continue;
        }

        offset = aligned(offset, TextureAlignment);
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = transfer;
        source.offset = offset;
        source.pixels_per_row = Uint32(slot.width);
        source.rows_per_layer = Uint32(slot.height);
        SDL_GPUTextureRegion destination{};
        destination.texture = m_slotTextures[i];
        destination.w = Uint32(slot.width);
        destination.h = Uint32(slot.height);
        destination.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &destination, false);
        offset += std::uint32_t(slot.width) * std::uint32_t(slot.height) * 4;

        if (slot.mipmaps && mipLevels(slot.width, slot.height) > 1) {
            mipmapped.push_back(i);
        }

        ++m_statistics.imageUploads;
    }

    SDL_EndGPUCopyPass(copy);
    SDL_ReleaseGPUTransferBuffer(m_device, transfer);

    for (const std::size_t i : mipmapped) {
        SDL_GenerateMipmapsForGPUTexture(commands, m_slotTextures[i]);
    }

    for (std::size_t i = 0; i < slots.size(); ++i) {
        if (slots[i].used && slots[i].pending) {
            m_rasters.uploaded(i);
        }
    }

    return true;
}

bool Renderer::assignTargets(std::string& error)
{
    ++m_frameNumber;

    for (Pooled& pooled : m_pool) {
        pooled.busy = false;
    }

    m_assigned.clear();

    for (const OffscreenTarget& target : m_frame.targets) {
        std::size_t found = m_pool.size();

        for (std::size_t i = 0; i < m_pool.size(); ++i) {
            if (!m_pool[i].busy && m_pool[i].width == target.textureWidth && m_pool[i].height == target.textureHeight) {
                found = i;
                break;
            }
        }

        if (found == m_pool.size()) {
            Pooled pooled;
            pooled.width = target.textureWidth;
            pooled.height = target.textureHeight;
            pooled.color = createTexture(m_device,
                                         pooled.width,
                                         pooled.height,
                                         SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
            if (pooled.color == nullptr) {
                error = std::string("cannot create an offscreen target: ") + SDL_GetError();
                return false;
            }

            m_pool.push_back(pooled);
        }

        Pooled& pooled = m_pool[found];
        pooled.busy = true;
        pooled.lastUsed = m_frameNumber;

        if (target.stencil && pooled.stencil == nullptr) {
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = m_stencilFormat;
            info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
            info.width = Uint32(pooled.width);
            info.height = Uint32(pooled.height);
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            pooled.stencil = SDL_CreateGPUTexture(m_device, &info);

            if (pooled.stencil == nullptr) {
                error = std::string("cannot create the stencil of an offscreen target: ") + SDL_GetError();
                return false;
            }
        }

        m_assigned.push_back(found);
    }

    // The textures not used for a while go.
    for (std::size_t i = m_pool.size(); i-- > 0;) {
        if (!m_pool[i].busy && m_pool[i].lastUsed + KeepTargets < m_frameNumber) {
            SDL_ReleaseGPUTexture(m_device, m_pool[i].color);

            if (m_pool[i].stencil != nullptr) {
                SDL_ReleaseGPUTexture(m_device, m_pool[i].stencil);
            }

            m_pool.erase(m_pool.begin() + std::ptrdiff_t(i));

            for (std::size_t& assigned : m_assigned) {
                if (assigned > i) {
                    --assigned;
                }
            }
        }
    }

    return true;
}

bool Renderer::paintSurfaces(SDL_GPUCommandBuffer* commands, std::string& error)
{
    m_surfacesAssigned.clear();

    for (const PreparedFrame::SurfaceUse& use : m_frame.surfaces) {
        std::size_t found = m_surfaces.size();

        for (std::size_t i = 0; i < m_surfaces.size(); ++i) {
            if (m_surfaces[i].content == use.content) {
                found = i;
                break;
            }
        }

        if (found == m_surfaces.size()) {
            m_surfaces.push_back({use.content});
        }

        SurfaceTexture& entry = m_surfaces[found];
        entry.lastUsed = m_frameNumber;
        m_surfacesAssigned.push_back(found);

        if (entry.texture != nullptr && (entry.width != use.width || entry.height != use.height)) {
            SDL_ReleaseGPUTexture(m_device, entry.texture);
            entry.texture = nullptr;
        }

        if (entry.texture == nullptr) {
            entry.texture = createTexture(
                m_device, use.width, use.height, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
            if (entry.texture == nullptr) {
                error = std::string("cannot create the texture of a surface: ") + SDL_GetError();
                return false;
            }

            entry.width = use.width;
            entry.height = use.height;
            entry.version = 0;
            // Transparent until it is painted.
            SDL_GPUColorTargetInfo clear{};
            clear.texture = entry.texture;
            clear.load_op = SDL_GPU_LOADOP_CLEAR;
            clear.store_op = SDL_GPU_STOREOP_STORE;
            SDL_EndGPURenderPass(SDL_BeginGPURenderPass(commands, &clear, 1, nullptr));
        }

        const auto& surface = static_cast<const GpuSurface&>(*entry.content);

        if (const std::uint64_t version = surface.version(); version != entry.version) {
            entry.version = version;
            surface.painter().paint(
                {m_device, commands, entry.texture, OffscreenFormat, entry.width, entry.height, use.scale});
            ++m_statistics.surfacesPainted;
        }
    }

    m_statistics.surfaces = std::uint32_t(m_frame.surfaces.size());

    // The ones not drawn for a while go.
    for (std::size_t i = m_surfaces.size(); i-- > 0;) {
        if (m_surfaces[i].lastUsed + KeepTargets < m_frameNumber) {
            releaseSurface(i);

            for (std::size_t& assigned : m_surfacesAssigned) {
                if (assigned > i) {
                    --assigned;
                }
            }
        }
    }

    return true;
}

void Renderer::releaseSurface(std::size_t index)
{
    SurfaceTexture& entry = m_surfaces[index];

    if (entry.texture != nullptr) {
        SDL_ReleaseGPUTexture(m_device, entry.texture);
    }

    static_cast<const GpuSurface&>(*entry.content).painter().release(m_device);
    m_surfaces.erase(m_surfaces.begin() + std::ptrdiff_t(index));
}

SDL_GPUTexture* Renderer::texture(int index) const
{
    if (index < 0 || std::size_t(index) >= m_frame.textures.size()) {
        return m_blank;
    }

    const TextureReference& reference = m_frame.textures[std::size_t(index)];
    SDL_GPUTexture* texture = nullptr;

    switch (reference.kind) {
        case TextureReference::Kind::Page:
            texture = reference.index < m_pageTextures.size() ? m_pageTextures[reference.index] : nullptr;
            break;
        case TextureReference::Kind::Slot:
            texture = reference.index < m_slotTextures.size() ? m_slotTextures[reference.index] : nullptr;
            break;
        case TextureReference::Kind::Target:
            texture = reference.index < m_assigned.size() ? m_pool[m_assigned[reference.index]].color : nullptr;
            break;
        case TextureReference::Kind::Surface:
            texture = reference.index < m_surfacesAssigned.size()
                          ? m_surfaces[m_surfacesAssigned[reference.index]].texture
                          : nullptr;
            break;
    }

    return texture != nullptr ? texture : m_blank;
}

SDL_GPUGraphicsPipeline* Renderer::effectPipeline(std::string& error)
{
    if (m_effectPipeline != nullptr) {
        return m_effectPipeline;
    }

    SDL_GPUColorTargetDescription target{};
    target.format = OffscreenFormat;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = m_effectVertexShader;
    info.fragment_shader = m_effectFragmentShader;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    m_effectPipeline = SDL_CreateGPUGraphicsPipeline(m_device, &info);

    if (m_effectPipeline == nullptr) {
        error = std::string("cannot create the pipeline of the effects: ") + SDL_GetError();
    }

    return m_effectPipeline;
}

bool Renderer::ensurePageTextures(std::string& error)
{
    while (m_pageTextures.size() < m_atlas.pages().size()) {
        SDL_GPUTexture* texture = createTexture(m_device, m_atlas.pageSize(), m_atlas.pageSize());

        if (texture == nullptr) {
            error = std::string("cannot create a page of the glyph atlas: ") + SDL_GetError();
            return false;
        }

        m_pageTextures.push_back(texture);
    }

    return true;
}

SDL_GPUGraphicsPipeline* Renderer::pipeline(SDL_GPUTextureFormat format,
                                            bool stencil,
                                            BatchKind kind,
                                            std::string& error)
{
    for (const PipelineEntry& entry : m_pipelines) {
        if (entry.format == format && entry.stencil == stencil && entry.kind == kind) {
            return entry.pipeline;
        }
    }

    SDL_GPUColorTargetDescription target{};
    target.format = format;

    if (kind == BatchKind::Draw) {
        target.blend_state = gpu::premultipliedBlend();
    }
    else if (kind == BatchKind::Mask) {
        // U05: the target × the alpha of the mask.
        SDL_GPUColorTargetBlendState& blend = target.blend_state;
        blend.enable_blend = true;
        blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
        blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    }
    else {
        // The shapes of the clips write only the stencil.
        target.blend_state.enable_color_write_mask = true;
        target.blend_state.color_write_mask = 0;
    }

    SDL_GPUVertexBufferDescription buffer{};
    buffer.slot = 0;
    buffer.pitch = sizeof(BoxInstance);
    buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;
    SDL_GPUVertexAttribute attributes[9]{};

    for (Uint32 location = 0; location < 8; ++location) {
        attributes[location] = {location, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, Uint32(location * 16)};
    }

    attributes[8] = {8, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT4, Uint32(offsetof(BoxInstance, info))};

    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = m_vertexShader;
    info.fragment_shader = m_fragmentShader;
    info.vertex_input_state.vertex_buffer_descriptions = &buffer;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attributes;
    info.vertex_input_state.num_vertex_attributes = 9;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;

    if (stencil) {
        info.target_info.has_depth_stencil_target = true;
        info.target_info.depth_stencil_format = m_stencilFormat;
        SDL_GPUStencilOpState state{};
        state.fail_op = SDL_GPU_STENCILOP_KEEP;
        state.depth_fail_op = SDL_GPU_STENCILOP_KEEP;
        state.compare_op = SDL_GPU_COMPAREOP_EQUAL;

        switch (kind) {
            case BatchKind::Draw:
            case BatchKind::Mask:
                state.pass_op = SDL_GPU_STENCILOP_KEEP;
                break;
            case BatchKind::ClipIncrement:
                state.pass_op = SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP;
                break;
            case BatchKind::ClipDecrement:
                state.pass_op = SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP;
                break;
        }

        auto& depthStencil = info.depth_stencil_state;
        depthStencil.enable_stencil_test = true;
        depthStencil.compare_mask = 0xff;
        depthStencil.write_mask = kind == BatchKind::Draw || kind == BatchKind::Mask ? 0 : 0xff;
        depthStencil.front_stencil_state = state;
        depthStencil.back_stencil_state = state;
    }

    SDL_GPUGraphicsPipeline* created = SDL_CreateGPUGraphicsPipeline(m_device, &info);

    if (created == nullptr) {
        error = std::string("cannot create a pipeline of the renderer: ") + SDL_GetError();
        return nullptr;
    }

    m_pipelines.push_back({format, stencil, kind, created});
    return created;
}

bool Renderer::upload(SDL_GPUCommandBuffer* commands, std::string& error)
{
    const auto instanceCount = std::uint32_t(m_frame.instances.size());
    const auto stopCount = std::uint32_t(m_frame.stops.size());

    if (instanceCount > m_instanceCapacity || m_instances == nullptr) {
        SDL_ReleaseGPUBuffer(m_device, m_instances);
        m_instanceCapacity = grown(m_instanceCapacity, instanceCount, MinimumInstances);
        m_instances = createBuffer(m_device, SDL_GPU_BUFFERUSAGE_VERTEX, m_instanceCapacity * sizeof(BoxInstance));

        if (m_instances == nullptr) {
            m_instanceCapacity = 0;
            error = std::string("cannot create the buffer of the instances: ") + SDL_GetError();
            return false;
        }
    }

    if (stopCount > m_stopCapacity) {
        SDL_ReleaseGPUBuffer(m_device, m_stops);
        m_stopCapacity = grown(m_stopCapacity, stopCount, MinimumStops);
        m_stops = createBuffer(m_device, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, m_stopCapacity * sizeof(GpuStop));

        if (m_stops == nullptr) {
            m_stopCapacity = 0;
            error = std::string("cannot create the buffer of the gradients: ") + SDL_GetError();
            return false;
        }
    }

    const std::uint32_t instanceBytes = instanceCount * sizeof(BoxInstance);
    const std::uint32_t stopBytes = stopCount * sizeof(GpuStop);
    // U04: the rows of the atlas written since their last upload, after the instances and the stops.
    const auto rowBytes = std::uint32_t(m_atlas.pageSize()) * 4;
    std::uint32_t pageBytes = 0;

    for (const GlyphAtlas::Page& page : m_atlas.pages()) {
        if (page.dirtyBottom > page.dirtyTop) {
            pageBytes =
                aligned(pageBytes, TextureAlignment) + std::uint32_t(page.dirtyBottom - page.dirtyTop) * rowBytes;
        }
    }

    const std::uint32_t pageStart = aligned(instanceBytes + stopBytes, TextureAlignment);
    const std::uint32_t totalBytes = pageBytes > 0 ? pageStart + pageBytes : instanceBytes + stopBytes;
    m_statistics.atlasBytes = pageBytes;

    if (totalBytes > m_transferCapacity || m_transfer == nullptr) {
        SDL_ReleaseGPUTransferBuffer(m_device, m_transfer);
        m_transferCapacity = grown(m_transferCapacity, totalBytes, MinimumInstances * sizeof(BoxInstance));
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = m_transferCapacity;
        m_transfer = SDL_CreateGPUTransferBuffer(m_device, &info);

        if (m_transfer == nullptr) {
            m_transferCapacity = 0;
            error = std::string("cannot create the transfer buffer of the renderer: ") + SDL_GetError();
            return false;
        }
    }

    // Cycled: the frames still in flight (and the windows drawn before in the same commands) keep their data.
    auto* mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(m_device, m_transfer, true));

    if (mapped == nullptr) {
        error = std::string("cannot map the transfer buffer of the renderer: ") + SDL_GetError();
        return false;
    }

    std::memcpy(mapped, m_frame.instances.data(), instanceBytes);

    if (stopBytes > 0) {
        std::memcpy(mapped + instanceBytes, m_frame.stops.data(), stopBytes);
    }

    std::uint32_t offset = pageStart;

    for (const GlyphAtlas::Page& page : m_atlas.pages()) {
        if (page.dirtyBottom > page.dirtyTop) {
            offset = aligned(offset, TextureAlignment);
            const std::uint32_t bytes = std::uint32_t(page.dirtyBottom - page.dirtyTop) * rowBytes;
            std::memcpy(mapped + offset, page.pixels.pixels.data() + std::size_t(page.dirtyTop) * rowBytes, bytes);
            offset += bytes;
        }
    }

    SDL_UnmapGPUTransferBuffer(m_device, m_transfer);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);

    if (instanceBytes > 0) {
        const SDL_GPUTransferBufferLocation instanceSource{m_transfer, 0};
        const SDL_GPUBufferRegion instanceDestination{m_instances, 0, instanceBytes};
        SDL_UploadToGPUBuffer(copy, &instanceSource, &instanceDestination, true);
    }

    if (stopBytes > 0) {
        const SDL_GPUTransferBufferLocation stopSource{m_transfer, instanceBytes};
        const SDL_GPUBufferRegion stopDestination{m_stops, 0, stopBytes};
        SDL_UploadToGPUBuffer(copy, &stopSource, &stopDestination, true);
    }

    // The rows of the pages, not cycled: the frames before (in these commands or in flight) are done with them before
    // the copy runs, the GPU keeps the order of the commands.
    offset = pageStart;

    for (std::size_t i = 0; i < m_atlas.pages().size(); ++i) {
        const GlyphAtlas::Page& page = m_atlas.pages()[i];

        if (page.dirtyBottom <= page.dirtyTop) {
            continue;
        }

        offset = aligned(offset, TextureAlignment);
        const auto rows = std::uint32_t(page.dirtyBottom - page.dirtyTop);
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = m_transfer;
        source.offset = offset;
        source.pixels_per_row = Uint32(m_atlas.pageSize());
        source.rows_per_layer = rows;
        SDL_GPUTextureRegion destination{};
        destination.texture = m_pageTextures[i];
        destination.y = Uint32(page.dirtyTop);
        destination.w = Uint32(m_atlas.pageSize());
        destination.h = rows;
        destination.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &destination, false);
        offset += rows * rowBytes;
        m_atlas.markUploaded(i);
    }

    SDL_EndGPUCopyPass(copy);
    return true;
}

bool Renderer::ensureStencil(RenderSurface& surface, int width, int height, std::string& error)
{
    if (surface.m_stencil != nullptr && surface.m_width == width && surface.m_height == height) {
        return true;
    }

    if (surface.m_stencil != nullptr) {
        SDL_ReleaseGPUTexture(surface.m_device, surface.m_stencil);
        surface.m_stencil = nullptr;
    }

    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = m_stencilFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    info.width = Uint32(width);
    info.height = Uint32(height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    surface.m_device = m_device;
    surface.m_stencil = SDL_CreateGPUTexture(m_device, &info);
    surface.m_width = width;
    surface.m_height = height;

    if (surface.m_stencil == nullptr) {
        error = std::string("cannot create the stencil of the clips: ") + SDL_GetError();
        return false;
    }

    return true;
}

bool Renderer::draw(SDL_GPUCommandBuffer* commands,
                    const Target& target,
                    RenderSurface& surface,
                    const Color& background,
                    const RenderList& list,
                    std::string& error)
{
    const auto start = std::chrono::steady_clock::now();
    m_atlas.beginFrame();
    m_rasters.beginFrame();
    prepareFrame(list,
                 {target.width, target.height, target.scale, m_stencilFormat != SDL_GPU_TEXTUREFORMAT_INVALID},
                 m_frame,
                 &m_atlas,
                 &m_rasters);
    m_statistics = {std::uint32_t(m_frame.instances.size()),
                    std::uint32_t(m_frame.batches.size()),
                    m_frame.usesStencil,
                    std::uint32_t(m_atlas.pages().size()),
                    0,
                    std::uint32_t(m_frame.targets.size()),
                    std::uint32_t(m_frame.steps.size()),
                    0,
                    0};
    const auto prepared = std::chrono::steady_clock::now();
    m_statistics.prepareTime = prepared - start;
    // The time of the rest, whatever way it returns.
    struct Recording
    {
        Statistics& statistics;
        std::chrono::steady_clock::time_point start;
        ~Recording()
        {
            statistics.recordTime = std::chrono::steady_clock::now() - start;
        }
    } recording{m_statistics, prepared};
    const bool drawing = !m_frame.instances.empty();

    if (!ensurePageTextures(error) || !ensureSlotTextures(error)) {
        return false;
    }

    for (const SDL_GPUTexture* texture : m_slotTextures) {
        m_statistics.imageTextures += texture != nullptr ? 1 : 0;
    }

    if (drawing && !upload(commands, error)) {
        return false;
    }

    if (!uploadSlots(commands, error)) {
        return false;
    }

    if (m_frame.usesStencil && !ensureStencil(surface, target.width, target.height, error)) {
        return false;
    }

    if (!assignTargets(error)) {
        return false;
    }

    if (!paintSurfaces(commands, error)) {
        return false;
    }

    for (const FrameStep& step : m_frame.steps) {
        const bool succeeded = step.kind == FrameStep::Kind::Pass
                                   ? runPass(commands, step, target, surface, background, error)
                                   : runEffect(commands, step, error);
        if (!succeeded) {
            return false;
        }
    }

    return true;
}

bool Renderer::runPass(SDL_GPUCommandBuffer* commands,
                       const FrameStep& step,
                       const Target& frameTarget,
                       RenderSurface& surface,
                       const Color& background,
                       std::string& error)
{
    const bool offscreen = step.target >= 0;
    SDL_GPUColorTargetInfo color{};
    SDL_GPUDepthStencilTargetInfo stencil{};
    SDL_GPUTextureFormat format = frameTarget.format;
    int width = frameTarget.width;
    int height = frameTarget.height;
    bool usesStencil = m_frame.usesStencil;

    if (offscreen) {
        const Pooled& pooled = m_pool[m_assigned[std::size_t(step.target)]];
        color.texture = pooled.color;
        color.clear_color = {0, 0, 0, 0};
        format = OffscreenFormat;
        width = pooled.width;
        height = pooled.height;
        usesStencil = m_frame.targets[std::size_t(step.target)].stencil;
        stencil.texture = pooled.stencil;
    }
    else {
        color.texture = frameTarget.texture;
        color.clear_color = {background.red * background.alpha,
                             background.green * background.alpha,
                             background.blue * background.alpha,
                             background.alpha};
        stencil.texture = surface.m_stencil;
    }

    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;

    if (usesStencil) {
        stencil.clear_depth = 1;
        stencil.load_op = SDL_GPU_LOADOP_CLEAR;
        stencil.store_op = SDL_GPU_STOREOP_DONT_CARE;
        stencil.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
        stencil.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        stencil.clear_stencil = 0;
    }

    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, usesStencil ? &stencil : nullptr);

    if (pass == nullptr) {
        error = std::string("cannot begin the render pass: ") + SDL_GetError();
        return false;
    }

    bool succeeded = true;

    if (step.batchCount > 0) {
        const SDL_GPUViewport viewport{0, 0, float(width), float(height), 0, 1};
        SDL_SetGPUViewport(pass, &viewport);
        const float uniforms[4] = {2.0f / float(width), -2.0f / float(height), -1, 1};
        SDL_PushGPUVertexUniformData(commands, 0, uniforms, sizeof(uniforms));
        SDL_GPUGraphicsPipeline* bound = nullptr;
        SDL_GPUTexture* boundTexture = nullptr;
        SDL_GPUSampler* boundSampler = nullptr;

        for (const Batch& batch : std::span(m_frame.batches).subspan(step.firstBatch, step.batchCount)) {
            SDL_GPUGraphicsPipeline* selected = pipeline(format, usesStencil, batch.kind, error);

            if (selected == nullptr) {
                succeeded = false;
                break;
            }

            // The texture of its glyphs and images; a batch without them keeps the texture bound.
            SDL_GPUTexture* texture = batch.texture >= 0        ? this->texture(batch.texture)
                                      : boundTexture != nullptr ? boundTexture
                                                                : m_blank;
            SDL_GPUSampler* sampler = batch.texture >= 0        ? m_samplers[std::size_t(batch.sampler)]
                                      : boundSampler != nullptr ? boundSampler
                                                                : m_samplers[0];
            if (selected != bound) {
                SDL_BindGPUGraphicsPipeline(pass, selected);
                SDL_BindGPUFragmentStorageBuffers(pass, 0, &m_stops, 1);
                bound = selected;
                boundTexture = nullptr;
                boundSampler = nullptr;
            }

            if (texture != boundTexture || sampler != boundSampler) {
                const SDL_GPUTextureSamplerBinding binding{texture, sampler};
                SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
                boundTexture = texture;
                boundSampler = sampler;
            }

            const SDL_Rect scissor{batch.scissor.x, batch.scissor.y, batch.scissor.width, batch.scissor.height};
            SDL_SetGPUScissor(pass, &scissor);

            if (usesStencil) {
                SDL_SetGPUStencilReference(pass, batch.stencilReference);
            }

            const SDL_GPUBufferBinding binding{m_instances, Uint32(batch.firstInstance * sizeof(BoxInstance))};
            SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
            SDL_DrawGPUPrimitives(pass, 4, batch.instanceCount, 0, 0);
        }
    }

    SDL_EndGPURenderPass(pass);
    return succeeded;
}

bool Renderer::runEffect(SDL_GPUCommandBuffer* commands, const FrameStep& step, std::string& error)
{
    SDL_GPUGraphicsPipeline* effect = effectPipeline(error);

    if (effect == nullptr) {
        return false;
    }

    const OffscreenTarget& destination = m_frame.targets[std::size_t(step.target)];
    const OffscreenTarget& source = m_frame.targets[std::size_t(step.source)];
    SDL_GPUColorTargetInfo color{};
    color.texture = m_pool[m_assigned[std::size_t(step.target)]].color;
    color.clear_color = {0, 0, 0, 0};
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);

    if (pass == nullptr) {
        error = std::string("cannot begin the render pass of an effect: ") + SDL_GetError();
        return false;
    }

    const SDL_GPUViewport viewport{0, 0, float(destination.width), float(destination.height), 0, 1};
    SDL_SetGPUViewport(pass, &viewport);
    SDL_BindGPUGraphicsPipeline(pass, effect);
    const SDL_GPUTextureSamplerBinding binding{m_pool[m_assigned[std::size_t(step.source)]].color,
                                               m_samplers[std::size_t(Sampler::Linear)]};
    SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
    // The pixels of the destination cover twice as many of the source when it reduces.
    const float ratio = step.kind == FrameStep::Kind::Reduce ? 2.0f : 1.0f;
    const float mode = step.kind == FrameStep::Kind::Reduce ? 0.0f : step.kind == FrameStep::Kind::BlurX ? 1.0f : 2.0f;
    const float uniforms[8] = {float(destination.width) * ratio / float(source.textureWidth),
                               float(destination.height) * ratio / float(source.textureHeight),
                               1.0f / float(source.textureWidth),
                               1.0f / float(source.textureHeight),
                               mode,
                               step.sigma,
                               0,
                               0};
    SDL_PushGPUFragmentUniformData(commands, 0, uniforms, sizeof(uniforms));
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    return true;
}

} // namespace ikizama::gui
