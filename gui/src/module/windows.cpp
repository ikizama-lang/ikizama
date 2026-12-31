// ui::Window: the windows of a program, their properties as targets of the bindings.
#include "module/uimodule.h"

#include "items/scene.h"
#include "module/classes.h"
#include "module/states.h"
#include "module/windowdata.h"
#include "window/vmthread.h"

#include <algorithm>
#include <array>
#include <utility>

namespace ikizama::gui {

using namespace module;

namespace {

// U18: the properties of a window in the graph.
struct WindowKeys
{
    static constexpr PropertyKey title{"title"};
    static constexpr PropertyKey width{"width"};
    static constexpr PropertyKey height{"height"};
    static constexpr PropertyKey resizable{"resizable"};
    static constexpr PropertyKey color{"color"};
    static constexpr PropertyKey minimumWidth{"minimumWidth"};
    static constexpr PropertyKey minimumHeight{"minimumHeight"};
    // U24.
    static constexpr PropertyKey parent{"parent"};
    static constexpr PropertyKey modal{"modal"};
    // U29.
    static constexpr PropertyKey remember{"remember"};
    // U16.
    static constexpr const PropertyKey& state = StateGroup::stateKey;
    // U27.
    static constexpr PropertyKey progress{"taskbarProgress"};
    static constexpr PropertyKey progressState{"taskbarProgressState"};
};

// U24: the event of `onCloseRequested`.
struct CloseEventValue
{
    bool accepted = true;
};

} // namespace

bool module::callKeyHandler(
    UiModule& module, const embed::Traced& handler, Item& item, KeyEvent& event, const char* name)
{
    if (handler.empty() || module.vm() == nullptr) {
        return false;
    }

    const auto keep = item.shared_from_this();
    const embed::Value function = handler.get(*module.vm());

    if (function.isNone()) {
        return false;
    }

    auto data = std::make_shared<KeyEventValue>(KeyEventValue{event, true});
    const embed::Value value = module.vm()->newInstance(*module.classes().keyEvent, data);
    module.call(function, {value}, &item, name);
    return data->accepted;
}

void UiModule::windowClosed(WindowId window)
{
    const auto found = m_windows.find(window);

    if (found == m_windows.end()) {
        return;
    }

    // Held while its handlers run.
    const embed::Value keep = std::move(found->second);
    m_windows.erase(found);

    if (auto* data = keep.hostData<WindowData>(); data != nullptr) {
        data->open = false;

        for (std::size_t index = 0; index < data->closed.size(); ++index) {
            (void)callConstant(data->closed[index]->get(), {});
        }
    }
}

bool UiModule::closeRequested(WindowId window)
{
    const auto found = m_windows.find(window);

    if (found == m_windows.end() || m_vm == nullptr) {
        return true;
    }

    const embed::Value keep = found->second;
    auto* data = keep.hostData<WindowData>();

    if (data == nullptr || data->closeRequested.empty()) {
        return true;
    }

    const auto event = std::make_shared<CloseEventValue>();
    const embed::Value value = m_vm->newInstance(*m_classes->closeEvent, event);

    for (std::size_t index = 0; index < data->closeRequested.size(); ++index) {
        call(data->closeRequested[index]->get(*m_vm), {value});
    }

    return event->accepted && data->open;
}

std::vector<WindowId> UiModule::windows() const
{
    std::vector<WindowId> ids;

    for (const auto& [id, value] : m_windows) {
        ids.push_back(id);
    }

    return ids;
}

void UiModule::addWindow(NativeModule& ui)
{
    auto& closeEvent = ui.addClass("CloseEvent");
    m_classes->closeEvent = &closeEvent;
    closeEvent.method("ignore", fn({}, NONE), [](NativeContext&, Args args) {
        module::valueOf<CloseEventValue>(args[0]).accepted = false;
        return none();
    });
    closeEvent.document("ignore", "The window stays open.");
    closeEvent.document({}, "The user asks to close a window (`onCloseRequested`).");

    // U27.
    m_classes->progressState = &ui.addEnum("ProgressState", {"None", "Indeterminate", "Normal", "Paused", "Error"});
    ui.document(
        "ProgressState",
        "What the icon of a window in the taskbar shows of its `taskbarProgress`: nothing, a bar that moves without an "
        "end, the bar, the bar paused, the bar of an error (the colors are the system's; the docks of macOS "
        "and Linux show the bar only).");
    auto& window = ui.addClass("Window");
    m_classes->window = &window;
    const auto colorType = m_classes->color->type();
    window.constructor({STRING, REAL, REAL, BOOL, optional(colorType), REAL, REAL, optional(window.type()), BOOL},
                       [this, &window](NativeContext& context, Args args) {
                           if (m_thread == nullptr || m_vm == nullptr) {
                               needsApplication("ui::Window");
                           }

                           WindowOptions options;
                           options.title = asString(args[0]);
                           options.width = asFinite(args[1], "the width");
                           options.height = asFinite(args[2], "the height");

                           if (options.width < 1 || options.height < 1) {
                               invalidArgument("a window is at least 1x1");
                           }

                           options.resizable = asBool(args[3]);
                           options.minimumWidth = std::max(0.0f, asFinite(args[5], "the width"));
                           options.minimumHeight = std::max(0.0f, asFinite(args[6], "the height"));

                           if (!isNone(args[7])) {
                               options.parent = module::valueOf<WindowData>(args[7]).id;
                           }

                           options.modal = asBool(args[8]);
                           // U31: a window of the program before, when the hot reload rebuilds the application.
                           const bool adopted = m_adopting && !m_adoptable.empty();
                           WindowId id = 0;

                           if (adopted) {
                               id = m_adoptable.front();
                               m_adoptable.erase(m_adoptable.begin());
                               m_thread->setTitle(id, options.title);
                               m_thread->setResizable(id, options.resizable);
                               m_thread->setMinimumSize(id, options.minimumWidth, options.minimumHeight);
                               m_thread->setParent(id, options.parent, options.modal);
                           }
                           else {
                               id = m_thread->openWindow(options);
                           }

                           m_thread->setBackground(id, isNone(args[4]) ? Color::rgb(0xffffff) : colorOf(args[4]));
                           auto data = std::make_shared<WindowData>();
                           data->id = id;
                           data->title = options.title;
                           data->resizable = options.resizable;
                           data->minimum = {options.minimumWidth, options.minimumHeight};

                           if (Scene* scene = m_thread->scene(id); scene != nullptr) {
                               data->root = scene->rootItem();
                           }

                           data->parentId = options.parent;
                           data->modal = options.modal;
                           data->asked = {options.width, options.height};
                           data->adopted = adopted;
                           data->parent.set(context, args[7], optional(window.type()));
                           const Constant instance = context.makeInstance(window, data);
                           m_windows[id] = embed::Value::fromConstant(*m_vm, instance, window.type());
                           return instance;
                       },
                       {{"title", Variant(RawString("Ikizama"))},
                        {"width", Variant(ikireal64_t{800})},
                        {"height", Variant(ikireal64_t{600})},
                        {"resizable", Variant(ikibool_t{true})},
                        {"color", Variant()},
                        {"minimumWidth", Variant(ikireal64_t{0})},
                        {"minimumHeight", Variant(ikireal64_t{0})},
                        {"parent", Variant()},
                        {"modal", Variant(ikibool_t{false})}});
    // Writes the width or the height.
    const auto resize = [this](const PropertyKey* key) {
        const bool width = key == &WindowKeys::width;
        return [this, key, width](NativeContext&, Args args) {
            auto& data = module::valueOf<WindowData>(args[0]);
            const float value = asFinite(args[1], width ? "the width" : "the height");

            if (value < 1) {
                invalidArgument("a window is at least 1x1");
            }

            data.propertyWritten(*key);
            (width ? data.asked.width : data.asked.height) = value;

            if (data.adopted && m_adopting) {
                return none();
            }

            if (const WindowState* state = m_thread != nullptr ? m_thread->window(data.id) : nullptr) {
                m_thread->setSize(data.id,
                                  width ? value : state->geometry.logicalWidth,
                                  width ? state->geometry.logicalHeight : value);
            }

            return none();
        };
    };
    const auto addMinimum = [this, &window](const char* name, const PropertyKey& key, float Size::* side) {
        window.property(
            name,
            REAL,
            [this, &key, side](NativeContext&, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, key);
                return module::real(data.minimum.*side);
            },
            [this, &key, side, name](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(key);
                const float value = std::max(0.0f, asFinite(args[1], name));

                if (data.minimum.*side != value) {
                    data.minimum.*side = value;

                    if (m_thread != nullptr) {
                        m_thread->setMinimumSize(data.id, data.minimum.width, data.minimum.height);
                    }

                    data.propertyChanged(key);
                }

                return none();
            },
            "The user does not make it smaller than this (logical units); 0: as the system allows.");
        window.tracking(name, PropertyTracking::Followed);
    };
    addMinimum("minimumWidth", WindowKeys::minimumWidth, &Size::width);
    addMinimum("minimumHeight", WindowKeys::minimumHeight, &Size::height);
    window
        .property(
            "content",
            m_classes->item->type(),
            [this](NativeContext& context, Args args) {
                return instanceOf(context, module::valueOf<WindowData>(args[0]).root);
            },
            {},
            "The item that fills the window: the items of the window are its children.")
        .property(
            "title",
            STRING,
            [this](NativeContext& context, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, WindowKeys::title);
                return context.makeString(data.title);
            },
            [this](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::title);

