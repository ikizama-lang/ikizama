#include "componenttrees.h"

#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>

namespace ikizama::core::compiler {

void TreeNames::add(const ObjectMembers& members)
{
    for (const auto& member : members) {
        switch (member->kind) {
            case ObjectMember::Kind::Id:
                objects.insert(static_cast<const ObjectId&>(*member).name.get());
                break;
            case ObjectMember::Kind::Handler: {
                const auto& function = static_cast<const HandlerMember&>(*member).function;

                if (function && function->declaration()->parameters()) {
                    for (const auto& parameter : *function->declaration()->parameters()) {
                        parameters.insert(parameter.first.get());
                    }
                }

                break;
            }
            case ObjectMember::Kind::Object:
                add(static_cast<const ObjectNode&>(*member).members);
                break;
            case ObjectMember::Kind::Repeat:
                add(static_cast<const RepeatMember&>(*member).body.members);
                break;
            case ObjectMember::Kind::Condition: {
                const auto& condition = static_cast<const ConditionMember&>(*member);

                for (const auto& branch : condition.branches) {
                    add(branch.body.members);
                }

                add(condition.otherwise.members);
                break;
            }
            default:
                break;
        }
    }
}

TreeBuilder::Tree TreeBuilder::build(const ComponentStmt& component, int32_t fileEnd)
{
    Tree tree;
    tree.name = component.name()->lexeme().toString();
    tree.nameSpan = component.name()->span();
    tree.range = component.span().length() > 0 ? component.span() : component.root->span;
    TreeBuilder builder(tree);
    const auto& root = *component.root;
    Object object;
    object.className = component.base() ? component.base()->type.toString() : std::string();
    object.classSpan =
        component.base() ? component.base()->span : Span{tree.nameSpan.end, tree.nameSpan.end, tree.nameSpan.fileId};
    object.range = tree.range;
    builder.place(object, root, fileEnd);
    tree.objects.push_back(std::move(object));
    auto members = builder.members(root.members, 0);

    for (auto& declaration : declarations(component)) {
        members.push_back(std::move(declaration));
    }

    std::stable_sort(
        members.begin(), members.end(), [](const Member& a, const Member& b) { return a.range.start < b.range.start; });
    tree.objects.front().members = std::move(members);
    // U35: the key of each object (the objects of the tree are in the order of their indexes).
    auto paths = componentObjectPaths(component);

    if (paths.size() == tree.objects.size()) {
        for (std::size_t i = 0; i < paths.size(); ++i) {
            tree.objects[i].path = std::move(paths[i]);
        }
    }

    return tree;
}

void TreeBuilder::place(Object& object, const ObjectNode& node, int32_t end)
{
    const auto fileId = object.range.fileId;
    const auto start = node.openBrace ? node.openBrace->span().end : object.range.end;
    object.closed = node.closingBrace && node.closingBrace->type() == Token::TokenType::RIGHT_BRACE &&
                    node.closingBrace->span().start >= start;
    object.body = Span{start, object.closed ? node.closingBrace->span().start : std::max(start, end), fileId};
}

std::optional<Span> TreeBuilder::spanOf(const std::shared_ptr<Expr>& expr)
{
    return expr ? std::optional(expr->span()) : std::nullopt;
}

TreeBuilder::Member TreeBuilder::declaration(const std::shared_ptr<Token>& name,
                                             const Span& range,
                                             std::optional<Span> value)
{
    Member member;
    member.kind = Member::Kind::Declaration;
    member.name = name->lexeme().toString();
    member.nameSpan = name->span();
    member.range = range.to(name->span());
    member.value = value;
    return member;
}

std::vector<TreeBuilder::Member> TreeBuilder::declarations(const ComponentStmt& component)
{
    std::vector<Member> members;

    for (const auto& property : component.properties) {
        members.push_back(declaration(property.name, property.span, spanOf(property.value)));
    }

    for (const auto& signal : component.signals) {
        members.push_back(declaration(signal.name, signal.span, std::nullopt));
    }

    for (const auto& field : component.fields) {
        members.push_back(declaration(
            field.name, field.declaration ? field.declaration->span() : field.name->span(), spanOf(field.initializer)));
    }

    for (const auto& method : component.methods) {
        const auto& body = method->body();
        members.push_back(
            declaration(method->name(), body ? method->span().to(body->span()) : method->span(), std::nullopt));
    }

    return members;
}

TreeBuilder::Member::Block TreeBuilder::block(const ObjectBlock& written,
                                              std::optional<Span> condition,
                                              const Span& after,
                                              std::size_t parent)
{
    Member::Block result;
    result.condition = condition;
    result.braces = written.openBrace != nullptr;
    result.range = Span{after.end, after.end, after.fileId};

    if (written.openBrace) {
        result.range = written.openBrace->span().to(written.closingBrace ? written.closingBrace->span()
                                                                         : written.openBrace->span());
    }
    else if (!written.members.empty()) {
        result.range = written.members.front()->span.to(written.members.back()->span);
    }

    result.members = members(written.members, parent);
    return result;
}

TreeBuilder::Member::Block TreeBuilder::stateBlock(std::string name,
                                                   const Span& nameSpan,
                                                   const std::shared_ptr<Token>& openBrace,
                                                   const std::shared_ptr<Token>& closingBrace,
                                                   const ObjectMembers& values,
                                                   std::size_t parent)
{
    Member::Block result;
    result.name = std::move(name);
    result.nameSpan = nameSpan;
    result.braces = true;
    result.range = openBrace->span();
    result.range.end = closingBrace ? closingBrace->span().end : m_tree.objects[parent].body.end;
    result.members = members(values, parent);
    return result;
}

std::vector<TreeBuilder::Member> TreeBuilder::members(const ObjectMembers& written, std::size_t parent)
{
    std::vector<Member> result;

    for (const auto& item : written) {
        Member member;
        member.range = item->span;

        switch (item->kind) {
            case ObjectMember::Kind::Id: {
                const auto& id = static_cast<const ObjectId&>(*item);
                member.kind = Member::Kind::Id;
                member.name = id.name->lexeme().toString();
                member.nameSpan = id.name->span();
                break;
            }
            case ObjectMember::Kind::Assignment: {
                const auto& assignment = static_cast<const PropertyAssignment&>(*item);
                member.kind = Member::Kind::Property;
                member.name = assignment.name();
                member.nameSpan = assignment.path.front()->span().to(assignment.path.back()->span());
                member.value = spanOf(assignment.value);
                member.isLiteral = assignment.isLiteral();
                break;
            }
            case ObjectMember::Kind::Behavior: {
                const auto& behavior = static_cast<const BehaviorMember&>(*item);
                member.kind = Member::Kind::Behavior;
                member.name = behavior.name();
                member.nameSpan = behavior.path.front()->span().to(behavior.path.back()->span());
                member.value = spanOf(behavior.value);
                break;
            }
            case ObjectMember::Kind::States: {
                const auto& states = static_cast<const StatesMember&>(*item);
                member.kind = Member::Kind::States;
                member.nameSpan = states.keyword->span();

                for (const auto& state : states.states) {
                    auto made = stateBlock(state.name->lexeme().toString(),
                                           state.name->span(),
                                           state.openBrace,
                                           state.closingBrace,
                                           state.values,
                                           parent);
                    made.condition = spanOf(state.condition);
                    member.blocks.push_back(std::move(made));
                }

                break;
            }
            case ObjectMember::Kind::Transitions: {
                const auto& transitions = static_cast<const TransitionsMember&>(*item);
                member.kind = Member::Kind::Transitions;
                member.nameSpan = transitions.keyword->span();

                for (const auto& transition : transitions.transitions) {
                    member.blocks.push_back(stateBlock(transition.name(),
                                                       transition.from->span().to(transition.to->span()),
                                                       transition.openBrace,
                                                       transition.closingBrace,
                                                       transition.motions,
                                                       parent));
                }

                break;
            }
            case ObjectMember::Kind::Handler: {
                const auto& handler = static_cast<const HandlerMember&>(*item);
                member.kind = Member::Kind::Handler;
                member.name = handler.name->lexeme().toString();
                member.nameSpan = handler.name->span();

                if (handler.function && handler.function->declaration()->body()) {
                    member.value = handler.function->declaration()->body()->span();
                }

                break;
            }
            case ObjectMember::Kind::Object: {
                const auto& node = static_cast<const ObjectNode&>(*item);
                Object object;
                object.className = node.type->lexeme().toString();
                object.classSpan = node.type->span();
                object.id = node.id() ? node.id()->name->lexeme().toString() : std::string();
                object.range = node.span;
                object.parent = parent;
                place(object, node, m_tree.objects[parent].body.end);
                member.kind = Member::Kind::Object;
                member.name = object.className;
                member.nameSpan = object.classSpan;
                member.object = m_tree.objects.size();
                m_tree.objects.push_back(std::move(object));
                auto children = members(node.members, member.object);
                m_tree.objects[member.object].members = std::move(children);
                break;
            }
            case ObjectMember::Kind::Repeat: {
                const auto& repeat = static_cast<const RepeatMember&>(*item);
                member.kind = Member::Kind::Repeat;
                member.nameSpan = repeat.keyword->span();
                member.value = spanOf(repeat.iterable);
                member.blocks.push_back(
                    block(repeat.body, std::nullopt, member.value.value_or(member.nameSpan), parent));
                break;
            }
            case ObjectMember::Kind::Condition: {
                const auto& condition = static_cast<const ConditionMember&>(*item);
                member.kind = Member::Kind::Condition;
                member.nameSpan = condition.branches.front().keyword->span();

                for (const auto& branch : condition.branches) {
                    const auto test = spanOf(branch.condition);
                    member.blocks.push_back(block(branch.body, test, test.value_or(branch.keyword->span()), parent));
                }

                if (condition.elseKeyword) {
                    member.blocks.push_back(
                        block(condition.otherwise, std::nullopt, condition.elseKeyword->span(), parent));
                }

                break;
            }
        }

        result.push_back(std::move(member));
    }

    return result;
}

} // namespace ikizama::core::compiler
