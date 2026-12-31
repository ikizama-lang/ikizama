#include "testing/appdriver.h"

#include "items/flickable.h"
#include "items/item.h"
#include "items/keynames.h"
#include "items/popup.h"
#include "items/scene.h"
#include "items/treedump.h"
#include "window/vmthread.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace ikizama::gui::apptest {

namespace {

// A drag: its moves, and the frames still at its end (a Flickable dragged does not go on).
constexpr int DragMoves = 10;
// Along the longer side of the drag; a little over, so that the rounding of the positions never falls short.
constexpr float DragStart = DragThreshold + 1;
constexpr int DragStillFrames = 12;
// U21b: the longest a scroll into view may take before a click.
constexpr double RevealSeconds = 3;

std::string milliseconds(double seconds)
{
    return std::to_string(std::lround(seconds * 1000)) + " ms";
}

// The characters of a UTF-8 text, each as its bytes and its code point.
std::vector<std::pair<std::string, char32_t>> charactersOf(std::string_view text)
{
    std::vector<std::pair<std::string, char32_t>> characters;

    for (std::size_t index = 0; index < text.size();) {
        const auto first = static_cast<unsigned char>(text[index]);
        const std::size_t length = first < 0x80 ? 1 : (first < 0xe0 ? 2 : (first < 0xf0 ? 3 : 4));
        char32_t code = first < 0x80 ? first : first & (0xffu >> (length + 1));
        const std::size_t end = std::min(index + length, text.size());

        for (std::size_t next = index + 1; next < end; ++next) {
            code = (code << 6) | (static_cast<unsigned char>(text[next]) & 0x3f);
        }

        characters.emplace_back(std::string(text.substr(index, end - index)), code);
        index = end;
    }

    return characters;
}

// The key that types the character: its own code, lower case for the letters of ASCII (the codes of SDL).
Key keyOf(char32_t character)
{
    if (character == '\n') {
        return keys::Return;
    }

    return keys::character(character >= 'A' && character <= 'Z' ? character + ('a' - 'A') : character);
}

[[noreturn]] void fail(const std::string& message)
{
    throw DriveError(DriveError::Kind::Failure, message);
}

[[noreturn]] void misuse(const std::string& message)
{
    throw DriveError(DriveError::Kind::Usage, message);
}

std::string indented(const std::string& text)
{
    std::string result;
    std::size_t start = 0;

    while (start < text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        result += "\n  " + text.substr(start, end - start);
        start = end + 1;
    }

    return result;
}

} // namespace

void applyTestProfile(ApplicationOptions& options, float scale)
{
    options.headless = true;
    options.headlessScale = scale;
    options.gpuOnDemand = true;
    options.dialogsWait = true;
    options.fonts.systemFonts = false;
    options.quitOnLastWindowClosed = false;
    options.frames.reset();
    options.windows.clear();
    // U29: every test starts from an empty folder of its own.
    options.data = DataFolderOptions{};
    options.data.temporary = true;
}

AppDriver::AppDriver(VmThread& thread) : m_thread(thread)
{
}

void AppDriver::start()
{
    // The first step waits for the first frame; after two more every window has been made by the main thread and has
    // told its geometry, whichever of the two threads was faster.
    for (int index = 0; index < 3; ++index) {
        step();
    }
}

void AppDriver::step()
{
    if (m_running) {
        misuse("a handler of the application cannot run the application: use `ui::test` only in the test itself");
    }

    m_running = true;
    const bool going = m_thread.step();
    m_running = false;
    m_hadWindow = m_hadWindow || !m_thread.windows().empty();

    if (!going) {
        throw DriveError(DriveError::Kind::Stopped, "the application is ending");
    }
}

void AppDriver::send(WindowId window, const InputEvent& input)
{
    if (m_running) {
        misuse("a handler of the application cannot use its items as a user: use `ui::test` only in the test itself");
    }

    m_running = true;
    m_window = window;
    m_keyWindow = m_thread.applicationWindow(window);
    m_thread.dispatchInput(window, input);
    m_running = false;
    throwPending();
}

void AppDriver::frame()
{
    step();
    throwPending();
}

void AppDriver::advance(double seconds)
{
    const double end = m_thread.now() + seconds;

    while (m_thread.now() < end - 1e-9) {
        frame();
    }
}

void AppDriver::finishAnimations(double limit)
{
    const double start = m_thread.now();

    while (m_thread.animator().hasEnding()) {
        if (m_thread.now() - start >= limit - 1e-9) {
            fail("the animations did not end in " + milliseconds(limit) + ": " + activity());
        }

        frame();
    }
}

