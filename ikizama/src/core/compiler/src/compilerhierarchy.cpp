// Compiler: the inheritance (T34): the hierarchy, the table of the methods, `init`, the class objects at run time.
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/exprutils.h>
#include "classsupport.h"

#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/compiler/compileexception.h>
#include <ikizama/core/compiler/diagnostics.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using exprutils::defaultValue;
using semantic::nameOf;
using semantic::quoted;

namespace {

// T66: `override` before the `fun` of a method.
void addOverrideFix(Diagnostic& diagnostic, const FunDeclarationStmt& method)
{
    if (const auto& keyword = method.modifiers().funKeyword) {
        const auto& at = keyword->span();
        diagnostic.fixes.push_back(
            Fix{"add `override`", {FixEdit{Span{at.start, at.start, at.fileId}, "override ", {}}}, Fix::Safety::Maybe});
    }
}

const char* visibilityName(Function::Visibility visibility)
{
    switch (visibility) {
        case Function::Visibility::Public:
            return "public";
        case Function::Visibility::Protected:
            return "protected";
        case Function::Visibility::Private:
            return "private";
    }

    return "";
}

// The order of the visibilities: public, protected, private.
int openness(Function::Visibility visibility)
{
    switch (visibility) {
        case Function::Visibility::Public:
            return 2;
        case Function::Visibility::Protected:
            return 1;
        case Function::Visibility::Private:
            return 0;
    }

    return 0;
}

// `super.init(...)` as a statement: its member access, or nullptr.
const GetExpr* superInitCall(const Stmt& stmt)
{
    if (stmt.type() != Stmt::Type::Expression) {
        return nullptr;
    }

    const auto* call = dynamic_cast<const CallExpr*>(static_cast<const ExpressionStmt&>(stmt).expr().get());
    const auto* get = call ? dynamic_cast<const GetExpr*>(call->callee().get()) : nullptr;
    return get && get->superKeyword() && nameOf(get->name()) == "init" ? get : nullptr;
}

} // namespace

void Compiler::resolveClassHierarchy(const std::vector<std::shared_ptr<Stmt>>& flat,
                                     const std::vector<std::shared_ptr<Environment>>& scopes)
{
    // The bases written in the classes of the program.
    for (std::size_t i = 0; i < flat.size(); ++i) {
        if (!flat[i] || flat[i]->type() != Stmt::Type::Class) {
            continue;
        }

        const auto& classStmt = static_cast<const ClassStmt&>(*flat[i]);
        const auto* symbol = scopes[i]->findLocal(classStmt.name());

        if (!symbol || symbol->kind != Symbol::Kind::Class || symbol->declToken != classStmt.name() ||
            !classStmt.base()) {
            continue;
        }

        auto& klass = m_classes.at(symbol->classId);
        const auto& written = *classStmt.base();
        klass.baseSpan = written.span;
        recordTypeNames(written.typeNames, scopes[i]);
        recordClassTypeParameters(written.typeNames, klass);
        // T35: in the scope of the members (`class Named<T> : Box<T>`).
        const auto type = resolveType(written.type, klass.scope ? klass.scope : scopes[i], written.span);

        if (type.isUnresolved()) {
            continue; // reported (E0200, E0222)
        }

        const auto cannotExtend = [&](const std::string& why, const std::string& note) {
            auto diagnostic = Diagnostic::error(
                "E0230", "the class " + quoted(klass.type) + " cannot extend " + quoted(type.toString()));
            diagnostic.primary = Label::at(written.span, why);

            if (!note.empty()) {
                diagnostic.notes.push_back(note);
            }

            report(std::move(diagnostic));
        };

        if (!type.isClass()) {
            cannotExtend("not a class", "a class extends another class: `class Circle : Shape { ... }`");
            continue;
        }

        const auto& base = m_classes.at(type.classId());

        // T78c: a class of the host is extended through its constructor (`super.init(...)` makes its data).
        if (base.host && !base.host->baseConstructor()) {
            cannotExtend("a class of the host without constructor",
                         "the scripts extend only the classes of the host that they can create: its instances come "
                         "from the functions of its library");
            continue;
        }

        klass.base = base.id;
        klass.baseType = type;
    }

    // The cycles (`class A : B`, `class B : A`): reported once, at the class where the walk comes back; the base of
    // that class is forgotten.
    for (auto& [id, klass] : m_classes) {
        std::vector<RawString> chain;

        for (auto current = klass.base; !current.empty();) {
            if (current == id) {
                std::string text = quoted(klass.type.className());

                for (const auto& link : chain) {
                    text += " : " + quoted(Type::shownClassName(link));
                }

                auto diagnostic = Diagnostic::error("E0231", "the class " + quoted(klass.type) + " extends itself");

                if (klass.baseSpan) {
                    diagnostic.primary =
                        Label::at(*klass.baseSpan, "through " + text + " : " + quoted(klass.type.className()));
                }

                diagnostic.notes.push_back("a class cannot be a base class of its own base classes");

                if (klass.declaration) {
                    report(std::move(diagnostic));
                }

                klass.base.clear();
                break;
            }

            const auto it = m_classes.find(current);

            if (it == m_classes.end() || std::find(chain.begin(), chain.end(), current) != chain.end()) {
                break; // a class of a library whose base is missing, or a cycle that does not contain this class
            }

            chain.push_back(current);
            current = it->second.base;
        }
    }

    // The ancestors (shared with the types of the classes).
    for (auto& [id, klass] : m_classes) {
        klass.ancestors->clear();

        for (auto current = klass.base; !current.empty();) {
            const auto it = m_classes.find(current);

            if (it == m_classes.end() ||
                std::find(klass.ancestors->begin(), klass.ancestors->end(), current) != klass.ancestors->end()) {
                break;
            }

            klass.ancestors->push_back(current);
            current = it->second.base;
        }
    }

    // T78c: the class of the host that a class of the program extends.
    for (auto& [id, klass] : m_classes) {
        klass.hostBase = nullptr;

        if (klass.host) {
            continue;
        }

        for (const auto& ancestor : *klass.ancestors) {
            if (const auto* host = m_classes.at(ancestor).host) {
                klass.hostBase = host;
                break;
            }
        }
    }

    // T35: the ancestors as types, with their type arguments (`Named<T> : Box<T>`, `IntBox : Named<int>`: `Named<int>`,
    // `Box<int>`).
    for (auto& [id, klass] : m_classes) {
        // A class of a compiled library: its base as read from its file.
        if (klass.library && klass.baseType) {
            klass.baseType = canonicalType(*klass.baseType);
        }
    }

    for (auto& [id, klass] : m_classes) {
        klass.generics->ancestors.clear();
        std::optional<Type> view = klass.baseType;

        for (const auto& ancestor : *klass.ancestors) {
            const auto& info = m_classes.at(ancestor);

            if (!view || view->classId() != ancestor) {
                view = info.type;
            }

            klass.generics->ancestors.push_back(*view);
            view = info.baseType ? std::optional(info.baseType->substituted(view->typeBindings())) : std::nullopt;
        }
    }

    // The types read from the compiled libraries name their classes without the ancestors.
    for (auto& [id, klass] : m_classes) {
        if (!klass.library) {
            continue;
        }

        for (auto& field : klass.fields) {
            if (field.type) {
                field.type = canonicalType(*field.type);
            }
        }

        for (const auto& [name, method] : klass.methods) {
            if (method->parameters()) {
                for (auto& [token, type] : *method->parameters()) {
                    type = canonicalType(type);
                }
            }

            method->setReturnType(canonicalType(method->returnType()));
        }
    }

    for (auto* symbol : m_libraryTypedSymbols) {
        if (symbol->type) {
            symbol->type = canonicalType(*symbol->type);
        }
    }

    // T28b: the fields of the variants of the enums of the compiled libraries.
    for (auto& [id, info] : m_enums) {
        if (!info.library || !info.layout) {
            continue;
        }

        for (auto& variant : info.layout->variants) {
            for (auto& type : variant.fieldTypes) {
                type = canonicalType(type);
            }
        }

        for (std::size_t v = 0; v < info.variantSymbols.size(); ++v) {
            auto* symbol = info.variantSymbols[v];

            if (symbol->type) {
                symbol->type = canonicalType(*symbol->type);
            }

            for (auto* field : info.variantFields[v]) {
                if (field && field->type) {
                    field->type = canonicalType(*field->type);
                }
            }
        }
    }
}

