// Compiler: the enums (T31), with data too (T64).
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/exprutils.h>

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using exprutils::defaultValue;
using semantic::nameOf;
using semantic::quoted;

void Compiler::flattenEnum(const std::shared_ptr<Stmt>& stmt,
                           const std::shared_ptr<Environment>& scope,
                           std::vector<std::shared_ptr<Stmt>>& flat,
                           std::vector<std::shared_ptr<Environment>>& scopes)
{
    const auto& enumStmt = static_cast<const EnumStmt&>(*stmt);
    const auto& name = enumStmt.name();
    // Named like a class (T34a, T28).
    const auto local = scope->prefix() + nameOf(name);
    const auto id = m_libraryName.empty() ? local : "%" + m_libraryName + "::" + local;
    const auto shown = Type::shownClassName(local);

    flat.push_back(stmt);
    scopes.push_back(scope);
    const auto definition = scope->define(Symbol::Kind::Enum, name, std::nullopt, 0);

    if (!definition.symbol) {
        report(semantic::redefinition(name, *definition.previous));
        return;
    }

    auto& info = m_enums[id];
    info.id = id;
    info.declaration = &enumStmt;
    info.hasData = enumStmt.hasData();

    // T35: a generic enum is an enum with data (its type parameters are the types of fields).
    if (!enumStmt.typeParameters().empty() && !info.hasData) {
        auto diagnostic = Diagnostic::error("E0348", "the enum " + quoted(shown) + " has type parameters but no data");
        diagnostic.primary = Label::at(enumStmt.typeParameters().front().name->span(), "a type parameter");
        diagnostic.notes.push_back(
            "the type parameters of an enum are the types of the fields of its variants: `enum Option<T> { None, "
            "Some(T) }`");
        diagnostic.help.push_back("remove the type parameters");
        report(std::move(diagnostic));
    }

    if (info.hasData) {
        info.layout = std::make_shared<SumLayout>();
        info.typeParameters = makeTypeParameters(enumStmt.typeParameters());
        info.layout->typeParameters = info.typeParameters;
        info.type = Type::sumType(id, shown, {}, info.layout).withTypeArguments(info.typeParameters);
    }
    else {
        info.type = Type::enumType(id, shown);
    }

    info.declarationScope = scope;
    // T35: the type parameters, types of a scope of their own (where the types of the fields are resolved).
    info.typeScope = scope;

    if (!info.typeParameters.empty()) {
        info.typeScope = std::make_shared<Environment>(scope);

        for (std::size_t i = 0; i < info.typeParameters.size(); ++i) {
            const auto parameter = info.typeScope->define(
                Symbol::Kind::TypeParameter, enumStmt.typeParameters()[i].name, info.typeParameters[i], 0);
            if (parameter.symbol) {
                parameter.symbol->used = true;
            }
            else {
                report(semantic::redefinition(enumStmt.typeParameters()[i].name, *parameter.previous));
            }
        }

        if (m_recorder) {
            m_recorder->scope(info.typeScope, SemanticRecorder::ScopeKind::Namespace, std::nullopt);
        }
    }

    info.scope = std::make_shared<Environment>(scope, id + "::", m_env.get());
    m_namespaceScopes.push_back(info.scope);
    definition.symbol->enumId = id;
    definition.symbol->namespaceEnv = info.scope;
    definition.symbol->exported = stmt->isExported();
    definition.symbol->declarationStart = semantic::declarationStart(*stmt);
    definition.symbol->used = true;

    if (m_recorder) {
        m_recorder->scope(info.scope, SemanticRecorder::ScopeKind::Namespace, std::nullopt);
    }

    if (info.hasData) {
        declareVariants(info);
        return;
    }

    // The functions of the enum, declared at its name.
    const auto function = [&](const char* functionName, Symbol::EnumFunction kind, const Type& type) {
        const auto token = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                   name->line(),
                                                   name->column(),
                                                   name->span().start,
                                                   Variant(RawString(functionName)),
                                                   name->span());
        if (auto* symbol = info.scope->define(Symbol::Kind::EnumFunction, token, type, 0).symbol) {
            symbol->enumId = id;
            symbol->enumFunction = kind;
            symbol->exported = true;
            symbol->used = true;
        }
    };
    function("values", Symbol::EnumFunction::Values, Type::function({}, Type::list(info.type)));
    function("fromInt", Symbol::EnumFunction::FromInt, Type::function({Type(VariableType::Int)}, info.type));

    // The values: written, or the previous one + 1 (the first one is 0); all different.
    std::optional<ikiint64_t> previous;
    std::map<ikiint64_t, std::shared_ptr<Token>> used;

    for (const auto& member : enumStmt.members()) {
        ikiint64_t value = 0;

        if (member.value) {
            value = *member.value;
        }
        else if (previous) {
            if (*previous == std::numeric_limits<ikiint64_t>::max()) {
                auto diagnostic = Diagnostic::error(
                    "E0501",
                    "integer overflow: the value of " + quoted(nameOf(member.name)) + " does not fit in `int`");
                diagnostic.primary = Label::at(member.name->span(), "after 9223372036854775807");
                diagnostic.help.push_back("write its value: `" + nameOf(member.name) + " = ...`");
                report(std::move(diagnostic));
                continue;
            }

            value = *previous + 1;
        }

        previous = value;
        const auto memberDefinition = info.scope->define(Symbol::Kind::Constant, member.name, info.type, 0);

        if (!memberDefinition.symbol) {
            report(semantic::redefinition(member.name, *memberDefinition.previous));
            continue;
        }

        if (const auto other = used.find(value); other != used.end()) {
            auto diagnostic = Diagnostic::error("E0227",
                                                "the values " + quoted(nameOf(other->second)) + " and " +
                                                    quoted(nameOf(member.name)) + " of the enum " + quoted(shown) +
                                                    " are both " + std::to_string(value));
            diagnostic.primary = Label::at(member.valueSpan.value_or(member.name->span()), "the same value");
            diagnostic.secondary.push_back(
                Label::at(other->second->span(), quoted(nameOf(other->second)) + " is " + std::to_string(value)));
            diagnostic.notes.push_back("a value without `=` is the previous one plus 1");
            report(std::move(diagnostic));
        }

        used.emplace(value, member.name);
        memberDefinition.symbol->constantValue = Variant(value);
        memberDefinition.symbol->initialized = true;
        memberDefinition.symbol->exported = true;
        memberDefinition.symbol->used = true;
        info.members.emplace_back(nameOf(member.name), value);
    }
}

