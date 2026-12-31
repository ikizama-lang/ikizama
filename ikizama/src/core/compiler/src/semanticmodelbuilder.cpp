// SemanticRecorder::finish(): the semantic model made of what the compilation recorded.
#include "semanticmodelbuilder.h"

#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/environment.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>
#include <set>
#include <tuple>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

// The name of a symbol as the programs write it: without the prefixes that the compiler gives to the modules
// (`$1::`) and the `%` of the libraries (`%io::println` is `io::println`).
std::string shownName(std::string key)
{
    if (key.starts_with("%")) {
        key.erase(0, 1);
    }

    for (std::size_t position = 0; position < key.size();) {
        const bool atPart = position == 0 || key.compare(position - 2, 2, "::") == 0;

        if (atPart && key[position] == '$') {
            const auto separator = key.find("::", position);

            if (separator == std::string::npos) {
                break;
            }

            key.erase(position, separator + 2 - position);
            continue;
        }

        const auto separator = key.find("::", position);

        if (separator == std::string::npos) {
            break;
        }

        position = separator + 2;
    }

    return key;
}

std::string lastPart(const std::string& key)
{
    const auto separator = key.rfind("::");
    return separator == std::string::npos ? key : key.substr(separator + 2);
}

SymbolInfo::Kind kindOf(const Symbol& symbol)
{
    switch (symbol.kind) {
        case Symbol::Kind::Variable:
            return SymbolInfo::Kind::Variable;
        case Symbol::Kind::Parameter:
            return SymbolInfo::Kind::Parameter;
        case Symbol::Kind::Function:
            return symbol.function && symbol.function->isMethod() ? SymbolInfo::Kind::Method
                                                                  : SymbolInfo::Kind::Function;
        case Symbol::Kind::Constant:
            return SymbolInfo::Kind::Constant;
        case Symbol::Kind::Namespace:
            if (symbol.moduleAlias) {
                return symbol.library ? SymbolInfo::Kind::Library : SymbolInfo::Kind::Module;
            }

            return SymbolInfo::Kind::Namespace;
        case Symbol::Kind::Native:
            return SymbolInfo::Kind::NativeFunction;
        case Symbol::Kind::Alias:
            return SymbolInfo::Kind::Alias;
        case Symbol::Kind::Class:
            return SymbolInfo::Kind::Class;
        case Symbol::Kind::Field:
            return SymbolInfo::Kind::Field;
        case Symbol::Kind::TypeAlias:
            return SymbolInfo::Kind::TypeAlias;
        case Symbol::Kind::Enum:
            return SymbolInfo::Kind::Enum;
        case Symbol::Kind::EnumFunction:
            return SymbolInfo::Kind::Function;
        case Symbol::Kind::TypeParameter:
            return SymbolInfo::Kind::TypeParameter;
        case Symbol::Kind::Variant:
            // T64: a variant with data is called like a function, a variant without data is a value.
            return symbol.type && symbol.type->isFunction() ? SymbolInfo::Kind::Function : SymbolInfo::Kind::Constant;
    }

    return SymbolInfo::Kind::Variable;
}

// A function type without its first parameter (`this`).
Type withoutThis(const Type& type)
{
    if (!type.isFunction() || type.parameters().empty()) {
        return type;
    }

    return Type::genericFunction(type.typeParameters(),
                                 std::vector<Type>(type.parameters().begin() + 1, type.parameters().end()),
                                 type.returnType());
}

SymbolInfo::Kind kindOf(ComponentField component)
{
    switch (component) {
        case ComponentField::Property:
            return SymbolInfo::Kind::Property;
        case ComponentField::Signal:
            return SymbolInfo::Kind::Signal;
        case ComponentField::Object:
        case ComponentField::Container:
            return SymbolInfo::Kind::Object;
        default:
            return SymbolInfo::Kind::Field;
    }
}

} // namespace

std::optional<Type> ikizama::core::compiler::shownType(const ClassInfo::Field& field)
{
    if (field.component != ComponentField::Signal) {
        return field.valueType();
    }

    const Type none(VariableType::None);

    if (!field.type || field.type->typeArguments().size() != 1) {
        return field.type;
    }

    const auto& values = field.type->typeArguments().front();
    return values.kind() == VariableType::None ? Type::function({}, none)
           : values.isTuple()                  ? Type::function(values.elements(), none)
                                               : Type::function({values}, none);
}

