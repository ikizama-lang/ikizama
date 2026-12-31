#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/stmtvisitor.h>

#include <algorithm>
#include <map>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

bool sameExpr(const std::shared_ptr<Expr>& a, const std::shared_ptr<Expr>& b)
{
    return a && b ? *a == *b : a == b;
}

bool sameName(const std::shared_ptr<Token>& a, const std::shared_ptr<Token>& b)
{
    return a && b ? a->lexeme() == b->lexeme() : a == b;
}

bool sameNames(const std::vector<std::shared_ptr<Token>>& a, const std::vector<std::shared_ptr<Token>>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), sameName);
}

bool sameBlock(const ObjectBlock& a, const ObjectBlock& b)
{
    return (a.openBrace == nullptr) == (b.openBrace == nullptr) && sameMembers(a.members, b.members);
}

bool sameMember(const std::shared_ptr<ObjectMember>& a, const std::shared_ptr<ObjectMember>& b)
{
    if (a->kind != b->kind) {
        return false;
    }

    switch (a->kind) {
        case ObjectMember::Kind::Id:
            return sameName(static_cast<const ObjectId&>(*a).name, static_cast<const ObjectId&>(*b).name);
        case ObjectMember::Kind::Assignment: {
            const auto& x = static_cast<const PropertyAssignment&>(*a);
            const auto& y = static_cast<const PropertyAssignment&>(*b);
            return sameNames(x.path, y.path) && sameExpr(x.value, y.value);
        }
        case ObjectMember::Kind::Handler: {
            const auto& x = static_cast<const HandlerMember&>(*a);
            const auto& y = static_cast<const HandlerMember&>(*b);
            return sameName(x.name, y.name) && sameExpr(x.function, y.function);
        }
        case ObjectMember::Kind::Behavior: {
            const auto& x = static_cast<const BehaviorMember&>(*a);
            const auto& y = static_cast<const BehaviorMember&>(*b);
            return sameNames(x.path, y.path) && sameExpr(x.value, y.value);
        }
        case ObjectMember::Kind::States: {
            const auto& x = static_cast<const StatesMember&>(*a).states;
            const auto& y = static_cast<const StatesMember&>(*b).states;
            return std::equal(x.begin(), x.end(), y.begin(), y.end(), [](const auto& p, const auto& q) {
                return sameName(p.name, q.name) && sameExpr(p.condition, q.condition) &&
                       sameMembers(p.values, q.values);
            });
        }
        case ObjectMember::Kind::Transitions: {
            const auto& x = static_cast<const TransitionsMember&>(*a).transitions;
            const auto& y = static_cast<const TransitionsMember&>(*b).transitions;
            return std::equal(x.begin(), x.end(), y.begin(), y.end(), [](const auto& p, const auto& q) {
                return p.name() == q.name() && sameMembers(p.motions, q.motions);
            });
        }
        case ObjectMember::Kind::Object: {
            const auto& x = static_cast<const ObjectNode&>(*a);
            const auto& y = static_cast<const ObjectNode&>(*b);
            return sameName(x.type, y.type) && sameMembers(x.members, y.members);
        }
        case ObjectMember::Kind::Repeat: {
            const auto& x = static_cast<const RepeatMember&>(*a);
            const auto& y = static_cast<const RepeatMember&>(*b);
            return sameNames(x.variables, y.variables) && sameExpr(x.iterable, y.iterable) && sameBlock(x.body, y.body);
        }
        case ObjectMember::Kind::Condition: {
            const auto& x = static_cast<const ConditionMember&>(*a);
            const auto& y = static_cast<const ConditionMember&>(*b);
            return std::equal(x.branches.begin(),
                              x.branches.end(),
                              y.branches.begin(),
                              y.branches.end(),
                              [](const auto& p, const auto& q) {
                                  return sameExpr(p.condition, q.condition) && sameBlock(p.body, q.body);
                              }) &&
                   (x.elseKeyword == nullptr) == (y.elseKeyword == nullptr) && sameBlock(x.otherwise, y.otherwise);
        }
    }

    return false;
}

} // namespace

