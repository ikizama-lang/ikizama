// U09: the input without a GPU, with synthetic events in virtual time (DU14): the hit test (rounded and transformed
// shapes, clips, disabled and transparent items, z), the delivery of the presses and the grab, the hover and the
// cursor, the wheel, the keys and the focus (the chain of Tab, scopes, the visible focus), MouseArea (clicks, double
// clicks, drag), Flickable (drag, filters, inertia, the elastic edges, the wheel), ScrollBar, the picking and the
// overlay of the tools (DU15), the translation of the events of SDL, and the input of an application through its queue.
#include "items/flickable.h"
#include "items/mousearea.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/scenehost.h"
#include "items/treedump.h"
#include "window/application.h"
#include "window/sdlinput.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ikizama::gui::tests {

namespace {

template <typename T>
std::shared_ptr<T> add(Item& parent, std::shared_ptr<T> child)
{
    parent.appendChild(child);
    return child;
}

std::shared_ptr<Rectangle> box(Item& parent, Rect geometry, std::string name = {})
{
    auto item = add(parent, std::make_shared<Rectangle>());
    item->setPosition({geometry.x, geometry.y});
    item->setSize({geometry.width, geometry.height});
    item->setName(std::move(name));
    return item;
}

std::shared_ptr<MouseArea> area(Item& parent, Rect geometry, std::string name = {})
{
    auto item = add(parent, std::make_shared<MouseArea>());
    item->setPosition({geometry.x, geometry.y});
    item->setSize({geometry.width, geometry.height});
    item->setName(std::move(name));
    return item;
}

// An item that records what it receives.
class Recorder : public Rectangle
{
public:
    std::vector<std::string> log;
    bool acceptPresses = true;
    bool acceptKeys = false;
    bool text = false;

    [[nodiscard]] bool acceptsTextInput() const override
    {
        return text;
    }

protected:
    void pointerPressed(PointerEvent& event) override
    {
        log.push_back("press " + name());

        if (!acceptPresses) {
            event.ignore();
        }
    }
    void pointerMoved(PointerEvent& event) override
    {
        log.push_back("move " + name() + " " + std::to_string(int(event.position.x)));
    }
    void pointerReleased(PointerEvent& /*event*/) override
    {
        log.push_back("release " + name());
    }
    void pointerCancelled() override
    {
        log.push_back("cancel " + name());
    }
    void hoverChanged() override
    {
        log.push_back(std::string(isHovered() ? "enter " : "leave ") + name());
    }
    void keyPressed(KeyEvent& event) override
    {
        log.push_back("key " + name() + " " + std::to_string(event.key));

        if (!acceptKeys) {
            event.ignore();
        }
    }
    void textInput(TextEvent& event) override
    {
        log.push_back("text " + name() + " " + event.text);
    }
    void focusChanged(FocusReason /*reason*/) override
    {
        log.push_back(std::string(hasActiveFocus() ? "focus " : "blur ") + name());
    }
};

std::shared_ptr<Recorder> recorder(Item& parent, Rect geometry, std::string name)
{
    auto item = add(parent, std::make_shared<Recorder>());
    item->setPosition({geometry.x, geometry.y});
    item->setSize({geometry.width, geometry.height});
    item->setName(std::move(name));
    return item;
}

// A scene of 400x300 and the input of its window.
class Harness
{
public:
    Harness()
    {
        scene.setSize({400, 300});
    }

    void dispatch(InputEvent input)
    {
        scene.input().dispatch(input);
    }
    void move(float x, float y, double time = -1, MouseButtons held = buttons::None)
    {
        PointerInput input;
        input.kind = PointerInput::Kind::Move;
        input.position = {x, y};
        input.buttons = held;
        input.time = time;
        dispatch(input);
    }
    void press(float x, float y, double time = -1, MouseButtons button = buttons::Left)
    {
        m_held |= button;
        PointerInput input;
        input.kind = PointerInput::Kind::Press;
        input.position = {x, y};
        input.button = button;
        input.buttons = m_held;
        input.time = time;
        dispatch(input);
    }
    void release(float x, float y, double time = -1, MouseButtons button = buttons::Left)
    {
        m_held &= MouseButtons(~button);
        PointerInput input;
        input.kind = PointerInput::Kind::Release;
        input.position = {x, y};
        input.button = button;
        input.buttons = m_held;
        input.time = time;
        dispatch(input);
    }
    void drag(float x, float y, double time = -1)
    {
        move(x, y, time, m_held);
    }
    void click(float x, float y, double time = -1)
    {
        press(x, y, time);
        release(x, y, time);
    }
    void key(Key key, Modifiers held = modifiers::None)
    {
        KeyInput input;
        input.key = key;
        input.modifiers = held;
        dispatch(input);
        input.pressed = false;
        dispatch(input);
    }
    void wheel(float x, float y, Point delta, bool precise = false, double time = -1)
    {
        WheelInput input;
        input.position = {x, y};
        input.delta = delta;
        input.precise = precise;
        input.time = time;
        dispatch(input);
    }
    // Frames of virtual time at 60 per second from the time, until the animations stop or the frames run out.
    double frames(double from, int count)
    {
        double time = from;

        for (int index = 0; index < count; ++index) {
            time = from + double(index) / 60.0;
            scene.advance(time);
            SceneDelta delta;
            scene.update(delta);

            if (!scene.hasAnimations()) {
                break;
            }
        }

        return time;
    }
    std::vector<std::string> names(const std::vector<Item*>& items)
    {
        std::vector<std::string> result;

        for (const Item* item : items) {
            result.push_back(item->name().empty() ? std::string(item->typeName()) : item->name());
        }

        return result;
    }

    Scene scene;

private:
    MouseButtons m_held = buttons::None;
};

using Names = std::vector<std::string>;

} // namespace

// The hit test.

TEST(InputTests, HitTestFindsTheTopmostFirst)
{
    Harness harness;
    auto back = area(harness.scene.root(), {0, 0, 200, 200}, "back");
    auto front = area(harness.scene.root(), {50, 50, 100, 100}, "front");
    auto inner = area(*front, {10, 10, 20, 20}, "inner");
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({65, 65})), (Names{"inner", "front", "back"}));
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({100, 100})), (Names{"front", "back"}));
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({10, 10})), (Names{"back"}));
    // A higher z wins over the order of the children; the items that take no input are not targets.
    back->setZ(1);
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({65, 65})), (Names{"back", "inner", "front"}));
    box(harness.scene.root(), {0, 0, 400, 300}, "cover")->setZ(5);
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({65, 65})), (Names{"back", "inner", "front"}));
    EXPECT_TRUE(harness.scene.input().itemsAt({390, 290}).empty());
}