Type Compiler::canonicalType(const Type& type) const
{
    switch (type.kind()) {
        case VariableType::Class: {
            const auto it = m_classes.find(type.classId());

            if (it == m_classes.end()) {
                return type;
            }

            // T35: with its type arguments.
            std::vector<Type> arguments;

            for (const auto& argument : type.typeArguments()) {
                arguments.push_back(canonicalType(argument));
            }

            return it->second.type.withTypeArguments(std::move(arguments));
        }
        case VariableType::Sum: {
            // T28b: an enum with data of a compiled library, with its layout.
            const auto it = m_enums.find(type.classId());

            if (it == m_enums.end() || !it->second.library) {
                return type;
            }

            std::vector<Type> arguments;

            for (const auto& argument : type.typeArguments()) {
                arguments.push_back(canonicalType(argument));
            }

            auto result = it->second.type.withTypeArguments(std::move(arguments));
            return type.variant().empty() ? result : result.variantType(type.variant());
        }
        case VariableType::Function: {
            std::vector<Type> parameters;

            for (const auto& parameter : type.parameters()) {
                parameters.push_back(canonicalType(parameter));
            }

            if (type.isGeneric()) {
                return Type::genericFunction(
                    type.typeParameters(), std::move(parameters), canonicalType(type.returnType()));
            }

            return Type::function(std::move(parameters), canonicalType(type.returnType()));
        }
        case VariableType::List:
        case VariableType::Set:
        case VariableType::Deque:
        case VariableType::Heap:
        case VariableType::Generator:
            return Type::sequence(type.kind(), canonicalType(type.element()));
        case VariableType::Map:
            return Type::map(canonicalType(type.key()), canonicalType(type.value()));
        case VariableType::Tuple: {
            std::vector<Type> elements;

            for (const auto& element : type.elements()) {
                elements.push_back(canonicalType(element));
            }

            return Type::tuple(std::move(elements));
        }
        case VariableType::Union: {
            std::vector<Type> members;

            for (const auto& member : type.members()) {
                members.push_back(canonicalType(member));
            }

            return Type::unionOf(std::move(members));
        }
        default:
            return type;
    }
}

void Compiler::completeClasses()
{
    for (auto& [id, klass] : m_classes) {
        klass.completed = false;
    }

    for (auto& [id, klass] : m_classes) {
        completeClass(klass);
    }

    // T34c.
    for (const auto& [id, klass] : m_classes) {
        checkContracts(klass);
        // T44d.
        checkJson(klass);
    }

    // T34d.
    for (auto& [id, klass] : m_classes) {
        resolveOperators(klass);
    }
}

