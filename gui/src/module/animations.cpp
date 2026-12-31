// U15: the animations of the module ui (docs/animations.md): the motions (`ui::Ease`, `ui::Spring`, values that say how a
// change goes), the animations (`ui::NumberAnimation`, `ui::ColorAnimation`, `ui::SpringAnimation`, `ui::PauseAnimation`,
// `ui::SequentialAnimation`, `ui::ParallelAnimation`, on the classes of reactive/animation.h) and the behaviors
// (`ui::behavior()`, `behavior opacity: ...;` in a component, through `$behavior`).
//
// An animation is an object whose properties the reactive graph knows (a ScriptObject): a component binds them
// (`running: busy;`), a binding reads them (`spin.running`), a handler follows them (`onRunningChanged`). It animates a
// ui::Property: one of an item (`ring.properties.rotation`) or of the program. While it runs because the program started
// it, the module holds it (the program may drop it); a part of a group is held by its group.
#include "module/classes.h"
#include "module/objectclass.h"
#include "reactive/animation.h"

#include <ikizama/core/compiler/suggestions.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::module {

using core::common::TracedValue;
using core::common::WeakValue;

namespace {

using ValueKind = BehaviorSlot::Kind;

// The data of a motion (ui::Ease, ui::Spring): immutable.
struct MotionValue
{
    Motion motion;
    std::int64_t milliseconds = 250;
    std::string curve;
};

enum class AnimationKind : std::uint8_t {
    Number,
    Color,
    Spring,
    Pause,
    Sequential,
    Parallel,
};

// The data of a ui::Animation.
struct AnimationData final : ScriptObject
{
    static constexpr PropertyKey runningKey{"running"};
    static constexpr PropertyKey pausedKey{"paused"};
    static constexpr PropertyKey loopsKey{"loops"};
    static constexpr PropertyKey durationKey{"duration"};
    static constexpr PropertyKey curveKey{"curve"};
    static constexpr PropertyKey bounceKey{"bounce"};
    static constexpr PropertyKey targetKey{"target"};
    static constexpr PropertyKey fromKey{"from"};
    static constexpr PropertyKey toKey{"to"};

    enum class Event : std::uint8_t {
        Started,
        Stopped,
        Finished,
    };
    struct Handler
    {
        Event event;
        TracedValue function;
    };

    std::string observableName() const override
    {
        return "animation";
    }

    AnimationKind kind = AnimationKind::Number;
    std::shared_ptr<Animation> animation;
    // Its own instance (not held: the module holds it while it runs).
    WeakValue self;
    const NativeClass* klass = nullptr;
    // What the program gave: the property (a ui::Property), the values (none: not given), the motion.
    TracedValue target;
    TracedValue from;
    TracedValue to;
    std::int64_t duration = 250;
    std::string curve = "out-cubic";
    double bounce = 0;
    // The parts of a group.
    std::vector<std::unique_ptr<TracedValue>> parts;
    std::vector<std::unique_ptr<Handler>> handlers;
    // Made in a tree: the item (or the group) around it keeps it, the module does not hold it while it runs.
    bool owned = false;
    // `running` was made true: it starts at the next frame.
    bool pendingStart = false;

