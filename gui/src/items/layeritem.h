#pragma once

// U05: the Layer item (docs/images.md, "Layers"): its children drawn into an offscreen layer the size of the item (what
// is outside it is cut), then with its opacity as a group (the children do not show through each other), its rounded
// corners antialiased, and its effects: a Gaussian blur, a shadow of the group, colors (saturation, contrast,
// brightness) and a mask, one of its children whose alpha keeps or hides the others.
#include "items/item.h"
#include "items/rectangle.h"
#include "render/renderlist.h"

#include <array>
#include <memory>
#include <optional>

namespace ikizama::gui {

class LayerItem : public Item
{
public:
    LayerItem();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Layer";
    }

    // The corners of the layer, antialiased.
    [[nodiscard]] float radius() const
    {
        return m_radius;
    }
    void setRadius(float radius);
    // The standard deviation of the blur, in units (CSS's blur()).
    [[nodiscard]] float blur() const
    {
        return m_blur;
    }
    void setBlur(float blur);
    // A shadow of what the layer draws (its alpha): the color, the offset and the blur of a box shadow (its spread and
    // inset are left out); nullopt: none.
    [[nodiscard]] const std::optional<BoxShadow>& shadow() const
    {
        return m_shadow;
    }
    void setShadow(std::optional<BoxShadow> shadow);
    // 1: the colors as they are; 0: gray.
    [[nodiscard]] float saturation() const
    {
        return m_saturation;
    }
    void setSaturation(float saturation);
    // 1: as they are; 0: all middle gray; above 1: stronger.
    [[nodiscard]] float contrast() const
    {
        return m_contrast;
    }
    void setContrast(float contrast);
    // A factor of the colors: 1 as they are, 0 black.
    [[nodiscard]] float brightness() const
    {
        return m_brightness;
    }
    void setBrightness(float brightness);
    // A child whose alpha masks the layer: drawn only as the mask (nullptr: none, the default).
    [[nodiscard]] Item* mask() const
    {
        return m_mask.lock().get();
    }
    void setMask(const std::shared_ptr<Item>& mask);

    [[nodiscard]] std::shared_ptr<const LayerEffect> layerEffect() const override
    {
        return m_effect;
    }
    [[nodiscard]] const Item* layerMask() const override
    {
        return mask();
    }
    void describe(ItemDescription& description) const override;
    [[nodiscard]] bool contains(Point point) const override
    {
        return roundedRectContains(boundingRect(), CornerRadii::all(m_radius), point);
    }

protected:
    void childChanged(Item& child, ChildChange change) override;

private:
    void rebuild();

    float m_radius = 0;
    float m_blur = 0;
    std::optional<BoxShadow> m_shadow;
    float m_saturation = 1;
    float m_contrast = 1;
    float m_brightness = 1;
    std::weak_ptr<Item> m_mask;
    std::shared_ptr<const LayerEffect> m_effect;
};

// The color matrix of the saturation, then the contrast, then the brightness (rows of RenderList's LayerEffect).
[[nodiscard]] std::array<float, 20> colorAdjustment(float saturation, float contrast, float brightness);

// U13: its properties for the reactive graph, with those of an Item.
struct LayerProperties : ItemProperties
{
    static constexpr PropertyKey radius{"radius"};
    static constexpr PropertyKey blur{"blur"};
    static constexpr PropertyKey shadow{"shadow"};
    static constexpr PropertyKey saturation{"saturation"};
    static constexpr PropertyKey contrast{"contrast"};
    static constexpr PropertyKey brightness{"brightness"};
    static constexpr PropertyKey mask{"mask"};
};

} // namespace ikizama::gui