void Compiler::completeClass(ClassInfo& klass)
{
    if (klass.completed) {
        return;
    }

    klass.completed = true;

    if (klass.host) {
        return;
    }

    // The checks are for the classes of the program (a compiled library was checked when it was compiled).
    const bool checks = klass.declaration != nullptr;
    ClassInfo* base = nullptr;

    if (!klass.base.empty()) {
        if (const auto it = m_classes.find(klass.base); it != m_classes.end()) {
            base = &it->second;
            completeClass(*base);
        }
    }

    const auto shown = quoted(klass.type);
    // T78c: the class of the host extended, as this class sees its types (`ui::ListModel<Row>`).
    const auto* host = klass.hostBase;
    const auto hostView = [&klass](const Type& type, const NativeClass& owner) {
        const auto view = klass.type.asClass(owner.qualifiedName());
        return view ? type.substituted(view->typeBindings()) : type;
    };
    // A member of the class with the name of a member of the base class (other than an override).
    const auto inheritedName = [&](const std::shared_ptr<Token>& name, const char* what, bool hostMethods = true) {
        const auto text = nameOf(name);
        std::optional<Span> inherited;
        std::string owner = quoted(base->type);

        if (const auto field = base->fieldIndex(text)) {
            inherited = base->fields[*field].token->span();
        }
        else if (const auto method = base->methodIndex(text); method && base->vtable[*method].declaration) {
            inherited = base->vtable[*method].declaration->name()->span();
        }

        // T78c: a property of the class of the host (and a method, for a field).
        else if (host && (host->findProperty(text) || (hostMethods && host->findMethod(text)))) {
            owner = quoted(host->qualifiedName());
        }
        else {
            return false;
        }
        auto diagnostic = Diagnostic::error(
            "E0235",
            std::string("the ") + what + " " + quoted(text) + " of " + shown + " has the name of a member of " + owner);
        diagnostic.primary = Label::at(name->span(), "inherited from " + owner);

        if (base->declaration && inherited) {
            diagnostic.secondary.push_back(Label::at(*inherited, "declared here"));
        }

        diagnostic.notes.push_back(
            "the members of a class include the ones of its base classes: a field cannot hide them, a method can only "
            "override a method");
        report(std::move(diagnostic));
        return true;
    };

    if (base) {
        auto fields = base->fields;

        // T78c: the part of the host first, made by the constructor of the class of the host.
        if (base->host) {
            fields.clear();
            ClassInfo::Field part;
            part.name = HOST_FIELD;
            part.type = klass.baseType.value_or(base->type);
            part.token = klass.declaration ? klass.declaration->name() : nullptr;
            part.owner = base->id;
            // Made once, by `super.init(...)`.
            part.isConst = true;
            fields.push_back(std::move(part));
        }

        for (auto& own : klass.fields) {
            if (checks) {
                std::ignore = inheritedName(own.token,
                                            own.component == Function::ComponentField::Property ? "property"
                                            : own.component == Function::ComponentField::Signal ? "signal"
                                            : Function::isTreeObject(own.component)             ? "object"
                                                                                                : "field");
            }

            fields.push_back(own);
        }

        klass.fields = std::move(fields);
        klass.vtable = base->vtable;
        useClassLayout(*base);
    }
    else {
        klass.vtable.clear();
    }

    const auto inheritedCount = klass.vtable.size();
    // T35: the parameters of an inherited method as this class sees them (`T` of `Box<T>` is `int` in `IntBox : Box<int>`).
    const auto inheritedParameters = [&klass](const FunDeclarationStmt& declaration) {
        auto parameters = methodParameters(declaration);

        if (const auto view = klass.type.asClass(declaration.methodOf())) {
            for (auto& parameter : parameters) {
                parameter = parameter.substituted(view->typeBindings());
            }
        }

        return parameters;
    };
    const auto inheritedReturnType = [&klass](const FunDeclarationStmt& declaration) {
        const auto view = klass.type.asClass(declaration.methodOf());
        return view ? declaration.returnType().substituted(view->typeBindings()) : declaration.returnType();
    };

    for (const auto& [name, method] : klass.methods) {
        // T63: the hidden methods of the default values (`$m`) are called directly.
        if (name == "init" || name.starts_with("$")) {
            continue;
        }

        const auto flagsIt = klass.methodFlags.find(name);
        const auto flags = flagsIt != klass.methodFlags.end() ? flagsIt->second : ClassInfo::MethodFlags{};
        ClassInfo::VirtualMethod entry{
            name, flags.isAbstract ? nullptr : method, klass.id, klass.id, method, flags.visibility};
        auto index = klass.methodIndex(name);
        // T34d: an operator method overrides the inherited overload with the same parameters (the hidden names of the
        // overloads, `add#2`, need not match the ones of the base class).
        const bool operatorMethod = operatorContractOfMethod(writtenMethodName(name)) != nullptr;

        if (operatorMethod) {
            index.reset();

            for (std::size_t i = 0; i < inheritedCount; ++i) {
                const auto& inherited = klass.vtable[i];

                if (writtenMethodName(inherited.name) == writtenMethodName(name) && inherited.declaration &&
                    inheritedParameters(*inherited.declaration) == methodParameters(*method)) {
                    index = i;
                    break;
                }
            }
        }

        if (checks && base && (base->fieldIndex(name) || (host && host->findProperty(name)))) {
            std::ignore = inheritedName(method->name(), "method", false);
        }

        // T78c: a method of the class of the host that the class overrides for the first time (no class of the program
        // between them overrides it): a new method of the table, called by the host and by the calls through the class
        // of the host.
        const auto* hostMethod = !index && host && !operatorMethod ? host->findMethod(name) : nullptr;

        if (checks && hostMethod && !flags.isDerived) {
            const auto hostName = quoted(hostMethod->ofClass->qualifiedName());
            const auto label = method->signatureSpan().value_or(method->name()->span());
            const auto& theirs = hostView(hostMethod->type, *hostMethod->ofClass);
            const std::vector<Type> theirParameters(theirs.parameters().begin() + 1, theirs.parameters().end());
            if (!hostMethod->overridable) {
                auto diagnostic = Diagnostic::error(
                    "E0252", "the method " + quoted(name) + " of " + hostName + " cannot be overridden");
                diagnostic.primary = Label::at(method->name()->span(), "a method of the host");
                diagnostic.notes.push_back(
                    "a class of the host declares which of its methods the scripts can override; the others always "
                    "run the code of the host");
                diagnostic.help.push_back("give the method another name");
                report(std::move(diagnostic));
            }
            else if (!flags.isOverride) {
                auto diagnostic = Diagnostic::error("E0232",
                                                    "the method " + quoted(name) + " of " + shown +
                                                        " overrides a method of " + hostName + " without `override`");
                diagnostic.primary = Label::at(method->name()->span(), "overrides " + hostName + "::" + name);
                diagnostic.help.push_back("write `override fun " + name +
                                          "(...)` if it is meant to replace it, or give it another name");
                addOverrideFix(diagnostic, *method);
                report(std::move(diagnostic));
            }
            else if (!theirs.typeParameters().empty() || !method->typeParameterTypes().empty() ||
                     methodParameters(*method) != theirParameters ||
                     !isAssignable(theirs.returnType(), method->returnType())) {
                auto diagnostic = Diagnostic::error("E0234",
                                                    "the method " + quoted(name) + " of " + shown +
                                                        " does not have the type of the method it overrides");
                diagnostic.primary = Label::at(label, "of type " + quoted(methodType(*method)));
                diagnostic.notes.push_back("the method of " + hostName + " is of type " +
                                           quoted(Type::function(theirParameters, theirs.returnType())));
                diagnostic.notes.push_back(
                    "an override takes the same parameters; it returns the same type, or a subclass of it");
                report(std::move(diagnostic));
            }
            else if (flags.visibility != Function::Visibility::Public) {
                auto diagnostic =
                    Diagnostic::error("E0234",
                                      "the method " + quoted(name) + " of " + shown + " is " +
                                          visibilityName(flags.visibility) + ", the method it overrides public");
                diagnostic.primary = Label::at(label, "less visible than the method it overrides");
                diagnostic.help.push_back("declare it `override fun " + name + "(...)`");
                report(std::move(diagnostic));
            }
        }

        if (index) {
            auto& inherited = klass.vtable[*index];

            // T34c: a derived `equals` or `compare` takes the `other` of the method it overrides.
            if (flags.isDerived && inherited.declaration && method->parameters() && method->parameters()->size() == 2 &&
                inherited.declaration->parameters() && inherited.declaration->parameters()->size() == 2) {
                (*method->parameters())[1].second = inheritedParameters(*inherited.declaration).front();
            }

            if (checks) {
                const auto baseName = quoted(Type::shownClassName(inherited.owner));
                // T35: a generic method: the type parameters of the method it overrides are its own, in their order
                // (as many, with the same constraints).
                std::map<RawString, Type> renaming;
                {
                    const auto& own = method->typeParameterTypes();
                    const auto& theirs = inherited.declaration ? inherited.declaration->typeParameterTypes() : own;

                    for (std::size_t i = 0; i < own.size() && i < theirs.size(); ++i) {
                        renaming.emplace(theirs[i].classId(), own[i]);
                    }
                }
                const auto renamed = [&renaming]<typename V>(V value) {
                    if constexpr (std::is_same_v<V, Type>) {
                        return value.substituted(renaming);
                    }
                    else {
                        for (auto& type : value) {
                            type = type.substituted(renaming);
                        }

                        return value;
                    }
                };
                const auto sameTypeParameters = [](const FunDeclarationStmt& a, const FunDeclarationStmt& b) {
                    const auto& x = a.typeParameterTypes();
                    const auto& y = b.typeParameterTypes();

                    if (x.size() != y.size()) {
                        return false;
                    }

                    for (std::size_t i = 0; i < x.size(); ++i) {
                        if (x[i].constraints() != y[i].constraints()) {
                            return false;
                        }
                    }

                    return true;
                };
                const auto incompatible = [&](const std::string& message, const std::string& label) {
                    auto diagnostic = Diagnostic::error("E0234", message);
                    diagnostic.primary = Label::at(method->signatureSpan().value_or(method->name()->span()), label);

                    if (inherited.declaration && m_classes.at(inherited.implementedBy).declaration) {
                        diagnostic.secondary.push_back(Label::at(
                            inherited.declaration->signatureSpan().value_or(inherited.declaration->name()->span()),
                            "the method of " + quoted(Type::shownClassName(inherited.implementedBy))));
                    }

                    return diagnostic;
                };
                if (inherited.visibility == Function::Visibility::Private) {
                    auto diagnostic = incompatible("the method " + quoted(writtenMethodName(name)) + " of " + shown +
                                                       " has the name of a private method of " + baseName,
                                                   "a private method cannot be overridden");
                    diagnostic.help.push_back("rename it, or declare the method of " + baseName + " `protected`");
                    report(std::move(diagnostic));
                }
                else if (!flags.isOverride && !flags.isDerived) {
                    auto diagnostic =
                        Diagnostic::error("E0232",
                                          "the method " + quoted(writtenMethodName(name)) + " of " + shown +
                                              " overrides a method of " + baseName + " without `override`");
                    diagnostic.primary =
                        Label::at(method->name()->span(), "overrides " + baseName + "::" + writtenMethodName(name));
                    diagnostic.help.push_back("write `override fun " + writtenMethodName(name) +
                                              "(...)` if it is meant to replace it, "
                                              "or give it another name");
                    addOverrideFix(diagnostic, *method);
                    report(std::move(diagnostic));
                }
                else if (!sameTypeParameters(*method, *inherited.declaration) ||
                         methodParameters(*method) != renamed(inheritedParameters(*inherited.declaration)) ||
                         !isAssignable(renamed(inheritedReturnType(*inherited.declaration)), method->returnType())) {
                    auto diagnostic = incompatible("the method " + quoted(writtenMethodName(name)) + " of " + shown +
                                                       " does not have the type of the method it overrides",
                                                   "of type " + quoted(methodType(*method)));
                    const auto& theirs = inherited.declaration->typeParameterTypes();
                    const auto inheritedType = theirs.empty()
                                                   ? Type::function(inheritedParameters(*inherited.declaration),
                                                                    inheritedReturnType(*inherited.declaration))
                                                   : Type::genericFunction(theirs,
                                                                           inheritedParameters(*inherited.declaration),
                                                                           inheritedReturnType(*inherited.declaration));
                    diagnostic.notes.push_back("the method of " + baseName + " is of type " + quoted(inheritedType));

                    if (!sameTypeParameters(*method, *inherited.declaration)) {
                        diagnostic.notes.push_back(
                            "a generic method is overridden by a method with as many type parameters, in the same "
                            "order, with the same constraints");
                    }

                    diagnostic.notes.push_back(
                        "an override takes the same parameters; it returns the same type, or a subclass of it");
                    report(std::move(diagnostic));
                }
                else if (openness(flags.visibility) < openness(inherited.visibility)) {
                    auto diagnostic =
                        incompatible("the method " + quoted(writtenMethodName(name)) + " of " + shown + " is " +
                                         visibilityName(flags.visibility) + ", the method it overrides " +
                                         visibilityName(inherited.visibility),
                                     "less visible than the method it overrides");
                    // T61b: a public method is written without `public`.
                    diagnostic.help.push_back(std::string("declare it `") +
                                              (inherited.visibility == Function::Visibility::Public
                                                   ? std::string()
                                                   : std::string(visibilityName(inherited.visibility)) + " ") +
                                              "override fun " + writtenMethodName(name) + "(...)`");
                    report(std::move(diagnostic));
                }
            }

            entry.owner = inherited.owner;
            entry.name = inherited.name;
            inherited = entry;
        }
        else {
            if (checks && flags.isOverride && !hostMethod) {
                auto diagnostic = Diagnostic::error(
                    "E0233", "the method " + quoted(writtenMethodName(name)) + " of " + shown + " overrides nothing");
                diagnostic.primary =
                    Label::at(method->modifiers().overrideKeyword ? method->modifiers().overrideKeyword->span()
                                                                  : method->name()->span(),
                              base ? "no method " + quoted(writtenMethodName(name)) + " in " + quoted(base->type)
                                   : shown + " has no base class");
                if (base) {
                    std::vector<std::string> names;

                    for (const auto& m : base->vtable) {
                        if (m.visibility != Function::Visibility::Private) {
                            names.push_back(m.name);
                        }
                    }

                    // T78c: and the overridable methods of the class of the host.
                    for (const auto& candidate : host ? host->methodNames() : std::vector<RawString>{}) {
                        if (host->findMethod(candidate)->overridable) {
                            names.push_back(candidate);
                        }
                    }

                    semantic::suggestName(diagnostic, name, names, {}, method->name()->span());
                }

                diagnostic.help.push_back("remove `override` to declare a new method");

                if (const auto& keyword = method->modifiers().overrideKeyword) {
                    diagnostic.fixes.push_back(semantic::removeWord(*keyword, "override", Fix::Safety::Maybe));
                }

                report(std::move(diagnostic));
            }

            // T34d: a new overload whose hidden name is the one of an inherited overload.
            while (operatorMethod && klass.methodIndex(entry.name)) {
                const auto hash = entry.name.find('#');
                const int k = hash == RawString::npos ? 1 : std::stoi(entry.name.substr(hash + 1));
                entry.name = writtenMethodName(entry.name) + "#" + std::to_string(k + 1);
            }

            klass.vtable.push_back(entry);
        }

        if (checks && flags.isAbstract) {
            const auto& keyword = method->modifiers().abstractKeyword;

            if (!klass.isAbstract) {
                auto diagnostic = Diagnostic::error("E0236",
                                                    "the class " + shown + " has the abstract method " +
                                                        quoted(writtenMethodName(name)) + " but is not abstract");
                diagnostic.primary = Label::at(keyword ? keyword->span() : method->name()->span(), "abstract");
                diagnostic.help.push_back("declare the class `abstract class " + klass.type.className() +
                                          "`, or give the method a body");
                report(std::move(diagnostic));
            }
            else if (flags.visibility == Function::Visibility::Private) {
                auto diagnostic = Diagnostic::error(
                    "E0236", "the abstract method " + quoted(writtenMethodName(name)) + " is private");
                diagnostic.primary = Label::at(method->name()->span(), "no subclass could implement it");
                diagnostic.help.push_back("declare it `protected abstract fun " + writtenMethodName(name) +
                                          "(...);`, or remove `private`");
                report(std::move(diagnostic));
            }
        }
    }

    if (checks && !klass.isAbstract) {
        std::vector<const ClassInfo::VirtualMethod*> missing;

        for (const auto& method : klass.vtable) {
            if (!method.implementation) {
                missing.push_back(&method);
            }
        }

        if (!missing.empty()) {
            std::string names;

            for (const auto* method : missing) {
                names += (names.empty() ? "" : ", ") + quoted(writtenMethodName(method->name));
            }

            auto diagnostic = Diagnostic::error("E0237",
                                                "the class " + shown + " does not implement the abstract method" +
                                                    (missing.size() > 1 ? "s " : " ") + names);
            diagnostic.primary = Label::at(klass.declaration->name()->span(), "not abstract");

            for (const auto* method : missing) {
                if (method->declaration && m_classes.at(method->owner).declaration) {
                    diagnostic.secondary.push_back(
                        Label::at(method->declaration->name()->span(),
                                  "declared abstract in " + quoted(Type::shownClassName(method->owner))));
                }
                else {
                    diagnostic.notes.push_back(quoted(writtenMethodName(method->name)) + " is declared abstract in " +
                                               quoted(Type::shownClassName(method->owner)));
                }
            }

            diagnostic.help.push_back(
                "implement them with `override fun name(...) { ... }`, or declare the class "
                "`abstract`");
            report(std::move(diagnostic));
        }
    }

    if (base && checks) {
        completeInit(klass, *base);
    }
}

