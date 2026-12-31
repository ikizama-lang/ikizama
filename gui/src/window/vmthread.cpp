#include "window/vmthread.h"

#include "items/flickable.h"
#include "items/itemview.h"
#include "items/mousearea.h"

#include "items/menu.h"
#include "items/popup.h"
#include "platform/menubar.h"
#include "window/log.h"
#include "window/vmthreadhost.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
#include <string>
#include <type_traits>
#include <utility>

namespace ikizama::gui {

namespace {

// The stack of the VM thread: the compiler and the VM recurse natively (deep expressions, nested calls from the host);
// the secondary threads of macOS have 512 KiB by default.
constexpr Sint64 VmThreadStackSize = 16 * 1024 * 1024;

} // namespace

void Logic::closeRequested(VmThread& thread, WindowId window)
{
    thread.closeWindow(window);
}

void Logic::quitRequested(VmThread& thread)
{
    thread.quit(0);
}

VmThread::VmThread(Logic& logic, ApplicationOptions options, WindowId firstWindowId, std::uint64_t clockStart)
    : m_logic(logic)
    , m_options(std::move(options))
    , m_nextWindowId(firstWindowId)
    , m_appearance(m_options.appearance)
    , m_host(std::make_unique<Host>(*this))
    , m_clockStart(clockStart)
    , m_profiling(m_options.profile.enabled())
{
    m_dataFolder = std::make_shared<DataFolder>(m_options.data);
    m_graph->setOnScheduled([this] { sceneChanged(); });
    // U15: the animations run on the render thread when they can (DU5), with or without a window system.
    m_animator->setGraph(m_graph.get());
    m_animator->setRenderThread(true);
    m_animator->setClock([this] { return now(); });
    m_animator->setOnScheduled([this] { sceneChanged(); });
    // U15: off when the appearance asks for less motion.
    m_animator->setEnabled(std::function<bool()>([this] { return !m_appearance.reducedMotion(); }));
    m_animator->setSuspended([this](const Item& item) {
        // In no window: it waits to be shown.
        const Scene* scene = item.scene();

        if (scene == nullptr) {
            return true;
        }

        for (const WindowState& window : m_windows) {
            if (window.scene.get() == scene) {
                return window.hidden;
            }
        }

        return false;
    });
    m_graph->setOnError(
        [this](const ReactiveError& error) { log(LogLevel::Warning, "error[" + error.code + "]: " + error.message); });
}

VmThread::~VmThread()
{
    join();
}

bool VmThread::start(std::string& error)
{
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, reinterpret_cast<void*>(&entry));
    SDL_SetStringProperty(properties, SDL_PROP_THREAD_CREATE_NAME_STRING, "ikizama-vm");
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, this);
    SDL_SetNumberProperty(properties, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, VmThreadStackSize);
    m_thread = SDL_CreateThreadWithProperties(properties);
    SDL_DestroyProperties(properties);

    if (m_thread == nullptr) {
        error = std::string("cannot start the thread of the VM: ") + SDL_GetError();
        return false;
    }

    return true;
}

void VmThread::join()
{
    if (m_thread == nullptr) {
        return;
    }

    post(events::Stop{});
    SDL_WaitThread(m_thread, nullptr);
    m_thread = nullptr;
}

int SDLCALL VmThread::entry(void* self)
{
    static_cast<VmThread*>(self)->run();
    return 0;
}

template <typename Function>
void VmThread::guard(Function&& function)
{
    // The logic throws: logged, the application quits with 1, the thread only answers the ticks from then on.
    if (m_failed) {
        return;
    }

    try {
        function();
    } catch (const std::exception& exception) {
        log(LogLevel::Error, std::string("the logic of the application failed: ") + exception.what());
        m_failed = true;
        quit(1);
    } catch (...) {
        log(LogLevel::Error, "the logic of the application failed");
        m_failed = true;
        quit(1);
    }
}

