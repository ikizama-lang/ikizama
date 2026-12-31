// ExpressionAnalyzer: the names (what they are, and the help for the ones not found) and the assignments to them.
#include <ikizama/core/compiler/expressionanalyzer.h>

#include <ikizama/core/compiler/foreign.h>

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

// T84: `Color.Red`, `io.println(...)`: a name that is not an object is followed by `::`.
void ExpressionAnalyzer::explainDot(Diagnostic& diagnostic, const std::shared_ptr<Token>& name) const
{
    if (!m_accessed || m_accessed->object()->span() != name->span()) {
        return;
    }

    const auto member = nameOf(m_accessed->name());
    diagnostic.help.clear();
    diagnostic.help.push_back("its members are reached with `::`: " + quoted(nameOf(name) + "::" + member));
    diagnostic.fixes.push_back(
        Fix{"change `.` to `::`",
            {FixEdit{Span{name->span().end, m_accessed->name()->span().start, name->span().fileId}, "::", "."}},
            Fix::Safety::Safe});
}

// T84: a name that is not declared and is known in other languages, or is a function of a library.
void ExpressionAnalyzer::explainName(Diagnostic& diagnostic,
                                     const std::shared_ptr<Token>& name,
                                     const Expr* context,
                                     bool inMethod) const
{
    const auto* call = context && context->type() == Expr::Type::CALL ? static_cast<const CallExpr*>(context) : nullptr;
    const auto text = nameOf(name);

    if (text == "self" && inMethod) {
        foreign::explain(diagnostic, text, foreign::Name{"this", {}}, name->span());
        return;
    }

    // `{x: 1}`: the keys of an object of JavaScript.
    if (m_mapKey && m_mapKey->span() == name->span()) {
        diagnostic.help.clear();
        diagnostic.fixes.clear();
        diagnostic.help.push_back("a key that is a text is written between quotes: `\"" + text + "\"`");
        diagnostic.fixes.push_back(
            Fix::replace("write `\"" + text + "\"`", name->span(), text, "\"" + text + "\"", Fix::Safety::Safe));
        return;
    }

    const auto knownType = foreign::type(text);

    // T68: `heap<int>()`, `set([1, 2])`: the containers have no constructor, their values are literals.
    if (const auto* container = call ? foreign::container(knownType ? knownType->replacement : text) : nullptr;
        container && (text != "map" || !call->arguments() || call->arguments()->empty())) {
        diagnostic.help.clear();
        diagnostic.fixes.clear();
        diagnostic.help.push_back(container->help);

        if ((!call->arguments() || call->arguments()->empty()) && m_expected) {
            diagnostic.fixes.push_back(Fix{
                "write " + quoted(container->empty), {FixEdit{call->span(), container->empty, {}}}, Fix::Safety::Safe});
        }

        return;
    }

    if (call) {
        if (const auto known = foreign::function(text)) {
            if (known->replacement.empty() || known->replacement == "error" || known->replacement == "!") {
                foreign::explain(diagnostic, text, *known, name->span());
                return;
            }

            // `len(xs)`: a method of the value.
            diagnostic.help.clear();
            diagnostic.fixes.clear();
            diagnostic.help.push_back("in Ikizama it is a method of the value: `value." + known->replacement + "()`");

            if (call->arguments() && call->arguments()->size() == 1 && !call->hasNamedArguments()) {
                const auto& value = *call->arguments()->front();
                const auto method = semantic::callOn(value, known->replacement, known->safety);
                const bool simple = method.edits.size() == 1;
                diagnostic.fixes.push_back(Fix{
                    "write " + quoted("." + known->replacement + "()"),
                    {FixEdit{Span{name->span().start, value.span().start, name->span().fileId}, simple ? "" : "(", {}},
                     FixEdit{Span{value.span().end, call->paren()->span().end, name->span().fileId},
                             method.edits.back().text,
                             {}}},
                    known->safety});
            }

            return;
        }
    }

    const bool target =
        context && (context->type() == Expr::Type::ASSIGNMENT || context->type() == Expr::Type::DESTRUCTURE);

    if (const auto known = foreign::value(text); known && !target) {
        foreign::explain(diagnostic, text, *known, name->span());
        return;
    }

    if (knownType && call) {
        diagnostic.help.clear();
        diagnostic.fixes.clear();
        diagnostic.help.push_back(knownType->replacement.empty()
                                      ? knownType->help
                                      : "in Ikizama the type is " + quoted(knownType->replacement));
        return;
    }

    // `x = 1;` in the languages without declarations.
    if (target && diagnostic.help.empty()) {
        diagnostic.help.push_back("a variable is declared before it is assigned: " + quoted("var " + text + " = ...;"));
        return;
    }

    explainLibrary(diagnostic, name, call != nullptr);
}

