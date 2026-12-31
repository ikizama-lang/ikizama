#pragma once

// U10: how the files of the module ui declare a class of items (module/items.cpp, module/textedit.cpp): its properties with
// their metadata, the constructor with a named argument for each writable one, the handlers of its signals (internal).
#include "items/flickable.h"
#include "items/item.h"
#include "items/itemview.h"
#include "items/popup.h"
#include "items/scene.h"
#include "items/text.h"
#include "module/classes.h"

#include <array>
#include <cmath>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ikizama::gui::module {

template <typename T>
T& itemData(const Constant& c)
{
    return static_cast<T&>(*UiModule::itemOf(c));
}

// What a script reads of the geometry is up to date: the layout of the scene runs first when something changed.
inline void settle(const Item& item)
{
    if (Scene* scene = item.scene()) {
        scene->updateLayout();
    }
}

// A writable property of a class, for its constructor.
struct ConstructorProperty
{
    RawString name;
    Type type;
    NativeImplementation set;
    // Its type already takes none (`real?`): the argument is written as is.
    bool nullable = false;
    // U05: the path of a resource (its editor is "file"): a literal is relative to its file (NativeParameter::resource).
    bool resource = false;
};

// The setter of a typed property, nullptr for a read-only one (set is nullptr).
template <typename Set, typename Wrap>
auto setterOf(Set set, Wrap wrap)
{
    if constexpr (std::is_same_v<Set, std::nullptr_t>) {
        return nullptr;
    }
    else {
        return wrap(std::move(set));
    }
}

// Declares the properties of an item class with their metadata, and keeps the writable ones for its constructor. U14:
// each property is read through the reactive graph (a binding that reads it depends on it), a write by the program
// breaks its binding, and the class has its view of `item.properties` (`ui::TextProperties`), whose members are the
// properties as ui::Property values.
class ItemClass
{
public:
    ItemClass(NativeModule& ui,
              UiModule& module,
              UiModule::Classes& classes,
              NativeClass& klass,
              const ItemClass* base,
              const char* viewName = nullptr)
        : m_module(module)
        , m_classes(classes)
        , m_class(klass)
    {
        // The base is declared already.
        if (base != nullptr) {
            m_inherited = base->constructorProperties();
        }

        std::string name = klass.qualifiedName();
        const std::string shortName = name.substr(name.rfind("::") + 2);
        m_view = &addPropertiesView(ui,
                                    viewName != nullptr ? std::string(viewName) : shortName + "Properties",
                                    base != nullptr ? base->m_view : nullptr,
                                    name);
        NativeClass& view = *m_view;
        // Each class gives its own view (a more specific type than its base's).
        klass.property(
            "properties",
            view.type(),
            [&view](NativeContext& context, Args args) { return makePropertiesView(context, view, args[0]); },
            {},
            "Its properties as `ui::Property` values, to bind them and follow their changes: "
            "`item.properties.width.bind(() => other.width / 2.0)`.");
    }

    [[nodiscard]] NativeClass& native() const
    {
        return m_class;
    }