void VmThread::run()
{
    guard([&] {
        {
            auto vm = std::make_unique<embed::Vm>(m_options.vm);
            const std::lock_guard lock(m_vmMutex);
            m_vm = std::move(vm);
        }
        m_logic.start(*this);
    });
    // U10: the logic may have run the events itself (runEventLoop()) until the thread stopped.
    processEvents();
    guard([&] { m_logic.stop(*this); });
    // The timers, then the items go on this thread (they may hold values of the VM).
    m_timers.clear();
    m_due.clear();

    // U29: the windows open at the end keep their places.
    for (const WindowState& state : m_windows) {
        rememberWindow(state);
    }

    m_windows.clear();
    m_closedScenes.clear();
    m_clipboardRequests.clear();
    m_dialogs.clear();
    m_trays.clear();
    m_notifications.clear();
    m_animator.reset();
    m_graph.reset();
    const std::lock_guard lock(m_vmMutex);
    m_vm.reset();
}

void VmThread::postClipboardData(std::uint64_t id, MimeData data)
{
    {
        const std::lock_guard lock(m_clipboardMutex);
        m_clipboardAnswers.emplace_back(id, std::move(data));
    }
    post(events::ClipboardData{id});
}

std::uint64_t VmThread::offerDropData(MimeData data)
{
    const std::lock_guard lock(m_clipboardMutex);
    const std::uint64_t id = m_nextDrop++;
    m_drops.emplace_back(id, std::move(data));
    return id;
}

void VmThread::postClipboardFormats(std::vector<std::string> clipboard, std::vector<std::string> primary)
{
    {
        const std::lock_guard lock(m_clipboardMutex);
        m_clipboardFormats.emplace(std::move(clipboard), std::move(primary));
    }
    post(events::ClipboardChanged{});
}

void VmThread::postCall(std::function<void(VmThread&)> function)
{
    {
        const std::lock_guard lock(m_callsMutex);
        m_calls.push_back(std::move(function));
    }
    post(events::Call{});
}

void VmThread::interrupt()
{
    const std::lock_guard lock(m_vmMutex);

    if (m_vm) {
        m_vm->interrupt();
    }
}

void VmThread::workStarts()
{
    if (m_profiling && !m_working && m_eventDepth == 0) {
        beginWork();
    }
}

void VmThread::workEnds()
{
    if (m_working && m_eventDepth == 0) {
        endWork(true);
    }
}

// U37: a unit of work of the thread: an event, a tick, the start of the program.
void VmThread::beginWork()
{
    // After a time of nothing it is not for the same frame: what waited for one has changed nothing.
    constexpr std::chrono::milliseconds Idle{50};
    m_workBegin = std::chrono::steady_clock::now();
    m_working = true;

    if (m_workStart && m_workBegin - m_workEnd > Idle) {
        if (m_options.profile.watch) {
            m_options.profile.watch->built(0, *m_workStart, m_work);
        }

        m_workStart.reset();
        m_work = {};
    }

    if (!m_workStart) {
        m_workStart = m_workBegin;
    }
}

void VmThread::endWork(bool events)
{
    m_workEnd = std::chrono::steady_clock::now();
    m_working = false;

    if (events) {
        m_work.events += std::uint64_t(std::chrono::nanoseconds(m_workEnd - m_workBegin).count());
    }
}

void VmThread::waitForEvents()
{
    workEnds();

    if (FrameWatch* watch = m_options.profile.watch.get(); watch != nullptr) {
        watch->waiting();
        m_events.wait();
        watch->woken();
        return;
    }

    m_events.wait();
}

void VmThread::processEvents()
{
    ++m_loopDepth;

    // U12: the tick left by step().
    if (m_waitingTick && !m_stopped) {
        processEvent(*std::exchange(m_waitingTick, std::nullopt));
    }

    while (!m_stopped && !m_leaving) {
        tellWindows();
        waitForEvents();

        while (auto event = m_events.pop()) {
            if (!processEvent(*event) || m_leaving) {
                break;
            }
        }
    }

    if (--m_loopDepth == 0) {
        m_leaving = false;
    }
}

bool VmThread::processEvent(const Event& event)
{
    bool keepGoing = true;
    const bool work = m_profiling && m_eventDepth == 0;

    if (work) {
        // A program that runs the events after its start: that was work too.
        if (m_working) {
            endWork(true);
        }

        beginWork();
    }

    ++m_eventDepth;
    guard([&] { keepGoing = handle(event); });

    if (--m_eventDepth == 0) {
        m_closedScenes.clear();
    }

    if (work) {
        // onTick() measures its own parts.
        endWork(!std::holds_alternative<events::Tick>(event));
    }

    if (!keepGoing || std::holds_alternative<events::Stop>(event)) {
        m_stopped = true;
        return false;
    }

    // A tick is always answered, also after a failure.
    if (m_failed) {
        if (const auto* tick = std::get_if<events::Tick>(&event); tick != nullptr) {
            m_exchange.acknowledge(tick->time.frame);
        }
    }

    return true;
}

