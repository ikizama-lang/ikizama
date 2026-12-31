#include <ikizama/core/common/bytes.h>
#include <ikizama/core/compiler/astprinter.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/string.h>

#include <magic_enum/magic_enum.hpp>

#include <memory>
#include <array>
#include <utility>
#include <cassert>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

std::array<std::pair<RawString, Token::TokenType>, static_cast<int>(Token::TokenType::END_OF_FILE) + 1> tokenTypeStr{
    std::make_pair(RawString("("), Token::TokenType::LEFT_PAREN),
    std::make_pair(RawString(")"), Token::TokenType::RIGHT_PAREN),
    std::make_pair(RawString("{"), Token::TokenType::LEFT_BRACE),
    std::make_pair(RawString("}"), Token::TokenType::RIGHT_BRACE),
    std::make_pair(RawString("["), Token::TokenType::LEFT_SQUARE),
    std::make_pair(RawString("]"), Token::TokenType::RIGHT_SQUARE),
    std::make_pair(RawString(","), Token::TokenType::COMMA),
    std::make_pair(RawString("."), Token::TokenType::DOT),
    std::make_pair(RawString(":"), Token::TokenType::COLON),
    std::make_pair(RawString("::"), Token::TokenType::COLON_COLON),
    std::make_pair(RawString(";"), Token::TokenType::SEMICOLON),
    std::make_pair(RawString("-"), Token::TokenType::MINUS),
    std::make_pair(RawString("-="), Token::TokenType::MINUS_EQUAL),
    std::make_pair(RawString("->"), Token::TokenType::ARROW),
    std::make_pair(RawString("+"), Token::TokenType::PLUS),
    std::make_pair(RawString("+="), Token::TokenType::PLUS_EQUAL),
    std::make_pair(RawString("*"), Token::TokenType::STAR),
    std::make_pair(RawString("*="), Token::TokenType::STAR_EQUAL),
    std::make_pair(RawString("/"), Token::TokenType::SLASH),
    std::make_pair(RawString("/="), Token::TokenType::SLASH_EQUAL),
    std::make_pair(RawString("!"), Token::TokenType::BANG),
    std::make_pair(RawString("!="), Token::TokenType::BANG_EQUAL),
    std::make_pair(RawString("="), Token::TokenType::EQUAL),
    std::make_pair(RawString("=="), Token::TokenType::EQUAL_EQUAL),
    std::make_pair(RawString("==="), Token::TokenType::EQUAL_EQUAL_EQUAL),
    std::make_pair(RawString("!=="), Token::TokenType::BANG_EQUAL_EQUAL),
    std::make_pair(RawString("<"), Token::TokenType::LESS),
    std::make_pair(RawString("<="), Token::TokenType::LESS_EQUAL),
    std::make_pair(RawString(">"), Token::TokenType::GREATER),
    std::make_pair(RawString(">="), Token::TokenType::GREATER_EQUAL),
    std::make_pair(RawString("%"), Token::TokenType::PERCENT),
    std::make_pair(RawString("%="), Token::TokenType::PERCENT_EQUAL),
    std::make_pair(RawString("&"), Token::TokenType::AMPERSAND),
    std::make_pair(RawString("&="), Token::TokenType::AMPERSAND_EQUAL),
    std::make_pair(RawString("|"), Token::TokenType::PIPE),
    std::make_pair(RawString("|="), Token::TokenType::PIPE_EQUAL),
    std::make_pair(RawString("^"), Token::TokenType::CARET),
    std::make_pair(RawString("^="), Token::TokenType::CARET_EQUAL),
    std::make_pair(RawString("~"), Token::TokenType::TILDE),
    std::make_pair(RawString("?"), Token::TokenType::QUESTION),
    std::make_pair(RawString("<<"), Token::TokenType::LESS_LESS),
    std::make_pair(RawString("<<="), Token::TokenType::LESS_LESS_EQUAL),
    std::make_pair(RawString("#["), Token::TokenType::HASH_LEFT_SQUARE),
    std::make_pair(RawString(">>"), Token::TokenType::GREATER_GREATER),
    std::make_pair(RawString(">>="), Token::TokenType::GREATER_GREATER_EQUAL),
    std::make_pair(RawString("=>"), Token::TokenType::EQUAL_GREATER),
    std::make_pair(RawString("??"), Token::TokenType::QUESTION_QUESTION),
    std::make_pair(RawString(""), Token::TokenType::STRING),
    std::make_pair(RawString(""), Token::TokenType::BYTES),
    std::make_pair(RawString(""), Token::TokenType::IDENTIFIER),
    std::make_pair(RawString(""), Token::TokenType::NUMBER),
    std::make_pair(RawString(""), Token::TokenType::LABEL),
    std::make_pair(RawString(""), Token::TokenType::INTERPOLATION_START),
    std::make_pair(RawString(""), Token::TokenType::INTERPOLATION_MIDDLE),
    std::make_pair(RawString(""), Token::TokenType::INTERPOLATION_END),
    std::make_pair(RawString(""), Token::TokenType::FORMAT_SPEC),
    std::make_pair(RawString("&&"), Token::TokenType::AND),
    std::make_pair(RawString("as"), Token::TokenType::AS),
    std::make_pair(RawString("break"), Token::TokenType::BREAK),
    std::make_pair(RawString("catch"), Token::TokenType::CATCH),
    std::make_pair(RawString("class"), Token::TokenType::CLASS),
    std::make_pair(RawString("const"), Token::TokenType::CONST),
    std::make_pair(RawString("continue"), Token::TokenType::CONTINUE),
    std::make_pair(RawString("elif"), Token::TokenType::ELIF),
    std::make_pair(RawString("else"), Token::TokenType::ELSE),
    std::make_pair(RawString("enum"), Token::TokenType::ENUM),
    std::make_pair(RawString("export"), Token::TokenType::EXPORT),
    std::make_pair(RawString("false"), Token::TokenType::FALSE),
    std::make_pair(RawString("finally"), Token::TokenType::FINALLY),
    std::make_pair(RawString("fun"), Token::TokenType::FUN),
    std::make_pair(RawString("for"), Token::TokenType::FOR),
    std::make_pair(RawString("if"), Token::TokenType::IF),
    std::make_pair(RawString("import"), Token::TokenType::IMPORT),
    std::make_pair(RawString("in"), Token::TokenType::IN),
    std::make_pair(RawString("is"), Token::TokenType::IS),
    std::make_pair(RawString("match"), Token::TokenType::MATCH),
    std::make_pair(RawString("namespace"), Token::TokenType::NAMESPACE),
    std::make_pair(RawString("none"), Token::TokenType::NONE),
    std::make_pair(RawString("||"), Token::TokenType::OR),
    std::make_pair(RawString("panic"), Token::TokenType::PANIC),
    std::make_pair(RawString("return"), Token::TokenType::RETURN),
    std::make_pair(RawString("super"), Token::TokenType::SUPER),
    std::make_pair(RawString("this"), Token::TokenType::THIS),
    std::make_pair(RawString("true"), Token::TokenType::TRUE),
    std::make_pair(RawString("try"), Token::TokenType::TRY),
    std::make_pair(RawString("typename"), Token::TokenType::TYPENAME),
    std::make_pair(RawString("typeof"), Token::TokenType::TYPEOF),
    std::make_pair(RawString("use"), Token::TokenType::USE),
    std::make_pair(RawString("var"), Token::TokenType::VAR),
    std::make_pair(RawString("while"), Token::TokenType::WHILE),
    std::make_pair(RawString("yield"), Token::TokenType::YIELD),
    std::make_pair(RawString("abstract"), Token::TokenType::ABSTRACT),
    std::make_pair(RawString("override"), Token::TokenType::OVERRIDE),
    std::make_pair(RawString("private"), Token::TokenType::PRIVATE),
    std::make_pair(RawString("protected"), Token::TokenType::PROTECTED),
    std::make_pair(RawString("public"), Token::TokenType::PUBLIC),
    std::make_pair(RawString("static"), Token::TokenType::STATIC),
    std::make_pair(RawString("bool"), Token::TokenType::BOOL_TYPE),
    std::make_pair(RawString("int"), Token::TokenType::INT_TYPE),
    std::make_pair(RawString("real"), Token::TokenType::REAL_TYPE),
    std::make_pair(RawString("string"), Token::TokenType::STRING_TYPE),
    std::make_pair(RawString("RESERVED"), Token::TokenType::RESERVED),
    std::make_pair(RawString("EOF"), Token::TokenType::END_OF_FILE)};

