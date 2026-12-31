#pragma once

// U07: the items of a window on the VM thread (docs/items.md). A scene has a root item that fills the window (QML's
// contentItem): the application adds its items under it. The scene knows which items changed since the last frame;
// update() lays them out (U08: polish and arrange, docs/layout.md) and writes the changes into the delta of the frame,
// which the render thread applies to its copy of the nodes (render/scenegraph.h). One scene per window.
//
// U09: the input of the window goes through the router of the scene (input(), items/inputrouter.h); the animations of
// the items run at the start of each frame (advance()); the overlay is a second tree over the items, for the tools.
//
// U13: the bindings of the reactive graph (reactive/graph.h) are evaluated before the layout, and again between its
// rounds while the layout makes them dirty (a binding that follows a size given by a layout).
#include "items/inputrouter.h"
#include "items/item.h"
#include "render/scenegraph.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace ikizama::gui {

class FontCollection;
class MenuBar;
class PopupBase;
class PopupItem;
class ReactiveGraph;
class SceneHost;

class Scene
{
public:
    // The fonts of the Text items (not owned; nullptr: texts are not laid out). U24: the counter of the references of the
    // items (Item::reference()), shared by the windows of an application, so that a reference names one item; by default its
    // own.
    explicit Scene(FontCollection* fonts = nullptr, std::shared_ptr<std::uint64_t> references = nullptr);
    ~Scene();

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    // The item that fills the window.
    [[nodiscard]] Item& root()
    {
        return *m_root;
    }
    [[nodiscard]] const std::shared_ptr<Item>& rootItem() const
    {
        return m_root;
    }
    // U31: closes the popups open, the last one opened first.
    void closePopups();
    // U31: the items of the window are made again (the hot reload): the popups open close, the root and the items under it
    // leave the scene, and a new root takes its place (sent with the next delta, as the first one). The overlay stays.
    void resetRoot();
    // The size of the window (logical units): the size of the root.
    void setSize(Size size);
    [[nodiscard]] Size size() const
    {
        return m_size;
    }
    [[nodiscard]] FontCollection* fonts() const
    {
        return m_fonts;
    }
    // U13: the reactive graph of the items (not owned; nullptr: none), updated by updateLayout().
    void setGraph(ReactiveGraph* graph)
    {
        m_graph = graph;
    }
    [[nodiscard]] ReactiveGraph* graph() const
    {
        return m_graph;
    }
    // U23: some bindings wait for the next round of the layout.
    [[nodiscard]] bool hasPendingBindings() const;

    // U22: the clipboard, the timers and the conventions of the platform (items/scenehost.h; not owned); without one set,
    // those of the tests.
    void setHost(SceneHost* host)
    {
        m_host = host;
    }
    [[nodiscard]] SceneHost& host();

    // Called at the first change after an update() (the window asks for a frame).
    void setOnChange(std::function<void()> onChange)
    {
        m_onChange = std::move(onChange);
    }
    [[nodiscard]] bool hasChanges() const
    {
        return m_changed;
    }
    // Lays out the items (updateLayout()) and appends to the delta the changes since the last update(): the nodes
    // destroyed, the root the first time, then the properties, paint and children of each changed item.
    void update(SceneDelta& delta)
    {
        prepare();
        write(delta);
    }
    // U24: the two parts of update(): the layout, with the hover and the popups that follow it (code of the program may
    // run); then the changes written, which runs nothing.
    void prepare();
    void write(SceneDelta& delta);
    // U08: the layout pass: polishes the items that asked for it (they measure themselves), then arranges those that
    // asked for it, parents before children, in rounds until nothing is left (what an arrangement changes is
    // measured and arranged in the next round). Run by update(); the program calls it to read the geometry of a
    // layout it just changed.
    void updateLayout();
    // The problems of the layout (an anchor loop, a layout that does not settle), for the log of the application.
    void setOnWarning(std::function<void(std::string_view)> onWarning)
    {
        m_onWarning = std::move(onWarning);
    }
    void warn(std::string_view message) const;

    // The items in the scene.
    [[nodiscard]] std::size_t itemCount() const
    {
        return m_items;
    }
    // The item of a reference of the textual tree, nullptr when none is in the scene.
    [[nodiscard]] Item* findReference(std::uint64_t reference) const;

