#include "window/window.h"

#include <SDL3/SDL_keyboard.h>

#include "render/readback.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace ikizama::gui {

namespace {

// On Wayland the desktop draws no title bar: libdecor does, with one of GTK that does not get narrower than about 180
// points. SDL (3.4) goes on making the content smaller under it, and what is behind the window shows through the frame.
constexpr int NarrowestWaylandWindow = 240;

// The format of the headless targets (the swapchains have the format of the system).
constexpr SDL_GPUTextureFormat OffscreenFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

WindowGeometry readGeometry(SDL_Window* window)
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    return WindowGeometry::fromPixels(width, height, SDL_GetWindowDisplayScale(window));
}

bool isWayland()
{
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver != nullptr && std::string_view(driver) == "wayland";
}

// U29: a window remembered goes back where it was only when its title bar is still on a screen (one may have gone).
bool isOnAScreen(const Point& position, SDL_Window* window)
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window, &width, &height);
    const SDL_Rect top{int(std::lround(position.x)), int(std::lround(position.y)), std::max(width, 1), 32};
    int count = 0;
    SDL_DisplayID* displays = SDL_GetDisplays(&count);
    bool seen = false;

    for (int index = 0; index < count && !seen; ++index) {
        SDL_Rect bounds;
        SDL_Rect common;
        seen = SDL_GetDisplayUsableBounds(displays[index], &bounds) &&
               SDL_GetRectIntersection(&top, &bounds, &common) && common.w >= std::min(64, top.w) && common.h >= 16;
    }

    SDL_free(displays);
    return seen;
}

} // namespace

std::unique_ptr<Window> Window::create(SDL_GPUDevice* device,
                                       WindowId id,
                                       const WindowOptions& options,
                                       const Window* parent,
                                       std::string& error,
                                       const platform::AccessibilityBridge::Handlers* accessibility)
{
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;

    if (options.resizable) {
        flags |= SDL_WINDOW_RESIZABLE;
    }

    const int width = std::max(1, int(std::lround(options.width)));
    const int height = std::max(1, int(std::lround(options.height)));
    SDL_Window* window = SDL_CreateWindow(options.title.c_str(), width, height, flags);

    if (window == nullptr) {
        error = std::string("cannot create the window: ") + SDL_GetError();
        return nullptr;
    }

    // The size of SDL is in the coordinates of the screen (points on macOS, pixels on Windows): the logical size asked
    // is that × the display scale / the pixel density.
    const float scale = SDL_GetWindowDisplayScale(window);
    const float density = SDL_GetWindowPixelDensity(window);

    if (scale > 0 && density > 0 && scale != density) {
        SDL_SetWindowSize(window,
                          std::max(1, int(std::lround(options.width * scale / density))),
                          std::max(1, int(std::lround(options.height * scale / density))));
    }

    std::unique_ptr<Window> result(new Window(device, id, window));

    if (!SDL_ClaimWindowForGPUDevice(device, window)) {
        error = std::string("cannot use the window with the GPU device: ") + SDL_GetError();
        return nullptr;
    }

    result->m_claimed = true;
    result->m_geometry = readGeometry(window);
    result->setMinimumSize(options.minimumWidth, options.minimumHeight);

    if (!SDL_SetGPUSwapchainParameters(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC)) {
        error = std::string("cannot set the present mode: ") + SDL_GetError();
        return nullptr;
    }

    if (parent != nullptr && parent->sdlWindow() != nullptr) {
        // U24: over the middle of the window it belongs to (where the system lets the program place its windows).
        int x = 0;
        int y = 0;
        int parentWidth = 0;
        int parentHeight = 0;
        int ownWidth = 0;
        int ownHeight = 0;
        SDL_GetWindowPosition(parent->sdlWindow(), &x, &y);
        SDL_GetWindowSize(parent->sdlWindow(), &parentWidth, &parentHeight);
        SDL_GetWindowSize(window, &ownWidth, &ownHeight);
        SDL_SetWindowPosition(window, x + (parentWidth - ownWidth) / 2, y + (parentHeight - ownHeight) / 2);
        result->setParent(parent, options.modal);
    }
    else if (options.position && isOnAScreen(*options.position, window)) {
        // U29: where it was (a window remembered), when that is still on a screen.
        SDL_SetWindowPosition(window, int(std::lround(options.position->x)), int(std::lround(options.position->y)));
    }

    result->m_remember = options.remember;

    if (options.maximized && options.resizable) {
        SDL_MaximizeWindow(window);
    }

    // U28: before it is shown (the adapter of Windows subclasses it).
    if (accessibility != nullptr) {
        result->m_accessibility = platform::AccessibilityBridge::create(window, *accessibility);
    }

    SDL_ShowWindow(window);
    result->m_geometry = readGeometry(window);
    return result;
}

