// ExpressionAnalyzer: the members of the classes, of the enums with data and of the basic types, and the writes to them.
#include <ikizama/core/compiler/expressionanalyzer.h>
#include "analysissupport.h"

#include <ikizama/core/compiler/basicmethods.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

const ClassInfo* ExpressionAnalyzer::classOf(const Expr& object, const Type& type, const Token& member)
{
    if (type.isClass() && m_classes) {
        if (const auto it = m_classes->find(type.classId()); it != m_classes->end()) {
            return &it->second;
        }
    }

    auto diagnostic = Diagnostic::error("E0309", "the type " + quoted(type) + " has no members");
    diagnostic.primary = Label::at(member.span(), "no member " + quoted(member.lexeme().toString()));
    diagnostic.secondary.push_back(semantic::labelOn(object, nullptr, "this is of type " + quoted(type)));
    diagnostic.notes.push_back(
        "the instances of classes have fields and methods; `string`, `int`, `real`, `bool`, lists, maps, enums and "
        "errors have their own");
    const auto& members = type.members();

    if (members.size() > 1 &&
        std::any_of(members.begin(), members.end(), [](const Type& m) { return m.kind() == VariableType::None; })) {
        // T57.
        diagnostic.help.push_back("the value can be `none`: `?.` gives `none` then (`value?." +
                                  member.lexeme().toString() + "`), or test it first (`if (value is none) ...`)");
    }

    report(std::move(diagnostic));
    return nullptr;
}

const ClassInfo* ExpressionAnalyzer::currentClass() const
{
    if (!m_classes) {
        return nullptr;
    }

    // T61: also a static function.
    for (auto context = m_context; context; context = context->enclosing) {
        if (context->declaration && !context->declaration->memberOf().empty()) {
            const auto it = m_classes->find(context->declaration->memberOf());
            return it != m_classes->end() ? &it->second : nullptr;
        }
    }

    // T61: the value of a static variable (and the functions in it), compiled in the scope of the members.
    for (const Environment* env = m_env.get(); env; env = env->enclosing().get()) {
        const auto& prefix = env->prefix();

        if (prefix.size() > 2) {
            if (const auto it = m_classes->find(prefix.substr(0, prefix.size() - 2));
                it != m_classes->end() && it->second.scope.get() == env) {
                return &it->second;
            }
        }
    }

    return nullptr;
}

bool ExpressionAnalyzer::checkAccess(const ClassInfo& klass,
                                     const Token& member,
                                     const RawString& owner,
                                     Function::Visibility visibility,
                                     const std::optional<Span>& declaredAt,
                                     const char* what)
{
    const auto* here = currentClass();
    const bool isStatic = std::string(what).starts_with("static");

    switch (visibility) {
        case Function::Visibility::Public:
            return true;
        case Function::Visibility::Private:
            if (here && here->id == owner) {
                return true;
            }

            break;
        case Function::Visibility::Protected:
            if (here && here->isOrDerivesFrom(owner)) {
                return true;
            }

            break;
    }

    const auto name = member.lexeme().toString();
    const auto ownerName = quoted(Type::shownClassName(owner));
    const bool isPrivate = visibility == Function::Visibility::Private;
    const bool constructor = std::string(what) == "constructor";
    auto diagnostic = Diagnostic::error("E0239",
                                        std::string("the ") + what + (constructor ? "" : " " + quoted(name)) + " of " +
                                            ownerName + " is " + (isPrivate ? "private" : "protected"));
    diagnostic.primary =
        Label::at(member.span(),
                  isStatic    ? (isPrivate ? "only the class " + ownerName + " can use it"
                                           : "only the class " + ownerName + " and its subclasses can use it")
                  : isPrivate ? "only the methods of " + ownerName + " can use it"
                              : "only the methods of " + ownerName + " and of its subclasses can use it");
    if (declaredAt) {
        diagnostic.secondary.push_back(Label::at(*declaredAt, "declared here"));
    }

    if (owner != klass.id) {
        diagnostic.notes.push_back(quoted(klass.type) + " inherits it from " + ownerName);
    }

    // T61b: the methods, the constructor and the static functions are public unless declared otherwise; the fields
    // and the static variables and constants private.
    const std::string keyword = std::string(what) == "field"             ? "var "
                                : std::string(what) == "static variable" ? "static var "
                                : std::string(what) == "static constant" ? "static const "
                                : std::string(what) == "static function" ? "static fun "
                                                                         : "fun ";
    // U18: the properties and the signals of a component are public, its objects private.
    const bool component =
        std::string(what) == "property" || std::string(what) == "signal" || std::string(what) == "object";
    if (component) {
        diagnostic.notes.push_back(
            "the properties and the signals of a component are public unless they are declared `private` or "
            "`protected`, its objects (`id`) are private");
        if (std::string(what) == "object") {
            diagnostic.help.push_back("give the component a property or a function for what the others need");
        }
        else {
            diagnostic.help.push_back(std::string("remove `") + (isPrivate ? "private" : "protected") +
                                      "` to use it from everywhere");
        }
    }
    else if (keyword.ends_with("fun ")) {
        diagnostic.notes.push_back(
            "the methods and the static functions of a class are public unless they are declared `private` or "
            "`protected`");
        diagnostic.help.push_back(std::string("remove `") + (isPrivate ? "private" : "protected") +
                                  "` to use it from everywhere");
    }
    else {
        diagnostic.notes.push_back(
            "the fields and the static variables of a class are private unless they are declared `public` or "
            "`protected`");
        diagnostic.help.push_back("declare it `public " + keyword + name + "...` to use it from everywhere");
    }

    report(std::move(diagnostic));
    return false;
}

