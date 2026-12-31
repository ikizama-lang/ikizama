// Compiler: the types written in the source: the names resolved, the aliases (T30), the unions (T32), the type parameters
// (T33).
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/exprutils.h>
#include "classsupport.h"

#include <ikizama/core/common/enums.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using exprutils::defaultValue;
using semantic::nameOf;
using semantic::quoted;

Type Compiler::classWithArguments(const ClassInfo& klass,
                                  const Type& written,
                                  const std::shared_ptr<Environment>& scope,
                                  const Span& span)
{
    std::vector<Type> arguments;

    for (const auto& argument : written.typeArguments()) {
        auto resolved = resolveType(argument, scope, span);

        if (resolved.isUnresolved()) {
            return written; // reported
        }

        checkMapKeys(resolved, span);
        checkUnion(resolved, span);
        arguments.push_back(std::move(resolved));
    }

    const auto& parameters = klass.typeParameters;

    if (arguments.size() != parameters.size()) {
        const auto count = [](std::size_t n) {
            return std::to_string(n) + (n == 1 ? " type argument" : " type arguments");
        };
        const auto name = quoted(klass.type.className());
        auto diagnostic = parameters.empty()
                              ? Diagnostic::error("E0325", "the class " + name + " takes no type arguments")
                              : Diagnostic::error("E0325",
                                                  "the class " + name + " takes " + count(parameters.size()) + " but " +
                                                      count(arguments.size()) +
                                                      (arguments.size() == 1 ? " was" : " were") + " supplied");
        diagnostic.primary =
            Label::at(span, parameters.empty() ? "not a generic class" : "expected " + count(parameters.size()));
        if (klass.declaration) {
            diagnostic.secondary.push_back(Label::at(klass.declaration->name()->span(), "declared here"));
        }

        if (arguments.empty()) {
            std::string names;

            for (const auto& parameter : parameters) {
                names += (names.empty() ? "" : ", ") + parameter.className();
            }

            diagnostic.notes.push_back("the class is declared `" + klass.type.className() + "<" + names + ">`");
            diagnostic.help.push_back("write the types after the name of the class: `" + klass.type.className() +
                                      "<...>`");
        }

        report(std::move(diagnostic));
        return written;
    }

    if (arguments.empty()) {
        return klass.type;
    }

    auto result = klass.type.withTypeArguments(std::move(arguments));

    // The constraints of the classes are known only after resolveConstraints().
    if (m_deferTypeArgumentChecks) {
        m_pendingTypeArguments.push_back(PendingTypeArguments{result, span});
    }
    else {
        checkTypeArguments(result, span);
    }

    return result;
}

Type Compiler::enumWithArguments(const EnumInfo& info,
                                 const Type& written,
                                 const std::shared_ptr<Environment>& scope,
                                 const Span& span)
{
    std::vector<Type> arguments;

    for (const auto& argument : written.typeArguments()) {
        auto resolved = resolveType(argument, scope, span);

        if (resolved.isUnresolved()) {
            return written; // reported
        }

        checkMapKeys(resolved, span);
        checkUnion(resolved, span);
        arguments.push_back(std::move(resolved));
    }

    const auto& parameters = info.typeParameters;

    if (arguments.size() != parameters.size()) {
        const auto count = [](std::size_t n) {
            return std::to_string(n) + (n == 1 ? " type argument" : " type arguments");
        };
        const auto name = quoted(info.type.className());
        auto diagnostic =
            Diagnostic::error("E0325",
                              "the enum " + name + " takes " + count(parameters.size()) + " but " +
                                  count(arguments.size()) + (arguments.size() == 1 ? " was" : " were") + " supplied");
        diagnostic.primary = Label::at(span, "expected " + count(parameters.size()));

        if (info.declaration) {
            diagnostic.secondary.push_back(Label::at(info.declaration->name()->span(), "declared here"));
        }

        if (arguments.empty()) {
            diagnostic.help.push_back("write the types after the name of the enum: `" + info.type.className() +
                                      "<...>`");
        }

        report(std::move(diagnostic));
        return written;
    }

    auto result = info.type.withTypeArguments(std::move(arguments));
    checkTypeArguments(result, span);
    return result;
}

