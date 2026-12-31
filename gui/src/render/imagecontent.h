#pragma once

// U05: what an image draw of a RenderList shows (docs/rendering.md, "Images"): decoded pixels (a Bitmap), an SVG
// document (a VectorImage, rasterized by the render thread at the scale of the screen) or the fill or the stroke of a
// path (a PathShape: its coverage, colored by the draw). A content is immutable once made and shared between the
// threads: the loader makes it (render/imageloader.h), the VM thread puts it into the paints of its items, the render
// thread rasterizes and uploads it. Every content has an id that is never reused, the key of the caches of the renderer.
#include "render/geometry.h"
#include "render/image.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lunasvg {
class Document;
}
struct plutovg_path;

namespace ikizama::gui {

// A raster of a content: premultiplied RGBA, covering an area of the content (its units) at a scale.
struct Raster
{
    Image image;
    Rect bounds;
};

class ImageContent
{
public:
    enum class Kind : std::uint8_t {
        Bitmap,
        Vector,
        Path,
        // U30: pixels drawn by the application with SDL_GPU (render/gpusurface.h).
        Surface,
    };

    virtual ~ImageContent() = default;
    ImageContent(const ImageContent&) = delete;
    ImageContent& operator=(const ImageContent&) = delete;

    [[nodiscard]] Kind kind() const
    {
        return m_kind;
    }
    [[nodiscard]] std::uint64_t id() const
    {
        return m_id;
    }
    // The area the content covers in its own units: a bitmap its pixels, a vector image its document (0, 0, width,
    // height), a path its geometry with its stroke and a unit around it for the antialiasing.
    [[nodiscard]] const Rect& bounds() const
    {
        return m_bounds;
    }
    // Vector and path contents: a raster of the area (rounded out to whole pixels) with scaleX × scaleY pixels per
    // unit; nullopt for a bitmap (its pixels are the raster), an empty area or a raster larger than the limit.
    [[nodiscard]] virtual std::optional<Raster> rasterize(float scaleX, float scaleY, const Rect& area) const;

    // The largest side of a raster made by rasterize(), in pixels.
    static constexpr int MaximumRasterSize = 8192;

protected:
    ImageContent(Kind kind, Rect bounds);

    Rect m_bounds;

private:
    Kind m_kind;
    std::uint64_t m_id;
};

// Decoded pixels (premultiplied).
class Bitmap final : public ImageContent
{
public:
    // The pixels are premultiplied RGBA.
    explicit Bitmap(Image pixels);
    // Straight-alpha RGBA (what an image file holds), premultiplied here.
    [[nodiscard]] static std::shared_ptr<const Bitmap> fromStraight(Image pixels);

    [[nodiscard]] const Image& pixels() const
    {
        return m_pixels;
    }

private:
    Image m_pixels;
};

// An SVG document (lunasvg), rasterized at the scale it is drawn at: sharp at every density.
class VectorImage final : public ImageContent
{
public:
    // nullptr when the text is not an SVG document with a size (error set).
    [[nodiscard]] static std::shared_ptr<const VectorImage> parse(std::string_view svg, std::string& error);
    ~VectorImage() override;

    [[nodiscard]] std::optional<Raster> rasterize(float scaleX, float scaleY, const Rect& area) const override;

private:
    explicit VectorImage(std::unique_ptr<lunasvg::Document> document);

    std::unique_ptr<lunasvg::Document> m_document;
};

enum class FillRule : std::uint8_t {
    NonZero,
    EvenOdd,
};
enum class JoinStyle : std::uint8_t {
    Miter,
    Round,
    Bevel,
};
enum class CapStyle : std::uint8_t {
    Butt,
    Round,
    Square,
};

// How a path is stroked (SVG's stroke-* properties).
struct StrokeStyle
{
    float width = 1;
    JoinStyle join = JoinStyle::Miter;
    CapStyle cap = CapStyle::Butt;
    float miterLimit = 4;
    // Lengths of the dashes and of the gaps between them, alternated; empty: a solid line.
    std::vector<float> dashes;
    float dashOffset = 0;

    friend bool operator==(const StrokeStyle&, const StrokeStyle&) = default;
};

// The geometry of a path (plutovg): SVG path data, shared by its fill and its stroke.
class PathGeometry
{
public:
    // nullptr when the data is not valid SVG path data (error set). Empty data is an empty path.
    [[nodiscard]] static std::shared_ptr<const PathGeometry> parse(std::string_view data, std::string& error);
    ~PathGeometry();
    PathGeometry(const PathGeometry&) = delete;
    PathGeometry& operator=(const PathGeometry&) = delete;

    [[nodiscard]] bool empty() const;
    // The bounds of the geometry, without a stroke (the control points of the curves excluded).
    [[nodiscard]] Rect bounds() const
    {
        return m_bounds;
    }
    [[nodiscard]] const plutovg_path* path() const
    {
        return m_path;
    }

private:
    explicit PathGeometry(plutovg_path* path);

    plutovg_path* m_path;
    Rect m_bounds;
};

// The fill or the stroke of a path as a coverage (white, premultiplied): the draw colors it (ImageDraw::colorize).
class PathShape final : public ImageContent
{
public:
    // The fill of the geometry.
    PathShape(std::shared_ptr<const PathGeometry> geometry, FillRule rule);
    // The stroke of the geometry.
    PathShape(std::shared_ptr<const PathGeometry> geometry, StrokeStyle stroke);

    [[nodiscard]] bool isStroke() const
    {
        return m_isStroke;
    }
    // The point (units of the path) is inside the fill, or on the stroke.
    [[nodiscard]] bool contains(Point point) const;

    [[nodiscard]] std::optional<Raster> rasterize(float scaleX, float scaleY, const Rect& area) const override;

private:
    std::shared_ptr<const PathGeometry> m_geometry;
    bool m_isStroke = false;
    FillRule m_rule = FillRule::NonZero;
    StrokeStyle m_stroke;
};

} // namespace ikizama::gui
