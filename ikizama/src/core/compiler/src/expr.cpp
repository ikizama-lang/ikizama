#include <ikizama/core/common/bytes.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/exprvisitor.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/common/utils.h>

#include <algorithm>
#include <cassert>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::common::utils;

constexpr ikisize_t INVALID_LINE = -1;
constexpr ikisize_t INVALID_COLUMN = -1;

namespace {

// Structural equality of two chains, walking their left spines with a loop (T16b).
bool chainEquals(const Expr& a, const Expr& b)
{
    const Expr* first = &a;
    const Expr* second = &b;

    while (true) {
        if (first->type() != second->type()) {
            return false;
        }

        if (!isChainNode(*first)) {
            return *first == *second;
        }

        if (!checkPtrs(chainOperator(*first), chainOperator(*second)) ||
            !checkPtrs(chainRight(*first), chainRight(*second))) {
            return false;
        }

        const auto& nextFirst = chainLeft(*first);
        const auto& nextSecond = chainLeft(*second);

        if (!nextFirst || !nextSecond) {
            return nextFirst == nextSecond;
        }

        first = nextFirst.get();
        second = nextSecond.get();
    }
}

} // namespace

namespace ikizama {
namespace core {
namespace compiler {

bool isChainNode(const Expr& expr)
{
    return expr.type() == Expr::Type::BINARY || expr.type() == Expr::Type::LOGICAL;
}

const std::shared_ptr<Expr>& chainLeft(const Expr& expr)
{
    assert(isChainNode(expr));
    return expr.type() == Expr::Type::BINARY ? static_cast<const BinaryExpr&>(expr).leftExpr()
                                             : static_cast<const LogicalExpr&>(expr).leftExpr();
}

const std::shared_ptr<Expr>& chainRight(const Expr& expr)
{
    assert(isChainNode(expr));
    return expr.type() == Expr::Type::BINARY ? static_cast<const BinaryExpr&>(expr).rightExpr()
                                             : static_cast<const LogicalExpr&>(expr).rightExpr();
}

const std::shared_ptr<Token>& chainOperator(const Expr& expr)
{
    assert(isChainNode(expr));
    return expr.type() == Expr::Type::BINARY ? static_cast<const BinaryExpr&>(expr).operatorToken()
                                             : static_cast<const LogicalExpr&>(expr).operatorToken();
}

std::vector<const Expr*> leftSpine(const Expr& root, const std::function<bool(const Expr&)>& follow)
{
    std::vector<const Expr*> spine;

    for (const Expr* node = &root; node && isChainNode(*node) && (!follow || follow(*node));
         node = chainLeft(*node).get()) {
        spine.push_back(node);
    }

    std::reverse(spine.begin(), spine.end());
    return spine;
}

void releaseLeftSpine(std::shared_ptr<Expr>& left)
{
    // Without this loop, destroying a long chain would recurse once per node (each node owns its left
    // operand). Every node taken here is detached from its left operand before being destroyed, so its own
    // destructor finds an empty spine. Shared nodes stop the walk: they are destroyed by their last owner.
    std::shared_ptr<Expr> node = std::move(left);

    while (node && node.use_count() == 1 && isChainNode(*node)) {
        std::shared_ptr<Expr> next = node->type() == Expr::Type::BINARY
                                         ? std::move(static_cast<BinaryExpr&>(*node).m_leftExpr)
                                         : std::move(static_cast<LogicalExpr&>(*node).m_leftExpr);
        node = std::move(next);
    }
}

} // namespace compiler
} // namespace core
} // namespace ikizama

bool Expr::operator==(const Expr& other) const
{
    return m_type == other.m_type;
}

bool Expr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

Expr::Type Expr::type() const
{
    return m_type;
}

Expr::Expr(Type type) : m_type(type)
{
}

BinaryExpr::BinaryExpr(const std::shared_ptr<Expr>& leftExpr,
                       const std::shared_ptr<Expr>& rightExpr,
                       const std::shared_ptr<Token>& operatorToken)
    : Expr(Expr::Type::BINARY)
    , m_leftExpr(leftExpr)
    , m_rightExpr(rightExpr)
    , m_operatorToken(operatorToken)
{
}

bool BinaryExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && this->operator==(static_cast<const BinaryExpr&>(other));
}

