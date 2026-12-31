#include "inputdemo.h"

#include "items/flickable.h"
#include "items/layouts.h"
#include "items/mousearea.h"
#include "items/positioners.h"
#include "items/rectangle.h"
#include "items/text.h"
#include "items/treedump.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <cstdio>
#include <string>
#include <vector>

namespace ikizama::gui {

namespace {

const Color Ink{0.12f, 0.13f, 0.17f, 1};
const Color Muted{0.42f, 0.45f, 0.52f, 1};
const Color Accent = Color::rgb(0x3366ff);
const Color White{1, 1, 1, 1};
const Color Surface = Color::rgb(0xf1f3f8);

template <typename T>
std::shared_ptr<T> add(Item& parent, std::shared_ptr<T> child)
{
    parent.appendChild(child);
    return child;
}

LayoutProperties fill(bool width, bool height)
{
    LayoutProperties properties;

    if (width) {
        properties.fillWidth = true;
    }

    if (height) {
        properties.fillHeight = true;
    }

    return properties;
}

std::shared_ptr<Text> text(Item& parent, std::string content, float size = 14, Color color = Ink)
{
    auto item = add(parent, std::make_shared<Text>());
    item->setText(std::move(content));
    item->setFontSize(size);
    item->setColor(color);
    return item;
}

Color mix(const Color& a, const Color& b, float t)
{
    return {a.red + (b.red - a.red) * t,
            a.green + (b.green - a.green) * t,
            a.blue + (b.blue - a.blue) * t,
            a.alpha + (b.alpha - a.alpha) * t};
}

// A button of the demo (the real ones come with the controls of U21): a rounded rectangle with a label and a MouseArea
// that fills it. Lighter under the mouse, darker while pressed, a ring when it has the focus from the keyboard; Space
// and Return press it.
class DemoButton : public Rectangle
{
public:
    DemoButton(const std::string& label, Color color) : m_color(color)
    {
        setName(label);
        setSize({float(label.size()) * 8.5f + 36, 36});
        setRadius(8);
        setFocusPolicy(FocusPolicy::Strong);
        m_label = text(*this, label, 14, White);
        m_label->setFontWeight(600);
        m_label->setAnchors(Anchors::centerIn());
        m_area = add(*this, std::make_shared<MouseArea>());
        m_area->setAnchors(Anchors::fill());
        m_area->setHoverEnabled(true);
        m_area->setCursor(CursorShape::PointingHand);
        m_area->stateChanged.connect([this] { refresh(); });
        m_area->clicked.connect([this](const PointerEvent& event) { activated.emit(event.clicks); });
        refresh();
    }

    Signal<int> activated;

protected:
    void keyPressed(KeyEvent& event) override
    {
        if ((event.key == keys::Space || event.key == keys::Return || event.key == keys::KeypadEnter) &&
            !event.repeat) {
            m_keyDown = true;
            refresh();
            activated.emit(1);
            return;
        }

        event.ignore();
    }
    void keyReleased(KeyEvent& event) override
    {
        if (m_keyDown) {
            m_keyDown = false;
            refresh();
            return;
        }

        event.ignore();
    }
    void focusChanged(FocusReason /*reason*/) override
    {
        refresh();
    }

private:
    void refresh()
    {
        const bool down = (m_area->isPressed() && m_area->containsPointer()) || m_keyDown;
        Color color = m_color;

        if (down) {
            color = mix(m_color, Color{0, 0, 0, 1}, 0.25f);
        }
        else if (m_area->isHovered()) {
            color = mix(m_color, White, 0.15f);
        }

        setColor(color);
        setScale(down ? 0.97f : 1.0f);

        if (hasVisibleFocus()) {
            setBorder(3, mix(m_color, White, 0.6f));
            setShadows({BoxShadow{m_color.withAlpha(0.8f), {}, 0, 2}});
        }
        else {
            setBorder(0, Color::transparent());
            setShadows({});
        }
    }