void Compiler::declareNativeEnum(const std::shared_ptr<Environment>& libraryScope,
                                 const NativeEnum& enumeration,
                                 const std::shared_ptr<Token>& at)
{
    // T78a: like an enum of the program, named like a class of the host (`ui::Align`); its tokens are made at the
    // import (the labels of the diagnostics point there).
    const auto token = [&at](const RawString& name) {
        return std::make_shared<Token>(
            Token::TokenType::IDENTIFIER, at->line(), at->column(), at->span().start, Variant(name), at->span());
    };
    const auto id = enumeration.qualifiedName();
    auto* symbol = libraryScope->define(Symbol::Kind::Enum, token(enumeration.name), std::nullopt, 0).symbol;

    if (!symbol) {
        return;
    }

    auto& info = m_enums[id];
    info.id = id;
    info.type = enumeration.type();
    info.members = enumeration.members;
    info.native = &enumeration;
    info.declarationScope = libraryScope;
    info.typeScope = libraryScope;
    info.scope = std::make_shared<Environment>(libraryScope, "%" + id + "::", m_env.get());
    m_namespaceScopes.push_back(info.scope);

    if (m_recorder) {
        m_recorder->scope(info.scope, SemanticRecorder::ScopeKind::Namespace, std::nullopt);
    }

    symbol->enumId = id;
    symbol->namespaceEnv = info.scope;
    symbol->exported = true;
    symbol->used = true;
    const auto function = [&](const char* name, Symbol::EnumFunction kind, const Type& type) {
        if (auto* defined = info.scope->define(Symbol::Kind::EnumFunction, token(name), type, 0).symbol) {
            defined->enumId = id;
            defined->enumFunction = kind;
            defined->exported = true;
            defined->used = true;
        }
    };
    function("values", Symbol::EnumFunction::Values, Type::function({}, Type::list(info.type)));
    function("fromInt", Symbol::EnumFunction::FromInt, Type::function({Type(VariableType::Int)}, info.type));

    for (const auto& [name, value] : enumeration.members) {
        if (auto* member = info.scope->define(Symbol::Kind::Constant, token(name), info.type, 0).symbol) {
            member->constantValue = Variant(value);
            member->initialized = true;
            member->exported = true;
            member->used = true;
        }
    }
}

