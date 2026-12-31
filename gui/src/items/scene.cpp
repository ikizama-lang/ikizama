#include "items/scene.h"

#include "items/drag.h"
#include "items/menu.h"
#include "items/popup.h"
#include "items/scenehost.h"
#include "reactive/graph.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace ikizama::gui {

Scene::Scene(FontCollection* fonts, std::shared_ptr<std::uint64_t> references)
    : m_fonts(fonts)
    , m_input(*this)
    , m_root(std::make_shared<Item>())
    , m_references(references != nullptr ? std::move(references) : std::make_shared<std::uint64_t>(0))
{
    enter(*m_root);
}

SceneHost& Scene::host()
{
    if (m_host != nullptr) {
        return *m_host;
    }

    if (!m_ownHost) {
        m_ownHost = std::make_unique<SceneHost>();
    }

    return *m_ownHost;
}

Item& Scene::overlay()
{
    // Made when a tool first asks: a scene without one sends no node for it.
    if (!m_overlay) {
        m_overlay = std::make_shared<Item>();
        m_overlay->setSize(m_size);
        enter(*m_overlay);
    }

    return *m_overlay;
}

Scene::~Scene()
{
    // U26: a drag over it, or from it, forgets it.
    SceneHost* host = m_host != nullptr ? m_host : m_ownHost.get();

    if (host != nullptr) {
        if (DragSession* session = host->existingDragSession(); session != nullptr) {
            session->sceneLeaving(*this);
        }
    }

    m_onChange = nullptr;
    // The items are not told what the router held of them.
    m_destroying = true;

    if (m_overlay) {
        leave(*m_overlay);
    }

    leave(*m_root);
}

void Scene::closePopups()
{
    // A submenu before its menu.
    while (!m_popups.empty()) {
        PopupBase* popup = m_popups.back();
        popup->setOpened(false);

        if (!m_popups.empty() && m_popups.back() == popup) {
            m_popups.pop_back();
        }
    }
}

void Scene::resetRoot()
{
    closePopups();
    const std::shared_ptr<Item> old = std::exchange(m_root, std::make_shared<Item>());
    m_root->setSize(m_size);
    enter(*m_root);
    m_rootSent = false;
    leave(*old);
}

void Scene::setSize(Size size)
{
    m_size = size;
    m_root->setSize(size);

    if (m_overlay) {
        m_overlay->setSize(size);
    }
}

bool Scene::inOverlay(const Item& item) const
{
    const Item* top = &item;

    while (top->m_parent != nullptr) {
        top = top->m_parent;
    }

    return m_overlay != nullptr && top == m_overlay.get();
}

void Scene::scheduleAnimation(Item& item)
{
    if (item.m_animationIndex == -1) {
        item.m_animationIndex = std::int32_t(m_animations.size());
        m_animations.push_back(&item);
    }

    changed();
}

void Scene::advance(double seconds)
{
    m_time = seconds;
    m_animating.swap(m_animations);
    m_animations.clear();

    // Below -1: in the list being animated (an item that leaves meanwhile empties its slot there).
    for (std::size_t index = 0; index < m_animating.size(); ++index) {
        if (m_animating[index] != nullptr) {
            m_animating[index]->m_animationIndex = std::int32_t(-2 - std::int32_t(index));
        }
    }

    for (std::size_t index = 0; index < m_animating.size(); ++index) {
        Item* item = m_animating[index];

        if (item == nullptr) {
            continue;
        }

        item->m_animationIndex = -1;
        item->m_animationRequested = false;
        // Kept alive while it animates.
        const std::shared_ptr<Item> keep = item->shared_from_this();
        item->animate(seconds);
    }

    m_animating.clear();
}

bool Scene::hasAnimations() const
{
    return std::any_of(m_animations.begin(), m_animations.end(), [](const Item* item) { return item != nullptr; });
}

std::vector<Item*> Scene::animatingItems() const
{
    std::vector<Item*> items;
    std::copy_if(m_animations.begin(), m_animations.end(), std::back_inserter(items), [](const Item* item) {
        return item != nullptr;
    });
    return items;
}

void Scene::paintItem(const Item& item, RenderList& list)
{
    item.ensurePolished();
    item.paint(list);
}

bool Scene::paintsFill(const Item& item)
{
    item.ensurePolished();
    RenderList list;
    item.paint(list);
    return std::any_of(list.boxes().begin(), list.boxes().end(), [](const Box& box) {
        return box.fill.alpha > 0 || box.gradient != NoGradient;
    });
}

void Scene::changed()
{
    if (!m_changed) {
        m_changed = true;

        if (m_onChange) {
            m_onChange();
        }
    }
}

