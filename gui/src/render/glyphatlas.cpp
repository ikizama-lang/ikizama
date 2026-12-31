#include "render/glyphatlas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ikizama::gui {

namespace {

// Around every glyph, and at the edges of the page: empty pixels, so that the linear filtering of a transformed glyph
// never bleeds its neighbours in.
constexpr int Padding = 1;

} // namespace

std::size_t GlyphAtlas::KeyHash::operator()(const Key& key) const
{
    std::size_t hash = std::hash<const void*>{}(key.font);
    hash ^= std::hash<std::uint64_t>{}((std::uint64_t(key.glyph) << 32) ^
                                       (std::uint64_t(std::uint32_t(key.size)) << 2) ^ std::uint64_t(key.subpixel)) +
            0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
    return hash;
}

std::size_t GlyphAtlas::RasterKeyHash::operator()(const RasterKey& key) const
{
    std::size_t hash = std::hash<std::uint64_t>{}(key.content);

    for (const float value : key.values) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        hash ^= std::hash<std::uint32_t>{}(bits) + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
    }

    return hash;
}

GlyphAtlas::GlyphAtlas(int pageSize, std::size_t maximumPages)
    : m_pageSize(std::max(pageSize, 16))
    , m_maximumPages(std::max<std::size_t>(maximumPages, 1))
    , m_recent(std::size_t(1) << RecentBits)
{
}

void GlyphAtlas::beginFrame()
{
    ++m_frame;
}

void GlyphAtlas::markUploaded(std::size_t page)
{
    m_pages[page].dirtyTop = m_pages[page].dirtyBottom = 0;
}

bool GlyphAtlas::placeOnPage(Page& page, int pageSize, int width, int height, int& x, int& y)
{
    const int paddedWidth = width + Padding;
    // The lowest shelf that is tall enough but not much taller, with room left.
    Page::Shelf* best = nullptr;

    for (Page::Shelf& shelf : page.shelves) {
        if (shelf.height >= height && shelf.height <= height + height / 3 + 2 && shelf.x + paddedWidth <= pageSize &&
            (best == nullptr || shelf.height < best->height)) {
            best = &shelf;
        }
    }

    if (best == nullptr) {
        // A new shelf, its height rounded up a little so that the next glyphs of the size fit it.
        const int shelfHeight = std::min(height + (height + 3) / 4, pageSize - Padding);

        if (page.bottom + shelfHeight + Padding > pageSize || Padding + paddedWidth > pageSize) {
            return false;
        }

        best = &page.shelves.emplace_back(Page::Shelf{page.bottom, shelfHeight, Padding});
        page.bottom += shelfHeight + Padding;
    }

    x = best->x;
    y = best->y;
    best->x += paddedWidth;
    return true;
}

void GlyphAtlas::clearPage(std::size_t index)
{
    Page& page = m_pages[index];
    std::fill(m_recent.begin(), m_recent.end(), Recent{});
    std::erase_if(m_glyphs, [&](const auto& entry) { return entry.second.page == int(index); });
    std::erase_if(m_rasters, [&](const auto& entry) { return entry.second.page == int(index); });
    std::fill(page.pixels.pixels.begin(), page.pixels.pixels.end(), std::uint8_t(0));
    page.shelves.clear();
    page.bottom = Padding;
    page.dirtyTop = 0;
    page.dirtyBottom = m_pageSize;
    ++m_statistics.evictions;
}

bool GlyphAtlas::place(int width, int height, int& pageIndex, int& x, int& y)
{
    if (width + 2 * Padding > m_pageSize || height + 2 * Padding > m_pageSize) {
        return false;
    }

    // The pages used by this frame first (their glyphs are drawn together), then the others.
    for (std::size_t i = 0; i < m_pages.size(); ++i) {
        if (placeOnPage(m_pages[i], m_pageSize, width, height, x, y)) {
            pageIndex = int(i);
            return true;
        }
    }

    std::size_t target = m_pages.size();

    if (m_pages.size() >= m_maximumPages) {
        // The page least recently used, if no glyph of this frame is on it.
        std::size_t oldest = 0;

        for (std::size_t i = 1; i < m_pages.size(); ++i) {
            if (m_pages[i].lastUsed < m_pages[oldest].lastUsed) {
                oldest = i;
            }
        }

        if (m_pages[oldest].lastUsed < m_frame) {
            clearPage(oldest);
            target = oldest;
        }
    }

    if (target == m_pages.size()) {
        Page page;
        page.pixels = {
            m_pageSize, m_pageSize, std::vector<std::uint8_t>(std::size_t(m_pageSize) * std::size_t(m_pageSize) * 4)};
        page.bottom = Padding;
        m_pages.push_back(std::move(page));
    }

    if (!placeOnPage(m_pages[target], m_pageSize, width, height, x, y)) {
        return false;
    }

    pageIndex = int(target);
    return true;
}