std::unique_ptr<Window> Window::createPopup(SDL_GPUDevice* device,
                                            WindowId id,
                                            const Window& parent,
                                            const WindowOptions& options,
                                            std::string& error,
                                            const platform::AccessibilityBridge::Handlers* accessibility)
{
    const float factor = parent.toLogical();
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, parent.sdlWindow());
    SDL_SetBooleanProperty(properties,
                           options.kind == WindowOptions::Kind::ToolTip ? SDL_PROP_WINDOW_CREATE_TOOLTIP_BOOLEAN
                                                                        : SDL_PROP_WINDOW_CREATE_MENU_BOOLEAN,
                           true);
    SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_X_NUMBER, std::lround(options.x / factor));
    SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_Y_NUMBER, std::lround(options.y / factor));
    SDL_SetNumberProperty(
        properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, std::max(1L, std::lround(options.width / factor)));
    SDL_SetNumberProperty(
        properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, std::max(1L, std::lround(options.height / factor)));
    SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, true);
    SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_TRANSPARENT_BOOLEAN, true);
    SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
    // The keyboard stays with the window around it, which gives the keys to the popup: the same on every system.
    SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_FOCUSABLE_BOOLEAN, false);
    // It was placed on the screen already, but where the position of the windows is not known (Wayland).
    const char* driver = SDL_GetCurrentVideoDriver();
    SDL_SetBooleanProperty(properties,
                           SDL_PROP_WINDOW_CREATE_CONSTRAIN_POPUP_BOOLEAN,
                           driver != nullptr && std::string_view(driver) == "wayland");
    SDL_Window* window = SDL_CreateWindowWithProperties(properties);
    SDL_DestroyProperties(properties);

    if (window == nullptr) {
        error = std::string("cannot create the window of a popup: ") + SDL_GetError();
        return nullptr;
    }

    std::unique_ptr<Window> result(new Window(device, id, window));
    result->m_popup = true;
    result->m_parent = &parent;
    result->m_parentId = parent.id();
    result->m_presenter = SDL_CreateRenderer(window, nullptr);

    if (result->m_presenter == nullptr) {
        error = std::string("cannot draw the window of a popup: ") + SDL_GetError();
        return nullptr;
    }

    // Nothing is seen before its first frame.
    SDL_SetRenderDrawColor(result->m_presenter, 0, 0, 0, 0);
    SDL_RenderClear(result->m_presenter);
    SDL_RenderPresent(result->m_presenter);

    if (accessibility != nullptr) {
        result->m_accessibility = platform::AccessibilityBridge::create(window, *accessibility);
    }

    SDL_ShowWindow(window);
    result->m_geometry = readGeometry(window);
    return result;
}

void Window::present()
{
    if (m_presenter == nullptr || !m_drawn) {
        return;
    }

    const Image image = readPixels();

    if (image.empty()) {
        return;
    }

    if (m_presented == nullptr || m_presented->w != image.width || m_presented->h != image.height) {
        SDL_DestroyTexture(m_presented);
        m_presented = SDL_CreateTexture(
            m_presenter, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, image.width, image.height);
        // The pixels as they are, their alpha too (premultiplied, as the compositors want them).
        SDL_SetTextureBlendMode(m_presented, SDL_BLENDMODE_NONE);
    }

    SDL_UpdateTexture(m_presented, nullptr, image.pixels.data(), image.width * 4);
    SDL_RenderClear(m_presenter);
    SDL_RenderTexture(m_presenter, m_presented, nullptr, nullptr);
    SDL_RenderPresent(m_presenter);
}

void Window::setArea(const Rect& area)
{
    if (m_window == nullptr) {
        m_geometry =
            WindowGeometry::fromLogical(std::max(1.0f, area.width), std::max(1.0f, area.height), m_geometry.scale);
        m_damaged = true;
        return;
    }

    if (m_parent == nullptr) {
        return;
    }

    const float factor = m_parent->toLogical();
    SDL_SetWindowPosition(m_window, int(std::lround(area.x / factor)), int(std::lround(area.y / factor)));
    SDL_SetWindowSize(m_window,
                      std::max(1, int(std::lround(area.width / factor))),
                      std::max(1, int(std::lround(area.height / factor))));
    refreshGeometry();
}

