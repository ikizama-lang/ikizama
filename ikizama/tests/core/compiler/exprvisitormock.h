#pragma once

#include <ikizama/core/compiler/exprvisitor.h>
#include <ikizama/core/common/variant.h>

#include <gtest/gtest.h>
#include <gmock/gmock.h>

class ExprVisitorMock : public ::ikizama::core::compiler::ExprVisitor
{
public:
    explicit ExprVisitorMock()
    {
    }

    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::BinaryExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::GroupingExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::LiteralExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::UnaryExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::VariableExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant,
                visit,
                (const ::ikizama::core::compiler::AssignmentExpr&),
                (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::LogicalExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::CallExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::GetExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::SetExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::ListExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::MapExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::IndexExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant,
                visit,
                (const ::ikizama::core::compiler::InterpolationExpr&),
                (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::TypeofExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::PropagateExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::FunctionExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::IfExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant,
                visit,
                (const ::ikizama::core::compiler::OptionalChainExpr&),
                (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::IsExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::ErrorExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::TupleExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant,
                visit,
                (const ::ikizama::core::compiler::DestructureExpr&),
                (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::MatchExpr&), (override));
    MOCK_METHOD(::ikizama::core::common::Variant, visit, (const ::ikizama::core::compiler::ComponentExpr&), (override));
};
