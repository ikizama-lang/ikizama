#include "render/imagecontent.h"

#include <lunasvg.h>
#include <plutovg.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace ikizama::gui {

namespace {

std::uint64_t nextId()
{
    static std::atomic<std::uint64_t> counter{1};
    return counter.fetch_add(1, std::memory_order_relaxed);
}

// The pixels of an area at a scale: whole pixels around it.
struct PixelArea
{
    float left = 0;
    float top = 0;
    int width = 0;
    int height = 0;
};

std::optional<PixelArea> pixelArea(float scaleX, float scaleY, const Rect& area)
{
    if (!(scaleX > 0) || !(scaleY > 0) || !std::isfinite(scaleX) || !std::isfinite(scaleY) || !(area.width > 0) ||
        !(area.height > 0)) {
        return std::nullopt;
    }

    const float left = std::floor(area.x * scaleX + 1e-3f);
    const float top = std::floor(area.y * scaleY + 1e-3f);
    const float right = std::ceil(area.right() * scaleX - 1e-3f);
    const float bottom = std::ceil(area.bottom() * scaleY - 1e-3f);
    const float width = right - left;
    const float height = bottom - top;

    if (!(width >= 1) || !(height >= 1) || width > float(ImageContent::MaximumRasterSize) ||
        height > float(ImageContent::MaximumRasterSize)) {
        return std::nullopt;
    }

    return PixelArea{left, top, int(width), int(height)};
}

// plutovg's pixels (0xAARRGGBB in a native integer, premultiplied) as RGBA bytes.
Image fromArgb(const unsigned char* data, int width, int height, int stride)
{
    Image image{width, height, std::vector<std::uint8_t>(std::size_t(width) * std::size_t(height) * 4)};

    for (int y = 0; y < height; ++y) {
        const unsigned char* row = data + std::ptrdiff_t(y) * stride;
        std::uint8_t* out = image.pixels.data() + std::size_t(y) * std::size_t(width) * 4;

        for (int x = 0; x < width; ++x) {
            std::uint32_t argb = 0;
            std::memcpy(&argb, row + std::ptrdiff_t(x) * 4, 4);
            out[x * 4 + 0] = std::uint8_t(argb >> 16);
            out[x * 4 + 1] = std::uint8_t(argb >> 8);
            out[x * 4 + 2] = std::uint8_t(argb);
            out[x * 4 + 3] = std::uint8_t(argb >> 24);
        }
    }

    return image;
}

Rect toRect(const plutovg_rect_t& rect)
{
    return {rect.x, rect.y, rect.w, rect.h};
}

// A canvas on a surface of a pixel, for the queries of the geometry.
struct QueryCanvas
{
    plutovg_surface_t* surface = plutovg_surface_create(1, 1);
    plutovg_canvas_t* canvas = surface != nullptr ? plutovg_canvas_create(surface) : nullptr;

    QueryCanvas() = default;
    QueryCanvas(const QueryCanvas&) = delete;
    QueryCanvas& operator=(const QueryCanvas&) = delete;
    ~QueryCanvas()
    {
        plutovg_canvas_destroy(canvas);
        plutovg_surface_destroy(surface);
    }
};

void applyStroke(plutovg_canvas_t* canvas, const StrokeStyle& stroke)
{
    plutovg_canvas_set_line_width(canvas, stroke.width);
    plutovg_canvas_set_miter_limit(canvas, stroke.miterLimit);

    switch (stroke.join) {
        case JoinStyle::Miter:
            plutovg_canvas_set_line_join(canvas, PLUTOVG_LINE_JOIN_MITER);
            break;
        case JoinStyle::Round:
            plutovg_canvas_set_line_join(canvas, PLUTOVG_LINE_JOIN_ROUND);
            break;
        case JoinStyle::Bevel:
            plutovg_canvas_set_line_join(canvas, PLUTOVG_LINE_JOIN_BEVEL);
            break;
    }

    switch (stroke.cap) {
        case CapStyle::Butt:
            plutovg_canvas_set_line_cap(canvas, PLUTOVG_LINE_CAP_BUTT);
            break;
        case CapStyle::Round:
            plutovg_canvas_set_line_cap(canvas, PLUTOVG_LINE_CAP_ROUND);
            break;
        case CapStyle::Square:
            plutovg_canvas_set_line_cap(canvas, PLUTOVG_LINE_CAP_SQUARE);
            break;
    }

    // Dashes of no length draw nothing: a solid line.
    float total = 0;

    for (const float dash : stroke.dashes) {
        total += std::max(dash, 0.0f);
    }

    if (total > 0) {
        plutovg_canvas_set_dash(canvas, stroke.dashOffset, stroke.dashes.data(), int(stroke.dashes.size()));
    }
}

void applyRule(plutovg_canvas_t* canvas, FillRule rule)
{
    plutovg_canvas_set_fill_rule(canvas,
                                 rule == FillRule::EvenOdd ? PLUTOVG_FILL_RULE_EVEN_ODD : PLUTOVG_FILL_RULE_NON_ZERO);
}

// A point within a distance of a segment of a flattened path.
struct Near
{
    Point point;
    float distance = 0;
    bool found = false;
    plutovg_point_t current{};
    plutovg_point_t start{};
};

void nearSegment(void* closure, plutovg_path_command_t command, const plutovg_point_t* points, int /*count*/)
{
    auto& near = *static_cast<Near*>(closure);
    plutovg_point_t to = points[0];

    if (command == PLUTOVG_PATH_COMMAND_MOVE_TO) {
        near.current = near.start = to;
        return;
    }

    if (command == PLUTOVG_PATH_COMMAND_CLOSE) {
        to = near.start;
    }

    const float dx = to.x - near.current.x;
    const float dy = to.y - near.current.y;
    const float length = dx * dx + dy * dy;
    float t = 0;

    if (length > 0) {
        t = std::clamp(
            ((near.point.x - near.current.x) * dx + (near.point.y - near.current.y) * dy) / length, 0.0f, 1.0f);
    }

    const float ex = near.current.x + t * dx - near.point.x;
    const float ey = near.current.y + t * dy - near.point.y;

    if (ex * ex + ey * ey <= near.distance * near.distance) {
        near.found = true;
    }

    near.current = to;
}

Rect grown(const Rect& rect, float margin)
{
    return {rect.x - margin, rect.y - margin, rect.width + 2 * margin, rect.height + 2 * margin};
}

} // namespace