void AppDriver::settle(double limit)
{
    const double start = m_thread.now();

    for (;;) {
        // U15: the animations that end are waited for, not those that loop forever.
        bool waiting =
            (m_thread.frameRequested() && !m_thread.onlyEndlessAnimations()) || m_thread.animator().hasEnding();
        for (const VmThread::TimerState& timer : m_thread.timers()) {
            // The ones due in the time given, and those started meanwhile that would be: a function that starts itself
            // again and again never settles.
            waiting = waiting || (!timer.repeating && (timer.due <= start + limit || timer.delay <= limit));
        }

        if (!waiting) {
            if (!m_thread.dialogs().empty()) {
                // U24: nobody will answer it.
                fail("a dialog of the system waits for an answer: " +
                     describeDialog(m_thread.dialogs().front().request) +
                     ". Give one with `ui::test::answerDialog()` (`answer-dialog`)");
            }

            return;
        }

        if (m_thread.now() - start >= limit - 1e-9) {
            fail("the application did not settle in " + milliseconds(limit) + ": " + activity() +
                 ". Use `ui::test::advance()` to let a time pass, or `ui::test::waitFor()` and `waitUntil()`");
        }

        frame();
    }
}

std::string AppDriver::activity()
{
    std::string text;
    const auto add = [&text](const std::string& what) {
        text += (text.empty() ? "" : "; ") + what;
    };

    for (const WindowState& window : m_thread.windows()) {
        for (const Item* item : window.scene->animatingItems()) {
            add("an animation goes on: " + describeItem(*item));
        }
    }

    // U15: the items whose properties an animation that ends moves (one that loops forever is not waited for).
    for (const WindowState& window : m_thread.windows()) {
        std::vector<const Item*> pending{&window.scene->root()};

        while (!pending.empty()) {
            const Item* item = pending.back();
            pending.pop_back();

            if (const auto animated = item->animatedProperties();
                !animated.empty() && m_thread.animator().hasEnding()) {
                std::string names;

                for (const auto name : animated) {
                    names += (names.empty() ? "`" : "`, `") + std::string(name);
                }

                add("an animation of " + names + "` goes on: " + describeItem(*item));
            }

            for (const auto& child : item->children()) {
                pending.push_back(child.get());
            }
        }
    }

    for (const VmThread::TimerState& timer : m_thread.timers()) {
        if (!timer.repeating) {
            add("a timer of `ui::after(" + std::to_string(std::lround(timer.delay * 1000)) + ")` is waiting");
        }
    }

    return text.empty() ? "its items go on changing at every frame" : text;
}

void AppDriver::waitUntil(const std::function<bool()>& condition,
                          double limit,
                          const std::function<std::string()>& what)
{
    const double start = m_thread.now();

    while (!condition()) {
        if (m_thread.now() - start >= limit - 1e-9) {
            fail(what() + " (waited " + milliseconds(limit) + ")");
        }

        frame();
    }
}

void AppDriver::updateLayout()
{
    for (const WindowState& window : m_thread.windows()) {
        window.scene->updateLayout();
    }
}

std::vector<SearchedWindow> searchedWindows(const VmThread& thread)
{
    std::vector<SearchedWindow> result;

    for (const WindowState& window : thread.windows()) {
        const WindowState* application = thread.window(thread.applicationWindow(window.id));
        result.push_back({window.id,
                          application != nullptr ? application->title : window.title,
                          window.scene.get(),
                          window.isPopup(),
                          window.area,
                          window.modal,
                          window.content.background});
    }

    return result;
}

std::vector<SearchedWindow> AppDriver::windows()
{
    return searchedWindows(m_thread);
}

std::string AppDriver::tree(bool references)
{
    updateLayout();
    std::string text;
    const auto open = windows();

    for (const SearchedWindow& window : open) {
        if (open.size() > 1) {
            text += windowHeading(window) + "\n";
        }

        text += dumpTree(window.scene->root(), {.references = references});
    }

    return text;
}

std::string AppDriver::accessibilityTree(const Item* item, const AccessibleTreeOptions& options)
{
    updateLayout();

    if (item != nullptr) {
        return dumpAccessibilityTree(*item, {}, options);
    }

    std::string text;
    const auto open = windows();

    for (const SearchedWindow& window : open) {
        if (open.size() > 1) {
            text += windowHeading(window) + "\n";
        }

        text += dumpAccessibilityTree(window.scene->root(), window.title, options);
    }

    return text;
}

namespace {

Selector parsed(std::string_view text)
{
    std::string error;
    auto selector = Selector::parse(text, error);

    if (!selector) {
        misuse(error);
    }

    return *std::move(selector);
}

std::string severalMatch(const Selector& selector, const std::vector<Found>& found)
{
    constexpr std::size_t Shown = 10;
    std::string text = "the selector `" + selector.text() + "` matches " + std::to_string(found.size()) +
                       " items: add a name, a text or `:nth(n)`, or say what they are in (`#card >> ...`)";
    for (std::size_t index = 0; index < found.size() && index < Shown; ++index) {
        text += "\n  " + describeItem(*found[index].item);
    }

    if (found.size() > Shown) {
        text += "\n  ... and " + std::to_string(found.size() - Shown) + " more";
    }

    return text;
}

} // namespace

