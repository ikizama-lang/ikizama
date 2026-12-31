#pragma once

// U13: the reactive core (L2, docs/reactive.md), on the VM thread, without the scripts.
//
// A property known to the graph is a node: a Property<T> (reactive/property.h) or a property of an Observable (an
// item). A binding computes a property from others: its function reads them through the graph (read()), which records
// them as its dependencies (again at each evaluation: what it reads can change), or it is given its dependencies (U18:
// the compiler knows them). An effect is a binding without a property: a function run again when what it read changes.
//
// Push-pull. A write only marks: the bindings that read the property are dirty, the ones downstream of them are to be
// checked (push), and they wait in a list. They are evaluated later (pull): all of them by updateBindings() (the scene
// runs it before its layout, the VM thread before each frame), or one when its property is read. A binding to check
// first brings its dependencies up to date, then is evaluated only if one of them really changed (their versions), so
// each binding is evaluated at most once for a change, after everything it reads (a topological order, no glitch: a
// diamond is evaluated once, with both sides new). The effects run after the bindings, in flush().
//
// A binding that reads, directly or not, the property it computes is a loop: reported (ReactiveError::Loop) with the
// properties in it, and its bindings are left as they are until the next update. A write by the program to a property
// with a binding breaks the binding (as QML and Qt 6: the value written stays); the binding's own writes do not. A
// batch() of writes runs the effects once, when it ends.
//
// Memory: the nodes, the bindings and the links between them come from pools; a write in a stable state (the same
// dependencies) allocates nothing.
#include "reactive/observable.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ikizama::gui {

template <typename T>
class Property;
class Effect;

namespace reactive {

struct Binding;
struct Link;

// A property known to the graph (its value stays with its owner).
struct Node
{
    ReactiveGraph* graph = nullptr;
    // Incremented at each change: a dependency remembers the version it read.
    std::uint64_t version = 0;
    // The links of the bindings that read it.
    Link* observers = nullptr;
    // The binding that computes it, nullptr when none.
    Binding* binding = nullptr;
    // Its owner: a property of an Observable, or a Property (the pointer to the node in it).
    Observable* observable = nullptr;
    const PropertyKey* key = nullptr;
    Node** slot = nullptr;
    // The name of a Property in the messages.
    std::string name;
    // The evaluation that last recorded it as a dependency.
    std::uint64_t trackStamp = 0;
    // The live nodes of the graph.
    Node* previous = nullptr;
    Node* next = nullptr;
    // Its owner is gone (freed when the graph is no longer busy).
    bool dead = false;
};

// A binding reads a node: in the list of the dependencies of the binding and in the list of the observers of the node.
struct Link
{
    // nullptr: the node is gone (the link goes at the next evaluation of the binding).
    Node* source = nullptr;
    Binding* observer = nullptr;
    std::uint64_t version = 0;
    Link* nextDependency = nullptr;
    Link* previousObserver = nullptr;
    Link* nextObserver = nullptr;
};

enum class State : std::uint8_t {
    Clean,
    // A dependency of a dependency changed: maybe this one changes.
    Check,
    // A dependency changed.
    Dirty,
};

struct Binding
{
    // The property it computes; nullptr for an effect (and a retired binding).
    Node* target = nullptr;
    Link* dependencies = nullptr;
    // While it is evaluated: the last dependency recorded.
    Link* cursor = nullptr;
    // Computes the value and writes it to the target (unless the binding retired meanwhile).
    std::function<void(Binding&)> evaluate;
    // The handle of an effect.
    Effect* handle = nullptr;
    std::uint64_t stamp = 0;
    // The round its evaluations are counted in, and the round a loop was found in it.
    std::uint64_t round = 0;
    std::uint64_t loopRound = 0;
    std::uint32_t evaluations = 0;
    std::int32_t pendingIndex = -1;
    State state = State::Clean;
    bool effect = false;
    // U18: an effect that makes and removes objects (ReactiveGraph::structure()), and its order.
    bool structural = false;
    std::uint64_t order = 0;
    // U16: what an effect keeps up to date, for the messages (nullptr: nothing in particular).
    const Observable* subject = nullptr;
    const PropertyKey* subjectKey = nullptr;
    // Its dependencies are given, not recorded.
    bool fixed = false;
    // On the stack of the bindings being updated.
    bool updating = false;
    // Unbound: freed when the graph is no longer busy.
    bool retired = false;
    // U16: taken off its property for a while (ReactiveGraph::suspend()): not evaluated, whatever changes.
    bool suspended = false;