bool BinaryExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

BinaryExpr::~BinaryExpr()
{
    releaseLeftSpine(m_leftExpr);
}

bool BinaryExpr::operator==(const BinaryExpr& other) const
{
    return chainEquals(*this, other);
}

bool BinaryExpr::operator!=(const BinaryExpr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& BinaryExpr::leftExpr() const
{
    return m_leftExpr;
}

const std::shared_ptr<Expr>& BinaryExpr::rightExpr() const
{
    return m_rightExpr;
}

const std::shared_ptr<Token>& BinaryExpr::operatorToken() const
{
    return m_operatorToken;
}

Variant BinaryExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t BinaryExpr::line() const
{
    return m_operatorToken ? m_operatorToken->line() : INVALID_LINE;
}

ikisize_t BinaryExpr::column() const
{
    return m_operatorToken ? m_operatorToken->column() : INVALID_COLUMN;
}

GroupingExpr::GroupingExpr(const std::shared_ptr<Expr>& expr) : Expr(Expr::Type::GROUPING), m_expr(expr)
{
}

bool GroupingExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && this->operator==(static_cast<const GroupingExpr&>(other));
}

bool GroupingExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

bool GroupingExpr::operator==(const GroupingExpr& other) const
{
    return checkPtrs(m_expr, other.m_expr);
}

bool GroupingExpr::operator!=(const GroupingExpr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& GroupingExpr::expr() const
{
    return m_expr;
}

Variant GroupingExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t GroupingExpr::line() const
{
    return m_expr ? m_expr->line() : INVALID_LINE;
}

ikisize_t GroupingExpr::column() const
{
    return m_expr ? m_expr->column() : INVALID_COLUMN;
}

LiteralExpr::LiteralExpr(const std::shared_ptr<Token>& literal) : Expr(Expr::Type::LITERAL), m_literal(literal)
{
}

bool LiteralExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && this->operator==(static_cast<const LiteralExpr&>(other));
}

bool LiteralExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

bool LiteralExpr::operator==(const LiteralExpr& other) const
{
    return checkPtrs(m_literal, other.m_literal);
}

bool LiteralExpr::operator!=(const LiteralExpr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& LiteralExpr::literal() const
{
    return m_literal;
}

Variant LiteralExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t LiteralExpr::line() const
{
    return m_literal ? m_literal->line() : INVALID_LINE;
}

ikisize_t LiteralExpr::column() const
{
    return m_literal ? m_literal->column() : INVALID_COLUMN;
}

UnaryExpr::UnaryExpr(const std::shared_ptr<Expr>& rightExpr, const std::shared_ptr<Token>& operatorToken)
    : Expr(Expr::Type::UNARY)
    , m_rightExpr(rightExpr)
    , m_operatorToken(operatorToken)
{
}

bool UnaryExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && this->operator==(static_cast<const UnaryExpr&>(other));
}

bool UnaryExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

bool UnaryExpr::operator==(const UnaryExpr& other) const
{
    return checkPtrs(m_rightExpr, other.m_rightExpr) && checkPtrs(m_operatorToken, other.m_operatorToken);
}

bool UnaryExpr::operator!=(const UnaryExpr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& UnaryExpr::rightExpr() const
{
    return m_rightExpr;
}

const std::shared_ptr<Token>& UnaryExpr::operatorToken() const
{
    return m_operatorToken;
}

Variant UnaryExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t UnaryExpr::line() const
{
    return m_operatorToken ? m_operatorToken->line() : INVALID_LINE;
}

ikisize_t UnaryExpr::column() const
{
    return m_operatorToken ? m_operatorToken->column() : INVALID_COLUMN;
}

VariableExpr::VariableExpr(const std::shared_ptr<Token>& name) : Expr(Expr::Type::VARIABLE), m_name(name)
{
}

bool VariableExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && this->operator==(static_cast<const VariableExpr&>(other));
}

bool VariableExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

bool VariableExpr::operator==(const VariableExpr& other) const
{
    return checkPtrs(m_name, other.m_name) && m_typeArguments == other.m_typeArguments;
}

