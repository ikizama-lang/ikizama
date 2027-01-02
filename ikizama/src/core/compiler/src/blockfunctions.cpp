#include <ikizama/core/compiler/blockfunctions.h>
#include <ikizama/core/compiler/exprutils.h>
#include <ikizama/core/compiler/compileexception.h>
#include <ikizama/core/compiler/expr.h>

#include <algorithm>
#include <cassert>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

RawString nameOf(const std::shared_ptr<Token>& token)
{
    return token->lexeme().toString();
}

// Collects the names used by statements and expressions that are not declared inside them, following the
// scoping rules of the compiler (D3): blocks hoist their functions, variables are visible after their
// declaration, parameters and function body share one scope, the loop variable of `for` lives in the loop.
class FreeNames
{
public:
    // Uses of names that are not declared by the visited code, in source order.
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& uses() const
    {
        return m_uses;
    }

    // The names after `.` (T34a: members, possibly methods).
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& members() const
    {
        return m_members;
    }

    // U20: the names after `super.`: methods of the base class, called directly.
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& superMembers() const
    {
        return m_superMembers;
    }

    void statement(const Stmt& stmt)
    {
        switch (stmt.type()) {
            case Stmt::Type::Expression:
                expression(static_cast<const ExpressionStmt&>(stmt).expr());
                break;
            case Stmt::Type::Return:
                expression(static_cast<const ReturnStmt&>(stmt).value());
                break;
            case Stmt::Type::Panic:
                expression(static_cast<const PanicStmt&>(stmt).value());
                break;
            case Stmt::Type::Yield:
                expression(static_cast<const YieldStmt&>(stmt).value());
                break;
            case Stmt::Type::Try: {
                // T42: the name of the catch is declared in the scope of its block.
                const auto& tryStmt = static_cast<const TryStmt&>(stmt);
                optionalStatement(tryStmt.body());
                m_scopes.emplace_back();
                declare(tryStmt.catchName());
                optionalStatement(tryStmt.catchBody());
                m_scopes.pop_back();
                optionalStatement(tryStmt.finallyBody());
                break;
            }
            case Stmt::Type::Break:
            case Stmt::Type::Continue:
            case Stmt::Type::Namespace: // only at the top level, expanded by the compiler (T25)
            case Stmt::Type::Import:    // only at the beginning of a file (T26)
            case Stmt::Type::Use:       // only at the top level, handled by BlockFunctions (T27)
            case Stmt::Type::Class:     // only at the top level: its methods are functions of the block (T34a)
            case Stmt::Type::TypeAlias: // a type, no value (T30)
            case Stmt::Type::Enum:      // only at the top level, its values are constants (T31)
            case Stmt::Type::Component: // only at the top level, a class for the compiler (U18)
                break;
            case Stmt::Type::VarDeclaration: {
                const auto& var = static_cast<const VarDeclarationStmt&>(stmt);
                expression(var.expr());

                // T62: the names of a pattern.
                for (const auto& name : var.names()) {
                    declare(name);
                }

                break;
            }
            case Stmt::Type::FunDeclaration:
                // The name is hoisted by the enclosing block.
                function(static_cast<const FunDeclarationStmt&>(stmt));
                break;
            case Stmt::Type::Block: {
                m_scopes.emplace_back();
                statements(static_cast<const BlockStmt&>(stmt).statements());
                m_scopes.pop_back();
                break;
            }
            case Stmt::Type::If: {
                const auto& ifStmt = static_cast<const IfStmt&>(stmt);

                for (const auto& [condition, body] : *ifStmt.ifBranches()) {
                    expression(condition);
                    optionalStatement(body);
                }

                optionalStatement(ifStmt.elseBranch());
                break;
            }
            case Stmt::Type::Match: {
                // T32a: the names of an arm are visible in its guard and body.
                const auto& match = static_cast<const MatchStmt&>(stmt);
                expression(match.subject());

                for (const auto& arm : match.arms()) {
                    m_scopes.emplace_back();
                    declarePatternNames(arm.pattern);
                    expression(arm.guard);
                    optionalStatement(arm.body);
                    m_scopes.pop_back();
                }

                break;
            }
            case Stmt::Type::While: {
                const auto& whileStmt = static_cast<const WhileStmt&>(stmt);
                expression(whileStmt.condition());
                optionalStatement(whileStmt.body());
                optionalStatement(whileStmt.elseBranch());
                break;
            }
            case Stmt::Type::For: {
                const auto& forStmt = static_cast<const ForStmt&>(stmt);
                // T35a: the container is outside of the scope of the loop, its variables inside.
                expression(forStmt.iterable());
                m_scopes.emplace_back();

                for (const auto& variable : forStmt.variableNames()) {
                    declare(variable);
                }

                optionalStatement(forStmt.initializer());
                expression(forStmt.condition());
                expression(forStmt.increment());
                optionalStatement(forStmt.body());
                // Compiled in the scope of the loop: the loop variable is visible in it.
                optionalStatement(forStmt.elseBranch());
                m_scopes.pop_back();
                break;
            }
        }
    }