bool VmThread::waitForNextTick()
{
    while (!m_stopped) {
        tellWindows();
        waitForEvents();

        while (auto event = m_events.pop()) {
            if (const auto* tick = std::get_if<events::Tick>(&*event); tick != nullptr) {
                m_waitingTick = *tick;
                return true;
            }

            if (!processEvent(*event)) {
                return false;
            }
        }
    }

    return false;
}

bool VmThread::step()
{
    if (m_stopped) {
        return false;
    }

    if (m_waitingTick) {
        processEvent(*std::exchange(m_waitingTick, std::nullopt));
    }

    return waitForNextTick();
}

void VmThread::requestClose(WindowId window)
{
    processEvent(events::WindowCloseRequested{window});
}

bool VmThread::performAccessibleAction(WindowId id, const AccessibleActionRequest& request, std::string& error)
{
    const WindowState* state = window(id);
    Item* item = state != nullptr ? state->scene->findReference(request.target) : nullptr;

    if (item == nullptr) {
        error = "the node @" + std::to_string(request.target) + " is not in the window any more";
        return false;
    }

    const AccessibleInfo info = accessibleInfo(*item);
    const std::string action(actionName(request.action));

    if (!item->isEffectivelyVisible()) {
        error = "the node is hidden";
        return false;
    }

    if (!info.takes(request.action) && item != &state->scene->root()) {
        error = "the node does not take the action " + action;
        return false;
    }

    // A key pressed and released while the item has the focus.
    const auto press = [&](Key key, Modifiers modifiers = modifiers::None) {
        item->forceActiveFocus();
        KeyInput input;
        input.key = key;
        input.modifiers = modifiers;
        dispatchInput(id, input);
        input.pressed = false;
        dispatchInput(id, input);
    };
    const auto clickAtCenter = [&] {
        item->revealInAncestors(item->boundingRect());
        state->scene->updateLayout();
        const Rect shown = visibleRect(*item);

        if (shown.empty()) {
            error = "the node is out of sight, and cannot be scrolled into view";
            return false;
        }

        PointerInput pointer;
        pointer.position = {shown.x + shown.width / 2, shown.y + shown.height / 2};
        dispatchInput(id, pointer);
        pointer.kind = PointerInput::Kind::Press;
        pointer.button = buttons::Left;
        pointer.buttons = buttons::Left;
        dispatchInput(id, pointer);
        pointer.kind = PointerInput::Kind::Release;
        pointer.buttons = buttons::None;
        dispatchInput(id, pointer);
        return true;
    };
    // A row of a tree: the current one of its view, which takes the keys.
    const auto treeKey = [&](Key key) {
        auto* row = dynamic_cast<ViewRow*>(item);

        if (row == nullptr || row->view() == nullptr) {
            return false;
        }

        ItemView& view = *row->view();
        view.setCurrentIndex(row->index());
        view.forceActiveFocus();
        KeyInput input;
        input.key = key;
        dispatchInput(id, input);
        input.pressed = false;
        dispatchInput(id, input);
        return true;
    };
    bool done = true;

    if (item->accessibleAction(request)) {
        requestFrame();
        return true;
    }

    switch (request.action) {
        case AccessibleAction::Focus:
            item->forceActiveFocus();
            done = item->hasActiveFocus() || item->scene()->input().focusItem() != nullptr;
            break;
        case AccessibleAction::Click:
            if (auto* area = dynamic_cast<MouseArea*>(item); area != nullptr) {
                item->revealInAncestors(item->boundingRect());
                area->click();
            }
            else {
                done = clickAtCenter();
            }

            break;
        case AccessibleAction::Increment:
            press(keys::Up);
            break;
        case AccessibleAction::Decrement:
            press(keys::Down);
            break;
        case AccessibleAction::Expand:
        case AccessibleAction::Collapse: {
            const bool expand = request.action == AccessibleAction::Expand;

            if (treeKey(expand ? keys::Right : keys::Left)) {
                break;
            }

            // A combo box, an item of a menu: its popup opens with a click and closes with Escape.
            if (expand) {
                if (auto* area = dynamic_cast<MouseArea*>(item); area != nullptr) {
                    area->click();
                    break;
                }

                done = clickAtCenter();
            }
            else {
                press(keys::Escape);
            }

            break;
        }
        case AccessibleAction::ScrollIntoView:
            item->revealInAncestors(item->boundingRect());
            break;
        case AccessibleAction::ScrollUp:
        case AccessibleAction::ScrollDown:
        case AccessibleAction::ScrollLeft:
        case AccessibleAction::ScrollRight: {
            auto* flickable = dynamic_cast<Flickable*>(item);

            if (flickable == nullptr) {
                error = "the node does not scroll";
                return false;
            }

            // A page, less a little of what was seen.
            const float across = 0.9f * flickable->width();
            const float down = 0.9f * flickable->height();
            const Point distance = request.action == AccessibleAction::ScrollUp     ? Point{0, -down}
                                   : request.action == AccessibleAction::ScrollDown ? Point{0, down}
                                   : request.action == AccessibleAction::ScrollLeft ? Point{-across, 0}
                                                                                    : Point{across, 0};
            flickable->scrollBy(distance);
            break;
        }
        case AccessibleAction::ShowContextMenu:
            press(keys::Menu);
            break;
        case AccessibleAction::SetValue:
        case AccessibleAction::ReplaceSelection:
            error = "the node does not take the action " + action;
            return false;
    }

    requestFrame();
    return done;
}