// T62: `(a, (b, _))`.
RawString patternToStr(const Pattern& pattern);
// T33, T35: `<T, U : ordered>`, empty without type parameters.
RawString typeParametersToStr(const std::vector<FunDeclarationStmt::TypeParameter>& parameters);

RawString tokenToStr(const std::shared_ptr<Token>& token)
{
    if (token) {
        // tokenTypeStr is indexed by the token type: it must list the types in declaration order.
        assert(tokenTypeStr[static_cast<int>(token->type())].second == token->type() &&
               "tokenTypeStr is not aligned with Token::TokenType");

        if (token->type() == Token::TokenType::STRING) {
            return "'" + token->lexeme().toString() + "'";
        }

        if (token->type() == Token::TokenType::BYTES) {
            return bytesLiteral(token->lexeme().toString());
        }
        else if (auto str = tokenTypeStr[static_cast<int>(token->type())].first; !str.empty()) {
            return str;
        }
        else {
            return token->lexeme().toString();
        }
    }

    return "<invalid>";
}

RawString typeParametersToStr(const std::vector<FunDeclarationStmt::TypeParameter>& parameters)
{
    RawString text;

    for (const auto& parameter : parameters) {
        text += (text.empty() ? "<" : ", ") + tokenToStr(parameter.name);

        for (std::size_t i = 0; i < parameter.constraints.size(); ++i) {
            text += (i == 0 ? " : " : " + ") + tokenToStr(parameter.constraints[i]);
        }
    }

    return text.empty() ? text : text + ">";
}

