// The semantic model of a compilation (semanticmodelbuilder.h): the members of the classes, also the inherited ones and those of
// the host.
#include "semanticmodelbuilder.h"

#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

// T67: whether a method is the one that `#[derive(...)]` generates for a constraint of the class.
bool isDerivedMethod(const ClassInfo& klass, const RawString& name)
{
    if (const auto flags = klass.methodFlags.find(name); flags != klass.methodFlags.end() && flags->second.isDerived) {
        return true;
    }

    // A compiled library keeps the constraints only.
    for (const auto& [constraint, method] : {std::pair{"equatable", "equals"},
                                             std::pair{"ordered", "compare"},
                                             std::pair{"key", "hash"},
                                             std::pair{"printable", "toString"},
                                             std::pair{"json", "toJson"}}) {
        if (name == method && klass.derives.contains(constraint)) {
            return true;
        }
    }

    return false;
}

} // namespace

Type SemanticRecorder::Builder::own(const ClassInfo& klass, const Type& type, const RawString& owner)
{
    const auto view = klass.type.asClass(owner);
    return view ? type.substituted(view->typeBindings()) : type;
}

const SymbolInfo* SemanticRecorder::Builder::memberSymbol(const ClassInfo& klass,
                                                          const std::string& name,
                                                          const std::string& owner) const
{
    const auto other = owner.empty() ? m_classes.end() : m_classes.find(owner);
    const auto& scope = other != m_classes.end() ? other->second.scope : klass.scope;

    if (!scope) {
        return nullptr;
    }

    const auto it = m_ids.find(scope->findMember(name, false));
    return it == m_ids.end() ? nullptr : &m_model->symbol(it->second);
}

std::string SemanticRecorder::Builder::shownOwner(const std::string& owner) const
{
    const auto it = m_classes.find(owner);
    return it == m_classes.end() ? Type::shownClassName(owner) : it->second.type.className();
}

std::string SemanticRecorder::Builder::deprecationOf(const Token* token) const
{
    const auto it = m_recorder.m_deprecations.find(token);
    return it == m_recorder.m_deprecations.end() ? std::string() : it->second.describe();
}

std::vector<std::string> SemanticRecorder::Builder::defaultsOf(const Signature& signature) const
{
    std::vector<std::string> defaults;
    bool any = false;

    for (const auto& parameter : written(signature).parameters) {
        any = any || !parameter.defaultValue.empty();
        defaults.push_back(parameter.defaultValue);
    }

    return any ? defaults : std::vector<std::string>();
}

void SemanticRecorder::Builder::addFields(const ClassInfo& klass, std::vector<SemanticModel::Member>& members) const
{
    for (const auto& field : klass.fields) {
        // T78c: not the hidden part of the host.
        if (field.name == HOST_FIELD) {
            continue;
        }

        SemanticModel::Member member;
        member.name = field.name;
        member.kind = field.component == ComponentField::Property ? SemanticModel::Member::Kind::Property
                      : field.component == ComponentField::Signal ? SemanticModel::Member::Kind::Signal
                                                                  : SemanticModel::Member::Kind::Field;
        const auto shown = shownType(field);
        member.type = shown ? std::optional(own(klass, *shown, field.owner)) : std::nullopt;
        member.parameters.assign(field.signalParameters.begin(), field.signalParameters.end());
        member.isPublic = klass.host || field.visibility == Function::Visibility::Public;
        member.isProtected = !klass.host && field.visibility == Function::Visibility::Protected;
        member.isConst = field.isConst;
        member.owner = shownOwner(field.owner);
        member.deprecation = deprecationOf(field.token.get());

        if (const auto* symbol = memberSymbol(klass, field.name, field.owner)) {
            member.symbol = symbol->id;
            member.documentation = symbol->documentation;
        }
        else {
            member.documentation = documentation(field.token.get());
        }

        // U35.
        if (member.kind == SemanticModel::Member::Kind::Property) {
            member.metadata = metadataOf(field.token.get());
        }

        members.push_back(std::move(member));
    }
}

