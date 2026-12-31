#include <ikizama/tests/global/componentsmodule.h>

#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/hostreference.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/core/vm/virtualmachine.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace ::ikizama::core::common;

namespace {

using Args = std::span<const Constant>;

const Type NONE{VariableType::None};
const Type BOOL{VariableType::Bool};
const Type INT{VariableType::Int};
const Type REAL{VariableType::Real};
const Type STRING{VariableType::String};

Constant none()
{
    return createConstant();
}

std::string textOf(const Constant& value)
{
    return *value.p.data.as.ikiObject->toRawStringPtr();
}

const std::vector<Constant>& itemsOf(const Constant& value)
{
    return static_cast<const ListObject*>(value.p.data.as.ikiObject)->items();
}

bool isNone(const Constant& value)
{
    return value.p.data.type == ConstantType::IkiNone;
}

Constant call(NativeContext& context, const Constant& function, std::vector<Constant> arguments)
{
    return dynamic_cast<::ikizama::core::vm::VirtualMachine&>(context).call(function, arguments);
}

struct Object;

// The children of an item: an item, or the objects of a repeater or of a condition.
struct Group
{
    Group() = default;
    Group(const Group&) = delete;
    Group& operator=(const Group&) = delete;

    TracedValue source;
    // The list whose objects are being made.
    TracedValue current;
    std::vector<std::unique_ptr<TracedValue>> makers;
    bool condition = false;
    std::vector<std::unique_ptr<TracedValue>> children;
    std::vector<std::unique_ptr<Group>> groups;
    // U23: the rows of a view: the index and the element of each one (values of the class Property), kept while the
    // children are.
    bool view = false;
    struct Row
    {
        TracedValue index;
        TracedValue element;
        std::unique_ptr<Group> objects;
    };
    std::vector<std::unique_ptr<Row>> rows;

    void trace(Tracer& tracer) const
    {
        for (const auto& row : rows) {
            tracer(row->index);
            tracer(row->element);
            row->objects->trace(tracer);
        }

        tracer(source);
        tracer(current);

        for (const auto& list : {&makers, &children}) {
            for (const auto& value : *list) {
                tracer(*value);
            }
        }

        for (const auto& group : groups) {
            group->trace(tracer);
        }
    }
};

// An item, a window, a property or a signal: its values by name, each one with its binding.
struct Object : std::enable_shared_from_this<Object>
{
    std::string type;
    std::map<std::string, TracedValue> values;
    std::map<std::string, TracedValue> bindings;
    std::vector<std::unique_ptr<TracedValue>> handlers;
    // The handlers of the changes: the property, the last value.
    struct Change
    {
        std::string name;
        TracedValue handler;
        TracedValue last;
    };
    std::vector<std::unique_ptr<Change>> changes;
    // Items: an empty group is a child that is an item.
    Group tree;

