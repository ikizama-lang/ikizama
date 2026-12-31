#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/stmtvisitor.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/common/utils.h>

#include <algorithm>
#include <cassert>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::common::utils;

constexpr ikisize_t INVALID_LINE = -1;
constexpr ikisize_t INVALID_COLUMN = -1;

bool Stmt::operator==(const Stmt& other) const
{
    return m_type == other.m_type;
}

bool Stmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

Stmt::Type Stmt::type() const
{
    return m_type;
}

Stmt::Stmt(Type type) : m_type(type)
{
}

ExpressionStmt::ExpressionStmt(const std::shared_ptr<Expr>& expr) : Stmt(ExpressionStmt::Type::Expression), m_expr(expr)
{
}

bool ExpressionStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && this->operator==(static_cast<const ExpressionStmt&>(other));
}

bool ExpressionStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool ExpressionStmt::operator==(const ExpressionStmt& other) const
{
    return checkPtrs(m_expr, other.m_expr);
}

bool ExpressionStmt::operator!=(const ExpressionStmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& ExpressionStmt::expr() const
{
    return m_expr;
}

Variant ExpressionStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ExpressionStmt::line() const
{
    return m_expr ? m_expr->line() : INVALID_LINE;
}

ikisize_t ExpressionStmt::column() const
{
    return m_expr ? m_expr->column() : INVALID_COLUMN;
}

FunDeclarationStmt::FunDeclarationStmt(const std::shared_ptr<Token>& name,
                                       const ParametersListPtrType& parameters,
                                       const ::ikizama::core::common::Type& returnType,
                                       const std::shared_ptr<Stmt>& body)
    : Stmt(ExpressionStmt::Type::FunDeclaration)
    , m_name(name)
    , m_parameters(parameters)
    , m_returnType(returnType)
    , m_writtenReturnType(returnType)
    , m_body(body)
{
    if (parameters) {
        for (const auto& parameter : *parameters) {
            m_writtenParameterTypes.push_back(parameter.second);
        }
    }
}

bool FunDeclarationStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && this->operator==(static_cast<const FunDeclarationStmt&>(other));
}

bool FunDeclarationStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool FunDeclarationStmt::operator==(const FunDeclarationStmt& other) const
{
    if (m_typeParameters.size() != other.m_typeParameters.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_typeParameters.size(); ++i) {
        if (!checkPtrs(m_typeParameters[i].name, other.m_typeParameters[i].name) ||
            m_typeParameters[i].constraints.size() != other.m_typeParameters[i].constraints.size()) {
            return false;
        }

        for (std::size_t j = 0; j < m_typeParameters[i].constraints.size(); ++j) {
            if (!checkPtrs(m_typeParameters[i].constraints[j], other.m_typeParameters[i].constraints[j])) {
                return false;
            }
        }
    }

    // T34: the modifiers, by their text.
    if (labelName(m_modifiers.visibility) != labelName(other.m_modifiers.visibility) ||
        isAbstract() != other.isAbstract() || isOverride() != other.isOverride()) {
        return false;
    }

    // T63.
    if (m_defaults.size() != other.m_defaults.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_defaults.size(); ++i) {
        if (!checkPtrs(m_defaults[i], other.m_defaults[i])) {
            return false;
        }
    }

    return checkPtrs(m_name, other.m_name) && checkPtrsContainersOfPairs0(m_parameters, other.m_parameters) &&
           m_returnType == other.m_returnType && checkPtrs(m_body, other.m_body);
}

bool FunDeclarationStmt::operator!=(const FunDeclarationStmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& FunDeclarationStmt::name() const
{
    return m_name;
}

const FunDeclarationStmt::ParametersListPtrType& FunDeclarationStmt::parameters() const
{
    return m_parameters;
}

const ::ikizama::core::common::Type& FunDeclarationStmt::returnType() const
{
    return m_returnType;
}

const std::shared_ptr<Stmt>& FunDeclarationStmt::body() const
{
    return m_body;
}

Variant FunDeclarationStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t FunDeclarationStmt::line() const
{
    return m_name ? m_name->line() : INVALID_LINE;
}

ikisize_t FunDeclarationStmt::column() const
{
    return m_name ? m_name->column() : INVALID_COLUMN;
}

VarDeclarationStmt::VarDeclarationStmt(const std::shared_ptr<Token>& name,
                                       const ::ikizama::core::common::Type& variableType,
                                       const std::shared_ptr<Expr>& expr,
                                       bool isConstant)
    : Stmt(ExpressionStmt::Type::VarDeclaration)
    , m_name(name)
    , m_variableType(variableType)
    , m_writtenType(variableType)
    , m_expr(expr)
    , m_isConstant(isConstant)
{
}

bool VarDeclarationStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && this->operator==(static_cast<const VarDeclarationStmt&>(other));
}

