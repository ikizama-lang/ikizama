// ExpressionAnalyzer: the containers, the tuples with their destructuring, and the interpolated strings.
#include <ikizama/core/compiler/expressionanalyzer.h>
#include "analysissupport.h"

#include <ikizama/core/common/formatting.h>
#include <ikizama/core/compiler/diagnostics.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

namespace {

// T62, T90: the type of the tuple that a pattern of variables takes, when the types of all of them are known.
std::optional<Type> targetType(const Pattern& pattern, const std::function<std::optional<Type>(const Pattern&)>& typeOf)
{
    if (!pattern.isTuple()) {
        return typeOf(pattern);
    }

    std::vector<Type> elements;

    for (const auto& element : pattern.elements) {
        auto type = targetType(element, typeOf);

        if (!type) {
            return std::nullopt;
        }

        elements.push_back(std::move(*type));
    }

    return Type::tuple(std::move(elements));
}

} // namespace

bool ExpressionAnalyzer::checkKeyType(const Type& key, const Expr& where, const char* what)
{
    // T35: also a type parameter declared `key`.
    if (satisfies(key, TypeConstraint::Key)) {
        return true;
    }

    auto diagnostic = Diagnostic::error("E0311", std::string("the ") + what + " cannot be of type " + quoted(key));
    diagnostic.primary = semantic::labelOn(where, nullptr, "of type " + quoted(key));
    diagnostic.notes.push_back(std::string("the ") + what +
                               " are `int`, `string`, `bool`, an enum, a tuple of them or a class declared `key`");
    if (key.isClass()) {
        diagnostic.help.push_back("declare the class `#[derive(key)]` (its fields `const`) or `#[implements(key)]`");
    }

    report(std::move(diagnostic));
    return false;
}

bool ExpressionAnalyzer::checkElementConstraint(const Type& container,
                                                const Type& element,
                                                const Token& member,
                                                TypeConstraint constraint)
{
    // T44e: `min()`, `sort()`, `join(...)`, `counts()` need elements that are `ordered`, `printable`, `key`.
    if (satisfies(element, constraint)) {
        return true;
    }

    const auto name = member.lexeme().toString();
    const auto constraintText = typeConstraintName(constraint);
    const bool keys = container.kind() == VariableType::Map;
    auto diagnostic = Diagnostic::error("E0324",
                                        quoted(name) + " needs " + (keys ? "keys" : "elements") + " that are `" +
                                            constraintText + "`: " + quoted(element) + " is not");
    diagnostic.primary = Label::at(member.span(), "of " + quoted(container));
    diagnostic.notes.push_back(constraintMeaning(constraint));

    if (constraint == TypeConstraint::Ordered && (name == "sort" || name == "sorted")) {
        diagnostic.help.push_back("give the order: `" + name +
                                  "((a, b) => ...)`, a negative number when `a` goes first, or `" + name +
                                  "By((x) => key)`");
    }

    if (element.isClass()) {
        diagnostic.help.push_back(std::string("declare the class `#[derive(") + constraintText +
                                  ")]` or `#[implements(" + constraintText + ")]`");
    }

    report(std::move(diagnostic));
    return false;
}

