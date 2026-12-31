#pragma once

// U13: a property of the reactive core (docs/reactive.md): a value of its own and, once a binding reads it or computes
// it, a node of the graph. Without a node it is the value and a null pointer: reading and writing cost nothing more.
// get() gives the value up to date (a binding waiting is evaluated first); set() writes it, breaking its binding, and
// tells the graph when the value changed (a type without == always changes). It cannot be copied or moved: the graph
// points to it.
#include "reactive/graph.h"

#include <concepts>
#include <utility>

namespace ikizama::gui {

template <typename T>
class Property
{
public:
    Property() = default;
    explicit Property(T value) : m_value(std::move(value))
    {
    }
    ~Property()
    {
        if (m_node != nullptr) {
            m_node->graph->release(*m_node);
        }
    }

    Property(const Property&) = delete;
    Property& operator=(const Property&) = delete;

    // The value, up to date.
    [[nodiscard]] const T& get() const
    {
        if (m_node != nullptr && m_node->binding != nullptr) {
            m_node->graph->refresh(*m_node);
        }

        return m_value;
    }
    // The value held, as it is (a binding waiting is not evaluated).
    [[nodiscard]] const T& value() const noexcept
    {
        return m_value;
    }
    // Writes the value; a binding on the property breaks, unless it is the one writing.
    void set(T value)
    {
        if (m_node != nullptr) {
            m_node->graph->written(*m_node);
        }

        if constexpr (std::equality_comparable<T>) {
            if (m_value == value) {
                return;
            }
        }

        m_value = std::move(value);

        if (m_node != nullptr) {
            m_node->graph->changed(*m_node);
        }
    }
    [[nodiscard]] bool hasBinding() const
    {
        return m_node != nullptr && m_node->binding != nullptr;
    }
    [[nodiscard]] bool isObserved() const
    {
        return m_node != nullptr;
    }

private:
    friend class ReactiveGraph;

    T m_value{};
    mutable reactive::Node* m_node = nullptr;
};

template <typename T>
reactive::Node& ReactiveGraph::nodeOf(const Property<T>& property)
{
    if (property.m_node == nullptr) {
        reactive::Node& node = makeNode();
        node.slot = &property.m_node;
        property.m_node = &node;
    }
    else if (property.m_node->graph != this) {
        throw std::logic_error("a property is in another reactive graph");
    }

    return *property.m_node;
}

template <typename T>
const T& ReactiveGraph::read(const Property<T>& property)
{
    if (m_current == nullptr && property.m_node == nullptr) {
        return property.m_value;
    }

    Operation operation(*this);
    reactive::Node& node = nodeOf(property);
    pull(node);
    track(node);
    return property.m_value;
}

template <typename T, typename Function>
void ReactiveGraph::bind(Property<T>& property, Function function)
{
    bind(property, {}, std::move(function));
}

template <typename T, typename Function>
void ReactiveGraph::bind(Property<T>& property, std::initializer_list<Dependency> dependencies, Function function)
{
    Property<T>* target = &property;
    attach(
        nodeOf(property),
        [target, function = std::move(function)](reactive::Binding& self) mutable {
            T value = function();

            if (!self.detached()) {
                target->set(std::move(value));
            }
        },
        dependencies);
}

template <typename T>
void ReactiveGraph::unbind(Property<T>& property)
{
    if (property.m_node != nullptr && property.m_node->binding != nullptr) {
        retire(*property.m_node->binding);
    }
}

template <typename T>
ReactiveGraph::Dependency ReactiveGraph::dependency(const Property<T>& property)
{
    return Dependency(nodeOf(property));
}

template <typename T>
void ReactiveGraph::setName(Property<T>& property, std::string name)
{
    nodeOf(property).name = std::move(name);
}

} // namespace ikizama::gui
