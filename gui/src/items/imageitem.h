#pragma once

// U05: the items that show images (docs/images.md). Image: a file (PNG, JPEG, WebP, ... or SVG, sharp at every scale),
// fitted into the item by its fill mode, with rounded corners, a tint, or as a nine-patch. Icon: a monochrome icon, a
// built-in one by its name (render/icons.h) or an SVG file, painted with a color. The files are decoded through the
// scene's host (items/scenehost.h): at once in the tests, by the loader's thread in an application; the status tells
// when the image is ready.
#include "items/item.h"
#include "render/imagecontent.h"
#include "render/imageloading.h"
#include "render/renderlist.h"

#include <cstdint>
#include <memory>
#include <string>

namespace ikizama::gui {

enum class ImageStatus : std::uint8_t {
    // No source.
    Null,
    Loading,
    Ready,
    Error,
};

// How an image fills its item.
enum class FillMode : std::uint8_t {
    // Its size, whatever its proportions.
    Stretch,
    // As large as it fits, centered: all of it, with its proportions.
    Fit,
    // As small as it covers the item, centered: cut, with its proportions.
    Fill,
    // At its own size, centered (cut when larger).
    Center,
    // At its own size, repeated from the top left.
    Tile,
    // Its corners at their size, its edges and its middle stretched (ImageItem::slices()).
    NinePatch,
};

[[nodiscard]] std::string_view imageStatusName(ImageStatus status);
[[nodiscard]] std::string_view fillModeName(FillMode mode);

// What the image items share: the source, its content and its status.
class ImageSourceItem : public Item
{
public:
    // The source as given (shown by the textual tree), and the file to read (empty: the source itself). An empty source
    // shows nothing.
    void setSource(std::string source, std::string path = {});
    [[nodiscard]] const std::string& source() const
    {
        return m_source;
    }
    // The content shown, given by the program (the source is cleared).
    void setContent(std::shared_ptr<const ImageContent> content);
    [[nodiscard]] const std::shared_ptr<const ImageContent>& content() const
    {
        return m_content;
    }
    [[nodiscard]] ImageStatus status() const
    {
        return m_status;
    }
    // Why it is in error.
    [[nodiscard]] const std::string& error() const
    {
        return m_error;
    }
    // Decoded on the loader's thread (true by default); false: before setSource() returns.
    void setAsynchronous(bool asynchronous);
    [[nodiscard]] bool asynchronous() const
    {
        return m_asynchronous;
    }
    // The size of the content in its units (pixels of a bitmap), 0 without one.
    [[nodiscard]] Size sourceSize() const;

    void describe(ItemDescription& description) const override;
    // U28: an image: a node only when the program names it (`accessibleName`), else a decoration.
    void accessible(AccessibleInfo& info) const override
    {
        info.role = AccessibleRole::Image;
    }

protected:
    void sceneChanged() override;
    // A source without a folder or an extension: its content (a built-in icon), nullopt when it is a file.
    [[nodiscard]] virtual std::optional<ImageResult> named(const std::string& /*source*/) const
    {
        return std::nullopt;
    }
    // The content changed (its implicit size).
    virtual void contentChanged();

private:
    void load();
    void finish(ImageResult result);
    void setStatus(ImageStatus status);
    void warn();

    std::string m_source;
    std::string m_path;
    std::shared_ptr<const ImageContent> m_content;
    ImageStatus m_status = ImageStatus::Null;
    std::string m_error;
    bool m_asynchronous = true;
    // The load asked for last: an older one that finishes later is dropped.
    std::uint64_t m_request = 0;
    // A source set outside a scene loads when the item enters one; an error found outside one is told then.
    bool m_loadPending = false;
    bool m_warningPending = false;
};

class ImageItem : public ImageSourceItem
{
public:
    [[nodiscard]] std::string_view typeName() const override
    {
        return "Image";
    }

    [[nodiscard]] FillMode fillMode() const
    {
        return m_fillMode;
    }
    void setFillMode(FillMode mode);
    // Filtered when scaled (true), or the nearest pixel (pixel art).
    [[nodiscard]] bool smooth() const
    {
        return m_smooth;
    }
    void setSmooth(bool smooth);
    // Multiplies its pixels: white (the default) shows them as they are, its alpha is an opacity.
    [[nodiscard]] const Color& color() const
    {
        return m_color;
    }
    void setColor(const Color& color);
    [[nodiscard]] float radius() const
    {
        return m_radius;
    }
    void setRadius(float radius);
    // NinePatch: the corners of the source (its units), drawn at their size in the units of the item.
    [[nodiscard]] const BorderWidths& slices() const
    {
        return m_slices;
    }
    void setSlices(const BorderWidths& slices);

    void describe(ItemDescription& description) const override;

protected:
    void paint(RenderList& list) const override;

private:
    FillMode m_fillMode = FillMode::Stretch;
    bool m_smooth = true;
    Color m_color{1, 1, 1, 1};
    float m_radius = 0;
    BorderWidths m_slices;
};

class IconItem : public ImageSourceItem
{
public:
    IconItem();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Icon";
    }

    // The color it is painted with (black by default).
    [[nodiscard]] const Color& color() const
    {
        return m_color;
    }
    void setColor(const Color& color);

    void describe(ItemDescription& description) const override;

protected:
    void paint(RenderList& list) const override;
    [[nodiscard]] std::optional<ImageResult> named(const std::string& source) const override;
    void contentChanged() override;

private:
    Color m_color{0, 0, 0, 1};
};

// A source that names a built-in icon rather than a file: no folder, no extension.
[[nodiscard]] bool isIconName(std::string_view source);

// U13: their properties for the reactive graph, with those of an Item.
struct ImageSourceProperties : ItemProperties
{
    static constexpr PropertyKey source{"source"};
    // Read-only.
    static constexpr PropertyKey status{"status"};
    static constexpr PropertyKey asynchronous{"asynchronous"};
};

struct ImageProperties : ImageSourceProperties
{
    static constexpr PropertyKey fillMode{"fillMode"};
    static constexpr PropertyKey smooth{"smooth"};
    static constexpr PropertyKey color{"color"};
    static constexpr PropertyKey radius{"radius"};
    static constexpr PropertyKey slices{"slices"};
};

struct IconProperties : ImageSourceProperties
{
    static constexpr PropertyKey color{"color"};
};

} // namespace ikizama::gui
