#include "testing/recorder.h"

#include "items/flickable.h"
#include "items/item.h"
#include "items/keynames.h"
#include "items/scene.h"
#include "items/treedump.h"
#include "testing/drivecommand.h"
#include "testing/appdriver.h"
#include "testing/selector.h"
#include "window/vmthread.h"

#include <algorithm>
#include <cmath>
#include <variant>

namespace ikizama::gui::apptest {

namespace {

// Less than this between two actions is the pace of a hand, not a wait (seconds).
constexpr double Pause = 0.25;

std::vector<SearchedWindow> windowsOf(const VmThread& thread)
{
    return searchedWindows(thread);
}

std::string utf8(char32_t code)
{
    std::string text;

    if (code < 0x80) {
        text += char(code);
    }
    else if (code < 0x800) {
        text += char(0xC0 | (code >> 6));
        text += char(0x80 | (code & 0x3F));
    }
    else if (code < 0x10000) {
        text += char(0xE0 | (code >> 12));
        text += char(0x80 | ((code >> 6) & 0x3F));
        text += char(0x80 | (code & 0x3F));
    }
    else {
        text += char(0xF0 | (code >> 18));
        text += char(0x80 | ((code >> 12) & 0x3F));
        text += char(0x80 | ((code >> 6) & 0x3F));
        text += char(0x80 | (code & 0x3F));
    }

    return text;
}

std::string buttonName(MouseButtons button)
{
    switch (button) {
        case buttons::Right:
            return "right";
        case buttons::Middle:
            return "middle";
        case buttons::Back:
            return "back";
        case buttons::Forward:
            return "forward";
        default:
            return "left";
    }
}

std::string modifierNames(Modifiers held)
{
    std::string text;
    const auto add = [&text](const char* name) {
        text += (text.empty() ? "" : "+") + std::string(name);
    };

    if ((held & modifiers::Control) != 0) {
        add("Ctrl");
    }

    if ((held & modifiers::Shift) != 0) {
        add("Shift");
    }

    if ((held & modifiers::Alt) != 0) {
        add("Alt");
    }

    if ((held & modifiers::Super) != 0) {
        add("Meta");
    }

    return text;
}

// A selector that a press at the center of the item would give to the taker.
bool centerReaches(Scene& scene, const Item& item, const Item& taker, MouseButtons button)
{
    const Rect shown = visibleRect(item);

    if (shown.empty()) {
        return false;
    }

    auto takers = scene.input().itemsAt({shown.x + shown.width / 2, shown.y + shown.height / 2});
    std::erase_if(takers, [&](const Item* other) { return (other->acceptedButtons() & button) == 0; });
    return !takers.empty() && takers.front() == &taker;
}

// A selector a person would write: a name or a text, not a position.
bool readable(const std::string& selector)
{
    return !selector.empty() && selector.front() != '@' && selector.find(":nth(") == std::string::npos;
}

} // namespace

std::string formatKeyChord(Key key, Modifiers held)
{
    std::string name;

    for (const NamedKey& named : NamedKeys) {
        if (named.key == key) {
            name = named.name;
        }
    }

    if (name.empty() && key >= keys::F1 && key < keys::F1 + 12) {
        name = "F" + std::to_string(key - keys::F1 + 1);
    }

    if (name.empty() && key > 0x20 && key < 0x110000 && key != 0x7f) {
        name = utf8(char32_t(key));
    }

    if (name.empty()) {
        return {};
    }

    const std::string mods = modifierNames(held);
    return mods.empty() ? name : mods + "+" + name;
}

InputRecorder::InputRecorder(std::string program, std::string file)
    : m_program(std::move(program))
    , m_file(std::move(file))
{
}

void InputRecorder::add(std::string line)
{
    const std::lock_guard lock(m_mutex);
    m_lines.push_back(std::move(line));
}

void InputRecorder::flushTyping()
{
    if (!m_typed.empty()) {
        add("type " + quoteText(std::exchange(m_typed, {})));
    }

    if (!m_keys.empty()) {
        add("key " + std::exchange(m_keys, {}));
    }

    if (!m_scrollSelector.empty()) {
        add("scroll " + std::exchange(m_scrollSelector, {}) + " " + formatNumber(std::round(m_scroll.x)) + " " +
            formatNumber(std::round(m_scroll.y)));
        m_scroll = {};
    }
}

void InputRecorder::beginAction(VmThread& thread, bool typing)
{
    const double now = thread.now();

    if (m_lastAction >= 0 && now - m_lastAction > Pause && m_waiting) {
        flushTyping();
        // Rounded to tenths of a second: the pace of a hand is not exact anyway.
        add("advance " + std::to_string(std::llround((now - m_lastAction) * 10) * 100));
    }
    else if (!typing) {
        flushTyping();
    }

    m_lastAction = now;
    updateWaiting(thread, false);
}

void InputRecorder::updateWaiting(VmThread& thread, bool keep)
{
    // Whether the application waits for the time (what the next pause would be for).
    bool waiting = !thread.timers().empty() || thread.animator().active();

    for (const WindowState& window : thread.windows()) {
        waiting = waiting || window.scene->hasAnimations();
    }

    m_waiting = waiting || (keep && m_waiting);
}

std::string InputRecorder::focusTargetOf(VmThread& thread, WindowId window, Point point) const
{
    const WindowState* state = thread.window(window);

    if (state == nullptr) {
        return {};
    }

    Scene& scene = *state->scene;
    const auto items = scene.input().itemsAt(point);

    if (items.empty()) {
        return {};
    }

    // As the router: the topmost item or its first ancestor that takes the focus by a click.
    for (const Item* item = items.front(); item != nullptr; item = item->parent()) {
        if (item->focusPolicy() == FocusPolicy::Click || item->focusPolicy() == FocusPolicy::Strong) {
            return selectorFor(*item, windowsOf(thread));
        }
    }

    return {};
}

std::string InputRecorder::targetOf(
    VmThread& thread, WindowId window, Point point, MouseButtons button, std::optional<Point>& at) const
{
    const WindowState* state = thread.window(window);

    if (state == nullptr) {
        return {};
    }

    Scene& scene = *state->scene;
    scene.updateLayout();
    auto takers = scene.input().itemsAt(point);
    std::erase_if(takers, [&](const Item* other) { return (other->acceptedButtons() & button) == 0; });

    if (takers.empty()) {
        // Nothing takes it: nothing happens, nothing to play again.
        return {};
    }

    const Item& taker = *takers.front();
    const auto windows = windowsOf(thread);

    // The taker, or the item it is a part of (the rectangle of a button whose area takes the mouse), when a press at its
    // center reaches the same taker: the one with a name or a text.
    // First one that its own step names (`#save`, not `#save >> MouseArea`), then any readable one.
    for (const bool alone : {true, false}) {
        const Item* candidate = &taker;

        for (int level = 0; level < 3 && candidate != nullptr && candidate != &scene.root(); ++level) {
            if (centerReaches(scene, *candidate, taker, button)) {
                const std::string selector = selectorFor(*candidate, windows);

                if (readable(selector) && (!alone || selector.find(">>") == std::string::npos)) {
                    return selector;
                }
            }

            candidate = candidate->parent();
        }
    }

    if (!centerReaches(scene, taker, taker, button)) {
        at = taker.mapFromScene(point);
    }

    return selectorFor(taker, windows);
}

void InputRecorder::input(VmThread& thread, WindowId window, const InputEvent& input)
{
    std::visit(
        [&](const auto& value) {
            using Type = std::decay_t<decltype(value)>;

            if constexpr (std::is_same_v<Type, PointerInput>) {
                pointer(thread, window, value);
            }
            else if constexpr (std::is_same_v<Type, WheelInput>) {
                wheel(thread, window, value);
            }
            else if constexpr (std::is_same_v<Type, KeyInput>) {
                key(thread, window, value);
            }
            else if constexpr (std::is_same_v<Type, TextInput>) {
                beginAction(thread, true);
                m_typed += value.text();
            }
        },
        input);
}

void InputRecorder::pointer(VmThread& thread, WindowId window, const PointerInput& input)
{
    switch (input.kind) {
        case PointerInput::Kind::Press: {
            if (m_press) {
                // A second button while one is held: the first one decides.
                return;
            }

            beginAction(thread);
            Press press;
            press.window = window;
            press.button = input.button;
            press.modifiers = input.modifiers;
            press.position = input.position;
            press.clicks = std::max<std::uint8_t>(1, input.clicks);
            press.selector = targetOf(thread, window, input.position, input.button, press.at);

            if (!press.selector.empty()) {
                m_press = std::move(press);
            }
            else if (const std::string focused = focusTargetOf(thread, window, input.position); !focused.empty()) {
                // Nothing takes the press but it gives the focus (a field without a mouse area).
                add("focus " + focused);
            }

            return;
        }
        case PointerInput::Kind::Move:
            if (m_press && m_press->window == window && !m_press->dragging) {
                const float dx = input.position.x - m_press->position.x;
                const float dy = input.position.y - m_press->position.y;
                m_press->dragging = std::max(std::abs(dx), std::abs(dy)) >= DragThreshold;
            }

            return;
        case PointerInput::Kind::Release: {
            if (!m_press || input.button != m_press->button) {
                return;
            }

            const Press press = *std::exchange(m_press, std::nullopt);
            std::string options;

            if (press.button != buttons::Left) {
                options += " --button " + buttonName(press.button);
            }

            if (press.modifiers != modifiers::None) {
                options += " --modifiers " + modifierNames(press.modifiers);
            }

            if (press.at) {
                options +=
                    " --at " + formatNumber(std::round(press.at->x)) + "," + formatNumber(std::round(press.at->y));
            }

            if (press.dragging) {
                add("drag " + press.selector + " " + formatNumber(std::round(input.position.x - press.position.x)) +
                    " " + formatNumber(std::round(input.position.y - press.position.y)) +
                    (press.at ? " --at " + formatNumber(std::round(press.at->x)) + "," +
                                    formatNumber(std::round(press.at->y))
                              : std::string()));
                return;
            }

            const std::string click = "click " + press.selector + options;
            {
                const std::lock_guard lock(m_mutex);

                if (press.clicks >= 2 && !m_lines.empty() && m_lines.back() == click) {
                    m_lines.back() = "double-click " + press.selector + options;
                    return;
                }
            }
            add(click);
            return;
        }
        case PointerInput::Kind::Cancel:
            m_press.reset();
            return;
        case PointerInput::Kind::Leave:
            return;
    }
}

void InputRecorder::wheel(VmThread& thread, WindowId window, const WheelInput& input)
{
    const WindowState* state = thread.window(window);

    if (state == nullptr) {
        return;
    }

    Scene& scene = *state->scene;
    scene.updateLayout();
    const auto takers = scene.input().itemsAt(input.position);
    const auto taker =
        std::find_if(takers.begin(), takers.end(), [](const Item* item) { return item->acceptsWheel(); });
    if (taker == takers.end()) {
        return;
    }

    const std::string selector = selectorFor(**taker, windowsOf(thread));

    if (selector != m_scrollSelector) {
        beginAction(thread);
        m_scrollSelector = selector;
    }
    else {
        m_lastAction = thread.now();
    }

    float step = 48;

    if (const auto* flickable = dynamic_cast<const Flickable*>(*taker);
        flickable != nullptr && flickable->wheelStep() > 0) {
        step = flickable->wheelStep();
    }

    m_scroll.x += input.delta.x * step;
    m_scroll.y -= input.delta.y * step;
}

void InputRecorder::key(VmThread& thread, WindowId window, const KeyInput& input)
{
    if (!input.pressed) {
        return;
    }

    // U22: the applications are driven with the keys of Windows and Linux: the shortcuts of macOS become those.
    Modifiers held = input.modifiers;

    if ((held & modifiers::Super) != 0 && thread.host().conventions().mac) {
        held = Modifiers((held & ~modifiers::Super) | modifiers::Control);
    }

    const bool command = (input.modifiers & (modifiers::Control | modifiers::Alt | modifiers::Super)) != 0;
    const bool printable = input.key >= 0x20 && input.key != 0x7f && input.key < keys::F1;
    const WindowState* state = thread.window(window);
    const Item* focused = state != nullptr ? state->scene->input().focusItem() : nullptr;

    if (!command && printable && focused != nullptr && focused->acceptsTextInput()) {
        // The text comes with the TextInput that follows.
        return;
    }

    const std::string chord = formatKeyChord(input.key, held);

    if (chord.empty()) {
        return;
    }

    beginAction(thread, true);

    if (!m_typed.empty()) {
        add("type " + quoteText(std::exchange(m_typed, {})));
    }

    m_keys += (m_keys.empty() ? "" : " ") + chord;
}

void InputRecorder::event(VmThread& thread, const Event& event)
{
    if (std::holds_alternative<events::Input>(event)) {
        // After the router: what the input started (a timer, an animation) is a reason to wait after it too.
        updateWaiting(thread, true);
        return;
    }

    const auto* changed = std::get_if<events::WindowChanged>(&event);

    if (changed == nullptr) {
        return;
    }

    if (const WindowState* state = thread.window(changed->window); state != nullptr && state->isPopup()) {
        return;
    }

    const Size size{changed->geometry.logicalWidth, changed->geometry.logicalHeight};

    for (auto& [id, known] : m_sizes) {
        if (id != changed->window) {
            continue;
        }

        if (std::abs(known.width - size.width) >= 0.5f || std::abs(known.height - size.height) >= 0.5f) {
            beginAction(thread);
            std::string line =
                "resize " + formatNumber(std::round(size.width)) + " " + formatNumber(std::round(size.height));
            if (thread.windows().size() > 1) {
                if (const WindowState* state = thread.window(changed->window); state != nullptr) {
                    line += " --window " + quoteText(state->title);
                }
            }

            add(std::move(line));
            known = size;
        }

        return;
    }

    m_sizes.emplace_back(changed->window, size);
}

std::string InputRecorder::text()
{
    flushTyping();
    const std::lock_guard lock(m_mutex);
    std::string text = "# Recorded by `ikizama-gui --record " + m_file + " " + m_program +
                       "`; played again by `ikizama-gui drive " + m_program + " --script " + m_file + "`.\n";
    for (const std::string& line : m_lines) {
        text += line + "\n";
    }

    return text;
}

} // namespace ikizama::gui::apptest
