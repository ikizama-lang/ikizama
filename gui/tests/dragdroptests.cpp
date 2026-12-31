// U26: drag and drop and the clipboards without scripts nor a GPU: the data in several formats, the drops of other
// applications on a DropArea, the drags of the application (a MouseArea that starts a Drag, the actions of the modifiers,
// Escape, the image that copies the item, a drag between two windows), the rows of a view reordered, the nodes that show
// other nodes in the scene graph, the clipboard in memory.
#include "items/drag.h"
#include "items/droparea.h"
#include "items/inputrouter.h"
#include "items/itemmodel.h"
#include "items/itemview.h"
#include "items/mousearea.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/scenehost.h"
#include "render/scenegraph.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::tests {

namespace {

// A path with a root as the system writes it (`\tmp\x` on Windows), and made absolute (`D:\tmp\x`).
std::string nativePath(std::u8string_view path)
{
    const std::u8string native = std::filesystem::path(path).make_preferred().u8string();
    return std::string(native.begin(), native.end());
}

std::string absolutePath(std::u8string_view path)
{
    return nativePath(std::filesystem::absolute(std::filesystem::path(path)).u8string());
}

// What a link to a file has before its path: `file://`, with the drive of the current folder on Windows.
std::string linkRoot()
{
    const std::string drive = std::filesystem::current_path().root_name().string();
    return drive.empty() ? "file://" : "file:///" + drive;
}

void pointer(Scene& scene, PointerInput::Kind kind, Point at, Modifiers held = modifiers::None)
{
    static MouseButtons down = buttons::None;
    PointerInput input;
    input.kind = kind;
    input.position = at;
    input.modifiers = held;

    if (kind == PointerInput::Kind::Press) {
        down = buttons::Left;
        input.button = buttons::Left;
    }
    else if (kind == PointerInput::Kind::Release) {
        down = buttons::None;
        input.button = buttons::Left;
    }

    input.buttons = down;
    scene.input().dispatch(input);
}

// Presses at a point, moves in steps to another one and releases there.
void dragFromTo(Scene& scene, Point from, Point to, Modifiers held = modifiers::None, bool release = true)
{
    pointer(scene, PointerInput::Kind::Move, from);
    pointer(scene, PointerInput::Kind::Press, from);

    for (int step = 1; step <= 8; ++step) {
        const float part = float(step) / 8;
        pointer(
            scene, PointerInput::Kind::Move, {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part}, held);
    }

    if (release) {
        pointer(scene, PointerInput::Kind::Release, to, held);
    }
}

void drop(Scene& scene, DropInput::Kind kind, Point at, std::uint64_t data = 0)
{
    DropInput input;
    input.kind = kind;
    input.position = at;
    input.data = data;
    scene.input().dispatch(input);
}

void key(Scene& scene, Key code)
{
    KeyInput input;
    input.key = code;
    scene.input().dispatch(input);
    input.pressed = false;
    scene.input().dispatch(input);
}

std::shared_ptr<DropArea> addDropArea(Scene& scene, Rect area, std::vector<std::string> keys)
{
    auto target = std::make_shared<DropArea>();
    target->setPosition({area.x, area.y});
    target->setSize({area.width, area.height});
    target->setKeys(std::move(keys));
    scene.root().appendChild(target);
    return target;
}

// An item that can be dragged: a rectangle with a MouseArea and a Drag of a text.
struct Card
{
    std::shared_ptr<Rectangle> item = std::make_shared<Rectangle>();
    std::shared_ptr<MouseArea> area = std::make_shared<MouseArea>();
    std::shared_ptr<Drag> drag = std::make_shared<Drag>();
    std::vector<DropAction> finished;