namespace {

void forEachComponent(const std::vector<std::shared_ptr<Stmt>>& statements,
                      const std::function<void(const ComponentStmt&)>& visit)
{
    for (const auto& stmt : statements) {
        if (stmt && stmt->type() == Stmt::Type::Component) {
            visit(static_cast<const ComponentStmt&>(*stmt));
        }
        else if (stmt && stmt->type() == Stmt::Type::Namespace) {
            if (const auto& members = static_cast<const NamespaceStmt&>(*stmt).members()) {
                forEachComponent(*members, visit);
            }
        }
    }
}

} // namespace

std::string ikizama::core::compiler::literalOf(const Variant& value)
{
    if (std::holds_alternative<ikireal64_t>(value)) {
        auto text = value.toString();

        if (text.find_first_of(".eEni") == std::string::npos) {
            text += ".0";
        }

        return text;
    }

    if (std::holds_alternative<RawString>(value) || std::holds_alternative<UnicodeString>(value)) {
        std::string text = "\"";

        for (const char c : value.toString()) {
            if (c == '"' || c == '\\') {
                text += '\\';
            }

            if (c == '\n') {
                text += "\\n";
                continue;
            }

            text += c;
        }

        return text + "\"";
    }

    return value.toString();
}

namespace {

// T67: a constant that a program can write as a literal; empty for the others.
std::string constantLiteral(const std::optional<Variant>& value)
{
    if (!value) {
        return {};
    }

    switch (value->variableType()) {
        case VariableType::Bool:
        case VariableType::Int:
        case VariableType::Real:
        case VariableType::String:
            return literalOf(*value);
        default:
            return {};
    }
}

std::vector<std::string> namesOf(const std::map<RawString, std::shared_ptr<Token>>& constraints)
{
    std::vector<std::string> names;

    for (const auto& [name, token] : constraints) {
        names.push_back(name);
    }

    return names;
}

std::vector<std::string> namesOf(const ClassConstraints& constraints)
{
    std::vector<std::string> names;

    for (const auto& [holds, name] : {std::pair{constraints.equatable, "equatable"},
                                      std::pair{constraints.ordered, "ordered"},
                                      std::pair{constraints.key, "key"},
                                      std::pair{constraints.printable, "printable"}}) {
        if (holds) {
            names.push_back(name);
        }
    }

    for (const auto& contract : OPERATOR_CONTRACTS) {
        if (constraints.operators.contains(contract.constraint)) {
            names.push_back(contract.name);
        }
    }

    return names;
}

} // namespace

std::vector<std::string> ikizama::core::compiler::parameterNames(const FunDeclarationStmt* function, bool skipThis)
{
    std::vector<std::string> names;

    if (!function || !function->parameters()) {
        return names;
    }

    for (std::size_t i = skipThis ? 1 : 0; i < function->parameters()->size(); ++i) {
        names.push_back((*function->parameters())[i].first->lexeme().toString());
    }

    return names;
}

SemanticRecorder::Signature SemanticRecorder::signature(const std::string& name,
                                                        const Type& type,
                                                        const FunDeclarationStmt* declaration,
                                                        bool skipThis,
                                                        const NativeFunction* native,
                                                        const FunDeclarationStmt* defaults)
{
    Signature result;
    result.signature.name = name;
    result.declaration = declaration ? declaration->name().get() : nullptr;

    if (native) {
        result.nativeDocumentation = native->documentation;
    }

    if (!type.isFunction()) {
        return result;
    }

    result.signature.returnType = type.returnType();
    const auto names = parameterNames(declaration, skipThis);

    if (!defaults) {
        defaults = declaration;
    }

    const std::size_t offset = skipThis ? 1 : 0;

    for (std::size_t i = 0; i < type.parameters().size(); ++i) {
        SemanticModel::Parameter parameter{i < names.size() ? names[i] : std::string(), type.parameters()[i], {}};
        std::optional<Span> span;
        // T63 (a method of a class of the host has `this` first).
        const auto nativeOffset =
            native && native->parameters.size() > type.parameters().size() ? std::size_t{1} : std::size_t{0};
        if (native && native->parameters.size() == type.parameters().size() + nativeOffset) {
            parameter.name = native->parameters[i + nativeOffset].name;

            if (const auto& value = native->parameters[i + nativeOffset].defaultValue) {
                parameter.defaultValue = value->variableType() == VariableType::String ? "\"" + value->toString() + "\""
                                         : value->variableType() == VariableType::None ? "none"
                                                                                       : value->toString();
            }
        }
        else if (defaults && i + offset < defaults->defaults().size() && defaults->defaults()[i + offset]) {
            span = defaults->defaults()[i + offset]->span();
        }
        else if (defaults && defaults->hasDefault(i + offset)) {
            parameter.defaultValue = "...";
        }

        result.signature.parameters.push_back(std::move(parameter));
        result.defaultSpans.push_back(span);
    }

    return result;
}

