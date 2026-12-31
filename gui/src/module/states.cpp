// U16: the states and the transitions of the module ui (docs/states.md): the groups (module/states.h), the classes
// ui::State, ui::Transition, ui::Change, ui::Animate with the functions that make them (`ui::change()`, `ui::animate()`), the
// properties `states` and `transitions` of the items and of the windows, and the hidden functions of the components
// (`states { ... }`, `transitions { ... }`): `$states`, `$change`, `$transitions`, `$animate`.
#include "module/states.h"

#include "module/classes.h"
#include "module/uimodule.h"

#include <ikizama/core/common/constant.h>
#include <ikizama/core/compiler/suggestions.h>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace ikizama::gui::module {

using core::common::TracedValue;

void StateChange::trace(core::common::Tracer& tracer) const
{
    tracer(object);
    tracer(value);
    tracer(dependencies);
}

void StateData::trace(core::common::Tracer& tracer) const
{
    tracer(condition);

    for (const auto& change : changes) {
        change->trace(tracer);
    }
}

void StateMotion::trace(core::common::Tracer& tracer) const
{
    tracer(object);
    tracer(motion);
}

void TransitionData::trace(core::common::Tracer& tracer) const
{
    for (const auto& motion : motions) {
        motion->trace(tracer);
    }
}

