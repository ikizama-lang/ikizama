#pragma once

// U02–U07: the demo of the runner until it runs scripts (U11): in each window a few cards made of items (U07:
// rectangles with borders, gradients, shadows, clips, a rotation) with text in a few scripts (U04), the hue of the
// window a step apart from the others; with --animate the hues cycle and a card turns. Shows the threads, the frames
// on demand, the items and their scene graph, the renderer and the text at work.
#include "items/rectangle.h"
#include "items/text.h"
#include "window/vmthread.h"

#include <map>
#include <memory>
#include <vector>

namespace ikizama::gui {

class DemoLogic : public Logic
{
public:
    explicit DemoLogic(bool animate) : m_animate(animate)
    {
    }

    void frame(VmThread& thread, const FrameTime& time) override;

    // The items of a window that the frames change.
    struct Cards
    {
        std::shared_ptr<Rectangle> first;
        std::shared_ptr<Rectangle> header;
        std::shared_ptr<Text> title;
        std::shared_ptr<Text> body;
        std::shared_ptr<Rectangle> second;
        std::shared_ptr<Rectangle> dial;
        std::shared_ptr<Rectangle> turned;
        std::vector<std::shared_ptr<Rectangle>> stripes;
        std::shared_ptr<Text> caption;
    };

private:
    bool m_animate;
    std::map<WindowId, Cards> m_cards;
};

} // namespace ikizama::gui
