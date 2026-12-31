#pragma once

// U03: the commands of a frame of a window (docs/rendering.md), in logical units: what the VM thread builds (the items
// from U07) and the render thread draws. Boxes (rounded rectangles with a border and a solid or gradient fill),
// shadows, glyphs (U04: the text of a TextLayout, rasterized by the render thread at the scale of the screen),
// transforms and clips, in the order of drawing (painter's order: the item tree gives it, sorted by z and
// then by the order of the tree). A list is cleared and filled again, keeping its memory: no allocation per frame
// once its sizes are reached. U05: images (bitmaps, SVG documents and paths: render/imagecontent.h) and offscreen
// layers (group opacity, antialiased rounded clips, blur, a shadow of the group, a color matrix, a mask).
#include "render/color.h"
#include "render/geometry.h"
#include "render/imagecontent.h"
#include "text/font.h"

#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <vector>

namespace ikizama::gui {

struct GradientStop
{
    // 0–1 along the gradient.
    float offset = 0;
    Color color;
};

enum class GradientKind {
    Linear,
    Radial,
    // Around a center, clockwise from the top.
    Conic,
};

// The geometry of a gradient, in the local units of the boxes that use it; before the first stop and after the last
// one the gradient keeps their colors.
struct Gradient
{
    GradientKind kind = GradientKind::Linear;
    // Linear: the point of the offset 0; radial and conic: the center.
    Point start;
    // Linear: the point of the offset 1; radial: the radii along x and y (an ellipse).
    Point end;
    // Conic: the angle of the offset 0, in radians clockwise from the top.
    float angle = 0;
    ColorSpace space = ColorSpace::Oklab;

    [[nodiscard]] static Gradient linear(Point from, Point to, ColorSpace space = ColorSpace::Oklab)
    {
        return {GradientKind::Linear, from, to, 0, space};
    }
    [[nodiscard]] static Gradient radial(Point center,
                                         float radiusX,
                                         float radiusY,
                                         ColorSpace space = ColorSpace::Oklab)
    {
        return {GradientKind::Radial, center, {radiusX, radiusY}, 0, space};
    }
    [[nodiscard]] static Gradient conic(Point center, float angle, ColorSpace space = ColorSpace::Oklab)
    {
        return {GradientKind::Conic, center, {}, angle, space};
    }
};

using GradientId = std::uint32_t;
inline constexpr GradientId NoGradient = std::numeric_limits<GradientId>::max();

// A rounded rectangle with a border. The fill covers the inside of the border; the border is drawn over the edge of
// the rectangle, inside it (its widths are part of the rectangle). Radii larger than the sides allow are reduced in
// proportion, as CSS does.
struct Box
{
    Rect rect;
    CornerRadii radii;
    Color fill = Color::transparent();
    // A gradient of the same list instead of the color of the fill.
    GradientId gradient = NoGradient;
    BorderWidths border;
    Color borderColor = Color::transparent();
    // With a transform that keeps the rectangles aligned (a scale and a translation): the edges on whole pixels and
    // the widths of the border whole pixels (rounded down, at least one), sharp at any scale of the display.
    bool snap = true;
};

// The shadow of a rounded rectangle, as the box-shadow of CSS: the rectangle moved by the offset, grown by the spread
// and blurred by a Gaussian whose standard deviation is half the blur. An outer shadow is drawn only outside the
// rectangle (draw it before its box); an inset one inside it (draw it after the fill, before anything over the box).
struct Shadow
{
    Rect rect;
    CornerRadii radii;
    Color color;
    Point offset;
    float blur = 0;
    float spread = 0;
    bool inset = false;
};

// U04: a glyph to draw: its pen on the baseline and its size (local units), its color (straight alpha; a color glyph
// takes only its alpha).
struct TextGlyph
{
    std::uint32_t glyph = 0;
    // In RenderList::fonts().
    std::uint16_t font = 0;
    Point position;
    float size = 0;
    Color color;
};

// U05: how the pixels of an image are read when it is scaled.
enum class ImageSampling : std::uint8_t {
    // Filtered (bilinear, with mipmaps when a large bitmap is drawn smaller).
    Smooth,
    // The nearest pixel: pixel art stays sharp.
    Pixelated,
};

// U05: an image: a content of the list (a bitmap, an SVG document, a path) drawn into a rectangle, with rounded
// corners. A vector content is rasterized at the scale of the screen; a bitmap is sampled.
struct ImageDraw
{
    Rect rect;
    // The part of the content drawn into the rectangle, in its units; empty: all of it (ImageContent::bounds()).
    Rect source;
    CornerRadii radii;
    // Multiplies the pixels (white: as they are, its alpha an opacity); with colorize, the color they are painted with.
    Color color{1, 1, 1, 1};
    // With colorize: a gradient of the list instead of the color (the fill of a path).
    GradientId gradient = NoGradient;
    // The content is a coverage (its alpha) painted with the color or the gradient: a monochrome icon, a path.
    bool colorize = false;
    // The content repeated in the rectangle, a copy every tileSize (local units) from its top left; the source is all
    // of the content.
    bool tile = false;
    Size tileSize;
    ImageSampling sampling = ImageSampling::Smooth;
    // With a transform that keeps the rectangles aligned: the edges on whole pixels (as the boxes).
    bool snap = true;
    // In RenderList::images().
    std::uint16_t content = 0;
};

// U05: what a layer does to its content before it is drawn (each one optional).
struct LayerEffect
{
    // The corners of the layer, antialiased (a rounded clip of the content).
    CornerRadii radii;
    // A Gaussian blur of the content: its standard deviation in local units (CSS's blur()).
    float blur = 0;
    // A shadow of the content (its alpha) under it: transparent for none. The blur as the one of a box shadow (twice
    // the standard deviation).
    Color shadowColor = Color::transparent();
    Point shadowOffset;
    float shadowBlur = 0;
    // A color matrix of the straight colors: each row (red, green, blue, alpha) multiplies (r, g, b, a, 1).
    bool hasColorMatrix = false;
    std::array<float, 20> colorMatrix{1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0};