std::pair<MemberAccess, std::optional<Type>> ExpressionAnalyzer::containerMember(const Type& container,
                                                                                 const Token& member)
{
    using Op = ContainerOperation;
    const auto name = member.lexeme().toString();
    const auto methods = containerMethods(container);

    for (const auto& method : methods) {
        if (name != method.name) {
            continue;
        }

        // The elements are compared like `==`: functions cannot be (T35: nor any element that is not equatable).
        if ((method.operation == Op::Contains || method.operation == Op::IndexOf ||
             method.operation == Op::LastIndexOf || method.operation == Op::Remove) &&
            (container.kind() == VariableType::List || container.kind() == VariableType::Deque) &&
            !satisfies(container.element(), TypeConstraint::Equatable)) {
            auto diagnostic = Diagnostic::error("E0302", "cannot compare the elements of " + quoted(container));
            diagnostic.primary = Label::at(member.span(), "needs `==` on the elements");
            diagnostic.notes.push_back("functions cannot be compared");
            report(std::move(diagnostic));
            return {MemberAccess{}, std::nullopt};
        }

        // T44e: the methods that compare, add, print or count the elements.
        using C = CollectionMethod;
        const auto& element = container.kind() == VariableType::Map ? container.key() : container.element();
        const bool sums = element.kind() == VariableType::Int || element.kind() == VariableType::Real;

        if ((method.operation == Op::Min || method.operation == Op::Max || method.collection == C::SortedKeys ||
             method.operation == Op::BinarySearch || method.operation == Op::InsertionIndex) &&
            !checkElementConstraint(container, element, member, TypeConstraint::Ordered)) {
            return {MemberAccess{}, std::nullopt};
        }

        if ((method.operation == Op::Join &&
             !checkElementConstraint(container, element, member, TypeConstraint::Printable)) ||
            ((method.operation == Op::Counts || method.collection == C::Distinct || method.collection == C::ToSet) &&
             !checkElementConstraint(container, element, member, TypeConstraint::Key))) {
            return {MemberAccess{}, std::nullopt};
        }

        // T82: the first element of the pairs is a key.
        if (method.operation == Op::ToMap &&
            !checkElementConstraint(container, element.elements()[0], member, TypeConstraint::Key)) {
            return {MemberAccess{}, std::nullopt};
        }

        if ((method.collection == C::Sum || method.operation == Op::Average) && !sums) {
            auto diagnostic = Diagnostic::error("E0324",
                                                quoted(name) + " adds numbers: the elements of " + quoted(container) +
                                                    " are of type " + quoted(element));
            diagnostic.primary = Label::at(member.span(), "needs elements of type `int` or `real`");
            diagnostic.help.push_back(
                method.collection == C::Sum
                    ? "add other values with `reduce`: `values.reduce(initial, (total, x) => ...)`"
                    : "compute the numbers first: `values.map((x) => ...).average()`");
            report(std::move(diagnostic));
            return {MemberAccess{}, std::nullopt};
        }

        MemberAccess access;
        access.kind = MemberAccess::Kind::Container;
        access.operation = method.operation;
        access.collection = method.collection;
        return {access, method.type};
    }

    // T82: the methods that only some lists have.
    if (container.kind() == VariableType::List && (name == "flatten" || name == "toMap")) {
        const bool flatten = name == "flatten";
        auto diagnostic = Diagnostic::error("E0324",
                                            quoted(name) + " needs elements that are " +
                                                (flatten ? "lists" : "pairs, a key and its value") + ": " +
                                                quoted(container.element()) + " is not");
        diagnostic.primary = Label::at(member.span(), "of " + quoted(container));

        if (!flatten) {
            diagnostic.help.push_back("make the pairs first: `values.map((x) => (key, value)).toMap()`");
        }

        report(std::move(diagnostic));
        return {MemberAccess{}, std::nullopt};
    }

    std::vector<std::string> names;

    for (const auto& method : methods) {
        names.push_back(method.name);
    }

    auto diagnostic = Diagnostic::error("E0216", "the type " + quoted(container) + " has no method " + quoted(name));
    diagnostic.primary = Label::at(member.span(), "not a method of " + quoted(container));

    suggestMethod(diagnostic, name, names, member.span());

    report(std::move(diagnostic));
    return {MemberAccess{}, std::nullopt};
}

Variant ExpressionAnalyzer::visit(const TupleExpr& expr)
{
    // T62: the expected tuple with as many elements gives the expected type of each one.
    const auto expected = std::exchange(m_expected, std::nullopt);
    std::optional<Type> expectedTuple;

    if (expected) {
        for (const auto& member : expected->members()) {
            if (member.isTuple() && member.elements().size() == expr.elements().size()) {
                expectedTuple = expectedTuple ? std::nullopt : std::optional(member);
            }
        }
    }

    std::vector<Type> elements;
    bool failed = false;

    for (std::size_t i = 0; i < expr.elements().size(); ++i) {
        const auto& type =
            analyze(*expr.elements()[i], expectedTuple ? std::optional(expectedTuple->elements()[i]) : std::nullopt);
        if (!type) {
            failed = true;
        }
        else {
            elements.push_back(*type);
        }
    }

    if (failed) {
        expr.setErrorType();
        return {};
    }

    expr.setAnalysis(Type::tuple(std::move(elements)), std::nullopt);
    return {};
}