namespace {

// Runs the function, whose errors are reported as those of the handlers are.
template <typename Function>
void reporting(const UiModule& module, Function function)
{
    try {
        function();
    } catch (const NativeError& error) {
        module.reportGuiError(error.code(), error.message());
    }
}

// The value of a function of the program, none after an error (reported).
std::optional<Constant> call(UiModule& module, const Constant& function)
{
    if (isNone(function)) {
        // Collected with its object, which goes soon.
        return std::nullopt;
    }

    const Work work(module, WorkKind::State, function);
    auto result = module.vm()->invokeConstant(function);

    if (!result.ok()) {
        module.reportError(result.error());
        return std::nullopt;
    }

    return result.value();
}

// The item of a property of an item: the object, or the one of its ui::Property.
Item* itemOfProperty(const UiModule& module, const Constant& object)
{
    const auto* instance = core::common::hostInstanceOf(object);

    if (instance == nullptr) {
        return nullptr;
    }

    if (instance->klass() == module.classes().property) {
        const auto& data = valueOf<PropertyData>(object);
        return data.property != nullptr ? UiModule::itemOf(data.instance.get()) : nullptr;
    }

    return instance->klass()->isOrDerivesFrom(module.classes().item->qualifiedName()) ? UiModule::itemOf(object)
                                                                                      : nullptr;
}

// The value a property has now, as the program reads it.
Constant valueNow(UiModule& module, NativeContext& context, const Constant& object, const std::string& name)
{
    const auto* klass = core::common::hostInstanceOf(object)->klass();
    const UiModule::Classes& classes = module.classes();

    if (klass == classes.property) {
        auto& data = valueOf<PropertyData>(object);
        return data.property != nullptr
                   ? readProperty(module, context, *UiModule::itemOf(data.instance.get()), *data.property)
                   : data.value.get();
    }

    if (const ScriptProperty* property = classes.findProperty(*klass, name); property != nullptr) {
        return readProperty(module, context, *UiModule::itemOf(object), *property);
    }

    if (const ObjectProperty* property = classes.findObjectProperty(*klass, name); property != nullptr) {
        return property->get(context, *scriptObjectOf(classes, object));
    }

    return klass->findProperty(name)->getter->implementation(context, std::span<const Constant>(&object, 1));
}

// A size that the program did not give is not a value to write back, but the size of the content again: the size it has
// now, and how to go back; nothing for the other properties.
struct Unset
{
    double value = 0;
    std::function<void()> reset;
    // A layout or the anchors give the size: the one of the content does not show.
    bool hidden = false;
};

std::optional<Unset> unsetSize(Item* item, const PropertyKey& key)
{
    if (item == nullptr) {
        return std::nullopt;
    }

    if (&key == &ItemProperties::width && !item->hasExplicitWidth()) {
        return Unset{0, [item] { item->resetWidth(); }, item->hasAssignedWidth()};
    }

    if (&key == &ItemProperties::height && !item->hasExplicitHeight()) {
        return Unset{0, [item] { item->resetHeight(); }, item->hasAssignedHeight()};
    }

    if (&key == &ItemProperties::implicitWidth && !item->hasGivenImplicitWidth()) {
        const float before = item->implicitWidth();
        return Unset{before, [item, before] { item->resetImplicitWidth(before); }, true};
    }

    if (&key == &ItemProperties::implicitHeight && !item->hasGivenImplicitHeight()) {
        const float before = item->implicitHeight();
        return Unset{before, [item, before] { item->resetImplicitHeight(before); }, true};
    }

    return std::nullopt;
}

PropertyOverride* overrideOf(const Reactions& reactions, const PropertyKey& key)
{
    for (const auto& property : reactions.overrides) {
        if (property->key == &key) {
            return property.get();
        }
    }

    return nullptr;
}

// The property of a change in the graph, nothing when it is gone or cannot be given a value (reported).
std::optional<BindingTarget> targetOf(UiModule& module,
                                      NativeContext& context,
                                      const TracedValue& object,
                                      const std::string& name)
{
    const Constant value = object.get();

    if (isNone(value)) {
        return std::nullopt;
    }

    std::optional<BindingTarget> target;
    reporting(module, [&] { target = bindingTargetOf(module, context, value, name); });
    return target;
}

bool same(const BindingTarget& a, const BindingTarget& b)
{
    return a.owner == b.owner && a.key == b.key;
}

// The values of the states over a property, one of which was added or removed: the one that shows now, or its own value,
// with the motion of the transition (none: without one).
void show(UiModule& module,
          NativeContext& context,
          const Constant& object,
          const std::string& name,
          const BindingTarget& target,
          const std::optional<Constant>& motion)
{
    ReactiveGraph& graph = module.graph();
    Reactions& reactions = *target.reactions;

    if (motion) {
        reporting(module, [&] { beginTransition(module, context, object, name, *motion); });
    }
    else {
        endTransition(reactions, *target.key);
    }

    // The binding of the state before, or one that the program gave meanwhile.
    graph.unbind(*target.owner, *target.key);
    PropertyOverride& property = *overrideOf(reactions, *target.key);

    if (!property.layers.empty()) {
        const auto change = property.layers.back().lock();

        if (change->kind == StateChange::Kind::Binding) {
            bindFunction(
                module, context, target, change->value.get(), dependenciesOf(module, change->dependencies.get()));
            return;
        }

        const auto value =
            change->kind == StateChange::Kind::Once ? call(module, change->value.get()) : change->value.get();
        if (value) {
            target.write(context, *value);
        }

        return;
    }

    // Its own value: out of the list first, a write may run code.
    const auto found = std::find_if(reactions.overrides.begin(), reactions.overrides.end(), [&](const auto& candidate) {
        return candidate.get() == &property;
    });
    const std::unique_ptr<PropertyOverride> own = std::move(*found);
    reactions.overrides.erase(found);

    if (own->suspended.active()) {
        graph.resume(std::move(own->suspended), *target.owner, *target.key);
        return;
    }

    if (own->reset) {
        Item* item = itemOfProperty(module, object);
        // To the size of the content, then without a size of its own.
        const bool width = target.key == &ItemProperties::width;
        const bool content = width || target.key == &ItemProperties::height;
        const bool placed = content && (width ? item->hasAssignedWidth() : item->hasAssignedHeight());
        const Constant end =
            content ? real(double(width ? item->implicitWidth() : item->implicitHeight())) : own->base.get();
        if (placed || !behaviorWrite(module, reactions, *target.key, end) ||
            !finishAnimation(reactions, *target.key, own->reset)) {
            own->reset();
        }

        return;
    }

    target.write(context, own->base.get());
}

// The values that the states give to the property, made with its own value when it has none yet.
PropertyOverride& overridden(UiModule& module,
                             NativeContext& context,
                             const Constant& object,
                             const std::string& name,
                             const BindingTarget& target)
{
    Reactions& reactions = *target.reactions;

    if (PropertyOverride* property = overrideOf(reactions, *target.key); property != nullptr) {
        return *property;
    }

    auto made = std::make_unique<PropertyOverride>();
    made->key = target.key;
    made->suspended = module.graph().suspend(*target.owner, *target.key);

    if (!made->suspended.active()) {
        // On its way (back from a state): where it goes, not where it is.
        if (auto end = animatedEnd(module, context, reactions, *target.key)) {
            made->base.set(context, end->value);
            made->reset = std::move(end->finish);
        }
        else {
            const auto unset = unsetSize(itemOfProperty(module, object), *target.key);
            made->base.set(context, unset ? real(unset->value) : valueNow(module, context, object, name));

            if (unset) {
                made->reset = unset->reset;
            }
        }
    }

    reactions.overrides.push_back(std::move(made));
    return *reactions.overrides.back();
}

} // namespace