TEST(InputTests, HitTestFollowsShapesTransformsAndClips)
{
    Harness harness;
    // A circle: its corners are outside.
    auto circle = box(harness.scene.root(), {0, 0, 100, 100}, "circle");
    circle->setRadius(50);
    circle->setAcceptedButtons(buttons::Left);
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({50, 50})), (Names{"circle"}));
    EXPECT_TRUE(harness.scene.input().itemsAt({8, 8}).empty());
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({20, 20})), (Names{"circle"}));

    // A rotated square: a diamond.
    auto diamond = area(harness.scene.root(), {200, 0, 100, 100}, "diamond");
    diamond->setRotation(45);
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({250, 50})), (Names{"diamond"}));
    EXPECT_TRUE(harness.scene.input().itemsAt({205, 5}).empty());
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({250, -15})), (Names{"diamond"}));

    // A clip cuts the children of the item; its own shape is not cut.
    auto clipper = box(harness.scene.root(), {0, 150, 100, 100}, "clipper");
    clipper->setClip(true);
    clipper->setRadius(20);
    auto outside = area(*clipper, {80, 80, 60, 60}, "outside");
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({190, 240})), Names{});
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({90, 240})), (Names{"outside"}));
    // In the rounded corner of the clip.
    EXPECT_TRUE(harness.scene.input().itemsAt({98, 248}).empty());
    // A scale of 0 has no point.
    outside->setScale(0);
    EXPECT_TRUE(harness.scene.input().itemsAt({90, 240}).empty());
}

// The hit test leaves out the items whose bounds with their children's miss the point (Item::subtreeBounds(), cached):
// the children outside their parent are found, and the bounds follow the moves, the sizes, the visibility, the
// children added and removed.
TEST(InputTests, HitTestFollowsTheBoundsOfTheSubtrees)
{
    Harness harness;
    auto& input = harness.scene.input();
    auto parent = box(harness.scene.root(), {0, 0, 50, 50}, "parent");
    auto middle = box(*parent, {40, 40, 10, 10}, "middle");
    auto leaf = area(*middle, {100, 100, 20, 20}, "leaf");
    EXPECT_EQ(harness.names(input.itemsAt({150, 150})), (Names{"leaf"}));
    leaf->setX(200);
    EXPECT_TRUE(input.itemsAt({150, 150}).empty());
    EXPECT_EQ(harness.names(input.itemsAt({250, 150})), (Names{"leaf"}));
    middle->setY(100);
    EXPECT_EQ(harness.names(input.itemsAt({250, 210})), (Names{"leaf"}));
    leaf->setSize({100, 20});
    EXPECT_EQ(harness.names(input.itemsAt({330, 210})), (Names{"leaf"}));
    middle->setScale(2);
    EXPECT_TRUE(input.itemsAt({250, 210}).empty());
    middle->setScale(1);
    middle->setVisible(false);
    EXPECT_TRUE(input.itemsAt({250, 210}).empty());
    middle->setVisible(true);
    auto late = area(*leaf, {100, 30, 10, 10}, "late");
    EXPECT_EQ(harness.names(input.itemsAt({345, 235})), (Names{"late"}));
    // Out of the tree, it changes; back in, it is found where it is now.
    parent->removeChild(*middle);
    EXPECT_TRUE(input.itemsAt({250, 210}).empty());
    leaf->setX(0);
    late->setVisible(false);
    parent->appendChild(middle);
    EXPECT_EQ(harness.names(input.itemsAt({45, 205})), (Names{"leaf"}));
    EXPECT_TRUE(input.itemsAt({145, 235}).empty());
    // A clip bounds what is inside it.
    parent->setClip(true);
    EXPECT_TRUE(input.itemsAt({45, 205}).empty());
}

TEST(InputTests, DisabledHiddenAndTransparentItemsLetThePointerThrough)
{
    Harness harness;
    auto under = area(harness.scene.root(), {0, 0, 200, 200}, "under");
    auto over = area(harness.scene.root(), {0, 0, 200, 200}, "over");
    auto child = area(*over, {0, 0, 50, 50}, "child");
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({10, 10})), (Names{"child", "over", "under"}));
    over->setEnabled(false);
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({10, 10})), (Names{"under"}));
    over->setEnabled(true);
    over->setInputTransparent(true);
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({10, 10})), (Names{"under"}));
    over->setInputTransparent(false);
    over->setVisible(false);
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({10, 10})), (Names{"under"}));
    // The picking of the tools sees the disabled and the transparent ones (and the hidden on request).
    over->setVisible(true);
    over->setEnabled(false);
    child->setInputTransparent(true);
    EXPECT_EQ(harness.names(harness.scene.input().pick({10, 10})), (Names{"child", "over", "under", "Item"}));
    over->setVisible(false);
    EXPECT_EQ(harness.names(harness.scene.input().pick({10, 10})), (Names{"under", "Item"}));
    PickOptions options;
    options.hidden = true;
    options.filter = [](const Item& item) {
        return item.typeName() == "MouseArea";
    };
    EXPECT_EQ(harness.names(harness.scene.input().pick({10, 10}, options)), (Names{"child", "over", "under"}));
}

// The presses.

TEST(InputTests, PressGoesDownTheStackUntilAccepted)
{
    Harness harness;
    auto under = recorder(harness.scene.root(), {0, 0, 200, 200}, "under");
    under->setAcceptedButtons(buttons::Left);
    auto over = recorder(harness.scene.root(), {0, 0, 100, 100}, "over");
    over->setAcceptedButtons(buttons::Left);
    over->acceptPresses = false;
    // Right presses are not its buttons.
    harness.press(10, 10, -1, buttons::Right);
    harness.release(10, 10, -1, buttons::Right);
    EXPECT_TRUE(under->log.empty());
    harness.press(10, 10);
    EXPECT_EQ(over->log, (Names{"press over"}));
    EXPECT_EQ(under->log, (Names{"press under"}));
    EXPECT_EQ(harness.scene.input().grabber(), under.get());
    // The grabber gets the moves and the release wherever the pointer goes.
    harness.drag(350, 250);
    harness.release(350, 250);
    EXPECT_EQ(under->log, (Names{"press under", "move under 350", "release under"}));
    EXPECT_EQ(harness.scene.input().grabber(), nullptr);
    EXPECT_EQ(over->log, (Names{"press over"}));
}

