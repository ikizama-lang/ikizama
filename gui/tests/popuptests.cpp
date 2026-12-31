// U24: the popups without scripts nor a GPU: where one goes around its item, the focus, the keys and the presses while it is
// open, the overlays, the popups that leave the window in one of their own (and come back when the system has none), the
// windows that belong to others and the modal ones, the dialogs of the system.
#include "items/inputrouter.h"
#include "items/popup.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/scenehost.h"
#include "scriptrun.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::tests {

namespace {

constexpr Rect Bounds{0, 0, 200, 100};

PopupPlacement place(
    Rect anchor, Size size, PopupSide side, Alignment alignment = Alignment::Start, bool mirrored = false)
{
    return placePopup(anchor, size, side, alignment, 4, Bounds, mirrored);
}

// A host with windows for the popups: a scene each, on a screen larger than the window.
class PopupHost final : public SceneHost
{
public:
    [[nodiscard]] Rect screenArea(const Scene&) const override
    {
        return {-500, -500, 1500, 1500};
    }
    Scene* openPopupWindow(Scene&, PopupBase&, const Rect& where, bool) override
    {
        area = where;
        scene = std::make_unique<Scene>();
        scene->setHost(this);
        return scene.get();
    }
    bool placePopupWindow(Scene& popup, const Rect& where) override
    {
        popup.setSize({where.width, where.height});
        return std::exchange(area, where) != where;
    }
    void closePopupWindow(Scene&) override
    {
        ++closed;
        gone = std::move(scene);
    }

    std::unique_ptr<Scene> scene;
    // The last one closed: kept, as the thread of an application does, while its events are handled.
    std::unique_ptr<Scene> gone;
    Rect area;
    int closed = 0;
};

std::shared_ptr<Rectangle> box(float width, float height, FocusPolicy policy = FocusPolicy::None)
{
    auto item = std::make_shared<Rectangle>();
    item->setSize({width, height});
    item->setFocusPolicy(policy);

    if (policy != FocusPolicy::None) {
        item->setAcceptedButtons(buttons::Left);
    }

    return item;
}

void press(Scene& scene, Point point)
{
    PointerInput input;
    input.kind = PointerInput::Kind::Press;
    input.position = point;
    input.button = buttons::Left;
    input.buttons = buttons::Left;
    scene.input().dispatch(input);
    input.kind = PointerInput::Kind::Release;
    input.buttons = buttons::None;
    scene.input().dispatch(input);
}

void key(Scene& scene, Key code, Modifiers modifiers = modifiers::None)
{
    KeyInput input;
    input.key = code;
    input.modifiers = modifiers;
    scene.input().dispatch(input);
}

// A window with a button, whose popup has two items that take the focus.
struct Window
{
    explicit Window(SceneHost* host = nullptr, Size size = {200, 200})
    {
        if (host != nullptr) {
            scene.setHost(host);
        }

        scene.setSize(size);
        button->setPosition({10, 10});
        scene.root().appendChild(button);
        scene.root().appendChild(other);
        other->setPosition({10, 170});
        panel->appendChild(first);
        panel->appendChild(second);
        second->setY(20);
        popup->content().appendChild(panel);
        button->appendChild(popup);
        popup->opened.connect([this] { events += "o"; });
        popup->closed.connect([this] { events += "c"; });
        popup->dismissed.connect([this] { events += "d"; });
        button->forceActiveFocus();
    }

    Scene scene;
    std::shared_ptr<Rectangle> button = box(50, 20, FocusPolicy::Strong);
    std::shared_ptr<Rectangle> other = box(50, 20, FocusPolicy::Strong);
    std::shared_ptr<Rectangle> panel = box(60, 80);
    std::shared_ptr<Rectangle> first = box(60, 20, FocusPolicy::Strong);
    std::shared_ptr<Rectangle> second = box(60, 20, FocusPolicy::Strong);
    std::shared_ptr<PopupItem> popup = std::make_shared<PopupItem>();
    std::string events;
};

} // namespace

