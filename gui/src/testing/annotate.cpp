#include "testing/annotate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ikizama::gui::apptest {

namespace {

// A font of 5x7 pixels for the labels: each row is 5 bits, the left one the highest.
using Glyph = std::array<std::uint8_t, 7>;

constexpr Glyph Digits[] = {
    {0b01110, 0b10001, 0b10011, 0b10101, 0b11001, 0b10001, 0b01110}, // 0
    {0b00100, 0b01100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110}, // 1
    {0b01110, 0b10001, 0b00001, 0b00010, 0b00100, 0b01000, 0b11111}, // 2
    {0b11111, 0b00010, 0b00100, 0b00010, 0b00001, 0b10001, 0b01110}, // 3
    {0b00010, 0b00110, 0b01010, 0b10010, 0b11111, 0b00010, 0b00010}, // 4
    {0b11111, 0b10000, 0b11110, 0b00001, 0b00001, 0b10001, 0b01110}, // 5
    {0b00110, 0b01000, 0b10000, 0b11110, 0b10001, 0b10001, 0b01110}, // 6
    {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b01000, 0b01000}, // 7
    {0b01110, 0b10001, 0b10001, 0b01110, 0b10001, 0b10001, 0b01110}, // 8
    {0b01110, 0b10001, 0b10001, 0b01111, 0b00001, 0b00010, 0b01100}, // 9
};
constexpr Glyph At = {0b01110, 0b10001, 0b10111, 0b10101, 0b10111, 0b10000, 0b01111};

constexpr std::array<std::uint8_t, 3> Accent = {0xe1, 0x1d, 0x48};
constexpr std::array<std::uint8_t, 3> White = {0xff, 0xff, 0xff};

void fill(Image& image, int left, int top, int right, int bottom, const std::array<std::uint8_t, 3>& color)
{
    left = std::clamp(left, 0, image.width);
    right = std::clamp(right, 0, image.width);
    top = std::clamp(top, 0, image.height);
    bottom = std::clamp(bottom, 0, image.height);

    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            std::uint8_t* pixel =
                image.pixels.data() + (std::size_t(y) * std::size_t(image.width) + std::size_t(x)) * 4;
            pixel[0] = color[0];
            pixel[1] = color[1];
            pixel[2] = color[2];
            pixel[3] = 0xff;
        }
    }
}

const Glyph* glyphOf(char c)
{
    if (c >= '0' && c <= '9') {
        return &Digits[c - '0'];
    }

    return c == '@' ? &At : nullptr;
}

} // namespace

void annotate(Image& image, float scale, const std::vector<Annotation>& annotations)
{
    if (image.empty()) {
        return;
    }

    // The pixels of a pixel of the font, and of the frame.
    const int dot = std::max(1, int(std::lround(scale * 1.5f)));
    const int line = std::max(1, int(std::lround(scale)));

    for (const Annotation& annotation : annotations) {
        const int left = int(std::floor(annotation.rect.x * scale));
        const int top = int(std::floor(annotation.rect.y * scale));
        const int right = int(std::ceil(annotation.rect.right() * scale));
        const int bottom = int(std::ceil(annotation.rect.bottom() * scale));
        fill(image, left, top, right, top + line, Accent);
        fill(image, left, bottom - line, right, bottom, Accent);
        fill(image, left, top, left + line, bottom, Accent);
        fill(image, right - line, top, right, bottom, Accent);

        // The label over the top left corner (inside it when there is no room above), inside the image.
        const int glyphs = int(annotation.label.size());
        const int width = (glyphs * 6 + 1) * dot;
        const int height = 9 * dot;
        const int labelLeft = std::clamp(left, 0, std::max(0, image.width - width));
        const int labelTop = std::clamp(top - height >= 0 ? top - height : top, 0, std::max(0, image.height - height));
        fill(image, labelLeft, labelTop, labelLeft + width, labelTop + height, Accent);

        for (int index = 0; index < glyphs; ++index) {
            const Glyph* glyph = glyphOf(annotation.label[std::size_t(index)]);

            if (glyph == nullptr) {
                continue;
            }

            for (int row = 0; row < 7; ++row) {
                for (int column = 0; column < 5; ++column) {
                    if (((*glyph)[std::size_t(row)] >> (4 - column) & 1) != 0) {
                        const int x = labelLeft + (1 + index * 6 + column) * dot;
                        const int y = labelTop + (1 + row) * dot;
                        fill(image, x, y, x + dot, y + dot, White);
                    }
                }
            }
        }
    }
}

} // namespace ikizama::gui::apptest