TEST(InputTests, GrabIsCancelledWhenTheItemGoes)
{
    Harness harness;
    auto item = recorder(harness.scene.root(), {0, 0, 100, 100}, "item");
    item->setAcceptedButtons(buttons::Left);
    harness.press(10, 10);
    item->setEnabled(false);
    EXPECT_EQ(item->log, (Names{"press item", "cancel item"}));
    harness.release(10, 10);
    EXPECT_EQ(item->log.size(), 2u);

    item->setEnabled(true);
    item->log.clear();
    harness.press(10, 10);
    const std::shared_ptr<Item> held = item;
    item->removeFromParent();
    EXPECT_EQ(item->log, (Names{"press item", "cancel item"}));
    EXPECT_EQ(harness.scene.input().grabber(), nullptr);
    harness.release(10, 10);

    // The window that stops being active cancels what is pressed.
    harness.scene.root().appendChild(item);
    item->log.clear();
    harness.press(10, 10);
    harness.dispatch(WindowFocusInput{false});
    EXPECT_EQ(item->log, (Names{"press item", "cancel item"}));
}

TEST(InputTests, MouseAreaClicksAndDoubleClicks)
{
    Harness harness;
    auto button = area(harness.scene.root(), {10, 10, 100, 40}, "button");
    std::vector<std::string> log;
    button->pressed.connect(
        [&](const PointerEvent& event) { log.push_back("pressed " + std::to_string(event.clicks)); });
    button->released.connect([&](const PointerEvent&) { log.push_back("released"); });
    button->clicked.connect(
        [&](const PointerEvent& event) { log.push_back("clicked " + std::to_string(event.clicks)); });
    button->doubleClicked.connect([&](const PointerEvent&) { log.push_back("double"); });
    button->canceled.connect([&] { log.push_back("canceled"); });

    harness.click(20, 20, 1.0);
    harness.click(22, 21, 1.2);
    // Too late for a third: a new first click.
    harness.click(22, 21, 2.0);
    EXPECT_EQ(log,
              (Names{"pressed 1",
                     "released",
                     "clicked 1",
                     "pressed 2",
                     "released",
                     "clicked 2",
                     "double",
                     "pressed 1",
                     "released",
                     "clicked 1"}));

    // Released outside: no click; still pressed while outside.
    log.clear();
    harness.press(20, 20, 3.0);
    EXPECT_TRUE(button->isPressed());
    EXPECT_TRUE(button->containsPointer());
    harness.drag(300, 200, 3.1);
    EXPECT_FALSE(button->containsPointer());
    harness.release(300, 200, 3.2);
    EXPECT_EQ(log, (Names{"pressed 1", "released"}));
    EXPECT_FALSE(button->isPressed());

    // Hidden while pressed: cancelled.
    log.clear();
    harness.press(20, 20, 4.0);
    button->setVisible(false);
    harness.release(20, 20, 4.1);
    EXPECT_EQ(log, (Names{"pressed 1", "canceled"}));
}

TEST(InputTests, MouseAreaDragsItsTarget)
{
    Harness harness;
    auto knob = box(harness.scene.root(), {50, 50, 40, 40}, "knob");
    auto handle = area(*knob, {0, 0, 40, 40}, "handle");
    DragOptions drag;
    drag.target = knob;
    drag.axis = DragAxis::X;
    drag.minimumX = 0;
    drag.maximumX = 200;
    handle->setDrag(drag);
    int clicks = 0;
    handle->clicked.connect([&](const PointerEvent&) { ++clicks; });
    harness.press(60, 60);
    // Under the threshold nothing moves.
    harness.drag(65, 60);
    EXPECT_EQ(knob->x(), 50);
    harness.drag(80, 90);
    EXPECT_TRUE(handle->isDragging());
    // From where the threshold was crossed, only along x.
    harness.drag(130, 120);
    EXPECT_EQ(knob->x(), 100);
    EXPECT_EQ(knob->y(), 50);
    harness.drag(900, 120);
    EXPECT_EQ(knob->x(), 200);
    harness.release(900, 120);
    EXPECT_FALSE(handle->isDragging());
    // A drag is not a click.
    EXPECT_EQ(clicks, 0);
}

// The hover and the cursor.

TEST(InputTests, HoverFollowsTheTopmostItemAndItsAncestors)
{
    Harness harness;
    auto card = recorder(harness.scene.root(), {0, 0, 200, 200}, "card");
    card->setAcceptsHover(true);
    auto button = recorder(*card, {20, 20, 50, 50}, "button");
    button->setAcceptsHover(true);
    auto cover = recorder(harness.scene.root(), {150, 150, 100, 100}, "cover");
    cover->setAcceptsHover(true);

    harness.move(30, 30);
    EXPECT_TRUE(card->isHovered());
    EXPECT_TRUE(button->isHovered());
    harness.move(100, 100);
    EXPECT_TRUE(card->isHovered());
    EXPECT_FALSE(button->isHovered());
    // Over the cover the card under it is not hovered (a sibling, not an ancestor).
    harness.move(160, 160);
    EXPECT_FALSE(card->isHovered());
    EXPECT_TRUE(cover->isHovered());
    PointerInput leave;
    leave.kind = PointerInput::Kind::Leave;
    harness.dispatch(leave);
    EXPECT_FALSE(cover->isHovered());
    EXPECT_EQ(card->log, (Names{"enter card", "leave card"}));
    EXPECT_EQ(button->log, (Names{"enter button", "leave button"}));

    // An item that moves under a still mouse: the hover follows at the next frame.
    harness.move(300, 20);
    EXPECT_FALSE(card->isHovered());
    card->setX(250);
    SceneDelta delta;
    harness.scene.update(delta);
    EXPECT_TRUE(card->isHovered());
}