void Compiler::checkTypeArguments(const Type& type, const Span& span)
{
    // A generic class, or (T35) a generic enum.
    const auto it = m_classes.find(type.classId());
    const auto enumInfo = type.isSum() ? m_enums.find(type.classId()) : m_enums.end();

    if ((it == m_classes.end() || type.isSum()) && enumInfo == m_enums.end()) {
        return;
    }

    const auto& parameters = type.isSum() ? enumInfo->second.typeParameters : it->second.typeParameters;
    const auto* declaredParameters =
        type.isSum() ? (enumInfo->second.declaration ? &enumInfo->second.declaration->typeParameters() : nullptr)
        : it->second.declaration ? &it->second.declaration->typeParameters()
                                 : nullptr;
    const auto shownName = type.isSum() ? enumInfo->second.type.className() : it->second.type.className();
    const auto& arguments = type.typeArguments();

    for (std::size_t i = 0; i < parameters.size() && i < arguments.size(); ++i) {
        const auto all = parameters[i].constraints().list();
        const auto missing = std::find_if(
            all.begin(), all.end(), [&](TypeConstraint constraint) { return !satisfies(arguments[i], constraint); });
        if (missing == all.end()) {
            continue;
        }

        const auto constraint = typeConstraintName(*missing);
        const auto name = quoted(shownName);
        auto diagnostic =
            Diagnostic::error("E0324",
                              quoted(arguments[i]) + " is not " + constraint + ": it cannot be the type parameter " +
                                  quoted(parameters[i].className()) + " of " + name);
        diagnostic.primary =
            Label::at(span, quoted(parameters[i].className()) + " is " + quoted(arguments[i]) + " here");
        if (declaredParameters && i < declaredParameters->size()) {
            diagnostic.secondary.push_back(
                Label::at((*declaredParameters)[i].name->span(),
                          quoted(parameters[i].className() + " : " + typeConstraintsName(parameters[i].constraints())) +
                              " declared here"));
        }

        report(std::move(diagnostic));
    }
}