void Window::setParent(const Window* parent, bool modal)
{
    m_parentId = parent != nullptr ? parent->id() : 0;

    if (m_window == nullptr || (parent != nullptr && parent->sdlWindow() == nullptr)) {
        return;
    }

    // A modal window keeps its parent: not modal while it changes.
    SDL_SetWindowModal(m_window, false);
    SDL_SetWindowParent(m_window, parent != nullptr ? parent->sdlWindow() : nullptr);

    if (modal && parent != nullptr) {
        SDL_SetWindowModal(m_window, true);
    }
}

std::optional<Rect> Window::screenChanged()
{
    if (m_window == nullptr || m_presenter != nullptr) {
        return std::nullopt;
    }

    SDL_Rect bounds;

    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(m_window), &bounds)) {
        return std::nullopt;
    }

    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(m_window, &width, &height);
    const char* driver = SDL_GetCurrentVideoDriver();
    SDL_Rect around{};

    if (driver != nullptr && std::string_view(driver) == "wayland") {
        // Where the window is is not told: a whole screen on each side, and the compositor moves what goes out.
        around = {-bounds.w, -bounds.h, 2 * bounds.w + width, 2 * bounds.h + height};
    }
    else {
        SDL_GetWindowPosition(m_window, &x, &y);
        around = {bounds.x - x, bounds.y - y, bounds.w, bounds.h};
    }

    const float factor = toLogical();
    const Rect screen{
        float(around.x) * factor, float(around.y) * factor, float(around.w) * factor, float(around.h) * factor};
    if (m_screen == screen) {
        return std::nullopt;
    }

    m_screen = screen;
    return screen;
}

std::unique_ptr<Window> Window::createHeadless(SDL_GPUDevice* device,
                                               WindowId id,
                                               const WindowOptions& options,
                                               float scale)
{
    std::unique_ptr<Window> result(new Window(device, id, nullptr));
    result->m_geometry =
        WindowGeometry::fromLogical(std::max(1.0f, options.width), std::max(1.0f, options.height), scale);
    result->m_minimum = {options.minimumWidth, options.minimumHeight};
    result->m_parentId = options.parent;
    result->m_popup = options.kind != WindowOptions::Kind::Normal;
    return result;
}

bool Window::notePlacement()
{
    if (m_window == nullptr || m_remember.empty()) {
        return false;
    }

    const RememberedWindow before = m_normal;
    const SDL_WindowFlags flags = SDL_GetWindowFlags(m_window);
    m_normal.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;

    if ((flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN)) == 0) {
        const WindowGeometry geometry = readGeometry(m_window);
        m_normal.width = geometry.logicalWidth;
        m_normal.height = geometry.logicalHeight;
        m_normal.position.reset();

        // Wayland does not say where the window is (0, 0 always).
        if (int x = 0, y = 0; SDL_GetWindowPosition(m_window, &x, &y) && !isWayland()) {
            m_normal.position = Point{float(x), float(y)};
        }
    }

    return !(m_normal == before);
}

Window::Window(SDL_GPUDevice* device, WindowId id, SDL_Window* window) : m_device(device), m_id(id), m_window(window)
{
}

Window::~Window()
{
    // U28: the screen readers leave it before it goes.
    m_accessibility.reset();

    if (m_mirror != nullptr) {
        SDL_WaitForGPUIdle(m_device);
        SDL_ReleaseWindowFromGPUDevice(m_device, m_mirror);
        SDL_DestroyWindow(m_mirror);
    }

    if (m_offscreen != nullptr) {
        SDL_ReleaseGPUTexture(m_device, m_offscreen);
    }

    if (m_presenter != nullptr) {
        SDL_DestroyTexture(m_presented);
        SDL_DestroyRenderer(m_presenter);
    }

    if (m_window != nullptr) {
        if (m_claimed) {
            SDL_WaitForGPUIdle(m_device);
            SDL_ReleaseWindowFromGPUDevice(m_device, m_window);
        }

        SDL_DestroyWindow(m_window);
    }
}

bool Window::showMirror(const std::string& title, std::string& error)
{
    if (m_device == nullptr) {
        error = "no GPU device";
        return false;
    }

    // The size of SDL is in the coordinates of the screen: the logical size on a screen at 100%.
    SDL_Window* window = SDL_CreateWindow(title.c_str(),
                                          std::max(1, int(std::lround(m_geometry.logicalWidth))),
                                          std::max(1, int(std::lround(m_geometry.logicalHeight))),
                                          SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        error = std::string("cannot create the window: ") + SDL_GetError();
        return false;
    }

    if (!SDL_ClaimWindowForGPUDevice(m_device, window)) {
        error = std::string("cannot use the window with the GPU device: ") + SDL_GetError();
        SDL_DestroyWindow(window);
        return false;
    }

    m_mirror = window;
    return true;
}

