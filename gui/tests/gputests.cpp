// U01: the GPU device opens offscreen, a render target is cleared and read back, the reference images work.
#include "gputest.h"

#include <SDL3/SDL_stdinc.h>

namespace ikizama::gui::tests {

#ifdef IKIZAMA_GUI_TEST_DRIVER
namespace {

// The driver of the reference images (cmake/TestDriver.cmake), also when guitests is not run by CTest; a driver given by
// the environment wins. Before any device is made.
[[maybe_unused]] const int testDriver = SDL_setenv_unsafe("VK_DRIVER_FILES", IKIZAMA_GUI_TEST_DRIVER, 0);

} // namespace
#endif

using GpuSmokeTests = GpuTest;

TEST_F(GpuSmokeTests, ClearedTargetIsReadBack)
{
    const Image image = clearedTarget(16, 8, {1.0f, 0.5f, 0.0f, 1.0f});
    ASSERT_EQ(image.pixels.size(), std::size_t(16 * 8 * 4));

    for (const auto [x, y] : {std::pair{0, 0}, std::pair{15, 7}, std::pair{8, 3}}) {
        const std::uint8_t* pixel = image.at(x, y);
        EXPECT_EQ(pixel[0], 255);
        EXPECT_NEAR(pixel[1], 128, 1);
        EXPECT_EQ(pixel[2], 0);
        EXPECT_EQ(pixel[3], 255);
    }
}

TEST_F(GpuSmokeTests, ReferenceImage)
{
    expectReference(clearedTarget(32, 16, {0.2f, 0.4f, 0.8f, 1.0f}), "smoke/clear");
}

TEST(ImageTests, Comparison)
{
    Image a{2, 1, {0, 0, 0, 255, 10, 10, 10, 255}};
    Image b = a;
    b.pixels[4] = 13;
    EXPECT_EQ(compareImages(a, b, 2).differingPixels, 1u);
    EXPECT_EQ(compareImages(a, b, 3).differingPixels, 0u);
    EXPECT_EQ(compareImages(a, b, 2).maxChannelDifference, 3);
    EXPECT_TRUE(compareImages(a, Image{1, 1, {0, 0, 0, 255}}, 2).sizeMismatch);
}

} // namespace ikizama::gui::tests
