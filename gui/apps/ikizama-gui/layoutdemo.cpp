#include "layoutdemo.h"

#include "items/layouts.h"
#include "items/positioners.h"
#include "items/rectangle.h"
#include "items/text.h"
#include "items/treedump.h"

#include <cstdio>
#include <string>

namespace ikizama::gui {

namespace {

const Color Ink{0.12f, 0.13f, 0.17f, 1};
const Color Muted{0.42f, 0.45f, 0.52f, 1};
const Color Accent = Color::rgb(0x3366ff);
const Color White{1, 1, 1, 1};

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

std::shared_ptr<Rectangle> rectangle(Item& parent, Size size, Color color, float radius = 0)
{
    auto item = add(parent, std::make_shared<Rectangle>());
    item->setSize(size);
    item->setColor(color);
    item->setRadius(radius);
    return item;
}

// A rectangle with a text in its middle.
std::shared_ptr<Rectangle> button(Item& parent, const std::string& label, Color color, Color textColor)
{
    auto item = rectangle(parent, {float(label.size()) * 8 + 28, 30}, color, 6);
    item->setName(label);
    auto caption = text(*item, label, 13, textColor);
    caption->setFontWeight(600);
    caption->setAnchors(Anchors::centerIn());
    return item;
}

void setChips(Item& chips, int count)
{
    static const char* const Names[] = {"layout",
                                        "anchors",
                                        "Row",
                                        "Column",
                                        "Flow",
                                        "RowLayout",
                                        "ColumnLayout",
                                        "GridLayout",
                                        "fill",
                                        "stretch",
                                        "spans",
                                        "margins",
                                        "right to left"};
    while (int(chips.children().size()) > count) {
        chips.removeChild(*chips.children().back());
    }

    while (int(chips.children().size()) < count) {
        const std::string name = Names[chips.children().size() % std::size(Names)];
        auto chip = rectangle(chips, {float(name.size()) * 7 + 22, 24}, Color::rgb(0xe3ecff), 12);
        text(*chip, name, 12, Accent)->setAnchors(Anchors::centerIn());
    }
}

LayoutDemoLogic::Parts build(Scene& scene)
{
    LayoutDemoLogic::Parts parts;
    auto page = add(scene.root(), std::make_shared<ColumnLayout>());
    page->setName("page");
    page->setAnchors(Anchors::fill());

    // The header: a bar the width of the window, its row inside by anchors.
    auto header = rectangle(*page, {0, 48}, Accent);
    header->setName("header");
    header->setLayoutProperties(fill(true, false));
    auto bar = add(*header, std::make_shared<RowLayout>());
    Anchors anchors = Anchors::fill();
    anchors.leftMargin = 14.0F;
    anchors.rightMargin = 14.0F;
    bar->setAnchors(anchors);
    bar->setSpacing(8);
    rectangle(*bar, {22, 22}, White, 6);
    parts.title = text(*bar, "Layouts", 17, White);
    parts.title->setFontWeight(650);
    parts.title->setMaxLines(1);
    parts.title->setElide(TextElide::End);
    LayoutProperties title = fill(true, false);
    title.minimumWidth = 40.0F;
    parts.title->setLayoutProperties(title);

    for (int index = 0; index < 3; ++index) {
        rectangle(*bar, {28, 28}, White.withAlpha(0.25f), 14);
    }

    // The body: a sidebar of fixed width and the content, which takes the rest.
    auto body = add(*page, std::make_shared<RowLayout>());
    body->setName("body");
    body->setLayoutProperties(fill(true, true));
    auto sidebar = rectangle(*body, {190, 0}, Color::rgb(0xf1f3f8));
    sidebar->setName("sidebar");
    sidebar->setLayoutProperties(fill(false, true));
    auto navigation = add(*sidebar, std::make_shared<Column>());
    navigation->setAnchors(Anchors::fill(nullptr, 12));
    navigation->setSpacing(4);
    int index = 0;

    for (const char* name : {"Profile", "Appearance", "Language", "Notifications", "About"}) {
        auto entry = rectangle(*navigation, {166, 32}, index == 0 ? Color::rgb(0xdde6ff) : Color{0, 0, 0, 0}, 6);
        auto label = text(*entry, name, 14, index == 0 ? Accent : Ink);
        Anchors left;
        left.left = AnchorLine::ofParent(AnchorEdge::Left);
        left.verticalCenter = AnchorLine::ofParent(AnchorEdge::VerticalCenter);
        left.leftMargin = 12.0F;
        label->setAnchors(left);
        ++index;
    }

    auto content = add(*body, std::make_shared<ColumnLayout>());
    content->setName("content");
    content->setLayoutProperties(fill(true, true));
    content->setPadding(Padding::all(20));
    content->setSpacing(14);
    text(*content, "Profile", 22)->setFontWeight(650);

    auto form = add(*content, std::make_shared<GridLayout>());
    form->setName("form");
    form->setColumns(2);
    form->setColumnSpacing(12);
    form->setRowSpacing(8);
    form->setLayoutProperties(fill(true, false));

    for (const char* name : {"Name", "E-mail", "Language"}) {
        text(*form, name, 14, Muted);
        auto field = rectangle(*form, {0, 30}, White, 6);
        field->setBorder(1, Color::rgb(0xc4cad6));
        field->setLayoutProperties(fill(true, false));
    }

    auto paragraph = text(*content,
                          "This window is laid out only by anchors and layouts: resize it and every part finds its "
                          "place again. The paragraph wraps in the width it is given, the chips below flow onto new "
                          "lines, the buttons stay at the end of the last row.",
                          14,
                          Muted);
    paragraph->setWrap(TextWrap::Word);
    paragraph->setLayoutProperties(fill(true, false));

    auto chips = add(*content, std::make_shared<Flow>());
    chips->setName("chips");
    chips->setSpacing(6);
    chips->setLayoutProperties(fill(true, false));
    parts.chips = chips;
    setChips(*chips, 9);

    // What is left of the content, then the buttons at its end.
    add(*content, std::make_shared<Item>())->setLayoutProperties(fill(false, true));
    auto footer = add(*content, std::make_shared<Row>());
    footer->setName("footer");
    footer->setSpacing(8);
    LayoutProperties end;
    end.horizontalAlignment = Alignment::End;
    footer->setLayoutProperties(end);
    button(*footer, "Cancel", Color::rgb(0xe6e9f0), Ink);
    button(*footer, "Save", Accent, White);
    return parts;
}

void printTree(const Scene& scene)
{
    TreeDumpOptions options;
    options.properties = true;
    std::fputs(dumpTree(*scene.rootItem(), options).c_str(), stdout);
    std::fflush(stdout);
}

} // namespace

void LayoutDemoLogic::frame(VmThread& thread, const FrameTime& time)
{
    // A step every 1.2 seconds: the chips, the title, and every five steps the direction.
    const int step = m_animate ? int(time.seconds / 1.2) : 0;
    std::erase_if(m_parts, [&](const auto& entry) { return thread.scene(entry.first) == nullptr; });

    for (const WindowState& window : thread.windows()) {
        thread.setBackground(window.id, {1, 1, 1, 1});
        auto found = m_parts.find(window.id);

        if (found == m_parts.end()) {
            found = m_parts.emplace(window.id, build(*window.scene)).first;
        }

        Parts& parts = found->second;

        if (parts.step == step) {
            continue;
        }

        parts.step = step;
        const bool mirrored = m_rightToLeft != ((step / 5) % 2 == 1);
        window.scene->root().setLayoutDirection(mirrored ? LayoutDirection::RightToLeft : LayoutDirection::LeftToRight);
        setChips(*parts.chips, 4 + step % 10);
        parts.title->setText(step % 2 == 0 ? "Layouts"
                                           : "Layouts: a longer title that elides when the window is narrow");
    }

    if (m_animate) {
        thread.requestFrame();
    }
}

void LayoutDemoLogic::closeRequested(VmThread& thread, WindowId window)
{
    if (const Scene* scene = thread.scene(window); scene != nullptr) {
        printTree(*scene);
    }

    Logic::closeRequested(thread, window);
}

void LayoutDemoLogic::stop(VmThread& thread)
{
    for (const WindowState& window : thread.windows()) {
        printTree(*window.scene);
    }
}

} // namespace ikizama::gui
