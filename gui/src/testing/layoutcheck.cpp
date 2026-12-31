#include "testing/layoutcheck.h"

#include "items/accessibility.h"
#include "items/flickable.h"
#include "items/item.h"
#include "items/menu.h"
#include "items/popup.h"
#include "items/scene.h"
#include "items/inputrouter.h"
#include "items/text.h"
#include "items/textedit.h"
#include "items/treedump.h"
#include "render/colormath.h"
#include "testing/appdriver.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui::apptest {

namespace {

// Less than this is the rounding of the layout, not a problem.
constexpr float Tolerance = 0.5f;
// The smallest target of a pointer (WCAG 2.5.8, "Target Size (Minimum)").
constexpr float MinimumTarget = 24;
// The pairs of items compared for an overlap are at most this many (a huge tree is checked in a reasonable time).
constexpr std::size_t MaximumInteractive = 4000;

std::string size(const Rect& rect)
{
    return formatNumber(rect.width) + "x" + formatNumber(rect.height);
}

std::string point(Point at)
{
    return formatNumber(at.x) + "," + formatNumber(at.y);
}

// The item and its line in the tree, short: `@12 MouseArea #name`.
std::string shortly(const Item& item)
{
    std::string text;

    if (item.reference() != 0) {
        text = "@" + std::to_string(item.reference()) + " ";
    }

    text += item.shownType();

    if (!item.name().empty()) {
        text += " #" + item.name();
    }

    return text;
}

bool contains(const Rect& outer, const Rect& inner)
{
    return inner.x >= outer.x - Tolerance && inner.y >= outer.y - Tolerance &&
           inner.right() <= outer.right() + Tolerance && inner.bottom() <= outer.bottom() + Tolerance;
}

bool overlaps(const Rect& a, const Rect& b)
{
    const Rect common = a.intersected(b);
    return common.width > Tolerance && common.height > Tolerance;
}

const Flickable* flickableAround(const Item& item)
{
    for (const Item* parent = item.parent(); parent != nullptr; parent = parent->parent()) {
        if (const auto* flickable = dynamic_cast<const Flickable*>(parent); flickable != nullptr) {
            return flickable;
        }
    }

    return nullptr;
}

bool transparentToInput(const Item& item)
{
    for (const Item* current = &item; current != nullptr; current = current->parent()) {
        if (current->isInputTransparent()) {
            return true;
        }
    }

    return false;
}

// U24: the popup of the window that the item is in, nullptr when it is in none.
const PopupContent* popupAround(const Item& item)
{
    for (const Item* current = &item; current != nullptr; current = current->parent()) {
        if (const auto* content = dynamic_cast<const PopupContent*>(current); content != nullptr) {
            return content;
        }
    }

    return nullptr;
}

// The item takes the presses of the mouse (the content of a popup only keeps them from what is under it).
bool takesMouse(const Item& item)
{
    return dynamic_cast<const PopupContent*>(&item) == nullptr && item.acceptedButtons() != buttons::None &&
           item.isEffectivelyEnabled() && !transparentToInput(item);
}

// A control of its own (not the parts of a scrolled view): a Flickable and its scroll bars are reached by the wheel
// and the keys of what they show.
bool isScrolling(const Item& item)
{
    return dynamic_cast<const Flickable*>(&item) != nullptr || dynamic_cast<const ScrollBar*>(&item) != nullptr;
}

bool inTabChain(const Item& item)
{
    return item.focusPolicy() == FocusPolicy::Tab || item.focusPolicy() == FocusPolicy::Strong;
}

std::string excerpt(const std::string& text)
{
    constexpr std::size_t Maximum = 40;
    std::string result;
    std::size_t characters = 0;

    for (const char c : text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80 && characters++ == Maximum) {
            return "\"" + result + "…\"";
        }

        result += c == '\n' ? ' ' : c;
    }

    return "\"" + result + "\"";
}

class Checker
{
public:
    Checker(const SearchedWindow& window, const LayoutCheckOptions& options, std::vector<LayoutProblem>& problems)
        : m_window(window)
        , m_options(options)
        , m_problems(problems)
        , m_area{0, 0, window.scene->size().width, window.scene->size().height}
    {
    }

    void run()
    {
        visit(m_window.scene->root(), m_options.within == nullptr);

        // U28.
        if (wanted("unnamed")) {
            checkNames();
        }

        if (wanted("contrast")) {
            std::vector<Layer> layers;
            paintWalk(m_window.scene->root(), 1, layers);
        }

        if (wanted("taborder")) {
            checkTabOrder();
        }
    }

private:
    bool wanted(std::string_view kind) const
    {
        return std::find(m_options.ignore.begin(), m_options.ignore.end(), kind) == m_options.ignore.end();
    }

