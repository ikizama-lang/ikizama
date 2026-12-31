// The semantic model of a compilation (semanticmodelbuilder.h): the structure of the files, for the outline of an editor.
#include "semanticmodelbuilder.h"

#include <ikizama/core/compiler/component.h>

#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

SemanticModel::DocumentSymbol SemanticRecorder::Builder::entry(const std::shared_ptr<Token>& name,
                                                               const Span& range,
                                                               SymbolInfo::Kind kind) const
{
    DocumentSymbol result;
    result.name = name->lexeme().toString();
    result.kind = kind;
    result.selection = name->span();
    result.range = range.length() > 0 ? range.to(name->span()) : name->span();
    const auto& span = name->span();

    if (const auto it = m_declared.find(std::tuple(span.fileId, span.start, span.end)); it != m_declared.end()) {
        const auto& symbol = m_model->symbol(it->second);
        result.kind = symbol.kind;

        if (symbol.type && symbol.kind != SymbolInfo::Kind::Enum) {
            result.detail = symbol.type->toString();
        }
    }

    return result;
}

std::vector<SemanticModel::DocumentSymbol> SemanticRecorder::Builder::treeOutline(
    const SemanticModel::ComponentTree& tree, const std::vector<SemanticModel::TreeMember>& members) const
{
    std::vector<DocumentSymbol> result;

    for (const auto& member : members) {
        DocumentSymbol item;
        item.name = member.name;
        item.range = member.range;
        item.selection = member.nameSpan;

        if (member.kind == SemanticModel::TreeMember::Kind::Declaration) {
            const auto& span = member.nameSpan;
            const auto it = m_declared.find(std::tuple(span.fileId, span.start, span.end));

            if (member.name.empty()) {
                continue;
            }

            // A component without its library of items has no class.
            item.kind = SymbolInfo::Kind::Field;

            if (it != m_declared.end()) {
                const auto& symbol = m_model->symbol(it->second);
                item.kind = symbol.kind;
                item.detail = symbol.type ? symbol.type->toString() : std::string();
            }

            result.push_back(std::move(item));
        }
        else if (member.kind == SemanticModel::TreeMember::Kind::Object) {
            // By its `id`, with its class; or by its class.
            const auto& object = tree.objects[member.object];
            item.kind = SymbolInfo::Kind::Object;

            if (!object.id.empty()) {
                item.name = object.id;
                item.detail = object.className;
            }

            item.children = treeOutline(tree, object.members);
            result.push_back(std::move(item));
        }

        for (const auto& block : member.blocks) {
            for (auto& child : treeOutline(tree, block.members)) {
                result.push_back(std::move(child));
            }
        }
    }

    return result;
}

std::vector<SemanticModel::DocumentSymbol> SemanticRecorder::Builder::outline(
    const std::vector<std::shared_ptr<Stmt>>& statements) const
{
    std::vector<DocumentSymbol> result;

    for (const auto& stmt : statements) {
        if (!stmt) {
            continue;
        }

        switch (stmt->type()) {
            case Stmt::Type::FunDeclaration: {
                const auto& function = static_cast<const FunDeclarationStmt&>(*stmt);
                auto item = entry(function.name(), stmt->span(), SymbolInfo::Kind::Function);

                // The functions declared in its body.
                if (function.body() && function.body()->type() == Stmt::Type::Block) {
                    const auto& body = static_cast<const BlockStmt&>(*function.body());

                    if (body.statements()) {
                        for (auto& child : outline(*body.statements())) {
                            if (child.kind == SymbolInfo::Kind::Function) {
                                item.children.push_back(std::move(child));
                            }
                        }
                    }
                }

                result.push_back(std::move(item));
                break;
            }
            case Stmt::Type::VarDeclaration: {
                const auto& var = static_cast<const VarDeclarationStmt&>(*stmt);

                // T62: one per name of a pattern.
                for (const auto& name : var.names()) {
                    result.push_back(entry(name,
                                           stmt->span(),
                                           var.isConstant() ? SymbolInfo::Kind::Constant : SymbolInfo::Kind::Variable));
                }

                break;
            }
            case Stmt::Type::Namespace: {
                const auto& space = static_cast<const NamespaceStmt&>(*stmt);
                auto item = entry(space.name(), stmt->span(), SymbolInfo::Kind::Namespace);

                if (space.members()) {
                    item.children = outline(*space.members());
                }

                result.push_back(std::move(item));
                break;
            }
            case Stmt::Type::Enum: {
                const auto& enumStmt = static_cast<const EnumStmt&>(*stmt);
                auto item = entry(enumStmt.name(), stmt->span(), SymbolInfo::Kind::Enum);

                for (const auto& member : enumStmt.members()) {
                    item.children.push_back(entry(member.name, Span{}, SymbolInfo::Kind::Constant));
                }

                result.push_back(std::move(item));
                break;
            }
            case Stmt::Type::TypeAlias: {
                const auto& alias = static_cast<const TypeAliasStmt&>(*stmt);
                result.push_back(entry(alias.name(), stmt->span(), SymbolInfo::Kind::TypeAlias));
                break;
            }
            case Stmt::Type::Class: {
                const auto& klass = static_cast<const ClassStmt&>(*stmt);
                auto item = entry(klass.name(), stmt->span(), SymbolInfo::Kind::Class);

                for (const auto& field : klass.fields()) {
                    // T61: the static members are variables, constants and functions of the class.
                    item.children.push_back(entry(field.name,
                                                  Span{},
                                                  !field.isStatic()    ? SymbolInfo::Kind::Field
                                                  : field.constKeyword ? SymbolInfo::Kind::Constant
                                                                       : SymbolInfo::Kind::Variable));
                }

                for (const auto& method : klass.methods()) {
                    item.children.push_back(entry(
                        method->name(),
                        method->span(),
                        method->modifiers().staticKeyword ? SymbolInfo::Kind::Function : SymbolInfo::Kind::Method));
                }

                result.push_back(std::move(item));
                break;
            }
            case Stmt::Type::Component: {
                // U19: the declarations of the component and the tree of its objects.
                const auto& component = static_cast<const ComponentStmt&>(*stmt);
                const auto tree = TreeBuilder::build(component, component.root->span.end);
                auto item = entry(component.name(), tree.range, SymbolInfo::Kind::Class);
                item.detail = tree.objects.front().className;
                item.children = treeOutline(tree, tree.objects.front().members);
                result.push_back(std::move(item));
                break;
            }
            default:
                break;
        }
    }

    return result;
}

void SemanticRecorder::Builder::addOutlines()
{
    for (const auto& symbol : m_model->symbols()) {
        if (symbol.declaration) {
            m_declared.try_emplace(
                std::tuple(symbol.declaration->fileId, symbol.declaration->start, symbol.declaration->end), symbol.id);
        }
    }

    for (std::size_t file = 0; file < m_input.statements.size(); ++file) {
        if (m_input.statements[file]) {
            m_model->addDocumentSymbols(static_cast<int32_t>(file), outline(*m_input.statements[file]));
        }
    }
}
