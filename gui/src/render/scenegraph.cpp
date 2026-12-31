#include "render/scenegraph.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace ikizama::gui {

namespace {

// A tree deeper than this is cut (a guard against a malformed delta that makes a cycle: the VM thread never does).
constexpr std::size_t MaximumDepth = 4096;

} // namespace

// U15: the animations run by the render thread.

float ChannelAnimation::valueAt(double time) const
{
    const double elapsed = time - start;

    if (elapsed <= 0) {
        return from;
    }

    if (!(duration > 0) || (loops >= 0 && elapsed >= duration * loops)) {
        return to;
    }

    const double inLoop = std::fmod(elapsed, duration);
    const float progress = easing(float(inLoop / duration));
    return from + (to - from) * progress;
}

bool ChannelAnimation::endedAt(double time) const
{
    if (loops < 0) {
        return false;
    }

    return time - start >= duration * loops;
}

Transform TransformParts::transform() const
{
    Transform transform = Transform::translation(x, y);

    if (scale != 1 || rotation != 0) {
        // Whole quarter turns are exact (the rectangles stay aligned to the pixels).
        const float turns = rotation / 90;
        Transform turn = Transform::rotation(rotation * float(std::numbers::pi) / 180);

        if (turns == std::floor(turns)) {
            const int quarter = ((int(std::fmod(turns, 4.0f)) % 4) + 4) % 4;
            const float cosines[] = {1, 0, -1, 0};
            const float cosine = cosines[quarter];
            const float sine = cosines[(quarter + 3) % 4];
            turn = {cosine, sine, -sine, cosine, 0, 0};
        }

        transform = transform * Transform::translation(origin.x, origin.y) * turn * Transform::scaling(scale, scale) *
                    Transform::translation(-origin.x, -origin.y);
    }

    return transform;
}

Transform NodeProperties::transformAt(double time) const
{
    if (animation == nullptr) {
        return transform;
    }

    TransformParts parts = animation->parts;
    bool moved = false;

    for (const ChannelAnimation& channel : animation->channels) {
        switch (channel.channel) {
            case NodeChannel::Opacity:
                continue;
            case NodeChannel::X:
                parts.x = channel.valueAt(time);
                break;
            case NodeChannel::Y:
                parts.y = channel.valueAt(time);
                break;
            case NodeChannel::Scale:
                parts.scale = channel.valueAt(time);
                break;
            case NodeChannel::Rotation:
                parts.rotation = channel.valueAt(time);
                break;
        }

        moved = true;
    }

    return moved ? parts.transform() : transform;
}

float NodeProperties::opacityAt(double time) const
{
    if (animation != nullptr) {
        for (const ChannelAnimation& channel : animation->channels) {
            if (channel.channel == NodeChannel::Opacity) {
                return std::clamp(channel.valueAt(time), 0.0f, 1.0f);
            }
        }
    }

    return opacity;
}

void SceneDelta::clear()
{
    m_entries.clear();
    m_properties.clear();
    m_paintCount = 0;
    m_children.clear();
}

void SceneDelta::setRoot(NodeId node)
{
    m_entries.push_back({Kind::Root, node});
}

void SceneDelta::setOverlay(NodeId node)
{
    m_entries.push_back({Kind::Overlay, node});
}

void SceneDelta::setProperties(NodeId node, const NodeProperties& properties)
{
    m_entries.push_back({Kind::Properties, node, std::uint32_t(m_properties.size())});
    m_properties.push_back(properties);
}

RenderList& SceneDelta::paint(NodeId node)
{
    if (m_paintCount == m_paints.size()) {
        m_paints.emplace_back();
    }

    RenderList& list = m_paints[m_paintCount];
    list.clear();
    m_entries.push_back({Kind::Paint, node, std::uint32_t(m_paintCount)});
    ++m_paintCount;
    return list;
}

void SceneDelta::setChildren(NodeId node, std::span<const NodeId> children)
{
    m_entries.push_back({Kind::Children, node, std::uint32_t(m_children.size()), std::uint32_t(children.size())});
    m_children.insert(m_children.end(), children.begin(), children.end());
}

