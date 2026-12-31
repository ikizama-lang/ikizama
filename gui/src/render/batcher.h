#pragma once

// U03: the part of the renderer that needs no GPU (docs/rendering.md): a RenderList becomes the instances of the box
// shader, the stops of its gradients and the batches of the frame, one draw call each. Consecutive boxes and shadows
// with the same scissor and stencil share a batch, whatever their transforms, colors or gradients (they are data of
// the instance). The clips cut the batches: a scissor, or the shape of the clip drawn into the stencil (increment on
// push, decrement on pop) and the content tested against its depth. Shapes outside the scissor are left out. U04: the
// glyphs are instances of the same shader, a quad of a page of the glyph atlas: a batch has the page of its glyphs, so
// a change of page cuts it too (the boxes go with any page).
//
// U05: the images are instances too (a rounded rectangle that samples a texture: a page of the atlas, a texture of its
// own of the raster cache, or an offscreen target), so a batch has the texture of its images and their sampler. The
// layers draw into offscreen targets: a frame is a list of steps, the passes that draw batches into a target (the
// frame's or an offscreen one) and the effects (a reduction to half the size, a blur along an axis) that draw a target
// into another. The steps of a layer come before the pass of the target that draws it.
#include "render/glyphatlas.h"
#include "render/rastercache.h"
#include "render/renderlist.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace ikizama::gui {

// One instance of the box shader (shaders/box.vert.hlsl: the attributes in this order).
struct BoxInstance
{
    float rect[4];
    float linear[4];
    float translation[4];
    float radii[4];
    float edges[4];
    float fill[4];
    float border[4];
    float gradient[4];
    std::uint32_t info[4];
};
static_assert(sizeof(BoxInstance) == 144);

// A stop of a gradient for the shader: premultiplied, in the color space of the gradient.
struct GpuStop
{
    float color[4];
    float offset[4];
};
static_assert(sizeof(GpuStop) == 32);

// The kinds of the shader (info[0] & 15), its fills (>> 4) and its color spaces (>> 8).
enum class InstanceKind : std::uint32_t {
    Box = 0,
    OuterShadow = 1,
    InnerShadow = 2,
    Clip = 3,
    // U04: a quad of the glyph atlas; radii = its texture coordinates (u0, v0, u1, v1), info[1] = 1 for a color glyph.
    Glyph = 4,
    // U05: a rounded rectangle that samples a texture; edges = the texture coordinates of the rectangle (u0, v0, u1,
    // v1), fill = the color that multiplies the pixels (or paints them, with the flag Colorize), gradient = the
    // geometry of the gradient of a colorized image, or the repetition of a tiled one (u, v of the rectangle's origin
    // in copies, then the size of a copy in local units).
    Image = 5,
};
enum class InstanceFill : std::uint32_t {
    Solid = 0,
    Linear = 1,
    Radial = 2,
    Conic = 3,
    // U05: an image whose straight colors go through a color matrix (5 rows of 4 in the stops from info[1]).
    ColorMatrix = 4,
};
// U05: the flags of an image (info[0] >> 12).
inline constexpr std::uint32_t InstanceColorize = 1u << 12;
inline constexpr std::uint32_t InstanceTile = 1u << 13;

// A rectangle of whole pixels of the target.
struct PixelRect
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    friend bool operator==(const PixelRect&, const PixelRect&) = default;

    [[nodiscard]] bool empty() const
    {
        return width <= 0 || height <= 0;
    }
};

enum class BatchKind : std::uint8_t {
    // Boxes and shadows, tested against the stencil when the frame has one.
    Draw,
    // The shape of a clip into the stencil: depth reference → reference + 1.
    ClipIncrement,
    // reference → reference − 1.
    ClipDecrement,
    // U05: a mask: the target multiplied by the alpha of what is drawn.
    Mask,
};

// U05: what a texture of a batch is.
struct TextureReference
{
    enum class Kind : std::uint8_t {
        // A page of the glyph atlas.
        Page,
        // A slot of the raster cache.
        Slot,
        // An offscreen target of the frame.
        Target,
        // U30: a surface drawn by the application (PreparedFrame::surfaces).
        Surface,
    };
    Kind kind = Kind::Page;
    std::uint32_t index = 0;

    friend bool operator==(const TextureReference&, const TextureReference&) = default;
};

// U05: how a batch samples its texture: filtered (with mipmaps when the texture has them) or the nearest pixel,
// clamped to the edges or repeated.
enum class Sampler : std::uint8_t {
    Linear,
    Nearest,
    LinearRepeat,
    NearestRepeat,
};
inline constexpr std::size_t SamplerCount = 4;