RawString patternToStr(const Pattern& pattern)
{
    if (!pattern.isTuple()) {
        return tokenToStr(pattern.name);
    }

    RawString out;

    for (const auto& element : pattern.elements) {
        out += (out.empty() ? "(" : ", ") + patternToStr(element);
    }

    return out + ")";
}

RawString AstPrinter::print(const Stmt& stmt)
{
    return std::get<RawString>(stmt.accept(*this));
}

RawString AstPrinter::print(const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& stmts)
{
    RawString out;

    if (stmts) {
        bool first = true;

        for (const auto& stmt : *stmts) {
            if (!first) {
                out += " ";
            }
            else {
                first = false;
            }

            if (stmt) {
                out += print(*stmt);
            }
        }
    }

    return out;
}

RawString AstPrinter::print(const Expr& expr)
{
    return std::get<RawString>(expr.accept(*this));
}

// T34b: `#[name(value, key = value)] ` for each attribute.
RawString attributesToStr(const Attributes& attributes)
{
    RawString out;

    for (const auto& attribute : attributes) {
        out += "#[" + labelName(attribute.name);

        if (attribute.parentheses) {
            out += "(";

            for (std::size_t i = 0; i < attribute.arguments.size(); ++i) {
                const auto& argument = attribute.arguments[i];
                out += (i > 0 ? ", " : "") + (argument.name ? labelName(argument.name) + " = " : RawString());
                out += argument.value->type() == Token::TokenType::STRING
                           ? "\"" + argument.value->lexeme().toString() + "\""
                           : labelName(argument.value);
            }

            out += ")";
        }

        out += "] ";
    }

    return out;
}

Variant AstPrinter::visit(const ExpressionStmt& stmt)
{
    return (stmt.expr() ? stmt.expr()->accept(*this).toString() : Variant().toString()) + ";";
}

Variant AstPrinter::visit(const FunDeclarationStmt& stmt)
{
    RawString parameters;

    if (stmt.parameters()) {
        bool first = true;

        for (std::size_t i = 0; i < stmt.parameters()->size(); ++i) {
            const auto& param = (*stmt.parameters())[i];

            if (!first) {
                parameters += ", ";
            }
            else {
                first = false;
            }

            if (param.first) {
                parameters += tokenToStr(param.first) + " : " + param.second.signature();
            }
            else {
                parameters += "<nil> : " + param.second.signature();
            }

            // T63.
            if (i < stmt.defaults().size() && stmt.defaults()[i]) {
                parameters += " = " + stmt.defaults()[i]->accept(*this).toString();
            }
        }
    }

    // T33: `<T, U : ordered>`.
    RawString typeParameters;

    for (const auto& parameter : stmt.typeParameters()) {
        typeParameters += (typeParameters.empty() ? "<" : ", ") + tokenToStr(parameter.name);

        for (std::size_t i = 0; i < parameter.constraints.size(); ++i) {
            typeParameters += (i == 0 ? " : " : " + ") + tokenToStr(parameter.constraints[i]);
        }
    }

    if (!typeParameters.empty()) {
        typeParameters += ">";
    }

    return attributesToStr(stmt.attributes()) + RawString(stmt.modifiers().staticKeyword ? "static " : "") +
           tokenToStr(stmt.name()) + typeParameters + "(" + parameters + ")" + " : " + stmt.returnType().signature() +
           (stmt.body() ? stmt.body()->accept(*this).toString() : "") + ";";
}