Variant ExpressionAnalyzer::visit(const DestructureExpr& expr)
{
    // T62: `(a, b) = value`: every name is a variable that takes its element.
    const auto expected = targetType(expr.target(), [&](const Pattern& leaf) -> std::optional<Type> {
        const auto resolution = resolve(leaf.name, m_env, m_context, false);
        return resolution.kind == Resolution::Kind::NotFound ? std::nullopt : resolution.symbol->type;
    });
    const auto& valueType = analyze(*expr.value(), expected);
    bool failed = !valueType;
    matchPattern(
        expr.target(),
        valueType,
        expr.value()->span(),
        m_diagnostics,
        [&](const Pattern& leaf, const std::vector<std::size_t>&, const std::optional<Type>& elementType) {
            const auto resolution = resolveValue(leaf.name, "variable", &expr);

            if (resolution.kind == Resolution::Kind::NotFound) {
                failed = true;
                return;
            }

            record(*leaf.name, resolution, SemanticRecorder::Role::Write);
            const auto name = quoted(nameOf(leaf.name));

            if (!resolution.symbol->isMutable || resolution.symbol->kind == Symbol::Kind::Constant) {
                const bool constant = resolution.symbol->kind == Symbol::Kind::Constant;
                auto diagnostic =
                    Diagnostic::error(constant ? "E0206" : "E0202",
                                      std::string("cannot assign to ") + (constant ? "constant " : "function ") + name);
                diagnostic.primary = Label::at(
                    leaf.name->span(), constant ? "cannot assign to a constant" : "cannot assign to a function");
                diagnostic.secondary.push_back(Label::at(
                    resolution.symbol->declToken->span(),
                    name + (constant ? " is declared as a constant here" : " is declared as a function here")));
                report(std::move(diagnostic));
                failed = true;
                return;
            }

            resolution.declaration->reassigned = true;

            if (m_narrowings) {
                for (auto& frame : *m_narrowings) {
                    frame.erase(resolution.declaration);
                }
            }

            const auto& variableType = resolution.symbol->type;

            if (variableType && elementType && !isAssignable(*variableType, *elementType)) {
                auto diagnostic =
                    semantic::mismatchedTypes("E0300", Label::at(leaf.name->span()), *variableType, *elementType);
                diagnostic.notes.push_back("the element of " + name + " in " + quoted(*valueType));
                semantic::addDeclaredType(diagnostic, *resolution.symbol);
                report(std::move(diagnostic));
                failed = true;
            }

            if (!elementType) {
                failed = true;
            }
        });
    if (failed || !valueType) {
        expr.setErrorType();
        return {};
    }

    // The value of the expression is the tuple (never a constant: the assignment must run).
    expr.setAnalysis(*valueType, std::nullopt);
    return {};
}

Variant ExpressionAnalyzer::visit(const ListExpr& expr)
{
    const auto expected = std::exchange(m_expected, std::nullopt);
    std::optional<Type> element;
    // T32: also the list of a union (at most one). T35: or a deque, or a heap, made from the list where one is expected.
    auto kind = VariableType::List;

    for (const auto candidate : {VariableType::List, VariableType::Deque, VariableType::Heap}) {
        if (const auto sequence = expectedMember(expected, candidate)) {
            element = sequence->element();
            kind = candidate;
            break;
        }
    }

    const char* what = kind == VariableType::List ? "list" : kind == VariableType::Deque ? "deque" : "heap";
    const bool fromExpected = element.has_value();
    bool failed = false;

    for (const auto& item : expr.elements()) {
        const auto& type = analyze(*item, element);

        if (!type) {
            failed = true;
        }
        else if (!element) {
            element = type;
        }
        else if (!isAssignable(*element, *type)) {
            auto diagnostic =
                semantic::mismatchedTypes("E0300", semantic::labelOn(*item, expr.bracket()), *element, *type);
            diagnostic.notes.push_back(std::string("the elements of a ") + what + " have one type");
            report(std::move(diagnostic));
            failed = true;
        }
    }

    if (!element) {
        if (!failed) {
            auto diagnostic = Diagnostic::error("E0310", "the type of an empty list is not known");
            diagnostic.primary = semantic::labelOn(expr, expr.bracket(), "the type of the elements is not known");
            diagnostic.help.push_back("declare it where the list goes: `var items : list<int> = [];`");
            report(std::move(diagnostic));
        }

        expr.setErrorType();
        return {};
    }

    // T35: the elements of a heap are ordered (the expected type was checked where it is written).
    if (!failed && !fromExpected && kind == VariableType::Heap && !satisfies(*element, TypeConstraint::Ordered)) {
        auto diagnostic = Diagnostic::error("E0349", "the elements of a heap cannot be of type " + quoted(*element));
        diagnostic.primary = semantic::labelOn(expr, expr.bracket(), "of type " + quoted(*element));
        diagnostic.notes.push_back("a heap gives its smallest element first: its elements are `ordered`");
        report(std::move(diagnostic));
        failed = true;
    }

    if (failed) {
        expr.setErrorType();
        return {};
    }

    // T32b.
    for (const auto& item : expr.elements()) {
        converted(*item, *element);
    }

    expr.setAnalysis(Type::sequence(kind, *element), std::nullopt);
    return {};
}

