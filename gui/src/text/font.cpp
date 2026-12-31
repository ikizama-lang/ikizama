#include "text/font.h"

#include "text/fontimpl.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include FT_MULTIPLE_MASTERS_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

namespace {

constexpr std::string_view LfsPointer = "version https://git-lfs.github.com/spec";

std::string ftError(FT_Error code)
{
    const char* message = FT_Error_String(code);
    return message != nullptr ? message : "FreeType error " + std::to_string(code);
}

// A name of the face from its name table (UTF-8), empty when it has none.
std::string nameOf(hb_face_t* face, hb_ot_name_id_t id)
{
    unsigned int length = 0;
    length = hb_ot_name_get_utf8(face, id, HB_LANGUAGE_INVALID, &length, nullptr);

    if (length == 0) {
        return {};
    }

    std::string result(length + 1, '\0');
    unsigned int size = length + 1;
    hb_ot_name_get_utf8(face, id, HB_LANGUAGE_INVALID, &size, result.data());
    result.resize(size);
    return result;
}

void readMetrics(FontFace::Impl& face)
{
    const auto em = float(face.unitsPerEm);
    hb_font_extents_t extents{};
    hb_font_get_h_extents(face.hbFont, &extents);
    face.metrics.ascender = float(extents.ascender) / em;
    face.metrics.descender = float(-extents.descender) / em;
    face.metrics.lineGap = float(extents.line_gap) / em;
    hb_position_t position = 0;
    hb_position_t size = 0;

    // The underline: its position is the top of the line (OpenType: its center) below the baseline.
    if (hb_ot_metrics_get_position(face.hbFont, HB_OT_METRICS_TAG_UNDERLINE_SIZE, &size) == 0 || size <= 0) {
        size = hb_position_t(em / 14);
    }

    if (hb_ot_metrics_get_position(face.hbFont, HB_OT_METRICS_TAG_UNDERLINE_OFFSET, &position) == 0) {
        position = -hb_position_t(em / 10);
    }

    face.metrics.underlineThickness = float(size) / em;
    face.metrics.underlinePosition = (float(-position) - float(size) / 2) / em;

    if (hb_ot_metrics_get_position(face.hbFont, HB_OT_METRICS_TAG_STRIKEOUT_SIZE, &size) == 0 || size <= 0) {
        size = hb_position_t(em / 14);
    }

    if (hb_ot_metrics_get_position(face.hbFont, HB_OT_METRICS_TAG_STRIKEOUT_OFFSET, &position) == 0 || position <= 0) {
        position = hb_position_t(em * 0.3f);
    }

    face.metrics.strikeoutThickness = float(size) / em;
    face.metrics.strikeoutPosition = float(position) / em;
}

std::shared_ptr<FontFace> makeFace(std::unique_ptr<FontFace::Impl> impl,
                                   const std::string& name,
                                   int index,
                                   std::string& error)
{
    if (std::string_view(reinterpret_cast<const char*>(impl->bytes), std::min(impl->size, LfsPointer.size())) ==
        LfsPointer) {
        error = name + " is a Git LFS pointer, not a font: install git-lfs and run `git lfs pull`";
        return nullptr;
    }

    if (const FT_Error code = FT_Init_FreeType(&impl->library); code != 0) {
        error = "cannot initialize FreeType: " + ftError(code);
        return nullptr;
    }

    if (const FT_Error code =
            FT_New_Memory_Face(impl->library, impl->bytes, FT_Long(impl->size), FT_Long(index), &impl->face);
        code != 0) {
        error = "cannot read the font " + name + ": " + ftError(code);
        return nullptr;
    }

    if (!FT_IS_SFNT(impl->face)) {
        error = name + " is not an OpenType or TrueType font";
        return nullptr;
    }

    impl->faceCount = int(std::max<FT_Long>(1, impl->face->num_faces));
    impl->blob = hb_blob_create(
        reinterpret_cast<const char*>(impl->bytes), unsigned(impl->size), HB_MEMORY_MODE_READONLY, nullptr, nullptr);
    impl->hbFace = hb_face_create(impl->blob, unsigned(index));
    impl->unitsPerEm = std::max(1u, hb_face_get_upem(impl->hbFace));
    impl->hbFont = hb_font_create(impl->hbFace);
    hb_font_set_scale(impl->hbFont, int(impl->unitsPerEm), int(impl->unitsPerEm));
    hb_font_make_immutable(impl->hbFont);

    impl->family = nameOf(impl->hbFace, HB_OT_NAME_ID_TYPOGRAPHIC_FAMILY);

    if (impl->family.empty()) {
        impl->family = impl->face->family_name != nullptr ? impl->face->family_name : name;
    }

    impl->style = nameOf(impl->hbFace, HB_OT_NAME_ID_TYPOGRAPHIC_SUBFAMILY);

    if (impl->style.empty() && impl->face->style_name != nullptr) {
        impl->style = impl->face->style_name;
    }

    impl->name = impl->family + (impl->style.empty() ? "" : " " + impl->style);
    impl->italic = (impl->face->style_flags & FT_STYLE_FLAG_ITALIC) != 0;

    if (const auto* os2 = static_cast<const TT_OS2*>(FT_Get_Sfnt_Table(impl->face, FT_SFNT_OS2));
        os2 != nullptr && os2->usWeightClass > 0) {
        impl->weight = float(os2->usWeightClass);
    }
    else if ((impl->face->style_flags & FT_STYLE_FLAG_BOLD) != 0) {
        impl->weight = 700;
    }

    impl->minimumWeight = impl->maximumWeight = impl->weight;
    hb_ot_var_axis_info_t axis{};

    if (hb_ot_var_find_axis_info(impl->hbFace, HB_TAG('w', 'g', 'h', 't'), &axis) != 0) {
        impl->variable = true;
        impl->minimumWeight = axis.min_value;
        impl->maximumWeight = axis.max_value;
        impl->weight = axis.default_value;
    }

    impl->color =
        FT_HAS_COLOR(impl->face) || hb_ot_color_has_layers(impl->hbFace) != 0 || hb_ot_color_has_png(impl->hbFace) != 0;
    readMetrics(*impl);
    return std::make_shared<FontFace>(std::move(impl));
}

// Resizes a premultiplied image: the average of the area under each pixel when it gets smaller, bilinear when it
// gets larger. Separable, horizontal then vertical.
Image resize(const Image& source, int width, int height)
{
    struct Tap
    {
        int index;
        float weight;
    };
    auto taps = [](int from, int to) {
        std::vector<std::vector<Tap>> result(static_cast<std::size_t>(to));
        const float ratio = float(from) / float(to);

        for (int i = 0; i < to; ++i) {
            auto& list = result[std::size_t(i)];

            if (ratio > 1) {
                const float start = float(i) * ratio;
                const float end = start + ratio;

                for (int s = int(start); s < from && float(s) < end; ++s) {
                    const float overlap = std::min(end, float(s + 1)) - std::max(start, float(s));

                    if (overlap > 0) {
                        list.push_back({s, overlap / ratio});
                    }
                }
            }
            else {
                const float center = (float(i) + 0.5f) * ratio - 0.5f;
                const int left = int(std::floor(center));
                const float t = center - float(left);
                list.push_back({std::clamp(left, 0, from - 1), 1 - t});
                list.push_back({std::clamp(left + 1, 0, from - 1), t});
            }
        }

        return result;
    };
    const auto columns = taps(source.width, width);
    const auto rows = taps(source.height, height);
    std::vector<float> horizontal(std::size_t(width) * std::size_t(source.height) * 4);

    for (int y = 0; y < source.height; ++y) {
        for (int x = 0; x < width; ++x) {
            float sum[4]{};

            for (const Tap& tap : columns[std::size_t(x)]) {
                const std::uint8_t* p = source.at(tap.index, y);

                for (int c = 0; c < 4; ++c) {
                    sum[c] += float(p[c]) * tap.weight;
                }
            }

            std::copy(sum, sum + 4, &horizontal[(std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4]);
        }
    }

    Image result{width, height, std::vector<std::uint8_t>(std::size_t(width) * std::size_t(height) * 4)};

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float sum[4]{};

            for (const Tap& tap : rows[std::size_t(y)]) {
                const float* p = &horizontal[(std::size_t(tap.index) * std::size_t(width) + std::size_t(x)) * 4];

                for (int c = 0; c < 4; ++c) {
                    sum[c] += p[c] * tap.weight;
                }
            }

            std::uint8_t* out = &result.pixels[(std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4];

            for (int c = 0; c < 4; ++c) {
                out[c] = std::uint8_t(std::clamp(std::lround(sum[c]), 0L, 255L));
            }
        }
    }

    return result;
}

void setWeight(FontFace::Impl& face, float weight)
{
    if (!face.variable || weight == face.currentWeight || !FT_HAS_MULTIPLE_MASTERS(face.face)) {
        return;
    }

    face.currentWeight = weight;
    FT_MM_Var* variations = nullptr;

    if (FT_Get_MM_Var(face.face, &variations) != 0) {
        return;
    }

    std::vector<FT_Fixed> coordinates(variations->num_axis);

    for (FT_UInt i = 0; i < variations->num_axis; ++i) {
        const FT_Var_Axis& axis = variations->axis[i];
        coordinates[i] = axis.def;

        if (axis.tag == FT_MAKE_TAG('w', 'g', 'h', 't')) {
            coordinates[i] = std::clamp(FT_Fixed(std::lround(weight * 65536.0f)), axis.minimum, axis.maximum);
        }
    }

    (void)FT_Set_Var_Design_Coordinates(face.face, variations->num_axis, coordinates.data());
    (void)FT_Done_MM_Var(face.library, variations);
}

} // namespace