    // It must not write its value: what it ran broke it, or suspended it.
    [[nodiscard]] bool detached() const
    {
        return retired || suspended;
    }
    Binding* previous = nullptr;
    Binding* next = nullptr;
};

// Objects of one type in blocks, reused through a free list.
template <typename T>
class Pool
{
public:
    Pool() = default;
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;

    template <typename... Arguments>
    T* make(Arguments&&... arguments)
    {
        if (m_free == nullptr) {
            grow();
        }

        Slot* slot = m_free;
        m_free = slot->next;
        ++m_live;
        return ::new (static_cast<void*>(slot->storage)) T(std::forward<Arguments>(arguments)...);
    }
    void destroy(T* object)
    {
        object->~T();
        auto* slot = reinterpret_cast<Slot*>(object);
        slot->next = m_free;
        m_free = slot;
        --m_live;
    }
    [[nodiscard]] std::size_t live() const
    {
        return m_live;
    }
    [[nodiscard]] std::size_t blocks() const
    {
        return m_blocks.size();
    }

private:
    static constexpr std::size_t BlockSize = 128;

    union Slot {
        Slot* next;
        alignas(T) unsigned char storage[sizeof(T)];
    };

    void grow()
    {
        auto block = std::make_unique<Slot[]>(BlockSize);

        for (std::size_t index = 0; index < BlockSize; ++index) {
            block[index].next = index + 1 < BlockSize ? &block[index + 1] : m_free;
        }

        m_free = &block[0];
        m_blocks.push_back(std::move(block));
    }

    std::vector<std::unique_ptr<Slot[]>> m_blocks;
    Slot* m_free = nullptr;
    std::size_t m_live = 0;
};

} // namespace reactive

// The properties of an Observable that the graph knows.
struct NodeTable
{
    ReactiveGraph* graph = nullptr;
    std::vector<std::pair<const PropertyKey*, reactive::Node*>> nodes;
};

struct ReactiveError
{
    enum class Kind : std::uint8_t {
        // A binding reads, directly or not, the property it computes.
        Loop,
        // A binding or an effect is evaluated again and again in one update (it changes what it reads).
        NotSettling,
    };
    Kind kind = Kind::Loop;
    // U14: its code in the catalog of the GUI (gui/docs/errors.md): U0001 a loop, U0002 not settling.
    std::string code;
    // "binding loop: a.width -> b.width -> a.width".
    std::string message;
    // The properties involved, in order ("effect" for an effect).
    std::vector<std::string> properties;
};

// The handle of an effect: the effect lives while its handle does.
class Effect
{
public:
    Effect() = default;
    ~Effect();
    Effect(Effect&& other) noexcept;
    Effect& operator=(Effect&& other) noexcept;
    Effect(const Effect&) = delete;
    Effect& operator=(const Effect&) = delete;

    // Removes the effect.
    void reset();
    [[nodiscard]] bool active() const
    {
        return m_binding != nullptr;
    }
    // U23: its last run read something, whose change will run it again.
    [[nodiscard]] bool hasDependencies() const
    {
        return m_binding != nullptr && m_binding->dependencies != nullptr;
    }

private:
    friend class ReactiveGraph;
    Effect(ReactiveGraph& graph, reactive::Binding& binding);

    ReactiveGraph* m_graph = nullptr;
    reactive::Binding* m_binding = nullptr;
};