Variant ExpressionAnalyzer::visit(const MapExpr& expr)
{
    const auto expected = std::exchange(m_expected, std::nullopt);
    std::optional<Type> key;
    std::optional<Type> value;
    const auto expectedSet = expectedMember(expected, VariableType::Set);

    // T35: a set, `{a, b}`, or `{}` where a set (and no map) is expected.
    if (expr.isSet() || (expr.entries().empty() && expectedSet && !expectedMember(expected, VariableType::Map))) {
        std::optional<Type> element = expectedSet ? std::optional(expectedSet->element()) : std::nullopt;
        bool failed = false;

        for (const auto& [k, v] : expr.entries()) {
            const auto& type = analyze(*k, element);

            if (!type) {
                failed = true;
            }
            else if (!element) {
                if (!checkKeyType(*type, *k, "elements of a set")) {
                    failed = true;
                }

                element = type;
            }
            else if (!isAssignable(*element, *type)) {
                auto diagnostic =
                    semantic::mismatchedTypes("E0300", semantic::labelOn(*k, expr.brace()), *element, *type);
                diagnostic.notes.push_back("the elements of a set have one type");
                report(std::move(diagnostic));
                failed = true;
            }
        }

        if (!element || failed) {
            expr.setErrorType();
            return {};
        }

        for (const auto& [k, v] : expr.entries()) {
            converted(*k, *element);
        }

        expr.setAnalysis(Type::set(*element), std::nullopt);
        return {};
    }

    if (const auto map = expectedMember(expected, VariableType::Map)) {
        key = map->key();
        value = map->value();
    }

    bool failed = false;
    const auto check = [&](const Expr& item, std::optional<Type>& slot, const std::optional<Type>& type, bool isKey) {
        if (!type) {
            failed = true;
            return;
        }

        if (!slot) {
            if (isKey && !checkKeyType(*type, item, "keys of a map")) {
                failed = true;
                return;
            }

            slot = type;
            return;
        }

        if (!isAssignable(*slot, *type)) {
            auto diagnostic = semantic::mismatchedTypes("E0300", semantic::labelOn(item, expr.brace()), *slot, *type);
            diagnostic.notes.push_back(isKey ? "the keys of a map have one type" : "the values of a map have one type");
            report(std::move(diagnostic));
            failed = true;
        }
    };

    for (const auto& [k, v] : expr.entries()) {
        // T84: `{x: 1}` with a name that does not exist.
        const auto* mapKey = std::exchange(m_mapKey, k->type() == Expr::Type::VARIABLE ? k.get() : nullptr);
        const auto keyType = analyze(*k, key);
        m_mapKey = mapKey;
        check(*k, key, keyType, true);
        const auto valueType = analyze(*v, value);
        check(*v, value, valueType, false);
    }

    if (!key || !value) {
        if (!failed) {
            auto diagnostic = Diagnostic::error("E0310", "the type of an empty map is not known");
            diagnostic.primary =
                semantic::labelOn(expr, expr.brace(), "the types of the keys and values are not known");
            diagnostic.help.push_back("declare it where the map goes: `var scores : map<string, int> = {};`");
            report(std::move(diagnostic));
        }

        expr.setErrorType();
        return {};
    }

    if (failed) {
        expr.setErrorType();
        return {};
    }

    // T32b.
    for (const auto& [k, v] : expr.entries()) {
        converted(*v, *value);
    }

    expr.setAnalysis(Type::map(*key, *value), std::nullopt);
    return {};
}