FontFace::Impl::~Impl()
{
    if (hbFont != nullptr) {
        hb_font_destroy(hbFont);
    }

    if (hbFace != nullptr) {
        hb_face_destroy(hbFace);
    }

    if (blob != nullptr) {
        hb_blob_destroy(blob);
    }

    if (face != nullptr) {
        FT_Done_Face(face);
    }

    if (library != nullptr) {
        FT_Done_FreeType(library);
    }
}

FontFace::FontFace(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

FontFace::~FontFace() = default;

std::shared_ptr<FontFace> FontFace::load(const std::string& path, int index, std::string& error)
{
    std::size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);

    if (data == nullptr) {
        error = "cannot read " + path + ": " + SDL_GetError();
        return nullptr;
    }

    std::string bytes(static_cast<const char*>(data), size);
    SDL_free(data);
    return fromMemory(std::move(bytes), path, index, error);
}

std::vector<std::shared_ptr<FontFace>> FontFace::loadAll(const std::string& path, std::string& error)
{
    std::vector<std::shared_ptr<FontFace>> faces;
    auto first = load(path, 0, error);

    if (!first) {
        return faces;
    }

    const int count = first->faceCount();
    faces.push_back(std::move(first));

    if (count > 1) {
        // The bytes are read once: the other faces share a copy each (collections are rare).
        const std::string bytes(reinterpret_cast<const char*>(faces.front()->impl().bytes), faces.front()->impl().size);

        for (int index = 1; index < count; ++index) {
            auto face = fromMemory(bytes, path, index, error);

            if (!face) {
                return {};
            }

            faces.push_back(std::move(face));
        }
    }

    return faces;
}