std::pair<MemberAccess, std::optional<Type>> ExpressionAnalyzer::findMember(const ClassInfo& klass,
                                                                            const Token& member,
                                                                            const Type& receiver)
{
    const auto name = member.lexeme().toString();
    MemberAccess access;
    // T35: the type parameters of the class that declares the member, as the type of the instance gives them
    // (`Box<int>`: `T` is `int`, also for a member inherited from a generic base class).
    const auto substitute = [&receiver](const Type& type, const RawString& owner) {
        const auto view = receiver.asClass(owner);
        return view ? type.substituted(view->typeBindings()) : type;
    };

    if (const auto index = klass.fieldIndex(name)) {
        const auto& field = klass.fields[*index];
        // T34: the class that declares it, and its visibility.
        const auto owner = m_classes->find(field.owner);
        const bool written = owner != m_classes->end() && owner->second.declaration;
        using ComponentField = Function::ComponentField;

        if (!checkAccess(klass,
                         member,
                         field.owner,
                         field.visibility,
                         written ? std::optional(field.token->span()) : std::nullopt,
                         field.component == ComponentField::Property ? "property"
                         : field.component == ComponentField::Signal ? "signal"
                         : Function::isTreeObject(field.component)   ? "object"
                                                                     : "field")) {
            return {MemberAccess{}, std::nullopt};
        }

        access.kind = MemberAccess::Kind::Field;
        access.field = static_cast<ikisize_t>(*index);
        access.constantField = field.isConst;

        // U18: a property of a component is the value of its object.
        if (const auto* module = componentsModule(); module && field.component == ComponentField::Property) {
            const auto type = field.valueType();
            const auto* property = module->findClass(module->components()->property)->findProperty("value");

            if (!type || !property) {
                return {access, std::nullopt};
            }

            access.kind = MemberAccess::Kind::NativeProperty;
            access.throughField = true;
            access.property = property;
            access.native = property->getter.get();
            return {access, substitute(*type, field.owner)};
        }

        return {access, field.type ? std::optional(substitute(*field.type, field.owner)) : std::nullopt};
    }

    // The members of a class of the host. T78c: also of the class of the host that a class of the program extends (after
    // its own fields and methods: an override of a method of the host is in its table).
    const auto hostMember =
        [&](const NativeClass& host) -> std::optional<std::pair<MemberAccess, std::optional<Type>>> {
        // T78b: the members of a generic class of the host (or inherited from a generic base) with the type arguments
        // of the instance (`ui::Property<int>`: `get() : int`).
        if (const auto* method = host.findMethod(name)) {
            access.kind = MemberAccess::Kind::NativeMethod;
            access.native = method;
            const auto& parameters = method->type.parameters();
            return std::pair{access,
                             std::optional(substitute(
                                 Type::genericFunction(method->type.typeParameters(),
                                                       std::vector<Type>(parameters.begin() + 1, parameters.end()),
                                                       method->type.returnType()),
                                 method->ofClass->qualifiedName()))};
        }

        // T78a.
        if (const auto* property = host.findProperty(name)) {
            access.kind = MemberAccess::Kind::NativeProperty;
            access.property = property;
            access.native = property->getter.get();
            return std::pair{access, std::optional(substitute(property->type, property->owner->qualifiedName()))};
        }

        return std::nullopt;
    };

    if (klass.host) {
        if (auto found = hostMember(*klass.host)) {
            return *found;
        }
    }
    else if (const auto index = klass.methodIndex(name)) {
        const auto& entry = klass.vtable[*index];
        const auto implementer = m_classes->find(entry.implementedBy);
        const bool written = implementer != m_classes->end() && implementer->second.declaration && entry.declaration;

        if (!checkAccess(klass,
                         member,
                         entry.visibility == Function::Visibility::Private ? entry.implementedBy : entry.owner,
                         entry.visibility,
                         written ? std::optional(entry.declaration->name()->span()) : std::nullopt,
                         "method")) {
            return {MemberAccess{}, std::nullopt};
        }

        access.kind = MemberAccess::Kind::Method;
        access.method = entry.implementation ? entry.implementation : entry.declaration;
        access.methodIndex = static_cast<ikisize_t>(*index);
        access.isVirtual = true;
        const auto* declaration = entry.declaration;
        std::vector<Type> parameters;

        if (declaration->parameters()) {
            for (std::size_t i = 1; i < declaration->parameters()->size(); ++i) {
                const auto& type = (*declaration->parameters())[i].second;

                if (type.isUnresolved()) {
                    return {access, std::nullopt};
                }

                parameters.push_back(type);
            }
        }

        if (declaration->returnType().isUnresolved()) {
            return {access, std::nullopt};
        }

        // T35: a generic method.
        const auto type =
            declaration->typeParameterTypes().empty()
                ? Type::function(std::move(parameters), declaration->returnType())
                : Type::genericFunction(
                      declaration->typeParameterTypes(), std::move(parameters), declaration->returnType());
        return {access, substitute(type, declaration->methodOf())};
    }
    else if (klass.hostBase) {
        if (auto found = hostMember(*klass.hostBase)) {
            return *found;
        }
    }

    // T35: a generic class by the type of the instance (`Box<int>`).
    const auto& shown = receiver.isClass() && receiver.classId() == klass.id ? receiver : klass.type;
    auto diagnostic = Diagnostic::error("E0216", "the class " + quoted(shown) + " has no member " + quoted(name));
    diagnostic.primary = Label::at(member.span(), "not a field or a method of " + quoted(shown));

    if (name == "init") {
        diagnostic.notes.push_back("the constructor is called through the class: `" + klass.type.toString() + "(...)`");
    }
    else {
        semantic::suggestMember(diagnostic, name, klass.memberNames());
    }

    report(std::move(diagnostic));
    return {MemberAccess{}, std::nullopt};
}