    // get(NativeContext&, T&) -> Constant; set(NativeContext&, T&, const Constant&), or nullptr for a read-only one. The
    // key of the property in the graph: nullptr for a constant, or a view whose own properties are observed.
    template <typename T, typename Get, typename Set>
    ItemClass& property(const char* name,
                        const PropertyKey* key,
                        const Type& type,
                        Get get,
                        Set set,
                        const Meta& meta,
                        const char* documentation)
    {
        ScriptProperty& described = m_classes.properties.emplace_back();
        described.name = name;
        described.className = m_class.qualifiedName();
        described.type = type;
        described.key = key;
        m_classes.propertiesByName[{&m_class, described.name}] = &described;
        described.get = [get](NativeContext& context, Item& item) {
            return get(context, static_cast<T&>(item));
        };
        const ScriptProperty* property = &described;
        UiModule& module = m_module;
        NativeImplementation getter = [property, &module](NativeContext& context, Args args) {
            return readProperty(module, context, *UiModule::itemOf(args[0]), *property);
        };
        NativeImplementation setter;

        if constexpr (!std::is_same_v<Set, std::nullptr_t>) {
            described.set = [set](NativeContext& context, Item& item, const Constant& value) {
                set(context, static_cast<T&>(item), value);
            };
            setter = [property, &module](NativeContext& context, Args args) {
                Item& item = *UiModule::itemOf(args[0]);

                // A write of the program: its binding breaks, whatever the setter of the item tells the graph.
                if (property->key != nullptr) {
                    item.propertyWritten(*property->key);

                    // U15: a property with a behavior is animated to the value.
                    if (const ScriptItem* script = scriptOf(item);
                        script != nullptr && behaviorWrite(module, script->reactions, *property->key, args[1])) {
                        return none();
                    }
                }

                property->set(context, item, args[1]);
                return none();
            };
            const bool nullable = type.isUnion();
            m_own.push_back({name, type, setter, nullable, std::string_view(meta.editor) == "file"});
        }

        m_class.property(name, type, std::move(getter), std::move(setter), documentation);

        if (auto metadata = meta.metadata(); !metadata.empty()) {
            m_class.metadata(name, std::move(metadata));
        }

        // U18: what a binding of a component that reads it depends on.
        if (key != nullptr) {
            m_class.tracking(name, PropertyTracking::Followed);
            const UiModule::Classes& classes = m_classes;
            m_view->property(
                name,
                classes.property->type().withTypeArguments({type}),
                [property, &classes](NativeContext& context, Args args) {
                    return makeItemProperty(context, classes, viewInstanceOf(args[0]), *property);
                },
                {},
                documentation);
        }

        return *this;
    }

    template <typename T, typename Get, typename Set>
    ItemClass& real(
        const char* name, const PropertyKey* key, Get get, Set set, const Meta& meta, const char* documentation)
    {
        return property<T>(
            name,
            key,
            REAL,
            [get](NativeContext&, T& item) { return module::real(double(get(item))); },
            setterOf(set,
                     [name](auto s) {
                         return [s, name](NativeContext&, T& item, const Constant& value) {
                             s(item, asFinite(value, name));
                         };
                     }),
            meta,
            documentation);
    }

    template <typename T, typename Get, typename Set>
    ItemClass& flag(
        const char* name, const PropertyKey* key, Get get, Set set, const Meta& meta, const char* documentation)
    {
        return property<T>(
            name,
            key,
            BOOL,
            [get](NativeContext&, T& item) { return boolean(get(item)); },
            setterOf(set,
                     [](auto s) {
                         return [s](NativeContext&, T& item, const Constant& value) {
                             s(item, asBool(value));
                         };
                     }),
            meta,
            documentation);
    }

    template <typename T, typename Get, typename Set>
    ItemClass& whole(
        const char* name, const PropertyKey* key, Get get, Set set, const Meta& meta, const char* documentation)
    {
        return property<T>(
            name,
            key,
            INT,
            [get](NativeContext&, T& item) { return integer(std::int64_t(get(item))); },
            setterOf(set,
                     [](auto s) {
                         return [s](NativeContext&, T& item, const Constant& value) {
                             s(item, asInt(value));
                         };
                     }),
            meta,
            documentation);
    }

    template <typename T, typename Get, typename Set>
    ItemClass& text(
        const char* name, const PropertyKey* key, Get get, Set set, const Meta& meta, const char* documentation)
    {
        return property<T>(
            name,
            key,
            STRING,
            [get](NativeContext& context, T& item) { return context.makeString(RawString(get(item))); },
            setterOf(set,
                     [](auto s) {
                         return [s](NativeContext&, T& item, const Constant& value) {
                             s(item, std::string(asString(value)));
                         };
                     }),
            meta,
            documentation);
    }

