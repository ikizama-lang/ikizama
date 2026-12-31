#include "items/inputrouter.h"

#include "items/action.h"
#include "items/drag.h"
#include "items/item.h"
#include "items/menu.h"
#include "items/scene.h"
#include "items/scenehost.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

namespace {

// The item takes some input from a pointer: it is a target of the hit test (the items that take none let the
// pointer through to those under them, CSS's elements without pointer events).
bool takesInput(const Item& item)
{
    return item.acceptedButtons() != buttons::None || item.acceptsHover() || item.acceptsWheel() ||
           item.acceptsPinch() || item.cursor() != CursorShape::Inherit || item.focusPolicy() == FocusPolicy::Click ||
           item.focusPolicy() == FocusPolicy::Strong;
}

bool focusableByTab(const Item& item)
{
    return item.focusPolicy() == FocusPolicy::Tab || item.focusPolicy() == FocusPolicy::Strong;
}

bool focusableByClick(const Item& item)
{
    return item.focusPolicy() == FocusPolicy::Click || item.focusPolicy() == FocusPolicy::Strong;
}

// The items of a vector held alive while their handlers run (a handler may take an item out of the tree).
std::vector<std::shared_ptr<Item>> held(const std::vector<Item*>& items)
{
    std::vector<std::shared_ptr<Item>> result;
    result.reserve(items.size());

    for (Item* item : items) {
        result.push_back(item->shared_from_this());
    }

    return result;
}

} // namespace

// The walk of the hit test and of the picking: the items whose shape contains the point, from the topmost (the
// children by z, then the later ones first, before their parent), inside the clips of their ancestors.
class HitWalker
{
public:
    // input: leave out the disabled and transparent items with their children; hidden: keep the hidden ones.
    HitWalker(bool input, bool hidden, std::vector<Item*>& out) : m_input(input), m_hidden(hidden), m_out(out)
    {
    }

    void walk(Item& item, Point parentPoint)
    {
        if (!m_hidden && !item.isVisible()) {
            return;
        }

        if (m_input && (!item.isEnabled() || item.isInputTransparent())) {
            return;
        }

        const Transform transform = item.itemTransform();
        const float determinant = transform.a * transform.d - transform.b * transform.c;

        if (determinant == 0 || !std::isfinite(determinant)) {
            return;
        }

        const Point point = transform.inverted().apply(parentPoint);

        if (item.clip() && !roundedRectContains(item.boundingRect(), clipRadiiOf(item), point)) {
            return;
        }

        // Nothing inside it is under the point (the bounds leave out the hidden children: not when they are kept).
        if (!m_hidden) {
            const Rect bounds = item.subtreeBounds();

            if (!(point.x >= bounds.x && point.x <= bounds.right() && point.y >= bounds.y &&
                  point.y <= bounds.bottom())) {
                return;
            }
        }

        const auto children = item.children();
        bool sorted = true;

        for (const auto& child : children) {
            if (child->z() != 0) {
                sorted = false;
                break;
            }
        }

        if (sorted) {
            for (auto child = children.rbegin(); child != children.rend(); ++child) {
                walk(**child, point);
            }
        }
        else {
            std::vector<Item*> order;
            order.reserve(children.size());

            for (const auto& child : children) {
                order.push_back(child.get());
            }

            std::stable_sort(order.begin(), order.end(), [](const Item* a, const Item* b) { return a->z() < b->z(); });

            for (auto child = order.rbegin(); child != order.rend(); ++child) {
                walk(**child, point);
            }
        }

        if (item.contains(point)) {
            m_out.push_back(&item);
        }
    }

    static CornerRadii clipRadiiOf(const Item& item)
    {
        return item.clipRadii();
    }

private:
    bool m_input;
    bool m_hidden;
    std::vector<Item*>& m_out;
};

InputRouter::InputRouter(Scene& scene) : m_scene(scene)
{
}

std::vector<Item*> InputRouter::itemsAt(Point point)
{
    std::vector<Item*> all;
    HitWalker(true, false, all).walk(m_scene.root(), point);
    std::erase_if(all, [](const Item* item) { return !takesInput(*item); });
    return all;
}

std::vector<Item*> InputRouter::pick(Point point, const PickOptions& options)
{
    std::vector<Item*> all;
    HitWalker(false, options.hidden, all).walk(m_scene.root(), point);

    if (options.filter) {
        std::erase_if(all, [&](const Item* item) { return !options.filter(*item); });
    }

    return all;
}

Item* InputRouter::hitTarget(Point point)
{
    m_stack = itemsAt(point);
    return m_stack.empty() ? nullptr : m_stack.front();
}

double InputRouter::timeOf(double time) const
{
    return time >= 0 ? time : m_scene.time();
}