void SceneDelta::destroy(NodeId node)
{
    m_entries.push_back({Kind::Destroy, node});
}

void SceneDelta::append(const SceneDelta& other)
{
    for (const Entry& entry : other.m_entries) {
        switch (entry.kind) {
            case Kind::Root:
                setRoot(entry.node);
                break;
            case Kind::Overlay:
                setOverlay(entry.node);
                break;
            case Kind::Properties:
                setProperties(entry.node, other.properties(entry));
                break;
            case Kind::Paint: {
                RenderList& list = paint(entry.node);
                list = other.paint(entry);
                break;
            }
            case Kind::Children:
                setChildren(entry.node, other.children(entry));
                break;
            case Kind::Destroy:
                destroy(entry.node);
                break;
        }
    }
}

std::size_t SceneDelta::nodesTouched() const
{
    std::vector<NodeId> nodes;
    nodes.reserve(m_entries.size());

    for (const Entry& entry : m_entries) {
        if (entry.kind != Kind::Root && entry.kind != Kind::Overlay) {
            nodes.push_back(entry.node);
        }
    }

    std::sort(nodes.begin(), nodes.end());
    return std::size_t(std::unique(nodes.begin(), nodes.end()) - nodes.begin());
}

SceneGraph::Node& SceneGraph::ensure(NodeId id)
{
    if (id >= m_nodes.size()) {
        m_nodes.resize(std::size_t(id) + 1);
    }

    Node& node = m_nodes[id];

    if (!node.alive) {
        node.alive = true;
        node.properties = {};
        node.paint.clear();
        node.children.clear();
        ++m_alive;
    }

    return node;
}

const SceneGraph::Node* SceneGraph::node(NodeId id) const
{
    if (id == NoNode || id >= m_nodes.size() || !m_nodes[id].alive) {
        return nullptr;
    }

    return &m_nodes[id];
}

void SceneGraph::apply(SceneDelta& delta)
{
    for (const SceneDelta::Entry& entry : delta.entries()) {
        if (entry.node == NoNode && entry.kind != SceneDelta::Kind::Root && entry.kind != SceneDelta::Kind::Overlay) {
            continue;
        }

        switch (entry.kind) {
            case SceneDelta::Kind::Root:
                m_root = entry.node;

                if (m_root != NoNode) {
                    ensure(m_root);
                }

                break;
            case SceneDelta::Kind::Overlay:
                m_overlay = entry.node;

                if (m_overlay != NoNode) {
                    ensure(m_overlay);
                }

                break;
            case SceneDelta::Kind::Properties: {
                NodeProperties& properties = ensure(entry.node).properties;
                const bool wasAnimated = properties.animation != nullptr;
                const bool wasMirror = properties.mirror.node != NoNode;
                properties = delta.properties(entry);
                m_mirrors += properties.mirror.node != NoNode ? 1 : 0;
                m_mirrors -= wasMirror ? 1 : 0;

                if (!wasAnimated && properties.animation != nullptr) {
                    m_animated.push_back(entry.node);
                }

                break;
            }
            case SceneDelta::Kind::Paint:
                std::swap(ensure(entry.node).paint, delta.paint(entry));
                break;
            case SceneDelta::Kind::Children: {
                const auto children = delta.children(entry);
                ensure(entry.node).children.assign(children.begin(), children.end());
                break;
            }
            case SceneDelta::Kind::Destroy:
                if (entry.node < m_nodes.size() && m_nodes[entry.node].alive) {
                    Node& node = m_nodes[entry.node];
                    node.alive = false;
                    // The fonts and the memory of the lists go now; the slot is reused by the next node of the id.
                    node.paint.clear();
                    node.children.clear();
                    node.properties.animation.reset();

                    if (node.properties.mirror.node != NoNode) {
                        node.properties.mirror = {};
                        --m_mirrors;
                    }

                    --m_alive;
                }

                if (m_root == entry.node) {
                    m_root = NoNode;
                }

                if (m_overlay == entry.node) {
                    m_overlay = NoNode;
                }

                break;
        }
    }

    // The nodes whose animations went (or that were destroyed).
    std::erase_if(m_animated, [this](NodeId id) {
        return id >= m_nodes.size() || !m_nodes[id].alive || m_nodes[id].properties.animation == nullptr;
    });
}

