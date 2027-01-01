// U18: the components (gui/docs/ikui.md) as classes. A component becomes the class statement of a class of the program
// (lowerComponent()): its properties and its signals are fields that hold an object of the host (`ui::Property<int>`,
// `ui::Signal<(int, int)>`), the objects of its tree with an `id` are private fields, and its `init` makes the tree, with
// the steps that the language has no expression for (ComponentExpr, analyzed by componentanalysis.cpp). In this order:
//
//   the objects of the properties (with their values, when they are constant) and of the signals; the constructor of the
//   base class; the objects of the tree; the bindings, the values and the handlers, in the order they are written; the
//   children, the innermost first; the `onCompleted` handlers, which wait.
//
// `onCompleted` runs once the outermost component is made and has its values: where the code makes a component
// (`Counter()`, not in a tree), the handlers kept since (`$mark`, `$completed`) run before the value is used
// (`$complete`).
//
// A repeater or a condition of the tree is a step too: its objects are made by a function of its own, in the same order.
// The steps call the hidden functions of the module of the host that declares the classes of the components
// (NativeModule::components()): `$object`, `$bind`, `$onChanged`, `$touched`, `$add`, `$repeat`, `$view`, `$select`,
// `$show` and the ones of `onCompleted`; U15: `$behavior`; U16: `$states`, `$change`, `$transitions`, `$animate`; U21: `$input`, what a component writes into its property `#[input]`.
#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/exprutils.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/suggestions.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <map>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

namespace {

using Operation = ComponentExpr::Operation;
using Statements = std::vector<std::shared_ptr<Stmt>>;

Span startOf(const Span& span)
{
    return Span{span.start, span.start, span.fileId};
}

// A token made at the start of another one: an empty span, which the semantic model does not see.
std::shared_ptr<Token> hiddenToken(Token::TokenType type, const Variant& value, const Token& at)
{
    return std::make_shared<Token>(type, at.line(), at.column(), at.span().start, value, startOf(at.span()));
}

std::shared_ptr<Token> hiddenName(const std::string& name, const Token& at)
{
    return hiddenToken(Token::TokenType::IDENTIFIER, Variant(RawString(name)), at);
}

template <typename Node>
std::shared_ptr<Node> placed(std::shared_ptr<Node> node, const Span& span)
{
    node->setSpan(span);
    return node;
}

std::shared_ptr<Expr> variable(const std::string& name, const Token& at)
{
    auto token = hiddenName(name, at);
    const auto span = token->span();
    return placed(std::make_shared<VariableExpr>(std::move(token)), span);
}

// The expression itself, through the parentheses and the names of a component.
const Expr& meant(const Expr& expr)
{
    const Expr* found = &expr;

    while (true) {
        if (found->replacement()) {
            found = found->replacement().get();
        }
        else if (const auto* grouping = dynamic_cast<const GroupingExpr*>(found)) {
            found = grouping->expr().get();
        }
        else {
            return *found;
        }
    }
}

// A name, or a member of one: evaluated again without any effect.
bool isName(const Expr& expr)
{
    const auto& found = meant(expr);

    if (dynamic_cast<const VariableExpr*>(&found)) {
        return true;
    }

    const auto* get = dynamic_cast<const GetExpr*>(&found);
    return get && (get->member().kind == MemberAccess::Kind::Field || get->member().throughField) &&
           isName(*get->object());
}

// Whether a method of a container changes it.
bool changesContainer(const MemberAccess& member)
{
    if (member.kind != MemberAccess::Kind::Container) {
        return false;
    }

    if (member.collection != CollectionMethod::None) {
        return member.collection == CollectionMethod::Sort || member.collection == CollectionMethod::SortBy ||
               member.collection == CollectionMethod::RemoveIf;
    }

    switch (member.operation) {
        case ContainerOperation::Push:
        case ContainerOperation::Pop:
        case ContainerOperation::Insert:
        case ContainerOperation::RemoveAt:
        case ContainerOperation::Clear:
        case ContainerOperation::Remove:
        case ContainerOperation::Add:
        case ContainerOperation::PushFront:
        case ContainerOperation::PopFront:
        case ContainerOperation::GetOrInsert:
        case ContainerOperation::Sort:
        case ContainerOperation::Reverse:
        case ContainerOperation::AddAll:
        case ContainerOperation::Fill:
        case ContainerOperation::Swap:
            return true;
        default:
            return false;
    }
}

// Makes the statements of `init` (and of the functions of the repeaters and of the conditions) of a component.
class Builder
{
public:
    Builder(const ComponentStmt& component, const std::vector<SourceFile>* sources, bool origins, bool library)
        : m_component(component)
        , m_sources(origins ? sources : nullptr)
        , m_library(library)
        , m_paths(componentObjectPaths(component))
    {
    }

    // The objects that always exist and have a name: the fields that hold them.
    [[nodiscard]] const std::vector<const ObjectNode*>& named() const
    {
        return m_named;
    }