class ReactiveGraph
{
public:
    // A dependency given to a binding (U18: found by the compiler).
    class Dependency
    {
    private:
        friend class ReactiveGraph;
        explicit Dependency(reactive::Node& node) : m_node(&node)
        {
        }
        reactive::Node* m_node;
    };

    struct Statistics
    {
        std::size_t nodes = 0;
        std::size_t bindings = 0;
        std::size_t links = 0;
        // U18: the bindings whose dependencies are given.
        std::size_t givenDependencies = 0;
        // The blocks of the pools, and the capacity of the lists of the graph: what a write may have to allocate.
        std::size_t blocks = 0;
        std::size_t listCapacity = 0;
        // Evaluations of bindings and effects since the graph was made.
        std::uint64_t evaluations = 0;
    };

    // The most times a binding is evaluated in one update before it is said not to settle.
    static constexpr std::uint32_t MaximumEvaluations = 100;

    ReactiveGraph();
    ~ReactiveGraph();

    ReactiveGraph(const ReactiveGraph&) = delete;
    ReactiveGraph& operator=(const ReactiveGraph&) = delete;

    // The properties of the graph (reactive/property.h).

    // The value, up to date; inside a binding or an effect the property becomes one of its dependencies.
    template <typename T>
    const T& read(const Property<T>& property);
    // The property is computed by the function (its value converts to T), from what it reads, from now on.
    template <typename T, typename Function>
    void bind(Property<T>& property, Function function);
    // The same with its dependencies given: what the function reads is not recorded.
    template <typename T, typename Function>
    void bind(Property<T>& property, std::initializer_list<Dependency> dependencies, Function function);
    template <typename T>
    void unbind(Property<T>& property);
    template <typename T>
    [[nodiscard]] Dependency dependency(const Property<T>& property);
    // Its name in the messages (a binding loop).
    template <typename T>
    void setName(Property<T>& property, std::string name);

    // The properties of the observable objects (reactive/observable.h).

    template <typename Owner, typename T>
    T read(const std::type_identity_t<Owner>& owner, const ObservableProperty<Owner, T>& property);
    template <typename Owner, typename T, typename Function>
    void bind(std::type_identity_t<Owner>& owner, const ObservableProperty<Owner, T>& property, Function function);
    template <typename Owner, typename T, typename Function>
    void bind(std::type_identity_t<Owner>& owner,
              const ObservableProperty<Owner, T>& property,
              std::initializer_list<Dependency> dependencies,
              Function function);
    void unbind(Observable& owner, const PropertyKey& key);
    [[nodiscard]] bool hasBinding(const Observable& owner, const PropertyKey& key) const;
    // U32: the properties of observables that the binding of a property reads (none without a binding): the tools follow
    // a value back to where it comes from (the page of a StackLayout to the TabBar that chooses it).
    [[nodiscard]] std::vector<std::pair<Observable*, const PropertyKey*>> bindingSources(const Observable& owner,
                                                                                         const PropertyKey& key) const;

