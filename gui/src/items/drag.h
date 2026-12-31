#pragma once

// U26: the drags of the application (docs/dragdrop.md). A Drag is what the program writes in the item it drags (`ui::Drag`
// in a tree, Item::setDrag()): the data, the actions it allows, the image under the pointer. A MouseArea starts the Drag
// written in it or in its parent when its press moves past the threshold (or the program calls DragSession::start()):
// then the DragSession of the application follows the pointer through its windows, gives the drag to the items that take
// drops (InputRouter::dragOver()), shows the image (a copy of the item by default, NodeMirror) and tells the Drag what was
// done at the release; Escape cancels it.
#include "items/dragdrop.h"
#include "items/signal.h"

#include <memory>
#include <optional>
#include <vector>

namespace ikizama::gui {

class Item;
class Scene;
class SceneHost;
class DragImageItem;

class Drag : public std::enable_shared_from_this<Drag>
{
public:
    [[nodiscard]] const std::shared_ptr<const MimeData>& data() const
    {
        return m_data;
    }

    void setData(MimeData data)
    {
        m_data = std::make_shared<const MimeData>(std::move(data));
    }

    // What the source allows (copy and move by default), and what it proposes when no modifier is held (move).
    [[nodiscard]] DropActions supportedActions() const
    {
        return m_supported;
    }

    void setSupportedActions(DropActions actions)
    {
        m_supported = DropActions(actions & dropActions::All);
    }

    [[nodiscard]] DropAction proposedAction() const
    {
        return m_proposed;
    }

    void setProposedAction(DropAction action)
    {
        m_proposed = action;
    }

    // The item drawn under the pointer; nullptr: a copy of the item the drag is in. hideImage(): none (only the cursor,
    // or the item itself moved by its MouseArea).
    [[nodiscard]] std::shared_ptr<Item> image() const
    {
        return m_image.lock();
    }

    void setImage(const std::shared_ptr<Item>& image)
    {
        m_image = image;
    }

    [[nodiscard]] bool imageShown() const
    {
        return m_imageShown;
    }

    void setImageShown(bool shown)
    {
        m_imageShown = shown;
    }

    // Where the pointer holds the image, in its units; nullopt: where the item was pressed.
    [[nodiscard]] const std::optional<Point>& hotSpot() const
    {
        return m_hotSpot;
    }

    void setHotSpot(std::optional<Point> hotSpot)
    {
        m_hotSpot = hotSpot;
    }

    // A MouseArea starts it (true by default); false: only the program.
    [[nodiscard]] bool isEnabled() const
    {
        return m_enabled;
    }

    void setEnabled(bool enabled)
    {
        m_enabled = enabled;
    }

    // The item it is written in: what is dragged (Item::setDrag()).
    [[nodiscard]] std::shared_ptr<Item> source() const
    {
        return m_source.lock();
    }

    // U26: the item dragged by a drag that is not written in one (the row of a view).
    void setSource(const std::shared_ptr<Item>& source)
    {
        m_source = source;
    }

    // It is being dragged.
    [[nodiscard]] bool isActive() const
    {
        return m_active;
    }

    // The drag started; it ended with the action done by the item that took the drop (None: refused or cancelled).
    Signal<> started;
    Signal<DropAction> finished;

private:
    friend class DragSession;
    friend class Item;

    std::shared_ptr<const MimeData> m_data = std::make_shared<const MimeData>();
    DropActions m_supported = dropActions::Copy | dropActions::Move;
    DropAction m_proposed = DropAction::Move;
    std::weak_ptr<Item> m_image;
    bool m_imageShown = true;
    std::optional<Point> m_hotSpot;
    bool m_enabled = true;
    std::weak_ptr<Item> m_source;
    bool m_active = false;
};

// The action that the modifiers ask (Ctrl copies, Shift moves, both link; on macOS Option copies, Option+Command links),
// nullopt when they ask none.
[[nodiscard]] std::optional<DropAction> actionOfModifiers(Modifiers modifiers, bool mac);

class DragSession
{
public:
    explicit DragSession(SceneHost& host);
    ~DragSession();

    DragSession(const DragSession&) = delete;
    DragSession& operator=(const DragSession&) = delete;

    [[nodiscard]] bool isActive() const
    {
        return m_drag != nullptr;
    }

    [[nodiscard]] const std::shared_ptr<Drag>& drag() const
    {
        return m_drag;
    }

    [[nodiscard]] const DragInfo& info() const
    {
        return m_info;
    }

    // The scene it started from (whose router follows its pointer).
    [[nodiscard]] Scene* source() const
    {
        return m_source;
    }

    // The scene the drag is over (nullptr: outside of the windows of the application), and the action there.
    [[nodiscard]] Scene* over() const
    {
        return m_over;
    }

    [[nodiscard]] DropAction action() const
    {
        return m_action;
    }

    // Starts the drag with the pointer that the item's scene holds pressed at the position (window units); where it was
    // pressed is where it holds the image (nullopt: the position). False when a drag runs already, or the drag has no
    // source in the scene.
    bool start(const std::shared_ptr<Drag>& drag,
               Scene& scene,
               PointerType type,
               std::uint64_t id,
               Point position,
               std::optional<Point> pressedAt = std::nullopt);

    // The router of the scene: the moves of this pointer go to the drag.
    [[nodiscard]] bool follows(const Scene& scene, PointerType type, std::uint64_t id) const;
    void move(Point position, Modifiers modifiers);
    void modifiersChanged(Modifiers modifiers);
    void release(Point position);
    void cancel();

    // U26: the drag went on to other applications (it left the windows; the system has the pointer): the drops of the
    // system on the windows of the application are its drops (InputRouter::dispatchDrop()), its end comes from the main
    // thread.
    [[nodiscard]] bool isSystem() const
    {
        return isActive() && m_system;
    }

    void systemDragOver(Scene& scene, Point position);
    void systemDragLeft(Scene& scene);
    void systemDrop(Scene& scene, Point position);
    void systemDragFinished(DropAction action);

    // The scene goes: the drag forgets it (cancelled if it started there).
    void sceneLeaving(Scene& scene);
    // The window of the image was closed (by the system): the image goes in the window under the pointer.
    void imageWindowLost();

private:
    struct Target
    {
        Scene* scene = nullptr;
        Point position;
    };

    // The window under the position (units of the window where the drag started) and the position in it.
    [[nodiscard]] Target targetAt(Point position) const;
    void moveTo(Point position);
    void placeImage(const Target& target);
    void removeImage();
    void finish(DropAction action);
    void setCursor();
    // Out of the windows: the drag goes on to other applications, if its data has a format for them.
    bool startSystemDrag();

    SceneHost& m_host;
    std::shared_ptr<Drag> m_drag;
    DragInfo m_info;
    Scene* m_source = nullptr;
    PointerType m_type = PointerType::Mouse;
    std::uint64_t m_pointer = 0;
    Point m_position;
    Modifiers m_modifiers = modifiers::None;
    Scene* m_over = nullptr;
    DropAction m_action = DropAction::None;
    // The image: where the pointer holds it, the item, the window of its own (nullptr: in the overlay of a window).
    Point m_hotSpot;
    std::shared_ptr<DragImageItem> m_image;
    Scene* m_imageWindow = nullptr;
    bool m_imageWindowRefused = false;
    bool m_system = false;
};

} // namespace ikizama::gui