    Color m_color;
    std::shared_ptr<Text> m_label;
    std::shared_ptr<MouseArea> m_area;
    bool m_keyDown = false;
};

// A row of the list: hovered and selected.
class ListRow : public Rectangle
{
public:
    ListRow(int index, std::function<void(ListRow&)> onSelect) : m_index(index)
    {
        setName("row" + std::to_string(index + 1));
        setSize({300, 44});
        m_title = text(*this, "Row " + std::to_string(index + 1), 14);
        Anchors anchors;
        anchors.left = AnchorLine::ofParent(AnchorEdge::Left);
        anchors.verticalCenter = AnchorLine::ofParent(AnchorEdge::VerticalCenter);
        anchors.leftMargin = 16;
        m_title->setAnchors(anchors);
        static const char* const Notes[] = {"tap me", "drag the list", "flick it", "wheel", "past the edge"};
        auto note = text(*this, Notes[index % 5], 12, Muted);
        Anchors right;
        right.right = AnchorLine::ofParent(AnchorEdge::Right);
        right.verticalCenter = AnchorLine::ofParent(AnchorEdge::VerticalCenter);
        right.rightMargin = 22;
        note->setAnchors(right);
        auto line = add(*this, std::make_shared<Rectangle>());
        line->setColor(Color::rgb(0xe6e9f0));
        line->setHeight(1);
        Anchors bottom;
        bottom.left = AnchorLine::ofParent(AnchorEdge::Left);
        bottom.right = AnchorLine::ofParent(AnchorEdge::Right);
        bottom.bottom = AnchorLine::ofParent(AnchorEdge::Bottom);
        line->setAnchors(bottom);
        m_area = add(*this, std::make_shared<MouseArea>());
        m_area->setAnchors(Anchors::fill());
        m_area->setHoverEnabled(true);
        m_area->stateChanged.connect([this] { refresh(); });
        m_area->clicked.connect([this, onSelect](const PointerEvent&) { onSelect(*this); });
        refresh();
    }

    void setSelected(bool selected)
    {
        m_selected = selected;
        refresh();
    }
    [[nodiscard]] int index() const
    {
        return m_index;
    }

private:
    void refresh()
    {
        Color color = White;

        if (m_selected) {
            color = Color::rgb(0xdde6ff);
        }
        else if (m_area->isPressed() && m_area->containsPointer()) {
            color = Color::rgb(0xe3e7ef);
        }
        else if (m_area->isHovered()) {
            color = Color::rgb(0xf3f5fa);
        }

        setColor(color);
        m_title->setColor(m_selected ? Accent : Ink);
        m_title->setFontWeight(m_selected ? 650 : 400);
    }