TEST(InputTests, CursorComesFromTheItemUnderTheMouse)
{
    Harness harness;
    std::vector<CursorShape> cursors;
    harness.scene.input().setOnCursor([&](CursorShape cursor) { cursors.push_back(cursor); });
    auto link = area(harness.scene.root(), {0, 0, 100, 50}, "link");
    link->setCursor(CursorShape::PointingHand);
    // A child without a cursor of its own takes its parent's.
    auto inner = area(*link, {10, 10, 20, 20}, "inner");
    harness.move(15, 15);
    EXPECT_EQ(harness.scene.input().cursor(), CursorShape::PointingHand);
    harness.move(200, 200);
    EXPECT_EQ(harness.scene.input().cursor(), CursorShape::Arrow);
    // The grabber keeps its cursor wherever the mouse goes.
    harness.press(15, 15);
    harness.drag(300, 250);
    EXPECT_EQ(harness.scene.input().cursor(), CursorShape::PointingHand);
    harness.release(300, 250);
    EXPECT_EQ(harness.scene.input().cursor(), CursorShape::Arrow);
    EXPECT_EQ(cursors,
              (std::vector<CursorShape>{
                  CursorShape::PointingHand, CursorShape::Arrow, CursorShape::PointingHand, CursorShape::Arrow}));
    // A change of the cursor under the mouse is told at once.
    harness.move(15, 15);
    inner->setCursor(CursorShape::IBeam);
    EXPECT_EQ(harness.scene.input().cursor(), CursorShape::IBeam);
}

// The focus and the keys.

TEST(InputTests, TabMovesAlongTheChain)
{
    Harness harness;
    auto first = recorder(harness.scene.root(), {0, 0, 50, 20}, "first");
    auto group = add(harness.scene.root(), std::make_shared<Item>());
    auto second = recorder(*group, {0, 30, 50, 20}, "second");
    auto skipped = recorder(*group, {0, 60, 50, 20}, "skipped");
    auto third = recorder(harness.scene.root(), {0, 90, 50, 20}, "third");

    for (const auto& item : {first, second, skipped, third}) {
        item->setFocusPolicy(FocusPolicy::Strong);
    }

    skipped->setVisible(false);
    InputRouter& input = harness.scene.input();
    EXPECT_EQ(harness.names(input.tabChain()), (Names{"first", "second", "third"}));

    harness.key(keys::Tab);
    EXPECT_EQ(input.focusItem(), first.get());
    EXPECT_TRUE(first->hasActiveFocus());
    EXPECT_TRUE(first->hasVisibleFocus());
    harness.key(keys::Tab);
    harness.key(keys::Tab);
    EXPECT_EQ(input.focusItem(), third.get());
    // Around to the start, and back with Shift.
    harness.key(keys::Tab);
    EXPECT_EQ(input.focusItem(), first.get());
    harness.key(keys::Tab, modifiers::Shift);
    EXPECT_EQ(input.focusItem(), third.get());
    // An explicit order.
    first->setTabNext(third);
    first->forceActiveFocus();
    harness.key(keys::Tab);
    EXPECT_EQ(input.focusItem(), third.get());
    harness.key(keys::Tab, modifiers::Shift);
    EXPECT_EQ(input.focusItem(), first.get());
    // Ctrl+Tab is not navigation.
    harness.key(keys::Tab, modifiers::Control);
    EXPECT_EQ(input.focusItem(), first.get());
    // An item that takes Tab keeps the focus.
    first->acceptKeys = true;
    harness.key(keys::Tab);
    EXPECT_EQ(input.focusItem(), first.get());
    EXPECT_EQ(first->log.back(), "key first 9");
}

TEST(InputTests, KeysGoUpFromTheFocusItem)
{
    Harness harness;
    auto outer = recorder(harness.scene.root(), {0, 0, 200, 200}, "outer");
    auto inner = recorder(*outer, {0, 0, 50, 50}, "inner");
    inner->setFocusPolicy(FocusPolicy::Strong);
    inner->forceActiveFocus();
    outer->acceptKeys = true;
    harness.key(keys::Escape);
    EXPECT_EQ(inner->log, (Names{"focus inner", "key inner 27"}));
    EXPECT_EQ(outer->log, (Names{"key outer 27"}));
    // The text goes to the focus item; the text input of the window follows its item.
    std::vector<bool> textInput;
    harness.scene.input().setOnTextInput([&](const TextInputState& state) { textInput.push_back(state.enabled); });
    inner->text = true;
    outer->forceActiveFocus();
    inner->forceActiveFocus();
    harness.dispatch(TextInput::split("か").front());
    EXPECT_EQ(inner->log.back(), "text inner か");
    outer->forceActiveFocus();
    EXPECT_EQ(textInput, (std::vector<bool>{true, false}));
}

TEST(InputTests, ClickGivesTheFocusWithoutShowingIt)
{
    Harness harness;
    auto field = recorder(harness.scene.root(), {0, 0, 200, 40}, "field");
    field->setFocusPolicy(FocusPolicy::Click);
    // A press on a child that takes no focus focuses the first ancestor that does.
    auto icon = area(*field, {5, 5, 20, 20}, "icon");
    auto tabOnly = recorder(harness.scene.root(), {0, 100, 200, 40}, "tabOnly");
    tabOnly->setFocusPolicy(FocusPolicy::Tab);
    InputRouter& input = harness.scene.input();
    harness.click(10, 10);
    EXPECT_EQ(input.focusItem(), field.get());
    EXPECT_TRUE(field->hasActiveFocus());
    EXPECT_FALSE(field->hasVisibleFocus());
    // A press on nothing that takes it keeps the focus where it is (as Qt).
    harness.click(100, 120);
    EXPECT_EQ(input.focusItem(), field.get());
    // From the keyboard it is visible; a later click hides it.
    harness.key(keys::Tab);
    EXPECT_EQ(input.focusItem(), tabOnly.get());
    EXPECT_TRUE(tabOnly->hasVisibleFocus());
    harness.click(100, 10);
    EXPECT_FALSE(field->hasVisibleFocus());
    // The program after a key shows it, after a click not.
    harness.key(keys::character('a'));
    tabOnly->forceActiveFocus();
    EXPECT_TRUE(tabOnly->hasVisibleFocus());
    harness.click(100, 10);
    tabOnly->forceActiveFocus();
    EXPECT_FALSE(tabOnly->hasVisibleFocus());
    // An inactive window: the item keeps the focus, not the active focus.
    harness.dispatch(WindowFocusInput{false});
    EXPECT_TRUE(tabOnly->hasFocus());
    EXPECT_FALSE(tabOnly->hasActiveFocus());
    harness.dispatch(WindowFocusInput{true});
    EXPECT_TRUE(tabOnly->hasActiveFocus());
    // Hidden, it loses it.
    tabOnly->setVisible(false);
    EXPECT_EQ(input.focusItem(), nullptr);
    EXPECT_EQ(tabOnly->log.back(), "blur tabOnly");
    // Disabled items cannot take it.
    field->setEnabled(false);
    field->forceActiveFocus();
    EXPECT_EQ(input.focusItem(), nullptr);
}

