#pragma once

// U07: the Rectangle item: a rounded rectangle with a fill (a color or a gradient), a border and shadows, the size of
// the item. Its clip (Item::setClip()) follows its rounded corners.
#include "items/item.h"
#include "render/color.h"
#include "render/renderlist.h"

#include <vector>

namespace ikizama::gui {

// A shadow of a Rectangle: the box-shadow of CSS (render/renderlist.h, Shadow).
struct BoxShadow
{
    Color color{0, 0, 0, 0.25f};
    Point offset;
    float blur = 0;
    float spread = 0;
    bool inset = false;

    friend bool operator==(const BoxShadow&, const BoxShadow&) = default;
};

class Rectangle : public Item
{
public:
    [[nodiscard]] std::string_view typeName() const override
    {
        return "Rectangle";
    }

    [[nodiscard]] const Color& color() const
    {
        return m_color;
    }
    // White by default (QML).
    void setColor(const Color& color);
    // A gradient instead of the color, in the units of the item; no stops: none.
    void setGradient(const Gradient& gradient, std::vector<GradientStop> stops);
    void clearGradient();
    [[nodiscard]] bool hasGradient() const
    {
        return !m_stops.empty();
    }
    [[nodiscard]] const CornerRadii& radii() const
    {
        return m_radii;
    }
    // The same radius for every corner.
    void setRadius(float radius);
    void setRadii(const CornerRadii& radii);
    [[nodiscard]] const BorderWidths& borderWidths() const
    {
        return m_borderWidths;
    }
    [[nodiscard]] const Color& borderColor() const
    {
        return m_borderColor;
    }
    void setBorder(float width, const Color& color);
    void setBorderWidths(const BorderWidths& widths);
    void setBorderColor(const Color& color);
    [[nodiscard]] const std::vector<BoxShadow>& shadows() const
    {
        return m_shadows;
    }
    // The outer ones under the rectangle, the inset ones over its fill.
    void setShadows(std::vector<BoxShadow> shadows);

    void describe(ItemDescription& description) const override;
    // U09: inside its rounded corners.
    [[nodiscard]] bool contains(Point point) const override
    {
        return roundedRectContains(boundingRect(), m_radii, point);
    }

protected:
    void paint(RenderList& list) const override;
    [[nodiscard]] CornerRadii clipRadii() const override
    {
        return m_radii;
    }

private:
    Color m_color{1, 1, 1, 1};
    Gradient m_gradient;
    std::vector<GradientStop> m_stops;
    CornerRadii m_radii;
    BorderWidths m_borderWidths;
    Color m_borderColor{0, 0, 0, 1};
    std::vector<BoxShadow> m_shadows;
};

// U13: the properties of a Rectangle for the reactive graph (reactive/graph.h), with those of an Item.
struct RectangleProperties : ItemProperties
{
    static constexpr ObservableProperty<Rectangle, Color> color{{"color"},
                                                                [](const Rectangle& item) { return item.color(); },
                                                                [](Rectangle& item, Color value) {
                                                                    item.setColor(value);
                                                                }};
    static constexpr ObservableProperty<Rectangle, CornerRadii> radii{
        {"radii"},
        [](const Rectangle& item) { return item.radii(); },
        [](Rectangle& item, CornerRadii value) {
            item.setRadii(value);
        }};
    static constexpr ObservableProperty<Rectangle, BorderWidths> borderWidths{
        {"borderWidths"},
        [](const Rectangle& item) { return item.borderWidths(); },
        [](Rectangle& item, BorderWidths value) {
            item.setBorderWidths(value);
        }};
    static constexpr ObservableProperty<Rectangle, Color> borderColor{
        {"borderColor"},
        [](const Rectangle& item) { return item.borderColor(); },
        [](Rectangle& item, Color value) {
            item.setBorderColor(value);
        }};
    // U14.
    static constexpr ObservableProperty<Rectangle, std::vector<BoxShadow>> shadows{
        {"shadows"},
        [](const Rectangle& item) { return item.shadows(); },
        [](Rectangle& item, std::vector<BoxShadow> value) {
            item.setShadows(std::move(value));
        }};
};

} // namespace ikizama::gui