    void trace(Tracer& tracer) const
    {
        for (const auto& [name, value] : values) {
            tracer(value);
        }

        for (const auto& [name, function] : bindings) {
            tracer(function);
        }

        for (const auto& handler : handlers) {
            tracer(*handler);
        }

        for (const auto& change : changes) {
            tracer(change->handler);
            tracer(change->last);
        }

        tree.trace(tracer);
    }
};

// The view of an item (`item.box.margin`).
struct View
{
    TracedValue item;
};

// What the tests observe, and the objects of the repeaters being made.
struct State
{
    std::vector<std::weak_ptr<Object>> objects;
    std::string bindings;
    std::vector<std::pair<const Object*, Group*>> making;
    // The `onCompleted` handlers that wait (pinned).
    std::vector<Constant> completed;
    // U23: the class of the properties, for the rows of the views.
    const NativeClass* property = nullptr;
};

State& state()
{
    thread_local State instance;
    return instance;
}

Object& objectOf(const Constant& value)
{
    return *hostData<Object>(value);
}

// An object of the host in a value: an item, a property, or the item of a view.
std::pair<Object*, std::string> targetOf(const Constant& object, const Constant& name)
{
    const auto* instance = hostInstanceOf(object);

    if (instance->klass()->name() == "Box") {
        return {&objectOf(static_cast<View*>(instance->data().get())->item.get()), "box." + textOf(name)};
    }

    return {&objectOf(object), textOf(name).empty() ? "value" : textOf(name)};
}

Constant read(NativeContext& context, Object& object, const std::string& name)
{
    if (const auto binding = object.bindings.find(name); binding != object.bindings.end()) {
        return call(context, binding->second.get(), {});
    }

    return object.values[name].get();
}

void write(NativeContext& context, Object& object, const std::string& name, const Constant& value)
{
    object.bindings.erase(name);
    object.values[name].set(context, value);
}

Constant string(NativeContext& context, const std::string& text)
{
    return context.makeString(text);
}

// U23: the elements of a list or of a model (whose items are a value of its instance).
std::vector<Constant> elementsOf(const Constant& value)
{
    return itemsOf(hostInstanceOf(value) ? objectOf(value).values["items"].get() : value);
}

// U23: a row of a view for each element: those there are are given to the elements in order, the others made.
void show(NativeContext& context, const Constant& parent, Group& group)
{
    group.current.set(context, call(context, group.source.get(), {}));
    const auto elements = elementsOf(group.current.get());
    group.rows.resize(std::min(group.rows.size(), elements.size()));

    for (std::size_t index = 0; index < elements.size(); ++index) {
        GarbageObjectsListType unused;
        const auto number = createConstant(static_cast<ikiint64_t>(index), unused);

        if (index < group.rows.size()) {
            objectOf(group.rows[index]->index.get()).values["value"].set(context, number);
            objectOf(group.rows[index]->element.get()).values["value"].set(context, elements[index]);
            continue;
        }

        group.rows.push_back(std::make_unique<Group::Row>());
        auto& row = *group.rows.back();
        row.objects = std::make_unique<Group>();

        for (const auto& [holder, value] : {std::pair{&row.index, number}, {&row.element, elements[index]}}) {
            auto object = std::make_shared<Object>();
            object->type = "Property";
            holder->set(context, context.makeInstance(*state().property, object));
            object->values["value"].set(context, value);
        }

        state().making.emplace_back(&objectOf(parent), row.objects.get());
        call(context, group.makers.front()->get(), {row.index.get(), row.element.get()});
        state().making.pop_back();
    }
}

// The objects of a repeater or of a condition, made again.
void make(NativeContext& context, const Constant& parent, Group& group)
{
    group.children.clear();
    group.groups.clear();
    const auto run = [&](const TracedValue& maker, std::vector<Constant> arguments) {
        state().making.emplace_back(&objectOf(parent), &group);
        call(context, maker.get(), std::move(arguments));
        state().making.pop_back();
    };
    group.current.set(context, call(context, group.source.get(), {}));

    if (group.condition) {
        const auto branch = static_cast<std::size_t>(group.current.get().p.data.as.ikiInt64);

        if (branch < group.makers.size()) {
            run(*group.makers[branch], {});
        }

        return;
    }

    const auto elements = elementsOf(group.current.get());

    for (std::size_t index = 0; index < elements.size(); ++index) {
        GarbageObjectsListType unused;
        run(*group.makers.front(), {createConstant(static_cast<ikiint64_t>(index), unused), elements[index]});
    }
}

std::string describe(NativeContext& context, const Constant& value);

// The children of a group: in the order they were added (a group takes the place of a child that is none).
void describeGroup(NativeContext& context, const Constant& parent, Group& group, std::string& text)
{
    std::size_t next = 0;

    for (std::size_t index = 0; index < group.children.size(); ++index) {
        if (isNone(group.children[index]->get())) {
            auto& inner = *group.groups[next++];

            if (inner.view) {
                show(context, parent, inner);

                for (const auto& row : inner.rows) {
                    describeGroup(context, parent, *row->objects, text);
                }

                continue;
            }

            make(context, parent, inner);
            describeGroup(context, parent, inner, text);
            continue;
        }

        text += (text.empty() ? "" : ", ") + describe(context, group.children[index]->get());
    }
}

std::string describe(NativeContext& context, const Constant& value)
{
    auto& object = objectOf(value);
    std::string text = object.type;

    if (const auto name = object.values.find("$name"); name != object.values.end()) {
        text += " #" + textOf(name->second.get());
    }

    for (const char* shown : {"label", "text"}) {
        if (object.values.contains(shown) || object.bindings.contains(shown)) {
            text += " \"" + textOf(read(context, object, shown)) + "\"";
        }
    }

    std::string children;
    describeGroup(context, value, object.tree, children);
    return text + (children.empty() ? "" : " [" + children + "]");
}

void addObject(Group& group, NativeContext& context, const Constant& child)
{
    group.children.push_back(std::make_unique<TracedValue>(context, child));
}

Group& groupFor(const Constant& parent)
{
    auto& making = state().making;
    return !making.empty() && making.back().first == &objectOf(parent) ? *making.back().second : objectOf(parent).tree;
}

void addTo(NativeModule& ui)
{
    const auto t = Type::typeParameter("T", "T");
    const auto v = Type::typeParameter("V", "V");
    const auto trace = [](const void* data, Tracer& tracer) {
        static_cast<const Object*>(data)->trace(tracer);
    };
    const auto made = [](NativeContext& context, const NativeClass& klass, const char* type) {
        auto object = std::make_shared<Object>();
        object->type = type;
        state().objects.push_back(object);
        return context.makeInstance(klass, object);
    };

    auto& color = ui.addClass("Color");
    color.constructor({STRING},
                      [&color](NativeContext& context, Args args) {
                          auto data = std::make_shared<std::string>(textOf(args[0]));
                          return context.makeInstance(color, data);
                      },
                      {"name"});
    color.method("toString", Type::function({}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(*hostData<std::string>(args[0]));
    });
    color.implements(TypeConstraint::Printable);
    ui.add("gray", Type::function({INT}, color.type()), [&color](NativeContext& context, Args args) {
        return context.makeInstance(color,
                                    std::make_shared<std::string>("gray" + std::to_string(args[0].p.data.as.ikiInt64)));
    });
    // U15: the motions of the behaviors: `ui::Ease(150)`, its text.
    auto& motion = ui.addClass("Motion");
    motion.method("toString", Type::function({}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(*hostData<std::string>(args[0]));
    });
    motion.implements(TypeConstraint::Printable);
    auto& ease = ui.addClass("Ease");
    ease.base(motion);
    ease.constructor({INT},
                     [&ease](NativeContext& context, Args args) {
                         return context.makeInstance(
                             ease, std::make_shared<std::string>("ease" + std::to_string(args[0].p.data.as.ikiInt64)));
                     },
                     {"duration"});
    ui.pure();

    auto& property = ui.addClass("Property");
    property.typeParameters({t});
    property.constructor({t, STRING},
                         [made, &property](NativeContext& context, Args args) {
                             const auto instance = made(context, property, "Property");
                             objectOf(instance).values["value"].set(context, args[0]);
                             return instance;
                         },
                         {"value", {"name", Variant(RawString())}});
    property.property(
        "value",
        t,
        [](NativeContext& context, Args args) { return read(context, objectOf(args[0]), "value"); },
        [](NativeContext& context, Args args) {
            write(context, objectOf(args[0]), "value", args[1]);
            return args[1];
        });
    property.tracking("value", PropertyTracking::Followed);
    property.trace(trace);
    state().property = &property;

    // U23: a model, and one that a program fills.
    auto& model = ui.addClass("Model");
    model.typeParameters({t});
    model.property(
        "items", Type::list(t), [](NativeContext&, Args args) { return objectOf(args[0]).values["items"].get(); });
    model.trace(trace);
    auto& items = ui.addClass("Items");
    items.typeParameters({t});
    items.base(model, {t});
    items.constructor({Type::list(t)}, [made, &items](NativeContext& context, Args args) {
        const auto instance = made(context, items, "Items");
        objectOf(instance).values["items"].set(context, args[0]);
        return instance;
    });

    auto& signal = ui.addClass("Signal");
    signal.typeParameters({t});
    signal.constructor({}, [made, &signal](NativeContext& context, Args) { return made(context, signal, "Signal"); });
    const auto handlerType = Type::function({t}, NONE);
    signal.method("connect", Type::function({handlerType}, NONE), [](NativeContext& context, Args args) {
        objectOf(args[0]).handlers.push_back(std::make_unique<TracedValue>(context, args[1]));
        return none();
    });
    signal.method("emit", Type::function({t}, NONE), [](NativeContext& context, Args args) {
        for (const auto& handler : objectOf(args[0]).handlers) {
            call(context, handler->get(), {args[1]});
        }

        return none();
    });
    signal.trace(trace);

    auto& line = ui.addClass("Line");
    auto& item = ui.addClass("Item");
    auto& box = ui.addClass("Box");
    const auto add = [](NativeClass& klass, const char* name, const Type& type, const Variant& initial) {
        klass.property(
            name,
            type,
            [name, initial](NativeContext& context, Args args) {
                auto& object = objectOf(args[0]);

                if (!object.values.contains(name) && !object.bindings.contains(name)) {
                    const auto* text = std::get_if<RawString>(&static_cast<const Variant::variant&>(initial));
                    GarbageObjectsListType unused;
                    return text ? context.makeString(*text) : initial.toConstant(unused);
                }

                return read(context, object, name);
            },
            [name](NativeContext& context, Args args) {
                write(context, objectOf(args[0]), name, args[1]);
                return args[1];
            });
        klass.tracking(name, PropertyTracking::Followed);
    };
    box.property(
        "margin",
        REAL,
        [](NativeContext& context, Args args) {
            return read(context, objectOf(hostData<View>(args[0])->item.get()), "box.margin");
        },
        [](NativeContext& context, Args args) {
            write(context, objectOf(hostData<View>(args[0])->item.get()), "box.margin", args[1]);
            return args[1];
        });
    box.trace([](const void* data, Tracer& tracer) { tracer(static_cast<const View*>(data)->item); });
    add(item, "label", STRING, Variant(RawString()));
    add(item, "width", REAL, Variant(ikireal64_t{0}));
    add(item, "visible", BOOL, Variant(ikibool_t{true}));
    add(item, "color", Type::unionOf({color.type(), NONE}), Variant());
    // U16: the class has states.
    add(item, "state", STRING, Variant(RawString()));
    add(item, "after", Type::unionOf({line.type(), item.type(), NONE}), Variant());
    item.property(
            "edge",
            line.type(),
            [&line](NativeContext& context, Args) { return context.makeInstance(line, std::make_shared<int>(0)); })
        .tracking("edge", PropertyTracking::Constant);
    item.property("depth", INT, [](NativeContext&, Args) {
        GarbageObjectsListType unused;
        return createConstant(static_cast<ikiint64_t>(1), unused);
    });
    item.property("box", box.type(), [&box](NativeContext& context, Args args) {
        auto view = std::make_shared<View>();
        view->item.set(context, args[0]);
        return context.makeInstance(box, view);
    });
    item.constructor({}, [made, &item](NativeContext& context, Args) { return made(context, item, "Item"); });
    item.method("describe", Type::function({}, STRING), [](NativeContext& context, Args args) {
        return string(context, describe(context, args[0]));
    });
    item.children("ui::Item");
    item.trace(trace);
    // U35: for the panel of the properties.
    item.metadata("width", PropertyMetadata{"Geometry", Variant(ikireal64_t{0}), 0.0, std::nullopt, 1.0, {}});
    item.metadata("color",
                  PropertyMetadata{"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"});

    auto& text = ui.addClass("Text");
    text.base(item);
    add(text, "text", STRING, Variant(RawString()));
    text.constructor({}, [made, &text](NativeContext& context, Args) { return made(context, text, "Text"); });

    auto& area = ui.addClass("Area");
    area.base(item);
    area.constructor({}, [made, &area](NativeContext& context, Args) { return made(context, area, "Area"); });
    area.method("onClicked",
                Type::function({Type::function({INT, STRING}, NONE)}, NONE),
                [](NativeContext& context, Args args) {
                    objectOf(args[0]).handlers.push_back(std::make_unique<TracedValue>(context, args[1]));
                    return none();
                });
    area.method("click", Type::function({INT, STRING}, NONE), [](NativeContext& context, Args args) {
        for (const auto& handler : objectOf(args[0]).handlers) {
            call(context, handler->get(), {args[1], args[2]});
        }

        return none();
    });

    // U23: an item that keeps the objects of its `for`.
    auto& view = ui.addClass("View");
    view.base(item);
    view.constructor({}, [made, &view](NativeContext& context, Args) { return made(context, view, "View"); });

    // An item that cannot be made without arguments.
    auto& fixed = ui.addClass("Fixed");
    fixed.base(item);
    fixed.constructor({INT}, [made, &fixed](NativeContext& context, Args) { return made(context, fixed, "Fixed"); });

    // Not an item: its objects go into its content.
    auto& window = ui.addClass("Window");
    add(window, "title", STRING, Variant(RawString()));
    window.constructor({}, [made, &window, &item](NativeContext& context, Args) {
        const auto instance = made(context, window, "Window");
        const auto content = made(context, item, "Content");
        objectOf(instance).values["content"].set(context, content);
        return instance;
    });
    window
        .property(
            "content", item.type(), [](NativeContext&, Args args) { return objectOf(args[0]).values["content"].get(); })
        .tracking("content", PropertyTracking::Constant)
        .container("content");
    window.trace(trace);

    // U15: an animation is an object of a tree (kept by the item around it), a sequence takes animations.
    auto& animation = ui.addClass("Animation");
    add(animation, "to", REAL, Variant(ikireal64_t{0}));
    add(animation, "running", BOOL, Variant(ikibool_t{false}));
    add(animation, "target", Type::unionOf({property.type().withTypeArguments({REAL}), NONE}), Variant());
    animation.constructor(
        {}, [made, &animation](NativeContext& context, Args) { return made(context, animation, "Animation"); });
    animation.trace(trace);
    auto& sequence = ui.addClass("Sequence");
    sequence.base(animation);
    sequence.children("ui::Animation");
    sequence.constructor(
        {}, [made, &sequence](NativeContext& context, Args) { return made(context, sequence, "Sequence"); });

    // U35: the attributes of the tools, as those of the real module.
    using Kind = NativeAttribute::Parameter::Kind;
    ui.attribute({"metadata",
                  "How the tools show the property.",
                  unsigned(AttributeTarget::Field),
                  {{"group", Kind::String, true, false},
                   {"editor", Kind::String, false, false},
                   {"minimum", Kind::Real, false, false},
                   {"maximum", Kind::Real, false, false},
                   {"step", Kind::Real, false, false}}});
    ui.attribute({"palette",
                  "How the visual editor shows the component.",
                  unsigned(AttributeTarget::Class),
                  {{"category", Kind::String, true, true}, {"icon", Kind::String, false, false}}});
    ui.components(
        {"Item", "Property", "Signal", "Motion", {"Color"}, {"Animation"}, "View", "Model", "metadata", "palette"});

    const auto generic = [](std::vector<Type> parameters, std::vector<Type> types) {
        return Type::genericFunction(std::move(parameters), std::move(types), NONE);
    };
    ui.add("$object", generic({t}, {t, STRING, STRING}), [](NativeContext& context, Args args) {
        if (!textOf(args[1]).empty()) {
            objectOf(args[0]).values["$name"].set(context, args[1]);
        }

        return none();
    });
    ui.add("$bind",
           generic({t, v}, {t, STRING, Type::function({}, v), Type::unionOf({Type::list(t), NONE})}),
           [](NativeContext& context, Args args) {
               const auto [object, name] = targetOf(args[0], args[1]);
               object->bindings[name].set(context, args[2]);
               std::string dependencies;

               if (isNone(args[3])) {
                   dependencies = "?";
               }
               else {
                   const auto& given = itemsOf(args[3]);

                   for (std::size_t i = 0; i + 1 < given.size(); i += 2) {
                       dependencies += (i > 0 ? "," : "") + targetOf(given[i], given[i + 1]).second;
                   }
               }

               state().bindings += (state().bindings.empty() ? "" : " ") + name + "(" + dependencies + ")";
               return none();
           });
    ui.add(
        "$onChanged", generic({t, v}, {t, STRING, Type::function({v}, NONE)}), [](NativeContext& context, Args args) {
            const auto [object, name] = targetOf(args[0], args[1]);
            auto change = std::make_unique<Object::Change>();
            change->name = name;
            change->handler.set(context, args[2]);
            object->changes.push_back(std::move(change));
            auto& last = object->changes.back()->last;
            last.set(context, read(context, *object, name));
            return none();
        });
    ui.add("$completed", Type::function({Type::function({}, NONE)}, NONE), [](NativeContext& context, Args args) {
        dynamic_cast<::ikizama::core::vm::VirtualMachine&>(context).pin(args[0].p.data.as.ikiObject);
        state().completed.push_back(args[0]);
        return none();
    });
    ui.add("$mark", Type::function({}, INT), [](NativeContext&, Args) {
        GarbageObjectsListType unused;
        return createConstant(static_cast<ikiint64_t>(state().completed.size()), unused);
    });
    ui.add("$complete", Type::genericFunction({t}, {INT, t}, t), [](NativeContext& context, Args args) {
        auto& completed = state().completed;
        const auto mark = completed.begin() + static_cast<std::ptrdiff_t>(args[0].p.data.as.ikiInt64);
        const std::vector<Constant> handlers(mark, completed.end());
        completed.erase(mark, completed.end());

        for (const auto& handler : handlers) {
            call(context, handler, {});
            dynamic_cast<::ikizama::core::vm::VirtualMachine&>(context).unpin(handler.p.data.as.ikiObject);
        }

        return args[1];
    });
    // U21: the value of a property `#[input]` written by its component (shown: the tests see which writes are).
    ui.add("$input",
           Type::genericFunction({v}, {property.type().withTypeArguments({v}), v}, v),
           [](NativeContext& context, Args args) {
               auto& object = objectOf(args[0]);
               const bool bound = object.bindings.contains("value");
               context.out() << "input" << (bound ? " (bound)" : "") << "\n";

               if (!bound) {
                   object.values["value"].set(context, args[1]);
               }

               return args[1];
           });
    ui.add("$touched", generic({t}, {t}), [](NativeContext&, Args) { return none(); });
    const auto u = Type::typeParameter("U", "U");
    ui.add("$add", generic({u, t}, {u, t}), [](NativeContext& context, Args args) {
        const auto* child = hostInstanceOf(args[1]);

        if (child && child->klass()->isOrDerivesFrom("ui::Item")) {
            addObject(groupFor(args[0]), context, args[1]);
        }

        // U15: an animation, kept by the item or the sequence around it.
        else if (child && child->klass()->isOrDerivesFrom("ui::Animation")) {
            objectOf(args[0]).handlers.push_back(std::make_unique<TracedValue>(context, args[1]));
            state().bindings += (state().bindings.empty() ? "" : " ") + std::string("add ") +
                                std::string(child->klass()->name()) + " to " + objectOf(args[0]).type;
        }
        return none();
    });
    // U15: `behavior name: motion;`: the motion and what it depends on, as `$bind`.
    ui.add(
        "$behavior",
        Type::genericFunction(
            {t},
            {t, STRING, Type::function({}, Type::unionOf({motion.type(), NONE})), Type::unionOf({Type::list(t), NONE})},
            NONE),
        [](NativeContext& context, Args args) {
            const auto [object, name] = targetOf(args[0], args[1]);
            std::string dependencies;

            if (isNone(args[3])) {
                dependencies = "?";
            }
            else {
                const auto& given = itemsOf(args[3]);

                for (std::size_t i = 0; i + 1 < given.size(); i += 2) {
                    dependencies += (i > 0 ? "," : "") + targetOf(given[i], given[i + 1]).second;
                }
            }

            const auto value = call(context, args[2], {});
            const auto text = isNone(value) ? std::string("none") : *hostData<std::string>(value);
            state().bindings += (state().bindings.empty() ? "" : " ") + std::string("behavior ") + name + "=" + text +
                                "(" + dependencies + ")";
            return none();
        });
    // U16: the states and the transitions, as text (`ui::bindings()`): the values are given at once, the conditions and the
    // motions computed.
    const auto note = [](const std::string& text) {
        state().bindings += (state().bindings.empty() ? "" : " ") + text;
    };
    const auto u16 = Type::typeParameter("U", "U");
    ui.add("$states",
           generic({t}, {t, Type::list(STRING), Type::list(Type::unionOf({Type::function({}, BOOL), NONE}))}),
           [note](NativeContext& context, Args args) {
               const auto& names = itemsOf(args[1]);
               const auto& conditions = itemsOf(args[2]);
               std::string text;

               for (std::size_t i = 0; i < names.size(); ++i) {
                   text += (i > 0 ? "," : "") + textOf(names[i]);

                   if (!isNone(conditions[i])) {
                       text += call(context, conditions[i], {}).p.data.as.ikiBool ? "=true" : "=false";
                   }
               }

               note("states " + objectOf(args[0]).type + "(" + text + ")");
               return none();
           });
    ui.add("$change",
           generic({t, u16, v}, {t, INT, u16, STRING, Type::function({}, v), Type::unionOf({Type::list(u16), NONE})}),
           [note](NativeContext& context, Args args) {
               const auto [object, name] = targetOf(args[2], args[3]);
               std::string dependencies = isNone(args[5]) ? "?" : "";

               if (!isNone(args[5])) {
                   const auto& given = itemsOf(args[5]);

                   for (std::size_t i = 0; i + 1 < given.size(); i += 2) {
                       dependencies += (i > 0 ? "," : "") + targetOf(given[i], given[i + 1]).second;
                   }
               }

               note(std::to_string(args[1].p.data.as.ikiInt64) + ":" + object->type + "." + name + "=" +
                    Variant::fromConstant(call(context, args[4], {})).toString() + "(" + dependencies + ")");
               return none();
           });
    ui.add("$transitions", generic({t}, {t, Type::list(STRING)}), [note](NativeContext&, Args args) {
        const auto& names = itemsOf(args[1]);
        std::string text;

        for (std::size_t i = 0; i + 1 < names.size(); i += 2) {
            text += (i > 0 ? "," : "") + textOf(names[i]) + "->" + textOf(names[i + 1]);
        }

        note("transitions " + objectOf(args[0]).type + "(" + text + ")");
        return none();
    });
    ui.add("$animate",
           generic({t, u16}, {t, INT, u16, STRING, Type::function({}, Type::unionOf({motion.type(), NONE}))}),
           [note](NativeContext& context, Args args) {
               const auto [object, name] = targetOf(args[2], args[3]);
               const auto value = call(context, args[4], {});
               note(std::to_string(args[1].p.data.as.ikiInt64) + ":" + object->type + "." + name + "=" +
                    (isNone(value) ? std::string("none") : *hostData<std::string>(value)));
               return none();
           });
    const auto addGroup = [](NativeContext& context, const Constant& parent, std::unique_ptr<Group> group) {
        auto& into = groupFor(parent);
        addObject(into, context, none());
        into.groups.push_back(std::move(group));
    };
    ui.add("$repeat",
           generic({t}, {item.type(), Type::function({}, Type::list(t)), Type::function({INT, t}, NONE), BOOL}),
           [addGroup](NativeContext& context, Args args) {
               auto group = std::make_unique<Group>();
               group->source.set(context, args[1]);
               group->makers.push_back(std::make_unique<TracedValue>(context, args[2]));
               addGroup(context, args[0], std::move(group));
               return none();
           });
    ui.add("$view",
           generic({t, v},
                   {item.type(),
                    Type::function({}, v),
                    Type::function({property.type().withTypeArguments({INT}), property.type()}, NONE),
                    BOOL}),
           [addGroup](NativeContext& context, Args args) {
               auto group = std::make_unique<Group>();
               group->view = true;
               group->source.set(context, args[1]);
               group->makers.push_back(std::make_unique<TracedValue>(context, args[2]));
               addGroup(context, args[0], std::move(group));
               return none();
           });
    ui.add("$select",
           Type::function({item.type(), Type::function({}, INT), Type::list(Type::function({}, NONE))}, NONE),
           [addGroup](NativeContext& context, Args args) {
               auto group = std::make_unique<Group>();
               group->condition = true;
               group->source.set(context, args[1]);

               for (const auto& maker : itemsOf(args[2])) {
                   group->makers.push_back(std::make_unique<TracedValue>(context, maker));
               }

               addGroup(context, args[0], std::move(group));
               return none();
           });
    // The component of a program: its tree on the output.
    ui.add("$show", generic({t}, {t}), [](NativeContext& context, Args args) {
        const auto content = objectOf(args[0]).type == "Window" ? objectOf(args[0]).values["content"].get() : args[0];
        context.out() << "shown: " << describe(context, content) << "\n";
        return none();
    });

    ui.add("settle", Type::function({}, NONE), [](NativeContext& context, Args) {
        const auto objects = state().objects;

        for (const auto& weak : objects) {
            const auto object = weak.lock();

            for (std::size_t i = 0; object && i < object->changes.size(); ++i) {
                auto& change = *object->changes[i];
                const auto value = read(context, *object, change.name);

                if (Variant::fromConstant(value).toString() != Variant::fromConstant(change.last.get()).toString()) {
                    change.last.set(context, value);
                    call(context, change.handler.get(), {change.last.get()});
                }
            }
        }

        return none();
    });
    ui.add("bindings", Type::function({}, STRING), [](NativeContext& context, Args) {
        return string(context, std::exchange(state().bindings, {}));
    });
}

} // namespace

const NativeRegistry& ikizama::tests::componentsRegistry()
{
    static NativeRegistry registry;
    static const bool initialized = [] {
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        addTo(registry.module("ui"));
        return true;
    }();
    std::ignore = initialized;
    state() = State{};
    state().property = registry.module("ui").findClass("Property");
    return registry;
}