bool VariableExpr::operator!=(const VariableExpr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& VariableExpr::name() const
{
    return m_name;
}

Variant VariableExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t VariableExpr::line() const
{
    return m_name ? m_name->line() : INVALID_LINE;
}

ikisize_t VariableExpr::column() const
{
    return m_name ? m_name->column() : INVALID_COLUMN;
}

AssignmentExpr::AssignmentExpr(const std::shared_ptr<Expr>& value, const std::shared_ptr<Token>& name)
    : Expr(Expr::Type::ASSIGNMENT)
    , m_value(value)
    , m_name(name)
{
}

bool AssignmentExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && this->operator==(static_cast<const AssignmentExpr&>(other));
}

bool AssignmentExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

bool AssignmentExpr::operator==(const AssignmentExpr& other) const
{
    return checkPtrs(m_value, other.m_value) && checkPtrs(m_name, other.m_name);
}

bool AssignmentExpr::operator!=(const AssignmentExpr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& AssignmentExpr::value() const
{
    return m_value;
}

const std::shared_ptr<Token>& AssignmentExpr::name() const
{
    return m_name;
}

Variant AssignmentExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t AssignmentExpr::line() const
{
    return m_name ? m_name->line() : INVALID_LINE;
}

ikisize_t AssignmentExpr::column() const
{
    return m_name ? m_name->column() : INVALID_COLUMN;
}

LogicalExpr::LogicalExpr(const std::shared_ptr<Expr>& leftExpr,
                         const std::shared_ptr<Expr>& rightExpr,
                         const std::shared_ptr<Token>& operatorToken)
    : Expr(Expr::Type::LOGICAL)
    , m_leftExpr(leftExpr)
    , m_rightExpr(rightExpr)
    , m_operatorToken(operatorToken)
{
}

bool LogicalExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && this->operator==(static_cast<const LogicalExpr&>(other));
}

bool LogicalExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

LogicalExpr::~LogicalExpr()
{
    releaseLeftSpine(m_leftExpr);
}

bool LogicalExpr::operator==(const LogicalExpr& other) const
{
    return chainEquals(*this, other);
}

bool LogicalExpr::operator!=(const LogicalExpr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& LogicalExpr::leftExpr() const
{
    return m_leftExpr;
}

const std::shared_ptr<Expr>& LogicalExpr::rightExpr() const
{
    return m_rightExpr;
}

const std::shared_ptr<Token>& LogicalExpr::operatorToken() const
{
    return m_operatorToken;
}

Variant LogicalExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t LogicalExpr::line() const
{
    return m_operatorToken ? m_operatorToken->line() : INVALID_LINE;
}

ikisize_t LogicalExpr::column() const
{
    return m_operatorToken ? m_operatorToken->column() : INVALID_COLUMN;
}

CallExpr::CallExpr(const std::shared_ptr<Expr>& callee,
                   const std::shared_ptr<Token>& paren,
                   const ArgumentsPtrType& arguments)
    : Expr(Expr::Type::CALL)
    , m_callee(callee)
    , m_paren(paren)
    , m_arguments(arguments)
{
}

bool CallExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && this->operator==(static_cast<const CallExpr&>(other));
}

bool CallExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

bool CallExpr::operator==(const CallExpr& other) const
{
    if (m_argumentNames.size() != other.m_argumentNames.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_argumentNames.size(); ++i) {
        if (!checkPtrs(m_argumentNames[i], other.m_argumentNames[i])) {
            return false;
        }
    }

    return checkPtrs(m_callee, other.m_callee) && checkPtrs(m_paren, other.m_paren) &&
           checkPtrsContainers(m_arguments, other.m_arguments);
}

bool CallExpr::operator!=(const CallExpr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& CallExpr::callee() const
{
    return m_callee;
}

const std::shared_ptr<Token>& CallExpr::paren() const
{
    return m_paren;
}

const CallExpr::ArgumentsPtrType& CallExpr::arguments() const
{
    return m_arguments;
}

Variant CallExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t CallExpr::line() const
{
    return m_paren ? m_paren->line() : INVALID_LINE;
}

ikisize_t CallExpr::column() const
{
    return m_paren ? m_paren->column() : INVALID_COLUMN;
}

GetExpr::GetExpr(const std::shared_ptr<Expr>& object, const std::shared_ptr<Token>& name)
    : Expr(Expr::Type::GET)
    , m_object(object)
    , m_name(name)
{
}

bool GetExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& get = static_cast<const GetExpr&>(other);
    return checkPtrs(m_object, get.m_object) && checkPtrs(m_name, get.m_name) &&
           (m_super != nullptr) == (get.m_super != nullptr) && m_typeArguments == get.m_typeArguments &&
           m_propertyObject == get.m_propertyObject;
}