    Card(Scene& scene, Rect place, const std::string& text)
    {
        item->setPosition({place.x, place.y});
        item->setSize({place.width, place.height});
        area->setSize({place.width, place.height});
        item->appendChild(area);
        MimeData data;
        data.setText(text);
        data.set("application/x-card", text);
        drag->setData(std::move(data));
        item->setDrag(drag);
        drag->finished.connect([this](DropAction action) { finished.push_back(action); });
        scene.root().appendChild(item);
    }
};

// A host that knows where two windows are on the screen.
class ScreenHost final : public SceneHost
{
public:
    std::vector<std::pair<Scene*, Point>> windows;

    [[nodiscard]] std::optional<Point> screenPosition(const Scene& scene) const override
    {
        for (const auto& [window, corner] : windows) {
            if (window == &scene) {
                return corner;
            }
        }

        return std::nullopt;
    }

    [[nodiscard]] std::vector<Scene*> applicationScenes() const override
    {
        std::vector<Scene*> scenes;

        for (const auto& window : windows) {
            scenes.push_back(window.first);
        }

        return scenes;
    }
};

// The elements of a view: names, moved when it asks.
class Names final : public ItemModel
{
public:
    std::vector<std::string> names;

    [[nodiscard]] std::size_t count() const override
    {
        return names.size();
    }

    bool moveElement(std::size_t from, std::size_t to) override
    {
        std::string moved = names[from];
        names.erase(names.begin() + std::ptrdiff_t(from));
        names.insert(names.begin() + std::ptrdiff_t(to), std::move(moved));
        ModelChange change;
        change.kind = ModelChange::Kind::Moved;
        change.index = from;
        change.count = 1;
        change.to = to;
        elementsChanged.emit(change);
        return true;
    }
};

class Rows final : public RowFactory
{
public:
    void make(ViewRow& row) override
    {
        auto content = std::make_shared<Rectangle>();
        content->setImplicitWidth(100);
        content->setImplicitHeight(20);
        row.appendChild(content);
    }

    void update(ViewRow& /*row*/) override
    {
    }
};

} // namespace

TEST(MimeDataTests, FormatsTextFilesAndLinks)
{
    MimeData data;
    data.setText("hello");
    data.setHtml("<b>hello</b>");
    data.setFiles({"/tmp/a b.txt", "/home/me/città.md"});
    data.set("application/x-card", "7");
    EXPECT_EQ(
        data.formats(),
        (std::vector<std::string>{"text/plain;charset=utf-8", "text/html", "text/uri-list", "application/x-card"}));
    // Any name of the text finds the text, and is the text.
    EXPECT_EQ(*data.get("UTF8_STRING"), "hello");
    EXPECT_TRUE(data.has("text/plain"));
    data.set("text/plain", "again");
    EXPECT_EQ(data.text(), "again");
    EXPECT_EQ(data.size(), 4u);
    EXPECT_EQ(data.uris(),
              (std::vector<std::string>{linkRoot() + "/tmp/a%20b.txt", linkRoot() + "/home/me/citt%C3%A0.md"}));
    EXPECT_EQ(data.files(),
              (std::vector<std::string>{absolutePath(u8"/tmp/a b.txt"), absolutePath(u8"/home/me/città.md")}));
    // Comments, other links, CRLF; a host that is not this machine is not a file.
    data.set(formats::UriList,
             "# a comment\r\nhttps://example.com/x\r\nfile://localhost/etc/hosts\r\nfile://other/x\n");
    EXPECT_EQ(data.uris().size(), 3u);
    EXPECT_EQ(data.files(), (std::vector<std::string>{nativePath(u8"/etc/hosts")}));
    EXPECT_EQ(MimeData::filePath("file:///C:/Users/a%20b"), nativePath(u8"C:/Users/a b"));
    EXPECT_FALSE(MimeData::filePath("https://example.com"));
    data.remove("text/html");
    EXPECT_FALSE(data.html());
    EXPECT_TRUE(MimeData::isValidFormat("application/x-card"));
    EXPECT_TRUE(MimeData::isValidFormat("TEXT"));
    EXPECT_FALSE(MimeData::isValidFormat("card"));
    EXPECT_FALSE(MimeData::isValidFormat("text/"));
}

