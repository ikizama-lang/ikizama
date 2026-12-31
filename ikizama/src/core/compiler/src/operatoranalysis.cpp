// ExpressionAnalyzer: the operators (T34d: also the ones of the classes), the `??` and the logical ones.
#include <ikizama/core/compiler/expressionanalyzer.h>
#include "analysissupport.h"

#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/constantoperation.h>

#include <algorithm>
#include <cassert>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

namespace {

// T33b: an operator that a `T : numeric` takes: the same operator gives an `int` for two ints and a `real` for two
// reals.
bool isNumericOperator(OpBinaryOperatorType op)
{
    return binaryResultType(op, VariableType::Int, VariableType::Int) == VariableType::Int &&
           binaryResultType(op, VariableType::Real, VariableType::Real) == VariableType::Real;
}

} // namespace

Variant ExpressionAnalyzer::visit(const BinaryExpr& expr)
{
    analyzeChain(expr);
    return {};
}

Variant ExpressionAnalyzer::visit(const LogicalExpr& expr)
{
    const auto expected = m_expected;
    analyzeChain(expr, expected);
    return {};
}

void ExpressionAnalyzer::analyzeChain(const Expr& root, const std::optional<Type>& expected)
{
    // The left spine with a loop (T16b): the same order of analysis, and of errors, as a recursive visit (left
    // operand, right operand, operator), but the recursion only goes into the right operands.
    const auto spine = leftSpine(root);
    assert(!spine.empty() && spine.back() == &root);

    analyze(*chainLeft(*spine.front()));
    // T32: the right operand of `and` is analyzed where the left one is true, the one of `or` where it is false.
    Facts running;

    if (m_narrowings) {
        running = conditionFacts(*chainLeft(*spine.front()));
    }

    for (const auto* node : spine) {
        if (node != &root) {
            ++m_visitedNodes; // the root was counted by analyze()
        }

        if (node->type() == Expr::Type::BINARY) {
            const auto& binary = static_cast<const BinaryExpr&>(*node);
            // T35: `x == Option::None`: a value of a generic enum compared with the left one takes its type arguments.
            std::optional<Type> rightExpected;
            const auto operatorType = binary.operatorToken()->type();

            if (const auto& left = binary.leftExpr()->analyzedType();
                left &&
                (operatorType == Token::TokenType::EQUAL_EQUAL || operatorType == Token::TokenType::BANG_EQUAL)) {
                const auto members = left->members();

                if (std::any_of(members.begin(), members.end(), [](const Type& member) {
                        return member.isSum() && !member.typeArguments().empty();
                    })) {
                    rightExpected = left;
                }

                // T88: `xs == []`, `scores == {}`: the empty container is of the type of the other one.
                if (const auto& right = *binary.rightExpr();
                    (right.type() == Expr::Type::LIST && static_cast<const ListExpr&>(right).elements().empty()) ||
                    (right.type() == Expr::Type::MAP && static_cast<const MapExpr&>(right).entries().empty())) {
                    rightExpected = left;
                }
            }

            analyze(*binary.rightExpr(), rightExpected);
            checkBinary(binary);

            if (m_narrowings) {
                running = nodeFacts(binary);
            }
        }
        else if (const auto& logical = static_cast<const LogicalExpr&>(*node);
                 logical.operatorToken()->type() == Token::TokenType::QUESTION_QUESTION) {
            // T57: `a ?? b`: no facts (the right operand is analyzed where the left one is none, a fact of no name). The
            // right operand gets the expected type, else the type of the left one without none (`items ?? []`).
            std::optional<Type> rightExpected = expected;

            if (const auto& left = logical.leftExpr()->analyzedType(); !rightExpected && left) {
                std::vector<Type> rest;

                for (const auto& member : left->members()) {
                    if (member.kind() != VariableType::None) {
                        rest.push_back(member);
                    }
                }

                if (!rest.empty()) {
                    rightExpected = Type::unionOf(rest);
                }
            }

            analyze(*logical.rightExpr(), rightExpected);
            checkCoalesce(logical, expected);

            if (m_narrowings) {
                running = Facts{};
            }
        }
        else {
            const bool isAnd = logical.operatorToken()->type() == Token::TokenType::AND;
            checkLogicalOperand(logical, *logical.leftExpr(), u"left");

            if (m_narrowings) {
                m_narrowings->push_back(isAnd ? running.whenTrue : running.whenFalse);
            }

            analyze(*logical.rightExpr());

            if (m_narrowings) {
                m_narrowings->pop_back();
                auto right = conditionFacts(*logical.rightExpr());
                Facts merged;
                auto& kept = isAnd ? merged.whenTrue : merged.whenFalse;
                kept = std::move(isAnd ? running.whenTrue : running.whenFalse);

                for (auto& [declaration, type] : isAnd ? right.whenTrue : right.whenFalse) {
                    kept[declaration] = std::move(type);
                }

                running = std::move(merged);
            }

            checkLogicalOperand(logical, *logical.rightExpr(), u"right");
            checkLogical(logical);
        }

        if (m_recorder && node != &root) {
            m_recorder->expression(*node);
        }
    }
}