void Compiler::completeInit(ClassInfo& klass, const ClassInfo& base)
{
    const auto baseInit = base.methods.find("init");
    const auto ownInit = klass.methods.find("init");
    // T78c: the constructor of a class of the host, through its function of `super.init(...)`.
    const auto* hostInit = base.host ? base.host->baseConstructor() : nullptr;

    if ((!hostInit && baseInit == base.methods.end()) || ownInit == klass.methods.end() || !ownInit->second->body() ||
        ownInit->second->body()->type() != Stmt::Type::Block) {
        return;
    }

    // The functions of the methods are made by flattenClass(): they can be completed here.
    auto& init = const_cast<FunDeclarationStmt&>(*ownInit->second);
    const auto& statements = static_cast<const BlockStmt&>(*init.body()).statements();

    if (!statements) {
        return;
    }

    // T35: with the type arguments that the class gives to its base class.
    const auto view = klass.type.asClass(base.id);
    std::vector<Type> baseParameters;

    if (hostInit) {
        for (std::size_t i = 1; i < hostInit->type.parameters().size(); ++i) {
            const auto& type = hostInit->type.parameters()[i];
            baseParameters.push_back(view ? type.substituted(view->typeBindings()) : type);
        }
    }
    else {
        baseParameters = methodParameters(*baseInit->second);
    }

    // T63: whether the parameter i (from 1, after the instance) of the constructor has a default value.
    const auto hasDefault = [&](std::size_t i) {
        if (hostInit) {
            return i < hostInit->parameters.size() && hostInit->parameters[i].defaultValue.has_value();
        }

        return baseInit->second->hasDefault(i);
    };
    const auto& at = klass.declaration->name();

    // `super.init(arguments)` at the name of the class (the calls added by the compiler).
    const auto superInit = [&](const std::vector<std::shared_ptr<Expr>>& arguments) {
        const auto token = [&](Token::TokenType type, const RawString& text) {
            return std::make_shared<Token>(type, at->line(), at->column(), at->span().start, Variant(text), at->span());
        };
        auto self = std::make_shared<VariableExpr>(token(Token::TokenType::IDENTIFIER, "this"));
        self->setSpan(at->span());
        auto get = std::make_shared<GetExpr>(self, token(Token::TokenType::IDENTIFIER, "init"));
        get->setSuperKeyword(token(Token::TokenType::SUPER, "super"));
        get->setAllowedSuperInit(true);
        get->setSpan(at->span());
        auto call = std::make_shared<CallExpr>(
            get, token(Token::TokenType::LEFT_PAREN, "("), std::make_shared<CallExpr::ArgumentsType>(arguments));
        call->setSpan(at->span());
        auto statement = std::make_shared<ExpressionStmt>(call);
        statement->setSpan(at->span());
        m_generatedStatements.push_back(statement);
        return statement;
    };

    const auto makeToken = [&at](const RawString& name) {
        return std::make_shared<Token>(
            Token::TokenType::IDENTIFIER, at->line(), at->column(), at->span().start, Variant(name), at->span());
    };

    if (!klass.userInit && hostInit) {
        // T78c: the parameters of the constructor of the host (their names when it gives them, with their default
        // values as constants).
        std::vector<std::shared_ptr<Expr>> arguments;
        std::vector<std::shared_ptr<Expr>> defaults{nullptr};
        bool anyDefault = false;

        for (std::size_t i = 1; i <= baseParameters.size(); ++i) {
            const auto name =
                i < hostInit->parameters.size() ? hostInit->parameters[i].name : RawString("arg" + std::to_string(i));
            const auto token = makeToken(name);
            init.parameters()->emplace_back(token, baseParameters[i - 1]);
            auto argument = std::make_shared<VariableExpr>(std::make_shared<Token>(*token));
            argument->setSpan(at->span());
            arguments.push_back(argument);
            std::shared_ptr<Expr> value;

            if (hasDefault(i)) {
                auto literal = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                       at->line(),
                                                       at->column(),
                                                       at->span().start,
                                                       *hostInit->parameters[i].defaultValue,
                                                       at->span());
                value = std::make_shared<LiteralExpr>(literal);
                value->setSpan(at->span());
                anyDefault = true;
            }

            defaults.push_back(value);
        }

        if (anyDefault) {
            init.setDefaults(std::move(defaults));
        }

        statements->push_back(superInit(arguments));
        return;
    }

    if (!klass.userInit) {
        // T34: a subclass without `init` takes the parameters of the init of its base class.
        std::vector<std::shared_ptr<Expr>> arguments;
        const auto& baseList = *baseInit->second->parameters();
        const auto& baseDefaults = baseInit->second->defaults();
        const bool sharedDefaults =
            std::any_of(baseDefaults.begin(), baseDefaults.end(), [](const auto& value) { return value != nullptr; });
        for (std::size_t i = 1; i < baseList.size(); ++i) {
            const auto name = nameOf(baseList[i].first);
            // T63: with default values, the tokens of the base class (one symbol for the semantic model, whose default
            // values are analyzed again here).
            const auto token = sharedDefaults ? baseList[i].first
                                              : std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                                        at->line(),
                                                                        at->column(),
                                                                        at->span().start,
                                                                        Variant(name),
                                                                        at->span());
            init.parameters()->emplace_back(
                token, view ? baseList[i].second.substituted(view->typeBindings()) : baseList[i].second);
            auto argument = std::make_shared<VariableExpr>(std::make_shared<Token>(*token));
            argument->setSpan(at->span());
            arguments.push_back(argument);
        }

        // T63: with the default values of the base class (its expressions, computed in this `init`; a class of a
        // compiled library has only their flags: its parameters are required here).
        if (sharedDefaults) {
            std::vector<std::shared_ptr<Expr>> defaults{nullptr};

            for (std::size_t i = 1; i < baseList.size(); ++i) {
                defaults.push_back(i < baseDefaults.size() ? baseDefaults[i] : nullptr);
            }

            init.setDefaults(std::move(defaults));
        }

        statements->push_back(superInit(arguments));
        return;
    }

    // The written `init`: `super.init(...)` at its top level, after the assignments of fields only.
    std::optional<std::size_t> call;
    std::optional<std::size_t> firstOther;

    for (std::size_t i = klass.prologueSize; i < statements->size(); ++i) {
        const auto& statement = (*statements)[i];

        if (!statement) {
            continue;
        }

        if (const auto* get = superInitCall(*statement)) {
            if (!call) {
                call = i;

                if (!firstOther) {
                    get->setAllowedSuperInit(true);
                }
                else {
                    get->setAllowedSuperInit(true); // reported here only
                    auto diagnostic =
                        Diagnostic::error("E0241", "`super.init(...)` must come before the other statements of `init`");
                    diagnostic.primary = Label::at(statement->span(), "too late");
                    diagnostic.secondary.push_back(
                        Label::at((*statements)[*firstOther]->span(), "this statement comes before"));
                    diagnostic.notes.push_back(
                        "only assignments of the fields of the class itself can come before it: "
                        "the base class is ready after it");
                    report(std::move(diagnostic));
                }
            }

            continue;
        }

        // Only the fields of the class itself (the ones of the base class are assigned by its constructor).
        const auto field = assignedField(*statement);
        const auto index = field.empty() ? std::nullopt : klass.fieldIndex(field);

        if (!firstOther && (!index || klass.fields[*index].owner != klass.id)) {
            firstOther = i;
        }
    }

    if (call) {
        return;
    }

    // T63: implicit also when every parameter has a default value.
    bool required = false;

    for (std::size_t i = 1; i <= baseParameters.size(); ++i) {
        required = required || !hasDefault(i);
    }

    if (required && klass.isComponent) {
        // U18: a component is made without arguments, and so its base class.
        auto diagnostic =
            Diagnostic::error("E0230", "the component " + quoted(klass.type) + " cannot extend " + quoted(base.type));
        if (klass.baseSpan) {
            diagnostic.primary = Label::at(*klass.baseSpan, "its constructor needs arguments");
        }

        diagnostic.notes.push_back("the constructor of " + quoted(base.type) + " is of type " +
                                   quoted(Type::function(baseParameters, Type())));
        diagnostic.notes.push_back("a component gives its base class no arguments, only the values of its properties");
        report(std::move(diagnostic));
        return;
    }

    if (required) {
        auto diagnostic = Diagnostic::error(
            "E0241",
            "the constructor of " + quoted(klass.type) + " does not call " + "the constructor of " + quoted(base.type));
        diagnostic.primary = Label::at(klass.userInit->name()->span(), "no `super.init(...)`");
        diagnostic.notes.push_back("the constructor of " + quoted(base.type) + " is of type " +
                                   quoted(Type::function(baseParameters, Type())));
        diagnostic.help.push_back("call it at the beginning of `init`: `super.init(...);`");
        report(std::move(diagnostic));
        return;
    }

    // Without parameters (T63: or with default values for all): called before the first statement that is not an
    // assignment of a field.
    const auto position = firstOther.value_or(statements->size());
    statements->insert(statements->begin() + static_cast<std::ptrdiff_t>(position), superInit({}));
}