    [[nodiscard]] Statements init()
    {
        Statements statements;
        const auto& root = *m_component.root;
        step(statements, Operation::Object, m_component.name(), reference(root, *m_component.name()), [&](auto& node) {
            node.origin = origin(root, *m_component.name());
        });

        for (const auto& property : m_component.properties) {
            if (property.value) {
                const auto& name = property.name;
                step(
                    m_bindings,
                    Operation::Assign,
                    name,
                    variable("this", *name),
                    [&](auto& node) {
                        node.path = {name};
                        node.value = property.value;
                        node.initial = true;
                    },
                    property.span);
            }
        }

        build(statements, root.members, root, true, &root);
        return statements;
    }

private:
    const ComponentStmt& m_component;
    const std::vector<SourceFile>* m_sources;
    bool m_library;
    std::vector<const ObjectNode*> m_named;
    // Where each object is in the component, by its index: `Counter/Column/Text#2`.
    std::vector<std::string> m_paths;
    // The bindings of the properties of the component, after its objects are made.
    Statements m_bindings;
    // U16: the objects whose names are visible where the code goes (those of the function and of the ones around it).
    std::vector<const ObjectNode*> m_visible;
    // U23: the objects whose repeaters the code is inside of.
    std::vector<const ObjectNode*> m_repeating;

    template <typename Fill>
    static void step(Statements& statements,
                     Operation operation,
                     const std::shared_ptr<Token>& at,
                     const std::shared_ptr<Expr>& target,
                     const Fill& fill,
                     const std::optional<Span>& span = std::nullopt)
    {
        auto node = std::make_shared<ComponentExpr>(operation, at, target);
        fill(*node);
        const auto where = span.value_or(at->span());
        node->setSpan(where);
        statements.push_back(placed(std::make_shared<ExpressionStmt>(node), where));
    }

    // The object of a node: `this`, the field of a named object, the constant of the function that makes it.
    [[nodiscard]] std::shared_ptr<Expr> reference(const ObjectNode& node, const Token& at) const
    {
        const auto name = node.variable();

        if (std::find(m_named.begin(), m_named.end(), &node) != m_named.end()) {
            const auto token = hiddenName(name, at);
            return placed(std::make_shared<GetExpr>(variable("this", at), token), token->span());
        }

        return variable(name, at);
    }

    [[nodiscard]] std::string origin(const ObjectNode& node, const Token& at) const
    {
        const auto file = at.span().fileId;

        if (!m_sources || file < 0 || static_cast<std::size_t>(file) >= m_sources->size()) {
            return {};
        }

        const auto& source = (*m_sources)[static_cast<std::size_t>(file)];
        const auto position = source.position(at.span().start);
        // The names of a library are relative to its main file, whose own name is the path given to the compiler: only its
        // file name, or the library would keep a path of this machine (T96).
        const auto name =
            m_library && file == 0 ? source.name().substr(source.name().find_last_of("/\\") + 1) : source.name();
        return name + ":" + std::to_string(position.line + 1) + ":" + std::to_string(position.column + 1) + " " +
               m_paths.at(static_cast<std::size_t>(node.index));
    }

    // The objects of the members, with the ones inside them, but not those of the repeaters and of the conditions.
    void objects(const ObjectMembers& members, std::vector<const ObjectNode*>& found)
    {
        for (const auto& member : members) {
            if (member->kind != ObjectMember::Kind::Object) {
                continue;
            }

            const auto& node = static_cast<const ObjectNode&>(*member);
            found.push_back(&node);
            objects(node.members, found);
        }
    }

    // The objects of the members (of the object `parent`), and what they are given. always: in `init`, where the objects
    // with a name become fields; root: the component itself, whose values and handlers are written there too.
    void build(Statements& statements,
               const ObjectMembers& members,
               const ObjectNode& parent,
               bool always,
               const ObjectNode* root)
    {
        std::vector<const ObjectNode*> found;
        objects(members, found);
        const auto outside = m_visible.size();
        m_visible.insert(m_visible.end(), found.begin(), found.end());

        for (const auto* node : found) {
            const auto& type = node->type;
            auto call = placed(std::make_shared<CallExpr>(placed(std::make_shared<VariableExpr>(type), type->span()),
                                                          type,
                                                          std::make_shared<CallExpr::ArgumentsType>()),
                               type->span());
            call->setInTree();
            const auto* id = node->id();

            if (always && id) {
                // A field, unless the name is taken (reported by the class).
                m_named.push_back(node);
                auto set = placed(std::make_shared<SetExpr>(variable("this", *type), id->name, call), type->span());
                statements.push_back(placed(std::make_shared<ExpressionStmt>(set), type->span()));
            }
            else {
                const auto name = id ? id->name : hiddenName(node->variable(), *type);
                statements.push_back(placed(
                    std::make_shared<VarDeclarationStmt>(name, Type(VariableType::None), call, true), type->span()));
            }

            step(statements, Operation::Object, type, reference(*node, *type), [&](auto& step) {
                step.name = id ? nameOf(id->name) : std::string();
                step.origin = origin(*node, *type);
            });
        }

        if (root) {
            statements.insert(statements.end(), m_bindings.begin(), m_bindings.end());
            m_bindings.clear();
            values(statements, *root);
        }

        for (const auto* node : found) {
            values(statements, *node);
        }

        children(statements, members, parent);

        for (auto node = found.rbegin(); node != found.rend(); ++node) {
            completed(statements, **node);
        }

        if (root) {
            completed(statements, *root);
        }

        m_visible.resize(outside);
    }

