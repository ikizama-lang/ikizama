// The views of the grouped properties of the items: `item.anchors`, `item.layout`, `area.drag`.
#include "items/mousearea.h"
#include "module/classes.h"
#include "module/itemviews.h"

#include <cmath>
#include <type_traits>
#include <utility>

namespace ikizama::gui::module {

namespace {

Item* viewItem(const AnchorsView& view)
{
    return view.item.get();
}
Item* viewItem(const LayoutView& view)
{
    return view.item.get();
}
Item* viewItem(const DragView& view)
{
    return view.area.get();
}

template <typename View>
View makeView(Item& item)
{
    if constexpr (std::is_same_v<View, DragView>) {
        return {std::static_pointer_cast<MouseArea>(item.shared_from_this())};
    }
    else {
        return {item.shared_from_this()};
    }
}

AnchorLine readLine(const Constant& value, bool horizontalEdge, const char* name)
{
    if (isNone(value)) {
        return {};
    }

    const AnchorLine& line = valueOf<AnchorLineValue>(value).line;
    const bool horizontal = line.edge == AnchorEdge::Top || line.edge == AnchorEdge::VerticalCenter ||
                            line.edge == AnchorEdge::Bottom || line.edge == AnchorEdge::Baseline;
    if (horizontal != horizontalEdge) {
        invalidArgument(std::string("anchors.") + name + " takes " +
                        (horizontalEdge ? "a horizontal line: top, verticalCenter, bottom or baseline"
                                        : "a vertical line: left, horizontalCenter or right"));
    }

    return line;
}

// U18: the properties of a view of an item, for the bindings of the components (`anchors.margins: spacing;`): each has a
// key of its own in the graph, and a write by the program breaks its binding.
template <typename View>
void addViewProperties(UiModule::Classes& classes, NativeClass& klass, const char* viewName)
{
    for (const auto* property : klass.ownProperties()) {
        if (!property->setter) {
            continue;
        }

        auto& described = classes.viewProperties[{&klass, property->name}];
        described = std::make_unique<ViewProperty>();
        described->name = std::string(viewName) + "." + property->name;
        described->key = PropertyKey{described->name};
        described->klass = &klass;
        described->itemOf = [](const Constant& view) -> Item& {
            return *viewItem(valueOf<View>(view));
        };
        described->makeView = [&klass](NativeContext& context, Item& item) {
            return context.makeInstance(klass, std::make_shared<View>(makeView<View>(item)));
        };
        const ViewProperty* target = described.get();
        const NativeImplementation set = property->setter->implementation;
        described->set = [target, set](NativeContext& context, Args args) {
            target->itemOf(args[0]).propertyWritten(target->key);
            return set(context, args);
        };
        property->setter->implementation = described->set;
    }
}

} // namespace

void addViews(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    // U14: what the views read is observed as a whole (the anchors, the layout properties, the drag of an item).
    const auto anchorsOf = [&module](const Constant& view) -> const Anchors& {
        const Item& item = *valueOf<AnchorsView>(view).item;
        track(module, item, ItemProperties::anchors);
        return item.anchors();
    };
    const auto layoutOf = [&module](const Constant& view) -> const LayoutProperties& {
        const Item& item = *valueOf<LayoutView>(view).item;
        track(module, item, ItemProperties::layout);
        return item.layoutProperties();
    };
    const auto dragOf = [&module](const Constant& view) -> const DragOptions& {
        const MouseArea& area = *valueOf<DragView>(view).area;
        track(module, area, MouseAreaProperties::drag);
        return area.drag();
    };
    auto& lineClass = ui.addClass("AnchorLine");
    classes.anchorLine = &lineClass;
    lineClass.document({},
                       "An edge or a center of an item (`item.left`, `item.verticalCenter`) for the anchors of "
                       "another: `label.anchors.left = icon.right`.");
    const auto lineType = optional(lineClass.type());
    const auto itemType = optional(classes.item->type());

    auto& anchors = ui.addClass("Anchors");
    classes.anchors = &anchors;
    const auto edit = [](const Constant& view, const auto& change) {
        Item& item = *valueOf<AnchorsView>(view).item;
        Anchors value = item.anchors();
        change(value);
        item.setAnchors(std::move(value));
    };
    const auto line = [&](const char* name, AnchorLine Anchors::* member, bool horizontal) {
        anchors.property(
            name,
            lineType,
            [member, &classes, anchorsOf](NativeContext& context, Args args) {
                const AnchorLine& value = anchorsOf(args[0]).*member;

                if (!value.isSet()) {
                    return none();
                }

                return context.makeInstance(*classes.anchorLine,
                                            std::make_shared<AnchorLineValue>(AnchorLineValue{value}));
            },
            [edit, member, horizontal, name](NativeContext&, Args args) {
                const AnchorLine value = readLine(args[1], horizontal, name);
                edit(args[0], [&](Anchors& a) { a.*member = value; });
                return none();
            });
    };
    line("left", &Anchors::left, false);
    line("horizontalCenter", &Anchors::horizontalCenter, false);
    line("right", &Anchors::right, false);
    line("top", &Anchors::top, true);
    line("verticalCenter", &Anchors::verticalCenter, true);
    line("bottom", &Anchors::bottom, true);
    line("baseline", &Anchors::baseline, true);
    // The item all four edges (or the two centers) follow, when they follow one item.
    const auto target = [&module](NativeContext& context,
                                  const Item& item,
                                  std::initializer_list<const AnchorLine*> lines) -> Constant {
        std::shared_ptr<Item> common;

        for (const AnchorLine* l : lines) {
            std::shared_ptr<Item> other =
                l->parent && item.parent() != nullptr ? item.parent()->shared_from_this() : l->item.lock();
            if (!l->isSet() || !other || (common && other != common)) {
                return none();
            }

            common = other;
        }

        return module.instanceOf(context, common);
    };
    anchors.property(
        "fill",
        itemType,
        [target, anchorsOf](NativeContext& context, Args args) {
            const Item& item = *valueOf<AnchorsView>(args[0]).item;
            const Anchors& a = anchorsOf(args[0]);
            return target(context, item, {&a.left, &a.right, &a.top, &a.bottom});
        },
        [edit](NativeContext&, Args args) {
            Item* other = isNone(args[1]) ? nullptr : UiModule::itemOf(args[1]);
            edit(args[0], [&](Anchors& a) {
                for (AnchorLine* l : {&a.left, &a.right, &a.top, &a.bottom, &a.horizontalCenter, &a.verticalCenter}) {
                    *l = {};
                }

                if (other != nullptr) {
                    const Anchors filled = Anchors::fill(other->shared_from_this());
                    a.left = filled.left;
                    a.right = filled.right;
                    a.top = filled.top;
                    a.bottom = filled.bottom;
                }
            });
            return none();
        });
    anchors.property(
        "centerIn",
        itemType,
        [target, anchorsOf](NativeContext& context, Args args) {
            const Item& item = *valueOf<AnchorsView>(args[0]).item;
            const Anchors& a = anchorsOf(args[0]);
            return target(context, item, {&a.horizontalCenter, &a.verticalCenter});
        },
        [edit](NativeContext&, Args args) {
            Item* other = isNone(args[1]) ? nullptr : UiModule::itemOf(args[1]);
            edit(args[0], [&](Anchors& a) {
                for (AnchorLine* l : {&a.left, &a.right, &a.top, &a.bottom, &a.horizontalCenter, &a.verticalCenter}) {
                    *l = {};
                }

                if (other != nullptr) {
                    const Anchors centered = Anchors::centerIn(other->shared_from_this());
                    a.horizontalCenter = centered.horizontalCenter;
                    a.verticalCenter = centered.verticalCenter;
                }
            });
            return none();
        });
    const auto number = [&](const char* name, float Anchors::* member) {
        anchors.property(
            name,
            REAL,
            [member, anchorsOf](NativeContext&, Args args) { return module::real(anchorsOf(args[0]).*member); },
            [edit, member, name](NativeContext&, Args args) {
                const float value = asFinite(args[1], name);
                edit(args[0], [&](Anchors& a) { a.*member = value; });
                return none();
            });
    };
    number("margins", &Anchors::margins);
    number("horizontalCenterOffset", &Anchors::horizontalCenterOffset);
    number("verticalCenterOffset", &Anchors::verticalCenterOffset);
    number("baselineOffset", &Anchors::baselineOffset);
    const auto margin = [&](const char* name, std::optional<float> Anchors::* member) {
        anchors.property(
            name,
            optional(REAL),
            [member, anchorsOf](NativeContext&, Args args) {
                const auto& value = anchorsOf(args[0]).*member;
                return value ? module::real(*value) : none();
            },
            [edit, member, name](NativeContext&, Args args) {
                const std::optional<float> value =
                    isNone(args[1]) ? std::nullopt : std::optional<float>(asFinite(args[1], name));
                edit(args[0], [&](Anchors& a) { a.*member = value; });
                return none();
            });
    };
    margin("leftMargin", &Anchors::leftMargin);
    margin("topMargin", &Anchors::topMargin);
    margin("rightMargin", &Anchors::rightMargin);
    margin("bottomMargin", &Anchors::bottomMargin);
    anchors
        .method("fillParent",
                fn({REAL}, NONE),
                [edit](NativeContext&, Args args) {
                    const float margins = asFinite(args[1], "the margins");
                    edit(args[0], [&](Anchors& a) { a = Anchors::fill(nullptr, margins); });
                    return none();
                },
                {{"margins", Variant(ikireal64_t{0})}})
        .method("centerInParent",
                fn({}, NONE),
                [edit](NativeContext&, Args args) {
                    edit(args[0], [](Anchors& a) { a = Anchors::centerIn(nullptr); });
                    return none();
                })
        .method("clear", fn({}, NONE), [edit](NativeContext&, Args args) {
            edit(args[0], [](Anchors& a) { a = Anchors(); });
            return none();
        });
    anchors.document({},
                     "The anchors of an item (`item.anchors`): its edges and centers follow lines of its parent or "
                     "of a sibling (`item.anchors.left = other.right`), with margins. Ignored in a positioner or a "
                     "layout, which places its children itself.");
    anchors.document("fillParent", "The four edges on those of the parent, whichever it is, with the margins.");
    anchors.document("centerInParent", "The two centers on those of the parent.");
    anchors.document("clear", "No anchor.");
    anchors.document("fill", "The four edges on those of the item (none: no anchor).");
    anchors.document("centerIn", "The two centers on those of the item.");
    anchors.document("margins", "The margin of each edge whose own is not set.");
    addViewProperties<AnchorsView>(classes, anchors, "anchors");

    // ui::LayoutProperties.
    auto& layout = ui.addClass("LayoutProperties");
    classes.layoutProperties = &layout;
    const auto editLayout = [](const Constant& view, const auto& change) {
        Item& item = *valueOf<LayoutView>(view).item;
        LayoutProperties value = item.layoutProperties();
        change(value);
        item.setLayoutProperties(std::move(value));
    };
    const auto fill = [&](const char* name, std::optional<bool> LayoutProperties::* member, bool width) {
        layout.property(
            name,
            BOOL,
            [member, width, layoutOf](NativeContext&, Args args) {
                const Item& item = *valueOf<LayoutView>(args[0]).item;
                (void)layoutOf(args[0]);
                const auto constraints = item.sizeConstraints();
                return boolean(
                    (item.layoutProperties().*member).value_or(width ? constraints.fillWidth : constraints.fillHeight));
            },
            [editLayout, member](NativeContext&, Args args) {
                const bool value = asBool(args[1]);
                editLayout(args[0], [&](LayoutProperties& p) { p.*member = value; });
                return none();
            });
    };
    fill("fillWidth", &LayoutProperties::fillWidth, true);
    fill("fillHeight", &LayoutProperties::fillHeight, false);
    const auto size = [&](const char* name, std::optional<float> LayoutProperties::* member) {
        layout.property(
            name,
            optional(REAL),
            [member, layoutOf](NativeContext&, Args args) {
                const auto& value = layoutOf(args[0]).*member;
                return value ? module::real(*value) : none();
            },
            [editLayout, member, name](NativeContext&, Args args) {
                const std::optional<float> value =
                    isNone(args[1]) ? std::nullopt : std::optional<float>(float(asReal(args[1])));
                if (value && std::isnan(*value)) {
                    invalidArgument(std::string(name) + " must be a number");
                }

                editLayout(args[0], [&](LayoutProperties& p) { p.*member = value; });
                return none();
            });
    };
    size("minimumWidth", &LayoutProperties::minimumWidth);
    size("minimumHeight", &LayoutProperties::minimumHeight);
    size("preferredWidth", &LayoutProperties::preferredWidth);
    size("preferredHeight", &LayoutProperties::preferredHeight);
    size("maximumWidth", &LayoutProperties::maximumWidth);
    size("maximumHeight", &LayoutProperties::maximumHeight);
    size("leftMargin", &LayoutProperties::leftMargin);
    size("topMargin", &LayoutProperties::topMargin);
    size("rightMargin", &LayoutProperties::rightMargin);
    size("bottomMargin", &LayoutProperties::bottomMargin);
    const auto factor = [&](const char* name, float LayoutProperties::* member) {
        layout.property(
            name,
            REAL,
            [member, layoutOf](NativeContext&, Args args) { return module::real(layoutOf(args[0]).*member); },
            [editLayout, member, name](NativeContext&, Args args) {
                const float value = asFinite(args[1], name);
                editLayout(args[0], [&](LayoutProperties& p) { p.*member = value; });
                return none();
            });
    };
    factor("horizontalStretch", &LayoutProperties::horizontalStretch);
    factor("verticalStretch", &LayoutProperties::verticalStretch);
    factor("margins", &LayoutProperties::margins);
    const auto cell = [&](const char* name, int LayoutProperties::* member, int minimum) {
        layout.property(
            name,
            INT,
            [member, layoutOf](NativeContext&, Args args) { return integer(layoutOf(args[0]).*member); },
            [editLayout, member, name, minimum](NativeContext&, Args args) {
                const auto value = asInt(args[1]);

                if (value < minimum || value > 100000) {
                    invalidArgument(std::string(name) + " is out of range: " + std::to_string(value));
                }

                editLayout(args[0], [&](LayoutProperties& p) { p.*member = int(value); });
                return none();
            });
    };
    cell("row", &LayoutProperties::row, -1);
    cell("column", &LayoutProperties::column, -1);
    cell("rowSpan", &LayoutProperties::rowSpan, 1);
    cell("columnSpan", &LayoutProperties::columnSpan, 1);
    const auto align = [&](const char* name, Alignment LayoutProperties::* member) {
        layout.property(
            name,
            classes.alignment->type(),
            [member, &classes, layoutOf](NativeContext& context, Args args) {
                return context.makeEnum(*classes.alignment, ikiint64_t(layoutOf(args[0]).*member));
            },
            [editLayout, member](NativeContext&, Args args) {
                const auto value = Alignment(asInt(args[1]));
                editLayout(args[0], [&](LayoutProperties& p) { p.*member = value; });
                return none();
            });
    };
    align("horizontalAlignment", &LayoutProperties::horizontalAlignment);
    align("verticalAlignment", &LayoutProperties::verticalAlignment);
    layout.document({},
                    "The properties of an item as the child of a `ui::RowLayout`, `ui::ColumnLayout` or "
                    "`ui::GridLayout` (`item.layout`): fill, sizes, stretch, cell and span, alignment and margins. "
                    "The sizes left as none take the item's own.");
    addViewProperties<LayoutView>(classes, layout, "layout");

    // ui::Drag.
    auto& drag = ui.addClass("Drag");
    classes.drag = &drag;
    const auto editDrag = [](const Constant& view, const auto& change) {
        MouseArea& area = *valueOf<DragView>(view).area;
        DragOptions value = area.drag();
        change(value);
        area.setDrag(std::move(value));
    };
    drag.property(
        "target",
        itemType,
        [&module, dragOf](NativeContext& context, Args args) {
            const auto target = dragOf(args[0]).target.lock();
            return target ? module.instanceOf(context, target) : none();
        },
        [editDrag](NativeContext&, Args args) {
            Item* target = isNone(args[1]) ? nullptr : UiModule::itemOf(args[1]);
            editDrag(args[0], [&](DragOptions& d) {
                d.target = target != nullptr ? target->shared_from_this() : std::shared_ptr<Item>();
            });
            return none();
        });
    drag.property(
        "axis",
        classes.dragAxis->type(),
        [&classes, dragOf](NativeContext& context, Args args) {
            return context.makeEnum(*classes.dragAxis, ikiint64_t(dragOf(args[0]).axis));
        },
        [editDrag](NativeContext&, Args args) {
            const auto axis = DragAxis(asInt(args[1]));
            editDrag(args[0], [&](DragOptions& d) { d.axis = axis; });
            return none();
        });
    const auto bound = [&](const char* name, float DragOptions::* member) {
        drag.property(
            name,
            REAL,
            [member, dragOf](NativeContext&, Args args) { return module::real(dragOf(args[0]).*member); },
            [editDrag, member, name](NativeContext&, Args args) {
                const double value = asReal(args[1]);

                if (std::isnan(value)) {
                    invalidArgument(std::string(name) + " must be a number");
                }

                editDrag(args[0], [&](DragOptions& d) { d.*member = float(value); });
                return none();
            });
    };
    bound("minimumX", &DragOptions::minimumX);
    bound("maximumX", &DragOptions::maximumX);
    bound("minimumY", &DragOptions::minimumY);
    bound("maximumY", &DragOptions::maximumY);
    bound("threshold", &DragOptions::threshold);
    drag.document({},
                  "What a `ui::MouseArea` drags (`area.drag`): its target moves with the pointer along the axis, "
                  "inside the bounds (in the units of its parent).");
    addViewProperties<DragView>(classes, drag, "drag");
}

} // namespace ikizama::gui::module
