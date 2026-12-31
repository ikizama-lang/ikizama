// The classes of the compiler (T34a): declaration, resolution of the types that name them, checks of the fields.

#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/exprutils.h>
#include "classsupport.h"

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

#include <set>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

using exprutils::defaultValue;
using semantic::nameOf;
using semantic::quoted;

// The first `return` of a statement, not inside a nested function, or nullptr.
const ReturnStmt* firstReturn(const Stmt* stmt)
{
    if (!stmt) {
        return nullptr;
    }

    switch (stmt->type()) {
        case Stmt::Type::Return:
            return static_cast<const ReturnStmt*>(stmt);
        case Stmt::Type::Block: {
            const auto& statements = static_cast<const BlockStmt*>(stmt)->statements();

            if (statements) {
                for (const auto& s : *statements) {
                    if (const auto* found = firstReturn(s.get())) {
                        return found;
                    }
                }
            }

            return nullptr;
        }
        case Stmt::Type::If: {
            const auto* ifStmt = static_cast<const IfStmt*>(stmt);

            for (const auto& branch : *ifStmt->ifBranches()) {
                if (const auto* found = firstReturn(branch.second.get())) {
                    return found;
                }
            }

            return firstReturn(ifStmt->elseBranch().get());
        }
        case Stmt::Type::While: {
            const auto* loop = static_cast<const WhileStmt*>(stmt);

            if (const auto* found = firstReturn(loop->body().get())) {
                return found;
            }

            return firstReturn(loop->elseBranch().get());
        }
        case Stmt::Type::For: {
            const auto* loop = static_cast<const ForStmt*>(stmt);

            if (const auto* found = firstReturn(loop->body().get())) {
                return found;
            }

            return firstReturn(loop->elseBranch().get());
        }
        case Stmt::Type::Try: {
            const auto* tryStmt = static_cast<const TryStmt*>(stmt);

            for (const Stmt* part : {tryStmt->body().get(), tryStmt->catchBody().get(), tryStmt->finallyBody().get()}) {
                if (const auto* found = firstReturn(part)) {
                    return found;
                }
            }

            return nullptr;
        }
        case Stmt::Type::Match:
            // T32a.
            for (const auto& arm : static_cast<const MatchStmt*>(stmt)->arms()) {
                if (const auto* found = firstReturn(arm.body.get())) {
                    return found;
                }
            }

            return nullptr;
        default:
            return nullptr;
    }
}

// T34: the visibility written (a token `public`, `protected`, `private`), or the default one.
Function::Visibility visibilityOf(const std::shared_ptr<Token>& written, Function::Visibility otherwise)
{
    if (!written) {
        return otherwise;
    }

    switch (written->type()) {
        case Token::TokenType::PUBLIC:
            return Function::Visibility::Public;
        case Token::TokenType::PROTECTED:
            return Function::Visibility::Protected;
        default:
            return Function::Visibility::Private;
    }
}

// A field that must be assigned by `init`: of a type without default value, and without a value.
bool isRequired(const ClassInfo::Field& field)
{
    // T35: a type parameter has no default value either.
    return !field.initializer && field.type &&
           (field.type->isFunction() || field.type->isClass() || field.type->isTypeParameter());
}

} // namespace