    ~AnimationData() override
    {
        // Collected while it runs (its item gone): it stops, without the VM.
        if (animation) {
            animation->abandon();
        }
    }
};

AnimationData& dataOf(ScriptObject& object)
{
    return static_cast<AnimationData&>(object);
}

AnimationData& animationOf(const Constant& value)
{
    return static_cast<AnimationData&>(*hostData<ScriptObject>(value));
}

const MotionValue& motionOf(const Constant& value)
{
    return valueOf<MotionValue>(value);
}

[[noreturn]] void unknownCurve(const std::string& name)
{
    std::vector<std::string> names;

    for (const auto known : easingNames()) {
        names.emplace_back(known);
    }

    const auto closest = core::compiler::closestName(name, names);
    throw NativeError("U0011",
                      "no curve is named \"" + name + "\"" +
                          (closest ? ": did you mean \"" + *closest + "\"?" : std::string(": see the curves in ")) +
                          (closest ? std::string() : std::string("docs/animations.md")));
}

Easing easingOf(const std::string& name)
{
    const auto easing = parseEasing(name);

    if (!easing) {
        unknownCurve(name);
    }

    return *easing;
}

std::int64_t milliseconds(const Constant& value, const char* what)
{
    const auto ms = asInt(value);

    if (ms < 0) {
        invalidArgument(std::string("the ") + what + " is 0 or more milliseconds, not " + std::to_string(ms));
    }

    return ms;
}

double bounceOf(const Constant& value)
{
    const double bounce = asReal(value);

    if (!std::isfinite(bounce) || bounce <= -1 || bounce >= 1) {
        invalidArgument("the bounce of a spring is more than -1 and less than 1, not " + std::to_string(bounce));
    }

    return bounce;
}

// The values the animations move.

std::optional<ValueKind> kindOf(const UiModule::Classes& classes, const Constant& value)
{
    switch (value.p.data.type) {
        case ConstantType::IkiReal64:
            return ValueKind::Real;
        case ConstantType::IkiInt64:
            return ValueKind::Int;
        default:
            break;
    }

    const auto* instance = core::common::hostInstanceOf(value);

    if (instance != nullptr && instance->klass() == classes.color) {
        return ValueKind::Color;
    }

    return std::nullopt;
}

AnimationValue toValue(const Constant& value, ValueKind kind)
{
    switch (kind) {
        case ValueKind::Real:
            return asReal(value);
        case ValueKind::Int:
            return double(asInt(value));
        case ValueKind::Color:
            return colorOf(value);
    }

    return 0.0;
}

Constant fromValue(NativeContext& context,
                   const UiModule::Classes& classes,
                   const AnimationValue& value,
                   ValueKind kind)
{
    switch (kind) {
        case ValueKind::Real:
            return real(std::get<double>(value));
        case ValueKind::Int:
            return integer(std::int64_t(std::llround(std::get<double>(value))));
        case ValueKind::Color:
            return makeColor(context, classes, std::get<Color>(value));
    }

    return none();
}

// The target of an animation or of a behavior: a ui::Property, of an item or of the program; written as its setter
// does, without breaking its binding (the animator keeps it).
struct PropertyTarget
{
    AnimationTarget target;
    Reactions* reactions = nullptr;
    ValueKind kind = ValueKind::Real;
};

PropertyTarget propertyAnimationTarget(UiModule& module, NativeContext& context, PropertyData& data)
{
    PropertyTarget made;
    const UiModule::Classes& classes = module.classes();

    if (data.property == nullptr) {
        if (isNone(data.value.get())) {
            // U24: a property whose first value is a binding (`property shown: real = if (open) 1.0 else 0.0;`), which has
            // not run yet.
            (void)module.graph().untracked([&] {
                return module.graph().read(data, PropertyData::valueKey, [&data] { return data.value.get(); });
            });
        }

        const auto kind = kindOf(classes, data.value.get());

        if (!kind) {
            throw NativeError("U0005", "the property `" + data.observableName() + "` cannot be animated");
        }

        made.kind = *kind;
        PropertyData* raw = &data;
        AnimationTarget& target = made.target;
        target.read = [raw, kind = *kind] {
            return toValue(raw->value.get(), kind);
        };
        target.write = [&module, raw, kind = *kind](const AnimationValue& value) {
            embed::Vm* vm = module.vm();

            if (vm == nullptr) {
                return;
            }

            NativeContext& c = vm->machine();
            const Constant written = fromValue(c, module.classes(), value, kind);

            if (!sameValue(raw->value.get(), written)) {
                raw->value.set(c, written);
                raw->propertyChanged(PropertyData::valueKey);
            }
        };
        target.owner = raw;
        target.key = &PropertyData::valueKey;
        target.life = data.shared_from_this();
        made.reactions = &data.reactions;
        return made;
    }

    Item* item = UiModule::itemOf(data.instance.get());
    const ScriptProperty* property = data.property;

    if (item == nullptr || !property->set || property->key == nullptr) {
        throw NativeError("U0005",
                          "the property `" + property->name + "` of `" + property->className +
                              "` is read-only: it cannot be animated");
    }

    const auto kind = kindOf(classes, property->get(context, *item));

    if (!kind) {
        throw NativeError("U0005",
                          "the property `" + property->name + "` of `" + property->className + "` cannot be animated");
    }

    made.kind = *kind;
    AnimationTarget& target = made.target;
    target.read = [&module, item, property, kind = *kind] {
        embed::Vm* vm = module.vm();
        return vm != nullptr ? toValue(property->get(vm->machine(), *item), kind) : AnimationValue(0.0);
    };
    target.write = [&module, item, property, kind = *kind](const AnimationValue& value) {
        if (embed::Vm* vm = module.vm(); vm != nullptr) {
            property->set(vm->machine(), *item, fromValue(vm->machine(), module.classes(), value, kind));
        }
    };
    target.owner = item;
    target.key = property->key;
    target.item = item;
    target.channel = channelOf(*property->key);
    target.life = item->shared_from_this();
    made.reactions = &scriptOf(module, *item).reactions;
    return made;
}

// The handlers of an event of the animation, in the order they were given.
void callHandlers(UiModule& module, AnimationData& data, AnimationData::Event event)
{
    const std::size_t count = data.handlers.size();

    for (std::size_t index = 0; index < count && index < data.handlers.size(); ++index) {
        if (data.handlers[index]->event == event) {
            const Constant function = data.handlers[index]->function.get();
            (void)module.callConstant(function, {});
        }
    }
}

// The signals of the animation to the graph and to the handlers of the program.
void wire(UiModule& module, const std::shared_ptr<AnimationData>& data)
{
    const std::weak_ptr<ScriptObject> weak = data;
    data->animation->onStateChanged = [&module, weak] {
        const auto held = weak.lock();

        if (held == nullptr) {
            return;
        }

        held->propertyChanged(AnimationData::runningKey);
        held->propertyChanged(AnimationData::pausedKey);

        if (!dataOf(*held).animation->running()) {
            module.releaseAnimation(held.get());
        }
    };
    const auto connect = [&module, weak](Signal<>& signal, AnimationData::Event event) {
        signal.connect([&module, weak, event] {
            if (const auto held = weak.lock(); held != nullptr) {
                callHandlers(module, dataOf(*held), event);
            }
        });
    };
    connect(data->animation->started, AnimationData::Event::Started);
    connect(data->animation->stopped, AnimationData::Event::Stopped);
    connect(data->animation->finished, AnimationData::Event::Finished);
}

// Started by the program: held while it runs.
void startAnimation(UiModule& module, AnimationData& data)
{
    if (data.animation->group() != nullptr) {
        throw NativeError("U0012", "an animation that is a part of a group runs when its group does: start the group");
    }

    if (data.animation->running()) {
        return;
    }

    if (embed::Vm* vm = module.vm(); vm != nullptr && data.klass != nullptr && !data.owned) {
        const Constant self = data.self.get();

        if (!isNone(self)) {
            module.holdAnimation(&data, embed::Value::fromConstant(*vm, self, data.klass->type()));
        }
    }

    data.animation->start();

    if (!data.animation->running()) {
        module.releaseAnimation(&data);
    }
}

// The motion of a property animation from its duration and curve, or of a spring.
void updateMotion(AnimationData& data)
{
    auto* animation = dynamic_cast<PropertyAnimation*>(data.animation.get());

    if (animation == nullptr) {
        return;
    }

    if (data.kind == AnimationKind::Spring) {
        animation->setMotion(Motion::spring({double(data.duration) / 1000.0, data.bounce}));
    }
    else {
        animation->setMotion(Motion::eased(double(data.duration) / 1000.0, easingOf(data.curve)));
    }
}

ValueKind valueKindOf(const AnimationData& data)
{
    return data.kind == AnimationKind::Color ? ValueKind::Color : ValueKind::Real;
}

// The classes of the animations: their constructor takes the parts of a group too.
class AnimationClass : public ObjectClass
{
public:
    using ObjectClass::ObjectClass;