TEST(InputTests, FocusScopesRememberTheirItem)
{
    Harness harness;
    auto before = recorder(harness.scene.root(), {0, 0, 50, 20}, "before");
    auto scope = add(harness.scene.root(), std::make_shared<Item>());
    scope->setFocusScope(true);
    auto a = recorder(*scope, {0, 30, 50, 20}, "a");
    auto b = recorder(*scope, {0, 60, 50, 20}, "b");

    for (const auto& item : {before, a, b}) {
        item->setFocusPolicy(FocusPolicy::Strong);
    }

    InputRouter& input = harness.scene.input();
    // A scope that never had the focus gives it to its first item of the chain.
    scope->forceActiveFocus();
    EXPECT_EQ(input.focusItem(), a.get());
    b->forceActiveFocus();
    before->forceActiveFocus();
    EXPECT_EQ(scope->scopedFocusItem(), b.get());
    scope->forceActiveFocus();
    EXPECT_EQ(input.focusItem(), b.get());
    // The item it remembers gone: the first again.
    b->removeFromParent();
    before->forceActiveFocus();
    scope->forceActiveFocus();
    EXPECT_EQ(input.focusItem(), a.get());
}

TEST(InputTests, TreeShowsTheStatesOfTheInput)
{
    Harness harness;
    auto button = area(harness.scene.root(), {10, 10, 100, 40}, "button");
    button->setHoverEnabled(true);
    button->setCursor(CursorShape::PointingHand);
    button->setFocusPolicy(FocusPolicy::Strong);
    harness.move(20, 20);
    harness.press(20, 20);
    button->forceActiveFocus(FocusReason::Tab);
    TreeDumpOptions options;
    options.properties = true;
    EXPECT_EQ(dumpTree(harness.scene.root(), options),
              "@1 Item [0,0 400x300]\n"
              "  @2 MouseArea #button [10,10 100x40] focused visible-focus hovered pressed cursor=pointing-hand "
              "focusPolicy=strong hoverEnabled=true\n");
}

// Flickable.

namespace {

// A Flickable of 200x200 at (0, 0) with a column of rows 50 high, each a MouseArea.
struct List
{
    std::shared_ptr<Flickable> flickable;
    std::vector<std::shared_ptr<MouseArea>> rows;
    std::vector<std::string> clicks;
};

List list(Harness& harness, int rows)
{
    List result;
    result.flickable = add(harness.scene.root(), std::make_shared<Flickable>());
    result.flickable->setSize({200, 200});
    result.flickable->setDirection(FlickDirection::Vertical);

    for (int index = 0; index < rows; ++index) {
        auto row =
            area(result.flickable->contentItem(), {0, float(index) * 50, 200, 50}, "row" + std::to_string(index));
        row->clicked.connect(
            [&clicks = result.clicks, index](const PointerEvent&) { clicks.push_back("row" + std::to_string(index)); });
        result.rows.push_back(row);
    }

    harness.scene.updateLayout();
    return result;
}

} // namespace

TEST(InputTests, FlickableTakesTheDragFromItsChildren)
{
    Harness harness;
    List list = tests::list(harness, 20);
    Flickable& flickable = *list.flickable;
    EXPECT_EQ(flickable.contentHeight(), 1000);
    EXPECT_EQ(flickable.maximumContentY(), 800);
    // A click on a row is the row's.
    harness.click(100, 75, 0);
    EXPECT_EQ(list.clicks, (Names{"row1"}));

    // A drag: the row is cancelled, the Flickable scrolls (from where the threshold was crossed).
    bool canceled = false;
    list.rows[1]->canceled.connect([&] { canceled = true; });
    harness.press(100, 75, 1.0);
    harness.drag(100, 70, 1.01);
    EXPECT_FALSE(flickable.isDragging());
    harness.drag(100, 60, 1.02);
    EXPECT_TRUE(flickable.isDragging());
    EXPECT_TRUE(canceled);
    EXPECT_EQ(harness.scene.input().grabber(), &flickable);
    harness.drag(100, 20, 1.03);
    EXPECT_FLOAT_EQ(flickable.contentY(), 40);
    // Still before the release: no flick.
    harness.release(100, 20, 1.5);
    EXPECT_FALSE(flickable.isMoving());
    EXPECT_EQ(list.clicks, (Names{"row1"}));
    EXPECT_FLOAT_EQ(list.rows[0]->mapToScene({0, 0}).y, -40);
    // The tree shows where the view is.
    TreeDumpOptions options;
    options.properties = true;
    const std::string tree = dumpTree(flickable, options);
    EXPECT_NE(tree.find("Flickable [0,0 200x200] clip=true contentX=0 contentY=40 contentWidth=200 contentHeight=1000"),
              std::string::npos)
        << tree;
}

TEST(InputTests, FlickContinuesWithInertiaInVirtualTime)
{
    Harness harness;
    List list = tests::list(harness, 100);
    Flickable& flickable = *list.flickable;
    // 200 units up in 0.1 s: 2000 units per second.
    harness.press(100, 190, 0);

    for (int step = 1; step <= 10; ++step) {
        harness.drag(100, 190 - float(step) * 20, step * 0.01);
    }

    const float atRelease = flickable.contentY();
    harness.release(100, -10, 0.1);
    EXPECT_TRUE(flickable.isFlicking());
    EXPECT_NEAR(flickable.velocity().y, 2000, 1);
    const double end = harness.frames(0.1, 600);
    EXPECT_FALSE(flickable.isMoving());
    // The decay is exponential: the flick travels velocity × 0.4 s.
    EXPECT_NEAR(flickable.contentY(), atRelease + 800, 2);
    EXPECT_GT(end, 1.5);
    EXPECT_LT(end, 3.5);
    // A press stops a flick, and is no click for the row under it.
    harness.release(100, 100, 4.0);
    flickable.flick({0, -1500});
    harness.frames(4.0, 3);
    EXPECT_TRUE(flickable.isFlicking());
    harness.click(100, 100, 4.1);
    EXPECT_FALSE(flickable.isFlicking());
    EXPECT_TRUE(list.clicks.empty());
}