ImageContent::ImageContent(Kind kind, Rect bounds) : m_bounds(bounds), m_kind(kind), m_id(nextId())
{
}

std::optional<Raster> ImageContent::rasterize(float /*scaleX*/, float /*scaleY*/, const Rect& /*area*/) const
{
    return std::nullopt;
}

Bitmap::Bitmap(Image pixels)
    : ImageContent(Kind::Bitmap, {0, 0, float(pixels.width), float(pixels.height)})
    , m_pixels(std::move(pixels))
{
}

std::shared_ptr<const Bitmap> Bitmap::fromStraight(Image pixels)
{
    for (std::size_t i = 0; i + 3 < pixels.pixels.size(); i += 4) {
        const unsigned alpha = pixels.pixels[i + 3];

        if (alpha != 255) {
            for (std::size_t c = 0; c < 3; ++c) {
                pixels.pixels[i + c] = std::uint8_t((unsigned(pixels.pixels[i + c]) * alpha + 127) / 255);
            }
        }
    }

    return std::make_shared<Bitmap>(std::move(pixels));
}

VectorImage::VectorImage(std::unique_ptr<lunasvg::Document> document)
    : ImageContent(Kind::Vector, {0, 0, document->width(), document->height()})
    , m_document(std::move(document))
{
}

VectorImage::~VectorImage() = default;

std::shared_ptr<const VectorImage> VectorImage::parse(std::string_view svg, std::string& error)
{
    auto document = lunasvg::Document::loadFromData(svg.data(), svg.size());

    if (!document) {
        error = "not an SVG document";
        return nullptr;
    }

    if (!(document->width() > 0) || !(document->height() > 0)) {
        error = "the SVG document has no size (width and height, or a viewBox)";
        return nullptr;
    }

    return std::shared_ptr<const VectorImage>(new VectorImage(std::move(document)));
}

std::optional<Raster> VectorImage::rasterize(float scaleX, float scaleY, const Rect& area) const
{
    const auto pixels = pixelArea(scaleX, scaleY, area);

    if (!pixels) {
        return std::nullopt;
    }

    lunasvg::Bitmap bitmap(pixels->width, pixels->height);

    if (bitmap.isNull()) {
        return std::nullopt;
    }

    bitmap.clear(0);
    m_document->render(bitmap, lunasvg::Matrix(scaleX, 0, 0, scaleY, -pixels->left, -pixels->top));
    Raster raster;
    raster.image = fromArgb(bitmap.data(), bitmap.width(), bitmap.height(), bitmap.stride());
    raster.bounds = {
        pixels->left / scaleX, pixels->top / scaleY, float(pixels->width) / scaleX, float(pixels->height) / scaleY};
    return raster;
}

PathGeometry::PathGeometry(plutovg_path* path) : m_path(path)
{
    plutovg_rect_t extents{};
    plutovg_path_extents(m_path, &extents, true);
    m_bounds = toRect(extents);
}

PathGeometry::~PathGeometry()
{
    plutovg_path_destroy(m_path);
}

