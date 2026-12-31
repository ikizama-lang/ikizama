#pragma once

// U04: the folders where the platform keeps its fonts (the system fallback of text/fontcollection.h), searched with
// their subfolders. Paths in UTF-8.
#include <string>
#include <vector>

namespace ikizama::gui::platform {

// Windows: %WINDIR%\Fonts and the fonts of the user (%LOCALAPPDATA%\Microsoft\Windows\Fonts). macOS:
// /System/Library/Fonts, /Library/Fonts, ~/Library/Fonts. Linux and the other Unix systems: the fonts folders of the
// XDG data directories ($XDG_DATA_HOME, ~/.local/share and $XDG_DATA_DIRS, /usr/local/share:/usr/share) and ~/.fonts,
// the folders fontconfig searches by default.
[[nodiscard]] std::vector<std::string> fontFolders();
// U29: the families of the platform for the generic family `monospace`, the best first.
[[nodiscard]] std::vector<std::string> monospaceFamilies();

} // namespace ikizama::gui::platform
