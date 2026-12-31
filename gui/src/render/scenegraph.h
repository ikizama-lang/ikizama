#pragma once

// U07: the scene graph of a window (docs/items.md). The VM thread keeps the items (items/item.h); each item is a node
// of the scene graph, and each frame the scene of a window (items/scene.h) writes into a SceneDelta only what changed
// since the frame before: the nodes made or destroyed, the properties of a node (its transform, opacity, visibility
// and clip), its paint (a RenderList in its local units, drawn under its children) and the order of its children. The
// render thread keeps its own copy of the nodes, a SceneGraph, applies the deltas to it and flattens it into the
// RenderList of the window when something changed (DU5: the VM thread never waits for the drawing, the render thread
// never reads an item).
//
// A delta is a list of operations applied in order: two deltas one after the other are the delta of the two (append()),
// which is how a frame the render thread did not take is never lost (FrameExchange::publish()).
#include "reactive/easing.h"
#include "render/geometry.h"
#include "render/renderlist.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace ikizama::gui {

// The node of an item in the scene graph of its window; 0 is no node. Ids are reused after their node is destroyed.
using NodeId = std::uint32_t;
inline constexpr NodeId NoNode = 0;

// U15: the parts of a node that the render thread animates by itself (DU5): its opacity and the parts of its transform.
enum class NodeChannel : std::uint8_t {
    Opacity,
    X,
    Y,
    Scale,
    Rotation,
};

// U15: an animation of a part of a node that the render thread runs (docs/animations.md, "On the render thread"): from a
// value to another along a curve, from a time of the clock of the frames (seconds, FrameTime::seconds), its loops one
// after the other.
struct ChannelAnimation
{
    NodeChannel channel = NodeChannel::Opacity;
    float from = 0;
    float to = 0;
    Easing easing;
    // When its first loop started, and how long a loop lasts.
    double start = 0;
    double duration = 0;
    // How many loops; -1: forever.
    int loops = 1;

    // The value at a time (the one of the end after it).
    [[nodiscard]] float valueAt(double time) const;
    // It has ended at the time (never when it loops forever).
    [[nodiscard]] bool endedAt(double time) const;

    friend bool operator==(const ChannelAnimation&, const ChannelAnimation&) = default;
};

// U15: what the transform of an item is made of: its position, then its scale and rotation (degrees) around its origin.
struct TransformParts
{
    float x = 0;
    float y = 0;
    float scale = 1;
    float rotation = 0;
    Point origin;

    [[nodiscard]] Transform transform() const;

    friend bool operator==(const TransformParts&, const TransformParts&) = default;
};

// U15: the animations of a node run by the render thread, with the parts its transform is made of.
struct NodeAnimation
{
    std::vector<ChannelAnimation> channels;
    TransformParts parts;
    float opacity = 1;

    friend bool operator==(const NodeAnimation&, const NodeAnimation&) = default;
};

// U26: a node that shows the content of another one (the image of an item being dragged): its paint and its children,
// in the units of that node, under the transform of this one. The other node may be in the graph of another window (a
// drag between windows): `window` names it, 0 is this graph.
struct NodeMirror
{
    std::uint32_t window = 0;
    NodeId node = NoNode;

    friend bool operator==(const NodeMirror&, const NodeMirror&) = default;
};

struct NodeProperties
{
    // From the local units of the node to those of its parent.
    Transform transform;
    // Multiplies the alpha of the paint of the node and of its children (no group opacity: overlapping children show
    // through each other; a layer of U05 gives it).
    float opacity = 1;
    // A node that is not visible is not drawn, nor are its children.
    bool visible = true;
    // The children are drawn only inside the rectangle, rounded by the radii (local units); the paint of the node is
    // not clipped (its shadow, as CSS's overflow: hidden).
    bool clip = false;
    Rect clipRect;
    CornerRadii clipRadii;
    // U05: the node and its children are drawn into a layer (render/renderlist.h) the size of clipRect, with these
    // effects and the opacity of the node (group opacity); nullptr: none.
    std::shared_ptr<const LayerEffect> layer;
    // U05: with a layer, a child of the node that is its mask (drawn only as the mask, whether it is visible or not).
    NodeId mask = 0;
    // U15: the parts of the node animated by the render thread (they replace the transform and the opacity); nullptr: none.
    std::shared_ptr<const NodeAnimation> animation;
    // U26: what it shows of another node, after its paint and before its children.
    NodeMirror mirror;

    // The transform and the opacity at a time of the clock of the frames.
    [[nodiscard]] Transform transformAt(double time) const;
    [[nodiscard]] float opacityAt(double time) const;

    friend bool operator==(const NodeProperties&, const NodeProperties&) = default;
};