void InputRouter::dispatch(const InputEvent& input)
{
    // U24: the keyboard is of the popup open in a window of its own.
    if (std::holds_alternative<KeyInput>(input) || std::holds_alternative<TextInput>(input) ||
        std::holds_alternative<CompositionInput>(input)) {
        if (Scene* inner = m_scene.keyScene(); inner != nullptr) {
            inner->input().dispatch(input);
            return;
        }
    }

    // The hit test sees the geometry of the layout of the last changes.
    m_scene.updateLayout();
    std::visit(
        [this](const auto& value) {
            using Type = std::decay_t<decltype(value)>;

            if constexpr (std::is_same_v<Type, PointerInput>) {
                dispatchPointer(value);
            }
            else if constexpr (std::is_same_v<Type, WheelInput>) {
                dispatchWheel(value);
            }
            else if constexpr (std::is_same_v<Type, PinchInput>) {
                dispatchPinch(value);
            }
            else if constexpr (std::is_same_v<Type, KeyInput>) {
                dispatchKey(value);
            }
            else if constexpr (std::is_same_v<Type, TextInput>) {
                dispatchText(value);
            }
            else if constexpr (std::is_same_v<Type, CompositionInput>) {
                dispatchComposition(value);
            }
            else if constexpr (std::is_same_v<Type, WindowFocusInput>) {
                windowFocus(value.active);
            }
            else if constexpr (std::is_same_v<Type, DropInput>) {
                dispatchDrop(value);
            }
        },
        input);
}

void InputRouter::dispatchDrop(const DropInput& input)
{
    // U26: a drag of the application gone on to the system comes back over a window of the application: it is the same
    // drag, with its data and its source (what SDL read of its data is not used).
    if (DragSession* session = m_scene.host().existingDragSession(); session != nullptr && session->isSystem()) {
        switch (input.kind) {
            case DropInput::Kind::Move:
                session->systemDragOver(m_scene, input.position);
                break;
            case DropInput::Kind::Leave:
                session->systemDragLeft(m_scene);
                break;
            case DropInput::Kind::Drop:
                (void)m_scene.host().takeDropData(input.data);
                session->systemDrop(m_scene, input.position);
                break;
        }

        return;
    }

    if (!m_externalDrag) {
        if (input.kind == DropInput::Kind::Leave) {
            return;
        }

        // SDL tells neither the formats nor the actions: copy, the data at the drop.
        DragInfo drag;
        drag.external = true;
        drag.formatsKnown = false;
        drag.actions = dropActions::Copy;
        drag.proposed = DropAction::Copy;
        drag.data = std::make_shared<const MimeData>();
        m_externalDrag = std::move(drag);
    }

    switch (input.kind) {
        case DropInput::Kind::Move:
            dragOver(*m_externalDrag, input.position);
            break;
        case DropInput::Kind::Leave:
            dragLeave();
            m_externalDrag.reset();
            break;
        case DropInput::Kind::Drop: {
            DragInfo drag = std::move(*m_externalDrag);
            m_externalDrag.reset();
            auto data = std::make_shared<MimeData>(m_scene.host().takeDropData(input.data).value_or(MimeData()));
            // U29: the files that the user drops are the program's to read.
            m_scene.host().grantAccess(data->files(), false);
            drag.formats = data->formats();
            drag.formatsKnown = true;
            drag.data = std::move(data);
            dragDrop(drag, input.position);
            break;
        }
    }
}

// The pointers.

InputRouter::Pointer& InputRouter::pointer(PointerType type, std::uint64_t id)
{
    for (Pointer& pointer : m_pointers) {
        if (pointer.type == type && pointer.id == id) {
            return pointer;
        }
    }

    Pointer pointer;
    pointer.type = type;
    pointer.id = id;

    // The clicks in a row are counted by the type: each touch is a new finger.
    for (const Pointer& other : m_pointers) {
        if (other.type == type) {
            pointer.pressPosition = other.pressPosition;
            pointer.pressTime = other.pressTime;
            pointer.pressButton = other.pressButton;
            pointer.clicks = other.clicks;
        }
    }

    m_pointers.push_back(pointer);
    return m_pointers.back();
}

void InputRouter::releasePointer(PointerType type, std::uint64_t id)
{
    // The mouse stays (it keeps the clicks); a finger or a pen in contact goes, the last of its type keeps the clicks.
    if (type == PointerType::Mouse) {
        return;
    }

    const auto count = std::count_if(
        m_pointers.begin(), m_pointers.end(), [&](const Pointer& pointer) { return pointer.type == type; });
    if (count > 1) {
        std::erase_if(m_pointers, [&](const Pointer& pointer) { return pointer.type == type && pointer.id == id; });
    }
}

Point InputRouter::mousePosition() const
{
    for (const Pointer& pointer : m_pointers) {
        if (pointer.type == PointerType::Mouse && pointer.id == 0) {
            return pointer.position;
        }
    }

    return m_mousePosition;
}

bool InputRouter::takeMouseGrab(Item& item)
{
    for (Pointer& pointer : m_pointers) {
        if (pointer.type == PointerType::Mouse && pointer.id == 0) {
            if (pointer.buttons == buttons::None || pointer.grabber != nullptr || item.scene() != &m_scene) {
                return false;
            }

            pointer.grabber = &item;
            return true;
        }
    }

    return false;
}

