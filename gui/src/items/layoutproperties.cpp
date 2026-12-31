#include "items/layoutproperties.h"

#include "items/item.h"
#include "items/treedump.h"

#include <array>
#include <utility>

namespace ikizama::gui {

Anchors Anchors::fill(const std::shared_ptr<Item>& item, float margins)
{
    const auto line = [&](AnchorEdge edge) {
        return item ? AnchorLine::of(item, edge) : AnchorLine::ofParent(edge);
    };
    Anchors anchors;
    anchors.left = line(AnchorEdge::Left);
    anchors.right = line(AnchorEdge::Right);
    anchors.top = line(AnchorEdge::Top);
    anchors.bottom = line(AnchorEdge::Bottom);
    anchors.margins = margins;
    return anchors;
}

Anchors Anchors::centerIn(const std::shared_ptr<Item>& item)
{
    const auto line = [&](AnchorEdge edge) {
        return item ? AnchorLine::of(item, edge) : AnchorLine::ofParent(edge);
    };
    Anchors anchors;
    anchors.horizontalCenter = line(AnchorEdge::HorizontalCenter);
    anchors.verticalCenter = line(AnchorEdge::VerticalCenter);
    return anchors;
}

namespace {

const char* edgeName(AnchorEdge edge)
{
    static constexpr std::array<const char*, 8> Names = {
        "none", "left", "horizontalCenter", "right", "top", "verticalCenter", "bottom", "baseline"};
    return Names[std::size_t(edge)];
}

// "parent", "#name", "@12", or "?" for an item that is gone.
std::string targetName(const AnchorLine& line)
{
    if (line.parent) {
        return "parent";
    }

    const std::shared_ptr<Item> item = line.item.lock();

    if (!item) {
        return "?";
    }

    if (!item->name().empty()) {
        return "#" + item->name();
    }

    if (item->reference() != 0) {
        return "@" + std::to_string(item->reference());
    }

    return "item";
}

bool sameTarget(const AnchorLine& a, const AnchorLine& b)
{
    if (a.parent || b.parent) {
        return a.parent == b.parent;
    }

    return !a.item.owner_before(b.item) && !b.item.owner_before(a.item);
}

// The lines all set, to the same item, each on the edge of the same name.
bool matching(std::initializer_list<std::pair<const AnchorLine*, AnchorEdge>> lines)
{
    const AnchorLine& first = *lines.begin()->first;

    for (const auto& [line, edge] : lines) {
        if (line->edge != edge || !sameTarget(*line, first)) {
            return false;
        }
    }

    return true;
}

} // namespace

void describeAnchors(const Item& item, ItemDescription& description)
{
    if (!item.hasAnchors()) {
        return;
    }

    const Anchors& anchors = item.anchors();
    auto& properties = description.properties;
    const bool noCenters = !anchors.horizontalCenter.isSet() && !anchors.verticalCenter.isSet();
    const bool noEdges = !anchors.left.isSet() && !anchors.right.isSet() && !anchors.top.isSet() &&
                         !anchors.bottom.isSet() && !anchors.baseline.isSet();
    if (noCenters && !anchors.baseline.isSet() &&
        matching({{&anchors.left, AnchorEdge::Left},
                  {&anchors.right, AnchorEdge::Right},
                  {&anchors.top, AnchorEdge::Top},
                  {&anchors.bottom, AnchorEdge::Bottom}})) {
        properties.emplace_back("anchors", "fill:" + targetName(anchors.left));
    }
    else if (noEdges && matching({{&anchors.horizontalCenter, AnchorEdge::HorizontalCenter},
                                  {&anchors.verticalCenter, AnchorEdge::VerticalCenter}})) {
        properties.emplace_back("anchors", "centerIn:" + targetName(anchors.horizontalCenter));
    }
    else {
        std::string value;
        const std::pair<const char*, const AnchorLine*> lines[] = {{"left", &anchors.left},
                                                                   {"horizontalCenter", &anchors.horizontalCenter},
                                                                   {"right", &anchors.right},
                                                                   {"top", &anchors.top},
                                                                   {"verticalCenter", &anchors.verticalCenter},
                                                                   {"bottom", &anchors.bottom},
                                                                   {"baseline", &anchors.baseline}};
        for (const auto& [name, line] : lines) {
            if (!line->isSet()) {
                continue;
            }

            if (!value.empty()) {
                value += ',';
            }

            value += name;
            value += ':';
            value += targetName(*line);
            value += '.';
            value += edgeName(line->edge);
        }

        properties.emplace_back("anchors", value);
    }
    const auto number = [&](const char* name, float value) {
        if (value != 0) {
            properties.emplace_back(name, formatNumber(value));
        }
    };
    const auto optional = [&](const char* name, const std::optional<float>& value) {
        if (value) {
            properties.emplace_back(name, formatNumber(*value));
        }
    };
    number("anchors.margins", anchors.margins);
    optional("anchors.leftMargin", anchors.leftMargin);
    optional("anchors.topMargin", anchors.topMargin);
    optional("anchors.rightMargin", anchors.rightMargin);
    optional("anchors.bottomMargin", anchors.bottomMargin);
    number("anchors.horizontalCenterOffset", anchors.horizontalCenterOffset);
    number("anchors.verticalCenterOffset", anchors.verticalCenterOffset);
    number("anchors.baselineOffset", anchors.baselineOffset);
}

const char* alignmentName(Alignment alignment)
{
    static constexpr std::array<const char*, 4> Names = {"auto", "start", "center", "end"};
    return Names[std::size_t(alignment)];
}

std::string formatPadding(const Padding& padding)
{
    if (padding.left == padding.top && padding.top == padding.right && padding.right == padding.bottom) {
        return formatNumber(padding.left);
    }

    return formatNumber(padding.left) + ',' + formatNumber(padding.top) + ',' + formatNumber(padding.right) + ',' +
           formatNumber(padding.bottom);
}

void describeLayoutProperties(const Item& item, ItemDescription& description)
{
    const LayoutProperties& layout = item.layoutProperties();
    const LayoutProperties defaults;

    if (layout == defaults) {
        return;
    }

    auto& properties = description.properties;
    const auto flag = [&](const char* name, const std::optional<bool>& value) {
        if (value) {
            properties.emplace_back(name, *value ? "true" : "false");
        }
    };
    const auto optional = [&](const char* name, const std::optional<float>& value) {
        if (value) {
            properties.emplace_back(name, formatNumber(*value));
        }
    };
    const auto number = [&](const char* name, float value, float defaultValue) {
        if (value != defaultValue) {
            properties.emplace_back(name, formatNumber(value));
        }
    };
    flag("layout.fillWidth", layout.fillWidth);
    flag("layout.fillHeight", layout.fillHeight);
    optional("layout.minimumWidth", layout.minimumWidth);
    optional("layout.minimumHeight", layout.minimumHeight);
    optional("layout.preferredWidth", layout.preferredWidth);
    optional("layout.preferredHeight", layout.preferredHeight);
    optional("layout.maximumWidth", layout.maximumWidth);
    optional("layout.maximumHeight", layout.maximumHeight);
    number("layout.horizontalStretch", layout.horizontalStretch, 0);
    number("layout.verticalStretch", layout.verticalStretch, 0);
    number("layout.row", float(layout.row), -1);
    number("layout.column", float(layout.column), -1);
    number("layout.rowSpan", float(layout.rowSpan), 1);
    number("layout.columnSpan", float(layout.columnSpan), 1);

    if (layout.horizontalAlignment != Alignment::Auto) {
        properties.emplace_back("layout.horizontalAlignment", alignmentName(layout.horizontalAlignment));
    }

    if (layout.verticalAlignment != Alignment::Auto) {
        properties.emplace_back("layout.verticalAlignment", alignmentName(layout.verticalAlignment));
    }

    number("layout.margins", layout.margins, 0);
    optional("layout.leftMargin", layout.leftMargin);
    optional("layout.topMargin", layout.topMargin);
    optional("layout.rightMargin", layout.rightMargin);
    optional("layout.bottomMargin", layout.bottomMargin);
}

void paddingWritten(Observable& owner, const Padding& before, const Padding& after)
{
    const auto side = [&owner](float a, float b, const PropertyKey& key) {
        if (a != b) {
            owner.propertyWritten(key);
            owner.propertyChanged(key);
        }
    };
    side(before.left, after.left, PaddingProperties::paddingLeft);
    side(before.top, after.top, PaddingProperties::paddingTop);
    side(before.right, after.right, PaddingProperties::paddingRight);
    side(before.bottom, after.bottom, PaddingProperties::paddingBottom);

    if (before != after) {
        owner.propertyWritten(PaddingProperties::padding);
        owner.propertyChanged(PaddingProperties::padding);
    }
}

} // namespace ikizama::gui
