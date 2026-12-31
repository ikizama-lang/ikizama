#pragma once

// U23: the models of the views (docs/lists.md): `ui::Model<T>` (what a ListView shows: values of the script, by index),
// `ui::ListModel<T>` (its values, which the program changes) and the models made from another one without copying it,
// `ui::FilteredModel<T>` and `ui::SortedModel<T>`: they keep the indexes of the elements of their source, and follow its
// changes one by one (internal).
//
// ui::TreeModel<T> (U23b, treemodel.cpp): the elements of a tree that are shown, with their levels (TreeLevels).
//
// Every change is told twice: to the views as a range (ItemModel::elementsChanged), at once and without running code of the
// program, and to the reactive graph (`count`, and `items` for whatever reads the elements): a binding reads
// `tasks.count` as any property. What the functions of a filter or of a sort read of the properties of the program
// (`search`, `task.done`) is followed as in a binding (an effect of the graph): the elements are chosen again when it
// changes.
#include "items/itemmodel.h"
#include "module/classes.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace ikizama::gui::module {

class ModelData
    : public ScriptObject
    , public ItemModel
{
public:
    static constexpr PropertyKey countKey{"count"};
    static constexpr PropertyKey itemsKey{"items"};
    static constexpr PropertyKey filterKey{"filter"};
    static constexpr PropertyKey descendingKey{"descending"};
    static constexpr PropertyKey rootsKey{"roots"};

    explicit ModelData(UiModule& module) : m_module(module)
    {
    }

    // The value of the element at the index, below count().
    [[nodiscard]] virtual Constant at(std::size_t index) const = 0;
    // The values it holds, for its class.
    virtual void trace(core::common::Tracer& tracer) const;
    // What it is made from is up to date (a filter whose function reads something that changed).
    virtual void refresh()
    {
    }
    [[nodiscard]] UiModule& module() const
    {
        return m_module;
    }

protected:
    // The change was made: the bindings, then the views.
    void notify(const ModelChange& change);

private:
    UiModule& m_module;
};

// The model of a value of the script that is one, nullptr otherwise.
[[nodiscard]] std::shared_ptr<ModelData> modelOf(const UiModule& module, const Constant& value);

// The index of an element of a model that has as many: the runtime error E0509 when there is none.
[[nodiscard]] std::size_t modelIndex(const Constant& value, std::size_t count);

// A hash that agrees with sameValue(): the text of a string, the object of the others.
[[nodiscard]] std::size_t hashOf(const Constant& value);

// The elements of a list of the script, followed when the list changes: the same elements stay the same rows. A view made
// for a `list<T>` has one.
class ListValues final : public ItemModel
{
public:
    [[nodiscard]] std::size_t count() const override
    {
        return m_count;
    }
    [[nodiscard]] Constant at(std::size_t index) const;
    void trace(core::common::Tracer& tracer) const
    {
        tracer(m_values);
    }
    void set(NativeContext& context, const std::vector<Constant>& values);

private:
    // A list of its own (the program may change the one it gave in place).
    core::common::TracedValue m_values;
    std::size_t m_count = 0;
};

// How the elements of a list become those of another: one change that says it all (order: where the old ones are now, when
// they are in another place). nullopt when they are the same.
[[nodiscard]] std::optional<ModelChange> changeBetween(const std::vector<Constant>& before,
                                                       const std::vector<Constant>& after,
                                                       std::vector<std::size_t>& order);

} // namespace ikizama::gui::module