bool GetExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& GetExpr::object() const
{
    return m_object;
}

const std::shared_ptr<Token>& GetExpr::name() const
{
    return m_name;
}

Variant GetExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t GetExpr::line() const
{
    return m_name ? m_name->line() : INVALID_LINE;
}

ikisize_t GetExpr::column() const
{
    return m_name ? m_name->column() : INVALID_COLUMN;
}

SetExpr::SetExpr(const std::shared_ptr<Expr>& object,
                 const std::shared_ptr<Token>& name,
                 const std::shared_ptr<Expr>& value)
    : Expr(Expr::Type::SET)
    , m_object(object)
    , m_name(name)
    , m_value(value)
{
}

bool SetExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& set = static_cast<const SetExpr&>(other);
    return checkPtrs(m_object, set.m_object) && checkPtrs(m_name, set.m_name) && checkPtrs(m_value, set.m_value);
}

bool SetExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& SetExpr::object() const
{
    return m_object;
}

const std::shared_ptr<Token>& SetExpr::name() const
{
    return m_name;
}

const std::shared_ptr<Expr>& SetExpr::value() const
{
    return m_value;
}

Variant SetExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t SetExpr::line() const
{
    return m_name ? m_name->line() : INVALID_LINE;
}

ikisize_t SetExpr::column() const
{
    return m_name ? m_name->column() : INVALID_COLUMN;
}

ListExpr::ListExpr(const std::shared_ptr<Token>& bracket, std::vector<std::shared_ptr<Expr>> elements)
    : Expr(Expr::Type::LIST)
    , m_bracket(bracket)
    , m_elements(std::move(elements))
{
}

bool ListExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& list = static_cast<const ListExpr&>(other);

    if (m_elements.size() != list.m_elements.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_elements.size(); ++i) {
        if (!checkPtrs(m_elements[i], list.m_elements[i])) {
            return false;
        }
    }

    return true;
}

bool ListExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& ListExpr::bracket() const
{
    return m_bracket;
}

const std::vector<std::shared_ptr<Expr>>& ListExpr::elements() const
{
    return m_elements;
}

Variant ListExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ListExpr::line() const
{
    return m_bracket ? m_bracket->line() : INVALID_LINE;
}

ikisize_t ListExpr::column() const
{
    return m_bracket ? m_bracket->column() : INVALID_COLUMN;
}

bool Pattern::isIgnored() const
{
    return name && name->lexeme().toString() == "_";
}

std::vector<std::shared_ptr<Token>> Pattern::names() const
{
    std::vector<std::shared_ptr<Token>> result;

    if (!isTuple()) {
        if (!isIgnored()) {
            result.push_back(name);
        }

        return result;
    }

    for (const auto& element : elements) {
        const auto inner = element.names();
        result.insert(result.end(), inner.begin(), inner.end());
    }

    return result;
}

std::string Pattern::shape() const
{
    if (!isTuple()) {
        return name->lexeme().toString();
    }

    std::string text;

    for (const auto& element : elements) {
        text += (text.empty() ? "(" : ", ") + element.shape();
    }

    return text + ")";
}

bool Pattern::operator==(const Pattern& other) const
{
    if (isTuple() != other.isTuple()) {
        return false;
    }

    if (!isTuple()) {
        return *name == *other.name;
    }

    return elements == other.elements;
}

TupleExpr::TupleExpr(const std::shared_ptr<Token>& paren, std::vector<std::shared_ptr<Expr>> elements)
    : Expr(Expr::Type::TUPLE)
    , m_paren(paren)
    , m_elements(std::move(elements))
{
}

bool TupleExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& tuple = static_cast<const TupleExpr&>(other);

    if (m_elements.size() != tuple.m_elements.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_elements.size(); ++i) {
        if (!checkPtrs(m_elements[i], tuple.m_elements[i])) {
            return false;
        }
    }

    return true;
}