    void function(const FunDeclarationStmt& stmt)
    {
        m_scopes.emplace_back();

        if (stmt.parameters()) {
            for (std::size_t i = 0; i < stmt.parameters()->size(); ++i) {
                // T63: a default value sees the parameters before it.
                if (i < stmt.defaults().size()) {
                    expression(stmt.defaults()[i]);
                }

                declare((*stmt.parameters())[i].first);
            }
        }

        // The body shares the scope of the parameters.
        if (stmt.body() && stmt.body()->type() == Stmt::Type::Block) {
            statements(static_cast<const BlockStmt&>(*stmt.body()).statements());
        }
        else {
            optionalStatement(stmt.body());
        }

        m_scopes.pop_back();
    }

private:
    // The statements of a block, in the current (innermost) scope.
    void statements(const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements)
    {
        if (!statements) {
            return;
        }

        for (const auto& stmt : *statements) {
            if (stmt && stmt->type() == Stmt::Type::FunDeclaration) {
                declare(static_cast<const FunDeclarationStmt&>(*stmt).name());
            }
        }

        for (const auto& stmt : *statements) {
            optionalStatement(stmt);
        }
    }

    void optionalStatement(const std::shared_ptr<Stmt>& stmt)
    {
        if (stmt) {
            statement(*stmt);
        }
    }