    // The values, the bindings and the handlers of an object.
    void values(Statements& statements, const ObjectNode& node)
    {
        for (const auto& member : node.members) {
            if (member->kind == ObjectMember::Kind::Assignment) {
                const auto& assignment = static_cast<const PropertyAssignment&>(*member);

                if (!assignment.value) {
                    continue;
                }

                step(
                    statements,
                    Operation::Assign,
                    assignment.path.back(),
                    reference(node, *assignment.path.front()),
                    [&](auto& step) {
                        step.path = assignment.path;
                        step.value = assignment.value;
                    },
                    assignment.span);
            }
            else if (member->kind == ObjectMember::Kind::Handler) {
                const auto& handler = static_cast<const HandlerMember&>(*member);

                if (nameOf(handler.name) != "onCompleted") {
                    addHandler(statements, node, handler);
                }
            }
            else if (member->kind == ObjectMember::Kind::Behavior) {
                const auto& behavior = static_cast<const BehaviorMember&>(*member);

                if (!behavior.value || behavior.colon == nullptr) {
                    continue;
                }

                step(
                    statements,
                    Operation::Behavior,
                    behavior.path.back(),
                    reference(node, *behavior.path.front()),
                    [&](auto& step) {
                        step.path = behavior.path;
                        step.value = behavior.value;
                    },
                    behavior.span);
            }
            else if (member->kind == ObjectMember::Kind::States) {
                states(statements, node, static_cast<const StatesMember&>(*member));
            }
            else if (member->kind == ObjectMember::Kind::Transitions) {
                transitions(statements, node, static_cast<const TransitionsMember&>(*member));
            }
        }
    }

    // U16: the values of a state, or the motions of a transition: of the object, or of another one named first
    // (`label.color`, the name as written, for the tools).
    void stateValues(
        Statements& statements, Operation operation, const ObjectNode& node, const ObjectMembers& values, int index)
    {
        for (const auto& member : values) {
            const auto& assignment = static_cast<const PropertyAssignment&>(*member);

            if (!assignment.value || !assignment.colon) {
                continue;
            }

            const auto& first = assignment.path.front();
            const bool named = assignment.path.size() > 1 &&
                               std::any_of(m_visible.begin(), m_visible.end(), [&](const ObjectNode* object) {
                                   return object->id() && nameOf(object->id()->name) == nameOf(first);
                               });
            step(
                statements,
                operation,
                assignment.path.back(),
                named ? placed(std::make_shared<VariableExpr>(first), first->span()) : reference(node, *first),
                [&](auto& step) {
                    step.path = {assignment.path.begin() + (named ? 1 : 0), assignment.path.end()};
                    step.value = assignment.value;
                    step.group = reference(node, *first);
                    step.index = index;
                },
                assignment.span);
        }
    }

    void states(Statements& statements, const ObjectNode& node, const StatesMember& member)
    {
        step(statements, Operation::States, member.keyword, reference(node, *member.keyword), [&](auto& step) {
            for (const auto& state : member.states) {
                step.names.push_back(nameOf(state.name));
                step.values.push_back(state.condition);
            }
        });
        int index = 0;

        for (const auto& state : member.states) {
            stateValues(statements, Operation::Change, node, state.values, index++);
        }
    }

    void transitions(Statements& statements, const ObjectNode& node, const TransitionsMember& member)
    {
        step(statements, Operation::Transitions, member.keyword, reference(node, *member.keyword), [&](auto& step) {
            for (const auto& transition : member.transitions) {
                for (const auto& name : {transition.from, transition.to}) {
                    step.path.push_back(name);
                    step.names.push_back(name->type() == Token::TokenType::STAR ? std::string("*") : nameOf(name));
                }
            }

            for (const auto& other : node.members) {
                if (other->kind == ObjectMember::Kind::States) {
                    for (const auto& state : static_cast<const StatesMember&>(*other).states) {
                        step.known.push_back(nameOf(state.name));
                    }
                }
            }
        });
        int index = 0;

        for (const auto& transition : member.transitions) {
            stateValues(statements, Operation::Animate, node, transition.motions, index++);
        }
    }