Variant AstPrinter::visit(const VarDeclarationStmt& stmt)
{
    return attributesToStr(stmt.attributes()) + (stmt.isConstant() ? RawString("const ") : RawString()) +
           (stmt.pattern() ? patternToStr(*stmt.pattern()) : tokenToStr(stmt.name())) + " : " +
           stmt.variableType().signature() + (stmt.expr() ? " = " + stmt.expr()->accept(*this).toString() : "") + ";";
}

Variant AstPrinter::visit(const BlockStmt& stmt)
{
    RawString out = "{";

    if (stmt.statements()) {
        bool first = true;

        for (const auto& s : *stmt.statements().get()) {
            if (!first) {
                out += " ";
            }
            else {
                first = false;
            }

            if (s) {
                out += s->accept(*this).toString();
            }
        }
    }

    return out + "}";
}

Variant AstPrinter::visit(const IfStmt& stmt)
{
    auto ifBranchToString = [this](const IfStmt::IfBranchType& v) {
        assert(!!v.first);
        assert(!!v.second);

        return "if " + v.first.get()->accept(*this).toString() + " " + v.second.get()->accept(*this).toString();
    };

    assert(stmt.ifBranches()->size() > 0);

    RawString out;

    bool first = true;

    for (const auto& ifBranch : *stmt.ifBranches()) {
        if (first) {
            out = ifBranchToString(ifBranch);
            first = false;
        }
        else {
            out += " el" + ifBranchToString(ifBranch);
        }
    }

    if (stmt.elseBranch()) {
        out += " else " + stmt.elseBranch()->accept(*this).toString();
    }

    return out;
}

Variant AstPrinter::visit(const WhileStmt& stmt)
{
    assert(stmt.condition());
    assert(stmt.body());

    RawString out = (stmt.label() ? labelName(stmt.label()) + ": " : RawString()) + "while " +
                    stmt.condition()->accept(*this).toString() + " " + stmt.body()->accept(*this).toString();

    if (stmt.elseBranch()) {
        out += " else " + stmt.elseBranch()->accept(*this).toString();
    }

    return out;
}

Variant AstPrinter::visit(const ForStmt& stmt)
{
    assert(stmt.body());

    RawString initializer = " ;";
    RawString condition = ";";
    RawString increment = "";

    if (stmt.initializer()) {
        initializer = stmt.initializer()->accept(*this).toString();
    }

    if (stmt.condition()) {
        condition = stmt.condition()->accept(*this).toString() + ";";
    }

    if (stmt.increment()) {
        increment = stmt.increment()->accept(*this).toString();
    }

    RawString out = (stmt.label() ? labelName(stmt.label()) + ": " : RawString()) + "for (" + initializer + " " +
                    condition + " " + increment + ") " + stmt.body()->accept(*this).toString();
    if (stmt.isForIn()) {
        RawString variables;

        for (std::size_t i = 0; i < stmt.variables().size(); ++i) {
            const auto& pattern = stmt.patterns()[i];
            variables +=
                (variables.empty() ? "" : ", ") + (pattern ? patternToStr(*pattern) : tokenToStr(stmt.variables()[i]));
        }

        out = (stmt.label() ? labelName(stmt.label()) + ": " : RawString()) + "for (" + variables + " in " +
              stmt.iterable()->accept(*this).toString() + ") " + stmt.body()->accept(*this).toString();
    }

    if (stmt.elseBranch()) {
        out += " else " + stmt.elseBranch()->accept(*this).toString();
    }

    return out;
}

Variant AstPrinter::visit(const ReturnStmt& stmt)
{
    if (stmt.value()) {
        return "return " + stmt.value()->accept(*this).toString() + ";";
    }

    return RawString("return;");
}

Variant AstPrinter::visit(const ImportStmt& stmt)
{
    RawString out = stmt.isLibrary() ? "import " + labelName(stmt.path()) : "import '" + labelName(stmt.path()) + "'";

    if (stmt.alias()) {
        out += " as " + labelName(stmt.alias());
    }

    return out + ";";
}

Variant AstPrinter::visit(const UseStmt& stmt)
{
    RawString out = "use " + labelName(stmt.path());

    if (stmt.alias()) {
        out += " as " + labelName(stmt.alias());
    }

    return out + ";";
}

