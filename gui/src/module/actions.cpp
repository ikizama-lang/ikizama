// U25: ui::Action, ui::StandardKey and ui::ShortcutContext (docs/menus.md): the actions of items/action.h.
#include "items/action.h"

#include "items/scene.h"
#include "items/scenehost.h"
#include "module/objectclass.h"
#include "window/vmthread.h"

#include <ikizama/core/common/hostreference.h>

#include <array>

namespace ikizama::gui::module {

namespace {

using core::common::TracedValue;

struct ActionData final : ScriptObject
{
    static constexpr PropertyKey textKey{"text"};
    static constexpr PropertyKey iconKey{"icon"};
    static constexpr PropertyKey shortcutKey{"shortcut"};
    static constexpr PropertyKey contextKey{"context"};
    static constexpr PropertyKey enabledKey{"enabled"};
    static constexpr PropertyKey checkableKey{"checkable"};
    static constexpr PropertyKey checkedKey{"checked"};
    static constexpr PropertyKey toolTipKey{"toolTip"};

    std::string observableName() const override
    {
        const std::string text = parseMnemonic(action->text()).text;
        return text.empty() ? "action" : "action \"" + text + "\"";
    }

    std::shared_ptr<Action> action = std::make_shared<Action>();
    const NativeClass* klass = nullptr;
    // The handlers, traced by the class.
    std::vector<std::unique_ptr<TracedValue>> triggered;
    std::vector<std::unique_ptr<TracedValue>> toggled;
};

ActionData& actionDataOf(const Constant& value)
{
    return static_cast<ActionData&>(*hostData<ScriptObject>(value));
}

// The platform of the application: the keys of macOS on macOS, those of Windows and Linux elsewhere and in the tests.
bool macKeys(UiModule& module)
{
    VmThread* thread = module.thread();
    return thread != nullptr && thread->host().conventions().mac;
}

void callAll(UiModule& module,
             const std::vector<std::unique_ptr<TracedValue>>& handlers,
             const Type& type,
             const std::vector<embed::Value>& arguments)
{
    const std::size_t count = handlers.size();

    for (std::size_t index = 0; index < count && index < handlers.size() && module.vm() != nullptr; ++index) {
        module.call(embed::Value::fromConstant(*module.vm(), handlers[index]->get(), type), arguments);
    }
}

const Type TriggeredHandler = fn({}, NONE);
const Type ToggledHandler = fn({BOOL}, NONE);

void addHandlerTo(NativeClass& klass,
                  const char* name,
                  const Type& type,
                  std::vector<std::unique_ptr<TracedValue>> ActionData::* handlers,
                  const char* documentation)
{
    klass.method(name,
                 fn({type}, NONE),
                 [handlers](NativeContext& context, Args args) {
                     (actionDataOf(args[0]).*handlers).push_back(std::make_unique<TracedValue>(context, args[1]));
                     return none();
                 },
                 {"handler"});
    klass.document(name, documentation);
}

} // namespace

std::shared_ptr<Action> actionOf(const UiModule::Classes& classes, const Constant& value)
{
    const auto* instance = core::common::hostInstanceOf(value);

    if (instance == nullptr || classes.action == nullptr ||
        !instance->klass()->isOrDerivesFrom(classes.action->qualifiedName())) {
        return nullptr;
    }

    return actionDataOf(value).action;
}

void addActions(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    std::vector<std::pair<RawString, ikiint64_t>> standardNames;

    for (std::size_t index = 0; index < StandardKeyNames.size(); ++index) {
        standardNames.emplace_back(StandardKeyNames[index], ikiint64_t(index));
    }

    classes.standardKey = &ui.addEnum("StandardKey", std::move(standardNames));
    ui.document("StandardKey",
                "The commands that every application has, with the keys of each platform: `Copy` is Ctrl+C (and "
                "Ctrl+Insert) on Windows and Linux, ⌘C on macOS; `Redo` is Ctrl+Y and Ctrl+Shift+Z, ⇧⌘Z on macOS.");
    classes.shortcutContext = &ui.addEnum("ShortcutContext", {"Window", "Application", "Item"});
    ui.document("ShortcutContext",
                "Where the shortcut of a `ui::Action` works: while its window is the active one (`Window`), while any "
                "window of the application is (`Application`), while the focus is in the item it is written in "
                "(`Item`: those go first).");

    ui.add("shortcutText",
           fn({classes.standardKey->type()}, STRING),
           [&module](NativeContext& context, Args args) {
               const bool mac = macKeys(module);
               return context.makeString(
                   RawString(shortcutText(standardShortcuts(StandardKey(asInt(args[0])), mac).front(), mac)));
           },
           {"key"});
    ui.document("shortcutText",
                "How a menu shows the first keys of a standard command on this platform: `\"Ctrl+C\"`, `\"⌘C\"`.");

    auto& klass = ui.addClass("Action");
    classes.action = &klass;
    ObjectClass builder(module, classes, klass, nullptr);
    const Type shortcutType = Type::unionOf({STRING, classes.standardKey->type()});
    const auto changed = [](ActionData& data, const PropertyKey& key) {
        data.propertyChanged(key);
    };
    builder
        .property<ActionData>(
            "text",
            &ActionData::textKey,
            STRING,
            [](NativeContext& context, ActionData& data) { return context.makeString(RawString(data.action->text())); },
            [changed](NativeContext&, ActionData& data, const Constant& value) {
                const std::string before = data.action->text();
                data.action->setText(std::string(asString(value)));

                if (before != data.action->text()) {
                    changed(data, ActionData::textKey);
                }
            },
            "What it is called in a menu or on a button, with the mark of its mnemonic: `\"&Save\"` (Alt+S in a menu).")
        .property<ActionData>(
            "displayText",
            &ActionData::textKey,
            STRING,
            [](NativeContext& context, ActionData& data) {
                return context.makeString(RawString(parseMnemonic(data.action->text()).text));
            },
            nullptr,
            "Its text without the mark of the mnemonic (`\"Save\"`): for a tooltip.")
        .property<ActionData>(
            "icon",
            &ActionData::iconKey,
            STRING,
            [](NativeContext& context, ActionData& data) { return context.makeString(RawString(data.action->icon())); },
            [changed](NativeContext&, ActionData& data, const Constant& value) {
                const std::string before = data.action->icon();
                data.action->setIcon(std::string(asString(value)));

                if (before != data.action->icon()) {
                    changed(data, ActionData::iconKey);
                }
            },
            "A built-in icon (`\"save\"`) or the file of an SVG, for the buttons and the menus that show one.")
        .property<ActionData>(
            "shortcut",
            &ActionData::shortcutKey,
            optional(shortcutType),
            [&classes](NativeContext& context, ActionData& data) -> Constant {
                if (const auto standard = data.action->standardKey()) {
                    return context.makeEnum(*classes.standardKey, ikiint64_t(*standard));
                }

                if (data.action->shortcut().empty()) {
                    return none();
                }

                return context.makeString(RawString(data.action->shortcut()));
            },
            [changed](NativeContext&, ActionData& data, const Constant& value) {
                if (isNone(value)) {
                    (void)data.action->setShortcut({});
                }
                else if (value.p.data.type == ConstantType::IkiInt64) {
                    data.action->setStandardKey(StandardKey(asInt(value)));
                }
                else if (const std::string text(asString(value)); !data.action->setShortcut(text)) {
                    invalidArgument("\"" + text +
                                    "\" is not a shortcut: modifiers and a key, as `\"Ctrl+Shift+S\"`, `\"F5\"`, "
                                    "`\"Alt+Left\"`");
                }

                changed(data, ActionData::shortcutKey);
            },
            "Its keys: a text (`\"Ctrl+Shift+S\"`, `\"F5\"`; Ctrl is Command on macOS, Meta is then Control) or one "
            "of `ui::StandardKey` (`ui::StandardKey::Save`); none (the default) for none.")
        .property<ActionData>(
            "shortcutText",
            &ActionData::shortcutKey,
            STRING,
            [&module](NativeContext& context, ActionData& data) {
                return context.makeString(RawString(data.action->shortcutText(macKeys(module))));
            },
            nullptr,
            "How a menu shows its shortcut on this platform: `\"Ctrl+S\"`, `\"⌘S\"`; empty for none.")
        .property<ActionData>(
            "context",
            &ActionData::contextKey,
            classes.shortcutContext->type(),
            [&classes](NativeContext& context, ActionData& data) {
                return context.makeEnum(*classes.shortcutContext, ikiint64_t(data.action->context()));
            },
            [changed](NativeContext&, ActionData& data, const Constant& value) {
                data.action->setContext(ShortcutContext(asInt(value)));
                changed(data, ActionData::contextKey);
            },
            "Where its shortcut works: in its window (the default).")
        .property<ActionData>(
            "enabled",
            &ActionData::enabledKey,
            BOOL,
            [](NativeContext&, ActionData& data) { return boolean(data.action->isEnabled()); },
            [changed](NativeContext&, ActionData& data, const Constant& value) {
                const bool before = data.action->isEnabled();
                data.action->setEnabled(asBool(value));

                if (before != data.action->isEnabled()) {
                    changed(data, ActionData::enabledKey);
                }
            },
            "It can run: false disables its shortcut, the menu items and the buttons that show it.")
        .property<ActionData>(
            "checkable",
            &ActionData::checkableKey,
            BOOL,
            [](NativeContext&, ActionData& data) { return boolean(data.action->isCheckable()); },
            [changed](NativeContext&, ActionData& data, const Constant& value) {
                data.action->setCheckable(asBool(value));
                changed(data, ActionData::checkableKey);
            },
            "Each time it runs it is turned on or off (`checked`, `onToggled`).")
        .property<ActionData>(
            "checked",
            &ActionData::checkedKey,
            BOOL,
            [](NativeContext&, ActionData& data) { return boolean(data.action->isChecked()); },
            [changed](NativeContext&, ActionData& data, const Constant& value) {
                const bool before = data.action->isChecked();
                data.action->setChecked(asBool(value));

                if (before != data.action->isChecked()) {
                    changed(data, ActionData::checkedKey);
                }
            },
            "It is on (a checkable one).")
        .property<ActionData>(
            "toolTip",
            &ActionData::toolTipKey,
            STRING,
            [](NativeContext& context, ActionData& data) {
                return context.makeString(RawString(data.action->toolTip()));
            },
            [changed](NativeContext&, ActionData& data, const Constant& value) {
                data.action->setToolTip(std::string(asString(value)));
                changed(data, ActionData::toolTipKey);
            },
            "What it does, for the tooltip of a button that shows it; empty: its text.");
    klass.method("trigger", fn({}, BOOL), [](NativeContext&, Args args) {
        const auto held = actionDataOf(args[0]).action;
        return boolean(held->trigger());
    });
    klass.document("trigger",
                   "Runs it as its shortcut does: a checkable one changes, then `onTriggered`; false when it is "
                   "disabled.");
    addHandlerTo(klass,
                 "onTriggered",
                 TriggeredHandler,
                 &ActionData::triggered,
                 "It ran: its shortcut, a menu item, a button, `trigger()`.");
    addHandlerTo(klass,
                 "onToggled",
                 ToggledHandler,
                 &ActionData::toggled,
                 "A checkable one was turned on or off by running it, before `onTriggered`.");

    auto properties = builder.constructorProperties();
    std::vector<Type> types;
    std::vector<NativeParameter> names;

    for (const auto& property : properties) {
        types.push_back(property.nullable ? property.type : optional(property.type));
        names.emplace_back(property.name, Variant());
    }

    // The handlers are named arguments too: `ui::Action(text: "Open", onTriggered: () => open())`.
    types.push_back(optional(TriggeredHandler));
    names.emplace_back("onTriggered", Variant());
    klass.constructor(
        std::move(types),
        [&module, &klass, properties = std::move(properties)](NativeContext& context, Args args) {
            auto data = std::make_shared<ActionData>();
            data->klass = &klass;
            const Constant instance = context.makeInstance(klass, std::shared_ptr<ScriptObject>(data));
            // The handlers of the script run when the action does; the action may outlive the instance (an item holds it).
            const std::weak_ptr<ScriptObject> weak = data;
            data->action->toggled.connect([&module, weak](bool on) {
                if (const auto held = weak.lock(); held != nullptr) {
                    auto& self = static_cast<ActionData&>(*held);
                    self.propertyChanged(ActionData::checkedKey);
                    callAll(module, self.toggled, ToggledHandler, {embed::Value(on)});
                }
            });
            data->action->triggered.connect([&module, weak] {
                if (const auto held = weak.lock(); held != nullptr) {
                    callAll(module, static_cast<ActionData&>(*held).triggered, TriggeredHandler, {});
                }
            });

            for (std::size_t index = 0; index < properties.size(); ++index) {
                if (!isNone(args[index])) {
                    const std::array<Constant, 2> pair{instance, args[index]};
                    properties[index].set(context, pair);
                }
            }

            if (const Constant& handler = args[properties.size()]; !isNone(handler)) {
                data->triggered.push_back(std::make_unique<TracedValue>(context, handler));
            }

            return instance;
        },
        std::move(names));
    klass.document("init", "An action; in a tree, its shortcut works while the item around it is shown.");
    klass.trace([](const void* object, core::common::Tracer& tracer) {
        const auto& data = static_cast<const ActionData&>(*static_cast<const ScriptObject*>(object));

        for (const auto* handlers : {&data.triggered, &data.toggled}) {
            for (const auto& handler : *handlers) {
                tracer(*handler);
            }
        }

        data.reactions.trace(tracer);
    });
    klass.document({},
                   "A command of the application, declared once with its text, icon, shortcut and states, and used by "
                   "the menus (`controls::MenuItem { action: save; }`), the buttons (`Button { action: save; }`) and "
                   "the keys. Its shortcut works where the action is written, when nothing with the focus takes the "
                   "key: two actions with the same key at the same place are the error U0016, and neither runs.");
}

} // namespace ikizama::gui::module
