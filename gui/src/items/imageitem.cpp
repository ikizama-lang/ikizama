#include "items/imageitem.h"

#include "items/scene.h"
#include "items/scenehost.h"
#include "items/treedump.h"

#include <algorithm>

namespace ikizama::gui {

namespace {

// The units of a built-in icon, and the size of an icon without content.
constexpr float IconSize = 24;

} // namespace

std::string_view imageStatusName(ImageStatus status)
{
    switch (status) {
        case ImageStatus::Null:
            return "null";
        case ImageStatus::Loading:
            return "loading";
        case ImageStatus::Ready:
            return "ready";
        case ImageStatus::Error:
            return "error";
    }

    return "?";
}

std::string_view fillModeName(FillMode mode)
{
    switch (mode) {
        case FillMode::Stretch:
            return "stretch";
        case FillMode::Fit:
            return "fit";
        case FillMode::Fill:
            return "fill";
        case FillMode::Center:
            return "center";
        case FillMode::Tile:
            return "tile";
        case FillMode::NinePatch:
            return "nine-patch";
    }

    return "?";
}

bool isIconName(std::string_view source)
{
    return !source.empty() && source.find_first_of("./\\:") == std::string_view::npos;
}

void ImageSourceItem::setSource(std::string source, std::string path)
{
    propertyWritten(ImageSourceProperties::source);

    if (m_source == source && m_path == path) {
        return;
    }

    m_source = std::move(source);
    m_path = std::move(path);
    load();
    propertyChanged(ImageSourceProperties::source);
}

void ImageSourceItem::setContent(std::shared_ptr<const ImageContent> content)
{
    ++m_request;
    m_loadPending = false;
    m_source.clear();
    m_path.clear();
    m_error.clear();
    m_content = std::move(content);
    setStatus(m_content ? ImageStatus::Ready : ImageStatus::Null);
    update();
    contentChanged();
}

void ImageSourceItem::setAsynchronous(bool asynchronous)
{
    assignProperty(ImageSourceProperties::asynchronous, m_asynchronous, asynchronous);
}

Size ImageSourceItem::sourceSize() const
{
    if (!m_content) {
        return {};
    }

    return {m_content->bounds().width, m_content->bounds().height};
}

void ImageSourceItem::setStatus(ImageStatus status)
{
    if (m_status != status) {
        m_status = status;
        propertyChanged(ImageSourceProperties::status);
    }
}

void ImageSourceItem::load()
{
    const std::uint64_t request = ++m_request;
    m_loadPending = false;

    if (m_source.empty()) {
        finish({});
        return;
    }

    if (auto result = named(m_source)) {
        finish(std::move(*result));
        return;
    }

    Scene* scene = this->scene();

    if (scene == nullptr) {
        // Loaded when it enters a scene (its host decodes).
        m_loadPending = true;
        setStatus(ImageStatus::Loading);
        return;
    }

    setStatus(ImageStatus::Loading);
    std::weak_ptr<Item> self = weak_from_this();
    scene->host().loadImage(
        m_path.empty() ? m_source : m_path, m_asynchronous, [self = std::move(self), request](ImageResult result) {
            const auto item = self.lock();

            if (!item) {
                return;
            }

            auto& image = static_cast<ImageSourceItem&>(*item);

            // A newer source was set meanwhile.
            if (image.m_request == request) {
                image.finish(std::move(result));
            }
        });
}

void ImageSourceItem::finish(ImageResult result)
{
    m_content = std::move(result.content);
    m_error = std::move(result.error);
    m_warningPending = false;

    if (!m_content && !m_error.empty()) {
        warn();
    }

    setStatus(m_content ? ImageStatus::Ready : m_source.empty() ? ImageStatus::Null : ImageStatus::Error);
    update();
    contentChanged();
}

void ImageSourceItem::warn()
{
    Scene* scene = this->scene();
    m_warningPending = scene == nullptr;

    if (scene != nullptr) {
        scene->warn((isIconName(m_source) ? "error[U0010]: " : "error[U0009]: cannot load the image: ") + m_error);
    }
}

void ImageSourceItem::sceneChanged()
{
    if (scene() == nullptr) {
        return;
    }

    if (m_loadPending) {
        load();
    }
    else if (m_warningPending) {
        warn();
    }
}

void ImageSourceItem::contentChanged()
{
    const Size size = sourceSize();
    setImplicitSize(size.width, size.height);
}

void ImageSourceItem::describe(ItemDescription& description) const
{
    Item::describe(description);

    if (!m_source.empty()) {
        description.text = m_source;
        description.readable = false;
    }

    if (m_status == ImageStatus::Loading || m_status == ImageStatus::Error) {
        description.states.emplace_back(imageStatusName(m_status));
    }
}

void ImageItem::setFillMode(FillMode mode)
{
    if (assignProperty(ImageProperties::fillMode, m_fillMode, mode)) {
        update();
    }
}

void ImageItem::setSmooth(bool smooth)
{
    if (assignProperty(ImageProperties::smooth, m_smooth, smooth)) {
        update();
    }
}

void ImageItem::setColor(const Color& color)
{
    if (assignProperty(ImageProperties::color, m_color, color)) {
        update();
    }
}

void ImageItem::setRadius(float radius)
{
    if (assignProperty(ImageProperties::radius, m_radius, std::max(radius, 0.0f))) {
        update();
    }
}

void ImageItem::setSlices(const BorderWidths& slices)
{
    if (assignProperty(ImageProperties::slices, m_slices, slices)) {
        update();
    }
}

void ImageItem::paint(RenderList& list) const
{
    const auto& image = content();
    const Rect bounds = boundingRect();

    if (!image || image->bounds().empty() || bounds.empty()) {
        return;
    }

    const Rect source = image->bounds();
    ImageDraw draw;
    draw.color = m_color;
    draw.sampling = m_smooth ? ImageSampling::Smooth : ImageSampling::Pixelated;
    draw.radii = CornerRadii::all(m_radius);
    draw.rect = bounds;

    switch (m_fillMode) {
        case FillMode::Stretch:
            break;
        case FillMode::Fit: {
            const float scale = std::min(bounds.width / source.width, bounds.height / source.height);
            const Size size{source.width * scale, source.height * scale};
            draw.rect = {(bounds.width - size.width) / 2, (bounds.height - size.height) / 2, size.width, size.height};
            break;
        }
        case FillMode::Fill: {
            const float scale = std::max(bounds.width / source.width, bounds.height / source.height);
            const Size shown{bounds.width / scale, bounds.height / scale};
            draw.source = {source.x + (source.width - shown.width) / 2,
                           source.y + (source.height - shown.height) / 2,
                           shown.width,
                           shown.height};
            break;
        }
        case FillMode::Center: {
            const Rect placed{
                (bounds.width - source.width) / 2, (bounds.height - source.height) / 2, source.width, source.height};
            draw.rect = placed.intersected(bounds);

            if (draw.rect.empty()) {
                return;
            }

            draw.source = {source.x + draw.rect.x - placed.x,
                           source.y + draw.rect.y - placed.y,
                           draw.rect.width,
                           draw.rect.height};
            break;
        }
        case FillMode::Tile:
            draw.tile = true;
            draw.tileSize = {source.width, source.height};
            break;
        case FillMode::NinePatch: {
            draw.radii = {};
            // The corners at their size, made smaller in proportion when the item is smaller than two of them.
            BorderWidths slices{std::clamp(m_slices.top, 0.0f, source.height),
                                std::clamp(m_slices.right, 0.0f, source.width),
                                std::clamp(m_slices.bottom, 0.0f, source.height),
                                std::clamp(m_slices.left, 0.0f, source.width)};
            const float fitX = slices.left + slices.right > bounds.width && slices.left + slices.right > 0
                                   ? bounds.width / (slices.left + slices.right)
                                   : 1;
            const float fitY = slices.top + slices.bottom > bounds.height && slices.top + slices.bottom > 0
                                   ? bounds.height / (slices.top + slices.bottom)
                                   : 1;
            const float sourceX[] = {source.x, source.x + slices.left, source.right() - slices.right, source.right()};
            const float sourceY[] = {source.y, source.y + slices.top, source.bottom() - slices.bottom, source.bottom()};
            const float rectX[] = {0, slices.left * fitX, bounds.width - slices.right * fitX, bounds.width};
            const float rectY[] = {0, slices.top * fitY, bounds.height - slices.bottom * fitY, bounds.height};

            for (int row = 0; row < 3; ++row) {
                for (int column = 0; column < 3; ++column) {
                    const Rect piece{
                        rectX[column], rectY[row], rectX[column + 1] - rectX[column], rectY[row + 1] - rectY[row]};
                    const Rect from{sourceX[column],
                                    sourceY[row],
                                    sourceX[column + 1] - sourceX[column],
                                    sourceY[row + 1] - sourceY[row]};
                    if (piece.empty() || from.empty()) {
                        continue;
                    }

                    ImageDraw part = draw;
                    part.rect = piece;
                    part.source = from;
                    list.drawImage(image, part);
                }
            }

            return;
        }
    }

    list.drawImage(image, draw);
}

void ImageItem::describe(ItemDescription& description) const
{
    ImageSourceItem::describe(description);
    auto& properties = description.properties;

    if (m_fillMode != FillMode::Stretch) {
        properties.emplace_back("fillMode", std::string(fillModeName(m_fillMode)));
    }

    if (!m_smooth) {
        properties.emplace_back("smooth", "false");
    }

    if (m_color != Color{1, 1, 1, 1}) {
        properties.emplace_back("color", formatColor(m_color));
    }

    if (m_radius > 0) {
        properties.emplace_back("radius", formatNumber(m_radius));
    }

    if (content()) {
        const Size size = sourceSize();
        properties.emplace_back("sourceSize", formatNumber(size.width) + "x" + formatNumber(size.height));
    }
}

IconItem::IconItem()
{
    setImplicitSize(IconSize, IconSize);
}

void IconItem::setColor(const Color& color)
{
    if (assignProperty(IconProperties::color, m_color, color)) {
        update();
    }
}

std::optional<ImageResult> IconItem::named(const std::string& source) const
{
    if (!isIconName(source)) {
        return std::nullopt;
    }

    return loadIcon(source);
}

void IconItem::contentChanged()
{
    const Size size = sourceSize();

    if (size.width > 0 && size.height > 0) {
        setImplicitSize(size.width, size.height);
    }
    else {
        setImplicitSize(IconSize, IconSize);
    }
}

void IconItem::paint(RenderList& list) const
{
    const auto& image = content();
    const Rect bounds = boundingRect();

    if (!image || image->bounds().empty() || bounds.empty()) {
        return;
    }

    const Rect source = image->bounds();
    const float scale = std::min(bounds.width / source.width, bounds.height / source.height);
    const Size size{source.width * scale, source.height * scale};
    ImageDraw draw;
    draw.rect = {(bounds.width - size.width) / 2, (bounds.height - size.height) / 2, size.width, size.height};
    draw.colorize = true;
    draw.color = m_color;
    list.drawImage(image, draw);
}

void IconItem::describe(ItemDescription& description) const
{
    ImageSourceItem::describe(description);

    if (m_color != Color{0, 0, 0, 1}) {
        description.properties.emplace_back("color", formatColor(m_color));
    }
}

} // namespace ikizama::gui