    void add(std::string_view kind, Item& item, std::string message)
    {
        if (!wanted(kind)) {
            return;
        }

        m_problems.push_back({std::string(kind),
                              item.shared_from_this(),
                              m_window.id,
                              item.mapRectToScene(item.boundingRect()),
                              std::move(message)});
    }

    void visit(Item& item, bool inside)
    {
        if (!item.isEffectivelyVisible()) {
            return;
        }

        inside = inside || &item == m_options.within;

        if (inside) {
            check(item);
        }

        for (const auto& child : item.children()) {
            visit(*child, inside);
        }
    }

    void check(Item& item)
    {
        // U24: under a dialog: checked once it is closed.
        if (m_window.scene->isBlocked(item)) {
            return;
        }

        const Rect rect = item.mapRectToScene(item.boundingRect());
        const auto* text = dynamic_cast<const Text*>(&item);
        const bool hasText = text != nullptr && !text->text().empty();
        const bool mouse = takesMouse(item);
        const bool root = &item == &m_window.scene->root();
        const bool sized = rect.width > 0 && rect.height > 0;

        if (hasText && sized) {
            checkText(item, *text, rect);
        }

        if (mouse && sized) {
            // U21b: of an item in a Flickable, what it shows (a tab scrolled out of the view, or under the arrows over its
            // edges, is no overlap: scrolling brings it out).
            const Rect shown = flickableAround(item) != nullptr ? uncoveredRect(item) : rect;

            if (shown.width > 0 && shown.height > 0) {
                checkOverlap(item, shown);
            }

            checkCovered(item);
        }

        if ((mouse || hasText) && sized && flickableAround(item) == nullptr && !contains(m_area, rect)) {
            const Rect common = rect.intersected(m_area);
            add("outside",
                item,
                common.width > 0 && common.height > 0 ? "it goes out of the window (" + size(m_area) + "): " +
                                                            size(common) + " of its " + size(rect) + " are shown"
                                                      : "it is out of the window (" + size(m_area) + ")");
        }

        if (!root && !sized) {
            checkEmpty(item, text, rect);
        }

        if (mouse && sized && !isScrolling(item) && !isBorder(item, rect) &&
            (rect.width < MinimumTarget - Tolerance || rect.height < MinimumTarget - Tolerance)) {
            add("small",
                item,
                size(rect) + " is smaller than " + formatNumber(MinimumTarget) + "x" + formatNumber(MinimumTarget) +
                    ": hard to hit with the mouse or a finger");
        }

        if (mouse && !isScrolling(item) && !reachedWithKeys(item)) {
            add("tab",
                item,
                "it takes the mouse but cannot be reached with Tab: neither it nor its parent is in the chain of Tab "
                "(`focusPolicy`)");
        }
    }

    // U21: the border between two panes, dragged across: thin, and long.
    static bool isBorder(const Item& item, const Rect& rect)
    {
        return (item.cursor() == CursorShape::ResizeHorizontal && rect.height >= MinimumTarget) ||
               (item.cursor() == CursorShape::ResizeVertical && rect.width >= MinimumTarget);
    }

    static bool hasTabStop(const Item& item)
    {
        return std::any_of(item.children().begin(), item.children().end(), [](const auto& child) {
            return inTabChain(*child) || hasTabStop(*child);
        });
    }

    // U21b: a Flickable and its content item, between a control and the parts of it that it scrolls (the tabs of a bar).
    static bool scrollsChildren(const Item& item)
    {
        if (dynamic_cast<const Flickable*>(&item) != nullptr) {
            return true;
        }

        auto* flickable = dynamic_cast<Flickable*>(item.parent());
        return flickable != nullptr && &flickable->contentItem() == &item;
    }

    // It, its parent (through the layouts between them, and the views that scroll them: the tabs of a bar) or a child (the thumbs of a range) is in the
    // chain of Tab; or it takes the focus with a click only, and the keyboard reaches it from its neighbours (the radio
    // buttons of a group, with the arrows).
    static bool reachedWithKeys(const Item& item)
    {
        if (inTabChain(item) || item.focusPolicy() == FocusPolicy::Click) {
            return true;
        }

        // U25: the keys reach the menus their own way (F10, Alt and the mnemonics, the arrows in a menu).
        if (dynamic_cast<const MenuBarEntry*>(&item) != nullptr || dynamic_cast<const MenuEntry*>(&item) != nullptr) {
            return true;
        }

        for (const Item* parent = item.parent(); parent != nullptr; parent = parent->parent()) {
            // U22: or the group of the focus that it is in has an item of the chain (the number of a spin box).
            if (inTabChain(*parent) || (parent->isFocusScope() && hasTabStop(*parent))) {
                return true;
            }

            if (!parent->positionsChildren() && !scrollsChildren(*parent)) {
                break;
            }
        }

        return std::any_of(
            item.children().begin(), item.children().end(), [](const auto& child) { return inTabChain(*child); });
    }