void VmThread::setAccessibilityActive(WindowId id, bool active)
{
    WindowState* state = findWindow(id);

    if (state == nullptr) {
        return;
    }

    if (!active) {
        state->accessibility.reset();
        return;
    }

    // The whole tree again (a screen reader that comes again may have lost what it had).
    state->accessibility = std::make_unique<WindowState::Accessibility>();
    requestFrame();
}

namespace {

// U28: the changes of the accessibility tree of the window since those sent (all of it the first time).
void updateAccessibility(const WindowState& state, WindowState::Accessibility& sent, AccessibilityUpdate& update)
{
    AccessibleTree tree = buildAccessibleTree(state.scene->root(), state.title);
    update.root = tree.nodes.front().id;
    update.focus = tree.focus;
    std::unordered_map<std::uint64_t, AccessibleNode> nodes;
    nodes.reserve(tree.nodes.size());

    for (AccessibleNode& node : tree.nodes) {
        const auto known = sent.nodes.find(node.id);

        if (sent.full || known == sent.nodes.end() || known->second != node) {
            update.nodes.push_back(node);
        }

        nodes.emplace(node.id, std::move(node));
    }

    update.full = sent.full;
    update.changed = sent.full || !update.nodes.empty() || tree.focus != sent.focus;
    sent.full = false;
    sent.focus = tree.focus;
    sent.nodes = std::move(nodes);
}

} // namespace

void VmThread::dispatchInput(WindowId window, const InputEvent& input)
{
    processEvent(events::Input{window, input});
}

Image VmThread::capture(WindowId window)
{
    Image image;
    tellWindows();

    if (m_mainServices.capture) {
        m_exchange.callMain([&] { image = m_mainServices.capture(window); });
    }

    return image;
}

void VmThread::resize(WindowId window, float logicalWidth, float logicalHeight)
{
    tellWindows();

    if (m_mainServices.resize) {
        m_exchange.callMain([&] { m_mainServices.resize(window, logicalWidth, logicalHeight); });
    }
}

std::vector<VmThread::TimerState> VmThread::timers() const
{
    std::vector<TimerState> states;

    for (const Timer& timer : m_timers) {
        if (!timer.background) {
            states.push_back({timer.due, timer.delay, timer.repeating});
        }
    }

    return states;
}

void VmThread::runEventLoop()
{
    processEvents();
}