Variant AstPrinter::visit(const EnumStmt& stmt)
{
    RawString out = attributesToStr(stmt.attributes()) + RawString(stmt.isExported() ? "export " : "") + "enum " +
                    labelName(stmt.name()) + typeParametersToStr(stmt.typeParameters()) + " {";
    for (std::size_t i = 0; i < stmt.members().size(); ++i) {
        const auto& member = stmt.members()[i];
        out += (i > 0 ? ", " : " ") + attributesToStr(member.attributes) + labelName(member.name);

        if (member.value) {
            out += " = " + std::to_string(*member.value);
        }

        // T64: `Circle(real)`, `Rect { width : real, height : real }`.
        if (member.data != EnumStmt::Data::None) {
            const bool named = member.data == EnumStmt::Data::Named;
            out += named ? " {" : "(";

            for (std::size_t j = 0; j < member.fields.size(); ++j) {
                out += j > 0 ? ", " : (named ? " " : "");

                if (named) {
                    out += labelName(member.fields[j].name) + " : ";
                }

                out += member.fields[j].type.signature();
            }

            out += named ? " }" : ")";
        }
    }

    return out + " }";
}

Variant AstPrinter::visit(const TypeAliasStmt& stmt)
{
    return RawString(attributesToStr(stmt.attributes()) + (stmt.isExported() ? "export " : "") +
                     RawString("typename ") + labelName(stmt.name()) + " = " + stmt.writtenType().signature() + ";");
}

Variant AstPrinter::visit(const ClassStmt& stmt)
{
    // T35: `<T, K : key>`.
    const auto typeParameters = typeParametersToStr(stmt.typeParameters());
    RawString out = attributesToStr(stmt.attributes()) + RawString(stmt.isExported() ? "export " : "") + "class " +
                    labelName(stmt.name()) + typeParameters +
                    (stmt.base() ? " : " + stmt.base()->type.signature() : RawString()) + " {";
    for (const auto& field : stmt.fields()) {
        out += " " + attributesToStr(field.attributes) + RawString(field.isStatic() ? "static " : "") +
               RawString(field.constKeyword ? "const " : "") + tokenToStr(field.name) + " : " + field.type.signature() +
               (field.initializer ? " = " + field.initializer->accept(*this).toString() : "") + ";";
    }

    for (const auto& method : stmt.methods()) {
        out += " " + method->accept(*this).toString();
    }

    return out + " }";
}

Variant AstPrinter::visit(const NamespaceStmt& stmt)
{
    RawString out = RawString(stmt.isExported() ? "export " : "") + "namespace " + labelName(stmt.name()) + " {";

    if (stmt.members()) {
        for (std::size_t i = 0; i < stmt.members()->size(); ++i) {
            out += (i == 0 ? "" : " ") + (*stmt.members())[i]->accept(*this).toString();
        }
    }

    return out + "}";
}

Variant AstPrinter::visit(const LoopControlStmt& stmt)
{
    const RawString keyword = stmt.isBreak() ? "break" : "continue";
    return stmt.label() ? keyword + " " + labelName(stmt.label()) + ";" : keyword + ";";
}

Variant AstPrinter::visit(const BinaryExpr& expr)
{
    return printChain(expr);
}

Variant AstPrinter::visit(const GroupingExpr& expr)
{
    return parenthesize("group", {expr.expr()});
}

Variant AstPrinter::visit(const LiteralExpr& expr)
{
    return tokenToStr(expr.literal());
}

Variant AstPrinter::visit(const UnaryExpr& expr)
{
    return parenthesize(tokenToStr(expr.operatorToken()), {expr.rightExpr()});
}

Variant AstPrinter::visit(const VariableExpr& expr)
{
    if (expr.name()) {
        // T33: `(var first<int>)`.
        RawString typeArguments;

        for (const auto& type : expr.typeArguments()) {
            typeArguments += (typeArguments.empty() ? "<" : ", ") + type.signature();
        }

        if (!typeArguments.empty()) {
            typeArguments += ">";
        }

        return "(var " + expr.name()->lexeme().toString() + typeArguments + ")";
    }
    else {
        return RawString("(var <nil>)");
    }
}

Variant AstPrinter::visit(const AssignmentExpr& expr)
{
    return parenthesize("= " + tokenToStr(expr.name()), {expr.value()});
}

Variant AstPrinter::visit(const LogicalExpr& expr)
{
    return printChain(expr);
}