    friend bool operator==(const LayerEffect&, const LayerEffect&) = default;

    [[nodiscard]] bool hasShadow() const
    {
        return shadowColor.alpha > 0;
    }
    // How far outside the layer its effects draw (local units).
    [[nodiscard]] float margin() const;
};

// U05: a layer: what is drawn between pushLayer() and popLayer() goes into an offscreen target the size of the
// rectangle (what is outside it is cut), then onto what is under it with its opacity and effects: the content of a
// layer with an opacity does not show through itself (group opacity).
struct Layer
{
    Rect rect;
    float opacity = 1;
    LayerEffect effect;
};

class TextLayout;

class RenderList
{
public:
    enum class CommandType : std::uint8_t {
        Box,
        Shadow,
        PushClip,
        PopClip,
        // U04: glyphs()[index of the run].
        Glyphs,
        // U05: imageDraws()[index].
        Image,
        // U05: layers()[index] begins; PopLayer ends the innermost one.
        PushLayer,
        PopLayer,
        // U05: the mask of the innermost layer: what is drawn until PopMask, its alpha multiplies the content of the
        // layer (outside what it draws the layer is transparent).
        PushMask,
        PopMask,
    };
    struct Command
    {
        CommandType type;
        // In boxes(), shadows() or clips() by the type (PopClip: none).
        std::uint32_t index;
        // In transforms(): the transform in effect.
        std::uint32_t transform;
    };
    struct Clip
    {
        Rect rect;
        CornerRadii radii;
    };
    struct GlyphRun
    {
        std::uint32_t first;
        std::uint32_t count;
    };
    struct GradientEntry
    {
        Gradient gradient;
        // In stops(): sorted, offsets 0–1.
        std::uint32_t firstStop;
        std::uint32_t stopCount;
    };

    RenderList()
    {
        clear();
    }

    // Empties the list, keeping its memory.
    void clear();
    [[nodiscard]] bool empty() const
    {
        return m_commands.empty();
    }