bool VarDeclarationStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool VarDeclarationStmt::operator==(const VarDeclarationStmt& other) const
{
    return checkPtrs(m_expr, other.m_expr) && m_variableType == other.m_variableType &&
           checkPtrs(m_name, other.m_name) && m_isConstant == other.m_isConstant && m_pattern == other.m_pattern;
}

bool VarDeclarationStmt::operator!=(const VarDeclarationStmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& VarDeclarationStmt::name() const
{
    return m_name;
}

const ::ikizama::core::common::Type& VarDeclarationStmt::variableType() const
{
    return m_variableType;
}

const std::shared_ptr<Expr>& VarDeclarationStmt::expr() const
{
    return m_expr;
}

Variant VarDeclarationStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t VarDeclarationStmt::line() const
{
    return m_name ? m_name->line() : INVALID_LINE;
}

ikisize_t VarDeclarationStmt::column() const
{
    return m_name ? m_name->column() : INVALID_COLUMN;
}

BlockStmt::BlockStmt(const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements,
                     const std::shared_ptr<Token>& closingBrace)
    : Stmt(ExpressionStmt::Type::Block)
    , m_statements(statements)
    , m_closingBrace(closingBrace)
{
}

bool BlockStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && this->operator==(static_cast<const BlockStmt&>(other));
}

bool BlockStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool BlockStmt::operator==(const BlockStmt& other) const
{
    return checkPtrsContainers(m_statements, other.m_statements);
}

bool BlockStmt::operator!=(const BlockStmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& BlockStmt::statements() const
{
    return m_statements;
}

const std::shared_ptr<Token>& BlockStmt::closingBrace() const
{
    return m_closingBrace;
}

Variant BlockStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t BlockStmt::line() const
{
    if (m_statements && !m_statements->empty() && m_statements->front()) {
        return m_statements->front()->line();
    }

    return INVALID_LINE;
}

ikisize_t BlockStmt::column() const
{
    if (m_statements && !m_statements->empty() && m_statements->front()) {
        return m_statements->front()->column();
    }

    return INVALID_COLUMN;
}

IfStmt::IfStmt(const IfBranchesPtrType& ifBranches, const ElseBranchPtrType& elseBranch)
    : Stmt(IfStmt::Type::If)
    , m_ifBranches(ifBranches)
    , m_elseBranch(elseBranch)
{
}

bool IfStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && this->operator==(static_cast<const IfStmt&>(other));
}

bool IfStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool IfStmt::operator==(const IfStmt& other) const
{
    return checkPtrs(m_elseBranch, other.m_elseBranch) && checkPtrsContainersOfPairs(m_ifBranches, other.m_ifBranches);
}

bool IfStmt::operator!=(const IfStmt& other) const
{
    return !this->operator==(other);
}

const IfStmt::IfBranchesPtrType& IfStmt::ifBranches() const
{
    return m_ifBranches;
}

const IfStmt::ElseBranchPtrType& IfStmt::elseBranch() const
{
    return m_elseBranch;
}

Variant IfStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t IfStmt::line() const
{
    if (m_ifBranches && !m_ifBranches->empty() && m_ifBranches->front().first) {
        return m_ifBranches->front().first->line();
    }

    if (m_elseBranch) {
        return m_elseBranch->line();
    }

    return INVALID_LINE;
}

ikisize_t IfStmt::column() const
{
    if (m_ifBranches && !m_ifBranches->empty() && m_ifBranches->front().first) {
        return m_ifBranches->front().first->column();
    }

    if (m_elseBranch) {
        return m_elseBranch->column();
    }

    return INVALID_COLUMN;
}

WhileStmt::WhileStmt(const std::shared_ptr<Expr>& condition,
                     const std::shared_ptr<Stmt>& body,
                     const std::shared_ptr<Stmt>& elseBranch)
    : Stmt(IfStmt::Type::While)
    , m_condition(condition)
    , m_body(body)
    , m_elseBranch(elseBranch)
{
}