    void addHandler(Statements& statements, const ObjectNode& node, const HandlerMember& handler)
    {
        step(statements, Operation::Handler, handler.name, reference(node, *handler.name), [&](auto& step) {
            step.path = {handler.name};
            step.functions = {handler.function};
        });
    }

    void completed(Statements& statements, const ObjectNode& node)
    {
        for (const auto& member : node.members) {
            if (member->kind == ObjectMember::Kind::Handler &&
                nameOf(static_cast<const HandlerMember&>(*member).name) == "onCompleted") {
                addHandler(statements, node, static_cast<const HandlerMember&>(*member));
            }
        }
    }

    // The children of an object, in their order; the ones of each child first.
    void children(Statements& statements, const ObjectMembers& members, const ObjectNode& parent)
    {
        for (const auto& member : members) {
            switch (member->kind) {
                case ObjectMember::Kind::Object: {
                    const auto& node = static_cast<const ObjectNode&>(*member);
                    children(statements, node.members, node);
                    step(statements, Operation::Add, node.type, reference(parent, *node.type), [&](auto& step) {
                        step.value = reference(node, *node.type);
                    });
                    break;
                }
                case ObjectMember::Kind::Repeat:
                    repeat(statements, static_cast<const RepeatMember&>(*member), parent);
                    break;
                case ObjectMember::Kind::Condition:
                    condition(statements, static_cast<const ConditionMember&>(*member), parent);
                    break;
                default:
                    break;
            }
        }
    }

    // `fun (parameters) { the objects of the block }`.
    [[nodiscard]] std::shared_ptr<FunctionExpr> maker(const ObjectBlock& block,
                                                      const ObjectNode& parent,
                                                      const std::shared_ptr<Token>& keyword,
                                                      const std::vector<std::shared_ptr<Token>>& names,
                                                      const Span& span)
    {
        auto statements = std::make_shared<Statements>();
        build(*statements, block.members, parent, false, nullptr);
        auto body =
            placed(std::make_shared<BlockStmt>(statements, block.closingBrace ? block.closingBrace : keyword), span);
        auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();

        for (const auto& name : names) {
            parameters->emplace_back(name, Type(VariableType::None));
        }

        const auto name = hiddenName(keyword->type() == Token::TokenType::FOR ? "for" : "if", *keyword);
        auto declaration =
            placed(std::make_shared<FunDeclarationStmt>(name, parameters, Type(VariableType::None), body), span);
        declaration->setAnonymous();
        declaration->setSignatureSpans(keyword->span(), std::nullopt);
        return placed(std::make_shared<FunctionExpr>(
                          name, declaration, std::vector<bool>(names.size(), false), false, nullptr, nullptr),
                      span);
    }

    // Where the objects of a repeater or of a branch are written: the names of its function are visible there.
    [[nodiscard]] static Span spanOf(const ObjectBlock& block, const Span& otherwise)
    {
        if (block.openBrace) {
            return block.openBrace->span().to((block.closingBrace ? block.closingBrace : block.openBrace)->span());
        }

        return block.members.empty() ? otherwise : block.members.front()->span.to(block.members.back()->span);
    }

    void repeat(Statements& statements, const RepeatMember& member, const ObjectNode& parent)
    {
        if (!member.iterable || member.variables.empty()) {
            return;
        }

        const bool indexed = member.variables.size() > 1;
        const auto index = indexed ? member.variables.front() : hiddenName("_index", *member.keyword);
        const bool nested = std::find(m_repeating.begin(), m_repeating.end(), &parent) != m_repeating.end();
        // The second one written in the object (one of a condition may come when the other is not there).
        bool repeated = false;

        for (const auto& other : parent.members) {
            if (other.get() == &member) {
                break;
            }

            repeated = repeated || other->kind == ObjectMember::Kind::Repeat;
        }

        repeated = repeated && std::any_of(parent.members.begin(), parent.members.end(), [&](const auto& other) {
                       return other.get() == &member;
                   });
        m_repeating.push_back(&parent);
        const auto function = maker(
            member.body, parent, member.keyword, {index, member.variables.back()}, spanOf(member.body, member.span));
        m_repeating.pop_back();
        step(statements, Operation::Repeat, member.keyword, reference(parent, *member.keyword), [&](auto& step) {
            step.value = member.iterable;
            step.functions = {function};
            step.indexed = indexed;
            step.nested = nested;
            step.repeated = repeated;
        });
    }

