#pragma once

// U03: the renderer of the windows (L0, docs/rendering.md), on the render thread (the main thread, DU5). One per GPU
// device, shared by the windows: it draws a RenderList into a target with the box shader, one draw call per batch
// (batcher.h). Its buffers are reused from frame to frame and grow when a frame needs more: no allocation per frame
// once the sizes are reached. U04: it owns the glyph atlas of the device; the pages are textures, their changed rows
// uploaded with the instances of the frame. U05: it owns the raster cache of the images (their textures of their own,
// made and uploaded when a frame first draws them, with mipmaps for the bitmaps) and a pool of offscreen targets for
// the layers and their effects, reused from frame to frame by size. U30: the textures of the surfaces that the
// application draws with SDL_GPU (render/gpusurface.h), painted by their painters before the passes of a frame.
#include "render/batcher.h"
#include "render/color.h"
#include "render/glyphatlas.h"
#include "render/rastercache.h"
#include "render/renderlist.h"

#include <SDL3/SDL_gpu.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui {

// The resources of a target that its frames keep (the stencil of the clips), owned by the owner of the target (a
// window). Made when a frame needs them.
class RenderSurface
{
public:
    RenderSurface() = default;
    ~RenderSurface();
    RenderSurface(const RenderSurface&) = delete;
    RenderSurface& operator=(const RenderSurface&) = delete;

private:
    friend class Renderer;

    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUTexture* m_stencil = nullptr;
    int m_width = 0;
    int m_height = 0;
};

class Renderer
{
public:
    // nullptr on failure (error set).
    [[nodiscard]] static std::unique_ptr<Renderer> create(SDL_GPUDevice* device, std::string& error);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    struct Target
    {
        SDL_GPUTexture* texture = nullptr;
        SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
        int width = 0;
        int height = 0;
        // Pixels per logical unit.
        float scale = 1;
    };

    // Records the frame into the commands: the upload of its instances (a copy pass) and its drawing (a render pass
    // that clears the target with the background). False on failure (error set).
    bool draw(SDL_GPUCommandBuffer* commands,
              const Target& target,
              RenderSurface& surface,
              const Color& background,
              const RenderList& list,
              std::string& error);

    struct Statistics
    {
        std::uint32_t instances = 0;
        // Draw calls.
        std::uint32_t batches = 0;
        bool stencil = false;
        // U04: the pages of the glyph atlas and the bytes of them uploaded by the frame.
        std::uint32_t atlasPages = 0;
        std::uint32_t atlasBytes = 0;
        // U05: the offscreen targets of the frame, its steps, the textures of their own of the images (all of them)
        // and the ones it uploaded.
        std::uint32_t targets = 0;
        std::uint32_t steps = 0;
        std::uint32_t imageTextures = 0;
        std::uint32_t imageUploads = 0;
        // U30: the surfaces of the application drawn, and the ones painted again.
        std::uint32_t surfaces = 0;
        std::uint32_t surfacesPainted = 0;
        // U06: the time of the CPU to prepare the frame (the batcher, the glyphs and images rasterized) and to record it
        // (the uploads and the passes).
        std::chrono::nanoseconds prepareTime{0};
        std::chrono::nanoseconds recordTime{0};
    };
    // The last frame drawn.
    [[nodiscard]] const Statistics& statistics() const
    {
        return m_statistics;
    }

    [[nodiscard]] const GlyphAtlas& atlas() const
    {
        return m_atlas;
    }
    [[nodiscard]] const RasterCache& rasters() const
    {
        return m_rasters;
    }
    // U05: the textures of the offscreen pool (made, kept for the next frames).
    [[nodiscard]] std::size_t pooledTargets() const
    {
        return m_pool.size();
    }

private:
    explicit Renderer(SDL_GPUDevice* device);

    bool initialize(std::string& error);
    SDL_GPUGraphicsPipeline* pipeline(SDL_GPUTextureFormat format, bool stencil, BatchKind kind, std::string& error);
    SDL_GPUGraphicsPipeline* effectPipeline(std::string& error);
    bool upload(SDL_GPUCommandBuffer* commands, std::string& error);
    bool uploadSlots(SDL_GPUCommandBuffer* commands, std::string& error);
    bool ensureStencil(RenderSurface& surface, int width, int height, std::string& error);
    bool ensurePageTextures(std::string& error);
    bool ensureSlotTextures(std::string& error);
    bool assignTargets(std::string& error);
    // U30: the surfaces of the application drawn by the frame (render/gpusurface.h): their textures, painted when they
    // changed; the ones no longer drawn released.
    bool paintSurfaces(SDL_GPUCommandBuffer* commands, std::string& error);
    void releaseSurface(std::size_t index);
    SDL_GPUTexture* texture(int index) const;
    bool runPass(SDL_GPUCommandBuffer* commands,
                 const FrameStep& step,
                 const Target& frameTarget,
                 RenderSurface& surface,
                 const Color& background,
                 std::string& error);
    bool runEffect(SDL_GPUCommandBuffer* commands, const FrameStep& step, std::string& error);

    struct PipelineEntry
    {
        SDL_GPUTextureFormat format;
        bool stencil;
        BatchKind kind;
        SDL_GPUGraphicsPipeline* pipeline;
    };

    SDL_GPUDevice* m_device;
    SDL_GPUShader* m_vertexShader = nullptr;
    SDL_GPUShader* m_fragmentShader = nullptr;
    SDL_GPUTextureFormat m_stencilFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
    std::vector<PipelineEntry> m_pipelines;
    PreparedFrame m_frame;
    SDL_GPUBuffer* m_instances = nullptr;
    std::uint32_t m_instanceCapacity = 0;
    SDL_GPUBuffer* m_stops = nullptr;
    std::uint32_t m_stopCapacity = 0;
    SDL_GPUTransferBuffer* m_transfer = nullptr;
    std::uint32_t m_transferCapacity = 0;
    Statistics m_statistics;
    GlyphAtlas m_atlas;
    std::vector<SDL_GPUTexture*> m_pageTextures;
    // Bound when a batch samples no page.
    SDL_GPUTexture* m_blank = nullptr;
    // U05: by Sampler.
    SDL_GPUSampler* m_samplers[SamplerCount]{};
    RasterCache m_rasters;
    // By slot of the raster cache.
    std::vector<SDL_GPUTexture*> m_slotTextures;
    SDL_GPUShader* m_effectVertexShader = nullptr;
    SDL_GPUShader* m_effectFragmentShader = nullptr;
    SDL_GPUGraphicsPipeline* m_effectPipeline = nullptr;
    // The offscreen textures: by size, the ones of the frame marked busy.
    struct Pooled
    {
        int width = 0;
        int height = 0;
        SDL_GPUTexture* color = nullptr;
        SDL_GPUTexture* stencil = nullptr;
        std::uint64_t lastUsed = 0;
        bool busy = false;
    };
    std::vector<Pooled> m_pool;
    // By target of the frame, an index in m_pool.
    std::vector<std::size_t> m_assigned;
    // U30: the textures of the surfaces of the application, and by surface of the frame an index in them.
    struct SurfaceTexture
    {
        std::shared_ptr<const ImageContent> content;
        SDL_GPUTexture* texture = nullptr;
        int width = 0;
        int height = 0;
        // The version of the surface painted (0: none yet).
        std::uint64_t version = 0;
        std::uint64_t lastUsed = 0;
    };
    std::vector<SurfaceTexture> m_surfaces;
    std::vector<std::size_t> m_surfacesAssigned;
    std::uint64_t m_frameNumber = 0;
};

} // namespace ikizama::gui