                if (std::string title = asString(args[1]); title != data.title) {
                    data.title = std::move(title);

                    if (m_thread != nullptr) {
                        m_thread->setTitle(data.id, data.title);
                    }

                    data.propertyChanged(WindowKeys::title);
                }

                return none();
            },
            "The text of its title bar.")
        .property(
            "resizable",
            BOOL,
            [this](NativeContext&, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, WindowKeys::resizable);
                return boolean(data.resizable);
            },
            [this](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::resizable);

                if (data.resizable != asBool(args[1])) {
                    data.resizable = asBool(args[1]);

                    if (m_thread != nullptr) {
                        m_thread->setResizable(data.id, data.resizable);
                    }

                    data.propertyChanged(WindowKeys::resizable);
                }

                return none();
            },
            "The user can change its size.")
        .property(
            "width",
            REAL,
            [this](NativeContext&, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                const WindowState* state = m_thread != nullptr ? m_thread->window(data.id) : nullptr;

                // U14: the root follows the size of the window.
                if (data.root != nullptr) {
                    track(*this, *data.root, ItemProperties::width);
                }

                return module::real(state != nullptr ? state->geometry.logicalWidth : 0);
            },
            resize(&WindowKeys::width),
            "In logical units (0 once closed). Set: asked to the system, which may give another size.")
        .property(
            "height",
            REAL,
            [this](NativeContext&, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                const WindowState* state = m_thread != nullptr ? m_thread->window(data.id) : nullptr;

                if (data.root != nullptr) {
                    track(*this, *data.root, ItemProperties::height);
                }

                return module::real(state != nullptr ? state->geometry.logicalHeight : 0);
            },
            resize(&WindowKeys::height),
            "In logical units (0 once closed). Set: asked to the system, which may give another size.")
        .property(
            "color",
            colorType,
            [this](NativeContext& context, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                const WindowState* state = m_thread != nullptr ? m_thread->window(data.id) : nullptr;
                track(*this, data, WindowKeys::color);
                return makeColor(context, *m_classes, state != nullptr ? state->content.background : Color());
            },
            [this](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::color);

                if (m_thread != nullptr && data.open) {
                    m_thread->setBackground(data.id, colorOf(args[1]));
                    data.propertyChanged(WindowKeys::color);
                }

                return none();
            },
            "The background (white by default).")
        .property(
            "state",
            STRING,
            [this](NativeContext& context, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, WindowKeys::state);
                return context.makeString(RawString(currentState(data.reactions)));
            },
            [this](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::state);
                chooseState(*this, stateOwnerOf(*this, args[0]), std::string(asString(args[1])));
                return none();
            },
            "The name of its current state (`states`), empty for none; as the `state` of an item.")
        .property(
            "open",
            BOOL,
            [](NativeContext&, Args args) { return boolean(module::valueOf<WindowData>(args[0]).open); },
            {},
            "Not closed yet.")
        .property(
            "taskbarProgress",
            REAL,
            [this](NativeContext&, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, WindowKeys::progress);
                return module::real(data.progress);
            },
            [this](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::progress);
                const float value = std::clamp(asFinite(args[1], "the progress"), 0.0f, 1.0f);

                if (value != data.progress) {
                    data.progress = value;
                    data.propertyChanged(WindowKeys::progress);
                }

                // A progress given is shown.
                if (data.progressState == TaskbarProgress::None) {
                    data.progressState = TaskbarProgress::Normal;
                    data.propertyChanged(WindowKeys::progressState);
                }

                if (m_thread != nullptr) {
                    m_thread->setProgress(data.id, data.progressState, data.progress);
                }

                return none();
            },
            "The progress of a long task, from 0 to 1, shown on its icon in the taskbar (or the dock); setting it "
            "shows it (`taskbarProgressState` becomes `Normal` when it was `None`).")
        .property(
            "taskbarProgressState",
            m_classes->progressState->type(),
            [this](NativeContext& context, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, WindowKeys::progressState);
                return context.makeEnum(*m_classes->progressState, ikiint64_t(data.progressState));
            },
            [this](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::progressState);

                if (const auto state = TaskbarProgress(asInt(args[1])); state != data.progressState) {
                    data.progressState = state;
                    data.propertyChanged(WindowKeys::progressState);

                    if (m_thread != nullptr) {
                        m_thread->setProgress(data.id, data.progressState, data.progress);
                    }
                }

                return none();
            },
            "What its icon in the taskbar shows of the progress: `None` (the default) takes it away.")
        .property(
            "parent",
            optional(window.type()),
            [this](NativeContext&, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, WindowKeys::parent);
                return data.parent.get();
            },
            [this, &window](NativeContext& context, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::parent);
                WindowId id = 0;

                if (!isNone(args[1])) {
                    const auto& parent = module::valueOf<WindowData>(args[1]);
                    id = parent.id;

                    for (const WindowState* around = m_thread != nullptr ? m_thread->window(id) : nullptr;
                         around != nullptr;
                         around = m_thread->window(around->parent)) {
                        if (around->id == data.id) {
                            invalidArgument("a window cannot belong to itself, nor to one that belongs to it");
                        }
                    }
                }

                if (id != data.parentId) {
                    data.parentId = id;
                    data.parent.set(context, args[1], optional(window.type()));

                    if (m_thread != nullptr) {
                        m_thread->setParent(data.id, id, data.modal);
                    }

                    data.propertyChanged(WindowKeys::parent);
                }

                return none();
            },
            "The window it belongs to: it stays over it, and closes with it; none: a window on its own.")
        .property(
            "modal",
            BOOL,
            [this](NativeContext&, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, WindowKeys::modal);
                return boolean(data.modal);
            },
            [this](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::modal);

                if (data.modal != asBool(args[1])) {
                    data.modal = asBool(args[1]);

                    if (m_thread != nullptr) {
                        m_thread->setParent(data.id, data.parentId, data.modal);
                    }

                    data.propertyChanged(WindowKeys::modal);
                }

                return none();
            },
            "While it is open its `parent` (every other window, without one) cannot be used.")
        .property(
            "remember",
            STRING,
            [this](NativeContext& context, Args args) {
                const auto& data = module::valueOf<WindowData>(args[0]);
                track(*this, data, WindowKeys::remember);
                return context.makeString(data.remember);
            },
            [this](NativeContext&, Args args) {
                auto& data = module::valueOf<WindowData>(args[0]);
                data.propertyWritten(WindowKeys::remember);

                if (std::string name = asString(args[1]); name != data.remember) {
                    data.remember = std::move(name);

                    if (m_thread != nullptr) {
                        m_thread->setRemember(data.id, data.remember);
                    }

                    data.propertyChanged(WindowKeys::remember);
                }

                return none();
            },
            "A name under which the window keeps its place and size from one run of the application to the next (in "
            "the folder of `ui::applicationFolder()`): it opens where it was when it closed. Read when the window is "
            "shown first; empty: it opens with its `width` and `height` where the system puts it.")
        .method("raise",
                fn({}, NONE),
                [this](NativeContext&, Args args) {
                    if (m_thread != nullptr) {
                        m_thread->raiseWindow(module::valueOf<WindowData>(args[0]).id);
                    }

                    return none();
                })
        .method("close", fn({}, NONE), [this](NativeContext&, Args args) {
            const auto& data = module::valueOf<WindowData>(args[0]);

            if (data.open && m_thread != nullptr) {
                m_thread->closeWindow(data.id);
            }

            return none();
        });
    const auto closeHandler = fn({closeEvent.type()}, NONE);
    window
        .method("onCloseRequested",
                fn({closeHandler}, NONE),
                [closeHandler](NativeContext& context, Args args) {
                    auto& handlers = module::valueOf<WindowData>(args[0]).closeRequested;
                    handlers.push_back(std::make_unique<embed::Traced>());
                    handlers.back()->set(context, args[1], closeHandler);
                    return none();
                },
                {"handler"})
        .method("onClosed",
                fn({fn({}, NONE)}, NONE),
                [](NativeContext& context, Args args) {
                    auto& handlers = module::valueOf<WindowData>(args[0]).closed;
                    handlers.push_back(std::make_unique<embed::Traced>());
                    handlers.back()->set(context, args[1], fn({}, NONE));
                    return none();
                },
                {"handler"});
    window.document("raise", "Brings it in front of the others, with the keyboard (where the system lets it).");
    window.document(
        "onCloseRequested",
        "The user asks to close it (its button): `e.ignore()` keeps it open, to ask what to do with what is "
        "not saved; `close()` closes it without asking.");
    window.document("onClosed", "It closed: by the user, by the program or with the window it belongs to.");
    // The items of an open window are alive while the window is (the module holds the window).
    window.trace([this](const void* data, core::common::Tracer& tracer) {
        const auto& self = *static_cast<const WindowData*>(data);
        self.reactions.trace(tracer);
        tracer(self.parent);

        for (const auto* handlers : {&self.closeRequested, &self.closed}) {
            for (const auto& handler : *handlers) {
                tracer(*handler);
            }
        }

        const auto& root = static_cast<const WindowData*>(data)->root;

        if (!root) {
            return;
        }

        if (const ScriptItem* script = scriptOf(*root); script != nullptr && !script->instance.empty()) {
            tracer(script->instance);
        }
        else {
            m_classes->item->traceData(root.get(), tracer);
        }
    });
    // U18: the objects written in a window in a component are the children of its content.
    window.tracking("content", PropertyTracking::Constant)
        .tracking("title", PropertyTracking::Followed)
        .tracking("resizable", PropertyTracking::Followed)
        .tracking("color", PropertyTracking::Followed)
        .tracking("state", PropertyTracking::Followed)
        .tracking("parent", PropertyTracking::Followed)
        .tracking("modal", PropertyTracking::Followed)
        .tracking("remember", PropertyTracking::Followed)
        .tracking("taskbarProgress", PropertyTracking::Followed)
        .tracking("taskbarProgressState", PropertyTracking::Followed)
        .container("content");
    window.document({},
                    "A window of the application, open from its creation until it is closed (by `close()` or by "
                    "the user). Its items are the children of `content`; the application quits when its last "
                    "window closes.");
    window.document("init", "Opens a window of the size (logical units).");
    window.document("close", "Closes the window.");
}

