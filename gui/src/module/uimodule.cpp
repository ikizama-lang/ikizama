// U10: the module ui: its registration, the binding of the items to their instances in the script, the windows, the
// timers and the functions of the application (`ui::run()`, `ui::quit()`, `ui::after()`, `ui::every()`).
#include "module/uimodule.h"

#include "items/scene.h"
#include "items/scenehost.h"
#include "module/classes.h"
#include "module/states.h"
#include "module/windowdata.h"
#include "testing/testsession.h"
#include "window/appearance.h"
#include "window/vmthread.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <utility>

namespace ikizama::gui {

using namespace module;

namespace {

struct TimerData
{
    TimerId id = 0;
    embed::Traced function;
    double interval = 0;
    bool repeat = false;
};

} // namespace

void module::needsApplication(const char* what)
{
    throw NativeError("U0003", std::string(what) + " needs an application of the GUI: run the script with ikizama-gui");
}

UiModule::UiModule(core::common::NativeRegistry& registry) : m_classes(std::make_unique<Classes>())
{
    auto& ui = registry.module("ui");
    ui.document({},
                "The widgets of Ikizama (U10): items, layouts, input, windows and timers; U14: properties, bindings "
                "and signals.");
    addEnums(ui, *m_classes);
    addValues(ui, *m_classes);
    addActions(ui, *this, *m_classes);
    addAppearance(ui, *this, *m_classes);
    addData(ui, *this, *m_classes);
    addModels(ui, *this, *m_classes);
    addTreeModel(ui, *this, *m_classes);
    // U18: nothing so far reads a property of an item.
    ui.pure();
    addItems(ui, *this, *m_classes);
    addDropArea(ui, *this, *m_classes);
    addDrag(ui, *this, *m_classes);
    addWindow(ui);
    addTimer(ui);
    addFunctions(ui);
    addTesting(ui, *this, *m_classes);
    addAnimations(ui, *this, *m_classes);
    addDialogs(ui, *this, *m_classes);
    addDesktop(ui, *this, *m_classes);
    addStates(ui, *this, *m_classes);
    addItemViews(ui, *this, *m_classes);
    addComponents(ui, *this, *m_classes);
    // U18 (DU15): what the tools know of a property of a component, as PropertyMetadata for those of the items.
    using Kind = core::common::NativeAttribute::Parameter::Kind;
    ui.attribute({"metadata",
                  "How the tools show the property: its group in the panel, the editor of its value, its range.",
                  unsigned(core::common::AttributeTarget::Field),
                  {{"group", Kind::String, true, false},
                   {"editor", Kind::String, false, false},
                   {"minimum", Kind::Real, false, false},
                   {"maximum", Kind::Real, false, false},
                   {"step", Kind::Real, false, false}}});
    // U21 (DU15): a component in the palette of the visual editor.
    ui.attribute({"palette",
                  "How the visual editor shows the component among those to insert: its category and its icon.",
                  unsigned(core::common::AttributeTarget::Class),
                  {{"category", Kind::String, true, true}, {"icon", Kind::String, false, false}}});
    // U32: a component that is an example of others, for the preview (`ikizama-gui --preview`): its tree gives the values
    // of the example, the attribute its name and how the application looks while it is shown.
    ui.attribute({"preview",
                  "The component is a preview, an example of the components inside it: its name in the list of the "
                  "preview, and how the application looks while it is shown (`appearance = \"dark compact\"`).",
                  unsigned(core::common::AttributeTarget::Class),
                  {{"name", Kind::String, true, false}, {"appearance", Kind::String, false, false}}});
}

UiModule::~UiModule() = default;

void UiModule::attach(embed::Vm& vm, VmThread* thread)
{
    m_vm = &vm;
    m_thread = thread;
    // U14: a binding loop or a binding that does not settle is reported as the errors of the handlers are.
    graph().setOnError([this](const ReactiveError& error) { reportGuiError(error.code, error.message); });

    if (thread != nullptr) {
        // U24: also those that close with the window they belong to.
        thread->setOnWindowClosed([this](WindowId window) { windowClosed(window); });
    }

    if (m_frames) {
        m_frames->attach(m_vm);
    }
}

void UiModule::setFrames(std::shared_ptr<FrameRecorder> frames)
{
    m_frames = std::move(frames);

    if (m_frames) {
        m_frames->attach(m_vm);
    }
}

void UiModule::forgetFrames()
{
    if (m_frames) {
        m_frames->forget();
    }
}

embed::Result<embed::Value> UiModule::run(const embed::Program& program)
{
    if (m_thread == nullptr) {
        return m_vm->run(program);
    }

    const VmThread::Work work(*m_thread);

    if (m_frames) {
        m_frames->programStarts();
    }

    auto result = m_vm->run(program);

    if (m_frames) {
        m_frames->programStarted();
    }

    return result;
}

ReactiveGraph& UiModule::graph()
{
    if (m_thread != nullptr) {
        return m_thread->graph();
    }

    if (!m_ownGraph) {
        m_ownGraph = std::make_unique<ReactiveGraph>();
    }

    return *m_ownGraph;
}

Animator& UiModule::animator()
{
    if (m_thread != nullptr) {
        return m_thread->animator();
    }

    if (!m_ownAnimator) {
        m_ownAnimator = std::make_unique<Animator>();
        m_ownAnimator->setGraph(&graph());
        m_ownAnimator->setEnabled(std::function<bool()>([this] { return !appearance().reducedMotion(); }));
    }

    return *m_ownAnimator;
}

void UiModule::holdAnimation(const void* animation, embed::Value value)
{
    m_animations.insert_or_assign(animation, std::move(value));
}

void UiModule::releaseAnimation(const void* animation)
{
    // Out of the map first: the value may be the last reference to the animation.
    const auto found = m_animations.find(animation);

    if (found != m_animations.end()) {
        const embed::Value keep = std::move(found->second);
        m_animations.erase(found);
    }
}

SceneHost& UiModule::host()
{
    if (m_thread != nullptr) {
        return m_thread->host();
    }

    if (!m_ownHost) {
        m_ownHost = std::make_unique<SceneHost>();
    }

    return *m_ownHost;
}

Appearance& UiModule::appearance()
{
    if (m_thread != nullptr) {
        return m_thread->appearance();
    }

    if (!m_ownAppearance) {
        m_ownAppearance = std::make_unique<Appearance>();
    }

    return *m_ownAppearance;
}

void UiModule::reportGuiError(const std::string& code, const std::string& message) const
{
    embed::Error error;
    error.kind = embed::Error::Kind::Runtime;
    error.code = code;
    error.message = message;
    error.text = "error[" + code + "]: " + message;
    reportError(error);
}

void UiModule::detach()
{
    if (m_thread != nullptr) {
        // The log of the thread again (VmThread).
        m_thread->graph().setOnError([thread = m_thread](const ReactiveError& error) {
            thread->log(LogLevel::Warning, "error[" + error.code + "]: " + error.message);
        });
        m_thread->setOnWindowClosed(nullptr);
    }

    for (const auto& [data, value] : m_timers) {
        const auto* timer = static_cast<const TimerData*>(data);

        if (m_thread != nullptr && timer->id != 0) {
            m_thread->stopTimer(timer->id);
        }
    }

    m_timers.clear();
    m_animations.clear();
    m_windows.clear();
    m_completed.clear();

    if (m_frames) {
        m_frames->attach(nullptr);
    }

    m_vm = nullptr;
    m_thread = nullptr;
    m_testing = nullptr;
    m_driver = nullptr;
}

std::vector<WindowId> UiModule::releaseProgram()
{
    std::vector<WindowId> windows;
    // Held until the end: their objects may be the last references to what the handlers below release.
    std::vector<embed::Value> released;

    for (auto& [id, value] : m_windows) {
        windows.push_back(id);

        if (auto* data = value.hostData<WindowData>(); data != nullptr) {
            data->open = false;
        }

        released.push_back(std::move(value));
    }

    m_windows.clear();

    for (const auto& [data, value] : m_timers) {
        const auto* timer = static_cast<const TimerData*>(data);

        if (m_thread != nullptr && timer->id != 0) {
            m_thread->stopTimer(timer->id);
        }
    }

    m_timers.clear();
    m_animations.clear();
    m_completed.clear();
    m_making.clear();

    if (m_thread != nullptr) {
        std::vector<std::uint64_t> dialogs;

        for (const auto& dialog : m_thread->dialogs()) {
            dialogs.push_back(dialog.id);
        }

        for (const auto id : dialogs) {
            m_thread->forgetDialog(id);
        }
    }

    m_recordingWrites = false;
    return windows;
}

void UiModule::adoptWindows(std::vector<WindowId> windows)
{
    m_adoptable = std::move(windows);
    m_adopting = true;
}

std::vector<WindowId> UiModule::finishAdopting()
{
    m_adopting = false;

    for (auto& [id, value] : m_windows) {
        if (auto* data = value.hostData<WindowData>(); data != nullptr) {
            data->adopted = false;
        }
    }

    return std::exchange(m_adoptable, {});
}

std::optional<Size> UiModule::askedSize(WindowId window) const
{
    const auto found = m_windows.find(window);

    if (found == m_windows.end()) {
        return std::nullopt;
    }

    const auto* data = found->second.hostData<WindowData>();
    return data != nullptr ? std::optional(data->asked) : std::nullopt;
}

const embed::Value* UiModule::windowObject(WindowId window) const
{
    const auto found = m_windows.find(window);
    return found != m_windows.end() ? &found->second : nullptr;
}

void UiModule::setTesting(apptest::TestSession* session)
{
    m_testing = session;
    m_driver = session != nullptr ? &session->driver() : nullptr;
}

void UiModule::reportError(const embed::Error& error) const
{
    if (m_onError) {
        m_onError(error);
    }
    else if (m_thread != nullptr) {
        m_thread->log(LogLevel::Error, error.text);
    }
}

bool UiModule::call(const embed::Value& function,
                    std::vector<embed::Value> arguments,
                    const Observable* owner,
                    const char* name)
{
    if (m_vm == nullptr) {
        return false;
    }

    bool ok = true;
    const module::Work work(*this,
                            WorkKind::Handler,
                            m_frames != nullptr ? function.toConstant(m_vm->machine()) : none(),
                            owner,
                            nullptr,
                            name);
    // U14: the handlers of the changes it makes run when it returns.
    graph().batch([&] {
        auto result = m_vm->invoke(function, std::move(arguments));

        if (!result.ok()) {
            reportError(result.error());
            ok = false;
        }
    });
    return ok;
}

bool UiModule::callConstant(const Constant& function,
                            std::span<const Constant> arguments,
                            WorkKind kind,
                            const Observable* owner,
                            const PropertyKey* key)
{
    if (m_vm == nullptr) {
        return false;
    }

    bool ok = true;
    const module::Work work(*this, kind, function, owner, key);
    graph().batch([&] {
        auto result = m_vm->invokeConstant(function, arguments);

        if (!result.ok()) {
            reportError(result.error());
            ok = false;
        }
    });
    return ok;
}

ScriptItem& scriptOf(UiModule& module, Item& item)
{
    if (auto* script = dynamic_cast<ScriptItem*>(item.attachment()); script != nullptr) {
        return *script;
    }

    auto script = std::make_unique<ScriptItem>(module);
    ScriptItem& result = *script;
    item.setAttachment(std::move(script));
    return result;
}

ScriptItem* scriptOf(const Item& item)
{
    return dynamic_cast<ScriptItem*>(item.attachment());
}

std::string ScriptItem::state() const
{
    return currentState(reactions);
}

std::string ScriptItem::className() const
{
    if (instance.empty()) {
        return {};
    }

    const Constant value = instance.get();
    const auto* object = value.p.data.type == ConstantType::IkiObject ? value.p.data.as.ikiObject : nullptr;

    if (object == nullptr || object->type() != core::common::IkiObjectType::Instance) {
        return {};
    }

    // Without the namespaces and the type arguments (`shop::Button`, `Choice<int>`).
    std::string name = static_cast<const core::common::Instance*>(object)->klass()->name();

    if (const auto arguments = name.find('<'); arguments != std::string::npos) {
        name.resize(arguments);
    }

    if (const auto scope = name.rfind("::"); scope != std::string::npos) {
        name.erase(0, scope + 2);
    }

    return name;
}

bool ScriptItem::keyPressed(Item& item, KeyEvent& event)
{
    return callKeyHandler(*module, onKeyPressed, item, event, "onKeyPressed");
}

bool ScriptItem::keyReleased(Item& item, KeyEvent& event)
{
    return callKeyHandler(*module, onKeyReleased, item, event, "onKeyReleased");
}

bool ScriptItem::contextMenu(Item& item, ContextMenuEvent& event)
{
    if (onContextMenu.empty() || module->vm() == nullptr) {
        return false;
    }

    const auto keep = item.shared_from_this();
    const embed::Value function = onContextMenu.get(*module->vm());

    if (function.isNone()) {
        return false;
    }

    auto data = std::make_shared<ContextMenuEventValue>(ContextMenuEventValue{event, true});
    const embed::Value value = module->vm()->newInstance(*module->classes().contextMenuEvent, data);
    module->call(function, {value}, &item, "onContextMenu");
    return data->accepted;
}

Constant UiModule::adopt(NativeContext& context, const NativeClass& klass, const std::shared_ptr<Item>& item)
{
    // The data points at the Item (the base of every item class): hostData<Item>() reads it for every class.
    const Constant instance = context.makeInstance(klass, std::static_pointer_cast<Item>(item));
    scriptOf(*this, *item).instance.set(context, instance);
    return instance;
}

Constant UiModule::instanceOf(NativeContext& context, const std::shared_ptr<Item>& item)
{
    ScriptItem& script = scriptOf(*this, *item);

    if (!script.instance.empty()) {
        return script.instance.get();
    }

    const auto found = m_classes->itemClasses.find(item->typeName());
    const NativeClass& klass = found != m_classes->itemClasses.end() ? *found->second : *m_classes->item;
    return adopt(context, klass, item);
}

embed::Value UiModule::valueOf(const std::shared_ptr<Item>& item)
{
    if (m_vm == nullptr || !item) {
        return {};
    }

    NativeContext& context = m_vm->machine();
    const Constant instance = instanceOf(context, item);
    const auto* part = core::common::hostInstanceOf(instance);
    return embed::Value::fromConstant(
        *m_vm, instance, part != nullptr ? part->klass()->type() : m_classes->item->type());
}

Item* UiModule::itemOf(const Constant& value)
{
    return hostData<Item>(value);
}

Item* UiModule::itemOf(const embed::Value& value)
{
    return value.hostData<Item>();
}

// U18: `onCompleted`.

void UiModule::addCompleted(const Constant& handler)
{
    m_completed.push_back(embed::Value::fromConstant(*m_vm, handler, module::fn({}, module::NONE)));
}

void UiModule::complete(std::size_t mark)
{
    // Those of the components that a handler makes run inside it (`$mark`).
    std::vector<embed::Value> handlers(m_completed.begin() + std::ptrdiff_t(std::min(mark, m_completed.size())),
                                       m_completed.end());
    m_completed.resize(std::min(mark, m_completed.size()));

    for (const embed::Value& handler : handlers) {
        graph().untracked([&] { call(handler, {}, nullptr, "onCompleted"); });
    }
}

void UiModule::addTimer(NativeModule& ui)
{
    auto& timer = ui.addClass("Timer");
    m_classes->timer = &timer;
    const auto callback = fn({}, NONE);
    timer
        .property(
            "running",
            BOOL,
            [this](NativeContext&, Args args) { return boolean(m_timers.contains(hostData<TimerData>(args[0]))); },
            {},
            "Not fired yet (`ui::after()`) or not stopped (`ui::every()`).")
        .property(
            "interval",
            INT,
            [](NativeContext&, Args args) {
                return integer(std::int64_t(std::lround(hostData<TimerData>(args[0])->interval * 1000)));
            },
            {},
            "In milliseconds.")
        .method("stop", fn({}, NONE), [this](NativeContext&, Args args) {
            auto* data = hostData<TimerData>(args[0]);

            if (m_thread != nullptr && data->id != 0) {
                m_thread->stopTimer(data->id);
                data->id = 0;
            }

            m_timers.erase(data);
            return none();
        });
    timer.trace(
        [](const void* data, core::common::Tracer& tracer) { tracer(static_cast<const TimerData*>(data)->function); });
    timer.document({},
                   "A timer of `ui::after()` or `ui::every()`: its function runs on the thread of the script, "
                   "at the first frame after its time (virtual time headless).");
    timer.document("stop", "The function will not run (again).");

    const auto start = [this, &timer, callback](NativeContext& context, Args args, bool repeat) {
        if (m_thread == nullptr || m_vm == nullptr) {
            needsApplication(repeat ? "ui::every()" : "ui::after()");
        }

        const auto milliseconds = asInt(args[0]);

        if (milliseconds < 0) {
            invalidArgument("the time of a timer is 0 or more milliseconds, not " + std::to_string(milliseconds));
        }

        auto data = std::make_shared<TimerData>();
        data->interval = double(milliseconds) / 1000.0;
        data->repeat = repeat;
        data->function.set(context, args[1], callback);
        const Constant instance = context.makeInstance(timer, data);
        TimerData* raw = data.get();
        // Fires the timer (an interval is started again by the thread, U06: the same function, nothing allocated).
        const auto fire = [this, raw]() {
            const auto held = m_timers.find(raw);

            if (held == m_timers.end()) {
                return;
            }

            // The timer alive while its function runs (the function may stop it), and the function with it.
            const embed::Value keep = held->second;

            if (!raw->repeat) {
                raw->id = 0;
                m_timers.erase(held);
            }

            const Constant function = raw->function.get();

            if (!isNone(function)) {
                callConstant(function, {}, WorkKind::Timer);
            }
        };
        // U32: in design mode it never fires (a timer that is not running: `stop()` does nothing).
        data->id = m_design ? 0 : m_thread->startTimer(data->interval, fire, repeat);
        m_timers[raw] = embed::Value::fromConstant(*m_vm, instance, timer.type());
        return instance;
    };
    ui.add("after",
           fn({INT, callback}, timer.type()),
           [start](NativeContext& context, Args args) { return start(context, args, false); },
           {"milliseconds", "function"})
        .add("every",
             fn({INT, callback}, timer.type()),
             [start](NativeContext& context, Args args) { return start(context, args, true); },
             {"milliseconds", "function"});
    ui.document("after", "Runs the function once, after the milliseconds; returns its `ui::Timer`.")
        .document("every", "Runs the function every so many milliseconds, until its `ui::Timer` is stopped.");
}

void UiModule::addFunctions(NativeModule& ui)
{
    ui.add("run",
           fn({}, NONE),
           [this](NativeContext&, Args) {
               if (m_thread == nullptr) {
                   needsApplication("ui::run()");
               }

               if (m_driver != nullptr) {
                   // The test (or `drive`) drives the application: what follows `ui::run()` runs before it.
                   return none();
               }

               if (m_thread->handlingEvents()) {
                   throw NativeError("U0004", "ui::run() is already running: a handler cannot run it again");
               }

               // U31: the events run: what they write is the state of the application.
               if (auto before = std::exchange(m_beforeEvents, nullptr)) {
                   before();
               }

               m_recordingWrites = true;
               m_thread->runEventLoop();
               return none();
           })
        .add("quit",
             fn({INT}, NONE),
             [this](NativeContext&, Args args) {
                 if (m_thread == nullptr) {
                     needsApplication("ui::quit()");
                 }

                 const auto code = asInt(args[0]);

                 if (code < 0 || code > 255) {
                     invalidArgument("the exit code is from 0 to 255, not " + std::to_string(code));
                 }

                 if (m_driver != nullptr) {
                     m_driver->quit(int(code));
                     return none();
                 }

                 m_thread->quit(int(code));
                 return none();
             },
             {{"exitCode", Variant(ikiint64_t{0})}});
    // U24: a function, not a property of the items: a name in ui::Item is one less for the components.
    ui.add("windowOf",
           fn({m_classes->item->type()}, optional(m_classes->window->type())),
           [this](NativeContext& context, Args args) {
               const Item& item = *itemOf(args[0]);

               if (m_thread != nullptr && item.scene() != nullptr) {
                   for (const WindowState& state : m_thread->windows()) {
                       if (state.scene.get() != item.scene()) {
                           continue;
                       }

                       const auto found = m_windows.find(m_thread->applicationWindow(state.id));
                       return found != m_windows.end() ? found->second.toConstant(context) : none();
                   }
               }

               return none();
           },
           {"item"});
    ui.document("windowOf",
                "The window that shows the item (of a popup, the one it belongs to); none when it is in none.");
    // U29.
    ui.add("applicationFolder", fn({}, STRING), [this](NativeContext& context, Args) {
        if (m_thread == nullptr || m_thread->dataFolder() == nullptr) {
            needsApplication("ui::applicationFolder()");
        }

        std::string error;
        const auto folder = m_thread->dataFolder()->path(&error);

        if (folder.empty()) {
            throw NativeError("U0019", "the folder of the application cannot be made: " + error);
        }

        const auto text = folder.lexically_normal().u8string();
        std::string path(text.begin(), text.end());

        while (path.size() > 1 && (path.back() == '/' || path.back() == '\\')) {
            path.pop_back();
        }

        // The folder is the program's own.
        m_thread->grantAccess({path}, true);
        return context.makeString(path);
    });
    ui.document("applicationFolder",
                "The folder of the data of the application (made when first asked), which the program reads and "
                "writes without `--allow-read` or `--allow-write`: the one of the system for the name of the "
                "application (`~/.local/share/Ikizama/<name>` on Linux, `%APPDATA%\\Ikizama\\<name>` on Windows, "
                "`~/Library/Application Support/Ikizama/<name>` on macOS, the name being the one of the program), "
                "the one of `--data-folder`, or a new temporary folder headless and in the tests.");
    // U37: the thread waits for the events in it; the handlers that run inside are work.
    ui.waits("run");
    ui.document("run",
                "Runs the application: the handlers and the timers run until it quits (its last window closed, "
                "`ui::quit()`), then `ui::run()` returns. Optional: after the top level the application runs anyway "
                "while a window is open.")
        .document("quit", "Quits the application with the exit code, after the current handler.");
}

void UiModule::setResourceFolderOf(const std::filesystem::path& program)
{
    std::error_code error;
    auto folder = std::filesystem::absolute(program, error).parent_path();
    const auto text = folder.lexically_normal().u8string();
    m_resourceFolder.assign(text.begin(), text.end());
}

std::string UiModule::resolveResource(const std::string& source) const
{
    const std::filesystem::path path(std::u8string(source.begin(), source.end()));

    if (source.empty() || m_resourceFolder.empty() || path.is_absolute() || source.find(':') != std::string::npos ||
        source.find_first_of("./\\") == std::string::npos) {
        return source;
    }

    const auto joined = (std::filesystem::path(std::u8string(m_resourceFolder.begin(), m_resourceFolder.end())) / path)
                            .lexically_normal();
    const auto text = joined.u8string();
    return std::string(text.begin(), text.end());
}

} // namespace ikizama::gui
