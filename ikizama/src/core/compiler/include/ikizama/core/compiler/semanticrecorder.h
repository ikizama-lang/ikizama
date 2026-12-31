#pragma once

#include <ikizama/core/common/source.h>
#include <ikizama/core/common/types.h>
#include <ikizama/core/compiler/attributes.h>
#include <ikizama/core/compiler/classes.h>
#include <ikizama/core/compiler/semanticmodel.h>
#include <ikizama/core/compiler/stmt.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

class CallExpr;
class Environment;
class Expr;
class Token;
struct Symbol;

// T50: what the compiler tells the semantic model while it compiles (the environments, the analysis of the
// expressions, the statements); finish() turns it into a SemanticModel. The compiler calls it only when a model is
// requested (Compiler::setSemanticRecorder()): without one there is no cost. It keeps the scopes alive until finish(),
// so that their symbols (read at the end, with all their flags) are still there.
class SemanticRecorder
{
public:
    using Role = SemanticModel::Occurrence::Role;
    using ScopeKind = SemanticModel::ScopeInfo::Kind;

    // A scope of the program, with the range of the source where its names are visible (none for the scopes reached
    // only through a name). Can be called more than once (a namespace opened again adds a range).
    void scope(const std::shared_ptr<Environment>& env,
               ScopeKind kind,
               std::optional<::ikizama::core::common::Span> range);
    // A symbol declared in a scope (Environment::define()).
    void defined(const std::shared_ptr<Environment>& scope, const Symbol& symbol);
    // A name that refers to a symbol. A qualified name (`a::b::c`) also refers to its namespaces, found by prefix
    // (`a`, `a::b`) when it is written without spaces.
    void name(const Token& name,
              const Symbol* declaration,
              Role role,
              const std::function<const Symbol*(const std::string& prefix)>& prefix);
    // T34b: the name of an attribute; a deprecated declaration (by the token of its name) and its description.
    // T78a: the attributes of the native modules that a file imports (by their names as written there).
    void moduleAttributes(int32_t fileId, const ModuleAttributes& attributes)
    {
        m_moduleAttributes[fileId] = attributes;
    }
    // T78a: an attribute of a native module with its definition (nullptr when it is not one), named by the name of its
    // definition (`ui::preview`), with its description.
    void attribute(const Attribute& attribute, const AttributeDefinition* moduleDefinition)
    {
        m_attributes.push_back(SemanticModel::AttributeName{
            attribute.nameSpan(),
            moduleDefinition ? moduleDefinition->name : attribute.fullName(),
            moduleDefinition ? std::optional(moduleDefinition->description) : std::nullopt});
    }
    void deprecated(const Token* name, const Deprecation& deprecation)
    {
        m_deprecations[name] = deprecation;
    }
    // U19: the documentation of a name of a compiled library, by the token made for it.
    void documented(const Token* name, std::string text)
    {
        m_documentation[name] = std::move(text);
    }
    // The label of a loop (T37), and a break/continue that uses it.
    void label(const std::shared_ptr<Token>& label);
    void labelUse(const Token& use, const std::shared_ptr<Token>& label);
    // An analyzed expression (its type).
    void expression(const Expr& expr);
    // T35: the same node analyzed again (a generic method instantiated by its call): its type replaces the one recorded.
    void expressionAgain(const Expr& expr);
    // `object.name`: the type of the object, and the member when it is a symbol.
    void memberAccess(const Expr& object,
                      const Token& name,
                      const ::ikizama::core::common::Type& objectType,
                      const Symbol* member,
                      Role role);
    // A signature, and the name of its declaration (for its documentation).
    struct Signature
    {
        SemanticModel::Signature signature;
        const Token* declaration = nullptr;
        // T63: the default values written in the source, per parameter (their text is read at the end).
        std::vector<std::optional<::ikizama::core::common::Span>> defaultSpans;
        // T80: the documentation of a native function (its declaration is not in the sources).
        std::string nativeDocumentation;
    };
    // A call, with the signatures of what it calls (several for the overloads of a native function).
    void call(const CallExpr& expr, std::vector<Signature> signatures, std::size_t active);