    // U14: the properties known by their key only (the module ui, whose values are those of the scripts). read() gives
    // what get() returns, the property brought up to date first and recorded as a dependency; the function of bindWith()
    // computes the value and writes it itself, unless its binding was detached meanwhile (`binding.detached()`: what it
    // ran broke it). A read-only property is bound too: its owner must not give it a binding.
    template <typename Get>
    auto read(const Observable& owner, const PropertyKey& key, Get get) -> decltype(get());
    void bindWith(Observable& owner,
                  const PropertyKey& key,
                  std::function<void(const reactive::Binding&)> evaluate,
                  std::span<const Dependency> dependencies = {});
    // U16: takes the binding off the property, which keeps its value, without forgetting it (a state changes the property
    // for a while): the handle holds it, inactive when the property has none. resume() gives it back (instead of the
    // binding the property has then) and computes the value again; without it the binding goes with its handle.
    [[nodiscard]] Effect suspend(Observable& owner, const PropertyKey& key);
    void resume(Effect binding, Observable& owner, const PropertyKey& key);
    // U14: the version of the property, which each change increments (it becomes known to the graph): a handler of
    // changes made now tells whether the property changed since.
    [[nodiscard]] std::uint64_t versionOf(const Observable& owner, const PropertyKey& key);
    // U14: runs the function without recording what it reads as dependencies of the binding or effect being evaluated
    // (the handler of a change, run by its effect).
    template <typename Function>
    decltype(auto) untracked(Function function);
    // U15: runs the function, whose writes do not break the bindings of the properties (an animation writes over a
    // binding, which writes again when what it reads changes).
    template <typename Function>
    decltype(auto) keepingBindings(Function function);
    // U15: a binding reads the property, or an effect (a handler of its changes) follows it.
    [[nodiscard]] bool hasObservers(const Observable& owner, const PropertyKey& key) const;
    [[nodiscard]] Dependency dependency(const Observable& owner, const PropertyKey& key);

    // An effect: the function runs at the next flush(), then again at each flush() after something it read changed.
    // U16: subject, key: what it keeps up to date, named by the messages (the object outlives the effect).
    [[nodiscard]] Effect effect(std::function<void()> function,
                                const Observable* subject = nullptr,
                                const PropertyKey* key = nullptr);
    // U18: an effect that makes and removes objects with their bindings (the repeaters and the conditions of the
    // components): run now, then again before the bindings when what it read changed, the first made first, so that no
    // binding of an object that is going is evaluated.
    void structure(Effect& handle, std::function<void()> function);
    // U23: runs an effect now when what it read changed, instead of waiting for the next flush() (someone reads what it
    // keeps up to date). Nothing while it runs.
    void refresh(const Effect& effect);

    // The writes of the function, then their bindings and effects (flush()) when the outermost batch ends; until then
    // the effects wait (a flush() inside only updates the bindings).
    template <typename Function>
    void batch(Function function);

    // U31: every binding (not the effects) is evaluated again at the next update, whatever it read: the code of its
    // function changed (the hot reload of the scripts). Not while the graph is updating.
    void reevaluateBindings();
    // Evaluates the bindings waiting (dirty or to check). Nothing while the graph is already updating.
    void updateBindings();
    // updateBindings(), then the effects waiting, until nothing waits.
    void flush();
    [[nodiscard]] bool hasPendingBindings() const
    {
        return m_pendingBindingCount > 0;
    }
    [[nodiscard]] bool hasPending() const
    {
        return m_pendingBindingCount > 0 || m_pendingEffectCount > 0;
    }
    // Called when something starts to wait after nothing did (the VM thread asks for a frame).
    void setOnScheduled(std::function<void()> onScheduled)
    {
        m_onScheduled = std::move(onScheduled);
    }
    // A loop or a binding that does not settle (the log of the application; the module ui reports them).
    void setOnError(std::function<void(const ReactiveError&)> onError)
    {
        m_onError = std::move(onError);
    }
    // A binding or an effect is being evaluated.
    [[nodiscard]] bool isEvaluating() const
    {
        return m_current != nullptr;
    }
    // The graph is updating (updateBindings() and flush() would do nothing).
    [[nodiscard]] bool isUpdating() const
    {
        return m_processing || m_current != nullptr;
    }
    [[nodiscard]] Statistics statistics() const;

private:
    template <typename T>
    friend class Property;
    friend class Observable;
    friend class Effect;

    class Operation;
    struct Frame
    {
        reactive::Binding* binding;
        reactive::Link* link;
    };

    using Evaluate = std::function<void(reactive::Binding&)>;

