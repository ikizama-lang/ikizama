// Compiler: the libraries (T28): what a program exports, the compiled and the native ones that it imports.
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>

#include <algorithm>
#include <utility>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

void Compiler::collectExports(const Environment& mainScope)
{
    const auto& prefix = mainScope.prefix();
    const auto& symbols = m_env->symbols();
    // A member of an exported namespace is exported (T26).
    const auto inExportedNamespace = [&](const RawString& name) {
        for (auto separator = name.find("::"); separator != RawString::npos;
             separator = name.find("::", separator + 2)) {
            const auto it = symbols.find(prefix + name.substr(0, separator));

            if (it != symbols.end() && it->second.kind == Symbol::Kind::Namespace && it->second.exported) {
                return true;
            }
        }

        return false;
    };

    // U19: the documentation of what a library declares, by name (Function::documentation()).
    Function::Documentation documentation;
    const auto document = [&](const std::shared_ptr<Token>& token, const RawString& name) {
        if (m_documentation && !m_libraryName.empty()) {
            if (const auto it = m_documentation->find(token.get()); it != m_documentation->end()) {
                documentation[name] = it->second;
            }
        }
    };
    // T34b: the deprecation of a declaration, as the compiled libraries keep it.
    const auto deprecationOf = [this](const Token* name) -> std::optional<Function::Deprecation> {
        if (const auto* deprecation = m_deprecations.find(name)) {
            return Function::Deprecation{deprecation->note, deprecation->since};
        }

        return std::nullopt;
    };
    // T78a: the attributes of the native modules written before a declaration.
    const auto attributesOf = [this](const Token* name) {
        const auto it = m_moduleAttributeValues.find(name);
        return it == m_moduleAttributeValues.end() ? std::vector<Function::Attribute>{} : it->second;
    };
    // T63: the names of the parameters of a function and whether they have a default value (without `this`).
    const auto parametersOf = [](const FunDeclarationStmt* function, std::size_t offset) {
        std::vector<Function::Parameter> parameters;

        if (function && function->parameters()) {
            for (std::size_t i = offset; i < function->parameters()->size(); ++i) {
                parameters.push_back(
                    Function::Parameter{semantic::nameOf((*function->parameters())[i].first), function->hasDefault(i)});
            }
        }

        return parameters;
    };
    // T28: the exported classes, with their exported names.
    std::map<RawString, RawString> exportedClasses;

    for (const auto& [key, symbol] : symbols) {
        if (symbol.kind != Symbol::Kind::Class || !key.starts_with(prefix)) {
            continue;
        }

        const auto name = key.substr(prefix.size());

        if (!name.starts_with("$") && !name.starts_with("%") && (symbol.exported || inExportedNamespace(name))) {
            exportedClasses[symbol.classId] = name;
        }
    }

    // T28b: the exported enums, with their exported names.
    std::map<RawString, RawString> exportedEnums;

    for (const auto& [key, symbol] : symbols) {
        if (symbol.kind != Symbol::Kind::Enum || !key.starts_with(prefix)) {
            continue;
        }

        const auto name = key.substr(prefix.size());

        if (!name.starts_with("$") && !name.starts_with("%") && (symbol.exported || inExportedNamespace(name))) {
            exportedEnums[symbol.enumId] = name;
        }
    }

    std::vector<Function::Export> exports;

    for (const auto& [key, symbol] : symbols) {
        // T61: the static members of the exported classes (the public ones; a library also the protected ones, for the
        // subclasses of its importers), named by the exported name of the class (the key has the unique name of the
        // class: `%geo::Point::origin` in a library).
        if (!symbol.staticOf.empty()) {
            const auto klass = exportedClasses.find(symbol.staticOf);
            const bool visible = symbol.visibility == Function::Visibility::Public ||
                                 (symbol.visibility == Function::Visibility::Protected && !m_libraryName.empty());
            if (klass == exportedClasses.end() || !visible || !symbol.type ||
                !key.starts_with(symbol.staticOf + "::")) {
                continue;
            }

            const auto kind = symbol.kind == Symbol::Kind::Function   ? Function::Export::Kind::Function
                              : symbol.kind == Symbol::Kind::Constant ? Function::Export::Kind::Constant
                                                                      : Function::Export::Kind::Variable;
            auto e = Function::Export{klass->second + "::" + key.substr(symbol.staticOf.size() + 2),
                                      symbol.stackIndex,
                                      kind,
                                      *symbol.type,
                                      deprecationOf(symbol.declToken.get()),
                                      kind == Function::Export::Kind::Function ? parametersOf(symbol.function, 0)
                                                                               : std::vector<Function::Parameter>{}};
            e.staticVisibility = symbol.visibility;
            e.attributes = attributesOf(symbol.declToken.get());
            document(symbol.declToken, e.name);
            exports.push_back(std::move(e));
            continue;
        }

        if (!key.starts_with(prefix)) {
            continue;
        }

        const auto name = key.substr(prefix.size());

        // The other modules (`$1::`) and the libraries (`%io::`).
        if (name.starts_with("$") || name.starts_with("%") || !symbol.type) {
            continue;
        }

        Function::Export::Kind kind;

        switch (symbol.kind) {
            case Symbol::Kind::Variable:
                kind = Function::Export::Kind::Variable;
                break;
            case Symbol::Kind::Constant:
                kind = Function::Export::Kind::Constant;
                break;
            case Symbol::Kind::Function:
                if (symbol.function && symbol.function->isMethod()) {
                    continue;
                }

                kind = Function::Export::Kind::Function;
                break;
            default:
                continue;
        }

        if (symbol.exported || inExportedNamespace(name)) {
            exports.push_back(Function::Export{name,
                                               symbol.stackIndex,
                                               kind,
                                               *symbol.type,
                                               deprecationOf(symbol.declToken.get()),
                                               kind == Function::Export::Kind::Function
                                                   ? parametersOf(symbol.function, 0)
                                                   : std::vector<Function::Parameter>{}});
            exports.back().attributes = attributesOf(symbol.declToken.get());
            document(symbol.declToken, name);
        }
    }

    // Sorted by name.
    std::sort(exports.begin(), exports.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    m_function->setExports(std::move(exports));

    // T78a: what the program assumes of the native modules it imports (checked when a .ikb is read).
    Function::HostTypes host;

    for (const auto& [id, klass] : m_classes) {
        // T78b: also a generic class, with its bases as types.
        if (klass.host && (!klass.host->ancestors().empty() || klass.host->isGeneric())) {
            host.classes.push_back(Function::HostTypes::Class{
                id, klass.host->ancestorSignatures(), klass.host->typeParameterSignatures()});
        }
    }

    for (const auto& [id, enumeration] : m_enums) {
        if (enumeration.native) {
            host.enums.push_back(Function::HostTypes::Enum{id, enumeration.members});
        }
    }

    m_function->hostTypes() = std::move(host);

    std::vector<Function::ClassExport> classes;
    std::vector<std::optional<Span>> classSpans;

    for (const auto& [id, klass] : m_classes) {
        if (!klass.declaration) {
            continue;
        }

        Function::ClassExport c;

        if (const auto it = exportedClasses.find(id); it != exportedClasses.end()) {
            c.name = it->second;
        }

        c.id = id;
        c.shown = klass.type.className();
        // T34.
        c.base = klass.base;
        c.isAbstract = klass.isAbstract;
        c.classSlot = klass.objectSymbol ? klass.objectSymbol->stackIndex : 0;
        c.deprecation = deprecationOf(klass.declaration->name().get());
        c.attributes = attributesOf(klass.declaration->name().get());
        // T34c.
        c.derives = constraintBits(klass.derives);
        c.implements = constraintBits(klass.implements);
        c.operators = operatorBits(klass.implements);
        // T35.
        c.typeParameters = klass.typeParameters;
        c.baseType = klass.baseType;
        c.isComponent = klass.isComponent;

        for (const auto& field : klass.fields) {
            if (field.owner != id) {
                continue; // a field of a base class
            }

            if (!field.type) {
                throw InternalCompilerError("code generation", "a field without a type in a compiled class");
            }

            c.fields.push_back(Function::ClassExport::Field{field.name,
                                                            *field.type,
                                                            field.visibility,
                                                            deprecationOf(field.token.get()),
                                                            field.isConst,
                                                            attributesOf(field.token.get()),
                                                            field.component,
                                                            field.signalParameters});
            document(field.token, id + "." + field.name);
        }

        document(klass.declaration->name(), id);

        for (const auto& [methodName, method] : klass.methods) {
            document(method->name(), id + "." + methodName);
            const auto flags =
                klass.methodFlags.contains(methodName) ? klass.methodFlags.at(methodName) : ClassInfo::MethodFlags{};
            if (flags.isAbstract) {
                // No function: only its type (`this` first).
                std::vector<Type> parameters;

                for (const auto& [token, type] : *method->parameters()) {
                    parameters.push_back(type);
                }

                // T35: a generic method.
                auto type = method->typeParameterTypes().empty()
                                ? Type::function(std::move(parameters), method->returnType())
                                : Type::genericFunction(
                                      method->typeParameterTypes(), std::move(parameters), method->returnType());
                c.methods.push_back(Function::ClassExport::Method{methodName,
                                                                  0,
                                                                  std::move(type),
                                                                  flags.visibility,
                                                                  true,
                                                                  deprecationOf(method->name().get()),
                                                                  parametersOf(method, 1),
                                                                  attributesOf(method->name().get())});
                continue;
            }

            const auto* symbol = klass.scope->findMember(methodName, false);

            if (!symbol || !symbol->type) {
                throw InternalCompilerError("code generation", "a method without its function");
            }

            c.methods.push_back(Function::ClassExport::Method{methodName,
                                                              symbol->stackIndex,
                                                              *symbol->type,
                                                              flags.visibility,
                                                              false,
                                                              deprecationOf(method->name().get()),
                                                              parametersOf(method, 1),
                                                              attributesOf(method->name().get())});
        }

        classes.push_back(std::move(c));
        classSpans.push_back(klass.declaration->name() ? std::optional(klass.declaration->name()->span())
                                                       : std::nullopt);
    }

    // T53b: what the top level declares, which a program compiled again must keep to replace this one while it runs.
    Function::Layout layout;

    for (const auto& [key, symbol] : symbols) {
        if (symbol.library || symbol.moduleAlias || !symbol.type) {
            continue;
        }

        Function::Layout::Global::Kind kind;

        switch (symbol.kind) {
            case Symbol::Kind::Variable:
                kind = Function::Layout::Global::Kind::Variable;
                break;
            case Symbol::Kind::Constant:
                if (symbol.constantValue) {
                    continue; // folded into the code that uses it
                }

                kind = Function::Layout::Global::Kind::Constant;
                break;
            case Symbol::Kind::Function:
                kind = Function::Layout::Global::Kind::Function;
                break;
            default:
                continue;
        }

        layout.globals.push_back(
            Function::Layout::Global{key,
                                     symbol.stackIndex,
                                     kind,
                                     *symbol.type,
                                     symbol.declToken ? std::optional(symbol.declToken->span()) : std::nullopt});
    }

    std::sort(
        layout.globals.begin(), layout.globals.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    // T44f: the tests of the main file (whose tests the runner runs: the ones of its modules run when they are tested).
    for (const auto& [key, symbol] : symbols) {
        const auto test = symbol.declToken ? m_tests.find(symbol.declToken.get()) : m_tests.end();

        if (symbol.kind != Symbol::Kind::Function || test == m_tests.end() || symbol.declToken->span().fileId != 0) {
            continue;
        }

        const auto shown = key.starts_with("$") ? key.substr(key.find("::") + 2) : key;
        layout.tests.push_back(Function::Layout::Test{
            key, test->second.name.empty() ? shown : test->second.name, symbol.declToken->span()});
    }

    std::sort(layout.tests.begin(), layout.tests.end(), [](const auto& a, const auto& b) {
        return a.span.start < b.span.start;
    });

    for (const auto& [id, info] : m_enums) {
        RawString shape = info.descriptor();

        if (info.layout) {
            // The types of the fields too.
            for (const auto& variant : info.layout->variants) {
                shape += "\n" + variant.name + ":";

                for (const auto& type : variant.fieldTypes) {
                    shape += " " + type.structuralString();
                }
            }
        }

        const auto* name = info.declaration ? info.declaration->name().get() : nullptr;
        layout.enums.push_back(
            Function::Layout::Enum{id, std::move(shape), name ? std::optional(name->span()) : std::nullopt});
    }

    // T28b: the enums of the compiled libraries whose values or variants the code uses.
    for (const auto& [id, info] : m_enums) {
        if (info.library && info.used) {
            m_function->imports().enums.push_back(
                Function::Imports::Enum{*info.library, id, enumExportOf(info, deprecationOf).shape()});
        }
    }

    if (m_libraryName.empty()) {
        layout.classes = std::move(classes);
        layout.classSpans = std::move(classSpans);
        m_function->setLayout(std::move(layout));
        return;
    }

    layout.classes = classes;
    layout.classSpans = std::move(classSpans);
    m_function->setLayout(std::move(layout));
    m_function->setClasses(std::move(classes));
    // T28b: the enums declared by the library (sorted by id: the order of the table).
    std::vector<Function::EnumExport> enums;

    for (const auto& [id, info] : m_enums) {
        if (!info.declaration) {
            continue; // of the host or of another library
        }

        auto e = enumExportOf(info, deprecationOf);

        if (const auto it = exportedEnums.find(id); it != exportedEnums.end()) {
            e.name = it->second;
        }

        document(info.declaration->name(), id);

        for (const auto& member : info.declaration->members()) {
            document(member.name, id + "." + semantic::nameOf(member.name));
        }

        enums.push_back(std::move(e));
    }

    m_function->setEnums(std::move(enums));
    m_function->setDocumentation(std::move(documentation));
}

std::uint32_t Compiler::linkLibrary(const std::shared_ptr<const BytecodeReader::Program>& library,
                                    const std::shared_ptr<Token>& at)
{
    auto& libraries = m_function->imports().libraries;
    const auto& info = *library->library;

    for (std::size_t i = 0; i < libraries.size(); ++i) {
        if (libraries[i].name == info.name) {
            return static_cast<std::uint32_t>(i);
        }
    }

    libraries.push_back(Function::Imports::Library{info.name, info.version});
    const auto index = static_cast<std::uint32_t>(libraries.size() - 1);

    const auto tokenOf = [&at](const RawString& name) {
        return std::make_shared<Token>(
            Token::TokenType::IDENTIFIER, at->line(), at->column(), at->span().start, Variant(name), at->span());
    };

    // T28b: its enums.
    for (const auto& e : library->script->enums()) {
        declareLibraryEnum(e, index, library->script->documentation(), at);
    }

    for (const auto& c : library->script->classes()) {
        if (m_classes.contains(c.id)) {
            continue;
        }

        auto& klass = m_classes[c.id];
        klass.id = c.id;
        // T35: a generic class (its type parameters are named by their names in the types of the library).
        klass.typeParameters = c.typeParameters;
        klass.generics->typeParameters = c.typeParameters;
        klass.type =
            Type::classType(c.id, Type::shownClassName(c.id), klass.ancestors, klass.constraints, klass.generics)
                .withTypeArguments(c.typeParameters);
        klass.baseType = c.baseType;
        klass.library = index;
        // T34c: its constraints (resolveConstraints() adds the inherited ones).
        klass.derives = constraintsOfBits(c.derives);
        klass.implements = constraintsOfBits(c.implements);

        for (auto& [name, token] : operatorsOfBits(c.operators)) {
            klass.implements.emplace(name, token);
        }

        // T34.
        klass.base = c.base;
        klass.isAbstract = c.isAbstract;
        klass.isComponent = c.isComponent;

        if (c.isComponent) {
            declareComponentClasses();
        }

        // T78c: a class of the host as its base (the script may not import its module).
        if (const auto* host = m_natives && !c.base.empty() ? m_natives->findClass(c.base) : nullptr) {
            declareHostClass(*host);
        }

        klass.scope = std::make_shared<Environment>(m_env, c.id + "::", m_env.get());
        m_namespaceScopes.push_back(klass.scope);

        if (m_recorder) {
            m_recorder->scope(klass.scope, SemanticRecorder::ScopeKind::Class, std::nullopt);
        }

        // T34b: the deprecated members, under the tokens made for their names.
        const auto deprecateMember = [this](const Token* name,
                                            const std::optional<Function::Deprecation>& deprecation,
                                            const std::string& what) {
            if (deprecation) {
                deprecate(name, Deprecation{what, deprecation->note, deprecation->since, std::nullopt, std::nullopt});
            }
        };
        const auto shown = Type::shownClassName(c.id);

        for (const auto& field : c.fields) {
            klass.fields.push_back(ClassInfo::Field{field.name,
                                                    field.type,
                                                    tokenOf(field.name),
                                                    std::nullopt,
                                                    nullptr,
                                                    c.id,
                                                    field.visibility,
                                                    field.isConst,
                                                    field.component,
                                                    field.signalParameters,
                                                    false});
            documented(library->script->documentation(), klass.fields.back().token.get(), c.id + "." + field.name);

            // U35: its attributes, for the tools.
            if (!field.attributes.empty()) {
                m_moduleAttributeValues[klass.fields.back().token.get()] = field.attributes;
            }

            deprecateMember(
                klass.fields.back().token.get(), field.deprecation, "field `" + shown + "." + field.name + "`");
        }

        // The methods: declarations without a body (for the types), whose functions are names of the library.
        for (const auto& method : c.methods) {
            auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();
            const auto& types = method.type.parameters();
            // T63: with their names and default values (a file before 4.4 has none: `p1`, ...).
            std::vector<bool> defaults{false};

            for (std::size_t i = 0; i < types.size(); ++i) {
                const bool known = i > 0 && method.parameters.size() + 1 == types.size();
                parameters->emplace_back(tokenOf(i == 0  ? RawString("this")
                                                 : known ? method.parameters[i - 1].name
                                                         : "p" + std::to_string(i)),
                                         types[i]);
                if (i > 0) {
                    defaults.push_back(known && method.parameters[i - 1].hasDefault);
                }
            }

            auto declaration = std::make_shared<FunDeclarationStmt>(
                tokenOf(method.name), parameters, method.type.returnType(), nullptr);
            declaration->setDeclaredDefaults(std::move(defaults));
            declaration->setMethodOf(c.id, method.name == "init");
            // T67: of the constructor and of an abstract method, whose signature is told from the declaration.
            documented(library->script->documentation(), declaration->name().get(), c.id + "." + method.name);
            // T35: a generic method.
            declaration->setTypeParameterTypes(method.type.typeParameters());

            if (method.name.starts_with("$")) {
                declaration->setIsDefaultsMethod();
            }

            deprecateMember(declaration->name().get(),
                            method.deprecation,
                            method.name == "init" ? "constructor of `" + shown + "`"
                                                  : "method `" + shown + "." + method.name + "`");
            m_generatedMethods.push_back(declaration);
            klass.methods[method.name] = declaration.get();
            klass.methodFlags[method.name] = ClassInfo::MethodFlags{method.visibility, method.isAbstract, false};

            if (method.isAbstract) {
                continue; // no function
            }

            if (auto* symbol =
                    klass.scope->define(Symbol::Kind::Function, tokenOf(method.name), method.type, 0).symbol) {
                documented(library->script->documentation(), symbol->declToken.get(), c.id + "." + method.name);
                symbol->function = declaration.get();
                symbol->used = true;
                symbol->exported = true;
                symbol->external = std::make_shared<ExternalName>(ExternalName{
                    m_function, index, c.id + "::" + method.name, Function::Export::Kind::Method, method.type, {}});
                m_libraryTypedSymbols.push_back(symbol);
            }
        }

        // T63: the hidden methods of the default values.
        for (const auto& [methodName, method] : klass.methods) {
            if (methodName.starts_with("$")) {
                if (const auto it = klass.methods.find(methodName.substr(1)); it != klass.methods.end()) {
                    it->second->setDefaultsMethod(method);
                }
            }
        }
    }

    // The classes of the libraries it imports can appear in its types.
    if (m_libraryLoader) {
        for (const auto& dependency : library->script->imports().libraries) {
            std::shared_ptr<const BytecodeReader::Program> loaded;

            try {
                loaded = m_libraryLoader->load(dependency.name);
            } catch (const LibraryLoadError&) {
                // Reported when the program is linked.
            }

            if (loaded) {
                linkLibrary(loaded, at);
            }
        }
    }

    return index;
}

void Compiler::importCompiledLibrary(const std::shared_ptr<Environment>& scope,
                                     const std::shared_ptr<const BytecodeReader::Program>& library,
                                     const std::shared_ptr<Token>& name)
{
    const auto index = linkLibrary(library, name);
    const auto& libraryName = library->library->name;
    auto& libraryScope = m_compiledScopes[libraryName];

    if (!libraryScope) {
        // Like a library of the host (T27): a scope with a prefix that is not a valid name.
        libraryScope = std::make_shared<Environment>(m_env, "%" + libraryName + "::", m_env.get());
        m_namespaceScopes.push_back(libraryScope);

        if (m_recorder) {
            m_recorder->scope(libraryScope, SemanticRecorder::ScopeKind::Library, std::nullopt);
        }

        const auto tokenOf = [&name](const RawString& text) {
            return std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                           name->line(),
                                           name->column(),
                                           name->span().start,
                                           Variant(text),
                                           name->span());
        };
        // The scope of a qualified name (`shapes::area`: the namespace `shapes`, declared when needed) and its last
        // part.
        const auto scopeOf = [&](const RawString& qualified) {
            auto current = libraryScope;
            std::size_t position = 0;

            for (auto separator = qualified.find("::"); separator != RawString::npos;
                 separator = qualified.find("::", position)) {
                const auto part = qualified.substr(position, separator - position);
                const auto* existing = current->findMember(part, false);
                std::shared_ptr<Environment> nested;

                // T61: also a class, for its static members.
                if (existing && (existing->kind == Symbol::Kind::Namespace || existing->kind == Symbol::Kind::Class)) {
                    nested = existing->namespaceEnv.lock();
                }

                if (!nested) {
                    nested = std::make_shared<Environment>(current, current->prefix() + part + "::", m_env.get());
                    m_namespaceScopes.push_back(nested);

                    if (m_recorder) {
                        m_recorder->scope(nested, SemanticRecorder::ScopeKind::Library, std::nullopt);
                    }

                    if (auto* symbol =
                            current->define(Symbol::Kind::Namespace, tokenOf(part), std::nullopt, 0).symbol) {
                        symbol->namespaceEnv = nested;
                        symbol->exported = true;
                        symbol->used = true;
                    }
                }

                current = nested;
                position = separator + 2;
            }

            return std::pair{current, qualified.substr(position)};
        };

        for (const auto& c : library->script->classes()) {
            if (c.name.empty()) {
                continue;
            }

            const auto [memberScope, last] = scopeOf(c.name);

            if (auto* symbol = memberScope->define(Symbol::Kind::Class, tokenOf(last), std::nullopt, 0).symbol) {
                // T34b.
                if (c.deprecation) {
                    deprecate(symbol->declToken.get(),
                              Deprecation{"class `" + libraryName + "::" + c.name + "`",
                                          c.deprecation->note,
                                          c.deprecation->since,
                                          std::nullopt,
                                          std::nullopt});
                }

                documented(library->script->documentation(), symbol->declToken.get(), c.id);

                // U35: its attributes, for the tools (the palette).
                if (!c.attributes.empty()) {
                    m_moduleAttributeValues[symbol->declToken.get()] = c.attributes;
                }

                symbol->classId = c.id;
                symbol->exported = true;
                symbol->used = true;
                // T61: its static members (exports named `Point::origin`).
                symbol->namespaceEnv = m_classes.at(c.id).scope;

                // T34: its class object, a top-level variable of the library.
                if (!c.isAbstract) {
                    const auto type = m_classes.at(c.id).type;
                    symbol->external = std::make_shared<ExternalName>(
                        ExternalName{m_function, index, c.id, Function::Export::Kind::Class, type, {}});
                    m_classes.at(c.id).objectSymbol = symbol;
                }
            }
        }

        // T28b: the exported enums.
        for (const auto& e : library->script->enums()) {
            if (e.name.empty()) {
                continue;
            }

            const auto [memberScope, last] = scopeOf(e.name);

            if (auto* symbol = memberScope->define(Symbol::Kind::Enum, tokenOf(last), std::nullopt, 0).symbol) {
                if (e.deprecation) {
                    deprecate(symbol->declToken.get(),
                              Deprecation{"enum `" + libraryName + "::" + e.name + "`",
                                          e.deprecation->note,
                                          e.deprecation->since,
                                          std::nullopt,
                                          std::nullopt});
                }

                documented(library->script->documentation(), symbol->declToken.get(), e.id);
                symbol->enumId = e.id;
                symbol->namespaceEnv = m_enums.at(e.id).scope;
                symbol->exported = true;
                symbol->used = true;
            }
        }

        for (const auto& e : library->script->exports()) {
            Symbol::Kind kind = Symbol::Kind::Variable;

            switch (e.kind) {
                case Function::Export::Kind::Variable:
                    kind = Symbol::Kind::Variable;
                    break;
                case Function::Export::Kind::Constant:
                    kind = Symbol::Kind::Constant;
                    break;
                case Function::Export::Kind::Function:
                    kind = Symbol::Kind::Function;
                    break;
                case Function::Export::Kind::Method:
                case Function::Export::Kind::Class:
                    continue;
            }

            const auto [memberScope, last] = scopeOf(e.name);

            if (auto* symbol = memberScope->define(kind, tokenOf(last), e.type, 0).symbol) {
                // T34b.
                if (e.deprecation) {
                    const std::string kindName = kind == Symbol::Kind::Function   ? "function"
                                                 : kind == Symbol::Kind::Constant ? "constant"
                                                                                  : "variable";
                    deprecate(symbol->declToken.get(),
                              Deprecation{kindName + " `" + libraryName + "::" + e.name + "`",
                                          e.deprecation->note,
                                          e.deprecation->since,
                                          std::nullopt,
                                          std::nullopt});
                }

                documented(library->script->documentation(), symbol->declToken.get(), e.name);
                symbol->exported = true;
                symbol->used = true;
                symbol->initialized = true;

                // T61: a static member of a class, declared in the scope of its members.
                if (e.staticVisibility && memberScope->prefix().size() > 2) {
                    symbol->staticOf = memberScope->prefix().substr(0, memberScope->prefix().size() - 2);
                    symbol->visibility = *e.staticVisibility;
                }

                symbol->external =
                    std::make_shared<ExternalName>(ExternalName{m_function, index, e.name, e.kind, e.type, {}});
                m_libraryTypedSymbols.push_back(symbol);

                // T63: a declaration without a body, for the names of the parameters and their default values.
                if (kind == Symbol::Kind::Function && e.type.isFunction() &&
                    e.parameters.size() == e.type.parameters().size()) {
                    auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();
                    std::vector<bool> defaults;

                    for (std::size_t i = 0; i < e.parameters.size(); ++i) {
                        parameters->emplace_back(tokenOf(e.parameters[i].name), e.type.parameters()[i]);
                        defaults.push_back(e.parameters[i].hasDefault);
                    }

                    auto declaration = std::make_shared<FunDeclarationStmt>(
                        symbol->declToken, parameters, e.type.returnType(), nullptr);
                    declaration->setDeclaredDefaults(std::move(defaults));
                    symbol->function = declaration.get();
                    m_generatedMethods.push_back(std::move(declaration));
                }
            }
        }
    }

    const auto definition = scope->define(Symbol::Kind::Namespace, name, std::nullopt, 0);

    if (definition.symbol) {
        definition.symbol->namespaceEnv = libraryScope;
        definition.symbol->moduleAlias = true;
        definition.symbol->library = true;
        definition.symbol->used = true;
    }
    else {
        report(semantic::redefinition(name, *definition.previous));
    }
}

void Compiler::useClassLayoutOf(const Expr& object)
{
    const auto& type = object.analyzedType();

    if (type && type->isClass()) {
        if (const auto it = m_classes.find(type->classId()); it != m_classes.end()) {
            useClassLayout(it->second);
        }
    }
}

void Compiler::useClassLayout(const ClassInfo& klass)
{
    if (!klass.library || klass.layoutUsed) {
        return;
    }

    Function::Imports::Class used{*klass.library, klass.id, {}, {}};

    for (const auto& field : klass.fields) {
        used.fields.push_back(Function::ClassExport::Field{field.name, field.type.value_or(Type())});
    }

    // T34: the table of the methods (the calls use its indexes, the subclasses extend it).
    for (const auto& method : klass.vtable) {
        std::vector<Type> parameters;

        for (const auto& [token, type] : *method.declaration->parameters()) {
            parameters.push_back(type);
        }

        // T35: a generic method.
        const auto& typeParameters = method.declaration->typeParameterTypes();
        used.methods.push_back(Function::ClassExport::Field{
            method.name,
            typeParameters.empty()
                ? Type::function(std::move(parameters), method.declaration->returnType())
                : Type::genericFunction(typeParameters, std::move(parameters), method.declaration->returnType())});
    }

    m_function->imports().classes.push_back(std::move(used));
    klass.layoutUsed = true;
}

ClassInfo& Compiler::declareHostClass(const NativeClass& klass)
{
    auto& info = m_classes[klass.qualifiedName()];

    if (!info.host) {
        info.id = klass.qualifiedName();
        info.type = klass.type();
        info.host = &klass;
        info.completed = true;
        info.constraintsResolved = true;
        // T78b: its type parameters (the type of the class shares its generics with the class of the host).
        info.typeParameters = klass.typeParameters();
        info.generics->typeParameters = klass.typeParameters();

        // T78a: its base classes (also of a module that the script does not import: their instances are known by
        // their class). T78b: the base with the type arguments that the class gives it.
        if (const auto* base = klass.baseClass()) {
            info.base = base->qualifiedName();
            *info.ancestors = klass.ancestors();
            info.baseType = klass.ancestorTypes().front();
            declareHostClass(*base);
        }
    }

    return info;
}

void Compiler::importLibrary(const std::shared_ptr<Environment>& scope,
                             const NativeModule& library,
                             const std::shared_ptr<Token>& name)
{
    auto& libraryScope = m_libraryScopes[&library];

    if (!libraryScope) {
        // Like a module: a scope with a prefix that is not a valid name (`%io::`) in the scope of the script.
        libraryScope = std::make_shared<Environment>(m_env, "%" + library.name() + "::", m_env.get());
        m_namespaceScopes.push_back(libraryScope);

        if (m_recorder) {
            m_recorder->scope(libraryScope, SemanticRecorder::ScopeKind::Library, std::nullopt);
        }

        for (const auto& functionName : library.names()) {
            // T44d: a hidden function (`json::$decode`) is called by the code that the compiler generates only.
            if (functionName.starts_with("$")) {
                continue;
            }

            // Declared at the import (the labels of the diagnostics point there).
            const auto token = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                       name->line(),
                                                       name->column(),
                                                       name->span().start,
                                                       Variant(functionName),
                                                       name->span());
            if (auto* symbol = libraryScope->define(Symbol::Kind::Native, token, std::nullopt, 0).symbol) {
                symbol->overloads = library.overloads(functionName);
                symbol->exported = true;
                symbol->used = true;
            }
        }

        // T44a: the constants, folded into their uses (no stack slot).
        for (const auto& [constantName, value] : library.constants()) {
            const auto token = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                       name->line(),
                                                       name->column(),
                                                       name->span().start,
                                                       Variant(constantName),
                                                       name->span());
            if (auto* symbol =
                    libraryScope->define(Symbol::Kind::Constant, token, Type(value.variableType()), 0).symbol) {
                symbol->constantValue = value;
                symbol->initialized = true;
                symbol->exported = true;
                symbol->used = true;

                if (m_recorder) {
                    m_recorder->documented(token.get(), library.constantDocumentation(constantName));
                }
            }
        }

        // T78a: the enums (before the classes, whose members can use them).
        for (const auto& enumName : library.enumNames()) {
            declareNativeEnum(libraryScope, *library.findEnum(enumName), name);
        }

        // T34a: the classes of the host.
        for (const auto& className : library.classNames()) {
            const auto* klass = library.findClass(className);
            const auto token = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                       name->line(),
                                                       name->column(),
                                                       name->span().start,
                                                       Variant(className),
                                                       name->span());
            if (auto* symbol = libraryScope->define(Symbol::Kind::Class, token, std::nullopt, 0).symbol) {
                symbol->classId = klass->qualifiedName();
                symbol->exported = true;
                symbol->used = true;
                auto& info = declareHostClass(*klass);
                // T61: its static functions and constants, in the scope of its members.
                info.scope = std::make_shared<Environment>(libraryScope, "%" + info.id + "::", m_env.get());
                m_namespaceScopes.push_back(info.scope);

                if (m_recorder) {
                    m_recorder->scope(info.scope, SemanticRecorder::ScopeKind::Class, std::nullopt);
                }

                symbol->namespaceEnv = info.scope;
                const auto memberToken = [&](const RawString& member) {
                    return std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                   name->line(),
                                                   name->column(),
                                                   name->span().start,
                                                   Variant(member),
                                                   name->span());
                };

                for (const auto& member : klass->staticNames()) {
                    // T82: `$fromJson`, called by the code that the compiler generates only.
                    if (member.starts_with("$")) {
                        continue;
                    }

                    if (auto* function =
                            info.scope->define(Symbol::Kind::Native, memberToken(member), std::nullopt, 0).symbol) {
                        function->overloads = klass->staticOverloads(member);
                        function->staticOf = info.id;
                        function->exported = true;
                        function->used = true;
                    }
                }

                for (const auto& [member, value] : klass->constants()) {
                    if (auto* constant =
                            info.scope
                                ->define(Symbol::Kind::Constant, memberToken(member), Type(value.variableType()), 0)
                                .symbol) {
                        constant->constantValue = value;
                        constant->initialized = true;
                        constant->staticOf = info.id;
                        constant->exported = true;
                        constant->used = true;

                        if (m_recorder) {
                            m_recorder->documented(constant->declToken.get(), klass->constantDocumentation(member));
                        }
                    }
                }
            }
        }
    }

    const auto definition = scope->define(Symbol::Kind::Namespace, name, std::nullopt, 0);

    if (definition.symbol) {
        definition.symbol->namespaceEnv = libraryScope;
        definition.symbol->moduleAlias = true;
        definition.symbol->library = true;
        definition.symbol->used = true;
    }
    else {
        report(semantic::redefinition(name, *definition.previous));
    }
}