bool WhileStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && this->operator==(static_cast<const WhileStmt&>(other));
}

bool WhileStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool WhileStmt::operator==(const WhileStmt& other) const
{
    return checkPtrs(m_condition, other.m_condition) && checkPtrs(m_body, other.m_body) &&
           checkPtrs(m_elseBranch, other.m_elseBranch) && labelName(m_label) == labelName(other.m_label);
}

void WhileStmt::setLabel(const std::shared_ptr<Token>& label)
{
    m_label = label;
}

const std::shared_ptr<Token>& WhileStmt::label() const
{
    return m_label;
}

bool WhileStmt::operator!=(const WhileStmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& WhileStmt::condition() const
{
    return m_condition;
}

const std::shared_ptr<Stmt>& WhileStmt::body() const
{
    return m_body;
}

const std::shared_ptr<Stmt>& WhileStmt::elseBranch() const
{
    return m_elseBranch;
}

Variant WhileStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t WhileStmt::line() const
{
    return m_condition ? m_condition->line() : INVALID_LINE;
}

ikisize_t WhileStmt::column() const
{
    return m_condition ? m_condition->column() : INVALID_COLUMN;
}

ForStmt::ForStmt(const std::shared_ptr<Stmt>& initializer,
                 const std::shared_ptr<Expr>& condition,
                 const std::shared_ptr<Expr>& increment,
                 const std::shared_ptr<Stmt>& body,
                 const std::shared_ptr<Stmt>& elseBranch)
    : Stmt(IfStmt::Type::For)
    , m_initializer(initializer)
    , m_condition(condition)
    , m_increment(increment)
    , m_body(body)
    , m_elseBranch(elseBranch)
{
}

bool ForStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && this->operator==(static_cast<const ForStmt&>(other));
}

bool ForStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool ForStmt::operator==(const ForStmt& other) const
{
    return checkPtrs(m_initializer, other.m_initializer) && checkPtrs(m_condition, other.m_condition) &&
           checkPtrs(m_increment, other.m_increment) && checkPtrs(m_body, other.m_body) &&
           checkPtrs(m_elseBranch, other.m_elseBranch) && labelName(m_label) == labelName(other.m_label) &&
           m_patterns == other.m_patterns;
}

void ForStmt::setLabel(const std::shared_ptr<Token>& label)
{
    m_label = label;
}

const std::shared_ptr<Token>& ForStmt::label() const
{
    return m_label;
}

bool ForStmt::operator!=(const ForStmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Stmt>& ForStmt::initializer() const
{
    return m_initializer;
}

const std::shared_ptr<Expr>& ForStmt::condition() const
{
    return m_condition;
}

const std::shared_ptr<Expr>& ForStmt::increment() const
{
    return m_increment;
}

const std::shared_ptr<Stmt>& ForStmt::body() const
{
    return m_body;
}

const std::shared_ptr<Stmt>& ForStmt::elseBranch() const
{
    return m_elseBranch;
}

Variant ForStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ForStmt::line() const
{
    if (m_initializer) {
        return m_initializer->line();
    }

    if (m_condition) {
        return m_condition->line();
    }

    return INVALID_LINE;
}

ikisize_t ForStmt::column() const
{
    if (m_initializer) {
        return m_initializer->column();
    }

    if (m_condition) {
        return m_condition->column();
    }

    return INVALID_COLUMN;
}

ReturnStmt::ReturnStmt(const std::shared_ptr<Expr>& value, const std::shared_ptr<Token>& keyword)
    : Stmt(Stmt::Type::Return)
    , m_value(value)
    , m_keyword(keyword)
{
}

bool ReturnStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && this->operator==(static_cast<const ReturnStmt&>(other));
}

bool ReturnStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool ReturnStmt::operator==(const ReturnStmt& other) const
{
    return checkPtrs(m_value, other.m_value);
}