std::vector<Found> AppDriver::findAll(std::string_view selector)
{
    const Selector parsedSelector = parsed(selector);
    updateLayout();
    return parsedSelector.find(windows());
}

Found AppDriver::find(std::string_view selector)
{
    const Selector parsedSelector = parsed(selector);
    updateLayout();
    auto found = parsedSelector.find(windows());

    if (found.empty()) {
        fail("no item matches the selector `" + parsedSelector.text() +
             "`: " + parsedSelector.explainNothing(windows()));
    }

    if (found.size() > 1) {
        fail(severalMatch(parsedSelector, found));
    }

    return std::move(found.front());
}

Found AppDriver::found(Item& item)
{
    updateLayout();

    for (const WindowState& window : m_thread.windows()) {
        if (item.scene() == window.scene.get()) {
            return {item.shared_from_this(), window.id};
        }
    }

    fail("the item is not in an open window: " + describeItem(item));
}

void AppDriver::waitFor(std::string_view selector, const std::string& state, double limit)
{
    const Selector parsedSelector = parsed(selector);
    const bool gone = state == "gone";
    std::vector<Found> found;
    waitUntil(
        [&] {
            updateLayout();
            found = parsedSelector.find(windows());

            if (gone) {
                return found.empty();
            }

            if (found.size() != 1) {
                return false;
            }

            const auto states = statesOf(*found.front().item);
            return std::find(states.begin(), states.end(), state) != states.end();
        },
        limit,
        [&]() -> std::string {
            if (gone) {
                return "the selector `" + parsedSelector.text() +
                       "` still matches: " + describeItem(*found.front().item);
            }

            if (found.empty()) {
                return "no item matches the selector `" + parsedSelector.text() +
                       "`: " + parsedSelector.explainNothing(windows());
            }

            if (found.size() > 1) {
                return severalMatch(parsedSelector, found);
            }

            return "the item is not `" + state + "`: " + describeItem(*found.front().item);
        });
}

Scene& AppDriver::scene(const Found& target)
{
    Scene* scene = target.item->scene();

    if (scene == nullptr) {
        fail("the item is not in a window any more: " + describeItem(*target.item));
    }

    return *scene;
}

Point AppDriver::pointOn(const Found& target, const PointerOptions& options, bool press, bool reveal)
{
    updateLayout();
    static_cast<void>(scene(target));
    checkNotBlocked(target);
    const Item& item = *target.item;

    if (!item.isEffectivelyVisible()) {
        fail("the item is hidden: " + describeItem(item));
    }

    if (press && !item.isEffectivelyEnabled()) {
        fail("the item is disabled: " + describeItem(item));
    }

    if (item.boundingRect().empty()) {
        fail("the item has no size: " + describeItem(item));
    }

    if (reveal) {
        revealInFlickables(item, options);
    }

    const Rect visible = visibleRect(item);
    const Point point = options.at ? item.mapToScene(*options.at)
                                   : Point{visible.x + visible.width / 2, visible.y + visible.height / 2};
    if (visible.empty() || (options.at && !visible.contains(point))) {
        const Item* flickable = item.parent();

        while (flickable != nullptr && dynamic_cast<const Flickable*>(flickable) == nullptr) {
            flickable = flickable->parent();
        }

        fail(
            (visible.empty() ? "the item is out of what the window shows: " : "that point of the item is not shown: ") +
            describeItem(item) +
            (flickable != nullptr ? "\nscroll what it is in (`ui::test::scroll()`): " + describeItem(*flickable) : ""));
    }

    checkUncovered(target, point, press ? options.button : buttons::None);
    return point;
}

void AppDriver::revealInFlickables(const Item& item, const PointerOptions& options)
{
    std::vector<const Flickable*> flickables;

    for (const Item* parent = item.parent(); parent != nullptr; parent = parent->parent()) {
        if (const auto* flickable = dynamic_cast<const Flickable*>(parent)) {
            flickables.push_back(flickable);
        }
    }

    if (flickables.empty()) {
        return;
    }

    const Rect whole = item.mapRectToScene(item.boundingRect());
    // What is under the edges of a view that something over it covers is not shown (Flickable::scrollPadding()).
    const Rect shown = uncoveredRect(item);
    const bool hidden =
        options.at ? !shown.contains(item.mapToScene(*options.at))
                   : shown.width * shown.height < whole.width * whole.height - 0.5f * (whole.width + whole.height);
    if (!hidden) {
        return;
    }

    item.revealInAncestors(options.at ? Rect{options.at->x, options.at->y, 0, 0} : item.boundingRect());
    // Until they stop (a scroll is animated).
    const double start = m_thread.now();

    while (std::any_of(flickables.begin(), flickables.end(), [](const Flickable* f) { return f->isFlicking(); })) {
        if (m_thread.now() - start >= RevealSeconds) {
            fail("the views around the item did not stop scrolling to it: " + describeItem(item));
        }

        frame();
    }

    updateLayout();
}