    int m_index;
    bool m_selected = false;
    std::shared_ptr<Text> m_title;
    std::shared_ptr<MouseArea> m_area;
};

void printTree(const Scene& scene)
{
    TreeDumpOptions options;
    options.properties = true;
    std::fputs(dumpTree(*scene.rootItem(), options).c_str(), stdout);
    std::fflush(stdout);
}

} // namespace

struct InputDemoLogic::Parts
{
    std::shared_ptr<Text> counter;
    std::shared_ptr<Text> status;
    std::shared_ptr<Rectangle> playground;
    std::shared_ptr<Rectangle> card;
    std::shared_ptr<MouseArea> cardArea;
    std::shared_ptr<Text> cardLabel;
    std::shared_ptr<Flickable> list;
    ListRow* selected = nullptr;
    int clicks = 0;
    std::string lastAction = "nothing yet";
    // The picking of the tools (P).
    bool picking = false;
    std::shared_ptr<Rectangle> outline;
    std::shared_ptr<Text> outlineLabel;
    Size boundsFor;
    double animateFrom = -1;
    int tabStep = -1;
};

namespace {

void updateCounter(InputDemoLogic::Parts& parts)
{
    parts.counter->setText("Pressed " + std::to_string(parts.clicks) + (parts.clicks == 1 ? " time" : " times") +
                           " — last: " + parts.lastAction);
}

std::shared_ptr<InputDemoLogic::Parts> build(Scene& scene)
{
    auto parts = std::make_shared<InputDemoLogic::Parts>();
    InputDemoLogic::Parts& self = *parts;
    auto page = add(scene.root(), std::make_shared<ColumnLayout>());
    page->setAnchors(Anchors::fill());
    page->setPadding(Padding::all(20));
    page->setSpacing(14);

    auto title = text(*page, "Input", 24);
    title->setFontWeight(700);
    auto hint = text(*page,
                     "Tab and Shift+Tab move the focus, Space presses · drag the card, the wheel turns it · drag, "
                     "flick or wheel the list · P outlines the item under the mouse",
                     13,
                     Muted);
    hint->setWrap(TextWrap::Word);
    hint->setLayoutProperties(fill(true, false));

    auto body = add(*page, std::make_shared<RowLayout>());
    body->setSpacing(20);
    body->setLayoutProperties(fill(true, true));

    // Left: the buttons and the playground.
    auto left = add(*body, std::make_shared<ColumnLayout>());
    left->setSpacing(12);
    left->setLayoutProperties(fill(true, true));
    auto buttons = add(*left, std::make_shared<gui::Row>());
    buttons->setSpacing(10);
    const std::pair<const char*, Color> Buttons[] = {
        {"Primary", Accent}, {"Success", Color::rgb(0x1f9d63)}, {"Warning", Color::rgb(0xd97706)}, {"Reset", Muted}};
    for (const auto& [label, color] : Buttons) {
        auto button = add(*buttons, std::make_shared<DemoButton>(label, color));
        const std::string name = label;
        button->activated.connect([&self, name](int clicks) {
            if (name == "Reset") {
                self.clicks = 0;
                self.card->setPosition({30, 30});
                self.card->setRotation(0);
                self.card->setScale(1);
                self.list->scrollTo({0, 0});
            }
            else {
                ++self.clicks;
            }

            self.lastAction = name + (clicks == 2 ? " (double click)" : "");
            updateCounter(self);
        });
    }

    self.counter = text(*left, "", 14, Ink);
    updateCounter(self);

    self.playground = add(*left, std::make_shared<Rectangle>());
    self.playground->setName("playground");
    self.playground->setColor(Surface);
    self.playground->setRadius(14);
    self.playground->setClip(true);
    self.playground->setLayoutProperties(fill(true, true));
    auto playgroundHint = text(*self.playground, "drag me around", 13, Muted);
    Anchors corner;
    corner.right = AnchorLine::ofParent(AnchorEdge::Right);
    corner.bottom = AnchorLine::ofParent(AnchorEdge::Bottom);
    corner.margins = 12;
    playgroundHint->setAnchors(corner);

    self.card = add(*self.playground, std::make_shared<Rectangle>());
    self.card->setName("card");
    self.card->setPosition({30, 30});
    self.card->setSize({170, 110});
    self.card->setRadius(16);
    self.card->setGradient(Gradient::linear({0, 0}, {170, 110}),
                           {{0, Color::rgb(0x6d5dfc)}, {1, Color::rgb(0x22c1c3)}});
    self.card->setShadows({BoxShadow{{0, 0, 0, 0.25f}, {0, 8}, 24, 0}});
    self.cardLabel = text(*self.card, "Drag me", 18, White);
    self.cardLabel->setFontWeight(700);
    self.cardLabel->setAnchors(Anchors::centerIn());
    self.cardArea = add(*self.card, std::make_shared<MouseArea>());
    self.cardArea->setName("cardArea");
    self.cardArea->setAnchors(Anchors::fill());
    self.cardArea->setHoverEnabled(true);
    self.cardArea->setCursor(CursorShape::OpenHand);
    self.cardArea->setWheelEnabled(true);
    self.cardArea->setPinchEnabled(true);
    self.cardArea->dragStarted.connect([&self] {
        self.cardArea->setCursor(CursorShape::ClosedHand);
        self.cardLabel->setText("Wheee!");
    });
    self.cardArea->dragFinished.connect([&self] {
        self.cardArea->setCursor(CursorShape::OpenHand);
        self.cardLabel->setText("Drag me");
    });
    self.cardArea->wheelMoved.connect(
        [&self](const WheelEvent& event) { self.card->setRotation(self.card->rotation() - event.delta.y * 12); });
    self.cardArea->pinched.connect([&self](const PinchEvent& event) {
        self.card->setScale(std::clamp(self.card->scale() * event.scale, 0.4f, 3.0f));
    });
    self.cardArea->doubleClicked.connect([&self](const PointerEvent&) {
        self.card->setRotation(0);
        self.card->setScale(1);
    });

    // Right: the list, its scroll bar over its right edge.
    auto right = add(*body, std::make_shared<Rectangle>());
    right->setName("listFrame");
    right->setWidth(320);
    right->setRadius(14);
    right->setBorder(1, Color::rgb(0xdfe3eb));
    right->setClip(true);
    right->setLayoutProperties(fill(false, true));
    self.list = add(*right, std::make_shared<Flickable>());
    self.list->setName("list");
    self.list->setDirection(FlickDirection::Vertical);
    self.list->setAnchors(Anchors::fill(nullptr, 1));
    auto rows = add(self.list->contentItem(), std::make_shared<Column>());

    for (int index = 0; index < 60; ++index) {
        auto row = add(*rows, std::make_shared<ListRow>(index, [&self](ListRow& row) {
            if (self.selected != nullptr) {
                self.selected->setSelected(false);
            }

            self.selected = &row;
            row.setSelected(true);
            self.lastAction = "row " + std::to_string(row.index() + 1);
            updateCounter(self);
        }));
        row->setWidth(318);
    }

    auto bar = add(*right, std::make_shared<ScrollBar>(Orientation::Vertical));
    bar->setName("scrollBar");
    Anchors barAnchors;
    barAnchors.top = AnchorLine::ofParent(AnchorEdge::Top);
    barAnchors.bottom = AnchorLine::ofParent(AnchorEdge::Bottom);
    barAnchors.right = AnchorLine::ofParent(AnchorEdge::Right);
    barAnchors.margins = 3;
    bar->setAnchors(barAnchors);
    bar->setFlickable(self.list);

    self.status = text(*page, "", 12, Muted);
    self.status->setLayoutProperties(fill(true, false));
    self.status->setMaxLines(1);
    self.status->setElide(TextElide::End);

    // The outline of the picking, in the overlay of the window.
    self.outline = add(scene.overlay(), std::make_shared<Rectangle>());
    self.outline->setColor(Color::rgb(0xff7a00).withAlpha(0.08f));
    self.outline->setBorder(2, Color::rgb(0xff7a00));
    self.outline->setRadius(3);
    self.outline->setVisible(false);
    self.outlineLabel = text(scene.overlay(), "", 12, White);
    self.outlineLabel->setVisible(false);
    return parts;
}

const char* cursorText(CursorShape cursor)
{
    return cursorShapeName(cursor).data();
}

std::string describeItem(const Item* item)
{
    if (item == nullptr) {
        return "none";
    }

    std::string result(item->typeName());

    if (!item->name().empty()) {
        result += " #" + item->name();
    }

    return result;
}

void updateStatus(InputDemoLogic::Parts& parts, Scene& scene)
{
    const InputRouter& input = scene.input();
    std::string status;

    if (input.hasPointer()) {
        status += "pointer " + formatNumber(input.pointerPosition().x) + "," + formatNumber(input.pointerPosition().y);
    }
    else {
        status += "pointer outside";
    }

    // The hovered item that has a name.
    const Item* hovered = nullptr;

    for (const Item* item : const_cast<InputRouter&>(input).itemsAt(input.pointerPosition())) {
        for (const Item* named = item; named != nullptr; named = named->parent()) {
            if (!named->name().empty()) {
                hovered = named;
                break;
            }
        }

        break;
    }

    status += " · under it: " + (input.hasPointer() ? describeItem(hovered) : std::string("none"));
    status += " · cursor " + std::string(cursorText(input.cursor()));
    status += " · focus: " + describeItem(input.focusItem());

    if (input.focusItem() != nullptr) {
        status += input.isFocusVisible() ? " (visible)" : " (by a click)";
    }

    status += " · list at " + formatNumber(std::round(parts.list->contentY()));

    if (parts.list->isDragging()) {
        status += " dragging";
    }
    else if (parts.list->isFlicking()) {
        status += " moving";
    }

    if (parts.picking) {
        status += " · picking (P)";
    }

    parts.status->setText(status);
}

void updatePicking(InputDemoLogic::Parts& parts, Scene& scene)
{
    const InputRouter& input = scene.input();

    if (!parts.picking || !input.hasPointer()) {
        parts.outline->setVisible(false);
        parts.outlineLabel->setVisible(false);
        return;
    }

    const std::vector<Item*> picked = scene.input().pick(input.pointerPosition());
    const Item* item = picked.empty() || picked.front() == &scene.root() ? nullptr : picked.front();

    if (item == nullptr) {
        parts.outline->setVisible(false);
        parts.outlineLabel->setVisible(false);
        return;
    }

    const Rect rect = item->mapRectToScene(item->boundingRect());
    parts.outline->setPosition({rect.x - 1, rect.y - 1});
    parts.outline->setSize({rect.width + 2, rect.height + 2});
    parts.outline->setVisible(true);
    parts.outlineLabel->setText(describeItem(item) + "  " + formatNumber(rect.width) + "×" + formatNumber(rect.height));
    parts.outlineLabel->setPosition({rect.x, std::max(0.0f, rect.y - 18)});
    parts.outlineLabel->setVisible(true);
}

} // namespace

void InputDemoLogic::frame(VmThread& thread, const FrameTime& time)
{
    std::erase_if(m_parts, [&](const auto& entry) { return thread.scene(entry.first) == nullptr; });

    for (const WindowState& window : thread.windows()) {
        thread.setBackground(window.id, White);
        auto found = m_parts.find(window.id);

        if (found == m_parts.end()) {
            found = m_parts.emplace(window.id, build(*window.scene)).first;
            // The first layout, for the bounds of the card.
            window.scene->updateLayout();
        }

        Parts& parts = *found->second;
        // The card stays inside its playground.
        const Size size{parts.playground->width(), parts.playground->height()};

        if (size != parts.boundsFor) {
            parts.boundsFor = size;
            DragOptions drag;
            drag.target = parts.card;
            drag.minimumX = 0;
            drag.minimumY = 0;
            drag.maximumX = std::max(0.0f, size.width - parts.card->width());
            drag.maximumY = std::max(0.0f, size.height - parts.card->height());
            parts.cardArea->setDrag(drag);
            parts.card->setPosition(
                {std::clamp(parts.card->x(), 0.0f, drag.maximumX), std::clamp(parts.card->y(), 0.0f, drag.maximumY)});
        }

        // --animate: the list is flicked every few seconds, the card turns, the focus goes round: a show.
        if (m_animate) {
            if (parts.animateFrom < 0 || time.seconds - parts.animateFrom > 2.5) {
                parts.animateFrom = time.seconds;
                const bool down = parts.list->contentY() < parts.list->maximumContentY() / 2;
                parts.list->flick({0, down ? 2600.0f : -2600.0f});
            }

            parts.card->setRotation(float(std::sin(time.seconds) * 10));
            // A Tab every second, through the router like a key of the keyboard: the focus ring goes round.
            const auto step = int(time.seconds);

            if (step != parts.tabStep) {
                parts.tabStep = step;
                KeyInput tab;
                tab.key = keys::Tab;
                window.scene->input().dispatch(tab);
                tab.pressed = false;
                window.scene->input().dispatch(tab);
            }
        }

        updateStatus(parts, *window.scene);
    }

    if (m_animate) {
        thread.requestFrame();
    }
}

void InputDemoLogic::event(VmThread& thread, const Event& event)
{
    const auto* input = std::get_if<events::Input>(&event);

    if (input == nullptr) {
        return;
    }

    const auto found = m_parts.find(input->window);
    Scene* scene = thread.scene(input->window);

    if (found == m_parts.end() || scene == nullptr) {
        return;
    }

    Parts& parts = *found->second;

    if (const auto* key = std::get_if<KeyInput>(&input->input); key != nullptr && key->pressed && !key->repeat) {
        if (key->key == keys::character('p')) {
            parts.picking = !parts.picking;
        }
        else if (key->key == keys::Escape) {
            closeRequested(thread, input->window);
            return;
        }
    }

    updatePicking(parts, *scene);
    updateStatus(parts, *scene);
}

void InputDemoLogic::closeRequested(VmThread& thread, WindowId window)
{
    if (const Scene* scene = thread.scene(window); scene != nullptr) {
        printTree(*scene);
    }

    Logic::closeRequested(thread, window);
}

void InputDemoLogic::stop(VmThread& thread)
{
    for (const WindowState& window : thread.windows()) {
        printTree(*window.scene);
    }
}

} // namespace ikizama::gui