std::shared_ptr<FontFace> FontFace::fromMemory(std::string data, const std::string& name, int index, std::string& error)
{
    auto impl = std::make_unique<Impl>();
    impl->owned = std::move(data);
    impl->bytes = reinterpret_cast<const unsigned char*>(impl->owned.data());
    impl->size = impl->owned.size();
    return makeFace(std::move(impl), name, index, error);
}

std::shared_ptr<FontFace> FontFace::fromStaticMemory(
    const unsigned char* data, std::size_t size, const std::string& name, int index, std::string& error)
{
    auto impl = std::make_unique<Impl>();
    impl->bytes = data;
    impl->size = size;
    return makeFace(std::move(impl), name, index, error);
}

const std::string& FontFace::family() const
{
    return m_impl->family;
}

const std::string& FontFace::style() const
{
    return m_impl->style;
}

const std::string& FontFace::name() const
{
    return m_impl->name;
}

int FontFace::faceCount() const
{
    return m_impl->faceCount;
}

float FontFace::weight() const
{
    return m_impl->weight;
}

float FontFace::minimumWeight() const
{
    return m_impl->minimumWeight;
}

float FontFace::maximumWeight() const
{
    return m_impl->maximumWeight;
}

bool FontFace::isVariable() const
{
    return m_impl->variable;
}

