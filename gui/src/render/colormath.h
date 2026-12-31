#pragma once

// U20: what is computed with colors: their texts, the color spaces they are written and mixed in, their contrast (the
// values of the module ui, the theme of the controls, the appearance given by the command line).
#include "render/color.h"

#include <optional>
#include <string_view>

namespace ikizama::gui {

// A color written as CSS writes it: `#rgb`, `#rgba`, `#rrggbb`, `#rrggbbaa`, one of its named colors or `transparent`;
// nullopt otherwise.
[[nodiscard]] std::optional<Color> parseColor(std::string_view text);

// CSS's hsl(): hue in degrees (any value, wrapped), saturation and lightness 0–1.
[[nodiscard]] Color hslColor(double hue, double saturation, double lightness, double alpha);
// OKLCh (lightness 0–1, chroma about 0–0.4, hue in degrees) to sRGB, out-of-gamut channels clipped.
[[nodiscard]] Color oklchColor(double lightness, double chroma, double hue, double alpha);

// The color at amount (0–1) of the way from one to the other, in OKLab.
[[nodiscard]] Color mixColors(const Color& from, const Color& to, double amount);

// The relative luminance of WCAG (0 black, 1 white) and the contrast of two colors (1–21); the alphas are not counted.
[[nodiscard]] double relativeLuminance(const Color& color);
[[nodiscard]] double contrastRatio(const Color& a, const Color& b);

} // namespace ikizama::gui
