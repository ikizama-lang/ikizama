#include "items/pathitem.h"

#include "items/treedump.h"

#include <algorithm>

namespace ikizama::gui {

std::string_view fillRuleName(FillRule rule)
{
    return rule == FillRule::EvenOdd ? "even-odd" : "non-zero";
}

std::string_view joinStyleName(JoinStyle style)
{
    switch (style) {
        case JoinStyle::Miter:
            return "miter";
        case JoinStyle::Round:
            return "round";
        case JoinStyle::Bevel:
            return "bevel";
    }

    return "?";
}

std::string_view capStyleName(CapStyle style)
{
    switch (style) {
        case CapStyle::Butt:
            return "butt";
        case CapStyle::Round:
            return "round";
        case CapStyle::Square:
            return "square";
    }

    return "?";
}

void PathItem::setData(std::string data)
{
    propertyWritten(PathProperties::data);

    if (m_data == data && (m_geometry || !m_dataError.empty())) {
        return;
    }

    m_data = std::move(data);
    m_dataError.clear();
    m_geometry = PathGeometry::parse(m_data, m_dataError);
    rebuild();
    propertyChanged(PathProperties::data);
}

void PathItem::setFill(const Color& color)
{
    if (assignProperty(PathProperties::fill, m_fill, color)) {
        update();
    }
}

void PathItem::setFillRule(FillRule rule)
{
    if (assignProperty(PathProperties::fillRule, m_fillRule, rule)) {
        rebuild();
    }
}

void PathItem::setStroke(const Color& color)
{
    if (assignProperty(PathProperties::stroke, m_stroke, color)) {
        update();
    }
}

void PathItem::setStrokeWidth(float width)
{
    if (assignProperty(PathProperties::strokeWidth, m_style.width, std::max(width, 0.0f))) {
        rebuild();
    }
}

void PathItem::setJoinStyle(JoinStyle style)
{
    if (assignProperty(PathProperties::joinStyle, m_style.join, style)) {
        rebuild();
    }
}

void PathItem::setCapStyle(CapStyle style)
{
    if (assignProperty(PathProperties::capStyle, m_style.cap, style)) {
        rebuild();
    }
}

void PathItem::setMiterLimit(float limit)
{
    if (assignProperty(PathProperties::miterLimit, m_style.miterLimit, std::max(limit, 1.0f))) {
        rebuild();
    }
}

void PathItem::setDashes(std::vector<float> dashes)
{
    for (float& dash : dashes) {
        dash = std::max(dash, 0.0f);
    }

    if (assignProperty(PathProperties::dashes, m_style.dashes, std::move(dashes))) {
        rebuild();
    }
}

void PathItem::setDashOffset(float offset)
{
    if (assignProperty(PathProperties::dashOffset, m_style.dashOffset, offset)) {
        rebuild();
    }
}

void PathItem::rebuild()
{
    m_fillShape.reset();
    m_strokeShape.reset();
    float right = 0;
    float bottom = 0;

    if (m_geometry && !m_geometry->empty()) {
        m_fillShape = std::make_shared<PathShape>(m_geometry, m_fillRule);
        const Rect bounds = m_geometry->bounds();
        right = bounds.right();
        bottom = bounds.bottom();

        if (m_style.width > 0) {
            m_strokeShape = std::make_shared<PathShape>(m_geometry, m_style);
            // Its bounds have a unit around them, for the antialiasing.
            const Rect stroke = m_strokeShape->bounds();
            right = std::max(right, stroke.right() - 1);
            bottom = std::max(bottom, stroke.bottom() - 1);
        }
    }

    setImplicitSize(std::max(right, 0.0f), std::max(bottom, 0.0f));
    update();
}

void PathItem::paint(RenderList& list) const
{
    ImageDraw draw;
    draw.colorize = true;
    // The raster of a shape: no snapping, the shape stays where it is drawn.
    draw.snap = false;

    if (m_fillShape && m_fill.alpha > 0 && !m_fillShape->bounds().empty()) {
        draw.rect = m_fillShape->bounds();
        draw.color = m_fill;
        list.drawImage(m_fillShape, draw);
    }

    if (m_strokeShape && m_stroke.alpha > 0 && !m_strokeShape->bounds().empty()) {
        draw.rect = m_strokeShape->bounds();
        draw.color = m_stroke;
        list.drawImage(m_strokeShape, draw);
    }
}

bool PathItem::contains(Point point) const
{
    return (m_fillShape && m_fill.alpha > 0 && m_fillShape->contains(point)) ||
           (m_strokeShape && m_stroke.alpha > 0 && m_strokeShape->contains(point));
}

void PathItem::describe(ItemDescription& description) const
{
    Item::describe(description);
    auto& properties = description.properties;

    if (!m_dataError.empty()) {
        description.states.emplace_back("error");
    }

    if (m_fill.alpha > 0) {
        properties.emplace_back("fill", formatColor(m_fill));
    }

    if (m_fillRule != FillRule::NonZero) {
        properties.emplace_back("fillRule", std::string(fillRuleName(m_fillRule)));
    }

    if (m_stroke != Color{0, 0, 0, 1}) {
        properties.emplace_back("stroke", formatColor(m_stroke));
    }

    if (m_style.width != 1) {
        properties.emplace_back("strokeWidth", formatNumber(m_style.width));
    }

    if (m_style.join != JoinStyle::Miter) {
        properties.emplace_back("joinStyle", std::string(joinStyleName(m_style.join)));
    }

    if (m_style.cap != CapStyle::Butt) {
        properties.emplace_back("capStyle", std::string(capStyleName(m_style.cap)));
    }

    if (!m_style.dashes.empty()) {
        std::string dashes;

        for (const float dash : m_style.dashes) {
            dashes += (dashes.empty() ? "" : ",") + formatNumber(dash);
        }

        properties.emplace_back("dashes", dashes);
    }
}

} // namespace ikizama::gui