class SceneDelta
{
public:
    enum class Kind : std::uint8_t {
        // The root node of the window (NoNode: nothing is drawn).
        Root,
        // U09: the root of the overlay of the window, drawn over the root (DU15).
        Overlay,
        Properties,
        Paint,
        Children,
        Destroy,
    };
    struct Entry
    {
        Kind kind;
        NodeId node;
        // Properties: in properties(); Paint: in paints(); Children: the first in children().
        std::uint32_t index = 0;
        // Children: how many.
        std::uint32_t count = 0;
    };

    // Empties the delta, keeping its memory (the render lists of the paints too).
    void clear();
    [[nodiscard]] bool empty() const
    {
        return m_entries.empty();
    }

    void setRoot(NodeId node);
    void setOverlay(NodeId node);
    void setProperties(NodeId node, const NodeProperties& properties);
    // The paint of the node, an empty list to fill.
    [[nodiscard]] RenderList& paint(NodeId node);
    // The children of the node in the order of drawing.
    void setChildren(NodeId node, std::span<const NodeId> children);
    void destroy(NodeId node);
    // The operations of the other delta after these ones.
    void append(const SceneDelta& other);

    [[nodiscard]] std::span<const Entry> entries() const
    {
        return m_entries;
    }
    [[nodiscard]] const NodeProperties& properties(const Entry& entry) const
    {
        return m_properties[entry.index];
    }
    [[nodiscard]] RenderList& paint(const Entry& entry)
    {
        return m_paints[entry.index];
    }
    [[nodiscard]] const RenderList& paint(const Entry& entry) const
    {
        return m_paints[entry.index];
    }
    [[nodiscard]] std::span<const NodeId> children(const Entry& entry) const
    {
        return std::span<const NodeId>(m_children).subspan(entry.index, entry.count);
    }
    // The nodes the delta touches (made, changed or destroyed), each once.
    [[nodiscard]] std::size_t nodesTouched() const;

private:
    std::vector<Entry> m_entries;
    std::vector<NodeProperties> m_properties;
    // The first m_paintCount are in use; the others keep their memory for the next frames.
    std::vector<RenderList> m_paints;
    std::size_t m_paintCount = 0;
    std::vector<NodeId> m_children;
};

class SceneGraph
{
public:
    struct Node
    {
        bool alive = false;
        NodeProperties properties;
        RenderList paint;
        std::vector<NodeId> children;
    };

    // Applies the operations of the delta. The paints are moved out of it (the delta gets the old ones, which it
    // empties when it is filled again): apply a delta once.
    void apply(SceneDelta& delta);
    // U26: the graph of another window, for the nodes that show a node of it (NodeMirror); nullptr when it has none.
    using GraphLookup = std::function<const SceneGraph*(std::uint32_t window)>;

    // Empties the list and draws the nodes into it, from the root (logical units of the window); U15: the animations of
    // the nodes at the time (seconds of the clock of the frames); U26: the graphs of the other windows.
    void render(RenderList& list, double time = 0, const GraphLookup* graphs = nullptr) const;
    // U26: some node shows another one: what it shows may change without a delta of this graph.
    [[nodiscard]] bool hasMirrors() const
    {
        return m_mirrors > 0;
    }
    // U15: a node has an animation that has not ended at the time: the window is drawn again at the next frame.
    [[nodiscard]] bool animatingAt(double time) const;
    [[nodiscard]] bool hasAnimations() const
    {
        return !m_animated.empty();
    }
    // Forgets every node.
    void clear();

    [[nodiscard]] NodeId root() const
    {
        return m_root;
    }
    [[nodiscard]] NodeId overlay() const
    {
        return m_overlay;
    }
    // The node, nullptr when it is not alive.
    [[nodiscard]] const Node* node(NodeId id) const;
    [[nodiscard]] std::size_t nodeCount() const
    {
        return m_alive;
    }

private:
    Node& ensure(NodeId id);
    // asMask: the mask of a layer, drawn even when it is not visible. U26: inMirror, the content of a node shown by
    // another (its own mirrors are not followed).
    void renderNode(RenderList& list,
                    NodeId id,
                    float opacity,
                    std::size_t depth,
                    double time,
                    const GraphLookup* graphs,
                    bool asMask = false,
                    bool inMirror = false) const;
    // U26: the paint and the children of the node, without its own properties.
    void renderContent(RenderList& list, const Node& node, float opacity, std::size_t depth, double time) const;

    std::vector<Node> m_nodes;
    // U15: the nodes with animations.
    std::vector<NodeId> m_animated;
    NodeId m_root = NoNode;
    NodeId m_overlay = NoNode;
    std::size_t m_alive = 0;
    // U26: the nodes alive with a mirror.
    std::size_t m_mirrors = 0;
};

} // namespace ikizama::gui