    void condition(Statements& statements, const ConditionMember& member, const ObjectNode& parent)
    {
        if (member.branches.empty()) {
            return;
        }

        // `if (a) 0 elif (b) 1 else 2`: the branch whose objects are there.
        const auto number = [](std::size_t value, const Token& at) {
            const auto token = hiddenToken(Token::TokenType::NUMBER, Variant(static_cast<ikiint64_t>(value)), at);
            return placed(std::make_shared<LiteralExpr>(token), token->span());
        };
        std::vector<IfExpr::Branch> branches;
        std::vector<std::shared_ptr<FunctionExpr>> functions;

        for (const auto& branch : member.branches) {
            if (!branch.condition) {
                return;
            }

            branches.push_back(
                IfExpr::Branch{branch.keyword, branch.condition, number(branches.size(), *branch.keyword)});
            functions.push_back(maker(branch.body, parent, branch.keyword, {}, spanOf(branch.body, member.span)));
        }

        const auto& first = member.branches.front().keyword;
        const auto otherwise = member.elseKeyword ? member.elseKeyword : first;

        if (member.elseKeyword) {
            functions.push_back(
                maker(member.otherwise, parent, member.elseKeyword, {}, spanOf(member.otherwise, member.span)));
        }

        const auto choice =
            placed(std::make_shared<IfExpr>(std::move(branches), otherwise, number(member.branches.size(), *otherwise)),
                   first->span().to(member.branches.back().condition->span()));
        step(statements, Operation::Select, first, reference(parent, *first), [&](auto& step) {
            step.value = choice;
            step.functions = std::move(functions);
        });
    }
};

} // namespace

const NativeModule* Compiler::declareComponentClasses()
{
    const auto* module = (m_natives ? *m_natives : ::ikizama::core::stdlib::standardLibrary()).componentsModule();

    if (module) {
        const auto& names = *module->components();

        for (const auto& name : {names.item, names.property, names.signal}) {
            declareHostClass(*module->findClass(name));
        }

        // U15: the motions of the behaviors.
        if (!names.motion.empty()) {
            declareHostClass(*module->findClass(names.motion));
        }
    }

    return module;
}

std::shared_ptr<ClassStmt> Compiler::lowerComponent(const ComponentStmt& component)
{
    const auto& name = component.name();

    if (!declareComponentClasses()) {
        auto diagnostic = Diagnostic::error("E0259", "no library of items for the component " + quoted(nameOf(name)));
        diagnostic.primary = Label::at(name->span(), "a component is made of the items of a library");
        diagnostic.notes.push_back(
            "the components are compiled with the declarations of the application that runs them: `ikizama-gui` does, "
            "the other tools take them with `--natives`");
        report(std::move(diagnostic));
        return nullptr;
    }

    std::vector<ClassStmt::Field> fields = component.fields;

    for (const auto& property : component.properties) {
        ClassStmt::Field field;
        field.name = property.name;
        field.type = property.type;
        field.typeSpan = property.typeSpan;
        field.initializer = property.value;
        field.typeNames = property.typeNames;
        field.visibility = property.visibility;
        field.attributes = property.attributes;
        field.component = Function::ComponentField::Property;
        field.isInput = std::any_of(property.attributes.begin(), property.attributes.end(), [](const auto& attribute) {
            return attribute.fullName() == "input";
        });
        fields.push_back(std::move(field));
    }

    for (const auto& signal : component.signals) {
        ClassStmt::Field field;
        field.name = signal.name;
        // Its values: none, one, or their tuple.
        std::vector<Type> types;

        for (const auto& parameter : signal.parameters) {
            types.push_back(parameter.type);
            field.signalParameters.push_back(parameter.name);
            field.typeNames.insert(field.typeNames.end(), parameter.typeNames.begin(), parameter.typeNames.end());
        }

        field.type = types.empty() ? Type() : types.size() == 1 ? types.front() : Type::tuple(std::move(types));
        field.typeSpan = signal.parameters.empty()
                             ? signal.name->span()
                             : signal.parameters.front().typeSpan.to(signal.parameters.back().typeSpan);
        field.visibility = signal.visibility;
        field.attributes = signal.attributes;
        field.component = Function::ComponentField::Signal;
        fields.push_back(std::move(field));
    }

    Builder builder(component, m_sources, m_options.componentSources, !m_libraryName.empty());
    const auto statements = std::make_shared<std::vector<std::shared_ptr<Stmt>>>(builder.init());
    // U21: `#[container(content)]`: the object that holds those written in an instance.
    std::shared_ptr<Token> container;

    for (const auto& attribute : component.attributes()) {
        if (attribute.fullName() == "container" && attribute.arguments.size() == 1 &&
            attribute.arguments.front().value->type() == Token::TokenType::IDENTIFIER) {
            container = attribute.arguments.front().value;
        }
    }

    bool containerFound = !container;

    for (const auto* node : builder.named()) {
        ClassStmt::Field field;
        field.name = node->id()->name;
        field.type = Type::named(nameOf(node->type));
        field.typeSpan = node->type->span();
        field.component = Function::ComponentField::Object;

        if (container && nameOf(field.name) == nameOf(container)) {
            field.component = Function::ComponentField::Container;
            containerFound = true;
        }

        fields.push_back(std::move(field));
    }

    if (!containerFound) {
        auto diagnostic = Diagnostic::error("E0260",
                                            "the component " + quoted(nameOf(name)) + " has no object " +
                                                quoted(nameOf(container)) + " to be its container");
        diagnostic.primary = Label::at(container->span(), "not the `id` of an object of its tree");
        std::vector<std::string> names;

        for (const auto* node : builder.named()) {
            names.push_back(nameOf(node->id()->name));
        }

        semantic::suggestName(diagnostic, nameOf(container), names);

        diagnostic.notes.push_back(
            "the container is an object with an `id` that always exists: not one made by a `for` "
            "or an `if` of the tree");
        report(std::move(diagnostic));
    }

    const auto& brace = component.root->closingBrace ? component.root->closingBrace : name;
    auto body = placed(std::make_shared<BlockStmt>(statements, brace), component.root->span);
    auto init = std::make_shared<FunDeclarationStmt>(hiddenName("init", *name),
                                                     std::make_shared<FunDeclarationStmt::ParametersListType>(),
                                                     Type(VariableType::None),
                                                     body);
    init->setSignatureSpans(name->span(), std::nullopt);
    init->setSpan(component.root->span);
    auto methods = component.methods;
    methods.push_back(init);

    auto klass = std::make_shared<ClassStmt>(name, std::move(fields), std::move(methods), brace);
    klass->setBase(component.base());
    klass->setComponent();
    klass->setSpan(component.span());
    klass->setExported(component.isExported());
    klass->setAttributes(component.attributes());
    klass->setTypeNames(component.typeNames());
    m_generatedStatements.push_back(klass);
    return klass;
}

