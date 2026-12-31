#pragma once

// U30: a class of items written in C++, for the scripts of an application (ikizama/gui.h, docs/embedding.md). The class is
// in a native module of the application and extends a class of ui (ui::Item by default): the scripts make its items
// with named arguments and children, read and write their properties, bind them, follow their changes and handle their
// signals, in a `.iki` file as in the tree of a component of a `.ikui` file, as for the items of ui.
//
//     class Meter : public ikizama::gui::Item {
//     public:
//         static constexpr ikizama::gui::PropertyKey valueKey{"value"};
//         std::string_view typeName() const override { return "Meter"; }
//         double value() const { return m_value; }
//         void setValue(double value) { if (assignProperty(valueKey, m_value, value)) update(); }
//         ikizama::gui::Signal<double> picked;
//     protected:
//         void paint(ikizama::gui::RenderList& list) const override;
//     private:
//         double m_value = 0;
//     };
//
//     ikizama::gui::ItemType<Meter> meter(natives, natives.module("app"), "Meter");
//     meter.real("value", &Meter::valueKey, [](const Meter& m) { return m.value(); },
//                [](Meter& m, double v) { m.setValue(v); }, {"Meter", 0.0, 0.0, 1.0}, "From 0 to 1.")
//          .signal("onPicked", &Meter::picked, "The user picked a value.")
//          .addConstructor("A meter.");
//
// What the item must do: its typeName() is the name of its class (an item made in C++ that a script reaches gets an
// instance of it); a setter of a property declared with a key tells the reactive graph of every change of its value
// (Observable::assignProperty(), or propertyChanged()), and asks for a paint (update()) or a layout (requestPolish(),
// setImplicitSize()) when it shows something else. Everything runs on the VM thread.
#include "items/item.h"
#include "items/signal.h"
#include "module/classes.h"
#include "module/itemclass.h"
#include "module/natives.h"
#include "module/support.h"

#include <ikizama/embed.h>

#include <concepts>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ikizama::gui {

// The metadata of a property for the tools (DU15: the panel of the visual editor): its group, its default value, its
// range and step, its editor ("color", "file", "multiline", ...).
using PropertyInfo = module::Meta;

// The class of ui that a class of items of the application extends (its properties, constructor arguments, handlers and
// methods are inherited).
enum class ItemBase : std::uint8_t {
    Item,
    Rectangle,
    MouseArea,
    Flickable,
};

namespace embedding {

// The type of a value of C++ given to a handler, and the value.
template <typename V>
[[nodiscard]] core::common::Type scriptType()
{
    using D = std::remove_cvref_t<V>;

    if constexpr (std::is_same_v<D, bool>) {
        return module::BOOL;
    }
    else if constexpr (std::is_integral_v<D> || std::is_enum_v<D>) {
        return module::INT;
    }
    else if constexpr (std::is_floating_point_v<D>) {
        return module::REAL;
    }
    else if constexpr (std::is_convertible_v<D, std::string_view>) {
        return module::STRING;
    }
    else {
        static_assert(std::is_same_v<D, embed::Value>,
                      "a value of a signal is a bool, a number, a string or an embed::Value (give its type)");
        return core::common::Type(core::common::VariableType::None);
    }
}

template <typename V>
[[nodiscard]] embed::Value scriptValue(const V& value)
{
    using D = std::remove_cvref_t<V>;

    if constexpr (std::is_same_v<D, bool>) {
        return embed::Value(value);
    }
    else if constexpr (std::is_integral_v<D> || std::is_enum_v<D>) {
        return embed::Value(static_cast<std::int64_t>(value));
    }
    else if constexpr (std::is_floating_point_v<D>) {
        return embed::Value(static_cast<double>(value));
    }
    else if constexpr (std::is_convertible_v<D, std::string_view>) {
        return embed::Value(std::string(std::string_view(value)));
    }
    else {
        return value;
    }
}

[[nodiscard]] const module::NativeClass& baseClass(const UiModule::Classes& classes, ItemBase base);
[[nodiscard]] const module::ItemClass& baseItemClass(const UiModule::Classes& classes, ItemBase base);

} // namespace embedding

template <typename T>
class ItemType
{
    static_assert(std::is_base_of_v<Item, T>, "the items of an ItemType derive from ikizama::gui::Item");
    static_assert(std::is_default_constructible_v<T>, "the constructor of the class makes the items with T()");

public:
    // The class `<module>::<name>`; T::typeName() must return name.
    ItemType(Natives& natives,
             core::common::NativeModule& module,
             const std::string& name,
             ItemBase base = ItemBase::Item)
        : m_natives(natives)
        , m_module(module)
        , m_class(module.addClass(core::common::RawString(name)))
        , m_builder(makeBuilder(natives, module, m_class, base))
    {
        auto& classes = natives.ui().classes();
        classes.hostItemNames.push_back(name);
        classes.itemClasses[classes.hostItemNames.back()] = &m_class;
    }

    ItemType(const ItemType&) = delete;
    ItemType& operator=(const ItemType&) = delete;

    // The class, for what the builder does not declare (methods with other types, static functions, constants).
    [[nodiscard]] core::common::NativeClass& native() const
    {
        return m_class;
    }
    [[nodiscard]] core::common::Type type() const
    {
        return m_class.type();
    }