void Compiler::addDefaultsMethod(ClassInfo& klass,
                                 FunDeclarationStmt& method,
                                 const FunDeclarationStmt& written,
                                 std::vector<std::shared_ptr<FunDeclarationStmt>>& functions)
{
    // T63: `fun $m(this, a : int, b : int = 2) : R { return this.m(a, b); }`: called (directly) by the calls of `m` that
    // leave out some arguments, it computes their default values and calls `m` through the table of the class, so that
    // the overrides of `m` get them too. Its nodes have empty spans: the semantic model does not see them (only the
    // default values, which are the nodes of the method; its parameters have the tokens of the method).
    const auto& methodName = method.name();
    const Span at{methodName->span().start, methodName->span().start, methodName->span().fileId};
    const auto token = [&](const RawString& text) {
        return nameToken(text, at, methodName->line(), methodName->column());
    };
    auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>(*method.parameters());
    parameters->front().first = token("this");
    auto arguments = std::make_shared<CallExpr::ArgumentsType>();

    for (std::size_t i = 1; i < parameters->size(); ++i) {
        auto argument = std::make_shared<VariableExpr>(token(nameOf((*parameters)[i].first)));
        argument->setSpan(at);
        arguments->push_back(argument);
    }

    auto self = std::make_shared<VariableExpr>(token("this"));
    self->setSpan(at);
    auto callee = std::make_shared<GetExpr>(self, token(nameOf(methodName)));
    callee->setSpan(at);
    auto paren = std::make_shared<Token>(
        Token::TokenType::RIGHT_PAREN, methodName->line(), methodName->column(), at.start, Variant(RawString(")")), at);
    auto call = std::make_shared<CallExpr>(callee, paren, arguments);
    call->setSpan(at);
    std::shared_ptr<Stmt> statement;

    if (written.returnType().kind() == VariableType::None && !written.returnType().isUnresolved()) {
        statement = std::make_shared<ExpressionStmt>(call);
    }
    else {
        statement = std::make_shared<ReturnStmt>(call, token("return"));
    }

    statement->setSpan(at);
    auto body =
        std::make_shared<BlockStmt>(std::make_shared<std::vector<std::shared_ptr<Stmt>>>(1, statement), token("}"));
    body->setSpan(at);
    auto stub =
        std::make_shared<FunDeclarationStmt>(token("$" + nameOf(methodName)), parameters, written.returnType(), body);
    stub->setDefaults(method.defaults());
    stub->setIsDefaultsMethod();
    stub->setMethodOf(klass.id, false);
    stub->setTypeParameters(written.typeParameters());
    stub->setSignatureSpans(method.signatureSpan().value_or(at), std::nullopt);
    stub->setSpan(at);
    const auto flags = klass.methodFlags.at(nameOf(methodName));
    klass.methodFlags[nameOf(stub->name())] = ClassInfo::MethodFlags{flags.visibility, false, false};
    klass.methods[nameOf(stub->name())] = stub.get();
    method.setDefaultsMethod(stub.get());
    m_generatedMethods.push_back(stub);
    functions.push_back(stub);
}

