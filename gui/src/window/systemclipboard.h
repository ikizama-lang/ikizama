#pragma once

// U26: the clipboards of the system, through SDL (main thread).
#include "items/mimedata.h"
#include "items/scenehost.h"

#include <string>
#include <vector>

namespace ikizama::gui {

// False when the system refused it (SDL_GetError()).
bool setSystemClipboard(ClipboardKind kind, MimeData data);
[[nodiscard]] MimeData readSystemClipboard(ClipboardKind kind, const std::vector<std::string>& formats);

} // namespace ikizama::gui