bool ReturnStmt::operator!=(const ReturnStmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& ReturnStmt::value() const
{
    return m_value;
}

const std::shared_ptr<Token>& ReturnStmt::keyword() const
{
    return m_keyword;
}

Variant ReturnStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ReturnStmt::line() const
{
    if (m_keyword) {
        return m_keyword->line();
    }

    return m_value ? m_value->line() : INVALID_LINE;
}

ikisize_t ReturnStmt::column() const
{
    if (m_keyword) {
        return m_keyword->column();
    }

    return m_value ? m_value->column() : INVALID_COLUMN;
}

LoopControlStmt::LoopControlStmt(Stmt::Type type,
                                 const std::shared_ptr<Token>& keyword,
                                 const std::shared_ptr<Token>& label)
    : Stmt(type)
    , m_keyword(keyword)
    , m_label(label)
{
    assert(type == Stmt::Type::Break || type == Stmt::Type::Continue);
}

bool LoopControlStmt::operator==(const Stmt& other) const
{
    // The type (break or continue) is compared by Stmt.
    return this->Stmt::operator==(other) &&
           labelName(m_label) == labelName(static_cast<const LoopControlStmt&>(other).m_label);
}

bool LoopControlStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

bool LoopControlStmt::isBreak() const
{
    return type() == Stmt::Type::Break;
}

const std::shared_ptr<Token>& LoopControlStmt::keyword() const
{
    return m_keyword;
}

const std::shared_ptr<Token>& LoopControlStmt::label() const
{
    return m_label;
}

RawString ikizama::core::compiler::labelName(const std::shared_ptr<Token>& label)
{
    return label ? label->lexeme().toString() : RawString();
}

Variant LoopControlStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t LoopControlStmt::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t LoopControlStmt::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}

NamespaceStmt::NamespaceStmt(const std::shared_ptr<Token>& name,
                             const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& members)
    : Stmt(Stmt::Type::Namespace)
    , m_name(name)
    , m_members(members)
{
}

bool NamespaceStmt::operator==(const Stmt& other) const
{
    if (!this->Stmt::operator==(other)) {
        return false;
    }

    const auto& namespaceStmt = static_cast<const NamespaceStmt&>(other);
    return labelName(m_name) == labelName(namespaceStmt.m_name) &&
           checkPtrsContainers(m_members, namespaceStmt.m_members);
}

bool NamespaceStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& NamespaceStmt::name() const
{
    return m_name;
}

const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& NamespaceStmt::members() const
{
    return m_members;
}

Variant NamespaceStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t NamespaceStmt::line() const
{
    return m_name ? m_name->line() : INVALID_LINE;
}

ikisize_t NamespaceStmt::column() const
{
    return m_name ? m_name->column() : INVALID_COLUMN;
}

ImportStmt::ImportStmt(const std::shared_ptr<Token>& keyword,
                       const std::shared_ptr<Token>& path,
                       const std::shared_ptr<Token>& alias)
    : Stmt(Stmt::Type::Import)
    , m_keyword(keyword)
    , m_path(path)
    , m_alias(alias)
{
}

bool ImportStmt::operator==(const Stmt& other) const
{
    if (!this->Stmt::operator==(other)) {
        return false;
    }

    const auto& importStmt = static_cast<const ImportStmt&>(other);
    return labelName(m_path) == labelName(importStmt.m_path) && labelName(m_alias) == labelName(importStmt.m_alias);
}

bool ImportStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& ImportStmt::keyword() const
{
    return m_keyword;
}

const std::shared_ptr<Token>& ImportStmt::path() const
{
    return m_path;
}

const std::shared_ptr<Token>& ImportStmt::alias() const
{
    return m_alias;
}

Variant ImportStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ImportStmt::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t ImportStmt::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}

bool ImportStmt::isLibrary() const
{
    return m_path && m_path->type() == Token::TokenType::IDENTIFIER;
}

UseStmt::UseStmt(const std::shared_ptr<Token>& keyword,
                 const std::shared_ptr<Token>& path,
                 const std::shared_ptr<Token>& alias)
    : Stmt(Stmt::Type::Use)
    , m_keyword(keyword)
    , m_path(path)
    , m_alias(alias)
    , m_name(alias)
{
    if (!m_name && m_path) {
        // The last part of the path, with its span (the end of the qualified name).
        const auto text = m_path->lexeme().toString();
        const auto separator = text.rfind("::");
        const auto last = separator == RawString::npos ? text : text.substr(separator + 2);
        const auto& span = m_path->span();
        const auto start = span.end - static_cast<ikisize_t>(UnicodeString::fromUTF8(last).length());
        m_name = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                         m_path->line(),
                                         m_path->column(),
                                         start,
                                         Variant(last),
                                         Span{start, span.end, span.fileId});
    }
}