    template <typename Get, typename Set>
    AnimationClass& property(const char* name,
                             const PropertyKey* key,
                             const Type& type,
                             Get get,
                             Set set,
                             const char* documentation,
                             bool inConstructor = true)
    {
        ObjectClass::property<AnimationData>(name, key, type, get, set, documentation, inConstructor);
        return *this;
    }

    // The constructor: makes the data (make(context) -> shared_ptr<AnimationData>), then sets the properties given; a
    // group takes its parts too.
    template <typename Make>
    void constructor(Make make, const char* documentation, bool parts = false)
    {
        auto properties = constructorProperties();
        std::vector<Type> types;
        std::vector<NativeParameter> names;

        for (const auto& property : properties) {
            types.push_back(property.nullable ? property.type : optional(property.type));
            names.emplace_back(property.name, Variant());
        }

        if (parts) {
            types.push_back(optional(Type::list(m_classes.animation->type())));
            names.emplace_back("animations", Variant());
        }

        NativeClass& klass = m_class;
        UiModule& module = m_module;
        klass.constructor(
            std::move(types),
            [&module, &klass, make, parts, properties = std::move(properties)](NativeContext& context, Args args) {
                std::shared_ptr<AnimationData> data = make(context);
                data->klass = &klass;
                wire(module, data);
                const Constant instance = context.makeInstance(klass, std::shared_ptr<ScriptObject>(data));
                data->self.set(context, instance);

                if (parts) {
                    if (const Constant& given = args[properties.size()]; !isNone(given)) {
                        for (const Constant& part : asList(given)) {
                            addPart(context, *data, part);
                        }
                    }
                }

                for (std::size_t index = 0; index < properties.size(); ++index) {
                    if (!isNone(args[index])) {
                        const std::array<Constant, 2> pair{instance, args[index]};
                        properties[index].set(context, pair);
                    }
                }

                return instance;
            },
            std::move(names));
        klass.document("init", documentation);
    }