bool TupleExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& TupleExpr::paren() const
{
    return m_paren;
}

const std::vector<std::shared_ptr<Expr>>& TupleExpr::elements() const
{
    return m_elements;
}

Variant TupleExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t TupleExpr::line() const
{
    return m_paren ? m_paren->line() : INVALID_LINE;
}

ikisize_t TupleExpr::column() const
{
    return m_paren ? m_paren->column() : INVALID_COLUMN;
}

DestructureExpr::DestructureExpr(Pattern target,
                                 const std::shared_ptr<Token>& equals,
                                 const std::shared_ptr<Expr>& value)
    : Expr(Expr::Type::DESTRUCTURE)
    , m_target(std::move(target))
    , m_equals(equals)
    , m_value(value)
{
}

bool DestructureExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& destructure = static_cast<const DestructureExpr&>(other);
    return m_target == destructure.m_target && checkPtrs(m_value, destructure.m_value);
}

bool DestructureExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const Pattern& DestructureExpr::target() const
{
    return m_target;
}

const std::shared_ptr<Token>& DestructureExpr::equals() const
{
    return m_equals;
}

const std::shared_ptr<Expr>& DestructureExpr::value() const
{
    return m_value;
}

Variant DestructureExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t DestructureExpr::line() const
{
    return m_equals ? m_equals->line() : INVALID_LINE;
}

ikisize_t DestructureExpr::column() const
{
    return m_equals ? m_equals->column() : INVALID_COLUMN;
}

MapExpr::MapExpr(const std::shared_ptr<Token>& brace, std::vector<Entry> entries)
    : Expr(Expr::Type::MAP)
    , m_brace(brace)
    , m_entries(std::move(entries))
{
}

bool MapExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& map = static_cast<const MapExpr&>(other);

    if (m_entries.size() != map.m_entries.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_entries.size(); ++i) {
        if (!checkPtrs(m_entries[i].first, map.m_entries[i].first) ||
            !checkPtrs(m_entries[i].second, map.m_entries[i].second)) {
            return false;
        }
    }

    return true;
}

bool MapExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& MapExpr::brace() const
{
    return m_brace;
}

const std::vector<MapExpr::Entry>& MapExpr::entries() const
{
    return m_entries;
}

Variant MapExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t MapExpr::line() const
{
    return m_brace ? m_brace->line() : INVALID_LINE;
}

ikisize_t MapExpr::column() const
{
    return m_brace ? m_brace->column() : INVALID_COLUMN;
}

IndexExpr::IndexExpr(const std::shared_ptr<Expr>& object,
                     const std::shared_ptr<Token>& bracket,
                     const std::shared_ptr<Expr>& index,
                     const std::shared_ptr<Expr>& value)
    : Expr(value ? Expr::Type::INDEX_SET : Expr::Type::INDEX)
    , m_object(object)
    , m_bracket(bracket)
    , m_index(index)
    , m_value(value)
{
}

bool IndexExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& index = static_cast<const IndexExpr&>(other);
    return checkPtrs(m_object, index.m_object) && checkPtrs(m_index, index.m_index) &&
           checkPtrs(m_value, index.m_value);
}

bool IndexExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& IndexExpr::object() const
{
    return m_object;
}

const std::shared_ptr<Token>& IndexExpr::bracket() const
{
    return m_bracket;
}

const std::shared_ptr<Expr>& IndexExpr::index() const
{
    return m_index;
}

const std::shared_ptr<Expr>& IndexExpr::value() const
{
    return m_value;
}

Variant IndexExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t IndexExpr::line() const
{
    return m_bracket ? m_bracket->line() : INVALID_LINE;
}

ikisize_t IndexExpr::column() const
{
    return m_bracket ? m_bracket->column() : INVALID_COLUMN;
}

InterpolationExpr::InterpolationExpr(const std::shared_ptr<Token>& start,
                                     std::vector<RawString> texts,
                                     std::vector<Placeholder> placeholders)
    : Expr(Expr::Type::INTERPOLATION)
    , m_start(start)
    , m_texts(std::move(texts))
    , m_placeholders(std::move(placeholders))
{
    assert(m_texts.size() == m_placeholders.size() + 1);
}