std::shared_ptr<SemanticModel> SemanticRecorder::Builder::build()
{
    m_model->setInternalError(std::move(m_input.internalError));
    m_model->setAnimatedClasses(m_input.animatedClasses);
    addScopes();

    // In order of declaration.
    for (const auto& [symbol, scopeIndex] : m_recorder.m_symbols) {
        addSymbol(symbol, scopeIndex);
    }

    addOwners();
    addLabels();
    addDeclarations();
    buildComponents();
    addUses();
    m_model->finish();
    addComponents();

    for (const auto& [id, info] : m_enums) {
        if (info.layout) {
            m_model->keepLayout(info.layout);
        }
    }

    addClasses();

    for (auto& expression : m_recorder.m_expressions) {
        m_model->addExpression(std::move(expression));
    }

    for (auto& access : m_recorder.m_memberAccesses) {
        m_model->addMemberAccess(std::move(access));
    }

    addCalls();
    addOutlines();

    for (auto& [fileId, attributes] : m_recorder.m_moduleAttributes) {
        m_model->setModuleAttributes(fileId, std::move(attributes));
    }

    for (auto& attribute : m_recorder.m_attributes) {
        m_model->addAttribute(std::move(attribute));
    }

    return m_model;
}

std::string SemanticRecorder::Builder::sourceText(const Span& span) const
{
    std::string text;

    if (span.fileId >= 0 && static_cast<std::size_t>(span.fileId) < m_model->sources().size()) {
        m_model->sources()[static_cast<std::size_t>(span.fileId)].text(span).toUTF8String(text);
    }

    return text;
}

std::string SemanticRecorder::Builder::documentation(const Token* token) const
{
    if (const auto it = m_input.documentation.find(token); it != m_input.documentation.end()) {
        return it->second;
    }

    const auto it = m_recorder.m_documentation.find(token);
    return it == m_recorder.m_documentation.end() ? std::string() : it->second;
}

std::vector<SemanticModel::Attribute> SemanticRecorder::Builder::attributesOf(const Token* name) const
{
    std::vector<SemanticModel::Attribute> result;

    if (m_input.attributes && name != nullptr) {
        for (const auto& attribute : m_input.attributes(name)) {
            result.push_back({attribute.name, {attribute.arguments.begin(), attribute.arguments.end()}});
        }
    }

    return result;
}