std::optional<Obstruction> obstructionAt(Scene& scene, const Item& item, Point point, MouseButtons button)
{
    // Who receives the event: the topmost item that takes it.
    std::vector<Item*> takers = scene.input().itemsAt(point);

    if (button != buttons::None) {
        const bool focusable = std::any_of(takers.begin(), takers.end(), [](const Item* taker) {
            return taker->focusPolicy() == FocusPolicy::Click || taker->focusPolicy() == FocusPolicy::Strong;
        });
        std::erase_if(takers, [&](const Item* taker) { return (taker->acceptedButtons() & button) == 0; });

        if (takers.empty() && !focusable) {
            return Obstruction{};
        }
    }

    const auto inside = [&item](const Item* other) {
        return other == &item || item.isAncestorOf(*other);
    };
    const Item* taker = takers.empty() ? nullptr : takers.front();

    if (taker != nullptr && inside(taker)) {
        return std::nullopt;
    }

    if (taker != nullptr && std::any_of(takers.begin(), takers.end(), inside)) {
        // It would take the event, but another one is over it (the scrim of a dialog).
        return Obstruction{taker};
    }

    for (const Item* above : scene.input().pick(point)) {
        if (above == &item) {
            break;
        }

        if (!inside(above) && Scene::paintsFill(*above) && above->effectiveOpacity() > 0.5f) {
            return Obstruction{above};
        }
    }

    // The item itself takes nothing (the caption of a button): the one that does must be about it, one of its ancestors,
    // an area beside it, or one that fills something it is in.
    if (taker != nullptr && !taker->isAncestorOf(item)) {
        const Item* around = taker->parent();
        const bool beside = around == item.parent();

        if (!beside && (around == nullptr || around == &scene.root() || !around->isAncestorOf(item))) {
            return Obstruction{taker};
        }
    }

    return std::nullopt;
}

void AppDriver::checkUncovered(const Found& target, Point point, MouseButtons button)
{
    const Item& item = *target.item;
    const auto obstruction = obstructionAt(scene(target), item, point, button);

    if (!obstruction) {
        return;
    }

    const std::string at = formatNumber(point.x) + "," + formatNumber(point.y);

    if (obstruction->by == nullptr) {
        fail("nothing takes the press at " + at + ": " + describeItem(item));
    }

    fail("at " + at + " the item is covered by another one:\n  " + describeItem(item) + "\nis under\n  " +
         describeItem(*obstruction->by));
}

void AppDriver::moveTo(WindowId window, Point point, Modifiers modifiers)
{
    PointerInput input;
    input.kind = PointerInput::Kind::Move;
    input.position = point;
    input.buttons = m_held;
    input.modifiers = modifiers;
    m_position = point;
    m_modifiers = modifiers;
    send(window, input);
    frame();
}

void AppDriver::pressAt(WindowId window, Point point, const PointerOptions& options, std::uint8_t clicks)
{
    PointerInput input;
    input.kind = PointerInput::Kind::Press;
    input.position = point;
    input.button = options.button;
    input.buttons = options.button;
    input.modifiers = options.modifiers;
    input.clicks = clicks;
    m_held = options.button;
    m_position = point;
    m_modifiers = options.modifiers;
    send(window, input);
    frame();
}

void AppDriver::move(const Found& target, const PointerOptions& options)
{
    moveTo(target.window, pointOn(target, options, false), options.modifiers);
}

void AppDriver::press(const Found& target, const PointerOptions& options)
{
    if (m_held != buttons::None) {
        misuse("a button of the mouse is held already: release it first");
    }

    const Point point = pointOn(target, options, true);
    moveTo(target.window, point, options.modifiers);
    pressAt(target.window, point, options, 1);
}

void AppDriver::release()
{
    if (m_held == buttons::None) {
        misuse("no button of the mouse is held");
    }

    PointerInput input;
    input.kind = PointerInput::Kind::Release;
    input.position = m_position;
    input.button = std::exchange(m_held, buttons::None);
    input.modifiers = m_modifiers;
    send(m_window, input);
    frame();
}

void AppDriver::click(const Found& target, const PointerOptions& options)
{
    press(target, options);
    release();
}

void AppDriver::doubleClick(const Found& target, const PointerOptions& options)
{
    click(target, options);
    pressAt(target.window, m_position, options, 2);
    release();
}

