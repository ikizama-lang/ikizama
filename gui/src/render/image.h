#pragma once

// U02: an image in memory, the pixels of a target read back (screenshots of headless windows, tests). The renderer
// (U03) and the images (U05) build on it.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ikizama::gui {

// Pixels RGBA, 8 bits per channel, rows top to bottom without padding.
struct Image
{
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;

    [[nodiscard]] bool empty() const
    {
        return width == 0 || height == 0;
    }
    [[nodiscard]] const std::uint8_t* at(int x, int y) const
    {
        return pixels.data() + (std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4;
    }
};

} // namespace ikizama::gui
