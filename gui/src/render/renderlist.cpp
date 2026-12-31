#include "render/renderlist.h"

#include "text/textlayout.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

void RenderList::clear()
{
    m_commands.clear();
    m_boxes.clear();
    m_shadows.clear();
    m_clips.clear();
    m_transforms.clear();
    m_transforms.push_back(Transform{});
    m_transformStack.clear();
    m_transformStack.push_back(0);
    m_gradients.clear();
    m_stops.clear();
    m_openClips = 0;
    m_glyphRuns.clear();
    m_glyphs.clear();
    m_fonts.clear();
    m_imageDraws.clear();
    m_images.clear();
    m_layers.clear();
    m_openLayers.clear();
}

float LayerEffect::margin() const
{
    float margin = 3 * std::max(blur, 0.0f);

    if (hasShadow()) {
        margin = std::max(
            margin, std::max(std::abs(shadowOffset.x), std::abs(shadowOffset.y)) + 1.5f * std::max(shadowBlur, 0.0f));
    }

    return margin;
}

std::uint16_t RenderList::imageIndex(const std::shared_ptr<const ImageContent>& content)
{
    // A paint uses a few images: a search from the last one.
    for (std::size_t i = m_images.size(); i-- > 0;) {
        if (m_images[i] == content) {
            return std::uint16_t(i);
        }
    }

    m_images.push_back(content);
    return std::uint16_t(m_images.size() - 1);
}

void RenderList::drawImage(const std::shared_ptr<const ImageContent>& content, ImageDraw draw)
{
    if (!content || m_images.size() >= std::numeric_limits<std::uint16_t>::max()) {
        return;
    }

    draw.content = imageIndex(content);
    m_commands.push_back({CommandType::Image, std::uint32_t(m_imageDraws.size()), m_transformStack.back()});
    m_imageDraws.push_back(draw);
}

void RenderList::pushLayer(const Layer& layer)
{
    m_commands.push_back({CommandType::PushLayer, std::uint32_t(m_layers.size()), m_transformStack.back()});
    m_layers.push_back(layer);
    m_openLayers.push_back(0);
}

void RenderList::popLayer()
{
    if (m_openLayers.empty()) {
        return;
    }

    if (m_openLayers.back() == 1) {
        popMask();
    }

    m_openLayers.pop_back();
    m_commands.push_back({CommandType::PopLayer, 0, m_transformStack.back()});
}

void RenderList::pushMask()
{
    if (m_openLayers.empty() || m_openLayers.back() != 0) {
        return;
    }

    m_openLayers.back() = 1;
    m_commands.push_back({CommandType::PushMask, 0, m_transformStack.back()});
}

void RenderList::popMask()
{
    if (m_openLayers.empty() || m_openLayers.back() != 1) {
        return;
    }

    m_openLayers.back() = 2;
    m_commands.push_back({CommandType::PopMask, 0, m_transformStack.back()});
}

std::uint16_t RenderList::fontIndex(const std::shared_ptr<Font>& font)
{
    // A frame uses a few fonts: a linear search.
    for (std::size_t i = 0; i < m_fonts.size(); ++i) {
        if (m_fonts[i] == font) {
            return std::uint16_t(i);
        }
    }

    m_fonts.push_back(font);
    return std::uint16_t(m_fonts.size() - 1);
}

void RenderList::addGlyphRun(std::uint32_t first)
{
    const auto count = std::uint32_t(m_glyphs.size()) - first;

    if (count == 0) {
        return;
    }

    m_commands.push_back({CommandType::Glyphs, std::uint32_t(m_glyphRuns.size()), m_transformStack.back()});
    m_glyphRuns.push_back({first, count});
}