TEST(ClipboardTests, DataInMemory)
{
    SceneHost host;
    MimeData data;
    data.setText("one");
    data.set("application/x-card", "1");
    host.setClipboardData(ClipboardKind::Clipboard, data);
    EXPECT_EQ(host.clipboardState(ClipboardKind::Clipboard).formats(),
              (std::vector<std::string>{"text/plain;charset=utf-8", "application/x-card"}));
    EXPECT_TRUE(host.clipboardState(ClipboardKind::Clipboard).hasFormat("STRING"));
    MimeData read;
    host.requestClipboardData(
        ClipboardKind::Clipboard, {"application/x-card", "image/png"}, [&](const MimeData& given) { read = given; });
    EXPECT_EQ(read.formats(), (std::vector<std::string>{"application/x-card"}));
    std::string text;
    host.requestClipboardText(ClipboardKind::Clipboard, [&](const std::string& given) { text = given; });
    EXPECT_EQ(text, "one");
    // The primary selection keeps only the text.
    host.setClipboardData(ClipboardKind::Primary, data);
    EXPECT_EQ(host.clipboardState(ClipboardKind::Primary).formats().size(), 1u);
    host.setClipboardText(ClipboardKind::Clipboard, "");
    EXPECT_TRUE(host.clipboardState(ClipboardKind::Clipboard).formats().empty());
}

TEST(DragDropTests, DropsOfOtherApplications)
{
    Scene scene;
    scene.setSize({300, 200});
    auto files = addDropArea(scene, {0, 0, 150, 200}, {"text/uri-list"});
    auto texts = addDropArea(scene, {150, 0, 150, 200}, {"text/plain"});
    std::vector<std::string> seen;
    files->entered.connect([&](DragEvent& event) {
        // SDL tells nothing before the drop.
        EXPECT_FALSE(event.drag->formatsKnown);
        EXPECT_TRUE(event.drag->external);
        seen.push_back("enter");
    });
    files->exited.connect([&] { seen.push_back("exit"); });
    files->dropped.connect([&](DragEvent& event) { seen.push_back("files " + event.drag->data->files().front()); });
    texts->dropped.connect([&](DragEvent& event) { seen.push_back("text " + *event.drag->data->text()); });

    drop(scene, DropInput::Kind::Move, {20, 20});
    EXPECT_TRUE(files->containsDrag());
    EXPECT_EQ(files->dragAction(), DropAction::Copy);
    drop(scene, DropInput::Kind::Move, {30, 30});
    EXPECT_EQ(files->dragPosition(), (Point{30, 30}));
    drop(scene, DropInput::Kind::Leave, {});
    EXPECT_FALSE(files->containsDrag());

    MimeData paths;
    paths.setFiles({"/tmp/notes.txt"});
    drop(scene, DropInput::Kind::Move, {20, 20});
    drop(scene, DropInput::Kind::Drop, {20, 20}, scene.host().offerDropData(paths));
    EXPECT_EQ(scene.input().lastDropAction(), DropAction::Copy);

    // A text on the area of the files: taken before the drop (it may be files), refused at it.
    MimeData text;
    text.setText("hi");
    drop(scene, DropInput::Kind::Move, {20, 20});
    drop(scene, DropInput::Kind::Drop, {20, 20}, scene.host().offerDropData(text));
    EXPECT_EQ(scene.input().lastDropAction(), DropAction::None);
    drop(scene, DropInput::Kind::Move, {200, 20});
    drop(scene, DropInput::Kind::Drop, {200, 20}, scene.host().offerDropData(text));
    EXPECT_EQ(scene.input().lastDropAction(), DropAction::Copy);
    EXPECT_EQ(seen,
              (std::vector<std::string>{
                  "enter", "exit", "enter", "files " + absolutePath(u8"/tmp/notes.txt"), "enter", "exit", "text hi"}));
    // An area that is not active, or hidden, takes nothing.
    texts->setActive(false);
    drop(scene, DropInput::Kind::Move, {200, 20});
    EXPECT_EQ(scene.input().dropTarget(), nullptr);
    drop(scene, DropInput::Kind::Leave, {});
}