TEST(PopupTests, PlacedOnTheSideWithRoom)
{
    // Below, with the start of its item.
    auto placed = place({20, 10, 40, 20}, {60, 30}, PopupSide::Below);
    EXPECT_EQ(placed.area, (Rect{20, 34, 60, 30}));
    EXPECT_TRUE(placed.fits);
    // No room below: above.
    placed = place({20, 60, 40, 20}, {60, 30}, PopupSide::Below);
    EXPECT_EQ(placed.side, PopupSide::Above);
    EXPECT_EQ(placed.area, (Rect{20, 26, 60, 30}));
    // Asked above, no room: below.
    EXPECT_EQ(place({20, 10, 40, 20}, {60, 30}, PopupSide::Above).side, PopupSide::Below);
    // On no side: cut, on the one with more room.
    placed = place({20, 30, 40, 20}, {60, 90}, PopupSide::Below);
    EXPECT_EQ(placed.side, PopupSide::Below);
    EXPECT_EQ(placed.area, (Rect{20, 54, 60, 46}));
    EXPECT_FALSE(placed.fits);
    // Moved along the side to stay inside.
    EXPECT_EQ(place({170, 10, 20, 20}, {60, 30}, PopupSide::Below).area.x, 140);
    EXPECT_FALSE(place({20, 10, 40, 20}, {260, 30}, PopupSide::Below).fits);
}

TEST(PopupTests, AlignedAndMirrored)
{
    const Rect anchor{80, 10, 40, 20};
    EXPECT_EQ(place(anchor, {60, 30}, PopupSide::Below, Alignment::Center).area.x, 70);
    EXPECT_EQ(place(anchor, {60, 30}, PopupSide::Below, Alignment::End).area.x, 60);
    // The start of a row is on the right.
    EXPECT_EQ(place(anchor, {60, 30}, PopupSide::Below, Alignment::Start, true).area.x, 60);
    EXPECT_EQ(place(anchor, {60, 30}, PopupSide::Below, Alignment::End, true).area.x, 80);
    // Beside it: after is the right, the left when mirrored.
    auto placed = place(anchor, {30, 30}, PopupSide::After);
    EXPECT_EQ(placed.area, (Rect{124, 10, 30, 30}));
    placed = place(anchor, {30, 30}, PopupSide::After, Alignment::Start, true);
    EXPECT_EQ(placed.area, (Rect{46, 10, 30, 30}));
    EXPECT_EQ(placed.side, PopupSide::After);
    placed = place(anchor, {78, 30}, PopupSide::Before);
    EXPECT_EQ(placed.side, PopupSide::Before);
    placed = place({30, 10, 40, 20}, {60, 30}, PopupSide::Before);
    EXPECT_EQ(placed.side, PopupSide::After);
}

TEST(PopupTests, OpensOverTheWindowWithTheFocus)
{
    Window window;
    window.popup->setOpened(true);
    PopupContent& content = window.popup->content();
    EXPECT_EQ(content.parent(), &window.scene.root());
    EXPECT_EQ(content.geometry(), (Rect{10, 34, 60, 80}));
    EXPECT_EQ(window.scene.input().focusItem(), window.first.get());
    EXPECT_EQ(window.events, "o");
    // Tab stays in it.
    key(window.scene, keys::Tab);
    EXPECT_EQ(window.scene.input().focusItem(), window.second.get());
    key(window.scene, keys::Tab);
    EXPECT_EQ(window.scene.input().focusItem(), window.first.get());
    // It follows its item, and what is in it.
    window.button->setX(30);
    window.panel->setHeight(50);
    window.scene.updateLayout();
    EXPECT_EQ(content.geometry(), (Rect{30, 34, 60, 50}));
    // Escape closes it: the focus goes back.
    key(window.scene, keys::Escape);
    EXPECT_FALSE(window.popup->isOpened());
    EXPECT_EQ(content.parent(), nullptr);
    EXPECT_EQ(window.scene.input().focusItem(), window.button.get());
    EXPECT_EQ(window.events, "odc");
}