Variant ExpressionAnalyzer::visit(const IndexExpr& expr)
{
    if (expr.isCompound()) {
        // T41: `c[i] op= value`: the value is `c[i] op value`, analyzed once (the container and the index with it).
        const auto& valueType = analyze(*expr.value());
        const auto& elementType = chainLeft(*expr.value())->analyzedType();

        if (!elementType || !valueType) {
            expr.setErrorType();
            return {};
        }

        if (const auto& objectType = expr.object()->analyzedType();
            objectType && objectType->kind() == VariableType::Bytes) {
            // T65.
            auto diagnostic = Diagnostic::error("E0202", "cannot assign to a byte of a `bytes` value");
            diagnostic.primary = Label::at(expr.bracket()->span(), "bytes cannot be changed");
            diagnostic.help.push_back("work on a list of the bytes: `b.toList()`");
            report(std::move(diagnostic));
            expr.setErrorType();
            return {};
        }

        if (!isAssignable(*elementType, *valueType)) {
            report(semantic::mismatchedTypes(
                "E0300", semantic::labelOn(*expr.value(), expr.bracket()), *elementType, *valueType));
            expr.setErrorType();
            return {};
        }

        expr.setAnalysis(*elementType, std::nullopt);
        return {};
    }

    const auto& objectType = analyze(*expr.object());

    if (!objectType) {
        analyze(*expr.index());

        if (expr.value()) {
            analyze(*expr.value());
        }

        expr.setErrorType();
        return {};
    }

    // T35: also a deque; not a set nor a heap (no positions).
    const auto kind = objectType->kind();

    if (kind == VariableType::Bytes) {
        // T65: `b[i]`, a byte (an int from 0 to 255); bytes never change.
        bool failed = false;
        const Type intType(VariableType::Int);

        if (const auto& actualIndex = analyze(*expr.index(), intType); actualIndex && *actualIndex != intType) {
            auto diagnostic = semantic::mismatchedTypes(
                "E0300", semantic::labelOn(*expr.index(), expr.bracket()), intType, *actualIndex);
            diagnostic.notes.push_back("bytes are indexed by position, an `int`");
            report(std::move(diagnostic));
            failed = true;
        }

        if (expr.value()) {
            analyze(*expr.value());
            auto diagnostic = Diagnostic::error("E0202", "cannot assign to a byte of a `bytes` value");
            diagnostic.primary = Label::at(expr.bracket()->span(), "bytes cannot be changed");
            diagnostic.help.push_back(
                "make other bytes: `b.slice(0, i) + b\"\\x00\" + b.slice(i + 1)`, or work on a list: `b.toList()`");
            report(std::move(diagnostic));
            failed = true;
        }

        if (failed) {
            expr.setErrorType();
            return {};
        }

        expr.setAnalysis(intType, std::nullopt);
        return {};
    }

    if (kind != VariableType::List && kind != VariableType::Map && kind != VariableType::Deque) {
        auto diagnostic = Diagnostic::error("E0312", "the type " + quoted(*objectType) + " cannot be indexed");
        diagnostic.primary = semantic::labelOn(*expr.object(), expr.bracket(), "of type " + quoted(*objectType));
        diagnostic.notes.push_back("`[...]` reads the elements of a list or a deque, or the values of a map");

        if (kind == VariableType::Set) {
            diagnostic.help.push_back("a set has no positions: test an element with `contains`");
        }
        else if (kind == VariableType::Heap) {
            diagnostic.help.push_back("a heap gives only its smallest element: `peek()`");
        }

        report(std::move(diagnostic));
        analyze(*expr.index());

        if (expr.value()) {
            analyze(*expr.value());
        }

        expr.setErrorType();
        return {};
    }

    const bool isList = objectType->kind() != VariableType::Map;
    const auto indexType = isList ? Type(VariableType::Int) : objectType->key();
    const auto elementType = isList ? objectType->element() : objectType->value();
    bool failed = false;
    const auto& actualIndex = analyze(*expr.index(), indexType);

    if (actualIndex && *actualIndex != indexType) {
        auto diagnostic = semantic::mismatchedTypes(
            "E0300", semantic::labelOn(*expr.index(), expr.bracket()), indexType, *actualIndex);
        diagnostic.notes.push_back(isList ? std::string("a ") + variableTypeToRawString(kind) +
                                                " is indexed by position, an `int`"
                                          : "the keys of this map are of type " + quoted(indexType));
        report(std::move(diagnostic));
        failed = true;
    }

    if (expr.value()) {
        const auto& valueType = analyze(*expr.value(), elementType);

        if (valueType && !isAssignable(elementType, *valueType)) {
            report(semantic::mismatchedTypes(
                "E0300", semantic::labelOn(*expr.value(), expr.bracket()), elementType, *valueType));
            failed = true;
        }
        else {
            converted(*expr.value(), elementType);
        }
    }

    if (failed) {
        expr.setErrorType();
        return {};
    }

    expr.setAnalysis(elementType, std::nullopt);
    return {};
}