bool ikizama::core::compiler::sameMembers(const ObjectMembers& a, const ObjectMembers& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), sameMember);
}

void ikizama::core::compiler::forEachObjectExpression(const ObjectMembers& members,
                                                      const std::function<void(const std::shared_ptr<Expr>&)>& visit)
{
    const auto expression = [&visit](const std::shared_ptr<Expr>& expr) {
        if (expr) {
            visit(expr);
        }
    };

    for (const auto& member : members) {
        switch (member->kind) {
            case ObjectMember::Kind::Id:
                break;
            case ObjectMember::Kind::Assignment:
                expression(static_cast<const PropertyAssignment&>(*member).value);
                break;
            case ObjectMember::Kind::Handler:
                expression(static_cast<const HandlerMember&>(*member).function);
                break;
            case ObjectMember::Kind::Behavior:
                expression(static_cast<const BehaviorMember&>(*member).value);
                break;
            case ObjectMember::Kind::States:
                for (const auto& state : static_cast<const StatesMember&>(*member).states) {
                    expression(state.condition);
                    forEachObjectExpression(state.values, visit);
                }

                break;
            case ObjectMember::Kind::Transitions:
                for (const auto& transition : static_cast<const TransitionsMember&>(*member).transitions) {
                    forEachObjectExpression(transition.motions, visit);
                }

                break;
            case ObjectMember::Kind::Object:
                forEachObjectExpression(static_cast<const ObjectNode&>(*member).members, visit);
                break;
            case ObjectMember::Kind::Repeat: {
                const auto& repeat = static_cast<const RepeatMember&>(*member);
                expression(repeat.iterable);
                forEachObjectExpression(repeat.body.members, visit);
                break;
            }
            case ObjectMember::Kind::Condition: {
                const auto& condition = static_cast<const ConditionMember&>(*member);

                for (const auto& branch : condition.branches) {
                    expression(branch.condition);
                    forEachObjectExpression(branch.body.members, visit);
                }

                forEachObjectExpression(condition.otherwise.members, visit);
                break;
            }
        }
    }
}

void ikizama::core::compiler::forEachObject(const ObjectMembers& members,
                                            const std::function<void(const ObjectNode&)>& visit)
{
    for (const auto& member : members) {
        switch (member->kind) {
            case ObjectMember::Kind::Object: {
                const auto& node = static_cast<const ObjectNode&>(*member);
                visit(node);
                forEachObject(node.members, visit);
                break;
            }
            case ObjectMember::Kind::Repeat:
                forEachObject(static_cast<const RepeatMember&>(*member).body.members, visit);
                break;
            case ObjectMember::Kind::Condition: {
                const auto& condition = static_cast<const ConditionMember&>(*member);

                for (const auto& branch : condition.branches) {
                    forEachObject(branch.body.members, visit);
                }

                forEachObject(condition.otherwise.members, visit);
                break;
            }
            default:
                break;
        }
    }
}

std::vector<std::string> ikizama::core::compiler::componentObjectPaths(const ComponentStmt& component)
{
    std::vector<std::string> paths;

    if (!component.root) {
        return paths;
    }

    const auto set = [&paths](const ObjectNode& node, std::string path) {
        const auto index = static_cast<std::size_t>(std::max(0, node.index));

        if (paths.size() <= index) {
            paths.resize(index + 1);
        }

        paths[index] = std::move(path);
    };
    set(*component.root, component.name() ? component.name()->lexeme().toString() : std::string());
    std::map<std::string, int> counts;
    forEachObject(component.root->members, [&](const ObjectNode& node) {
        // The last part of the name of its class.
        auto part = node.type ? node.type->lexeme().toString() : std::string();

        if (const auto separator = part.rfind("::"); separator != std::string::npos) {
            part = part.substr(separator + 2);
        }

        const auto parent = node.parent != nullptr ? static_cast<std::size_t>(node.parent->index) : 0;
        auto path = (parent < paths.size() ? paths[parent] : std::string()) + "/" + part;

        if (const auto count = ++counts[path]; count > 1) {
            path += "#" + std::to_string(count);
        }

        set(node, std::move(path));
    });
    return paths;
}

