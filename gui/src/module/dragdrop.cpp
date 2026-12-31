// U26: drag and drop in the module ui (docs/dragdrop.md): ui::DropAction, ui::DragEvent and the item ui::DropArea (the
// drags of the application and of the system); ui::Drag, the drag of an item of the program (items/drag.h).
#include "items/drag.h"
#include "items/droparea.h"
#include "items/inputrouter.h"
#include "items/scene.h"
#include "items/scenehost.h"
#include "module/classes.h"
#include "module/itemclass.h"
#include "module/objectclass.h"

#include <ikizama/core/common/hostreference.h>

#include <array>
#include <utility>

namespace ikizama::gui::module {

namespace {

using core::common::TracedValue;

// ui::Drag: the drag of items/drag.h, its handlers and the item of its image (traced by the class).
struct DragData final : ScriptObject
{
    static constexpr PropertyKey dataKey{"data"};
    static constexpr PropertyKey supportedKey{"supportedActions"};
    static constexpr PropertyKey proposedKey{"proposedAction"};
    static constexpr PropertyKey imageKey{"image"};
    static constexpr PropertyKey imageShownKey{"imageShown"};
    static constexpr PropertyKey hotSpotKey{"hotSpot"};
    static constexpr PropertyKey enabledKey{"enabled"};
    static constexpr PropertyKey activeKey{"active"};

    std::string observableName() const override
    {
        return "drag";
    }