void ExpressionAnalyzer::explainLibrary(Diagnostic& diagnostic, const std::shared_ptr<Token>& name, bool isCall) const
{
    const auto& natives = m_natives ? *m_natives : ::ikizama::core::stdlib::standardLibrary();
    const auto text = nameOf(name);
    const auto& span = name->span();
    const Span start{0, 0, span.fileId};

    // `io::println(...)` or `io.println(...)` without the import.
    if (const auto separator = text.find("::");
        natives.findModule(text.substr(0, separator)) &&
        (separator != std::string::npos || (m_accessed && m_accessed->object()->span() == span))) {
        const auto module = text.substr(0, separator);
        explainDot(diagnostic, name);
        diagnostic.help.push_back(quoted(module) + " is a library: write `import " + module +
                                  ";` at the start of the file");
        diagnostic.fixes.push_back(
            Fix::insert("import " + quoted(module), start, "import " + module + ";\n", Fix::Safety::Safe));

        if (diagnostic.fixes.size() > 1) {
            // Both corrections are needed.
            auto dot = std::move(diagnostic.fixes[diagnostic.fixes.size() - 2]);
            auto import = std::move(diagnostic.fixes.back());
            import.title += " and " + dot.title;
            import.edits.push_back(dot.edits.front());
            diagnostic.fixes = {std::move(import)};
        }

        return;
    }

    if (!isCall || text.find("::") != std::string::npos) {
        return;
    }

    // `println(...)`, `sqrt(...)`: a function of one library only.
    std::vector<std::string> modules;

    for (const auto& module : natives.moduleNames()) {
        if (!natives.findModule(module)->overloads(text).empty()) {
            modules.push_back(module);
        }
    }

    if (modules.size() != 1) {
        return;
    }

    const auto& module = modules.front();
    const auto resolved = resolve(
        std::make_shared<Token>(
            Token::TokenType::IDENTIFIER, name->line(), name->column(), span.start, Variant(RawString(module)), span),
        m_env,
        m_context,
        false);
    const bool imported =
        resolved.kind != Resolution::Kind::NotFound && resolved.symbol->kind == Symbol::Kind::Namespace;
    // `print` of most of the languages ends the line.
    const auto function = module + "::" + (text == "print" && module == "io" ? "println" : text);
    diagnostic.help.clear();
    diagnostic.fixes.clear();
    diagnostic.help.push_back("it is a function of the library " + quoted(module) + ": " + quoted(function + "(...)") +
                              (imported ? "" : ", after `import " + module + ";` at the start of the file"));

    if (resolved.kind != Resolution::Kind::NotFound && !imported) {
        return;
    }

    std::vector<FixEdit> edits;

    if (imported) {
        edits.push_back(FixEdit{span, function, text});
    }
    else if (span.start == 0) {
        edits.push_back(FixEdit{span, "import " + module + ";\n" + function, text});
    }
    else {
        edits.push_back(FixEdit{start, "import " + module + ";\n", {}});
        edits.push_back(FixEdit{span, function, text});
    }

    diagnostic.fixes.push_back(
        Fix{"call " + quoted(function), std::move(edits), text == "println" ? Fix::Safety::Safe : Fix::Safety::Maybe});
}