void AppDriver::dragTo(WindowId window, Point from, Point to, const PointerOptions& options)
{
    pressAt(window, from, options, 1);
    // Just over the distance where a drag starts, then the rest: what is dragged starts from there (as under a hand,
    // which moves by small steps), so that it loses the same few units whatever the length of the drag.
    const float length = std::max(std::abs(to.x - from.x), std::abs(to.y - from.y));
    const float first = length > DragStart ? DragStart / length : 1.0f;

    for (int index = 0; index <= DragMoves; ++index) {
        const float part = first + (1 - first) * float(index) / float(DragMoves);
        moveTo(window, {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part}, options.modifiers);
    }

    for (int index = 0; index < DragStillFrames; ++index) {
        frame();
    }

    moveTo(window, to, options.modifiers);
    release();
}

void AppDriver::drag(const Found& target, Point distance, const PointerOptions& options)
{
    if (m_held != buttons::None) {
        misuse("a button of the mouse is held already: release it first");
    }

    const Point from = pointOn(target, options, true);
    moveTo(target.window, from, options.modifiers);
    dragTo(target.window, from, {from.x + distance.x, from.y + distance.y}, options);
}

void AppDriver::drag(const Found& target, const Found& destination, const PointerOptions& options)
{
    if (target.window != destination.window) {
        misuse("the two items of a drag are in the same window");
    }

    if (m_held != buttons::None) {
        misuse("a button of the mouse is held already: release it first");
    }

    const Point from = pointOn(target, options, true);
    const Rect shown = visibleRect(*destination.item);

    if (shown.empty()) {
        fail("the item to drag onto is not shown: " + describeItem(*destination.item));
    }

    moveTo(target.window, from, options.modifiers);
    dragTo(target.window, from, {shown.x + shown.width / 2, shown.y + shown.height / 2}, options);
}

DropAction AppDriver::drop(const Found& target, MimeData data, const PointerOptions& options)
{
    checkNotBlocked(target);
    updateLayout();
    const Rect shown = visibleRect(*target.item);

    if (shown.empty()) {
        fail("the item to drop onto is not shown: " + describeItem(*target.item));
    }

    const Point to = options.at ? target.item->mapToScene(*options.at)
                                : Point{shown.x + shown.width / 2, shown.y + shown.height / 2};
    // From the top edge of the window, as from another window above it.
    const Point from{to.x, 0};

    for (int index = 0; index <= DragMoves; ++index) {
        const float part = float(index) / float(DragMoves);
        DropInput move;
        move.kind = DropInput::Kind::Move;
        move.position = {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part};
        send(target.window, move);
        frame();
    }

    DropInput release;
    release.kind = DropInput::Kind::Drop;
    release.position = to;
    release.data = m_thread.host().offerDropData(std::move(data));
    send(target.window, release);
    frame();
    return scene(target).input().lastDropAction();
}

void AppDriver::scroll(const Found& target, Point distance)
{
    const Point point = pointOn(target, {}, false, false);
    moveTo(target.window, point, modifiers::None);
    // In steps of the Flickable that receives it.
    float step = 48;
    const auto takers = scene(target).input().itemsAt(point);
    const auto taker =
        std::find_if(takers.begin(), takers.end(), [](const Item* item) { return item->acceptsWheel(); });
    if (taker == takers.end()) {
        fail("nothing takes the wheel over the item: " + describeItem(*target.item));
    }

    if (const auto* flickable = dynamic_cast<const Flickable*>(*taker);
        flickable != nullptr && flickable->wheelStep() > 0) {
        step = flickable->wheelStep();
    }

    WheelInput input;
    input.position = point;
    input.delta = {distance.x / step, -distance.y / step};
    input.precise = true;
    send(target.window, input);
    frame();
}

void AppDriver::checkNotBlocked(const Found& target) const
{
    const WindowState* blocking = m_thread.window(m_thread.blockedBy(target.window));

    if (blocking != nullptr) {
        fail("the window \"" + blocking->title +
             "\" is modal: close it before using the item: " + describeItem(*target.item));
    }
}

Item* AppDriver::focusedItem(WindowId window) const
{
    const WindowState* state = m_thread.window(window);
    Scene* scene = state != nullptr ? state->scene.get() : nullptr;

    while (scene != nullptr && scene->keyScene() != nullptr) {
        scene = scene->keyScene();
    }

    return scene != nullptr ? scene->input().focusItem() : nullptr;
}

void AppDriver::answerDialog(std::vector<std::string> values)
{
    if (m_running) {
        misuse("a handler of the application cannot answer a dialog: use `ui::test` only in the test itself");
    }

    m_running = true;
    m_thread.answerDialog({std::move(values), {}});
    m_running = false;
    throwPending();
    frame();
}

std::vector<std::string> AppDriver::dialogs() const
{
    std::vector<std::string> result;

    for (const VmThread::PendingDialog& dialog : m_thread.dialogs()) {
        result.push_back(describeDialog(dialog.request));
    }

    return result;
}

// U27: the desktop.