SDL_WindowID Window::mirrorId() const
{
    return m_mirror != nullptr ? SDL_GetWindowID(m_mirror) : 0;
}

void Window::presentMirror(SDL_GPUCommandBuffer* commands)
{
    if (m_mirror == nullptr || m_offscreen == nullptr || !m_drawn) {
        return;
    }

    // The logical size may have changed (a resize of the driver).
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(m_mirror, &width, &height);
    const int wanted = std::max(1, int(std::lround(m_geometry.logicalWidth)));
    const int wantedHeight = std::max(1, int(std::lround(m_geometry.logicalHeight)));

    if (width != wanted || height != wantedHeight) {
        SDL_SetWindowSize(m_mirror, wanted, wantedHeight);
    }

    SDL_GPUTexture* target = nullptr;
    Uint32 targetWidth = 0;
    Uint32 targetHeight = 0;

    if (!SDL_AcquireGPUSwapchainTexture(commands, m_mirror, &target, &targetWidth, &targetHeight) ||
        target == nullptr) {
        return;
    }

    SDL_GPUBlitInfo blit{};
    blit.source.texture = m_offscreen;
    blit.source.w = Uint32(m_offscreenWidth);
    blit.source.h = Uint32(m_offscreenHeight);
    blit.destination.texture = target;
    blit.destination.w = targetWidth;
    blit.destination.h = targetHeight;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(commands, &blit);
}

SDL_WindowID Window::sdlId() const
{
    return m_window != nullptr ? SDL_GetWindowID(m_window) : 0;
}

float Window::toLogical() const
{
    if (m_window == nullptr) {
        return 1;
    }

    // Points (macOS, Wayland) or pixels (Windows, X11): pixels per unit of the window, over pixels per logical unit.
    const float density = SDL_GetWindowPixelDensity(m_window);
    const float scale = m_geometry.scale;
    return density > 0 && scale > 0 ? density / scale : 1.0f;
}

void Window::setMinimumSize(float logicalWidth, float logicalHeight)
{
    m_minimum = {logicalWidth, logicalHeight};

    if (m_window == nullptr) {
        return;
    }

    const float factor = toLogical();
    int width = std::max(0, int(std::lround(logicalWidth / factor)));
    const char* driver = SDL_GetCurrentVideoDriver();

    if (driver != nullptr && std::string_view(driver) == "wayland") {
        width = std::max(width, NarrowestWaylandWindow);
    }

    SDL_SetWindowMinimumSize(m_window, width, std::max(0, int(std::lround(logicalHeight / factor))));
}

void Window::setTextInput(const TextInputState& state)
{
    const bool before = std::exchange(m_textInput, state.enabled);

    if (m_window == nullptr) {
        return;
    }

    if (before) {
        SDL_StopTextInput(m_window);
    }

    if (state.enabled) {
        // An input method never composes a password, and a keyboard on the screen shows the keys of a number.
        static constexpr SDL_TextInputType Types[] = {
            SDL_TEXTINPUT_TYPE_TEXT, SDL_TEXTINPUT_TYPE_NUMBER, SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN};
        const SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetNumberProperty(properties, SDL_PROP_TEXTINPUT_TYPE_NUMBER, Types[std::size_t(state.purpose)]);
        SDL_StartTextInputWithProperties(m_window, properties);
        SDL_DestroyProperties(properties);
    }
}

void Window::setTextInputArea(const Rect& area)
{
    if (m_window == nullptr) {
        return;
    }

    const float factor = toLogical();
    const SDL_Rect rect{int(std::floor(area.x / factor)),
                        int(std::floor(area.y / factor)),
                        std::max(1, int(std::ceil(area.width / factor))),
                        std::max(1, int(std::ceil(area.height / factor)))};
    SDL_SetTextInputArea(m_window, &rect, 0);
}

bool Window::refreshGeometry()
{
    if (m_window == nullptr) {
        return false;
    }

    const WindowGeometry geometry = readGeometry(m_window);

    if (geometry == m_geometry) {
        return false;
    }

    const bool scaled = geometry.scale != m_geometry.scale;
    m_geometry = geometry;
    m_damaged = true;

    if (scaled) {
        // The same logical size is another one of SDL.
        setMinimumSize(m_minimum.width, m_minimum.height);
    }

    return true;
}

void Window::resizeHeadless(float logicalWidth, float logicalHeight)
{
    m_geometry = WindowGeometry::fromLogical(std::max({1.0f, logicalWidth, m_minimum.width}),
                                             std::max({1.0f, logicalHeight, m_minimum.height}),
                                             m_geometry.scale);
    m_damaged = true;
}