Variant Compiler::visit(const ImportStmt& stmt)
{
    if (m_tolerant) {
        return Variant(); // not at the top level (E0111)
    }

    // Imports are resolved by compileProgram() (pipeline.h) and skipped by flattenNamespaces().
    throw InternalCompilerError("code generation",
                                "the import of `" + labelName(stmt.path()) + "` reached the code generation");
}

Variant Compiler::visit(const UseStmt& stmt)
{
    // The name was declared by flattenNamespaces() (before the functions: they can use it). Here, in the order of the
    // source, the target must exist; the analysis of the qualified name reports why it does not.
    if (const auto* target = m_env->findName(semantic::nameOf(stmt.path()))) {
        // T34b.
        m_deprecations.use(*stmt.path(), target->declToken.get(), *m_diagnostics);
    }

    if (const auto* target = m_env->findName(semantic::nameOf(stmt.path())); target && m_recorder) {
        m_recorder->name(*stmt.path(), target, SemanticRecorder::Role::Read, [this](const std::string& prefix) {
            return m_env->findName(prefix);
        });
    }

    if (!m_env->findName(semantic::nameOf(stmt.path()))) {
        const auto errorsBefore = m_diagnostics->errorCount();
        std::ignore =
            ExpressionAnalyzer(m_env, m_currentContext, *m_diagnostics, &m_classes).analyze(VariableExpr(stmt.path()));
        if (m_diagnostics->errorCount() == errorsBefore && !m_tolerant) {
            throw InternalCompilerError("code generation",
                                        "the target of `use " + semantic::nameOf(stmt.path()) + "` is not found",
                                        stmt.path());
        }
    }

    return Variant();
}