bool VmThread::handle(const Event& event)
{
    if (std::holds_alternative<events::Stop>(event)) {
        return false;
    }

    return std::visit(
        [this, &event](const auto& value) {
            using Type = std::decay_t<decltype(value)>;

            if constexpr (std::is_same_v<Type, events::Tick>) {
                onTick(value);
            }
            else if constexpr (std::is_same_v<Type, events::WindowChanged>) {
                WindowState* state = findWindow(value.window);

                if (state == nullptr) {
                    addWindow(value.window, value.geometry);
                }
                else {
                    state->geometry = value.geometry;

                    // U24: a popup has the size of what it shows, whatever the rounding of the system.
                    if (!state->isPopup()) {
                        state->scene->setSize({value.geometry.logicalWidth, value.geometry.logicalHeight});
                    }
                }

                requestFrame();
                m_logic.event(*this, event);
            }
            else if constexpr (std::is_same_v<Type, events::WindowVisibility>) {
                if (WindowState* state = findWindow(value.window); state != nullptr && state->hidden != value.hidden) {
                    state->hidden = value.hidden;

                    // Its animations go on from where they waited.
                    if (!value.hidden && m_animator->active()) {
                        requestFrame();
                    }
                }
            }
            else if constexpr (std::is_same_v<Type, events::WindowPlaced>) {
                if (WindowState* state = findWindow(value.window); state != nullptr) {
                    state->screen = value.screen;
                }
            }
            else if constexpr (std::is_same_v<Type, events::WindowPlacement>) {
                if (WindowState* state = findWindow(value.window); state != nullptr) {
                    state->placement = value.placement;
                }
            }
            else if constexpr (std::is_same_v<Type, events::MenuChosen>) {
                // U25: an item of the bar of the system, as if it were clicked.
                if (const WindowState* state = findWindow(value.window); state != nullptr) {
                    for (MenuBar* bar : state->scene->menuBars()) {
                        if (MenuEntry* entry = bar->entryOf(value.id); entry != nullptr) {
                            const auto keep = entry->shared_from_this();
                            (void)entry->trigger();
                            requestFrame();
                            break;
                        }
                    }
                }
            }
            else if constexpr (std::is_same_v<Type, events::DialogAnswered>) {
                DialogAnswer answer;
                {
                    const std::lock_guard lock(m_clipboardMutex);
                    const auto found = std::find_if(m_dialogAnswers.begin(),
                                                    m_dialogAnswers.end(),
                                                    [&](const auto& entry) { return entry.first == value.id; });
                    if (found != m_dialogAnswers.end()) {
                        answer = std::move(found->second);
                        m_dialogAnswers.erase(found);
                    }
                }
                deliverDialog(value.id, answer);
            }
            else if constexpr (std::is_same_v<Type, events::TrayChosen>) {
                chooseInTray(value.tray, value.entry);
            }
            else if constexpr (std::is_same_v<Type, events::NotificationAnswered>) {
                NotificationAnswer answer;
                {
                    const std::lock_guard lock(m_clipboardMutex);
                    const auto found = std::find_if(m_notificationAnswers.begin(),
                                                    m_notificationAnswers.end(),
                                                    [&](const auto& entry) { return entry.first == value.id; });
                    if (found != m_notificationAnswers.end()) {
                        answer = std::move(found->second);
                        m_notificationAnswers.erase(found);
                    }
                }
                deliverNotification(value.id, answer);
            }
            else if constexpr (std::is_same_v<Type, events::WindowCloseRequested>) {
                if (const WindowState* state = findWindow(value.window); state != nullptr && state->isPopup()) {
                    // U24: a press out of the application.
                    if (PopupBase* popup = state->scene->owner(); popup != nullptr) {
                        popup->dismiss();
                    }

                    return true;
                }

                if (blockedBy(value.window) != 0) {
                    return true;
                }

                m_logic.event(*this, event);

                if (findWindow(value.window) != nullptr) {
                    m_logic.closeRequested(*this, value.window);
                }
            }
            else if constexpr (std::is_same_v<Type, events::WindowClosed>) {
                if (const WindowState* state = findWindow(value.window); state != nullptr && state->isPopup()) {
                    // U24: the system has no such windows: this popup goes in the window of its item, and the next ones.
                    static_cast<Host&>(*m_host).refusePopups();
                    PopupBase* popup = state->scene->owner();
                    forgetWindow(value.window);

                    if (popup != nullptr) {
                        popup->ownWindowLost();
                    }

                    requestFrame();
                    return true;
                }

                // The system could not open it: forgotten (no command back).
                closeChildren(value.window);
                forgetWindow(value.window);
                m_logic.event(*this, event);

                // An application that stays without any would run for ever with nothing to see.
                if (m_windows.empty() && m_trays.empty() && m_options.quitOnLastWindowClosed) {
                    quit(1);
                }
            }
            else if constexpr (std::is_same_v<Type, events::QuitRequested>) {
                m_logic.event(*this, event);
                m_logic.quitRequested(*this);
            }
            else if constexpr (std::is_same_v<Type, events::Input>) {
                // U09: through the router of the window, then the logic sees it.
                if (WindowState* state = findWindow(value.window);
                    state != nullptr && !blocks(value.window, value.input)) {
                    m_logic.beforeInput(*this, value.window, value.input);

                    if (!m_logic.takeInput(*this, value.window, value.input)) {
                        state->scene->input().dispatch(value.input);
                    }
                }

                m_logic.event(*this, event);
            }
            else if constexpr (std::is_same_v<Type, events::ClipboardData>) {
                MimeData text;
                {
                    const std::lock_guard lock(m_clipboardMutex);
                    const auto found = std::find_if(m_clipboardAnswers.begin(),
                                                    m_clipboardAnswers.end(),
                                                    [&](const auto& entry) { return entry.first == value.id; });
                    if (found != m_clipboardAnswers.end()) {
                        text = std::move(found->second);
                        m_clipboardAnswers.erase(found);
                    }
                }
                const auto request = std::find_if(m_clipboardRequests.begin(),
                                                  m_clipboardRequests.end(),
                                                  [&](const auto& entry) { return entry.first == value.id; });
                if (request != m_clipboardRequests.end()) {
                    const auto function = std::move(request->second);
                    m_clipboardRequests.erase(request);
                    function(text);
                }
            }
            else if constexpr (std::is_same_v<Type, events::SystemDragFinished>) {
                if (DragSession* session = m_host->existingDragSession(); session != nullptr) {
                    session->systemDragFinished(value.action);
                }
            }
            else if constexpr (std::is_same_v<Type, events::ClipboardChanged>) {
                std::optional<std::pair<std::vector<std::string>, std::vector<std::string>>> formats;
                {
                    const std::lock_guard lock(m_clipboardMutex);
                    formats.swap(m_clipboardFormats);
                }

                if (formats) {
                    m_host->clipboardState(ClipboardKind::Clipboard).setFormats(std::move(formats->first));
                    m_host->clipboardState(ClipboardKind::Primary).setFormats(std::move(formats->second));
                }
            }
            else if constexpr (std::is_same_v<Type, events::SystemScheme>) {
                m_appearance.setSystemDark(value.dark);
                m_logic.event(*this, event);
            }
            else if constexpr (std::is_same_v<Type, events::ImagesLoaded>) {
                if (m_loader) {
                    m_loader->deliver();
                }
            }
            else if constexpr (std::is_same_v<Type, events::Call>) {
                // One per event: a call may leave the event loop (a rebuild of the hot reload), the next ones come after.
                std::function<void(VmThread&)> call;
                {
                    const std::lock_guard lock(m_callsMutex);

                    if (!m_calls.empty()) {
                        call = std::move(m_calls.front());
                        m_calls.pop_front();
                    }
                }

                if (call) {
                    call(*this);
                }
            }

            return true;
        },
        event);
}

