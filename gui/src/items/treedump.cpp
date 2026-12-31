#include "items/treedump.h"

#include "items/flickable.h"
#include "items/item.h"
#include "items/scene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace ikizama::gui {

namespace {

// The rectangle of the window where something can be seen: the scene, cut by the clips of the ancestors.
constexpr float Unbounded = std::numeric_limits<float>::max() / 4;

std::string quoted(const std::string& text, std::size_t maximum)
{
    std::string result = "\"";
    std::size_t characters = 0;

    for (std::size_t index = 0; index < text.size(); ++index) {
        const auto byte = static_cast<unsigned char>(text[index]);

        // The start of a character (not a continuation byte of UTF-8).
        if ((byte & 0xC0) != 0x80) {
            if (characters == maximum) {
                result += "…";
                break;
            }

            ++characters;
        }

        switch (byte) {
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\t':
                result += "\\t";
                break;
            default:
                if (byte < 0x20) {
                    char escape[8];
                    std::snprintf(escape, sizeof escape, "\\x%02x", byte);
                    result += escape;
                }
                else {
                    result += char(byte);
                }
        }
    }

    result += '"';
    return result;
}

// Where something of the item can be seen: the window, inside the clips of its ancestors.
Rect shownArea(const Item& item)
{
    Rect area{-Unbounded, -Unbounded, 2 * Unbounded, 2 * Unbounded};

    if (const Scene* scene = item.scene(); scene != nullptr) {
        area = {0, 0, scene->size().width, scene->size().height};
    }

    for (const Item* parent = item.parent(); parent != nullptr; parent = parent->parent()) {
        if (parent->clip()) {
            area = area.intersected(parent->mapRectToScene(parent->boundingRect()));
        }
    }

    return area;
}

class Dumper
{
public:
    explicit Dumper(const TreeDumpOptions& options) : m_options(options)
    {
    }

    // The lines of the item and its descendants; nothing when the options leave them all out.
    std::string dump(const Item& item, std::size_t depth, const Rect& visibleArea)
    {
        if (m_options.onlyVisible && !item.isVisible()) {
            return {};
        }

        const Rect rect = item.mapRectToScene(item.boundingRect());
        const bool offscreen = !rect.empty() && rect.intersected(visibleArea).empty();
        Rect childArea = visibleArea;

        if (item.clip()) {
            childArea = rect.intersected(visibleArea);
        }

        std::string children;

        for (const auto& child : item.children()) {
            if (!child->isSilent()) {
                children += dump(*child, depth + 1, childArea);
            }
        }

        if (m_options.onlyVisible && offscreen && children.empty()) {
            return {};
        }

        return line(item, depth, rect, offscreen) + '\n' + children;
    }

    [[nodiscard]] std::string line(const Item& item, std::size_t depth, const Rect& rect, bool offscreen) const
    {
        ItemDescription description;
        item.describe(description);
        // After those of its type: how its parent places it.
        describeAnchors(item, description);
        describeLayoutProperties(item, description);
        std::string line(depth * 2, ' ');

        if (m_options.references && item.reference() != 0) {
            line += '@';
            line += std::to_string(item.reference());
            line += ' ';
        }

        line += item.shownType();

        if (!item.name().empty()) {
            line += " #";
            line += item.name();
        }

        if (!description.text.empty()) {
            line += ' ';
            line += quoted(description.text, m_options.maximumText);
        }

        line += " [";
        line += formatNumber(rect.x);
        line += ',';
        line += formatNumber(rect.y);
        line += ' ';
        line += formatNumber(rect.width);
        line += 'x';
        line += formatNumber(rect.height);
        line += ']';

        if (!item.isEffectivelyVisible()) {
            line += " hidden";
        }

        if (!item.isEffectivelyEnabled()) {
            line += " disabled";
        }

        if (offscreen) {
            line += " offscreen";
        }

        for (const std::string& state : description.states) {
            line += ' ';
            line += state;
        }

        if (m_options.properties) {
            for (const auto& [name, value] : description.properties) {
                line += ' ';
                line += name;
                line += '=';
                line += value;
            }

            // U14: the properties computed by a binding (a write of the program would break it).
            std::vector<std::string_view> bound = item.boundProperties();

            if (!bound.empty()) {
                std::sort(bound.begin(), bound.end());
                line += " bound=";

                for (std::size_t index = 0; index < bound.size(); ++index) {
                    line += index > 0 ? "," : "";
                    line += bound[index];
                }
            }

            // U18: where it is written in a component.
            if (const auto* attachment = item.attachment(); attachment != nullptr) {
                if (const auto sources = attachment->sources(); !sources.empty()) {
                    line += " source=" + sources.front().substr(0, sources.front().find(' '));
                }
            }
        }

        return line;
    }

private:
    const TreeDumpOptions& m_options;
};

} // namespace

std::string dumpTree(const Item& item, const TreeDumpOptions& options)
{
    Dumper dumper(options);
    return dumper.dump(item, 0, shownArea(item));
}

std::string describeItem(const Item& item, const TreeDumpOptions& options)
{
    const Rect rect = item.mapRectToScene(item.boundingRect());
    const bool offscreen = !rect.empty() && rect.intersected(shownArea(item)).empty();
    return Dumper(options).line(item, 0, rect, offscreen);
}

Rect visibleRect(const Item& item)
{
    return item.mapRectToScene(item.boundingRect()).intersected(shownArea(item));
}

Rect uncoveredRect(const Item& item)
{
    Rect shown = visibleRect(item);

    for (const Item* parent = item.parent(); parent != nullptr; parent = parent->parent()) {
        const auto* flickable = dynamic_cast<const Flickable*>(parent);

        if (flickable == nullptr || flickable->scrollPadding() <= 0) {
            continue;
        }

        const float padding = flickable->scrollPadding();
        Rect view = flickable->mapRectToScene(flickable->boundingRect());

        if (flickable->scrollsHorizontally()) {
            view.x += padding;
            view.width = std::max(0.0f, view.width - 2 * padding);
        }

        if (flickable->scrollsVertically()) {
            view.y += padding;
            view.height = std::max(0.0f, view.height - 2 * padding);
        }

        shown = shown.intersected(view);
    }

    return shown;
}

std::string formatNumber(float value)
{
    if (!std::isfinite(value)) {
        return std::isnan(value) ? "nan" : (value > 0 ? "inf" : "-inf");
    }

    const double rounded = std::round(double(value));

    if (std::abs(double(value) - rounded) < 0.005) {
        char text[32];
        std::snprintf(text, sizeof text, "%.0f", rounded == 0 ? 0.0 : rounded);
        return text;
    }

    char text[32];
    std::snprintf(text, sizeof text, "%.2f", double(value));
    std::string result = text;

    while (result.back() == '0') {
        result.pop_back();
    }

    return result;
}

std::string formatColor(const Color& color)
{
    const auto channel = [](float value) {
        return int(std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
    };
    char text[16];

    if (channel(color.alpha) == 255) {
        std::snprintf(
            text, sizeof text, "#%02x%02x%02x", channel(color.red), channel(color.green), channel(color.blue));
    }
    else {
        std::snprintf(text,
                      sizeof text,
                      "#%02x%02x%02x%02x",
                      channel(color.red),
                      channel(color.green),
                      channel(color.blue),
                      channel(color.alpha));
    }

    return text;
}

} // namespace ikizama::gui
