#pragma once

// U25: the bar of the menus of the system (macOS): the menus of a window (items/menu.h: SystemMenuEntry) are shown there
// while the window is the key one, after the menu of the application that SDL makes. The system only shows them: their
// shortcuts are shown but never run by it (the keys go to the window, where the actions take them), and an item chosen
// calls back with its id, on the main thread. Elsewhere there is no such bar: nothing is done.
#include "items/menu.h"

#include <cstdint>
#include <functional>
#include <vector>

struct SDL_Window;

namespace ikizama::gui::platform {

// The system has a bar of menus for the applications.
[[nodiscard]] bool hasSystemMenuBar();
// The menus of the window (empty: none), shown now when it is the key window.
void setMenuBar(SDL_Window* window,
                const std::vector<SystemMenuEntry>& menus,
                std::function<void(std::uint64_t)> chosen);
// The window is gone.
void removeMenuBar(SDL_Window* window);
// The window became the key one: its menus are shown.
void showMenuBarOf(SDL_Window* window);

} // namespace ikizama::gui::platform
