// U14: the reactive classes of the module ui (docs/reactive.md, "From Ikizama"): ui::Property<T> (a value of the
// script, or a property of an item through `item.properties`), its bindings with their dependencies found at run time
// (what the function reads through the graph), the handlers of its changes, ui::Signal<T> and ui::Connection.
#include "module/classes.h"
#include "module/states.h"

#include <ikizama/core/common/constant.h>

#include <algorithm>
#include <array>
#include <utility>

namespace ikizama::gui::module {

using core::common::TracedValue;

namespace {

// The data of a ui::Signal: its handlers, held by it or by their owner (an item: they go with it).
struct SignalData : std::enable_shared_from_this<SignalData>
{
    struct Slot
    {
        std::uint64_t id = 0;
        TracedValue function;
        // Held by an owner: the slot goes with it.
        std::weak_ptr<TracedValue> held;
        bool owned = false;
    };
    std::vector<Slot> slots;
    std::uint64_t nextId = 1;

    // The function of the slot, none when it is gone (an owner collected).
    [[nodiscard]] Constant functionOf(const Slot& slot) const
    {
        if (!slot.owned) {
            return slot.function.get();
        }

        const auto held = slot.held.lock();
        return held != nullptr ? held->get() : none();
    }
    void removeGone()
    {
        std::erase_if(slots, [](const Slot& slot) { return slot.owned && slot.held.expired(); });
    }
};

// A ui::Connection: what it disconnects.
struct ConnectionData
{
    std::function<bool()> connected;
    std::function<void()> disconnect;
};

// The view of the properties of an item (`item.properties`): its instance.
struct PropertiesView
{
    TracedValue instance;
};

[[noreturn]] void readOnly(const ScriptProperty& property, const char* what)
{
    throw NativeError(
        "U0005",
        "the property `" + property.name + "` of `" + property.className + "` is read-only: it cannot " + what);
}

void setOwn(NativeContext& context, PropertyData& data, const Constant& value, UiModule* module = nullptr)
{
    data.propertyWritten(PropertyData::valueKey);

    // U15: a property with a behavior is animated to the value.
    if (module != nullptr && behaviorWrite(*module, data.reactions, PropertyData::valueKey, value)) {
        return;
    }

    if (sameValue(data.value.get(), value)) {
        return;
    }

    data.value.set(context, value);
    data.propertyChanged(PropertyData::valueKey);
}

// What a ui::Property refers to: the object and the key in the graph, how its value is read and written, and where its
// reactions are kept.
struct Target
{
    Observable* owner = nullptr;
    const PropertyKey* key = nullptr;
    Reactions* reactions = nullptr;
    // A property of an item: the item and the property. Never the ui::Property it came from: `label.properties.text` is
    // a new object at each read, collected while the handlers and the binding made through it live with the item.
    Item* item = nullptr;
    const ScriptProperty* property = nullptr;
    // A value of its own: its handlers and its binding live in it.
    PropertyData* own = nullptr;
    // U15: a property of an object that is not an item (an animation).
    ScriptObject* object = nullptr;
    const ObjectProperty* objectProperty = nullptr;
};

Target targetOf(UiModule& module, PropertyData& data)
{
    Target target;

    if (data.property == nullptr) {
        target.own = &data;
        target.owner = &data;
        target.key = &PropertyData::valueKey;
        target.reactions = &data.reactions;
        return target;
    }

    target.item = UiModule::itemOf(data.instance.get());
    target.property = data.property;
    target.owner = target.item;
    target.key = data.property->key;
    target.reactions = &scriptOf(module, *target.item).reactions;
    return target;
}

Constant readTarget(UiModule& module, NativeContext& context, const Target& target)
{
    if (target.item != nullptr) {
        return readProperty(module, context, *target.item, *target.property);
    }

    if (target.object != nullptr) {
        return module.graph().read(
            *target.object, *target.key, [&] { return target.objectProperty->get(context, *target.object); });
    }

    PropertyData& data = *target.own;
    return module.graph().read(data, PropertyData::valueKey, [&data] { return data.value.get(); });
}

Constant makeConnection(NativeContext& context, const UiModule::Classes& classes, ConnectionData data)
{
    return context.makeInstance(*classes.connection, std::make_shared<ConnectionData>(std::move(data)));
}

// A handler of the changes of the target: its effect reads the property (its only dependency) and calls the handler when
// it changed: its first run (at the end of the handler or before the next frame) only when it changed since now. The
// value now is the one up to date (a binding waiting is evaluated first).
std::uint64_t connectTo(UiModule& module, NativeContext& context, const Target& target, const Constant& function)
{
    ChangeHandler& handler = target.reactions->addHandler(context, function);
    ReactiveGraph& graph = module.graph();
    (void)graph.untracked([&] { return readTarget(module, context, target); });
    const std::uint64_t since = graph.versionOf(*target.owner, *target.key);
    handler.effect = graph.effect([&module, reader = target, slot = &handler, since, first = true]() mutable {
        embed::Vm* vm = module.vm();

        if (vm == nullptr) {
            return;
        }

        NativeContext& c = vm->machine();
        const Constant value = readTarget(module, c, reader);

        if (first) {
            first = false;

            if (module.graph().versionOf(*reader.owner, *reader.key) == since) {
                return;
            }
        }

        const Constant called = slot->function.get();
        module.graph().untracked([&] {
            module.callConstant(
                called, std::span<const Constant>(&value, 1), WorkKind::Change, reader.owner, reader.key);
        });
    });
    return handler.id;
}

// The target of a property of an item.
Target targetOfItem(UiModule& module, Item& item, const ScriptProperty& property)
{
    Target target;
    target.item = &item;
    target.property = &property;
    target.owner = &item;
    target.key = property.key;
    target.reactions = &scriptOf(module, item).reactions;
    return target;
}

} // namespace

// A write of the program to a value that is the same as the old one changes nothing (the same number, text or object).
bool sameValue(const Constant& a, const Constant& b)
{
    const auto& x = a.p.data;
    const auto& y = b.p.data;

    if (x.type != y.type) {
        return false;
    }

    switch (x.type) {
        case ConstantType::IkiNone:
            return true;
        case ConstantType::IkiBool:
            return x.as.ikiBool == y.as.ikiBool;
        case ConstantType::IkiInt64:
            return x.as.ikiInt64 == y.as.ikiInt64 && x.tag == y.tag;
        case ConstantType::IkiReal64:
            return x.as.ikiReal64 == y.as.ikiReal64;
        case ConstantType::IkiObject:
            break;
    }

    if (x.as.ikiObject == y.as.ikiObject) {
        return true;
    }

    if (x.as.ikiObject == nullptr || y.as.ikiObject == nullptr) {
        return false;
    }

    using core::common::IkiObjectType;
    const auto kind = x.as.ikiObject->type();

    if (kind != y.as.ikiObject->type() || (kind != IkiObjectType::RawString && kind != IkiObjectType::Bytes)) {
        return false;
    }

    return *x.as.ikiObject->toRawStringPtr() == *y.as.ikiObject->toRawStringPtr();
}

// U18: the targets of the bindings.

BindingTarget propertyTarget(UiModule& module, PropertyData& data)
{
    const Target target = targetOf(module, data);

    if (target.item != nullptr) {
        return itemTarget(module, *target.item, *target.property);
    }

    return {target.owner,
            target.key,
            target.reactions,
            data.shared_from_this(),
            [own = target.own, &module](NativeContext& c, const Constant& value) {
                setOwn(c, *own, value, &module);
            }};
}

BindingTarget itemTarget(UiModule& module, Item& item, const ScriptProperty& property)
{
    if (!property.set || property.key == nullptr) {
        readOnly(property, "be bound");
    }

    ScriptItem& script = scriptOf(module, item);
    return {
        &item,
        property.key,
        &script.reactions,
        item.shared_from_this(),
        [target = &item, &property, &module, reactions = &script.reactions](NativeContext& c, const Constant& value) {
            // U15: a property with a behavior is animated to the value.
            if (behaviorWrite(module, *reactions, *property.key, value)) {
                return;
            }

            property.set(c, *target, value);
        }};
}

BindingTarget viewTarget(UiModule& module, NativeContext&, const Constant& view, const ViewProperty& property)
{
    Item& item = property.itemOf(view);
    return {&item,
            &property.key,
            &scriptOf(module, item).reactions,
            item.shared_from_this(),
            // A view at each evaluation: one kept by the binding of its own item would keep the item.
            [target = &item, &property](NativeContext& c, const Constant& value) {
                const Constant made = property.makeView(c, *target);
                const std::array<Constant, 2> pair{made, value};
                (void)property.set(c, pair);
            }};
}

Delegate::MadeHandler connectChanges(
    UiModule& module, NativeContext& context, const Constant& object, const std::string& name, const Constant& handler)
{
    const auto* klass = core::common::hostInstanceOf(object)->klass();

    if (klass == module.classes().property) {
        auto& data = valueOf<PropertyData>(object);
        const Target target = targetOf(module, data);
        return {data.shared_from_this(), target.reactions, connectTo(module, context, target, handler)};
    }

    if (const ScriptProperty* property = module.classes().findProperty(*klass, name); property != nullptr) {
        if (property->key != nullptr) {
            Item& item = *UiModule::itemOf(object);
            const Target target = targetOfItem(module, item, *property);
            return {item.shared_from_this(), target.reactions, connectTo(module, context, target, handler)};
        }
    }

    // U15: an animation.
    if (const ObjectProperty* property = module.classes().findObjectProperty(*klass, name);
        property != nullptr && property->key != nullptr) {
        ScriptObject& owner = *scriptObjectOf(module.classes(), object);
        Target target;
        target.owner = &owner;
        target.key = property->key;
        target.reactions = &owner.reactions;
        target.object = &owner;
        target.objectProperty = property;
        return {owner.shared_from_this(), target.reactions, connectTo(module, context, target, handler)};
    }

    // A property computed by its getter (the size of a window): what it reads is followed, its values compared.
    const auto* property = klass->findProperty(name);
    auto [life, reactions] = windowReactions(object);

    if (property == nullptr || reactions == nullptr) {
        throw NativeError("U0005",
                          "the changes of `" + name + "` of `" + klass->qualifiedName() + "` are not followed");
    }

    ChangeHandler& slot = reactions->addHandler(context, handler);
    slot.subject.set(context, object);
    slot.last.set(context, module.graph().untracked([&] {
        return property->getter->implementation(context, std::span<const Constant>(&object, 1));
    }));
    slot.effect = module.graph().effect([&module, &slot, property] {
        embed::Vm* vm = module.vm();

        if (vm == nullptr || isNone(slot.subject.get())) {
            return;
        }

        const Constant subject = slot.subject.get();
        const Constant value = property->getter->implementation(vm->machine(), std::span<const Constant>(&subject, 1));

        if (sameValue(value, slot.last.get())) {
            return;
        }

        slot.last.set(vm->machine(), value);
        const Constant called = slot.function.get();
        module.graph().untracked(
            [&] { module.callConstant(called, std::span<const Constant>(&value, 1), WorkKind::Change); });
    });
    return {life, reactions, slot.id};
}

// Reactions.

Reactions::Reactions() = default;

Reactions::~Reactions() = default;

std::shared_ptr<TracedValue> Reactions::keepBinding(NativeContext& context, const Constant& function)
{
    std::erase_if(bindings, [](const std::weak_ptr<TracedValue>& binding) { return binding.expired(); });
    auto kept = std::make_shared<TracedValue>(context, function);
    bindings.push_back(kept);
    return kept;
}

std::shared_ptr<TracedValue> Reactions::hold(NativeContext& context, const Constant& function)
{
    auto value = std::make_shared<TracedValue>(context, function);
    held.push_back(value);
    return value;
}

ChangeHandler& Reactions::addHandler(NativeContext& context, const Constant& function)
{
    auto handler = std::make_unique<ChangeHandler>();
    handler->id = nextId++;
    handler->function.set(context, function);
    handlers.push_back(std::move(handler));
    return *handlers.back();
}

bool Reactions::removeHandler(std::uint64_t id)
{
    const auto found = std::find_if(
        handlers.begin(), handlers.end(), [id](const std::unique_ptr<ChangeHandler>& h) { return h->id == id; });
    if (found == handlers.end()) {
        return false;
    }

    // Out of the list first: its effect may be running (a handler that disconnects itself).
    std::unique_ptr<ChangeHandler> handler = std::move(*found);
    handlers.erase(found);
    return true;
}

bool Reactions::hasHandler(std::uint64_t id) const
{
    return std::any_of(
        handlers.begin(), handlers.end(), [id](const std::unique_ptr<ChangeHandler>& h) { return h->id == id; });
}

void Reactions::trace(core::common::Tracer& tracer) const
{
    for (const auto& binding : bindings) {
        if (const auto kept = binding.lock(); kept != nullptr) {
            tracer(*kept);
        }
    }

    for (const auto& handler : handlers) {
        tracer(handler->function);
        tracer(handler->subject);
        tracer(handler->last);
    }

    for (const auto& value : held) {
        tracer(*value);
    }

    for (const auto& behavior : behaviors) {
        tracer(behavior->function);
    }

    if (states) {
        states->trace(tracer);
    }

    for (const auto& property : overrides) {
        tracer(property->base);

        for (const auto& layer : property->layers) {
            if (const auto change = layer.lock(); change != nullptr) {
                change->trace(tracer);
            }
        }
    }
}

BehaviorSlot* Reactions::behaviorOf(const PropertyKey& key) const
{
    for (const auto& behavior : behaviors) {
        if (behavior->key == &key) {
            return behavior.get();
        }
    }

    return nullptr;
}

BehaviorSlot* Reactions::transitionOf(const PropertyKey& key, std::uint64_t framesEnded) const
{
    for (const auto& transition : transitions) {
        if (transition->key == &key && (transition->behavior->animating() || transition->transitionOf == framesEnded)) {
            return transition.get();
        }
    }

    return nullptr;
}

// The properties of the items.

Constant readProperty(UiModule& module, NativeContext& context, Item& item, const ScriptProperty& property)
{
    if (property.key == nullptr) {
        return property.get(context, item);
    }

    return module.graph().read(item, *property.key, [&] {
        // U15: a part of the node that the render thread animates: its value now (the item has the one of the start).
        if (const auto channels = item.channelAnimations(); !channels.empty()) {
            if (const auto channel = channelOf(*property.key)) {
                for (const ChannelAnimation& animation : channels) {
                    if (animation.channel == *channel) {
                        return module::real(animation.valueAt(module.animator().now()));
                    }
                }
            }
        }

        return property.get(context, item);
    });
}

Constant makeItemProperty(NativeContext& context,
                          const UiModule::Classes& classes,
                          const Constant& instance,
                          const ScriptProperty& property)
{
    auto data = std::make_shared<PropertyData>();
    data->instance.set(context, instance);
    data->property = &property;
    return context.makeInstance(*classes.property, std::move(data));
}

void addReactive(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    const auto t = Type::typeParameter("T", "T");

    // ui::Connection.
    auto& connection = ui.addClass("Connection");
    classes.connection = &connection;
    connection
        .property(
            "connected",
            BOOL,
            [](NativeContext&, Args args) {
                const auto& data = valueOf<ConnectionData>(args[0]);
                return boolean(data.connected && data.connected());
            },
            {},
            "The handler is still connected: not disconnected, and its signal or property still lives.")
        .method("disconnect", fn({}, NONE), [](NativeContext&, Args args) {
            auto& data = valueOf<ConnectionData>(args[0]);

            if (data.disconnect) {
                data.disconnect();
            }

            return none();
        });
    connection.document({},
                        "A handler connected to a `ui::Signal` or to the changes of a `ui::Property`: "
                        "`disconnect()` removes it. Dropping the connection keeps the handler.");
    connection.document("disconnect", "The handler will not run again (nothing when it is already gone).");

    // ui::Property<T>.
    auto& property = ui.addClass("Property");
    classes.property = &property;
    property.typeParameters({t});
    const auto handlerType = fn({t}, NONE);
    property.constructor({t, STRING},
                         [&property](NativeContext& context, Args args) {
                             auto data = std::make_shared<PropertyData>();
                             data->value.set(context, args[0]);
                             data->name = std::string(asString(args[1]));
                             return context.makeInstance(property, std::move(data));
                         },
                         {"value", {"name", Variant(RawString())}});
    const auto get = [&module](NativeContext& context, Args args) {
        return readTarget(module, context, targetOf(module, valueOf<PropertyData>(args[0])));
    };
    const auto set = [&module](NativeContext& context, Args args) {
        PropertyData& data = valueOf<PropertyData>(args[0]);

        if (data.property == nullptr) {
            // U31: a value of the application, which a rebuild by the hot reload keeps.
            data.written = data.written || module.recordingWrites();
            setOwn(context, data, args[1], &module);
            return none();
        }

        if (!data.property->set) {
            readOnly(*data.property, "be written");
        }

        Item& item = *UiModule::itemOf(data.instance.get());

        if (data.property->key != nullptr) {
            item.propertyWritten(*data.property->key);

            // U15: a property with a behavior is animated to the value.
            if (const ScriptItem* script = scriptOf(item);
                script != nullptr && behaviorWrite(module, script->reactions, *data.property->key, args[1])) {
                return none();
            }
        }

        data.property->set(context, item, args[1]);
        return none();
    };
    property.method("get", fn({}, t), get)
        .method("set", fn({t}, NONE), set, {"value"})
        .property("value", t, get, set, "The value: `p.value` is `p.get()`, `p.value = v` is `p.set(v)`.")
        .property(
            "name",
            STRING,
            [](NativeContext& context, Args args) {
                const PropertyData& data = valueOf<PropertyData>(args[0]);
                return context.makeString(RawString(data.property != nullptr ? data.property->name : data.name));
            },
            {},
            "Its name in the messages (a binding loop): the one given, or the property of the item.")
        .property(
            "bound",
            BOOL,
            [&module](NativeContext&, Args args) {
                const Target target = targetOf(module, valueOf<PropertyData>(args[0]));
                return boolean(target.key != nullptr && module.graph().hasBinding(*target.owner, *target.key));
            },
            {},
            "It has a binding (a write by the program breaks it).")
        .method("bind",
                fn({fn({}, t)}, NONE),
                [&module](NativeContext& context, Args args) {
                    bindFunction(module, context, propertyTarget(module, valueOf<PropertyData>(args[0])), args[1], {});
                    return none();
                },
                {"function"})
        .method("unbind",
                fn({}, NONE),
                [&module](NativeContext&, Args args) {
                    const Target target = targetOf(module, valueOf<PropertyData>(args[0]));

                    if (target.key != nullptr) {
                        module.graph().unbind(*target.owner, *target.key);
                    }

                    return none();
                })
        .method("onChanged",
                fn({handlerType}, connection.type()),
                [&module, &classes](NativeContext& context, Args args) {
                    PropertyData& data = valueOf<PropertyData>(args[0]);
                    const Target target = targetOf(module, data);

                    if (target.key == nullptr) {
                        readOnly(*data.property, "be observed (its own properties can)");
                    }

                    const std::uint64_t id = connectTo(module, context, target, args[1]);
                    ConnectionData connected;

                    if (target.item != nullptr) {
                        std::weak_ptr<Item> item = target.item->shared_from_this();
                        const auto reactions = [item]() -> Reactions* {
                            const auto held = item.lock();
                            ScriptItem* script = held != nullptr ? scriptOf(*held) : nullptr;
                            return script != nullptr ? &script->reactions : nullptr;
                        };
                        connected.connected = [reactions, id] {
                            Reactions* r = reactions();
                            return r != nullptr && r->hasHandler(id);
                        };
                        connected.disconnect = [reactions, id] {
                            if (Reactions* r = reactions(); r != nullptr) {
                                r->removeHandler(id);
                            }
                        };
                    }
                    else {
                        std::weak_ptr<PropertyData> owner = data.shared_from_this();
                        connected.connected = [owner, id] {
                            const auto held = owner.lock();
                            return held != nullptr && held->reactions.hasHandler(id);
                        };
                        connected.disconnect = [owner, id] {
                            if (const auto held = owner.lock(); held != nullptr) {
                                held->reactions.removeHandler(id);
                            }
                        };
                    }

                    return makeConnection(context, classes, std::move(connected));
                },
                {"handler"});
    property.trace([](const void* data, core::common::Tracer& tracer) {
        const auto& self = *static_cast<const PropertyData*>(data);
        tracer(self.value);
        tracer(self.instance);
        self.reactions.trace(tracer);
    });
    property.document({},
                      "A value that bindings and handlers follow: `ui::Property(0)`, or a property of an item "
                      "(`label.properties.width`). Reading it in the function of a binding makes the binding depend "
                      "on it; writing it updates what depends on it (before the next frame, or when read).");
    property.document("init", "A property of the script with its value and, for the messages, a name.");
    property.document("get", "The value, up to date (a binding waiting is evaluated first).");
    property.document("set", "Writes the value; its binding, if any, breaks (as in QML).");
    property.document("bind",
                      "From now on the value is the result of the function, evaluated again when a property it read "
                      "changes (its dependencies are found at each evaluation). Replaces the binding it had.");
    property.document("unbind", "The binding goes; the value stays.");
    property.document("onChanged",
                      "Calls the handler with the new value after each change (when the handler or the frame that "
                      "made it ends); returns its `ui::Connection`. The handler goes with the property.");

    // ui::Signal<T>.
    auto& signal = ui.addClass("Signal");
    classes.signal = &signal;
    signal.typeParameters({t});
    signal.constructor({}, [&signal](NativeContext& context, Args) {
        return context.makeInstance(signal, std::make_shared<SignalData>());
    });
    signal
        .method("connect",
                fn({handlerType, optional(classes.item->type())}, connection.type()),
                [&module, &classes](NativeContext& context, Args args) {
                    auto& data = valueOf<SignalData>(args[0]);
                    data.removeGone();
                    SignalData::Slot slot;
                    slot.id = data.nextId++;

                    if (Item* owner = isNone(args[2]) ? nullptr : UiModule::itemOf(args[2]); owner != nullptr) {
                        slot.held = scriptOf(module, *owner).reactions.hold(context, args[1]);
                        slot.owned = true;
                    }
                    else {
                        slot.function.set(context, args[1]);
                    }

                    const std::uint64_t id = slot.id;
                    data.slots.push_back(std::move(slot));
                    std::weak_ptr<SignalData> weak = data.shared_from_this();
                    const auto find = [weak, id]() -> std::pair<std::shared_ptr<SignalData>, std::size_t> {
                        auto held = weak.lock();

                        if (held == nullptr) {
                            return {nullptr, 0};
                        }

                        for (std::size_t index = 0; index < held->slots.size(); ++index) {
                            if (held->slots[index].id == id) {
                                return {held, index};
                            }
                        }

                        return {nullptr, 0};
                    };
                    ConnectionData connected;
                    connected.connected = [find] {
                        const auto [held, index] = find();
                        return held != nullptr && !isNone(held->functionOf(held->slots[index]));
                    };
                    connected.disconnect = [find] {
                        const auto [held, index] = find();

                        if (held != nullptr) {
                            held->slots.erase(held->slots.begin() + std::ptrdiff_t(index));
                        }
                    };
                    return makeConnection(context, classes, std::move(connected));
                },
                {"handler", {"owner", Variant()}})
        .method("emit",
                fn({t}, NONE),
                [&module](NativeContext&, Args args) {
                    auto& data = valueOf<SignalData>(args[0]);
                    // Keeps the signal while its handlers run (one may drop it).
                    const auto keep = data.shared_from_this();
                    std::vector<std::uint64_t> ids;
                    ids.reserve(data.slots.size());

                    for (const auto& slot : data.slots) {
                        ids.push_back(slot.id);
                    }

                    // Alive while the handlers run: the arguments of the call stay on the stack of the VM.
                    const Constant value = args[1];
                    module.graph().batch([&] {
                        for (const std::uint64_t id : ids) {
                            // A handler disconnected by one before it does not run.
                            const auto found = std::find_if(
                                data.slots.begin(), data.slots.end(), [id](const auto& slot) { return slot.id == id; });
                            if (found == data.slots.end()) {
                                continue;
                            }

                            const Constant function = data.functionOf(*found);

                            if (!isNone(function)) {
                                module.callConstant(function, std::span<const Constant>(&value, 1));
                            }
                        }
                    });
                    data.removeGone();
                    return none();
                },
                {"value"})
        .method("disconnectAll", fn({}, NONE), [](NativeContext&, Args args) {
            valueOf<SignalData>(args[0]).slots.clear();
            return none();
        });
    signal.property(
        "connections",
        INT,
        [](NativeContext&, Args args) {
            const auto& data = valueOf<SignalData>(args[0]);
            return integer(std::int64_t(std::count_if(data.slots.begin(), data.slots.end(), [&data](const auto& slot) {
                return !isNone(data.functionOf(slot));
            })));
        },
        {},
        "The handlers connected.");
    signal.trace([](const void* data, core::common::Tracer& tracer) {
        for (const auto& slot : static_cast<const SignalData*>(data)->slots) {
            if (!slot.owned) {
                tracer(slot.function);
            }
        }
    });
    signal.document({},
                    "A signal of the script: `connect()` a handler, `emit()` a value to call them in order. Several "
                    "values are a tuple (`ui::Signal<(int, string)>`, the handler `(p) => ... p.0 ... p.1`); none for "
                    "a signal without values (`ui::Signal<none>`, `emit(none)`).");
    signal.document("connect",
                    "Calls the handler at each `emit()`; returns its `ui::Connection`. With an owner item the handler "
                    "goes with the item (it is held by the item, not by the signal).");
    signal.document("emit",
                    "Calls the handlers, in the order they were connected, with the value; a runtime error of one is "
                    "reported and the others run.");
    signal.document("disconnectAll", "No handler is connected any more.");
}

// PropertiesView: the classes of `item.properties` are made with the item classes (module/items.cpp).
NativeClass& addPropertiesView(NativeModule& ui,
                               const std::string& name,
                               const NativeClass* base,
                               const std::string& itemName)
{
    auto& view = ui.addClass(name);

    if (base != nullptr) {
        // Traced by its base.
        view.base(*base);
    }
    else {
        view.trace([](const void* data, core::common::Tracer& tracer) {
            tracer(static_cast<const PropertiesView*>(data)->instance);
        });
    }

    view.document({},
                  "The properties of a `" + itemName +
                      "` as `ui::Property` values (`item.properties`), to bind them and follow their changes.");
    return view;
}

Constant viewInstanceOf(const Constant& view)
{
    return valueOf<PropertiesView>(view).instance.get();
}

Constant makePropertiesView(NativeContext& context, const NativeClass& view, const Constant& instance)
{
    auto data = std::make_shared<PropertiesView>();
    data->instance.set(context, instance);
    return context.makeInstance(view, std::move(data));
}

} // namespace ikizama::gui::module
