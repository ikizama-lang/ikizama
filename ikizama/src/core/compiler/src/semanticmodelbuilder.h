#pragma once

// The semantic model made of what a compilation recorded (T50: SemanticRecorder::finish()), for its files.
#include <ikizama/core/compiler/semanticrecorder.h>

#include "componenttrees.h"

#include <ikizama/core/compiler/environment.h>
#include <ikizama/core/compiler/token.h>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace ikizama::core::compiler {

using namespace ::ikizama::core::common;

using SymbolInfo = SemanticModel::SymbolInfo;
using ComponentField = Function::ComponentField;

// The model of a compilation (finish()): each of its parts is made from the ones before it.
class SemanticRecorder::Builder
{
public:
    Builder(SemanticRecorder& recorder, Input input, const ClassTable& classes, const EnumTable& enums)
        : m_recorder(recorder)
        , m_input(std::move(input))
        , m_classes(classes)
        , m_enums(enums)
        , m_model(std::make_shared<SemanticModel>(std::move(m_input.sources)))
    {
    }

    [[nodiscard]] std::shared_ptr<SemanticModel> build();

private:
    using DocumentSymbol = SemanticModel::DocumentSymbol;

    [[nodiscard]] std::string sourceText(const Span& span) const;
    [[nodiscard]] std::string documentation(const Token* token) const;
    // U35: the attributes of the native modules written before a declaration.
    [[nodiscard]] std::vector<SemanticModel::Attribute> attributesOf(const Token* name) const;
    // The number of an argument of an attribute.
    [[nodiscard]] static std::optional<double> number(const std::string* text);
    // U35: the metadata of a property.
    [[nodiscard]] std::optional<SemanticModel::PropertyMetadata> metadataOf(const Token* name) const;
    // T67: a signature with its default values as written.
    [[nodiscard]] SemanticModel::Signature written(Signature signature) const;
    // ... of the constructor of a class (`init`, or the one of the host).
    [[nodiscard]] std::optional<SemanticModel::Signature> constructorOf(const ClassInfo& klass,
                                                                        const std::string& name) const;
    void addScopes();
    void addSymbol(const Symbol* symbol, std::size_t scopeIndex);
    // What the kind of a symbol adds to it: its type, its signatures. owner: the class of the scope of its declaration.
    void describe(SymbolInfo& info, const Symbol& symbol, const ClassInfo* owner);
    // U35: its attributes, its place in the palette.
    void addAttributes(SymbolInfo& info, const Token* name);
    // What contains each symbol, and the scope of its members.
    void addOwners();
    void addLabels();
    void addDeclarations();
    void buildComponents();
    void addUses();
    void addComponents();
    // T35: an inherited member with the type arguments that the class gives to its base classes.
    [[nodiscard]] static Type own(const ClassInfo& klass, const Type& type, const RawString& owner);
    // T34: a member is declared in the scope of its class (a base class for an inherited one).
    [[nodiscard]] const SymbolInfo* memberSymbol(const ClassInfo& klass,
                                                 const std::string& name,
                                                 const std::string& owner) const;
    // T67: as the messages write it: in the compilation of a library, its own classes without its name.
    [[nodiscard]] std::string shownOwner(const std::string& owner) const;
    [[nodiscard]] std::string deprecationOf(const Token* token) const;
    // T67.
    [[nodiscard]] std::vector<std::string> defaultsOf(const Signature& signature) const;
    void addFields(const ClassInfo& klass, std::vector<SemanticModel::Member>& members) const;
    void addHostMembers(const ClassInfo& klass, std::vector<SemanticModel::Member>& members) const;
    void addMethods(const ClassInfo& klass, std::vector<SemanticModel::Member>& members) const;
    // The members of the classes.
    void addClasses();
    void addCalls();
    [[nodiscard]] SemanticModel::DocumentSymbol entry(const std::shared_ptr<Token>& name,
                                                      const Span& range,
                                                      SymbolInfo::Kind kind) const;
    [[nodiscard]] std::vector<SemanticModel::DocumentSymbol> treeOutline(
        const SemanticModel::ComponentTree& tree, const std::vector<SemanticModel::TreeMember>& members) const;
    [[nodiscard]] std::vector<SemanticModel::DocumentSymbol> outline(
        const std::vector<std::shared_ptr<Stmt>>& statements) const;
    // The structure of each file, from its statements.
    void addOutlines();

    SemanticRecorder& m_recorder;
    Input m_input;
    const ClassTable& m_classes;
    const EnumTable& m_enums;
    std::shared_ptr<SemanticModel> m_model;
    // U19: the names declared by the trees of the components, and the class of each scope of members.
    TreeNames m_treeNames;
    std::map<const Environment*, const ClassInfo*> m_classOfScope;
    std::map<const Symbol*, SemanticModel::SymbolId> m_ids;
    // T63: the parameters of a method and of its hidden method `$m` (default values) have the same tokens: one symbol.
    std::map<const Token*, SemanticModel::SymbolId> m_parameters;
    std::map<const Token*, SemanticModel::SymbolId> m_labels;
    std::vector<SemanticModel::ComponentTree> m_components;
    // The symbols by the place of their declaration (file, start, end).
    std::map<std::tuple<int32_t, int32_t, int32_t>, SemanticModel::SymbolId> m_declared;
};

// U19: the type of a member of a component as the program uses it: the value of a property, the function that emits a
// signal (`ui::Signal<(int, string)>` is `(int, string) -> none`).
std::optional<Type> shownType(const ClassInfo::Field& field);

// U35: a constant as a literal of the language (`0.0`, `"OK"`, `none`).
std::string literalOf(const Variant& value);

std::vector<std::string> parameterNames(const FunDeclarationStmt* function, bool skipThis);

} // namespace ikizama::core::compiler