TEST(DragDropTests, AHandlerChoosesOrRefuses)
{
    Scene scene;
    scene.setSize({300, 200});
    auto below = addDropArea(scene, {0, 0, 300, 200}, {});
    auto above = addDropArea(scene, {0, 0, 100, 100}, {});
    above->entered.connect([](DragEvent& event) { event.ignore(); });
    below->moved.connect([](DragEvent& event) {
        if (event.position.x > 200) {
            event.ignore();
        }
    });
    drop(scene, DropInput::Kind::Move, {50, 50});
    // Refused by the topmost: the one under it takes it.
    EXPECT_FALSE(above->containsDrag());
    EXPECT_TRUE(below->containsDrag());
    drop(scene, DropInput::Kind::Move, {250, 50});
    EXPECT_EQ(scene.input().dropAction(), DropAction::None);
    EXPECT_EQ(below->dragAction(), DropAction::None);
    drop(scene, DropInput::Kind::Move, {150, 50});
    EXPECT_EQ(scene.input().dropAction(), DropAction::Copy);
    drop(scene, DropInput::Kind::Leave, {});
}

TEST(DragDropTests, AMouseAreaStartsTheDragOfItsItem)
{
    Scene scene;
    scene.setSize({400, 200});
    Card card(scene, {10, 10, 80, 40}, "One");
    auto target = addDropArea(scene, {200, 0, 200, 200}, {"application/x-card"});
    std::string got;
    const Item* source = nullptr;
    target->dropped.connect([&](DragEvent& event) {
        got = *event.drag->data->get("application/x-card");
        source = event.drag->source.lock().get();
    });
    int clicks = 0;
    card.area->clicked.connect([&](const PointerEvent&) { ++clicks; });

    dragFromTo(scene, {50, 30}, {300, 100}, modifiers::None, false);
    DragSession& session = scene.host().dragSession();
    ASSERT_TRUE(session.isActive());
    EXPECT_TRUE(card.drag->isActive());
    EXPECT_TRUE(card.area->isDragging());
    EXPECT_EQ(session.over(), &scene);
    EXPECT_EQ(session.action(), DropAction::Move);
    EXPECT_EQ(scene.input().cursor(), CursorShape::ClosedHand);
    // The copy of the item is in the overlay, where the item was held.
    ASSERT_EQ(scene.overlay().children().size(), 1u);
    const Item& image = *scene.overlay().children().front();
    EXPECT_EQ((Point{image.x(), image.y()}), (Point{260, 80}));
    EXPECT_EQ(image.mirror().node, card.item->node());
    pointer(scene, PointerInput::Kind::Release, {300, 100});
    EXPECT_FALSE(session.isActive());
    EXPECT_EQ(got, "One");
    EXPECT_EQ(source, card.item.get());
    EXPECT_EQ(card.finished, (std::vector<DropAction>{DropAction::Move}));
    EXPECT_TRUE(scene.overlay().children().empty());
    EXPECT_EQ(clicks, 0);
    EXPECT_EQ(scene.input().cursor(), CursorShape::Arrow);

    // Ctrl copies; Shift and Ctrl link, where the source allows it.
    card.drag->setSupportedActions(dropActions::All);
    dragFromTo(scene, {50, 30}, {300, 100}, modifiers::Control);
    EXPECT_EQ(card.finished.back(), DropAction::Copy);
    dragFromTo(scene, {50, 30}, {300, 100}, modifiers::Control | modifiers::Shift);
    EXPECT_EQ(card.finished.back(), DropAction::Link);

    // Released where nothing takes it; Escape.
    dragFromTo(scene, {50, 30}, {120, 150});
    EXPECT_EQ(card.finished.back(), DropAction::None);
    dragFromTo(scene, {50, 30}, {300, 100}, modifiers::None, false);
    key(scene, keys::Escape);
    EXPECT_FALSE(session.isActive());
    EXPECT_FALSE(target->containsDrag());
    EXPECT_EQ(card.finished.back(), DropAction::None);
    pointer(scene, PointerInput::Kind::Release, {300, 100});

    // A disabled drag does not start: the area only clicks.
    card.drag->setEnabled(false);
    dragFromTo(scene, {50, 30}, {300, 100});
    EXPECT_EQ(card.finished.size(), 5u);
}