    void checkText(Item& item, const Text& text, const Rect& rect)
    {
        const TextLayout& layout = text.layout();

        if (text.isElided()) {
            add("elided", item, "the text does not show all of itself: " + excerpt(text.text()));
            return;
        }

        float width = 0;

        for (const TextLine& line : layout.lines) {
            width = std::max(width, line.width);
        }

        const Rect box = item.boundingRect();

        if (width > box.width + Tolerance || layout.size.height > box.height + Tolerance) {
            add("cut",
                item,
                "the text needs " + formatNumber(width) + "x" + formatNumber(layout.size.height) + ", its box is " +
                    size(box));
            return;
        }

        // Out of the box its parent fills (the caption of a button too long for it).
        if (const Item* parent = item.parent();
            parent != nullptr && parent != &m_window.scene->root() && Scene::paintsFill(*parent)) {
            const Rect around = parent->mapRectToScene(parent->boundingRect());

            if (around.width > 0 && around.height > 0 && !contains(around, rect)) {
                add("cut", item, "the text goes out of its parent " + shortly(*parent) + " [" + size(around) + "]");
                return;
            }
        }

        // Cut by the clip of an ancestor (not a Flickable: what it scrolls away can be scrolled back).
        if (flickableAround(item) != nullptr || !contains(m_area, rect)) {
            return;
        }

        for (const Item* parent = item.parent(); parent != nullptr; parent = parent->parent()) {
            if (!parent->clip()) {
                continue;
            }

            const Rect clip = parent->mapRectToScene(parent->boundingRect());

            if (!contains(clip, rect)) {
                const Rect shown = rect.intersected(clip);
                add("cut",
                    item,
                    "the clip of " + shortly(*parent) +
                        " cuts it: " + (shown.width > 0 && shown.height > 0 ? size(shown) : std::string("nothing")) +
                        " of its " + size(rect) + " are shown");
                return;
            }
        }
    }

    void checkOverlap(Item& item, const Rect& rect)
    {
        for (const auto& [other, otherRect] : m_mice) {
            if (other->isAncestorOf(item) || item.isAncestorOf(*other) || !overlaps(rect, otherRect) ||
                popupAround(item) != popupAround(*other) || contains(rect, otherRect) || contains(otherRect, rect)) {
                continue;
            }

            add("overlap",
                item,
                "it overlaps " + shortly(*other) + " [" + formatNumber(otherRect.x) + "," + formatNumber(otherRect.y) +
                    " " + size(otherRect) + "]: a click there goes to one of them");
            break;
        }

        if (m_mice.size() < MaximumInteractive) {
            m_mice.emplace_back(&item, rect);
        }
    }

    void checkCovered(Item& item)
    {
        const Rect shown = uncoveredRect(item);

        if (shown.width <= 0 || shown.height <= 0) {
            return;
        }

        const Point center{shown.x + shown.width / 2, shown.y + shown.height / 2};
        // Its first button (the lowest bit).
        const auto accepted = item.acceptedButtons();
        const auto button = MouseButtons(accepted & -accepted);
        const auto obstruction = obstructionAt(*m_window.scene, item, center, button);

        // (A popup is over the others.)
        if (obstruction && obstruction->by != nullptr && popupAround(*obstruction->by) == popupAround(item)) {
            add("covered", item, "at its center " + point(center) + " it is under " + shortly(*obstruction->by));
        }
    }

    void checkEmpty(Item& item, const Text* text, const Rect& rect)
    {
        if (text != nullptr && !text->text().empty()) {
            add("empty", item, "it has no size (" + size(rect) + ") but a text: " + excerpt(text->text()));
            return;
        }

        std::size_t shown = 0;

        for (const auto& child : item.children()) {
            if (child->isVisible() && !child->boundingRect().empty()) {
                ++shown;
            }
        }

        if (shown > 0) {
            add("empty",
                item,
                "it has no size (" + size(rect) + ") but " + std::to_string(shown) +
                    (shown == 1 ? " child with one" : " children with one") +
                    (item.clip() ? ", cut away by its clip" : ": its parent gives them no room"));
        }
    }