bool UseStmt::operator==(const Stmt& other) const
{
    if (!this->Stmt::operator==(other)) {
        return false;
    }

    const auto& useStmt = static_cast<const UseStmt&>(other);
    return labelName(m_path) == labelName(useStmt.m_path) && labelName(m_alias) == labelName(useStmt.m_alias);
}

bool UseStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& UseStmt::keyword() const
{
    return m_keyword;
}

const std::shared_ptr<Token>& UseStmt::path() const
{
    return m_path;
}

const std::shared_ptr<Token>& UseStmt::alias() const
{
    return m_alias;
}

const std::shared_ptr<Token>& UseStmt::name() const
{
    return m_name;
}

Variant UseStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t UseStmt::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t UseStmt::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}

EnumStmt::EnumStmt(const std::shared_ptr<Token>& keyword,
                   const std::shared_ptr<Token>& name,
                   std::vector<Member> members,
                   const std::shared_ptr<Token>& closingBrace)
    : Stmt(Stmt::Type::Enum)
    , m_keyword(keyword)
    , m_name(name)
    , m_members(std::move(members))
    , m_closingBrace(closingBrace)
{
}

bool EnumStmt::operator==(const Stmt& other) const
{
    if (!this->Stmt::operator==(other)) {
        return false;
    }

    const auto& enumStmt = static_cast<const EnumStmt&>(other);

    if (labelName(m_name) != labelName(enumStmt.m_name) || m_members.size() != enumStmt.m_members.size() ||
        m_typeParameters.size() != enumStmt.m_typeParameters.size()) {
        return false;
    }

    // T35.
    for (std::size_t i = 0; i < m_typeParameters.size(); ++i) {
        const auto& a = m_typeParameters[i];
        const auto& b = enumStmt.m_typeParameters[i];

        if (labelName(a.name) != labelName(b.name) || a.constraints.size() != b.constraints.size()) {
            return false;
        }

        for (std::size_t j = 0; j < a.constraints.size(); ++j) {
            if (labelName(a.constraints[j]) != labelName(b.constraints[j])) {
                return false;
            }
        }
    }

    for (std::size_t i = 0; i < m_members.size(); ++i) {
        const auto& a = m_members[i];
        const auto& b = enumStmt.m_members[i];

        if (labelName(a.name) != labelName(b.name) || a.value != b.value || a.data != b.data ||
            a.fields.size() != b.fields.size()) {
            return false;
        }

        for (std::size_t j = 0; j < a.fields.size(); ++j) {
            if (labelName(a.fields[j].name) != labelName(b.fields[j].name) || a.fields[j].type != b.fields[j].type) {
                return false;
            }
        }
    }

    return true;
}

bool EnumStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& EnumStmt::keyword() const
{
    return m_keyword;
}

const std::shared_ptr<Token>& EnumStmt::name() const
{
    return m_name;
}

const std::vector<EnumStmt::Member>& EnumStmt::members() const
{
    return m_members;
}

bool EnumStmt::hasData() const
{
    return std::any_of(
        m_members.begin(), m_members.end(), [](const Member& member) { return member.data != Data::None; });
}

Variant EnumStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t EnumStmt::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t EnumStmt::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}

TypeAliasStmt::TypeAliasStmt(const std::shared_ptr<Token>& keyword,
                             const std::shared_ptr<Token>& name,
                             const ::ikizama::core::common::Type& writtenType,
                             const Span& typeSpan)
    : Stmt(Stmt::Type::TypeAlias)
    , m_keyword(keyword)
    , m_name(name)
    , m_writtenType(writtenType)
    , m_typeSpan(typeSpan)
{
}

bool TypeAliasStmt::operator==(const Stmt& other) const
{
    if (!this->Stmt::operator==(other)) {
        return false;
    }

    const auto& alias = static_cast<const TypeAliasStmt&>(other);
    return labelName(m_name) == labelName(alias.m_name) && m_writtenType == alias.m_writtenType;
}

bool TypeAliasStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& TypeAliasStmt::keyword() const
{
    return m_keyword;
}

const std::shared_ptr<Token>& TypeAliasStmt::name() const
{
    return m_name;
}

const ::ikizama::core::common::Type& TypeAliasStmt::writtenType() const
{
    return m_writtenType;
}

const Span& TypeAliasStmt::typeSpan() const
{
    return m_typeSpan;
}

