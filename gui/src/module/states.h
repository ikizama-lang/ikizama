#pragma once

// U16: the states of an item (or of a window) and the transitions between them (docs/states.md). A state is a name, a
// condition and the values it gives to some properties while it holds; one state at most is current. Its values are layers
// over the ones the properties have (their base): entering a state suspends the binding of a property, or remembers its
// value, and leaving it gives them back. A transition says how the properties go from a value to the other: a behavior of
// that change only (reactive/animation.h), which a new change of state takes from where it is.
//
// The groups live in the reactions of their object (Reactions::states), the layers in the reactions of the object whose
// property they change (Reactions::overrides): two groups may change the same property, the last one that entered shows.
#include "module/reactions.h"
#include "module/support.h"
#include "reactive/graph.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui {

class UiModule;

namespace module {

struct BindingTarget;

// A property and the value a state gives it. The property: an object and its name, or a ui::Property (an empty name).
struct StateChange
{
    enum class Kind : std::uint8_t {
        // The value itself.
        Value,
        // What the function gives when the state is entered.
        Once,
        // What the function gives, followed while the state holds.
        Binding,
    };
    core::common::TracedValue object;
    std::string name;
    Kind kind = Kind::Value;
    core::common::TracedValue value;
    // A binding: what it reads (the objects and the names, one after the other); none: found when it runs.
    core::common::TracedValue dependencies;

    void trace(core::common::Tracer& tracer) const;
};

// The data of a ui::State.
struct StateData
{
    std::string name;
    // `() -> bool`; none: chosen by the program only.
    core::common::TracedValue condition;
    std::vector<std::shared_ptr<StateChange>> changes;
    // It belongs to an item (states are given to one).
    bool taken = false;

    void trace(core::common::Tracer& tracer) const;
};

// A property and the motion of its changes in a transition: a value, or the function that gives it when it starts.
struct StateMotion
{
    core::common::TracedValue object;
    std::string name;
    core::common::TracedValue motion;
    bool function = false;

    void trace(core::common::Tracer& tracer) const;
};

// The data of a ui::Transition: the names of the states, `*` for any (also the base, which has no name).
struct TransitionData
{
    std::string from;
    std::string to;
    std::vector<std::shared_ptr<StateMotion>> motions;

    void trace(core::common::Tracer& tracer) const;
};

// The values that the states give to a property, over its own.
struct PropertyOverride
{
    const PropertyKey* key = nullptr;
    // The value without the states: the binding, or the value, or back to the size of the content (a width not given).
    Effect suspended;
    core::common::TracedValue base;
    std::function<void()> reset;
    // The changes of the current states, the one that shows last (an expired one: its item is gone).
    std::vector<std::weak_ptr<StateChange>> layers;
};

class StateGroup
{
public:
    // The key of `state` in the graph.
    static constexpr PropertyKey stateKey{"state"};

    // The group of an item or of a window; its first state is entered, without a transition, at the next flush of the
    // graph (a component is complete then), or by give().
    StateGroup(UiModule& module, Observable& owner);

    StateGroup(const StateGroup&) = delete;
    StateGroup& operator=(const StateGroup&) = delete;

    // The states of a component: before the ones it has (written in an instance, they win over those of its class).
    void addStates(std::vector<std::shared_ptr<StateData>> states);
    void addTransitions(std::vector<std::shared_ptr<TransitionData>> transitions);
    // Those of a program, instead of the ones it has; the state is entered now.
    void setStates(NativeContext& context, std::vector<std::shared_ptr<StateData>> states);
    void setTransitions(std::vector<std::shared_ptr<TransitionData>> transitions)
    {
        m_transitions = std::move(transitions);
    }
    [[nodiscard]] const std::vector<std::shared_ptr<StateData>>& states() const
    {
        return m_states;
    }
    [[nodiscard]] const std::vector<std::shared_ptr<TransitionData>>& transitions() const
    {
        return m_transitions;
    }
    // The current state, empty: the base; the one chosen, before the first is entered.
    [[nodiscard]] const std::string& current() const;
    // The program chooses the state for when no condition holds (empty: the base). U0013: no state of that name.
    void choose(const std::string& name);
    // Its item goes (what a `for` or an `if` made): back to the base at once, for good.
    void leave();

    void trace(core::common::Tracer& tracer) const;

private:
    // The state that the conditions and the choice of the program give; the graph records what the conditions read.
    [[nodiscard]] std::shared_ptr<StateData> evaluate();
    void refresh();
    void enter(const std::shared_ptr<StateData>& next, bool animated);
    [[nodiscard]] std::shared_ptr<StateData> find(const std::string& name) const;
    [[nodiscard]] const TransitionData* transition(const std::string& from, const std::string& to) const;
    [[noreturn]] void unknownState(const std::string& name) const;

    UiModule& m_module;
    Observable& m_owner;
    std::vector<std::shared_ptr<StateData>> m_states;
    std::vector<std::shared_ptr<TransitionData>> m_transitions;
    std::shared_ptr<StateData> m_current;
    std::string m_chosen;
    Effect m_effect;
    // The first state was entered: the changes are animated from now on.
    bool m_ready = false;
    // A change of state runs: one asked meanwhile waits for its end.
    bool m_switching = false;
    bool m_again = false;
};

// The object of an item or of a window in the graph, and its reactions (nullptr: another value).
struct StateOwner
{
    Observable* owner = nullptr;
    Reactions* reactions = nullptr;
    std::shared_ptr<void> life;
};
[[nodiscard]] StateOwner stateOwnerOf(UiModule& module, const Constant& object);
// The group of the object, made when it has none.
[[nodiscard]] StateGroup& statesOf(UiModule& module, const StateOwner& owner);
// The current state of the object, empty for the base; `state` written by the program.
[[nodiscard]] std::string currentState(const Reactions& reactions);
void chooseState(UiModule& module, const StateOwner& owner, const std::string& name);

} // namespace module
} // namespace ikizama::gui
