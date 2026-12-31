#pragma once

// U09: the input demo of the runner (`ikizama-gui --demo input`), until the scripts of U11: buttons that follow the
// hover and the presses, take the focus by Tab (shown only from the keyboard) and are pressed by Space or Return; a card
// dragged with the mouse inside its area (the wheel turns it, a pinch of the trackpad scales it); a long list that
// scrolls by drag with inertia and elastic edges, by the wheel and by its scroll bar, whose rows are clicked and
// hovered; a status line with what the router knows. P turns on the picking of the tools (DU15): the item under the
// mouse is outlined in the overlay of the window. The textual tree is printed when a window closes. --animate flicks
// the list, turns the card and moves the focus by Tab on its own.
#include "window/vmthread.h"

#include <map>
#include <memory>

namespace ikizama::gui {

class InputDemoLogic : public Logic
{
public:
    explicit InputDemoLogic(bool animate) : m_animate(animate)
    {
    }

    void frame(VmThread& thread, const FrameTime& time) override;
    void event(VmThread& thread, const Event& event) override;
    void closeRequested(VmThread& thread, WindowId window) override;
    void stop(VmThread& thread) override;

    struct Parts;

private:
    bool m_animate;
    std::map<WindowId, std::shared_ptr<Parts>> m_parts;
};

} // namespace ikizama::gui