    void expression(const std::shared_ptr<Expr>& expr)
    {
        if (!expr) {
            return;
        }

        if (const auto* variable = dynamic_cast<const VariableExpr*>(expr.get())) {
            use(variable->name());
        }
        else if (const auto* assignment = dynamic_cast<const AssignmentExpr*>(expr.get())) {
            use(assignment->name());
            expression(assignment->value());
        }
        else if (isChainNode(*expr)) {
            // Operator chains with a loop on the left spine (T16b), in source order.
            const auto spine = leftSpine(*expr);
            expression(chainLeft(*spine.front()));

            for (const auto* node : spine) {
                expression(chainRight(*node));
            }
        }
        else if (const auto* unary = dynamic_cast<const UnaryExpr*>(expr.get())) {
            expression(unary->rightExpr());
        }
        else if (const auto* grouping = dynamic_cast<const GroupingExpr*>(expr.get())) {
            expression(grouping->expr());
        }
        else if (const auto* get = dynamic_cast<const GetExpr*>(expr.get())) {
            // T34a: `object.method` may run any method with that name (the class is not known here).
            expression(get->object());
            (get->superKeyword() ? m_superMembers : m_members).push_back(get->name());
        }
        else if (const auto* set = dynamic_cast<const SetExpr*>(expr.get())) {
            expression(set->object());
            expression(set->value());
        }
        else if (const auto* list = dynamic_cast<const ListExpr*>(expr.get())) {
            for (const auto& element : list->elements()) {
                expression(element);
            }
        }
        else if (const auto* tuple = dynamic_cast<const TupleExpr*>(expr.get())) {
            // T62.
            for (const auto& element : tuple->elements()) {
                expression(element);
            }
        }
        else if (const auto* destructure = dynamic_cast<const DestructureExpr*>(expr.get())) {
            for (const auto& name : destructure->target().names()) {
                use(name);
            }

            expression(destructure->value());
        }
        else if (const auto* is = dynamic_cast<const IsExpr*>(expr.get())) {
            expression(is->operand());
        }
        else if (const auto* typeOf = dynamic_cast<const TypeofExpr*>(expr.get())) {
            expression(typeOf->operand());
        }
        else if (const auto* propagate = dynamic_cast<const PropagateExpr*>(expr.get())) {
            expression(propagate->operand());
        }
        else if (const auto* chain = dynamic_cast<const OptionalChainExpr*>(expr.get())) {
            expression(chain->chain());
        }
        else if (const auto* interpolation = dynamic_cast<const InterpolationExpr*>(expr.get())) {
            for (const auto& placeholder : interpolation->placeholders()) {
                expression(placeholder.value);
            }
        }
        else if (const auto* map = dynamic_cast<const MapExpr*>(expr.get())) {
            for (const auto& [key, value] : map->entries()) {
                expression(key);

                // T35: none in a set.
                if (value) {
                    expression(value);
                }
            }
        }
        else if (const auto* index = dynamic_cast<const IndexExpr*>(expr.get())) {
            expression(index->object());
            expression(index->index());
            expression(index->value());
        }
        else if (const auto* call = dynamic_cast<const CallExpr*>(expr.get())) {
            expression(call->callee());

            if (call->arguments()) {
                for (const auto& argument : *call->arguments()) {
                    expression(argument);
                }
            }
        }
        else if (const auto* function = dynamic_cast<const FunctionExpr*>(expr.get())) {
            // T56: like a nested function (its body may run any time after the expression).
            if (function->isShort()) {
                m_scopes.emplace_back();

                if (function->declaration()->parameters()) {
                    for (const auto& parameter : *function->declaration()->parameters()) {
                        declare(parameter.first);
                    }
                }

                expression(function->expression());
                m_scopes.pop_back();
            }
            else {
                this->function(*function->declaration());
            }
        }
        else if (const auto* ifExpr = dynamic_cast<const IfExpr*>(expr.get())) {
            for (const auto& branch : ifExpr->branches()) {
                expression(branch.condition);
                expression(branch.value);
            }

            expression(ifExpr->elseValue());
        }
        else if (const auto* match = dynamic_cast<const MatchExpr*>(expr.get())) {
            // T32a.
            expression(match->subject());

            for (const auto& arm : match->arms()) {
                m_scopes.emplace_back();
                declarePatternNames(arm.pattern);
                expression(arm.guard);
                expression(arm.value);
                m_scopes.pop_back();
            }
        }
        else if (const auto* component = dynamic_cast<const ComponentExpr*>(expr.get())) {
            // U18.
            expression(component->target());
            expression(component->group);
            expression(component->value);

            for (const auto& value : component->values) {
                expression(value);
            }

            for (const auto& handler : component->functions) {
                expression(handler);
            }
        }
        else {
            assert((expr->type() == Expr::Type::LITERAL || expr->type() == Expr::Type::ERROR) && "unknown expression");
        }
    }

    // T32a: a name alone may be a new name of the arm (or a type, a constant: not variables declared later).
    void declarePatternNames(const MatchPattern& pattern)
    {
        exprutils::forEachPatternName(pattern, [this](const std::shared_ptr<Token>& name, bool given) {
            if (given) {
                declare(name);
            }
            else {
                use(name);
            }
        });
    }

    void declare(const std::shared_ptr<Token>& name)
    {
        if (name && !m_scopes.empty()) {
            m_scopes.back().insert(nameOf(name));
        }
    }

    void use(const std::shared_ptr<Token>& name)
    {
        if (!name) {
            return;
        }

        const auto key = nameOf(name);
        const bool declared =
            std::any_of(m_scopes.begin(), m_scopes.end(), [&key](const auto& scope) { return scope.contains(key); });

        if (!declared) {
            m_uses.push_back(name);
        }
    }

    std::vector<std::unordered_set<RawString>> m_scopes;
    std::vector<std::shared_ptr<Token>> m_uses;
    std::vector<std::shared_ptr<Token>> m_members;
    std::vector<std::shared_ptr<Token>> m_superMembers;
};