void Scene::enter(Item& item)
{
    item.m_scene = this;

    if (!m_free.empty()) {
        item.m_node = m_free.back();
        m_free.pop_back();
    }
    else {
        item.m_node = m_nextNode++;
    }

    // The items of the overlay have no reference and are not counted: they are not in the textual tree.
    if (!inOverlay(item)) {
        item.m_reference = ++*m_references;
        ++m_items;
    }

    // A new node: everything is sent.
    item.m_dirty = Item::DirtyAll;
    item.m_dirtyIndex = -1;
    markDirty(item);
    item.m_polishIndex = -1;

    if (item.m_polishRequested) {
        schedulePolish(item);
    }

    item.m_arrangeIndex = -1;

    if (item.m_arrangeRequested) {
        scheduleArrange(item);
    }

    if (item.m_populateRequested) {
        schedulePopulate(item);
    }

    item.m_animationIndex = -1;

    if (item.m_animationRequested) {
        scheduleAnimation(item);
    }

    for (const auto& child : item.m_children) {
        enter(*child);
    }

    item.propertyChanged(ItemProperties::shown);
    item.sceneChanged();
}

void Scene::leave(Item& item)
{
    for (const auto& child : item.m_children) {
        leave(*child);
    }

    if (!m_destroying) {
        m_input.itemLeaving(item);
    }

    if (item.m_hovered) {
        item.m_hovered = false;
        item.propertyChanged(ItemProperties::hovered);
    }

    if (item.m_animationIndex >= 0) {
        m_animations[std::size_t(item.m_animationIndex)] = nullptr;
    }
    else if (item.m_animationIndex <= -2) {
        m_animating[std::size_t(-2 - item.m_animationIndex)] = nullptr;
    }

    item.m_animationIndex = -1;
    m_released.push_back(item.m_node);
    item.m_node = NoNode;

    if (item.m_dirtyIndex >= 0) {
        m_dirty[std::size_t(item.m_dirtyIndex)] = nullptr;
        item.m_dirtyIndex = -1;
    }

    if (item.m_polishIndex >= 0) {
        m_polish[std::size_t(item.m_polishIndex)] = nullptr;
        item.m_polishIndex = -1;
    }

    if (item.m_arrangeIndex >= 0) {
        m_arrange[std::size_t(item.m_arrangeIndex)] = nullptr;
    }
    else if (item.m_arrangeIndex <= -2) {
        // In the round being arranged.
        m_round[std::size_t(-2 - item.m_arrangeIndex)].second = nullptr;
    }

    item.m_arrangeIndex = -1;
    item.m_dirty = 0;
    item.m_scene = nullptr;

    if (item.m_reference != 0) {
        item.m_reference = 0;
        --m_items;
    }

    changed();
    item.propertyChanged(ItemProperties::shown);
    item.sceneChanged();
}

void Scene::markDirty(Item& item)
{
    if (item.m_dirtyIndex < 0) {
        item.m_dirtyIndex = std::int32_t(m_dirty.size());
        m_dirty.push_back(&item);
    }

    changed();
}

void Scene::schedulePolish(Item& item)
{
    if (item.m_polishIndex < 0) {
        item.m_polishIndex = std::int32_t(m_polish.size());
        m_polish.push_back(&item);
    }

    changed();
}

void Scene::unschedulePolish(Item& item)
{
    if (item.m_polishIndex >= 0) {
        m_polish[std::size_t(item.m_polishIndex)] = nullptr;
        item.m_polishIndex = -1;
    }
}

void Scene::scheduleArrange(Item& item)
{
    // -1: not pending (an index below it: pending in the round being arranged).
    if (item.m_arrangeIndex == -1) {
        item.m_arrangeIndex = std::int32_t(m_arrange.size());
        m_arrange.push_back(&item);
    }

    changed();
}

void Scene::schedulePopulate(Item& item)
{
    m_populate.push_back(item.weak_from_this());
    changed();
}

void Scene::runPopulate()
{
    // Out of the list first: what is made may ask for more, or read a geometry (the layout runs inside).
    std::vector<std::weak_ptr<Item>> items;
    items.swap(m_populate);

    for (const auto& weak : items) {
        const auto item = weak.lock();

        if (item != nullptr && item->m_scene == this && item->m_populateRequested) {
            item->m_populateRequested = false;
            item->populate();
        }
    }
}

void Scene::warn(std::string_view message) const
{
    if (m_onWarning) {
        m_onWarning(message);
    }
}