    // An enum of the module: get returns and set takes the C++ enum E, whose values are those of the enum in order.
    template <typename T, typename E, typename Get, typename Set>
    ItemClass& choice(const char* name,
                      const PropertyKey* key,
                      const NativeEnum& enumeration,
                      Get get,
                      Set set,
                      const Meta& meta,
                      const char* documentation)
    {
        const auto count = std::int64_t(enumeration.members.size());
        return property<T>(
            name,
            key,
            enumeration.type(),
            [get, &enumeration](NativeContext& context, T& item) {
                return context.makeEnum(enumeration, ikiint64_t(get(item)));
            },
            [set, count](NativeContext&, T& item, const Constant& value) {
                const auto index = asInt(value);

                if (index >= 0 && index < count) {
                    set(item, E(index));
                }
            },
            meta,
            documentation);
    }

    template <typename T, typename Get, typename Set>
    ItemClass& color(const char* name,
                     const PropertyKey* key,
                     const UiModule::Classes& classes,
                     Get get,
                     Set set,
                     const Meta& meta,
                     const char* documentation)
    {
        return property<T>(
            name,
            key,
            classes.color->type(),
            [get, &classes](NativeContext& context, T& item) { return makeColor(context, classes, get(item)); },
            [set](NativeContext&, T& item, const Constant& value) { set(item, colorOf(value)); },
            meta,
            documentation);
    }

    // The writable properties of the class then of its bases: the parameters of its constructor.
    [[nodiscard]] std::vector<ConstructorProperty> constructorProperties() const
    {
        std::vector<ConstructorProperty> properties = m_own;
        properties.insert(properties.end(), m_inherited.begin(), m_inherited.end());
        return properties;
    }

private:
    UiModule& m_module;
    UiModule::Classes& m_classes;
    NativeClass& m_class;
    NativeClass* m_view = nullptr;
    std::vector<ConstructorProperty> m_own;
    // Those of its bases.
    std::vector<ConstructorProperty> m_inherited;
};

// Adds a child (the content item of a Flickable takes the children given to it).
inline void appendTo(Item& parent, const Constant& child)
{
    Item* item = UiModule::itemOf(child);
    Item* target = &parent;

    if (auto* flickable = dynamic_cast<Flickable*>(&parent); flickable != nullptr) {
        target = &flickable->contentItem();
    }
    else if (auto* popup = dynamic_cast<PopupBase*>(&parent); popup != nullptr) {
        // U24.
        target = &popup->content();
    }

    if (item == nullptr || !target->appendChild(item->shared_from_this())) {
        invalidArgument("an item cannot be a child of itself or of its descendants");
    }
}

// The constructor of an item class: makes the item, then sets the properties given and adds the children.
template <typename T>
void addConstructor(UiModule& module, const UiModule::Classes& classes, const ItemClass& builder, const char* doc)
{
    auto properties = builder.constructorProperties();
    std::vector<Type> types;
    std::vector<NativeParameter> names;

    for (const auto& property : properties) {
        types.push_back(property.nullable ? property.type : optional(property.type));
        names.emplace_back(property.name, Variant());
        names.back().resource = property.resource;
    }

    types.push_back(optional(Type::list(classes.item->type())));
    names.emplace_back("children", Variant());
    NativeClass& klass = builder.native();
    klass.constructor(
        std::move(types),
        [&module, &klass, properties = std::move(properties)](NativeContext& context, Args args) {
            auto item = std::make_shared<T>();
            const Constant instance = module.adopt(context, klass, item);

            for (std::size_t index = 0; index < properties.size(); ++index) {
                if (!isNone(args[index])) {
                    const std::array<Constant, 2> pair{instance, args[index]};
                    properties[index].set(context, pair);
                }
            }

            if (const Constant& children = args[properties.size()]; !isNone(children)) {
                for (const Constant& child : asList(children)) {
                    appendTo(*item, child);
                }
            }

            return instance;
        },
        std::move(names));
    klass.document("init", doc);
}