// The name that a statement declares for its whole scope (hoisting), or nullptr.
std::shared_ptr<Token> hoistedName(const Stmt& stmt)
{
    switch (stmt.type()) {
        case Stmt::Type::FunDeclaration:
            return static_cast<const FunDeclarationStmt&>(stmt).name();
        case Stmt::Type::Class:
            return static_cast<const ClassStmt&>(stmt).name();
        case Stmt::Type::Enum:
            return static_cast<const EnumStmt&>(stmt).name();
        case Stmt::Type::TypeAlias:
            return static_cast<const TypeAliasStmt&>(stmt).name();
        case Stmt::Type::Use:
            return static_cast<const UseStmt&>(stmt).name();
        default:
            return nullptr;
    }
}

} // namespace

BlockFunctions::BlockFunctions(const std::vector<std::shared_ptr<Stmt>>& statements,
                               const std::vector<RawString>* prefixes,
                               const SuperMethod& superMethod)
{
    std::unordered_map<RawString, std::size_t> functionByName;
    // Variables declared directly in the block, with the index of their declaration.
    std::unordered_map<RawString, std::pair<std::size_t, std::shared_ptr<Token>>> variables;

    const auto prefixOf = [prefixes](std::size_t i) {
        return prefixes ? (*prefixes)[i] : RawString();
    };

    // T26: the statements of a module start where its prefix (`$<index>::`) first appears. A function is never
    // created before its module starts: the modules it imports run before, and their variables exist then.
    std::unordered_map<RawString, std::size_t> moduleStart;
    const auto moduleOf = [&](std::size_t i) {
        const auto prefix = prefixOf(i);
        return prefix.starts_with("$") ? prefix.substr(0, prefix.find("::") + 2) : RawString();
    };

    for (std::size_t i = 0; i < statements.size(); ++i) {
        moduleStart.try_emplace(moduleOf(i), i);
    }

    // T27: `use a::b as c;` makes c another name of a::b, looked up from the namespace of the `use`.
    std::unordered_map<RawString, std::pair<RawString, RawString>> aliases;
    // The names of the scopes, with their prefix, whatever they name: the nearest one hides the others, as in
    // Environment::findName(). The variables are added when their declaration is met: before it they hide nothing.
    std::unordered_set<RawString> declared;
    // The prefixes of the classes: their members are not seen by their name alone (T61).
    std::unordered_set<RawString> classPrefixes;

    for (std::size_t i = 0; i < statements.size(); ++i) {
        const auto prefix = prefixOf(i);

        for (auto end = prefix.find("::"); end != RawString::npos; end = prefix.find("::", end + 2)) {
            declared.insert(prefix.substr(0, end));
        }

        if (!statements[i]) {
            continue;
        }

        if (const auto name = hoistedName(*statements[i])) {
            declared.insert(prefix + nameOf(name));
        }

        if (statements[i]->type() == Stmt::Type::Use) {
            const auto& use = static_cast<const UseStmt&>(*statements[i]);
            aliases.try_emplace(prefix + nameOf(use.name()), nameOf(use.path()), prefix);
        }
        else if (statements[i]->type() == Stmt::Type::Class) {
            classPrefixes.insert(prefix + nameOf(static_cast<const ClassStmt&>(*statements[i]).name()) + "::");
        }
    }

    // The whole name of what a name used with the given prefix is (`area` in `geo` is `geo::area`), or nothing.
    const auto resolve = [&](RawString name, RawString prefix) -> std::optional<RawString> {
        // Every step follows an alias: more steps than aliases are aliases that refer to each other (an error).
        for (std::size_t step = 0; step <= aliases.size(); ++step) {
            const auto first = name.substr(0, name.find("::"));
            const bool qualified = first.size() != name.size();

            while (!declared.contains(prefix + first) || (!qualified && classPrefixes.contains(prefix))) {
                if (prefix.empty()) {
                    return std::nullopt;
                }

                const auto outer = prefix.size() > 2 ? prefix.rfind("::", prefix.size() - 3) : RawString::npos;
                prefix = outer == RawString::npos ? RawString() : prefix.substr(0, outer + 2);
            }

            const auto whole = prefix + name;
            auto alias = aliases.end();
            auto end = prefix.size() + first.size();

            // The alias can also be a member of a namespace on the path (`n::g` with `use` in `n`).
            while ((alias = aliases.find(whole.substr(0, end))) == aliases.end() && end < whole.size()) {
                end = std::min(whole.find("::", end + 2), whole.size());
            }

            if (alias == aliases.end()) {
                return whole;
            }

            name = alias->second.first + whole.substr(end);
            prefix = alias->second.second;
        }

        return std::nullopt;
    };
    const auto findFunction = [&, &byName = std::as_const(functionByName)](const RawString& name,
                                                                           const RawString& prefix) {
        const auto whole = resolve(name, prefix);

        if (!whole) {
            return byName.end();
        }

        const auto it = byName.find(*whole);
        // T34a: the name of a class runs its constructor.
        return it != byName.end() ? it : byName.find(*whole + "::init");
    };
    // T34a: the methods with a given name, of any class of the block.
    const auto methodsNamed = [&](const RawString& name) {
        std::vector<std::size_t> result;

        for (std::size_t f = 0; f < m_functions.size(); ++f) {
            if (m_functions[f].declaration->isMethod() && nameOf(m_functions[f].declaration->name()) == name) {
                result.push_back(f);
            }
        }

        return result;
    };
    const auto findVariable = [&](const RawString& name, const RawString& prefix) {
        const auto whole = resolve(name, prefix);
        return whole ? variables.find(*whole) : variables.end();
    };

    for (std::size_t i = 0; i < statements.size(); ++i) {
        const auto& stmt = statements[i];

        if (stmt && stmt->type() == Stmt::Type::FunDeclaration) {
            auto declaration = std::static_pointer_cast<FunDeclarationStmt>(stmt);
            const auto qualified = prefixOf(i) + nameOf(declaration->name());
            // A duplicated name is reported by the compiler; the first declaration wins here.
            functionByName.try_emplace(qualified, m_functions.size());
            // The prefix of a module (`$<index>::`, T26) is not shown.
            const auto shown = qualified.starts_with("$") ? qualified.substr(qualified.find("::") + 2) : qualified;
            m_functions.push_back(Function{declaration, shown, i, moduleStart.at(moduleOf(i))});
        }
    }

    m_uses.resize(statements.size());

    for (std::size_t i = 0; i < statements.size(); ++i) {
        const auto& stmt = statements[i];

        if (!stmt) {
            continue;
        }

        FreeNames freeNames;

        if (stmt->type() == Stmt::Type::FunDeclaration) {
            freeNames.function(static_cast<const FunDeclarationStmt&>(*stmt));

            auto& function = m_functions[functionByName.at(
                prefixOf(i) + nameOf(static_cast<const FunDeclarationStmt&>(*stmt).name()))];
            if (function.index != i) {
                continue; // duplicated name
            }

            const auto dependOn = [&function](std::size_t method) {
                if (std::find(function.dependencies.begin(), function.dependencies.end(), method) ==
                    function.dependencies.end()) {
                    function.dependencies.push_back(method);
                }
            };

            for (const auto& member : freeNames.members()) {
                for (const auto method : methodsNamed(nameOf(member))) {
                    dependOn(method);
                }
            }

            for (const auto& member : freeNames.superMembers()) {
                const auto target = superMethod ? superMethod(prefixOf(i), nameOf(member)) : std::nullopt;

                for (const auto method : methodsNamed(nameOf(member))) {
                    if (!target || m_functions[method].declaration.get() == *target) {
                        dependOn(method);
                    }
                }
            }

            for (const auto& use : freeNames.uses()) {
                const auto name = nameOf(use);

                if (auto it = findFunction(name, prefixOf(i)); it != functionByName.cend()) {
                    if (std::find(function.dependencies.begin(), function.dependencies.end(), it->second) ==
                        function.dependencies.end()) {
                        function.dependencies.push_back(it->second);
                    }
                }

                // Only the variables declared before the function: later ones are not visible in its body.
                else if (auto var = findVariable(name, prefixOf(i)); var != variables.end() && var->second.first < i) {
                    if (var->second.first + 1 > function.creationPoint) {
                        function.creationPoint = var->second.first + 1;
                        function.lastCapturedVariable = var->second.second;
                    }
                }
            }
        }
        else {
            freeNames.statement(*stmt);

            for (const auto& use : freeNames.uses()) {
                if (auto it = findFunction(nameOf(use), prefixOf(i)); it != functionByName.cend()) {
                    m_uses[i].emplace_back(use, it->second);
                }
            }

            for (const auto& member : freeNames.members()) {
                for (const auto method : methodsNamed(nameOf(member))) {
                    m_uses[i].emplace_back(member, method);
                }
            }

            if (stmt->type() == Stmt::Type::VarDeclaration) {
                for (const auto& name : static_cast<const VarDeclarationStmt&>(*stmt).names()) {
                    variables.try_emplace(prefixOf(i) + nameOf(name), i, name);
                    declared.insert(prefixOf(i) + nameOf(name));
                }
            }
        }
    }
}