    // A part of a group (held by it).
    static void addPart(NativeContext& context, AnimationData& group, const Constant& part)
    {
        AnimationData& data = animationOf(part);
        auto* animations = static_cast<GroupAnimation*>(group.animation.get());

        if (group.animation->running()) {
            throw NativeError("U0012", "the parts of a group are given only while it does not run");
        }

        if (data.animation->running() || data.animation->group() != nullptr || !animations->add(data.animation)) {
            throw NativeError("U0012",
                              "an animation is a part of one group, which runs it: this one runs, or is in a group, or "
                              "contains the group");
        }

        group.parts.push_back(std::make_unique<TracedValue>(context, part));
    }
};

// A handler of an event of the animations (`anim.onFinished(() => ...)`).
void addEventHandler(NativeClass& klass, const char* name, AnimationData::Event event, const char* documentation)
{
    klass.method(name,
                 fn({fn({}, NONE)}, NONE),
                 [event](NativeContext& context, Args args) {
                     AnimationData& data = animationOf(args[0]);
                     auto handler = std::make_unique<AnimationData::Handler>();
                     handler->event = event;
                     handler->function.set(context, args[1]);
                     data.handlers.push_back(std::move(handler));
                     return none();
                 },
                 {"handler"});
    klass.document(name, documentation);
}

void addMotions(NativeModule& ui, UiModule::Classes& classes)
{
    auto& motion = ui.addClass("Motion");
    classes.motion = &motion;
    motion.property(
        "duration",
        INT,
        [](NativeContext&, Args args) { return integer(motionOf(args[0]).milliseconds); },
        {},
        "How long it takes, in milliseconds (about, for a spring).");
    motion.immutable();
    motion.document(
        {},
        "How a change of a property goes from its value to the new one: `ui::Ease(150, \"out-cubic\")` along a "
        "curve, `ui::Spring(400, 0.2)` as a spring. Given to `behavior` and to `ui::behavior()`.");

    auto& ease = ui.addClass("Ease");
    classes.ease = &ease;
    ease.base(motion);
    ease.constructor({INT, STRING},
                     [&ease](NativeContext& context, Args args) {
                         auto value = std::make_shared<MotionValue>();
                         value->milliseconds = milliseconds(args[0], "duration of a motion");
                         value->curve = std::string(asString(args[1]));
                         value->motion = Motion::eased(double(value->milliseconds) / 1000.0, easingOf(value->curve));
                         return context.makeInstance(ease, std::move(value));
                     },
                     {{"duration", Variant(ikiint64_t{250})}, {"curve", Variant(RawString("out-cubic"))}});
    ease.property(
        "curve",
        STRING,
        [](NativeContext& context, Args args) { return context.makeString(RawString(motionOf(args[0]).curve)); },
        {},
        "The name of its curve.");
    ease.pure();
    ease.immutable();
    ease.document(
        {},
        "A change along a curve, in a time: `ui::Ease(200, \"in-out-sine\")`. The curves are `linear`, "
        "`in-quad`, `out-quad`, `in-out-quad`, and the same with `cubic`, `quart`, `sine`, `expo` and `back`, "
        "`out-elastic`, `out-bounce`, CSS's `ease`, `ease-in`, `ease-out`, `ease-in-out`, and "
        "`cubic-bezier(x1, y1, x2, y2)`.");
    ease.document("init", "A duration in milliseconds (250 by default) and a curve (`out-cubic` by default).");

    auto& spring = ui.addClass("Spring");
    classes.spring = &spring;
    spring.base(motion);
    spring.constructor({INT, REAL},
                       [&spring](NativeContext& context, Args args) {
                           auto value = std::make_shared<MotionValue>();
                           value->milliseconds = milliseconds(args[0], "duration of a spring");
                           value->motion = Motion::spring({double(value->milliseconds) / 1000.0, bounceOf(args[1])});
                           return context.makeInstance(spring, std::move(value));
                       },
                       {{"duration", Variant(ikiint64_t{400})}, {"bounce", Variant(ikireal64_t{0})}});
    spring.property(
        "bounce",
        REAL,
        [](NativeContext&, Args args) { return real(motionOf(args[0]).motion.bounce); },
        {},
        "How much it bounces: 0 not at all, up to 1; below 0 it is slower than without bouncing.");
    spring.pure();
    spring.immutable();
    spring.document({},
                    "A change as a spring, which keeps its velocity when the value changes again on the way: "
                    "`ui::Spring(400, 0.3)`. Its time depends on the change: about its duration.");
    spring.document("init",
                    "About how long it takes, in milliseconds (400 by default), and its bounce (0 by default).");
}

// The behaviors.

// The behavior of the target (made when it has none) with the motion.
BehaviorSlot& installBehavior(UiModule& module, const PropertyTarget& made, std::optional<Motion> motion)
{
    Reactions& reactions = *made.reactions;
    BehaviorSlot* slot = reactions.behaviorOf(*made.target.key);

    if (slot == nullptr) {
        auto created = std::make_unique<BehaviorSlot>();
        created->key = made.target.key;
        created->kind = made.kind;
        created->behavior = std::make_unique<Behavior>(module.animator(), made.target, motion);
        slot = created.get();
        reactions.behaviors.push_back(std::move(created));
    }
    else {
        slot->behavior->setMotion(motion);
    }

    return *slot;
}

std::optional<Motion> optionalMotion(const Constant& value)
{
    return isNone(value) ? std::nullopt : std::optional<Motion>(motionOf(value).motion);
}

// The target of `behavior name: ...` on an object of a component: a property of an item, or a ui::Property.
PropertyTarget behaviorTarget(UiModule& module, NativeContext& context, const Constant& object, const std::string& name)
{
    const auto* instance = core::common::hostInstanceOf(object);
    const NativeClass* klass = instance != nullptr ? instance->klass() : nullptr;
    const UiModule::Classes& classes = module.classes();

    if (klass == classes.property) {
        return propertyAnimationTarget(module, context, valueOf<PropertyData>(object));
    }

    if (klass != nullptr) {
        if (const ScriptProperty* property = classes.findProperty(*klass, name); property != nullptr) {
            // A ui::Property of the property of the item, for the target alone.
            const Constant view = makeItemProperty(context, classes, object, *property);
            return propertyAnimationTarget(module, context, valueOf<PropertyData>(view));
        }
    }

    throw NativeError("U0005",
                      "the property `" + name + "` of `" + (klass != nullptr ? klass->qualifiedName() : RawString()) +
                          "` cannot be animated");
}

void addBehaviors(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    const Type motionType = optional(classes.motion->type());
    const auto v = Type::typeParameter("T", "T");
    // One generic function (the overloads of a native take their exact types: a ui::Ease is not a ui::Motion?): a property
    // of a type that cannot be animated is an error when it runs.
    ui.add("behavior",
           Type::genericFunction({v}, {classes.property->type().withTypeArguments({v}), motionType}, NONE),
           [&module](NativeContext& context, Args args) {
               const PropertyTarget made = propertyAnimationTarget(module, context, valueOf<PropertyData>(args[0]));
               (void)installBehavior(module, made, optionalMotion(args[1]));
               return none();
           },
           {"property", "motion"});
    ui.document("behavior",
                "Animates every change of a property (a `real`, an `int` or a `ui::Color`) from now on: "
                "`ui::behavior(card.properties.opacity, ui::Ease(150))`; none stops. A change is animated from the "
                "value the property has, once its item is shown in a window; a change while one runs goes on from "
                "where it is (a spring keeps its velocity).");

    // `behavior name: motion;` in a component: the object and the property, the function of the motion, and what it
    // reads (empty: it is constant, computed once; none: found when it runs).
    const auto t = Type::typeParameter("T", "T");
    ui.add("$behavior",
           Type::genericFunction({t}, {t, STRING, fn({}, motionType), optional(Type::list(t))}, NONE),
           [&module](NativeContext& context, Args args) {
               const PropertyTarget made = behaviorTarget(module, context, args[0], std::string(asString(args[1])));

               if (!isNone(args[3]) && asList(args[3]).empty()) {
                   auto result = module.vm()->invokeConstant(args[2]);

                   if (!result.ok()) {
                       module.reportError(result.error());
                       return none();
                   }

                   (void)installBehavior(module, made, optionalMotion(result.value()));
                   return none();
               }

               BehaviorSlot& slot = installBehavior(module, made, std::nullopt);
               slot.function.set(context, args[2]);
               slot.effect = module.graph().effect([&module, raw = &slot] {
                   embed::Vm* vm = module.vm();

                   if (vm == nullptr) {
                       return;
                   }

                   const Constant function = raw->function.get();
                   const Work work(module, WorkKind::Binding, function, nullptr, nullptr, "behavior");
                   auto result = vm->invokeConstant(function);

                   if (!result.ok()) {
                       module.reportError(result.error());
                       return;
                   }

                   raw->behavior->setMotion(optionalMotion(result.value()));
               });
               return none();
           },
           {"object", "property", "motion", "dependencies"});
}

} // namespace