Type Compiler::resolveType(const Type& type, const std::shared_ptr<Environment>& scope, const Span& span)
{
    if (!type.isUnresolved()) {
        return type;
    }

    if (type.isFunction()) {
        std::vector<Type> parameters;

        for (const auto& parameter : type.parameters()) {
            parameters.push_back(resolveType(parameter, scope, span));
        }

        return Type::function(std::move(parameters), resolveType(type.returnType(), scope, span));
    }

    if (type.hasElements() || type.isGenerator()) {
        // T35a: a list; T35: a set, a deque, a heap; T43: a generator.
        return Type::sequence(type.kind(), resolveType(type.element(), scope, span));
    }

    if (type.kind() == VariableType::Map) {
        return Type::map(resolveType(type.key(), scope, span), resolveType(type.value(), scope, span));
    }

    if (type.isTuple()) {
        // T62.
        std::vector<Type> elements;

        for (const auto& element : type.elements()) {
            elements.push_back(resolveType(element, scope, span));
        }

        return Type::tuple(std::move(elements));
    }

    if (type.isUnion()) {
        // T32: normalized again (two aliases of one type are one member).
        std::vector<Type> members;

        for (const auto& member : type.members()) {
            members.push_back(resolveType(member, scope, span));
        }

        return Type::unionOf(std::move(members));
    }

    const auto& name = type.className();
    // T35: type arguments for a type that takes none.
    const auto noTypeArguments = [&](const Type& resolved) {
        if (type.typeArguments().empty()) {
            return resolved;
        }

        auto diagnostic = Diagnostic::error("E0325", quoted(name) + " takes no type arguments");
        diagnostic.primary = Label::at(span, "not a generic class");
        report(std::move(diagnostic));
        return type;
    };

    // T33: the type parameters of the enclosing generic functions, the innermost first.
    if (name.find("::") == RawString::npos) {
        for (auto it = m_genericFunctions.rbegin(); it != m_genericFunctions.rend(); ++it) {
            for (const auto& parameter : (*it)->typeParameterTypes()) {
                if (parameter.className() == name) {
                    return noTypeArguments(parameter);
                }
            }
        }
    }

    // T30: the aliases of the enclosing blocks, the innermost first.
    if (name.find("::") == RawString::npos) {
        for (auto it = m_blockAliases.rbegin(); it != m_blockAliases.rend(); ++it) {
            if (const auto alias = it->find(name); alias != it->end()) {
                const auto aliased = resolveAlias(*alias->second, span);
                return aliased ? aliased->withAlias(name) : type;
            }
        }
    }

    const auto* symbol = findTypeName(scope, name);
    // T35b: `Option<int>::Some`, a variant of a generic enum after its type arguments.
    const auto& variantName = type.writtenVariant();

    if (!variantName.empty() &&
        !(symbol && symbol->kind == Symbol::Kind::Enum && !m_enums.at(symbol->enumId).typeParameters.empty() &&
          m_enums.at(symbol->enumId).layout && m_enums.at(symbol->enumId).layout->variantIndex(variantName))) {
        auto diagnostic = Diagnostic::error("E0222", quoted(type.toString()) + " is not a type");
        diagnostic.primary = Label::at(span, "not a variant of a generic enum");
        diagnostic.notes.push_back(
            "the variants of a generic enum are written after its type arguments: "
            "`Option<int>::Some`");
        report(std::move(diagnostic));
        return type;
    }

    if (symbol && symbol->kind == Symbol::Kind::Class) {
        // T35: with its type arguments.
        return classWithArguments(m_classes.at(symbol->classId), type, scope, span);
    }

    if (symbol && symbol->kind == Symbol::Kind::Enum) {
        // T35: a generic enum with its type arguments.
        const auto& info = m_enums.at(symbol->enumId);

        if (!variantName.empty()) {
            const auto resolved = enumWithArguments(info, type, scope, span);
            return resolved.isUnresolved() ? resolved : resolved.variantType(variantName);
        }

        return info.typeParameters.empty() ? noTypeArguments(info.type) : enumWithArguments(info, type, scope, span);
    }

    // T64: a variant of an enum with data (`Shape::Circle`). T35: of a generic enum, with its type parameters as type
    // arguments: `x is Option::Some` takes the ones of x.
    if (symbol && symbol->kind == Symbol::Kind::Variant) {
        const auto& info = m_enums.at(symbol->enumId);
        return noTypeArguments(info.type.variantType(info.layout->variants[symbol->variantIndex].name));
    }

    if (symbol && symbol->kind == Symbol::Kind::TypeAlias && symbol->typeAlias) {
        const auto aliased = resolveAlias(*symbol->typeAlias, span);
        return aliased ? noTypeArguments(aliased->withAlias(name)) : type;
    }

    if (symbol && symbol->kind == Symbol::Kind::TypeParameter && symbol->type) {
        // T35: a type parameter of a class, in one of its static members (which belong to no instance).
        if (!symbol->classId.empty() && m_staticMemberTypes) {
            const auto& klass = m_classes.at(symbol->classId);
            auto diagnostic = Diagnostic::error(
                "E0347", "a static member cannot use the type parameter " + quoted(name) + " of its class");
            diagnostic.primary = Label::at(span, "a type parameter of " + quoted(klass.type.className()));
            diagnostic.secondary.push_back(Label::at(symbol->declToken->span(), "declared here"));
            diagnostic.notes.push_back("the static members belong to the class, not to its instances: `" +
                                       klass.type.className() + "<int>` and `" + klass.type.className() +
                                       "<string>` share them");
            diagnostic.help.push_back("give the static function type parameters of its own: `static fun f<" + name +
                                      ">(...)`");
            report(std::move(diagnostic));
            return type;
        }

        return noTypeArguments(*symbol->type);
    }

    const auto token = nameToken(name, span, 0, 0);

    if (!symbol) {
        std::vector<std::string> classes;

        for (const auto& [id, klass] : m_classes) {
            classes.push_back(klass.type.className());
        }

        for (const auto& [alias, info] : m_aliases) {
            classes.push_back(nameOf(alias->name()));
        }

        for (const auto& [id, info] : m_enums) {
            classes.push_back(info.type.className());
        }

        auto diagnostic = Diagnostic::error("E0200", "undefined type " + quoted(name));
        diagnostic.primary = Label::at(span, "not found in this scope");

        // T84: the name of another language.
        if (const auto known = foreign::type(name)) {
            foreign::explain(diagnostic, name, *known, span);
            report(std::move(diagnostic));
            return type;
        }

        semantic::suggestName(diagnostic, name, classes);

        diagnostic.notes.push_back(
            "the types are `none`, `bool`, `int`, `real`, `string`, function types, `list`, `map`, classes, enums "
            "and the aliases declared with `typename`");
        report(std::move(diagnostic));
    }
    else {
        auto diagnostic = Diagnostic::error("E0222", quoted(name) + " is not a type");
        diagnostic.primary = Label::at(span, "not a class, an enum, a variant or a type alias");

        if (symbol->declToken) {
            diagnostic.secondary.push_back(Label::at(symbol->declToken->span(), quoted(name) + " is declared here"));
        }

        report(std::move(diagnostic));
    }

    return type;
}

const Symbol* Compiler::findTypeName(const std::shared_ptr<Environment>& scope, const RawString& name) const
{
    // T35: in a method (and the functions in it), the type parameters of its class, declared in the scope of its
    // members (which the body does not see).
    for (auto context = m_currentContext; context; context = context->enclosing) {
        if (context->declaration && context->declaration->isMethod()) {
            if (const auto it = m_classes.find(context->declaration->methodOf());
                it != m_classes.end() && it->second.scope && it->second.typeParameter(name)) {
                // The type parameters of a generic function inside the method hide them.
                const auto* inner = scope->findName(name);

                if (const auto* symbol = it->second.scope->findName(name);
                    symbol && symbol->kind == Symbol::Kind::TypeParameter &&
                    !(inner && inner->kind == Symbol::Kind::TypeParameter)) {
                    return symbol;
                }
            }

            break;
        }
    }

    if (const auto* symbol = scope->findName(name)) {
        return symbol;
    }

    // T32: a type in an expression of a function (`x is Point`): the names of the enclosing scopes too (a type is
    // not a captured variable).
    for (auto context = m_currentContext; context; context = context->enclosing) {
        if (context->enclosingEnv) {
            if (const auto* symbol = context->enclosingEnv->findName(name)) {
                return symbol;
            }
        }
    }

    return nullptr;
}