Resolution ExpressionAnalyzer::resolveValue(const std::shared_ptr<Token>& name,
                                            const std::string& what,
                                            const Expr* context)
{
    auto resolution = resolve(name, m_env, m_context, false);

    // T34a: `this` exists only in the methods (it is their first parameter).
    if (resolution.kind == Resolution::Kind::NotFound && nameOf(name) == "this") {
        auto diagnostic = Diagnostic::error("E0218", "`this` is only available in the methods of a class");
        diagnostic.primary = Label::at(name->span(), "not in a method");

        // T61.
        for (auto function = m_context; function; function = function->enclosing) {
            if (function->declaration && function->declaration->isStaticMember()) {
                diagnostic.notes.push_back("a static function has no instance: give it one as a parameter");
                break;
            }
        }

        report(std::move(diagnostic));
        return resolution;
    }

    if (resolution.kind != Resolution::Kind::NotFound && resolution.symbol->function &&
        resolution.symbol->function->isMethod()) {
        const auto method = nameOf(resolution.symbol->function->name());
        auto diagnostic = Diagnostic::error("E0217", "the method " + quoted(method) + " needs an instance");
        diagnostic.primary = Label::at(name->span(), "a method, not a function");
        diagnostic.help.push_back("call it on an instance: `this." + method + "(...)` or `object." + method + "(...)`");
        report(std::move(diagnostic));
        return Resolution{};
    }

    if (resolution.kind != Resolution::Kind::NotFound && resolution.symbol->kind == Symbol::Kind::Namespace) {
        auto diagnostic = Diagnostic::error("E0209", "expected a value, found namespace " + quoted(nameOf(name)));
        diagnostic.primary = Label::at(name->span(), "a namespace, not a value");
        diagnostic.help.push_back("use one of its members: `" + nameOf(name) + "::...`");
        explainDot(diagnostic, name);
        report(std::move(diagnostic));
        return Resolution{};
    }

    if (resolution.kind != Resolution::Kind::NotFound &&
        (resolution.symbol->kind == Symbol::Kind::TypeAlias || resolution.symbol->kind == Symbol::Kind::Enum ||
         resolution.symbol->kind == Symbol::Kind::TypeParameter)) {
        // T30, T31, T33: a type is not a value.
        const bool isEnum = resolution.symbol->kind == Symbol::Kind::Enum;
        const bool isParameter = resolution.symbol->kind == Symbol::Kind::TypeParameter;
        auto diagnostic = Diagnostic::error("E0225", "expected a value, found the type " + quoted(nameOf(name)));
        diagnostic.primary = Label::at(name->span(),
                                       isEnum        ? "an enum, not a value"
                                       : isParameter ? "a type parameter, not a value"
                                                     : "a type alias, not a value");
        if (isParameter) {
            diagnostic.notes.push_back("the values of a type parameter are the arguments of the function");
        }
        else if (isEnum) {
            diagnostic.help.push_back("use one of its values: `" + nameOf(name) + "::...`");
            explainDot(diagnostic, name);
        }
        else if (resolution.symbol->type) {
            diagnostic.notes.push_back(quoted(nameOf(name)) + " is another name of the type " +
                                       quoted(resolution.symbol->type->toString()));
        }

        report(std::move(diagnostic));
        return Resolution{};
    }

    if (resolution.kind != Resolution::Kind::NotFound) {
        // T61: a static member of a class, for the code its visibility allows.
        if (!resolution.symbol->staticOf.empty() && m_classes) {
            if (const auto owner = m_classes->find(resolution.symbol->staticOf); owner != m_classes->end()) {
                const auto kind = resolution.symbol->kind;
                const char* member = kind == Symbol::Kind::Function   ? "static function"
                                     : kind == Symbol::Kind::Constant ? "static constant"
                                                                      : "static variable";
                // The name of the member (also through an alias of `use`).
                const auto written = nameOf(name);
                const auto separator = written.rfind("::");
                const auto memberName = resolution.symbol->declToken     ? nameOf(resolution.symbol->declToken)
                                        : separator == std::string::npos ? written
                                                                         : written.substr(separator + 2);
                const Token memberToken(Token::TokenType::IDENTIFIER,
                                        name->line(),
                                        name->column(),
                                        name->span().start,
                                        Variant(RawString(memberName)),
                                        name->span());
                if (!checkAccess(owner->second,
                                 memberToken,
                                 owner->second.id,
                                 resolution.symbol->visibility,
                                 resolution.symbol->declToken && owner->second.declaration
                                     ? std::optional(resolution.symbol->declToken->span())
                                     : std::nullopt,
                                 member)) {
                    return Resolution{};
                }
            }
        }

        return resolution;
    }

    const auto text = nameOf(name);
    const auto separator = text.rfind("::");

    if (separator == std::string::npos) {
        auto visible = m_env->visibleNames();

        if (const auto* component = currentComponent()) {
            // U18: the members of a component are seen by their name inside it.
            for (const auto& field : component->fields) {
                if (field.owner == component->id && !field.name.starts_with("$")) {
                    visible.push_back(field.name);
                }
            }

            for (const auto& [method, declaration] : component->methods) {
                if (method != "init" && !method.starts_with("$")) {
                    visible.push_back(method);
                }
            }
        }

        auto diagnostic = semantic::undefinedName(name, what, visible);
        // T34a: in a method, a member of the class is reached through `this`. T61: a static member through the name
        // of its class, also in the class.
        const auto inMethod = [this] {
            for (auto context = m_context; context; context = context->enclosing) {
                if (context->declaration && !context->declaration->memberOf().empty()) {
                    return context->declaration->isMethod();
                }
            }

            return false;
        };

        if (const auto* klass = currentClass()) {
            const auto members = klass->memberNames();
            const auto* member = klass->scope ? klass->scope->findMember(text, false) : nullptr;

            if (member && !member->staticOf.empty()) {
                diagnostic.help.clear();
                diagnostic.fixes.clear();
                diagnostic.help.push_back("the static members of a class are reached through its name: `" +
                                          klass->type.toString() + "::" + text + "`");
                diagnostic.fixes.push_back(Fix::replace("change to " + quoted(klass->type.className() + "::" + text),
                                                        name->span(),
                                                        text,
                                                        klass->type.className() + "::" + text,
                                                        Fix::Safety::Safe));
            }
            else if (std::find(members.begin(), members.end(), text) != members.end() && inMethod()) {
                diagnostic.help.clear();
                diagnostic.fixes.clear();
                diagnostic.help.push_back("the members of the class are reached through `this`: `this." + text + "`");
                diagnostic.fixes.push_back(Fix::replace(
                    "change to " + quoted("this." + text), name->span(), text, "this." + text, Fix::Safety::Safe));
            }
            else {
                explainName(diagnostic, name, context, inMethod());
            }
        }
        else {
            explainName(diagnostic, name, context, false);
        }

        report(std::move(diagnostic));
        return resolution;
    }

    // A qualified name (T25): say which part is wrong.
    const auto prefix = text.substr(0, separator);
    const auto member = text.substr(separator + 2);
    const auto prefixSpan =
        Span{name->span().start, name->span().start + static_cast<int32_t>(prefix.size()), name->span().fileId};
    auto prefixToken = std::make_shared<Token>(
        Token::TokenType::IDENTIFIER, name->line(), name->column(), prefixSpan.start, Variant(prefix), prefixSpan);
    // T66: the member alone, after the last `::`.
    const auto memberSpan =
        Span{name->span().end - UnicodeString::fromUTF8(member).length(), name->span().end, name->span().fileId};
    const auto owner = resolve(prefixToken, m_env, m_context, false);

    const auto isMethodOf = [&](const Symbol& symbol) {
        if (symbol.kind != Symbol::Kind::Class || !m_classes) {
            return false;
        }

        const auto klass = m_classes->find(symbol.classId);
        return klass != m_classes->end() &&
               (klass->second.methods.contains(member) || klass->second.methodIndex(member).has_value());
    };

    if (owner.kind == Resolution::Kind::NotFound) {
        auto diagnostic = semantic::undefinedName(prefixToken, "namespace", m_env->visibleNames());

        // T84.
        if (const auto known =
                prefix == "std"
                    ? std::optional(foreign::Name{
                          {}, "the libraries have their own name: `io::println(value)`, after `import io;`"})
                    : foreign::value(prefix)) {
            foreign::explain(diagnostic, prefix, *known, prefixSpan);
        }
        else {
            explainLibrary(diagnostic, name, false);
        }

        report(std::move(diagnostic));
    }
    else if (isMethodOf(*owner.symbol)) {
        // A method used by its name (`Point::length`): its function needs the instance.
        auto diagnostic = Diagnostic::error("E0217", "the method " + quoted(member) + " needs an instance");
        diagnostic.primary = Label::at(name->span(), "a method, not a function");
        diagnostic.help.push_back("call it on an instance: `this." + member + "(...)` or `object." + member + "(...)`");
        report(std::move(diagnostic));
    }
    else if (owner.symbol->kind == Symbol::Kind::Class && m_classes && m_classes->contains(owner.symbol->classId)) {
        // T61: `Point::x` reads a static member only.
        const auto& klass = m_classes->at(owner.symbol->classId);

        if (klass.fieldIndex(member)) {
            auto diagnostic = Diagnostic::error("E0217", "the field " + quoted(member) + " needs an instance");
            diagnostic.primary = Label::at(name->span(), "a field of the instances, not a static member");
            diagnostic.help.push_back("read it on an instance: `this." + member + "` or `object." + member + "`");
            report(std::move(diagnostic));
            return resolution;
        }

        const auto staticNames = [](const ClassInfo& c) {
            std::vector<std::string> names;

            if (c.scope) {
                for (const auto& candidate : c.scope->memberNames()) {
                    if (const auto* symbol = c.scope->findMember(candidate, false);
                        symbol && !symbol->staticOf.empty()) {
                        names.push_back(candidate);
                    }
                }
            }

            return names;
        };
        auto diagnostic =
            Diagnostic::error("E0207", "class " + quoted(prefix) + " has no static member " + quoted(member));
        diagnostic.primary = Label::at(name->span(), "not found in " + quoted(prefix));

        // Not inherited: the base class that declares it.
        for (const auto& ancestor : *klass.ancestors) {
            const auto base = m_classes->find(ancestor);

            if (base == m_classes->end()) {
                continue;
            }

            const auto names = staticNames(base->second);

            if (std::find(names.begin(), names.end(), member) != names.end()) {
                const auto shown = base->second.type.toString();
                diagnostic.notes.push_back("the static members are not inherited: " + quoted(member) +
                                           " is a member of " + quoted(shown));
                diagnostic.help.push_back("use " + quoted(shown + "::" + member));
                diagnostic.fixes.push_back(Fix::replace("change to " + quoted(shown + "::" + member),
                                                        prefixSpan,
                                                        prefix,
                                                        base->second.type.className(),
                                                        Fix::Safety::Maybe));
                break;
            }
        }

        if (diagnostic.help.empty()) {
            if (!semantic::suggestName(diagnostic, member, staticNames(klass), prefix + "::", memberSpan) &&
                klass.methodIndex(member)) {
                diagnostic.notes.push_back(quoted(member) + " is a method: it needs an instance");
            }
        }

        report(std::move(diagnostic));
    }
    else if (owner.symbol->kind != Symbol::Kind::Namespace && owner.symbol->kind != Symbol::Kind::Enum) {
        auto diagnostic = Diagnostic::error("E0208", quoted(prefix) + " is not a namespace");
        diagnostic.primary = Label::at(prefixSpan, "not a namespace");
        diagnostic.secondary.push_back(
            Label::at(owner.symbol->declToken->span(), quoted(prefix) + " is declared here"));
        diagnostic.notes.push_back("`::` reads a member of a namespace");
        report(std::move(diagnostic));
    }
    else if (const auto scope = owner.symbol->namespaceEnv.lock();
             scope && owner.symbol->moduleAlias && scope->findMember(member, false)) {
        // T26: a member of an imported module that is not exported.
        const auto* declaration = scope->findMember(member, false);
        // T66: used, if wrongly: a warning would propose to rename it, against the `export` of this error.
        declaration->used = true;
        auto diagnostic = Diagnostic::error("E0212", quoted(member) + " is private to module " + quoted(prefix));
        diagnostic.primary = Label::at(name->span(), "not exported");

        if (declaration->declToken) {
            diagnostic.secondary.push_back(
                Label::at(declaration->declToken->span(), quoted(member) + " is declared here"));
        }

        diagnostic.help.push_back("mark the declaration with `export` to use it from other modules");

        if (declaration->declarationStart) {
            diagnostic.fixes.push_back(
                Fix{"export " + quoted(member) + " from " + quoted(prefix),
                    {FixEdit{*declaration->declarationStart, "export ", {}, FixEdit::Adjust::AfterSpaces}},
                    Fix::Safety::Maybe});
        }

        report(std::move(diagnostic));
    }
    else {
        const auto kind = owner.symbol->kind == Symbol::Kind::Enum ? "enum "
                          : owner.symbol->library                  ? "library "
                          : owner.symbol->moduleAlias              ? "module "
                                                                   : "namespace ";
        auto diagnostic = Diagnostic::error("E0207", kind + quoted(prefix) + " has no member " + quoted(member));
        diagnostic.primary = Label::at(name->span(), "not found in " + quoted(prefix));

        if (scope) {
            semantic::suggestMember(
                diagnostic, member, scope->memberNames(owner.symbol->moduleAlias), prefix + "::", memberSpan);
        }

        report(std::move(diagnostic));
    }
    return resolution;
}