// U18: the windows in the components.

std::shared_ptr<Item> module::windowRoot(const Constant& window)
{
    const auto* instance = core::common::hostInstanceOf(window);
    return instance != nullptr && instance->klass()->qualifiedName() == "ui::Window"
               ? module::valueOf<WindowData>(window).root
               : nullptr;
}

std::pair<const Observable*, const PropertyKey*> module::windowKey(const Constant& window, const std::string& name)
{
    if (windowRoot(window) == nullptr) {
        return {nullptr, nullptr};
    }

    const auto& data = module::valueOf<WindowData>(window);

    for (const PropertyKey* key : {&WindowKeys::title,
                                   &WindowKeys::width,
                                   &WindowKeys::height,
                                   &WindowKeys::resizable,
                                   &WindowKeys::color,
                                   &WindowKeys::minimumWidth,
                                   &WindowKeys::minimumHeight,
                                   &WindowKeys::parent,
                                   &WindowKeys::modal,
                                   &WindowKeys::state,
                                   &WindowKeys::progress,
                                   &WindowKeys::progressState}) {
        if (key->name == name) {
            return {&data, key};
        }
    }

    return {nullptr, nullptr};
}

std::pair<std::shared_ptr<void>, Reactions*> module::windowReactions(const Constant& window)
{
    if (windowRoot(window) == nullptr) {
        return {nullptr, nullptr};
    }

    auto& data = module::valueOf<WindowData>(window);
    return {data.shared_from_this(), &data.reactions};
}

std::optional<BindingTarget> module::windowTarget(UiModule& module, const Constant& window, const std::string& name)
{
    const auto [owner, key] = windowKey(window, name);

    if (key == nullptr) {
        return std::nullopt;
    }

    auto& data = module::valueOf<WindowData>(window);
    const auto* property = module.classes().window->findProperty(name);
    return BindingTarget{&data,
                         key,
                         &data.reactions,
                         data.shared_from_this(),
                         // The window by its data: a binding that kept its instance would keep it open in the module.
                         [&module, raw = &data, property](NativeContext& context, const Constant& value) {
                             const Constant made =
                                 context.makeInstance(*module.classes().window, raw->shared_from_this());
                             const std::array<Constant, 2> pair{made, value};
                             (void)property->setter->implementation(context, pair);
                         }};
}

} // namespace ikizama::gui
