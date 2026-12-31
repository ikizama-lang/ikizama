#include "module/views.h"

#include "items/tableview.h"
#include "module/objectclass.h"
#include "module/uimodule.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace ikizama::gui::module {

using core::common::TracedValue;

// The rows of a view.

// What a row keeps: the element and its index as the program sees them, and what its objects were given.
struct ScriptRows::Row final : ViewRow::Data
{
    std::shared_ptr<PropertyData> element = std::make_shared<PropertyData>();
    std::shared_ptr<PropertyData> index = std::make_shared<PropertyData>();
    TracedValue elementValue;
    TracedValue indexValue;
    Delegate delegate;
};

namespace {

// The view asks the rows of the script for its own (which its item keeps too, to trace them).
class RowsOfScript final : public RowFactory
{
public:
    explicit RowsOfScript(std::shared_ptr<ScriptRows> rows) : m_rows(std::move(rows))
    {
    }
    void make(ViewRow& row) override
    {
        m_rows->make(row);
    }
    void update(ViewRow& row) override
    {
        m_rows->update(row);
    }
    void release(ViewRow& row) override
    {
        m_rows->release(row);
    }
    std::string section(std::size_t index) override
    {
        return m_rows->section(index);
    }
    std::shared_ptr<Item> makeSectionHeader(const std::string& section) override
    {
        return m_rows->sectionHeader(section);
    }

private:
    std::shared_ptr<ScriptRows> m_rows;
};

} // namespace

void ScriptRows::trace(core::common::Tracer& tracer) const
{
    tracer(m_source);
    tracer(m_make);
    tracer(m_modelValue);

    if (m_values != nullptr) {
        m_values->trace(tracer);
    }

    for (const Row* row : m_rows) {
        tracer(row->elementValue);
        tracer(row->indexValue);
        tracer(row->delegate.element);
        row->delegate.children.trace(tracer);
    }
}

void ScriptRows::follow(NativeContext& context, const Constant& source, const Constant& make)
{
    m_source.set(context, source);
    m_make.set(context, make);
    const std::weak_ptr<ScriptRows> weak = weak_from_this();
    const auto run = [this, weak] {
        const auto keep = weak.lock();
        embed::Vm* vm = m_module.vm();
        const Constant function = m_source.get();

        if (keep == nullptr || vm == nullptr || isNone(function)) {
            return;
        }

        const Work work(m_module, WorkKind::Binding, function, m_view, nullptr, "for");
        auto result = vm->invokeConstant(function);

        if (!result.ok()) {
            m_module.reportError(result.error());
            return;
        }

        m_module.graph().untracked([&] { setElements(vm->machine(), result.value()); });
    };
    m_module.graph().untracked([&] { m_module.graph().structure(m_effect, run); });
}

void ScriptRows::show(NativeContext& context, const Constant& model, const Constant& make)
{
    m_make.set(context, make);
    setElements(context, model);
}

void ScriptRows::setElements(NativeContext& context, const Constant& elements)
{
    // Alive from now on: what follows may run code of the program, or allocate.
    m_modelValue.set(context, elements);

    if (auto model = modelOf(m_module, elements); model != nullptr) {
        model->refresh();

        if (model != m_model) {
            m_model = model;
            m_values = nullptr;
            setModel(model);
        }

        return;
    }

    m_model = nullptr;
    const bool first = m_values == nullptr;

    if (first) {
        m_values = std::make_shared<ListValues>();
    }

    const std::vector<Constant> values = asList(elements);
    m_values->set(context, values);
    m_modelValue.reset();

    if (first) {
        setModel(m_values);
    }
}

void ScriptRows::setModel(std::shared_ptr<ItemModel> model)
{
    m_view->setRows(std::move(model), std::make_unique<RowsOfScript>(shared_from_this()));
}

void ScriptRows::dispose()
{
    const auto keep = shared_from_this();
    m_effect.reset();
    m_view->setRows(nullptr, nullptr);
    m_model = nullptr;
    m_values = nullptr;

    if (ScriptItem* script = scriptOf(*m_view); script != nullptr && script->rows.get() == this) {
        script->rows = nullptr;
    }
}

Constant ScriptRows::at(std::size_t index) const
{
    if (m_model != nullptr) {
        return index < m_model->count() ? m_model->at(index) : none();
    }

    return m_values != nullptr ? m_values->at(index) : none();
}

void ScriptRows::make(ViewRow& row)
{
    embed::Vm* vm = m_module.vm();

    if (vm == nullptr) {
        return;
    }

    NativeContext& context = vm->machine();
    auto made = std::make_unique<Row>();
    Row& data = *made;
    row.data = std::move(made);
    // Traced from now on.
    m_rows.push_back(&data);
    data.element->name = "element";
    data.element->value.set(context, at(row.index()));
    data.index->name = "index";
    data.index->value.set(context, integer(std::int64_t(row.index())));
    const NativeClass& property = *m_module.classes().property;
    data.elementValue.set(context, context.makeInstance(property, data.element));
    data.indexValue.set(context, context.makeInstance(property, data.index));

    auto& making = m_module.making();
    const std::size_t mark = m_module.completedMark();
    const bool outermost = making.empty();
    m_module.graph().batch([&] {
        making.push_back({&row, &data.delegate, nullptr});
        struct Pop
        {
            std::vector<Making>& making;
            ~Pop()
            {
                making.pop_back();
            }
        } pop{making};
        const bool component = m_maker == Maker::Component;
        const std::array<Constant, 2> arguments{component ? data.indexValue.get() : data.elementValue.get(),
                                                component ? data.elementValue.get() : data.indexValue.get()};
        const Constant function = m_make.get();
        const Work work(m_module, WorkKind::Element, function, m_view, nullptr, "row");
        auto result = vm->invokeConstant(function, arguments);

        if (!result.ok()) {
            m_module.reportError(result.error());
        }
        else if (!component) {
            if (Item* item = UiModule::itemOf(result.value()); item != nullptr) {
                row.appendChild(item->shared_from_this());
            }
        }
    });

    if (outermost) {
        m_module.complete(mark);
    }
}