TEST(DragDropTests, BetweenTwoWindows)
{
    ScreenHost host;
    Scene first;
    Scene second;
    first.setHost(&host);
    second.setHost(&host);
    first.setSize({200, 200});
    second.setSize({200, 200});
    // Side by side on the screen.
    host.windows = {{&first, {0, 0}}, {&second, {300, 0}}};
    Card card(first, {10, 10, 80, 40}, "One");
    auto target = addDropArea(second, {0, 0, 200, 200}, {});
    std::vector<Point> positions;
    target->dropped.connect([&](DragEvent& event) { positions.push_back(event.position); });

    dragFromTo(first, {50, 30}, {350, 50}, modifiers::None, false);
    DragSession& session = host.dragSession();
    EXPECT_EQ(session.over(), &second);
    EXPECT_TRUE(target->containsDrag());
    // The copy goes in the overlay of the window under the pointer (no window of its own here).
    EXPECT_EQ(first.overlay().children().size(), 0u);
    EXPECT_EQ(second.overlay().children().size(), 1u);
    // Between the windows: nothing.
    pointer(first, PointerInput::Kind::Move, {250, 50});
    EXPECT_EQ(session.over(), nullptr);
    EXPECT_FALSE(target->containsDrag());
    pointer(first, PointerInput::Kind::Release, {380, 60});
    EXPECT_EQ(positions, (std::vector<Point>{{80, 60}}));
    EXPECT_EQ(card.finished, (std::vector<DropAction>{DropAction::Move}));
}

TEST(DragDropTests, TheWindowOfTheDragGoes)
{
    ScreenHost host;
    auto first = std::make_unique<Scene>();
    first->setHost(&host);
    first->setSize({200, 200});
    host.windows = {{first.get(), {0, 0}}};
    Card card(*first, {10, 10, 80, 40}, "One");
    dragFromTo(*first, {50, 30}, {150, 50}, modifiers::None, false);
    EXPECT_TRUE(host.dragSession().isActive());
    // The window closes during the drag: cancelled, nothing left.
    host.windows.clear();
    first.reset();
    EXPECT_FALSE(host.dragSession().isActive());
    EXPECT_EQ(card.finished, (std::vector<DropAction>{DropAction::None}));
}