TEST(InputTests, FlickableEdgesAreElastic)
{
    Harness harness;
    List list = tests::list(harness, 20);
    Flickable& flickable = *list.flickable;
    // Pulled down 200 past the top in a view of 200: (1 - 1 / (200 × 0.55 / 200 + 1)) × 200.
    harness.press(100, 10, 0);
    harness.drag(100, 20, 0.01);
    harness.drag(100, 220, 0.02);
    EXPECT_NEAR(flickable.contentY(), -(1 - 1 / 1.55f) * 200, 0.01f);
    harness.release(100, 220, 0.5);
    EXPECT_TRUE(flickable.isFlicking());
    harness.frames(0.5, 120);
    EXPECT_FALSE(flickable.isMoving());
    EXPECT_EQ(flickable.contentY(), 0);

    // A flick past the bottom overshoots, then springs back to it.
    flickable.setContentPosition({0, 700});
    flickable.flick({0, 3000});
    float furthest = 0;

    for (int frame = 0; frame < 300 && (frame == 0 || flickable.isMoving()); ++frame) {
        harness.frames(2 + frame / 60.0, 1);
        furthest = std::max(furthest, flickable.contentY());
    }

    EXPECT_GT(furthest, 810);
    EXPECT_EQ(flickable.contentY(), 800);

    // StopAtBounds: neither.
    flickable.setBoundsBehavior(BoundsBehavior::StopAtBounds);
    harness.press(100, 10, 10);
    harness.drag(100, 30, 10.01);
    harness.drag(100, 300, 10.02);
    EXPECT_EQ(flickable.contentY(), 800 - 270);
    harness.release(100, 300, 10.5);
    flickable.setContentPosition({0, 700});
    flickable.flick({0, 3000});
    float maximum = 0;

    for (int frame = 0; frame < 300 && (frame == 0 || flickable.isMoving()); ++frame) {
        harness.frames(11 + frame / 60.0, 1);
        maximum = std::max(maximum, flickable.contentY());
    }

    EXPECT_EQ(maximum, 800);
}

TEST(InputTests, WheelScrollsInStepsAndPassesAtTheEdge)
{
    Harness harness;
    auto outer = add(harness.scene.root(), std::make_shared<Flickable>());
    outer->setSize({400, 300});
    outer->setContentHeight(1000);
    auto inner = add(outer->contentItem(), std::make_shared<Flickable>());
    inner->setSize({200, 200});
    inner->setContentHeight(400);
    harness.scene.updateLayout();
    // Two steps down of the inner one, animated to the target.
    harness.wheel(50, 50, {0, -1}, false, 0);
    harness.wheel(50, 50, {0, -1}, false, 0);
    EXPECT_TRUE(inner->isFlicking());
    harness.frames(0, 120);
    EXPECT_EQ(inner->contentY(), 96);
    EXPECT_EQ(outer->contentY(), 0);
    // A trackpad moves at once.
    harness.wheel(50, 50, {0, -0.5f}, true, 3);
    EXPECT_EQ(inner->contentY(), 120);
    // Up at the top, the inner one lets the wheel go to the outer one, which is at its top too: nobody takes it.
    inner->setContentPosition({0, 0});
    harness.wheel(50, 50, {0, 1}, false, 4);
    EXPECT_FALSE(inner->isFlicking());
    EXPECT_FALSE(outer->isFlicking());
    // Down at the bottom of the inner one: the outer one scrolls.
    inner->setContentPosition({0, 200});
    harness.wheel(50, 50, {0, -1}, false, 5);
    EXPECT_FALSE(inner->isFlicking());
    EXPECT_TRUE(outer->isFlicking());
}

// U21b: a scroll asked while another runs goes on from where that one was going.
TEST(InputTests, ScrollByGoesOnFromWhereTheViewIsGoing)
{
    Harness harness;
    List list = tests::list(harness, 20);
    Flickable& flickable = *list.flickable;
    flickable.scrollBy({0, 100});
    harness.frames(0, 3);
    EXPECT_TRUE(flickable.isFlicking());
    EXPECT_LT(flickable.contentY(), 100);
    flickable.scrollBy({0, 100});
    harness.frames(0.05, 240);
    EXPECT_FALSE(flickable.isMoving());
    EXPECT_EQ(flickable.contentY(), 200);
    // Inside the bounds.
    flickable.scrollBy({0, 5000});
    harness.frames(5, 240);
    EXPECT_EQ(flickable.contentY(), 800);
}

// U21b: right to left the content starts at the right: the view starts there, keeps its distance from the right end
// when the sizes change, and the wheel turned sideways goes towards the left.
TEST(InputTests, MirroredFlickableStartsAtTheRight)
{
    Harness harness;
    auto flickable = add(harness.scene.root(), std::make_shared<Flickable>());
    flickable->setLayoutDirection(LayoutDirection::RightToLeft);
    flickable->setSize({200, 100});
    flickable->setContentWidth(500);
    flickable->setContentHeight(100);
    harness.scene.updateLayout();
    EXPECT_EQ(flickable->contentX(), 300);
    flickable->setWidth(250);
    harness.scene.updateLayout();
    EXPECT_EQ(flickable->contentX(), 250);
    // 150 from the right end, and still after the content grows.
    flickable->setContentPosition({100, 0});
    flickable->setContentWidth(600);
    harness.scene.updateLayout();
    EXPECT_EQ(flickable->contentX(), 200);
    // A step down of the wheel: towards the end of the content, at its left.
    harness.wheel(100, 50, {0, -1}, true, 1);
    EXPECT_EQ(flickable->contentX(), 200 - flickable->wheelStep());
    // Left to right again: what was seen from the right end is seen from the left one.
    flickable->setContentPosition({350, 0});
    flickable->setLayoutDirection(LayoutDirection::LeftToRight);
    harness.scene.updateLayout();
    EXPECT_EQ(flickable->contentX(), 0);
    harness.wheel(100, 50, {0, -1}, true, 2);
    EXPECT_EQ(flickable->contentX(), flickable->wheelStep());
}