void VmThread::onTick(const events::Tick& tick)
{
    m_requestPosted = false;
    m_tickSeconds = tick.time.seconds;
    // U06: the parts of the frame timed (ApplicationOptions::profile), after what waited for it.
    m_profile = m_work;
    const std::uint64_t allocationsBefore = allocations();
    Stopwatch stopwatch;

    // U10: the timers due, before the frame: what they change is in it (no RequestFrame posted for it).
    if (!m_timers.empty() && m_timers.front().due <= tick.time.seconds) {
        m_requestPosted = true;
        fireTimers(tick.time.seconds);
        m_requestPosted = false;
    }

    // U15: an animation run by the render thread ends (its value is written), or a pause of a group does.
    if (m_animator->active() && m_animator->schedule().wake <= tick.time.seconds) {
        m_frameRequested = true;
    }

    scheduleWake();

    if (m_profiling) {
        m_profile.timers += stopwatch.lap();
    }

    if (!m_frameRequested) {
        m_work = m_profile;
        m_exchange.acknowledge(tick.time.frame);
        return;
    }

    m_frameRequested = false;
    m_time = tick.time;
    m_time.delta = m_lastFrameSeconds < 0 ? 0 : m_time.seconds - m_lastFrameSeconds;
    m_lastFrameSeconds = m_time.seconds;
    // A failure leaves the tick to run(), which answers it after asking to quit (the main thread sees both).
    m_building = true;
    // U15: the animations first, at the time of the frame; U09: those of the items.
    m_animator->advance(m_time.seconds);

    // By index: a handler may open and close windows.
    for (std::size_t index = 0; index < m_windows.size(); ++index) {
        m_windows[index].scene->advance(m_time.seconds);
    }

    m_logic.frame(*this, m_time);

    if (m_profiling) {
        m_profile.animations += stopwatch.lap();
    }

    settleGraph();
    // U15: the behaviors made before animate from now on.
    m_animator->endFrame();
    m_building = false;

    if (m_profiling) {
        // settleGraph() timed the bindings and the layouts.
        stopwatch.lap();
    }

    prepareScenes();
    FrameSnapshot& snapshot = m_exchange.back();
    snapshot.time = m_time;
    // U07: the changes of each scene into the snapshot (its deltas keep their memory from frame to frame).
    snapshot.windows.resize(m_windows.size());

    for (std::size_t index = 0; index < m_windows.size(); ++index) {
        WindowState& state = m_windows[index];
        WindowContent& target = snapshot.windows[index];
        target.delta.clear();
        state.scene->write(target.delta);

        if (!target.delta.empty()) {
            ++state.content.version;
        }

        target.window = state.id;
        target.version = state.content.version;
        target.background = state.content.background;
        target.accessibility.clear();

        // U28: only while a screen reader is there.
        if (state.accessibility != nullptr) {
            updateAccessibility(state, *state.accessibility, target.accessibility);
        }
    }

    tellWindows();

    if (m_profiling) {
        m_profile.scene += stopwatch.lap();
        m_profile.allocations = allocations() - allocationsBefore;

        if (m_options.profile.watch && m_workStart) {
            m_options.profile.watch->built(tick.time.frame, *m_workStart, m_profile);
        }

        m_workStart.reset();
        m_work = {};
    }

    snapshot.profile = m_profile;
    // Counted before it is published: the main thread that draws it sees it counted.
    m_framesBuilt.fetch_add(1, std::memory_order_relaxed);
    m_exchange.publish();

    // An animation goes on at the next frame.
    for (const WindowState& state : m_windows) {
        if (state.scene->hasAnimations()) {
            requestFrame();
            break;
        }
    }

    // U15: those of the animator; the ones the render thread runs wake the thread at their end.
    if (m_animator->schedule().frames) {
        requestFrame();
    }

    scheduleWake();
}