// The groups.

StateGroup::StateGroup(UiModule& module, Observable& owner) : m_module(module), m_owner(owner)
{
    m_effect = module.graph().effect([this] { refresh(); }, &m_owner, &stateKey);
}

void StateGroup::addStates(std::vector<std::shared_ptr<StateData>> states)
{
    m_states.insert(m_states.begin(), std::make_move_iterator(states.begin()), std::make_move_iterator(states.end()));
}

void StateGroup::addTransitions(std::vector<std::shared_ptr<TransitionData>> transitions)
{
    m_transitions.insert(m_transitions.begin(),
                         std::make_move_iterator(transitions.begin()),
                         std::make_move_iterator(transitions.end()));
}

void StateGroup::setStates(NativeContext&, std::vector<std::shared_ptr<StateData>> states)
{
    m_module.graph().untracked([&] { enter(nullptr, false); });

    for (const auto& state : m_states) {
        state->taken = false;
    }

    m_states = std::move(states);

    for (const auto& state : m_states) {
        state->taken = true;
    }

    if (!m_chosen.empty() && find(m_chosen) == nullptr) {
        m_chosen.clear();
    }

    m_ready = false;
    // What its conditions read is found again.
    m_effect = m_module.graph().effect([this] { refresh(); }, &m_owner, &stateKey);
    m_module.graph().untracked([this] { refresh(); });
}

const std::string& StateGroup::current() const
{
    static const std::string none;

    if (!m_ready) {
        return m_chosen;
    }

    return m_current ? m_current->name : none;
}

std::shared_ptr<StateData> StateGroup::find(const std::string& name) const
{
    const auto found =
        std::find_if(m_states.begin(), m_states.end(), [&](const auto& state) { return state->name == name; });
    return found != m_states.end() ? *found : nullptr;
}

void StateGroup::unknownState(const std::string& name) const
{
    std::vector<std::string> names;

    for (const auto& state : m_states) {
        names.push_back(state->name);
    }

    const auto closest = core::compiler::closestName(name, names);
    throw NativeError("U0013",
                      names.empty()
                          ? "no state is named \"" + name + "\": `" + m_owner.observableName() + "` has no states"
                          : "no state is named \"" + name + "\"" +
                                (closest ? ": did you mean \"" + *closest + "\"?" : std::string()));
}

void StateGroup::choose(const std::string& name)
{
    if (m_ready && !name.empty() && find(name) == nullptr) {
        unknownState(name);
    }

    if (m_chosen == name) {
        return;
    }

    m_chosen = name;

    if (m_ready) {
        m_module.graph().untracked([this] { refresh(); });
    }
}

std::shared_ptr<StateData> StateGroup::evaluate()
{
    // A copy: a condition may run code.
    const auto states = m_states;

    for (const auto& state : states) {
        if (const Constant condition = state->condition.get(); !isNone(condition)) {
            if (const auto holds = call(m_module, condition); holds && asBool(*holds)) {
                return state;
            }
        }
    }

    return m_chosen.empty() ? nullptr : find(m_chosen);
}

void StateGroup::refresh()
{
    if (m_module.vm() == nullptr) {
        return;
    }

    if (m_switching) {
        m_again = true;
        return;
    }

    do {
        m_again = false;
        const auto next = evaluate();
        m_module.graph().untracked([&] {
            const bool first = !m_ready;
            enter(next, !first);

            if (first) {
                m_ready = true;

                if (!m_chosen.empty() && find(m_chosen) == nullptr) {
                    reporting(m_module, [this] { unknownState(std::exchange(m_chosen, {})); });
                    m_owner.propertyChanged(stateKey);
                }
            }
        });
    } while (m_again);
}

void StateGroup::leave()
{
    m_effect.reset();
    m_module.graph().untracked([this] { enter(nullptr, false); });
}