Item* InputRouter::grabber(PointerType type, std::uint64_t id) const
{
    for (const Pointer& pointer : m_pointers) {
        if (pointer.type == type && pointer.id == id) {
            return pointer.grabber;
        }
    }

    return nullptr;
}

PointerEvent InputRouter::pointerEvent(const Item& item, const PointerInput& input, const Pointer& pointer) const
{
    PointerEvent event;
    event.type = input.type;
    event.id = input.id;
    event.scenePosition = input.position;
    event.position = item.mapFromScene(input.position);
    event.button = input.button;
    event.buttons = input.buttons;
    event.modifiers = input.modifiers;
    event.clicks = pointer.clicks;
    event.pressure = input.pressure;
    event.time = timeOf(input.time);
    return event;
}

void InputRouter::dispatchPointer(const PointerInput& input)
{
    m_modifiers = input.modifiers;
    // Touches do not hover; the mouse and a pen do.
    const bool hovers = input.type != PointerType::Touch;

    switch (input.kind) {
        case PointerInput::Kind::Move: {
            Pointer& state = pointer(input.type, input.id);
            state.position = input.position;
            state.buttons = input.buttons;

            if (state.grabber != nullptr) {
                deliverGrabbed(state, input);
            }

            // U26: a drag of the application follows the pointer (it may have just started); nothing is hovered.
            if (DragSession* drag = followingDrag(input.type, input.id); drag != nullptr) {
                drag->move(input.position, input.modifiers);
                break;
            }

            if (hovers) {
                updateHover(input.position, true, &input);
            }

            break;
        }
        case PointerInput::Kind::Press: {
            m_lastInputKeyboard = false;
            // U25: Alt and a click is not Alt alone.
            m_altAlone = false;
            m_scene.pressedAt(input.position);
            Pointer& state = pointer(input.type, input.id);
            state.position = input.position;
            state.buttons = input.buttons;
            press(state, input);

            if (hovers) {
                updateHover(input.position, true, nullptr);
            }

            break;
        }
        case PointerInput::Kind::Release: {
            Pointer& state = pointer(input.type, input.id);
            state.position = input.position;
            state.buttons = input.buttons;

            // U26: the drop, before the item that held the press is told of the release.
            if (DragSession* drag = followingDrag(input.type, input.id); drag != nullptr) {
                drag->release(input.position);
            }

            if (state.grabber != nullptr) {
                deliverGrabbed(state, input);
            }

            // The last button up ends the grab.
            Pointer& after = pointer(input.type, input.id);

            if (after.buttons == buttons::None) {
                after.grabber = nullptr;
                releasePointer(input.type, input.id);
            }

            if (hovers) {
                updateHover(input.position, true, nullptr);
            }
            else {
                updateCursor();
            }

            break;
        }
        case PointerInput::Kind::Leave:
            if (hovers) {
                updateHover(input.position, false, nullptr);
            }

            break;
        case PointerInput::Kind::Cancel: {
            if (DragSession* drag = followingDrag(input.type, input.id); drag != nullptr) {
                drag->cancel();
            }

            Pointer& state = pointer(input.type, input.id);
            state.buttons = buttons::None;
            cancelGrab(state);
            releasePointer(input.type, input.id);
            break;
        }
    }
}

void InputRouter::press(Pointer& state, const PointerInput& input)
{
    // The clicks in a row: the system's when it counts them, else ours.
    if (input.clicks != 0) {
        state.clicks = input.clicks;
    }
    else {
        const double time = timeOf(input.time);
        const float dx = input.position.x - state.pressPosition.x;
        const float dy = input.position.y - state.pressPosition.y;
        const bool again = input.button == state.pressButton && time - state.pressTime <= DoubleClickSeconds &&
                           dx * dx + dy * dy <= DoubleClickDistance * DoubleClickDistance;
        state.clicks = again ? std::uint8_t(std::min(255, state.clicks + 1)) : std::uint8_t(1);
        state.pressTime = time;
    }

    state.pressPosition = input.position;
    state.pressButton = input.button;

    // Another button while one is held: to the grabber.
    if (state.grabber != nullptr) {
        if ((state.grabber->acceptedButtons() & input.button) != 0) {
            const std::shared_ptr<Item> grabber = state.grabber->shared_from_this();
            PointerEvent event = pointerEvent(*grabber, input, state);
            grabber->pointerPressed(event);
        }

        return;
    }

    const std::vector<std::shared_ptr<Item>> stack = held(itemsAt(input.position));

    // The focus first (as Qt): the topmost item or its first ancestor that takes the focus by a click.
    if (!stack.empty()) {
        clickFocus(stack.front().get());
    }

    const PointerType type = input.type;
    const std::uint64_t id = input.id;

    for (const std::shared_ptr<Item>& item : stack) {
        if (item->scene() != &m_scene || (item->acceptedButtons() & input.button) == 0) {
            continue;
        }

        Pointer& current = pointer(type, id);

        if (filter(current, *item, input)) {
            return;
        }

        PointerEvent event = pointerEvent(*item, input, current);
        item->pointerPressed(event);

        if (event.accepted) {
            // The handler may have taken the item out (no grab then).
            if (item->scene() == &m_scene && item->isEffectivelyEnabled() && item->isEffectivelyVisible()) {
                pointer(type, id).grabber = item.get();
            }

            return;
        }
    }

    // U25: a press of the right button that nothing took asks for the menu of what is under the pointer.
    if (type == PointerType::Mouse && input.button == buttons::Right) {
        PickOptions options;
        options.filter = [](const Item& item) {
            return item.isEffectivelyEnabled() && !item.isInputTransparent();
        };
        const std::vector<Item*> under = pick(input.position, options);

        if (!under.empty()) {
            (void)requestContextMenu(under.front(), input.position, false, input.modifiers);
        }
    }
}