void SemanticRecorder::Builder::addHostMembers(const ClassInfo& klass,
                                               std::vector<SemanticModel::Member>& members) const
{
    // T78c: also the members of the class of the host that a class of the program extends (its overrides are in the
    // table).
    if (const auto* host = klass.host ? klass.host : klass.hostBase) {
        for (const auto& name : host->methodNames()) {
            if (!klass.host && klass.methodIndex(name)) {
                continue;
            }

            SemanticModel::Member member;
            member.name = name;
            member.kind = SemanticModel::Member::Kind::Method;

            if (const auto* method = host->findMethod(name)) {
                // T78b: an inherited method with the type arguments that the class gives to its base.
                const auto& parameters = method->type.parameters();
                member.type = own(klass,
                                  Type::genericFunction(method->type.typeParameters(),
                                                        std::vector<Type>(parameters.begin() + 1, parameters.end()),
                                                        method->type.returnType()),
                                  method->ofClass->qualifiedName());
                member.documentation = method->documentation;

                for (std::size_t i = 1; i < method->parameters.size(); ++i) {
                    member.parameters.push_back(method->parameters[i].name);
                }

                member.owner = method->ofClass->qualifiedName();
                member.defaults = defaultsOf(signature(name, *member.type, nullptr, false, method));
            }

            members.push_back(std::move(member));
        }

        // T78a.
        for (const auto& name : host->propertyNames()) {
            const auto* property = host->findProperty(name);
            SemanticModel::Member member;
            member.name = name;
            member.kind = SemanticModel::Member::Kind::Property;
            member.type = own(klass, property->type, property->owner->qualifiedName());
            member.isReadOnly = property->isReadOnly();
            member.owner = property->owner->qualifiedName();
            member.documentation = property->documentation;

            // U35.
            if (!property->metadata.empty()) {
                const auto& given = property->metadata;
                member.metadata = SemanticModel::PropertyMetadata{
                    given.group, given.editor, {}, given.minimum, given.maximum, given.step};
                if (given.defaultValue) {
                    member.metadata->defaultValue = literalOf(*given.defaultValue);
                }
            }

            members.push_back(std::move(member));
        }
    }
}

void SemanticRecorder::Builder::addMethods(const ClassInfo& klass, std::vector<SemanticModel::Member>& members) const
{
    // T34: the table of the methods (the inherited ones too).
    for (const auto& method : klass.vtable) {
        if (!method.declaration) {
            continue;
        }

        SemanticModel::Member member;
        member.name = writtenMethodName(method.name);
        member.kind = SemanticModel::Member::Kind::Method;
        member.parameters = parameterNames(method.declaration, true);
        member.isPublic = method.visibility == Function::Visibility::Public;
        member.isProtected = method.visibility == Function::Visibility::Protected;
        member.isAbstract = !method.implementation;
        member.isOverride = method.implementation && method.implementedBy != method.owner;
        member.owner = shownOwner(method.implementation ? method.implementedBy : method.owner);
        member.isDerived = method.implementedBy == klass.id && isDerivedMethod(klass, method.name);
        member.deprecation = deprecationOf(method.declaration->name().get());
        std::vector<Type> parameters;

        for (std::size_t i = 1; method.declaration->parameters() && i < method.declaration->parameters()->size(); ++i) {
            parameters.push_back((*method.declaration->parameters())[i].second);
        }

        member.defaults = defaultsOf(signature(
            method.name, Type::function(parameters, method.declaration->returnType()), method.declaration, true));
        // T67: with the type parameters of a generic method.
        member.type =
            own(klass,
                Type::genericFunction(
                    method.declaration->typeParameterTypes(), std::move(parameters), method.declaration->returnType()),
                method.declaration->methodOf());
        if (const auto* symbol =
                memberSymbol(klass, method.name, method.implementation ? method.implementedBy : method.owner)) {
            member.symbol = symbol->id;
            member.documentation = symbol->documentation;
        }
        else {
            const auto* name = method.declaration->name().get();
            member.documentation = documentation(name);

            if (sourceText(name->span()) == member.name) {
                member.declaration = name->span();
            }
        }

        members.push_back(std::move(member));
    }
}

void SemanticRecorder::Builder::addClasses()
{
    for (const auto& [id, klass] : m_classes) {
        SemanticModel::ClassMembers members{klass.type, {}, klass.typeParameters};
        addFields(klass, members.members);
        addHostMembers(klass, members.members);
        addMethods(klass, members.members);
        m_model->addClass(id, std::move(members));
    }
}
