#pragma once

// U30: an item whose pixels the application draws with SDL_GPU (render/gpusurface.h, docs/embedding.md): the surface
// fills the item, and its painter draws a texture of the size of the item on the screen. A class of the application
// derives from it, gives its painter, and calls requestRender() when what the painter draws changed (after it gave the
// painter the new state, which the two threads share).
#include "items/item.h"
#include "render/gpusurface.h"

#include <memory>
#include <string_view>

namespace ikizama::gui {

class GpuItem : public Item
{
public:
    explicit GpuItem(std::shared_ptr<GpuPainter> painter);

    [[nodiscard]] std::string_view typeName() const override
    {
        return "GpuItem";
    }

    [[nodiscard]] const std::shared_ptr<GpuSurface>& surface() const
    {
        return m_surface;
    }
    // The painter draws again at the next frame (which this asks for).
    void requestRender();

protected:
    void paint(RenderList& list) const override;

private:
    std::shared_ptr<GpuSurface> m_surface;
};

} // namespace ikizama::gui