void Compiler::planClassObjects(BlockFunctions& functions,
                                const std::vector<std::shared_ptr<Stmt>>& statements,
                                const std::vector<std::shared_ptr<Environment>>& scopes)
{
    m_classObjects.clear();

    for (std::size_t i = 0; i < statements.size(); ++i) {
        if (!statements[i] || statements[i]->type() != Stmt::Type::Class) {
            continue;
        }

        const auto& classStmt = static_cast<const ClassStmt&>(*statements[i]);
        const auto* symbol = scopes[i]->findLocal(classStmt.name());

        if (!symbol || symbol->kind != Symbol::Kind::Class || symbol->declToken != classStmt.name()) {
            continue;
        }

        const auto& klass = m_classes.at(symbol->classId);
        const auto init = klass.methods.find("init");

        if (!klass.objectSymbol || init == klass.methods.end()) {
            continue;
        }

        // The class object holds the functions of its methods: it is made once they all exist, and creating an
        // instance (a use of `init`) needs them all.
        std::size_t point = 0;
        const auto after = [&](const FunDeclarationStmt* function) {
            if (const auto* found = functions.find(function)) {
                point = std::max(point, found->creationPoint);
            }
        };
        after(init->second);

        for (const auto& method : klass.vtable) {
            if (method.implementation) {
                functions.addDependency(init->second, method.implementation);
                after(method.implementation);
            }
        }

        m_classObjects[point].push_back(&klass);
    }
}