    // U28: the item is one the options look at.
    bool looked(const Item& item) const
    {
        return m_options.within == nullptr || &item == m_options.within || m_options.within->isAncestorOf(item);
    }

    void checkNames()
    {
        const AccessibleTree tree = buildAccessibleTree(m_window.scene->root(), m_window.title);

        for (const AccessibleNode& node : tree.nodes) {
            if (!isInteractiveRole(node.info.role) || !node.info.name.empty()) {
                continue;
            }

            Item* item = m_window.scene->findReference(node.id);

            if (item != nullptr && looked(*item) && !m_window.scene->isBlocked(*item)) {
                add("unnamed",
                    *item,
                    "a screen reader calls it only \"" + std::string(roleName(node.info.role)) +
                        "\": give it a text, or an `accessibleName`");
            }
        }
    }

    // What is drawn under the texts, met in the order of the drawing: a color, or something whose colors are not known (an
    // image, a gradient).
    struct Layer
    {
        Rect rect;
        Color color;
        bool known = true;
    };

    // The color of what is drawn at the point under all the layers met, over the background of the window; nullopt when
    // something unknown is the last thing that covers it.
    std::optional<Color> colorAt(Point point, const std::vector<Layer>& layers) const
    {
        Color under = blend(m_window.background, Color{1, 1, 1, 1});
        bool known = true;

        for (const Layer& layer : layers) {
            if (!layer.rect.contains(point)) {
                continue;
            }

            if (!layer.known) {
                known = false;
            }
            else {
                under = blend(layer.color, under);

                if (layer.color.alpha >= 0.99f) {
                    known = true;
                }
            }
        }

        return known ? std::optional<Color>(under) : std::nullopt;
    }

    // A color with its alpha over an opaque one, as the renderer blends (in sRGB).
    static Color blend(const Color& over, const Color& under)
    {
        const float a = std::clamp(over.alpha, 0.0f, 1.0f);
        return {over.red * a + under.red * (1 - a),
                over.green * a + under.green * (1 - a),
                over.blue * a + under.blue * (1 - a),
                1};
    }

    void paintWalk(const Item& item, float opacity, std::vector<Layer>& layers)
    {
        if (!item.isVisible() || item.isSilent()) {
            return;
        }

        opacity *= item.opacity();

        if (opacity <= 0.01f) {
            return;
        }

        // A color on its way (a behavior, a transition) is not the one the text will have.
        const bool moving = !item.animatedProperties().empty();

        if (!moving) {
            checkContrast(item, opacity, layers);
        }

        RenderList list;
        Scene::paintItem(item, list);

        for (const Box& box : list.boxes()) {
            if (box.gradient != NoGradient || (moving && box.fill.alpha > 0)) {
                layers.push_back({item.mapRectToScene(box.rect), {}, false});
            }
            else if (box.fill.alpha > 0) {
                layers.push_back({item.mapRectToScene(box.rect), box.fill.withAlpha(box.fill.alpha * opacity), true});
            }
        }

        if (!list.images().empty()) {
            layers.push_back({item.mapRectToScene(item.boundingRect()), {}, false});
        }

        // In the order they are drawn: by z, then as they are written.
        std::vector<const Item*> children;

        for (const auto& child : item.children()) {
            children.push_back(child.get());
        }

        std::stable_sort(
            children.begin(), children.end(), [](const Item* a, const Item* b) { return a->z() < b->z(); });

        for (const Item* child : children) {
            paintWalk(*child, opacity, layers);
        }
    }

    void checkContrast(const Item& item, float opacity, const std::vector<Layer>& layers)
    {
        const TextStyle* style = nullptr;
        Color color;
        std::string text;

        if (const auto* label = dynamic_cast<const Text*>(&item); label != nullptr) {
            style = &label->style();
            color = style->color;
            text = label->text();
        }
        else if (const auto* edit = dynamic_cast<const TextEdit*>(&item); edit != nullptr) {
            style = &edit->style();
            text = edit->text();
            color = style->color;

            if (text.empty()) {
                text = edit->placeholder();
                color = edit->placeholderColor();
            }
        }

        // WCAG leaves out the texts of the controls that cannot be used.
        if (style == nullptr || text.empty() || color.alpha <= 0 || !item.isEffectivelyEnabled() || !looked(item) ||
            m_window.scene->isBlocked(item)) {
            return;
        }

        const Rect shown = visibleRect(item);

        if (shown.empty()) {
            return;
        }

        const Point center{shown.x + shown.width / 2, shown.y + shown.height / 2};
        const std::optional<Color> under = colorAt(center, layers);

        if (!under) {
            return;
        }

        const Color shownColor = blend(color.withAlpha(color.alpha * opacity), *under);
        const double ratio = contrastRatio(shownColor, *under);
        // Large: 18 points (24 units), or 14 points (18.66) bold.
        const bool large = style->size >= 24 - Tolerance || (style->size >= 18.66f - Tolerance && style->weight >= 700);
        const double needed = large ? 3.0 : 4.5;

        if (ratio < needed - 0.005) {
            char numbers[64];
            std::snprintf(numbers, sizeof numbers, "%.2f:1, less than %.1f:1", ratio, needed);
            add("contrast",
                const_cast<Item&>(item),
                "the text " + formatColor(shownColor) + " on " + formatColor(*under) + " has a contrast of " + numbers +
                    (large ? " (large text)" : "") + ": hard to read");
        }
    }