RawString AstPrinter::printChain(const Expr& root)
{
    // Same text as parenthesize(op, {left, right}) for every node, with a loop on the left spine (T16b):
    // `(op_n (op_n-1 ... (op_1 leftmost right_1) ... right_n-1) right_n)`.
    const auto spine = leftSpine(root);
    RawString out;

    for (auto it = spine.rbegin(); it != spine.rend(); ++it) {
        out += "(" + tokenToStr(chainOperator(**it)) + " ";
    }

    const auto& leftmost = chainLeft(*spine.front());
    out += leftmost ? leftmost->accept(*this).toString() : Variant().toString();

    for (const auto* node : spine) {
        const auto& right = chainRight(*node);
        out += " " + (right ? right->accept(*this).toString() : Variant().toString()) + ")";
    }

    return out;
}

Variant AstPrinter::visit(const CallExpr& expr)
{
    if (!expr.hasNamedArguments()) {
        return parenthesize(expr.callee()->accept(*this).toString(), *expr.arguments().get());
    }

    // T63: `(f 1 greeting: "yo")`.
    RawString out = "(" + expr.callee()->accept(*this).toString();

    for (std::size_t i = 0; i < expr.arguments()->size(); ++i) {
        out += " ";

        if (const auto& name = expr.argumentName(i)) {
            out += tokenToStr(name) + ": ";
        }

        out += (*expr.arguments())[i]->accept(*this).toString();
    }

    return out + ")";
}

Variant AstPrinter::visit(const ListExpr& expr)
{
    return parenthesize("list", expr.elements());
}

Variant AstPrinter::visit(const MapExpr& expr)
{
    // T35: a set has keys only.
    RawString out = expr.isSet() ? "(set" : "(map";

    for (const auto& [key, value] : expr.entries()) {
        out += " " + key->accept(*this).toString() + (value ? ":" + value->accept(*this).toString() : RawString());
    }

    return out + ")";
}

Variant AstPrinter::visit(const IndexExpr& expr)
{
    RawString out = "(index " + expr.object()->accept(*this).toString() + " " + expr.index()->accept(*this).toString();

    if (expr.value()) {
        out += " = " + expr.value()->accept(*this).toString();
    }

    return out + ")";
}

Variant AstPrinter::visit(const InterpolationExpr& expr)
{
    // (interpolation "x = " (var x):.2 "!")
    const auto quote = [](const RawString& text) {
        return "\"" + text + "\"";
    };
    RawString out = "(interpolation " + quote(expr.texts().front());

    for (std::size_t i = 0; i < expr.placeholders().size(); ++i) {
        const auto& placeholder = expr.placeholders()[i];
        out += " " + placeholder.value->accept(*this).toString();

        if (placeholder.spec) {
            out += ":" + placeholder.spec->lexeme().toString();
        }

        out += " " + quote(expr.texts()[i + 1]);
    }

    return out + ")";
}

Variant AstPrinter::visit(const IsExpr& expr)
{
    return "(is " + expr.operand()->accept(*this).toString() + " " + expr.writtenType().signature() + ")";
}

Variant AstPrinter::visit(const TypeofExpr& expr)
{
    return parenthesize("typeof", {expr.operand()});
}

Variant AstPrinter::visit(const ErrorExpr&)
{
    return RawString("<error>");
}

Variant AstPrinter::visit(const PropagateExpr& expr)
{
    return parenthesize("?", {expr.operand()});
}

Variant AstPrinter::visit(const TupleExpr& expr)
{
    return parenthesize("tuple", expr.elements());
}

Variant AstPrinter::visit(const DestructureExpr& expr)
{
    return "(= " + patternToStr(expr.target()) + " " + expr.value()->accept(*this).toString() + ")";
}

Variant AstPrinter::visit(const OptionalChainExpr& expr)
{
    // T57: `(?. (get (? (var user)) name))`: the chain, its `?` inside.
    return parenthesize("?.", {expr.chain()});
}

Variant AstPrinter::visit(const FunctionExpr& expr)
{
    // T56: `(fun (x : int, y : ?) : int {...})`, `(=> (x : ?) (* x 2))`: `?` for a type left out.
    RawString parameters;
    const auto& declaration = *expr.declaration();

    if (declaration.parameters()) {
        for (std::size_t i = 0; i < declaration.parameters()->size(); ++i) {
            const auto& [name, type] = (*declaration.parameters())[i];
            const bool typed = i < expr.typedParameters().size() && expr.typedParameters()[i];
            parameters += (i == 0 ? "" : ", ") + tokenToStr(name) + " : " + (typed ? type.signature() : "?");
        }
    }

    if (expr.isShort()) {
        return "(=> (" + parameters + ") " + expr.expression()->accept(*this).toString() + ")";
    }

    return "(fun (" + parameters + ") : " + (expr.typedReturn() ? declaration.returnType().signature() : "?") + " " +
           (declaration.body() ? declaration.body()->accept(*this).toString() : RawString()) + ")";
}