Variant ExpressionAnalyzer::visit(const VariableExpr& expr)
{
    const auto expected = std::exchange(m_expected, std::nullopt);
    // The annotations of an earlier analysis of the same tree (T51: kept between compilations) do not count.
    expr.setNative(nullptr);
    expr.setConstructedClass({});
    expr.setVariant({}, 0);
    expr.setReplacement(nullptr);

    // U18: `self` and `parent` in the tree of a component, the members of a component by their name.
    if (expr.object()) {
        auto object = objectExpr(*expr.object(), *expr.name());

        if (nameOf(expr.name()) == "parent") {
            object = containerOf(object, *expr.name());
        }

        replace(expr, std::move(object), expected);
        return {};
    }

    if (auto member = componentMember(expr.name())) {
        checkInFieldValue(expr.name());
        replace(expr, std::move(member), expected);
        return {};
    }

    const auto resolution = resolveValue(expr.name(), "variable");

    if (resolution.kind == Resolution::Kind::NotFound) {
        expr.setErrorType();
        return {};
    }

    // U23: the element of a view: what its object holds now.
    if (resolution.symbol->followedType) {
        if (!expr.isHolder()) {
            record(*expr.name(), resolution, SemanticRecorder::Role::Read);
            replace(expr, followedElement(expr.name()), expected);

            if (m_recorder) {
                m_recorder->expression(expr);
            }

            return {};
        }

        markRead(resolution);
        expr.setAnalysis(*resolution.symbol->type, std::nullopt);
        return {};
    }

    record(*expr.name(), resolution, SemanticRecorder::Role::Read);

    // T31: the functions of an enum are only called (CallExpr).
    if (resolution.symbol->kind == Symbol::Kind::EnumFunction) {
        auto diagnostic = Diagnostic::error("E0313", "the functions of an enum can only be called");
        diagnostic.primary = Label::at(expr.name()->span(), "not called");
        diagnostic.help.push_back("call it: `" + nameOf(expr.name()) + "(...)`, or wrap the call in a function");
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    // T64: a variant of an enum with data: a value without data; with data, it is called with its fields.
    if (resolution.symbol->kind == Symbol::Kind::Variant) {
        if (!resolution.symbol->type) {
            expr.setErrorType();
            return {};
        }

        if (resolution.symbol->type->isFunction()) {
            auto diagnostic = Diagnostic::error(
                "E0313", "the variant " + quoted(nameOf(expr.name())) + " has data: it can only be called");
            diagnostic.primary = Label::at(expr.name()->span(), "not called");
            diagnostic.help.push_back("give it its fields: `" + nameOf(expr.name()) + "(...)`");
            report(std::move(diagnostic));
            expr.setErrorType();
            return {};
        }

        markRead(resolution);
        expr.setVariant(resolution.symbol->enumId, resolution.symbol->variantIndex);
        auto type = *resolution.symbol->type;

        // T35: of a generic enum (`Option::None`): its type arguments from the expected type.
        if (type.isSum() && !type.typeArguments().empty()) {
            std::optional<Type> given;
            // T35b: not when the expected type has several types of the enum (`Option<int> | Option<string>`).
            bool several = false;

            for (const auto& member : expected ? expected->members() : std::vector<Type>{}) {
                if (member.isSum() && member.classId() == type.classId()) {
                    several = several || (given && *given != member.sumOfVariant());
                    given = member.sumOfVariant();
                }
            }

            if (!given || several) {
                const auto name = nameOf(expr.name());
                auto diagnostic = Diagnostic::error("E0322", "cannot infer the type parameters of " + quoted(name));
                diagnostic.primary = Label::at(expr.name()->span(),
                                               several ? "of which type of " + quoted(*expected) + "?"
                                                       : "a value of the generic enum " + quoted(type.className()));
                diagnostic.notes.push_back("the type of " + quoted(name) + " is " + quoted(type));
                diagnostic.help.push_back(
                    several ? "give it one of them first: `const x : " + given->toString() + " = " + name + ";`"
                            : "use it where a value of a type such as `" + type.className() +
                                  "<int>` is expected: `const x : " + type.className() + "<int> = " + name + ";`");
                report(std::move(diagnostic));
                expr.setErrorType();
                return {};
            }

            type = *given;
        }

        expr.setAnalysis(type, std::nullopt);

        if (m_recorder) {
            m_recorder->expression(expr);
        }

        return {};
    }

    // T34a: a class is called to create an instance; it is not a value.
    if (resolution.symbol->kind == Symbol::Kind::Class) {
        const auto name = quoted(nameOf(expr.name()));
        auto diagnostic = Diagnostic::error("E0215", "the class " + name + " is not a value");
        diagnostic.primary = Label::at(expr.name()->span(), "a class");
        diagnostic.help.push_back("to create an instance, call it: `" + nameOf(expr.name()) + "(...)`");
        explainDot(diagnostic, expr.name());
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    markRead(resolution);

    // T33: a generic function with its type arguments (`first<int>`), or as a value of the expected function type.
    const bool generic = resolution.symbol->type && resolution.symbol->type->isGeneric();

    if (!expr.typeArguments().empty() || generic) {
        std::optional<Type> type;

        if (resolution.symbol->kind == Symbol::Kind::Native || !resolution.symbol->type) {
            if (resolution.symbol->kind == Symbol::Kind::Native) {
                auto diagnostic = Diagnostic::error("E0325", quoted(nameOf(expr.name())) + " takes no type arguments");
                diagnostic.primary = Label::at(*expr.typeArgumentsSpan(), "not a generic function");
                report(std::move(diagnostic));
            }
        }
        else {
            type = instantiate(expr, *resolution.symbol->type, expected);
        }

        if (!type) {
            expr.setErrorType();
            return {};
        }

        expr.setAnalysis(*type, std::nullopt);
        return {};
    }

    // T27: a library function as a value is one of its overloads: the only one, or the one of the expected type.
    if (resolution.symbol->kind == Symbol::Kind::Native) {
        // T33b: not a generic overload (they are only called).
        std::vector<const NativeFunction*> overloads;

        for (const auto* overload : resolution.symbol->overloads) {
            if (!overload->type.isGeneric()) {
                overloads.push_back(overload);
            }
        }

        const NativeFunction* chosen = overloads.size() == 1 ? overloads.front() : nullptr;

        for (const auto* overload : overloads) {
            if (!chosen && expected && overload->type == *expected) {
                chosen = overload;
            }
        }

        if (overloads.empty()) {
            overloads = resolution.symbol->overloads;
        }

        if (!chosen) {
            report(semantic::ambiguousOverload(expr.name(), overloads, expected));
            expr.setErrorType();
            return {};
        }

        expr.setNative(chosen);
        expr.setAnalysis(chosen->type, std::nullopt);
        return {};
    }

    // A variable whose declaration had an error has the Error type: its uses report nothing more.
    if (resolution.symbol->type) {
        // T32: the type narrowed by a condition (`if (x is int)`).
        const auto* narrowedType =
            resolution.kind == Resolution::Kind::Local ? narrowed(resolution.declaration) : nullptr;
        // A constant known at compile time is folded like a literal (T36).
        expr.setAnalysis(narrowedType ? *narrowedType : *resolution.symbol->type, resolution.symbol->constantValue);
    }
    else {
        expr.setErrorType();
    }

    return {};
}

Variant ExpressionAnalyzer::visit(const AssignmentExpr& expr)
{
    expr.setReplacement(nullptr);

    if (const auto member = componentMember(expr.name())) {
        checkInFieldValue(expr.name());
        // U18: `count = 3` in a component is `this.count = 3`.
        auto set = std::make_shared<SetExpr>(static_cast<const GetExpr&>(*member).object(), expr.name(), expr.value());
        set->setSpan(expr.span());
        replace(expr, std::move(set), std::nullopt);
        return {};
    }

    const auto resolution = resolveValue(expr.name(), "variable", &expr);

    if (resolution.kind == Resolution::Kind::NotFound) {
        analyze(*expr.value()); // its errors are independent
        expr.setErrorType();
        return {};
    }

    record(*expr.name(), resolution, SemanticRecorder::Role::Write);

    // U23: the elements belong to the list or to the model.
    if (resolution.symbol->followedType) {
        const auto name = quoted(nameOf(expr.name()));
        auto diagnostic = Diagnostic::error("E0206", "cannot assign to the element " + name + " of a view");
        diagnostic.primary = Label::at(expr.name()->span(), "cannot assign to an element");
        diagnostic.secondary.push_back(Label::at(resolution.symbol->declToken->span(), "declared by this `for`"));
        diagnostic.help.push_back("change the element in the list or in the model");
        report(std::move(diagnostic));
        analyze(*expr.value());
        expr.setErrorType();
        return {};
    }

    // D3: a name declared with `fun` is an immutable binding.
    if (resolution.symbol->kind == Symbol::Kind::Constant) {
        const auto name = quoted(nameOf(expr.name()));
        auto diagnostic = Diagnostic::error("E0206", "cannot assign to constant " + name);
        diagnostic.primary = Label::at(expr.name()->span(), "cannot assign to a constant");
        diagnostic.secondary.push_back(
            Label::at(resolution.symbol->declToken->span(), name + " is declared as a constant here"));
        diagnostic.help.push_back("to change its value, declare it with `var`");
        report(std::move(diagnostic));
    }
    else if (!resolution.symbol->isMutable) {
        const auto name = quoted(nameOf(expr.name()));
        auto diagnostic = Diagnostic::error("E0202", "cannot assign to function " + name);
        diagnostic.primary = Label::at(expr.name()->span(), "cannot assign to a function");
        diagnostic.secondary.push_back(
            Label::at(resolution.symbol->declToken->span(), name + " is declared as a function here"));
        if (resolution.symbol->type) {
            // The short name for the members of a namespace (T25).
            const auto fullName = nameOf(expr.name());
            const auto separator = fullName.rfind("::");
            const auto shortName = separator == std::string::npos ? fullName : fullName.substr(separator + 2);
            diagnostic.help.push_back("to reassign it, declare a variable of function type: `var " + shortName + " : " +
                                      resolution.symbol->type->toString() + " = ...;`");
        }

        report(std::move(diagnostic));
    }

    resolution.declaration->reassigned = true;

    const auto& variableType = resolution.symbol->type;
    const auto& valueType = analyze(*expr.value(), variableType);

    // T32: the narrowed types of the variable end here (for the rest of the enclosing statements).
    if (m_narrowings) {
        for (auto& frame : *m_narrowings) {
            frame.erase(resolution.declaration);
        }
    }

    if (variableType) {
        converted(*expr.value(), *variableType);
    }

    if (resolution.symbol->isMutable && variableType && valueType && !isAssignable(*variableType, *valueType)) {
        auto diagnostic = semantic::mismatchedTypes(
            "E0300", semantic::labelOn(*expr.value(), expr.name()), *variableType, *valueType);
        semantic::addDeclaredType(diagnostic, *resolution.symbol);
        report(std::move(diagnostic));
    }

    // The value of an assignment is the assigned value, but never a compile-time constant: the assignment
    // must be executed. Its type is the type of the variable, also when the value is wrong.
    if (variableType) {
        expr.setAnalysis(*variableType, std::nullopt);
    }
    else {
        expr.setErrorType();
    }

    return {};
}
