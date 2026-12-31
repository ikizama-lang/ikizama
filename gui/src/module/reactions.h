#pragma once

// U14: what a script attaches to an observable object of the module ui (an item, or a ui::Property of its own): the
// functions of its bindings and the handlers of its changes (docs/reactive.md, "From Ikizama").
//
// The function of a binding is held by the binding of the graph (so it goes when the binding breaks) and traced through
// the object while it lives: the graph is not a root of the GC, the object is reachable from the script or from a
// window. A handler of a change is an effect of the graph that reads the property and calls the function when the value
// changes; it goes with its object or when its ui::Connection is disconnected. The functions connected to a signal with
// the object as their owner are held here too: they go with it.
#include "reactive/animation.h"
#include "reactive/graph.h"

#include <ikizama/core/common/hostreference.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ikizama::gui::module {

class StateGroup;
struct PropertyOverride;

// A handler of the changes of a property (`p.onChanged(handler)`).
struct ChangeHandler
{
    std::uint64_t id = 0;
    core::common::TracedValue function;
    Effect effect;
    // U18: of a property whose value is computed (the size of a window): its object and the last value.
    core::common::TracedValue subject;
    core::common::TracedValue last;
};

// U15: a behavior of a property of the object (`behavior opacity: ui::Ease(150);`, `ui::behavior()`): how its writes are
// animated (reactive/animation.h).
struct BehaviorSlot
{
    enum class Kind : std::uint8_t {
        Real,
        Int,
        Color,
    };
    const PropertyKey* key = nullptr;
    Kind kind = Kind::Real;
    std::unique_ptr<Behavior> behavior;
    // The motion computed by a function of the program (`ui::Ease(theme.duration, theme.curve)`), followed by its effect.
    core::common::TracedValue function;
    Effect effect;
    // U16: of a transition between two states: it animates the writes of the frame it was made in (the frames ended
    // then), and those that come while it moves the property.
    std::optional<std::uint64_t> transitionOf;
    // U16: runs once the animation reaches its end, unless another write comes before (a width that goes back to the one
    // of the content).
    std::function<void()> finish;
    bool finishConnected = false;
};

struct Reactions
{
    Reactions();
    ~Reactions();
    Reactions(const Reactions&) = delete;
    Reactions& operator=(const Reactions&) = delete;

    // Held by the bindings of the graph (an expired one: the binding is gone).
    std::vector<std::weak_ptr<core::common::TracedValue>> bindings;
    std::vector<std::unique_ptr<ChangeHandler>> handlers;
    // The handlers of signals connected with this object as their owner.
    std::vector<std::shared_ptr<core::common::TracedValue>> held;
    // U15: the behaviors of its properties.
    std::vector<std::unique_ptr<BehaviorSlot>> behaviors;
    // U16: the behaviors of the transitions that run, the states of the object, the values that states give to its
    // properties (module/states.h).
    std::vector<std::unique_ptr<BehaviorSlot>> transitions;
    std::unique_ptr<StateGroup> states;
    std::vector<std::unique_ptr<PropertyOverride>> overrides;
    std::uint64_t nextId = 1;

    // The function of a new binding, traced through this object (the binding holds it).
    [[nodiscard]] std::shared_ptr<core::common::TracedValue> keepBinding(core::common::NativeContext& context,
                                                                         const core::common::Constant& function);
    // A handler of signal held by this object (the signal observes it).
    [[nodiscard]] std::shared_ptr<core::common::TracedValue> hold(core::common::NativeContext& context,
                                                                  const core::common::Constant& function);
    // A new handler of changes; its effect is set by the caller.
    ChangeHandler& addHandler(core::common::NativeContext& context, const core::common::Constant& function);
    // Removes the handler (false: already gone).
    bool removeHandler(std::uint64_t id);
    [[nodiscard]] bool hasHandler(std::uint64_t id) const;
    [[nodiscard]] bool empty() const
    {
        return bindings.empty() && handlers.empty() && held.empty() && behaviors.empty() && transitions.empty() &&
               states == nullptr && overrides.empty();
    }
    void trace(core::common::Tracer& tracer) const;
    // U15: the behavior of a property, nullptr when none.
    [[nodiscard]] BehaviorSlot* behaviorOf(const PropertyKey& key) const;
    // U16: the behavior of a transition that has the property now (its writes go to it), nullptr when none.
    [[nodiscard]] BehaviorSlot* transitionOf(const PropertyKey& key, std::uint64_t framesEnded) const;
};

} // namespace ikizama::gui::module
