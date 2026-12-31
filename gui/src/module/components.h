#pragma once

// U18: what the code of the components (the `.ikui` files, docs/ikui.md) calls: the hidden functions of the module ui
// (`$bind`, `$add`, `$repeat`, ...) and the children that the repeaters and the conditions of a tree make and remove.
//
// A repeater or a condition is a DynamicChildren of the item its objects go in: a structural effect of the graph
// (ReactiveGraph::structure()) that calls its source (the list, or the branch) and makes the objects that miss, with a
// function of the component, and removes those that are gone. The objects of an element (or of the branch) are a
// Delegate, which remembers what was made while its function ran (bindings, handlers, repeaters inside it), to undo it
// when it goes: its items may live on until the collector finds them, their bindings must not.
#include "module/reactions.h"
#include "module/support.h"
#include "reactive/graph.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui {

class Item;
class UiModule;

namespace module {

struct DynamicChildren;
class ScriptRows;

// The children that a component gives an item, in order: the items, and the repeaters and conditions among them.
struct ChildSlots
{
    struct Slot
    {
        std::weak_ptr<Item> item;
        // Instead of an item.
        std::shared_ptr<DynamicChildren> group;
    };
    std::vector<Slot> slots;

    void trace(core::common::Tracer& tracer) const;
    // The last item of them that is a child of the parent, nullptr when none.
    [[nodiscard]] Item* last(const Item& parent) const;
};

// The objects made for an element of a repeater, or for the branch of a condition.
struct Delegate
{
    core::common::TracedValue element;
    ChildSlots children;

    struct MadeBinding
    {
        // The object of the property (alive: the pointers are).
        std::weak_ptr<void> life;
        Observable* owner = nullptr;
        const PropertyKey* key = nullptr;
    };
    struct MadeHandler
    {
        std::weak_ptr<void> life;
        Reactions* reactions = nullptr;
        std::uint64_t id = 0;
    };
    std::vector<MadeBinding> bindings;
    std::vector<MadeHandler> handlers;
    std::vector<std::weak_ptr<DynamicChildren>> groups;
    // U16: the objects with states.
    struct MadeStates
    {
        std::weak_ptr<void> life;
        Reactions* reactions = nullptr;
    };
    std::vector<MadeStates> states;
    // U23: the views whose rows it made.
    std::vector<std::weak_ptr<ScriptRows>> views;
};

// Undoes what the objects of a delegate were given, and takes them out of the parent.
void removeDelegate(UiModule& module, Item& parent, Delegate& delegate);

struct DynamicChildren
{
    UiModule* module = nullptr;
    // Its owner: the item whose children it makes (the group goes with it).
    Item* parent = nullptr;
    // `() -> list<T>` or `() -> int`, and what it gave last.
    core::common::TracedValue source;
    core::common::TracedValue current;
    // `(int, T) -> none`, or a `() -> none` for each branch.
    std::vector<std::unique_ptr<core::common::TracedValue>> makers;
    bool condition = false;
    // The index is used: an element that moves is made again.
    bool indexed = false;
    std::int64_t branch = -1;
    // Its first objects are being made, with the component around them.
    bool made = false;
    // While they are, inside a delegate being made: the item they go after (what before() would look for).
    bool madeInDelegate = false;
    Item* madeAfter = nullptr;
    std::vector<std::unique_ptr<Delegate>> delegates;
    Effect effect;

    void trace(core::common::Tracer& tracer) const;
    // The effect: the objects follow the source.
    void update();
    // Its objects are removed, and what was made with them undone.
    void dispose();

private:
    void repeat(NativeContext& context, const std::vector<Constant>& elements);
    // For each of the elements from start: the index (from oldStart) of the delegate it keeps, or -1.
    [[nodiscard]] std::vector<std::ptrdiff_t> keptDelegates(std::size_t oldStart,
                                                            std::size_t oldCount,
                                                            const std::vector<Constant>& elements,
                                                            std::size_t start,
                                                            std::size_t count) const;
    void select(NativeContext& context, std::int64_t chosen);
    void make(NativeContext& context,
              std::size_t index,
              const core::common::TracedValue& maker,
              std::vector<Constant> arguments,
              Item*& last);
    [[nodiscard]] Item* before() const;
};

// The delegates being made, the innermost last (UiModule::making()).
struct Making
{
    Item* parent = nullptr;
    Delegate* delegate = nullptr;
    // The child after which the next one goes (nullptr: first).
    Item* last = nullptr;
};

// The property that a binding computes: where it is in the graph, where its function is kept, how its value is written.
struct BindingTarget
{
    Observable* owner = nullptr;
    const PropertyKey* key = nullptr;
    Reactions* reactions = nullptr;
    std::weak_ptr<void> life;
    std::function<void(NativeContext&, const Constant&)> write;
};
// Binds the target to the function: its dependencies found when it runs, or given.
void bindFunction(UiModule& module,
                  NativeContext& context,
                  const BindingTarget& target,
                  const Constant& function,
                  std::span<const ReactiveGraph::Dependency> dependencies);
// A property of an object of the host by its name: of an item, of one of its views (`item.anchors`), of an animation, of a
// window; or a ui::Property itself (the name is empty). U0005 when it cannot be bound.
[[nodiscard]] BindingTarget bindingTargetOf(UiModule& module,
                                            NativeContext& context,
                                            const Constant& object,
                                            const std::string& name);
// The dependencies given by the compiler: the objects and the names, one after the other.
[[nodiscard]] std::vector<ReactiveGraph::Dependency> dependenciesOf(UiModule& module, const Constant& given);

} // namespace module
} // namespace ikizama::gui