const TransitionData* StateGroup::transition(const std::string& from, const std::string& to) const
{
    // The most precise one: both names, the state it goes to, the one it comes from, any; then the first written.
    const TransitionData* best = nullptr;
    int bestRank = 0;

    for (const auto& candidate : m_transitions) {
        const bool fromAny = candidate->from == "*";
        const bool toAny = candidate->to == "*";

        if ((!fromAny && candidate->from != from) || (!toAny && candidate->to != to)) {
            continue;
        }

        if (const int rank = 1 + (toAny ? 0 : 2) + (fromAny ? 0 : 1); rank > bestRank) {
            best = candidate.get();
            bestRank = rank;
        }
    }

    return best;
}

void StateGroup::enter(const std::shared_ptr<StateData>& next, bool animated)
{
    if (next == m_current || m_module.vm() == nullptr) {
        return;
    }

    m_switching = true;
    struct Done
    {
        bool& switching;
        ~Done()
        {
            switching = false;
        }
    } done{m_switching};
    NativeContext& context = m_module.vm()->machine();
    const std::shared_ptr<StateData> previous = std::exchange(m_current, next);

    // The motions of the transition, by property.
    std::vector<std::pair<BindingTarget, const StateMotion*>> motions;

    if (animated) {
        const std::string none;
        const auto* chosen = transition(previous ? previous->name : none, next ? next->name : none);

        for (const auto& motion : chosen != nullptr ? chosen->motions : std::vector<std::shared_ptr<StateMotion>>{}) {
            if (auto target = targetOf(m_module, context, motion->object, motion->name)) {
                motions.emplace_back(std::move(*target), motion.get());
            }
        }
    }

    const auto motionOf = [&](const BindingTarget& target) -> std::optional<Constant> {
        for (const auto& [animatedTarget, motion] : motions) {
            if (same(animatedTarget, target)) {
                auto value = motion->function ? call(m_module, motion->motion.get()) : motion->motion.get();
                return value && !isNone(*value) ? value : std::nullopt;
            }
        }

        return std::nullopt;
    };

    // What each state changes: the changes of one property that the other has too are one change.
    struct Step
    {
        std::shared_ptr<StateChange> removed;
        std::shared_ptr<StateChange> added;
        BindingTarget target;
    };
    std::vector<Step> steps;
    const auto add = [&](const std::shared_ptr<StateData>& state, std::shared_ptr<StateChange> Step::* place) {
        for (const auto& change : state ? state->changes : std::vector<std::shared_ptr<StateChange>>{}) {
            auto target = targetOf(m_module, context, change->object, change->name);

            if (!target) {
                continue;
            }

            auto step = std::find_if(
                steps.begin(), steps.end(), [&](const Step& other) { return same(other.target, *target); });
            if (step == steps.end()) {
                step = steps.insert(steps.end(), Step{nullptr, nullptr, std::move(*target)});
            }

            // The last one written, when a state changes a property twice.
            (*step).*place = change;
        }
    };
    add(previous, &Step::removed);
    add(next, &Step::added);

    for (const Step& step : steps) {
        const auto& change = step.added ? step.added : step.removed;
        reporting(m_module, [&] {
            const Constant object = change->object.get();

            if (!step.added && overrideOf(*step.target.reactions, *step.target.key) == nullptr) {
                // Never given (an error when it was entered).
                return;
            }

            auto& layers = overridden(m_module, context, object, change->name, step.target).layers;
            const auto shown = [&] {
                return layers.empty() ? nullptr : layers.back().lock();
            };
            // Those of the items that are gone too.
            std::erase_if(layers, [](const auto& layer) { return layer.expired(); });
            const auto before = shown();
            const auto old = std::find_if(
                layers.begin(), layers.end(), [&](const auto& layer) { return layer.lock() == step.removed; });
            if (step.removed && old != layers.end()) {
                if (step.added) {
                    *old = step.added;
                }
                else {
                    layers.erase(old);
                }
            }
            else if (step.added) {
                layers.emplace_back(step.added);
            }

            if (shown() != before || before == nullptr) {
                show(m_module, context, object, change->name, step.target, motionOf(step.target));
            }
        });
    }

    m_owner.propertyChanged(stateKey);
}

void StateGroup::trace(core::common::Tracer& tracer) const
{
    for (const auto& state : m_states) {
        state->trace(tracer);
    }

    for (const auto& transition : m_transitions) {
        transition->trace(tracer);
    }
}