void ExpressionAnalyzer::analyzeSuper(const GetExpr& expr, bool callee)
{
    const auto& keyword = *expr.superKeyword();
    const auto name = nameOf(expr.name());
    const auto fail = [&](std::string message, const std::string& label, const std::string& help) {
        auto diagnostic = Diagnostic::error("E0240", std::move(message));
        diagnostic.primary =
            Label::at(Span{keyword.span().start, expr.name()->span().end, keyword.span().fileId}, label);
        if (!help.empty()) {
            diagnostic.help.push_back(help);
        }

        report(std::move(diagnostic));
        expr.setErrorType();
    };
    const auto* here = currentClass();

    if (!here) {
        fail("`super` is only available in the methods of a class", "not in a method", "");
        return;
    }

    if (here->base.empty() || !m_classes->contains(here->base)) {
        fail("the class " + quoted(here->type) + " has no base class",
             "`super` refers to the base class",
             "declare one: `class " + here->type.className() + " : Base { ... }`");
        return;
    }

    // The instance itself (`this`).
    if (!analyze(*expr.object())) {
        expr.setErrorType();
        return;
    }

    const auto& base = m_classes->at(here->base);
    recordMember(*expr.object(), *expr.name(), base.type, &base, SemanticRecorder::Role::Read);

    if (name == "init") {
        const auto init = base.methods.find("init");
        // T78c: the constructor of a class of the host, through its function of `super.init(...)`.
        const auto* hostInit = base.host ? base.host->baseConstructor() : nullptr;

        if (!expr.isAllowedSuperInit() || !callee || (!hostInit && init == base.methods.end())) {
            auto diagnostic = Diagnostic::error(
                "E0241", "`super.init(...)` can only be called at the beginning of `init`, as a statement");
            diagnostic.primary = Label::at(expr.name()->span(), "not allowed here");
            diagnostic.notes.push_back(
                "the constructor of a subclass calls the one of its base class once, before "
                "using the instance");
            report(std::move(diagnostic));
            expr.setErrorType();
            return;
        }

        if (hostInit) {
            const auto view = here->type.asClass(base.id);
            std::vector<Type> parameters;

            for (std::size_t i = 1; i < hostInit->type.parameters().size(); ++i) {
                const auto& type = hostInit->type.parameters()[i];
                parameters.push_back(view ? type.substituted(view->typeBindings()) : type);
            }

            MemberAccess access;
            access.kind = MemberAccess::Kind::NativeMethod;
            access.native = hostInit;
            expr.setMember(access);
            expr.setAnalysis(Type::function(std::move(parameters), Type()), std::nullopt);
            return;
        }

        const auto flags = base.methodFlags.contains("init") ? base.methodFlags.at("init")
                                                             : ClassInfo::MethodFlags{Function::Visibility::Public};
        if (!checkAccess(base,
                         *expr.name(),
                         base.id,
                         flags.visibility,
                         base.declaration ? std::optional(init->second->name()->span()) : std::nullopt,
                         "constructor")) {
            expr.setErrorType();
            return;
        }

        std::vector<Type> parameters;

        for (std::size_t i = 1; init->second->parameters() && i < init->second->parameters()->size(); ++i) {
            parameters.push_back((*init->second->parameters())[i].second);
        }

        MemberAccess access;
        access.kind = MemberAccess::Kind::Method;
        access.method = init->second;
        access.isVirtual = false;
        expr.setMember(access);
        // T35: with the type arguments that this class gives to its base class.
        const auto view = here->type.asClass(base.id);
        const auto type = Type::function(std::move(parameters), Type());
        expr.setAnalysis(view ? type.substituted(view->typeBindings()) : type, std::nullopt);
        return;
    }

    if (base.fieldIndex(name)) {
        fail("`super` only calls the methods of the base class", "a field", "use `this." + name + "`");
        return;
    }

    const auto index = base.methodIndex(name);

    // T78c: a method of the class of the host that the base class extends (or is): the method of the host itself, also
    // when this class overrides it (`super.paint()` in its override).
    if (const auto* host = base.host ? base.host : base.hostBase; !index && host) {
        if (host->findProperty(name)) {
            fail("`super` only calls the methods of the base class", "a property", "use `this." + name + "`");
            return;
        }

        if (host->findMethod(name)) {
            auto [access, type] = findMember(base, *expr.name(), here->type);

            if (access.kind != MemberAccess::Kind::NativeMethod || !type) {
                expr.setErrorType();
                return;
            }

            if (access.native->direct) {
                access.native = access.native->direct;
            }

            expr.setMember(access);
            expr.setAnalysis(*type, std::nullopt);
            return;
        }
    }

    if (!index) {
        auto diagnostic =
            Diagnostic::error("E0216", "the class " + quoted(base.type) + " has no method " + quoted(name));
        diagnostic.primary = Label::at(expr.name()->span(), "not a method of " + quoted(base.type));
        std::vector<std::string> names;

        for (const auto& method : base.vtable) {
            names.push_back(method.name);
        }

        semantic::suggestName(diagnostic, name, names);

        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    const auto& entry = base.vtable[*index];

    if (!entry.implementation) {
        fail("the method " + quoted(name) + " of " + quoted(base.type) + " is abstract",
             "no implementation to call",
             "");
        return;
    }

    // T35: the base class as this class names it (`Box<T>` for `class Named<T> : Box<T>`).
    const auto [access, type] = findMember(base, *expr.name(), here->type);

    if (access.kind == MemberAccess::Kind::None || !type) {
        expr.setErrorType();
        return;
    }

    auto direct = access;
    direct.isVirtual = false;
    direct.method = entry.implementation;
    expr.setMember(direct);
    expr.setAnalysis(*type, std::nullopt);
}

std::optional<Type> ExpressionAnalyzer::constructorType(const ClassInfo& klass, const Token& name)
{
    if (klass.host) {
        const auto* constructor = klass.host->constructorFunction();

        if (!constructor) {
            auto diagnostic =
                Diagnostic::error("E0221", "the class " + quoted(klass.type) + " cannot be created by a script");
            diagnostic.primary = Label::at(name.span(), "no constructor");
            diagnostic.notes.push_back("its instances come from the functions of its library");
            report(std::move(diagnostic));
            return std::nullopt;
        }

        return constructor->type;
    }

    const auto init = klass.methods.find("init");

    if (init == klass.methods.end()) {
        throw InternalCompilerError("type checking", "a class without `init`");
    }

    // T34.
    if (klass.isAbstract) {
        auto diagnostic = Diagnostic::error("E0238", "the class " + quoted(klass.type) + " is abstract");
        diagnostic.primary = Label::at(name.span(), "cannot create an instance");

        if (klass.declaration && klass.declaration->abstractKeyword()) {
            diagnostic.secondary.push_back(Label::at(klass.declaration->abstractKeyword()->span(), "declared here"));
        }

        diagnostic.notes.push_back(
            "an abstract class is a base class: create an instance of a subclass that "
            "implements its abstract methods");
        report(std::move(diagnostic));
        return std::nullopt;
    }

    if (const auto flags = klass.methodFlags.find("init"); flags != klass.methodFlags.end()) {
        if (!checkAccess(
                klass,
                name,
                klass.id,
                flags->second.visibility,
                klass.declaration && klass.userInit ? std::optional(klass.userInit->name()->span()) : std::nullopt,
                "constructor")) {
            return std::nullopt;
        }
    }

    std::vector<Type> parameters;

    if (init->second->parameters()) {
        for (std::size_t i = 1; i < init->second->parameters()->size(); ++i) {
            const auto& type = (*init->second->parameters())[i].second;

            if (type.isUnresolved()) {
                return std::nullopt;
            }

            parameters.push_back(type);
        }
    }

    // T35: the constructor of a generic class is a generic function (`Box(1)` is a `Box<int>`).
    if (klass.isGeneric()) {
        return Type::genericFunction(klass.typeParameters, std::move(parameters), klass.type);
    }

    return Type::function(std::move(parameters), klass.type);
}

Variant ExpressionAnalyzer::visit(const GetExpr& expr)
{
    const bool callee = std::exchange(m_callee, false);
    // T35: for a generic method used as a value (the analysis of the object forgets it).
    const auto expected = m_expected;
    expr.setMember(MemberAccess{});

    if (expr.superKeyword()) {
        analyzeSuper(expr, callee);
        return {};
    }

    // T84: for a name that is not an object.
    const auto* accessed = std::exchange(m_accessed, expr.object()->type() == Expr::Type::VARIABLE ? &expr : nullptr);
    const auto& objectType = analyze(*expr.object());
    m_accessed = accessed;

    if (!objectType) {
        expr.setErrorType();
        return {};
    }

    if (objectType->isEnum()) {
        // T31: `c.toInt()`, `c.name()`, `c.toString()`: only called.
        recordMember(*expr.object(), *expr.name(), *objectType, nullptr, SemanticRecorder::Role::Read);
        const auto name = nameOf(expr.name());
        const auto methods = enumMethods(*objectType);
        const auto method =
            std::find_if(methods.begin(), methods.end(), [&](const EnumMethod& m) { return name == m.name; });
        if (method == methods.end()) {
            std::vector<std::string> names;

            for (const auto& m : methods) {
                names.push_back(m.name);
            }

            auto diagnostic =
                Diagnostic::error("E0216", "the enum " + quoted(*objectType) + " has no method " + quoted(name));
            diagnostic.primary = Label::at(expr.name()->span(), "not a method of " + quoted(*objectType));

            suggestMethod(diagnostic, name, names, expr.name()->span());

            report(std::move(diagnostic));
            expr.setErrorType();
            return {};
        }

        if (!callee) {
            auto diagnostic = Diagnostic::error("E0313", "the methods of an enum value can only be called");
            diagnostic.primary = Label::at(expr.name()->span(), "not called");
            diagnostic.help.push_back("call it: `" + name + "()`");
            diagnostic.fixes.push_back(callFix(expr));
            report(std::move(diagnostic));
            expr.setErrorType();
            return {};
        }

        MemberAccess access;
        access.kind = MemberAccess::Kind::Enum;
        access.enumOperation = method->operation;
        access.enumId = objectType->classId();
        expr.setMember(access);
        expr.setAnalysis(method->type, std::nullopt);
        return {};
    }

    if (objectType->isSum()) {
        analyzeVariantMember(expr, *objectType, callee);
        return {};
    }

    // T64: some variants of an enum with data (the ones left by the narrowing): the members of the enum.
    if (const auto sum = variantsOf(*objectType)) {
        analyzeVariantMember(expr, *sum, callee);
        return {};
    }

    if (objectType->kind() == VariableType::Error) {
        // T42: `e.message`, `e.code`, `e.trace`.
        recordMember(*expr.object(), *expr.name(), *objectType, nullptr, SemanticRecorder::Role::Read);
        const auto name = nameOf(expr.name());
        const auto fields = errorFields();
        const auto field =
            std::find_if(fields.begin(), fields.end(), [&](const ErrorField& f) { return name == f.name; });
        if (field == fields.end()) {
            std::vector<std::string> names;

            for (const auto& f : fields) {
                names.push_back(f.name);
            }

            auto diagnostic = Diagnostic::error("E0216", "the type `error` has no field " + quoted(name));
            diagnostic.primary = Label::at(expr.name()->span(), "not a field of `error`");

            semantic::suggestName(diagnostic, name, names);

            diagnostic.notes.push_back("an error has the fields `message`, `code` and `trace`");
            report(std::move(diagnostic));
            expr.setErrorType();
            return {};
        }

        MemberAccess access;
        access.kind = MemberAccess::Kind::ErrorField;
        access.errorOperation = field->operation;
        expr.setMember(access);
        expr.setAnalysis(Type(VariableType::String), std::nullopt);
        return {};
    }

    if (objectType->isContainer() || objectType->isGenerator()) {
        // T43: the methods of a generator are written by the compiler too.
        recordMember(*expr.object(), *expr.name(), *objectType, nullptr, SemanticRecorder::Role::Read);
        const auto [access, type] = containerMember(*objectType, *expr.name());
        expr.setMember(access);

        if (access.kind == MemberAccess::Kind::None || !type) {
            expr.setErrorType();
            return {};
        }

        if (!callee) {
            auto diagnostic = Diagnostic::error("E0313", "the methods of lists and maps can only be called");
            diagnostic.primary = Label::at(expr.name()->span(), "not called");
            diagnostic.help.push_back("call it: `" + nameOf(expr.name()) + "(...)`, or wrap the call in a function");

            // T84: `xs.length`.
            if (type->isFunction() && type->parameters().empty()) {
                diagnostic.fixes.push_back(callFix(expr));
            }

            report(std::move(diagnostic));
            expr.setErrorType();
            return {};
        }

        expr.setAnalysis(*type, std::nullopt);
        return {};
    }

    if (objectType->isTuple()) {
        // T62: `t.0`.
        recordMember(*expr.object(), *expr.name(), *objectType, nullptr, SemanticRecorder::Role::Read);
        const auto& elements = objectType->elements();
        const auto& name = *expr.name();
        const bool number = name.type() == Token::TokenType::NUMBER;
        const auto index = number ? name.lexeme().toIkiInt64() : -1;

        if (!number || index < 0 || static_cast<std::size_t>(index) >= elements.size()) {
            auto diagnostic = Diagnostic::error(
                "E0216",
                "the tuple " + quoted(*objectType) + " has no " +
                    (number ? "element " + std::to_string(index) : "member " + quoted(nameOf(expr.name()))));
            diagnostic.primary = Label::at(name.span(), number ? "out of the tuple" : "not an element");
            diagnostic.notes.push_back("its elements are `.0` to `." + std::to_string(elements.size() - 1) + "`");
            report(std::move(diagnostic));
            expr.setErrorType();
            return {};
        }

        MemberAccess access;
        access.kind = MemberAccess::Kind::TupleElement;
        access.field = static_cast<ikisize_t>(index);
        expr.setMember(access);
        expr.setAnalysis(elements[static_cast<std::size_t>(index)], std::nullopt);
        return {};
    }

    // T58: `s.trim()`, `n.toString()`.
    if (!objectType->isClass() && !basicMethods(*objectType).empty()) {
        if (analyzeBasicMethod(expr, *objectType, callee)) {
            return {};
        }

        if (isBasicType(*objectType)) {
            expr.setErrorType();
            return {};
        }
    }

    const auto* klass = classOf(*expr.object(), *objectType, *expr.name());
    recordMember(*expr.object(), *expr.name(), *objectType, klass, SemanticRecorder::Role::Read);

    if (!klass) {
        expr.setErrorType();
        return {};
    }

    auto [access, type] = findMember(*klass, *expr.name(), *objectType);

    // U18: a signal of a component that is called: its values, as the parameters of a function.
    if (callee && access.kind == MemberAccess::Kind::Field && type &&
        klass->fields[static_cast<std::size_t>(access.field)].component == Function::ComponentField::Signal) {
        const auto* module = componentsModule();
        access.kind = MemberAccess::Kind::Signal;
        access.native = module ? module->findClass(module->components()->signal)->findMethod("emit") : nullptr;
        type = Type::function(signalValues(*type), Type(VariableType::None));
    }

    // U15: the object of a property of a component (its field), not its value.
    if (expr.readsPropertyObject() && access.throughField) {
        const auto& field = klass->fields[static_cast<std::size_t>(access.field)];
        access.kind = MemberAccess::Kind::Field;
        access.throughField = false;
        access.property = nullptr;
        access.native = nullptr;
        type = field.type;
    }

    expr.setMember(access);

    if (access.kind == MemberAccess::Kind::None || !type) {
        expr.setErrorType();
        return {};
    }

    // T35: a generic method with its type arguments (`box.map<string>`), or used as a value of the expected type; called
    // without them, it is instantiated by the call.
    if (!expr.typeArguments().empty() || (type->isGeneric() && !callee)) {
        type = instantiate(expr, *type, callee ? std::nullopt : expected);

        if (!type) {
            expr.setErrorType();
            return {};
        }
    }

    expr.setAnalysis(*type, std::nullopt);
    return {};
}

std::optional<Type> ExpressionAnalyzer::testedMembers(const Type& type, const Type& tested)
{
    if (!tested.isSum() || !tested.variant().empty()) {
        return std::nullopt;
    }

    std::vector<Type> members;

    for (const auto& member : type.members()) {
        if (isAssignable(tested, member)) {
            members.push_back(member);
        }
    }

    if (members.empty()) {
        return std::nullopt;
    }

    return Type::unionOf(std::move(members));
}

std::optional<Type> ExpressionAnalyzer::variantsOf(const Type& type)
{
    if (!type.isUnion()) {
        return std::nullopt;
    }

    const auto members = type.members();
    const auto& first = members.front();

    if (!first.isSum() || !std::all_of(members.begin(), members.end(), [&first](const Type& member) {
            return member.isSum() && member.classId() == first.classId();
        })) {
        return std::nullopt;
    }

    return first.sumOfVariant();
}

const Symbol* ExpressionAnalyzer::variantFieldSymbol(const Type& variant, std::size_t field) const
{
    const auto layout = variant.layout();

    if (!m_enums || !layout) {
        return nullptr;
    }

    const auto info = m_enums->find(variant.classId());
    const auto index = layout->variantIndex(variant.variant());

    if (info == m_enums->end() || !index || *index >= info->second.variantFields.size()) {
        return nullptr;
    }

    const auto& fields = info->second.variantFields[*index];
    return field < fields.size() ? fields[field] : nullptr;
}

void ExpressionAnalyzer::analyzeVariantMember(const GetExpr& expr, const Type& objectType, bool callee)
{
    const auto layout = objectType.layout();

    if (!layout) {
        recordMember(*expr.object(), *expr.name(), objectType, nullptr, SemanticRecorder::Role::Read);
        expr.setErrorType();
        return;
    }

    const auto& token = *expr.name();
    const bool number = token.type() == Token::TokenType::NUMBER;
    const auto name = number ? std::to_string(token.lexeme().toIkiInt64()) : nameOf(expr.name());
    // A field of the variant: by its index (by position) or its name (by name).
    const auto fieldOf = [&](const SumLayout::Variant& variant) -> std::optional<std::size_t> {
        if (number && !variant.named) {
            const auto index = token.lexeme().toIkiInt64();

            if (index >= 0 && static_cast<std::size_t>(index) < variant.fieldTypes.size()) {
                return static_cast<std::size_t>(index);
            }

            return std::nullopt;
        }

        if (!number && variant.named) {
            const auto it = std::find(variant.fieldNames.begin(), variant.fieldNames.end(), name);

            if (it != variant.fieldNames.end()) {
                return static_cast<std::size_t>(it - variant.fieldNames.begin());
            }
        }

        return std::nullopt;
    };
    const SumLayout::Variant* variant = nullptr;

    if (const auto index = layout->variantIndex(objectType.variant()); index && !objectType.variant().empty()) {
        variant = &layout->variants[*index];
    }

    // T32c: a field by name is a reference to its declaration.
    const auto field = variant ? fieldOf(*variant) : std::nullopt;
    recordMember(*expr.object(),
                 *expr.name(),
                 objectType,
                 nullptr,
                 SemanticRecorder::Role::Read,
                 field && m_recorder ? variantFieldSymbol(objectType, *field) : nullptr);
    if (field) {
        // T28b: the code reads a field of a variant by its index.
        if (m_enums) {
            if (const auto it = m_enums->find(objectType.classId()); it != m_enums->end()) {
                it->second.used = true;
            }
        }

        MemberAccess access;
        access.kind = MemberAccess::Kind::VariantField;
        access.field = static_cast<ikisize_t>(*field);
        expr.setMember(access);
        // T35: a field of a generic enum, with the type arguments of the value.
        expr.setAnalysis(variant->fieldTypes[*field].substituted(objectType.typeBindings()), std::nullopt);
        return;
    }

    // `name()` and `toString()` (a field with one of these names hides the method).
    const Type text(VariableType::String);
    const bool printable = satisfies(objectType, TypeConstraint::Printable);

    if (!number && (name == "name" || (name == "toString" && printable))) {
        if (!callee) {
            auto diagnostic = Diagnostic::error("E0313", "the methods of an enum value can only be called");
            diagnostic.primary = Label::at(token.span(), "not called");
            diagnostic.help.push_back("call it: `" + name + "()`");
            report(std::move(diagnostic));
            expr.setErrorType();
            return;
        }

        MemberAccess access;
        access.kind = MemberAccess::Kind::VariantMethod;
        access.enumId = objectType.classId();
        access.variantText = name == "toString";
        expr.setMember(access);
        expr.setAnalysis(Type::function({}, text), std::nullopt);
        return;
    }

    // Not a member: the variants that have it, the members of the variant.
    auto diagnostic = Diagnostic::error("E0216",
                                        (variant ? "the variant " : "the enum ") + quoted(objectType) + " has no " +
                                            (number ? "field " + name : "member " + quoted(name)));
    diagnostic.primary = Label::at(token.span(), "not a member of " + quoted(objectType));

    if (!variant) {
        std::vector<Type> having;

        for (const auto& other : layout->variants) {
            if (fieldOf(other)) {
                having.push_back(objectType.variantType(other.name));
            }
        }

        if (!having.empty()) {
            std::string list;

            for (std::size_t i = 0; i < having.size(); ++i) {
                list += (i == 0 ? "" : i + 1 == having.size() ? " and " : ", ") + quoted(having[i]);
            }

            diagnostic.notes.push_back("only " + list + (having.size() == 1 ? " has" : " have") + " it");
            diagnostic.help.push_back("test the variant first: `if (x is " + having.front().toString() + ") { ... }`");
        }
    }
    else {
        std::vector<std::string> names;

        for (std::size_t i = 0; i < variant->fieldTypes.size(); ++i) {
            names.push_back(variant->named ? variant->fieldNames[i] : std::to_string(i));
        }

        if (variant->fieldTypes.empty()) {
            diagnostic.notes.push_back(quoted(objectType) + " has no data");
        }
        else if (variant->named) {
            semantic::suggestName(diagnostic, name, names);

            std::string list;

            for (const auto& n : names) {
                list += (list.empty() ? "`" : ", `") + n + "`";
            }

            diagnostic.notes.push_back("its fields are " + list);
        }
        else if (variant->fieldTypes.size() == 1) {
            diagnostic.notes.push_back("its field is written by position: `.0`");
        }
        else {
            diagnostic.notes.push_back("its fields are written by position: `.0` to `." +
                                       std::to_string(variant->fieldTypes.size() - 1) + "`");
        }
    }

    if (!number && name == "toString" && !printable) {
        diagnostic.notes.push_back("`toString()` needs fields that can be printed");
    }

    report(std::move(diagnostic));
    expr.setErrorType();
}

bool ExpressionAnalyzer::analyzeBasicMethod(const GetExpr& expr, const Type& objectType, bool callee)
{
    const auto name = nameOf(expr.name());
    const auto methods = basicMethods(objectType);
    const auto method =
        std::find_if(methods.begin(), methods.end(), [&](const BasicMethod& m) { return name == m.name; });
    const auto& natives = m_natives ? *m_natives : ::ikizama::core::stdlib::standardLibrary();
    const auto overloads = method != methods.end() ? basicMethodOverloads(natives, objectType, *method)
                                                   : std::vector<const NativeFunction*>{};
    if (overloads.empty()) {
        if (!isBasicType(objectType)) {
            // A union or a type parameter: only `toString()` (classOf() reports the rest).
            return false;
        }

        recordMember(*expr.object(), *expr.name(), objectType, nullptr, SemanticRecorder::Role::Read);
        std::vector<std::string> names;

        for (const auto& m : methods) {
            names.push_back(m.name);
        }

        auto diagnostic =
            Diagnostic::error("E0216", "the type " + quoted(objectType) + " has no method " + quoted(name));
        diagnostic.primary = Label::at(expr.name()->span(), "not a method of " + quoted(objectType));

        if (method != methods.end()) {
            // An embedding application without the library of the method.
            diagnostic.notes.push_back("the method calls `" + std::string(method->module) + "::" + method->function +
                                       "`, and the library `" + method->module + "` is not available");
        }
        else if (!suggestMethod(diagnostic, name, names, expr.name()->span())) {
            // A method of other basic types (`n.round()`, `5.trim()`).
            std::vector<std::string> owners;

            for (const auto kind : {VariableType::Int, VariableType::Real, VariableType::String}) {
                const auto others = basicMethods(Type(kind));

                if (kind != objectType.kind() &&
                    std::any_of(others.begin(), others.end(), [&](const BasicMethod& m) { return name == m.name; })) {
                    owners.push_back(quoted(Type(kind)));
                }
            }

            if (!owners.empty()) {
                diagnostic.notes.push_back(quoted(name) + " is a method of " + owners.front() +
                                           (owners.size() > 1 ? " and of " + owners.back() : ""));
            }
        }

        report(std::move(diagnostic));
        return false;
    }

    recordMember(*expr.object(), *expr.name(), objectType, nullptr, SemanticRecorder::Role::Read);
    MemberAccess access;
    access.kind = MemberAccess::Kind::NativeMethod;

    if (overloads.size() == 1 && !overloads.front()->type.isGeneric()) {
        access.native = overloads.front();
        expr.setMember(access);
        expr.setAnalysis(methodType(access.native->type), std::nullopt);
        return true;
    }

    // Several overloads (`format`): chosen by the arguments of the call (analyzeOverloadedCall()).
    if (!callee) {
        auto diagnostic =
            Diagnostic::error("E0308", "method " + quoted(name) + " has several overloads: it can only be called");
        diagnostic.primary = Label::at(expr.name()->span(), "not called");
        std::string types;

        for (const auto* overload : overloads) {
            types += "\n  " + quoted(methodType(overload->type));
        }

        diagnostic.notes.push_back("the overloads of " + quoted(name) + " are:" + types);
        diagnostic.help.push_back("call it inside an anonymous function: `(x) => value." + name + "(x)`");
        report(std::move(diagnostic));
        expr.setErrorType();
        return true;
    }

    access.overloads = overloads;
    expr.setMember(access);
    // The type comes with the chosen overload.
    expr.setErrorType();
    return true;
}

// T41: `object.name op= value`: the value is `object.name op value`, analyzed once (the object with it).
void ExpressionAnalyzer::analyzeCompoundSet(const SetExpr& expr)
{
    const auto& valueType = analyze(*expr.value());
    const auto& read = static_cast<const GetExpr&>(*chainLeft(*expr.value()));
    const auto& objectType = expr.object()->analyzedType();
    expr.setMember(read.member());

    if (objectType && read.member().kind != MemberAccess::Kind::None) {
        const ClassInfo* klass = nullptr;

        if (objectType->isClass() && m_classes) {
            const auto it = m_classes->find(objectType->classId());
            klass = it != m_classes->end() ? &it->second : nullptr;
        }

        recordMember(*expr.object(), *expr.name(), *objectType, klass, SemanticRecorder::Role::Write);
    }

    const auto& type = read.analyzedType();

    if (!type || !valueType) {
        expr.setErrorType();
        return;
    }

    if (read.member().kind == MemberAccess::Kind::ErrorField) {
        report(semantic::errorFieldAssignment(*expr.name()));
        expr.setErrorType();
        return;
    }

    if (read.member().kind == MemberAccess::Kind::VariantField) {
        // T64.
        auto diagnostic = Diagnostic::error("E0202", "cannot assign to a field of an enum value");
        diagnostic.primary = Label::at(expr.name()->span(), "the value of an enum cannot be changed");
        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    if (read.member().kind == MemberAccess::Kind::TupleElement) {
        // T62.
        auto diagnostic = Diagnostic::error("E0202", "cannot assign to an element of a tuple");
        diagnostic.primary = Label::at(expr.name()->span(), "a tuple cannot be changed");
        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    if (read.member().kind == MemberAccess::Kind::NativeProperty) {
        // T78a.
        if (writesOwnInput(expr, read.member())) {
            auto input = read.member();
            input.input = true;
            expr.setMember(input);
        }

        if (!checkWritableProperty(expr, *read.member().property)) {
            expr.setErrorType();
            return;
        }

        if (!isAssignable(*type, *valueType)) {
            report(
                semantic::mismatchedTypes("E0300", semantic::labelOn(*expr.value(), expr.name()), *type, *valueType));
            expr.setErrorType();
            return;
        }

        expr.setAnalysis(*type, std::nullopt);
        return;
    }

    if (read.member().kind != MemberAccess::Kind::Field) {
        auto diagnostic = Diagnostic::error("E0202", "cannot assign to method " + quoted(nameOf(expr.name())));
        diagnostic.primary = Label::at(expr.name()->span(), "a method, not a field");
        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    // T61.
    if (objectType && objectType->isClass() && m_classes) {
        if (const auto it = m_classes->find(objectType->classId()); it != m_classes->end()) {
            checkConstField(expr, it->second, static_cast<std::size_t>(read.member().field));
        }
    }

    if (!isAssignable(*type, *valueType)) {
        report(semantic::mismatchedTypes("E0300", semantic::labelOn(*expr.value(), expr.name()), *type, *valueType));
        expr.setErrorType();
        return;
    }

    expr.setAnalysis(*type, std::nullopt);
}

bool ExpressionAnalyzer::checkWritableProperty(const SetExpr& expr, const NativeProperty& property)
{
    return checkWritable(*expr.name(), property);
}

bool ExpressionAnalyzer::checkWritable(const Token& name, const NativeProperty& property)
{
    if (!property.isReadOnly()) {
        return true;
    }

    const auto owner = property.owner->qualifiedName();
    auto diagnostic = Diagnostic::error("E0251", "cannot assign to the read-only property " + quoted(property.name));
    diagnostic.primary = Label::at(name.span(), "a read-only property");
    diagnostic.notes.push_back("the property " + quoted(property.name) + " of `" + owner +
                               "` is given by the host (the application that runs the script), which does not let the "
                               "scripts change it");
    report(std::move(diagnostic));
    return false;
}

void ExpressionAnalyzer::checkConstField(const SetExpr& expr, const ClassInfo& klass, std::size_t index)
{
    if (index >= klass.fields.size() || !klass.fields[index].isConst || !m_classes) {
        return;
    }

    const auto& field = klass.fields[index];
    const auto owner = m_classes->find(field.owner);
    const SetExpr* allowed = nullptr;

    if (owner != m_classes->end()) {
        if (const auto it = owner->second.constAssignments.find(field.name);
            it != owner->second.constAssignments.end()) {
            allowed = it->second;
        }
    }

    if (allowed == &expr || (owner != m_classes->end() && owner->second.fieldValues.contains(&expr))) {
        return;
    }

    // U18: an object of a component gets its value at its `id`.
    if (Function::isTreeObject(field.component) && expr.name() == field.token) {
        return;
    }

    const auto ownerName = owner != m_classes->end() ? owner->second.type.toString() : field.owner;
    auto diagnostic = Diagnostic::error("E0206", "cannot assign to the constant field " + quoted(field.name));
    diagnostic.primary = Label::at(expr.name()->span(), "cannot assign to a constant field");

    if (field.initializer) {
        diagnostic.secondary.push_back(Label::at(field.token->span(), "it has its value here"));
    }
    else if (allowed) {
        diagnostic.secondary.push_back(Label::at(allowed->name()->span(), "it gets its value here"));
    }
    else {
        diagnostic.secondary.push_back(Label::at(field.token->span(), quoted(field.name) + " is declared here"));
    }

    diagnostic.notes.push_back(
        "a `const` field gets its value once: in its declaration, or by an assignment at the top "
        "level of the `init` of " +
        quoted(ownerName));
    diagnostic.help.push_back("to change its value, declare it with `var`");
    report(std::move(diagnostic));
}

Variant ExpressionAnalyzer::visit(const SetExpr& expr)
{
    expr.setMember(MemberAccess{});

    if (expr.isCompound()) {
        analyzeCompoundSet(expr);
        return {};
    }

    const auto& objectType = analyze(*expr.object());

    if (objectType && objectType->isSum()) {
        // T64: immutable, like the tuples.
        recordMember(*expr.object(), *expr.name(), *objectType, nullptr, SemanticRecorder::Role::Write);
        auto diagnostic = Diagnostic::error("E0202", "cannot assign to a field of an enum value");
        diagnostic.primary = Label::at(expr.name()->span(), "the value of an enum cannot be changed");
        diagnostic.help.push_back("make another value of the variant");
        report(std::move(diagnostic));
        analyze(*expr.value());
        expr.setErrorType();
        return {};
    }

    if (objectType && objectType->isTuple()) {
        // T62.
        auto diagnostic = Diagnostic::error("E0202", "cannot assign to an element of a tuple");
        diagnostic.primary = Label::at(expr.name()->span(), "a tuple cannot be changed");
        diagnostic.help.push_back("make another tuple: `t = (x, t.1);`");
        report(std::move(diagnostic));
        analyze(*expr.value());
        expr.setErrorType();
        return {};
    }

    // T58: also the basic types, whose members are methods.
    if (objectType && (objectType->isContainer() || isBasicType(*objectType))) {
        auto diagnostic = Diagnostic::error("E0202", "cannot assign to method " + quoted(nameOf(expr.name())));
        diagnostic.primary = Label::at(expr.name()->span(), "the members of " + quoted(*objectType) + " are methods");
        report(std::move(diagnostic));
        analyze(*expr.value());
        expr.setErrorType();
        return {};
    }

    if (objectType && objectType->kind() == VariableType::Error) {
        // T42: the fields of an error are read-only.
        recordMember(*expr.object(), *expr.name(), *objectType, nullptr, SemanticRecorder::Role::Write);
        report(semantic::errorFieldAssignment(*expr.name()));
        analyze(*expr.value());
        expr.setErrorType();
        return {};
    }

    const ClassInfo* klass = objectType ? classOf(*expr.object(), *objectType, *expr.name()) : nullptr;

    if (objectType) {
        recordMember(*expr.object(), *expr.name(), *objectType, klass, SemanticRecorder::Role::Write);
    }

    if (!klass) {
        analyze(*expr.value());
        expr.setErrorType();
        return {};
    }

    const auto [access, type] = findMember(*klass, *expr.name(), *objectType);
    expr.setMember(access);

    if (access.kind == MemberAccess::Kind::NativeProperty) {
        // T78a: assigned through its setter.
        if (writesOwnInput(expr, access)) {
            auto input = access;
            input.input = true;
            expr.setMember(input);
        }

        const bool writable = checkWritableProperty(expr, *access.property);
        const auto& valueType = analyze(*expr.value(), type);
        converted(*expr.value(), *type);

        if (access.property->metadata.editor == "file") {
            resolveResource(*expr.value());
        }

        if (valueType && !isAssignable(*type, *valueType)) {
            report(
                semantic::mismatchedTypes("E0300", semantic::labelOn(*expr.value(), expr.name()), *type, *valueType));
        }

        if (writable) {
            expr.setAnalysis(*type, std::nullopt);
        }
        else {
            expr.setErrorType();
        }

        return {};
    }

    if (access.kind != MemberAccess::Kind::Field) {
        if (access.kind != MemberAccess::Kind::None) {
            const auto name = quoted(nameOf(expr.name()));
            auto diagnostic = Diagnostic::error("E0202", "cannot assign to method " + name);
            diagnostic.primary = Label::at(expr.name()->span(), "a method, not a field");
            report(std::move(diagnostic));
        }

        analyze(*expr.value());
        expr.setErrorType();
        return {};
    }

    checkConstField(expr, *klass, static_cast<std::size_t>(access.field));
    const auto& valueType = analyze(*expr.value(), type);

    if (type) {
        converted(*expr.value(), *type);
    }

    if (type && valueType && !isAssignable(*type, *valueType)) {
        auto diagnostic =
            semantic::mismatchedTypes("E0300", semantic::labelOn(*expr.value(), expr.name()), *type, *valueType);
        const auto& field = klass->fields[static_cast<std::size_t>(access.field)];
        diagnostic.secondary.push_back(Label::at(field.typeSpan ? *field.typeSpan : field.token->span(),
                                                 "the field " + quoted(field.name) + " is declared here"));
        report(std::move(diagnostic));
    }

    if (type) {
        expr.setAnalysis(*type, std::nullopt);
    }
    else {
        expr.setErrorType();
    }

    return {};
}
