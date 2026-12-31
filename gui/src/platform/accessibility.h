#pragma once

// U28: a window seen by the screen readers of the system (DU10, docs/accessibility.md), through AccessKit (UI Automation
// on Windows, NSAccessibility on macOS, AT-SPI on Linux; gui/cmake/AccessKit.cmake): the only file that knows it.
//
// The main thread makes the bridge of a window before it shows it (the adapter of Windows subclasses the window, which
// must not be visible yet). AccessKit asks for the tree when a screen reader comes (the activation): the bridge tells the
// VM thread, which from then on sends the changes of the tree with each frame (window/frame.h, AccessibilityUpdate); the
// bridge keeps a copy of the whole tree, from which it answers a screen reader that comes again. The actions of a reader
// (activate, focus, set a value) go to the VM thread as requests (VmThread::performAccessibleAction()). On Linux AccessKit
// calls the handlers from a thread of its own: they only post to the VM thread.
#include "items/accessibility.h"

#include <functional>
#include <memory>

struct SDL_Window;

namespace ikizama::gui {

struct AccessibilityUpdate;

namespace platform {

class AccessibilityBridge
{
public:
    struct Handlers
    {
        // A screen reader came (true) or went (false): the tree is wanted, or not any more. Any thread.
        std::function<void(bool active)> activation;
        // What a screen reader asks of a node. Any thread.
        std::function<void(const AccessibleActionRequest& request)> action;
    };

    // The bridge of a window not shown yet; nullptr without AccessKit (a build without it, a platform without its library).
    [[nodiscard]] static std::unique_ptr<AccessibilityBridge> create(SDL_Window* window, Handlers handlers);
    // AccessKit is in the build.
    [[nodiscard]] static bool available();

    virtual ~AccessibilityBridge() = default;

    // Main thread: the changes of the tree; `scale` the pixels of a unit of the window.
    virtual void update(const AccessibilityUpdate& update, float scale) = 0;
    // Main thread: the window got or lost the focus of the keyboard of the system.
    virtual void focusChanged(bool focused) = 0;
    // Main thread: the window moved or changed its size (the screen readers of Linux under X11 place it).
    virtual void placed() = 0;
};

} // namespace platform
} // namespace ikizama::gui