bool InputRouter::requestContextMenu(Item* item, Point scenePosition, bool keyboard, Modifiers modifiers)
{
    std::vector<Item*> chain;

    for (; item != nullptr; item = item->parent()) {
        chain.push_back(item);
    }

    for (const std::shared_ptr<Item>& target : held(chain)) {
        if (target->scene() != &m_scene || !target->isEffectivelyEnabled()) {
            continue;
        }

        ContextMenuEvent event;
        event.scenePosition = scenePosition;
        event.position = target->mapFromScene(scenePosition);
        event.keyboard = keyboard;
        event.modifiers = modifiers;
        target->contextMenu(event);

        if (event.accepted) {
            return true;
        }
    }

    return false;
}

void InputRouter::deliverGrabbed(Pointer& state, const PointerInput& input)
{
    const PointerType type = state.type;
    const std::uint64_t id = state.id;
    const std::shared_ptr<Item> grabber = state.grabber->shared_from_this();

    if (!grabber->keepsGrab() && filter(state, *grabber, input)) {
        return;
    }

    // A filter may have changed the pointers.
    Pointer& current = pointer(type, id);

    if (current.grabber != grabber.get()) {
        return;
    }

    PointerEvent event = pointerEvent(*grabber, input, current);

    if (input.kind == PointerInput::Kind::Release) {
        grabber->pointerReleased(event);
    }
    else {
        grabber->pointerMoved(event);
    }
}

bool InputRouter::filter(Pointer& state, Item& target, const PointerInput& input)
{
    std::vector<Item*> filters;

    for (Item* parent = target.parent(); parent != nullptr; parent = parent->parent()) {
        if (parent->filtersChildPointerEvents()) {
            filters.push_back(parent);
        }
    }

    if (filters.empty()) {
        return false;
    }

    const PointerType type = state.type;
    const std::uint64_t id = state.id;
    const std::shared_ptr<Item> keepTarget = target.shared_from_this();

    // The outermost first.
    for (const std::shared_ptr<Item>& item : held({filters.rbegin(), filters.rend()})) {
        if (item->scene() != &m_scene) {
            continue;
        }

        Pointer& current = pointer(type, id);
        PointerEvent event = pointerEvent(*item, input, current);

        if (item->filterChildPointerEvent(target, input.kind, event)) {
            Pointer& taker = pointer(type, id);

            if (taker.grabber != nullptr && taker.grabber != item.get()) {
                cancelGrab(taker);
            }

            Pointer& after = pointer(type, id);
            after.grabber =
                after.buttons != buttons::None || input.kind == PointerInput::Kind::Press ? item.get() : nullptr;
            return true;
        }
    }

    return false;
}

void InputRouter::cancelGrab(Pointer& state)
{
    Item* grabber = state.grabber;

    if (grabber == nullptr) {
        return;
    }

    state.grabber = nullptr;
    const std::shared_ptr<Item> keep = grabber->shared_from_this();
    grabber->pointerCancelled();
}

// The hover and the cursor.

void InputRouter::updateHover(Point position, bool inside, const PointerInput* input)
{
    m_mouseInside = inside;
    m_mousePosition = position;
    std::vector<Item*> chain;
    m_target = inside ? hitTarget(position) : nullptr;

    if (inside) {
        // The topmost item that takes input, and its ancestors.
        for (Item* item = m_target; item != nullptr; item = item->parent()) {
            if (item->acceptsHover() && item->isEnabled()) {
                chain.push_back(item);
            }
        }
    }

    setHovered(std::move(chain), input);
}

void InputRouter::setHovered(std::vector<Item*> items, const PointerInput* input)
{
    const bool changed = items != m_hovered;

    if (changed) {
        const std::vector<std::shared_ptr<Item>> before = held(m_hovered);
        const std::vector<std::shared_ptr<Item>> after = held(items);
        m_hovered = std::move(items);

        for (const std::shared_ptr<Item>& item : before) {
            if (std::find(m_hovered.begin(), m_hovered.end(), item.get()) == m_hovered.end() && item->m_hovered) {
                item->m_hovered = false;
                item->hoverChanged();
                item->propertyChanged(ItemProperties::hovered);
            }
        }

        for (const std::shared_ptr<Item>& item : after) {
            if (!item->m_hovered && item->scene() == &m_scene) {
                item->m_hovered = true;
                item->hoverChanged();
                item->propertyChanged(ItemProperties::hovered);
            }
        }
    }

    if (input != nullptr && input->kind == PointerInput::Kind::Move) {
        for (const std::shared_ptr<Item>& item : held(m_hovered)) {
            if (item->scene() == &m_scene && item->m_hovered) {
                const Pointer& state = pointer(input->type, input->id);
                PointerEvent event = pointerEvent(*item, *input, state);
                item->hoverMoved(event);
            }
        }
    }

    updateCursor();

    if (changed) {
        m_scene.hoverChanged();
    }
}