void Compiler::showComponent(const Module& module,
                             const std::shared_ptr<Environment>& scope,
                             std::vector<std::shared_ptr<Stmt>>& flat,
                             std::vector<std::shared_ptr<Environment>>& scopes)
{
    const std::string& asked = m_options.shownComponent;

    if (!m_libraryName.empty() || (asked.empty() && (!module.isComponentFile || !declareComponentClasses()))) {
        return;
    }

    const ComponentStmt* shown = nullptr;
    std::vector<std::string> candidates;

    for (const auto& statement : module.statements ? *module.statements : std::vector<std::shared_ptr<Stmt>>{}) {
        if (statement && statement->type() == Stmt::Type::Component) {
            const auto& component = static_cast<const ComponentStmt&>(*statement);

            if (!component.base() || !component.name()) {
                continue;
            }

            candidates.push_back(nameOf(component.name()));

            if (!asked.empty() ? candidates.back() == asked
                               : !shown || component.isExported() || !shown->isExported()) {
                shown = &component;
            }
        }
    }

    // U32: the component asked by the host (the preview).
    if (!asked.empty() && !shown) {
        auto diagnostic = Diagnostic::error("E0267", "no component " + quoted(asked) + " to show");

        semantic::suggestName(diagnostic, asked, candidates);

        diagnostic.notes.push_back(
            candidates.empty()
                ? std::string("the main file has no component with a base class (`component Card : ui::Item`)")
                : "the components of the main file that can be shown: " + [&] {
                      std::string list;

                      for (const auto& candidate : candidates) {
                          list += (list.empty() ? "" : ", ") + quoted(candidate);
                      }

                      return list;
                  }());
        report(std::move(diagnostic));
        return;
    }

    if (!shown || !declareComponentClasses()) {
        return;
    }

    // `const $component = Counter();`, then it is shown.
    const auto& name = shown->name();
    const auto at = hiddenName(nameOf(name), *name);
    auto call = placed(
        std::make_shared<CallExpr>(
            placed(std::make_shared<VariableExpr>(at), at->span()), at, std::make_shared<CallExpr::ArgumentsType>()),
        at->span());
    auto made = placed(
        std::make_shared<VarDeclarationStmt>(hiddenName("$component", *name), Type(VariableType::None), call, true),
        at->span());
    auto show = placed(std::make_shared<ComponentExpr>(Operation::Show, at, variable("$component", *name)), at->span());
    auto statement = placed(std::make_shared<ExpressionStmt>(show), at->span());

    for (const std::shared_ptr<Stmt>& step : {std::shared_ptr<Stmt>(made), std::shared_ptr<Stmt>(statement)}) {
        flat.push_back(step);
        scopes.push_back(scope);
    }
}

void Compiler::emitPropertyObject(const Expr& object, const MemberAccess& member, ikisize_t line)
{
    if (member.throughField) {
        useClassLayoutOf(object);
        OpGetFieldWriter(chunk(), line, member.field).write();
    }
}

bool Compiler::beginComponent(const CallExpr& expr, const ClassInfo& klass)
{
    bool component = klass.isComponent;

    for (const auto& ancestor : *klass.ancestors) {
        const auto it = m_classes.find(ancestor);
        component = component || (it != m_classes.end() && it->second.isComponent);
    }

    const auto* module = (m_natives ? *m_natives : ::ikizama::core::stdlib::standardLibrary()).componentsModule();

    if (!component || expr.isInTree() || !module) {
        return false;
    }

    const auto line = expr.paren()->line();

    for (const char* name : {"$complete", "$mark"}) {
        OpConstantWriter(
            chunk(), line, createNativeFunctionConstant(module->overloads(name).front(), chunk().constantObjects()))
            .write();
        m_env->incStack(chunk());
    }

    OpCallWriter(chunk(), line, 0).write();
    return true;
}