TEST(PopupTests, PressesOutsideCloseIt)
{
    Window window;
    window.popup->setOpened(true);
    press(window.scene, {20, 40});
    EXPECT_TRUE(window.popup->isOpened());
    // On its item: for it (a button closes what it opened).
    press(window.scene, {20, 20});
    EXPECT_TRUE(window.popup->isOpened());
    // On another item: closed, and the press is of that one.
    press(window.scene, {20, 175});
    EXPECT_FALSE(window.popup->isOpened());
    EXPECT_EQ(window.scene.input().focusItem(), window.other.get());
    window.popup->setClosesOnPressOutside(false);
    window.popup->setClosesOnEscape(false);
    window.popup->setOpened(true);
    press(window.scene, {150, 190});
    key(window.scene, keys::Escape);
    EXPECT_TRUE(window.popup->isOpened());
    // The window is not the active one any more.
    window.popup->setClosesOnPressOutside(true);
    window.scene.input().dispatch(WindowFocusInput{false});
    EXPECT_FALSE(window.popup->isOpened());
}

TEST(PopupTests, GoesWithItsItem)
{
    Window window;
    window.popup->setOpened(true);
    window.button->setVisible(false);
    window.scene.updateLayout();
    EXPECT_FALSE(window.popup->isOpened());
    EXPECT_EQ(window.events, "oc");
    window.button->setVisible(true);
    window.popup->setOpened(true);
    // Taken out of the tree: closed, without its handlers.
    const auto button = window.button;
    button->removeFromParent();
    EXPECT_FALSE(window.popup->isOpened());
    EXPECT_EQ(window.popup->content().parent(), nullptr);
    EXPECT_TRUE(window.scene.popups().empty());
    EXPECT_EQ(window.events, "oco");
    // Opened out of a window: shown once it is in one.
    window.popup->setOpened(true);
    EXPECT_EQ(window.popup->content().parent(), nullptr);
    window.scene.root().appendChild(button);
    window.scene.updateLayout();
    EXPECT_EQ(window.popup->content().parent(), &window.scene.root());
}

TEST(PopupTests, SceneGoesWhileItIsOpen)
{
    PopupHost host;
    const auto popup = [&](PopupPlace place) {
        auto window = std::make_unique<Window>(&host);
        window->popup->setPlacement(place);
        window->popup->setOpened(true);
        return window->popup;
    };
    EXPECT_FALSE(popup(PopupPlace::InWindow)->isOpened());
    EXPECT_FALSE(popup(PopupPlace::OwnWindow)->isOpened());
}

TEST(PopupTests, LeavesAWindowTooSmall)
{
    PopupHost host;
    Window window(&host, {100, 60});
    window.popup->setOpened(true);
    ASSERT_NE(window.popup->ownWindow(), nullptr);
    EXPECT_EQ(host.area, (Rect{10, 34, 60, 80}));
    EXPECT_EQ(window.popup->content().scene(), host.scene.get());
    // The keys of the window are for it; the window keeps its own focus.
    EXPECT_EQ(window.scene.input().focusItem(), window.button.get());
    EXPECT_EQ(host.scene->input().focusItem(), window.first.get());
    key(window.scene, keys::Tab);
    EXPECT_EQ(host.scene->input().focusItem(), window.second.get());
    // The room of the shadow is around it; a press there is outside.
    BoxShadow shadow;
    shadow.color = Color::rgb(0);
    shadow.blur = 10;
    shadow.offset = {0, 4};
    window.panel->setShadows({shadow});
    window.scene.updateLayout();
    EXPECT_EQ(host.area, (Rect{-4, 20, 88, 108}));
    EXPECT_EQ(window.popup->content().geometry(), (Rect{14, 14, 60, 80}));
    press(*host.scene, {30, 30});
    EXPECT_TRUE(window.popup->isOpened());
    press(*host.scene, {5, 5});
    EXPECT_FALSE(window.popup->isOpened());
    EXPECT_EQ(host.closed, 1);
    // Escape too.
    window.popup->setOpened(true);
    key(window.scene, keys::Escape);
    EXPECT_FALSE(window.popup->isOpened());
    EXPECT_EQ(window.events, "odcodc");
}