bool FontFace::isItalic() const
{
    return m_impl->italic;
}

bool FontFace::isColor() const
{
    return m_impl->color;
}

bool FontFace::hasCharacter(char32_t character) const
{
    hb_codepoint_t glyph = 0;
    return hb_font_get_nominal_glyph(m_impl->hbFont, character, &glyph) != 0;
}

const FontMetrics& FontFace::metrics() const
{
    return m_impl->metrics;
}

std::shared_ptr<Font> Font::create(std::shared_ptr<FontFace> face, float weight, bool italic)
{
    if (!face) {
        return nullptr;
    }

    const bool syntheticBold = weight >= 600 && face->maximumWeight() < 600;
    const bool syntheticOblique = italic && !face->isItalic();
    const float instanceWeight =
        face->isVariable() ? std::clamp(weight, face->minimumWeight(), face->maximumWeight()) : face->weight();
    return std::shared_ptr<Font>(new Font(std::move(face), instanceWeight, syntheticBold, syntheticOblique));
}

Font::Font(std::shared_ptr<FontFace> face, float weight, bool syntheticBold, bool syntheticOblique)
    : m_face(std::move(face))
    , m_weight(weight)
    , m_syntheticBold(syntheticBold)
    , m_syntheticOblique(syntheticOblique)
{
    const FontFace::Impl& impl = m_face->impl();
    hb_font_t* font = hb_font_create(impl.hbFace);
    hb_font_set_scale(font, int(impl.unitsPerEm), int(impl.unitsPerEm));

    if (impl.variable) {
        const hb_variation_t variation{HB_TAG('w', 'g', 'h', 't'), weight};
        hb_font_set_variations(font, &variation, 1);
    }

    if (syntheticBold) {
        hb_font_set_synthetic_bold(font, SyntheticBoldStrength, SyntheticBoldStrength, false);
    }

    if (syntheticOblique) {
        hb_font_set_synthetic_slant(font, SyntheticObliqueSlant);
    }

    hb_font_make_immutable(font);
    m_harfbuzz = font;
}

Font::~Font()
{
    hb_font_destroy(static_cast<hb_font_t*>(m_harfbuzz));
}