bool VmThread::onlyEndlessAnimations() const
{
    if (m_graph->hasPending() || m_animator->hasEnding()) {
        return false;
    }

    for (const WindowState& state : m_windows) {
        if (state.scene->hasChanges() || state.scene->hasAnimations()) {
            return false;
        }
    }

    return m_animator->schedule().frames;
}

void VmThread::prepareScenes()
{
    // The hover and the layouts may open and close windows (a tooltip, a popup whose item goes away): again then. A popup
    // in a window of its own follows what is in the window around it, and that one its size: twice.
    constexpr int MaximumPasses = 4;

    for (int pass = 0; pass < MaximumPasses; ++pass) {
        const std::uint64_t changes = m_windowChanges;
        bool popups = false;

        for (std::size_t index = 0; index < m_windows.size(); ++index) {
            popups = popups || m_windows[index].isPopup();
            m_windows[index].scene->prepare();
        }

        if (m_windowChanges == changes && (!popups || pass > 0)) {
            break;
        }
    }
}

void VmThread::settleGraph()
{
    // An effect may change what a layout changes back, which another effect reads: a few rounds, then the next frame.
    constexpr int MaximumRounds = 8;

    for (int round = 0; round < MaximumRounds && m_graph->hasPending(); ++round) {
        Stopwatch stopwatch;
        m_graph->flush();

        if (m_profiling) {
            m_profile.bindings += stopwatch.lap();
        }

        for (std::size_t index = 0; index < m_windows.size(); ++index) {
            m_windows[index].scene->updateLayout();
        }

        if (m_profiling) {
            m_profile.layout += stopwatch.lap();
        }
    }

    if (m_graph->hasPending()) {
        requestFrame();
    }
}

void VmThread::requestFrame()
{
    m_frameRequested = true;

    if (!m_requestPosted) {
        m_requestPosted = true;
        m_commands.push(commands::RequestFrame{});
    }
}

void VmThread::sceneChanged()
{
    // A change made while the frame is built is in it.
    if (!m_building) {
        requestFrame();
    }
}