void RenderList::drawText(const TextLayout& layout, Point origin, float opacity)
{
    auto decorations = [&](TextDecoration::Kind kind) {
        for (const TextDecoration& decoration : layout.decorations) {
            if (decoration.kind == kind) {
                Rect rect = decoration.rect;
                rect.x += origin.x;
                rect.y += origin.y;
                drawBox({rect, {}, decoration.color.withAlpha(decoration.color.alpha * opacity)});
            }
        }
    };
    decorations(TextDecoration::Kind::Underline);
    // The fonts of the layout as fonts of the list.
    std::uint16_t fonts[64];
    const std::size_t known = std::min<std::size_t>(layout.fonts.size(), 64);

    for (std::size_t i = 0; i < known; ++i) {
        fonts[i] = fontIndex(layout.fonts[i]);
    }

    const auto first = std::uint32_t(m_glyphs.size());

    for (const LayoutGlyph& glyph : layout.glyphs) {
        const std::uint16_t font = glyph.font < known ? fonts[glyph.font] : fontIndex(layout.fonts[glyph.font]);
        m_glyphs.push_back({glyph.glyph,
                            font,
                            {origin.x + glyph.position.x, origin.y + glyph.position.y},
                            layout.fontSize,
                            glyph.color.withAlpha(glyph.color.alpha * opacity)});
    }

    addGlyphRun(first);
    decorations(TextDecoration::Kind::Strikethrough);
}

void RenderList::drawGlyphs(const std::shared_ptr<Font>& font, std::span<const TextGlyph> glyphs)
{
    const std::uint16_t index = fontIndex(font);
    const auto first = std::uint32_t(m_glyphs.size());

    for (TextGlyph glyph : glyphs) {
        glyph.font = index;
        m_glyphs.push_back(glyph);
    }

    addGlyphRun(first);
}

GradientId RenderList::addGradient(const Gradient& gradient, std::span<const GradientStop> stops)
{
    const auto first = std::uint32_t(m_stops.size());
    float previous = 0;

    for (GradientStop stop : stops) {
        stop.offset = std::max(previous, std::clamp(stop.offset, 0.0f, 1.0f));
        previous = stop.offset;
        m_stops.push_back(stop);
    }

    m_gradients.push_back({gradient, first, std::uint32_t(stops.size())});
    return GradientId(m_gradients.size() - 1);
}

void RenderList::drawBox(const Box& box)
{
    m_commands.push_back({CommandType::Box, std::uint32_t(m_boxes.size()), m_transformStack.back()});
    m_boxes.push_back(box);
}

void RenderList::drawShadow(const Shadow& shadow)
{
    m_commands.push_back({CommandType::Shadow, std::uint32_t(m_shadows.size()), m_transformStack.back()});
    m_shadows.push_back(shadow);
}

void RenderList::pushTransform(const Transform& transform)
{
    m_transforms.push_back(this->transform() * transform);
    m_transformStack.push_back(std::uint32_t(m_transforms.size() - 1));
}

void RenderList::popTransform()
{
    if (m_transformStack.size() > 1) {
        m_transformStack.pop_back();
    }
}

void RenderList::pushClip(const Rect& rect, const CornerRadii& radii)
{
    m_commands.push_back({CommandType::PushClip, std::uint32_t(m_clips.size()), m_transformStack.back()});
    m_clips.push_back({rect, radii});
    ++m_openClips;
}

std::uint32_t RenderList::copyGradient(const RenderList& other, GradientId gradient, float opacity)
{
    constexpr std::uint32_t NotMapped = std::numeric_limits<std::uint32_t>::max();

    if (gradient == NoGradient || gradient >= other.m_gradients.size()) {
        return NoGradient;
    }

    std::uint32_t& mapped = m_gradientMap[gradient];

    if (mapped == NotMapped) {
        const GradientEntry& entry = other.m_gradients[gradient];
        const auto first = std::uint32_t(m_stops.size());

        for (std::uint32_t stop = 0; stop < entry.stopCount; ++stop) {
            GradientStop copy = other.m_stops[entry.firstStop + stop];
            copy.color = copy.color.withAlpha(copy.color.alpha * opacity);
            m_stops.push_back(copy);
        }

        m_gradients.push_back({entry.gradient, first, entry.stopCount});
        mapped = std::uint32_t(m_gradients.size() - 1);
    }

    return mapped;
}

