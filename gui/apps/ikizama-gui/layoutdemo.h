#pragma once

// U08: the layout demo of the runner (`ikizama-gui --demo layout`), until the scripts of U11: a window of an
// application made only of anchors and layouts (a header, a sidebar, a form, a wrapped paragraph, chips in a Flow, a
// footer). Resizing the window lays it out again; --rtl mirrors it; --animate changes it on its own (chips come and
// go, the title grows, the direction turns every few seconds). The textual tree of a window (DU14, with its
// properties) is printed on the standard output when the window closes or the runner quits.
#include "window/vmthread.h"

#include <map>
#include <memory>
#include <vector>

namespace ikizama::gui {

class Item;
class Text;

class LayoutDemoLogic : public Logic
{
public:
    LayoutDemoLogic(bool animate, bool rightToLeft) : m_animate(animate), m_rightToLeft(rightToLeft)
    {
    }

    void frame(VmThread& thread, const FrameTime& time) override;
    void closeRequested(VmThread& thread, WindowId window) override;
    void stop(VmThread& thread) override;

    // The items of a window that the frames change.
    struct Parts
    {
        std::shared_ptr<Text> title;
        std::shared_ptr<Item> chips;
        int step = -1;
    };

private:
    bool m_animate;
    bool m_rightToLeft;
    std::map<WindowId, Parts> m_parts;
};

} // namespace ikizama::gui