std::optional<NodeChannel> channelOf(const PropertyKey& key)
{
    if (&key == &ItemProperties::opacity) {
        return NodeChannel::Opacity;
    }

    if (&key == &ItemProperties::x) {
        return NodeChannel::X;
    }

    if (&key == &ItemProperties::y) {
        return NodeChannel::Y;
    }

    if (&key == &ItemProperties::scale) {
        return NodeChannel::Scale;
    }

    if (&key == &ItemProperties::rotation) {
        return NodeChannel::Rotation;
    }

    return std::nullopt;
}

ScriptObject* scriptObjectOf(const UiModule::Classes& classes, const Constant& value)
{
    const auto* instance = core::common::hostInstanceOf(value);

    if (instance == nullptr) {
        return nullptr;
    }

    // U23: a column of a table, a model.
    // U24: a dialog of the system. U25: an action.
    for (const NativeClass* root : {classes.animation,
                                    classes.tableColumn,
                                    classes.model,
                                    classes.fileDialog,
                                    classes.messageDialog,
                                    classes.action,
                                    classes.dragObject,
                                    classes.trayIcon,
                                    classes.notification}) {
        if (root != nullptr && instance->klass()->isOrDerivesFrom(root->qualifiedName())) {
            return hostData<ScriptObject>(value);
        }
    }

    return nullptr;
}

BindingTarget objectTarget(UiModule& module, ScriptObject& object, const ObjectProperty& property)
{
    if (!property.set || property.key == nullptr) {
        throw NativeError(
            "U0005",
            "the property `" + property.name + "` of `" + property.className + "` is read-only: it cannot be bound");
    }

    (void)module;
    return {&object,
            property.key,
            &object.reactions,
            object.shared_from_this(),
            [target = &object, &property](NativeContext& c, const Constant& value) {
                property.set(c, *target, value);
            }};
}

bool behaviorWrite(UiModule& module, const Reactions& reactions, const PropertyKey& key, const Constant& value)
{
    if (reactions.behaviors.empty() && reactions.transitions.empty()) {
        return false;
    }

    // U16: a transition that has the property comes first.
    BehaviorSlot* slot = reactions.transitionOf(key, module.animator().framesEnded());

    if (slot == nullptr) {
        slot = reactions.behaviorOf(key);
    }

    if (slot == nullptr) {
        return false;
    }

    slot->finish = nullptr;
    const auto kind = kindOf(module.classes(), value);

    if (!kind) {
        return false;
    }

    return slot->behavior->write(toValue(value, slot->kind));
}

// U16: the transitions.

void beginTransition(
    UiModule& module, NativeContext& context, const Constant& object, const std::string& name, const Constant& motion)
{
    PropertyTarget made = behaviorTarget(module, context, object, name);
    Reactions& reactions = *made.reactions;
    const PropertyKey& key = *made.target.key;
    const Motion given = motionOf(motion).motion;

    // From where the behavior of the property brought it.
    if (BehaviorSlot* own = reactions.behaviorOf(key); own != nullptr) {
        own->finish = nullptr;
        own->behavior->stop();
    }

    const std::uint64_t now = module.animator().framesEnded();
    BehaviorSlot* slot = reactions.transitionOf(key, now);

    if (slot == nullptr) {
        std::erase_if(reactions.transitions, [&](const auto& transition) { return transition->key == &key; });
        auto created = std::make_unique<BehaviorSlot>();
        created->key = &key;
        created->kind = made.kind;
        created->behavior = std::make_unique<Behavior>(module.animator(), std::move(made.target), given);
        created->behavior->arm();
        slot = created.get();
        reactions.transitions.push_back(std::move(created));
    }
    else {
        // Interrupted: from where it is, a spring with the velocity it has.
        slot->behavior->setMotion(given);
    }

    slot->finish = nullptr;
    slot->transitionOf = now;
}

void endTransition(Reactions& reactions, const PropertyKey& key)
{
    // The behavior stops its animation where it is.
    std::erase_if(reactions.transitions, [&](const auto& transition) { return transition->key == &key; });
}

bool finishAnimation(const Reactions& reactions, const PropertyKey& key, std::function<void()> finish)
{
    for (const auto* slots : {&reactions.transitions, &reactions.behaviors}) {
        for (const auto& slot : *slots) {
            if (slot->key != &key || !slot->behavior->animating()) {
                continue;
            }

            slot->finish = std::move(finish);

            if (!slot->finishConnected) {
                slot->finishConnected = true;
                slot->behavior->animation()->finished.connect([raw = slot.get()] {
                    if (const auto ended = std::exchange(raw->finish, nullptr)) {
                        ended();
                    }
                });
            }

            return true;
        }
    }

    return false;
}

std::optional<AnimatedEnd> animatedEnd(UiModule& module,
                                       NativeContext& context,
                                       const Reactions& reactions,
                                       const PropertyKey& key)
{
    for (const auto* slots : {&reactions.transitions, &reactions.behaviors}) {
        for (const auto& slot : *slots) {
            if (slot->key == &key && slot->behavior->animating()) {
                return AnimatedEnd{fromValue(context, module.classes(), slot->behavior->animation()->to(), slot->kind),
                                   slot->finish};
            }
        }
    }

    return std::nullopt;
}