Variant ExpressionAnalyzer::visit(const InterpolationExpr& expr)
{
    // T44a: every placeholder is a none, bool, int, real or string, with a format specification valid for its type.
    m_expected.reset();
    bool failed = false;
    bool constant = true;
    RawString folded = expr.texts().front();

    for (std::size_t i = 0; i < expr.placeholders().size(); ++i) {
        const auto& placeholder = expr.placeholders()[i];
        const auto type = analyze(*placeholder.value);

        if (!type) {
            failed = true;
            continue;
        }

        // T31: an enum value is shown by its name (`Color::Red`), a string. T32: a union of values that can be
        // shown, each one checked against the specification.
        // T62: a printable tuple by its text, `(1, a)`; T64: the value of an enum with data, `Shape::Circle(1.5)`.
        // T34c: an instance of a `printable` class by its `toString`.
        // T65: bytes by their literal, `b"GIF\x00"`. T44h: a container of printable values, `[1, 2]`.
        const auto shownAsText = [](const Type& t) {
            return t.isEnum() || t.kind() == VariableType::Bytes ||
                   ((t.isTuple() || t.isSum() || t.isClass() || t.isContainer()) &&
                    satisfies(t, TypeConstraint::Printable));
        };
        auto kind = shownAsText(*type) ? formatting::ValueKind::String : formatting::kindOf(*type);
        std::vector<formatting::ValueKind> unionKinds;

        if (type->isUnion() || type->isTypeParameter()) {
            kind = formatting::ValueKind::None;
            const auto members = type->isUnion() ? type->members() : std::vector<Type>{*type};

            for (const auto& member : members) {
                if (member.isTypeParameter() && member.constraints().contains(TypeConstraint::Numeric)) {
                    // T33b: an int or a real.
                    unionKinds.insert(unionKinds.end(), {formatting::ValueKind::Int, formatting::ValueKind::Real});
                    continue;
                }

                if (member.isTypeParameter() && satisfies(member, TypeConstraint::Printable)) {
                    // T33a: a `T : printable` can be any printable value.
                    unionKinds.insert(unionKinds.end(),
                                      {formatting::ValueKind::None,
                                       formatting::ValueKind::Bool,
                                       formatting::ValueKind::Int,
                                       formatting::ValueKind::Real,
                                       formatting::ValueKind::String});
                    continue;
                }

                // T32b: the value of an enum by its name.
                unionKinds.push_back(shownAsText(member) ? formatting::ValueKind::String : formatting::kindOf(member));

                if (unionKinds.back() == formatting::ValueKind::Other) {
                    kind = formatting::ValueKind::Other;
                }
            }
        }

        if (kind == formatting::ValueKind::Other) {
            auto diagnostic =
                Diagnostic::error("E0316", "a value of type `" + type->toString() + "` cannot be interpolated");
            diagnostic.primary = Label::at(placeholder.value->span(), "of type `" + type->toString() + "`");
            diagnostic.notes.push_back(
                "the placeholders take a `none`, `bool`, `int`, `real`, `string`, `bytes`, an enum, a tuple, a class "
                "declared `printable`, their lists, maps, sets, deques and unions, and a `T : printable`");
            // T44h.
            diagnostic.help.push_back("for any value, to look for a mistake: `debug::inspect(value)`");

            if (type->isClass()) {
                // T34c.
                diagnostic.help.push_back(
                    "declare the class `#[derive(printable)]`, or write `toString` and "
                    "`#[implements(printable)]`");
            }

            if (type->containsTypeParameter()) {
                // T33, T33a.
                diagnostic.help.push_back(
                    "a type parameter can be any type: give it the constraint `printable` (`<T : printable>`), or take "
                    "a function that gives the text, such as `toText : (" +
                    type->toString() + ") -> string`");
            }

            report(std::move(diagnostic));
            failed = true;
            continue;
        }

        formatting::Spec spec;
        std::string specText;

        if (placeholder.spec) {
            specText = placeholder.spec->lexeme().toString();

            try {
                spec = formatting::parseSpec(specText);

                if (unionKinds.empty()) {
                    formatting::checkSpec(spec, specText, kind);
                }

                for (const auto memberKind : unionKinds) {
                    formatting::checkSpec(spec, specText, memberKind);
                }
            } catch (const formatting::FormatError& error) {
                auto diagnostic = Diagnostic::error("E0315", "invalid format specification");
                diagnostic.primary = Label::at(placeholder.spec->span(), error.what());
                diagnostic.notes.push_back(
                    "the form is `[[fill]align][+][0][width][.precision][kind]`, e.g. `:>8`, "
                    "`:.2`, `:+05`, `:x`; see docs/grammar.md");
                report(std::move(diagnostic));
                failed = true;
                continue;
            }
        }

        // A string made only of constants is a constant (folded like the other operators).
        if (constant && placeholder.value->constantValue()) {
            auto value = *placeholder.value->constantValue();

            if (type->isEnum()) {
                RawString member;

                if (m_enums) {
                    if (const auto it = m_enums->find(type->classId()); it != m_enums->end()) {
                        member = it->second.memberName(value.toIkiInt64());
                    }
                }

                value = Variant(type->className() + "::" + member);
            }

            folded += formatting::formatValue(value, spec, specText);
            folded += expr.texts()[i + 1];
        }
        else {
            constant = false;
        }
    }

    if (failed) {
        expr.setErrorType();
        return {};
    }

    expr.setAnalysis(Type(VariableType::String), constant ? std::optional<Variant>(Variant(folded)) : std::nullopt);
    return {};
}