FontCollection& VmThread::fonts()
{
    if (!m_fonts) {
        m_fonts = std::make_unique<FontCollection>(m_options.fonts);
    }

    return *m_fonts;
}

void VmThread::quit(int exitCode)
{
    if (m_quitting) {
        return;
    }

    m_quitting = true;
    m_commands.push(commands::Quit{exitCode});
}

void VmThread::log(LogLevel level, std::string_view message) const
{
    logMessage(m_options.log, level, message);
}

double VmThread::now() const
{
    if (m_options.headless) {
        return m_tickSeconds;
    }

    return double(SDL_GetTicksNS() - m_clockStart) / 1e9;
}

TimerId VmThread::startTimer(double delay, std::function<void()> function, bool repeating, bool background)
{
    const TimerId id = m_nextTimer++;
    delay = std::max(delay, 0.0);
    scheduleTimer({id, nextDue(delay), delay, repeating, background, std::move(function)});

    if (!m_firingTimers) {
        scheduleWake();
    }

    return id;
}

double VmThread::nextDue(double delay) const
{
    // Started by a timer that fires (a repeating one is started again so): counted from when that one was due, so that
    // a repeating timer keeps its cadence whatever the frames; from now when it is late by more than the delay (no
    // burst after a pause).
    const double start = m_firingTimers && now() - m_firingDue < delay ? m_firingDue : now();
    return start + delay;
}

void VmThread::scheduleTimer(Timer timer)
{
    const auto position = std::upper_bound(
        m_timers.begin(), m_timers.end(), timer.due, [](double due, const Timer& other) { return due < other.due; });
    m_timers.insert(position, std::move(timer));
}

void VmThread::stopTimer(TimerId timer)
{
    std::erase_if(m_timers, [timer](const Timer& other) { return other.id == timer; });

    // One due in this tick that has not fired yet.
    for (Timer& due : m_due) {
        if (due.id == timer) {
            due.function = nullptr;
        }
    }

    if (!m_firingTimers) {
        scheduleWake();
    }
}

bool VmThread::hasTimer(TimerId timer) const
{
    const auto matches = [timer](const Timer& other) {
        return other.id == timer && other.function;
    };
    return std::any_of(m_timers.begin(), m_timers.end(), matches) || std::any_of(m_due.begin(), m_due.end(), matches);
}

void VmThread::fireTimers(double seconds)
{
    // The timers due now; those they start fire at a later tick (an interval of 0 fires once per frame).
    const auto end =
        std::find_if(m_timers.begin(), m_timers.end(), [seconds](const Timer& timer) { return timer.due > seconds; });
    m_due.assign(std::make_move_iterator(m_timers.begin()), std::make_move_iterator(end));
    m_timers.erase(m_timers.begin(), end);
    m_firingTimers = true;

    for (std::size_t index = 0; index < m_due.size(); ++index) {
        if (m_due[index].function) {
            // Moved out: the function may stop timers (m_due changes).
            auto function = std::move(m_due[index].function);
            m_due[index].function = nullptr;
            const Timer& due = m_due[index];
            m_firingDue = due.due;
            const TimerId id = due.id;
            const bool repeating = due.repeating;

            if (repeating) {
                // U06: started again first, with the same id (the function may stop it), and given its function back
                // after the call: no new function each time, no allocation.
                scheduleTimer({id, nextDue(due.delay), due.delay, true, due.background, nullptr});
            }

            guard(function);

            if (repeating) {
                const auto again =
                    std::find_if(m_timers.begin(), m_timers.end(), [id](const Timer& timer) { return timer.id == id; });
                if (again != m_timers.end() && !again->function) {
                    again->function = std::move(function);
                }
            }
        }
    }

    m_due.clear();
    m_firingTimers = false;
}

void VmThread::scheduleWake()
{
    // Headless every iteration is a tick.
    if (m_options.headless) {
        return;
    }

    double next = m_timers.empty() ? -1 : m_timers.front().due;

    // U15: an animation that the render thread runs ends, or a pause of a group.
    if (const double wake = m_animator->schedule().wake; std::isfinite(wake) && (next < 0 || wake < next)) {
        next = wake;
    }

    if (next != m_wakeAt) {
        m_wakeAt = next;
        m_commands.push(commands::WakeAt{next});
    }
}

} // namespace ikizama::gui