Variant AstPrinter::visit(const IfExpr& expr)
{
    // T56: `(if c a elif d b else e)`.
    RawString out = "(if";

    for (std::size_t i = 0; i < expr.branches().size(); ++i) {
        const auto& branch = expr.branches()[i];
        out += RawString(i == 0 ? " " : " elif ") + branch.condition->accept(*this).toString() + " " +
               branch.value->accept(*this).toString();
    }

    return out + " else " + expr.elseValue()->accept(*this).toString() + ")";
}

Variant AstPrinter::visit(const TryStmt& stmt)
{
    RawString out = "try " + stmt.body()->accept(*this).toString();

    if (stmt.catchBody()) {
        out += " catch " + (stmt.catchName() ? "(" + labelName(stmt.catchName()) + ") " : RawString()) +
               stmt.catchBody()->accept(*this).toString();
    }

    if (stmt.finallyBody()) {
        out += " finally " + stmt.finallyBody()->accept(*this).toString();
    }

    return out;
}

Variant AstPrinter::visit(const PanicStmt& stmt)
{
    return "panic " + stmt.value()->accept(*this).toString() + ";";
}

Variant AstPrinter::visit(const YieldStmt& stmt)
{
    return RawString(stmt.isDelegation() ? "yield* " : "yield ") + stmt.value()->accept(*this).toString() + ";";
}

Variant AstPrinter::visit(const ComponentExpr&)
{
    // U18: made by the compiler, never in a tree to print.
    return {};
}

Variant AstPrinter::visit(const MatchExpr& expr)
{
    // T32a: `(match x (pattern => value) (pattern if guard => value))`.
    RawString out = "(match " + expr.subject()->accept(*this).toString();

    for (const auto& arm : expr.arms()) {
        out += " (" + arm.pattern.text() + (arm.guard ? " if " + arm.guard->accept(*this).toString() : RawString()) +
               " => " + arm.value->accept(*this).toString() + ")";
    }

    return out + ")";
}

namespace {

// U17: the members of an object of a component, as written.
RawString membersToStr(AstPrinter& printer, const ObjectMembers& members);

RawString blockToStr(AstPrinter& printer, const ObjectBlock& block)
{
    // The spaces of membersToStr() come first.
    const auto members = membersToStr(printer, block.members);
    return block.openBrace ? " {" + members + " }" : members;
}

RawString membersToStr(AstPrinter& printer, const ObjectMembers& members)
{
    RawString out;
    const auto expression = [&printer](const std::shared_ptr<Expr>& expr) {
        return expr ? expr->accept(printer).toString() : RawString();
    };

    for (const auto& member : members) {
        switch (member->kind) {
            case ObjectMember::Kind::Id:
                out += " id: " + tokenToStr(static_cast<const ObjectId&>(*member).name) + ";";
                break;
            case ObjectMember::Kind::Assignment: {
                const auto& assignment = static_cast<const PropertyAssignment&>(*member);
                out += " " + assignment.name() + ": " + expression(assignment.value) + ";";
                break;
            }
            case ObjectMember::Kind::Handler: {
                const auto& handler = static_cast<const HandlerMember&>(*member);
                out += " " + tokenToStr(handler.name) + " " + expression(handler.function);
                break;
            }
            case ObjectMember::Kind::Behavior: {
                const auto& behavior = static_cast<const BehaviorMember&>(*member);
                out += " behavior " + behavior.name() + ": " + expression(behavior.value) + ";";
                break;
            }
            case ObjectMember::Kind::States:
                out += " states {";

                for (const auto& state : static_cast<const StatesMember&>(*member).states) {
                    out += " " + tokenToStr(state.name) +
                           (state.condition ? " when (" + expression(state.condition) + ")" : RawString()) + " {" +
                           membersToStr(printer, state.values) + " }";
                }

                out += " }";
                break;
            case ObjectMember::Kind::Transitions:
                out += " transitions {";

                for (const auto& transition : static_cast<const TransitionsMember&>(*member).transitions) {
                    out += " " + transition.name() + " {" + membersToStr(printer, transition.motions) + " }";
                }

                out += " }";
                break;
            case ObjectMember::Kind::Object: {
                const auto& object = static_cast<const ObjectNode&>(*member);
                out += " " + tokenToStr(object.type) + " {" + membersToStr(printer, object.members) + " }";
                break;
            }
            case ObjectMember::Kind::Repeat: {
                const auto& repeat = static_cast<const RepeatMember&>(*member);
                RawString variables;

                for (const auto& variable : repeat.variables) {
                    variables += (variables.empty() ? "" : ", ") + tokenToStr(variable);
                }

                out += " for (" + variables + " in " + expression(repeat.iterable) + ")" +
                       blockToStr(printer, repeat.body);
                break;
            }
            case ObjectMember::Kind::Condition: {
                const auto& condition = static_cast<const ConditionMember&>(*member);

                for (const auto& branch : condition.branches) {
                    out += " " + tokenToStr(branch.keyword) + " (" + expression(branch.condition) + ")" +
                           blockToStr(printer, branch.body);
                }

                if (condition.elseKeyword) {
                    out += " else" + blockToStr(printer, condition.otherwise);
                }

                break;
            }
        }
    }

    return out;
}

} // namespace