std::optional<Type> Compiler::resolveAlias(const TypeAliasStmt& alias, const Span& use)
{
    const auto it = m_aliases.find(&alias);

    if (it == m_aliases.end()) {
        throw InternalCompilerError("type checking", "a type alias that was not declared");
    }

    auto& info = it->second;

    if (info.state == AliasInfo::State::Done) {
        return info.type;
    }

    if (info.state == AliasInfo::State::Resolving) {
        // A cycle: reported once, at the alias where it closes.
        if (!info.cyclic) {
            info.cyclic = true;
            const auto name = quoted(nameOf(alias.name()));
            auto diagnostic = Diagnostic::error("E0226", "the type alias " + name + " names itself");
            diagnostic.primary = Label::at(use, "uses " + name);
            diagnostic.secondary.push_back(Label::at(alias.name()->span(), name + " is declared here"));
            diagnostic.notes.push_back(
                "an alias is another name of a type: it cannot contain itself (a recursive "
                "type is a class, whose fields can be of the class)");
            report(std::move(diagnostic));
        }

        return std::nullopt;
    }

    info.state = AliasInfo::State::Resolving;
    // Resolved where it is declared: the aliases of the blocks around the use are not visible.
    auto saved = std::exchange(m_blockAliases, info.blockAliases);
    auto savedGeneric = std::exchange(m_genericFunctions, info.genericFunctions);
    auto result = resolveType(alias.writtenType(), info.scope, alias.typeSpan());
    checkMapKeys(result, alias.typeSpan());
    checkUnion(result, alias.typeSpan());
    m_blockAliases = std::move(saved);
    m_genericFunctions = std::move(savedGeneric);
    // The map may have changed (block aliases are added while walking): look it up again.
    auto& done = m_aliases.at(&alias);
    done.state = AliasInfo::State::Done;

    if (!done.cyclic && !result.isUnresolved()) {
        done.type = result;
    }

    if (done.symbol) {
        done.symbol->type = done.type;
    }

    return done.type;
}

void Compiler::declareTypeAlias(const std::shared_ptr<Stmt>& stmt, const std::shared_ptr<Environment>& scope)
{
    const auto& alias = static_cast<const TypeAliasStmt&>(*stmt);
    m_aliases[&alias] = AliasInfo{scope, {}, AliasInfo::State::Pending, false, std::nullopt, {}, nullptr, true};
    const auto definition = scope->define(Symbol::Kind::TypeAlias, alias.name(), std::nullopt, 0);

    if (definition.symbol) {
        m_aliases.at(&alias).symbol = definition.symbol;
        definition.symbol->typeAlias = &alias;
        definition.symbol->exported = stmt->isExported();
        definition.symbol->declarationStart = semantic::declarationStart(*stmt);
        definition.symbol->used = true;
    }
    else {
        report(semantic::redefinition(alias.name(), *definition.previous));
    }
}

void Compiler::checkUnion(const Type& type, const Span& span)
{
    // The parts of the type first (a union in a list, in a parameter...).
    std::vector<Type> parts;

    if (type.isFunction()) {
        parts = type.parameters();
        parts.push_back(type.returnType());
    }
    else if (type.hasElements() || type.isGenerator()) {
        parts.push_back(type.element());
    }
    else if (type.kind() == VariableType::Map) {
        parts = {type.key(), type.value()};
    }
    else if (type.isUnion()) {
        parts = type.members();
    }
    else if (type.isTuple()) {
        parts = type.elements();
    }

    for (const auto& part : parts) {
        checkUnion(part, span);
    }

    if (const auto pair = indistinguishableMembers(type)) {
        auto diagnostic = Diagnostic::error("E0317",
                                            "the types " + quoted(pair->first) + " and " + quoted(pair->second) +
                                                " of a union cannot be told apart at run time");
        diagnostic.primary = Label::at(span, "in " + quoted(type));

        // T32b: only a type parameter is left (it can be any type, also the other member; T35b: also the type
        // arguments of a generic class or enum).
        if (pair->first.isGenerator() && pair->second.isGenerator()) {
            // T43: a generator does not carry the type of its values (it gets it only from its first one).
            diagnostic.notes.push_back("a generator does not keep the type of its values at run time");
        }
        else {
            diagnostic.notes.push_back("a type parameter can be any type: " + quoted(pair->first) + " and " +
                                       quoted(pair->second) + " can be the same type");
        }

        diagnostic.help.push_back("wrap one of them in a class");
        report(std::move(diagnostic));
    }
}

