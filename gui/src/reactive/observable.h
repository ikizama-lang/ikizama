#pragma once

// U13: the objects whose properties the reactive core observes (docs/reactive.md). An Observable (an item) keeps its
// properties in its own fields and declares each one with an ObservableProperty: its name and how to read and write it.
// Nothing is allocated for a property until a binding reads it or is bound to it: then the graph gives it a node, kept
// in the object's table. A setter tells the graph through propertyWritten() (a write by the program: a binding on the
// property breaks) and propertyChanged() (the value changed, for whatever reason: its dependents are dirty); both are
// one test of a pointer while no property of the object is observed.
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ikizama::gui {

class ReactiveGraph;
struct NodeTable;

// A property of a class of observable objects; its address is its identity.
struct PropertyKey
{
    std::string_view name;
};

// A typed property: get reads it, set writes it (nullptr: read-only, it cannot be bound).
template <typename Owner, typename T>
struct ObservableProperty : PropertyKey
{
    using Value = T;
    T (*get)(const Owner&);
    void (*set)(Owner&, T);
};

class Observable
{
public:
    Observable() = default;
    virtual ~Observable();

    Observable(const Observable&) = delete;
    Observable& operator=(const Observable&) = delete;

    // The object in the messages of the graph (a binding loop names "<name>.<property>").
    [[nodiscard]] virtual std::string observableName() const
    {
        return "object";
    }

    // The value of the property changed: the bindings and effects that read it are dirty.
    void propertyChanged(const PropertyKey& key)
    {
        if (m_nodes != nullptr) {
            changed(key);
        }
    }
    // The program writes the property: its binding, if any, breaks (unless the binding itself writes it).
    void propertyWritten(const PropertyKey& key)
    {
        if (m_nodes != nullptr) {
            written(key);
        }
    }
    // Some property of the object is observed or bound.
    [[nodiscard]] bool isObserved() const
    {
        return m_nodes != nullptr;
    }
    // U14: the names of its properties that have a binding, in the order they were first observed (the textual tree).
    [[nodiscard]] std::vector<std::string_view> boundProperties() const;

protected:
    // U29: the binding of the property, when one waits, is evaluated now: a change that the object makes itself next
    // (the user's text in a field) comes after it, and the binding does not undo it later (as `$input` of the
    // components). Nothing while no property of the object is observed.
    void settleProperty(const PropertyKey& key) const
    {
        if (m_nodes != nullptr) {
            settle(key);
        }
    }
    // U14: what a setter does for a property kept in a field: the program writes it (propertyWritten()), then the value
    // when it differs (propertyChanged()). True when it changed: the setter does the rest (paint, layout).
    template <typename T, typename U>
    bool assignProperty(const PropertyKey& key, T& field, U&& value)
    {
        propertyWritten(key);

        if (field == value) {
            return false;
        }

        field = std::forward<U>(value);
        propertyChanged(key);
        return true;
    }

private:
    friend class ReactiveGraph;

    void changed(const PropertyKey& key);
    void written(const PropertyKey& key);
    void settle(const PropertyKey& key) const;

    // Made by the graph at the first property observed or bound.
    mutable NodeTable* m_nodes = nullptr;
};

} // namespace ikizama::gui
