#pragma once

#include <ikizama/core/common/variant.h>

namespace ikizama {
namespace core {
namespace compiler {

class ExpressionStmt;
class FunDeclarationStmt;
class VarDeclarationStmt;
class BlockStmt;
class IfStmt;
class WhileStmt;
class ForStmt;
class ReturnStmt;
class LoopControlStmt;
class NamespaceStmt;
class ImportStmt;
class UseStmt;
class ClassStmt;
class TypeAliasStmt;
class EnumStmt;
class TryStmt;
class PanicStmt;
class YieldStmt;
class MatchStmt;
class ComponentStmt;

class StmtVisitor
{
public:
    virtual ~StmtVisitor() = default;

    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const ExpressionStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const FunDeclarationStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const VarDeclarationStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const BlockStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const IfStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const WhileStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const ForStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const ReturnStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const LoopControlStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const NamespaceStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const ImportStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const UseStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const ClassStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const TypeAliasStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const EnumStmt& expr) = 0;
    // T42.
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const TryStmt& expr) = 0;
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const PanicStmt& expr) = 0;
    // T43.
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const YieldStmt& stmt) = 0;
    // T32a.
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const MatchStmt& expr) = 0;
    // U17.
    [[nodiscard]] virtual ::ikizama::core::common::Variant visit(const ComponentStmt& stmt) = 0;

protected:
    StmtVisitor() = default;
    StmtVisitor(const StmtVisitor&) = delete;
    StmtVisitor(const StmtVisitor&&) = delete;
    bool operator==(const StmtVisitor&) = delete;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