std::optional<double> SemanticRecorder::Builder::number(const std::string* text)
{
    if (text == nullptr) {
        return std::nullopt;
    }

    try {
        return std::stod(*text);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::optional<SemanticModel::PropertyMetadata> SemanticRecorder::Builder::metadataOf(const Token* name) const
{
    for (const auto& attribute : attributesOf(name)) {
        if (!m_input.metadataAttribute.empty() && attribute.name == m_input.metadataAttribute) {
            SemanticModel::PropertyMetadata metadata;

            for (const auto& [field, parameter] :
                 {std::pair{&metadata.group, "group"}, std::pair{&metadata.editor, "editor"}}) {
                if (const auto* text = attribute.argument(parameter)) {
                    *field = *text;
                }
            }

            metadata.minimum = number(attribute.argument("minimum"));
            metadata.maximum = number(attribute.argument("maximum"));
            metadata.step = number(attribute.argument("step"));
            return metadata;
        }
    }

    return std::nullopt;
}

SemanticModel::Signature SemanticRecorder::Builder::written(Signature signature) const
{
    for (std::size_t i = 0; i < signature.defaultSpans.size(); ++i) {
        if (signature.defaultSpans[i]) {
            signature.signature.parameters[i].defaultValue = sourceText(*signature.defaultSpans[i]);
        }
    }

    signature.signature.documentation =
        signature.declaration ? documentation(signature.declaration) : signature.nativeDocumentation;
    return std::move(signature.signature);
}

std::optional<SemanticModel::Signature> SemanticRecorder::Builder::constructorOf(const ClassInfo& klass,
                                                                                 const std::string& name) const
{
    if (klass.host) {
        const auto* constructor = klass.host->constructorFunction();
        return constructor ? std::optional(written(signature(name, constructor->type, nullptr, false, constructor)))
                           : std::nullopt;
    }

    const auto init = klass.methods.find("init");

    if (init == klass.methods.end() || !init->second || !init->second->parameters()) {
        return std::nullopt;
    }

    std::vector<Type> parameters;

    for (std::size_t i = 1; i < init->second->parameters()->size(); ++i) {
        parameters.push_back((*init->second->parameters())[i].second);
    }

    return written(signature(name, Type::function(std::move(parameters), klass.type), init->second, true));
}

void SemanticRecorder::Builder::addScopes()
{
    // The scopes of the members of the namespaces and of the classes, also when they declare nothing.
    for (std::size_t i = 0; i < m_recorder.m_symbols.size(); ++i) {
        if (m_recorder.m_symbols[i].first->kind == Symbol::Kind::Namespace) {
            if (const auto env = m_recorder.m_symbols[i].first->namespaceEnv.lock()) {
                std::ignore = m_recorder.draft(env);
            }
        }
    }

    for (const auto& [id, klass] : m_classes) {
        if (klass.scope) {
            auto& scope = m_recorder.draft(klass.scope);
            scope.kind = ScopeKind::Class;
        }
    }

    // U19: the names declared by the trees of the components, and the class of each scope of members.
    for (const auto& file : m_input.statements) {
        if (file) {
            forEachComponent(*file, [&](const ComponentStmt& component) { m_treeNames.add(component.root->members); });
        }
    }

    for (const auto& [id, klass] : m_classes) {
        if (klass.scope) {
            m_classOfScope.emplace(klass.scope.get(), &klass);
        }
    }

    // The scopes, in the order in which they were met (their ids are their indexes).
    for (const auto& scope : m_recorder.m_scopes) {
        SemanticModel::ScopeInfo info;
        const auto& prefix = scope.env->prefix();
        info.kind = scope.kind.value_or(prefix.starts_with("%")   ? ScopeKind::Library
                                        : prefix.starts_with("$") ? ScopeKind::File
                                        : !prefix.empty()         ? ScopeKind::Namespace
                                                                  : ScopeKind::Block);
        info.ranges = scope.ranges;

        for (auto env = scope.env->enclosing(); env; env = env->enclosing()) {
            if (const auto it = m_recorder.m_scopeIndex.find(env.get()); it != m_recorder.m_scopeIndex.end()) {
                info.parent = it->second;
                break;
            }
        }

        // U19: the members of a component of the program are visible by name in it.
        if (const auto klass = m_classOfScope.find(scope.env.get());
            klass != m_classOfScope.end() && klass->second->isComponent && klass->second->declaration) {
            info.kind = ScopeKind::Component;
            info.ranges = {klass->second->declaration->span()};
        }

        std::ignore = m_model->addScope(std::move(info));
    }

    // ... after the local names and before the ones of the file.
    for (const auto& component : m_model->scopes()) {
        if (component.kind != ScopeKind::Component) {
            continue;
        }

        const auto& range = component.ranges.front();

        for (std::size_t i = 0; i < m_model->scopes().size(); ++i) {
            const auto& scope = m_model->scopes()[i];
            const bool inside =
                !scope.ranges.empty() &&
                std::all_of(scope.ranges.begin(), scope.ranges.end(), [&range](const Span& other) {
                    return other.fileId == range.fileId && range.start <= other.start && other.end <= range.end;
                });
            if (i != component.id && scope.parent == component.parent && inside) {
                m_model->mutableScope(i).parent = component.id;
            }
        }
    }
}

void SemanticRecorder::Builder::addSymbol(const Symbol* symbol, std::size_t scopeIndex)
{
    // T34d: an overload of an operator method by its name (`add`, not `add#2`).
    const auto name = writtenMethodName(lastPart(symbol->key));

    if (name.empty() || name.starts_with("$") || m_ids.contains(symbol)) {
        return; // the hidden locals of the compiler (`$container`)
    }

    // U19: the ones of the code of a component: its `init`, the parameters of its functions (`_values`).
    const auto& scopeEnv = m_recorder.m_scopes[scopeIndex].env;
    const auto owner = m_classOfScope.find(scopeEnv.get());
    const bool inComponent = owner != m_classOfScope.end() && owner->second->isComponent;

    if (symbol->declToken && symbol->declToken->span().length() == 0 && !symbol->declToken->isMissing() &&
        ((inComponent && name == "init") || (owner == m_classOfScope.end() && name.starts_with("_")))) {
        return;
    }

    if (symbol->kind == Symbol::Kind::Parameter && symbol->declToken) {
        if (const auto it = m_parameters.find(symbol->declToken.get()); it != m_parameters.end()) {
            m_ids[symbol] = it->second;
            m_model->mutableScope(scopeIndex).symbols.push_back(it->second);
            return;
        }
    }

    SymbolInfo info;
    info.kind = kindOf(*symbol);
    info.name = name;
    info.qualifiedName = writtenMethodName(shownName(symbol->key));
    info.type = symbol->followedType ? symbol->followedType : symbol->type;
    info.exported = symbol->exported;
    info.isMutable = symbol->isMutable;
    info.isStatic = !symbol->staticOf.empty();
    info.isPublic = symbol->staticOf.empty() || symbol->visibility == Function::Visibility::Public;
    info.isProtected = !symbol->staticOf.empty() && symbol->visibility == Function::Visibility::Protected;
    info.inferred =
        (symbol->kind == Symbol::Kind::Variable || symbol->kind == Symbol::Kind::Constant) && !symbol->typeSpan;
    const auto& prefix = m_recorder.m_scopes[scopeIndex].env->prefix();

    if (prefix.starts_with("%")) {
        info.library = prefix.substr(1, prefix.find("::") - 1);

        if (info.library == m_input.libraryName) {
            info.qualifiedName.erase(0, info.library.size() + 2);
            info.library.clear();
        }
    }

    describe(info, *symbol, owner == m_classOfScope.end() ? nullptr : owner->second);

    // U19: an object of a repeater or of a condition; a parameter of a handler.
    if (m_treeNames.objects.contains(symbol->declToken.get())) {
        info.kind = SymbolInfo::Kind::Object;
        info.inferred = false;
    }
    else if (m_treeNames.parameters.contains(symbol->declToken.get())) {
        info.kind = SymbolInfo::Kind::Parameter;
        info.inferred = false;
    }

    if (symbol->declToken && info.library.empty()) {
        const auto& span = symbol->declToken->span();

        if (info.kind == SymbolInfo::Kind::Module || sourceText(span) == name) {
            info.declaration = span;
        }

        info.documentation = documentation(symbol->declToken.get());
    }
    else if (symbol->declToken && info.documentation.empty()) {
        // U19: of a compiled library.
        info.documentation = documentation(symbol->declToken.get());
    }

    if (const auto deprecation = m_recorder.m_deprecations.find(symbol->declToken.get());
        deprecation != m_recorder.m_deprecations.end()) {
        info.deprecation = deprecation->second.describe();
        info.deprecationNote = deprecation->second.note;
        info.deprecationSince = deprecation->second.since;
    }

    addAttributes(info, symbol->declToken.get());
    const auto id = m_model->addSymbol(std::move(info)).id;
    m_ids[symbol] = id;

    if (symbol->kind == Symbol::Kind::Parameter && symbol->declToken) {
        m_parameters.emplace(symbol->declToken.get(), id);
    }

    m_model->mutableScope(scopeIndex).symbols.push_back(id);
}

void SemanticRecorder::Builder::describe(SymbolInfo& info, const Symbol& symbol, const ClassInfo* owner)
{
    switch (info.kind) {
        case SymbolInfo::Kind::Method:
            if (info.type) {
                info.type = withoutThis(*info.type);
            }

            info.parameters = parameterNames(symbol.function, true);

            if (info.type) {
                info.signatures.push_back(written(signature(info.name, *info.type, symbol.function, true)));
            }

            break;
        case SymbolInfo::Kind::Function:
            info.parameters = parameterNames(symbol.function, false);

            // T64: a variant with data, called with its fields.
            if (const auto it = m_enums.find(symbol.enumId); symbol.kind == Symbol::Kind::Variant &&
                                                             it != m_enums.end() && it->second.layout &&
                                                             symbol.variantIndex < it->second.layout->variants.size()) {
                const auto& variant = it->second.layout->variants[symbol.variantIndex];
                info.parameters.assign(variant.fieldNames.begin(), variant.fieldNames.end());
            }

            if (info.type) {
                auto called = written(signature(info.name, *info.type, symbol.function, false));

                for (std::size_t i = 0; i < called.parameters.size() && i < info.parameters.size(); ++i) {
                    called.parameters[i].name = info.parameters[i];
                }

                info.signatures.push_back(std::move(called));
            }

            break;
        case SymbolInfo::Kind::Constant:
            info.value = constantLiteral(symbol.constantValue);
            break;
        case SymbolInfo::Kind::Field:
            // U19.
            if (owner != nullptr) {
                if (const auto index = owner->fieldIndex(info.name)) {
                    const auto& field = owner->fields[*index];
                    info.kind = kindOf(field.component);
                    info.parameters.assign(field.signalParameters.begin(), field.signalParameters.end());
                    info.isPublic = field.visibility == Function::Visibility::Public;
                }
            }

            break;
        case SymbolInfo::Kind::Class:
            if (const auto it = m_classes.find(symbol.classId); it != m_classes.end()) {
                info.type = it->second.type;
                info.component = it->second.isComponent;
                info.base = it->second.baseType ? it->second.baseType->toString() : std::string();
                info.isAbstract = it->second.isAbstract;
                info.derives = namesOf(it->second.derives);
                info.implements = namesOf(it->second.implements);

                if (auto constructor = constructorOf(it->second, info.name)) {
                    info.signatures.push_back(std::move(*constructor));
                }

                const auto* host = it->second.host ? it->second.host : it->second.hostBase;
                info.treeObject =
                    !it->second.isAbstract &&
                    (it->second.isComponent ||
                     (host && !m_input.itemClass.empty() && host->isOrDerivesFrom(m_input.itemClass)) ||
                     (host && std::any_of(m_input.objectClasses.begin(),
                                          m_input.objectClasses.end(),
                                          [&](const std::string& root) { return host->isOrDerivesFrom(root); })));
                if (it->second.host) {
                    info.isHost = true;
                    info.library = it->second.host->module();
                    info.documentation = it->second.host->documentation();
                    info.implements = namesOf(it->second.host->constraints());
                }
            }

            break;
        case SymbolInfo::Kind::NativeFunction:
            for (const auto* overload : symbol.overloads) {
                info.overloads.push_back(overload->type);
                info.signatures.push_back(written(signature(info.name, overload->type, nullptr, false, overload)));

                // T80: the documentation of the first overload that has one.
                if (info.documentation.empty()) {
                    info.documentation = overload->documentation;
                }
            }

            if (info.overloads.size() == 1) {
                info.type = info.overloads.front();
            }

            if (!symbol.overloads.empty()) {
                info.library = symbol.overloads.front()->module;
            }

            break;
        case SymbolInfo::Kind::Enum:
            // T80: an enum of a native module.
            if (const auto it = m_enums.find(symbol.enumId); it != m_enums.end()) {
                info.type = it->second.type;
                info.documentation = it->second.native ? it->second.native->documentation : std::string();
            }

            break;
        default:
            break;
    }
}

void SemanticRecorder::Builder::addAttributes(SymbolInfo& info, const Token* name)
{
    info.attributes = attributesOf(name);

    for (const auto& attribute : info.attributes) {
        if (info.kind == SymbolInfo::Kind::Class && !m_input.paletteAttribute.empty() &&
            attribute.name == m_input.paletteAttribute) {
            SemanticModel::PaletteEntry palette;

            if (const auto* category = attribute.argument("category")) {
                palette.category = *category;
            }

            if (const auto* icon = attribute.argument("icon")) {
                palette.icon = *icon;
            }

            info.palette = std::move(palette);
        }
    }
}

void SemanticRecorder::Builder::addOwners()
{
    // The owner of each scope of members.
    std::map<const Environment*, SemanticModel::SymbolId> owners;

    for (const auto& [symbol, scopeIndex] : m_recorder.m_symbols) {
        const auto it = m_ids.find(symbol);

        if (it == m_ids.end()) {
            continue;
        }

        // T32c: a variant owns the scope of its fields.
        if (symbol->kind == Symbol::Kind::Namespace || symbol->kind == Symbol::Kind::Enum ||
            symbol->kind == Symbol::Kind::Variant) {
            if (const auto env = symbol->namespaceEnv.lock()) {
                owners.try_emplace(env.get(), it->second);
            }
        }
        else if (symbol->kind == Symbol::Kind::Class) {
            if (const auto klass = m_classes.find(symbol->classId); klass != m_classes.end() && klass->second.scope) {
                owners.try_emplace(klass->second.scope.get(), it->second);
            }
        }
    }

    for (const auto& [symbol, scopeIndex] : m_recorder.m_symbols) {
        const auto it = m_ids.find(symbol);

        if (it == m_ids.end()) {
            continue;
        }

        auto& info = m_model->mutableSymbol(it->second);

        if (const auto owner = owners.find(m_recorder.m_scopes[scopeIndex].env.get()); owner != owners.end()) {
            info.container = owner->second;
        }

        if (symbol->kind == Symbol::Kind::Namespace || symbol->kind == Symbol::Kind::Enum) {
            if (const auto env = symbol->namespaceEnv.lock()) {
                if (const auto scope = m_recorder.m_scopeIndex.find(env.get());
                    scope != m_recorder.m_scopeIndex.end()) {
                    info.members = scope->second;
                    const auto& ranges = m_model->scopes().at(scope->second).ranges;

                    if (info.kind == SymbolInfo::Kind::Module && !ranges.empty()) {
                        info.moduleFile = ranges.front().fileId;
                    }
                }
            }
        }
        else if (symbol->kind == Symbol::Kind::Class) {
            if (const auto klass = m_classes.find(symbol->classId); klass != m_classes.end() && klass->second.scope) {
                info.members = m_recorder.m_scopeIndex.at(klass->second.scope.get());
            }
        }
        else if (symbol->kind == Symbol::Kind::Field && info.container) {
            // The type of a field is in its class.
            const auto& owner = m_model->symbol(*info.container);

            for (const auto& [id, klass] : m_classes) {
                if (owner.type && klass.type == *owner.type) {
                    if (const auto index = klass.fieldIndex(info.name)) {
                        info.type = shownType(klass.fields[*index]);
                    }
                }
            }
        }
        else if (symbol->kind == Symbol::Kind::Alias && symbol->aliasScope) {
            if (const auto* target = symbol->aliasScope->findName(symbol->aliasTarget)) {
                if (const auto found = m_ids.find(target); found != m_ids.end()) {
                    info.target = found->second;
                }
            }
        }
    }
}

void SemanticRecorder::Builder::addLabels()
{
    // The labels of the loops (T37): not names of a scope.
    for (const auto& label : m_recorder.m_labels) {
        SymbolInfo info;
        info.kind = SymbolInfo::Kind::Label;
        info.name = label->lexeme().toString();
        info.qualifiedName = info.name;
        info.declaration = label->span();
        m_labels[label.get()] = m_model->addSymbol(std::move(info)).id;
    }
}

void SemanticRecorder::Builder::addDeclarations()
{
    // The occurrences of the declarations.
    for (const auto& symbol : m_model->symbols()) {
        if (symbol.declaration) {
            m_model->addOccurrence(SemanticModel::Occurrence{
                *symbol.declaration, symbol.id, SemanticModel::Occurrence::Role::Declaration});
        }
    }
}

void SemanticRecorder::Builder::buildComponents()
{
    // U19: the components, and the object that `#[container(content)]` names.
    std::vector<SemanticModel::Occurrence> containers;

    for (std::size_t file = 0; file < m_input.statements.size(); ++file) {
        if (!m_input.statements[file]) {
            continue;
        }

        forEachComponent(*m_input.statements[file], [&](const ComponentStmt& component) {
            const auto fileId = component.name()->span().fileId;
            const auto end = fileId >= 0 && static_cast<std::size_t>(fileId) < m_model->sources().size()
                                 ? m_model->sources()[static_cast<std::size_t>(fileId)].text().length()
                                 : component.span().end;
            auto tree = TreeBuilder::build(component, end);

            for (const auto& symbol : m_model->symbols()) {
                if (symbol.kind == SymbolInfo::Kind::Class && symbol.declaration == tree.nameSpan) {
                    tree.symbol = symbol.id;
                    tree.objects.front().type = symbol.type;
                }
            }

            for (const auto& attribute : component.attributes()) {
                if (attribute.fullName() != "container" || attribute.arguments.empty() ||
                    !attribute.arguments.front().value || !tree.symbol) {
                    continue;
                }

                const auto& name = *attribute.arguments.front().value;
                const auto members = m_model->symbol(*tree.symbol).members;

                for (const auto id : members ? m_model->scopes()[*members].symbols : std::vector<std::size_t>{}) {
                    if (m_model->symbol(id).kind == SymbolInfo::Kind::Object &&
                        m_model->symbol(id).name == name.lexeme().toString()) {
                        containers.push_back(SemanticModel::Occurrence{name.span(), id, Role::Read});
                    }
                }
            }

            m_components.push_back(std::move(tree));
        });
    }

    for (const auto& container : containers) {
        m_model->addOccurrence(container);
    }
}

void SemanticRecorder::Builder::addUses()
{
    // T63: a default value of a base class analyzed again in the generated `init` of a subclass: once.
    std::set<std::tuple<int32_t, int32_t, int32_t, SemanticModel::SymbolId, int>> added;

    for (const auto& use : m_recorder.m_uses) {
        std::optional<SemanticModel::SymbolId> id;

        if (use.label) {
            if (const auto it = m_labels.find(use.label); it != m_labels.end()) {
                id = it->second;
            }
        }
        else if (const auto it = m_ids.find(use.symbol); it != m_ids.end()) {
            id = it->second;
        }

        // The code that the compiler generates at a declaration (the assignments of the fields in `init`); T63: the
        // nodes of the hidden methods of the default values have empty spans.
        if ((id && m_model->symbol(*id).declaration == use.span) || use.span.length() == 0) {
            continue;
        }

        if (id &&
            added.emplace(use.span.start, use.span.end, use.span.fileId, *id, static_cast<int>(use.role)).second) {
            SemanticModel::Occurrence occurrence{use.span, *id, use.role};

            // U19: the name of a handler.
            if (const auto& symbol = m_model->symbol(*id);
                symbol.kind == SymbolInfo::Kind::Signal || symbol.kind == SymbolInfo::Kind::Property) {
                const auto written = sourceText(use.span);

                for (const auto spelling : {SemanticModel::Occurrence::Spelling::Handler,
                                            SemanticModel::Occurrence::Spelling::ChangeHandler}) {
                    auto other = occurrence;
                    other.spelling = spelling;

                    if (written != symbol.name && written == other.written(symbol.name)) {
                        occurrence = other;
                    }
                }
            }

            m_model->addOccurrence(occurrence);
        }
    }
}

void SemanticRecorder::Builder::addComponents()
{
    // U19: the classes of the objects, by the symbols that their names are.
    for (auto& tree : m_components) {
        for (auto& object : tree.objects) {
            if (object.type || object.classSpan.length() == 0) {
                continue;
            }

            for (const auto& occurrence : m_model->occurrences()) {
                if (occurrence.span.fileId == object.classSpan.fileId && occurrence.span.end == object.classSpan.end) {
                    const auto& symbol = m_model->resolve(m_model->symbol(occurrence.symbol));

                    if (symbol.kind == SymbolInfo::Kind::Class) {
                        object.type = symbol.type;
                    }
                }
            }
        }

        m_model->addComponent(std::move(tree));
    }
}

void SemanticRecorder::Builder::addCalls()
{
    for (std::size_t i = 0; i < m_recorder.m_calls.size(); ++i) {
        for (std::size_t j = 0; j < m_recorder.m_calls[i].signatures.size(); ++j) {
            m_recorder.m_calls[i].signatures[j].documentation = m_recorder.m_callDeclarations[i][j]
                                                                    ? documentation(m_recorder.m_callDeclarations[i][j])
                                                                    : m_recorder.m_callNativeDocumentation[i][j];
            // T63: the default values, as written.
            auto& parameters = m_recorder.m_calls[i].signatures[j].parameters;
            const auto& spans = m_recorder.m_callDefaults[i][j];

            for (std::size_t k = 0; k < parameters.size() && k < spans.size(); ++k) {
                if (spans[k]) {
                    parameters[k].defaultValue = sourceText(*spans[k]);
                }
            }
        }

        m_model->addCall(std::move(m_recorder.m_calls[i]));
    }
}

std::shared_ptr<SemanticModel> SemanticRecorder::finish(Input input, const ClassTable& classes, const EnumTable& enums)
{
    return Builder(*this, std::move(input), classes, enums).build();
}