void Compiler::flattenClass(const std::shared_ptr<Stmt>& stmt,
                            const std::shared_ptr<Environment>& scope,
                            std::vector<std::shared_ptr<Stmt>>& flat,
                            std::vector<std::shared_ptr<Environment>>& scopes)
{
    const auto& classStmt = static_cast<const ClassStmt&>(*stmt);
    const auto& name = classStmt.name();
    // T28: the classes of a library start with its name (`%geo::Point`), so that they differ from the classes of the
    // programs that import it. The name in the messages: without the prefix of a module (`$1::`) or of the library.
    const auto local = scope->prefix() + nameOf(name);
    const auto id = m_libraryName.empty() ? local : "%" + m_libraryName + "::" + local;
    const auto shown = Type::shownClassName(local);

    const auto definition = scope->define(Symbol::Kind::Class, name, std::nullopt, 0);

    if (!definition.symbol) {
        // Its members are not compiled: they would refer to the other class.
        report(semantic::redefinition(name, *definition.previous));
        return;
    }

    definition.symbol->classId = id;
    definition.symbol->exported = stmt->isExported();
    definition.symbol->declarationStart = semantic::declarationStart(*stmt);
    definition.symbol->used = true;

    auto& klass = m_classes[id];
    klass.objectSymbol = classStmt.abstractKeyword() ? nullptr : definition.symbol;
    klass.id = id;
    // T35: a generic class has its type parameters as type arguments (the type of `this`, `Box<T>`).
    klass.typeParameters = makeTypeParameters(classStmt.typeParameters());
    klass.generics->typeParameters = klass.typeParameters;
    klass.type = Type::classType(id, shown, klass.ancestors, klass.constraints, klass.generics)
                     .withTypeArguments(klass.typeParameters);
    klass.declaration = &classStmt;
    klass.isAbstract = classStmt.abstractKeyword() != nullptr;
    klass.isComponent = classStmt.isComponent();
    // The members live in the scope of the script, with the name of the class as prefix (like a namespace).
    klass.scope = std::make_shared<Environment>(scope, id + "::", m_env.get());
    m_namespaceScopes.push_back(klass.scope);

    // T35: the type parameters are types of the scope of the members (the types of the fields and of the methods see
    // them; the bodies of the methods through findTypeName()). classId marks them as the ones of a class.
    for (std::size_t i = 0; i < klass.typeParameters.size(); ++i) {
        const auto parameter = klass.scope->define(
            Symbol::Kind::TypeParameter, classStmt.typeParameters()[i].name, klass.typeParameters[i], 0);
        if (parameter.symbol) {
            parameter.symbol->used = true;
            parameter.symbol->classId = id;
        }
        else {
            report(semantic::redefinition(classStmt.typeParameters()[i].name, *parameter.previous));
        }
    }

    // T61: `Point::origin` reads its static members.
    definition.symbol->namespaceEnv = klass.scope;

    if (m_recorder) {
        m_recorder->scope(klass.scope, SemanticRecorder::ScopeKind::Class, std::nullopt);
    }

    // T61: the static members, declared by their statements in the scope of the members (like the members of a
    // namespace) after the class: their values are computed there, in the order of the declarations.
    std::vector<std::shared_ptr<Stmt>> staticVariables;

    for (const auto& field : classStmt.fields()) {
        if (!field.isStatic()) {
            continue;
        }

        field.declaration->setExported(stmt->isExported());
        m_staticMembers[field.name.get()] =
            StaticMember{id, visibilityOf(field.visibility, Function::Visibility::Private)};
        staticVariables.push_back(field.declaration);
    }

    for (const auto& field : classStmt.fields()) {
        if (field.isStatic()) {
            continue;
        }

        const auto fieldDefinition = klass.scope->define(Symbol::Kind::Field, field.name, std::nullopt, 0);

        if (!fieldDefinition.symbol) {
            report(semantic::redefinition(field.name, *fieldDefinition.previous));
            continue;
        }

        fieldDefinition.symbol->used = true;
        // T32c: assigned (unlike the fields of the variants of an enum with data), for the semantic model. T61: not a
        // `const` field.
        fieldDefinition.symbol->isMutable = field.constKeyword == nullptr;
        const auto component = field.component;
        klass.fields.push_back(ClassInfo::Field{nameOf(field.name),
                                                field.type,
                                                field.name,
                                                field.typeSpan,
                                                field.initializer,
                                                id,
                                                visibilityOf(field.visibility,
                                                             component == Function::ComponentField::Property ||
                                                                     component == Function::ComponentField::Signal ||
                                                                     component == Function::ComponentField::Container
                                                                 ? Function::Visibility::Public
                                                                 : Function::Visibility::Private),
                                                field.constKeyword != nullptr ||
                                                    component == Function::ComponentField::Signal ||
                                                    Function::isTreeObject(component),
                                                component,
                                                {},
                                                false});
        for (const auto& parameter : field.signalParameters) {
            klass.fields.back().signalParameters.push_back(nameOf(parameter));
        }

        klass.fields.back().isInput = field.isInput;
    }

    // `this.field = value;` for the fields with a value or a default value, at the beginning of `init`.
    const auto thisAt = [](const Token& token) {
        return std::make_shared<VariableExpr>(nameToken("this", token.span(), token.line(), token.column()));
    };
    std::vector<std::shared_ptr<Stmt>> prologue;

    for (const auto& field : classStmt.fields()) {
        if (field.isStatic()) {
            continue;
        }

        // U18: the object of a property or of a signal of a component; the objects of its tree are made by its `init`.
        if (field.component != Function::ComponentField::None) {
            if (Function::isTreeObject(field.component) || !klass.fieldIndex(nameOf(field.name))) {
                continue;
            }

            auto step = std::make_shared<ComponentExpr>(field.component == Function::ComponentField::Property
                                                            ? ComponentExpr::Operation::Property
                                                            : ComponentExpr::Operation::Signal,
                                                        field.name,
                                                        thisAt(*field.name));
            step->path = {field.name};
            step->value = field.initializer;
            step->setSpan(field.name->span());
            auto statement = std::make_shared<ExpressionStmt>(step);
            statement->setSpan(field.name->span());
            prologue.push_back(statement);
            continue;
        }

        auto value = field.initializer ? field.initializer : defaultValue(field.type, *field.name);

        if (!value || !klass.fieldIndex(nameOf(field.name))) {
            continue;
        }

        auto set = std::make_shared<SetExpr>(thisAt(*field.name), field.name, value);
        set->setSpan(field.name->span());
        klass.fieldValues.insert(set.get());
        auto assignment = std::make_shared<ExpressionStmt>(set);
        assignment->setSpan(field.name->span());
        prologue.push_back(assignment);
    }

    klass.prologueSize = prologue.size();

    // The functions of the methods: `this` first; `init` returns the instance.
    std::vector<std::shared_ptr<FunDeclarationStmt>> functions;
    const auto addMethod = [&](const std::shared_ptr<Token>& methodName,
                               const FunDeclarationStmt::ParametersListPtrType& parameters,
                               const Type& returnType,
                               const std::shared_ptr<Stmt>& body,
                               const Span& signature,
                               const std::optional<Span>& returnTypeSpan,
                               const std::vector<std::shared_ptr<Token>>& typeNames,
                               const std::vector<std::shared_ptr<Expr>>& defaults) {
        const bool isInit = nameOf(methodName) == "init";
        auto withThis = std::make_shared<FunDeclarationStmt::ParametersListType>();
        withThis->emplace_back(nameToken("this", methodName->span(), methodName->line(), methodName->column()),
                               klass.type);
        if (parameters) {
            withThis->insert(withThis->end(), parameters->begin(), parameters->end());
        }

        auto function =
            std::make_shared<FunDeclarationStmt>(methodName, withThis, isInit ? klass.type : returnType, body);
        if (const auto written = std::find_if(classStmt.methods().begin(),
                                              classStmt.methods().end(),
                                              [&](const auto& m) { return m->name() == methodName; });
            written != classStmt.methods().end()) {
            function->setModifiers((*written)->modifiers());

            // T43.
            if ((*written)->isGenerator()) {
                function->setGenerator();
            }
        }

        function->setSignatureSpans(signature, returnTypeSpan);
        function->setMethodOf(id, isInit);
        function->setSpan(signature);
        function->setTypeNames(typeNames);

        // T63: `this` has none.
        if (!defaults.empty()) {
            std::vector<std::shared_ptr<Expr>> withThisDefaults{nullptr};
            withThisDefaults.insert(withThisDefaults.end(), defaults.begin(), defaults.end());
            function->setDefaults(std::move(withThisDefaults));
        }

        if (!klass.methods.try_emplace(nameOf(methodName), function.get()).second) {
            // A second declaration of the name: reported by the definition of its function, not in the class.
            m_generatedMethods.push_back(function);
            functions.push_back(function);
            return;
        }

        m_generatedMethods.push_back(function);

        // T34: an abstract method has no function (only its type, resolved with the class).
        if (function->isAbstract()) {
            return;
        }

        functions.push_back(function);
    };

    for (const auto& method : classStmt.methods()) {
        // T61b: the methods and the static functions are public by default: `public` says nothing more.
        if (const auto& visibility = method->modifiers().visibility;
            visibility && visibility->type() == Token::TokenType::PUBLIC) {
            const std::string what = method->modifiers().staticKeyword  ? "static function"
                                     : nameOf(method->name()) == "init" ? "constructor"
                                                                        : "method";
            auto diagnostic = Diagnostic::warning("W0011", "`public` is redundant on a " + what);
            diagnostic.primary = Label::at(visibility->span(), "the " + what + "s are public by default");
            diagnostic.help.push_back("remove `public`");
            diagnostic.fixes.push_back(semantic::removeWord(*visibility, "public", Fix::Safety::Safe));
            report(std::move(diagnostic));
        }

        // T61: a static function is a function of the scope of the members, without `this`.
        if (method->modifiers().staticKeyword) {
            method->setStaticOf(id);
            method->setExported(stmt->isExported());
            m_staticMembers[method->name().get()] =
                StaticMember{id, visibilityOf(method->modifiers().visibility, Function::Visibility::Public)};
            functions.push_back(method);
            continue;
        }

        const bool isInit = nameOf(method->name()) == "init";
        const auto signature = method->signatureSpan().value_or(method->name()->span());
        // T34d: the second and next overloads of an operator method have a hidden name (`add#2`); checkContracts()
        // reports them when the class does not implement the operator.
        auto methodName = method->name();

        if (operatorContractOfMethod(nameOf(methodName)) && klass.methods.contains(nameOf(methodName))) {
            RawString hidden;

            for (int k = 2; hidden.empty() || klass.methods.contains(hidden); ++k) {
                hidden = nameOf(methodName) + "#" + std::to_string(k);
            }

            methodName = nameToken(hidden, methodName->span(), methodName->line(), methodName->column());
        }

        // T61b: public by default (T34: they were private, like the fields).
        klass.methodFlags.try_emplace(
            nameOf(methodName),
            ClassInfo::MethodFlags{visibilityOf(method->modifiers().visibility, Function::Visibility::Public),
                                   method->isAbstract(),
                                   method->isOverride()});
        if (!isInit) {
            const auto before = m_generatedMethods.size();

            // T63: an override has the default values of the method it overrides.
            if (method->isOverride() && method->hasDefaults()) {
                for (const auto& value : method->defaults()) {
                    if (!value) {
                        continue;
                    }

                    auto diagnostic = Diagnostic::error("E0337", "an override cannot declare default values");
                    diagnostic.primary = Label::at(value->span(), "a default value");
                    diagnostic.notes.push_back("an override has the default values of the method it overrides");
                    diagnostic.help.push_back("remove the default value: the calls use the one of the base class");
                    report(std::move(diagnostic));
                }
            }

            addMethod(methodName,
                      method->parameters(),
                      method->returnType(),
                      method->body(),
                      signature,
                      method->returnTypeSpan(),
                      method->typeNames(),
                      method->isOverride() ? std::vector<std::shared_ptr<Expr>>{} : method->defaults());
            // T33: reported by declareTypeParameters() (E0229).
            m_generatedMethods[before]->setTypeParameters(method->typeParameters());
            m_generatedMethods[before]->setModifiers(method->modifiers());

            if (!method->isOverride() && method->hasDefaults() &&
                klass.methods.at(nameOf(methodName)) == m_generatedMethods[before].get()) {
                addDefaultsMethod(klass, *m_generatedMethods[before], *method, functions);
            }

            continue;
        }

        if (method->returnTypeSpan()) {
            auto diagnostic = Diagnostic::error("E0403", "`init` cannot declare a return type");
            diagnostic.primary = Label::at(*method->returnTypeSpan(), "the constructor returns the instance");
            diagnostic.help.push_back("remove the return type: `fun init(...) { ... }`");
            report(std::move(diagnostic));
        }

        if (!klass.userInit) {
            klass.userInit = method.get();
        }

        // The assignments of the fields, then the body written in the class.
        auto statements = std::make_shared<std::vector<std::shared_ptr<Stmt>>>(prologue);
        std::shared_ptr<Token> closingBrace = classStmt.closingBrace();

        if (method->body() && method->body()->type() == Stmt::Type::Block) {
            const auto& block = static_cast<const BlockStmt&>(*method->body());

            if (block.statements()) {
                statements->insert(statements->end(), block.statements()->begin(), block.statements()->end());
            }

            closingBrace = block.closingBrace();
        }

        auto body = std::make_shared<BlockStmt>(statements, closingBrace);
        body->setSpan(method->body() ? method->body()->span() : name->span());
        const auto before = m_generatedMethods.size();
        addMethod(method->name(),
                  method->parameters(),
                  Type(),
                  body,
                  signature,
                  std::nullopt,
                  method->typeNames(),
                  method->defaults());
        m_generatedMethods[before]->setTypeParameters(method->typeParameters());
    }

    if (!klass.methods.contains("init")) {
        klass.methodFlags.try_emplace("init", ClassInfo::MethodFlags{Function::Visibility::Public, false, false});
        // The generated constructor: only the assignments of the fields.
        auto body = std::make_shared<BlockStmt>(std::make_shared<std::vector<std::shared_ptr<Stmt>>>(prologue),
                                                classStmt.closingBrace());
        body->setSpan(name->span());
        addMethod(nameToken("init", name->span(), name->line(), name->column()),
                  nullptr,
                  Type(),
                  body,
                  name->span(),
                  std::nullopt,
                  {},
                  {});
    }

    declareContracts(klass, classStmt, addMethod, functions);

    // T61: the assignments of the `const` fields without a value in `init`.
    if (klass.userInit && klass.userInit->body() && klass.userInit->body()->type() == Stmt::Type::Block) {
        const auto& statements = static_cast<const BlockStmt&>(*klass.userInit->body()).statements();

        for (const auto& statement : statements ? *statements : std::vector<std::shared_ptr<Stmt>>{}) {
            if (!statement) {
                continue;
            }

            const auto* set =
                statement->type() == Stmt::Type::Expression
                    ? dynamic_cast<const SetExpr*>(static_cast<const ExpressionStmt&>(*statement).expr().get())
                    : nullptr;
            const auto* object = set ? dynamic_cast<const VariableExpr*>(set->object().get()) : nullptr;

            if (set && !set->isCompound() && object && nameOf(object->name()) == "this") {
                const auto index = klass.fieldIndex(nameOf(set->name()));

                if (index && klass.fields[*index].isConst && !klass.fields[*index].initializer) {
                    klass.constAssignments.try_emplace(nameOf(set->name()), set);
                }
            }

            if (firstReturn(statement.get())) {
                break;
            }
        }
    }

    flat.push_back(stmt);
    scopes.push_back(scope);

    for (const auto& variable : staticVariables) {
        flat.push_back(variable);
        scopes.push_back(klass.scope);
    }

    for (const auto& function : functions) {
        flat.push_back(function);
        scopes.push_back(klass.scope);
    }
}