void Compiler::emitClassObject(const ClassInfo& klass)
{
    const auto& at = klass.declaration->name();
    const auto line = at->line();
    std::vector<RawString> methods;

    for (const auto& method : klass.vtable) {
        methods.push_back(method.name);

        if (method.implementation) {
            emitMethod(*method.implementation, at);
        }
        else {
            // An abstract method in a class that is not abstract (reported, E0237).
            OpConstantWriter(chunk(), line, createConstant()).write();
            m_env->incStack(chunk());
        }
    }

    std::vector<RawString> fields;

    for (const auto& field : klass.fields) {
        fields.push_back(field.name);
    }

    // T34c: the methods of its constraints.
    ClassContracts contracts;
    const auto contractMethod = [&](bool declared, const char* name, RawString* other) {
        const auto index = declared ? klass.methodIndex(name) : std::nullopt;

        if (!index || !klass.vtable[*index].declaration) {
            return -1;
        }

        const auto& parameters = klass.vtable[*index].declaration->parameters();

        if (other && parameters && parameters->size() == 2 && (*parameters)[1].second.isClass()) {
            *other = (*parameters)[1].second.classId();
        }

        return static_cast<std::int32_t>(*index);
    };
    contracts.equals = contractMethod(klass.constraints->equatable, "equals", &contracts.equalsOther);
    contracts.compare = contractMethod(klass.constraints->ordered, "compare", &contracts.compareOther);
    contracts.hash = contractMethod(klass.constraints->key, "hash", nullptr);
    contracts.toString = contractMethod(klass.constraints->printable, "toString", nullptr);

    // T34d: the operators that a type parameter takes.
    for (std::size_t i = 0; i < std::size(OPERATOR_CONTRACTS); ++i) {
        const auto& contract = OPERATOR_CONTRACTS[i];

        if (!hasOperator(*klass.constraints, contract.constraint)) {
            continue;
        }

        if (const auto slot = operatorSlot(klass, contract)) {
            contracts.operators[i] = static_cast<std::int32_t>(*slot);
            const auto& parameters = klass.vtable[*slot].declaration->parameters();

            if (parameters && parameters->size() == 2 && (*parameters)[1].second.isClass()) {
                contracts.operatorOther[i] = (*parameters)[1].second.classId();
            }
        }
    }

    auto* object = new ClassDescriptor(
        klass.id, klass.type.className(), std::move(fields), *klass.ancestors, methods, std::move(contracts));
    // T78c.
    object->setHostClass(klass.hostBase);

    // T35b: the type arguments of its base classes, for the type tags of its instances (only with generics).
    if (const auto generics = klass.type.generics();
        generics && generics->ancestors.size() == klass.ancestors->size()) {
        const bool generic = !generics->typeParameters.empty() ||
                             std::any_of(generics->ancestors.begin(),
                                         generics->ancestors.end(),
                                         [](const Type& ancestor) { return !ancestor.typeArguments().empty(); });
        if (generic) {
            std::vector<RawString> typeParameters;

            for (const auto& parameter : generics->typeParameters) {
                typeParameters.push_back(parameter.signature());
            }

            std::vector<RawString> ancestorTypes;

            for (const auto& ancestor : generics->ancestors) {
                ancestorTypes.push_back(ancestor.signature());
            }

            object->setGenerics(std::move(typeParameters), std::move(ancestorTypes));
        }
    }

    chunk().constantObjects().push_back(object);
    Constant descriptor = createConstant();
    descriptor.p.data.type = ConstantType::IkiObject;
    descriptor.p.data.as.ikiObject = object;
    OpNewClassWriter(chunk(), line, descriptor).write();
    m_env->decStack(chunk(), static_cast<ikisize_t>(methods.size()));
    m_env->incStack(chunk());
    OpLocalVariableSetWriter(chunk(), line, klass.objectSymbol->stackIndex).write();
    OpPopWriter(chunk(), line).write();
    m_env->decStack(chunk());
}

void Compiler::emitClassObjectOf(const ClassInfo& klass, const std::shared_ptr<Token>& use)
{
    if (!klass.objectSymbol) {
        throw InternalCompilerError("code generation", "an instance of a class without a class object", use);
    }

    try {
        const auto resolution = resolveSymbol(*klass.objectSymbol, use, m_env, m_currentContext, true);

        if (resolution.kind == Resolution::Kind::NotFound) {
            throw InternalCompilerError("code generation", "the class object of a class is not reachable", use);
        }

        writeLoad(resolution, use->line());
    } catch (const CompileException& e) {
        auto diagnostic = toDiagnostic(e);
        report(std::move(diagnostic));
        OpConstantWriter(chunk(), use->line(), createConstant()).write();
        m_env->incStack(chunk());
    }
}