bool SceneGraph::animatingAt(double time) const
{
    for (const NodeId id : m_animated) {
        for (const ChannelAnimation& channel : m_nodes[id].properties.animation->channels) {
            if (!channel.endedAt(time)) {
                return true;
            }
        }
    }

    return false;
}

void SceneGraph::clear()
{
    m_nodes.clear();
    m_animated.clear();
    m_root = NoNode;
    m_overlay = NoNode;
    m_alive = 0;
    m_mirrors = 0;
}

void SceneGraph::render(RenderList& list, double time, const GraphLookup* graphs) const
{
    list.clear();

    if (node(m_root) != nullptr) {
        renderNode(list, m_root, 1, 0, time, graphs);
    }

    if (node(m_overlay) != nullptr) {
        renderNode(list, m_overlay, 1, 0, time, graphs);
    }
}

void SceneGraph::renderContent(RenderList& list, const Node& node, float opacity, std::size_t depth, double time) const
{
    if (!node.paint.empty()) {
        list.append(node.paint, opacity);
    }

    for (const NodeId child : node.children) {
        if (child != node.properties.mask || node.properties.layer == nullptr) {
            renderNode(list, child, opacity, depth + 1, time, nullptr, false, true);
        }
    }
}

void SceneGraph::renderNode(RenderList& list,
                            NodeId id,
                            float opacity,
                            std::size_t depth,
                            double time,
                            const GraphLookup* graphs,
                            bool asMask,
                            bool inMirror) const
{
    const Node* node = this->node(id);

    if (node == nullptr || depth > MaximumDepth) {
        return;
    }

    const NodeProperties& properties = node->properties;
    const bool animated = properties.animation != nullptr;
    opacity *= animated ? properties.opacityAt(time) : properties.opacity;

    if ((!properties.visible && !asMask) || !(opacity > 0)) {
        return;
    }

    const Transform transform = animated ? properties.transformAt(time) : properties.transform;
    const bool transformed = !transform.isIdentity();

    if (transformed) {
        list.pushTransform(transform);
    }

    // U05: a layer takes the opacity; what is in it is drawn as it is.
    const bool layered = properties.layer != nullptr;

    if (layered) {
        list.pushLayer({properties.clipRect, opacity, *properties.layer});
        opacity = 1;
    }

    const NodeId mask = layered ? properties.mask : NoNode;

    if (!node->paint.empty()) {
        list.append(node->paint, opacity);
    }

    // U26: the content of the node it shows.
    if (properties.mirror.node != NoNode && !inMirror) {
        const SceneGraph* graph = this;

        if (properties.mirror.window != 0 && graphs != nullptr && *graphs) {
            graph = (*graphs)(properties.mirror.window);
        }

        if (graph != nullptr) {
            if (const Node* shown = graph->node(properties.mirror.node); shown != nullptr) {
                graph->renderContent(list, *shown, opacity, depth + 1, time);
            }
        }
    }

    if (!node->children.empty() && !(properties.clip && properties.clipRect.empty())) {
        if (properties.clip) {
            list.pushClip(properties.clipRect, properties.clipRadii);
        }

        for (const NodeId child : node->children) {
            if (child != mask || mask == NoNode) {
                renderNode(list, child, opacity, depth + 1, time, graphs, false, inMirror);
            }
        }

        if (properties.clip) {
            list.popClip();
        }
    }

    if (layered) {
        if (mask != NoNode && std::find(node->children.begin(), node->children.end(), mask) != node->children.end()) {
            list.pushMask();
            renderNode(list, mask, 1, depth + 1, time, graphs, true, inMirror);
            list.popMask();
        }

        list.popLayer();
    }

    if (transformed) {
        list.popTransform();
    }
}

} // namespace ikizama::gui