const std::vector<BlockFunctions::Function>& BlockFunctions::functions() const
{
    return m_functions;
}

const BlockFunctions::Function* BlockFunctions::find(const FunDeclarationStmt* declaration) const
{
    for (const auto& function : m_functions) {
        if (function.declaration.get() == declaration) {
            return &function;
        }
    }

    return nullptr;
}

void BlockFunctions::addDependency(const FunDeclarationStmt* from, const FunDeclarationStmt* to)
{
    std::optional<std::size_t> target;

    for (std::size_t i = 0; i < m_functions.size(); ++i) {
        if (m_functions[i].declaration.get() == to) {
            target = i;
        }
    }

    if (!target) {
        return;
    }

    for (auto& function : m_functions) {
        if (function.declaration.get() == from &&
            std::find(function.dependencies.begin(), function.dependencies.end(), *target) ==
                function.dependencies.end()) {
            function.dependencies.push_back(*target);
        }
    }
}

std::vector<const BlockFunctions::Function*> BlockFunctions::createdBefore(std::size_t index) const
{
    std::vector<const Function*> result;

    for (const auto& function : m_functions) {
        if (function.creationPoint == index) {
            result.push_back(&function);
        }
    }

    return result;
}

std::vector<Diagnostic> BlockFunctions::checkUses(std::size_t index) const
{
    assert(index < m_uses.size());

    std::vector<Diagnostic> errors;

    for (const auto& [token, used] : m_uses[index]) {
        // Every function reachable from the used one must already have its closure.
        std::vector<bool> visited(m_functions.size(), false);
        std::vector<std::size_t> pending{used};
        visited[used] = true;

        while (!pending.empty()) {
            const auto& function = m_functions[pending.back()];
            pending.pop_back();

            if (function.creationPoint > index) {
                const auto usedName = "`" + m_functions[used].qualifiedName + "`";
                const auto variable = "`" + nameOf(function.lastCapturedVariable) + "`";
                const auto capturing = "`" + function.qualifiedName + "`";

                auto diagnostic = Diagnostic::error(
                    "E0203", "function " + usedName + " cannot be used before the declaration of variable " + variable);
                diagnostic.primary = Label::at(token->span(), usedName + " used here");
                diagnostic.secondary.push_back(
                    Label::at(function.lastCapturedVariable->span(), variable + " is declared here"));
                if (&function == &m_functions[used]) {
                    diagnostic.notes.push_back(usedName + " captures " + variable +
                                               ": its closure can be created only after that declaration");
                }
                else {
                    diagnostic.notes.push_back(usedName + " uses " + capturing + ", which captures " + variable +
                                               ": their closures can be created only after that declaration");
                }

                diagnostic.help.push_back("move the use after the declaration of " + variable +
                                          ", or the declaration before the use");
                errors.push_back(std::move(diagnostic));
                break; // one error per use
            }

            for (const auto dependency : function.dependencies) {
                if (!visited[dependency]) {
                    visited[dependency] = true;
                    pending.push_back(dependency);
                }
            }
        }
    }

    return errors;
}