namespace {

class LessMotion : public SceneHost
{
public:
    [[nodiscard]] bool reducedMotion() const override
    {
        return true;
    }
};

} // namespace

// U21b: when the user asks for less motion, what the program scrolls (and the wheel) goes there at once.
TEST(InputTests, ScrollsAtOnceWithLessMotion)
{
    Harness harness;
    LessMotion host;
    harness.scene.setHost(&host);
    List list = tests::list(harness, 20);
    Flickable& flickable = *list.flickable;
    flickable.scrollTo({0, 300});
    EXPECT_FALSE(flickable.isMoving());
    EXPECT_EQ(flickable.contentY(), 300);
    harness.wheel(100, 100, {0, -1}, false, 1);
    EXPECT_FALSE(flickable.isMoving());
    EXPECT_EQ(flickable.contentY(), 348);
    // The focus brings an item into view at once too.
    list.rows[19]->setFocusPolicy(FocusPolicy::Strong);
    list.rows[19]->forceActiveFocus(FocusReason::Tab);
    EXPECT_FALSE(flickable.isMoving());
    EXPECT_EQ(flickable.contentY(), 800);
    // The edges that something over the view covers are left out (the room of 10 and the padding): rows 500 to 550.
    flickable.setScrollPadding(30);
    list.rows[10]->setFocusPolicy(FocusPolicy::Strong);
    list.rows[10]->forceActiveFocus(FocusReason::Tab);
    EXPECT_EQ(flickable.contentY(), 460);
    harness.scene.setHost(nullptr);
}

TEST(InputTests, ScrollBarFollowsAndScrollsItsFlickable)
{
    Harness harness;
    List list = tests::list(harness, 20);
    auto bar = add(harness.scene.root(), std::make_shared<ScrollBar>(Orientation::Vertical));
    bar->setPosition({190, 0});
    bar->setHeight(200);
    bar->setFlickable(list.flickable);
    EXPECT_TRUE(bar->isVisible());
    // The thumb is the view in the content: 200 of 1000.
    EXPECT_EQ(bar->thumbRect(), (Rect{0, 0, 10, 40}));
    list.flickable->setContentPosition({0, 400});
    EXPECT_EQ(bar->thumbRect(), (Rect{0, 80, 10, 40}));
    // Dragging the thumb.
    harness.press(195, 90, 0);
    harness.drag(195, 170, 0.1);
    EXPECT_EQ(list.flickable->contentY(), 800);
    harness.release(195, 170, 0.2);
    EXPECT_TRUE(list.clicks.empty());
    // A press on the track scrolls a page towards it.
    harness.click(195, 10, 1);
    harness.frames(1, 120);
    EXPECT_EQ(list.flickable->contentY(), 800 - 180);
    // No scrolling, no bar.
    list.flickable->setContentHeight(150);
    harness.scene.updateLayout();
    EXPECT_FALSE(bar->isVisible());
}

// The overlay and the animations.

TEST(InputTests, OverlayIsOutOfTheTreeAndOfTheInput)
{
    Harness harness;
    auto under = area(harness.scene.root(), {0, 0, 100, 100}, "under");
    auto selection = area(harness.scene.overlay(), {0, 0, 400, 300}, "selection");
    EXPECT_EQ(harness.scene.overlay().width(), 400);
    EXPECT_EQ(harness.names(harness.scene.input().itemsAt({10, 10})), (Names{"under"}));
    EXPECT_EQ(harness.names(harness.scene.input().pick({10, 10})), (Names{"under", "Item"}));
    EXPECT_EQ(dumpTree(harness.scene.root()), "@1 Item [0,0 400x300]\n  @2 MouseArea #under [0,0 100x100]\n");
    EXPECT_EQ(selection->reference(), 0u);
    EXPECT_EQ(harness.scene.itemCount(), 2u);
    // Its node is the overlay of the scene graph, drawn over the root.
    SceneDelta delta;
    harness.scene.update(delta);
    SceneGraph graph;
    graph.apply(delta);
    EXPECT_EQ(graph.overlay(), harness.scene.overlay().node());
    EXPECT_NE(graph.node(selection->node()), nullptr);
}

TEST(InputTests, AnimationsRunAtTheTimeOfTheFrames)
{
    class Animated : public Item
    {
    public:
        std::vector<double> times;
        int remaining = 3;

        void start()
        {
            requestAnimation();
        }

    protected:
        void animate(double seconds) override
        {
            times.push_back(seconds);

            if (--remaining > 0) {
                requestAnimation();
            }
        }
    };
    Harness harness;
    auto item = std::make_shared<Animated>();
    item->start();
    // Asked before it is in a scene: it runs once it is in one.
    harness.scene.root().appendChild(item);
    EXPECT_TRUE(harness.scene.hasAnimations());

    for (int frame = 0; frame < 5; ++frame) {
        harness.scene.advance(frame * 0.5);
    }

    EXPECT_EQ(item->times, (std::vector<double>{0, 0.5, 1}));
    EXPECT_FALSE(harness.scene.hasAnimations());
    // An item that leaves the scene stops.
    item->remaining = 5;
    item->start();
    item->removeFromParent();
    EXPECT_FALSE(harness.scene.hasAnimations());
}

// The events of SDL.

namespace {

// The one input of an event, if there is one.
std::optional<InputEvent> translate(SdlInputTranslator& translator, const SDL_Event& event, float toLogical = 1)
{
    std::vector<InputEvent> inputs;
    translator.translate(event, toLogical, {400, 300}, inputs);

    if (inputs.size() != 1) {
        return std::nullopt;
    }

    return inputs.front();
}

} // namespace

