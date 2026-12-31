#pragma once

#include <ikizama/core/compiler/stmtvisitor.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/exprvisitor.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/common/string.h>

namespace ikizama {
namespace core {
namespace compiler {

class AstPrinter
    : public StmtVisitor
    , public ExprVisitor
{
public:
    explicit AstPrinter() = default;
    virtual ~AstPrinter() = default;

    ::ikizama::core::common::RawString print(const Stmt& stmt);
    ::ikizama::core::common::RawString print(const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& stmts);
    ::ikizama::core::common::RawString print(const Expr& expr);

protected:
    virtual ::ikizama::core::common::Variant visit(const ExpressionStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const FunDeclarationStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const VarDeclarationStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const BlockStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const IfStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const WhileStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const ForStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const ReturnStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const LoopControlStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const NamespaceStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const ImportStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const UseStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const ClassStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const TypeAliasStmt& stmt) override;
    virtual ::ikizama::core::common::Variant visit(const EnumStmt& stmt) override;

    ::ikizama::core::common::Variant visit(const BinaryExpr& expr) override;
    ::ikizama::core::common::Variant visit(const GroupingExpr& expr) override;
    ::ikizama::core::common::Variant visit(const LiteralExpr& expr) override;
    ::ikizama::core::common::Variant visit(const UnaryExpr& expr) override;
    ::ikizama::core::common::Variant visit(const VariableExpr& expr) override;
    ::ikizama::core::common::Variant visit(const AssignmentExpr& expr) override;
    ::ikizama::core::common::Variant visit(const LogicalExpr& expr) override;
    ::ikizama::core::common::Variant visit(const CallExpr& expr) override;
    ::ikizama::core::common::Variant visit(const GetExpr& expr) override;
    ::ikizama::core::common::Variant visit(const SetExpr& expr) override;
    ::ikizama::core::common::Variant visit(const ListExpr& expr) override;
    ::ikizama::core::common::Variant visit(const MapExpr& expr) override;
    ::ikizama::core::common::Variant visit(const IndexExpr& expr) override;
    ::ikizama::core::common::Variant visit(const InterpolationExpr& expr) override;
    ::ikizama::core::common::Variant visit(const TypeofExpr& expr) override;
    ::ikizama::core::common::Variant visit(const IsExpr& expr) override;
    ::ikizama::core::common::Variant visit(const ErrorExpr& expr) override;
    ::ikizama::core::common::Variant visit(const PropagateExpr& expr) override;
    ::ikizama::core::common::Variant visit(const FunctionExpr& expr) override;
    ::ikizama::core::common::Variant visit(const IfExpr& expr) override;
    ::ikizama::core::common::Variant visit(const OptionalChainExpr& expr) override;
    ::ikizama::core::common::Variant visit(const TupleExpr& expr) override;
    ::ikizama::core::common::Variant visit(const DestructureExpr& expr) override;
    ::ikizama::core::common::Variant visit(const TryStmt& stmt) override;
    ::ikizama::core::common::Variant visit(const PanicStmt& stmt) override;
    ::ikizama::core::common::Variant visit(const YieldStmt& stmt) override;
    // T32a.
    ::ikizama::core::common::Variant visit(const MatchExpr& expr) override;
    ::ikizama::core::common::Variant visit(const ComponentExpr& expr) override;
    ::ikizama::core::common::Variant visit(const MatchStmt& stmt) override;
    // U17.
    ::ikizama::core::common::Variant visit(const ComponentStmt& stmt) override;

private:
    ::ikizama::core::common::RawString printChain(const Expr& root);
    ::ikizama::core::common::RawString parenthesize(const ::ikizama::core::common::RawString& name,
                                                    const std::vector<std::shared_ptr<Expr>>& exprs);
};

} // namespace compiler
} // namespace core
} // namespace ikizama
