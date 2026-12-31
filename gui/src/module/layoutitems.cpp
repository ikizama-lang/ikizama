// The items of the module ui that place their children: the positioners, the layouts, ui::StackLayout.
#include "items/layouts.h"
#include "items/positioners.h"
#include "module/classes.h"
#include "module/itemclass.h"

#include <type_traits>

namespace ikizama::gui::module {

void addLayouts(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item)
{
    auto& itemClass = *classes.item;
    // The positioners: ui::Positioner (no constructor), ui::Row, ui::Column, ui::Flow.
    auto& positionerClass = ui.addClass("Positioner");
    positionerClass.base(itemClass);
    ItemClass positioner(ui, module, classes, positionerClass, &item);
    const auto paddings = [](ItemClass& builder, auto* tag) {
        using T = std::remove_pointer_t<decltype(tag)>;
        const auto side = [&builder](const char* name, const PropertyKey* key, float Padding::* member) {
            builder.real<T>(
                name,
                key,
                [member](const T& p) { return p.padding().*member; },
                [member](T& p, float v) {
                    Padding padding = p.padding();
                    padding.*member = v;
                    p.setPadding(padding);
                },
                {"Layout", Variant(ikireal64_t{0}), 0.0},
                "");
        };
        builder.real<T>(
            "padding",
            &PaddingProperties::padding,
            [](const T& p) { return p.padding().left; },
            [](T& p, float v) { p.setPadding(Padding::all(v)); },
            {"Layout", Variant(ikireal64_t{0}), 0.0},
            "The space between its edges and its children, on the four sides.");
        side("paddingLeft", &PaddingProperties::paddingLeft, &Padding::left);
        side("paddingTop", &PaddingProperties::paddingTop, &Padding::top);
        side("paddingRight", &PaddingProperties::paddingRight, &Padding::right);
        side("paddingBottom", &PaddingProperties::paddingBottom, &Padding::bottom);
    };
    positioner.real<Positioner>(
        "spacing",
        &PositionerProperties::spacing,
        [](const Positioner& p) { return p.spacing(); },
        [](Positioner& p, float v) { p.setSpacing(v); },
        {"Layout", Variant(ikireal64_t{0})},
        "The space between two children.");
    paddings(positioner, static_cast<Positioner*>(nullptr));
    positionerClass.document({},
                             "The base of `ui::Row`, `ui::Column` and `ui::Flow`: they place their children one after "
                             "the other, never resizing them.");

    const auto rowLike = [&](const char* name, NativeClass*& slot, auto* tag, const char* documentation) {
        using T = std::remove_pointer_t<decltype(tag)>;
        auto& klass = ui.addClass(name);
        slot = &klass;
        classes.itemClasses[name] = &klass;
        klass.base(positionerClass);
        ItemClass builder(ui, module, classes, klass, &positioner);
        builder.choice<T, Alignment>(
            "alignment",
            &PositionerProperties::alignment,
            *classes.alignment,
            [](const T& p) { return p.alignment(); },
            [](T& p, Alignment v) { p.setAlignment(v); },
            {"Layout", Variant(ikiint64_t(Alignment::Auto))},
            "Where the children go across.");
        klass.document({}, documentation);
        addConstructor<T>(module, classes, builder, documentation);
    };
    rowLike("Row", classes.row, static_cast<Row*>(nullptr), "Places its children in a row, left to right.");
    rowLike("Column", classes.column, static_cast<Column*>(nullptr), "Places its children in a column, top to bottom.");
    {
        auto& klass = ui.addClass("Flow");
        classes.flow = &klass;
        classes.itemClasses["Flow"] = &klass;
        klass.base(positionerClass);
        ItemClass builder(ui, module, classes, klass, &positioner);
        builder.choice<Flow, FlowDirection>(
            "flow",
            &PositionerProperties::flow,
            *classes.flowDirection,
            [](const Flow& f) { return f.flow(); },
            [](Flow& f, FlowDirection v) { f.setFlow(v); },
            {"Layout", Variant(ikiint64_t(FlowDirection::LeftToRight))},
            "Rows that wrap at its width, or columns that wrap at its height.");
        klass.document({}, "Places its children in rows that wrap at its width (or columns at its height).");
        addConstructor<Flow>(module, classes, builder, "A flow.");
    }

    // The layouts: ui::Layout (no constructor), ui::RowLayout, ui::ColumnLayout, ui::GridLayout.
    auto& layoutClass = ui.addClass("Layout");
    layoutClass.base(itemClass);
    ItemClass layout(ui, module, classes, layoutClass, &item, "LayoutItemProperties");
    paddings(layout, static_cast<Layout*>(nullptr));
    layoutClass.document({},
                         "The base of `ui::RowLayout`, `ui::ColumnLayout` and `ui::GridLayout`: they size and place "
                         "their children by their `layout` properties.");
    const auto linear = [&](const char* name, NativeClass*& slot, auto* tag, const char* documentation) {
        using T = std::remove_pointer_t<decltype(tag)>;
        auto& klass = ui.addClass(name);
        slot = &klass;
        classes.itemClasses[name] = &klass;
        klass.base(layoutClass);
        ItemClass builder(ui, module, classes, klass, &layout);
        builder.real<T>(
            "spacing",
            &LayoutItemProperties::spacing,
            [](const T& l) { return l.spacing(); },
            [](T& l, float v) { l.setSpacing(v); },
            {"Layout", Variant(ikireal64_t{0})},
            "The space between two children.");
        klass.document({}, documentation);
        addConstructor<T>(module, classes, builder, documentation);
    };
    linear("RowLayout",
           classes.rowLayout,
           static_cast<RowLayout*>(nullptr),
           "Sizes and places its children in a row: those that fill share the space left.");
    linear("ColumnLayout",
           classes.columnLayout,
           static_cast<ColumnLayout*>(nullptr),
           "Sizes and places its children in a column: those that fill share the space left.");
    {
        auto& klass = ui.addClass("GridLayout");
        classes.gridLayout = &klass;
        classes.itemClasses["GridLayout"] = &klass;
        klass.base(layoutClass);
        ItemClass builder(ui, module, classes, klass, &layout);
        builder
            .whole<GridLayout>(
                "columns",
                &LayoutItemProperties::columns,
                [](const GridLayout& g) { return g.columnLimit(); },
                [](GridLayout& g, std::int64_t v) { g.setColumns(int(std::clamp<std::int64_t>(v, 0, 100000))); },
                {"Layout", Variant(ikiint64_t{0}), 0.0},
                "The columns of a grid filled by rows (0: as many as the children).")
            .whole<GridLayout>(
                "rows",
                &LayoutItemProperties::rows,
                [](const GridLayout& g) { return g.rowLimit(); },
                [](GridLayout& g, std::int64_t v) { g.setRows(int(std::clamp<std::int64_t>(v, 0, 100000))); },
                {"Layout", Variant(ikiint64_t{0}), 0.0},
                "The rows of a grid filled by columns (0: as many as the children).")
            .choice<GridLayout, FlowDirection>(
                "flow",
                &LayoutItemProperties::flow,
                *classes.flowDirection,
                [](const GridLayout& g) {
                    return g.flow() == GridFlow::TopToBottom ? FlowDirection::TopToBottom : FlowDirection::LeftToRight;
                },
                [](GridLayout& g, FlowDirection v) {
                    g.setFlow(v == FlowDirection::TopToBottom ? GridFlow::TopToBottom : GridFlow::LeftToRight);
                },
                {"Layout", Variant(ikiint64_t(FlowDirection::LeftToRight))},
                "How the children without a cell fill the grid.")
            .real<GridLayout>(
                "rowSpacing",
                &LayoutItemProperties::rowSpacing,
                [](const GridLayout& g) { return g.rowSpacing(); },
                [](GridLayout& g, float v) { g.setRowSpacing(v); },
                {"Layout", Variant(ikireal64_t{0})},
                "")
            .real<GridLayout>(
                "columnSpacing",
                &LayoutItemProperties::columnSpacing,
                [](const GridLayout& g) { return g.columnSpacing(); },
                [](GridLayout& g, float v) { g.setColumnSpacing(v); },
                {"Layout", Variant(ikireal64_t{0})},
                "");
        klass.document({}, "Sizes and places its children in a grid of cells (`item.layout.row`, `column`, spans).");
        addConstructor<GridLayout>(module, classes, builder, "A grid layout.");
    }
    {
        // U21.
        auto& klass = ui.addClass("StackLayout");
        classes.stackLayout = &klass;
        classes.itemClasses["StackLayout"] = &klass;
        klass.base(itemClass);
        ItemClass builder(ui, module, classes, klass, &item);
        builder.whole<StackLayout>(
            "currentIndex",
            &LayoutItemProperties::currentIndex,
            [](const StackLayout& s) { return s.currentIndex(); },
            [](StackLayout& s, std::int64_t v) { s.setCurrentIndex(int(std::clamp<std::int64_t>(v, -1, 100000))); },
            {"Layout", Variant(ikiint64_t{0}), -1.0},
            "The child shown, from 0; -1: none.");
        klass.document({},
                       "Its children on top of each other, each filling it, and only one shown: the pages of a "
                       "`TabBar`. It sets their `visible` itself; its implicit size is the one of the largest.");
        addConstructor<StackLayout>(module, classes, builder, "A stack of pages.");
    }
}

} // namespace ikizama::gui::module