Variant AstPrinter::visit(const ComponentStmt& stmt)
{
    const auto visibility = [](const std::shared_ptr<Token>& token) {
        return token ? tokenToStr(token) + " " : RawString();
    };
    RawString out = attributesToStr(stmt.attributes()) + RawString(stmt.isExported() ? "export " : "") + "component " +
                    labelName(stmt.name()) + (stmt.base() ? " : " + stmt.base()->type.signature() : RawString()) + " {";
    for (const auto& property : stmt.properties) {
        out += " " + attributesToStr(property.attributes) + visibility(property.visibility) + "property " +
               tokenToStr(property.name) + " : " + property.type.signature() +
               (property.value ? " = " + property.value->accept(*this).toString() : "") + ";";
    }

    for (const auto& signal : stmt.signals) {
        RawString parameters;

        for (const auto& parameter : signal.parameters) {
            parameters +=
                (parameters.empty() ? "" : ", ") + tokenToStr(parameter.name) + " : " + parameter.type.signature();
        }

        out += " " + attributesToStr(signal.attributes) + visibility(signal.visibility) + "signal " +
               tokenToStr(signal.name) + "(" + parameters + ");";
    }

    for (const auto& field : stmt.fields) {
        out += " " + attributesToStr(field.attributes) + RawString(field.isStatic() ? "static " : "") +
               RawString(field.constKeyword ? "const " : "var ") + tokenToStr(field.name) + " : " +
               field.type.signature() + (field.initializer ? " = " + field.initializer->accept(*this).toString() : "") +
               ";";
    }

    for (const auto& method : stmt.methods) {
        out += " " + method->accept(*this).toString();
    }

    return out + membersToStr(*this, stmt.root ? stmt.root->members : ObjectMembers{}) + " }";
}

Variant AstPrinter::visit(const MatchStmt& stmt)
{
    RawString out = "match " + stmt.subject()->accept(*this).toString() + " {";

    for (const auto& arm : stmt.arms()) {
        out += " " + arm.pattern.text() + (arm.guard ? " if " + arm.guard->accept(*this).toString() : RawString()) +
               " => " + arm.body->accept(*this).toString();
    }

    return out + " }";
}

Variant AstPrinter::visit(const GetExpr& expr)
{
    // T35: the type arguments of a generic method.
    RawString typeArguments;

    for (const auto& type : expr.typeArguments()) {
        typeArguments += (typeArguments.empty() ? "<" : ", ") + type.signature();
    }

    if (!typeArguments.empty()) {
        typeArguments += ">";
    }

    return "(get " + expr.object()->accept(*this).toString() + " " + tokenToStr(expr.name()) + typeArguments + ")";
}

Variant AstPrinter::visit(const SetExpr& expr)
{
    return "(set " + expr.object()->accept(*this).toString() + " " + tokenToStr(expr.name()) + " " +
           expr.value()->accept(*this).toString() + ")";
}

RawString AstPrinter::parenthesize(const RawString& name, const std::vector<std::shared_ptr<Expr>>& exprs)
{
    RawString out;

    out += "(" + name;

    for (const auto& expr : exprs) {
        out += " ";

        if (expr) {
            out += expr->accept(*this).toString();
        }
        else {
            out += Variant().toString();
        }
    }

    out += ")";

    return out;
}