StateOwner stateOwnerOf(UiModule& module, const Constant& object)
{
    const auto* instance = core::common::hostInstanceOf(object);

    if (instance != nullptr && instance->klass()->isOrDerivesFrom(module.classes().item->qualifiedName())) {
        Item& item = *UiModule::itemOf(object);
        return {&item, &scriptOf(module, item).reactions, item.shared_from_this()};
    }

    if (const auto [owner, key] = windowKey(object, std::string(StateGroup::stateKey.name)); owner != nullptr) {
        auto [life, reactions] = windowReactions(object);
        return {const_cast<Observable*>(owner), reactions, std::move(life)};
    }

    return {};
}

StateGroup& statesOf(UiModule& module, const StateOwner& owner)
{
    if (!owner.reactions->states) {
        owner.reactions->states = std::make_unique<StateGroup>(module, *owner.owner);

        // U18: made in a repeater or a condition: undone with its objects.
        if (!module.making().empty()) {
            module.making().back().delegate->states.push_back({owner.life, owner.reactions});
        }
    }

    return *owner.reactions->states;
}

std::string currentState(const Reactions& reactions)
{
    return reactions.states ? reactions.states->current() : std::string();
}

void chooseState(UiModule& module, const StateOwner& owner, const std::string& name)
{
    if (!owner.reactions->states && name.empty()) {
        return;
    }

    statesOf(module, owner).choose(name);
}

// The module.

namespace {

// The data of the instances: shared with the groups.
template <typename T>
struct Held
{
    std::shared_ptr<T> data;
};

template <typename T>
Constant instanceOf(NativeContext& context, const NativeClass& klass, std::shared_ptr<T> data)
{
    return context.makeInstance(klass, std::make_shared<Held<T>>(Held<T>{std::move(data)}));
}

template <typename T>
const std::shared_ptr<T>& heldBy(const Constant& value)
{
    return hostData<Held<T>>(value)->data;
}

template <typename T>
void traceHeld(NativeClass& klass)
{
    klass.trace(
        [](const void* data, core::common::Tracer& tracer) { static_cast<const Held<T>*>(data)->data->trace(tracer); });
}

template <typename T>
std::vector<std::shared_ptr<T>> heldByAll(const Constant& list)
{
    std::vector<std::shared_ptr<T>> all;

    for (const Constant& value : asList(list)) {
        all.push_back(heldBy<T>(value));
    }

    return all;
}

template <typename T>
Constant listOf(NativeContext& context, const NativeClass& klass, const std::vector<std::shared_ptr<T>>& all)
{
    std::vector<Constant> values;

    for (const auto& data : all) {
        values.push_back(instanceOf(context, klass, data));
    }

    return context.makeList(std::move(values));
}

// `states` and `transitions` of a class of objects with states.
void addProperties(UiModule& module, const UiModule::Classes& classes, NativeClass& klass)
{
    klass.property(
        "states",
        Type::list(classes.state->type()),
        [&module, &classes](NativeContext& context, Args args) {
            const auto owner = stateOwnerOf(module, args[0]);
            const auto& group = owner.reactions->states;
            return listOf(context, *classes.state, group ? group->states() : std::vector<std::shared_ptr<StateData>>{});
        },
        [&module](NativeContext& context, Args args) {
            const auto owner = stateOwnerOf(module, args[0]);
            auto states = heldByAll<StateData>(args[1]);
            const auto current =
                owner.reactions->states ? owner.reactions->states->states() : std::vector<std::shared_ptr<StateData>>{};
            for (std::size_t index = 0; index < states.size(); ++index) {
                const auto& state = states[index];

                if ((state->taken && std::find(current.begin(), current.end(), state) == current.end()) ||
                    std::find(states.begin(), states.begin() + std::ptrdiff_t(index), state) !=
                        states.begin() + std::ptrdiff_t(index)) {
                    invalidArgument("the state \"" + state->name + "\" is already one of an item: make another one");
                }
            }

            statesOf(module, owner).setStates(context, std::move(states));
            return none();
        },
        "Its states: the first one whose condition holds is the current one, else the one of `state`; the values it "
        "gives are there while it is (docs/states.md).");
    klass.property(
        "transitions",
        Type::list(classes.transition->type()),
        [&module, &classes](NativeContext& context, Args args) {
            const auto owner = stateOwnerOf(module, args[0]);
            const auto& group = owner.reactions->states;
            return listOf(context,
                          *classes.transition,
                          group ? group->transitions() : std::vector<std::shared_ptr<TransitionData>>{});
        },
        [&module](NativeContext&, Args args) {
            statesOf(module, stateOwnerOf(module, args[0])).setTransitions(heldByAll<TransitionData>(args[1]));
            return none();
        },
        "How its properties go from a state to another: the most precise one is taken (both names, the state it goes to, "
        "the one it comes from, `*`).");
}

} // namespace

