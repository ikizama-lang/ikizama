#pragma once

// U01: the fixture of the tests on a real GPU device. The frames are drawn offscreen into render targets, read back and
// checked pixel by pixel and against reference images (references/<name>.png, rewritten with IKIZAMA_BLESS=1; written
// with lavapipe, the software Vulkan of Mesa, like the CI). Without a GPU device the tests are skipped, never failed.
// The images and the readback are the library's (U02).
#include "render/image.h"
#include "render/readback.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_surface.h>
#include <SDL3_image/SDL_image.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

struct ImageDifference
{
    bool sizeMismatch = false;
    std::size_t differingPixels = 0;
    int maxChannelDifference = 0;
};

inline ImageDifference compareImages(const Image& actual, const Image& expected, int tolerance)
{
    ImageDifference difference;

    if (actual.width != expected.width || actual.height != expected.height) {
        difference.sizeMismatch = true;
        return difference;
    }

    for (std::size_t pixel = 0; pixel < actual.pixels.size() / 4; ++pixel) {
        int largest = 0;

        for (std::size_t channel = 0; channel < 4; ++channel) {
            largest = std::max(
                largest, std::abs(int(actual.pixels[pixel * 4 + channel]) - int(expected.pixels[pixel * 4 + channel])));
        }

        difference.maxChannelDifference = std::max(difference.maxChannelDifference, largest);

        if (largest > tolerance) {
            ++difference.differingPixels;
        }
    }

    return difference;
}

inline bool savePng(const Image& image, const std::string& path)
{
    SDL_Surface* surface = SDL_CreateSurfaceFrom(image.width,
                                                 image.height,
                                                 SDL_PIXELFORMAT_ABGR8888,
                                                 const_cast<std::uint8_t*>(image.pixels.data()),
                                                 image.width * 4);
    if (surface == nullptr) {
        return false;
    }

    const bool saved = IMG_SavePNG(surface, path.c_str());
    SDL_DestroySurface(surface);
    return saved;
}

inline std::optional<Image> loadPng(const std::string& path)
{
    SDL_Surface* loaded = IMG_Load(path.c_str());

    if (loaded == nullptr) {
        return std::nullopt;
    }

    SDL_Surface* surface = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ABGR8888);
    SDL_DestroySurface(loaded);

    if (surface == nullptr) {
        return std::nullopt;
    }

    Image image{surface->w, surface->h, std::vector<std::uint8_t>(std::size_t(surface->w) * surface->h * 4)};

    for (int y = 0; y < surface->h; ++y) {
        std::memcpy(image.pixels.data() + std::size_t(y) * surface->w * 4,
                    static_cast<const std::uint8_t*>(surface->pixels) + std::size_t(y) * surface->pitch,
                    std::size_t(surface->w) * 4);
    }

    SDL_DestroySurface(surface);
    return image;
}

// Compares with references/<name>.png (name: e.g. smoke/clear; rewritten with IKIZAMA_BLESS=1); on a difference the
// image drawn is written into the folder of the test files as <name>.actual.png, / turned into _.
inline void expectReference(const Image& actual,
                            const std::string& name,
                            int tolerance = 2,
                            std::size_t maxDifferingPixels = 0)
{
    const std::filesystem::path reference = std::filesystem::path(IKIZAMA_GUI_REFERENCES_DIR) / (name + ".png");

    if (const char* bless = std::getenv("IKIZAMA_BLESS"); bless != nullptr && std::string(bless) == "1") {
        std::filesystem::create_directories(reference.parent_path());
        ASSERT_TRUE(savePng(actual, reference.string())) << SDL_GetError();
        return;
    }

    const auto expected = loadPng(reference.string());
    ASSERT_TRUE(expected) << "missing reference " << reference.string()
                          << " (IKIZAMA_BLESS=1 writes it): " << SDL_GetError();
    const ImageDifference difference = compareImages(actual, *expected, tolerance);
    const bool same = !difference.sizeMismatch && difference.differingPixels <= maxDifferingPixels;

    if (!same) {
        std::filesystem::create_directories(IKIZAMA_GUI_TEST_DIR);
        std::string file = name;
        std::replace(file.begin(), file.end(), '/', '_');
        (void)savePng(actual, std::string(IKIZAMA_GUI_TEST_DIR) + "/" + file + ".actual.png");
    }

    EXPECT_TRUE(same) << name << ": " << difference.differingPixels << " pixels differ (max channel difference "
                      << difference.maxChannelDifference << ")" << (difference.sizeMismatch ? ", size mismatch" : "");
}

inline SDL_GPUDevice* g_device = nullptr;

class GpuTest : public testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        // SDL_GPU needs the video subsystem, not a window nor a display (the CI has none): the offscreen driver.
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");

        if (!SDL_Init(SDL_INIT_VIDEO)) {
            return;
        }

        g_device = SDL_CreateGPUDevice(
            SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_MSL, false, nullptr);
    }
    static void TearDownTestSuite()
    {
        if (g_device != nullptr) {
            SDL_DestroyGPUDevice(g_device);
            g_device = nullptr;
        }

        SDL_Quit();
    }

    void SetUp() override
    {
        if (g_device == nullptr) {
            GTEST_SKIP() << "no GPU device: " << SDL_GetError();
        }
    }

    // A render target of width × height pixels (RGBA8), cleared with the color, read back.
    Image clearedTarget(int width, int height, SDL_FColor clear)
    {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = Uint32(width);
        info.height = Uint32(height);
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(g_device, &info);
        EXPECT_NE(texture, nullptr) << SDL_GetError();

        if (texture == nullptr) {
            return {};
        }

        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(g_device);
        SDL_GPUColorTargetInfo target{};
        target.texture = texture;
        target.clear_color = clear;
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(commands, &target, 1, nullptr));
        Image image = download(commands, texture, width, height);
        SDL_ReleaseGPUTexture(g_device, texture);
        return image;
    }

    // Copies the texture into memory at the end of the commands, submits them and waits.
    Image download(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* texture, int width, int height)
    {
        return readTexture(g_device, commands, texture, width, height);
    }

    void expectReference(const Image& actual,
                         const std::string& name,
                         int tolerance = 2,
                         std::size_t maxDifferingPixels = 0)
    {
        tests::expectReference(actual, name, tolerance, maxDifferingPixels);
    }
};

} // namespace ikizama::gui::tests
