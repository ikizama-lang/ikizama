#pragma once

// U30: a content of an image drawn by the application with SDL_GPU (docs/embedding.md, "Drawing with SDL_GPU"): a 3D
// view, a video, a chart drawn by shaders of its own. On the render thread the renderer gives the painter of the surface
// a texture the size of the image on the screen (in pixels, at the scale of the display) and the command buffer of the
// frame, before the passes of the frame; the painter records what it draws (its own passes, copies, pipelines). Then the
// texture is drawn as any image: in the rectangle of the draw, with its rounded corners, its opacity, in the layers and
// under the clips. The texture keeps its pixels: the painter is called again only when the surface was invalidated or
// its size changed.
//
// The painter lives on the render thread: it is made with the surface (on the VM thread, before the surface is drawn),
// then only the render thread uses it, and its resources of the device are released there (release()). What it draws
// is given to it by the item that shows the surface, through state of its own that both threads share under a lock (or
// atomics): the item writes it, then invalidates the surface and asks for a paint (GpuItem::requestRender()).
#include "render/imagecontent.h"

#include <SDL3/SDL_gpu.h>

#include <atomic>
#include <cstdint>
#include <memory>

namespace ikizama::gui {

// Where a painter draws.
struct GpuTarget
{
    SDL_GPUDevice* device = nullptr;
    // The commands of the frame, outside any pass.
    SDL_GPUCommandBuffer* commands = nullptr;
    // The pixels of the surface: its color is premultiplied alpha. Usable as a color target, a sampled texture, the
    // destination of a copy or a blit.
    SDL_GPUTexture* texture = nullptr;
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    int width = 0;
    int height = 0;
    // Pixels per logical unit (the scale of the display and the transforms of the items).
    float scale = 1;
};

class GpuPainter
{
public:
    virtual ~GpuPainter() = default;

    // Render thread: draws the pixels of the target. Its previous pixels are there (the texture is new and transparent
    // when the size changed).
    virtual void paint(const GpuTarget& target) = 0;
    // Render thread: the surface is no longer drawn (or the renderer goes): its resources of the device go.
    virtual void release(SDL_GPUDevice* /*device*/)
    {
    }
};

class GpuSurface final : public ImageContent
{
public:
    // Its bounds are a unit square: an image draw stretches it over its rectangle, whose size in pixels is the size of
    // the texture.
    explicit GpuSurface(std::shared_ptr<GpuPainter> painter);

    [[nodiscard]] GpuPainter& painter() const
    {
        return *m_painter;
    }
    // Any thread: the pixels are painted again at the next frame that draws the surface (the item asks for that frame
    // with update()).
    void invalidate()
    {
        m_version.fetch_add(1, std::memory_order_release);
    }
    [[nodiscard]] std::uint64_t version() const
    {
        return m_version.load(std::memory_order_acquire);
    }

private:
    std::shared_ptr<GpuPainter> m_painter;
    std::atomic<std::uint64_t> m_version{1};
};

} // namespace ikizama::gui
