#pragma once

#include <ikizama/core/common/diagnostic.h>

#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/token.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

// Hoisting of the functions declared directly in a block (T10).
//
// Every function of a block is visible in the whole block, so functions can be mutually recursive and can be
// called before their declaration. The closure of a function is created as early as possible: when the block
// is entered or, when the function captures variables of the same block, right after the declaration of the
// last of them (the function body is still compiled at the point of declaration).
//
// Using a function before its closure exists is a compile error. This includes the closures of the functions
// it uses: `f(); var x = 1; fun g() { x; } fun f() { g(); }` is rejected because the call runs g before x is
// declared. The check is conservative: a use inside a nested function that is never called early is rejected
// too.
class BlockFunctions
{
public:
    struct Function
    {
        std::shared_ptr<FunDeclarationStmt> declaration;
        // The name with the prefix of its namespace (T25), for the messages.
        ::ikizama::core::common::RawString qualifiedName;
        // Index of the declaration in the block.
        std::size_t index = 0;
        // The closure is created right before the statement with this index (0: on entering the block).
        std::size_t creationPoint = 0;
        // The captured block variable that determines creationPoint (null when creationPoint is 0).
        std::shared_ptr<Token> lastCapturedVariable;
        // Functions of the same block used by the body (indices in functions()).
        std::vector<std::size_t> dependencies;
    };

    // prefixes (T25): for each statement, the prefix of the namespace it belongs to ("geo::", empty at the top level);
    // names are then looked up as in the scopes of the namespaces (`area` in `geo` is `geo::area`). nullptr: none.
    //
    // superMethod (U20): the method that `super.name` runs in the class whose members have the prefix (a direct call:
    // only that one, not the methods with the name of the other classes); nullptr for one that is not of the block (of a
    // class of a library or of the host), nullopt when it is not known. Without it, any method with the name.
    using SuperMethod = std::function<std::optional<const FunDeclarationStmt*>(
        const ::ikizama::core::common::RawString& prefix, const ::ikizama::core::common::RawString& name)>;
    explicit BlockFunctions(const std::vector<std::shared_ptr<Stmt>>& statements,
                            const std::vector<::ikizama::core::common::RawString>* prefixes = nullptr,
                            const SuperMethod& superMethod = {});

    [[nodiscard]] const std::vector<Function>& functions() const;

    // T34: the function of a declaration of the block, or nullptr.
    [[nodiscard]] const Function* find(const FunDeclarationStmt* declaration) const;
    // T34: makes `from` depend on `to` (both functions of the block): the constructor of a class depends on every
    // method of its table (its class object holds them).
    void addDependency(const FunDeclarationStmt* from, const FunDeclarationStmt* to);

    // Functions whose closure is created right before the statement with the given index.
    [[nodiscard]] std::vector<const Function*> createdBefore(std::size_t index) const;

    // The errors (E0203) for the uses, in the statement with the given index, of functions of the block whose
    // closure, or the closure of a function they depend on, does not exist yet.
    [[nodiscard]] std::vector<::ikizama::core::common::Diagnostic> checkUses(std::size_t index) const;

private:
    std::vector<Function> m_functions;
    // For each statement of the block, the uses of functions of the block (outside nested function
    // declarations of the block itself, whose uses are dependencies).
    std::vector<std::vector<std::pair<std::shared_ptr<Token>, std::size_t>>> m_uses;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