bool InterpolationExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& interpolation = static_cast<const InterpolationExpr&>(other);

    if (m_texts != interpolation.m_texts || m_placeholders.size() != interpolation.m_placeholders.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_placeholders.size(); ++i) {
        if (!checkPtrs(m_placeholders[i].value, interpolation.m_placeholders[i].value) ||
            !checkPtrs(m_placeholders[i].spec, interpolation.m_placeholders[i].spec)) {
            return false;
        }
    }

    return true;
}

bool InterpolationExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& InterpolationExpr::start() const
{
    return m_start;
}

const std::vector<RawString>& InterpolationExpr::texts() const
{
    return m_texts;
}

const std::vector<InterpolationExpr::Placeholder>& InterpolationExpr::placeholders() const
{
    return m_placeholders;
}

Variant InterpolationExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t InterpolationExpr::line() const
{
    return m_start ? m_start->line() : INVALID_LINE;
}

ikisize_t InterpolationExpr::column() const
{
    return m_start ? m_start->column() : INVALID_COLUMN;
}

TypeofExpr::TypeofExpr(const std::shared_ptr<Token>& keyword, const std::shared_ptr<Expr>& operand)
    : Expr(Expr::Type::TYPEOF)
    , m_keyword(keyword)
    , m_operand(operand)
{
}

bool TypeofExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && checkPtrs(m_operand, static_cast<const TypeofExpr&>(other).m_operand);
}

bool TypeofExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& TypeofExpr::keyword() const
{
    return m_keyword;
}

const std::shared_ptr<Expr>& TypeofExpr::operand() const
{
    return m_operand;
}

Variant TypeofExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t TypeofExpr::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t TypeofExpr::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}

IsExpr::IsExpr(const std::shared_ptr<Expr>& operand,
               const std::shared_ptr<Token>& keyword,
               const ::ikizama::core::common::Type& writtenType,
               const Span& typeSpan,
               std::vector<std::shared_ptr<Token>> typeNames)
    : Expr(Expr::Type::IS)
    , m_operand(operand)
    , m_keyword(keyword)
    , m_writtenType(writtenType)
    , m_typeSpan(typeSpan)
    , m_typeNames(std::move(typeNames))
{
}

bool IsExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& is = static_cast<const IsExpr&>(other);
    return checkPtrs(m_operand, is.m_operand) && m_writtenType == is.m_writtenType;
}

bool IsExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& IsExpr::operand() const
{
    return m_operand;
}

const std::shared_ptr<Token>& IsExpr::keyword() const
{
    return m_keyword;
}

const ::ikizama::core::common::Type& IsExpr::writtenType() const
{
    return m_writtenType;
}

const Span& IsExpr::typeSpan() const
{
    return m_typeSpan;
}

const std::vector<std::shared_ptr<Token>>& IsExpr::typeNames() const
{
    return m_typeNames;
}

Variant IsExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t IsExpr::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t IsExpr::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}

ErrorExpr::ErrorExpr(const std::shared_ptr<Token>& at) : Expr(Expr::Type::ERROR), m_at(at)
{
}

bool ErrorExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && checkPtrs(m_at, static_cast<const ErrorExpr&>(other).m_at);
}

bool ErrorExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& ErrorExpr::at() const
{
    return m_at;
}

Variant ErrorExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ErrorExpr::line() const
{
    return m_at ? m_at->line() : INVALID_LINE;
}

ikisize_t ErrorExpr::column() const
{
    return m_at ? m_at->column() : INVALID_COLUMN;
}

PropagateExpr::PropagateExpr(const std::shared_ptr<Expr>& operand, const std::shared_ptr<Token>& question)
    : Expr(Expr::Type::PROPAGATE)
    , m_operand(operand)
    , m_question(question)
{
}

bool PropagateExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && checkPtrs(m_operand, static_cast<const PropagateExpr&>(other).m_operand);
}

bool PropagateExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& PropagateExpr::operand() const
{
    return m_operand;
}

const std::shared_ptr<Token>& PropagateExpr::question() const
{
    return m_question;
}

Variant PropagateExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t PropagateExpr::line() const
{
    return m_question ? m_question->line() : INVALID_LINE;
}

