#pragma once

// U02: a window on the main thread: a window of SDL whose swapchain belongs to the device of the application, or
// headless an offscreen target of its size. Only the main thread touches it (DU5).
#include "platform/accessibility.h"
#include "render/image.h"
#include "render/renderer.h"
#include "render/scenegraph.h"
#include "window/events.h"
#include "window/frame.h"
#include "window/options.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_video.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace ikizama::gui {

class Window
{
public:
    // A window of the system, shown, its swapchain claimed by the device (vsync); nullptr on failure (error set).
    // U28: with the handlers of a screen reader, the window has its bridge to them (made before it is shown).
    [[nodiscard]] static std::unique_ptr<Window> create(
        SDL_GPUDevice* device,
        WindowId id,
        const WindowOptions& options,
        const Window* parent,
        std::string& error,
        const platform::AccessibilityBridge::Handlers* accessibility = nullptr);
    // U24: the window of a popup, without a frame, placed in the window around it, transparent where nothing is drawn. The
    // GPU API of SDL refuses the transparent windows: it is drawn into an offscreen target, whose pixels an SDL_Renderer
    // copies into it (present(), once the commands of the frame are submitted). nullptr when the system has no such
    // windows (error set).
    [[nodiscard]] static std::unique_ptr<Window> createPopup(
        SDL_GPUDevice* device,
        WindowId id,
        const Window& parent,
        const WindowOptions& options,
        std::string& error,
        const platform::AccessibilityBridge::Handlers* accessibility = nullptr);
    void present();
    [[nodiscard]] bool isPopup() const
    {
        return m_popup;
    }
    // Where the popup goes, in the units of the window around it.
    void setArea(const Rect& area);
    // The window it belongs to, 0 for none.
    [[nodiscard]] WindowId parentId() const
    {
        return m_parentId;
    }
    void setParent(const Window* parent, bool modal);
    // The part of the screen around the window, in its units, and whether it changed since the last call; nullopt headless
    // or for a popup.
    [[nodiscard]] std::optional<Rect> screenChanged();
    // A headless window of the logical size at the scale; device nullptr: no pixels.
    [[nodiscard]] static std::unique_ptr<Window> createHeadless(SDL_GPUDevice* device,
                                                                WindowId id,
                                                                const WindowOptions& options,
                                                                float scale);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    [[nodiscard]] WindowId id() const
    {
        return m_id;
    }
    // The id of the window of SDL (0 headless).
    [[nodiscard]] SDL_WindowID sdlId() const;
    [[nodiscard]] bool headless() const
    {
        return m_window == nullptr;
    }
    [[nodiscard]] const WindowGeometry& geometry() const
    {
        return m_geometry;
    }
    // Reads the size and the scale of the window of SDL again; true when they changed (headless: never).
    bool refreshGeometry();

    // U29: the name it is remembered under (WindowOptions::remember), empty when it is not.
    [[nodiscard]] const std::string& remember() const
    {
        return m_remember;
    }
    // Its place and size to remember: those it has when it is neither maximized, nor minimized, nor full screen (the
    // last ones seen while it was not, by notePlacement()), and whether it is maximized.
    [[nodiscard]] const RememberedWindow& remembered() const
    {
        return m_normal;
    }
    // It moved, changed its size or was maximized (the events of SDL): whether what it remembers changed (never for a
    // window not remembered, nor headless: the VM thread knows its size).
    bool notePlacement();
    // Headless: a new logical size (a resize simulated by a test).
    void resizeHeadless(float logicalWidth, float logicalHeight);

    // The window must be drawn again whatever the version of its content (exposed, resized).
    void damage()
    {
        m_damaged = true;
    }
    // U07: the content of a frame: its background and the changes of the scene graph, applied to the window's copy
    // (the delta is consumed).
    void receive(WindowContent& content);
    // U26: the graphs of the other windows, for the nodes that show nodes of theirs (a drag between windows).
    void setGraphs(SceneGraph::GraphLookup graphs)
    {
        m_graphs = std::move(graphs);
    }

    // The nodes of the window, as the render thread has them.
    [[nodiscard]] const SceneGraph& sceneGraph() const
    {
        return m_sceneGraph;
    }
    // True when the content is not the one on the screen.
    [[nodiscard]] bool needsDrawing() const
    {
        return m_damaged || !m_drawn || m_version != m_drawnVersion || m_drawnAnimating;
    }
    // U15: the last frame drawn had animations of the render thread that had not ended (DU5): the window is drawn again
    // at the next frame, by itself, whatever the VM thread does.
    [[nodiscard]] bool animating() const
    {
        return m_drawnAnimating;
    }

