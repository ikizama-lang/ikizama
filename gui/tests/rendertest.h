#pragma once

// U03: a renderer on the device of the GPU tests and a list drawn into an offscreen target, read back (shared by the
// tests of the renderer and of the text, U04).
#include "gputest.h"

#include "render/renderer.h"

namespace ikizama::gui::tests {

class RenderTest : public GpuTest
{
protected:
    void SetUp() override
    {
        GpuTest::SetUp();

        if (IsSkipped()) {
            return;
        }

        std::string error;
        m_renderer = Renderer::create(g_device, error);
        ASSERT_TRUE(m_renderer) << error;
    }

    // The list drawn into a target of the logical size at the scale (pixels: size × scale), read back.
    Image render(
        const RenderList& list, float width, float height, float scale = 1, Color background = {0.96f, 0.96f, 0.98f, 1})
    {
        const int pixelWidth = int(std::lround(width * scale));
        const int pixelHeight = int(std::lround(height * scale));
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = Uint32(pixelWidth);
        info.height = Uint32(pixelHeight);
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(g_device, &info);
        EXPECT_NE(texture, nullptr) << SDL_GetError();

        if (texture == nullptr) {
            return {};
        }

        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(g_device);
        std::string error;
        const bool drawn = m_renderer->draw(
            commands, {texture, info.format, pixelWidth, pixelHeight, scale}, m_surface, background, list, error);
        EXPECT_TRUE(drawn) << error;
        Image image = download(commands, texture, pixelWidth, pixelHeight);
        SDL_ReleaseGPUTexture(g_device, texture);
        return image;
    }

    static void expectPixel(const Image& image, int x, int y, Color color, int tolerance = 1)
    {
        const std::uint8_t* pixel = image.at(x, y);
        const float expected[4] = {
            color.red * color.alpha, color.green * color.alpha, color.blue * color.alpha, color.alpha};
        for (int channel = 0; channel < 4; ++channel) {
            EXPECT_NEAR(int(pixel[channel]), int(std::lround(expected[channel] * 255)), tolerance)
                << "pixel " << x << "," << y << " channel " << channel;
        }
    }

    std::unique_ptr<Renderer> m_renderer;
    RenderSurface m_surface;
};

} // namespace ikizama::gui::tests