ikisize_t PropagateExpr::column() const
{
    return m_question ? m_question->column() : INVALID_COLUMN;
}

OptionalChainExpr::OptionalChainExpr(const std::shared_ptr<Expr>& chain)
    : Expr(Expr::Type::OPTIONAL_CHAIN)
    , m_chain(chain)
{
}

bool OptionalChainExpr::operator==(const Expr& other) const
{
    return this->Expr::operator==(other) && checkPtrs(m_chain, static_cast<const OptionalChainExpr&>(other).m_chain);
}

bool OptionalChainExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& OptionalChainExpr::chain() const
{
    return m_chain;
}

Variant OptionalChainExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t OptionalChainExpr::line() const
{
    return m_chain ? m_chain->line() : INVALID_LINE;
}

ikisize_t OptionalChainExpr::column() const
{
    return m_chain ? m_chain->column() : INVALID_COLUMN;
}

FunctionExpr::FunctionExpr(const std::shared_ptr<Token>& start,
                           const std::shared_ptr<FunDeclarationStmt>& declaration,
                           std::vector<bool> typedParameters,
                           bool typedReturn,
                           const std::shared_ptr<Token>& arrow,
                           const std::shared_ptr<Expr>& expression)
    : Expr(Expr::Type::FUNCTION)
    , m_start(start)
    , m_declaration(declaration)
    , m_typedParameters(std::move(typedParameters))
    , m_typedReturn(typedReturn)
    , m_arrow(arrow)
    , m_expression(expression)
{
}

bool FunctionExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& function = static_cast<const FunctionExpr&>(other);
    const bool declarations = m_declaration && function.m_declaration ? *m_declaration == *function.m_declaration
                                                                      : m_declaration == function.m_declaration;
    return declarations && m_typedParameters == function.m_typedParameters && m_typedReturn == function.m_typedReturn &&
           checkPtrs(m_expression, function.m_expression);
}

bool FunctionExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

Variant FunctionExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t FunctionExpr::line() const
{
    return m_start ? m_start->line() : INVALID_LINE;
}

ikisize_t FunctionExpr::column() const
{
    return m_start ? m_start->column() : INVALID_COLUMN;
}

IfExpr::IfExpr(std::vector<Branch> branches,
               const std::shared_ptr<Token>& elseKeyword,
               const std::shared_ptr<Expr>& elseValue)
    : Expr(Expr::Type::IF)
    , m_branches(std::move(branches))
    , m_elseKeyword(elseKeyword)
    , m_elseValue(elseValue)
{
}

bool IfExpr::operator==(const Expr& other) const
{
    if (!this->Expr::operator==(other)) {
        return false;
    }

    const auto& ifExpr = static_cast<const IfExpr&>(other);

    if (m_branches.size() != ifExpr.m_branches.size() || !checkPtrs(m_elseValue, ifExpr.m_elseValue)) {
        return false;
    }

    for (std::size_t i = 0; i < m_branches.size(); ++i) {
        if (!checkPtrs(m_branches[i].condition, ifExpr.m_branches[i].condition) ||
            !checkPtrs(m_branches[i].value, ifExpr.m_branches[i].value)) {
            return false;
        }
    }

    return true;
}

bool IfExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

Variant IfExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t IfExpr::line() const
{
    return m_branches.empty() || !m_branches.front().keyword ? INVALID_LINE : m_branches.front().keyword->line();
}

ikisize_t IfExpr::column() const
{
    return m_branches.empty() || !m_branches.front().keyword ? INVALID_COLUMN : m_branches.front().keyword->column();
}

ComponentExpr::ComponentExpr(Operation operation, const std::shared_ptr<Token>& at, const std::shared_ptr<Expr>& target)
    : Expr(Expr::Type::COMPONENT)
    , m_operation(operation)
    , m_at(at)
    , m_target(target)
{
}

bool ComponentExpr::operator==(const Expr& other) const
{
    return this == &other;
}

bool ComponentExpr::operator!=(const Expr& other) const
{
    return !this->operator==(other);
}

Variant ComponentExpr::accept(ExprVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ComponentExpr::line() const
{
    return m_at ? m_at->line() : INVALID_LINE;
}

ikisize_t ComponentExpr::column() const
{
    return m_at ? m_at->column() : INVALID_COLUMN;
}