struct Batch
{
    BatchKind kind = BatchKind::Draw;
    std::uint32_t firstInstance = 0;
    std::uint32_t instanceCount = 0;
    PixelRect scissor;
    // Draw: the depth of the stencil clips in effect; the clips: the depth their pixels must have.
    std::uint8_t stencilReference = 0;
    // U04: the texture its glyphs and images sample (in PreparedFrame::textures), -1 without them.
    int texture = -1;
    Sampler sampler = Sampler::Linear;
};

// U05: an offscreen target of a frame (a layer, its mask, the steps of its effects): the pixels drawn, and the size
// of its texture (rounded up, so that the renderer reuses its textures from frame to frame).
struct OffscreenTarget
{
    int width = 0;
    int height = 0;
    int textureWidth = 0;
    int textureHeight = 0;
    // Its pass uses a stencil.
    bool stencil = false;
};

// U05: a step of a frame.
struct FrameStep
{
    enum class Kind : std::uint8_t {
        // Draws batches into a target, cleared first (transparent, or the background for the frame's target).
        Pass,
        // The source at half its size (each pixel the mean of four).
        Reduce,
        // A Gaussian blur of the source along x or y (sigma in pixels).
        BlurX,
        BlurY,
    };
    Kind kind = Kind::Pass;
    // The target drawn: -1 the frame's, otherwise in PreparedFrame::targets.
    int target = -1;
    // Pass: its batches.
    std::uint32_t firstBatch = 0;
    std::uint32_t batchCount = 0;
    // The effects: the target read, and the standard deviation of a blur.
    int source = -1;
    float sigma = 0;
};

// The target of a frame: its size in pixels and the scale of its display (pixels per logical unit).
struct FrameTarget
{
    int width = 0;
    int height = 0;
    float scale = 1;
    // A stencil can be used (false: the clips that need it clip to their bounding box).
    bool stencil = true;
};

// What a frame draws. Reused from frame to frame: its vectors keep their memory.
struct PreparedFrame
{
    std::vector<BoxInstance> instances;
    std::vector<GpuStop> stops;
    // The batches of the passes, in the order of the steps.
    std::vector<Batch> batches;
    // A clip uses the stencil: the frame needs a stencil target.
    bool usesStencil = false;
    // U05: the textures the batches sample.
    std::vector<TextureReference> textures;
    // U05: the offscreen targets, and the steps in the order they run (the pass of the frame's target last).
    std::vector<OffscreenTarget> targets;
    std::vector<FrameStep> steps;
    // U30: the surfaces drawn by the application (render/gpusurface.h) that the frame draws, each once, with the size
    // of their texture: painted by the renderer before the steps.
    struct SurfaceUse
    {
        std::shared_ptr<const ImageContent> content;
        int width = 0;
        int height = 0;
        float scale = 1;
    };
    std::vector<SurfaceUse> surfaces;

    struct ClipState
    {
        PixelRect outerScissor;
        bool stencil = false;
        BoxInstance shape;
    };
    // The clips open while preparing.
    std::vector<ClipState> clipStack;

    // The pass being prepared: its target, its batches, the transform from the units of the list to its pixels, its
    // clips.
    struct PassState
    {
        int target = -1;
        std::size_t pass = 0;
        Transform base;
        PixelRect scissor;
        int depth = 0;
        std::size_t clipBase = 0;
    };
    // U05: a layer open while preparing.
    struct LayerState
    {
        // The pass that draws the layer.
        PassState parent;
        // The pass of the layer (while its mask is drawn).
        PassState content;
        Layer layer;
        // Nothing to draw (outside the scissor): its commands are left out.
        bool skipped = false;
        int target = -1;
        int mask = -1;
        // Local units of the layer → pixels of the parent's target, and → pixels of the layer's target.
        Transform composite;
        Transform toTarget;
        // The area of the layer its target covers (local units).
        Rect region;
    };
    std::vector<LayerState> layerStack;
    // U05: the batches of each pass while preparing (by target, the frame's last).
    std::vector<std::vector<Batch>> passBatches;
};

// The most stencil clips nested; the ones deeper clip only to their bounding box.
inline constexpr int MaxStencilDepth = 255;

// The largest side of an offscreen target; a larger layer is drawn at a lower resolution.
inline constexpr int MaximumTargetSize = 4096;

// The glyphs are rasterized into the atlas (without one they are left out); U05: the images go through the raster
// cache (without one, or without an atlas, they are left out).
void prepareFrame(const RenderList& list,
                  const FrameTarget& target,
                  PreparedFrame& frame,
                  GlyphAtlas* atlas = nullptr,
                  RasterCache* rasters = nullptr);

// The radii reduced in proportion when two corners on a side do not fit in it (CSS), negative ones made 0.
[[nodiscard]] CornerRadii fitRadii(const CornerRadii& radii, float width, float height);

// sRGB with straight alpha → premultiplied in the space (the stops of the gradients).
void colorInSpace(const Color& color, ColorSpace space, float out[4]);

} // namespace ikizama::gui