void addAnimations(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    addMotions(ui, classes);

    // ui::Animation.
    auto& animation = ui.addClass("Animation");
    classes.animation = &animation;
    AnimationClass base(module, classes, animation, nullptr);
    base.property(
            "loops",
            &AnimationData::loopsKey,
            INT,
            [](NativeContext&, AnimationData& data) { return integer(data.animation->loops()); },
            [](NativeContext&, AnimationData& data, const Constant& value) {
                const auto loops = asInt(value);

                if (loops < -1) {
                    invalidArgument("the loops of an animation are 0 or more, or `ui::Animation::forever`, not " +
                                    std::to_string(loops));
                }

                if (data.animation->loops() != loops) {
                    data.animation->setLoops(int(loops));
                    data.propertyChanged(AnimationData::loopsKey);
                }
            },
            "How many times it runs, one after the other (1 by default); `ui::Animation::forever` until it is "
            "stopped.")
        .property(
            "paused",
            &AnimationData::pausedKey,
            BOOL,
            [](NativeContext&, AnimationData& data) { return boolean(data.animation->paused()); },
            [](NativeContext&, AnimationData& data, const Constant& value) {
                if (asBool(value)) {
                    data.animation->pause();
                }
                else {
                    data.animation->resume();
                }
            },
            "It runs but waits where it is (`pause()`, `resume()`).")
        .property(
            "running",
            &AnimationData::runningKey,
            BOOL,
            [](NativeContext&, AnimationData& data) { return boolean(data.animation->running() || data.pendingStart); },
            [&module](NativeContext&, AnimationData& data, const Constant& value) {
                if (asBool(value)) {
                    if (data.animation->group() != nullptr) {
                        startAnimation(module, data);
                    }

                    if (data.animation->running() || data.pendingStart) {
                        return;
                    }

                    // At the next frame: the tree it is written in is complete (a group has its parts).
                    data.pendingStart = true;
                    data.propertyChanged(AnimationData::runningKey);

                    // Held until it starts (the program may drop it).
                    if (embed::Vm* vm = module.vm();
                        vm != nullptr && !data.owned && data.klass != nullptr && !isNone(data.self.get())) {
                        module.holdAnimation(&data,
                                             embed::Value::fromConstant(*vm, data.self.get(), data.klass->type()));
                    }

                    const std::weak_ptr<ScriptObject> weak = data.shared_from_this();
                    module.animator().later([&module, weak] {
                        const auto held = weak.lock();

                        if (held == nullptr || !dataOf(*held).pendingStart) {
                            return;
                        }

                        dataOf(*held).pendingStart = false;

                        try {
                            startAnimation(module, dataOf(*held));
                        } catch (const NativeError& error) {
                            module.reportGuiError(error.code(), error.message());
                        }

                        held->propertyChanged(AnimationData::runningKey);
                    });
                    return;
                }

                if (data.pendingStart) {
                    data.pendingStart = false;
                    module.releaseAnimation(&data);
                    data.propertyChanged(AnimationData::runningKey);
                }

                if (data.animation->group() == nullptr) {
                    data.animation->stop();
                }
            },
            "It runs (paused too); true starts it at the next frame (once the tree it is written in is complete), "
            "false stops it: `running: busy;` runs it while `busy` holds.")
        .property(
            "currentLoop",
            nullptr,
            INT,
            [](NativeContext&, AnimationData& data) { return integer(data.animation->currentLoop()); },
            nullptr,
            "The loop it runs, from 0.");
    animation.constant("forever", Variant(ikiint64_t{Animation::Forever}));
    animation.document("forever", "The `loops` of an animation that runs until it is stopped.");
    animation
        .method("start",
                fn({}, NONE),
                [&module](NativeContext&, Args args) {
                    startAnimation(module, animationOf(args[0]));
                    return none();
                })
        .method("stop",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    AnimationData& data = animationOf(args[0]);

                    if (data.animation->group() == nullptr) {
                        data.animation->stop();
                    }

                    return none();
                })
        .method("pause",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    animationOf(args[0]).animation->pause();
                    return none();
                })
        .method("resume",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    animationOf(args[0]).animation->resume();
                    return none();
                })
        .method("complete",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    animationOf(args[0]).animation->complete();
                    return none();
                })
        .method("restart", fn({}, NONE), [&module](NativeContext&, Args args) {
            AnimationData& data = animationOf(args[0]);

            if (data.animation->group() == nullptr) {
                data.animation->stop();
            }

            startAnimation(module, data);
            return none();
        });
    animation.document("start", "Runs it from its start, at the next frame (nothing while it runs).");
    animation.document("stop", "Stops it where it is.");
    animation.document("pause", "It waits where it is, until `resume()`.");
    animation.document("resume", "It goes on from where it waited.");
    animation.document("complete", "To its end at once: its properties get the values of the end, `onFinished` runs.");
    animation.document("restart", "Stops it, then runs it from its start.");
    addEventHandler(animation, "onStarted", AnimationData::Event::Started, "Runs when it starts.");
    addEventHandler(animation,
                    "onStopped",
                    AnimationData::Event::Stopped,
                    "Runs when it stops: stopped, or at its end (after `onFinished`).");
    addEventHandler(animation,
                    "onFinished",
                    AnimationData::Event::Finished,
                    "Runs when it reaches its end (by itself, or `complete()`), not when it is stopped.");
    animation.trace([](const void* data, core::common::Tracer& tracer) {
        const auto& self = static_cast<const AnimationData&>(*static_cast<const ScriptObject*>(data));
        tracer(self.target);
        tracer(self.from);
        tracer(self.to);

        for (const auto& part : self.parts) {
            tracer(*part);
        }

        for (const auto& handler : self.handlers) {
            tracer(handler->function);
        }

        self.reactions.trace(tracer);
    });
    animation.document(
        {},
        "What moves properties over time, on the thread of the frames (docs/animations.md): the "
        "animations of a property (`ui::NumberAnimation`, `ui::ColorAnimation`, `ui::SpringAnimation`), "
        "`ui::PauseAnimation` and the groups. Its time is the time of the frames (virtual in the tests).");

    // ui::PropertyAnimation: a duration and a curve.
    auto& propertyAnimation = ui.addClass("PropertyAnimation");
    classes.propertyAnimation = &propertyAnimation;
    propertyAnimation.base(animation);
    AnimationClass timed(module, classes, propertyAnimation, &base);
    timed
        .property(
            "duration",
            &AnimationData::durationKey,
            INT,
            [](NativeContext&, AnimationData& data) { return integer(data.duration); },
            [](NativeContext&, AnimationData& data, const Constant& value) {
                const auto ms = milliseconds(value, "duration of an animation");

                if (ms != data.duration) {
                    data.duration = ms;
                    updateMotion(data);
                    data.propertyChanged(AnimationData::durationKey);
                }
            },
            "In milliseconds (250 by default).")
        .property(
            "curve",
            &AnimationData::curveKey,
            STRING,
            [](NativeContext& context, AnimationData& data) { return context.makeString(RawString(data.curve)); },
            [](NativeContext&, AnimationData& data, const Constant& value) {
                std::string curve(asString(value));
                (void)easingOf(curve);

                if (curve != data.curve) {
                    data.curve = std::move(curve);
                    updateMotion(data);
                    data.propertyChanged(AnimationData::curveKey);
                }
            },
            "The name of its curve (`out-cubic` by default; the curves of `ui::Ease`).");
    propertyAnimation.document({}, "An animation of a property along a curve, in a time.");

    // The target and the values of an animation of a property.
    const auto addValues = [&module, &classes](AnimationClass& builder, const Type& valueType, const char* what) {
        builder
            .property(
                "target",
                &AnimationData::targetKey,
                optional(classes.property->type().withTypeArguments({valueType})),
                [](NativeContext&, AnimationData& data) { return data.target.get(); },
                [&module](NativeContext& context, AnimationData& data, const Constant& value) {
                    if (sameValue(data.target.get(), value)) {
                        return;
                    }

                    auto* animation = static_cast<PropertyAnimation*>(data.animation.get());

                    if (isNone(value)) {
                        animation->setTarget({});
                    }
                    else {
                        animation->setTarget(
                            propertyAnimationTarget(module, context, valueOf<PropertyData>(value)).target);
                    }

                    data.target.set(context, value);
                    data.propertyChanged(AnimationData::targetKey);
                },
                what)
            .property(
                "from",
                &AnimationData::fromKey,
                optional(valueType),
                [](NativeContext&, AnimationData& data) { return data.from.get(); },
                [](NativeContext& context, AnimationData& data, const Constant& value) {
                    auto* animation = static_cast<PropertyAnimation*>(data.animation.get());
                    animation->setFrom(isNone(value) ? std::nullopt : std::optional(toValue(value, valueKindOf(data))));

                    if (!sameValue(data.from.get(), value)) {
                        data.from.set(context, value);
                        data.propertyChanged(AnimationData::fromKey);
                    }
                },
                "Where it starts; none (the default): the value the property has when it starts.")
            .property(
                "to",
                &AnimationData::toKey,
                valueType,
                [](NativeContext&, AnimationData& data) { return data.to.get(); },
                [](NativeContext& context, AnimationData& data, const Constant& value) {
                    static_cast<PropertyAnimation*>(data.animation.get())->setTo(toValue(value, valueKindOf(data)));

                    if (!sameValue(data.to.get(), value)) {
                        data.to.set(context, value);
                        data.propertyChanged(AnimationData::toKey);
                    }
                },
                "Where it ends.");
    };
    const auto makeProperty = [&module](AnimationKind kind, AnimationValue to) {
        return [&module, kind, to](NativeContext& context) {
            auto data = std::make_shared<AnimationData>();
            data->kind = kind;
            auto made = std::make_shared<PropertyAnimation>(module.animator());
            made->setTo(to);
            data->animation = made;

            if (kind == AnimationKind::Spring) {
                data->duration = 400;
            }

            updateMotion(*data);
            data->to.set(context,
                         kind == AnimationKind::Color ? makeColor(context, module.classes(), std::get<Color>(to))
                                                      : real(std::get<double>(to)));
            return data;
        };
    };

    auto& numberAnimation = ui.addClass("NumberAnimation");
    classes.numberAnimation = &numberAnimation;
    numberAnimation.base(propertyAnimation);
    AnimationClass number(module, classes, numberAnimation, &timed);
    addValues(
        number, REAL, "The property it moves: `card.properties.opacity` (in a component, `target: card.opacity;`).");
    number.constructor(
        makeProperty(AnimationKind::Number, 0.0),
        "Its values by name: `ui::NumberAnimation(target: card.properties.x, to: 200.0, duration: 300)`.");
    numberAnimation.document({}, "Moves a `real` property from a value to another along a curve.");

    auto& colorAnimation = ui.addClass("ColorAnimation");
    classes.colorAnimation = &colorAnimation;
    colorAnimation.base(propertyAnimation);
    AnimationClass color(module, classes, colorAnimation, &timed);
    addValues(color, classes.color->type(), "The property it moves: `card.properties.color`.");
    color.constructor(
        makeProperty(AnimationKind::Color, Color{0, 0, 0, 1}),
        "Its values by name: `ui::ColorAnimation(target: card.properties.color, to: ui::color(\"teal\"))`.");
    colorAnimation.document({},
                            "Moves a `ui::Color` property along a curve, mixed in OKLab; `to` is black by default.");

    auto& springAnimation = ui.addClass("SpringAnimation");
    classes.springAnimation = &springAnimation;
    springAnimation.base(animation);
    AnimationClass springing(module, classes, springAnimation, &base);
    addValues(springing, REAL, "The property it moves.");
    springing
        .property(
            "duration",
            &AnimationData::durationKey,
            INT,
            [](NativeContext&, AnimationData& data) { return integer(data.duration); },
            [](NativeContext&, AnimationData& data, const Constant& value) {
                const auto ms = milliseconds(value, "duration of a spring");

                if (ms != data.duration) {
                    data.duration = ms;
                    updateMotion(data);
                    data.propertyChanged(AnimationData::durationKey);
                }
            },
            "About how long it takes, in milliseconds (400 by default).")
        .property(
            "bounce",
            &AnimationData::bounceKey,
            REAL,
            [](NativeContext&, AnimationData& data) { return real(data.bounce); },
            [](NativeContext&, AnimationData& data, const Constant& value) {
                const double bounce = bounceOf(value);

                if (bounce != data.bounce) {
                    data.bounce = bounce;
                    updateMotion(data);
                    data.propertyChanged(AnimationData::bounceKey);
                }
            },
            "How much it bounces (0 by default: not at all; up to 1).");
    springing.constructor(
        makeProperty(AnimationKind::Spring, 0.0),
        "Its values by name: `ui::SpringAnimation(target: card.properties.y, to: 0.0, bounce: 0.3)`.");
    springAnimation.document({}, "Moves a `real` property as a spring: it ends when the spring comes to rest.");

    auto& pauseAnimation = ui.addClass("PauseAnimation");
    classes.pauseAnimation = &pauseAnimation;
    pauseAnimation.base(animation);
    AnimationClass pause(module, classes, pauseAnimation, &base);
    pause.property(
        "duration",
        &AnimationData::durationKey,
        INT,
        [](NativeContext&, AnimationData& data) { return integer(data.duration); },
        [](NativeContext&, AnimationData& data, const Constant& value) {
            const auto ms = milliseconds(value, "duration of a pause");

            if (ms != data.duration) {
                data.duration = ms;
                static_cast<PauseAnimation*>(data.animation.get())->setDuration(double(ms) / 1000.0);
                data.propertyChanged(AnimationData::durationKey);
            }
        },
        "In milliseconds (250 by default).");
    pause.constructor(
        [&module](NativeContext&) {
            auto data = std::make_shared<AnimationData>();
            data->kind = AnimationKind::Pause;
            data->animation = std::make_shared<PauseAnimation>(module.animator());
            return data;
        },
        "Its duration: `ui::PauseAnimation(duration: 500)`.");
    pauseAnimation.document({}, "Waits: in a `ui::SequentialAnimation`, between two others.");

    // The groups.
    const auto addGroup = [&](const char* name, NativeClass*& slot, AnimationKind kind, const char* documentation) {
        auto& group = ui.addClass(name);
        slot = &group;
        group.base(animation);
        group.children(animation.qualifiedName());
        AnimationClass builder(module, classes, group, &base);
        group
            .property(
                "animations",
                Type::list(animation.type()),
                [](NativeContext& context, Args args) {
                    std::vector<Constant> parts;

                    for (const auto& part : animationOf(args[0]).parts) {
                        parts.push_back(part->get());
                    }

                    return context.makeList(std::move(parts));
                },
                {},
                "Its parts, in their order.")
            .method("add",
                    fn({animation.type()}, NONE),
                    [](NativeContext& context, Args args) {
                        AnimationClass::addPart(context, animationOf(args[0]), args[1]);
                        return none();
                    },
                    {"animation"});
        group.document("add", "Adds a part at the end, while the group does not run.");
        builder.constructor(
            [&module, kind](NativeContext&) {
                auto data = std::make_shared<AnimationData>();
                data->kind = kind;

                if (kind == AnimationKind::Sequential) {
                    data->animation = std::make_shared<SequentialAnimation>(module.animator());
                }
                else {
                    data->animation = std::make_shared<ParallelAnimation>(module.animator());
                }

                return data;
            },
            "Its parts: `ui::SequentialAnimation([fadeOut, ui::PauseAnimation(duration: 200), fadeIn])`.",
            true);
        group.document({}, documentation);
    };
    addGroup("SequentialAnimation",
             classes.sequentialAnimation,
             AnimationKind::Sequential,
             "Runs its parts one after the other: each starts from where its property is then.");
    addGroup("ParallelAnimation",
             classes.parallelAnimation,
             AnimationKind::Parallel,
             "Runs its parts together; it ends with the last.");

    addBehaviors(ui, module, classes);
}

