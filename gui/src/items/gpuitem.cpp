#include "items/gpuitem.h"

#include <utility>

namespace ikizama::gui {

GpuItem::GpuItem(std::shared_ptr<GpuPainter> painter) : m_surface(std::make_shared<GpuSurface>(std::move(painter)))
{
}

void GpuItem::requestRender()
{
    m_surface->invalidate();
    update();
}

void GpuItem::paint(RenderList& list) const
{
    const Rect bounds = boundingRect();

    if (bounds.empty()) {
        return;
    }

    ImageDraw draw;
    draw.rect = bounds;
    list.drawImage(m_surface, draw);
}

} // namespace ikizama::gui