bool Window::ensureOffscreenTarget()
{
    const int width = m_geometry.pixelWidth;
    const int height = m_geometry.pixelHeight;

    if (m_offscreen != nullptr && m_offscreenWidth == width && m_offscreenHeight == height) {
        return true;
    }

    if (m_offscreen != nullptr) {
        SDL_ReleaseGPUTexture(m_device, m_offscreen);
        m_offscreen = nullptr;
    }

    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = OffscreenFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = Uint32(width);
    info.height = Uint32(height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    m_offscreen = SDL_CreateGPUTexture(m_device, &info);
    m_offscreenWidth = width;
    m_offscreenHeight = height;
    return m_offscreen != nullptr;
}

void Window::receive(WindowContent& content)
{
    m_background = content.background;
    m_version = content.version;

    if (!content.delta.empty()) {
        m_sceneGraph.apply(content.delta);
        content.delta.clear();
        m_listStale = true;
    }

    // U28.
    if (!content.accessibility.empty()) {
        if (m_accessibility != nullptr) {
            m_accessibility->update(content.accessibility, m_geometry.scale);
        }

        content.accessibility.clear();
    }
}

void Window::accessibilityFocus(bool focused)
{
    if (m_accessibility != nullptr) {
        m_accessibility->focusChanged(focused);
    }
}

void Window::accessibilityPlaced()
{
    if (m_accessibility != nullptr) {
        m_accessibility->placed();
    }
}

Window::DrawResult Window::draw(
    SDL_GPUCommandBuffer* commands, Renderer& renderer, bool wait, std::string& error, double time)
{
    if (m_device == nullptr) {
        return DrawResult::Nothing;
    }

    SDL_GPUTexture* target = nullptr;
    SDL_GPUTextureFormat format = OffscreenFormat;
    Uint32 textureWidth = 0;
    Uint32 textureHeight = 0;

    if (hasSwapchain()) {
        format = SDL_GetGPUSwapchainTextureFormat(m_device, m_window);
        const auto start = std::chrono::steady_clock::now();
        const bool acquired =
            wait ? SDL_WaitAndAcquireGPUSwapchainTexture(commands, m_window, &target, &textureWidth, &textureHeight)
                 : SDL_AcquireGPUSwapchainTexture(commands, m_window, &target, &textureWidth, &textureHeight);
        m_waitTime = std::chrono::steady_clock::now() - start;

        if (!acquired) {
            error = std::string("cannot acquire the swapchain texture: ") + SDL_GetError();
            return DrawResult::Failed;
        }

        if (target == nullptr) {
            // Minimized or hidden (drawn when it comes back, damaged by the event), or not ready.
            return wait || (SDL_GetWindowFlags(m_window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0
                       ? DrawResult::Nothing
                       : DrawResult::NotReady;
        }
    }
    else {
        if (!ensureOffscreenTarget()) {
            error = std::string("cannot create the offscreen target: ") + SDL_GetError();
            return DrawResult::Failed;
        }

        target = m_offscreen;
    }

    // The swapchain can have another size than the geometry read (a resize not seen yet): the size of the texture.
    const int width = hasSwapchain() ? int(textureWidth) : m_offscreenWidth;
    const int height = hasSwapchain() ? int(textureHeight) : m_offscreenHeight;
    const Renderer::Target frame{target, format, width, height, m_geometry.scale};
    m_flattenTime = {};
    // U15: the animations of the nodes at the time of the frame.
    const bool animated = m_sceneGraph.hasAnimations();

    // U26: what a node shows of another one may have changed without a change of this window.
    if (m_listStale || animated || m_sceneGraph.hasMirrors()) {
        const auto start = std::chrono::steady_clock::now();
        m_sceneGraph.render(m_list, time, &m_graphs);
        m_listStale = false;
        m_flattenTime = std::chrono::steady_clock::now() - start;
    }

    if (!renderer.draw(commands, frame, m_surface, m_background, m_list, error)) {
        return DrawResult::Failed;
    }

    m_damaged = false;
    m_drawn = true;
    m_drawnVersion = m_version;
    m_drawnAnimating = animated && m_sceneGraph.animatingAt(time);
    presentMirror(commands);
    return DrawResult::Drawn;
}

Image Window::readPixels()
{
    if (m_device == nullptr || m_offscreen == nullptr) {
        return {};
    }

    return readTexture(m_device, nullptr, m_offscreen, m_offscreenWidth, m_offscreenHeight);
}

} // namespace ikizama::gui
