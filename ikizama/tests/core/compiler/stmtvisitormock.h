#pragma once

#include <ikizama/core/compiler/stmtvisitor.h>

#include <gtest/gtest.h>
#include <gmock/gmock.h>

class StmtVisitorMock : public ::ikizama::core::compiler::StmtVisitor
{
public:
    explicit StmtVisitorMock()
    {
    }

    MOCK_METHOD(::ikizama::core::common::Variant,
                visit,
                (const ::ikizama::core::compiler::ExpressionStmt&),
                (override));
    MOCK_METHOD(::ikizama::core::common::Variant,
                visit,
                (const ::ikizama::core::compiler::FunDeclarationStmt&),
                (override));
    MOCK_METHOD(::ikizama::core::common::Variant,
                visit,
                (const ::ikizama::core::compiler::VarDeclarationStmt&),
                (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::UseStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::ClassStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::TypeAliasStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::EnumStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::TryStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::PanicStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::YieldStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::BlockStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::IfStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::WhileStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::ForStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::ReturnStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant,
                visit,
                (const ::ikizama::core::compiler::LoopControlStmt&),
                (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::NamespaceStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::ImportStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::MatchStmt&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::ComponentStmt&), (override));
};