std::optional<GlyphBitmap> Font::rasterize(std::uint32_t glyph,
                                           float pixelSize,
                                           float subpixelX,
                                           std::string& error) const
{
    FontFace::Impl& face = m_face->impl();
    const std::lock_guard lock(face.lock);
    GlyphBitmap result;
    const bool bitmapFont = FT_HAS_FIXED_SIZES(face.face) && !FT_IS_SCALABLE(face.face);
    // The scale from the bitmap FreeType makes to the size asked: 1 for outlines, strike → size for color bitmaps.
    float scale = 1;
    FT_Int32 flags = FT_LOAD_NO_HINTING;

    if (bitmapFont) {
        // The strike closest to the size from above (a smaller one would be scaled up, blurred).
        FT_Int best = 0;
        const auto wanted = FT_Pos(std::lround(pixelSize * 64));

        for (FT_Int i = 1; i < face.face->num_fixed_sizes; ++i) {
            const FT_Pos ppem = face.face->available_sizes[i].y_ppem;
            const FT_Pos bestPpem = face.face->available_sizes[best].y_ppem;

            if (bestPpem < wanted ? ppem > bestPpem : (ppem >= wanted && ppem < bestPpem)) {
                best = i;
            }
        }

        const auto ppem = FT_F26Dot6(face.face->available_sizes[best].y_ppem);

        if (ppem != face.currentSize) {
            if (const FT_Error code = FT_Select_Size(face.face, best); code != 0) {
                error = "cannot select a size of " + face.name + ": " + ftError(code);
                return std::nullopt;
            }

            face.currentSize = ppem;
        }

        scale = pixelSize * 64 / float(ppem);
        flags = FT_LOAD_COLOR;
        FT_Set_Transform(face.face, nullptr, nullptr);
    }
    else {
        setWeight(face, m_weight);
        const auto size = FT_F26Dot6(std::lround(pixelSize * 64));

        if (size != face.currentSize) {
            if (const FT_Error code = FT_Set_Char_Size(face.face, 0, size, 72, 72); code != 0) {
                error = "cannot set the size of " + face.name + ": " + ftError(code);
                return std::nullopt;
            }

            face.currentSize = size;
        }

        // Light hinting: vertical only (the horizontal stems sharp on the pixels), the horizontal shapes and the
        // advances stay those of the layout at every subpixel position.
        flags = FT_LOAD_TARGET_LIGHT | (face.color ? FT_LOAD_COLOR : 0);
        FT_Matrix matrix{0x10000, m_syntheticOblique ? FT_Fixed(SyntheticObliqueSlant * 0x10000) : 0, 0, 0x10000};
        FT_Vector delta{FT_Pos(std::lround(std::clamp(subpixelX, 0.0f, 1.0f) * 64)), 0};
        FT_Set_Transform(face.face, &matrix, &delta);
    }

    if (const FT_Error code = FT_Load_Glyph(face.face, glyph, flags); code != 0) {
        error = "cannot load a glyph of " + face.name + ": " + ftError(code);
        return std::nullopt;
    }

    FT_GlyphSlot slot = face.face->glyph;

    if (slot->format == FT_GLYPH_FORMAT_OUTLINE && m_syntheticBold) {
        const auto strength = FT_Pos(std::lround(SyntheticBoldStrength * pixelSize * 64));
        FT_Outline_EmboldenXY(&slot->outline, strength, strength);
        // Emboldened around its outline: moved back so that it grows to the right and up, as HarfBuzz widens the
        // advance.
        FT_Outline_Translate(&slot->outline, strength / 2, strength / 2);
    }

    if (slot->format != FT_GLYPH_FORMAT_BITMAP) {
        if (const FT_Error code = FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL); code != 0) {
            error = "cannot render a glyph of " + face.name + ": " + ftError(code);
            return std::nullopt;
        }
    }

    const FT_Bitmap& bitmap = slot->bitmap;
    const int width = int(bitmap.width);
    const int height = int(bitmap.rows);
    result.color = bitmap.pixel_mode == FT_PIXEL_MODE_BGRA;

    if (width == 0 || height == 0) {
        return result;
    }

    Image image{width, height, std::vector<std::uint8_t>(std::size_t(width) * std::size_t(height) * 4)};

    for (int y = 0; y < height; ++y) {
        const unsigned char* row = bitmap.buffer + std::ptrdiff_t(y) * bitmap.pitch;

        for (int x = 0; x < width; ++x) {
            std::uint8_t* out = &image.pixels[(std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4];

            if (bitmap.pixel_mode == FT_PIXEL_MODE_BGRA) {
                // Already premultiplied.
                out[0] = row[x * 4 + 2];
                out[1] = row[x * 4 + 1];
                out[2] = row[x * 4];
                out[3] = row[x * 4 + 3];
            }
            else if (bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                std::fill(out, out + 4, row[x]);
            }
            else if (bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
                const std::uint8_t on = (row[x / 8] & (0x80 >> (x % 8))) != 0 ? 255 : 0;
                std::fill(out, out + 4, on);
            }
        }
    }

    if (scale != 1) {
        const int scaledWidth = std::max(1, int(std::lround(float(width) * scale)));
        const int scaledHeight = std::max(1, int(std::lround(float(height) * scale)));
        result.image = resize(image, scaledWidth, scaledHeight);
        result.left = int(std::lround(float(slot->bitmap_left) * scale));
        result.top = -int(std::lround(float(slot->bitmap_top) * scale));
    }
    else {
        result.image = std::move(image);
        result.left = slot->bitmap_left;
        result.top = -slot->bitmap_top;
    }

    return result;
}

} // namespace ikizama::gui