void Compiler::documented(const Function::Documentation& documentation, const Token* token, const RawString& name)
{
    if (const auto it = m_recorder ? documentation.find(name) : documentation.end(); it != documentation.end()) {
        m_recorder->documented(token, it->second);
    }
}

void Compiler::declareLibraryEnum(const Function::EnumExport& exported,
                                  std::uint32_t library,
                                  const Function::Documentation& documentation,
                                  const std::shared_ptr<Token>& at)
{
    // T28b: like an enum of the program, without a declaration; its tokens are made at the import (the labels of the
    // diagnostics point there). The types of the fields get the ancestors of their classes in completeClasses().
    if (m_enums.contains(exported.id)) {
        return;
    }

    const auto token = [&at](const RawString& name) {
        return std::make_shared<Token>(
            Token::TokenType::IDENTIFIER, at->line(), at->column(), at->span().start, Variant(name), at->span());
    };
    const auto& id = exported.id;
    const auto shown = Type::shownClassName(id);
    auto& info = m_enums[id];
    info.id = id;
    info.library = library;
    info.hasData = exported.hasData;

    if (info.hasData) {
        info.layout = std::make_shared<SumLayout>();
        info.typeParameters = exported.typeParameters;
        info.layout->typeParameters = info.typeParameters;
        info.type = Type::sumType(id, shown, {}, info.layout).withTypeArguments(info.typeParameters);
    }
    else {
        info.type = Type::enumType(id, shown);
    }

    info.declarationScope = m_env;
    info.typeScope = m_env;
    info.scope = std::make_shared<Environment>(m_env, id + "::", m_env.get());
    m_namespaceScopes.push_back(info.scope);

    if (m_recorder) {
        m_recorder->scope(info.scope, SemanticRecorder::ScopeKind::Namespace, std::nullopt);
    }

    // T34b: the deprecated values, under the tokens made for their names.
    const auto deprecateMember = [&](const Token* name, const Function::EnumExport::Member& member) {
        if (member.deprecation) {
            deprecate(name,
                      Deprecation{"value `" + shown + "::" + member.name + "`",
                                  member.deprecation->note,
                                  member.deprecation->since,
                                  std::nullopt,
                                  std::nullopt});
        }
    };
    const auto documentMember = [&](const Token* name, const Function::EnumExport::Member& member) {
        documented(documentation, name, id + "." + member.name);
    };

    if (!info.hasData) {
        const auto function = [&](const char* name, Symbol::EnumFunction kind, const Type& type) {
            if (auto* defined = info.scope->define(Symbol::Kind::EnumFunction, token(name), type, 0).symbol) {
                defined->enumId = id;
                defined->enumFunction = kind;
                defined->exported = true;
                defined->used = true;
            }
        };
        function("values", Symbol::EnumFunction::Values, Type::function({}, Type::list(info.type)));
        function("fromInt", Symbol::EnumFunction::FromInt, Type::function({Type(VariableType::Int)}, info.type));

        for (const auto& member : exported.members) {
            info.members.emplace_back(member.name, member.value);

            if (auto* symbol = info.scope->define(Symbol::Kind::Constant, token(member.name), info.type, 0).symbol) {
                symbol->constantValue = Variant(member.value);
                symbol->initialized = true;
                symbol->exported = true;
                symbol->used = true;
                deprecateMember(symbol->declToken.get(), member);
                documentMember(symbol->declToken.get(), member);
            }
        }

        return;
    }

    for (const auto& member : exported.members) {
        SumLayout::Variant variant;
        variant.name = member.name;
        variant.named = member.named;
        variant.fieldNames = member.fieldNames;
        variant.fieldTypes = member.fieldTypes;
        const auto type = member.fieldTypes.empty() ? info.type
                          : info.typeParameters.empty()
                              ? Type::function(member.fieldTypes, info.type)
                              : Type::genericFunction(info.typeParameters, member.fieldTypes, info.type);
        auto* symbol = info.scope->define(Symbol::Kind::Variant, token(member.name), type, 0).symbol;

        if (!symbol) {
            continue; // a name read twice (the reader refuses it)
        }

        symbol->enumId = id;
        symbol->variantIndex = info.layout->variants.size();
        symbol->initialized = true;
        symbol->exported = true;
        symbol->used = true;
        deprecateMember(symbol->declToken.get(), member);
        documentMember(symbol->declToken.get(), member);
        // T32c: the fields by name, in a scope of the variant.
        std::vector<Symbol*> fields(member.fieldTypes.size(), nullptr);

        if (member.named) {
            auto scope = std::make_shared<Environment>(m_env, id + "::" + member.name + "::", m_env.get());
            m_namespaceScopes.push_back(scope);

            if (m_recorder) {
                m_recorder->scope(scope, SemanticRecorder::ScopeKind::Class, std::nullopt);
            }

            for (std::size_t i = 0; i < member.fieldTypes.size(); ++i) {
                fields[i] =
                    scope->define(Symbol::Kind::Field, token(member.fieldNames[i]), member.fieldTypes[i], 0).symbol;
                if (fields[i]) {
                    fields[i]->used = true;
                    fields[i]->isMutable = false;
                }
            }

            symbol->namespaceEnv = scope;
        }

        info.variantFields.push_back(std::move(fields));
        info.variantSymbols.push_back(symbol);
        info.layout->variants.push_back(std::move(variant));
    }

    info.layout->complete = true;
}