Variant Compiler::visit(const ClassStmt& stmt)
{
    // The class itself emits no code: its methods are functions of the block (declared by flattenClass()).
    const auto* symbol = m_env->findLocal(stmt.name());

    if (symbol && symbol->kind == Symbol::Kind::Class && symbol->declToken == stmt.name()) {
        checkFieldInitialization(stmt, m_classes.at(symbol->classId));
    }

    return Variant();
}

void Compiler::checkFieldInitialization(const ClassStmt& stmt, const ClassInfo& klass)
{
    // The values of the fields run before the body of `init`, when the other fields may not be assigned yet.
    for (const auto& field : stmt.fields()) {
        // U18: a property of a component can be bound to the others.
        if (field.isStatic() || field.component != Function::ComponentField::None) {
            continue;
        }

        if (const auto* token = firstThis(field.initializer.get())) {
            auto diagnostic = Diagnostic::error("E0220", "`this` cannot be used in the value of a field");
            diagnostic.primary = Label::at(token->span(), "the instance is not ready yet");
            diagnostic.help.push_back(
                klass.isComponent ? "make it a property, which follows what its value reads: `property " +
                                        nameOf(field.name) + " = ...;`"
                                  : "assign the field in `init` instead: `this." + nameOf(field.name) + " = ...;`");
            report(std::move(diagnostic));
        }
    }

    // T61: a `const` field without a value is assigned by `init`.
    for (const auto& field : klass.fields) {
        if (field.owner != klass.id || !field.isConst || field.initializer ||
            field.component != Function::ComponentField::None || klass.constAssignments.contains(field.name)) {
            continue;
        }

        auto diagnostic = Diagnostic::error("E0219", "the constant field " + quoted(field.name) + " is not assigned");
        diagnostic.primary = Label::at(field.token->span(), "no value");

        if (klass.userInit) {
            diagnostic.secondary.push_back(Label::at(klass.userInit->name()->span(), "`init` does not assign it"));
        }

        diagnostic.notes.push_back(
            "a `const` field gets its value once: in its declaration, or by an assignment at "
            "the top level of `init`, before any `return`");
        diagnostic.help.push_back(klass.userInit ? "assign it in `init`: `this." + field.name + " = ...;`"
                                                 : "give it a value, or assign it in `init`: `fun init(...) { this." +
                                                       field.name + " = ...; }`");
        report(std::move(diagnostic));
    }

    std::set<RawString> missing;

    for (const auto& field : klass.fields) {
        // T34: the fields of the base classes are assigned by their constructors.
        // T61: a `const` field not assigned is reported above.
        if (field.owner == klass.id && field.component == Function::ComponentField::None && isRequired(field) &&
            !(field.isConst && !klass.constAssignments.contains(field.name))) {
            missing.insert(field.name);
        }
    }

    if (missing.empty()) {
        return;
    }

    const auto reportMissing = [&](const std::optional<Label>& where) {
        for (const auto& field : klass.fields) {
            if (field.owner != klass.id || !missing.contains(field.name)) {
                continue;
            }

            auto diagnostic = Diagnostic::error(
                "E0219", "the field " + quoted(field.name) + " of type " + quoted(*field.type) + " is not initialized");
            diagnostic.primary = Label::at(field.token->span(), "no value and no default value");

            if (where) {
                diagnostic.secondary.push_back(*where);
            }

            diagnostic.help.push_back(klass.isComponent ? "give it a value (a component has no `init`), or let it be "
                                                          "`none`: `" +
                                                              field.type->toString() + "?`"
                                      : klass.userInit
                                          ? "assign it at the beginning of `init`: `this." + field.name + " = ...;`"
                                          : "give it a value, or assign it in `init`: `fun init(...) { this." +
                                                field.name + " = ...; }`");
            diagnostic.notes.push_back(
                "the fields of class and function types and of type parameters have no default value: `init` assigns "
                "them before any other use of `this`");
            report(std::move(diagnostic));
        }
    };

    if (klass.isComponent || !klass.userInit || !klass.userInit->body() ||
        klass.userInit->body()->type() != Stmt::Type::Block) {
        reportMissing(std::nullopt);
        return;
    }

    // Conservative: only the assignments at the top level of the body count, before any other use of `this` and
    // any `return`.
    const auto& statements = static_cast<const BlockStmt&>(*klass.userInit->body()).statements();

    for (const auto& statement : statements ? *statements : std::vector<std::shared_ptr<Stmt>>{}) {
        if (!statement || missing.empty()) {
            break;
        }

        if (const auto field = assignedField(*statement); !field.empty()) {
            missing.erase(field);
            continue;
        }

        if (const auto* token = firstThis(statement.get())) {
            auto diagnostic = Diagnostic::error(
                "E0220", "`this` is used before the field " + quoted(*missing.begin()) + " is assigned");
            diagnostic.primary = Label::at(token->span(), "used here");
            const auto& field = klass.fields[*klass.fieldIndex(*missing.begin())];
            diagnostic.secondary.push_back(Label::at(field.token->span(), "it has no default value"));
            diagnostic.help.push_back(
                "assign the fields of class and function types and of type parameters at the beginning of `init`");
            report(std::move(diagnostic));
            return;
        }

        if (const auto* ret = firstReturn(statement.get())) {
            reportMissing(Label::at(ret->keyword() ? ret->keyword()->span() : statement->span(),
                                    "`init` can end here without assigning it"));
            return;
        }
    }

    if (!missing.empty()) {
        reportMissing(Label::at(klass.userInit->name()->span(), "`init` does not assign it"));
    }
}
