#include "reactive/graph.h"

#include <algorithm>

namespace ikizama::gui {

using reactive::Binding;
using reactive::Link;
using reactive::Node;
using reactive::State;

// Observable.

Observable::~Observable()
{
    if (m_nodes != nullptr) {
        m_nodes->graph->releaseAll(*this);
    }
}

void Observable::changed(const PropertyKey& key)
{
    m_nodes->graph->changed(*this, key);
}

void Observable::written(const PropertyKey& key)
{
    m_nodes->graph->written(*this, key);
}

void Observable::settle(const PropertyKey& key) const
{
    m_nodes->graph->settle(*this, key);
}

std::vector<std::string_view> Observable::boundProperties() const
{
    std::vector<std::string_view> names;

    if (m_nodes != nullptr) {
        for (const auto& [key, node] : m_nodes->nodes) {
            if (node->binding != nullptr) {
                names.push_back(key->name);
            }
        }
    }

    return names;
}

// Effect.

Effect::Effect(ReactiveGraph& graph, Binding& binding) : m_graph(&graph), m_binding(&binding)
{
    binding.handle = this;
}

Effect::~Effect()
{
    reset();
}

Effect::Effect(Effect&& other) noexcept : m_graph(other.m_graph), m_binding(other.m_binding)
{
    other.m_graph = nullptr;
    other.m_binding = nullptr;

    if (m_binding != nullptr) {
        m_binding->handle = this;
    }
}

Effect& Effect::operator=(Effect&& other) noexcept
{
    if (this != &other) {
        reset();
        m_graph = other.m_graph;
        m_binding = other.m_binding;
        other.m_graph = nullptr;
        other.m_binding = nullptr;

        if (m_binding != nullptr) {
            m_binding->handle = this;
        }
    }

    return *this;
}

void Effect::reset()
{
    if (m_binding != nullptr) {
        m_binding->handle = nullptr;
        m_graph->retire(*m_binding);
        m_binding = nullptr;
        m_graph = nullptr;
    }
}

// The graph.

ReactiveGraph::ReactiveGraph() = default;

ReactiveGraph::~ReactiveGraph()
{
    m_destroying = true;

    // The owners that outlive the graph forget their nodes first: what the functions of the bindings hold may be such
    // an owner, destroyed with them.
    for (Node* node = m_firstNode; node != nullptr; node = node->next) {
        if (node->observable != nullptr && node->observable->m_nodes != nullptr) {
            delete node->observable->m_nodes;
            node->observable->m_nodes = nullptr;
        }

        if (node->slot != nullptr) {
            *node->slot = nullptr;
        }
    }

    for (Binding* binding = m_firstBinding; binding != nullptr; binding = binding->next) {
        if (binding->handle != nullptr) {
            binding->handle->m_binding = nullptr;
            binding->handle->m_graph = nullptr;
        }
    }

    while (m_firstBinding != nullptr) {
        Binding* binding = m_firstBinding;
        m_firstBinding = binding->next;
        // Moved out first: what it holds may come back to the graph while it goes.
        Evaluate evaluate = std::move(binding->evaluate);
        m_bindings.destroy(binding);
    }

    while (m_firstNode != nullptr) {
        Node* node = m_firstNode;
        m_firstNode = node->next;
        m_nodes.destroy(node);
    }
}

ReactiveGraph::Statistics ReactiveGraph::statistics() const
{
    Statistics statistics;
    statistics.nodes = m_nodes.live();
    statistics.bindings = m_bindings.live();
    statistics.links = m_links.live();

    for (const Binding* binding = m_firstBinding; binding != nullptr; binding = binding->next) {
        statistics.givenDependencies += binding->fixed ? 1 : 0;
    }

    statistics.blocks = m_nodes.blocks() + m_bindings.blocks() + m_links.blocks();
    statistics.listCapacity = m_pendingBindings.capacity() + m_pendingEffects.capacity() +
                              m_pendingStructures.capacity() + m_marks.capacity() + m_frames.capacity() +
                              m_updating.capacity() + m_retired.capacity() + m_deadNodes.capacity();
    statistics.evaluations = m_evaluations;
    return statistics;
}

Node& ReactiveGraph::makeNode()
{
    Node* node = m_nodes.make();
    node->graph = this;
    node->next = m_firstNode;

    if (m_firstNode != nullptr) {
        m_firstNode->previous = node;
    }

    m_firstNode = node;
    return *node;
}

Node& ReactiveGraph::nodeOf(const Observable& owner, const PropertyKey& key)
{
    if (owner.m_nodes == nullptr) {
        owner.m_nodes = new NodeTable{this, {}};
    }
    else if (owner.m_nodes->graph != this) {
        throw std::logic_error("an object is in another reactive graph");
    }

    for (const auto& [nodeKey, node] : owner.m_nodes->nodes) {
        if (nodeKey == &key) {
            return *node;
        }
    }

    Node& node = makeNode();
    node.observable = const_cast<Observable*>(&owner);
    node.key = &key;
    owner.m_nodes->nodes.emplace_back(&key, &node);
    return node;
}

Node* ReactiveGraph::findNode(const Observable& owner, const PropertyKey& key) const
{
    if (owner.m_nodes == nullptr) {
        return nullptr;
    }

    for (const auto& [nodeKey, node] : owner.m_nodes->nodes) {
        if (nodeKey == &key) {
            return node;
        }
    }

    return nullptr;
}

void ReactiveGraph::unbind(Observable& owner, const PropertyKey& key)
{
    if (Node* node = findNode(owner, key); node != nullptr && node->binding != nullptr) {
        retire(*node->binding);
    }
}

bool ReactiveGraph::hasBinding(const Observable& owner, const PropertyKey& key) const
{
    const Node* node = findNode(owner, key);
    return node != nullptr && node->binding != nullptr;
}

std::vector<std::pair<Observable*, const PropertyKey*>> ReactiveGraph::bindingSources(const Observable& owner,
                                                                                      const PropertyKey& key) const
{
    std::vector<std::pair<Observable*, const PropertyKey*>> sources;
    const Node* node = findNode(owner, key);

    if (node == nullptr || node->binding == nullptr) {
        return sources;
    }

    for (const Link* link = node->binding->dependencies; link != nullptr; link = link->nextDependency) {
        if (link->source != nullptr && !link->source->dead && link->source->observable != nullptr &&
            link->source->key != nullptr) {
            sources.emplace_back(link->source->observable, link->source->key);
        }
    }

    return sources;
}

void ReactiveGraph::bindWith(Observable& owner,
                             const PropertyKey& key,
                             std::function<void(const reactive::Binding&)> evaluate,
                             std::span<const Dependency> dependencies)
{
    attach(nodeOf(owner, key), [evaluate = std::move(evaluate)](Binding& self) { evaluate(self); }, dependencies);
}

Effect ReactiveGraph::suspend(Observable& owner, const PropertyKey& key)
{
    Node* node = findNode(owner, key);

    if (node == nullptr || node->binding == nullptr) {
        return {};
    }

    Binding& binding = *node->binding;
    dequeue(binding);
    binding.state = State::Clean;
    binding.suspended = true;
    binding.target = nullptr;
    node->binding = nullptr;
    return Effect(*this, binding);
}

void ReactiveGraph::resume(Effect handle, Observable& owner, const PropertyKey& key)
{
    Binding* binding = handle.m_binding;

    if (binding == nullptr || !binding->suspended || binding->retired) {
        return;
    }

    // Its property holds it again, not the handle.
    binding->handle = nullptr;
    handle.m_binding = nullptr;
    handle.m_graph = nullptr;
    Node& node = nodeOf(owner, key);

    if (node.binding != nullptr) {
        retire(*node.binding);
    }

    binding->suspended = false;
    binding->target = &node;
    node.binding = binding;
    dirty(*binding);
}

std::uint64_t ReactiveGraph::versionOf(const Observable& owner, const PropertyKey& key)
{
    return nodeOf(owner, key).version;
}

ReactiveGraph::Dependency ReactiveGraph::dependency(const Observable& owner, const PropertyKey& key)
{
    return Dependency(nodeOf(owner, key));
}

Effect ReactiveGraph::effect(std::function<void()> function, const Observable* subject, const PropertyKey* key)
{
    Binding* binding = m_bindings.make();
    binding->effect = true;
    binding->subject = subject;
    binding->subjectKey = key;
    binding->evaluate = [function = std::move(function)](Binding&) {
        function();
    };
    binding->next = m_firstBinding;

    if (m_firstBinding != nullptr) {
        m_firstBinding->previous = binding;
    }

    m_firstBinding = binding;
    dirty(*binding);
    return Effect(*this, *binding);
}

void ReactiveGraph::structure(Effect& handle, std::function<void()> function)
{
    Binding* binding = m_bindings.make();
    binding->effect = true;
    binding->structural = true;
    binding->order = m_nextOrder++;
    binding->evaluate = [function = std::move(function)](Binding&) {
        function();
    };
    binding->next = m_firstBinding;

    if (m_firstBinding != nullptr) {
        m_firstBinding->previous = binding;
    }

    m_firstBinding = binding;
    // The handle first: what the function makes may remove it.
    handle = Effect(*this, *binding);
    Operation operation(*this);
    binding->state = State::Dirty;
    update(*binding);
}

void ReactiveGraph::refresh(const Effect& effect)
{
    Binding* binding = effect.m_binding;

    if (binding != nullptr && binding->state != State::Clean && !binding->updating && !binding->detached()) {
        Operation operation(*this);
        update(*binding);
    }
}

void ReactiveGraph::attach(Node& node, Evaluate evaluate, std::span<const Dependency> dependencies)
{
    if (node.binding != nullptr) {
        retire(*node.binding);
    }

    Binding* binding = m_bindings.make();
    binding->target = &node;
    binding->evaluate = std::move(evaluate);
    binding->next = m_firstBinding;

    if (m_firstBinding != nullptr) {
        m_firstBinding->previous = binding;
    }

    m_firstBinding = binding;
    node.binding = binding;

    if (dependencies.size() > 0) {
        binding->fixed = true;
        Link* last = nullptr;

        for (const Dependency& dependency : dependencies) {
            Node& source = *dependency.m_node;

            if (source.graph != this) {
                throw std::logic_error("a dependency is in another reactive graph");
            }

            Link* link = m_links.make();
            link->source = &source;
            link->observer = binding;
            link->version = source.version;
            (last != nullptr ? last->nextDependency : binding->dependencies) = link;
            last = link;
            link->nextObserver = source.observers;

            if (source.observers != nullptr) {
                source.observers->previousObserver = link;
            }

            source.observers = link;
        }
    }

    // Dirty: evaluated at the next update, or when its property is read.
    dirty(*binding);
}

void ReactiveGraph::retire(Binding& binding)
{
    if (binding.retired) {
        return;
    }

    dequeue(binding);
    binding.retired = true;
    binding.state = State::Clean;

    if (binding.target != nullptr) {
        if (binding.target->binding == &binding) {
            binding.target->binding = nullptr;
        }

        binding.target = nullptr;
    }

    if (m_busy > 0) {
        m_retired.push_back(&binding);
    }
    else {
        destroyBinding(binding);
    }
}

void ReactiveGraph::destroyBinding(Binding& binding)
{
    for (Link* link = binding.dependencies; link != nullptr;) {
        Link* next = link->nextDependency;
        unlinkObserver(*link);
        m_links.destroy(link);
        link = next;
    }

    binding.dependencies = nullptr;

    if (binding.previous != nullptr) {
        binding.previous->next = binding.next;
    }
    else {
        m_firstBinding = binding.next;
    }

    if (binding.next != nullptr) {
        binding.next->previous = binding.previous;
    }

    // What the function holds goes last, when the binding is no longer in the graph.
    Evaluate evaluate = std::move(binding.evaluate);
    m_bindings.destroy(&binding);
}

void ReactiveGraph::release(Node& node)
{
    if (m_destroying) {
        return;
    }

    if (node.binding != nullptr) {
        retire(*node.binding);
    }

    // The bindings that read it keep their links without a source until their next evaluation.
    for (Link* link = node.observers; link != nullptr; link = link->nextObserver) {
        link->source = nullptr;
    }

    node.observers = nullptr;
    node.observable = nullptr;
    node.slot = nullptr;
    node.dead = true;

    if (m_busy > 0) {
        m_deadNodes.push_back(&node);
        return;
    }

    if (node.previous != nullptr) {
        node.previous->next = node.next;
    }
    else {
        m_firstNode = node.next;
    }

    if (node.next != nullptr) {
        node.next->previous = node.previous;
    }

    m_nodes.destroy(&node);
}

void ReactiveGraph::releaseAll(Observable& owner)
{
    NodeTable* table = owner.m_nodes;
    owner.m_nodes = nullptr;

    for (const auto& entry : table->nodes) {
        release(*entry.second);
    }

    delete table;
}

void ReactiveGraph::finishOperation()
{
    // Busy again while what goes goes: the functions released may release more.
    ++m_busy;

    for (std::size_t index = 0; index < m_retired.size(); ++index) {
        destroyBinding(*m_retired[index]);
    }

    m_retired.clear();
    --m_busy;

    for (Node* node : m_deadNodes) {
        if (node->previous != nullptr) {
            node->previous->next = node->next;
        }
        else {
            m_firstNode = node->next;
        }

        if (node->next != nullptr) {
            node->next->previous = node->previous;
        }

        m_nodes.destroy(node);
    }

    m_deadNodes.clear();
}

void ReactiveGraph::unlinkObserver(Link& link)
{
    if (link.source == nullptr) {
        return;
    }

    if (link.previousObserver != nullptr) {
        link.previousObserver->nextObserver = link.nextObserver;
    }
    else {
        link.source->observers = link.nextObserver;
    }

    if (link.nextObserver != nullptr) {
        link.nextObserver->previousObserver = link.previousObserver;
    }

    link.source = nullptr;
}

// The writes (push).

void ReactiveGraph::changed(const Observable& owner, const PropertyKey& key)
{
    if (Node* node = findNode(owner, key); node != nullptr) {
        changed(*node);
    }
}

void ReactiveGraph::written(const Observable& owner, const PropertyKey& key)
{
    if (Node* node = findNode(owner, key); node != nullptr) {
        written(*node);
    }
}

void ReactiveGraph::settle(const Observable& owner, const PropertyKey& key)
{
    const Node* node = findNode(owner, key);

    if (node != nullptr && node->binding != nullptr && node->binding->state != State::Clean) {
        (void)untracked([&] { return read(owner, key, [] { return 0; }); });
    }
}

bool ReactiveGraph::hasObservers(const Observable& owner, const PropertyKey& key) const
{
    const Node* node = findNode(owner, key);
    return node != nullptr && node->observers != nullptr;
}

void ReactiveGraph::changed(Node& node)
{
    ++node.version;

    for (Link* link = node.observers; link != nullptr; link = link->nextObserver) {
        dirty(*link->observer);
    }
}

void ReactiveGraph::written(Node& node)
{
    // A write by the program breaks the binding; the binding's own does not, nor an animation's (U15).
    if (node.binding != nullptr && node.binding != m_current && m_keepingBindings == 0) {
        retire(*node.binding);
    }
}

void ReactiveGraph::reevaluateBindings()
{
    if (isUpdating()) {
        return;
    }

    for (Binding* binding = m_firstBinding; binding != nullptr; binding = binding->next) {
        if (!binding->effect && binding->target != nullptr) {
            dirty(*binding);
        }
    }
}

void ReactiveGraph::dirty(Binding& binding)
{
    if (binding.detached() || binding.state == State::Dirty) {
        return;
    }

    const bool clean = binding.state == State::Clean;
    binding.state = State::Dirty;
    enqueue(binding);

    if (clean) {
        propagate(binding);
    }
}

void ReactiveGraph::propagate(Binding& from)
{
    // The bindings downstream are to be checked (a check already marked its own downstream).
    m_marks.push_back(&from);

    while (!m_marks.empty()) {
        Binding* binding = m_marks.back();
        m_marks.pop_back();

        if (binding->target == nullptr) {
            continue;
        }

        for (Link* link = binding->target->observers; link != nullptr; link = link->nextObserver) {
            Binding& observer = *link->observer;

            if (observer.detached() || observer.state != State::Clean) {
                continue;
            }

            observer.state = State::Check;
            enqueue(observer);
            m_marks.push_back(&observer);
        }
    }
}

std::vector<Binding*>& ReactiveGraph::pendingList(const Binding& binding)
{
    return binding.structural ? m_pendingStructures : binding.effect ? m_pendingEffects : m_pendingBindings;
}

void ReactiveGraph::enqueue(Binding& binding)
{
    if (binding.pendingIndex >= 0) {
        return;
    }

    const bool quiet = !hasPending();
    std::vector<Binding*>& list = pendingList(binding);
    binding.pendingIndex = std::int32_t(list.size());
    list.push_back(&binding);

    if (binding.structural) {
        if (binding.order < m_lastStructureOrder) {
            m_structuresSorted = false;
        }

        m_lastStructureOrder = binding.order;
    }

    ++(binding.effect && !binding.structural ? m_pendingEffectCount : m_pendingBindingCount);

    if (quiet && !m_processing && m_onScheduled) {
        m_onScheduled();
    }
}

void ReactiveGraph::dequeue(Binding& binding)
{
    if (binding.pendingIndex < 0) {
        return;
    }

    pendingList(binding)[std::size_t(binding.pendingIndex)] = nullptr;
    binding.pendingIndex = -1;
    --(binding.effect && !binding.structural ? m_pendingEffectCount : m_pendingBindingCount);
}

// The updates (pull).

void ReactiveGraph::updateBindings()
{
    if (m_pendingBindingCount == 0 || m_processing || m_current != nullptr) {
        return;
    }

    Operation operation(*this);
    m_processing = true;
    struct Reset
    {
        bool& processing;
        ~Reset()
        {
            processing = false;
        }
    } reset{m_processing};
    processBindings();
    scheduleLeft();
}

void ReactiveGraph::flush()
{
    if (!hasPending() || m_processing || m_current != nullptr) {
        return;
    }

    Operation operation(*this);
    m_processing = true;
    struct Reset
    {
        bool& processing;
        ~Reset()
        {
            processing = false;
        }
    } reset{m_processing};

    for (;;) {
        processBindings();

        if (m_batchDepth > 0 || m_pendingEffectCount == 0) {
            break;
        }

        processEffects();

        if (!hasPending()) {
            break;
        }
    }

    scheduleLeft();
}

void ReactiveGraph::scheduleLeft()
{
    // What started to wait while the graph was updating (the effects after updateBindings()) asks for its frame; the
    // effects held by a batch wait for its end.
    if (m_onScheduled && (m_pendingBindingCount > 0 || (m_pendingEffectCount > 0 && m_batchDepth == 0))) {
        m_onScheduled();
    }
}

void ReactiveGraph::processBindings()
{
    processStructures();

    // The list grows while it is walked: a binding dirty again goes at its end.
    for (std::size_t index = 0; index < m_pendingBindings.size(); ++index) {
        if (!m_pendingStructures.empty()) {
            processStructures();
        }

        if (Binding* binding = m_pendingBindings[index]; binding != nullptr) {
            update(*binding);
        }
    }

    if (m_pendingBindingCount == 0) {
        m_pendingBindings.clear();
    }
}

void ReactiveGraph::processStructures()
{
    for (;;) {
        // The earliest one first: the ones it makes or removes are after it.
        while (m_structureStart < m_pendingStructures.size() && m_pendingStructures[m_structureStart] == nullptr) {
            ++m_structureStart;
        }

        Binding* first = nullptr;

        if (m_structuresSorted) {
            if (m_structureStart < m_pendingStructures.size()) {
                first = m_pendingStructures[m_structureStart];
            }
        }
        else {
            for (std::size_t index = m_structureStart; index < m_pendingStructures.size(); ++index) {
                Binding* binding = m_pendingStructures[index];

                if (binding != nullptr && (first == nullptr || binding->order < first->order)) {
                    first = binding;
                }
            }
        }

        if (first == nullptr) {
            m_pendingStructures.clear();
            m_structuresSorted = true;
            m_structureStart = 0;
            m_lastStructureOrder = 0;
            return;
        }

        update(*first);
    }
}

void ReactiveGraph::processEffects()
{
    for (std::size_t index = 0; index < m_pendingEffects.size(); ++index) {
        if (Binding* effect = m_pendingEffects[index]; effect != nullptr) {
            update(*effect);
        }
    }

    if (m_pendingEffectCount == 0) {
        m_pendingEffects.clear();
    }
}

void ReactiveGraph::refresh(Node& node)
{
    Operation operation(*this);
    pull(node);
}

void ReactiveGraph::pull(Node& node)
{
    Binding* binding = node.binding;

    if (binding == nullptr) {
        return;
    }

    if (binding->updating) {
        // It is being updated, below: what it computes depends on itself.
        loop(*binding);
        return;
    }

    if (binding->state != State::Clean) {
        update(*binding);
    }
}

void ReactiveGraph::track(Node& node)
{
    Binding* binding = m_current;

    if (binding == nullptr || binding->fixed || binding->retired || node.trackStamp == binding->stamp) {
        return;
    }

    // The stamps grow: a later one than the binding's is of an evaluation inside it.
    const bool readInside = node.trackStamp > binding->stamp;
    node.trackStamp = binding->stamp;
    Link*& place = binding->cursor != nullptr ? binding->cursor->nextDependency : binding->dependencies;
    Link* expected = place;

    // The same dependency as in the last evaluation, in the same order: nothing to allocate.
    if (expected != nullptr && expected->source == &node) {
        expected->version = node.version;
        binding->cursor = expected;
        return;
    }

    // Maybe read already in this evaluation, before an evaluation inside it recorded the node (otherwise the stamp
    // would be the binding's): looked for only then, the reads that moved (an item removed from a list) stay linear.
    if (readInside) {
        for (Link* link = binding->dependencies; link != expected; link = link->nextDependency) {
            if (link->source == &node) {
                link->version = node.version;
                return;
            }
        }
    }

    Link* link = m_links.make();
    link->source = &node;
    link->observer = binding;
    link->version = node.version;
    link->nextDependency = expected;
    place = link;
    binding->cursor = link;
    link->nextObserver = node.observers;

    if (node.observers != nullptr) {
        node.observers->previousObserver = link;
    }

    node.observers = link;
}

void ReactiveGraph::update(Binding& root)
{
    if (root.retired || root.updating) {
        return;
    }

    const std::size_t base = m_frames.size();
    const std::size_t updatingBase = m_updating.size();
    // An error of a function leaves the stack as it was.
    struct Unwind
    {
        ReactiveGraph& graph;
        std::size_t base;
        std::size_t updatingBase;
        ~Unwind()
        {
            graph.m_frames.resize(base);

            for (std::size_t index = updatingBase; index < graph.m_updating.size(); ++index) {
                graph.m_updating[index]->updating = false;
            }

            graph.m_updating.resize(updatingBase);
        }
    } unwind{*this, base, updatingBase};

    root.updating = true;
    m_updating.push_back(&root);
    m_frames.push_back({&root, root.dependencies});

    while (m_frames.size() > base) {
        Binding& binding = *m_frames.back().binding;

        if (binding.retired || binding.loopRound == m_round) {
            // Left as it is until the next round (a loop in it was reported).
            binding.state = State::Clean;
            finish(binding);
            continue;
        }

        if (binding.state == State::Check) {
            bool descended = false;

            for (Link* link = m_frames.back().link; link != nullptr; link = link->nextDependency) {
                m_frames.back().link = link;
                Node* source = link->source;

                if (source == nullptr) {
                    // Gone: it changes nothing until the next evaluation drops it.
                    continue;
                }

                Binding* upstream = source->binding;

                if (upstream != nullptr && upstream->state != State::Clean && !upstream->retired &&
                    upstream->loopRound != m_round) {
                    if (upstream->updating) {
                        loop(*upstream);
                    }
                    else {
                        // Brought up to date first, then this link is looked at again.
                        upstream->updating = true;
                        m_updating.push_back(upstream);
                        m_frames.push_back({upstream, upstream->dependencies});
                        descended = true;
                        break;
                    }
                }

                if (link->version != source->version) {
                    binding.state = State::Dirty;
                    break;
                }
            }

            if (descended) {
                continue;
            }

            if (binding.state == State::Check) {
                binding.state = State::Clean;
            }
        }

        if (binding.state == State::Dirty) {
            evaluate(binding);
        }

        finish(binding);
    }
}

void ReactiveGraph::finish(Binding& binding)
{
    m_frames.pop_back();
    binding.updating = false;
    m_updating.pop_back();

    if (binding.retired) {
        return;
    }

    if (binding.state == State::Clean) {
        dequeue(binding);
    }
    else if (m_processing) {
        // Dirty again (something it read changed after it was read): again at the end of the list.
        dequeue(binding);
        enqueue(binding);
    }
}

void ReactiveGraph::evaluate(Binding& binding)
{
    if (binding.round != m_round) {
        binding.round = m_round;
        binding.evaluations = 0;
    }

    if (++binding.evaluations > MaximumEvaluations) {
        notSettling(binding);
        binding.state = State::Clean;
        return;
    }

    ++m_evaluations;
    Binding* const outer = m_current;
    m_current = &binding;
    binding.cursor = nullptr;
    binding.stamp = ++m_stamp;
    // Clean before it runs: a dependency that changes after it was read makes it dirty again.
    binding.state = State::Clean;

    if (binding.fixed) {
        // Its dependencies given: brought up to date first, their versions are the ones it reads.
        for (Link* link = binding.dependencies; link != nullptr; link = link->nextDependency) {
            if (link->source != nullptr) {
                pull(*link->source);
                link->version = link->source->version;
            }
        }
    }

    struct Restore
    {
        ReactiveGraph& graph;
        Binding* outer;
        ~Restore()
        {
            graph.m_current = outer;
        }
    } restore{*this, outer};
    binding.evaluate(binding);

    if (binding.retired) {
        return;
    }

    trimDependencies(binding);

    if (binding.suspended) {
        binding.state = State::Clean;
        return;
    }

    // Made dirty while it ran by a dependency brought up to date just before it was read (a diamond: the other side,
    // pulled by the read): the versions read are the new ones, nothing changed after.
    if (binding.state != State::Clean && readUpToDate(binding)) {
        binding.state = State::Clean;
    }
}

bool ReactiveGraph::readUpToDate(const Binding& binding) const
{
    for (const Link* link = binding.dependencies; link != nullptr; link = link->nextDependency) {
        const Node* source = link->source;

        if (source == nullptr) {
            continue;
        }

        if (link->version != source->version ||
            (source->binding != nullptr && source->binding->state != State::Clean)) {
            return false;
        }
    }

    return true;
}

void ReactiveGraph::trimDependencies(Binding& binding)
{
    // The dependencies not read this time go (all of them are kept by a binding whose dependencies are given), and the
    // links whose node is gone.
    Link* rest = nullptr;

    if (!binding.fixed) {
        Link*& end = binding.cursor != nullptr ? binding.cursor->nextDependency : binding.dependencies;
        rest = end;
        end = nullptr;
    }

    for (Link* link = rest; link != nullptr;) {
        Link* next = link->nextDependency;
        unlinkObserver(*link);
        m_links.destroy(link);
        link = next;
    }

    for (Link** place = &binding.dependencies; *place != nullptr;) {
        Link* link = *place;

        if (link->source == nullptr) {
            *place = link->nextDependency;
            m_links.destroy(link);
        }
        else {
            place = &link->nextDependency;
        }
    }

    binding.cursor = nullptr;
}

// The errors.

void ReactiveGraph::loop(Binding& binding)
{
    ReactiveError error;
    error.kind = ReactiveError::Kind::Loop;
    error.code = "U0001";
    // The loop: from the binding, on the stack, to the one reading it now, then back to it.
    auto start = std::find(m_updating.begin(), m_updating.end(), &binding);

    if (start == m_updating.end()) {
        start = m_updating.empty() ? m_updating.end() : m_updating.end() - 1;
    }

    for (auto it = start; it != m_updating.end(); ++it) {
        (*it)->loopRound = m_round;
        error.properties.push_back(nameOf(**it));
    }

    binding.loopRound = m_round;
    error.properties.push_back(nameOf(binding));
    error.message = "binding loop: ";

    for (std::size_t index = 0; index < error.properties.size(); ++index) {
        error.message += (index > 0 ? " -> " : "") + error.properties[index];
    }

    report(std::move(error));
}

void ReactiveGraph::notSettling(Binding& binding)
{
    binding.loopRound = m_round;
    ReactiveError error;
    error.kind = ReactiveError::Kind::NotSettling;
    error.code = "U0002";
    error.properties.push_back(nameOf(binding));
    error.message = (binding.subject != nullptr ? error.properties.front()
                     : binding.effect           ? "an effect"
                                                : "the binding of " + error.properties.front()) +
                    " does not settle: evaluated " + std::to_string(MaximumEvaluations) +
                    " times in one update (it changes what it reads)";
    report(std::move(error));
}

void ReactiveGraph::report(ReactiveError error)
{
    if (m_onError) {
        m_onError(error);
    }
}

std::string ReactiveGraph::nameOf(const Node& node) const
{
    if (node.observable != nullptr && node.key != nullptr) {
        return node.observable->observableName() + "." + std::string(node.key->name);
    }

    return node.name.empty() ? std::string("property") : node.name;
}

std::string ReactiveGraph::nameOf(const Binding& binding) const
{
    if (binding.subject != nullptr) {
        return binding.subject->observableName() + "." + std::string(binding.subjectKey->name);
    }

    if (binding.effect) {
        return "effect";
    }

    return binding.target != nullptr ? nameOf(*binding.target) : std::string("binding");
}

} // namespace ikizama::gui
