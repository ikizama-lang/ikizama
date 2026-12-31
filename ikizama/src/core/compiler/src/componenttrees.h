#pragma once

// U19: the components for the semantic model: their trees as plain data and the names that they declare.
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/semanticmodel.h>
#include <ikizama/core/compiler/token.h>

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace ikizama::core::compiler {

using namespace common;

// U19: the names that the trees of the components of the program declare, by the tokens of their names.
struct TreeNames
{
    std::set<const Token*> objects;
    // Of the handlers: the parameters, also when the compiler makes them the names of a tuple.
    std::set<const Token*> parameters;

    void add(const ObjectMembers& members);
};

// U19: the tree of a component as plain data (SemanticModel::ComponentTree), without the types and the symbols.
class TreeBuilder
{
public:
    using Tree = SemanticModel::ComponentTree;
    using Object = SemanticModel::TreeObject;
    using Member = SemanticModel::TreeMember;

    static Tree build(const ComponentStmt& component, int32_t fileEnd);

private:
    explicit TreeBuilder(Tree& tree) : m_tree(tree)
    {
    }

    Tree& m_tree;

    static void place(Object& object, const ObjectNode& node, int32_t end);
    static std::optional<Span> spanOf(const std::shared_ptr<Expr>& expr);
    static Member declaration(const std::shared_ptr<Token>& name, const Span& range, std::optional<Span> value);
    static std::vector<Member> declarations(const ComponentStmt& component);
    Member::Block block(const ObjectBlock& written,
                        std::optional<Span> condition,
                        const Span& after,
                        std::size_t parent);

    // U16: a state or a transition; its braces are open to the end of the object while the `}` is missing.
    Member::Block stateBlock(std::string name,
                             const Span& nameSpan,
                             const std::shared_ptr<Token>& openBrace,
                             const std::shared_ptr<Token>& closingBrace,
                             const ObjectMembers& values,
                             std::size_t parent);
    std::vector<Member> members(const ObjectMembers& written, std::size_t parent);
};

} // namespace ikizama::core::compiler