    reactive::Node& makeNode();
    template <typename T>
    reactive::Node& nodeOf(const Property<T>& property);
    reactive::Node& nodeOf(const Observable& owner, const PropertyKey& key);
    [[nodiscard]] reactive::Node* findNode(const Observable& owner, const PropertyKey& key) const;
    void attach(reactive::Node& node, Evaluate evaluate, std::span<const Dependency> dependencies);
    void retire(reactive::Binding& binding);
    void destroyBinding(reactive::Binding& binding);
    void release(reactive::Node& node);
    void releaseAll(Observable& owner);
    void finishOperation();

    // A read: brings the node up to date (from outside an update: refresh()), then records it as a dependency.
    void pull(reactive::Node& node);
    void refresh(reactive::Node& node);
    void track(reactive::Node& node);
    // A write: the node changed, or the program wrote it (a binding breaks).
    void changed(reactive::Node& node);
    void written(reactive::Node& node);
    void changed(const Observable& owner, const PropertyKey& key);
    void written(const Observable& owner, const PropertyKey& key);
    // U29: Observable::settleProperty().
    void settle(const Observable& owner, const PropertyKey& key);

    void dirty(reactive::Binding& binding);
    void propagate(reactive::Binding& binding);
    [[nodiscard]] std::vector<reactive::Binding*>& pendingList(const reactive::Binding& binding);
    void processStructures();
    void enqueue(reactive::Binding& binding);
    void dequeue(reactive::Binding& binding);
    void processBindings();
    void processEffects();
    void scheduleLeft();
    void update(reactive::Binding& binding);
    void evaluate(reactive::Binding& binding);
    void finish(reactive::Binding& binding);
    void trimDependencies(reactive::Binding& binding);
    [[nodiscard]] bool readUpToDate(const reactive::Binding& binding) const;
    void unlinkObserver(reactive::Link& link);
    void loop(reactive::Binding& binding);
    void notSettling(reactive::Binding& binding);
    void report(ReactiveError error);
    [[nodiscard]] std::string nameOf(const reactive::Node& node) const;
    [[nodiscard]] std::string nameOf(const reactive::Binding& binding) const;

    reactive::Pool<reactive::Node> m_nodes;
    reactive::Pool<reactive::Binding> m_bindings;
    reactive::Pool<reactive::Link> m_links;
    reactive::Node* m_firstNode = nullptr;
    reactive::Binding* m_firstBinding = nullptr;

    // The bindings and the effects waiting (nullptr: one that left the list).
    std::vector<reactive::Binding*> m_pendingBindings;
    std::vector<reactive::Binding*> m_pendingEffects;
    // U18: counted with the bindings.
    std::vector<reactive::Binding*> m_pendingStructures;
    // The structures usually wait in the order they were made (a repeater makes its delegates in a row): then the
    // earliest is the first one left, from m_structureStart (the ones before it are done), not found by a search.
    bool m_structuresSorted = true;
    std::size_t m_structureStart = 0;
    std::uint64_t m_lastStructureOrder = 0;
    std::uint64_t m_nextOrder = 1;
    std::size_t m_pendingBindingCount = 0;
    std::size_t m_pendingEffectCount = 0;
    // Scratch of the push, and the stack of the pull: the frames of the bindings checked, and every binding being
    // updated (checked or evaluated), in order (a loop is a part of it).
    std::vector<reactive::Binding*> m_marks;
    std::vector<Frame> m_frames;
    std::vector<reactive::Binding*> m_updating;
    // What goes when the graph is no longer busy.
    std::vector<reactive::Binding*> m_retired;
    std::vector<reactive::Node*> m_deadNodes;

    reactive::Binding* m_current = nullptr;
    // U15: keepingBindings() runs (its depth).
    int m_keepingBindings = 0;
    std::uint64_t m_stamp = 0;
    // An operation from outside (a flush, a read) is a round: a loop found in it is not looked at again in it.
    std::uint64_t m_round = 0;
    std::uint64_t m_evaluations = 0;
    int m_busy = 0;
    int m_batchDepth = 0;
    bool m_processing = false;
    bool m_destroying = false;
    std::function<void()> m_onScheduled;
    std::function<void(const ReactiveError&)> m_onError;
};