void Scene::runPolish()
{
    // The polish can ask for more (an item whose size changed): the list grows while it is walked.
    for (std::size_t index = 0; index < m_polish.size(); ++index) {
        Item* item = m_polish[index];

        if (item != nullptr) {
            item->m_polishIndex = -1;
            item->ensurePolished();
        }
    }

    m_polish.clear();
}

bool Scene::hasPendingBindings() const
{
    return m_graph != nullptr && m_graph->hasPendingBindings();
}

void Scene::updateLayout()
{
    // A tree of nested layouts settles in about one round per level; a layout whose children's heights follow their
    // widths (wrapped texts) in one or two more. More than this is a layout that never settles (sizes feeding back).
    constexpr int MaximumRounds = 1000;
    // U24: a popup whose size follows its place settles in two or three.
    constexpr int MaximumPlacements = 16;
    int placements = 0;
    int rounds = 0;
    // U13: the bindings first (they set sizes and positions), and again when the layout made some dirty; not from
    // inside an update of the graph (a binding that reads a geometry).
    const bool bindings = m_graph != nullptr && !m_graph->isUpdating();
    // U23: nor is anything made there: its bindings would wait, and it would be laid out without them.
    const bool populates = m_graph == nullptr || bindings;

    for (;;) {
        if (bindings) {
            m_graph->updateBindings();
        }

        runPolish();

        // U23: the rows that came into sight in the last round.
        if (populates && !m_populate.empty()) {
            runPopulate();
            runPolish();
        }

        const bool pending = (bindings && m_graph->hasPendingBindings()) || (populates && !m_populate.empty());

        if (m_arrange.empty() && !pending) {
            // U24: next to their items, where they are now.
            if (m_popups.empty() || ++placements > MaximumPlacements || !placePopups()) {
                break;
            }

            continue;
        }

        if (++rounds > MaximumRounds) {
            warn("the layout did not settle: sizes that depend on each other in a loop");

            for (Item* item : m_arrange) {
                if (item != nullptr) {
                    item->m_arrangeIndex = -1;
                    item->m_arrangeRequested = false;
                }
            }

            m_arrange.clear();
            break;
        }

        if (m_arrange.empty()) {
            continue;
        }

        // The round: the items that asked, parents first. What they ask for goes into the next round.
        m_round.clear();

        for (Item* item : m_arrange) {
            if (item == nullptr) {
                continue;
            }

            std::size_t depth = 0;

            for (const Item* parent = item->m_parent; parent != nullptr; parent = parent->m_parent) {
                ++depth;
            }

            m_round.emplace_back(depth, item);
        }

        std::stable_sort(
            m_round.begin(), m_round.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        m_arrange.clear();

        for (std::size_t index = 0; index < m_round.size(); ++index) {
            m_round[index].second->m_arrangeIndex = std::int32_t(-2 - std::int32_t(index));
        }

        for (std::size_t index = 0; index < m_round.size(); ++index) {
            Item* item = m_round[index].second;

            if (item == nullptr) {
                // It left the scene in this round.
                continue;
            }

            item->m_arrangeIndex = -1;
            item->m_arrangeRequested = false;
            item->m_arranging = true;
            item->ensurePolished();
            item->arrange();
            item->m_arranging = false;
        }
    }
}

// U24: the popups.

SceneHost::SceneHost() = default;

SceneHost::~SceneHost() = default;

DragSession& SceneHost::dragSession()
{
    if (!m_dragSession) {
        m_dragSession = std::make_unique<DragSession>(*this);
    }

    return *m_dragSession;
}

Rect SceneHost::screenArea(const Scene& scene) const
{
    return {0, 0, scene.size().width, scene.size().height};
}

bool ClipboardState::hasFormat(std::string_view format) const
{
    if (MimeData::isText(format)) {
        return std::any_of(
            m_formats.begin(), m_formats.end(), [](const std::string& f) { return MimeData::isText(f); });
    }

    return std::find(m_formats.begin(), m_formats.end(), format) != m_formats.end();
}

void ClipboardState::setFormats(std::vector<std::string> formats)
{
    if (formats != m_formats) {
        m_formats = std::move(formats);
        propertyChanged(formatsKey);
    }
}

std::uint64_t SceneHost::offerDropData(MimeData data)
{
    const std::uint64_t id = m_nextDrop++;
    m_drops.emplace_back(id, std::move(data));
    return id;
}

std::optional<MimeData> SceneHost::takeDropData(std::uint64_t id)
{
    const auto found =
        std::find_if(m_drops.begin(), m_drops.end(), [id](const auto& entry) { return entry.first == id; });
    if (found == m_drops.end()) {
        return std::nullopt;
    }

    MimeData data = std::move(found->second);
    m_drops.erase(found);
    return data;
}

void SceneHost::setClipboardText(ClipboardKind kind, std::string text)
{
    MimeData data;

    if (!text.empty()) {
        data.setText(std::move(text));
    }

    setClipboardData(kind, std::move(data));
}

void SceneHost::requestClipboardText(ClipboardKind kind, std::function<void(const std::string&)> function)
{
    requestClipboardData(kind, {std::string(formats::Text)}, [function = std::move(function)](const MimeData& data) {
        function(data.text().value_or(""));
    });
}

void SceneHost::setClipboardData(ClipboardKind kind, MimeData data)
{
    if (kind == ClipboardKind::Primary) {
        MimeData text;

        if (auto value = data.text()) {
            text.setText(std::move(*value));
        }

        data = std::move(text);
    }

    clipboardState(kind).setFormats(data.formats());
    m_clipboards[std::size_t(kind)] = std::move(data);
}

void SceneHost::requestClipboardData(ClipboardKind kind,
                                     std::vector<std::string> formats,
                                     std::function<void(const MimeData&)> function)
{
    const MimeData& held = m_clipboards[std::size_t(kind)];

    if (formats.empty()) {
        function(held);
        return;
    }

    MimeData data;

    for (const std::string& format : formats) {
        if (const std::string* bytes = held.get(format)) {
            data.set(format, *bytes);
        }
    }

    function(data);
}

void Scene::addPopup(PopupBase& popup)
{
    removePopup(popup);
    m_popups.push_back(&popup);
    changed();
}

void Scene::removePopup(PopupBase& popup)
{
    std::erase(m_popups, &popup);
}

namespace {

// The popups held while their handlers run.
std::vector<std::shared_ptr<PopupBase>> held(const std::vector<PopupBase*>& popups)
{
    std::vector<std::shared_ptr<PopupBase>> result;
    result.reserve(popups.size());

    for (PopupBase* popup : popups) {
        result.push_back(std::static_pointer_cast<PopupBase>(popup->shared_from_this()));
    }

    return result;
}

} // namespace

bool Scene::placePopups()
{
    bool moved = false;

    for (const auto& popup : held(m_popups)) {
        if (std::find(m_popups.begin(), m_popups.end(), popup.get()) != m_popups.end()) {
            moved = popup->place() || moved;
        }
    }

    return moved;
}

Scene* Scene::keyScene() const
{
    for (auto popup = m_popups.rbegin(); popup != m_popups.rend(); ++popup) {
        if ((*popup)->takesFocus()) {
            return (*popup)->ownWindow();
        }
    }

    return nullptr;
}

Item* Scene::focusBounds() const
{
    for (auto popup = m_popups.rbegin(); popup != m_popups.rend(); ++popup) {
        if ((*popup)->takesFocus() && (*popup)->ownWindow() == nullptr) {
            return &(*popup)->content();
        }
    }

    return nullptr;
}

bool Scene::isBlocked(const Item& item) const
{
    for (auto popup = m_popups.rbegin(); popup != m_popups.rend(); ++popup) {
        const Item& content = (*popup)->content();

        if (&item == &content || content.isAncestorOf(item)) {
            return false;
        }

        if ((*popup)->isModal()) {
            return true;
        }
    }

    return false;
}

void Scene::pressedAt(Point position)
{
    inputReceived();

    if (m_owner != nullptr && m_owner->content().scene() == this &&
        !m_owner->content().contains(m_owner->content().mapFromScene(position))) {
        // On the shadow around the popup.
        m_owner->pressedOutside(position);
        return;
    }

    const auto open = held(m_popups);

    for (auto popup = open.rbegin(); popup != open.rend(); ++popup) {
        const Item& content = (*popup)->content();

        if (content.scene() == this && content.contains(content.mapFromScene(position))) {
            return;
        }

        if ((*popup)->isOpened()) {
            (*popup)->pressedOutside(position);
        }
    }
}

void Scene::inputReceived()
{
    if (m_tooltips.empty()) {
        return;
    }

    for (PopupItem* tooltip : std::vector<PopupItem*>(m_tooltips)) {
        if (std::find(m_tooltips.begin(), m_tooltips.end(), tooltip) != m_tooltips.end()) {
            tooltip->inputInWindow();
        }
    }
}

bool Scene::escape()
{
    const auto open = held(m_popups);

    for (auto popup = open.rbegin(); popup != open.rend(); ++popup) {
        if ((*popup)->closesOnEscape() && (*popup)->isOpened()) {
            (*popup)->dismiss();
            return true;
        }

        if ((*popup)->isModal()) {
            return true;
        }
    }

    if (m_owner != nullptr && m_owner->closesOnEscape()) {
        const auto keep = m_owner->shared_from_this();
        m_owner->dismiss();
        return true;
    }

    return false;
}

void Scene::deactivated()
{
    inputReceived();
    const auto open = held(m_popups);

    for (auto popup = open.rbegin(); popup != open.rend(); ++popup) {
        if (!(*popup)->isModal() && (*popup)->closesOnPressOutside() && (*popup)->isOpened()) {
            (*popup)->dismiss();
        }
    }
}

void Scene::watchHover(PopupItem& popup)
{
    m_tooltips.push_back(&popup);
}

void Scene::unwatchHover(PopupItem& popup)
{
    std::erase(m_tooltips, &popup);
}

void Scene::hoverChanged()
{
    if (m_tooltips.empty()) {
        return;
    }

    for (PopupItem* tooltip : std::vector<PopupItem*>(m_tooltips)) {
        if (std::find(m_tooltips.begin(), m_tooltips.end(), tooltip) != m_tooltips.end()) {
            tooltip->hoverChangedInWindow();
        }
    }
}

void Scene::prepare()
{
    updateLayout();
    // U09: the items under a still mouse may have moved; what their hover changes is laid out too.
    m_input.refreshHover();
    updateLayout();
    m_input.refreshTextInputArea();

    // U25: the bar of the system shows the menus as they are now.
    for (std::size_t index = 0; index < m_menuBars.size(); ++index) {
        m_menuBars[index]->refreshSystem();
    }
}

void Scene::addMenuBar(MenuBar& bar)
{
    if (std::find(m_menuBars.begin(), m_menuBars.end(), &bar) == m_menuBars.end()) {
        m_menuBars.push_back(&bar);
    }
}

void Scene::removeMenuBar(MenuBar& bar)
{
    std::erase(m_menuBars, &bar);
}

void Scene::write(SceneDelta& delta)
{
    for (const NodeId node : m_released) {
        delta.destroy(node);
    }

    m_free.insert(m_free.end(), m_released.begin(), m_released.end());
    m_released.clear();

    if (!m_rootSent) {
        delta.setRoot(m_root->m_node);
        m_rootSent = true;
    }

    if (m_overlay && !m_overlaySent) {
        delta.setOverlay(m_overlay->m_node);
        m_overlaySent = true;
    }

    for (Item* item : m_dirty) {
        if (item == nullptr) {
            continue;
        }

        const std::uint8_t flags = item->m_dirty;
        item->m_dirty = 0;
        item->m_dirtyIndex = -1;
        const NodeId node = item->m_node;

        if ((flags & Item::DirtyProperties) != 0) {
            const Item* mask = item->layerMask();
            // U15: the parts the render thread animates, with what the transform is made of.
            std::shared_ptr<const NodeAnimation> animation;

            if (const auto channels = item->channelAnimations(); !channels.empty()) {
                animation = std::make_shared<NodeAnimation>(
                    NodeAnimation{std::vector<ChannelAnimation>(channels.begin(), channels.end()),
                                  item->transformParts(),
                                  item->m_opacity});
            }

            delta.setProperties(node,
                                NodeProperties{item->itemTransform(),
                                               item->m_opacity,
                                               item->m_visible,
                                               item->m_clip,
                                               item->boundingRect(),
                                               item->clipRadii(),
                                               item->layerEffect(),
                                               mask != nullptr && mask->m_parent == item ? mask->m_node : NoNode,
                                               std::move(animation),
                                               item->mirror()});
        }

        if ((flags & Item::DirtyPaint) != 0) {
            item->paint(delta.paint(node));
        }

        if ((flags & Item::DirtyChildren) != 0) {
            // By z, then in the order of the children.
            m_sorted.clear();

            for (const auto& child : item->m_children) {
                m_sorted.push_back(child.get());
            }

            std::stable_sort(
                m_sorted.begin(), m_sorted.end(), [](const Item* a, const Item* b) { return a->m_z < b->m_z; });
            m_childNodes.clear();

            for (const Item* child : m_sorted) {
                m_childNodes.push_back(child->m_node);
            }

            delta.setChildren(node, m_childNodes);
        }
    }

    m_dirty.clear();
    m_changed = false;
}

Item* Scene::findReference(std::uint64_t reference) const
{
    std::vector<Item*> pending{m_root.get()};

    while (!pending.empty()) {
        Item* item = pending.back();
        pending.pop_back();

        if (item->m_reference == reference) {
            return item;
        }

        for (const auto& child : item->m_children) {
            pending.push_back(child.get());
        }
    }

    return nullptr;
}

} // namespace ikizama::gui