Variant TypeAliasStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t TypeAliasStmt::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t TypeAliasStmt::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}

ClassStmt::ClassStmt(const std::shared_ptr<Token>& name,
                     std::vector<Field> fields,
                     std::vector<std::shared_ptr<FunDeclarationStmt>> methods,
                     const std::shared_ptr<Token>& closingBrace)
    : Stmt(Stmt::Type::Class)
    , m_name(name)
    , m_fields(std::move(fields))
    , m_methods(std::move(methods))
    , m_closingBrace(closingBrace)
{
}

bool ClassStmt::operator==(const Stmt& other) const
{
    if (!this->Stmt::operator==(other)) {
        return false;
    }

    const auto& classStmt = static_cast<const ClassStmt&>(other);

    if (labelName(m_name) != labelName(classStmt.m_name) || m_fields.size() != classStmt.m_fields.size() ||
        m_methods.size() != classStmt.m_methods.size()) {
        return false;
    }

    // T34.
    if (m_base.has_value() != classStmt.m_base.has_value() || (m_base && m_base->type != classStmt.m_base->type) ||
        (m_abstract != nullptr) != (classStmt.m_abstract != nullptr)) {
        return false;
    }

    // T35.
    if (m_typeParameters.size() != classStmt.m_typeParameters.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_typeParameters.size(); ++i) {
        const auto& a = m_typeParameters[i];
        const auto& b = classStmt.m_typeParameters[i];

        if (labelName(a.name) != labelName(b.name) || a.constraints.size() != b.constraints.size()) {
            return false;
        }

        for (std::size_t j = 0; j < a.constraints.size(); ++j) {
            if (labelName(a.constraints[j]) != labelName(b.constraints[j])) {
                return false;
            }
        }
    }

    for (std::size_t i = 0; i < m_fields.size(); ++i) {
        const auto& a = m_fields[i];
        const auto& b = classStmt.m_fields[i];

        if (labelName(a.name) != labelName(b.name) || a.type != b.type || !checkPtrs(a.initializer, b.initializer) ||
            labelName(a.visibility) != labelName(b.visibility) || a.isStatic() != b.isStatic() ||
            (a.constKeyword != nullptr) != (b.constKeyword != nullptr)) {
            return false;
        }
    }

    for (std::size_t i = 0; i < m_methods.size(); ++i) {
        if (!checkPtrs(m_methods[i], classStmt.m_methods[i])) {
            return false;
        }
    }

    return true;
}

bool ClassStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& ClassStmt::name() const
{
    return m_name;
}

const std::vector<ClassStmt::Field>& ClassStmt::fields() const
{
    return m_fields;
}

const std::vector<std::shared_ptr<FunDeclarationStmt>>& ClassStmt::methods() const
{
    return m_methods;
}

const std::shared_ptr<Token>& ClassStmt::closingBrace() const
{
    return m_closingBrace;
}

Variant ClassStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t ClassStmt::line() const
{
    return m_name ? m_name->line() : INVALID_LINE;
}

ikisize_t ClassStmt::column() const
{
    return m_name ? m_name->column() : INVALID_COLUMN;
}

TryStmt::TryStmt(const std::shared_ptr<Token>& keyword,
                 const std::shared_ptr<Stmt>& body,
                 const std::shared_ptr<Token>& catchKeyword,
                 const std::shared_ptr<Token>& catchName,
                 const std::shared_ptr<Stmt>& catchBody,
                 const std::shared_ptr<Token>& finallyKeyword,
                 const std::shared_ptr<Stmt>& finallyBody)
    : Stmt(Stmt::Type::Try)
    , m_keyword(keyword)
    , m_body(body)
    , m_catchKeyword(catchKeyword)
    , m_catchName(catchName)
    , m_catchBody(catchBody)
    , m_finallyKeyword(finallyKeyword)
    , m_finallyBody(finallyBody)
{
}

bool TryStmt::operator==(const Stmt& other) const
{
    if (!this->Stmt::operator==(other)) {
        return false;
    }

    const auto& o = static_cast<const TryStmt&>(other);
    return checkPtrs(m_body, o.m_body) && checkPtrs(m_catchName, o.m_catchName) &&
           checkPtrs(m_catchBody, o.m_catchBody) && checkPtrs(m_finallyBody, o.m_finallyBody) &&
           (m_catchKeyword == nullptr) == (o.m_catchKeyword == nullptr);
}

