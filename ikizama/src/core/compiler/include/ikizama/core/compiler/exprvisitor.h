#pragma once

#include <ikizama/core/common/variant.h>

namespace ikizama {
namespace core {
namespace compiler {

class BinaryExpr;
class GroupingExpr;
class LiteralExpr;
class UnaryExpr;
class VariableExpr;
class AssignmentExpr;
class LogicalExpr;
class CallExpr;
class GetExpr;
class SetExpr;
class ListExpr;
class MapExpr;
class IndexExpr;
class InterpolationExpr;
class TypeofExpr;
class PropagateExpr;
class IsExpr;
class ErrorExpr;
class FunctionExpr;
class IfExpr;
class OptionalChainExpr;
class TupleExpr;
class DestructureExpr;
class MatchExpr;
class ComponentExpr;

class ExprVisitor
{
public:
    virtual ~ExprVisitor() = default;

    virtual ::ikizama::core::common::Variant visit(const BinaryExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const GroupingExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const LiteralExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const UnaryExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const VariableExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const AssignmentExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const LogicalExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const CallExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const GetExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const SetExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const ListExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const MapExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const IndexExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const InterpolationExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const TypeofExpr& expr) = 0;
    // T42.
    virtual ::ikizama::core::common::Variant visit(const PropagateExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const IsExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const ErrorExpr& expr) = 0;
    // T56.
    virtual ::ikizama::core::common::Variant visit(const FunctionExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const IfExpr& expr) = 0;
    // T57.
    virtual ::ikizama::core::common::Variant visit(const OptionalChainExpr& expr) = 0;
    // T62.
    virtual ::ikizama::core::common::Variant visit(const TupleExpr& expr) = 0;
    virtual ::ikizama::core::common::Variant visit(const DestructureExpr& expr) = 0;
    // T32a.
    virtual ::ikizama::core::common::Variant visit(const MatchExpr& expr) = 0;
    // U18.
    virtual ::ikizama::core::common::Variant visit(const ComponentExpr& expr) = 0;

protected:
    ExprVisitor() = default;
    ExprVisitor(const ExprVisitor&) = delete;
    ExprVisitor(const ExprVisitor&&) = delete;
    bool operator==(const ExprVisitor&) = delete;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