void Compiler::endComponent(const CallExpr& expr)
{
    OpCallWriter(chunk(), expr.paren()->line(), 2).withSpan(expr.span()).write();
    m_env->decStack(chunk(), 2);
}

void Compiler::emitPropertyTouched(const Expr& expr)
{
    const Expr* container = nullptr;

    if (expr.type() == Expr::Type::CALL) {
        const auto* method = dynamic_cast<const GetExpr*>(static_cast<const CallExpr&>(expr).callee().get());
        container = method && changesContainer(method->member()) ? method->object().get() : nullptr;
    }
    else if (expr.type() == Expr::Type::INDEX_SET) {
        container = static_cast<const IndexExpr&>(expr).object().get();
    }

    const auto* property = container ? dynamic_cast<const GetExpr*>(&meant(*container)) : nullptr;

    if (!property || !property->member().throughField || !isName(*property->object())) {
        return;
    }

    const auto* module = (m_natives ? *m_natives : ::ikizama::core::stdlib::standardLibrary()).componentsModule();
    const auto overloads = module ? module->overloads("$touched") : std::vector<const NativeFunction*>{};

    if (overloads.empty()) {
        return;
    }

    const auto line = expr.line();
    OpConstantWriter(chunk(), line, createNativeFunctionConstant(overloads.front(), chunk().constantObjects())).write();
    m_env->incStack(chunk());
    emit(property->object());
    emitPropertyObject(*property->object(), property->member(), line);
    OpCallWriter(chunk(), line, 1).write();
    OpPopWriter(chunk(), line).write();
    m_env->decStack(chunk(), 2);
}

void Compiler::emitSignal(const CallExpr& expr, const GetExpr& signal)
{
    const auto line = expr.paren()->line();
    const auto& member = signal.member();
    OpConstantWriter(chunk(), line, createNativeFunctionConstant(member.native, chunk().constantObjects())).write();
    m_env->incStack(chunk());
    useClassLayoutOf(*signal.object());
    emit(signal.object());
    OpGetFieldWriter(chunk(), line, member.field).withSpan(signal.span()).write();
    const auto& arguments = *expr.arguments();
    const auto count = static_cast<ikisize_t>(arguments.size());

    if (count == 0) {
        OpConstantWriter(chunk(), line, createConstant()).write();
        m_env->incStack(chunk());
    }

    const auto first = m_env->stackSize();

    for (const auto& argument : arguments) {
        emit(argument);
    }

    if (count > 1) {
        // Named arguments in another order: copied in the order of the values.
        const auto& binding = expr.parameterArguments();
        bool inOrder = true;

        for (std::size_t p = 0; p < binding.size(); ++p) {
            inOrder = inOrder && binding[p] == static_cast<int>(p);
        }

        if (!inOrder) {
            for (const auto argument : binding) {
                OpLocalVariableWriter(chunk(), line, first + argument).write();
                m_env->incStack(chunk());
            }
        }

        OpTupleWriter(chunk(), line, TupleOperation::New, count).write();
        m_env->decStack(chunk(), count);
        m_env->incStack(chunk());

        if (!inOrder) {
            OpLocalVariableSetWriter(chunk(), line, first).write();
            OpStackPopWriter(chunk(), line, first + 1).write();
            m_env->decStack(chunk(), count);
        }
    }

    OpCallWriter(chunk(), line, 2).withSpan(expr.span()).write();
    m_env->decStack(chunk(), 3);
    m_env->incStack(chunk());
}