const GlyphAtlas::Entry& GlyphAtlas::glyph(const std::shared_ptr<Font>& font,
                                           std::uint32_t glyph,
                                           float pixelSize,
                                           int subpixel)
{
    pixelSize = std::clamp(pixelSize, 1.0f, MaximumPixelSize);
    subpixel = std::clamp(subpixel, 0, SubpixelSteps - 1);
    const Key key{font.get(), glyph, std::int32_t(std::lround(pixelSize * 64)), subpixel};
    Recent& recent =
        m_recent[std::size_t((std::uint64_t(KeyHash{}(key)) * 0x9e3779b97f4a7c15ULL) >> (64 - RecentBits))];
    if (recent.entry != nullptr && recent.key == key) {
        if (recent.entry->page >= 0) {
            m_pages[std::size_t(recent.entry->page)].lastUsed = m_frame;
        }

        return *recent.entry;
    }

    if (const auto found = m_glyphs.find(key); found != m_glyphs.end()) {
        if (found->second.page >= 0) {
            m_pages[std::size_t(found->second.page)].lastUsed = m_frame;
        }

        recent = {key, &found->second};
        return found->second;
    }

    Entry entry;
    std::string error;
    const auto bitmap = font->rasterize(glyph, float(key.size) / 64, float(subpixel) / float(SubpixelSteps), error);
    ++m_statistics.rasterized;

    if (!bitmap) {
        m_statistics.error = error;
    }
    else {
        entry.left = bitmap->left;
        entry.top = bitmap->top;
        entry.color = bitmap->color;
        const Image& image = bitmap->image;
        int page = -1;
        int x = 0;
        int y = 0;

        if (!image.empty() && place(image.width, image.height, page, x, y)) {
            copyToPage(page, x, y, image);
            entry.page = page;
            entry.x = x;
            entry.y = y;
            entry.width = image.width;
            entry.height = image.height;
        }
        else if (!image.empty()) {
            m_statistics.error = "a glyph larger than a page of the atlas";
        }
    }

    m_fonts.try_emplace(font.get(), font);
    m_statistics.glyphs = m_glyphs.size() + 1;
    return m_glyphs.emplace(key, entry).first->second;
}

void GlyphAtlas::copyToPage(int page, int x, int y, const Image& image)
{
    Page& target = m_pages[std::size_t(page)];

    for (int row = 0; row < image.height; ++row) {
        std::memcpy(
            target.pixels.pixels.data() + ((std::size_t(y + row) * std::size_t(m_pageSize)) + std::size_t(x)) * 4,
            image.at(0, row),
            std::size_t(image.width) * 4);
    }

    // With the empty rows above and below it: the filtering reads them, and the texture of a new page has anything in it.
    const int top = std::max(y - Padding, 0);
    const int bottom = std::min(y + image.height + Padding, m_pageSize);

    if (target.dirtyTop >= target.dirtyBottom) {
        target.dirtyTop = top;
        target.dirtyBottom = bottom;
    }
    else {
        target.dirtyTop = std::min(target.dirtyTop, top);
        target.dirtyBottom = std::max(target.dirtyBottom, bottom);
    }

    target.lastUsed = m_frame;
}

const GlyphAtlas::Entry* GlyphAtlas::findRaster(const RasterKey& key)
{
    const auto found = m_rasters.find(key);

    if (found == m_rasters.end()) {
        return nullptr;
    }

    if (found->second.page >= 0) {
        m_pages[std::size_t(found->second.page)].lastUsed = m_frame;
    }

    return &found->second;
}

const GlyphAtlas::Entry& GlyphAtlas::addRaster(const RasterKey& key, const Image& image, const Rect& bounds)
{
    Entry entry;
    entry.bounds = bounds;
    int page = -1;
    int x = 0;
    int y = 0;

    if (!image.empty() && place(image.width, image.height, page, x, y)) {
        copyToPage(page, x, y, image);
        entry.page = page;
        entry.x = x;
        entry.y = y;
        entry.width = image.width;
        entry.height = image.height;
    }

    return m_rasters.insert_or_assign(key, entry).first->second;
}

} // namespace ikizama::gui
