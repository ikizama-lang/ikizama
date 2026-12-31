#pragma once

// U26: drags from the application to other applications (docs/dragdrop.md, "To other applications"), which SDL 3 does not
// have. On Linux: X11 (the XDND protocol, through the event hook of SDL) and Wayland (a wl_data_source dragged on the seat of
// the window, its events on a thread of ours: SDL waits on the main thread for the data of a drop, also of ours). libX11
// and libwayland-client are loaded at run time, as SDL does: nothing more to link. Windows and macOS: after the 1.0 of
// the GUI (canDragOut() is false there). Main thread, but for dragOutAvailable().
#include "items/dragdrop.h"
#include "items/mimedata.h"

#include <functional>
#include <memory>

struct SDL_Window;

namespace ikizama::gui::platform {

// The video driver of SDL has drags to other applications (any thread).
[[nodiscard]] bool dragOutAvailable();

// Before the user presses in the window: Wayland follows the presses from then on (a drag starts from the serial of one).
void prepareDragOut(SDL_Window* window);

// Starts a drag of the system from the window, while the left button is held: the data offered in its formats, the
// actions allowed and the one proposed. The function is called once, on any thread, with the action done (None: refused,
// cancelled). False when it cannot start (the function is not called).
bool startDragOut(SDL_Window* window,
                  std::shared_ptr<const MimeData> data,
                  DropActions actions,
                  DropAction proposed,
                  std::function<void(DropAction)> finished);

// Each iteration of the main thread: what waits for an answer that does not come (X11) ends.
void pollDragOut();

// Before the video of SDL goes.
void shutdownDragOut();

} // namespace ikizama::gui::platform