// The graph's operations from outside: busy while they run, the retired bindings freed at the end.
class ReactiveGraph::Operation
{
public:
    explicit Operation(ReactiveGraph& graph) : m_graph(graph)
    {
        if (m_graph.m_busy++ == 0) {
            ++m_graph.m_round;
        }
    }
    ~Operation()
    {
        if (--m_graph.m_busy == 0) {
            m_graph.finishOperation();
        }
    }
    Operation(const Operation&) = delete;
    Operation& operator=(const Operation&) = delete;

private:
    ReactiveGraph& m_graph;
};

template <typename Owner, typename T>
T ReactiveGraph::read(const std::type_identity_t<Owner>& owner, const ObservableProperty<Owner, T>& property)
{
    static_assert(std::is_base_of_v<Observable, Owner>);
    const Observable& observable = owner;

    if (m_current == nullptr && observable.m_nodes == nullptr) {
        return property.get(owner);
    }

    Operation operation(*this);
    reactive::Node* node = m_current != nullptr ? &nodeOf(observable, property) : findNode(observable, property);

    if (node != nullptr) {
        pull(*node);
    }

    // Read before it is recorded: reading may change it (an implicit size measured).
    T value = property.get(owner);

    if (node != nullptr) {
        track(*node);
    }

    return value;
}

template <typename Get>
auto ReactiveGraph::read(const Observable& owner, const PropertyKey& key, Get get) -> decltype(get())
{
    if (m_current == nullptr && owner.m_nodes == nullptr) {
        return get();
    }

    Operation operation(*this);
    reactive::Node* node = m_current != nullptr ? &nodeOf(owner, key) : findNode(owner, key);

    if (node != nullptr) {
        pull(*node);
    }

    auto value = get();

    if (node != nullptr) {
        track(*node);
    }

    return value;
}

template <typename Function>
decltype(auto) ReactiveGraph::untracked(Function function)
{
    reactive::Binding* const outer = m_current;
    m_current = nullptr;
    struct Restore
    {
        ReactiveGraph& graph;
        reactive::Binding* outer;
        ~Restore()
        {
            graph.m_current = outer;
        }
    } restore{*this, outer};
    return function();
}

template <typename Function>
decltype(auto) ReactiveGraph::keepingBindings(Function function)
{
    ++m_keepingBindings;
    struct Restore
    {
        ReactiveGraph& graph;
        ~Restore()
        {
            --graph.m_keepingBindings;
        }
    } restore{*this};
    return function();
}

template <typename Owner, typename T, typename Function>
void ReactiveGraph::bind(std::type_identity_t<Owner>& owner,
                         const ObservableProperty<Owner, T>& property,
                         Function function)
{
    bind<Owner, T, Function>(owner, property, {}, std::move(function));
}

template <typename Owner, typename T, typename Function>
void ReactiveGraph::bind(std::type_identity_t<Owner>& owner,
                         const ObservableProperty<Owner, T>& property,
                         std::initializer_list<Dependency> dependencies,
                         Function function)
{
    static_assert(std::is_base_of_v<Observable, Owner>);

    if (property.set == nullptr) {
        throw std::logic_error("a read-only property cannot be bound");
    }

    Owner* target = &owner;
    const ObservableProperty<Owner, T>* key = &property;
    attach(
        nodeOf(owner, property),
        [target, key, function = std::move(function)](reactive::Binding& self) mutable {
            T value = function();

            if (!self.detached()) {
                key->set(*target, std::move(value));
            }
        },
        dependencies);
}

template <typename Function>
void ReactiveGraph::batch(Function function)
{
    ++m_batchDepth;

    try {
        function();
    } catch (...) {
        --m_batchDepth;
        throw;
    }

    if (--m_batchDepth == 0) {
        flush();
    }
}

} // namespace ikizama::gui