    // The items of the chain of Tab, by pairs: the second should not come before the first in the order of reading.
    void checkTabOrder()
    {
        const std::vector<Item*> chain = m_window.scene->input().tabChain();
        const Item* previous = nullptr;
        Rect previousRect;

        for (Item* item : chain) {
            const Rect rect = visibleRect(*item);

            if (rect.empty() || !item->isEffectivelyVisible() || m_window.scene->isBlocked(*item)) {
                continue;
            }

            if (previous != nullptr && popupAround(*previous) == popupAround(*item) && looked(*item)) {
                const bool mirrored = item->isMirrored();
                const bool above = rect.bottom() <= previousRect.y + Tolerance;
                const bool sameLine =
                    rect.y < previousRect.bottom() - Tolerance && rect.bottom() > previousRect.y + Tolerance;
                // In the column of the one before, or before it along the line.
                const bool notAfter =
                    mirrored ? rect.right() > previousRect.x + Tolerance : rect.x < previousRect.right() - Tolerance;
                const bool before =
                    mirrored ? rect.x >= previousRect.right() - Tolerance : rect.right() <= previousRect.x + Tolerance;

                if ((above && notAfter) || (sameLine && before && !above)) {
                    add("taborder",
                        *item,
                        "Tab comes to it from " + shortly(*previous) + " [" + formatNumber(previousRect.x) + "," +
                            formatNumber(previousRect.y) + " " + size(previousRect) + "], " +
                            (above ? "below it" : "after it on the line") +
                            ": the keys go against the order of reading (`tabNext`, or the order of the items)");
                }
            }

            previous = item;
            previousRect = rect;
        }
    }

    const SearchedWindow& m_window;
    const LayoutCheckOptions& m_options;
    std::vector<LayoutProblem>& m_problems;
    Rect m_area;
    // The items that take the mouse met so far, with their rectangles.
    std::vector<std::pair<Item*, Rect>> m_mice;
};

} // namespace

const std::vector<std::string_view>& layoutProblemKinds()
{
    static const std::vector<std::string_view> kinds{
        "cut", "elided", "overlap", "covered", "outside", "empty", "small", "tab", "unnamed", "contrast", "taborder"};
    return kinds;
}

std::vector<LayoutProblem> checkLayout(const std::vector<SearchedWindow>& windows, const LayoutCheckOptions& options)
{
    std::vector<LayoutProblem> problems;

    for (const SearchedWindow& window : windows) {
        if (window.scene != nullptr) {
            Checker(window, options, problems).run();
        }
    }

    return problems;
}

std::string formatProblem(const LayoutProblem& problem)
{
    return problem.kind + " " + describeItem(*problem.item) + ": " + problem.message;
}

std::vector<std::string> parseProblemKinds(std::string_view text, std::string& error)
{
    std::vector<std::string> kinds;
    std::size_t start = 0;

    while (start <= text.size()) {
        std::size_t end = text.find_first_of(", +", start);

        if (end == std::string_view::npos) {
            end = text.size();
        }

        const std::string_view kind = text.substr(start, end - start);

        if (!kind.empty()) {
            const auto& known = layoutProblemKinds();

            if (std::find(known.begin(), known.end(), kind) == known.end()) {
                std::string list;

                for (const std::string_view name : known) {
                    list += (list.empty() ? "" : ", ") + std::string(name);
                }

                error = "`" + std::string(kind) + "` is not a kind of problem of the layout: " + list;
                return {};
            }

            kinds.emplace_back(kind);
        }

        start = end + 1;
    }

    return kinds;
}

} // namespace ikizama::gui::apptest
