#pragma once

// What the files of the analysis of the components share (U18: componentanalysis.cpp, componentsteps.cpp).
#include <ikizama/core/common/types.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/token.h>

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ikizama::core::compiler {

using namespace common;

// A token of the compiler at the start of another one: an empty span, which the semantic model does not see.
std::shared_ptr<Token> hiddenToken(const RawString& name, const Token& at);

template <typename Node>
std::shared_ptr<Node> placed(std::shared_ptr<Node> node, const Span& span)
{
    node->setSpan(span);
    return node;
}

std::shared_ptr<Expr> variable(const RawString& name, const Token& at);

// What a binding depends on: the walk of its analyzed value.
class ExpressionAnalyzer::Dependencies
{
public:
    Dependencies(const ExpressionAnalyzer& analyzer) : m_analyzer(analyzer)
    {
    }

    // The properties read, or nothing when only running the binding tells them.
    [[nodiscard]] std::optional<std::vector<ComponentExpr::Dependency>> find(const Expr& value);
    // The variables and the fields that it reads and does not follow.
    [[nodiscard]] const std::vector<std::shared_ptr<Token>>& notFollowed() const;

private:
    const ExpressionAnalyzer& m_analyzer;
    std::vector<ComponentExpr::Dependency> m_dependencies;
    std::set<std::string> m_found;
    std::set<std::string> m_conditional;
    std::vector<std::shared_ptr<Token>> m_notFollowed;
    bool m_dynamic = false;

    // An object that is the same whenever the binding runs: `this`, an object of the tree, a constant; its text.
    [[nodiscard]] static std::optional<std::string> stable(const Expr& expr);
    void name(const VariableExpr& variable);
    void read(const GetExpr& get, bool conditional);
    void call(const CallExpr& call, bool conditional);

    // A value made into text or compared by the methods of its class.
    [[nodiscard]] static bool runsMethods(const Expr& expr);
    void walk(const Expr& expr, bool conditional);
};

} // namespace ikizama::core::compiler
