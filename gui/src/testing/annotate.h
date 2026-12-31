#pragma once

// U12b: `screenshot --annotate` of `ikizama-gui drive` (DU14): the references of the items drawn over the pixels, a frame
// around each item and its `@n` in a label at its corner, so that whoever looks at the image (a model) knows what to
// click. Drawn on the image itself with a small font of its own: no frame of the application, no time passes.
#include "render/geometry.h"
#include "render/image.h"

#include <string>
#include <vector>

namespace ikizama::gui::apptest {

struct Annotation
{
    // In logical units of the window.
    Rect rect;
    // `@12`: digits and `@` only.
    std::string label;
};

// scale: the pixels of the image per logical unit.
void annotate(Image& image, float scale, const std::vector<Annotation>& annotations);

} // namespace ikizama::gui::apptest
