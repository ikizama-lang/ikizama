#pragma once

// U15: how the files of the module ui declare a class of objects that are not items (an animation, U23 a model, a column of a
// table): their properties, known by the reactive graph (ScriptObject), and the parameters of their constructors (internal).
#include "module/itemclass.h"

#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ikizama::gui::module {

// The properties of the classes of objects (ScriptObject), with the parameters of their constructors.
class ObjectClass
{
public:
    ObjectClass(UiModule& module, UiModule::Classes& classes, NativeClass& klass, const ObjectClass* base)
        : m_module(module)
        , m_classes(classes)
        , m_class(klass)
        , m_base(base)
    {
    }

    [[nodiscard]] NativeClass& native() const
    {
        return m_class;
    }

    // get(NativeContext&, Data&) -> Constant; set(NativeContext&, Data&, const Constant&), or nullptr for a read-only
    // property (Data: the class of the data of the instances, a ScriptObject). Read through the graph when it has a key; a
    // write of the program breaks its binding.
    template <typename Data, typename Get, typename Set>
    ObjectClass& property(const char* name,
                          const PropertyKey* key,
                          const Type& type,
                          Get get,
                          Set set,
                          const char* documentation,
                          bool inConstructor = true)
    {
        auto described = std::make_unique<ObjectProperty>();
        described->name = name;
        described->className = m_class.qualifiedName();
        described->key = key;
        described->get = [get](NativeContext& context, ScriptObject& object) {
            return get(context, static_cast<Data&>(object));
        };
        const ObjectProperty* property = described.get();
        UiModule& module = m_module;
        NativeImplementation getter = [property, &module](NativeContext& context, Args args) {
            ScriptObject& object = *hostData<ScriptObject>(args[0]);

            if (property->key == nullptr) {
                return property->get(context, object);
            }

            return module.graph().read(object, *property->key, [&] { return property->get(context, object); });
        };
        NativeImplementation setter;

        if constexpr (!std::is_same_v<Set, std::nullptr_t>) {
            described->set = [set](NativeContext& context, ScriptObject& object, const Constant& value) {
                set(context, static_cast<Data&>(object), value);
            };
            setter = [property](NativeContext& context, Args args) {
                ScriptObject& object = *hostData<ScriptObject>(args[0]);

                if (property->key != nullptr) {
                    object.propertyWritten(*property->key);
                }

                property->set(context, object, args[1]);
                return none();
            };

            if (inConstructor) {
                m_own.push_back({name, type, setter, type.isUnion(), false});
            }
        }

        m_class.property(name, type, std::move(getter), std::move(setter), documentation);

        if (key != nullptr) {
            m_class.tracking(name, PropertyTracking::Followed);
        }

        m_classes.objectProperties[{&m_class, name}] = std::move(described);
        return *this;
    }

    [[nodiscard]] UiModule& module() const
    {
        return m_module;
    }

    // The writable properties of the class then of its bases: the parameters of its constructor.
    [[nodiscard]] std::vector<ConstructorProperty> constructorProperties() const
    {
        std::vector<ConstructorProperty> properties = m_own;

        if (m_base != nullptr) {
            for (auto& property : m_base->constructorProperties()) {
                properties.push_back(std::move(property));
            }
        }

        return properties;
    }

protected:
    UiModule& m_module;
    UiModule::Classes& m_classes;
    NativeClass& m_class;
    const ObjectClass* m_base;
    std::vector<ConstructorProperty> m_own;
};

} // namespace ikizama::gui::module
