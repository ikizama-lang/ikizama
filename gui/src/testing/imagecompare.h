#pragma once

// U12: the images of the tests compared (`ui::test::snapshot()`), with a tolerance for the drivers of the GPUs, whose
// edges and glyphs differ by little.
#include "render/image.h"

#include <cstddef>

namespace ikizama::gui::apptest {

struct ImageTolerance
{
    // The largest difference of a channel (0–255) of a pixel taken as the same.
    int channel = 16;
    // The pixels that may differ by more: these, and this part of the image.
    std::size_t pixels = 4;
    double part = 0.0002;
};

struct ImageComparison
{
    bool same = false;
    bool sizesDiffer = false;
    std::size_t differentPixels = 0;
    int largestDifference = 0;
};

[[nodiscard]] ImageComparison compareImages(const Image& expected,
                                            const Image& actual,
                                            const ImageTolerance& tolerance = {});
// The image drawn, pale, with the pixels that differ in red (those out of the expected image too).
[[nodiscard]] Image differenceImage(const Image& expected, const Image& actual, const ImageTolerance& tolerance = {});

} // namespace ikizama::gui::apptest
