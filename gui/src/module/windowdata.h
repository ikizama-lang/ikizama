#pragma once

// The data of a ui::Window (windows.cpp).
#include "module/reactions.h"
#include "module/uimodule.h"
#include "reactive/graph.h"
#include "window/desktop.h"

#include <ikizama/core/common/hostreference.h>

#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui::module {

struct WindowData final
    : Observable
    , std::enable_shared_from_this<WindowData>
{
    std::string observableName() const override
    {
        return "window";
    }

    WindowId id = 0;
    bool resizable = true;
    Size minimum;
    Reactions reactions;
    std::string title;
    // The item that fills the window (it lives on after the window closes while the script holds it).
    std::shared_ptr<Item> root;
    bool open = true;
    // U24: the window it belongs to.
    embed::Traced parent;
    WindowId parentId = 0;
    bool modal = false;
    std::vector<std::unique_ptr<embed::Traced>> closeRequested;
    std::vector<std::unique_ptr<embed::Traced>> closed;
    // U31: the size the program asked; a window taken from the program before (the hot reload) is not resized while the
    // new program is made.
    Size asked;
    bool adopted = false;
    // U27: on its icon in the taskbar.
    TaskbarProgress progressState = TaskbarProgress::None;
    float progress = 0;
    // U29.
    std::string remember;
};

// Calls the key handler of an item or of a window (ScriptItem::keyPressed(), keyReleased()).
bool callKeyHandler(UiModule& module, const embed::Traced& handler, Item& item, KeyEvent& event, const char* name);

// U0003: what is asked outside of an application of the GUI.
[[noreturn]] void needsApplication(const char* what);

} // namespace ikizama::gui::module