Function::EnumExport Compiler::enumExportOf(
    const EnumInfo& info, const std::function<std::optional<Function::Deprecation>(const Token*)>& deprecationOf) const
{
    Function::EnumExport e;
    e.id = info.id;
    e.hasData = info.hasData;
    e.typeParameters = info.typeParameters;

    if (info.declaration) {
        e.deprecation = deprecationOf(info.declaration->name().get());
    }

    // The token of the name of a value or variant, for its deprecation.
    const auto tokenOf = [&info](const RawString& name) -> const Token* {
        if (info.declaration) {
            for (const auto& member : info.declaration->members()) {
                if (nameOf(member.name) == name) {
                    return member.name.get();
                }
            }
        }

        return nullptr;
    };

    if (!info.hasData) {
        for (const auto& [name, value] : info.members) {
            Function::EnumExport::Member member;
            member.name = name;
            member.value = value;

            if (const auto* token = tokenOf(name)) {
                member.deprecation = deprecationOf(token);
            }

            e.members.push_back(std::move(member));
        }

        return e;
    }

    for (const auto& variant : info.layout->variants) {
        Function::EnumExport::Member member;
        member.name = variant.name;
        member.named = variant.named;
        member.fieldNames = variant.named ? variant.fieldNames : std::vector<RawString>(variant.fieldTypes.size());
        member.fieldTypes = variant.fieldTypes;

        if (const auto* token = tokenOf(variant.name)) {
            member.deprecation = deprecationOf(token);
        }

        e.members.push_back(std::move(member));
    }

    return e;
}

void Compiler::declareVariants(EnumInfo& info)
{
    const auto shown = info.type.className();

    for (const auto& member : info.declaration->members()) {
        // A variant has no int (the values of an enum without data have one).
        if (member.value) {
            auto diagnostic = Diagnostic::error(
                "E0246", "the variant " + quoted(nameOf(member.name)) + " of an enum with data cannot have a value");
            diagnostic.primary = Label::at(member.valueSpan.value_or(member.name->span()), "a value");
            diagnostic.notes.push_back("the values of an enum are ints only when none of them has data");
            report(std::move(diagnostic));
        }

        SumLayout::Variant variant;
        variant.name = nameOf(member.name);
        variant.named = member.data == EnumStmt::Data::Named;
        std::map<RawString, std::shared_ptr<Token>> fieldNames;

        for (const auto& field : member.fields) {
            variant.fieldNames.push_back(field.name ? nameOf(field.name) : RawString());

            if (!field.name) {
                continue;
            }

            const auto [previous, inserted] = fieldNames.emplace(nameOf(field.name), field.name);

            if (!inserted) {
                auto diagnostic =
                    Diagnostic::error("E0201",
                                      "the field " + quoted(nameOf(field.name)) + " of " +
                                          quoted(shown + "::" + variant.name) + " is defined multiple times");
                diagnostic.primary = Label::at(field.name->span(), "defined again here");
                diagnostic.secondary.push_back(Label::at(previous->second->span(), "first defined here"));
                report(std::move(diagnostic));
            }
        }

        // The types of the fields are resolved later (resolveVariants()).
        variant.fieldTypes.assign(member.fields.size(), Type(VariableType::None));
        const auto type = member.fields.empty() ? std::optional(info.type) : std::nullopt;
        const auto definition = info.scope->define(Symbol::Kind::Variant, member.name, type, 0);

        if (!definition.symbol) {
            report(semantic::redefinition(member.name, *definition.previous));
            continue;
        }

        definition.symbol->enumId = info.id;
        definition.symbol->variantIndex = info.layout->variants.size();
        definition.symbol->initialized = true;
        definition.symbol->exported = true;
        definition.symbol->used = true;
        // T32c: the fields by name are symbols (for the semantic model: `s.width`, `Shape::Rect { width: w }`), in a
        // scope of the variant that no name reaches (`Shape::Rect::width` is not a name).
        std::vector<Symbol*> fields(member.fields.size(), nullptr);

        if (variant.named) {
            auto scope =
                std::make_shared<Environment>(info.declarationScope, info.id + "::" + variant.name + "::", m_env.get());
            m_namespaceScopes.push_back(scope);

            if (m_recorder) {
                m_recorder->scope(scope, SemanticRecorder::ScopeKind::Class, std::nullopt);
            }

            for (std::size_t i = 0; i < member.fields.size(); ++i) {
                if (member.fields[i].name) {
                    fields[i] = scope->define(Symbol::Kind::Field, member.fields[i].name, std::nullopt, 0).symbol;

                    if (fields[i]) {
                        fields[i]->used = true;
                        fields[i]->isMutable = false;
                    }
                }
            }

            definition.symbol->namespaceEnv = scope;
        }

        info.variantFields.push_back(std::move(fields));
        info.variantSymbols.push_back(definition.symbol);
        info.layout->variants.push_back(std::move(variant));
    }
}

