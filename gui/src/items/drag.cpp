#include "items/drag.h"

#include "items/inputrouter.h"
#include "items/item.h"
#include "items/scene.h"
#include "items/scenehost.h"

#include <algorithm>

namespace ikizama::gui {

// The image under the pointer: a copy of an item (the nodes of the item, shown by the render thread: NodeMirror), or the
// item that the program made for the drag (a child).
class DragImageItem final : public Item
{
public:
    explicit DragImageItem(DragSession& session) : m_session(&session)
    {
        setInputTransparent(true);
    }

    [[nodiscard]] std::string_view typeName() const override
    {
        return "DragImage";
    }

    // Out of the textual tree (it is in the overlay of a window, or alone in a window of its own).
    [[nodiscard]] bool isSilent() const override
    {
        return true;
    }

    void copy(const std::shared_ptr<Item>& item)
    {
        m_copied = item;
        setSize({item->width(), item->height()});
        setOpacity(0.7f);
        refresh();
    }

    void show(const std::shared_ptr<Item>& item)
    {
        setSize({item->width(), item->height()});
        appendChild(item);
    }

    // What it copies may have changed: the render thread reads it again.
    void refresh()
    {
        layerChanged();
    }

    void forget()
    {
        m_session = nullptr;
    }

    void setInOwnWindow(bool own)
    {
        m_ownWindow = own;
    }