void InputRouter::refreshHover()
{
    // U26: nothing is hovered while a drag of the application follows the mouse.
    if (followingDrag(PointerType::Mouse, 0) != nullptr) {
        return;
    }

    if (m_mouseInside) {
        updateHover(m_mousePosition, true, nullptr);
    }
}

void InputRouter::dragStarted()
{
    setHovered({}, nullptr);
    updateCursor();
}

void InputRouter::cursorChanged()
{
    // A cursor set or cleared changes which items are targets: the hover finds the target again (U26: not during a drag).
    if (m_mouseInside && followingDrag(PointerType::Mouse, 0) == nullptr) {
        updateHover(m_mousePosition, true, nullptr);
    }
    else {
        updateCursor();
    }
}

DragSession* InputRouter::followingDrag(PointerType type, std::uint64_t id) const
{
    DragSession* session = m_scene.host().existingDragSession();
    return session != nullptr && session->follows(m_scene, type, id) ? session : nullptr;
}

void InputRouter::setDragCursor(std::optional<CursorShape> cursor)
{
    m_dragCursor = cursor;
    updateCursor();
}

void InputRouter::updateCursor()
{
    // U26: while a drag that started here runs, its cursor.
    if (m_dragCursor) {
        if (*m_dragCursor != m_cursor) {
            m_cursor = *m_dragCursor;

            if (m_onCursor) {
                m_onCursor(m_cursor);
            }
        }

        return;
    }

    // The grabber of the mouse keeps its cursor wherever the mouse goes; else the topmost item under the mouse.
    const Item* item = grabber(PointerType::Mouse, 0);

    if (item == nullptr && m_mouseInside) {
        item = m_target;
    }

    CursorShape cursor = CursorShape::Arrow;

    for (; item != nullptr; item = item->parent()) {
        if (item->cursor() != CursorShape::Inherit) {
            cursor = item->cursor();
            break;
        }
    }

    if (cursor != m_cursor) {
        m_cursor = cursor;

        if (m_onCursor) {
            m_onCursor(cursor);
        }
    }
}

// The wheel, the pinch, the keys.

void InputRouter::dispatchWheel(const WheelInput& input)
{
    for (const std::shared_ptr<Item>& item : held(itemsAt(input.position))) {
        if (!item->acceptsWheel() || item->scene() != &m_scene) {
            continue;
        }

        WheelEvent event;
        event.scenePosition = input.position;
        event.position = item->mapFromScene(input.position);
        event.delta = input.delta;
        event.precise = input.precise;
        event.modifiers = input.modifiers;
        event.time = timeOf(input.time);
        item->wheel(event);

        if (event.accepted) {
            return;
        }
    }
}

void InputRouter::dispatchPinch(const PinchInput& input)
{
    // At the mouse (a trackpad moves it).
    for (const std::shared_ptr<Item>& item : held(itemsAt(m_mousePosition))) {
        if (!item->acceptsPinch() || item->scene() != &m_scene) {
            continue;
        }

        PinchEvent event;
        event.phase = input.phase;
        event.scale = input.scale;
        event.scenePosition = m_mousePosition;
        event.position = item->mapFromScene(m_mousePosition);
        event.time = timeOf(input.time);
        item->pinch(event);

        if (event.accepted) {
            return;
        }
    }
}

