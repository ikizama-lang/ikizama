#pragma once

// U05: the pixels of the images of the frames (docs/rendering.md, "Images"), on the render thread and without a GPU:
// a bitmap as it is, a vector content (an SVG document, a path) rasterized at the scale it is drawn at. A small raster
// goes into the pages of the glyph atlas (an icon shares the batches of the text), a larger one, or one that is
// repeated, into a texture of its own that the renderer makes and uploads (a slot of the cache). Rasters are kept by
// their content and scale; the textures of their own not drawn for a while are released.
#include "render/glyphatlas.h"
#include "render/imagecontent.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace ikizama::gui {

class RasterCache
{
public:
    // The largest side of a raster that goes into the atlas.
    static constexpr int MaximumAtlasSize = 256;
    // The textures of their own not drawn by the last frames are released.
    static constexpr std::uint64_t KeepFrames = 120;

    // Where the pixels of an image are: a page of the atlas or a slot, the rectangle of the pixels (texture pixels),
    // and the area of the content they cover (its units).
    struct Placement
    {
        int page = -1;
        int slot = -1;
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        Rect bounds;
    };

    // A texture of its own: its size, whether it has mipmaps, and its pixels until the renderer uploads them.
    struct Slot
    {
        bool used = false;
        int width = 0;
        int height = 0;
        bool mipmaps = false;
        // To upload (the renderer calls uploaded()): the pixels of a raster, or a bitmap's.
        bool pending = false;
        Image pixels;
        std::shared_ptr<const ImageContent> bitmap;
        std::uint64_t lastUsed = 0;
        GlyphAtlas::RasterKey key;
    };

    // A bitmap's pixels (own: a texture of its own, for a bitmap repeated).
    std::optional<Placement> bitmap(const std::shared_ptr<const ImageContent>& content, bool own, GlyphAtlas& atlas);
    // A vector content's raster of the area (its units) at the scale (pixels per unit).
    std::optional<Placement> vector(
        const ImageContent& content, float scaleX, float scaleY, const Rect& area, bool own, GlyphAtlas& atlas);

    // A new frame: the slots not drawn for a while are released.
    void beginFrame();

    [[nodiscard]] const std::vector<Slot>& slots() const
    {
        return m_slots;
    }
    // The renderer uploaded the pixels of the slot: they are dropped here.
    void uploaded(std::size_t slot);
    // The slots released since the last call (the renderer releases their textures).
    [[nodiscard]] std::vector<std::uint32_t> takeReleased();

    struct Statistics
    {
        std::size_t rasterized = 0;
        std::size_t slots = 0;
    };
    [[nodiscard]] const Statistics& statistics() const
    {
        return m_statistics;
    }

private:
    struct KeyHash
    {
        std::size_t operator()(const GlyphAtlas::RasterKey& key) const;
    };

    int addSlot(const GlyphAtlas::RasterKey& key, int width, int height, bool mipmaps);

    std::vector<Slot> m_slots;
    std::vector<std::uint32_t> m_freeSlots;
    std::vector<std::uint32_t> m_released;
    // The slots by key, with the bounds of their rasters.
    struct Own
    {
        int slot = -1;
        Rect bounds;
    };
    std::unordered_map<GlyphAtlas::RasterKey, Own, KeyHash> m_own;
    std::uint64_t m_frame = 1;
    Statistics m_statistics;
};

} // namespace ikizama::gui