    [[nodiscard]] NodeMirror mirror() const override
    {
        const auto copied = m_copied.lock();

        if (copied == nullptr || copied->scene() == nullptr || scene() == nullptr) {
            return {};
        }

        return {copied->scene()->window(), copied->node()};
    }

protected:
    void sceneChanged() override
    {
        // The window of its own was closed by the system (or refused).
        if (scene() == nullptr && m_ownWindow && m_session != nullptr) {
            m_ownWindow = false;
            m_session->imageWindowLost();
        }
    }

private:
    DragSession* m_session;
    std::weak_ptr<Item> m_copied;
    bool m_ownWindow = false;
};

std::optional<DropAction> actionOfModifiers(Modifiers held, bool mac)
{
    const bool copy = (held & (mac ? modifiers::Alt : modifiers::Control)) != 0;
    const bool other = (held & (mac ? modifiers::Super : modifiers::Shift)) != 0;

    if (copy && other) {
        return DropAction::Link;
    }

    if (copy) {
        return DropAction::Copy;
    }

    if (!mac && other) {
        return DropAction::Move;
    }

    return std::nullopt;
}

DragSession::DragSession(SceneHost& host) : m_host(host)
{
}

DragSession::~DragSession()
{
    if (m_image) {
        m_image->forget();
    }
}

bool DragSession::start(const std::shared_ptr<Drag>& drag,
                        Scene& scene,
                        PointerType type,
                        std::uint64_t id,
                        Point position,
                        std::optional<Point> pressedAt)
{
    const std::shared_ptr<Item> source = drag != nullptr ? drag->source() : nullptr;

    if (isActive() || source == nullptr || source->scene() != &scene) {
        return false;
    }

    m_drag = drag;
    m_source = &scene;
    m_type = type;
    m_pointer = id;
    m_position = position;
    m_modifiers = modifiers::None;
    m_info = DragInfo();
    m_info.data = drag->data();
    m_info.formats = drag->data()->formats();
    m_info.source = source;
    m_info.actions = drag->supportedActions();
    m_info.proposed = drag->proposedAction();
    m_imageWindowRefused = false;

    // The image: where the pointer holds it.
    const std::shared_ptr<Item> image = drag->image();

    if (drag->imageShown()) {
        m_image = std::make_shared<DragImageItem>(*this);

        if (image != nullptr && image->parent() == nullptr) {
            m_image->show(image);
        }
        else {
            m_image->copy(image != nullptr ? image : source);
        }

        const Item& held = image != nullptr && image->parent() != nullptr ? *image : *source;
        m_hotSpot = drag->hotSpot().value_or(held.mapFromScene(pressedAt.value_or(position)));
    }

    drag->m_active = true;
    scene.input().dragStarted();
    drag->started.emit();

    // The handlers may have cancelled it.
    if (m_drag != drag) {
        return true;
    }

    moveTo(position);
    return true;
}

bool DragSession::follows(const Scene& scene, PointerType type, std::uint64_t id) const
{
    return isActive() && !m_system && m_source == &scene && m_type == type && m_pointer == id;
}

void DragSession::move(Point position, Modifiers held)
{
    if (!isActive()) {
        return;
    }

    m_modifiers = held;
    moveTo(position);
}

void DragSession::modifiersChanged(Modifiers held)
{
    if (isActive() && held != m_modifiers) {
        m_modifiers = held;
        moveTo(m_position);
    }
}

DragSession::Target DragSession::targetAt(Point position) const
{
    const Size size = m_source->size();

    if (position.x >= 0 && position.y >= 0 && position.x < size.width && position.y < size.height) {
        return {m_source, position};
    }

    // Another window of the application, where the system tells where the windows are.
    const std::optional<Point> origin = m_host.screenPosition(*m_source);

    if (!origin) {
        return {};
    }

    const Point onScreen{origin->x + position.x, origin->y + position.y};

    for (Scene* scene : m_host.applicationScenes()) {
        if (scene == m_source) {
            continue;
        }

        const std::optional<Point> corner = m_host.screenPosition(*scene);

        if (!corner) {
            continue;
        }

        const Point inside{onScreen.x - corner->x, onScreen.y - corner->y};
        const Size other = scene->size();

        if (inside.x >= 0 && inside.y >= 0 && inside.x < other.width && inside.y < other.height) {
            return {scene, inside};
        }
    }

    return {};
}

void DragSession::moveTo(Point position)
{
    m_position = position;
    const bool mac = m_host.conventions().mac;
    m_info.proposed = actionOfModifiers(m_modifiers, mac).value_or(m_drag->proposedAction());
    m_info.modifiers = m_modifiers;
    const Target target = targetAt(position);

    if (m_over != nullptr && m_over != target.scene) {
        m_over->input().dragLeave();
    }

    m_over = target.scene;
    m_action = DropAction::None;

    if (m_over != nullptr) {
        m_action = m_over->input().dragOver(m_info, target.position);
    }

    // The handlers may have ended it.
    if (!isActive()) {
        return;
    }

    // Out of the windows of the application: to the other applications.
    if (m_over == nullptr && m_type == PointerType::Mouse && startSystemDrag()) {
        return;
    }

    placeImage(target);
    setCursor();
}

void DragSession::placeImage(const Target& target)
{
    if (!m_image) {
        return;
    }

    const Rect area{m_position.x - m_hotSpot.x, m_position.y - m_hotSpot.y, m_image->width(), m_image->height()};

    // A window of its own, which goes over the other windows and out of them.
    if (m_imageWindow == nullptr && !m_imageWindowRefused) {
        m_imageWindow = m_host.openDragWindow(*m_source, area);
        m_imageWindowRefused = m_imageWindow == nullptr;

        if (m_imageWindow != nullptr) {
            m_image->removeFromParent();
            m_image->setPosition({0, 0});
            m_image->setInOwnWindow(true);
            m_imageWindow->root().appendChild(m_image);
        }
    }

    if (m_imageWindow != nullptr) {
        m_host.placeDragWindow(*m_imageWindow, area);
        m_image->refresh();
        return;
    }

    // Else in the overlay of the window under the pointer (where the windows are not known: the one it started from).
    Scene* shownIn = target.scene != nullptr ? target.scene : m_source;
    const Point corner = shownIn == m_source ? Point{area.x, area.y}
                                             : Point{target.position.x - m_hotSpot.x, target.position.y - m_hotSpot.y};

    if (m_image->scene() != shownIn || m_image->parent() == nullptr) {
        m_image->removeFromParent();
        shownIn->overlay().appendChild(m_image);
    }

    m_image->setPosition(corner);
    m_image->refresh();
}

bool DragSession::startSystemDrag()
{
    if (m_source == nullptr || !m_host.canDragOut(*m_source)) {
        return false;
    }

    // Only what other applications may take: a format that is not one of this application (`application/x-...`).
    const std::vector<std::string>& formats = m_info.formats;
    const bool useful = std::any_of(formats.begin(), formats.end(), [](const std::string& format) {
        return !format.starts_with("application/x-");
    });

    if (!useful || !m_host.startSystemDrag(*m_source, m_info.data, m_info.actions, m_info.proposed)) {
        return false;
    }

    m_system = true;
    removeImage();
    m_source->input().setDragCursor(std::nullopt);
    // The system has the pointer: the press of the window is over (its release does not come here).
    PointerInput cancel;
    cancel.kind = PointerInput::Kind::Cancel;
    cancel.type = m_type;
    cancel.id = m_pointer;
    m_source->input().dispatch(cancel);
    return true;
}

void DragSession::systemDragOver(Scene& scene, Point position)
{
    if (m_over != nullptr && m_over != &scene) {
        m_over->input().dragLeave();
    }

    m_over = &scene;
    m_action = scene.input().dragOver(m_info, position);
}

void DragSession::systemDragLeft(Scene& scene)
{
    if (m_over == &scene) {
        scene.input().dragLeave();
        m_over = nullptr;
        m_action = DropAction::None;
    }
}

void DragSession::systemDrop(Scene& scene, Point position)
{
    if (m_over != nullptr && m_over != &scene) {
        m_over->input().dragLeave();
    }

    m_over = &scene;
    // Dropped back on a window of the application: as a drag of the application (the end that the system tells after
    // it is not waited for).
    finish(scene.input().dragDrop(m_info, position));
}

void DragSession::systemDragFinished(DropAction action)
{
    if (isSystem()) {
        if (m_over != nullptr) {
            m_over->input().dragLeave();
        }

        finish(action);
    }
}

void DragSession::imageWindowLost()
{
    m_imageWindow = nullptr;
    m_imageWindowRefused = true;
}

void DragSession::removeImage()
{
    if (!m_image) {
        return;
    }

    const std::shared_ptr<DragImageItem> image = std::move(m_image);
    image->forget();
    Scene* window = std::exchange(m_imageWindow, nullptr);
    image->removeFromParent();

    if (window != nullptr) {
        m_host.closeDragWindow(*window);
    }
}

void DragSession::setCursor()
{
    if (m_source == nullptr) {
        return;
    }

    std::optional<CursorShape> shape;

    if (isActive()) {
        shape = m_action == DropAction::None ? CursorShape::NotAllowed : CursorShape::ClosedHand;
    }

    m_source->input().setDragCursor(shape);
}

void DragSession::release(Point position)
{
    if (!isActive()) {
        return;
    }

    m_position = position;
    const Target target = targetAt(position);

    if (m_over != nullptr && m_over != target.scene) {
        m_over->input().dragLeave();
    }

    m_over = target.scene;
    DropAction done = DropAction::None;

    if (m_over != nullptr) {
        done = m_over->input().dragDrop(m_info, target.position);
    }

    finish(done);
}

void DragSession::cancel()
{
    if (!isActive()) {
        return;
    }

    if (m_over != nullptr) {
        m_over->input().dragLeave();
    }

    finish(DropAction::None);
}

void DragSession::sceneLeaving(Scene& scene)
{
    if (!isActive()) {
        return;
    }

    if (m_imageWindow == &scene) {
        m_imageWindow = nullptr;
        m_imageWindowRefused = true;
    }

    if (m_over == &scene) {
        m_over = nullptr;
    }

    if (m_source == &scene) {
        m_source = nullptr;
        finish(DropAction::None);
    }
}

void DragSession::finish(DropAction action)
{
    const std::shared_ptr<Drag> drag = std::move(m_drag);
    m_drag = nullptr;
    removeImage();

    if (m_source != nullptr) {
        m_source->input().setDragCursor(std::nullopt);
    }

    m_source = nullptr;
    m_over = nullptr;
    m_action = DropAction::None;
    m_info = DragInfo();
    m_system = false;

    if (drag != nullptr) {
        drag->m_active = false;
        drag->finished.emit(action);
    }
}

} // namespace ikizama::gui