void ExpressionAnalyzer::checkBinary(const BinaryExpr& expr)
{
    expr.setOperatorMethod(nullptr);
    const auto& left = expr.leftExpr()->analyzedType();
    const auto& right = expr.rightExpr()->analyzedType();

    // An operand with an error was already reported: no message about the operator (T16c).
    if (!left || !right) {
        expr.setErrorType();
        return;
    }

    const auto op = Token::opBinaryFromTokenType(expr.operatorToken()->type());

    if (!op.has_value()) {
        throw InternalCompilerError("type checking", "invalid binary operator", expr.operatorToken());
    }

    // T34c: `===` and `!==` compare objects (instances, lists, maps), also in unions with `none`.
    if (*op == OpBinaryOperatorType::Identical || *op == OpBinaryOperatorType::NotIdentical) {
        checkIdentity(expr, *left, *right);
        return;
    }

    // T34d: an arithmetic operator with an instance of a class, through its method.
    if (operatorConstraint(*op) != TypeConstraint::None && (left->isClass() || right->isClass())) {
        checkOperatorMethod(expr, *op, *left, *right);
        return;
    }

    auto resultKind = binaryResultType(*op, left->kind(), right->kind());
    // T33b: the arithmetic of a `T : numeric` gives a `T`.
    std::optional<Type> numericResult;

    // T32: `==` and `!=` between types that share a member (`x == none` for an `int?`); no other operator on a
    // union (narrow it with `is`).
    if (left->isUnion() || right->isUnion()) {
        resultKind.reset();

        if (*op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual) {
            for (const auto& l : left->members()) {
                for (const auto& r : right->members()) {
                    // T33: a type parameter only when it is `equatable`.
                    if (l == r && binaryResultType(*op, l.kind(), r.kind()) && !l.isFunction() &&
                        satisfies(l, TypeConstraint::Equatable)) {
                        resultKind = VariableType::Bool;
                    }

                    // T35: the containers by content, when their elements can be compared.
                    if (l == r &&
                        (l.isEnum() || l.isClass() || (l.isContainer() && satisfies(l, TypeConstraint::Equatable)))) {
                        resultKind = VariableType::Bool;
                    }
                }
            }
        }
    }

    // T62: tuples, element by element: `==` and `!=` when their elements are equatable, the order when they are
    // ordered (the first different element decides); a tuple and a tuple that one of them can be assigned to.
    else if (left->isTuple() || right->isTuple()) {
        resultKind.reset();
        const bool equality = *op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual;
        const bool order = *op == OpBinaryOperatorType::Less || *op == OpBinaryOperatorType::LessEqual ||
                           *op == OpBinaryOperatorType::Greater || *op == OpBinaryOperatorType::GreaterEqual;
        const bool related =
            left->isTuple() && right->isTuple() && (isAssignable(*left, *right) || isAssignable(*right, *left));
        if (related && equality && satisfies(*left, TypeConstraint::Equatable) &&
            satisfies(*right, TypeConstraint::Equatable)) {
            resultKind = VariableType::Bool;
        }
        else if (related && order && *left == *right && satisfies(*left, TypeConstraint::Ordered)) {
            resultKind = VariableType::Bool;
        }
    }
    // T64: the values of an enum with data (or of its variants), field by field: `==` and `!=` when their fields are
    // equatable; no order.
    else if (left->isSum() || right->isSum()) {
        resultKind.reset();
        const bool equality = *op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual;

        if (equality && left->isSum() && right->isSum() && left->classId() == right->classId() &&
            satisfies(*left, TypeConstraint::Equatable) && satisfies(*right, TypeConstraint::Equatable)) {
            resultKind = VariableType::Bool;
        }
    }
    // T35: the containers by content (`==` and `!=`, when their elements are equatable; a heap never: `===`).
    else if (left->isContainer() || right->isContainer()) {
        resultKind.reset();
        const bool equality = *op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual;

        if (equality && *left == *right && satisfies(*left, TypeConstraint::Equatable)) {
            resultKind = VariableType::Bool;
        }
    }
    // T31: the values of one enum are compared (`==`, `!=` and the order of their ints); no other operator.
    else if (left->isEnum() || right->isEnum()) {
        resultKind.reset();
        const bool comparison = *op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual ||
                                *op == OpBinaryOperatorType::Less || *op == OpBinaryOperatorType::LessEqual ||
                                *op == OpBinaryOperatorType::Greater || *op == OpBinaryOperatorType::GreaterEqual;
        if (comparison && *left == *right) {
            resultKind = VariableType::Bool;
        }
    }
    // T33: the values of a type parameter are compared as its constraint allows (with the values of the same one).
    else if (left->isTypeParameter() || right->isTypeParameter()) {
        resultKind.reset();
        const bool equality = *op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual;
        const bool order = *op == OpBinaryOperatorType::Less || *op == OpBinaryOperatorType::LessEqual ||
                           *op == OpBinaryOperatorType::Greater || *op == OpBinaryOperatorType::GreaterEqual;
        if (*left == *right && ((equality && satisfies(*left, TypeConstraint::Equatable)) ||
                                (order && satisfies(*left, TypeConstraint::Ordered)))) {
            resultKind = VariableType::Bool;
        }
        else if (*left == *right && satisfies(*left, TypeConstraint::Numeric) && isNumericOperator(*op)) {
            resultKind = VariableType::TypeParameter;
            numericResult = *left;
        }

        // T34d: `'T : add` takes `+` (the method of a class from its class object at run time).
        else if (*left == *right && operatorConstraint(*op) != TypeConstraint::None &&
                 satisfies(*left, operatorConstraint(*op))) {
            resultKind = VariableType::TypeParameter;
            numericResult = *left;
        }
    }
    // T34c: the instances of a class declared `ordered` (or of its subclasses), through `compare`.
    else if (left->isClass() && right->isClass()) {
        const bool order = *op == OpBinaryOperatorType::Less || *op == OpBinaryOperatorType::LessEqual ||
                           *op == OpBinaryOperatorType::Greater || *op == OpBinaryOperatorType::GreaterEqual;
        if (order && satisfies(*left, TypeConstraint::Ordered) && satisfies(*right, TypeConstraint::Ordered)) {
            resultKind = VariableType::Bool;
        }
    }

    // T34a: instances are compared only with instances of the same class (T34: or of a subclass).
    if (resultKind && (left->isClass() || left->isContainer()) && *left != *right &&
        !(left->isClass() && right->isClass() && (isAssignable(*left, *right) || isAssignable(*right, *left)))) {
        resultKind.reset();
    }

    if (!resultKind.has_value()) {
        auto diagnostic = Diagnostic::error("E0302", binaryOperatorMessage(*op, *left, *right));
        diagnostic.primary = Label::at(expr.operatorToken()->span());
        diagnostic.secondary.push_back(semantic::labelOn(*expr.leftExpr(), nullptr, left->toString()));
        diagnostic.secondary.push_back(semantic::labelOn(*expr.rightExpr(), nullptr, right->toString()));
        const auto hasValues = [](const Type& t) {
            return t.kind() != VariableType::None && !t.isFunction();
        };
        const bool bitwise = *op == OpBinaryOperatorType::Ampersand || *op == OpBinaryOperatorType::Pipe ||
                             *op == OpBinaryOperatorType::Caret || *op == OpBinaryOperatorType::ShiftLeft ||
                             *op == OpBinaryOperatorType::ShiftRight;
        const bool equality = *op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual;

        if (equality && !left->isTypeParameter() && !right->isTypeParameter() &&
            (left->kind() == VariableType::None) != (right->kind() == VariableType::None)) {
            const auto& other = left->kind() == VariableType::None ? *right : *left;
            diagnostic.notes.push_back("a value of type " + quoted(other) +
                                       " is never `none`: only an optional one, `T?`, can be");
        }
        else if (bitwise) {
            diagnostic.notes.push_back("the bitwise operators and the shifts take `int` operands");

            if (left->kind() == VariableType::Bool && right->kind() == VariableType::Bool &&
                *op != OpBinaryOperatorType::ShiftLeft && *op != OpBinaryOperatorType::ShiftRight) {
                diagnostic.help.push_back(*op == OpBinaryOperatorType::Pipe        ? "for booleans use `or`"
                                          : *op == OpBinaryOperatorType::Ampersand ? "for booleans use `and`"
                                                                                   : "for booleans use `!=`");
            }
        }
        else if (left->isFunction() && right->isFunction()) {
            diagnostic.notes.push_back("functions cannot be compared");
        }
        else if (left->isContainer() && *left == *right) {
            // T35.
            diagnostic.notes.push_back(
                left->kind() == VariableType::Heap
                    ? "the heaps are not compared by their content (their order is not their content)"
                    : "the containers are compared element by element: their elements must be comparable (not "
                      "functions)");
            diagnostic.help.push_back("`===` tells whether they are the same object");
        }
        else if (left->isTuple() && right->isTuple()) {
            // T62.
            diagnostic.notes.push_back(
                "tuples are compared element by element: `==` needs elements that can be compared (not functions), "
                "the order elements of one type that is ordered (no unions)");
        }
        else if (left->isTypeParameter() || right->isTypeParameter()) {
            // T33.
            const auto& parameter = left->isTypeParameter() ? *left : *right;
            const bool equality = *op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual;
            const bool order = *op == OpBinaryOperatorType::Less || *op == OpBinaryOperatorType::LessEqual ||
                               *op == OpBinaryOperatorType::Greater || *op == OpBinaryOperatorType::GreaterEqual;
            if (left->isTypeParameter() && right->isTypeParameter() && *left != *right) {
                diagnostic.notes.push_back(quoted(*left) + " and " + quoted(*right) +
                                           " are different type parameters: they can be given different types");
            }
            else if (*left != *right) {
                diagnostic.notes.push_back(quoted(parameter) + " is a type parameter: its values can be of any type");
            }
            else if (equality || order) {
                diagnostic.notes.push_back(quoted(parameter) + " is a type parameter: its values can be of any type");
                diagnostic.help.push_back(std::string("declare it `") + parameter.className() +
                                          (order ? " : ordered" : " : equatable") + "` to compare its values");
            }
            else if (isNumericOperator(*op)) {
                // T33b.
                diagnostic.notes.push_back(quoted(parameter) + " is a type parameter: its values can be of any type");
                diagnostic.help.push_back("declare it `" + parameter.className() +
                                          " : numeric` (`int` or `real`) for the arithmetic operators");
                // T34d.
                diagnostic.help.push_back("or `" + parameter.className() + " : " +
                                          typeConstraintName(operatorConstraint(*op)) + "` for `" + toString(*op) +
                                          "` alone, also with the classes that implement it");
            }
            else {
                diagnostic.notes.push_back(quoted(parameter) +
                                           " is a type parameter: its values can be of any type, so only `==` and "
                                           "`!=` (`equatable`), the comparisons (`ordered`) and the arithmetic "
                                           "(`numeric`) apply to them");
            }
        }
        else if (left->isClass() && right->isClass() && (isAssignable(*left, *right) || isAssignable(*right, *left))) {
            // T34c.
            diagnostic.notes.push_back("the instances of a class are ordered when the class is declared `ordered`");
            diagnostic.help.push_back(
                "declare the class `#[derive(ordered)]` (field by field), or write `compare` "
                "and `#[implements(ordered)]`");
        }
        else if (left->isUnion() || right->isUnion()) {
            const auto& unionType = left->isUnion() ? *left : *right;
            diagnostic.notes.push_back("a value of " + quoted(unionType) +
                                       " can be any of its types: narrow it first, `if (x is T) { ... }`");
        }
        else if (left->isSum() || right->isSum()) {
            // T64.
            const bool equality = *op == OpBinaryOperatorType::EqualEqual || *op == OpBinaryOperatorType::BangEqual;

            if (left->isSum() && right->isSum() && left->classId() != right->classId()) {
                diagnostic.notes.push_back("the values of different enums cannot be compared");
            }
            else if (equality && left->isSum() && right->isSum()) {
                diagnostic.notes.push_back("the values of " + quoted(left->sumOfVariant()) +
                                           " are compared field by field, and some of its fields cannot be compared");
            }
            else if (left->isSum() && right->isSum()) {
                diagnostic.notes.push_back("the values of an enum with data are compared only with `==` and `!=`");
            }
        }
        else if (left->isEnum() && right->isEnum() && *left != *right) {
            diagnostic.notes.push_back("the values of different enums cannot be compared");
        }
        else if (left->isEnum() || right->isEnum()) {
            diagnostic.notes.push_back(
                "the values of an enum are compared with the values of the same enum (`==`, "
                "`!=`, `<`, `<=`, `>`, `>=`); `toInt()` gives the int, `$\"{x}\"` the name");
        }
        else if (left->kind() != right->kind() && hasValues(*left) && hasValues(*right)) {
            diagnostic.notes.push_back("there are no implicit conversions between " + quoted(*left) + " and " +
                                       quoted(*right));
            // T58.
            const auto numeric = [](const Type& t) {
                return t.kind() == VariableType::Int || t.kind() == VariableType::Real;
            };

            if (numeric(*left) && numeric(*right)) {
                // T90: a literal operand is not converted (as in Rust): it is written as a real.
                const auto& integer = left->kind() == VariableType::Int ? *expr.leftExpr() : *expr.rightExpr();
                const auto* literal = intLiteral(integer);
                diagnostic.help.push_back(
                    literal ? "write the literal as a real: " + quoted(literalAsReal(*literal))
                            : "convert the int, `x.toReal()`, or the real, `x.round()` or `x.trunc()`");
                // T41: the token of `x += y` has the span of the whole operator; its target cannot be converted.
                const auto type = expr.operatorToken()->type();
                const bool arithmetic = type == Token::TokenType::PLUS || type == Token::TokenType::MINUS ||
                                        type == Token::TokenType::STAR || type == Token::TokenType::SLASH ||
                                        type == Token::TokenType::PERCENT;
                const bool compound = arithmetic && expr.operatorToken()->span().length() > 1;

                // T66: the literal alone, without the parentheses and the sign around it.
                if (literal) {
                    diagnostic.fixes.push_back(Fix::replace("write " + quoted(literalAsReal(*literal)),
                                                            literal->span(),
                                                            literalAsWritten(*literal),
                                                            literalAsReal(*literal),
                                                            Fix::Safety::Safe));
                }
                else if (!compound || &integer != expr.leftExpr().get()) {
                    diagnostic.fixes.push_back(semantic::callOn(integer, "toReal", Fix::Safety::Maybe));
                }
            }
        }

        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    std::optional<Variant> constant;

    if (expr.leftExpr()->constantValue().has_value() && expr.rightExpr()->constantValue().has_value()) {
        GarbageObjectsListType objects;
        Constant result = createConstant();
        RawString error;
        constantoperation::binaryOperator(result,
                                          expr.leftExpr()->constantValue()->toConstant(objects),
                                          expr.rightExpr()->constantValue()->toConstant(objects),
                                          *op,
                                          objects,
                                          error);
        constant = fold(expr, error, result);
    }

    expr.setAnalysis(numericResult ? *numericResult : Type(*resultKind), std::move(constant));
}

ExpressionAnalyzer::OperatorChoice ExpressionAnalyzer::chooseOperatorMethod(const Type& receiver,
                                                                            const std::string& name,
                                                                            TypeConstraint constraint,
                                                                            bool right,
                                                                            const std::optional<Type>& operand) const
{
    OperatorChoice choice;

    if (!receiver.isClass() || !m_classes) {
        return choice;
    }

    const auto it = m_classes->find(receiver.classId());
    const auto* declared = receiver.classConstraints();

    if (it == m_classes->end() || !declared || !declared->operators.contains(constraint)) {
        return choice;
    }

    choice.implemented = true;
    const auto& klass = it->second;

    // The candidates: their operand (none for `negate`), what they give, how to call them.
    struct Candidate
    {
        std::optional<Type> operand;
        Type result;
        MemberAccess access;
    };
    std::vector<Candidate> candidates;

    if (klass.host) {
        if (const auto* method = klass.host->findMethod(name)) {
            // T78b: with the type arguments of the operand.
            const auto view = receiver.asClass(method->ofClass->qualifiedName());
            const auto type = view ? method->type.substituted(view->typeBindings()) : method->type;
            const auto& parameters = type.parameters();
            MemberAccess access;
            access.kind = MemberAccess::Kind::NativeMethod;
            access.native = method;
            candidates.push_back(
                {parameters.size() == 2 ? std::optional(parameters[1]) : std::nullopt, type.returnType(), access});
            if (parameters.size() > 2) {
                candidates.pop_back();
            }
        }
    }
    else {
        for (const auto slot : klass.overloadSlots(name)) {
            const auto& entry = klass.vtable[slot];
            const auto* declaration = entry.declaration;

            if (!declaration || !declaration->parameters() || declaration->parameters()->size() > 2 ||
                !declaration->typeParameters().empty() || declaration->returnType().isUnresolved()) {
                continue;
            }

            MemberAccess access;
            access.kind = MemberAccess::Kind::Method;
            access.method = entry.implementation ? entry.implementation : entry.declaration;
            access.methodIndex = static_cast<ikisize_t>(slot);
            access.isVirtual = true;
            std::optional<Type> parameter;

            if (declaration->parameters()->size() == 2) {
                parameter = (*declaration->parameters())[1].second;

                if (parameter->isUnresolved()) {
                    continue;
                }
            }

            // T35: the types of a generic class, as the operand gives them (`Vec<T>` of a `Vec<int>`).
            auto result = declaration->returnType();

            if (const auto view = receiver.asClass(declaration->methodOf())) {
                const auto bindings = view->typeBindings();

                if (parameter) {
                    parameter = parameter->substituted(bindings);
                }

                result = result.substituted(bindings);
            }

            candidates.push_back({parameter, result, access});
        }
    }

    std::vector<const Candidate*> fitting;

    for (const auto& candidate : candidates) {
        if (candidate.operand.has_value() != operand.has_value()) {
            continue;
        }

        if (candidate.operand) {
            choice.operands.push_back(*candidate.operand);
        }

        if (!operand || isAssignable(*candidate.operand, *operand)) {
            fitting.push_back(&candidate);
        }
    }

    const Candidate* chosen = nullptr;

    for (const auto* candidate : fitting) {
        if (!operand || *candidate->operand == *operand) {
            chosen = candidate;
            break;
        }
    }

    if (!chosen) {
        // The most specific: its operand is taken by every other one.
        for (const auto* candidate : fitting) {
            if (std::all_of(fitting.begin(), fitting.end(), [&](const Candidate* other) {
                    return isAssignable(*other->operand, *candidate->operand);
                })) {
                chosen = candidate;
                break;
            }
        }

        choice.ambiguous = !chosen && fitting.size() > 1;
    }

    if (chosen) {
        choice.method = std::make_shared<const OperatorMethod>(OperatorMethod{chosen->access, right});
        choice.result = chosen->result;
    }

    return choice;
}

void ExpressionAnalyzer::checkOperatorMethod(const BinaryExpr& expr,
                                             OpBinaryOperatorType op,
                                             const Type& left,
                                             const Type& right)
{
    const auto constraint = operatorConstraint(op);
    const auto* contract = operatorContract(typeConstraintName(constraint));
    // `a + b` is `a.add(b)`; else, with an instance on the right, `b.addRight(a)`.
    OperatorChoice leftChoice;
    OperatorChoice rightChoice;

    if (left.isClass()) {
        leftChoice = chooseOperatorMethod(left, contract->name, constraint, false, right);
    }

    if (!leftChoice.method && !leftChoice.ambiguous && right.isClass()) {
        rightChoice = chooseOperatorMethod(right, contract->rightMethod, constraint, true, left);
    }

    const auto& choice = leftChoice.method || leftChoice.ambiguous ? leftChoice : rightChoice;

    if (choice.method) {
        expr.setOperatorMethod(choice.method);
        expr.setAnalysis(choice.result, std::nullopt);
        return;
    }

    const std::string symbol = toString(op);
    auto diagnostic = Diagnostic::error("E0302", binaryOperatorMessage(op, left, right));
    diagnostic.primary = Label::at(expr.operatorToken()->span());
    diagnostic.secondary.push_back(semantic::labelOn(*expr.leftExpr(), nullptr, left.toString()));
    diagnostic.secondary.push_back(semantic::labelOn(*expr.rightExpr(), nullptr, right.toString()));
    const auto takes = [](const std::vector<Type>& operands) {
        std::string text;

        for (std::size_t i = 0; i < operands.size(); ++i) {
            text += (i == 0 ? "" : i + 1 == operands.size() ? " and " : ", ") + quoted(operands[i]);
        }

        return text;
    };

    if (choice.ambiguous) {
        diagnostic.notes.push_back("several overloads of `" +
                                   std::string(&choice == &leftChoice ? contract->name : contract->rightMethod) +
                                   "` take " + quoted(&choice == &leftChoice ? right : left) +
                                   ", none more specific: they take " + takes(choice.operands));
    }
    else if (leftChoice.implemented || rightChoice.implemented) {
        const auto describe = [&](const OperatorChoice& choice, const Type& klass, const char* method, bool onRight) {
            const std::string side = onRight ? "right" : "left";

            if (choice.operands.empty()) {
                return std::string("an operand on the ") + (onRight ? "right" : "left") + " of " + quoted(klass) +
                       " needs its method `" + method + "`, which it does not have";
            }

            return quoted(klass) + " takes `" + symbol + "` with " + takes(choice.operands) + " on its " + side +
                   " (`" + method + "`)";
        };

        if (leftChoice.implemented) {
            diagnostic.notes.push_back(describe(leftChoice, left, contract->name, true));
        }

        if (rightChoice.implemented) {
            diagnostic.notes.push_back(describe(rightChoice, right, contract->rightMethod, false));
        }
    }
    else {
        const auto& klass = left.isClass() ? left : right;
        diagnostic.notes.push_back("the instances of a class take `" + symbol + "` when the class implements `" +
                                   contract->name + "`: `a " + symbol + " b` calls `a." + contract->name + "(b)`, `x " +
                                   symbol + " a` calls `a." + contract->rightMethod + "(x)`");
        diagnostic.help.push_back("write the method and `#[implements(" + std::string(contract->name) +
                                  ")]` in the class " + quoted(klass));
    }

    report(std::move(diagnostic));
    expr.setErrorType();
}

void ExpressionAnalyzer::checkIdentity(const BinaryExpr& expr, const Type& left, const Type& right)
{
    // The members that are objects, and whether the type has `none`.
    const auto objects = [](const Type& type, bool& none) {
        std::vector<Type> result;

        for (const auto& member : type.members()) {
            if (member.isClass() || member.isContainer()) {
                result.push_back(member);
            }
            else if (member.kind() == VariableType::None) {
                none = true;
            }
        }

        return result;
    };
    bool leftNone = false;
    bool rightNone = false;
    const auto leftObjects = objects(left, leftNone);
    const auto rightObjects = objects(right, rightNone);
    const auto onlyObjects = [](const Type& type, const std::vector<Type>& found, bool none) {
        return !found.empty() && found.size() + (none ? 1 : 0) == type.members().size();
    };
    bool related = (leftNone && rightNone && (!leftObjects.empty() || !rightObjects.empty()));

    for (const auto& l : leftObjects) {
        for (const auto& r : rightObjects) {
            related = related || l == r || (l.isClass() && r.isClass() && (isAssignable(l, r) || isAssignable(r, l)));
        }
    }

    // `none` alone with an optional object (`p === none`).
    const bool leftIsNone = left.kind() == VariableType::None;
    const bool rightIsNone = right.kind() == VariableType::None;
    const bool valid =
        (onlyObjects(left, leftObjects, leftNone) && onlyObjects(right, rightObjects, rightNone) && related) ||
        (leftIsNone && onlyObjects(right, rightObjects, rightNone) && rightNone) ||
        (rightIsNone && onlyObjects(left, leftObjects, leftNone) && leftNone);
    if (!valid) {
        const auto op = std::string(toString(*Token::opBinaryFromTokenType(expr.operatorToken()->type())));
        auto diagnostic = Diagnostic::error(
            "E0302", "cannot compare " + quoted(left) + " with " + quoted(right) + " using `" + op + "`");
        diagnostic.primary = Label::at(expr.operatorToken()->span());
        diagnostic.secondary.push_back(semantic::labelOn(*expr.leftExpr(), nullptr, left.toString()));
        diagnostic.secondary.push_back(semantic::labelOn(*expr.rightExpr(), nullptr, right.toString()));

        if ((leftIsNone && onlyObjects(right, rightObjects, rightNone)) ||
            (rightIsNone && onlyObjects(left, leftObjects, leftNone))) {
            diagnostic.notes.push_back("a value of " + quoted(leftIsNone ? right : left) + " is never `none`");
        }
        else if (!onlyObjects(left, leftObjects, leftNone) || !onlyObjects(right, rightObjects, rightNone)) {
            diagnostic.notes.push_back("`" + op +
                                       "` tells whether two values are the same object: instances of classes, lists "
                                       "and maps (or `none`)");
            const std::string equality = op == "===" ? "==" : "!=";
            diagnostic.help.push_back("compare the values with " + quoted(equality));

            // T84: the habit of JavaScript.
            if (leftObjects.empty() && rightObjects.empty()) {
                diagnostic.fixes.push_back(Fix::replace(
                    "change to " + quoted(equality), expr.operatorToken()->span(), op, equality, Fix::Safety::Safe));
            }
        }
        else {
            diagnostic.notes.push_back("a value of " + quoted(left) + " is never the same object as a value of " +
                                       quoted(right));
        }

        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    expr.setAnalysis(Type(VariableType::Bool), std::nullopt);
}

void ExpressionAnalyzer::checkCoalesce(const LogicalExpr& expr, const std::optional<Type>& expected)
{
    // T57: the left value when it is not none, else the right one: the type of both, without the none of the left.
    const auto& left = expr.leftExpr()->analyzedType();
    const auto& right = expr.rightExpr()->analyzedType();

    if (!left || !right) {
        expr.setErrorType();
        return;
    }

    std::vector<Type> rest;
    bool canBeNone = false;

    for (const auto& member : left->members()) {
        if (member.kind() == VariableType::None) {
            canBeNone = true;
        }
        else {
            rest.push_back(member);
        }
    }

    if (!canBeNone) {
        auto diagnostic =
            Diagnostic::error("E0329", "`??` on a value of type " + quoted(*left) + ", which is never `none`");
        diagnostic.primary = Label::at(expr.operatorToken()->span(), "the alternative is never used");
        diagnostic.secondary.push_back(
            semantic::labelOn(*expr.leftExpr(), nullptr, "this is of type " + quoted(*left)));
        diagnostic.help.push_back("remove the `??` and its alternative");
        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    const auto& leftValue = expr.leftExpr()->constantValue();
    std::optional<Variant> constant;

    if (leftValue) {
        constant = leftValue->variableType() == VariableType::None ? expr.rightExpr()->constantValue() : leftValue;
    }

    // T32b: the value of an enum is folded only as a value of its enum.
    const auto foldable = [&](const Type& type) {
        const auto& chosen = leftValue && leftValue->variableType() == VariableType::None ? right : left;
        return foldsAs(*chosen, type);
    };

    if (rest.empty()) {
        // Always none: the right value.
        expr.setAnalysis(*right, std::move(constant));
        return;
    }

    const auto value = Type::unionOf(rest);
    const auto type = commonType({value, *right}, expected);

    if (!type) {
        auto diagnostic = Diagnostic::error(
            "E0330", "the values of `??` have different types: " + quoted(value) + " and " + quoted(*right));
        diagnostic.primary = semantic::labelOn(*expr.rightExpr(), nullptr, "this is of type " + quoted(*right));
        diagnostic.secondary.push_back(semantic::labelOn(
            *expr.leftExpr(), nullptr, "this is of type " + quoted(*left) + ", " + quoted(value) + " when not `none`"));
        diagnostic.notes.push_back(
            "the type of `a ?? b` is the type of both values, or the one that contains the other");
        diagnostic.help.push_back("if both are meant, declare the type: `const x : " +
                                  Type::unionOf({value, *right}).toString() + " = a ?? b;`");
        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    // T32b.
    converted(*expr.rightExpr(), *type);
    converted(*expr.leftExpr(), Type::unionOf({*type, Type(VariableType::None)}));
    expr.setAnalysis(*type, foldable(*type) ? std::move(constant) : std::nullopt);
}

void ExpressionAnalyzer::checkLogicalOperand(const LogicalExpr& expr, const Expr& operand, const UnicodeString& side)
{
    // Both operands must be bool (no truthiness). An operand with an error was already reported.
    const auto& type = operand.analyzedType();

    if (type && type->kind() != VariableType::Bool) {
        const std::string opName = expr.operatorToken()->type() == Token::TokenType::AND ? "`and`" : "`or`";
        std::string sideName;
        side.toUTF8String(sideName);
        auto diagnostic = Diagnostic::error(
            "E0302", "the " + sideName + " operand of " + opName + " must be of type `bool`, found " + quoted(*type));
        diagnostic.primary =
            semantic::labelOn(operand, expr.operatorToken(), "expected `bool`, found " + quoted(*type));
        diagnostic.secondary.push_back(Label::at(expr.operatorToken()->span(), opName + " takes `bool` operands"));
        semantic::addTruthinessHelp(diagnostic, *type);
        report(std::move(diagnostic));
    }
}

void ExpressionAnalyzer::checkLogical(const LogicalExpr& expr)
{
    const bool isAnd = expr.operatorToken()->type() == Token::TokenType::AND;

    // Folded only when both operands are constants: an operand with side effects (e.g. a call) is never a
    // constant, so the short-circuit semantics are preserved by the code the compiler emits. The result is
    // `bool` even when an operand is wrong, so that the enclosing expression is still checked.
    const auto isBool = [](const Expr& operand) {
        return operand.analyzedType() && operand.analyzedType()->kind() == VariableType::Bool;
    };

    std::optional<Variant> constant;
    const auto& left = expr.leftExpr()->constantValue();
    const auto& right = expr.rightExpr()->constantValue();

    if (left.has_value() && right.has_value() && isBool(*expr.leftExpr()) && isBool(*expr.rightExpr())) {
        constant =
            Variant(isAnd ? (left->toIkiBool() && right->toIkiBool()) : (left->toIkiBool() || right->toIkiBool()));
    }

    expr.setAnalysis(Type(VariableType::Bool), std::move(constant));
}

Variant ExpressionAnalyzer::visit(const UnaryExpr& expr)
{
    // T90: `-100` is a literal as `100` is.
    const auto& right = analyze(*expr.rightExpr(), intLiteral(expr) ? m_expected : std::nullopt);

    if (!right) {
        expr.setErrorType();
        return {};
    }

    const auto op = Token::opUnaryFromTokenType(expr.operatorToken()->type());

    if (!op.has_value()) {
        throw InternalCompilerError("type checking", "invalid unary operator", expr.operatorToken());
    }

    expr.setOperatorMethod(nullptr);

    // T34d: `-v` is `v.negate()`.
    if (*op == OpUnaryOperatorType::Minus && right->isClass()) {
        const auto choice = chooseOperatorMethod(*right, "negate", TypeConstraint::Negate, false, std::nullopt);

        if (choice.method) {
            expr.setOperatorMethod(choice.method);
            expr.setAnalysis(choice.result, std::nullopt);
            return {};
        }

        auto diagnostic = Diagnostic::error("E0302", "cannot apply unary operator `-` to type " + quoted(*right));
        diagnostic.primary = Label::at(expr.operatorToken()->span());
        diagnostic.secondary.push_back(semantic::labelOn(*expr.rightExpr(), nullptr, right->toString()));
        diagnostic.notes.push_back("`-v` calls `v.negate()` when the class of `v` implements `negate`");
        diagnostic.help.push_back("write `fun negate() : " + right->className() +
                                  " { ... }` and `#[implements(negate)]` in the class");
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    auto resultKind = unaryResultType(*op, right->kind());
    // T33b: `-x` for a `T : numeric` (T34d: or `T : negate`).
    const bool numeric = right->isTypeParameter() &&
                         (satisfies(*right, TypeConstraint::Numeric) ||
                          (*op == OpUnaryOperatorType::Minus && satisfies(*right, TypeConstraint::Negate))) &&
                         unaryResultType(*op, VariableType::Int) == VariableType::Int &&
                         unaryResultType(*op, VariableType::Real) == VariableType::Real;
    if (numeric) {
        resultKind = VariableType::TypeParameter;
    }

    if (!resultKind.has_value()) {
        auto diagnostic = Diagnostic::error(
            "E0302",
            "cannot apply unary operator " + quoted(std::string(toString(*op))) + " to type " + quoted(*right));
        diagnostic.primary = Label::at(expr.operatorToken()->span());
        diagnostic.secondary.push_back(semantic::labelOn(*expr.rightExpr(), nullptr, right->toString()));
        if (*op == OpUnaryOperatorType::Bang) {
            semantic::addTruthinessHelp(diagnostic, *right);
        }
        else if (right->isTypeParameter() && unaryResultType(*op, VariableType::Int) == VariableType::Int &&
                 unaryResultType(*op, VariableType::Real) == VariableType::Real) {
            diagnostic.help.push_back(
                "declare it `" + right->className() + " : numeric` (`int` or `real`)" +
                (*op == OpUnaryOperatorType::Minus ? ", or `" + right->className() + " : negate`" : std::string()));
        }
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    std::optional<Variant> constant;

    if (expr.rightExpr()->constantValue().has_value()) {
        GarbageObjectsListType objects;
        Constant result = createConstant();
        RawString error;
        constantoperation::unaryOperator(
            result, expr.rightExpr()->constantValue()->toConstant(objects), *op, objects, error);
        constant = fold(expr, error, result);
    }

    expr.setAnalysis(numeric ? *right : Type(*resultKind), std::move(constant));
    return {};
}