    // The signature of a function of the given type (callable: without `this` for a method); declaration: its
    // parameters (the first one, `this`, skipped when skipThis).
    // T63: the default values from defaults (the declaration that declares them: for an override, the method it
    // overrides; the declaration by default) or from a native function.
    [[nodiscard]] static Signature signature(const std::string& name,
                                             const ::ikizama::core::common::Type& type,
                                             const FunDeclarationStmt* declaration,
                                             bool skipThis,
                                             const ::ikizama::core::common::NativeFunction* native = nullptr,
                                             const FunDeclarationStmt* defaults = nullptr);

    struct Input
    {
        std::vector<::ikizama::core::common::SourceFile> sources;
        // The documentation of the declarations (Parser::documentation()) of every file.
        std::map<const Token*, std::string> documentation;
        // The statements of each file, by file id (for the structure of the files).
        std::vector<std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>> statements;
        std::string internalError;
        // U19: the class of the items that the components are made of (`ui::Item`), empty without such a module.
        std::string itemClass;
        // U15: the classes of the objects of a tree that are not items (`ui::Animation`), those of the values that a
        // behavior animates (`ui::Color`).
        std::vector<std::string> objectClasses;
        std::vector<std::string> animatedClasses;
        // U35: the attributes of the native modules written before a declaration (Compiler::moduleAttributes()), and
        // the names of those that give the metadata of a property and the place of a component in the palette
        // (`ui::metadata`, `ui::palette`; empty: none).
        std::function<std::vector<::ikizama::core::common::Function::Attribute>(const Token*)> attributes;
        std::string metadataAttribute;
        std::string paletteAttribute;
        // T77c: the library being compiled: its classes have its name in front of theirs, and are not of another one.
        std::string libraryName;
    };
    // The model; classes: the classes of the compilation (Compiler::classes()); T64: enums, its enums.
    [[nodiscard]] std::shared_ptr<SemanticModel> finish(Input input, const ClassTable& classes, const EnumTable& enums);

private:
    class Builder;
    struct ScopeDraft
    {
        std::shared_ptr<Environment> env;
        std::optional<ScopeKind> kind;
        std::vector<::ikizama::core::common::Span> ranges;
        std::vector<const Symbol*> symbols;
    };
    struct Use
    {
        ::ikizama::core::common::Span span;
        const Symbol* symbol = nullptr;
        // For a label: its declaration.
        const Token* label = nullptr;
        Role role = Role::Read;
    };

    ScopeDraft& draft(const std::shared_ptr<Environment>& env);

    std::vector<ScopeDraft> m_scopes;
    std::map<const Environment*, std::size_t> m_scopeIndex;
    std::vector<std::pair<const Symbol*, std::size_t>> m_symbols;
    std::vector<Use> m_uses;
    std::vector<std::shared_ptr<Token>> m_labels;
    std::vector<SemanticModel::ExpressionType> m_expressions;
    std::vector<SemanticModel::MemberAccess> m_memberAccesses;
    std::vector<SemanticModel::Call> m_calls;
    // The declaration of each signature of each call.
    std::vector<std::vector<const Token*>> m_callDeclarations;
    std::vector<std::vector<std::string>> m_callNativeDocumentation;
    std::vector<std::vector<std::vector<std::optional<::ikizama::core::common::Span>>>> m_callDefaults;
    std::vector<SemanticModel::AttributeName> m_attributes;
    std::map<int32_t, ModuleAttributes> m_moduleAttributes;
    std::map<const Token*, Deprecation> m_deprecations;
    std::map<const Token*, std::string> m_documentation;
};

} // namespace compiler
} // namespace core
} // namespace ikizama