std::optional<ItemView::ChangeMotion> easeOf(const Constant& value)
{
    if (isNone(value)) {
        return std::nullopt;
    }

    const Motion& motion = valueOf<MotionValue>(value).motion;
    return ItemView::ChangeMotion{motion.duration, motion.easing};
}

Constant makeEase(NativeContext& context, const UiModule::Classes& classes, const ItemView::ChangeMotion& motion)
{
    if (motion.seconds <= 0) {
        return none();
    }

    auto value = std::make_shared<MotionValue>();
    value->motion = Motion::eased(motion.seconds, motion.easing);
    value->milliseconds = std::lround(motion.seconds * 1000);
    value->curve = easingName(motion.easing);
    return context.makeInstance(*classes.ease, std::move(value));
}

// U18: a part added to a group in a tree (`$add`).
void ownAnimation(UiModule& module, const Constant& animation, Item& owner)
{
    if (auto* data = dynamic_cast<AnimationData*>(scriptObjectOf(module.classes(), animation)); data != nullptr) {
        data->owned = true;
        data->animation->setOwner(owner.shared_from_this());
        module.releaseAnimation(data);
    }
}

bool addAnimationPart(UiModule& module, NativeContext& context, const Constant& group, const Constant& part)
{
    auto* object = dynamic_cast<AnimationData*>(scriptObjectOf(module.classes(), group));

    if (object == nullptr) {
        return false;
    }

    AnimationData& data = *object;

    if (data.kind != AnimationKind::Sequential && data.kind != AnimationKind::Parallel) {
        return false;
    }

    AnimationClass::addPart(context, data, part);
    return true;
}

} // namespace ikizama::gui::module