std::vector<std::string> AppDriver::tray()
{
    if (!m_running) {
        m_thread.graph().flush();
    }

    std::vector<std::string> lines;

    for (const VmThread::TrayState& state : m_thread.trays()) {
        for (std::string& line : describeTray(state.data)) {
            lines.push_back(std::move(line));
        }
    }

    return lines;
}

void AppDriver::chooseInTray(const std::string& entry, const std::string& toolTip)
{
    if (m_running) {
        misuse("a handler of the application cannot choose in the tray: use `ui::test` only in the test itself");
    }

    const auto& trays = m_thread.trays();

    if (trays.empty()) {
        fail("the application shows no tray icon");
    }

    const VmThread::TrayState* chosen = nullptr;
    std::string names;

    for (const VmThread::TrayState& state : trays) {
        names += " \"" + state.data.toolTip + "\"";

        if (toolTip.empty() ? trays.size() == 1 : state.data.toolTip == toolTip) {
            chosen = &state;
        }
    }

    if (chosen == nullptr) {
        fail((toolTip.empty() ? std::string("several tray icons are shown: name one by its tool tip:")
                              : "no tray icon has the tool tip \"" + toolTip + "\": they are") +
             names);
    }

    bool ambiguous = false;
    const SystemMenuEntry* found = findTrayEntry(chosen->data, entry, ambiguous);

    if (found == nullptr || found->kind != SystemMenuEntry::Kind::Entry) {
        std::string menu;

        for (const std::string& line : describeTray(chosen->data)) {
            menu += "\n" + line;
        }

        fail((ambiguous          ? "several entries are \"" + entry + "\": give the path (`More > " + entry + "`)"
              : found != nullptr ? "\"" + entry + "\" is a submenu"
                                 : "no entry of the menu of the tray is \"" + entry + "\"") +
             ". The menu:" + menu);
    }

    if (!found->enabled) {
        fail("the entry \"" + entry + "\" of the tray is disabled");
    }

    m_running = true;
    m_thread.chooseInTray(chosen->id, found->id);
    m_running = false;
    throwPending();
    frame();
}

std::vector<std::string> AppDriver::notifications() const
{
    std::vector<std::string> result;

    for (const VmThread::ShownNotification& shown : m_thread.notifications()) {
        result.push_back(describeNotification(shown.request));
    }

    return result;
}

void AppDriver::answerNotification(const std::string& title, const std::string& action, bool dismiss)
{
    if (m_running) {
        misuse("a handler of the application cannot answer a notification: use `ui::test` only in the test itself");
    }

    const VmThread::ShownNotification* found = nullptr;
    std::string shown;

    for (const VmThread::ShownNotification& notification : m_thread.notifications()) {
        shown += "\n" + describeNotification(notification.request);

        if (found == nullptr && notification.request.title == title) {
            found = &notification;
        }
    }

    if (found == nullptr) {
        fail("no notification shown is titled \"" + title + "\"" +
             (shown.empty() ? std::string(": none is shown") : ": the notifications shown are" + shown));
    }

    NotificationAnswer answer{NotificationAnswer::Kind::Clicked, -1, {}};

    if (dismiss) {
        answer.kind = NotificationAnswer::Kind::Closed;
    }
    else if (!action.empty()) {
        const auto& actions = found->request.actions;
        const auto index = std::find(actions.begin(), actions.end(), action);

        if (index == actions.end()) {
            fail("the notification \"" + title + "\" has no button \"" + action +
                 "\": " + describeNotification(found->request));
        }

        answer.kind = NotificationAnswer::Kind::Action;
        answer.action = int(index - actions.begin());
    }

    m_running = true;
    m_thread.answerNotification(found->id, answer);
    m_running = false;
    throwPending();
    frame();
}

int AppDriver::badge() const
{
    return m_thread.badge();
}

void AppDriver::closeWindow(WindowId window)
{
    if (const WindowState* blocking = m_thread.window(m_thread.blockedBy(window)); blocking != nullptr) {
        fail("the window \"" + blocking->title + "\" is modal: close it first");
    }

    m_running = true;
    m_thread.requestClose(window);
    m_running = false;
    throwPending();
    frame();
}

WindowId AppDriver::keyWindow()
{
    const auto& windows = m_thread.windows();

    if (windows.empty()) {
        fail("no window is open");
    }

    // U24: a modal window has the keyboard while it is open.
    const auto usable = [this](WindowId window) {
        const WindowId blocking = m_thread.blockedBy(window);
        return blocking != 0 ? blocking : window;
    };

    if (m_thread.window(m_keyWindow) != nullptr) {
        return usable(m_keyWindow);
    }

    for (const WindowState& window : windows) {
        if (!window.isPopup() && m_thread.blockedBy(window.id) == 0 && window.scene->input().focusItem() != nullptr) {
            return window.id;
        }
    }

    return usable(windows.front().id);
}

