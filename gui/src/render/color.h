#pragma once

// U03: colors (docs/rendering.md). The API takes colors with straight alpha in sRGB; the renderer premultiplies them
// and blends in sRGB, like the browsers. The gradients interpolate in a color space of their own (OKLab by default).
namespace ikizama::gui {

// A color with straight alpha, channels 0–1 (sRGB).
struct Color
{
    float red = 0;
    float green = 0;
    float blue = 0;
    float alpha = 1;

    friend bool operator==(const Color&, const Color&) = default;

    [[nodiscard]] static constexpr Color transparent()
    {
        return {0, 0, 0, 0};
    }
    // 0xRRGGBB, opaque.
    [[nodiscard]] static constexpr Color rgb(unsigned value)
    {
        return {float((value >> 16) & 0xff) / 255, float((value >> 8) & 0xff) / 255, float(value & 0xff) / 255, 1};
    }
    [[nodiscard]] constexpr Color withAlpha(float newAlpha) const
    {
        return {red, green, blue, newAlpha};
    }
};

// The color spaces in which a gradient interpolates its stops (always with premultiplied alpha, as CSS does).
enum class ColorSpace {
    // Perceptually uniform: no grey or dark band between two saturated colors (the default).
    Oklab,
    // sRGB as written, the gradients of most design tools and of CSS without "in <space>".
    Srgb,
    // Linear light: physically right mixes, light middles.
    LinearSrgb,
};

} // namespace ikizama::gui