TEST(PopupTests, ComesBackWithoutWindowsForPopups)
{
    PopupHost host;
    Window window(&host, {100, 60});
    window.popup->setOpened(true);
    ASSERT_NE(window.popup->ownWindow(), nullptr);
    window.popup->ownWindowLost();
    window.scene.updateLayout();
    EXPECT_EQ(window.popup->ownWindow(), nullptr);
    // Inside the window, cut.
    EXPECT_EQ(window.popup->content().parent(), &window.scene.root());
    EXPECT_EQ(window.popup->content().geometry(), (Rect{10, 34, 60, 22}));
    EXPECT_EQ(window.scene.input().focusItem(), window.first.get());
}

TEST(PopupTests, OverlayBlocksWhatIsUnderIt)
{
    Window window;
    const auto overlay = std::make_shared<OverlayItem>();
    const auto field = box(80, 40, FocusPolicy::Strong);
    field->setPosition({60, 80});
    overlay->content().appendChild(field);
    window.scene.root().appendChild(overlay);
    int dismissed = 0;
    overlay->dismissed.connect([&] { ++dismissed; });
    overlay->setOpened(true);
    EXPECT_EQ(overlay->content().geometry(), (Rect{0, 0, 200, 200}));
    EXPECT_EQ(window.scene.input().focusItem(), field.get());
    // Nothing under it takes the pointer nor the focus.
    press(window.scene, {70, 90});
    EXPECT_TRUE(overlay->isOpened());
    window.other->forceActiveFocus();
    EXPECT_EQ(window.scene.input().focusItem(), field.get());
    EXPECT_TRUE(window.scene.isBlocked(*window.other));
    EXPECT_FALSE(window.scene.isBlocked(*field));
    // A popup over it can be used.
    const auto inner = std::make_shared<PopupItem>();
    const auto innerBox = box(30, 30, FocusPolicy::Strong);
    inner->content().appendChild(innerBox);
    field->appendChild(inner);
    inner->setOpened(true);
    EXPECT_EQ(window.scene.input().focusItem(), innerBox.get());
    EXPECT_FALSE(window.scene.isBlocked(*innerBox));
    // Escape closes one at a time.
    key(window.scene, keys::Escape);
    EXPECT_FALSE(inner->isOpened());
    EXPECT_TRUE(overlay->isOpened());
    EXPECT_EQ(window.scene.input().focusItem(), field.get());
    // Where there is nothing is outside. Its content stays for the time of its animation, without input.
    overlay->setExitTime(0.1);
    press(window.scene, {20, 20});
    EXPECT_EQ(dismissed, 1);
    EXPECT_FALSE(overlay->isOpened());
    EXPECT_NE(overlay->content().parent(), nullptr);
    EXPECT_FALSE(window.scene.isBlocked(*window.other));
    press(window.scene, {20, 175});
    EXPECT_EQ(window.scene.input().focusItem(), window.other.get());
    window.scene.advance(1);
    window.scene.advance(1.05);
    EXPECT_NE(overlay->content().parent(), nullptr);
    window.scene.advance(1.1);
    EXPECT_EQ(overlay->content().parent(), nullptr);
    // Opened again while it goes.
    overlay->setOpened(true);
    overlay->setOpened(false);
    overlay->setOpened(true);
    window.scene.advance(2);
    window.scene.advance(3);
    EXPECT_NE(overlay->content().parent(), nullptr);
}