void AppDriver::pressKey(const KeyChord& chord)
{
    const WindowId window = keyWindow();
    KeyInput key;
    key.key = chord.key;
    key.modifiers = chord.modifiers;
    // A character typed into a field of text, as the system does: the one that had the focus when the key was pressed (U25:
    // a key that closes a menu types nothing in the field that gets the focus back).
    const Item* before = focusedItem(window);
    const bool types = before != nullptr && before->acceptsTextInput();
    send(window, key);

    if (types && (chord.modifiers & ~modifiers::Shift) == 0 && chord.key >= 0x20 && chord.key < 0x7f) {
        const Item* focused = focusedItem(window);

        if (focused != nullptr && focused->acceptsTextInput()) {
            char character = char(chord.key);

            if ((chord.modifiers & modifiers::Shift) != 0) {
                character = char(std::toupper(static_cast<unsigned char>(character)));
            }

            send(window, TextInput::split({&character, 1}).front());
        }
    }

    frame();

    // The window may have been closed by the key.
    if (m_thread.window(window) != nullptr) {
        key.pressed = false;
        send(window, key);
        frame();
    }
}

void AppDriver::typeText(std::string_view text)
{
    const WindowId window = keyWindow();
    const auto focused = [&]() -> const Item* {
        return focusedItem(window);
    };

    if (focused() == nullptr) {
        fail("no item has the keyboard focus: click a field or use `ui::test::focus()` before typing");
    }

    for (const auto& [bytes, character] : charactersOf(text)) {
        KeyInput key;
        key.key = keyOf(character);
        key.modifiers = character >= 'A' && character <= 'Z' ? modifiers::Shift : modifiers::None;
        const Item* before = focused();
        const bool types = before != nullptr && before->acceptsTextInput();
        send(window, key);

        if (const Item* item = focused(); types && item != nullptr && item->acceptsTextInput() && character >= 0x20) {
            for (const TextInput& piece : TextInput::split(bytes)) {
                send(window, piece);
            }
        }

        key.pressed = false;
        send(window, key);
        frame();
    }
}

void AppDriver::compose(std::string_view text)
{
    const WindowId window = keyWindow();
    const Item* item = focusedItem(window);

    if (item == nullptr || !item->acceptsTextInput()) {
        fail("no item that takes a text has the keyboard focus: click a field before composing");
    }

    for (const CompositionInput& piece : CompositionInput::split(text, charactersOf(text).size(), 0)) {
        send(window, piece);
    }

    frame();
}

std::string AppDriver::clipboardText()
{
    std::string result;
    m_thread.host().requestClipboardText(ClipboardKind::Clipboard, [&](const std::string& text) { result = text; });
    return result;
}

void AppDriver::setClipboardText(std::string_view text)
{
    m_thread.host().setClipboardText(ClipboardKind::Clipboard, std::string(text));
}

void AppDriver::focus(const Found& target)
{
    updateLayout();
    Item& item = *target.item;
    checkNotBlocked(target);

    if (!item.isEffectivelyVisible() || !item.isEffectivelyEnabled()) {
        fail("the item cannot take the focus: " + describeItem(item));
    }

    if (scene(target).isBlocked(item)) {
        fail("the item cannot take the focus while a dialog is over it: " + describeItem(item));
    }

    m_window = target.window;
    m_keyWindow = m_thread.applicationWindow(target.window);
    item.forceActiveFocus();
    throwPending();
    frame();
}

void AppDriver::act(const Found& target, AccessibleAction action, const std::string& value)
{
    updateLayout();
    // The node of the item: an item that is none acts through the one around it (a selector that finds the text of a
    // button).
    const Item* node = accessibleNodeFor(*target.item);

    if (node == nullptr) {
        fail("the item is in no node of the accessibility tree: " + describeItem(*target.item));
    }

    AccessibleActionRequest request;
    request.action = action;
    request.target = node->reference();
    request.value = value;
    m_window = target.window;
    m_keyWindow = m_thread.applicationWindow(target.window);
    std::string error;

    if (!m_thread.performAccessibleAction(target.window, request, error)) {
        throwPending();
        fail("`" + std::string(actionName(action)) + "` on " + describeItem(*node) + ": " + error);
    }

    throwPending();
    frame();
}

void AppDriver::resize(WindowId window, float width, float height)
{
    m_thread.resize(window, width, height);
    // The new size comes before the tick that waits is followed by another: the first frame after it has it.
    frame();
    frame();
}

