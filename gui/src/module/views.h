#pragma once

// U23: how the module ui gives its rows to a view (items/itemview.h): the elements of a model or of a list of the script,
// and the function that makes the objects of a row: the code of a `for` in a component (`$view`), or a function of the
// program (`view.setRows()`). The function is called once per row with two values of the class ui::Property, the element
// and its index, which the module writes when the row is given to another element: what the row shows follows them as any
// property, and nothing else is made again (internal).
#include "items/itemview.h"
#include "module/components.h"
#include "module/models.h"

#include <functional>
#include <memory>
#include <vector>

namespace ikizama::gui::module {

class ScriptRows : public std::enable_shared_from_this<ScriptRows>
{
public:
    enum class Maker : std::uint8_t {
        // `(index, element) -> none`: adds the objects of the row itself (a component).
        Component,
        // `(element, index) -> ui::Item`: the item of the row.
        Function,
    };

    ScriptRows(UiModule& module, ItemView& view, Maker maker) : m_module(module), m_view(&view), m_maker(maker)
    {
    }

    // The rows are the elements of what the function gives (`() -> list<T>` or `() -> ui::Model<T>`), again when it
    // changes.
    void follow(NativeContext& context, const Constant& source, const Constant& make);
    void show(NativeContext& context, const Constant& model, const Constant& make);
    // No rows any more: what was made with them is undone.
    void dispose();
    void trace(core::common::Tracer& tracer) const;

    // The rows, as the view asks for them.
    void make(ViewRow& row);
    void update(ViewRow& row);
    void release(ViewRow& row);
    [[nodiscard]] std::string section(std::size_t index);
    [[nodiscard]] std::shared_ptr<Item> sectionHeader(const std::string& section);

private:
    struct Row;

    void setElements(NativeContext& context, const Constant& elements);
    void setModel(std::shared_ptr<ItemModel> model);
    [[nodiscard]] Constant at(std::size_t index) const;

    UiModule& m_module;
    // Its owner.
    ItemView* m_view;
    Maker m_maker;
    core::common::TracedValue m_source;
    core::common::TracedValue m_make;
    // The model of the program, or the elements of its list.
    core::common::TracedValue m_modelValue;
    std::shared_ptr<ModelData> m_model;
    std::shared_ptr<ListValues> m_values;
    std::vector<Row*> m_rows;
    embed::Value m_newHeader;
    Effect m_effect;
};

} // namespace ikizama::gui::module