void Compiler::checkMapKeys(const Type& type, const Span& span)
{
    // The keys of a map; T35: the elements of a set (keys too) and of a heap (ordered).
    const auto checkKey = [&](const Type& key, const char* what) {
        // T33: a type parameter declared `T : key`; T62: a tuple of keys; T64: an enum with data whose fields are keys;
        // T34c: a class declared `key`.
        if (satisfies(key, TypeConstraint::Key)) {
            return;
        }

        auto diagnostic = Diagnostic::error("E0311", std::string("the ") + what + " cannot be of type " + quoted(key));
        diagnostic.primary = Label::at(span, "in " + quoted(type));
        diagnostic.notes.push_back(std::string("the ") + what +
                                   " are `int`, `string`, `bool`, an enum, a tuple of them or a class declared `key`");
        if (key.isTypeParameter()) {
            diagnostic.help.push_back("declare the type parameter with the constraint `key`: `" + key.className() +
                                      " : key`");
        }
        else if (key.isClass()) {
            diagnostic.help.push_back(
                "declare the class `#[derive(key)]` (its fields `const`) or `#[implements(key)]`");
        }

        report(std::move(diagnostic));
    };

    if (type.isFunction()) {
        for (const auto& parameter : type.parameters()) {
            checkMapKeys(parameter, span);
        }

        checkMapKeys(type.returnType(), span);
    }
    else if (type.hasElements() || type.isGenerator()) {
        if (type.kind() == VariableType::Set) {
            checkKey(type.element(), "elements of a set");
        }
        else if (type.kind() == VariableType::Heap && !satisfies(type.element(), TypeConstraint::Ordered)) {
            auto diagnostic =
                Diagnostic::error("E0349", "the elements of a heap cannot be of type " + quoted(type.element()));
            diagnostic.primary = Label::at(span, "in " + quoted(type));
            diagnostic.notes.push_back(
                "a heap gives its smallest element first: its elements are `ordered` (`int`, "
                "`real`, `string`, an enum or a class declared `ordered`)");
            if (type.element().isTypeParameter()) {
                diagnostic.help.push_back("declare the type parameter with the constraint `ordered`: `" +
                                          type.element().className() + " : ordered`");
            }

            report(std::move(diagnostic));
        }

        checkMapKeys(type.element(), span);
    }
    else if (type.isTuple()) {
        for (const auto& element : type.elements()) {
            checkMapKeys(element, span);
        }
    }
    else if (type.kind() == VariableType::Map) {
        checkKey(type.key(), "keys of a map");
        checkMapKeys(type.key(), span);
        checkMapKeys(type.value(), span);
    }
}

void Compiler::declareTypeParameters(const FunDeclarationStmt& function)
{
    // T35: also a method (generic methods, `fun map<U>(f : (T) -> U) : Box<U>`).
    function.setTypeParameterTypes(makeTypeParameters(function.typeParameters()));
}

std::vector<Type> Compiler::makeTypeParameters(const std::vector<FunDeclarationStmt::TypeParameter>& parameters)
{
    std::vector<Type> types;

    for (const auto& parameter : parameters) {
        TypeConstraints constraints;

        for (const auto& token : parameter.constraints) {
            const auto written = nameOf(token);

            if (const auto named = typeConstraintNamed(written)) {
                // T34d: a constraint written twice says nothing more.
                constraints.insert(*named);
                continue;
            }

            auto diagnostic = Diagnostic::error("E0228", "unknown constraint " + quoted(written));
            diagnostic.primary = Label::at(token->span(), "not a constraint");
            std::vector<std::string> names;

            for (const auto constraint : magic_enum::enum_values<TypeConstraint>()) {
                if (constraint != TypeConstraint::None) {
                    names.push_back(typeConstraintName(constraint));
                }
            }

            semantic::suggestName(diagnostic, written, names);

            diagnostic.notes.push_back(
                "the constraints are `equatable` (`==`, `!=`), `ordered` (also `<`, `<=`, "
                "`>`, `>=`), `key` (the keys of a map), `printable` (printed and interpolated), "
                "`numeric` (`int` or `real`: also `+`, `-`, `*`, `/`, `%`) and one per operator: `add` (`+`), "
                "`subtract` (`-`), `multiply` (`*`), `divide` (`/`), `remainder` (`%`), `negate` (the unary `-`)");
            diagnostic.notes.push_back("several are joined by `+`: `<T : add + printable>`");
            report(std::move(diagnostic));
        }

        const auto name = nameOf(parameter.name);
        types.push_back(Type::typeParameter(name + "@" + std::to_string(++m_typeParameterCount), name, constraints));
    }

    return types;
}