// The windows of an application, in a script: headless each popup out of its window is a window of the application.
TEST(PopupTests, WindowsOfTheApplication)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const main = ui::Window(title: "Main", width: 100.0, height: 60.0);
const button = ui::Rectangle(width: 40.0, height: 20.0);
main.content.add(button);
const popup = ui::Popup(children: [ui::Rectangle(width: 60.0, height: 90.0)]);
popup.onClosed(() => println("popup closed"));
button.add(popup);
popup.open();
println($"{ui::windowOf(popup.content) === main} {ui::windowOf(ui::Item()) == none}");

const child = ui::Window(title: "Child", width: 50.0, height: 50.0, parent: main);
const inner = ui::Window(title: "Inner", width: 50.0, height: 50.0, parent: child, modal: true);
child.onClosed(() => println("child closed"));
inner.onClosed(() => println("inner closed"));
main.onClosed(() => println("main closed"));
main.onCloseRequested(fun (e) { println("asked"); e.ignore(); });
println($"{child.parent === main} {inner.modal}");
ui::after(200, () => main.close());
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    // Main, child, inner, and the popup.
    EXPECT_EQ(run.application().windowIds().size(), 4u);
    EXPECT_EQ(run.runToEnd(), 0) << joined(run.errors());
    // Its popup, then the windows that belong to it, before it.
    EXPECT_EQ(run.output(), "true true\ntrue true\npopup closed\ninner closed\nchild closed\nmain closed\n");
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(PopupTests, WindowsThatCannotBelongToThemselves)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
const a = ui::Window();
const b = ui::Window(parent: a);
a.parent = b;
)ikizama"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 2);
    EXPECT_NE(joined(run.errors()).find("a window cannot belong to itself"), std::string::npos) << joined(run.errors());
}

// Without a driver nobody answers the dialogs of the system headless: they are cancelled, and said.
TEST(PopupTests, DialogsAreCancelledHeadless)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

ui::Window();
const files = ui::FileDialog(title: "Save as", mode: ui::FileDialogMode::Save, folder: "/tmp", fileName: "a.txt",
    filters: [("Texts", ["*.txt", ".md"])]);
files.onAccepted((paths) => println(paths[0]));
files.onRejected(() => println("rejected"));
const message = ui::MessageDialog(title: "Disk", text: "Full", buttons: ["Retry", "Give up"]);
message.onAnswered((button) => println($"[{button}]"));
files.open();
message.open();
println($"{files.opened} {files.filters[0].1[1]}");
ui::after(100, () => ui::quit());
)ikizama"));
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.runToEnd(), 0) << joined(run.errors());
    EXPECT_EQ(run.output(), "true .md\nrejected\n[]\n");
    const std::string warnings = joined(run.warnings());
    EXPECT_NE(warnings.find("save file \"Save as\" at /tmp/a.txt (Texts: txt md)"), std::string::npos) << warnings;
    EXPECT_NE(warnings.find("message \"Disk\" \"Full\" [Retry, Give up]"), std::string::npos) << warnings;
}

// An answer that is not one of the buttons is an error, and the message is answered without a button (U0015); the system
// that cannot show a dialog says so in the same way.
TEST(PopupTests, AnswerThatIsNotAButton)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

ui::Window();
const message = ui::MessageDialog(title: "Disk", text: "Full", buttons: ["Retry", "Give up"]);
message.onAnswered((button) => println($"[{button}]"));
ui::after(50, () => message.open());
)ikizama"));
    run.logic().onFrame = [given = false](VmThread& thread) mutable {
        if (!std::exchange(given, true)) {
            thread.answerDialog({{"Ignore"}, {}});
        }
    };
    ASSERT_TRUE(run.start());
    run.iterate(20);
    EXPECT_EQ(run.output(), "[]\n");
    EXPECT_EQ(run.handlerCodes(), std::vector<std::string>{"U0015"});
    EXPECT_NE(joined(run.handlerErrors()).find("no button is \"Ignore\""), std::string::npos);
}

} // namespace ikizama::gui::tests
