#include "render/batcher.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ikizama::gui {

namespace {

// Pixel coordinates are clamped to this before they become integers.
constexpr float PixelLimit = 1 << 24;

float linearFromSrgb(float value)
{
    return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

void premultiplied(const Color& color, float out[4])
{
    out[0] = color.red * color.alpha;
    out[1] = color.green * color.alpha;
    out[2] = color.blue * color.alpha;
    out[3] = color.alpha;
}

void set(float out[4], float x, float y, float z, float w)
{
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}

int toPixel(float value)
{
    return int(std::clamp(value, -PixelLimit, PixelLimit));
}

// The pixels covered, a little at least, by the rectangle (floor/ceil).
PixelRect coveringPixels(const Rect& rect)
{
    if (!(rect.width >= 0) || !(rect.height >= 0)) {
        return {};
    }

    const int left = toPixel(std::floor(rect.x));
    const int top = toPixel(std::floor(rect.y));
    return {left, top, toPixel(std::ceil(rect.right())) - left, toPixel(std::ceil(rect.bottom())) - top};
}

// The pixels whose center is inside the rectangle (its edges rounded), as a snapped box covers them.
PixelRect roundedPixels(const Rect& rect)
{
    if (!(rect.width >= 0) || !(rect.height >= 0)) {
        return {};
    }

    const int left = toPixel(std::round(rect.x));
    const int top = toPixel(std::round(rect.y));
    return {left, top, toPixel(std::round(rect.right())) - left, toPixel(std::round(rect.bottom())) - top};
}

PixelRect intersect(const PixelRect& a, const PixelRect& b)
{
    const int left = std::max(a.x, b.x);
    const int top = std::max(a.y, b.y);
    const int right = std::min(a.x + a.width, b.x + b.width);
    const int bottom = std::min(a.y + a.height, b.y + b.height);

    if (right <= left || bottom <= top) {
        return {};
    }

    return {left, top, right - left, bottom - top};
}

bool overlaps(const PixelRect& a, const Rect& b)
{
    return !intersect(a, coveringPixels(b)).empty();
}

// An edge from local units to a whole pixel and back (a ≠ 0: the scale of the axis).
float snapEdge(float value, float scale, float translation)
{
    return (std::round(scale * value + translation) - translation) / scale;
}

// A width from local units to whole pixels, rounded down (as the browsers do: a border of 1 stays one pixel at 1.5x),
// at least one when it is not zero, and back.
float snapWidth(float width, float scale)
{
    if (!(width > 0)) {
        return 0;
    }

    return std::max(1.0f, std::floor(width * scale + 0.01f)) / scale;
}

// The rectangle snapped to whole pixels; one pixel at least on a side that was not empty.
Rect snapRect(const Rect& rect, const Transform& m)
{
    float left = snapEdge(rect.x, m.a, m.tx);
    float right = snapEdge(rect.right(), m.a, m.tx);
    float top = snapEdge(rect.y, m.d, m.ty);
    float bottom = snapEdge(rect.bottom(), m.d, m.ty);

    if (left == right && rect.width > 0) {
        right = left + 1 / m.a;
    }

    if (top == bottom && rect.height > 0) {
        bottom = top + 1 / m.d;
    }

    return {std::min(left, right), std::min(top, bottom), std::abs(right - left), std::abs(bottom - top)};
}

void setGeometry(BoxInstance& instance, const Rect& rect, const CornerRadii& radii, const Transform& m)
{
    set(instance.rect, rect.x, rect.y, rect.width, rect.height);
    set(instance.linear, m.a, m.b, m.c, m.d);
    set(instance.translation, m.tx, m.ty, 0, 0);
    set(instance.radii, radii.topLeft, radii.topRight, radii.bottomRight, radii.bottomLeft);
}

std::uint32_t info(InstanceKind kind, InstanceFill fill = InstanceFill::Solid, ColorSpace space = ColorSpace::Srgb)
{
    std::uint32_t encodedSpace = 0;

    switch (space) {
        case ColorSpace::Srgb:
            encodedSpace = 0;
            break;
        case ColorSpace::LinearSrgb:
            encodedSpace = 1;
            break;
        case ColorSpace::Oklab:
            encodedSpace = 2;
            break;
    }

    return std::uint32_t(kind) | (std::uint32_t(fill) << 4) | (encodedSpace << 8);
}

bool usable(const Transform& m)
{
    return std::isfinite(m.a) && std::isfinite(m.b) && std::isfinite(m.c) && std::isfinite(m.d) &&
           std::isfinite(m.tx) && std::isfinite(m.ty) && m.a * m.d - m.b * m.c != 0;
}

Rect toRect(const PixelRect& rect)
{
    return {float(rect.x), float(rect.y), float(rect.width), float(rect.height)};
}

Rect grown(const Rect& rect, float margin)
{
    return {rect.x - margin, rect.y - margin, rect.width + 2 * margin, rect.height + 2 * margin};
}

// The size of the texture of a target: rounded up to 64 pixels, so that a layer that changes size a little reuses it.
int textureSide(int side)
{
    return std::max(64, (side + 63) / 64 * 64);
}

class Preparer
{
public:
    Preparer(const RenderList& list,
             const FrameTarget& target,
             PreparedFrame& frame,
             GlyphAtlas* atlas,
             RasterCache* rasters)
        : m_list(list)
        , m_frame(frame)
        , m_atlas(atlas)
        , m_rasters(rasters)
        , m_stencil(target.stencil)
    {
        m_pass.target = -1;
        m_pass.pass = newPass();
        m_pass.base = Transform::scaling(target.scale, target.scale);
        m_pass.scissor = {0, 0, target.width, target.height};
    }

    void run()
    {
        prepareStops();

        for (const RenderList::Command& command : m_list.commands()) {
            const Transform& transform = m_list.transforms()[command.transform];
            const Transform m = m_pass.base * transform;

            switch (command.type) {
                case RenderList::CommandType::Box:
                    box(m_list.boxes()[command.index], m);
                    break;
                case RenderList::CommandType::Shadow:
                    shadow(m_list.shadows()[command.index], m);
                    break;
                case RenderList::CommandType::PushClip:
                    pushClip(m_list.clips()[command.index], m);
                    break;
                case RenderList::CommandType::PopClip:
                    popClip();
                    break;
                case RenderList::CommandType::Glyphs: {
                    const RenderList::GlyphRun& run = m_list.glyphRuns()[command.index];

                    for (const TextGlyph& glyph : m_list.glyphs().subspan(run.first, run.count)) {
                        this->glyph(glyph, m);
                    }

                    break;
                }
                case RenderList::CommandType::Image:
                    image(m_list.imageDraws()[command.index], m);
                    break;
                case RenderList::CommandType::PushLayer:
                    pushLayer(m_list.layers()[command.index], m);
                    break;
                case RenderList::CommandType::PopLayer:
                    popLayer();
                    break;
                case RenderList::CommandType::PushMask:
                    pushMask();
                    break;
                case RenderList::CommandType::PopMask:
                    popMask();
                    break;
            }
        }

        while (!m_layers.empty()) {
            popLayer();
        }

        addPassStep(m_pass);
        flatten();
    }

private:
    using PassState = PreparedFrame::PassState;
    using LayerState = PreparedFrame::LayerState;

    std::size_t newPass()
    {
        if (m_passCount == m_frame.passBatches.size()) {
            m_frame.passBatches.emplace_back();
        }

        m_frame.passBatches[m_passCount].clear();
        return m_passCount++;
    }

    int addTarget(int width, int height)
    {
        width = std::clamp(width, 1, MaximumTargetSize);
        height = std::clamp(height, 1, MaximumTargetSize);
        m_frame.targets.push_back({width, height, textureSide(width), textureSide(height), false});
        return int(m_frame.targets.size() - 1);
    }

    void addPassStep(const PassState& pass)
    {
        FrameStep step;
        step.kind = FrameStep::Kind::Pass;
        step.target = pass.target;
        // The pass, until flatten() puts its batches in their place.
        step.firstBatch = std::uint32_t(pass.pass);
        m_frame.steps.push_back(step);
    }

    void flatten()
    {
        for (FrameStep& step : m_frame.steps) {
            if (step.kind != FrameStep::Kind::Pass) {
                continue;
            }

            const std::vector<Batch>& batches = m_frame.passBatches[step.firstBatch];
            step.firstBatch = std::uint32_t(m_frame.batches.size());
            step.batchCount = std::uint32_t(batches.size());
            m_frame.batches.insert(m_frame.batches.end(), batches.begin(), batches.end());
        }
    }

    void prepareStops()
    {
        for (const RenderList::GradientEntry& entry : m_list.gradients()) {
            const auto stops = m_list.stops().subspan(entry.firstStop, entry.stopCount);

            for (const GradientStop& stop : stops) {
                GpuStop& gpu = m_frame.stops.emplace_back();
                colorInSpace(stop.color, entry.gradient.space, gpu.color);
                set(gpu.offset, stop.offset, 0, 0, 0);
            }
        }
    }

    // The fill of a box or of a colorized image: its color, or its gradient. False when it draws nothing.
    bool fill(BoxInstance& instance, GradientId gradient, const Color& color, InstanceFill& kind, ColorSpace& space)
    {
        kind = InstanceFill::Solid;
        space = ColorSpace::Srgb;

        if (gradient < m_list.gradients().size() && m_list.gradients()[gradient].stopCount > 0) {
            const RenderList::GradientEntry& entry = m_list.gradients()[gradient];

            if (entry.stopCount == 1) {
                premultiplied(m_list.stops()[entry.firstStop].color, instance.fill);
            }
            else {
                const Gradient& g = entry.gradient;
                space = g.space;

                switch (g.kind) {
                    case GradientKind::Linear:
                        kind = InstanceFill::Linear;
                        set(instance.gradient, g.start.x, g.start.y, g.end.x, g.end.y);
                        break;
                    case GradientKind::Radial:
                        kind = InstanceFill::Radial;
                        set(instance.gradient, g.start.x, g.start.y, g.end.x, g.end.y);
                        break;
                    case GradientKind::Conic:
                        kind = InstanceFill::Conic;
                        set(instance.gradient, g.start.x, g.start.y, g.angle, 0);
                        break;
                }

                instance.info[1] = entry.firstStop;
                instance.info[2] = entry.stopCount;
                return true;
            }
        }
        else if (gradient == NoGradient) {
            premultiplied(color, instance.fill);
        }

        return instance.fill[3] > 0;
    }

    void box(const Box& box, const Transform& m)
    {
        if (box.rect.empty() || !usable(m) || m_pass.scissor.empty()) {
            return;
        }

        Rect rect = box.rect;
        BorderWidths border = box.border;

        if (box.snap && m.axisAligned()) {
            rect = snapRect(rect, m);
            border = {snapWidth(border.top, std::abs(m.d)),
                      snapWidth(border.right, std::abs(m.a)),
                      snapWidth(border.bottom, std::abs(m.d)),
                      snapWidth(border.left, std::abs(m.a))};
        }
        else {
            border = {std::max(border.top, 0.0f),
                      std::max(border.right, 0.0f),
                      std::max(border.bottom, 0.0f),
                      std::max(border.left, 0.0f)};
        }

        const bool hasBorder = !border.isZero() && box.borderColor.alpha > 0;
        BoxInstance instance{};
        InstanceFill kind = InstanceFill::Solid;
        ColorSpace space = ColorSpace::Srgb;
        const bool filled = fill(instance, box.gradient, box.fill, kind, space);

        if (!filled && !hasBorder) {
            return;
        }

        if (!overlaps(m_pass.scissor, m.bounds(rect))) {
            return;
        }

        setGeometry(instance, rect, fitRadii(box.radii, rect.width, rect.height), m);

        if (hasBorder) {
            set(instance.edges, border.top, border.right, border.bottom, border.left);
            premultiplied(box.borderColor, instance.border);
        }

        instance.info[0] = info(InstanceKind::Box, kind, space);
        draw(instance);
    }

    void shadow(const Shadow& shadow, const Transform& m)
    {
        if (shadow.rect.empty() || !(shadow.color.alpha > 0) || !usable(m) || m_pass.scissor.empty()) {
            return;
        }

        const float sigma = std::max(shadow.blur, 0.0f) / 2;
        Rect extent = shadow.rect;

        if (!shadow.inset) {
            const float grow = std::max(shadow.spread, 0.0f) + 3 * sigma;
            extent = {std::min(extent.x, extent.x + shadow.offset.x - grow),
                      std::min(extent.y, extent.y + shadow.offset.y - grow),
                      0,
                      0};
            extent.width = std::max(shadow.rect.right(), shadow.rect.right() + shadow.offset.x + grow) - extent.x;
            extent.height = std::max(shadow.rect.bottom(), shadow.rect.bottom() + shadow.offset.y + grow) - extent.y;
        }

        if (!overlaps(m_pass.scissor, m.bounds(extent))) {
            return;
        }

        BoxInstance instance{};
        setGeometry(instance, shadow.rect, fitRadii(shadow.radii, shadow.rect.width, shadow.rect.height), m);
        set(instance.edges, sigma, shadow.spread, shadow.offset.x, shadow.offset.y);
        premultiplied(shadow.color, instance.fill);
        instance.info[0] = info(shadow.inset ? InstanceKind::InnerShadow : InstanceKind::OuterShadow);
        draw(instance);
    }

    // A glyph: with a scale that keeps it upright and the same on both axes, drawn in pixels, its baseline on a whole
    // pixel and its pen on a quarter of one (the atlas has a raster per subpixel step): sharp. Otherwise (rotated,
    // stretched or very large) a raster at the scale of the transform, drawn transformed and filtered.
    void glyph(const TextGlyph& glyph, const Transform& m)
    {
        if (m_atlas == nullptr || !(glyph.color.alpha > 0) || !(glyph.size > 0) || !usable(m) ||
            m_pass.scissor.empty() || glyph.font >= m_list.fonts().size()) {
            return;
        }

        const std::shared_ptr<Font>& font = m_list.fonts()[glyph.font];
        const bool upright = m.axisAligned() && m.a > 0 && m.d > 0 && std::abs(m.a - m.d) <= 1e-4f * m.a;
        const float scale = upright ? m.a : std::sqrt(std::abs(m.a * m.d - m.b * m.c));
        const float pixelSize = glyph.size * scale;

        if (!(pixelSize >= 1) || !std::isfinite(pixelSize)) {
            return;
        }

        BoxInstance instance{};
        Transform transform;
        int page = -1;
        const float pageSize = float(m_atlas->pageSize());

        if (upright && pixelSize <= GlyphAtlas::MaximumPixelSize) {
            const Point pen = m.apply(glyph.position);
            const float steps = float(GlyphAtlas::SubpixelSteps);
            const float quarters = std::floor(std::clamp(pen.x, -PixelLimit, PixelLimit) * steps + 0.5f);
            const float whole = std::floor(quarters / steps);
            const int step = int(quarters - whole * steps);
            const GlyphAtlas::Entry& entry = m_atlas->glyph(font, glyph.glyph, pixelSize, step);

            if (entry.page < 0) {
                return;
            }

            const Rect rect{whole + float(entry.left),
                            std::round(std::clamp(pen.y, -PixelLimit, PixelLimit)) + float(entry.top),
                            float(entry.width),
                            float(entry.height)};
            if (!overlaps(m_pass.scissor, rect)) {
                return;
            }

            setGeometry(instance, rect, {}, transform);
            page = entry.page;
            set(instance.radii,
                float(entry.x) / pageSize,
                float(entry.y) / pageSize,
                float(entry.x + entry.width) / pageSize,
                float(entry.y + entry.height) / pageSize);
            instance.info[1] = entry.color ? 1 : 0;
        }
        else {
            const float rasterSize = std::min(pixelSize, GlyphAtlas::MaximumPixelSize);
            const GlyphAtlas::Entry& entry = m_atlas->glyph(font, glyph.glyph, rasterSize, 0);

            if (entry.page < 0) {
                return;
            }

            // Pixels of the raster per local unit.
            const float density = rasterSize / glyph.size;
            const Rect rect{glyph.position.x + float(entry.left) / density,
                            glyph.position.y + float(entry.top) / density,
                            float(entry.width) / density,
                            float(entry.height) / density};
            if (!overlaps(m_pass.scissor, m.bounds(rect))) {
                return;
            }

            setGeometry(instance, rect, {}, m);
            page = entry.page;
            set(instance.radii,
                float(entry.x) / pageSize,
                float(entry.y) / pageSize,
                float(entry.x + entry.width) / pageSize,
                float(entry.y + entry.height) / pageSize);
            instance.info[1] = entry.color ? 1 : 0;
        }

        premultiplied(glyph.color, instance.fill);
        instance.info[0] = info(InstanceKind::Glyph);
        draw(instance, textureIndex({TextureReference::Kind::Page, std::uint32_t(page)}), Sampler::Linear);
    }

    // U05: an image. A vector content is rasterized at the scale of its rectangle on the target (a snapped rectangle:
    // its whole pixels, so that an icon is as sharp as its raster).
    void image(const ImageDraw& draw, const Transform& m)
    {
        if (draw.rect.empty() || !usable(m) || m_pass.scissor.empty() || draw.content >= m_list.images().size()) {
            return;
        }

        const std::shared_ptr<const ImageContent>& content = m_list.images()[draw.content];
        const bool surface = content->kind() == ImageContent::Kind::Surface;

        if (!surface && (m_atlas == nullptr || m_rasters == nullptr)) {
            return;
        }

        const bool tile = draw.tile && draw.tileSize.width > 0 && draw.tileSize.height > 0;
        const Rect source = tile || draw.source.empty() ? content->bounds() : draw.source;

        if (source.empty()) {
            return;
        }

        BoxInstance instance{};
        InstanceFill kind = InstanceFill::Solid;
        ColorSpace space = ColorSpace::Srgb;

        if (draw.colorize) {
            if (!fill(instance, tile ? NoGradient : draw.gradient, draw.color, kind, space)) {
                return;
            }
        }
        else {
            if (!(draw.color.alpha > 0)) {
                return;
            }

            premultiplied(draw.color, instance.fill);
        }

        Rect rect = draw.rect;

        if (draw.snap && m.axisAligned()) {
            rect = snapRect(rect, m);
        }

        if (!overlaps(m_pass.scissor, m.bounds(rect))) {
            return;
        }

        if (surface) {
            // U30: a texture of the size of the rectangle on the target, which the content's painter draws.
            const float scaleX = std::hypot(m.a, m.b);
            const float scaleY = std::hypot(m.c, m.d);
            const auto pixels = [](float size) {
                return std::clamp(int(std::lround(size)), 1, ImageContent::MaximumRasterSize);
            };
            const std::uint32_t index = surfaceIndex(
                content, pixels(rect.width * scaleX), pixels(rect.height * scaleY), std::max(scaleX, scaleY));
            setGeometry(instance, rect, fitRadii(draw.radii, rect.width, rect.height), m);
            set(instance.edges, source.x, source.y, source.right(), source.bottom());
            instance.info[0] = info(InstanceKind::Image, kind, space) | (draw.colorize ? InstanceColorize : 0);
            this->draw(instance,
                       textureIndex({TextureReference::Kind::Surface, index}),
                       draw.sampling == ImageSampling::Pixelated ? Sampler::Nearest : Sampler::Linear);
            return;
        }

        // Pixels of the target per unit of the content.
        const Size copy = tile ? draw.tileSize : Size{rect.width, rect.height};
        float scaleX = std::hypot(m.a, m.b) * copy.width / source.width;
        float scaleY = std::hypot(m.c, m.d) * copy.height / source.height;
        std::optional<RasterCache::Placement> placement;

        if (content->kind() == ImageContent::Kind::Bitmap) {
            placement = m_rasters->bitmap(content, tile, *m_atlas);
        }
        else {
            if (tile) {
                // A copy is whole pixels: the texture repeats exactly.
                scaleX = std::max(1.0f, std::round(source.width * scaleX)) / source.width;
                scaleY = std::max(1.0f, std::round(source.height * scaleY)) / source.height;
            }

            const auto quantized = [](float scale) {
                // Scales a hair apart share a raster.
                return std::round(scale * 4096.0f) / 4096.0f;
            };
            placement = m_rasters->vector(*content, quantized(scaleX), quantized(scaleY), source, tile, *m_atlas);
        }

        if (!placement || placement->bounds.empty()) {
            return;
        }

        TextureReference texture;
        float textureWidth = 0;
        float textureHeight = 0;

        if (placement->page >= 0) {
            texture = {TextureReference::Kind::Page, std::uint32_t(placement->page)};
            textureWidth = textureHeight = float(m_atlas->pageSize());
        }
        else {
            texture = {TextureReference::Kind::Slot, std::uint32_t(placement->slot)};
            textureWidth = float(placement->width);
            textureHeight = float(placement->height);
        }

        const Rect& covered = placement->bounds;
        const auto u = [&](float x) {
            return (float(placement->x) + (x - covered.x) / covered.width * float(placement->width)) / textureWidth;
        };
        const auto v = [&](float y) {
            return (float(placement->y) + (y - covered.y) / covered.height * float(placement->height)) / textureHeight;
        };
        setGeometry(instance, rect, fitRadii(draw.radii, rect.width, rect.height), m);
        std::uint32_t flags = draw.colorize ? InstanceColorize : 0;

        if (tile) {
            flags |= InstanceTile;
            set(instance.edges, 0, 0, 1, 1);
            set(instance.gradient, rect.x, rect.y, draw.tileSize.width, draw.tileSize.height);
        }
        else {
            set(instance.edges, u(source.x), v(source.y), u(source.right()), v(source.bottom()));
        }

        instance.info[0] = info(InstanceKind::Image, kind, space) | flags;
        const bool pixelated = draw.sampling == ImageSampling::Pixelated;
        const Sampler sampler = tile ? (pixelated ? Sampler::NearestRepeat : Sampler::LinearRepeat)
                                     : (pixelated ? Sampler::Nearest : Sampler::Linear);
        this->draw(instance, textureIndex(texture), sampler);
    }

    // U05: a layer. Under a transform that keeps it aligned, its target is the part of the parent's pixels it covers
    // (its content drawn exactly as without the layer); otherwise it is drawn in its own units at the scale of the
    // transform, and its target is drawn transformed.
    void pushLayer(const Layer& layer, const Transform& m)
    {
        LayerState state;
        state.parent = m_pass;
        state.layer = layer;
        state.composite = m;
        const float margin = layer.effect.margin();
        Rect region;

        if (usable(m) && !layer.rect.empty() && layer.opacity > 0 && !m_pass.scissor.empty()) {
            // The part that can be seen: the scissor mapped back, grown by the effects (a blur reads around it).
            const Rect visible = grown(m.inverted().bounds(toRect(m_pass.scissor)), margin);
            region = grown(layer.rect, margin).intersected(visible);
        }

        if (region.empty()) {
            state.skipped = true;
            m_pass.scissor = {};
            m_layers.push_back(state);
            return;
        }

        int width = 0;
        int height = 0;

        if (m.axisAligned() && m.a > 0 && m.d > 0) {
            const PixelRect pixels = coveringPixels(m.bounds(region));

            if (pixels.empty()) {
                state.skipped = true;
                m_pass.scissor = {};
                m_layers.push_back(state);
                return;
            }

            width = pixels.width;
            height = pixels.height;
            state.toTarget = Transform::translation(-float(pixels.x), -float(pixels.y)) * m;
            region = m.inverted().bounds(toRect(pixels));
        }
        else {
            float scaleX = std::hypot(m.a, m.b);
            float scaleY = std::hypot(m.c, m.d);
            width = int(std::ceil(region.width * scaleX));
            height = int(std::ceil(region.height * scaleY));

            if (width > MaximumTargetSize) {
                scaleX *= float(MaximumTargetSize) / float(width);
                width = MaximumTargetSize;
            }

            if (height > MaximumTargetSize) {
                scaleY *= float(MaximumTargetSize) / float(height);
                height = MaximumTargetSize;
            }

            state.toTarget = Transform::scaling(scaleX, scaleY) * Transform::translation(-region.x, -region.y);
        }

        state.region = region;
        state.target = addTarget(width, height);

        PassState pass;
        pass.target = state.target;
        pass.pass = newPass();
        // The units of the list → the parent's pixels → the local units of the layer → its target's pixels.
        pass.base = state.toTarget * m.inverted() * m_pass.base;
        pass.scissor = {
            0, 0, m_frame.targets[std::size_t(state.target)].width, m_frame.targets[std::size_t(state.target)].height};
        if (cutsContent(layer.effect)) {
            // Nothing outside the rectangle of the layer; its corners are cut by popLayer().
            pass.scissor = intersect(pass.scissor, coveringPixels(state.toTarget.bounds(layer.rect)));
        }

        pass.clipBase = m_frame.clipStack.size();
        state.content = pass;
        m_layers.push_back(state);
        m_pass = pass;
    }

    void endClips()
    {
        while (m_frame.clipStack.size() > m_pass.clipBase) {
            popClip();
        }
    }

    void pushMask()
    {
        if (m_layers.empty() || m_layers.back().skipped || m_layers.back().mask >= 0 ||
            m_pass.pass != m_layers.back().content.pass) {
            return;
        }

        LayerState& state = m_layers.back();
        endClips();
        state.content = m_pass;
        // A copy: addTarget() may move the targets.
        const OffscreenTarget target = m_frame.targets[std::size_t(state.target)];
        state.mask = addTarget(target.width, target.height);
        PassState pass;
        pass.target = state.mask;
        pass.pass = newPass();
        pass.base = state.content.base;
        pass.scissor = {0, 0, target.width, target.height};
        pass.clipBase = m_frame.clipStack.size();
        m_pass = pass;
    }

    void popMask()
    {
        if (m_layers.empty() || m_layers.back().mask < 0 || m_pass.target != m_layers.back().mask) {
            return;
        }

        LayerState& state = m_layers.back();
        endClips();
        addPassStep(m_pass);
        m_pass = state.content;
        // The whole target multiplied by the mask.
        const OffscreenTarget& mask = m_frame.targets[std::size_t(state.mask)];
        BoxInstance instance{};
        setGeometry(instance, {0, 0, float(mask.width), float(mask.height)}, {}, Transform{});
        set(instance.edges,
            0,
            0,
            float(mask.width) / float(mask.textureWidth),
            float(mask.height) / float(mask.textureHeight));
        set(instance.fill, 1, 1, 1, 1);
        instance.info[0] = info(InstanceKind::Image);
        const PixelRect scissor = m_pass.scissor;
        m_pass.scissor = {0, 0, mask.width, mask.height};
        addBatch(BatchKind::Mask,
                 instance,
                 std::uint8_t(m_pass.depth),
                 textureIndex({TextureReference::Kind::Target, std::uint32_t(state.mask)}),
                 Sampler::Linear);
        m_pass.scissor = scissor;
    }

    // A blur of a target: halved while the blur is wide (a blur of a few pixels on the halves looks the same), then
    // along x and y. The target of the result.
    int blurred(int source, float sigma)
    {
        int current = source;

        for (int halvings = 0; sigma > 3 && halvings < 6; ++halvings) {
            const OffscreenTarget& from = m_frame.targets[std::size_t(current)];

            if (from.width < 4 || from.height < 4) {
                break;
            }

            const int half = addTarget((from.width + 1) / 2, (from.height + 1) / 2);
            m_frame.steps.push_back({FrameStep::Kind::Reduce, half, 0, 0, current, 0});
            current = half;
            sigma /= 2;
        }

        // A copy: addTarget() may move the targets.
        const OffscreenTarget reduced = m_frame.targets[std::size_t(current)];
        const int across = addTarget(reduced.width, reduced.height);
        m_frame.steps.push_back({FrameStep::Kind::BlurX, across, 0, 0, current, sigma});
        const int done = addTarget(reduced.width, reduced.height);
        m_frame.steps.push_back({FrameStep::Kind::BlurY, done, 0, 0, across, sigma});
        return done;
    }

    // A layer with rounded corners and a shadow cuts its content in its target: the shadow is the content's.
    static bool cutsContent(const LayerEffect& effect)
    {
        return !effect.radii.isZero() && effect.hasShadow();
    }

    // An instance that draws a rectangle of the layer (local units) from a target that covers the layer's region
    // (reduced or not), with the transform of the composite.
    BoxInstance layerInstance(const LayerState& state, int target, const Rect& rect, const CornerRadii& radii)
    {
        const OffscreenTarget& texture = m_frame.targets[std::size_t(target)];
        const OffscreenTarget& full = m_frame.targets[std::size_t(state.target)];
        // A reduced target covers the region with fewer pixels.
        const float shrinkX = float(texture.width) / float(full.width);
        const float shrinkY = float(texture.height) / float(full.height);
        const Rect pixels = state.toTarget.bounds(rect);
        BoxInstance instance{};
        setGeometry(instance, rect, fitRadii(radii, rect.width, rect.height), state.composite);
        set(instance.edges,
            pixels.x * shrinkX / float(texture.textureWidth),
            pixels.y * shrinkY / float(texture.textureHeight),
            pixels.right() * shrinkX / float(texture.textureWidth),
            pixels.bottom() * shrinkY / float(texture.textureHeight));
        return instance;
    }

    void popLayer()
    {
        if (m_layers.empty()) {
            return;
        }

        if (m_layers.back().mask >= 0 && m_pass.target == m_layers.back().mask) {
            popMask();
        }

        const LayerState state = m_layers.back();
        m_layers.pop_back();

        if (state.skipped) {
            m_pass = state.parent;
            return;
        }

        endClips();
        const LayerEffect& effect = state.layer.effect;
        const bool cut = cutsContent(effect);

        if (cut) {
            // The content × the rounded rectangle (antialiased), so the shadow has its corners.
            const Rect& rect = state.layer.rect;
            BoxInstance instance{};
            setGeometry(instance, rect, fitRadii(effect.radii, rect.width, rect.height), state.toTarget);
            set(instance.fill, 1, 1, 1, 1);
            instance.info[0] = info(InstanceKind::Box);
            addBatch(BatchKind::Mask, instance, std::uint8_t(m_pass.depth));
        }

        addPassStep(m_pass);
        m_pass = state.parent;
        // Pixels of the target per local unit.
        const float density =
            std::sqrt(std::abs(state.toTarget.a * state.toTarget.d - state.toTarget.b * state.toTarget.c));
        const float opacity = std::clamp(state.layer.opacity, 0.0f, 1.0f);

        if (effect.hasShadow()) {
            const int shadow =
                effect.shadowBlur > 0 ? blurred(state.target, effect.shadowBlur / 2 * density) : state.target;
            Rect rect = state.region;
            BoxInstance instance = layerInstance(state, shadow, rect, {});
            // The shadow is the region moved by the offset.
            instance.rect[0] += effect.shadowOffset.x;
            instance.rect[1] += effect.shadowOffset.y;
            premultiplied(effect.shadowColor.withAlpha(effect.shadowColor.alpha * opacity), instance.fill);
            instance.info[0] = info(InstanceKind::Image) | InstanceColorize;
            draw(instance, textureIndex({TextureReference::Kind::Target, std::uint32_t(shadow)}), Sampler::Linear);
        }

        const int content = effect.blur > 0 ? blurred(state.target, effect.blur * density) : state.target;
        const bool rounded = !effect.radii.isZero();
        const Rect rect = rounded ? state.layer.rect.intersected(state.region) : state.region;

        if (rect.empty()) {
            return;
        }

        // Content already cut keeps its edges (cut twice, they would be thinner).
        BoxInstance instance = layerInstance(state, content, rect, cut ? CornerRadii{} : effect.radii);
        set(instance.fill, opacity, opacity, opacity, opacity);
        InstanceFill kind = InstanceFill::Solid;

        if (effect.hasColorMatrix) {
            kind = InstanceFill::ColorMatrix;
            instance.info[1] = std::uint32_t(m_frame.stops.size());
            const auto& c = effect.colorMatrix;
            GpuStop rows[3]{};
            set(rows[0].color, c[0], c[1], c[2], c[3]);
            set(rows[0].offset, c[5], c[6], c[7], c[8]);
            set(rows[1].color, c[10], c[11], c[12], c[13]);
            set(rows[1].offset, c[15], c[16], c[17], c[18]);
            set(rows[2].color, c[4], c[9], c[14], c[19]);
            m_frame.stops.insert(m_frame.stops.end(), std::begin(rows), std::end(rows));
        }

        instance.info[0] = info(InstanceKind::Image, kind);
        draw(instance, textureIndex({TextureReference::Kind::Target, std::uint32_t(content)}), Sampler::Linear);
    }

    void pushClip(const RenderList::Clip& clip, const Transform& m)
    {
        PreparedFrame::ClipState state{m_pass.scissor, false, {}};

        if (!usable(m) || clip.rect.empty()) {
            m_pass.scissor = {};
        }
        else if (m.axisAligned() && clip.radii.isZero()) {
            m_pass.scissor = intersect(m_pass.scissor, roundedPixels(m.bounds(clip.rect)));
        }
        else {
            m_pass.scissor = intersect(m_pass.scissor, coveringPixels(m.bounds(clip.rect)));

            if (!m_pass.scissor.empty() && m_stencil && m_pass.depth < MaxStencilDepth) {
                state.stencil = true;
                setGeometry(state.shape, clip.rect, fitRadii(clip.radii, clip.rect.width, clip.rect.height), m);
                state.shape.info[0] = info(InstanceKind::Clip);
                addBatch(BatchKind::ClipIncrement, state.shape, std::uint8_t(m_pass.depth));
                ++m_pass.depth;

                if (m_pass.target < 0) {
                    m_frame.usesStencil = true;
                }
                else {
                    m_frame.targets[std::size_t(m_pass.target)].stencil = true;
                }
            }
        }

        m_frame.clipStack.push_back(state);
    }

    void popClip()
    {
        // A pop without its push in this pass is ignored.
        if (m_frame.clipStack.size() <= m_pass.clipBase) {
            return;
        }

        const PreparedFrame::ClipState& state = m_frame.clipStack.back();

        if (state.stencil) {
            addBatch(BatchKind::ClipDecrement, state.shape, std::uint8_t(m_pass.depth));
            --m_pass.depth;
        }

        m_pass.scissor = state.outerScissor;
        m_frame.clipStack.pop_back();
    }

    // U30: the surface in the frame, once (the size of its first draw).
    std::uint32_t surfaceIndex(const std::shared_ptr<const ImageContent>& content, int width, int height, float scale)
    {
        for (std::size_t i = 0; i < m_frame.surfaces.size(); ++i) {
            if (m_frame.surfaces[i].content == content) {
                return std::uint32_t(i);
            }
        }

        m_frame.surfaces.push_back({content, width, height, scale});
        return std::uint32_t(m_frame.surfaces.size() - 1);
    }

    // The index of a texture in the frame's (added when new).
    int textureIndex(const TextureReference& texture)
    {
        if (m_lastTexture >= 0 && m_frame.textures[std::size_t(m_lastTexture)] == texture) {
            return m_lastTexture;
        }

        for (std::size_t i = m_frame.textures.size(); i-- > 0;) {
            if (m_frame.textures[i] == texture) {
                m_lastTexture = int(i);
                return m_lastTexture;
            }
        }

        m_frame.textures.push_back(texture);
        m_lastTexture = int(m_frame.textures.size() - 1);
        return m_lastTexture;
    }

    void draw(const BoxInstance& instance, int texture = -1, Sampler sampler = Sampler::Linear)
    {
        const auto index = std::uint32_t(m_frame.instances.size());
        std::vector<Batch>& batches = m_frame.passBatches[m_pass.pass];

        if (!batches.empty()) {
            Batch& last = batches.back();

            if (last.kind == BatchKind::Draw && last.scissor == m_pass.scissor &&
                last.stencilReference == m_pass.depth && last.firstInstance + last.instanceCount == index &&
                (texture < 0 || last.texture < 0 || (last.texture == texture && last.sampler == sampler))) {
                m_frame.instances.push_back(instance);
                ++last.instanceCount;

                if (texture >= 0) {
                    last.texture = texture;
                    last.sampler = sampler;
                }

                return;
            }
        }

        addBatch(BatchKind::Draw, instance, std::uint8_t(m_pass.depth), texture, sampler);
    }

    void addBatch(BatchKind kind,
                  const BoxInstance& instance,
                  std::uint8_t reference,
                  int texture = -1,
                  Sampler sampler = Sampler::Linear)
    {
        m_frame.passBatches[m_pass.pass].push_back(
            {kind, std::uint32_t(m_frame.instances.size()), 1, m_pass.scissor, reference, texture, sampler});
        m_frame.instances.push_back(instance);
    }

    const RenderList& m_list;
    PreparedFrame& m_frame;
    GlyphAtlas* m_atlas;
    RasterCache* m_rasters;
    bool m_stencil;
    PassState m_pass;
    std::size_t m_passCount = 0;
    // U06: in the frame, so that its memory is kept from frame to frame.
    std::vector<LayerState>& m_layers = m_frame.layerStack;
    int m_lastTexture = -1;
};

} // namespace

CornerRadii fitRadii(const CornerRadii& radii, float width, float height)
{
    CornerRadii result{std::max(radii.topLeft, 0.0f),
                       std::max(radii.topRight, 0.0f),
                       std::max(radii.bottomRight, 0.0f),
                       std::max(radii.bottomLeft, 0.0f)};
    float factor = 1;
    const auto fit = [&](float side, float first, float second) {
        if (first + second > side) {
            factor = std::min(factor, side / (first + second));
        }
    };
    fit(width, result.topLeft, result.topRight);
    fit(width, result.bottomLeft, result.bottomRight);
    fit(height, result.topLeft, result.bottomLeft);
    fit(height, result.topRight, result.bottomRight);

    if (factor < 1) {
        result.topLeft *= factor;
        result.topRight *= factor;
        result.bottomRight *= factor;
        result.bottomLeft *= factor;
    }

    return result;
}

void colorInSpace(const Color& color, ColorSpace space, float out[4])
{
    float r = color.red;
    float g = color.green;
    float b = color.blue;

    if (space != ColorSpace::Srgb) {
        r = linearFromSrgb(r);
        g = linearFromSrgb(g);
        b = linearFromSrgb(b);
    }

    if (space == ColorSpace::Oklab) {
        // Björn Ottosson, "A perceptual color space for image processing" (2020).
        const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
        const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
        const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
        r = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
        g = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
        b = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
    }

    premultiplied({r, g, b, color.alpha}, out);
}

void prepareFrame(
    const RenderList& list, const FrameTarget& target, PreparedFrame& frame, GlyphAtlas* atlas, RasterCache* rasters)
{
    frame.instances.clear();
    frame.stops.clear();
    frame.batches.clear();
    frame.clipStack.clear();
    frame.layerStack.clear();
    frame.usesStencil = false;
    frame.textures.clear();
    frame.targets.clear();
    frame.surfaces.clear();
    frame.steps.clear();
    Preparer(list, target, frame, atlas, rasters).run();
}

} // namespace ikizama::gui