void InputRouter::dispatchKey(const KeyInput& input)
{
    m_modifiers = input.modifiers;

    // U26: Escape cancels a drag that started in the window; the modifiers choose its action.
    if (DragSession* drag = m_scene.host().existingDragSession(); drag != nullptr && drag->source() == &m_scene) {
        if (input.pressed && input.key == keys::Escape) {
            drag->cancel();
            return;
        }

        drag->modifiersChanged(input.modifiers);
    }

    if (input.pressed) {
        m_lastInputKeyboard = true;
        m_scene.inputReceived();
    }

    std::vector<Item*> chain;

    for (Item* item = m_focus; item != nullptr; item = item->parent()) {
        chain.push_back(item);
    }

    KeyEvent event;
    event.key = input.key;
    event.scancode = input.scancode;
    event.modifiers = input.modifiers;
    event.repeat = input.repeat;
    event.time = timeOf(input.time);
    // U25: Alt pressed and released alone goes to the bar of the menus.
    const bool alt = input.key == keys::LeftAlt || input.key == keys::RightAlt;

    if (input.pressed) {
        m_altAlone = alt && !input.repeat && (input.modifiers & ~modifiers::Alt) == 0;
    }

    for (const std::shared_ptr<Item>& item : held(chain)) {
        if (item->scene() != &m_scene || !item->isEffectivelyEnabled()) {
            continue;
        }

        KeyEvent delivered = event;

        if (input.pressed) {
            item->keyPressed(delivered);
        }
        else {
            item->keyReleased(delivered);
        }

        if (delivered.accepted) {
            if (input.pressed && !alt) {
                m_altAlone = false;
            }

            return;
        }
    }

    if (!input.pressed) {
        if (alt) {
            (void)menuBarKey(m_scene, event, false, std::exchange(m_altAlone, false));
        }

        return;
    }

    if (!alt) {
        m_altAlone = false;
    }

    // U25: nobody took it: a shortcut of an action, the keys of the bar of the menus, the menu of the item with the focus.
    if (!alt && triggerShortcut(m_scene, event)) {
        return;
    }

    if (menuBarKey(m_scene, event, true, false)) {
        return;
    }

    if (input.key == keys::Menu || (input.key == keys::F1 + 9 && input.modifiers == modifiers::Shift)) {
        if (m_focus != nullptr && m_focus->scene() == &m_scene) {
            const Rect bounds = m_focus->mapRectToScene({0, 0, m_focus->width(), m_focus->height()});

            if (requestContextMenu(
                    m_focus, {bounds.x + bounds.width / 2, bounds.y + bounds.height / 2}, true, input.modifiers)) {
                return;
            }
        }
    }

    // Escape closes a popup (U24), Tab and Shift+Tab move the focus.
    if (input.pressed && input.key == keys::Escape && m_scene.escape()) {
        return;
    }

    constexpr Modifiers Blocking = modifiers::Control | modifiers::Alt | modifiers::Super;

    if (input.pressed && input.key == keys::Tab && (input.modifiers & Blocking) == 0) {
        focusNext((input.modifiers & modifiers::Shift) != 0);
    }
}

void InputRouter::dispatchText(const TextInput& input)
{
    std::vector<Item*> chain;

    for (Item* item = m_focus; item != nullptr; item = item->parent()) {
        chain.push_back(item);
    }

    for (const std::shared_ptr<Item>& item : held(chain)) {
        if (item->scene() != &m_scene || !item->isEffectivelyEnabled()) {
            continue;
        }

        TextEvent event;
        event.text = std::string(input.text());
        item->textInput(event);

        if (event.accepted) {
            return;
        }
    }
}

void InputRouter::windowFocus(bool active)
{
    // U25: Alt+Tab to another window: Alt is not alone.
    m_altAlone = false;

    if (m_windowActive == active) {
        return;
    }

    m_windowActive = active;

    if (!active) {
        // What the pointers pressed is cancelled (the release may never come).
        for (std::size_t index = 0; index < m_pointers.size(); ++index) {
            m_pointers[index].buttons = buttons::None;
            cancelGrab(m_pointers[index]);
        }

        m_scene.deactivated();
    }

    notifyFocus(m_focus, FocusReason::Window);
    updateTextInput();
}

// The focus.

void InputRouter::clickFocus(Item* target)
{
    for (Item* item = target; item != nullptr; item = item->parent()) {
        if (focusableByClick(*item)) {
            setFocus(item, FocusReason::Pointer);
            return;
        }
    }
}

bool InputRouter::setFocus(Item* item, FocusReason reason)
{
    if (item == nullptr) {
        setFocusItem(nullptr, reason);
        return true;
    }

    if (item->scene() != &m_scene || !item->isEffectivelyVisible() || !item->isEffectivelyEnabled() ||
        m_scene.isBlocked(*item)) {
        return false;
    }

    // A focus scope gives it to the item that had it inside it, else to its first item in the chain of Tab.
    Item* target = item;

    for (int depth = 0; depth < 64 && target->isFocusScope(); ++depth) {
        Item* remembered = target->scopedFocusItem();

        if (remembered == nullptr) {
            for (Item* candidate : tabChain()) {
                if (target->isAncestorOf(*candidate)) {
                    remembered = candidate;
                    break;
                }
            }
        }

        if (remembered == nullptr || remembered == target || !remembered->isEffectivelyVisible() ||
            !remembered->isEffectivelyEnabled()) {
            break;
        }

        target = remembered;
    }

    setFocusItem(target, reason);
    return true;
}

void InputRouter::setFocusItem(Item* item, FocusReason reason)
{
    const bool visible = item != nullptr && (reason == FocusReason::Tab || reason == FocusReason::Backtab ||
                                             (reason == FocusReason::Program && m_lastInputKeyboard));
    Item* before = m_focus;
    const bool visibleBefore = m_focusVisible;
    m_focus = item;
    m_focusVisible = visible;

    if (item != nullptr) {
        // Each focus scope around it remembers it.
        const std::weak_ptr<Item> self = item->weak_from_this();

        for (Item* parent = item->parent(); parent != nullptr; parent = parent->parent()) {
            if (parent->isFocusScope()) {
                parent->m_scopeFocus = self;
            }
        }
    }

    if (before != item) {
        const std::shared_ptr<Item> keepBefore = before != nullptr ? before->shared_from_this() : nullptr;
        const std::shared_ptr<Item> keepItem = item != nullptr ? item->shared_from_this() : nullptr;
        notifyFocus(before, reason);
        notifyFocus(item, reason);
    }
    else if (visibleBefore != visible) {
        notifyFocus(item, reason);
    }

    // U21: the one reached with the keyboard is brought into view (the innermost Flickable first).
    if (visible && m_focus == item) {
        item->revealInAncestors(item->boundingRect());
    }

    updateTextInput();
    m_scene.hoverChanged();
}