void ScriptRows::update(ViewRow& row)
{
    embed::Vm* vm = m_module.vm();
    auto* data = static_cast<Row*>(row.data.get());

    if (vm == nullptr || data == nullptr) {
        return;
    }

    NativeContext& context = vm->machine();
    m_module.graph().batch([&] {
        const auto write = [&](PropertyData& property, const Constant& value, bool touched) {
            if (touched || !sameValue(property.value.get(), value)) {
                property.value.set(context, value);
                property.propertyChanged(PropertyData::valueKey);
            }
        };
        write(*data->index, integer(std::int64_t(row.index())), false);
        write(*data->element, at(row.index()), row.isTouched());
    });
}

void ScriptRows::release(ViewRow& row)
{
    if (auto* data = static_cast<Row*>(row.data.get()); data != nullptr) {
        removeDelegate(m_module, row, data->delegate);
        std::erase(m_rows, data);
        row.data.reset();
    }
}

std::string ScriptRows::section(std::size_t index)
{
    embed::Vm* vm = m_module.vm();
    const ScriptItem* script = scriptOf(*m_view);

    if (vm == nullptr || script == nullptr || isNone(script->section.get())) {
        return {};
    }

    const Constant given = integer(std::int64_t(index));
    std::string section;
    m_module.graph().untracked([&] {
        auto result = vm->invokeConstant(script->section.get(), std::span<const Constant>(&given, 1));

        if (!result.ok()) {
            m_module.reportError(result.error());
        }
        else {
            section = asString(result.value());
        }
    });
    return section;
}

std::shared_ptr<Item> ScriptRows::sectionHeader(const std::string& section)
{
    embed::Vm* vm = m_module.vm();
    const ScriptItem* script = scriptOf(*m_view);

    if (vm == nullptr || script == nullptr || isNone(script->sectionHeader.get())) {
        // Without one of the program, its name.
        auto text = std::make_shared<Text>();
        TextStyle style = text->style();
        style.weight = 700;
        text->setStyle(std::move(style));
        text->setText(section);
        return text;
    }

    std::shared_ptr<Item> header;
    const std::size_t mark = m_module.completedMark();
    m_module.graph().batch([&] {
        NativeContext& context = vm->machine();
        const Constant name = context.makeString(RawString(section));
        auto result = vm->invokeConstant(script->sectionHeader.get(), std::span<const Constant>(&name, 1));

        if (!result.ok()) {
            m_module.reportError(result.error());
        }
        else if (Item* item = UiModule::itemOf(result.value()); item != nullptr) {
            header = item->shared_from_this();
            // Alive until the view has it.
            m_newHeader = embed::Value::fromConstant(*vm, result.value(), m_module.classes().item->type());
        }
    });
    m_module.complete(mark);
    return header;
}

// The columns of a table.

namespace {

struct ColumnData final : ScriptObject
{
    static constexpr PropertyKey titleKey{"title"};
    static constexpr PropertyKey widthKey{"width"};
    static constexpr PropertyKey minimumWidthKey{"minimumWidth"};
    static constexpr PropertyKey stretchKey{"stretch"};
    static constexpr PropertyKey alignmentKey{"alignment"};
    static constexpr PropertyKey visibleKey{"visible"};
    static constexpr PropertyKey resizableKey{"resizable"};
    static constexpr PropertyKey sortableKey{"sortable"};
    static constexpr PropertyKey xKey{"x"};
    static constexpr PropertyKey actualWidthKey{"actualWidth"};

    ColumnData()
    {
        column->placed.connect([this] {
            propertyChanged(xKey);
            propertyChanged(actualWidthKey);
        });
    }

    template <typename T>
    void change(const PropertyKey& key, T TableColumn::Data::* member, const T& value)
    {
        TableColumn::Data data = column->data();

        if (data.*member == value) {
            return;
        }

        data.*member = value;
        column->setData(std::move(data));
        propertyChanged(key);
    }

