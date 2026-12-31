#pragma once

// U04: the glyphs rasterized at the scale of the screen (docs/text.md), packed into pages (RGBA, premultiplied: the
// coverage as white, or the colors of an emoji). The pages live in memory here and the renderer uploads the rows that
// changed; no GPU is needed to fill them (the batcher and its tests run without one). A glyph is kept by its font, its
// size in pixels and its horizontal subpixel position (a quarter of a pixel). When the pages are full, the page least
// recently used by a frame is emptied (never one the current frame uses: then a page is added beyond the maximum).
// U05: the pages also hold the small rasters of the images (render/rastercache.h), so that icons and text share their
// batches.
#include "render/geometry.h"
#include "render/image.h"
#include "text/font.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ikizama::gui {

class GlyphAtlas
{
public:
    // The horizontal positions of a glyph inside a pixel.
    static constexpr int SubpixelSteps = 4;
    // The largest size rasterized; larger text scales these up.
    static constexpr float MaximumPixelSize = 256;

    explicit GlyphAtlas(int pageSize = 1024, std::size_t maximumPages = 4);

    struct Entry
    {
        // -1: nothing to draw (a space, or a glyph that could not be rasterized).
        int page = -1;
        // In the page, pixels.
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        // The top-left corner from the pen on the baseline, pixels (y down).
        int left = 0;
        int top = 0;
        bool color = false;
        // U05: a raster of an image: the area of its content it covers.
        Rect bounds;
    };

    // The glyph at a size in pixels (at most MaximumPixelSize) and a subpixel step (0–SubpixelSteps − 1), rasterized
    // and packed if it is new. The pointer is valid until the next call.
    const Entry& glyph(const std::shared_ptr<Font>& font, std::uint32_t glyph, float pixelSize, int subpixel);

    // U05: a raster of an image kept by a key of the caller (a content and the scale and area of its raster).
    struct RasterKey
    {
        std::uint64_t content = 0;
        float values[6]{};

        friend bool operator==(const RasterKey&, const RasterKey&) = default;
    };
    // The raster of the key, marked as used by this frame; nullptr when it is not in the pages.
    const Entry* findRaster(const RasterKey& key);
    // Packs the raster (premultiplied) of the area of a content; the entry has no page when there is no room for it.
    const Entry& addRaster(const RasterKey& key, const Image& image, const Rect& bounds);

    // A new frame: the pages the frames before used can be emptied for the glyphs of this one.
    void beginFrame();

    struct Page
    {
        Image pixels;
        // The rows written since the last upload: [dirtyTop, dirtyBottom).
        int dirtyTop = 0;
        int dirtyBottom = 0;
        std::uint64_t lastUsed = 0;

        struct Shelf
        {
            int y = 0;
            int height = 0;
            int x = 0;
        };
        std::vector<Shelf> shelves;
        int bottom = 0;
    };
    [[nodiscard]] const std::vector<Page>& pages() const
    {
        return m_pages;
    }
    [[nodiscard]] int pageSize() const
    {
        return m_pageSize;
    }
    // After the upload of its dirty rows.
    void markUploaded(std::size_t page);

    struct Statistics
    {
        std::size_t glyphs = 0;
        std::size_t rasterized = 0;
        std::size_t evictions = 0;
        // The last error of the rasterization.
        std::string error;
    };
    [[nodiscard]] const Statistics& statistics() const
    {
        return m_statistics;
    }

private:
    struct Key
    {
        const Font* font;
        std::uint32_t glyph;
        std::int32_t size;
        std::int32_t subpixel;

        friend bool operator==(const Key&, const Key&) = default;
    };
    struct KeyHash
    {
        std::size_t operator()(const Key& key) const;
    };
    struct RasterKeyHash
    {
        std::size_t operator()(const RasterKey& key) const;
    };

    // A place for a rectangle (padded), on a page with room or on a new or emptied one; false when none.
    bool place(int width, int height, int& page, int& x, int& y);
    static bool placeOnPage(Page& page, int pageSize, int width, int height, int& x, int& y);
    void clearPage(std::size_t page);
    // Copies the image into the page at (x, y) and marks its rows.
    void copyToPage(int page, int x, int y, const Image& image);

    int m_pageSize;
    std::size_t m_maximumPages;
    std::uint64_t m_frame = 1;
    std::vector<Page> m_pages;
    std::unordered_map<Key, Entry, KeyHash> m_glyphs;
    // U06: the glyphs looked up recently, by a hash of their key (an entry of m_glyphs stays where it is until its page
    // is cleared, which empties this cache): most glyphs of a frame are found here, without the map.
    struct Recent
    {
        Key key{};
        const Entry* entry = nullptr;
    };
    static constexpr std::size_t RecentBits = 11;
    std::vector<Recent> m_recent;
    std::unordered_map<RasterKey, Entry, RasterKeyHash> m_rasters;
    std::unordered_map<const Font*, std::shared_ptr<Font>> m_fonts;
    Statistics m_statistics;
};

} // namespace ikizama::gui
