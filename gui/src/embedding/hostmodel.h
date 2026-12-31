#pragma once

// U30: a model of an application in C++ for the views of its scripts (ikizama/gui.h, docs/embedding.md): a ui::Model<T>
// whose elements are data of the application. The application says how many there are and makes an element when it is
// first asked for (a view asks only for the rows in sight: a model of a million rows makes a few hundred), and tells its
// changes after it made them; the views follow them row by row and the bindings that read `model.count` are updated.
//
//     class Readings : public ikizama::gui::HostModel {
//     public:
//         using HostModel::HostModel;
//         std::size_t count() const override { return m_values.size(); }
//         embed::Value element(embed::Vm& vm, std::size_t index) override { return m_values[index]; }
//         void add(double value) { m_values.push_back(value); inserted(m_values.size() - 1, 1); }
//     private:
//         std::vector<double> m_values;
//     };
//
//     auto readings = std::make_shared<Readings>(natives.ui());   // made with make_shared
//     natives.module("app").add("readings", Type::function({}, HostModel::modelType(natives.ui(), Type(VariableType::Real))),
//         [readings](NativeContext& context, auto) { return readings->value(context); });
//
// Everything runs on the VM thread (a native function of the application gives the model to the script with value()).
// An element made is kept, with its identity, until a change says it is another one.
#include "module/models.h"

#include <ikizama/embed.h>

#include <cstddef>
#include <memory>
#include <vector>

namespace ikizama::gui {

class HostModel : public module::ModelData
{
public:
    explicit HostModel(UiModule& ui) : ModelData(ui)
    {
    }

    // The type of a model of elements of the type (`ui::Model<app::Reading>`), for the natives that return one.
    [[nodiscard]] static core::common::Type modelType(const UiModule& ui, const core::common::Type& element);

    // How many elements there are now.
    [[nodiscard]] std::size_t count() const override = 0;
    // The element at the index, a value of the type of the elements of the model (the first time it is asked for).
    [[nodiscard]] virtual embed::Value element(embed::Vm& vm, std::size_t index) = 0;

    // The model as a value of the script, for a native function (the same object while the script holds it).
    [[nodiscard]] core::common::Constant value(core::common::NativeContext& context);

    [[nodiscard]] core::common::Constant at(std::size_t index) const override;
    void trace(core::common::Tracer& tracer) const override;

protected:
    // The changes, told after they were made: `count` elements are new from `index`; went from `index`; that began at
    // `index` begin at `to` (once out of the others); have another value from `index`; everything may be different.
    void inserted(std::size_t index, std::size_t count);
    void removed(std::size_t index, std::size_t count);
    void moved(std::size_t index, std::size_t count, std::size_t to);
    void updated(std::size_t index, std::size_t count);
    void reset();

private:
    void told(const ModelChange& change);

    // The elements made, by index (empty: not made).
    mutable std::vector<std::unique_ptr<core::common::TracedValue>> m_elements;
    // The instance of the script, while it is alive.
    core::common::WeakValue m_instance;
};

} // namespace ikizama::gui