WindowShot AppDriver::shoot(WindowId id)
{
    const WindowState* window = m_thread.window(id);
    WindowShot shot{m_thread.capture(id), {}};

    if (window == nullptr || shot.image.empty()) {
        return shot;
    }

    // The popups over it, those of a popup after it: with where each is in the window.
    std::vector<std::pair<const WindowState*, Point>> over;
    std::vector<std::pair<WindowId, Point>> around{{id, {}}};

    for (std::size_t index = 0; index < around.size(); ++index) {
        const auto [parent, offset] = around[index];

        for (const WindowState& popup : m_thread.windows()) {
            if (popup.isPopup() && popup.parent == parent) {
                const Point at{offset.x + popup.area.x, offset.y + popup.area.y};
                over.emplace_back(&popup, at);
                around.emplace_back(popup.id, at);
            }
        }
    }

    if (over.empty()) {
        return shot;
    }

    const Size size = window->scene->size();
    Rect whole{0, 0, size.width, size.height};

    for (const auto& [popup, at] : over) {
        const float right = std::max(whole.right(), at.x + popup->area.width);
        const float bottom = std::max(whole.bottom(), at.y + popup->area.height);
        whole.x = std::min(whole.x, at.x);
        whole.y = std::min(whole.y, at.y);
        whole.width = right - whole.x;
        whole.height = bottom - whole.y;
    }

    const float scale = window->geometry.scale;
    Image image;
    image.width = int(std::ceil(whole.width * scale));
    image.height = int(std::ceil(whole.height * scale));
    image.pixels.resize(std::size_t(image.width) * std::size_t(image.height) * 4);
    // The pixels are premultiplied.
    const auto draw = [&](const Image& part, Point at) {
        const int left = int(std::lround((at.x - whole.x) * scale));
        const int top = int(std::lround((at.y - whole.y) * scale));

        for (int y = std::max(0, -top); y < part.height && top + y < image.height; ++y) {
            for (int x = std::max(0, -left); x < part.width && left + x < image.width; ++x) {
                const std::uint8_t* from = part.at(x, y);
                std::uint8_t* to =
                    image.pixels.data() + (std::size_t(top + y) * std::size_t(image.width) + std::size_t(left + x)) * 4;
                for (int channel = 0; channel < 4; ++channel) {
                    to[channel] = std::uint8_t(from[channel] + (to[channel] * (255 - from[3]) + 127) / 255);
                }
            }
        }
    };
    draw(shot.image, {});

    for (const auto& [popup, at] : over) {
        draw(m_thread.capture(popup->id), at);
    }

    shot.image = std::move(image);
    shot.origin = {whole.x, whole.y};
    return shot;
}

Image AppDriver::capture(WindowId window)
{
    return shoot(window).image;
}

Image AppDriver::capture(const Found& target)
{
    const auto [image, origin] = shoot(target.window);
    const WindowState* window = m_thread.window(target.window);

    if (image.empty() || window == nullptr) {
        return {};
    }

    // Whole pixels around what is shown of the item.
    Rect shown = visibleRect(*target.item);
    shown.x -= origin.x;
    shown.y -= origin.y;
    const float scale = window->geometry.scale;
    const int left = std::clamp(int(std::floor(shown.x * scale)), 0, image.width);
    const int top = std::clamp(int(std::floor(shown.y * scale)), 0, image.height);
    const int right = std::clamp(int(std::ceil(shown.right() * scale)), left, image.width);
    const int bottom = std::clamp(int(std::ceil(shown.bottom() * scale)), top, image.height);
    Image part{right - left, bottom - top, {}};

    if (part.empty()) {
        fail("the item is not shown: " + describeItem(*target.item));
    }

    part.pixels.reserve(std::size_t(part.width) * std::size_t(part.height) * 4);

    for (int y = top; y < bottom; ++y) {
        part.pixels.insert(part.pixels.end(), image.at(left, y), image.at(left, y) + std::size_t(part.width) * 4);
    }

    return part;
}

void AppDriver::reportError(const embed::Error& error)
{
    m_errors.push_back(error);
}

std::optional<DriveError> AppDriver::takeError()
{
    if (m_errors.empty()) {
        return std::nullopt;
    }

    const auto errors = std::exchange(m_errors, {});
    const embed::Error& first = errors.front();

    if (first.kind == embed::Error::Kind::Exit) {
        return DriveError(DriveError::Kind::Application,
                          "a handler of the application called `os::exit(" + std::to_string(first.exitCode) + ")`",
                          "U0008");
    }

    std::string message = "a handler of the application failed:" + indented(first.text);

    if (errors.size() > 1) {
        message += "\n  ... and " + std::to_string(errors.size() - 1) + " more errors of its handlers";
    }

    return DriveError(DriveError::Kind::Application, message, first.code);
}

void AppDriver::throwPending()
{
    if (auto error = takeError()) {
        throw *std::move(error);
    }
}

void AppDriver::quit(int exitCode)
{
    if (!m_quitCode) {
        m_quitCode = exitCode;
    }
}

std::optional<int> AppDriver::quitCode() const
{
    if (m_quitCode) {
        return m_quitCode;
    }

    return m_hadWindow && m_thread.windows().empty() ? std::optional<int>(0) : std::nullopt;
}

} // namespace ikizama::gui::apptest