void ExpressionAnalyzer::matchPattern(const Pattern& pattern,
                                      const std::optional<Type>& type,
                                      const Span& where,
                                      DiagnosticBag& diagnostics,
                                      const PatternLeaf& leaf)
{
    std::vector<std::size_t> path;
    const auto walk = [&](const auto& self, const Pattern& node, const std::optional<Type>& nodeType) -> void {
        if (!node.isTuple()) {
            if (!node.isIgnored()) {
                leaf(node, path, nodeType);
            }

            return;
        }

        std::optional<Type> tuple = nodeType;

        if (nodeType && (!nodeType->isTuple() || nodeType->elements().size() != node.elements.size())) {
            const bool isTuple = nodeType->isTuple();
            auto diagnostic = Diagnostic::error(
                "E0340",
                isTuple ? "a tuple of " + std::to_string(nodeType->elements().size()) + " elements cannot take " +
                              std::to_string(node.elements.size()) + " names"
                        : "a value of type " + quoted(*nodeType) + " is not a tuple: it cannot take the names " +
                              quoted(node.shape()));
            diagnostic.primary = Label::at(
                node.span, std::to_string(node.elements.size()) + " name" + (node.elements.size() == 1 ? "" : "s"));
            diagnostic.secondary.push_back(
                Label::at(path.empty() ? where : node.span,
                          path.empty() ? "of type " + quoted(*nodeType) : "an element of type " + quoted(*nodeType)));
            if (isTuple) {
                diagnostic.help.push_back("give one name per element, `_` for the elements left out");
            }

            diagnostics.add(std::move(diagnostic));
            tuple.reset();
        }

        for (std::size_t i = 0; i < node.elements.size(); ++i) {
            path.push_back(i);
            self(self, node.elements[i], tuple ? std::optional(tuple->elements()[i]) : std::nullopt);
            path.pop_back();
        }
    };
    walk(walk, pattern, type);
}