// A handler of a signal of an item: the function of the script kept by the item (traced by its class), connected to
// the signal of C++; makeArguments turns the values of the signal into the arguments of the function.
template <typename T, typename SignalType, typename MakeArguments>
void addHandler(NativeClass& klass,
                UiModule& module,
                const char* name,
                SignalType T::* signal,
                const Type& handlerType,
                MakeArguments makeArguments,
                const char* documentation)
{
    klass.method(name,
                 fn({handlerType}, NONE),
                 [&module, signal, handlerType, makeArguments, name](NativeContext& context, Args args) {
                     T& item = itemData<T>(args[0]);
                     ScriptItem& script = scriptOf(module, item);
                     const std::size_t index = script.handlers.size();
                     script.handlers.emplace_back();
                     script.handlers.back().set(context, args[1], handlerType);
                     Item* raw = &item;
                     (item.*signal).connect([&module, raw, index, makeArguments, name](const auto&... values) {
                         // The handler may drop the last reference to the item.
                         const auto keep = raw->shared_from_this();
                         const ScriptItem* owner = scriptOf(*raw);

                         if (owner == nullptr || index >= owner->handlers.size() || module.vm() == nullptr) {
                             return;
                         }

                         const embed::Value function = owner->handlers[index].get(*module.vm());

                         if (!function.isNone()) {
                             module.call(function, makeArguments(module, values...), raw, name);
                         }
                     });
                     return none();
                 },
                 {"handler"});
    klass.document(name, documentation);
}

// The style of a text (a ui::Text or a ui::TextEdit) changed by a function.
template <typename T, typename Change>
void editTextStyle(T& item, const Change& change)
{
    TextStyle style = item.style();
    change(style);
    item.setStyle(std::move(style));
}