bool ikizama::core::compiler::isComponentFile(const std::string& name)
{
    return name.ends_with(".ikui");
}

std::string PropertyAssignment::name() const
{
    std::string result;

    for (const auto& part : path) {
        result += (result.empty() ? "" : ".") + part->lexeme().toString();
    }

    return result;
}

std::string TransitionsMember::Transition::name() const
{
    const auto text = [](const std::shared_ptr<Token>& state) {
        return state->type() == Token::TokenType::STAR ? std::string("*") : state->lexeme().toString();
    };
    return text(from) + " -> " + text(to);
}

std::string BehaviorMember::name() const
{
    std::string result;

    for (const auto& part : path) {
        result += (result.empty() ? "" : ".") + part->lexeme().toString();
    }

    return result;
}

bool PropertyAssignment::isLiteral() const
{
    if (!value) {
        return false;
    }

    if (const auto* unary = dynamic_cast<const UnaryExpr*>(value.get())) {
        return unary->operatorToken()->type() == Token::TokenType::MINUS &&
               unary->rightExpr()->type() == Expr::Type::LITERAL;
    }

    return value->type() == Expr::Type::LITERAL;
}

const ObjectId* ObjectNode::id() const
{
    for (const auto& member : members) {
        if (member->kind == Kind::Id) {
            return static_cast<const ObjectId*>(member.get());
        }
    }

    return nullptr;
}

std::string ObjectNode::variable() const
{
    if (isRoot()) {
        return "this";
    }

    const auto* named = id();
    return named && named->name ? named->name->lexeme().toString() : "$" + std::to_string(index);
}

ComponentStmt::ComponentStmt(const std::shared_ptr<Token>& keyword,
                             const std::shared_ptr<Token>& name,
                             std::optional<ClassStmt::Base> base)
    : Stmt(Stmt::Type::Component)
    , m_keyword(keyword)
    , m_name(name)
    , m_base(std::move(base))
{
}

bool ComponentStmt::operator==(const Stmt& other) const
{
    if (type() != other.type()) {
        return false;
    }

    const auto& component = static_cast<const ComponentStmt&>(other);
    return sameName(m_name, component.m_name) && m_base.has_value() == component.m_base.has_value() &&
           (!m_base || m_base->type == component.m_base->type) &&
           std::equal(properties.begin(),
                      properties.end(),
                      component.properties.begin(),
                      component.properties.end(),
                      [](const Property& a, const Property& b) {
                          return sameName(a.name, b.name) && a.type == b.type && sameExpr(a.value, b.value);
                      }) &&
           std::equal(signals.begin(),
                      signals.end(),
                      component.signals.begin(),
                      component.signals.end(),
                      [](const Signal& a, const Signal& b) {
                          return sameName(a.name, b.name) && std::equal(a.parameters.begin(),
                                                                        a.parameters.end(),
                                                                        b.parameters.begin(),
                                                                        b.parameters.end(),
                                                                        [](const auto& p, const auto& q) {
                                                                            return sameName(p.name, q.name) &&
                                                                                   p.type == q.type;
                                                                        });
                      }) &&
           std::equal(fields.begin(),
                      fields.end(),
                      component.fields.begin(),
                      component.fields.end(),
                      [](const ClassStmt::Field& a, const ClassStmt::Field& b) {
                          return sameName(a.name, b.name) && a.type == b.type && sameExpr(a.initializer, b.initializer);
                      }) &&
           std::equal(methods.begin(),
                      methods.end(),
                      component.methods.begin(),
                      component.methods.end(),
                      [](const auto& a, const auto& b) { return *a == *b; }) &&
           sameMembers(root ? root->members : ObjectMembers{},
                       component.root ? component.root->members : ObjectMembers{});
}

bool ComponentStmt::operator!=(const Stmt& other) const
{
    return !(*this == other);
}

Variant ComponentStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ComponentStmt::line() const
{
    return m_keyword->line();
}

ikisize_t ComponentStmt::column() const
{
    return m_keyword->column();
}