TEST(InputTests, EventsOfSdlBecomeInput)
{
    SdlInputTranslator translator(1'000'000'000);
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.windowID = 7;
    event.button.button = SDL_BUTTON_RIGHT;
    event.button.down = true;
    event.button.clicks = 2;
    event.button.x = 30;
    event.button.y = 40;
    event.button.timestamp = 1'500'000'000;
    EXPECT_EQ(SdlInputTranslator::windowOf(event), 7u);
    auto input = translate(translator, event, 0.5f);
    ASSERT_TRUE(input.has_value());
    const auto& pointer = std::get<PointerInput>(*input);
    EXPECT_EQ(pointer.kind, PointerInput::Kind::Press);
    EXPECT_EQ(pointer.button, buttons::Right);
    EXPECT_NE(pointer.buttons & buttons::Right, 0);
    EXPECT_EQ(pointer.clicks, 2);
    EXPECT_EQ(pointer.position, (Point{15, 20}));
    EXPECT_DOUBLE_EQ(pointer.time, 0.5);

    // The copies of touches as mouse events are dropped; the touches are normalized to the window.
    event.button.which = SDL_TOUCH_MOUSEID;
    EXPECT_FALSE(translate(translator, event, 1).has_value());
    SDL_Event finger{};
    finger.type = SDL_EVENT_FINGER_DOWN;
    finger.tfinger.fingerID = 3;
    finger.tfinger.x = 0.5f;
    finger.tfinger.y = 0.25f;
    const auto touch = std::get<PointerInput>(*translate(translator, finger, 1));
    EXPECT_EQ(touch.type, PointerType::Touch);
    EXPECT_EQ(touch.id, 3u);
    EXPECT_EQ(touch.position, (Point{200, 75}));

    // The wheel: flipped back, fractions are precise.
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = 1;
    wheel.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    auto steps = std::get<WheelInput>(*translate(translator, wheel, 1));
    EXPECT_EQ(steps.delta, (Point{0, -1}));
    EXPECT_FALSE(steps.precise);
    wheel.wheel.y = 0.25f;
    wheel.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    steps = std::get<WheelInput>(*translate(translator, wheel, 1));
    EXPECT_TRUE(steps.precise);

    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_TAB;
    key.key.mod = SDL_KMOD_LSHIFT;
    key.key.down = true;
    const auto tab = std::get<KeyInput>(*translate(translator, key, 1));
    EXPECT_EQ(tab.key, keys::Tab);
    EXPECT_EQ(tab.modifiers, modifiers::Shift);
    EXPECT_TRUE(tab.pressed);

    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    EXPECT_FALSE(std::get<WindowFocusInput>(*translate(translator, focus, 1)).active);
    SDL_Event other{};
    other.type = SDL_EVENT_WINDOW_MOVED;
    EXPECT_EQ(SdlInputTranslator::windowOf(other), 0u);

    // A long text comes in pieces cut between characters.
    std::string long_;

    for (int index = 0; index < 30; ++index) {
        long_ += "語";
    }

    SDL_Event text{};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.text = long_.c_str();
    std::vector<InputEvent> inputs;
    translator.translate(text, 1, {400, 300}, inputs);
    ASSERT_EQ(inputs.size(), 2u);
    EXPECT_EQ(std::get<TextInput>(inputs[0]).text().size(), 63u);
    EXPECT_EQ(std::string(std::get<TextInput>(inputs[0]).text()) + std::string(std::get<TextInput>(inputs[1]).text()),
              long_);
}

// The input of an application goes through the queue of its VM thread (DU14).

namespace {

class ClickLogic : public Logic
{
public:
    std::atomic<int> clicks{0};
    std::atomic<bool> built{false};

    void frame(VmThread& thread, const FrameTime& /*time*/) override
    {
        if (built) {
            return;
        }

        Scene* scene = thread.scene(1);
        auto button = std::make_shared<MouseArea>();
        button->setSize({100, 50});
        button->setCursor(CursorShape::PointingHand);
        button->clicked.connect([this](const PointerEvent&) { ++clicks; });
        scene->root().appendChild(button);
        built = true;
    }
};

} // namespace

TEST(InputTests, ApplicationInputGoesThroughTheQueue)
{
    ApplicationOptions options;
    options.headless = true;
    options.gpu = false;
    options.windows.push_back({"input", 200, 100, true});
    options.log = [](LogLevel, std::string_view) {
    };
    auto logic = std::make_unique<ClickLogic>();
    ClickLogic& clicks = *logic;
    Application application(options, std::move(logic));
    std::string error;
    ASSERT_TRUE(application.start(error)) << error;
    application.iterate();
    application.iterate();
    ASSERT_TRUE(clicks.built);
    PointerInput input;
    input.position = {50, 25};
    application.postInput(1, input);
    input.kind = PointerInput::Kind::Press;
    input.button = buttons::Left;
    input.buttons = buttons::Left;
    application.postInput(1, input);
    input.kind = PointerInput::Kind::Release;
    input.buttons = buttons::None;
    application.postInput(1, input);

    // The commands of the VM thread (the cursor) arrive with the next iterations.
    for (int iteration = 0;
         iteration < 20 && (clicks.clicks == 0 || application.cursor(1) != CursorShape::PointingHand);
         ++iteration) {
        application.iterate();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    EXPECT_EQ(clicks.clicks, 1);
    EXPECT_EQ(application.cursor(1), CursorShape::PointingHand);
    application.shutdown();
}

// U21: the item that takes the focus from the keyboard is scrolled into view, with a margin; one that takes it from a
// click is not.
TEST(InputTests, FocusFromTheKeyboardScrollsIntoView)
{
    Harness harness;
    const List rows = list(harness, 10);
    Flickable& flickable = *rows.flickable;

    for (const auto& row : rows.rows) {
        row->setFocusPolicy(FocusPolicy::Strong);
    }

    rows.rows[0]->forceActiveFocus(FocusReason::Pointer);
    rows.rows[6]->forceActiveFocus(FocusReason::Pointer);
    double time = harness.frames(0, 10);
    EXPECT_EQ(flickable.contentY(), 0);
    rows.rows[5]->forceActiveFocus(FocusReason::Tab);
    time = harness.frames(time + 1, 300);
    // Its end (300) and the margin at the end of the view (200).
    EXPECT_NEAR(flickable.contentY(), 110, 0.5);
    rows.rows[1]->forceActiveFocus(FocusReason::Backtab);
    time = harness.frames(time + 1, 300);
    EXPECT_NEAR(flickable.contentY(), 40, 0.5);
    // In view already: nothing moves.
    rows.rows[2]->forceActiveFocus(FocusReason::Tab);
    time = harness.frames(time + 1, 300);
    EXPECT_NEAR(flickable.contentY(), 40, 0.5);
}

} // namespace ikizama::gui::tests