TEST(DragDropTests, TheRowsOfAViewAreReordered)
{
    Scene scene;
    scene.setSize({100, 200});
    auto view = std::make_shared<ListView>();
    view->setSize({100, 200});
    auto model = std::make_shared<Names>();
    model->names = {"a", "b", "c", "d"};
    view->setRows(model, std::make_unique<Rows>());
    view->setReorderable(true);
    scene.root().appendChild(view);
    SceneDelta frame;
    scene.update(frame);
    std::vector<std::pair<std::size_t, std::size_t>> moves;
    view->reordered.connect([&](std::size_t from, std::size_t to) { moves.emplace_back(from, to); });

    // "a" over "c": it takes its place, the others make room.
    dragFromTo(scene, {50, 10}, {50, 50}, modifiers::None, false);
    EXPECT_EQ(view->draggedIndex(), 0u);
    EXPECT_EQ(view->dropIndex(), 3u);
    pointer(scene, PointerInput::Kind::Release, {50, 50});
    EXPECT_EQ(model->names, (std::vector<std::string>{"b", "c", "a", "d"}));
    EXPECT_EQ(moves, (std::vector<std::pair<std::size_t, std::size_t>>{{0, 2}}));
    EXPECT_EQ(view->draggedIndex(), NoIndex);
    EXPECT_EQ(view->dropIndex(), NoIndex);
    scene.update(frame);

    // "d" to the top.
    dragFromTo(scene, {50, 70}, {50, 2});
    EXPECT_EQ(model->names, (std::vector<std::string>{"d", "b", "c", "a"}));
    // Back where it was: nothing.
    dragFromTo(scene, {50, 30}, {50, 32});
    EXPECT_EQ(moves.size(), 2u);

    // Out of the view, onto a drop area of the rows: the view is told what it did.
    view->setSize({100, 100});
    auto other = addDropArea(scene, {0, 120, 100, 80}, {std::string(formats::Row)});
    std::vector<std::pair<std::size_t, DropAction>> finished;
    view->rowDragFinished.connect([&](std::size_t index, DropAction action) { finished.emplace_back(index, action); });
    scene.update(frame);
    std::vector<float> places;

    for (const auto& row : view->rows()) {
        places.push_back(row->y());
    }

    dragFromTo(scene, {50, 30}, {50, 150});
    EXPECT_EQ(finished, (std::vector<std::pair<std::size_t, DropAction>>{{1, DropAction::Move}}));
    // Nothing changed in the model: the rows go back where they were (they had closed the room of the row).
    scene.advance(scene.time() + 1);

    for (std::size_t index = 0; index < places.size() && index < view->rows().size(); ++index) {
        EXPECT_EQ(view->rows()[index]->y(), places[index]) << index;
    }
}

TEST(DragDropTests, ANodeShowsANodeOfAnotherGraph)
{
    SceneGraph source;
    SceneDelta delta;
    delta.setRoot(1);
    delta.setProperties(1, NodeProperties{});
    delta.setChildren(1, std::vector<NodeId>{2});
    NodeProperties moved;
    moved.transform = Transform::translation(40, 0);
    delta.setProperties(2, moved);
    Box box;
    box.rect = {0, 0, 10, 10};
    box.fill = Color{1, 0, 0, 1};
    delta.paint(2).drawBox(box);
    source.apply(delta);

    SceneGraph shown;
    SceneDelta other;
    other.setRoot(1);
    NodeProperties mirror;
    mirror.transform = Transform::translation(5, 5);
    mirror.mirror = {7, 2};
    other.setProperties(1, mirror);
    shown.apply(other);
    EXPECT_TRUE(shown.hasMirrors());
    const SceneGraph::GraphLookup graphs = [&](std::uint32_t window) {
        return window == 7 ? &source : nullptr;
    };
    RenderList list;
    shown.render(list, 0, &graphs);
    // The content of node 2 under the transform of the mirror, without the transform of node 2 itself.
    RenderList expected;
    expected.pushTransform(Transform::translation(5, 5));
    expected.drawBox(box);
    expected.popTransform();
    EXPECT_EQ(list.commands().size(), expected.commands().size());
    // Without the other graph, nothing.
    shown.render(list, 0, nullptr);
    RenderList none;
    none.pushTransform(Transform::translation(5, 5));
    none.popTransform();
    EXPECT_EQ(list.commands().size(), none.commands().size());
}

TEST(DragDropTests, TheModifiersAskTheActions)
{
    EXPECT_EQ(actionOfModifiers(modifiers::None, false), std::nullopt);
    EXPECT_EQ(actionOfModifiers(modifiers::Control, false), DropAction::Copy);
    EXPECT_EQ(actionOfModifiers(modifiers::Shift, false), DropAction::Move);
    EXPECT_EQ(actionOfModifiers(modifiers::Control | modifiers::Shift, false), DropAction::Link);
    EXPECT_EQ(actionOfModifiers(modifiers::Alt, true), DropAction::Copy);
    EXPECT_EQ(actionOfModifiers(modifiers::Alt | modifiers::Super, true), DropAction::Link);
    EXPECT_EQ(actionOfModifiers(modifiers::Control, true), std::nullopt);
}

} // namespace ikizama::gui::tests