// The properties of the style of a text: the color, the font, the alignments, the wrapping (`wrap`: the default one).
template <typename T>
void addTextStyle(ItemClass& builder, UiModule::Classes& classes, TextWrap wrap)
{
    builder.color<T>(
        "color",
        &TextProperties::color,
        classes,
        [](const T& t) { return t.style().color; },
        [](T& t, const Color& c) { editTextStyle(t, [&](TextStyle& style) { style.color = c; }); },
        {"Text", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
        "Black by default.");
    builder.property<T>(
        "font",
        &TextProperties::font,
        classes.font->type(),
        [&classes](NativeContext& context, T& t) {
            const TextStyle& style = t.style();
            FontValue value{style.families.empty() ? std::string() : style.families.front(),
                            style.size,
                            std::int64_t(std::lround(style.weight)),
                            style.italic};
            return context.makeInstance(*classes.font, std::make_shared<FontValue>(std::move(value)));
        },
        [](NativeContext&, T& t, const Constant& value) {
            const FontValue& font = valueOf<FontValue>(value);
            editTextStyle(t, [&](TextStyle& style) {
                style.families =
                    font.family.empty() ? std::vector<std::string>{} : std::vector<std::string>{font.family};
                style.size = font.size;
                style.weight = float(font.weight);
                style.italic = font.italic;
            });
        },
        {"Text", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "font"},
        "Its family, size, weight and style at once.");
    builder.text<T>(
        "fontFamily",
        &TextProperties::fontFamily,
        [](const T& t) { return t.style().families.empty() ? std::string() : t.style().families.front(); },
        [](T& t, std::string v) {
            editTextStyle(t, [&](TextStyle& style) {
                style.families = v.empty() ? std::vector<std::string>{} : std::vector<std::string>{std::move(v)};
            });
        },
        {"Text", Variant(RawString())},
        "The family (empty: the default one, Inter).");
    builder.real<T>(
        "fontSize",
        &TextProperties::fontSize,
        [](const T& t) { return t.style().size; },
        [](T& t, float v) {
            if (v <= 0) {
                invalidArgument("the size of a font is more than 0");
            }

            editTextStyle(t, [&](TextStyle& style) { style.size = v; });
        },
        {"Text", Variant(ikireal64_t{14}), 1.0, std::nullopt, 1.0},
        "In logical units.");
    builder.whole<T>(
        "fontWeight",
        &TextProperties::fontWeight,
        [](const T& t) { return std::lround(t.style().weight); },
        [](T& t, std::int64_t v) {
            if (v < 1 || v > 1000) {
                invalidArgument("the weight of a font is from 1 to 1000, not " + std::to_string(v));
            }

            editTextStyle(t, [&](TextStyle& style) { style.weight = float(v); });
        },
        {"Text", Variant(ikiint64_t{400}), 100.0, 900.0, 100.0},
        "100 (thin) to 900 (black); 400 is regular, 700 bold.");
    builder.flag<T>(
        "italic",
        &TextProperties::italic,
        [](const T& t) { return t.style().italic; },
        [](T& t, bool v) { editTextStyle(t, [&](TextStyle& style) { style.italic = v; }); },
        {"Text", Variant(ikibool_t{false})},
        "");
    builder.choice<T, TextAlignment>(
        "alignment",
        &TextProperties::alignment,
        *classes.textAlign,
        [](const T& t) { return t.style().alignment; },
        [](T& t, TextAlignment v) { editTextStyle(t, [&](TextStyle& style) { style.alignment = v; }); },
        {"Text", Variant(ikiint64_t(TextAlignment::Start))},
        "How the lines are aligned in its width.");
    builder.choice<T, VerticalAlignment>(
        "verticalAlignment",
        &TextProperties::verticalAlignment,
        *classes.verticalAlign,
        [](const T& t) { return t.verticalAlignment(); },
        [](T& t, VerticalAlignment v) { t.setVerticalAlignment(v); },
        {"Text", Variant(ikiint64_t(VerticalAlignment::Top))},
        "Where the lines go when the item is taller than them.");
    builder.choice<T, TextWrap>(
        "wrap",
        &TextProperties::wrap,
        *classes.textWrap,
        [](const T& t) { return t.style().wrap; },
        [](T& t, TextWrap v) { editTextStyle(t, [&](TextStyle& style) { style.wrap = v; }); },
        {"Text", Variant(ikiint64_t(wrap))},
        "`Word` wraps the lines at the width of the item (when it has one).");
}

template <typename T>
void addTextSpacing(ItemClass& builder)
{
    builder.property<T>(
        "lineHeight",
        &TextProperties::lineHeight,
        optional(REAL),
        [](NativeContext&, T& t) { return t.style().lineHeight ? module::real(*t.style().lineHeight) : none(); },
        [](NativeContext&, T& t, const Constant& value) {
            const std::optional<float> height =
                isNone(value) ? std::nullopt : std::optional<float>(asFinite(value, "the line height"));
            editTextStyle(t, [&](TextStyle& style) { style.lineHeight = height; });
        },
        {"Text", Variant(), 0.5, 3.0, 0.1},
        "The height of a line as a multiple of the size; none: the font's own.");
    builder.real<T>(
        "letterSpacing",
        &TextProperties::letterSpacing,
        [](const T& t) { return t.style().letterSpacing; },
        [](T& t, float v) { editTextStyle(t, [&](TextStyle& style) { style.letterSpacing = v; }); },
        {"Text", Variant(ikireal64_t{0}), std::nullopt, std::nullopt, 0.5},
        "Added after every character.");
}

// U23: a `ui::Ease?` and how the changes of a view are animated.
[[nodiscard]] std::optional<ItemView::ChangeMotion> easeOf(const Constant& value);
[[nodiscard]] Constant makeEase(NativeContext& context,
                                const UiModule::Classes& classes,
                                const ItemView::ChangeMotion& motion);
// U22: ui::TextEdit (module/textedit.cpp), a ui::Flickable.
void addTextEdit(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& flickable);
// U24: ui::Popup, ui::Overlay and their enums (module/popups.cpp).
void addPopups(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item);
// U05: ui::Image, ui::Icon, ui::Path, ui::Layer and their enums (module/images.cpp).
void addImages(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item);

// The parts of addItems(), in this order: the declarations of the module are written in it.
void addEvents(NativeModule& ui, UiModule::Classes& classes);
void addViews(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
void addShapes(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item);
void addLayouts(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item);
void addInputItems(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item);

} // namespace ikizama::gui::module