bool TryStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Token>& TryStmt::keyword() const
{
    return m_keyword;
}

const std::shared_ptr<Stmt>& TryStmt::body() const
{
    return m_body;
}

const std::shared_ptr<Token>& TryStmt::catchKeyword() const
{
    return m_catchKeyword;
}

const std::shared_ptr<Token>& TryStmt::catchName() const
{
    return m_catchName;
}

const std::shared_ptr<Stmt>& TryStmt::catchBody() const
{
    return m_catchBody;
}

const std::shared_ptr<Token>& TryStmt::finallyKeyword() const
{
    return m_finallyKeyword;
}

const std::shared_ptr<Stmt>& TryStmt::finallyBody() const
{
    return m_finallyBody;
}

Variant TryStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t TryStmt::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t TryStmt::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}

PanicStmt::PanicStmt(const std::shared_ptr<Expr>& value, const std::shared_ptr<Token>& keyword)
    : Stmt(Stmt::Type::Panic)
    , m_value(value)
    , m_keyword(keyword)
{
}

bool PanicStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && checkPtrs(m_value, static_cast<const PanicStmt&>(other).m_value);
}

bool PanicStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

const std::shared_ptr<Expr>& PanicStmt::value() const
{
    return m_value;
}

const std::shared_ptr<Token>& PanicStmt::keyword() const
{
    return m_keyword;
}

Variant PanicStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t PanicStmt::line() const
{
    if (m_keyword) {
        return m_keyword->line();
    }

    return m_value ? m_value->line() : INVALID_LINE;
}

ikisize_t PanicStmt::column() const
{
    if (m_keyword) {
        return m_keyword->column();
    }

    return m_value ? m_value->column() : INVALID_COLUMN;
}

YieldStmt::YieldStmt(const std::shared_ptr<Expr>& value,
                     const std::shared_ptr<Token>& keyword,
                     const std::shared_ptr<Token>& star,
                     const std::shared_ptr<Stmt>& loop)
    : Stmt(Stmt::Type::Yield)
    , m_value(value)
    , m_keyword(keyword)
    , m_star(star)
    , m_loop(loop)
{
}

bool YieldStmt::operator==(const Stmt& other) const
{
    return this->Stmt::operator==(other) && checkPtrs(m_value, static_cast<const YieldStmt&>(other).m_value) &&
           isDelegation() == static_cast<const YieldStmt&>(other).isDelegation();
}

bool YieldStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

Variant YieldStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t YieldStmt::line() const
{
    if (m_keyword) {
        return m_keyword->line();
    }

    return m_value ? m_value->line() : INVALID_LINE;
}

ikisize_t YieldStmt::column() const
{
    if (m_keyword) {
        return m_keyword->column();
    }

    return m_value ? m_value->column() : INVALID_COLUMN;
}

MatchStmt::MatchStmt(const std::shared_ptr<Token>& keyword,
                     const std::shared_ptr<Expr>& subject,
                     std::vector<MatchArm> arms,
                     const std::shared_ptr<Token>& closingBrace)
    : Stmt(Stmt::Type::Match)
    , m_keyword(keyword)
    , m_subject(subject)
    , m_arms(std::move(arms))
    , m_closingBrace(closingBrace)
{
}

bool MatchStmt::operator==(const Stmt& other) const
{
    if (!this->Stmt::operator==(other)) {
        return false;
    }

    const auto& match = static_cast<const MatchStmt&>(other);

    if (!checkPtrs(m_subject, match.m_subject) || m_arms.size() != match.m_arms.size()) {
        return false;
    }

    for (std::size_t i = 0; i < m_arms.size(); ++i) {
        const auto& a = m_arms[i];
        const auto& b = match.m_arms[i];

        if (!(a.pattern == b.pattern) || !checkPtrs(a.guard, b.guard) || !checkPtrs(a.body, b.body)) {
            return false;
        }
    }

    return true;
}

bool MatchStmt::operator!=(const Stmt& other) const
{
    return !this->operator==(other);
}

Variant MatchStmt::accept(StmtVisitor& visitor) const
{
    return visitor.visit(*this);
}

ikisize_t MatchStmt::line() const
{
    return m_keyword ? m_keyword->line() : INVALID_LINE;
}

ikisize_t MatchStmt::column() const
{
    return m_keyword ? m_keyword->column() : INVALID_COLUMN;
}