    std::shared_ptr<TableColumn> column = std::make_shared<TableColumn>();
};

ColumnData* columnOf(const UiModule& module, const Constant& value)
{
    const auto* instance = core::common::hostInstanceOf(value);
    return instance != nullptr && instance->klass() == module.classes().tableColumn
               ? static_cast<ColumnData*>(hostData<ScriptObject>(value))
               : nullptr;
}

void setColumns(UiModule& module, NativeContext& context, TableView& table, const std::vector<Constant>& columns)
{
    ScriptItem& script = scriptOf(module, table);
    std::vector<std::shared_ptr<TableColumn>> given;
    std::vector<TracedValue> kept;

    for (const Constant& value : columns) {
        kept.emplace_back(context, value);
        given.push_back(columnOf(module, value)->column);
    }

    script.columns = std::move(kept);
    table.setColumns(std::move(given));
}

void addColumnClass(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    auto& klass = ui.addClass("TableColumn");
    classes.tableColumn = &klass;
    klass.trace([](const void* data, core::common::Tracer& tracer) {
        static_cast<const ScriptObject*>(data)->reactions.trace(tracer);
    });
    ObjectClass column(module, classes, klass, nullptr);
    const auto text = [](std::string TableColumn::Data::* member) {
        return [member](NativeContext& context, ColumnData& c) {
            return context.makeString(RawString(c.column->data().*member));
        };
    };
    const auto size = [](float TableColumn::Data::* member) {
        return [member](NativeContext&, ColumnData& c) {
            return module::real(double(c.column->data().*member));
        };
    };
    const auto setSize = [](const PropertyKey& key, float TableColumn::Data::* member, const char* name) {
        return [&key, member, name](NativeContext&, ColumnData& c, const Constant& value) {
            c.change(key, member, std::max(asFinite(value, name), 0.0f));
        };
    };
    const auto flag = [](bool TableColumn::Data::* member) {
        return [member](NativeContext&, ColumnData& c) {
            return boolean(c.column->data().*member);
        };
    };
    const auto setFlag = [](const PropertyKey& key, bool TableColumn::Data::* member) {
        return [&key, member](NativeContext&, ColumnData& c, const Constant& value) {
            c.change(key, member, asBool(value));
        };
    };
    column.property<ColumnData>(
        "title",
        &ColumnData::titleKey,
        STRING,
        text(&TableColumn::Data::title),
        [](NativeContext&, ColumnData& c, const Constant& value) {
            c.change(ColumnData::titleKey, &TableColumn::Data::title, std::string(asString(value)));
        },
        "Shown by the header of the table.");
    column.property<ColumnData>("width",
                                &ColumnData::widthKey,
                                REAL,
                                size(&TableColumn::Data::width),
                                setSize(ColumnData::widthKey, &TableColumn::Data::width, "width"),
                                "Its width (120 by default), when it has no `stretch`.");
    column.property<ColumnData>("minimumWidth",
                                &ColumnData::minimumWidthKey,
                                REAL,
                                size(&TableColumn::Data::minimumWidth),
                                setSize(ColumnData::minimumWidthKey, &TableColumn::Data::minimumWidth, "minimumWidth"),
                                "It is never narrower (32 by default).");
    column.property<ColumnData>(
        "stretch",
        &ColumnData::stretchKey,
        REAL,
        size(&TableColumn::Data::stretch),
        setSize(ColumnData::stretchKey, &TableColumn::Data::stretch, "stretch"),
        "Its part of the width that the other columns leave, shared with those that stretch too "
        "(0: its `width`).");
    column.property<ColumnData>(
        "alignment",
        &ColumnData::alignmentKey,
        classes.alignment->type(),
        [&classes](NativeContext& context, ColumnData& c) {
            return context.makeEnum(*classes.alignment, ikiint64_t(c.column->data().alignment));
        },
        [](NativeContext&, ColumnData& c, const Constant& value) {
            c.change(ColumnData::alignmentKey, &TableColumn::Data::alignment, Alignment(asInt(value)));
        },
        "Where the cells narrower than the column are; `Auto`: they are as wide as it.");
    column.property<ColumnData>("visible",
                                &ColumnData::visibleKey,
                                BOOL,
                                flag(&TableColumn::Data::visible),
                                setFlag(ColumnData::visibleKey, &TableColumn::Data::visible),
                                "The table shows it (true by default).");
    column.property<ColumnData>("resizable",
                                &ColumnData::resizableKey,
                                BOOL,
                                flag(&TableColumn::Data::resizable),
                                setFlag(ColumnData::resizableKey, &TableColumn::Data::resizable),
                                "The user can change its width in the header (true by default).");
    column.property<ColumnData>("sortable",
                                &ColumnData::sortableKey,
                                BOOL,
                                flag(&TableColumn::Data::sortable),
                                setFlag(ColumnData::sortableKey, &TableColumn::Data::sortable),
                                "A click on its title sorts the rows by it (`onSorted`; false by default).");
    column.property<ColumnData>(
        "x",
        &ColumnData::xKey,
        REAL,
        [](NativeContext&, ColumnData& c) { return module::real(double(c.column->x())); },
        nullptr,
        "Where the table put it, in its content.");
    column.property<ColumnData>(
        "actualWidth",
        &ColumnData::actualWidthKey,
        REAL,
        [](NativeContext&, ColumnData& c) { return module::real(double(c.column->actualWidth())); },
        nullptr,
        "The width that the table gave it.");
    klass.method("resize",
                 fn({REAL}, NONE),
                 [](NativeContext&, Args args) {
                     auto& c = static_cast<ColumnData&>(*hostData<ScriptObject>(args[0]));
                     const float width = std::max(asFinite(args[1], "width"), c.column->data().minimumWidth);
                     c.change(ColumnData::stretchKey, &TableColumn::Data::stretch, 0.0f);
                     c.change(ColumnData::widthKey, &TableColumn::Data::width, width);
                     return none();
                 },
                 {"width"});
    auto properties = column.constructorProperties();
    std::vector<Type> types;
    std::vector<NativeParameter> names;

    for (const auto& property : properties) {
        types.push_back(optional(property.type));
        names.emplace_back(property.name, Variant());
    }

    klass.constructor(
        std::move(types),
        [&klass, properties = std::move(properties)](NativeContext& context, Args args) {
            const Constant instance =
                context.makeInstance(klass, std::shared_ptr<ScriptObject>(std::make_shared<ColumnData>()));
            for (std::size_t index = 0; index < properties.size(); ++index) {
                if (!isNone(args[index])) {
                    const std::array<Constant, 2> pair{instance, args[index]};
                    properties[index].set(context, pair);
                }
            }

            return instance;
        },
        std::move(names));
    klass.document({},
                   "A column of a `ui::TableView`: its title, its width and how its cells are. In a component it is an "
                   "object written in the table.");
    klass.document("init", "A column.");
    klass.document("resize",
                   "The user gives it a width: it does not stretch any more; the bindings of its properties stay.");
}

// The views.

std::size_t rowIndex(const Constant& value)
{
    const std::int64_t index = asInt(value);
    return index < 0 ? NoIndex : std::size_t(index);
}

Constant rowNumber(std::size_t index)
{
    return integer(index == NoIndex ? -1 : std::int64_t(index));
}

void addItemView(ItemClass& builder, UiModule& module, UiModule::Classes& classes)
{
    using Keys = ItemViewProperties;
    NativeClass& klass = builder.native();
    builder
        .whole<ItemView>(
            "count", &Keys::count, [](const ItemView& v) { return v.count(); }, nullptr, {}, "How many rows it has.")
        .property<ItemView>(
            "currentIndex",
            &Keys::currentIndex,
            INT,
            [](NativeContext&, ItemView& v) { return rowNumber(v.currentIndex()); },
            [](NativeContext&, ItemView& v, const Constant& value) { v.setCurrentIndex(rowIndex(value)); },
            {"Selection", Variant(ikiint64_t{-1})},
            "The row that the keyboard is on, -1 for none: the one selected when one is at a time. Written, it comes into "
            "sight; what the user chooses keeps its binding.")
        .choice<ItemView, SelectionMode>(
            "selectionMode",
            &Keys::selectionMode,
            *classes.selectionMode,
            [](const ItemView& v) { return v.selectionMode(); },
            [](ItemView& v, SelectionMode mode) { v.setSelectionMode(mode); },
            {"Selection", Variant(ikiint64_t(SelectionMode::Single))},
            "Which rows the user can select: one (the current one), many, none.")
        .property<ItemView>(
            "selectedIndexes",
            &Keys::selection,
            Type::list(INT),
            [](NativeContext& context, ItemView& v) {
                std::vector<Constant> indexes;
                indexes.reserve(v.selection().size());

                for (const IndexRange& range : v.selection().ranges()) {
                    for (std::size_t index = range.begin; index < range.end; ++index) {
                        indexes.push_back(rowNumber(index));
                    }
                }

                return context.makeList(std::move(indexes));
            },
            nullptr,
            {},
            "The rows selected, in order. They follow their elements when the model changes.")
        .flag<ItemView>(
            "activateOnClick",
            &Keys::activateOnClick,
            [](const ItemView& v) { return v.activatesOnClick(); },
            [](ItemView& v, bool on) { v.setActivatesOnClick(on); },
            {"Selection", Variant(ikibool_t{false})},
            "A click activates a row (a list of links, a menu), not only a double click.")
        .flag<ItemView>(
            "reuseItems",
            &Keys::reuseItems,
            [](const ItemView& v) { return v.reusesRows(); },
            [](ItemView& v, bool on) { v.setReusesRows(on); },
            {"Behavior", Variant(ikibool_t{true})},
            "A row that goes out of sight is given to the element that comes in: scrolling makes nothing. What a row keeps "
            "for itself (a property that does not follow the element) goes with it: keep it in the element, or turn this "
            "off and every row is made again.")
        .real<ItemView>(
            "cacheMargin",
            &Keys::cacheMargin,
            [](const ItemView& v) { return v.cacheMargin(); },
            [](ItemView& v, float margin) { v.setCacheMargin(margin); },
            {"Behavior", Variant(ikireal64_t{80}), 0.0, std::nullopt, 10.0},
            "How far out of sight the rows are made.")
        .real<ItemView>(
            "spacing",
            &Keys::spacing,
            [](const ItemView& v) { return v.spacing(); },
            [](ItemView& v, float spacing) { v.setSpacing(spacing); },
            {"Layout", Variant(ikireal64_t{0}), 0.0, std::nullopt, 1.0},
            "Between a row and the next one.")
        .real<ItemView>(
            "gutter",
            &Keys::gutter,
            [](const ItemView& v) { return v.gutter(); },
            [](ItemView& v, float gutter) { v.setGutter(gutter); },
            {"Layout", Variant(ikireal64_t{0}), 0.0, std::nullopt, 1.0},
            "The room beside the rows, at their end, for a scroll bar written in the view.")
        .flag<ItemView>(
            "followEnd",
            &Keys::followEnd,
            [](const ItemView& v) { return v.followsEnd(); },
            [](ItemView& v, bool on) { v.setFollowsEnd(on); },
            {"Behavior", Variant(ikibool_t{false})},
            "At its end it stays there when rows are added, until the user scrolls up (a log, a chat).")
        .flag<ItemView>(
            "reorderable",
            &Keys::reorderable,
            [](const ItemView& v) { return v.reorderable(); },
            [](ItemView& v, bool on) { v.setReorderable(on); },
            {"Behavior", Variant(ikibool_t{false})},
            "The user drags the rows to other places with the mouse: a copy of the row follows the pointer, the others "
            "make room; at the release a `ui::ListModel` moves the element, then `onReordered`. A row dragged out of "
            "the view goes to what takes the format `application/x-ikizama-row` (`onDragFinished` tells what it did).")
        .property<ItemView>(
            "dropKeys",
            &Keys::dropKeys,
            Type::list(STRING),
            [](NativeContext& context, ItemView& v) {
                std::vector<Constant> keys;

                for (const std::string& key : v.dropKeys()) {
                    keys.push_back(context.makeString(RawString(key)));
                }

                return context.makeList(std::move(keys));
            },
            [](NativeContext&, ItemView& v, const Constant& value) {
                std::vector<std::string> keys;

                for (const Constant& key : asList(value)) {
                    keys.emplace_back(asString(key));
                }

                v.setDropKeys(std::move(keys));
            },
            {"Behavior"},
            "The formats of the drags it takes between its rows (`onDropped`): files (`text/uri-list`), a format of "
            "the program, the rows of other views (`application/x-ikizama-row`); empty: none.")
        .whole<ItemView>(
            "dropIndex",
            &Keys::dropIndex,
            [](const ItemView& v) { return v.dropIndex() == NoIndex ? std::int64_t(-1) : std::int64_t(v.dropIndex()); },
            nullptr,
            {"State"},
            "Where a drop would go now (before the row at the index; `count`: after the last), -1 when nothing is "
            "dragged over it.")
        .whole<ItemView>(
            "draggedIndex",
            &Keys::draggedIndex,
            [](const ItemView& v) {
                return v.draggedIndex() == NoIndex ? std::int64_t(-1) : std::int64_t(v.draggedIndex());
            },
            nullptr,
            {"State"},
            "The row being dragged, -1 for none.")
        .property<ItemView>(
            "changeMotion",
            &Keys::changeMotion,
            optional(classes.ease->type()),
            [&classes](NativeContext& context, ItemView& v) { return makeEase(context, classes, v.changeMotion()); },
            [](NativeContext&, ItemView& v, const Constant& value) {
                v.setChangeMotion(easeOf(value).value_or(ItemView::ChangeMotion{}));
            },
            {"Behavior", Variant()},
            "How the rows go to their places when the model changes, and come and go; none: at once.")
        .color<ItemView>(
            "selectionColor",
            &Keys::selectionColor,
            classes,
            [](const ItemView& v) { return v.selectionColor(); },
            [](ItemView& v, const Color& c) { v.setSelectionColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The background of the rows selected.")
        .color<ItemView>(
            "hoverColor",
            &Keys::hoverColor,
            classes,
            [](const ItemView& v) { return v.hoverColor(); },
            [](ItemView& v, const Color& c) { v.setHoverColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The background of the row under the pointer (none by default).")
        .color<ItemView>(
            "alternateColor",
            &Keys::alternateColor,
            classes,
            [](const ItemView& v) { return v.alternateColor(); },
            [](ItemView& v, const Color& c) { v.setAlternateColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The background of every other row (none by default).")
        .color<ItemView>(
            "focusColor",
            &Keys::focusColor,
            classes,
            [](const ItemView& v) { return v.focusColor(); },
            [](ItemView& v, const Color& c) { v.setFocusColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The outline of the current row while the keyboard is on the view.")
        .property<ItemView>(
            "header",
            &Keys::header,
            optional(classes.item->type()),
            [&module](NativeContext& context, ItemView& v) {
                const auto header = v.header();
                return header != nullptr ? module.instanceOf(context, header) : none();
            },
            [](NativeContext&, ItemView& v, const Constant& value) {
                Item* item = isNone(value) ? nullptr : UiModule::itemOf(value);
                v.setHeader(item != nullptr ? item->shared_from_this() : nullptr);
            },
            {"Layout", Variant()},
            "One of the objects written in the view, which stays at its top, over the rows (the header of a table).")
        .real<ItemView>(
            "rowRadius",
            &Keys::rowRadius,
            [](const ItemView& v) { return v.rowRadius(); },
            [](ItemView& v, float radius) { v.setRowRadius(radius); },
            {"Appearance", Variant(ikireal64_t{0}), 0.0, std::nullopt, 1.0},
            "The corners of those backgrounds.");
    // The selection changes as a whole, a list made at each read.
    const auto t = Type::typeParameter("T", "T");
    const auto propertyOf = [&classes](const Type& type) {
        return classes.property->type().withTypeArguments({type});
    };
    klass
        .method("setRows",
                Type::genericFunction({t},
                                      {classes.model->type().withTypeArguments({t}),
                                       fn({propertyOf(t), propertyOf(INT)}, classes.item->type())},
                                      NONE),
                [&module](NativeContext& context, Args args) {
                    auto& view = itemData<ItemView>(args[0]);
                    ScriptItem& script = scriptOf(module, view);

                    if (script.rows != nullptr) {
                        script.rows->dispose();
                    }

                    const auto rows = std::make_shared<ScriptRows>(module, view, ScriptRows::Maker::Function);
                    script.rows = rows;
                    module.graph().untracked([&] { rows->show(context, args[1], args[2]); });
                    return none();
                },
                {"model", "make"})
        .method("scrollToIndex",
                fn({INT, optional(classes.rowPosition->type()), BOOL}, NONE),
                [](NativeContext&, Args args) {
                    const std::size_t index = rowIndex(args[1]);
                    auto& view = itemData<ItemView>(args[0]);

                    if (index == NoIndex || (view.count() > 0 && index >= view.count())) {
                        invalidArgument("no row " + std::to_string(asInt(args[1])) + " in a view of " +
                                        std::to_string(view.count()));
                    }

                    view.scrollToIndex(
                        index, isNone(args[2]) ? RowPosition::Visible : RowPosition(asInt(args[2])), asBool(args[3]));
                    return none();
                },
                {"index", {"position", Variant()}, {"animated", Variant(ikibool_t{true})}})
        .method("indexAt",
                fn({REAL, REAL}, INT),
                [](NativeContext&, Args args) {
                    auto& view = itemData<ItemView>(args[0]);
                    settle(view);
                    return rowNumber(view.indexAt({asFinite(args[1], "x"), asFinite(args[2], "y")}));
                },
                {"x", "y"})
        .method("isSelected",
                fn({INT}, BOOL),
                [&module](NativeContext&, Args args) {
                    const auto& view = itemData<ItemView>(args[0]);
                    track(module, view, Keys::selection);
                    const std::size_t index = rowIndex(args[1]);
                    return boolean(index != NoIndex && view.isSelected(index));
                },
                {"index"})
        .method("select",
                fn({INT}, NONE),
                [](NativeContext&, Args args) {
                    if (const std::size_t index = rowIndex(args[1]); index != NoIndex) {
                        itemData<ItemView>(args[0]).select(index, index + 1);
                    }

                    return none();
                },
                {"index"})
        .method("deselect",
                fn({INT}, NONE),
                [](NativeContext&, Args args) {
                    if (const std::size_t index = rowIndex(args[1]); index != NoIndex) {
                        itemData<ItemView>(args[0]).deselect(index, index + 1);
                    }

                    return none();
                },
                {"index"})
        .method("selectRange",
                fn({INT, INT}, NONE),
                [](NativeContext&, Args args) {
                    const std::int64_t first = std::max<std::int64_t>(0, std::min(asInt(args[1]), asInt(args[2])));
                    const std::int64_t last = std::max(asInt(args[1]), asInt(args[2]));

                    if (last >= 0) {
                        itemData<ItemView>(args[0]).select(std::size_t(first), std::size_t(last) + 1);
                    }

                    return none();
                },
                {"first", "last"})
        .method("selectAll",
                fn({}, NONE),
                [](NativeContext&, Args args) {
                    itemData<ItemView>(args[0]).selectAll();
                    return none();
                })
        .method("clearSelection", fn({}, NONE), [](NativeContext&, Args args) {
            itemData<ItemView>(args[0]).clearSelection();
            return none();
        });
    addHandler(
        klass,
        module,
        "onReordered",
        &ItemView::reordered,
        fn({INT, INT}, NONE),
        [](UiModule&, std::size_t from, std::size_t to) {
            return std::vector<embed::Value>{embed::Value(std::int64_t(from)), embed::Value(std::int64_t(to))};
        },
        "The user moved a row (`reorderable`): from its index to the one it has now. A `ui::ListModel` has moved the "
        "element already; another model is changed here.");
    addHandler(
        klass,
        module,
        "onDropped",
        &ItemView::dropped,
        fn({classes.dragEvent->type(), INT}, NONE),
        [](UiModule& m, const DragEvent& event, std::size_t index) {
            std::vector<embed::Value> arguments = dragEventArguments(m, event);
            arguments.emplace_back(std::int64_t(index));
            return arguments;
        },
        "A drag of one of its `dropKeys` was released between its rows: before the row at the index (`count`: after "
        "the last). The row of another view is `e.source` (`if (e.source is BookRow) { ... }`).");
    addHandler(
        klass,
        module,
        "onDragFinished",
        &ItemView::rowDragFinished,
        fn({INT, classes.dropAction->type()}, NONE),
        [](UiModule& m, std::size_t index, DropAction action) {
            const Constant value = m.vm()->context().makeEnum(*m.classes().dropAction, ikiint64_t(action));
            return std::vector<embed::Value>{
                embed::Value(std::int64_t(index)),
                embed::Value::fromConstant(*m.vm(), value, m.classes().dropAction->type())};
        },
        "A row dragged out of the view was dropped elsewhere with the action (`Move`: remove its element here), or "
        "refused (`None`).");
    addHandler(
        klass,
        module,
        "onActivated",
        &ItemView::activated,
        fn({INT}, NONE),
        [](UiModule&, std::size_t index) { return std::vector<embed::Value>{embed::Value(std::int64_t(index))}; },
        "A row was chosen: a double click on it (a click with `activateOnClick`), or Return; the handler takes its "
        "index.");
    klass.document(
        "setRows",
        "The rows, from a program without components: the elements of the model, each shown by the item that the "
        "function makes from two `ui::Property`, the element and its index. The item is given to other elements: "
        "it follows them with bindings (`text.properties.text.bind(() => element.value.title)`). In a component "
        "it is a `for` in the view.");
    klass.document(
        "scrollToIndex",
        "Brings a row into sight, with the least movement or where it is said (`ui::RowPosition`), animated or at "
        "once.");
    klass.document("indexAt", "The row at a point of the view, -1 for none.");
    klass.document("isSelected", "The row is selected; a binding that calls it follows the selection.");
    klass.document("select", "Selects the row too (the only one, when one is at a time).");
    klass.document("deselect", "The row is not selected any more.");
    klass.document("selectRange", "Selects the rows from the first to the last too.");
    klass.document("selectAll", "Selects every row, when many can be.");
    klass.document("clearSelection", "No row is selected any more.");
    klass.document(
        {},
        "What the views of rows share: a `ui::Flickable` that shows the elements of a model or of a list of any "
        "length, and makes only the rows in sight. In a component the rows are its `for`; what is written before "
        "and after it scrolls with them.");
}

void addListView(ItemClass& builder, UiModule& module, UiModule::Classes& classes)
{
    const auto sectionType = optional(fn({INT}, STRING));
    const auto headerType = optional(fn({STRING}, classes.item->type()));
    builder
        .real<ListView>(
            "estimatedRowHeight",
            &ListViewProperties::estimatedRowHeight,
            [](const ListView& v) { return v.estimatedRowHeight(); },
            [](ListView& v, float height) { v.setEstimatedRowHeight(height); },
            {"Behavior", Variant(ikireal64_t{24}), 1.0, std::nullopt, 1.0},
            "The height that the rows are taken for before the first ones are measured (then their average).")
        .property<ListView>(
            "section",
            &ListViewProperties::section,
            sectionType,
            [&module](NativeContext&, ListView& v) { return scriptOf(module, v).section.get(); },
            [&module](NativeContext& context, ListView& v, const Constant& value) {
                scriptOf(module, v).section.set(context, value);
                v.setSections(!isNone(value));
                v.propertyChanged(ListViewProperties::section);
            },
            {"Behavior", Variant()},
            "The section of the row at an index (`(index) => contacts.get(index).initial`): the rows of a section are "
            "together in the model, its title goes above them and stays at the top while they are there; an empty text: "
            "none.")
        .property<ListView>(
            "sectionHeader",
            &ListViewProperties::sectionHeader,
            headerType,
            [&module](NativeContext&, ListView& v) { return scriptOf(module, v).sectionHeader.get(); },
            [&module](NativeContext& context, ListView& v, const Constant& value) {
                scriptOf(module, v).sectionHeader.set(context, value);
                v.setSections(v.hasSections());
                v.propertyChanged(ListViewProperties::sectionHeader);
            },
            {"Appearance", Variant()},
            "Makes the title of a section, as wide as the view; none: its name.");
}

// U23b: of the views that show the levels of a tree.
void addLevels(ItemClass& builder, UiModule::Classes& classes)
{
    builder
        .real<ListView>(
            "indentation",
            &ListViewProperties::indentation,
            [](const ListView& v) { return v.indentation(); },
            [](ListView& v, float indentation) { v.setIndentation(indentation); },
            {"Layout", Variant(ikireal64_t{16}), 0.0, std::nullopt, 1.0},
            "How far the rows inside another one are from it, when the model is a `ui::TreeModel`.")
        .color<ListView>(
            "arrowColor",
            &ListViewProperties::arrowColor,
            classes,
            [](const ListView& v) { return v.arrowColor(); },
            [](ListView& v, const Color& c) { v.setArrowColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The arrow that opens and closes a row of a tree.");
}

void addGridView(ItemClass& builder)
{
    builder
        .real<GridView>(
            "cellWidth",
            &GridViewProperties::cellWidth,
            [](const GridView& v) { return v.cellWidth(); },
            [](GridView& v, float width) { v.setCellWidth(width); },
            {"Layout", Variant(ikireal64_t{120}), 1.0, std::nullopt, 1.0},
            "")
        .real<GridView>(
            "cellHeight",
            &GridViewProperties::cellHeight,
            [](const GridView& v) { return v.cellHeight(); },
            [](GridView& v, float height) { v.setCellHeight(height); },
            {"Layout", Variant(ikireal64_t{120}), 1.0, std::nullopt, 1.0},
            "")
        .flag<GridView>(
            "fillWidth",
            &GridViewProperties::fillWidth,
            [](const GridView& v) { return v.fillsWidth(); },
            [](GridView& v, bool fills) { v.setFillsWidth(fills); },
            {"Layout", Variant(ikibool_t{false})},
            "The cells are wider than `cellWidth` to fill the lines.");
}

void addTableView(ItemClass& builder, UiModule& module, UiModule::Classes& classes)
{
    NativeClass& klass = builder.native();
    builder
        .property<TableView>(
            "columns",
            &TableViewProperties::columns,
            Type::list(classes.tableColumn->type()),
            [&module](NativeContext& context, TableView& v) {
                std::vector<Constant> columns;

                for (const TracedValue& column : scriptOf(module, v).columns) {
                    columns.push_back(column.get());
                }

                return context.makeList(std::move(columns));
            },
            [&module](NativeContext& context, TableView& v, const Constant& value) {
                const std::vector<Constant> columns = asList(value);
                setColumns(module, context, v, columns);
            },
            {},
            "Its columns, in order: those written in it in a component.")
        .real<TableView>(
            "cellPadding",
            &TableViewProperties::cellPadding,
            [](const TableView& v) { return v.cellPadding(); },
            [](TableView& v, float padding) { v.setCellPadding(padding); },
            {"Layout", Variant(ikireal64_t{8}), 0.0, std::nullopt, 1.0},
            "The room at the sides of a cell.")
        .real<TableView>(
            "rowPadding",
            &TableViewProperties::rowPadding,
            [](const TableView& v) { return v.rowPadding(); },
            [](TableView& v, float padding) { v.setRowPadding(padding); },
            {"Layout", Variant(ikireal64_t{4}), 0.0, std::nullopt, 1.0},
            "The room above and below the cells.")
        .property<TableView>(
            "sortColumn",
            &TableViewProperties::sortColumn,
            INT,
            [](NativeContext&, TableView& v) { return rowNumber(v.sortColumn()); },
            [](NativeContext&, TableView& v, const Constant& value) { v.setSortColumn(rowIndex(value)); },
            {"Behavior", Variant(ikiint64_t{-1})},
            "The column that the rows are sorted by, as the header shows, -1 for none: `onSorted` sorts them.")
        .flag<TableView>(
            "sortDescending",
            &TableViewProperties::sortDescending,
            [](const TableView& v) { return v.sortsDescending(); },
            [](TableView& v, bool descending) { v.setSortDescending(descending); },
            {"Behavior", Variant(ikibool_t{false})},
            "The greatest first.");
    klass.method("toggleSort",
                 fn({INT}, NONE),
                 [](NativeContext&, Args args) {
                     itemData<TableView>(args[0]).toggleSort(rowIndex(args[1]));
                     return none();
                 },
                 {"column"});
    klass.document("toggleSort",
                   "What a click on the title of a column does: the rows are sorted by it, or the other way around.");
    // The view gives the values with the signal.
    klass.method("onSorted",
                 fn({fn({INT, BOOL}, NONE)}, NONE),
                 [&module](NativeContext& context, Args args) {
                     auto& view = itemData<TableView>(args[0]);
                     ScriptItem& script = scriptOf(module, view);
                     const std::size_t index = script.handlers.size();
                     script.handlers.emplace_back();
                     script.handlers.back().set(context, args[1], fn({INT, BOOL}, NONE));
                     view.sortChanged.connect([&module, raw = &view, index] {
                         const auto keep = raw->shared_from_this();
                         const ScriptItem* owner = scriptOf(*raw);

                         if (owner == nullptr || index >= owner->handlers.size() || module.vm() == nullptr) {
                             return;
                         }

                         const embed::Value function = owner->handlers[index].get(*module.vm());

                         if (!function.isNone()) {
                             const std::size_t column = raw->sortColumn();
                             module.call(function,
                                         {embed::Value(column == NoIndex ? std::int64_t{-1} : std::int64_t(column)),
                                          embed::Value(raw->sortsDescending())});
                         }
                     });
                     return none();
                 },
                 {"handler"});
    klass.document(
        "onSorted",
        "The rows have to be sorted by another column, or the other way around: the handler takes the column and "
        "whether the greatest come first, and sorts the model (`files.sortBy((f) => f.name, descending)`).");
}

} // namespace

bool addTableColumn(UiModule& module, const Constant& parent, const Constant& child)
{
    if (columnOf(module, child) == nullptr || module.vm() == nullptr) {
        return false;
    }

    // The objects of a view go in its content.
    Item* item = UiModule::itemOf(parent);
    auto* table = dynamic_cast<TableView*>(item->parent() != nullptr ? item->parent() : item);

    if (table == nullptr) {
        return false;
    }

    std::vector<Constant> columns;

    for (const TracedValue& column : scriptOf(module, *table).columns) {
        columns.push_back(column.get());
    }

    columns.push_back(child);
    setColumns(module, module.vm()->machine(), *table, columns);
    return true;
}

void addItemViews(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    classes.selectionMode = &ui.addEnum("SelectionMode", {"None", "Single", "Multiple"});
    ui.document(
        "SelectionMode",
        "Which rows of a view can be selected: with `Multiple`, Ctrl (Command on macOS) and a click adds a row, "
        "Shift extends the selection from the last one.");
    classes.rowPosition = &ui.addEnum("RowPosition", {"Visible", "Start", "Center", "End"});
    ui.document("RowPosition", "Where a view brings a row (`scrollToIndex()`); `Visible`: with the least movement.");
    addColumnClass(ui, module, classes);

    auto& viewClass = ui.addClass("ItemView");
    classes.itemView = &viewClass;
    viewClass.base(*classes.flickable);
    ItemClass view(ui, module, classes, viewClass, classes.flickableClass.get());
    addItemView(view, module, classes);

    auto& listClass = ui.addClass("ListView");
    classes.listView = &listClass;
    classes.itemClasses["ListView"] = &listClass;
    listClass.base(viewClass);
    ItemClass list(ui, module, classes, listClass, &view);
    addListView(list, module, classes);
    listClass.document({}, "Rows one under the other, each as high as what it holds and as wide as the view.");
    addConstructor<ListView>(module, classes, list, "A list.");

    auto& gridClass = ui.addClass("GridView");
    classes.gridView = &gridClass;
    classes.itemClasses["GridView"] = &gridClass;
    gridClass.base(viewClass);
    ItemClass grid(ui, module, classes, gridClass, &view);
    addGridView(grid);
    gridClass.document({}, "Cells of one size, in lines as wide as the view (photos, icons).");
    addConstructor<GridView>(module, classes, grid, "A grid.");

    auto& tableClass = ui.addClass("TableView");
    classes.tableView = &tableClass;
    classes.itemClasses["TableView"] = &tableClass;
    tableClass.base(listClass);
    ItemClass table(ui, module, classes, tableClass, &list);
    addTableView(table, module, classes);
    addLevels(table, classes);
    tableClass.document(
        {},
        "A list whose rows are cells in columns (`ui::TableColumn`): the first object of the `for` is the "
        "cell of the first column, and so on. Over a `ui::TreeModel` the first column has the arrows of a "
        "`ui::TreeView`. `controls::TableView` has a header too.");
    addConstructor<TableView>(module, classes, table, "A table.");

    auto& treeClass = ui.addClass("TreeView");
    classes.treeView = &treeClass;
    classes.itemClasses["TreeView"] = &treeClass;
    treeClass.base(listClass);
    ItemClass tree(ui, module, classes, treeClass, &list);
    addLevels(tree, classes);
    treeClass.document(
        {},
        "The rows of a `ui::TreeModel`, indented by their depth, with an arrow before those that have others inside: a "
        "click on it opens and closes them, and so do Right and Left, which then go to the first one inside and to the one "
        "around.");
    addConstructor<TreeView>(module, classes, tree, "A tree.");
}

} // namespace ikizama::gui::module