    enum class DrawResult {
        Drawn,
        // wait false: the swapchain has no texture free yet (its frames are still in flight).
        NotReady,
        // Nothing to draw on: a minimized window, no device.
        Nothing,
        // The error is set.
        Failed
    };
    // Records the drawing of the content with the renderer into the commands, into the swapchain texture or the
    // offscreen target. With
    // wait the acquisition of the texture waits while too many frames are in flight (the pace of vsync); without, it
    // gives NotReady. A window the compositor hides (XWayland, behind another one) can take long to free its textures:
    // the application waits only for the first window of a frame and draws the others when they are ready.
    // U15: time is the time of the frame (seconds of the clock of the frames), for the animations of the nodes.
    DrawResult draw(SDL_GPUCommandBuffer* commands, Renderer& renderer, bool wait, std::string& error, double time = 0);

    // The window was not ready in the last frame: it goes first in the next one.
    bool late = false;
    // U06: the time the last draw() took to flatten the scene graph (0 when it did not change).
    [[nodiscard]] std::chrono::nanoseconds flattenTime() const
    {
        return m_flattenTime;
    }
    // U37: the time it waited for the texture of the swapchain.
    [[nodiscard]] std::chrono::nanoseconds waitTime() const
    {
        return m_waitTime;
    }

    // U09: the input. The factor from the coordinates of the window of SDL to logical units (1 headless).
    [[nodiscard]] float toLogical() const;
    // The cursor its items ask for (applied while the mouse is over the window).
    CursorShape cursor = CursorShape::Arrow;
    // The text input of SDL (the input method) for the window.
    // U22: the size the user does not go below, in logical units; a smaller window grows to it.
    void setMinimumSize(float logicalWidth, float logicalHeight);
    // On when it is on already: it starts again (U22).
    void setTextInput(const TextInputState& state);
    // U22: in logical units.
    void setTextInputArea(const Rect& area);
    [[nodiscard]] bool textInput() const
    {
        return m_textInput;
    }
    [[nodiscard]] SDL_Window* sdlWindow() const
    {
        return m_window;
    }
    // U28: the window got or lost the focus of the system, moved or changed its size: told to the screen readers.
    void accessibilityFocus(bool focused);
    void accessibilityPlaced();

    // Headless: the pixels of the offscreen target (waits for the GPU); empty without a device or before a frame.
    [[nodiscard]] Image readPixels();
    // U12b: headless, a window of the system that shows each frame of the offscreen target (`ikizama-gui drive
    // --window`): input of the user is not taken from it. False when it cannot be made (error set).
    bool showMirror(const std::string& title, std::string& error);
    [[nodiscard]] SDL_WindowID mirrorId() const;
    // Shows the last frame again in the mirror (exposed); recorded into the commands.
    void presentMirror(SDL_GPUCommandBuffer* commands);

    // U12: headless, the device made after the window (ApplicationOptions::gpuOnDemand): drawn at the next frame.
    void setDevice(SDL_GPUDevice* device)
    {
        m_device = device;
        m_damaged = true;
    }

private:
    Window(SDL_GPUDevice* device, WindowId id, SDL_Window* window);

    bool ensureOffscreenTarget();
    // Drawn into the texture of its swapchain, not into the offscreen target.
    [[nodiscard]] bool hasSwapchain() const
    {
        return m_window != nullptr && m_presenter == nullptr;
    }

    SDL_GPUDevice* m_device;
    WindowId m_id;
    SDL_Window* m_window;
    // U28: nullptr without a screen reader's bridge (headless, AccessKit not built).
    std::unique_ptr<platform::AccessibilityBridge> m_accessibility;
    bool m_claimed = false;
    // U24: of a popup.
    bool m_popup = false;
    const Window* m_parent = nullptr;
    WindowId m_parentId = 0;
    SDL_Renderer* m_presenter = nullptr;
    SDL_Texture* m_presented = nullptr;
    std::optional<Rect> m_screen;
    // U12b: showMirror().
    SDL_Window* m_mirror = nullptr;
    Size m_minimum;
    bool m_textInput = false;
    WindowGeometry m_geometry;
    // U29.
    std::string m_remember;
    RememberedWindow m_normal;
    SDL_GPUTexture* m_offscreen = nullptr;
    int m_offscreenWidth = 0;
    int m_offscreenHeight = 0;
    RenderSurface m_surface;
    bool m_damaged = true;
    bool m_drawn = false;
    std::uint64_t m_drawnVersion = 0;
    // U07: the content received: the background, the nodes and their version, and the list they make (flattened again
    // when the nodes change).
    Color m_background;
    std::uint64_t m_version = 0;
    SceneGraph m_sceneGraph;
    RenderList m_list;
    bool m_listStale = false;
    SceneGraph::GraphLookup m_graphs;
    bool m_drawnAnimating = false;
    std::chrono::nanoseconds m_flattenTime{0};
    std::chrono::nanoseconds m_waitTime{0};
};

} // namespace ikizama::gui
