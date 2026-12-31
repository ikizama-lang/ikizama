#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/componentcatalog.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>

#include <ikizama/core/common/json.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;

namespace {

std::string utf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

const ClassInfo::Field* fieldNamed(const ClassInfo& klass, const std::string& name)
{
    const auto index = klass.fieldIndex(name);
    return index ? &klass.fields[*index] : nullptr;
}

const char* visibilityName(Function::Visibility visibility)
{
    return visibility == Function::Visibility::Private     ? "private"
           : visibility == Function::Visibility::Protected ? "protected"
                                                           : "public";
}

json::Value attributesValue(const std::vector<Function::Attribute>& attributes)
{
    auto list = json::Value::makeArray();

    for (const auto& attribute : attributes) {
        auto arguments = json::Value::makeObject({});

        for (const auto& [name, value] : attribute.arguments) {
            arguments.set(name, value);
        }

        list.push(json::Value::makeObject({{"name", attribute.name}, {"arguments", std::move(arguments)}}));
    }

    return list;
}

} // namespace

ComponentDescription ikizama::core::compiler::describeComponent(
    const ComponentStmt& component,
    const ClassInfo& klass,
    const SourceFile& source,
    const std::function<std::string(const Token*)>& documentation,
    const std::function<std::vector<Function::Attribute>(const Token*)>& attributes)
{
    ComponentDescription description;
    const auto& name = component.name();
    const auto position = source.position(name->span().start);
    description.name = nameOf(name);
    description.fileId = name->span().fileId;
    description.file = source.name();
    description.line = static_cast<int>(position.line) + 1;
    description.column = static_cast<int>(position.column) + 1;
    description.exported = component.isExported();
    description.base = klass.baseType ? klass.baseType->toString() : std::string();

    if (const auto* host = klass.host ? klass.host : klass.hostBase) {
        description.children = host->childrenClass();

        // What its container takes (a window).
        if (const auto* container =
                host->containerProperty().empty() ? nullptr : host->findProperty(host->containerProperty())) {
            description.children = container->type.toString();
        }
    }

    for (const auto& field : klass.fields) {
        if (field.component == Function::ComponentField::Container) {
            description.container = field.name;
        }
    }

    description.documentation = documentation(name.get());
    description.attributes = attributes(name.get());

    for (const auto& property : component.properties) {
        ComponentDescription::Property p;
        p.name = nameOf(property.name);

        if (const auto* field = fieldNamed(klass, p.name)) {
            p.visibility = field->visibility;

            if (const auto type = field->valueType()) {
                p.type = type->toString();
            }
        }

        if (property.value) {
            p.value = utf8(source.text(property.value->span()));
            PropertyAssignment assignment;
            assignment.value = property.value;
            p.isLiteral = assignment.isLiteral();
        }

        p.documentation = documentation(property.name.get());
        p.attributes = attributes(property.name.get());
        description.properties.push_back(std::move(p));
    }

    for (const auto& signal : component.signals) {
        ComponentDescription::Signal s;
        s.name = nameOf(signal.name);
        std::vector<Type> types;

        if (const auto* field = fieldNamed(klass, s.name)) {
            s.visibility = field->visibility;

            if (field->type && field->type->typeArguments().size() == 1) {
                const auto& value = field->type->typeArguments().front();
                types = signal.parameters.size() > 1 ? value.elements() : std::vector<Type>{value};
            }
        }

        for (std::size_t i = 0; i < signal.parameters.size(); ++i) {
            s.parameters.emplace_back(nameOf(signal.parameters[i].name),
                                      i < types.size() ? types[i].toString() : std::string());
        }

        s.documentation = documentation(signal.name.get());
        description.signals.push_back(std::move(s));
    }

    for (const auto& member : component.root->members) {
        if (member->kind == ObjectMember::Kind::States) {
            for (const auto& state : static_cast<const StatesMember&>(*member).states) {
                description.states.push_back(nameOf(state.name));
            }
        }
    }

    return description;
}

std::string ikizama::core::compiler::writeComponentCatalog(const std::vector<ComponentDescription>& components)
{
    const auto text = [](json::Value& object, const char* key, const std::string& value) {
        if (!value.empty()) {
            object.set(key, value);
        }
    };
    auto list = json::Value::makeArray();

    for (const auto& component : components) {
        auto object = json::Value::makeObject({{"name", component.name},
                                               {"file", component.file},
                                               {"line", static_cast<std::int64_t>(component.line)},
                                               {"column", static_cast<std::int64_t>(component.column)},
                                               {"exported", component.exported}});
        text(object, "base", component.base);
        text(object, "children", component.children);
        text(object, "container", component.container);
        text(object, "documentation", component.documentation);

        if (!component.attributes.empty()) {
            object.set("attributes", attributesValue(component.attributes));
        }

        auto properties = json::Value::makeArray();

        for (const auto& property : component.properties) {
            auto p = json::Value::makeObject({{"name", property.name}, {"type", property.type}});

            if (property.visibility != Function::Visibility::Public) {
                p.set("visibility", visibilityName(property.visibility));
            }

            if (!property.value.empty()) {
                p.set("value", property.value);
                p.set("literal", property.isLiteral);
            }

            text(p, "documentation", property.documentation);

            if (!property.attributes.empty()) {
                p.set("attributes", attributesValue(property.attributes));
            }

            properties.push(std::move(p));
        }

        object.set("properties", std::move(properties));
        auto signals = json::Value::makeArray();

        for (const auto& signal : component.signals) {
            auto parameters = json::Value::makeArray();

            for (const auto& [name, type] : signal.parameters) {
                parameters.push(json::Value::makeObject({{"name", name}, {"type", type}}));
            }

            auto s = json::Value::makeObject({{"name", signal.name}, {"parameters", std::move(parameters)}});

            if (signal.visibility != Function::Visibility::Public) {
                s.set("visibility", visibilityName(signal.visibility));
            }

            text(s, "documentation", signal.documentation);
            signals.push(std::move(s));
        }

        object.set("signals", std::move(signals));

        if (!component.states.empty()) {
            auto states = json::Value::makeArray();

            for (const auto& state : component.states) {
                states.push(state);
            }

            object.set("states", std::move(states));
        }

        list.push(std::move(object));
    }

    return json::Value::makeObject({{"ikizama-components", std::int64_t{1}}, {"components", std::move(list)}}).dump() +
           "\n";
}