    // The properties. key: the property in the reactive graph (a binding that reads it depends on it, a component can
    // bind it, `item.properties.<name>` is a ui::Property); nullptr for a property that never changes by itself. get
    // reads it from a const T&, set writes it to a T& (nullptr: read-only, never a constructor argument).
    template <typename Get, typename Set>
    ItemType& real(
        const char* name, const PropertyKey* key, Get get, Set set, const PropertyInfo& info, const char* documentation)
    {
        m_builder.template real<T>(name, key, get, set, info, documentation);
        return *this;
    }
    template <typename Get, typename Set>
    ItemType& whole(
        const char* name, const PropertyKey* key, Get get, Set set, const PropertyInfo& info, const char* documentation)
    {
        m_builder.template whole<T>(name, key, get, set, info, documentation);
        return *this;
    }
    template <typename Get, typename Set>
    ItemType& flag(
        const char* name, const PropertyKey* key, Get get, Set set, const PropertyInfo& info, const char* documentation)
    {
        m_builder.template flag<T>(name, key, get, set, info, documentation);
        return *this;
    }
    template <typename Get, typename Set>
    ItemType& text(
        const char* name, const PropertyKey* key, Get get, Set set, const PropertyInfo& info, const char* documentation)
    {
        m_builder.template text<T>(name, key, get, set, info, documentation);
        return *this;
    }
    // A ui::Color: get returns and set takes an ikizama::gui::Color (straight sRGB).
    template <typename Get, typename Set>
    ItemType& color(
        const char* name, const PropertyKey* key, Get get, Set set, const PropertyInfo& info, const char* documentation)
    {
        m_builder.template color<T>(name, key, m_natives.ui().classes(), get, set, info, documentation);
        return *this;
    }
    // An enum of a native module (NativeModule::addEnum()): get returns and set takes the C++ enum E, whose values are
    // those of the enum in order.
    template <typename E, typename Get, typename Set>
    ItemType& choice(const char* name,
                     const PropertyKey* key,
                     const core::common::NativeEnum& enumeration,
                     Get get,
                     Set set,
                     const PropertyInfo& info,
                     const char* documentation)
    {
        m_builder.template choice<T, E>(name, key, enumeration, get, set, info, documentation);
        return *this;
    }
    // Any type: get(NativeContext&, T&) -> Constant, set(NativeContext&, T&, const Constant&) or nullptr.
    template <typename Get, typename Set>
    ItemType& property(const char* name,
                       const PropertyKey* key,
                       const core::common::Type& type,
                       Get get,
                       Set set,
                       const PropertyInfo& info,
                       const char* documentation)
    {
        m_builder.template property<T>(name, key, type, get, set, info, documentation);
        return *this;
    }

    // The handler of a signal of the item: `item.onPicked((value) => ...)` in a script, `onPicked(value) { ... }` in a
    // component. The values of the signal are bools, numbers or strings (the parameters of the handler).
    template <typename Owner, typename... Values>
    ItemType& signal(const char* name, Signal<Values...> Owner::* signal, const char* documentation)
    {
        static_assert(std::is_base_of_v<Owner, T>, "the signal is a member of the item or of its bases");
        const auto handler = module::fn({embedding::scriptType<Values>()...}, module::NONE);
        module::addHandler(
            m_class,
            m_natives.ui(),
            name,
            signal,
            handler,
            [](UiModule&, const auto&... values) {
                return std::vector<embed::Value>{embedding::scriptValue(values)...};
            },
            documentation);
        return *this;
    }

    // A method: function(NativeContext&, T&, arguments) -> Constant, of the type `type` (its parameters after the item).
    template <typename Function>
    ItemType& method(const char* name,
                     const core::common::Type& type,
                     Function function,
                     std::vector<core::common::NativeParameter> parameters,
                     const char* documentation)
    {
        m_class.method(
            core::common::RawString(name),
            type,
            [function](core::common::NativeContext& context, std::span<const core::common::Constant> args) {
                return function(context, module::itemData<T>(args[0]), args.subspan(1));
            },
            std::move(parameters));
        m_class.document(core::common::RawString(name), documentation);
        return *this;
    }

    // The documentation of the class (the tools show it).
    ItemType& document(const char* documentation)
    {
        m_class.document({}, documentation);
        return *this;
    }

    // The constructor, last: a named argument for each writable property (its own then those of its base) and children.
    void addConstructor(const char* documentation)
    {
        module::addConstructor<T>(m_natives.ui(), m_natives.ui().classes(), m_builder, documentation);
    }

private:
    static module::ItemClass makeBuilder(Natives& natives,
                                         core::common::NativeModule& module,
                                         core::common::NativeClass& klass,
                                         ItemBase base)
    {
        auto& classes = natives.ui().classes();
        klass.base(embedding::baseClass(classes, base));
        return module::ItemClass(module, natives.ui(), classes, klass, &embedding::baseItemClass(classes, base));
    }

    Natives& m_natives;
    core::common::NativeModule& m_module;
    core::common::NativeClass& m_class;
    module::ItemClass m_builder;
};

} // namespace ikizama::gui
