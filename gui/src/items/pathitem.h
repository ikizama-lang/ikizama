#pragma once

// U05: the Path item (docs/images.md, "Paths"): a shape written as SVG path data (lines, curves, arcs), filled and
// stroked (joins, caps, dashes), rasterized at the scale of the screen like the SVG images. Its coordinates are the
// item's; its implicit size reaches the right and bottom of what it draws. A pointer is on it inside its fill or on its
// stroke.
#include "items/item.h"
#include "render/imagecontent.h"

#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui {

[[nodiscard]] std::string_view fillRuleName(FillRule rule);
[[nodiscard]] std::string_view joinStyleName(JoinStyle style);
[[nodiscard]] std::string_view capStyleName(CapStyle style);

class PathItem : public Item
{
public:
    [[nodiscard]] std::string_view typeName() const override
    {
        return "Path";
    }

    // SVG path data ("M 0 0 L 10 10 Z"); data that is not valid draws nothing (dataError()).
    [[nodiscard]] const std::string& data() const
    {
        return m_data;
    }
    void setData(std::string data);
    // Why the data is not valid, empty when it is.
    [[nodiscard]] const std::string& dataError() const
    {
        return m_dataError;
    }
    // Transparent by default: no fill.
    [[nodiscard]] const Color& fill() const
    {
        return m_fill;
    }
    void setFill(const Color& color);
    [[nodiscard]] FillRule fillRule() const
    {
        return m_fillRule;
    }
    void setFillRule(FillRule rule);
    // Black by default.
    [[nodiscard]] const Color& stroke() const
    {
        return m_stroke;
    }
    void setStroke(const Color& color);
    // The width (1), joins, caps, miter limit and dashes of the stroke.
    [[nodiscard]] const StrokeStyle& strokeStyle() const
    {
        return m_style;
    }
    void setStrokeWidth(float width);
    void setJoinStyle(JoinStyle style);
    void setCapStyle(CapStyle style);
    void setMiterLimit(float limit);
    // Lengths of the dashes and of the gaps between them, alternated; empty: a solid line.
    void setDashes(std::vector<float> dashes);
    void setDashOffset(float offset);

    void describe(ItemDescription& description) const override;
    [[nodiscard]] bool contains(Point point) const override;

protected:
    void paint(RenderList& list) const override;

private:
    // The shapes of the fill and of the stroke again, and the implicit size.
    void rebuild();

    std::string m_data;
    std::string m_dataError;
    std::shared_ptr<const PathGeometry> m_geometry;
    Color m_fill = Color::transparent();
    FillRule m_fillRule = FillRule::NonZero;
    Color m_stroke{0, 0, 0, 1};
    StrokeStyle m_style;
    std::shared_ptr<const PathShape> m_fillShape;
    std::shared_ptr<const PathShape> m_strokeShape;
};

// U13: its properties for the reactive graph, with those of an Item.
struct PathProperties : ItemProperties
{
    static constexpr PropertyKey data{"data"};
    static constexpr PropertyKey fill{"fill"};
    static constexpr PropertyKey fillRule{"fillRule"};
    static constexpr PropertyKey stroke{"stroke"};
    static constexpr PropertyKey strokeWidth{"strokeWidth"};
    static constexpr PropertyKey joinStyle{"joinStyle"};
    static constexpr PropertyKey capStyle{"capStyle"};
    static constexpr PropertyKey miterLimit{"miterLimit"};
    static constexpr PropertyKey dashes{"dashes"};
    static constexpr PropertyKey dashOffset{"dashOffset"};
};

} // namespace ikizama::gui
