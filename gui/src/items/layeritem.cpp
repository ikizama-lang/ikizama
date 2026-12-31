#include "items/layeritem.h"

#include "items/treedump.h"

#include <algorithm>

namespace ikizama::gui {

namespace {

// A 4 × 5 color matrix as a 5 × 5 affine one (the last row 0 0 0 0 1), and their product (b after a).
using Matrix = std::array<float, 20>;

Matrix multiply(const Matrix& b, const Matrix& a)
{
    Matrix result{};

    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 5; ++column) {
            float sum = column == 4 ? b[std::size_t(row * 5 + 4)] : 0;

            for (int k = 0; k < 4; ++k) {
                sum += b[std::size_t(row * 5 + k)] * a[std::size_t(k * 5 + column)];
            }

            result[std::size_t(row * 5 + column)] = sum;
        }
    }

    return result;
}

} // namespace

std::array<float, 20> colorAdjustment(float saturation, float contrast, float brightness)
{
    // The luminance of sRGB (Rec. 709 weights), as CSS's saturate().
    const float r = 0.2126f;
    const float g = 0.7152f;
    const float b = 0.0722f;
    const float s = saturation;
    const Matrix saturate{r + (1 - r) * s,
                          g - g * s,
                          b - b * s,
                          0,
                          0,
                          r - r * s,
                          g + (1 - g) * s,
                          b - b * s,
                          0,
                          0,
                          r - r * s,
                          g - g * s,
                          b + (1 - b) * s,
                          0,
                          0,
                          0,
                          0,
                          0,
                          1,
                          0};
    const float c = contrast;
    const float offset = 0.5f * (1 - c);
    const Matrix contrasted{c, 0, 0, 0, offset, 0, c, 0, 0, offset, 0, 0, c, 0, offset, 0, 0, 0, 1, 0};
    const float k = brightness;
    const Matrix brightened{k, 0, 0, 0, 0, 0, k, 0, 0, 0, 0, 0, k, 0, 0, 0, 0, 0, 1, 0};
    return multiply(brightened, multiply(contrasted, saturate));
}

LayerItem::LayerItem()
{
    rebuild();
}

void LayerItem::setRadius(float radius)
{
    if (assignProperty(LayerProperties::radius, m_radius, std::max(radius, 0.0f))) {
        rebuild();
    }
}

void LayerItem::setBlur(float blur)
{
    if (assignProperty(LayerProperties::blur, m_blur, std::max(blur, 0.0f))) {
        rebuild();
    }
}

void LayerItem::setShadow(std::optional<BoxShadow> shadow)
{
    if (assignProperty(LayerProperties::shadow, m_shadow, shadow)) {
        rebuild();
    }
}

void LayerItem::setSaturation(float saturation)
{
    if (assignProperty(LayerProperties::saturation, m_saturation, std::max(saturation, 0.0f))) {
        rebuild();
    }
}

void LayerItem::setContrast(float contrast)
{
    if (assignProperty(LayerProperties::contrast, m_contrast, std::max(contrast, 0.0f))) {
        rebuild();
    }
}

void LayerItem::setBrightness(float brightness)
{
    if (assignProperty(LayerProperties::brightness, m_brightness, std::max(brightness, 0.0f))) {
        rebuild();
    }
}

void LayerItem::setMask(const std::shared_ptr<Item>& mask)
{
    if (m_mask.lock() == mask) {
        return;
    }

    m_mask = mask;
    layerChanged();
    propertyChanged(LayerProperties::mask);
}

void LayerItem::childChanged(Item& child, ChildChange change)
{
    Item::childChanged(child, change);

    // The mask came or went: its node is in the properties of the layer.
    if (&child == mask()) {
        layerChanged();
    }
}

void LayerItem::rebuild()
{
    auto effect = std::make_shared<LayerEffect>();
    effect->radii = CornerRadii::all(m_radius);
    effect->blur = m_blur;

    if (m_shadow && m_shadow->color.alpha > 0) {
        effect->shadowColor = m_shadow->color;
        effect->shadowOffset = m_shadow->offset;
        effect->shadowBlur = std::max(m_shadow->blur, 0.0f);
    }

    if (m_saturation != 1 || m_contrast != 1 || m_brightness != 1) {
        effect->hasColorMatrix = true;
        effect->colorMatrix = colorAdjustment(m_saturation, m_contrast, m_brightness);
    }

    m_effect = std::move(effect);
    layerChanged();
}

void LayerItem::describe(ItemDescription& description) const
{
    Item::describe(description);
    auto& properties = description.properties;

    if (m_radius > 0) {
        properties.emplace_back("radius", formatNumber(m_radius));
    }

    if (m_blur > 0) {
        properties.emplace_back("blur", formatNumber(m_blur));
    }

    if (m_shadow) {
        properties.emplace_back("shadow",
                                formatColor(m_shadow->color) + " " + formatNumber(m_shadow->offset.x) + "," +
                                    formatNumber(m_shadow->offset.y) + " " + formatNumber(m_shadow->blur));
    }

    if (m_saturation != 1) {
        properties.emplace_back("saturation", formatNumber(m_saturation));
    }

    if (m_contrast != 1) {
        properties.emplace_back("contrast", formatNumber(m_contrast));
    }

    if (m_brightness != 1) {
        properties.emplace_back("brightness", formatNumber(m_brightness));
    }

    if (const Item* masking = mask()) {
        properties.emplace_back("mask", "@" + std::to_string(masking->reference()));
    }
}

} // namespace ikizama::gui