void addStates(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    const auto t = Type::typeParameter("T", "T");
    const auto propertyType = classes.property->type().withTypeArguments({t});
    const Type motionType = optional(classes.motion->type());

    // ui::Change.
    auto& change = ui.addClass("Change");
    classes.stateChange = &change;
    traceHeld<StateChange>(change);
    change.document({}, "A value that a state gives to a property (`ui::change()`).");
    const auto makeChange = [&change](StateChange::Kind kind) {
        return [&change, kind](NativeContext& context, Args args) {
            auto data = std::make_shared<StateChange>();
            data->object.set(context, args[0]);
            data->kind = kind;
            data->value.set(context, args[1]);
            return instanceOf(context, change, std::move(data));
        };
    };
    ui.add("change",
           Type::genericFunction({t}, {propertyType, t}, change.type()),
           makeChange(StateChange::Kind::Value),
           {"property", "value"});
    ui.add("change",
           Type::genericFunction({t}, {propertyType, fn({}, t)}, change.type()),
           makeChange(StateChange::Kind::Binding),
           {"property", "value"});
    ui.document("change",
                "What a `ui::State` changes: `ui::change(card.properties.opacity, 0.5)`, or a binding while the state "
                "holds: `ui::change(card.properties.width, () => window.width)`.");

    // ui::State.
    auto& state = ui.addClass("State");
    classes.state = &state;
    traceHeld<StateData>(state);
    state.constructor({STRING, Type::list(change.type()), optional(fn({}, BOOL))},
                      [&state](NativeContext& context, Args args) {
                          auto data = std::make_shared<StateData>();
                          data->name = std::string(asString(args[0]));

                          if (data->name.empty() || data->name == "*") {
                              invalidArgument("a state has a name, not \"" + data->name + "\"");
                          }

                          data->changes = heldByAll<StateChange>(args[1]);
                          data->condition.set(context, args[2]);
                          return instanceOf(context, state, std::move(data));
                      },
                      {"name", "changes", {"when", Variant()}});
    state.property(
        "name",
        STRING,
        [](NativeContext& context, Args args) {
            return context.makeString(RawString(heldBy<StateData>(args[0])->name));
        },
        {},
        "Its name, for `state` and for the transitions.");
    state.document({},
                   "A state of an item: values that some properties have while it holds, given to `states` "
                   "(docs/states.md). Leaving it, the properties have their own values and bindings again.");
    state.document(
        "init",
        "Its name, what it changes, and its condition: `ui::State(\"pressed\", "
        "[ui::change(card.properties.scale, 0.97)], when: () => area.pressed)`. Without a condition only the "
        "program chooses it (`card.state = \"wide\"`).");

    // ui::Animate.
    auto& motion = ui.addClass("Animate");
    classes.transitionMotion = &motion;
    traceHeld<StateMotion>(motion);
    motion.document({}, "The motion of a property in a transition (`ui::animate()`).");
    ui.add("animate",
           Type::genericFunction({t}, {propertyType, motionType}, motion.type()),
           [&motion](NativeContext& context, Args args) {
               auto data = std::make_shared<StateMotion>();
               data->object.set(context, args[0]);
               data->motion.set(context, args[1]);
               return instanceOf(context, motion, std::move(data));
           },
           {"property", "motion"});
    ui.document("animate",
                "How a `ui::Transition` moves a property: `ui::animate(card.properties.scale, ui::Ease(80))`.");

    // ui::Transition.
    auto& transition = ui.addClass("Transition");
    classes.transition = &transition;
    traceHeld<TransitionData>(transition);
    transition.constructor({STRING, STRING, Type::list(motion.type())},
                           [&transition](NativeContext& context, Args args) {
                               auto data = std::make_shared<TransitionData>();
                               data->from = std::string(asString(args[0]));
                               data->to = std::string(asString(args[1]));
                               data->motions = heldByAll<StateMotion>(args[2]);
                               return instanceOf(context, transition, std::move(data));
                           },
                           {"from", "to", "motions"});
    transition
        .property(
            "from",
            STRING,
            [](NativeContext& context, Args args) {
                return context.makeString(RawString(heldBy<TransitionData>(args[0])->from));
            },
            {},
            "The state it comes from, `*` for any (and for none).")
        .property(
            "to",
            STRING,
            [](NativeContext& context, Args args) {
                return context.makeString(RawString(heldBy<TransitionData>(args[0])->to));
            },
            {},
            "The state it goes to, `*` for any (and for none).");
    transition.document({},
                        "How properties go from a state to another, given to `transitions`; a property it does not "
                        "name changes at once (or as its behavior says).");
    transition.document("init",
                        "The names of the states (`*` for any) and the motions: `ui::Transition(\"*\", \"pressed\", "
                        "[ui::animate(card.properties.scale, ui::Ease(80))])`.");

    addProperties(module, classes, *classes.item);
    addProperties(module, classes, *classes.window);

    // The components. `states { a when (c) { ... } b { ... } }`: the names and the conditions, in their order.
    const auto u = Type::typeParameter("U", "U");
    const auto v = Type::typeParameter("V", "V");
    ui.add("$states",
           Type::genericFunction({t}, {t, Type::list(STRING), Type::list(optional(fn({}, BOOL)))}, NONE),
           [&module](NativeContext& context, Args args) {
               const auto& names = asList(args[1]);
               const auto& conditions = asList(args[2]);
               std::vector<std::shared_ptr<StateData>> states;

               for (std::size_t index = 0; index < names.size(); ++index) {
                   auto data = std::make_shared<StateData>();
                   data->name = std::string(asString(names[index]));
                   data->condition.set(context, conditions[index]);
                   data->taken = true;
                   states.push_back(std::move(data));
               }

               statesOf(module, stateOwnerOf(module, args[0])).addStates(std::move(states));
               return none();
           },
           {"object", "names", "conditions"});
    // A value of the state of the index (among the ones just added): the object and the property, the function of the
    // value and what it reads, as `$bind` (empty: it is constant).
    ui.add("$change",
           Type::genericFunction({t, u, v}, {t, INT, u, STRING, fn({}, v), optional(Type::list(u))}, NONE),
           [&module](NativeContext& context, Args args) {
               auto data = std::make_shared<StateChange>();
               data->object.set(context, args[2]);
               data->name = std::string(asString(args[3]));
               data->value.set(context, args[4]);
               data->kind =
                   !isNone(args[5]) && asList(args[5]).empty() ? StateChange::Kind::Once : StateChange::Kind::Binding;
               data->dependencies.set(context, args[5]);
               const StateOwner owner = stateOwnerOf(module, args[0]);
               const StateGroup& group = statesOf(module, owner);
               group.states()[std::size_t(asInt(args[1]))]->changes.push_back(std::move(data));
               return none();
           },
           {"object", "state", "target", "property", "value", "dependencies"});
    // `transitions { a -> b { ... } }`: the names of each one, from and to.
    ui.add("$transitions",
           Type::genericFunction({t}, {t, Type::list(STRING)}, NONE),
           [&module](NativeContext&, Args args) {
               const auto& names = asList(args[1]);
               std::vector<std::shared_ptr<TransitionData>> transitions;

               for (std::size_t index = 0; index + 1 < names.size(); index += 2) {
                   auto data = std::make_shared<TransitionData>();
                   data->from = std::string(asString(names[index]));
                   data->to = std::string(asString(names[index + 1]));
                   transitions.push_back(std::move(data));
               }

               statesOf(module, stateOwnerOf(module, args[0])).addTransitions(std::move(transitions));
               return none();
           },
           {"object", "names"});
    // A motion of the transition of the index: its function runs when the transition starts.
    ui.add("$animate",
           Type::genericFunction({t, u}, {t, INT, u, STRING, fn({}, motionType)}, NONE),
           [&module](NativeContext& context, Args args) {
               auto data = std::make_shared<StateMotion>();
               data->object.set(context, args[2]);
               data->name = std::string(asString(args[3]));
               data->motion.set(context, args[4]);
               data->function = true;
               const StateOwner owner = stateOwnerOf(module, args[0]);
               const StateGroup& group = statesOf(module, owner);
               group.transitions()[std::size_t(asInt(args[1]))]->motions.push_back(std::move(data));
               return none();
           },
           {"object", "transition", "target", "property", "motion"});
}

} // namespace ikizama::gui::module