void Compiler::recordClassTypeParameters(const std::vector<std::shared_ptr<Token>>& names, const ClassInfo& klass)
{
    if (!m_recorder || !klass.isGeneric()) {
        return;
    }

    for (const auto& name : names) {
        const auto* parameter = klass.scope->findName(nameOf(name));

        if (parameter && parameter->kind == Symbol::Kind::TypeParameter) {
            m_recorder->name(*name, parameter, SemanticRecorder::Role::Read, [&klass](const std::string& prefix) {
                return klass.scope->findName(prefix);
            });
        }
    }
}

void Compiler::recordTypeParameterNames(const std::vector<std::shared_ptr<Token>>& names)
{
    if (!m_recorder) {
        return;
    }

    for (const auto& name : names) {
        const auto* symbol = findTypeName(m_env, nameOf(name));

        if (symbol && symbol->kind == Symbol::Kind::TypeParameter) {
            const auto scope = m_env;
            m_recorder->name(*name, symbol, SemanticRecorder::Role::Read, [&scope](const std::string& prefix) {
                return scope->findName(prefix);
            });
        }
    }
}

void Compiler::resolveTypes(const Stmt& stmt, const std::shared_ptr<Environment>& scope)
{
    // T35: a static member does not see the type parameters of its class (E0347); its body neither.
    const bool staticMember =
        (stmt.type() == Stmt::Type::FunDeclaration && static_cast<const FunDeclarationStmt&>(stmt).isStaticMember()) ||
        (stmt.type() == Stmt::Type::VarDeclaration &&
         m_staticMembers.contains(static_cast<const VarDeclarationStmt&>(stmt).name().get()));
    const bool outerStatic = m_staticMemberTypes;

    if (staticMember) {
        m_staticMemberTypes = true;
    }
    else if (stmt.type() == Stmt::Type::FunDeclaration && static_cast<const FunDeclarationStmt&>(stmt).isMethod()) {
        m_staticMemberTypes = false;
    }

    struct RestoreStatic
    {
        bool& flag;
        bool value;
        ~RestoreStatic()
        {
            flag = value;
        }
    } restoreStatic{m_staticMemberTypes, outerStatic};

    const auto resolved = [&](const Type& type, const Span& span) {
        auto result = resolveType(type, scope, span);
        checkMapKeys(result, span);
        checkUnion(result, span);
        return result;
    };
    // T51: the names of classes in the types are uses of the classes, for the semantic model.
    const auto recordTypeNames = [&](const std::vector<std::shared_ptr<Token>>& names) {
        if (!m_recorder && m_deprecations.empty()) {
            return;
        }

        for (const auto& name : names) {
            const auto text = nameOf(name);
            // T30: an alias of a block becomes a symbol when the block is compiled.
            bool blockAlias = false;

            for (auto it = m_blockAliases.rbegin(); it != m_blockAliases.rend() && !blockAlias; ++it) {
                if (const auto alias = it->find(text); alias != it->end()) {
                    if (m_recorder) {
                        m_aliases.at(alias->second).uses.push_back(name);
                    }

                    blockAlias = true;
                }
            }

            if (blockAlias) {
                continue;
            }

            const auto* symbol = scope->findName(text);

            // T64: also a variant of an enum with data (`Shape::Circle`).
            if (symbol && (symbol->kind == Symbol::Kind::Class || symbol->kind == Symbol::Kind::TypeAlias ||
                           symbol->kind == Symbol::Kind::Enum || symbol->kind == Symbol::Kind::Variant)) {
                // T34b.
                m_deprecations.use(*name, symbol->declToken.get(), *m_diagnostics);
            }

            if (m_recorder && symbol &&
                (symbol->kind == Symbol::Kind::Class || symbol->kind == Symbol::Kind::TypeAlias ||
                 symbol->kind == Symbol::Kind::Enum || symbol->kind == Symbol::Kind::Variant)) {
                m_recorder->name(*name, symbol, SemanticRecorder::Role::Read, [&scope](const std::string& prefix) {
                    return scope->findName(prefix);
                });
            }
        }
    };
    const auto statements = [&](const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& list) {
        if (list) {
            for (const auto& s : *list) {
                if (s) {
                    resolveTypes(*s, scope);
                }
            }
        }
    };
    const auto optional = [&](const std::shared_ptr<Stmt>& s) {
        if (s) {
            resolveTypes(*s, scope);
        }
    };

    // T56: the anonymous functions in the expressions of the statement: the types written in them, and their bodies.
    // (The initializers of the fields of a class are in the function of its `init`.)
    std::function<void(const FunctionExpr&)> anonymous = [&](const FunctionExpr& function) {
        const auto& declaration = *function.declaration();

        if (declaration.parameters()) {
            const auto& written = declaration.writtenParameterTypes();

            for (std::size_t i = 0; i < declaration.parameters()->size(); ++i) {
                auto& [token, type] = (*declaration.parameters())[i];

                if (i < function.typedParameters().size() && function.typedParameters()[i] && i < written.size()) {
                    type = resolved(written[i], token->span());
                }
            }
        }

        if (function.typedReturn()) {
            declaration.setReturnType(resolved(declaration.writtenReturnType(),
                                               declaration.returnTypeSpan().value_or(function.start()->span())));
        }

        recordTypeNames(declaration.typeNames());

        if (function.isShort()) {
            exprutils::forEachFunction(*function.expression(), anonymous);
        }
        else {
            optional(declaration.body());
        }
    };

    if (stmt.type() != Stmt::Type::Class) {
        exprutils::forEachFunction(stmt, anonymous);
    }

    switch (stmt.type()) {
        case Stmt::Type::VarDeclaration: {
            const auto& var = static_cast<const VarDeclarationStmt&>(stmt);
            // From the type as written: the tree may be kept from an earlier compilation (T51).
            var.setVariableType(resolved(var.writtenType(), var.typeSpan().value_or(var.name()->span())));
            recordTypeNames(stmt.typeNames());
            break;
        }
        case Stmt::Type::FunDeclaration: {
            const auto& function = static_cast<const FunDeclarationStmt&>(stmt);
            // T33: the type parameters are visible to the signature and the body.
            declareTypeParameters(function);
            const bool generic = !function.typeParameterTypes().empty();

            if (generic) {
                m_genericFunctions.push_back(&function);
            }

            if (function.parameters()) {
                const auto& written = function.writtenParameterTypes();

                for (std::size_t i = 0; i < function.parameters()->size(); ++i) {
                    auto& [token, type] = (*function.parameters())[i];
                    // `this` of the methods: a class, already resolved. From the types as written (T51).
                    const auto& source = i < written.size() ? written[i] : type;
                    type = nameOf(token) == "this" ? type : resolved(source, token->span());
                }
            }

            function.setReturnType(
                resolved(function.writtenReturnType(), function.returnTypeSpan().value_or(function.name()->span())));
            recordTypeNames(stmt.typeNames());
            optional(function.body());

            if (generic) {
                m_genericFunctions.pop_back();
            }

            break;
        }
        case Stmt::Type::Class: {
            const auto& classStmt = static_cast<const ClassStmt&>(stmt);
            const auto* symbol = scope->findLocal(classStmt.name());

            if (!symbol || symbol->kind != Symbol::Kind::Class || symbol->declToken != classStmt.name()) {
                break; // a redefinition
            }

            auto& klass = m_classes.at(symbol->classId);
            // T35: in the scope of the members, where the type parameters of the class are.
            const auto memberResolved = [&](const Type& type, const Span& span) {
                auto result = resolveType(type, klass.scope, span);
                checkMapKeys(result, span);
                checkUnion(result, span);
                return result;
            };

            for (auto& field : klass.fields) {
                // U18: an object of a component is of the class its call makes (which reports an unknown one).
                if (Function::isTreeObject(field.component)) {
                    const auto* object = findTypeName(klass.scope, field.type->className());
                    const auto it = object && object->kind == Symbol::Kind::Class ? m_classes.find(object->classId)
                                                                                  : m_classes.end();
                    field.type = it != m_classes.end() ? std::optional(it->second.type) : std::nullopt;
                    continue;
                }

                const auto type =
                    memberResolved(field.type.value_or(Type()), field.typeSpan.value_or(field.token->span()));
                field.type = type.isUnresolved() ? std::nullopt : std::optional(type);

                if (field.type && field.component != Function::ComponentField::None) {
                    const auto* module = declareComponentClasses();
                    const auto& holder = field.component == Function::ComponentField::Property
                                             ? module->components()->property
                                             : module->components()->signal;
                    field.type = module->findClass(holder)->type().withTypeArguments({*field.type});
                }
            }

            for (const auto& field : classStmt.fields()) {
                // T61: a static member is a statement of its own.
                if (!field.isStatic()) {
                    recordTypeNames(field.typeNames);
                    recordClassTypeParameters(field.typeNames, klass);
                }
            }

            // T34: the abstract methods have no function: their types are resolved here.
            for (const auto& [name, method] : klass.methods) {
                if (!method->isAbstract()) {
                    continue;
                }

                // T35: with their type parameters.
                declareTypeParameters(*method);
                const bool generic = !method->typeParameterTypes().empty();

                if (generic) {
                    m_genericFunctions.push_back(method);
                }

                struct PopGeneric
                {
                    std::vector<const FunDeclarationStmt*>& functions;
                    bool generic;
                    ~PopGeneric()
                    {
                        if (generic) {
                            functions.pop_back();
                        }
                    }
                } popGeneric{m_genericFunctions, generic};
                const auto& written = method->writtenParameterTypes();

                for (std::size_t i = 1; method->parameters() && i < method->parameters()->size(); ++i) {
                    auto& [token, type] = (*method->parameters())[i];
                    type = memberResolved(i < written.size() ? written[i] : type, token->span());
                }

                method->setReturnType(memberResolved(method->writtenReturnType(),
                                                     method->returnTypeSpan().value_or(method->name()->span())));
                recordTypeNames(method->typeNames());
            }

            break;
        }
        case Stmt::Type::Block: {
            // T30: the aliases of the block are visible to all its types (also before their declaration).
            const auto& list = static_cast<const BlockStmt&>(stmt).statements();
            BlockAliases aliases;
            std::vector<const TypeAliasStmt*> declared;

            if (list) {
                for (const auto& s : *list) {
                    if (s && s->type() == Stmt::Type::TypeAlias) {
                        const auto& alias = static_cast<const TypeAliasStmt&>(*s);
                        aliases.try_emplace(nameOf(alias.name()), &alias);
                        declared.push_back(&alias);
                    }
                }
            }

            m_blockAliases.push_back(aliases);

            for (const auto* alias : declared) {
                m_aliases[alias] =
                    AliasInfo{scope, m_blockAliases, AliasInfo::State::Pending, false, std::nullopt, {}, nullptr};
                m_aliases.at(alias).genericFunctions = m_genericFunctions;
            }

            statements(list);
            m_blockAliases.pop_back();
            break;
        }
        case Stmt::Type::Enum: {
            // T64: the names of the types of the fields (resolved by resolveVariants()).
            const auto& enumStmt = static_cast<const EnumStmt&>(stmt);
            const auto* symbol = scope->findLocal(enumStmt.name());
            const auto info =
                symbol && symbol->kind == Symbol::Kind::Enum ? m_enums.find(symbol->enumId) : m_enums.end();
            for (const auto& member : enumStmt.members()) {
                for (const auto& field : member.fields) {
                    recordTypeNames(field.typeNames);

                    // T35: the type parameters of a generic enum.
                    if (m_recorder && info != m_enums.end() && !info->second.typeParameters.empty()) {
                        for (const auto& name : field.typeNames) {
                            const auto* parameter = info->second.typeScope->findName(nameOf(name));

                            if (parameter && parameter->kind == Symbol::Kind::TypeParameter) {
                                const auto& typeScope = info->second.typeScope;
                                m_recorder->name(
                                    *name,
                                    parameter,
                                    SemanticRecorder::Role::Read,
                                    [&typeScope](const std::string& prefix) { return typeScope->findName(prefix); });
                            }
                        }
                    }
                }
            }

            break;
        }
        case Stmt::Type::TypeAlias: {
            const auto& alias = static_cast<const TypeAliasStmt&>(stmt);

            if (m_aliases.contains(&alias)) {
                std::ignore = resolveAlias(alias, alias.typeSpan());
            }

            recordTypeNames(stmt.typeNames());
            break;
        }
        case Stmt::Type::If: {
            const auto& ifStmt = static_cast<const IfStmt&>(stmt);

            for (const auto& branch : *ifStmt.ifBranches()) {
                optional(branch.second);
            }

            optional(ifStmt.elseBranch());
            break;
        }
        case Stmt::Type::While: {
            const auto& loop = static_cast<const WhileStmt&>(stmt);
            optional(loop.body());
            optional(loop.elseBranch());
            break;
        }
        case Stmt::Type::For: {
            const auto& loop = static_cast<const ForStmt&>(stmt);
            optional(loop.initializer());
            optional(loop.body());
            optional(loop.elseBranch());
            break;
        }
        case Stmt::Type::Try: {
            const auto& tryStmt = static_cast<const TryStmt&>(stmt);
            optional(tryStmt.body());
            optional(tryStmt.catchBody());
            optional(tryStmt.finallyBody());
            break;
        }
        case Stmt::Type::Match:
            // T32a: the types of the patterns are resolved by their analysis.
            for (const auto& arm : static_cast<const MatchStmt&>(stmt).arms()) {
                optional(arm.body);
            }

            break;
        default:
            break;
    }
}

void Compiler::recordTypeNames(const std::vector<std::shared_ptr<Token>>& names,
                               const std::shared_ptr<Environment>& scope)
{
    if (!m_recorder && m_deprecations.empty()) {
        return;
    }

    for (const auto& name : names) {
        const auto* symbol = scope->findName(nameOf(name));

        if (symbol && (symbol->kind == Symbol::Kind::Class || symbol->kind == Symbol::Kind::TypeAlias ||
                       symbol->kind == Symbol::Kind::Enum)) {
            // T34b.
            m_deprecations.use(*name, symbol->declToken.get(), *m_diagnostics);

            if (!m_recorder) {
                continue;
            }

            m_recorder->name(*name, symbol, SemanticRecorder::Role::Read, [&scope](const std::string& prefix) {
                return scope->findName(prefix);
            });
        }
    }
}
