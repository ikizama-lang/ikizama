#include "items/rectangle.h"

#include "items/treedump.h"

namespace ikizama::gui {

void Rectangle::setColor(const Color& color)
{
    propertyWritten(RectangleProperties::color);

    if (m_color != color) {
        m_color = color;
        update();
        propertyChanged(RectangleProperties::color);
    }
}

void Rectangle::setGradient(const Gradient& gradient, std::vector<GradientStop> stops)
{
    m_gradient = gradient;
    m_stops = std::move(stops);
    update();
}

void Rectangle::clearGradient()
{
    if (!m_stops.empty()) {
        m_stops.clear();
        update();
    }
}

void Rectangle::setRadius(float radius)
{
    setRadii(CornerRadii::all(radius));
}

void Rectangle::setRadii(const CornerRadii& radii)
{
    propertyWritten(RectangleProperties::radii);

    if (m_radii != radii) {
        m_radii = radii;
        update();

        // The clip follows the corners.
        if (clip()) {
            clipChanged();
        }

        propertyChanged(RectangleProperties::radii);
    }
}

void Rectangle::setBorder(float width, const Color& color)
{
    setBorderWidths(BorderWidths::all(width));
    setBorderColor(color);
}

void Rectangle::setBorderWidths(const BorderWidths& widths)
{
    propertyWritten(RectangleProperties::borderWidths);

    if (m_borderWidths != widths) {
        m_borderWidths = widths;
        update();
        propertyChanged(RectangleProperties::borderWidths);
    }
}

void Rectangle::setBorderColor(const Color& color)
{
    propertyWritten(RectangleProperties::borderColor);

    if (m_borderColor != color) {
        m_borderColor = color;
        update();
        propertyChanged(RectangleProperties::borderColor);
    }
}

void Rectangle::setShadows(std::vector<BoxShadow> shadows)
{
    if (assignProperty(RectangleProperties::shadows, m_shadows, std::move(shadows))) {
        update();
    }
}

void Rectangle::paint(RenderList& list) const
{
    const Rect rect = boundingRect();
    const auto drawShadows = [&](bool inset) {
        for (const BoxShadow& shadow : m_shadows) {
            if (shadow.inset == inset) {
                list.drawShadow({rect, m_radii, shadow.color, shadow.offset, shadow.blur, shadow.spread, inset});
            }
        }
    };
    drawShadows(false);
    Box box{rect, m_radii, m_color};

    if (!m_stops.empty()) {
        box.gradient = list.addGradient(m_gradient, m_stops);
    }

    if (!m_borderWidths.isZero()) {
        box.border = m_borderWidths;
        box.borderColor = m_borderColor;
    }

    list.drawBox(box);
    drawShadows(true);
}

void Rectangle::describe(ItemDescription& description) const
{
    Item::describe(description);
    auto& properties = description.properties;

    if (hasGradient()) {
        static constexpr const char* Kinds[] = {"linear", "radial", "conic"};
        properties.emplace_back("gradient", Kinds[int(m_gradient.kind)]);
    }
    else {
        properties.emplace_back("color", formatColor(m_color));
    }

    if (!m_radii.isZero()) {
        const bool uniform = m_radii.topLeft == m_radii.topRight && m_radii.topLeft == m_radii.bottomRight &&
                             m_radii.topLeft == m_radii.bottomLeft;
        properties.emplace_back("radius",
                                uniform
                                    ? formatNumber(m_radii.topLeft)
                                    : formatNumber(m_radii.topLeft) + "," + formatNumber(m_radii.topRight) + "," +
                                          formatNumber(m_radii.bottomRight) + "," + formatNumber(m_radii.bottomLeft));
    }

    if (!m_borderWidths.isZero()) {
        const BorderWidths& w = m_borderWidths;
        const bool uniform = w.top == w.right && w.top == w.bottom && w.top == w.left;
        properties.emplace_back("border",
                                (uniform ? formatNumber(w.top)
                                         : formatNumber(w.top) + "," + formatNumber(w.right) + "," +
                                               formatNumber(w.bottom) + "," + formatNumber(w.left)) +
                                    " " + formatColor(m_borderColor));
    }

    if (!m_shadows.empty()) {
        properties.emplace_back("shadows", std::to_string(m_shadows.size()));
    }
}

} // namespace ikizama::gui