void InputRouter::notifyFocus(Item* item, FocusReason reason)
{
    if (item != nullptr) {
        item->focusChanged(reason);
        // U13: one of the focus states changed (maybe not the active focus: its observers see it unchanged).
        item->propertyChanged(ItemProperties::activeFocus);
        item->propertyChanged(ItemProperties::visibleFocus);
    }
}

void InputRouter::updateTextInput()
{
    TextInputState wanted;

    if (m_windowActive && m_focus != nullptr && m_focus->acceptsTextInput()) {
        wanted = {true, m_focus->textInputPurpose()};
    }

    Item* item = wanted.enabled ? m_focus : nullptr;

    if (wanted != m_textInput || item != m_textInputItem) {
        m_textInput = wanted;
        m_textInputItem = item;
        m_composition.clear();

        if (m_onTextInput) {
            m_onTextInput(wanted);
        }

        refreshTextInputArea();
    }
}

void InputRouter::tellTextInput()
{
    if (m_onTextInput) {
        m_onTextInput(m_textInput);
    }

    if (m_textInputItem != nullptr && m_onTextInputArea) {
        m_onTextInputArea(m_textInputArea);
    }
}

void InputRouter::textInputChanged(const Item& item)
{
    if (&item == m_focus) {
        updateTextInput();
    }
}

void InputRouter::restartTextInput(const Item& item)
{
    if (&item == m_textInputItem) {
        m_composition.clear();

        if (m_onTextInput) {
            m_onTextInput(m_textInput);
        }
    }
}

void InputRouter::refreshTextInputArea()
{
    if (m_textInputItem == nullptr) {
        return;
    }

    const Rect area = m_textInputItem->mapRectToScene(m_textInputItem->textInputArea());

    if (area != m_textInputArea) {
        m_textInputArea = area;

        if (m_onTextInputArea) {
            m_onTextInputArea(area);
        }
    }
}

void InputRouter::dispatchComposition(const CompositionInput& input)
{
    m_composition += input.text();

    if (!input.last) {
        return;
    }

    CompositionEvent event{std::exchange(m_composition, {}), input.start, input.length};

    // What comes after the focus moved is of nobody.
    if (m_focus != nullptr && m_focus->acceptsTextInput() && m_focus->isEffectivelyEnabled()) {
        const std::shared_ptr<Item> keep = m_focus->shared_from_this();
        keep->textComposition(event);
    }
}

std::vector<Item*> InputRouter::tabChain() const
{
    std::vector<Item*> chain;
    // U24: Tab stays in the popup that has the focus.
    Item* bounds = m_scene.focusBounds();
    std::vector<Item*> pending{bounds != nullptr ? bounds : &m_scene.root()};

    while (!pending.empty()) {
        Item* item = pending.back();
        pending.pop_back();

        // U29: nor what the pointer goes through (a row that leaves a view, the content of an overlay that closes).
        if (!item->isVisible() || !item->isEnabled() || item->isInputTransparent()) {
            continue;
        }

        if (focusableByTab(*item)) {
            chain.push_back(item);
        }

        const auto children = item->children();

        for (auto child = children.rbegin(); child != children.rend(); ++child) {
            pending.push_back(child->get());
        }
    }

    return chain;
}

bool InputRouter::focusNext(bool backward)
{
    const FocusReason reason = backward ? FocusReason::Backtab : FocusReason::Tab;
    const auto usable = [this](const Item* item) {
        return item != nullptr && item->scene() == &m_scene && item->isEffectivelyVisible() &&
               item->isEffectivelyEnabled();
    };

    // An explicit order first.
    if (m_focus != nullptr && !backward && usable(m_focus->tabNext())) {
        return setFocus(m_focus->tabNext(), reason);
    }

    const std::vector<Item*> chain = tabChain();

    if (backward && m_focus != nullptr) {
        for (Item* item : chain) {
            if (item->tabNext() == m_focus) {
                return setFocus(item, reason);
            }
        }
    }

    if (chain.empty()) {
        return false;
    }

    const auto found = std::find(chain.begin(), chain.end(), m_focus);
    std::size_t target = 0;

    if (found != chain.end()) {
        const std::size_t index = std::size_t(found - chain.begin());
        target = backward ? (index + chain.size() - 1) % chain.size() : (index + 1) % chain.size();
    }
    else if (m_focus != nullptr) {
        // The focus is on an item out of the chain: the first one after it (or before it) in the order of the tree.
        std::vector<Item*> order;
        std::vector<Item*> pending{&m_scene.root()};

        while (!pending.empty()) {
            Item* item = pending.back();
            pending.pop_back();
            order.push_back(item);
            const auto children = item->children();

            for (auto child = children.rbegin(); child != children.rend(); ++child) {
                pending.push_back(child->get());
            }
        }

        const auto position = [&](const Item* item) {
            return std::size_t(std::find(order.begin(), order.end(), item) - order.begin());
        };
        const std::size_t focus = position(m_focus);
        target = backward ? chain.size() - 1 : 0;

        for (std::size_t index = 0; index < chain.size(); ++index) {
            const std::size_t at = position(chain[index]);

            if (!backward && at > focus) {
                target = index;
                break;
            }

            if (backward && at < focus) {
                target = index;
            }
        }
    }
    else {
        target = backward ? chain.size() - 1 : 0;
    }

    return setFocus(chain[target], reason);
}