    std::shared_ptr<Drag> drag = std::make_shared<Drag>();
    std::unique_ptr<TracedValue> image;
    std::vector<std::unique_ptr<TracedValue>> started;
    std::vector<std::unique_ptr<TracedValue>> finished;
};

DragData& dragDataOf(const Constant& value)
{
    return static_cast<DragData&>(*hostData<ScriptObject>(value));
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

struct DragEventValue
{
    DragEvent event;
    // The drag outlives the event in a script that keeps it: a copy of what it says.
    DragInfo drag;
};

DragEventValue& eventOf(const Constant& value)
{
    return valueOf<DragEventValue>(value);
}

Constant stringList(NativeContext& context, const std::vector<std::string>& strings)
{
    std::vector<Constant> items;
    items.reserve(strings.size());

    for (const std::string& text : strings) {
        items.push_back(context.makeString(RawString(text)));
    }

    return context.makeList(std::move(items));
}

} // namespace

Constant makeActions(NativeContext& context, const UiModule::Classes& classes, DropActions actions)
{
    std::vector<Constant> items;

    for (const DropAction action : {DropAction::Copy, DropAction::Move, DropAction::Link}) {
        if ((actions & actionBit(action)) != 0) {
            items.push_back(context.makeEnum(*classes.dropAction, ikiint64_t(action)));
        }
    }

    return context.makeList(std::move(items));
}

DropActions actionsOf(const Constant& list)
{
    DropActions actions = dropActions::None;

    for (const Constant& item : asList(list)) {
        const auto index = asInt(item);

        if (index > 0 && index <= 3) {
            actions = DropActions(actions | actionBit(DropAction(index)));
        }
    }

    return actions;
}

std::vector<embed::Value> dragEventArguments(UiModule& module, const DragEvent& event)
{
    auto value = std::make_shared<DragEventValue>();
    value->event = event;

    if (event.drag != nullptr) {
        value->drag = *event.drag;
    }

    value->event.drag = &value->drag;
    return {module.vm()->newInstance(*module.classes().dragEvent, value)};
}

void addDropArea(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    classes.dropAction = &ui.addEnum("DropAction", {"None", "Copy", "Move", "Link"});
    ui.document("DropAction",
                "What a drop does with the data: copies it, moves it (the source removes it), links to it; `None`: "
                "nothing (refused, cancelled).");
    const Type actionType = classes.dropAction->type();
    const Type actionList = Type::list(actionType);

    // ui::DragEvent.
    auto& event = ui.addClass("DragEvent");
    classes.dragEvent = &event;
    const auto real = [&event](const char* name, auto get, const char* documentation) {
        event.property(
            name,
            REAL,
            [get](NativeContext&, Args args) { return module::real(double(get(eventOf(args[0]).event))); },
            {},
            documentation);
    };
    real("x", [](const DragEvent& e) { return e.position.x; }, "Where the pointer is, in the item.");
    real("y", [](const DragEvent& e) { return e.position.y; }, "");
    real("sceneX", [](const DragEvent& e) { return e.scenePosition.x; }, "In the window.");
    real("sceneY", [](const DragEvent& e) { return e.scenePosition.y; }, "");
    event
        .property(
            "data",
            classes.mimeData->type(),
            [&classes](NativeContext& context, Args args) {
                const DragInfo& drag = eventOf(args[0]).drag;
                return makeMimeData(context, classes, drag.data != nullptr ? *drag.data : MimeData());
            },
            {},
            "The data it carries; from another application only at the drop (empty before: the system does not "
            "tell).")
        .property(
            "formats",
            Type::list(STRING),
            [](NativeContext& context, Args args) { return stringList(context, eventOf(args[0]).drag.formats); },
            {},
            "The formats of the data, the best first; from another application none before the drop.")
        .property(
            "external",
            BOOL,
            [](NativeContext&, Args args) { return boolean(eventOf(args[0]).drag.external); },
            {},
            "It comes from another application (files, texts).")
        .property(
            "source",
            optional(classes.item->type()),
            [&module](NativeContext& context, Args args) {
                const auto source = eventOf(args[0]).drag.source.lock();
                return source != nullptr ? module.instanceOf(context, source) : none();
            },
            {},
            "The item it started from (its `ui::Drag` is in it): `if (e.source is Card) { ... }`; none from another "
            "application.")
        .property(
            "action",
            actionType,
            [&classes](NativeContext& context, Args args) {
                const DragEventValue& value = eventOf(args[0]);
                return context.makeEnum(*classes.dropAction, ikiint64_t(value.event.action()));
            },
            {},
            "The action that the drop would do (`accept()` chooses another one).")
        .property(
            "proposedAction",
            actionType,
            [&classes](NativeContext& context, Args args) {
                return context.makeEnum(*classes.dropAction, ikiint64_t(eventOf(args[0]).drag.proposed));
            },
            {},
            "The action the user asks: `Move`, `Copy` with Ctrl (Option on macOS), `Link` with Ctrl+Shift.")
        .property(
            "supportedActions",
            actionList,
            [&classes](NativeContext& context, Args args) {
                return makeActions(context, classes, eventOf(args[0]).drag.actions);
            },
            {},
            "The actions that the source allows.")
        .method("has",
                fn({STRING}, BOOL),
                [](NativeContext&, Args args) { return boolean(eventOf(args[0]).drag.mayHave(asString(args[1]))); },
                {"format"})
        .method("accept",
                fn({optional(actionType)}, NONE),
                [](NativeContext&, Args args) {
                    DragEventValue& value = eventOf(args[0]);

                    if (isNone(args[1])) {
                        value.event.accept();
                    }
                    else {
                        value.event.accept(DropAction(asInt(args[1])));
                    }

                    return none();
                },
                {NativeParameter("action", Variant())})
        .method("ignore", fn({}, NONE), [](NativeContext&, Args args) {
            eventOf(args[0]).event.ignore();
            return none();
        });
    event.document({}, "A drag over a `ui::DropArea`: where, what it carries, the action; its drop.");
    event.document("has",
                   "The data has the format, or may have it (from another application before the drop: a text or "
                   "files).");
    event.document("accept",
                   "Takes it, with the action (one that the source allows; none: the one chosen already). After "
                   "`onDropped`: the action done, which the source is told.");
    event.document("ignore",
                   "Refuses it: the drag goes to what is under the area; after `onDropped`, nothing was done.");

    // ui::DropArea.
    auto& areaClass = ui.addClass("DropArea");
    classes.dropArea = &areaClass;
    classes.itemClasses["DropArea"] = &areaClass;
    areaClass.base(*classes.item);
    ItemClass area(ui, module, classes, areaClass, classes.itemClass.get());
    area.property<DropArea>(
            "keys",
            &DropAreaProperties::keys,
            Type::list(STRING),
            [](NativeContext& context, DropArea& a) { return stringList(context, a.keys()); },
            [](NativeContext&, DropArea& a, const Constant& value) {
                std::vector<std::string> keys;

                for (const Constant& item : asList(value)) {
                    keys.emplace_back(asString(item));
                }

                a.setKeys(std::move(keys));
            },
            {"Drop"},
            "The formats it takes (`[\"text/uri-list\"]` for files, `[\"text/plain\"]` for a text, a format of the "
            "program); empty: any drag.")
        .property<DropArea>(
            "acceptedActions",
            &DropAreaProperties::acceptedActions,
            actionList,
            [&classes](NativeContext& context, DropArea& a) {
                return makeActions(context, classes, a.acceptedActions());
            },
            [](NativeContext&, DropArea& a, const Constant& value) { a.setAcceptedActions(actionsOf(value)); },
            {"Drop"},
            "The actions it takes (all by default).")
        .flag<DropArea>(
            "active",
            &DropAreaProperties::active,
            [](const DropArea& a) { return a.active(); },
            [](DropArea& a, bool active) { a.setActive(active); },
            {"Drop", true},
            "It takes the drags (true by default).")
        .flag<DropArea>(
            "containsDrag",
            &DropAreaProperties::containsDrag,
            [](const DropArea& a) { return a.containsDrag(); },
            nullptr,
            {"State"},
            "A drag that it takes is over it.")
        .real<DropArea>(
            "dragX",
            &DropAreaProperties::dragX,
            [](const DropArea& a) { return a.dragPosition().x; },
            nullptr,
            {"State"},
            "Where the drag is over it.")
        .real<DropArea>(
            "dragY",
            &DropAreaProperties::dragY,
            [](const DropArea& a) { return a.dragPosition().y; },
            nullptr,
            {"State"},
            "")
        .property<DropArea>(
            "dragAction",
            &DropAreaProperties::dragAction,
            actionType,
            [&classes](NativeContext& context, DropArea& a) {
                return context.makeEnum(*classes.dropAction, ikiint64_t(a.dragAction()));
            },
            nullptr,
            {"State"},
            "The action that a drop there would do (`None`: refused there).");
    const auto handler = fn({event.type()}, NONE);
    addHandler(areaClass,
               module,
               "onEntered",
               &DropArea::entered,
               handler,
               dragEventArguments,
               "A drag that it takes entered (`e.ignore()` refuses it, `e.accept(ui::DropAction::Copy)` chooses).");
    addHandler(areaClass,
               module,
               "onMoved",
               &DropArea::moved,
               handler,
               dragEventArguments,
               "The drag moved over it (`e.ignore()` refuses the drop there).");
    addHandler(
        areaClass,
        module,
        "onExited",
        &DropArea::exited,
        fn({}, NONE),
        [](UiModule&) { return std::vector<embed::Value>{}; },
        "The drag left it, or was cancelled.");
    addHandler(areaClass,
               module,
               "onDropped",
               &DropArea::dropped,
               handler,
               dragEventArguments,
               "The drag was released over it: the data is in `e.data`; `e.ignore()` says that nothing was done.");
    areaClass.document({},
                       "An invisible area that takes drags: those of the application (`ui::Drag`) and the files and "
                       "texts of other applications, when they have one of its `keys`; it takes no other input.");
    addConstructor<DropArea>(module, classes, area, "A drop area.");
}

std::shared_ptr<Drag> dragOf(const UiModule::Classes& classes, const Constant& value)
{
    const auto* instance = core::common::hostInstanceOf(value);

    if (instance == nullptr || classes.dragObject == nullptr ||
        !instance->klass()->isOrDerivesFrom(classes.dragObject->qualifiedName())) {
        return nullptr;
    }

    return dragDataOf(value).drag;
}

void addDrag(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    auto& klass = ui.addClass("Drag");
    classes.dragObject = &klass;
    ObjectClass builder(module, classes, klass, nullptr);
    const Type actionType = classes.dropAction->type();
    const Type startedHandler = fn({}, NONE);
    const Type finishedHandler = fn({actionType}, NONE);
    builder
        .property<DragData>(
            "data",
            &DragData::dataKey,
            classes.mimeData->type(),
            [&classes](NativeContext& context, DragData& data) {
                return makeMimeData(context, classes, *data.drag->data());
            },
            [](NativeContext&, DragData& data, const Constant& value) {
                data.drag->setData(mimeDataOf(value));
                data.propertyChanged(DragData::dataKey);
            },
            "What it carries: `ui::MimeData(text: title)`, with a format of the program for the drops of the "
            "application (`.withText(\"application/x-card\", id)`).")
        .property<DragData>(
            "supportedActions",
            &DragData::supportedKey,
            Type::list(actionType),
            [&classes](NativeContext& context, DragData& data) {
                return makeActions(context, classes, data.drag->supportedActions());
            },
            [](NativeContext&, DragData& data, const Constant& value) {
                data.drag->setSupportedActions(actionsOf(value));
                data.propertyChanged(DragData::supportedKey);
            },
            "What the item that takes it may do (`Copy` and `Move` by default).")
        .property<DragData>(
            "proposedAction",
            &DragData::proposedKey,
            actionType,
            [&classes](NativeContext& context, DragData& data) {
                return context.makeEnum(*classes.dropAction, ikiint64_t(data.drag->proposedAction()));
            },
            [](NativeContext&, DragData& data, const Constant& value) {
                data.drag->setProposedAction(DropAction(asInt(value)));
                data.propertyChanged(DragData::proposedKey);
            },
            "What it asks when no key is held (`Move` by default): Ctrl asks `Copy`, Shift `Move`, both `Link` (on "
            "macOS Option and Option+Command).")
        .property<DragData>(
            "image",
            &DragData::imageKey,
            optional(classes.item->type()),
            [](NativeContext&, DragData& data) { return data.image != nullptr ? data.image->get() : none(); },
            [](NativeContext& context, DragData& data, const Constant& value) {
                Item* item = isNone(value) ? nullptr : UiModule::itemOf(value);
                data.drag->setImage(item != nullptr ? item->shared_from_this() : nullptr);
                data.image = item != nullptr ? std::make_unique<TracedValue>(context, value) : nullptr;
                data.propertyChanged(DragData::imageKey);
            },
            "What follows the pointer: an item made for it (not in a tree), or one of a tree, copied; none (the "
            "default): a copy of the item it is written in.")
        .property<DragData>(
            "imageShown",
            &DragData::imageShownKey,
            BOOL,
            [](NativeContext&, DragData& data) { return boolean(data.drag->imageShown()); },
            [](NativeContext&, DragData& data, const Constant& value) {
                data.drag->setImageShown(asBool(value));
                data.propertyChanged(DragData::imageShownKey);
            },
            "An image follows the pointer (true by default); false: only the cursor (or the item itself, moved by "
            "the `drag.target` of its `ui::MouseArea`).")
        .property<DragData>(
            "hotSpot",
            &DragData::hotSpotKey,
            optional(classes.point->type()),
            [&classes](NativeContext& context, DragData& data) {
                const auto& spot = data.drag->hotSpot();
                return spot ? makePoint(context, classes, *spot) : none();
            },
            [](NativeContext&, DragData& data, const Constant& value) {
                data.drag->setHotSpot(isNone(value) ? std::nullopt
                                                    : std::optional<Point>(valueOf<PointValue>(value).point));
                data.propertyChanged(DragData::hotSpotKey);
            },
            "Where the pointer holds the image, in its units; none (the default): where the item was pressed.")
        .property<DragData>(
            "enabled",
            &DragData::enabledKey,
            BOOL,
            [](NativeContext&, DragData& data) { return boolean(data.drag->isEnabled()); },
            [](NativeContext&, DragData& data, const Constant& value) {
                data.drag->setEnabled(asBool(value));
                data.propertyChanged(DragData::enabledKey);
            },
            "A `ui::MouseArea` in the item (or the item itself) starts it when its press moves; false: only "
            "`start()`.")
        .property<DragData>(
            "active",
            &DragData::activeKey,
            BOOL,
            [](NativeContext&, DragData& data) { return boolean(data.drag->isActive()); },
            nullptr,
            "It is being dragged.");
    klass.method("start", fn({}, BOOL), [](NativeContext&, Args args) {
        const std::shared_ptr<Drag> drag = dragDataOf(args[0]).drag;
        const std::shared_ptr<Item> source = drag->source();
        Scene* scene = source != nullptr ? source->scene() : nullptr;

        if (scene == nullptr || scene->input().grabber(PointerType::Mouse, 0) == nullptr) {
            return boolean(false);
        }

        return boolean(
            scene->host().dragSession().start(drag, *scene, PointerType::Mouse, 0, scene->input().mousePosition()));
    });
    klass.document("start",
                   "Starts it from where the mouse is, while one of its buttons is held over the window (from a "
                   "handler of a press); false when it cannot.");
    klass.method("cancel", fn({}, NONE), [](NativeContext&, Args args) {
        const std::shared_ptr<Drag> drag = dragDataOf(args[0]).drag;
        const std::shared_ptr<Item> source = drag->source();

        if (drag->isActive() && source != nullptr && source->scene() != nullptr) {
            source->scene()->host().dragSession().cancel();
        }

        return none();
    });
    klass.document("cancel", "Ends it without a drop, as Escape does.");
    klass.method("attachTo",
                 fn({classes.item->type()}, NONE),
                 [&module](NativeContext& context, Args args) {
                     Item* item = UiModule::itemOf(args[1]);
                     item->setDrag(dragDataOf(args[0]).drag);
                     // Alive while the item is.
                     (void)scriptOf(module, *item).reactions.hold(context, args[0]);
                     return none();
                 },
                 {"item"});
    klass.document("attachTo",
                   "The item it drags (in a tree: the one it is written in); its `ui::MouseArea` starts it.");
    const auto addHandlerTo = [&klass](const char* name,
                                       const Type& type,
                                       std::vector<std::unique_ptr<TracedValue>> DragData::* handlers,
                                       const char* documentation) {
        klass.method(name,
                     fn({type}, NONE),
                     [handlers](NativeContext& context, Args args) {
                         (dragDataOf(args[0]).*handlers).push_back(std::make_unique<TracedValue>(context, args[1]));
                         return none();
                     },
                     {"handler"});
        klass.document(name, documentation);
    };
    addHandlerTo("onStarted", startedHandler, &DragData::started, "It started.");
    addHandlerTo("onFinished",
                 finishedHandler,
                 &DragData::finished,
                 "It ended with the action done by the item that took the drop: after `Move` the source removes "
                 "what was moved; `None`: refused or cancelled.");

    auto properties = builder.constructorProperties();
    std::vector<Type> types;
    std::vector<NativeParameter> names;

    for (const auto& property : properties) {
        types.push_back(property.nullable ? property.type : optional(property.type));
        names.emplace_back(property.name, Variant());
    }

    klass.constructor(
        std::move(types),
        [&module, &klass, properties = std::move(properties), startedHandler, finishedHandler](NativeContext& context,
                                                                                               Args args) {
            auto data = std::make_shared<DragData>();
            const Constant instance = context.makeInstance(klass, std::shared_ptr<ScriptObject>(data));
            const std::weak_ptr<ScriptObject> weak = data;
            data->drag->started.connect([&module, weak, startedHandler] {
                if (const auto held = weak.lock(); held != nullptr) {
                    auto& self = static_cast<DragData&>(*held);
                    self.propertyChanged(DragData::activeKey);
                    callAll(module, self.started, startedHandler, {});
                }
            });
            data->drag->finished.connect([&module, weak, finishedHandler](DropAction action) {
                if (const auto held = weak.lock(); held != nullptr) {
                    auto& self = static_cast<DragData&>(*held);
                    self.propertyChanged(DragData::activeKey);

                    if (module.vm() == nullptr) {
                        return;
                    }

                    NativeContext& context = module.vm()->machine();
                    const Constant value = context.makeEnum(*module.classes().dropAction, ikiint64_t(action));
                    callAll(module,
                            self.finished,
                            finishedHandler,
                            {embed::Value::fromConstant(*module.vm(), value, module.classes().dropAction->type())});
                }
            });

            for (std::size_t index = 0; index < properties.size(); ++index) {
                if (!isNone(args[index])) {
                    const std::array<Constant, 2> pair{instance, args[index]};
                    properties[index].set(context, pair);
                }
            }

            return instance;
        },
        std::move(names));
    klass.document("init", "A drag; in a tree, of the item around it.");
    klass.trace([](const void* object, core::common::Tracer& tracer) {
        const auto& data = static_cast<const DragData&>(*static_cast<const ScriptObject*>(object));

        if (data.image != nullptr) {
            tracer(*data.image);
        }

        for (const auto* handlers : {&data.started, &data.finished}) {
            for (const auto& handler : *handlers) {
                tracer(*handler);
            }
        }

        data.reactions.trace(tracer);
    });
    klass.document({},
                   "The drag of an item of the program, written in it: `ui::Drag { data: ui::MimeData(text: title); "
                   "onFinished(action) { ... } }`. A `ui::MouseArea` in the item starts it when its press moves past "
                   "the threshold; a copy of the item follows the pointer, also into the other windows of the "
                   "application, and the `ui::DropArea` under it receives the drop. Escape cancels it.");
}

} // namespace ikizama::gui::module