void RenderList::append(const RenderList& other, float opacity)
{
    constexpr std::uint32_t NotMapped = std::numeric_limits<std::uint32_t>::max();
    // U05: inside a layer of the other list the colors stay: the layer has the opacity.
    std::uint32_t layerDepth = 0;
    const auto faded = [&](Color color) {
        return layerDepth > 0 ? color : color.withAlpha(color.alpha * opacity);
    };
    const std::uint32_t base = m_transformStack.back();
    m_transformMap.assign(other.m_transforms.size(), NotMapped);
    m_gradientMap.assign(other.m_gradients.size(), NotMapped);
    const auto transformOf = [&](std::uint32_t index) {
        std::uint32_t& mapped = m_transformMap[index];

        if (mapped == NotMapped) {
            if (index == 0 || other.m_transforms[index].isIdentity()) {
                mapped = base;
            }
            else {
                m_transforms.push_back(m_transforms[base] * other.m_transforms[index]);
                mapped = std::uint32_t(m_transforms.size() - 1);
            }
        }

        return mapped;
    };
    std::uint32_t openClips = 0;

    for (const Command& command : other.m_commands) {
        const std::uint32_t transform = transformOf(command.transform);

        switch (command.type) {
            case CommandType::Box: {
                Box box = other.m_boxes[command.index];
                box.fill = faded(box.fill);
                box.borderColor = faded(box.borderColor);
                box.gradient = copyGradient(other, box.gradient, layerDepth > 0 ? 1 : opacity);
                m_commands.push_back({CommandType::Box, std::uint32_t(m_boxes.size()), transform});
                m_boxes.push_back(box);
                break;
            }
            case CommandType::Shadow: {
                Shadow shadow = other.m_shadows[command.index];
                shadow.color = faded(shadow.color);
                m_commands.push_back({CommandType::Shadow, std::uint32_t(m_shadows.size()), transform});
                m_shadows.push_back(shadow);
                break;
            }
            case CommandType::PushClip:
                m_commands.push_back({CommandType::PushClip, std::uint32_t(m_clips.size()), transform});
                m_clips.push_back(other.m_clips[command.index]);
                ++m_openClips;
                ++openClips;
                break;
            case CommandType::PopClip:
                if (openClips > 0) {
                    --openClips;
                    --m_openClips;
                    m_commands.push_back({CommandType::PopClip, 0, transform});
                }

                break;
            case CommandType::Glyphs: {
                const GlyphRun& run = other.m_glyphRuns[command.index];
                const auto first = std::uint32_t(m_glyphs.size());

                for (std::uint32_t index = 0; index < run.count; ++index) {
                    TextGlyph glyph = other.m_glyphs[run.first + index];
                    glyph.font = fontIndex(other.m_fonts[glyph.font]);
                    glyph.color = faded(glyph.color);
                    m_glyphs.push_back(glyph);
                }

                if (run.count > 0) {
                    m_commands.push_back({CommandType::Glyphs, std::uint32_t(m_glyphRuns.size()), transform});
                    m_glyphRuns.push_back({first, run.count});
                }

                break;
            }
            case CommandType::Image: {
                ImageDraw draw = other.m_imageDraws[command.index];
                draw.color = faded(draw.color);
                draw.gradient = copyGradient(other, draw.gradient, layerDepth > 0 ? 1 : opacity);
                const std::uint16_t content = imageIndex(other.m_images[draw.content]);
                draw.content = content;
                m_commands.push_back({CommandType::Image, std::uint32_t(m_imageDraws.size()), transform});
                m_imageDraws.push_back(draw);
                break;
            }
            case CommandType::PushLayer: {
                Layer layer = other.m_layers[command.index];

                if (layerDepth == 0) {
                    layer.opacity *= opacity;
                }

                m_commands.push_back({CommandType::PushLayer, std::uint32_t(m_layers.size()), transform});
                m_layers.push_back(layer);
                m_openLayers.push_back(0);
                ++layerDepth;
                break;
            }
            case CommandType::PopLayer:
                if (layerDepth > 0) {
                    --layerDepth;
                    popLayer();
                }

                break;
            case CommandType::PushMask:
                if (layerDepth > 0) {
                    pushMask();
                }

                break;
            case CommandType::PopMask:
                if (layerDepth > 0) {
                    popMask();
                }

                break;
        }
    }

    while (layerDepth > 0) {
        --layerDepth;
        popLayer();
    }

    while (openClips > 0) {
        --openClips;
        popClip();
    }
}

void RenderList::popClip()
{
    // A pop without its push is ignored.
    if (m_openClips == 0) {
        return;
    }

    --m_openClips;
    m_commands.push_back({CommandType::PopClip, 0, m_transformStack.back()});
}

} // namespace ikizama::gui
