#include "render/rastercache.h"

#include <algorithm>
#include <cstring>

namespace ikizama::gui {

std::size_t RasterCache::KeyHash::operator()(const GlyphAtlas::RasterKey& key) const
{
    std::size_t hash = std::hash<std::uint64_t>{}(key.content);

    for (const float value : key.values) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        hash ^= std::hash<std::uint32_t>{}(bits) + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
    }

    return hash;
}

int RasterCache::addSlot(const GlyphAtlas::RasterKey& key, int width, int height, bool mipmaps)
{
    std::uint32_t index = 0;

    if (!m_freeSlots.empty()) {
        index = m_freeSlots.back();
        m_freeSlots.pop_back();
    }
    else {
        index = std::uint32_t(m_slots.size());
        m_slots.emplace_back();
    }

    Slot& slot = m_slots[index];
    slot = {};
    slot.used = true;
    slot.width = width;
    slot.height = height;
    slot.mipmaps = mipmaps;
    slot.pending = true;
    slot.lastUsed = m_frame;
    slot.key = key;
    ++m_statistics.slots;
    return int(index);
}

std::optional<RasterCache::Placement> RasterCache::bitmap(const std::shared_ptr<const ImageContent>& content,
                                                          bool own,
                                                          GlyphAtlas& atlas)
{
    if (!content || content->kind() != ImageContent::Kind::Bitmap) {
        return std::nullopt;
    }

    const Image& pixels = static_cast<const Bitmap&>(*content).pixels();

    if (pixels.empty()) {
        return std::nullopt;
    }

    const GlyphAtlas::RasterKey key{content->id(), {own ? 1.0f : 0.0f}};
    const Rect bounds = content->bounds();

    if (!own && pixels.width <= MaximumAtlasSize && pixels.height <= MaximumAtlasSize) {
        const GlyphAtlas::Entry* entry = atlas.findRaster(key);

        if (entry == nullptr) {
            entry = &atlas.addRaster(key, pixels, bounds);
        }

        if (entry->page >= 0) {
            return Placement{entry->page, -1, entry->x, entry->y, entry->width, entry->height, entry->bounds};
        }
    }

    auto found = m_own.find(key);

    if (found == m_own.end()) {
        // A large bitmap is drawn smaller too: mipmaps.
        const int slot = addSlot(key, pixels.width, pixels.height, true);
        m_slots[std::size_t(slot)].bitmap = content;
        found = m_own.emplace(key, Own{slot, bounds}).first;
    }

    Slot& slot = m_slots[std::size_t(found->second.slot)];
    slot.lastUsed = m_frame;
    return Placement{-1, found->second.slot, 0, 0, slot.width, slot.height, found->second.bounds};
}

std::optional<RasterCache::Placement> RasterCache::vector(
    const ImageContent& content, float scaleX, float scaleY, const Rect& area, bool own, GlyphAtlas& atlas)
{
    const GlyphAtlas::RasterKey key{content.id(), {scaleX, scaleY, area.x, area.y, area.width, area.height}};

    if (!own) {
        if (const GlyphAtlas::Entry* entry = atlas.findRaster(key); entry != nullptr && entry->page >= 0) {
            return Placement{entry->page, -1, entry->x, entry->y, entry->width, entry->height, entry->bounds};
        }
    }

    if (const auto found = m_own.find(key); found != m_own.end()) {
        Slot& slot = m_slots[std::size_t(found->second.slot)];
        slot.lastUsed = m_frame;
        return Placement{-1, found->second.slot, 0, 0, slot.width, slot.height, found->second.bounds};
    }

    auto raster = content.rasterize(scaleX, scaleY, area);
    ++m_statistics.rasterized;

    if (!raster) {
        return std::nullopt;
    }

    if (!own && raster->image.width <= MaximumAtlasSize && raster->image.height <= MaximumAtlasSize) {
        const GlyphAtlas::Entry& entry = atlas.addRaster(key, raster->image, raster->bounds);

        if (entry.page >= 0) {
            return Placement{entry.page, -1, entry.x, entry.y, entry.width, entry.height, entry.bounds};
        }
    }

    const int slot = addSlot(key, raster->image.width, raster->image.height, false);
    m_slots[std::size_t(slot)].pixels = std::move(raster->image);
    m_own.emplace(key, Own{slot, raster->bounds});
    const Slot& made = m_slots[std::size_t(slot)];
    return Placement{-1, slot, 0, 0, made.width, made.height, raster->bounds};
}

void RasterCache::beginFrame()
{
    ++m_frame;

    for (auto it = m_own.begin(); it != m_own.end();) {
        Slot& slot = m_slots[std::size_t(it->second.slot)];

        if (slot.lastUsed + KeepFrames < m_frame) {
            m_released.push_back(std::uint32_t(it->second.slot));
            m_freeSlots.push_back(std::uint32_t(it->second.slot));
            slot = {};
            it = m_own.erase(it);
        }
        else {
            ++it;
        }
    }
}

void RasterCache::uploaded(std::size_t slot)
{
    Slot& entry = m_slots[slot];
    entry.pending = false;
    entry.pixels = {};
    entry.bitmap.reset();
}

std::vector<std::uint32_t> RasterCache::takeReleased()
{
    std::vector<std::uint32_t> released;
    released.swap(m_released);
    return released;
}

} // namespace ikizama::gui