    // A gradient for the boxes drawn after it. The offsets are clamped to 0–1 and an offset smaller than the one before
    // it takes that one (CSS).
    GradientId addGradient(const Gradient& gradient, std::span<const GradientStop> stops);
    void drawBox(const Box& box);
    void drawShadow(const Shadow& shadow);
    // U04: a laid out text, its top left at the origin: its underlines, its glyphs, its strikethroughs (CSS order),
    // the alpha of their colors multiplied by the opacity.
    void drawText(const TextLayout& layout, Point origin, float opacity = 1);
    // Glyphs of a font, in the order given, as one run.
    void drawGlyphs(const std::shared_ptr<Font>& font, std::span<const TextGlyph> glyphs);
    // U05: an image of a content (draw.content is set here).
    void drawImage(const std::shared_ptr<const ImageContent>& content, ImageDraw draw);
    // U05: what follows goes into a layer until popLayer() (layers nest).
    void pushLayer(const Layer& layer);
    void popLayer();
    // U05: what follows is the mask of the innermost layer until popMask(): call them once before its popLayer().
    void pushMask();
    void popMask();
    // The transform applies to what follows (in the local units of the transform in effect) until popTransform().
    void pushTransform(const Transform& transform);
    void popTransform();
    // What follows is drawn only inside the rectangle (in the units of the transform in effect, rounded by the radii)
    // until popClip(); clips nest. A rectangle with no radii under a transform that keeps it aligned is a scissor,
    // otherwise the stencil (pixels in or out, no antialiasing on the edge of the clip).
    void pushClip(const Rect& rect, const CornerRadii& radii = {});
    void popClip();
    // U07: the commands of another list, drawn under the transform in effect, the alpha of their colors (fills,
    // borders, gradient stops, shadows, glyphs) multiplied by the opacity; its clips left open are closed at its end.
    // The scene graph of a window is flattened into one list this way (scenegraph.h).
    void append(const RenderList& other, float opacity = 1);

    [[nodiscard]] std::span<const Command> commands() const
    {
        return m_commands;
    }
    [[nodiscard]] std::span<const Box> boxes() const
    {
        return m_boxes;
    }
    [[nodiscard]] std::span<const Shadow> shadows() const
    {
        return m_shadows;
    }
    [[nodiscard]] std::span<const Clip> clips() const
    {
        return m_clips;
    }
    [[nodiscard]] std::span<const Transform> transforms() const
    {
        return m_transforms;
    }
    [[nodiscard]] std::span<const GlyphRun> glyphRuns() const
    {
        return m_glyphRuns;
    }
    [[nodiscard]] std::span<const TextGlyph> glyphs() const
    {
        return m_glyphs;
    }
    [[nodiscard]] std::span<const std::shared_ptr<Font>> fonts() const
    {
        return m_fonts;
    }
    [[nodiscard]] std::span<const GradientEntry> gradients() const
    {
        return m_gradients;
    }
    [[nodiscard]] std::span<const GradientStop> stops() const
    {
        return m_stops;
    }
    [[nodiscard]] std::span<const ImageDraw> imageDraws() const
    {
        return m_imageDraws;
    }
    [[nodiscard]] std::span<const std::shared_ptr<const ImageContent>> images() const
    {
        return m_images;
    }
    [[nodiscard]] std::span<const Layer> layers() const
    {
        return m_layers;
    }
    // The transform in effect (the one of the next command).
    [[nodiscard]] const Transform& transform() const
    {
        return m_transforms[m_transformStack.back()];
    }

private:
    std::vector<Command> m_commands;
    std::vector<Box> m_boxes;
    std::vector<Shadow> m_shadows;
    std::vector<Clip> m_clips;
    // transforms()[0] is the identity.
    std::vector<Transform> m_transforms;
    std::vector<std::uint32_t> m_transformStack;
    std::vector<GradientEntry> m_gradients;
    std::vector<GradientStop> m_stops;
    std::uint32_t m_openClips = 0;
    std::vector<GlyphRun> m_glyphRuns;
    std::vector<TextGlyph> m_glyphs;
    std::vector<std::shared_ptr<Font>> m_fonts;
    std::vector<ImageDraw> m_imageDraws;
    std::vector<std::shared_ptr<const ImageContent>> m_images;
    std::vector<Layer> m_layers;
    // The layers open, innermost last: whether each one has its mask open (1), had it (2) or not yet (0).
    std::vector<std::uint8_t> m_openLayers;
    // append(): the indexes of the other list's transforms and gradients in this one (NotMapped until used).
    std::vector<std::uint32_t> m_transformMap;
    std::vector<std::uint32_t> m_gradientMap;

    std::uint16_t fontIndex(const std::shared_ptr<Font>& font);
    std::uint16_t imageIndex(const std::shared_ptr<const ImageContent>& content);
    std::uint32_t copyGradient(const RenderList& other, GradientId gradient, float opacity);
    void addGlyphRun(std::uint32_t first);
};

} // namespace ikizama::gui
