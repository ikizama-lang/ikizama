#include "render/gpusurface.h"

#include <utility>

namespace ikizama::gui {

GpuSurface::GpuSurface(std::shared_ptr<GpuPainter> painter)
    : ImageContent(Kind::Surface, {0, 0, 1, 1})
    , m_painter(std::move(painter))
{
}

} // namespace ikizama::gui