void Compiler::resolveVariants()
{
    // The types first (a field can be of an enum declared later), then the checks that use the layouts.
    for (auto& [id, info] : m_enums) {
        // T28b: an enum of a compiled library has its types.
        if (!info.hasData || !info.declaration) {
            continue;
        }

        for (auto* symbol : info.variantSymbols) {
            auto& variant = info.layout->variants[symbol->variantIndex];
            const auto* declaration =
                &*std::find_if(info.declaration->members().begin(),
                               info.declaration->members().end(),
                               [&symbol](const EnumStmt::Member& m) { return m.name == symbol->declToken; });
            for (std::size_t i = 0; i < declaration->fields.size(); ++i) {
                const auto& field = declaration->fields[i];
                // T35: where the type parameters of a generic enum are.
                variant.fieldTypes[i] = resolveType(field.type, info.typeScope, field.typeSpan);

                if (auto* fieldSymbol = info.variantFields[symbol->variantIndex][i]) {
                    fieldSymbol->type = variant.fieldTypes[i];
                }
            }

            // T35: the variant of a generic enum is a generic function (`Option::Some(1)` is an `Option<int>`); one
            // without data is a value whose type arguments come from the expected type.
            if (!declaration->fields.empty()) {
                symbol->type = info.typeParameters.empty()
                                   ? Type::function(variant.fieldTypes, info.type)
                                   : Type::genericFunction(info.typeParameters, variant.fieldTypes, info.type);
            }
        }

        info.layout->complete = true;
    }

    for (auto& [id, info] : m_enums) {
        if (!info.hasData || !info.declaration) {
            continue;
        }

        for (auto* symbol : info.variantSymbols) {
            const auto& variant = info.layout->variants[symbol->variantIndex];
            const auto& member =
                *std::find_if(info.declaration->members().begin(),
                              info.declaration->members().end(),
                              [&symbol](const EnumStmt::Member& m) { return m.name == symbol->declToken; });
            for (std::size_t i = 0; i < member.fields.size(); ++i) {
                checkMapKeys(variant.fieldTypes[i], member.fields[i].typeSpan);
                checkUnion(variant.fieldTypes[i], member.fields[i].typeSpan);
            }
        }
    }
}

RawString EnumInfo::descriptor() const
{
    EnumDescriptor descriptor{type.className(), members, type.classId(), {}};

    // T64: the variants of an enum with data.
    if (layout) {
        for (const auto& variant : layout->variants) {
            EnumDescriptor::Variant described;
            described.name = variant.name;
            described.fieldCount = variant.fieldTypes.size();

            if (variant.named) {
                described.fieldNames = variant.fieldNames;
            }

            descriptor.variants.push_back(std::move(described));
        }
    }

    return descriptor.text();
}

RawString EnumInfo::memberName(ikiint64_t value) const
{
    for (const auto& [name, memberValue] : members) {
        if (memberValue == value) {
            return name;
        }
    }

    return {};
}