std::shared_ptr<const PathGeometry> PathGeometry::parse(std::string_view data, std::string& error)
{
    plutovg_path_t* path = plutovg_path_create();

    if (path == nullptr) {
        error = "out of memory";
        return nullptr;
    }

    const bool blank =
        std::all_of(data.begin(), data.end(), [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; });
    if (!blank && !plutovg_path_parse(path, data.data(), int(data.size()))) {
        plutovg_path_destroy(path);
        error = "not valid SVG path data";
        return nullptr;
    }

    return std::shared_ptr<const PathGeometry>(new PathGeometry(path));
}

bool PathGeometry::empty() const
{
    const plutovg_path_element_t* elements = nullptr;
    return plutovg_path_get_elements(m_path, &elements) == 0;
}

PathShape::PathShape(std::shared_ptr<const PathGeometry> geometry, FillRule rule)
    : ImageContent(Kind::Path, grown(geometry->bounds(), 1))
    , m_geometry(std::move(geometry))
    , m_rule(rule)
{
    if (m_geometry->empty()) {
        m_bounds = {};
    }
}

PathShape::PathShape(std::shared_ptr<const PathGeometry> geometry, StrokeStyle stroke)
    : ImageContent(Kind::Path, {})
    , m_geometry(std::move(geometry))
    , m_isStroke(true)
    , m_stroke(std::move(stroke))
{
    if (m_geometry->empty() || !(m_stroke.width > 0)) {
        return;
    }

    QueryCanvas query;

    if (query.canvas == nullptr) {
        return;
    }

    applyStroke(query.canvas, m_stroke);
    plutovg_canvas_add_path(query.canvas, m_geometry->path());
    plutovg_rect_t extents{};
    plutovg_canvas_stroke_extents(query.canvas, &extents);
    m_bounds = grown(toRect(extents), 1);
}

bool PathShape::contains(Point point) const
{
    if (!m_bounds.contains(point)) {
        return false;
    }

    if (m_isStroke) {
        // Near the line (its dashes): within half the width of a segment of the flattened path (plutovg's test of the
        // stroke takes the inside of a closed path too). The joins and the caps are left out.
        float total = 0;

        for (const float dash : m_stroke.dashes) {
            total += std::max(dash, 0.0f);
        }

        plutovg_path_t* dashed =
            total > 0
                ? plutovg_path_clone_dashed(
                      m_geometry->path(), m_stroke.dashOffset, m_stroke.dashes.data(), int(m_stroke.dashes.size()))
                : nullptr;
        Near near{point, m_stroke.width / 2};
        plutovg_path_traverse_flatten(dashed != nullptr ? dashed : m_geometry->path(), nearSegment, &near);
        plutovg_path_destroy(dashed);
        return near.found;
    }

    QueryCanvas query;

    if (query.canvas == nullptr) {
        return false;
    }

    plutovg_canvas_add_path(query.canvas, m_geometry->path());
    applyRule(query.canvas, m_rule);
    return plutovg_canvas_fill_contains(query.canvas, point.x, point.y);
}

std::optional<Raster> PathShape::rasterize(float scaleX, float scaleY, const Rect& area) const
{
    const auto pixels = pixelArea(scaleX, scaleY, area);

    if (!pixels || m_bounds.empty()) {
        return std::nullopt;
    }

    plutovg_surface_t* surface = plutovg_surface_create(pixels->width, pixels->height);

    if (surface == nullptr) {
        return std::nullopt;
    }

    plutovg_canvas_t* canvas = plutovg_canvas_create(surface);

    if (canvas == nullptr) {
        plutovg_surface_destroy(surface);
        return std::nullopt;
    }

    plutovg_matrix_t matrix;
    plutovg_matrix_init(&matrix, scaleX, 0, 0, scaleY, -pixels->left, -pixels->top);
    plutovg_canvas_set_matrix(canvas, &matrix);
    plutovg_canvas_set_rgba(canvas, 1, 1, 1, 1);
    plutovg_canvas_add_path(canvas, m_geometry->path());

    if (m_isStroke) {
        applyStroke(canvas, m_stroke);
        plutovg_canvas_stroke(canvas);
    }
    else {
        applyRule(canvas, m_rule);
        plutovg_canvas_fill(canvas);
    }

    Raster raster;
    raster.image =
        fromArgb(plutovg_surface_get_data(surface), pixels->width, pixels->height, plutovg_surface_get_stride(surface));
    raster.bounds = {
        pixels->left / scaleX, pixels->top / scaleY, float(pixels->width) / scaleX, float(pixels->height) / scaleY};
    plutovg_canvas_destroy(canvas);
    plutovg_surface_destroy(surface);
    return raster;
}

} // namespace ikizama::gui
