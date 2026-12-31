#include "testing/imagecompare.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ikizama::gui::apptest {

namespace {

int pixelDifference(const std::uint8_t* a, const std::uint8_t* b)
{
    int largest = 0;

    for (int channel = 0; channel < 4; ++channel) {
        largest = std::max(largest, std::abs(int(a[channel]) - int(b[channel])));
    }

    return largest;
}

} // namespace

ImageComparison compareImages(const Image& expected, const Image& actual, const ImageTolerance& tolerance)
{
    ImageComparison result;

    if (expected.width != actual.width || expected.height != actual.height) {
        result.sizesDiffer = true;
        return result;
    }

    for (int y = 0; y < actual.height; ++y) {
        for (int x = 0; x < actual.width; ++x) {
            const int difference = pixelDifference(expected.at(x, y), actual.at(x, y));
            result.largestDifference = std::max(result.largestDifference, difference);

            if (difference > tolerance.channel) {
                ++result.differentPixels;
            }
        }
    }

    const double allowed = double(tolerance.pixels) + tolerance.part * double(actual.width) * double(actual.height);
    result.same = double(result.differentPixels) <= allowed;
    return result;
}

Image differenceImage(const Image& expected, const Image& actual, const ImageTolerance& tolerance)
{
    Image result;
    result.width = std::max(expected.width, actual.width);
    result.height = std::max(expected.height, actual.height);
    result.pixels.reserve(std::size_t(result.width) * std::size_t(result.height) * 4);

    for (int y = 0; y < result.height; ++y) {
        for (int x = 0; x < result.width; ++x) {
            const bool inExpected = x < expected.width && y < expected.height;
            const bool inActual = x < actual.width && y < actual.height;

            if (inExpected && inActual && pixelDifference(expected.at(x, y), actual.at(x, y)) <= tolerance.channel) {
                const std::uint8_t* pixel = actual.at(x, y);
                const int gray = (int(pixel[0]) * 3 + int(pixel[1]) * 6 + int(pixel[2])) / 10;
                const auto pale = std::uint8_t(191 + gray / 4);
                result.pixels.insert(result.pixels.end(), {pale, pale, pale, 255});
            }
            else {
                result.pixels.insert(result.pixels.end(), {220, 20, 40, 255});
            }
        }
    }

    return result;
}

} // namespace ikizama::gui::apptest
