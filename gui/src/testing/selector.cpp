#include "testing/selector.h"

#include "items/accessibility.h"
#include "items/item.h"
#include "items/scene.h"
#include "items/treedump.h"

#include <ikizama/core/compiler/suggestions.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <iterator>
#include <unordered_set>
#include <utility>

namespace ikizama::gui::apptest {

namespace {

std::string lower(std::string_view text)
{
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return result;
}

bool isNameStart(char c)
{
    return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_' || (static_cast<unsigned char>(c) & 0x80) != 0;
}

bool isNamePart(char c)
{
    return isNameStart(c) || std::isdigit(static_cast<unsigned char>(c)) != 0 || c == '-';
}

// Reads the selector character by character; the first problem stops it.
class Reader
{
public:
    explicit Reader(std::string_view text) : m_text(text)
    {
    }

    [[nodiscard]] bool atEnd() const
    {
        return m_position >= m_text.size();
    }
    [[nodiscard]] char peek() const
    {
        return atEnd() ? '\0' : m_text[m_position];
    }
    bool take(char c)
    {
        if (peek() != c) {
            return false;
        }

        ++m_position;
        return true;
    }
    bool skipSpaces()
    {
        const std::size_t start = m_position;

        while (!atEnd() && std::isspace(static_cast<unsigned char>(peek())) != 0) {
            ++m_position;
        }

        return m_position != start;
    }
    std::string name()
    {
        const std::size_t start = m_position;

        if (!atEnd() && isNameStart(peek())) {
            while (!atEnd() && isNamePart(peek())) {
                ++m_position;
            }
        }

        return std::string(m_text.substr(start, m_position - start));
    }
    std::optional<std::uint64_t> number()
    {
        const std::size_t start = m_position;
        std::uint64_t value = 0;

        while (!atEnd() && std::isdigit(static_cast<unsigned char>(peek())) != 0 && m_position - start < 18) {
            value = value * 10 + std::uint64_t(peek() - '0');
            ++m_position;
        }

        return m_position == start ? std::nullopt : std::optional(value);
    }
    // A text between double quotes, after its opening one.
    std::optional<std::string> quoted()
    {
        std::string result;

        while (!atEnd()) {
            char c = m_text[m_position++];

            if (c == '"') {
                return result;
            }

            if (c == '\\' && !atEnd()) {
                c = m_text[m_position++];
                c = c == 'n' ? '\n' : (c == 't' ? '\t' : c);
            }

            result += c;
        }

        return std::nullopt;
    }
    [[nodiscard]] std::size_t position() const
    {
        return m_position;
    }

private:
    std::string_view m_text;
    std::size_t m_position = 0;
};

void collectText(const Item& item, std::string& text)
{
    if (!item.isVisible()) {
        return;
    }

    ItemDescription description;
    item.describe(description);

    if (!description.readable) {
        return;
    }

    if (!description.text.empty()) {
        if (!text.empty()) {
            text += ' ';
        }

        text += description.text;
        return;
    }

    for (const auto& child : item.children()) {
        collectText(*child, text);
    }
}

std::string ownText(const Item& item)
{
    ItemDescription description;
    item.describe(description);
    return description.text;
}

// The item and its descendants, in the order of the tree.
void collectItems(const std::shared_ptr<Item>& item, std::vector<std::shared_ptr<Item>>& items)
{
    items.push_back(item);

    for (const auto& child : item->children()) {
        if (!child->isSilent()) {
            collectItems(child, items);
        }
    }
}

constexpr std::size_t MaximumCandidates = 5;

} // namespace

std::string textOf(const Item& item)
{
    std::string text = ownText(item);

    if (text.empty()) {
        for (const auto& child : item.children()) {
            collectText(*child, text);
        }
    }

    return text;
}

std::vector<std::string> statesOf(const Item& item)
{
    std::vector<std::string> states;
    const bool visible = item.isEffectivelyVisible();
    const bool offscreen = !item.mapRectToScene(item.boundingRect()).empty() && visibleRect(item).empty();
    states.emplace_back(visible ? (offscreen ? "offscreen" : "visible") : "hidden");
    states.emplace_back(item.isEffectivelyEnabled() ? "enabled" : "disabled");
    ItemDescription description;
    item.describe(description);
    states.insert(states.end(), description.states.begin(), description.states.end());
    return states;
}

bool Selector::Step::asksFor(std::string_view state) const
{
    return std::find(states.begin(), states.end(), state) != states.end();
}

std::optional<Selector> Selector::parse(std::string_view text, std::string& error)
{
    Selector selector;
    selector.m_text = std::string(text);
    Reader reader(text);
    const auto fail = [&](const std::string& message) {
        error = "the selector `" + selector.m_text + "` is not valid: " + message + " (character " +
                std::to_string(reader.position() + 1) + ")";
        return std::nullopt;
    };

    bool child = false;
    reader.skipSpaces();

    for (;;) {
        Step step;
        step.child = child;
        bool empty = true;
        bool spaced = false;

        if (reader.take('@')) {
            const auto reference = reader.number();

            if (!reference || *reference == 0) {
                return fail("`@` is followed by the number of a reference of the tree, as in `@12`");
            }

            step.reference = *reference;
            empty = false;
        }
        else if (reader.take('*')) {
            empty = false;
        }
        else if (std::string type = reader.name(); !type.empty()) {
            step.type = lower(type);
            step.window = step.type == "window";
            empty = false;
        }

        // The other parts: the text may be after a space (`button "Save"`).
        for (;;) {
            const bool space = reader.skipSpaces();
            spaced = space || spaced;
            const char next = reader.peek();

            if (next == '"' || next == '~') {
                step.contains = reader.take('~');

                if (!reader.take('"')) {
                    return fail("`~` is followed by a text in double quotes, as in `~\"part\"`");
                }

                auto value = reader.quoted();

                if (!value) {
                    return fail("the text has no closing `\"`");
                }

                if (step.itemText) {
                    return fail("an item has one text: write `>>` between an item and one inside it");
                }

                step.itemText = std::move(value);
                empty = false;
            }
            else if (!space && reader.take('#')) {
                std::string name = reader.name();

                if (name.empty()) {
                    return fail("`#` is followed by the name of an item, as in `#total`");
                }

                step.name = std::move(name);
                empty = false;
            }
            else if (!space && reader.take(':')) {
                std::string state = reader.name();

                // U16: `:state=open`, the current one of its `states`.
                if (state == "state" && reader.take('=')) {
                    const std::string name = reader.name();

                    if (name.empty()) {
                        return fail("`:state=` is followed by the name of a state, as in `:state=open`");
                    }

                    state += "=" + name;
                }

                if (state.empty()) {
                    return fail("`:` is followed by a state, as in `:hovered`, or by `nth(2)`, `first` or `last`");
                }

                if (state == "nth") {
                    std::optional<std::uint64_t> position;

                    if (!reader.take('(') || !(position = reader.number()) || *position == 0 || *position > 1000000 ||
                        !reader.take(')')) {
                        return fail("`:nth` is followed by a position from 1, as in `:nth(2)`");
                    }

                    step.position = int(*position);
                }
                else if (state == "first") {
                    step.position = 1;
                }
                else if (state == "last") {
                    step.position = -1;
                }
                else {
                    step.states.push_back(state);
                }

                empty = false;
            }
            else {
                break;
            }
        }

        if (empty) {
            return fail(selector.m_steps.empty() && reader.atEnd()
                            ? "it is empty"
                            : "an item is expected here: a type, `#name`, a \"text\" or `@reference`");
        }

        if (step.window && !selector.m_steps.empty()) {
            return fail("`window` comes first");
        }

        selector.m_steps.push_back(std::move(step));

        if (reader.atEnd()) {
            return selector;
        }

        if (!reader.take('>')) {
            return fail(spaced ? "write `>>` between an item and one inside it" : "unexpected character");
        }

        child = !reader.take('>');
        reader.skipSpaces();
    }
}

bool Selector::matches(const Step& step, const Item& item, bool hidden)
{
    if (!hidden && !step.asksFor("hidden") && !item.isEffectivelyVisible()) {
        return false;
    }

    if (step.reference != 0 && item.reference() != step.reference) {
        return false;
    }

    // U28: a type is also a role of the accessibility tree (`button` finds a ToolButton, `checkbox` a CheckBox).
    std::optional<AccessibleInfo> accessible;
    const auto info = [&]() -> const AccessibleInfo& {
        if (!accessible) {
            accessible = accessibleInfo(item);
        }

        return *accessible;
    };

    if (!step.type.empty() && lower(item.shownType()) != step.type && lower(item.typeName()) != step.type) {
        const auto role = roleNamed(step.type);

        if (!role || info().role != *role || !isAccessibleNode(item, info())) {
            return false;
        }
    }

    if (step.name && item.name() != *step.name) {
        return false;
    }

    if (step.itemText) {
        // Without a type nor a name, the item that has the text itself, not those around it.
        const bool alone = step.type.empty() && !step.name && step.reference == 0;
        const std::string text = alone ? ownText(item) : textOf(item);
        const auto has = [&](const std::string& written) {
            return step.contains ? !written.empty() && lower(written).find(lower(*step.itemText)) != std::string::npos
                                 : written == *step.itemText;
        };

        // U28: or the name that a screen reader says (a button with an icon alone, named by its tooltip).
        if (!has(text) && (alone || !isAccessibleNode(item, info()) || !has(info().name))) {
            return false;
        }
    }

    if (!step.states.empty()) {
        const auto states = statesOf(item);

        for (const std::string& state : step.states) {
            if (std::find(states.begin(), states.end(), state) == states.end()) {
                return false;
            }
        }
    }

    return true;
}

std::vector<Found> Selector::find(const std::vector<SearchedWindow>& windows, std::size_t count, bool hidden) const
{
    std::vector<Found> found;

    for (std::size_t index = 0; index < count; ++index) {
        const Step& step = m_steps[index];
        std::vector<Found> next;

        if (step.window) {
            for (const SearchedWindow& window : windows) {
                if (window.popup && m_steps.size() == 1) {
                    // U24: the window itself; what is in its popups is found inside it.
                    continue;
                }

                const bool titled =
                    !step.itemText ||
                    (step.contains ? lower(window.title).find(lower(*step.itemText)) != std::string::npos
                                   : window.title == *step.itemText);
                if (titled && window.scene != nullptr) {
                    next.push_back({window.scene->rootItem(), window.id});
                }
            }
        }
        else {
            // Where to look: under the items found so far, or everywhere.
            std::unordered_set<const Item*> seen;
            const auto look = [&](const std::shared_ptr<Item>& item, WindowId window) {
                if (matches(step, *item, hidden) && seen.insert(item.get()).second) {
                    next.push_back({item, window});
                }
            };

            if (index == 0) {
                for (const SearchedWindow& window : windows) {
                    std::vector<std::shared_ptr<Item>> items;

                    if (window.scene != nullptr) {
                        collectItems(window.scene->rootItem(), items);
                    }

                    for (const auto& item : items) {
                        look(item, window.id);
                    }
                }
            }

            for (const Found& parent : found) {
                for (const auto& child : parent.item->children()) {
                    std::vector<std::shared_ptr<Item>> items;

                    if (step.child) {
                        items.push_back(child);
                    }
                    else {
                        collectItems(child, items);
                    }

                    for (const auto& item : items) {
                        look(item, parent.window);
                    }
                }
            }
        }

        // U25: a text alone that a control has and the text inside it too is the control's (a menu item and its label).
        if (step.itemText && step.type.empty() && !step.name && step.reference == 0 && next.size() > 1) {
            std::unordered_set<const Item*> matched;

            for (const Found& each : next) {
                matched.insert(each.item.get());
            }

            std::erase_if(next, [&](const Found& each) {
                for (const Item* above = each.item->parent(); above != nullptr; above = above->parent()) {
                    if (matched.contains(above)) {
                        return true;
                    }
                }

                return false;
            });
        }

        if (step.position != 0) {
            const std::size_t position = step.position < 0 ? next.size() : std::size_t(step.position);

            if (position == 0 || position > next.size()) {
                next.clear();
            }
            else {
                next = {next[position - 1]};
            }
        }

        found = std::move(next);
    }

    return found;
}

std::vector<Found> Selector::find(const std::vector<SearchedWindow>& windows) const
{
    return find(windows, m_steps.size(), false);
}

std::string Selector::explainNothing(const std::vector<SearchedWindow>& windows) const
{
    if (windows.empty()) {
        return "no window is open";
    }

    const auto list = [](const std::vector<std::shared_ptr<Item>>& items) {
        std::string text;

        for (std::size_t index = 0; index < items.size() && index < MaximumCandidates; ++index) {
            text += "\n  " + describeItem(*items[index]);
        }

        if (items.size() > MaximumCandidates) {
            text += "\n  ... and " + std::to_string(items.size() - MaximumCandidates) + " more";
        }

        return text;
    };

    // Hidden items that match.
    if (const auto found = find(windows, m_steps.size(), true); !found.empty()) {
        std::vector<std::shared_ptr<Item>> items;

        for (const Found& match : found) {
            items.push_back(match.item);
        }

        return std::string(items.size() == 1 ? "an item matches but is hidden" : "the items that match are hidden") +
               " (add `:hidden` to find it):" + list(items);
    }

    // The first step that finds nothing, and where it looked.
    std::size_t failing = 0;

    while (failing + 1 < m_steps.size() && !find(windows, failing + 1, false).empty()) {
        ++failing;
    }

    const Step& step = m_steps[failing];

    if (step.window) {
        std::string text = "the windows open are:";

        for (const SearchedWindow& window : windows) {
            if (!window.popup) {
                text += " \"" + window.title + "\"";
            }
        }

        return text;
    }

    std::vector<std::shared_ptr<Item>> items;

    if (failing == 0) {
        for (const SearchedWindow& window : windows) {
            if (window.scene != nullptr) {
                collectItems(window.scene->rootItem(), items);
            }
        }
    }
    else {
        for (const Found& parent : find(windows, failing, false)) {
            for (const auto& child : parent.item->children()) {
                collectItems(child, items);
            }
        }
    }

    std::erase_if(items, [](const auto& item) { return !item->isEffectivelyVisible(); });

    if (step.position != 0) {
        // Fewer than the position asked.
        Step all = step;
        all.position = 0;
        std::vector<std::shared_ptr<Item>> matching;
        std::copy_if(items.begin(), items.end(), std::back_inserter(matching), [&](const auto& item) {
            return matches(all, *item, false);
        });

        if (!matching.empty()) {
            return "only " + std::to_string(matching.size()) + (matching.size() == 1 ? " matches" : " match") +
                   " without the position:" + list(matching);
        }
    }

    // The closest: those that match when a part of the step is left out, then names and texts like the ones asked.
    std::vector<std::pair<int, std::shared_ptr<Item>>> scored;
    const auto close = [](const std::string& a, const std::string& b) {
        const std::string first = lower(a);
        const std::string second = lower(b);
        // A letter out of place counts 2.
        const std::size_t tolerance = first.size() < 4 ? 1 : std::max<std::size_t>(2, first.size() / 3);
        return !first.empty() && !second.empty() &&
               (first == second || first.find(second) != std::string::npos || second.find(first) != std::string::npos ||
                core::compiler::editDistance(first, second) <= tolerance);
    };

    for (const auto& item : items) {
        int score = 0;
        const std::string shown = lower(item->shownType());
        const std::string type = lower(item->typeName());

        if (!step.type.empty()) {
            score += shown == step.type || type == step.type ? 2 : (close(shown, step.type) ? 1 : 0);
        }

        if (step.name && !item->name().empty()) {
            score += item->name() == *step.name ? 3 : (close(item->name(), *step.name) ? 3 : 0);
        }

        if (step.itemText) {
            const bool alone = step.type.empty() && !step.name;
            const std::string text =
                alone || (shown != step.type && type != step.type) ? ownText(*item) : textOf(*item);
            score += text == *step.itemText ? 4 : (close(text, *step.itemText) ? 3 : 0);
        }

        if (score > 0) {
            scored.emplace_back(score, item);
        }
    }

    std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::string where;

    if (failing > 0) {
        where = " inside the item found before it";
    }

    if (scored.empty()) {
        return "nothing like it is visible" + where;
    }

    std::vector<std::shared_ptr<Item>> candidates;

    for (const auto& [score, item] : scored) {
        // Far from the best ones only when there is nothing better.
        if (score * 2 >= scored.front().first) {
            candidates.push_back(item);
        }
    }

    return "the closest" + where + (candidates.size() == 1 ? " is:" : " are:") + list(candidates);
}

namespace {

// A text in double quotes as the selectors read it.
std::string quotedForSelector(const std::string& text)
{
    std::string result = "\"";

    for (const char c : text) {
        switch (c) {
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\t':
                result += "\\t";
                break;
            default:
                result += c;
        }
    }

    return result + "\"";
}

bool isWrittenName(const std::string& name)
{
    return !name.empty() && isNameStart(name.front()) && std::all_of(name.begin(), name.end(), isNamePart);
}

// The first characters of a long text, whole characters.
std::string beginning(const std::string& text, std::size_t characters)
{
    std::size_t count = 0;

    for (std::size_t index = 0; index < text.size(); ++index) {
        if ((static_cast<unsigned char>(text[index]) & 0xC0) != 0x80 && count++ == characters) {
            return text.substr(0, index);
        }
    }

    return text;
}

// The steps that may name the item alone, the best first.
std::vector<std::string> stepsFor(const Item& item)
{
    std::vector<std::string> steps;
    const std::string type = isWrittenName(item.shownType()) ? item.shownType() : std::string(item.typeName());
    const auto texted = [](const std::string& text) {
        constexpr std::size_t Longest = 40;
        return text.size() > Longest * 4 || beginning(text, Longest) != text
                   ? "~" + quotedForSelector(beginning(text, 30))
                   : quotedForSelector(text);
    };

    if (isWrittenName(item.name())) {
        steps.push_back("#" + item.name());
    }

    if (const std::string own = ownText(item); !own.empty()) {
        steps.push_back(texted(own));
    }

    if (const std::string text = textOf(item); !text.empty()) {
        steps.push_back(type + " " + texted(text));
    }

    if (isWrittenName(item.name())) {
        steps.push_back(type + "#" + item.name());
    }

    steps.push_back(type);
    return steps;
}

} // namespace

std::string windowHeading(const SearchedWindow& window)
{
    const std::string title = "window \"" + window.title + "\"";
    return window.popup ? "popup of " + title + " at " + formatNumber(window.area.x) + "," + formatNumber(window.area.y)
                        : title;
}

std::string selectorFor(const Item& item, const std::vector<SearchedWindow>& windows)
{
    WindowId windowId = 0;
    const SearchedWindow* window = nullptr;

    for (const SearchedWindow& searched : windows) {
        if (searched.scene != nullptr && item.scene() == searched.scene) {
            windowId = searched.id;
            window = &searched;
        }
    }

    if (window == nullptr) {
        return {};
    }

    std::string prefix;

    if (std::count_if(windows.begin(), windows.end(), [](const auto& searched) { return !searched.popup; }) > 1) {
        std::size_t titled = 0;

        for (const SearchedWindow& searched : windows) {
            titled += !searched.popup && searched.title == window->title ? 1 : 0;
        }

        if (titled == 1) {
            prefix = "window " + quotedForSelector(window->title) + " >> ";
        }
    }

    const auto finds = [&](const std::string& text, std::size_t& count, std::size_t& position) {
        std::string error;
        const auto selector = Selector::parse(text, error);

        if (!selector) {
            return false;
        }

        const auto found = selector->find(windows);
        count = found.size();
        position = 0;

        for (std::size_t index = 0; index < found.size(); ++index) {
            if (found[index].item.get() == &item && found[index].window == windowId) {
                position = index + 1;
            }
        }

        return position != 0;
    };
    std::size_t count = 0;
    std::size_t position = 0;
    const auto steps = stepsFor(item);

    for (const std::string& step : steps) {
        if (finds(prefix + step, count, position) && count == 1) {
            return prefix + step;
        }
    }

    // Inside the nearest ancestor that a name finds.
    for (const Item* ancestor = item.parent(); ancestor != nullptr; ancestor = ancestor->parent()) {
        if (!isWrittenName(ancestor->name())) {
            continue;
        }

        const std::string around = prefix + "#" + ancestor->name();
        std::size_t aroundCount = 0;
        std::size_t aroundPosition = 0;
        // The ancestor is not the item: only the count matters.
        static_cast<void>(finds(around, aroundCount, aroundPosition));

        if (aroundCount != 1) {
            continue;
        }

        for (const std::string& step : steps) {
            if (finds(around + " >> " + step, count, position)) {
                return around + " >> " + step + (count == 1 ? "" : ":nth(" + std::to_string(position) + ")");
            }
        }
    }

    // The position among those of its kind.
    for (auto step = steps.rbegin(); step != steps.rend(); ++step) {
        if (finds(prefix + *step, count, position)) {
            return prefix + *step + (count == 1 ? "" : ":nth(" + std::to_string(position) + ")");
        }
    }

    return "@" + std::to_string(item.reference());
}

} // namespace ikizama::gui::apptest
