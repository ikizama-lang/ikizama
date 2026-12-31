#pragma once

// U04: fonts (docs/text.md). A FontFace is one face of a font file (FreeType rasterizes its glyphs, HarfBuzz shapes
// with it); a Font is a face at a weight and a style, the unit the layout and the glyph atlas work with: the weight of
// a variable face, or a bold and an oblique made by the library when the face has none (synthetic, as the browsers
// do).
//
// Threads: a face and its fonts are immutable once made; shaping (HarfBuzz) can run on any thread at once, the
// rasterization (FreeType) takes the lock of the face.
#include "render/image.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

// The vertical metrics of a face, in em (multiply by the size).
struct FontMetrics
{
    // Above the baseline, positive.
    float ascender = 0;
    // Below the baseline, positive.
    float descender = 0;
    float lineGap = 0;
    // The top of the underline below the baseline, and its thickness.
    float underlinePosition = 0;
    float underlineThickness = 0;
    // The middle of the strikethrough above the baseline, and its thickness.
    float strikeoutPosition = 0;
    float strikeoutThickness = 0;
};

// A glyph rasterized at a size in pixels.
struct GlyphBitmap
{
    // Premultiplied: white with the coverage as alpha, or the colors of an emoji. Empty for a space.
    Image image;
    // The top-left corner of the image from the pen on the baseline, in pixels (y down).
    int left = 0;
    int top = 0;
    // The glyph has its own colors (an emoji): the color of the text does not tint it, only its alpha counts.
    bool color = false;
};

class FontFace
{
public:
    // One face of a file (index: the face in a collection, .ttc), read through SDL (UTF-8 paths); nullptr on failure
    // (error set). A Git LFS pointer instead of the font is reported as such.
    [[nodiscard]] static std::shared_ptr<FontFace> load(const std::string& path, int index, std::string& error);
    // Every face of a file.
    [[nodiscard]] static std::vector<std::shared_ptr<FontFace>> loadAll(const std::string& path, std::string& error);
    // A face from the bytes of a file; name is used in the messages.
    [[nodiscard]] static std::shared_ptr<FontFace> fromMemory(std::string data,
                                                              const std::string& name,
                                                              int index,
                                                              std::string& error);
    // From bytes that outlive the face (the fonts embedded in the library).
    [[nodiscard]] static std::shared_ptr<FontFace> fromStaticMemory(
        const unsigned char* data, std::size_t size, const std::string& name, int index, std::string& error);
    ~FontFace();

    FontFace(const FontFace&) = delete;
    FontFace& operator=(const FontFace&) = delete;

    // The typographic family ("Noto Sans Arabic"), the style ("Bold Italic") and the name for the messages.
    [[nodiscard]] const std::string& family() const;
    [[nodiscard]] const std::string& style() const;
    [[nodiscard]] const std::string& name() const;
    // The number of faces of its file.
    [[nodiscard]] int faceCount() const;
    // The weight it declares (OS/2 usWeightClass, 400 regular, 700 bold) and the range of its wght axis (both the
    // declared weight when it has none).
    [[nodiscard]] float weight() const;
    [[nodiscard]] float minimumWeight() const;
    [[nodiscard]] float maximumWeight() const;
    [[nodiscard]] bool isVariable() const;
    [[nodiscard]] bool isItalic() const;
    // A face of color glyphs (emoji: bitmaps CBDT/sbix, layers COLR).
    [[nodiscard]] bool isColor() const;
    [[nodiscard]] bool hasCharacter(char32_t character) const;
    [[nodiscard]] const FontMetrics& metrics() const;

    // FreeType and HarfBuzz (text/fontimpl.h).
    struct Impl;
    [[nodiscard]] Impl& impl() const
    {
        return *m_impl;
    }
    // Made by the functions above.
    explicit FontFace(std::unique_ptr<Impl> impl);

private:
    std::unique_ptr<Impl> m_impl;
};

// A face at a weight and a style.
class Font
{
public:
    // The weight goes on the wght axis of a variable face (clamped to it). A bold is synthesized (the outlines
    // emboldened, the advances widened) when the weight is 600 or more and the face cannot reach 600; an oblique when
    // italic is asked of a face that is not italic.
    [[nodiscard]] static std::shared_ptr<Font> create(std::shared_ptr<FontFace> face, float weight, bool italic);
    ~Font();

    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    [[nodiscard]] const FontFace& face() const
    {
        return *m_face;
    }
    [[nodiscard]] const std::shared_ptr<FontFace>& sharedFace() const
    {
        return m_face;
    }
    [[nodiscard]] float weight() const
    {
        return m_weight;
    }
    [[nodiscard]] bool syntheticBold() const
    {
        return m_syntheticBold;
    }
    [[nodiscard]] bool syntheticOblique() const
    {
        return m_syntheticOblique;
    }
    [[nodiscard]] bool hasCharacter(char32_t character) const
    {
        return m_face->hasCharacter(character);
    }
    [[nodiscard]] const FontMetrics& metrics() const
    {
        return m_face->metrics();
    }

    // The glyph (an index of the face, from the shaping) at a size in pixels, its pen moved right by subpixelX
    // (0–1, the horizontal subpixel positioning); nullopt on failure (error set). Color bitmap glyphs are scaled from
    // their nearest size and ignore subpixelX.
    [[nodiscard]] std::optional<GlyphBitmap> rasterize(std::uint32_t glyph,
                                                       float pixelSize,
                                                       float subpixelX,
                                                       std::string& error) const;

    // The HarfBuzz font of the instance (hb_font_t), for the layout.
    [[nodiscard]] void* harfbuzz() const
    {
        return m_harfbuzz;
    }

private:
    Font(std::shared_ptr<FontFace> face, float weight, bool syntheticBold, bool syntheticOblique);

    std::shared_ptr<FontFace> m_face;
    float m_weight;
    bool m_syntheticBold;
    bool m_syntheticOblique;
    void* m_harfbuzz = nullptr;
};

// The amount a synthetic bold widens a glyph, in em, and the slant of a synthetic oblique.
inline constexpr float SyntheticBoldStrength = 1.0f / 24;
inline constexpr float SyntheticObliqueSlant = 0.2f;

} // namespace ikizama::gui