    // U09: the input of the window, its focus and its picking.
    [[nodiscard]] InputRouter& input()
    {
        return m_input;
    }
    [[nodiscard]] const InputRouter& input() const
    {
        return m_input;
    }
    // DU15: the overlay of the window, a tree of its own drawn over the items, the size of the window: where the tools
    // draw (the selection of the visual editor, the annotations of U12b). Not in the textual tree, never hit by the
    // input nor by the picking.
    [[nodiscard]] Item& overlay();
    // The animations: the items that asked (Item::requestAnimation()) animate at the time (seconds, the clock of the
    // frames), before the frame is laid out.
    void advance(double seconds);
    [[nodiscard]] bool hasAnimations() const;
    // U12: the items that asked to animate at the next frame.
    [[nodiscard]] std::vector<Item*> animatingItems() const;
    // U12: the item fills a box of its own (not its children's), whatever its visibility: it hides the items under it
    // from the eye.
    [[nodiscard]] static bool paintsFill(const Item& item);
    // U28: what the item draws, in its units (its paint, polished first): the colors under a text for the check of the
    // contrast.
    static void paintItem(const Item& item, RenderList& list);
    // U24: the popups (items/popup.h) whose items are in this scene and are open, in the order they opened. They are
    // placed at the end of each layout.
    void addPopup(PopupBase& popup);
    void removePopup(PopupBase& popup);
    [[nodiscard]] const std::vector<PopupBase*>& popups() const
    {
        return m_popups;
    }
    // U26: the window whose scene graph has the nodes of this scene (the render thread finds them by it: NodeMirror); 0
    // when the scene has no window (the tests of the items).
    void setWindow(std::uint32_t window)
    {
        m_window = window;
    }

    [[nodiscard]] std::uint32_t window() const
    {
        return m_window;
    }

    // Of the window of a popup: the popup; nullptr for a window of the application.
    void setOwner(PopupBase* owner)
    {
        m_owner = owner;
    }
    [[nodiscard]] PopupBase* owner() const
    {
        return m_owner;
    }
    // The window of the popup that has the keys (the last one open that takes the focus, when it has a window of its own).
    [[nodiscard]] Scene* keyScene() const;
    // What the focus stays inside of: the content of the last popup that takes it in this window; nullptr: the whole window.
    [[nodiscard]] Item* focusBounds() const;
    // The item is under an overlay: it cannot be used.
    [[nodiscard]] bool isBlocked(const Item& item) const;
    // A press at the point: closes the popups it is outside of. A key or a press: the tooltips go.
    void pressedAt(Point position);
    void inputReceived();
    // Escape, which nothing took: closes the last popup that it closes; false when there is none.
    bool escape();
    // The window is not the active one any more: its popups (not the overlays) close.
    void deactivated();
    // U25: the bars of the menus in the scene (items/menu.h), which follow the menus at each frame.
    void addMenuBar(MenuBar& bar);
    void removeMenuBar(MenuBar& bar);
    [[nodiscard]] const std::vector<MenuBar*>& menuBars() const
    {
        return m_menuBars;
    }
    // The tooltips, told when the hover or the focus changes.
    void watchHover(PopupItem& popup);
    void unwatchHover(PopupItem& popup);
    void hoverChanged();
    // The scene goes: the items leave it only to forget it.
    [[nodiscard]] bool destroying() const
    {
        return m_destroying;
    }

    // The time of the last frame (advance()).
    [[nodiscard]] double time() const
    {
        return m_time;
    }

private:
    friend class Item;

    void enter(Item& item);
    void leave(Item& item);
    void markDirty(Item& item);
    void schedulePolish(Item& item);
    void unschedulePolish(Item& item);
    void scheduleArrange(Item& item);
    // U23: the items to populate (Item::requestPopulate()).
    void schedulePopulate(Item& item);
    void runPopulate();
    void runPolish();
    // U24: true when a popup moved or closed: the layout runs again.
    bool placePopups();
    void changed();
    void scheduleAnimation(Item& item);
    [[nodiscard]] bool inOverlay(const Item& item) const;

    FontCollection* m_fonts;
    ReactiveGraph* m_graph = nullptr;
    SceneHost* m_host = nullptr;
    std::uint32_t m_window = 0;
    std::unique_ptr<SceneHost> m_ownHost;
    InputRouter m_input;
    std::shared_ptr<Item> m_root;
    std::shared_ptr<Item> m_overlay;
    double m_time = 0;
    bool m_overlaySent = false;
    bool m_destroying = false;
    std::vector<Item*> m_animations;
    std::vector<Item*> m_animating;
    Size m_size;
    std::function<void()> m_onChange;
    std::function<void(std::string_view)> m_onWarning;
    bool m_changed = false;
    bool m_rootSent = false;
    // Raw pointers: an item leaving the scene empties its slot.
    std::vector<Item*> m_dirty;
    std::vector<Item*> m_polish;
    std::vector<Item*> m_arrange;
    std::vector<std::weak_ptr<Item>> m_populate;
    // U24.
    std::vector<PopupBase*> m_popups;
    std::vector<PopupItem*> m_tooltips;
    std::vector<MenuBar*> m_menuBars;
    PopupBase* m_owner = nullptr;
    // Scratch for the arrangements of a round, by depth.
    std::vector<std::pair<std::size_t, Item*>> m_round;
    // The nodes destroyed since the last update (their Destroy not sent yet) and the ids free to reuse (sent).
    std::vector<NodeId> m_released;
    std::vector<NodeId> m_free;
    NodeId m_nextNode = 1;
    // The last one given.
    std::shared_ptr<std::uint64_t> m_references;
    std::size_t m_items = 0;
    // Scratch for the children of a node, sorted by z.
    std::vector<Item*> m_sorted;
    std::vector<NodeId> m_childNodes;
};

} // namespace ikizama::gui