// The items that go.

void InputRouter::itemLeaving(Item& item)
{
    for (Pointer& state : m_pointers) {
        if (state.grabber == &item) {
            state.grabber = nullptr;
            item.pointerCancelled();
        }
    }

    if (m_target == &item) {
        m_target = nullptr;
    }

    if (m_dropTarget == &item) {
        m_dropTarget = nullptr;
        m_dropAction = DropAction::None;
    }

    if (item.m_hovered) {
        item.m_hovered = false;
        std::erase(m_hovered, &item);
        item.hoverChanged();
        item.propertyChanged(ItemProperties::hovered);
    }

    if (m_focus == &item) {
        m_focus = nullptr;
        m_focusVisible = false;
        item.focusChanged(FocusReason::Program);
        item.propertyChanged(ItemProperties::activeFocus);
        item.propertyChanged(ItemProperties::visibleFocus);
        updateTextInput();
    }
}

void InputRouter::itemLost(Item& item)
{
    const auto inside = [&](const Item* other) {
        return other != nullptr && (other == &item || item.isAncestorOf(*other));
    };

    for (std::size_t index = 0; index < m_pointers.size(); ++index) {
        if (inside(m_pointers[index].grabber)) {
            cancelGrab(m_pointers[index]);
        }
    }

    // U26: a drag it took leaves it.
    if (inside(m_dropTarget) && (!m_dropTarget->isEffectivelyVisible() || !m_dropTarget->isEffectivelyEnabled() ||
                                 !m_dropTarget->acceptsDrops() || item.isInputTransparent())) {
        dragLeave();
    }

    // Hidden or disabled: the focus inside it goes (transparent only stops the pointer).
    if (inside(m_focus) && (!item.isEffectivelyVisible() || !item.isEffectivelyEnabled())) {
        setFocusItem(nullptr, FocusReason::Program);
    }

    refreshHover();
}

DropAction InputRouter::dragOver(const DragInfo& drag, Point position)
{
    m_scene.updateLayout();
    std::vector<Item*> targets;
    HitWalker(true, false, targets).walk(m_scene.root(), position);
    std::erase_if(targets, [](const Item* item) { return !item->acceptsDrops(); });
    const auto eventFor = [&](const Item& item) {
        DragEvent event;
        event.drag = &drag;
        event.scenePosition = position;
        event.position = item.mapFromScene(position);
        event.decision->action = drag.defaultAction();
        return event;
    };

    // The one that took it keeps it while it is under the point.
    if (m_dropTarget != nullptr && std::find(targets.begin(), targets.end(), m_dropTarget) != targets.end()) {
        const std::shared_ptr<Item> keep = m_dropTarget->shared_from_this();
        DragEvent event = eventFor(*m_dropTarget);
        m_dropTarget->dragMove(event);

        if (m_dropTarget == keep.get()) {
            m_dropAction = event.accepted() ? event.action() : DropAction::None;
            return m_dropAction;
        }
    }

    dragLeave();

    for (const auto& candidate : held(targets)) {
        if (candidate->scene() != &m_scene) {
            continue;
        }

        DragEvent event = eventFor(*candidate);
        candidate->dragEnter(event);

        if (event.accepted() && candidate->scene() == &m_scene) {
            m_dropTarget = candidate.get();
            m_dropAction = event.action();
            return m_dropAction;
        }
    }

    return DropAction::None;
}

void InputRouter::dragLeave()
{
    if (Item* target = std::exchange(m_dropTarget, nullptr); target != nullptr) {
        m_dropAction = DropAction::None;
        const std::shared_ptr<Item> keep = target->shared_from_this();
        target->dragLeave();
    }
}

DropAction InputRouter::dragDrop(const DragInfo& drag, Point position)
{
    m_lastDrop = DropAction::None;

    if (dragOver(drag, position) == DropAction::None) {
        dragLeave();
        return DropAction::None;
    }

    Item* target = std::exchange(m_dropTarget, nullptr);
    m_dropAction = DropAction::None;
    const std::shared_ptr<Item> keep = target->shared_from_this();
    DragEvent event;
    event.drag = &drag;
    event.scenePosition = position;
    event.position = target->mapFromScene(position);
    event.decision->action = drag.defaultAction();
    target->dragDrop(event);
    m_lastDrop = event.accepted() ? event.action() : DropAction::None;
    return m_lastDrop;
}

} // namespace ikizama::gui