Variant Compiler::visit(const ComponentExpr& expr)
{
    const auto line = expr.line();
    const auto& analysis = expr.analysis();
    const auto pushNone = [&] {
        OpConstantWriter(chunk(), line, createConstant()).write();
        m_env->incStack(chunk());
    };

    if (analysis.skipped) {
        pushNone();
        return Variant();
    }

    const auto* module = (m_natives ? *m_natives : ::ikizama::core::stdlib::standardLibrary()).componentsModule();
    const auto push = [&](const NativeFunction* function) {
        OpConstantWriter(chunk(), line, createNativeFunctionConstant(function, chunk().constantObjects())).write();
        m_env->incStack(chunk());
    };
    const auto pushFunction = [&](const char* name) {
        const auto overloads = module->overloads(name);

        if (overloads.empty()) {
            throw InternalCompilerError(
                "code generation", "the module of the components has no function " + std::string(name), expr.at());
        }

        push(overloads.front());
    };
    const auto pushValue = [&](const Variant& value) {
        OpConstantWriter(chunk(), line, value.toConstant(chunk().constantObjects())).write();
        m_env->incStack(chunk());
    };
    const auto pushObject = [&](const ComponentExpr::Dependency& object) {
        emit(object.object);

        if (object.field) {
            useClassLayoutOf(*object.object);
            OpGetFieldWriter(chunk(), line, *object.field).write();
        }
    };
    const auto pushList = [&](std::size_t count) {
        OpNewListWriter(chunk(), line, static_cast<ikisize_t>(count)).write();
        m_env->decStack(chunk(), static_cast<ikisize_t>(count));
        m_env->incStack(chunk());
    };
    const auto call = [&](ikisize_t count) {
        OpCallWriter(chunk(), line, count).withSpan(expr.span()).write();
        m_env->decStack(chunk(), count + 1);
        m_env->incStack(chunk());
    };
    const auto name = [](const ComponentExpr::Dependency& object) {
        return Variant(object.field ? RawString() : object.name);
    };
    // The objects and the names of what a value depends on, one after the other; none when it is known only when it runs.
    const auto pushDependencies = [&] {
        if (!analysis.dependencies) {
            pushNone();
            return;
        }

        for (const auto& dependency : *analysis.dependencies) {
            pushObject(dependency);
            pushValue(name(dependency));
        }

        pushList(analysis.dependencies->size() * 2);
    };

    switch (expr.operation()) {
        case Operation::Property:
            // `this.count = Property(value, "count")`.
            emit(expr.target());
            push(module->findClass(module->components()->property)->constructorFunction());

            if (analysis.constant) {
                emit(analysis.defaultValue ? analysis.defaultValue : expr.value);
            }
            else {
                pushNone();
            }

            pushValue(Variant(RawString(nameOf(expr.path.front()))));
            call(2);
            OpSetFieldWriter(chunk(), line, *analysis.target.field).write();
            m_env->decStack(chunk());
            break;
        case Operation::Signal:
            emit(expr.target());
            push(module->findClass(module->components()->signal)->constructorFunction());
            call(0);
            OpSetFieldWriter(chunk(), line, *analysis.target.field).write();
            m_env->decStack(chunk());
            break;
        case Operation::Assign:
            pushFunction("$bind");
            pushObject(analysis.target);
            pushValue(name(analysis.target));
            emit(analysis.function);
            pushDependencies();
            call(4);
            break;
        case Operation::Behavior:
            pushFunction("$behavior");
            pushObject(analysis.target);
            pushValue(name(analysis.target));
            emit(analysis.function);
            pushDependencies();
            call(4);
            break;
        case Operation::States:
        case Operation::Transitions: {
            const bool states = expr.operation() == Operation::States;
            pushFunction(states ? "$states" : "$transitions");
            emit(expr.target());

            for (const auto& text : expr.names) {
                pushValue(Variant(RawString(text)));
            }

            pushList(expr.names.size());

            if (states) {
                for (const auto& function : analysis.functions) {
                    if (function) {
                        emit(function);
                    }
                    else {
                        pushNone();
                    }
                }

                pushList(analysis.functions.size());
            }

            call(states ? 3 : 2);
            break;
        }
        case Operation::Change:
        case Operation::Animate: {
            const bool change = expr.operation() == Operation::Change;
            pushFunction(change ? "$change" : "$animate");
            emit(expr.group);
            pushValue(Variant(static_cast<ikiint64_t>(expr.index)));
            pushObject(analysis.target);
            pushValue(name(analysis.target));
            emit(analysis.function);

            if (change) {
                pushDependencies();
            }

            call(change ? 6 : 5);
            break;
        }
        case Operation::Handler:
            if (analysis.completed) {
                pushFunction("$completed");
                emit(analysis.function);
                call(1);
                break;
            }

            pushFunction("$onChanged");
            pushObject(analysis.target);
            pushValue(name(analysis.target));
            emit(analysis.function);
            call(3);
            break;
        case Operation::Object:
            pushFunction("$object");
            emit(expr.target());
            pushValue(Variant(RawString(expr.name)));
            pushValue(Variant(RawString(expr.origin)));
            call(3);
            break;
        case Operation::Add:
            pushFunction("$add");
            pushObject(analysis.target);
            emit(expr.value);
            call(2);
            break;
        case Operation::Repeat:
            // U23: a view takes them itself.
            pushFunction(analysis.view ? "$view" : "$repeat");

            if (analysis.view) {
                emit(expr.target());
            }
            else {
                pushObject(analysis.target);
            }

            emit(analysis.function);
            emit(expr.functions.front());
            pushValue(Variant(static_cast<ikibool_t>(expr.indexed)));
            call(4);
            break;
        case Operation::Select:
            pushFunction("$select");
            pushObject(analysis.target);
            emit(analysis.function);

            for (const auto& function : expr.functions) {
                emit(function);
            }

            pushList(expr.functions.size());
            call(3);
            break;
        case Operation::Show:
            pushFunction("$show");
            emit(expr.target());
            call(1);
            break;
    }

    return Variant();
}
