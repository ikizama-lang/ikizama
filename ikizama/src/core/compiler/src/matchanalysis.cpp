// T32a: the patterns of `match` (what they test, the names they give, the values they cover) and the `match` expression.
#include <ikizama/core/compiler/expressionanalyzer.h>
#include "matchcoverage.h"

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>
#include <map>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

using semantic::nameOf;
using semantic::quoted;
using Path = std::vector<std::size_t>;

// A pattern with more alternatives than this (`(a | b, c | d, ...)` multiplies them) is an error (E0346).
constexpr std::size_t MAX_ALTERNATIVES = 256;

} // namespace

namespace {

std::string listed(const std::vector<std::string>& items)
{
    std::string text;

    for (std::size_t i = 0; i < items.size(); ++i) {
        text += (i == 0 ? "" : i + 1 == items.size() ? " and " : ", ") + items[i];
    }

    return text;
}

// The names that a pattern gives, in source order (the ones of the first alternative of an alternative).
void collectNames(const PatternNode& node, std::vector<const PatternNode*>& names)
{
    if (node.name) {
        names.push_back(&node);
    }

    if (node.kind == PatternNode::Kind::Alternatives) {
        if (!node.elements.empty()) {
            collectNames(node.elements.front(), names);
        }

        return;
    }

    for (const auto& element : node.elements) {
        collectNames(element, names);
    }
}

bool hasError(const PatternNode& node)
{
    return node.kind == PatternNode::Kind::Error ||
           std::any_of(node.elements.begin(), node.elements.end(), [](const PatternNode& e) { return hasError(e); });
}

// Whether every value of the column of the node matches it.
bool irrefutable(const PatternNode& node)
{
    switch (node.kind) {
        case PatternNode::Kind::Any:
            return true;
        case PatternNode::Kind::Type:
            return !node.tested;
        case PatternNode::Kind::Tuple:
        case PatternNode::Kind::Variant:
            return !node.tested && std::all_of(node.elements.begin(), node.elements.end(), irrefutable);
        case PatternNode::Kind::Alternatives:
            return std::any_of(node.elements.begin(), node.elements.end(), irrefutable);
        default:
            return false;
    }
}

// The types whose values all match the node, at its top (for the narrowing of the arms after it); empty: none.
std::optional<Type> totalType(const PatternNode& node, const std::optional<Type>& column)
{
    switch (node.kind) {
        case PatternNode::Kind::Any:
            return column;
        case PatternNode::Kind::Type:
            return node.matched;
        case PatternNode::Kind::Tuple:
        case PatternNode::Kind::Variant:
            if (std::all_of(node.elements.begin(), node.elements.end(), irrefutable)) {
                return node.matched;
            }

            return std::nullopt;
        case PatternNode::Kind::Alternatives: {
            std::vector<Type> parts;

            for (const auto& element : node.elements) {
                if (auto part = totalType(element, column)) {
                    parts.push_back(*part);
                }
            }

            if (parts.empty()) {
                return std::nullopt;
            }

            return Type::unionOf(std::move(parts));
        }
        default:
            return std::nullopt;
    }
}

// One alternative of a pattern, for the code: its tests and the parts that its names take (by name).
struct Flat
{
    std::vector<MatchTest> tests;
    std::map<std::string, Path> names;
};

std::vector<Flat> product(const std::vector<Flat>& left, const std::vector<Flat>& right)
{
    std::vector<Flat> result;

    for (const auto& a : left) {
        for (const auto& b : right) {
            Flat flat = a;
            flat.tests.insert(flat.tests.end(), b.tests.begin(), b.tests.end());
            flat.names.insert(b.names.begin(), b.names.end());
            result.push_back(std::move(flat));

            if (result.size() > MAX_ALTERNATIVES) {
                return result;
            }
        }
    }

    return result;
}

std::vector<Flat> expand(const PatternNode& node, const Path& path)
{
    Flat flat;

    if (node.name) {
        flat.names[nameOf(node.name)] = path;
    }

    switch (node.kind) {
        case PatternNode::Kind::Any:
        case PatternNode::Kind::Error:
            break;
        case PatternNode::Kind::Type:
            if (node.tested) {
                flat.tests.push_back(MatchTest{MatchTest::Kind::Type, path, node.type, {}});
            }

            break;
        case PatternNode::Kind::Value:
            if (node.tested) {
                flat.tests.push_back(MatchTest{MatchTest::Kind::Type, path, node.type, {}});
            }

            flat.tests.push_back(MatchTest{MatchTest::Kind::Value, path, node.type, node.value});
            break;
        case PatternNode::Kind::Tuple:
        case PatternNode::Kind::Variant: {
            if (node.tested) {
                flat.tests.push_back(MatchTest{MatchTest::Kind::Type, path, node.type, {}});
            }

            std::vector<Flat> result{flat};

            for (std::size_t i = 0; i < node.elements.size(); ++i) {
                auto elementPath = path;
                elementPath.push_back(i);
                result = product(result, expand(node.elements[i], elementPath));

                if (result.size() > MAX_ALTERNATIVES) {
                    return result;
                }
            }

            return result;
        }
        case PatternNode::Kind::Alternatives: {
            std::vector<Flat> result;

            for (const auto& element : node.elements) {
                auto part = expand(element, path);
                result.insert(result.end(), part.begin(), part.end());

                if (result.size() > MAX_ALTERNATIVES) {
                    return result;
                }
            }

            return result;
        }
    }

    return {flat};
}

} // namespace

void ExpressionAnalyzer::warn(Diagnostic diagnostic)
{
    if (m_warner) {
        m_warner(std::move(diagnostic));
    }
    else {
        report(std::move(diagnostic));
    }
}

std::optional<Type> ExpressionAnalyzer::resolvePatternType(const Type& written,
                                                           const Span& span,
                                                           const std::vector<std::shared_ptr<Token>>& names,
                                                           const std::optional<Type>& column)
{
    std::optional<Type> type;

    if (m_typeResolver) {
        type = m_typeResolver(written, span, names);
    }
    else if (!written.isUnresolved()) {
        type = written;
    }

    // T35: a variant of a generic enum, with the type arguments of the value matched (T35b: written when the value can
    // be of several types of the enum).
    if (type && column && !checkImplicitArguments(*type, *column, span)) {
        return std::nullopt;
    }

    return type && column ? std::optional(withArgumentsOf(*type, *column)) : type;
}

ExpressionAnalyzer::PatternNode ExpressionAnalyzer::analyzePattern(const MatchPattern& pattern,
                                                                   const std::optional<Type>& column)
{
    PatternNode node;
    node.source = &pattern;
    node.matched = column;
    const Symbol* constant = nullptr;
    const auto mismatch = [&](const std::string& what, const std::string& note) {
        auto diagnostic = Diagnostic::error(
            "E0342", "the pattern " + quoted(pattern.text()) + " never matches a value of type " + quoted(*column));
        diagnostic.primary = Label::at(pattern.span, what);

        if (!note.empty()) {
            diagnostic.notes.push_back(note);
        }

        if (constant) {
            // T91: `match (n) { limit => ... }` was meant as a new name by who does not know that `limit` is a constant.
            if (constant->declToken) {
                diagnostic.secondary.push_back(
                    Label::at(constant->declToken->span(), quoted(pattern.text()) + " is declared here"));
            }

            diagnostic.notes.push_back(
                "the name of a constant is a pattern equal to its value: another name takes any value");
        }

        report(std::move(diagnostic));
        node.kind = PatternNode::Kind::Error;
        node.matched.reset();
    };
    // A test of the type: the part of the column it matches.
    const auto typeTest = [&](const std::optional<Type>& tested, const Span& at) {
        if (!tested) {
            node.kind = PatternNode::Kind::Error;
            node.matched.reset();
            return;
        }

        node.kind = PatternNode::Kind::Type;
        node.type = *tested;
        node.matched = tested;

        if (!column) {
            return;
        }

        const auto part = overlap(*tested, *column);

        if (!part) {
            mismatch("a value of type " + quoted(*tested), {});
            return;
        }

        node.matched = part;
        node.tested = !isAssignable(*tested, *column);

        // T33: the types given to a type parameter are not known at run time (erased).
        if (node.tested && testsTypeParameter(*tested)) {
            auto diagnostic =
                Diagnostic::error("E0326", "the type " + quoted(*tested) + " cannot be tested at run time");
            diagnostic.primary = Label::at(at, "contains a type parameter");
            diagnostic.notes.push_back("a type parameter can be any type, and the program does not keep which one");
            report(std::move(diagnostic));
            node.kind = PatternNode::Kind::Error;
            node.matched.reset();
        }

        // T35b: a generic subclass whose type arguments the value does not determine.
        else if (node.tested && !checkDeterminedTest(*column, *tested, at)) {
            node.kind = PatternNode::Kind::Error;
            node.matched.reset();
        }
    };
    // A comparison with a constant of type `type`.
    const auto valueTest = [&](const Type& type, const Variant& value) {
        node.kind = PatternNode::Kind::Value;
        node.type = type;
        node.value = value;
        node.matched = type;

        if (!column) {
            return;
        }

        const auto members = column->members();

        if (std::find(members.begin(), members.end(), type) == members.end()) {
            mismatch("a value of type " + quoted(type),
                     type.kind() == VariableType::Int &&
                             std::find(members.begin(), members.end(), Type(VariableType::Real)) != members.end()
                         ? "a `real` is matched by a `real` value: `" + value.toString() + ".0`"
                         : std::string());
            return;
        }

        node.tested = members.size() > 1;
    };
    const auto given = [&](const std::shared_ptr<Token>& name) {
        node.name = name;
    };

    switch (pattern.kind) {
        case MatchPattern::Kind::Wildcard:
            node.kind = PatternNode::Kind::Any;
            break;
        case MatchPattern::Kind::Name: {
            const auto text = nameOf(pattern.token);
            const bool qualified = text.find("::") != std::string::npos;
            const auto resolution = resolve(pattern.token, m_env, m_context, false);
            const auto* symbol = resolution.kind != Resolution::Kind::NotFound ? resolution.declaration : nullptr;
            const auto kind = symbol ? symbol->kind : Symbol::Kind::Variable;

            if (symbol &&
                (kind == Symbol::Kind::Class || kind == Symbol::Kind::TypeAlias || kind == Symbol::Kind::Enum ||
                 kind == Symbol::Kind::TypeParameter || kind == Symbol::Kind::Variant)) {
                // A type (also a variant of an enum with data, `Shape::Circle`).
                typeTest(resolvePatternType(Type::named(text), pattern.span, {pattern.token}, column), pattern.span);
                break;
            }

            if (symbol && kind == Symbol::Kind::Constant && symbol->constantValue) {
                // A constant (a value of an enum, `Color::Red`): its value, through its analysis as a name (the
                // semantic model, the deprecations, the uses).
                VariableExpr variable(pattern.token);
                variable.setSpan(pattern.span);
                const auto type = analyze(variable);

                if (!type || !variable.constantValue()) {
                    node.kind = PatternNode::Kind::Error;
                    node.matched.reset();
                    break;
                }

                constant = qualified ? nullptr : symbol;
                valueTest(*type, *variable.constantValue());
                break;
            }

            if (!symbol && (text == "error" || text == "bytes")) {
                // T42: the built-in type of the errors; T65: the bytes.
                typeTest(Type(text == "error" ? VariableType::Error : VariableType::Bytes), pattern.span);
                break;
            }

            if (!qualified) {
                // A new name for the value.
                node.kind = PatternNode::Kind::Any;
                given(pattern.token);
                break;
            }

            if (!symbol) {
                std::ignore = resolveValue(pattern.token, "value");
            }
            else {
                auto diagnostic = Diagnostic::error("E0345", quoted(text) + " is not a type nor a constant");
                diagnostic.primary = Label::at(pattern.span, "a pattern compares with constants, or tests a type");
                diagnostic.help.push_back("compare with a guard: `x if x == " + text + " => ...`");
                report(std::move(diagnostic));
            }

            node.kind = PatternNode::Kind::Error;
            node.matched.reset();
            break;
        }
        case MatchPattern::Kind::Binding:
            typeTest(resolvePatternType(pattern.writtenType, pattern.typeSpan, pattern.typeNames, column),
                     pattern.typeSpan);
            given(pattern.token);
            break;
        case MatchPattern::Kind::Type:
            typeTest(resolvePatternType(pattern.writtenType, pattern.typeSpan, pattern.typeNames, column),
                     pattern.typeSpan);
            break;
        case MatchPattern::Kind::Literal: {
            const auto type = analyze(*pattern.literal);

            if (!type || !pattern.literal->constantValue()) {
                node.kind = PatternNode::Kind::Error;
                node.matched.reset();
                break;
            }

            valueTest(*type, *pattern.literal->constantValue());
            break;
        }
        case MatchPattern::Kind::Variant: {
            const auto text = nameOf(pattern.token);
            const auto resolution = resolve(pattern.token, m_env, m_context, false);
            const auto* symbol = resolution.kind != Resolution::Kind::NotFound ? resolution.declaration : nullptr;
            std::optional<Type> variant;

            if (symbol && symbol->kind == Symbol::Kind::Variant) {
                // T35b: `Option<int>::Some(n)`, with its type arguments written.
                variant = pattern.writtenType.isUnresolved()
                              ? resolvePatternType(pattern.writtenType, pattern.typeSpan, pattern.typeNames, column)
                              : resolvePatternType(Type::named(text), pattern.span, {pattern.token}, column);
            }
            else if (!symbol) {
                std::ignore = resolveValue(pattern.token, "variant");
            }
            else {
                auto diagnostic = Diagnostic::error("E0344", quoted(text) + " is not a variant of an enum with data");
                diagnostic.primary = Label::at(pattern.token->span(), "not a variant");
                diagnostic.notes.push_back(
                    "only the variants of an enum with data have fields to match: "
                    "`Shape::Circle(r)`, `Shape::Rect { width, height }`");
                report(std::move(diagnostic));
            }

            const auto layout = variant ? variant->layout() : nullptr;
            const SumLayout::Variant* declared = nullptr;

            if (layout) {
                if (const auto index = layout->variantIndex(variant->variant())) {
                    declared = &layout->variants[*index];
                }
            }

            if (!declared) {
                node.kind = PatternNode::Kind::Error;
                node.matched.reset();

                for (const auto& element : pattern.elements) {
                    node.elements.push_back(analyzePattern(element, std::nullopt));
                }

                break;
            }

            node.kind = PatternNode::Kind::Variant;
            node.type = *variant;
            node.matched = variant;
            bool fits = true;

            if (column) {
                if (!isAssignable(*column, *variant)) {
                    mismatch("a value of " + quoted(*variant), {});
                    fits = false;
                }
                else {
                    node.tested = *column != *variant;
                }
            }

            // The elements in the order of the fields (`_` for the fields left out by name).
            const auto fieldCount = declared->fieldTypes.size();
            std::vector<const MatchPattern*> fields(fieldCount, nullptr);
            const auto wrongFields = [&](const std::string& message, const Span& at, const std::string& label) {
                auto diagnostic = Diagnostic::error("E0344", message);
                diagnostic.primary = Label::at(at, label);
                std::string names;

                for (const auto& name : declared->fieldNames) {
                    names += (names.empty() ? "" : ", ") + name;
                }

                const auto shape = declared->named ? text + " { " + names + " }"
                                                   : text + "(" + std::string(fieldCount == 0 ? "" : "_") +
                                                         [&]() {
                                                             std::string more;

                                                             for (std::size_t i = 1; i < fieldCount; ++i) {
                                                                 more += ", _";
                                                             }

                                                             return more;
                                                         }() +
                                                         ")";
                diagnostic.help.push_back(fieldCount == 0
                                              ? "a variant without data is matched by its name: `" + text + "`"
                                              : "its fields are matched as `" + shape + "`");
                report(std::move(diagnostic));
                fits = false;
            };

            if (fieldCount == 0) {
                wrongFields(quoted(text) + " has no fields", pattern.span, "a variant without data");
            }
            else if (pattern.named != declared->named) {
                wrongFields(declared->named ? "the fields of " + quoted(text) + " have names"
                                            : "the fields of " + quoted(text) + " have no names",
                            pattern.span,
                            declared->named ? "matched by position" : "matched by name");
            }
            else if (!pattern.named) {
                if (pattern.elements.size() != fieldCount) {
                    wrongFields(quoted(text) + " has " + std::to_string(fieldCount) +
                                    (fieldCount == 1 ? " field" : " fields") + ", the pattern matches " +
                                    std::to_string(pattern.elements.size()),
                                pattern.span,
                                std::to_string(pattern.elements.size()) +
                                    (pattern.elements.size() == 1 ? " field" : " fields"));
                }
                else {
                    for (std::size_t i = 0; i < fieldCount; ++i) {
                        fields[i] = &pattern.elements[i];
                    }
                }
            }
            else {
                std::map<std::string, const Token*> seen;

                for (std::size_t i = 0; i < pattern.fieldNames.size() && i < pattern.elements.size(); ++i) {
                    const auto name = nameOf(pattern.fieldNames[i]);
                    const auto it = std::find(declared->fieldNames.begin(), declared->fieldNames.end(), name);

                    if (it == declared->fieldNames.end()) {
                        wrongFields(quoted(text) + " has no field " + quoted(name),
                                    pattern.fieldNames[i]->span(),
                                    "not a field of " + quoted(text));
                        continue;
                    }

                    if (const auto previous = seen.find(name); previous != seen.end()) {
                        auto diagnostic = Diagnostic::error("E0344", "the field " + quoted(name) + " is matched twice");
                        diagnostic.primary = Label::at(pattern.fieldNames[i]->span(), "matched again");
                        diagnostic.secondary.push_back(Label::at(previous->second->span(), "first matched here"));
                        report(std::move(diagnostic));
                        fits = false;
                        continue;
                    }

                    seen[name] = pattern.fieldNames[i].get();
                    const auto index = static_cast<std::size_t>(it - declared->fieldNames.begin());
                    fields[index] = &pattern.elements[i];

                    // T32c: `width:` refers to the field (in `{ width }` the token is the name given by the arm).
                    if (m_recorder && pattern.elements[i].token != pattern.fieldNames[i]) {
                        if (const auto* field = variantFieldSymbol(*variant, index)) {
                            m_recorder->name(*pattern.fieldNames[i], field, SemanticRecorder::Role::Read, nullptr);
                        }
                    }
                }
            }

            if (!fits) {
                node.kind = PatternNode::Kind::Error;
                node.matched.reset();
                node.elements.clear();

                for (const auto& element : pattern.elements) {
                    node.elements.push_back(analyzePattern(element, std::nullopt));
                }

                break;
            }

            // T35: the fields of a generic enum with the type arguments of the variant.
            const auto bindings = variant->typeBindings();

            for (std::size_t i = 0; i < fieldCount; ++i) {
                const auto fieldType = declared->fieldTypes[i].substituted(bindings);

                if (fields[i]) {
                    node.elements.push_back(analyzePattern(*fields[i], fieldType));
                }
                else {
                    PatternNode any;
                    any.matched = fieldType;
                    node.elements.push_back(std::move(any));
                }
            }

            break;
        }
        case MatchPattern::Kind::Tuple: {
            const auto count = pattern.elements.size();
            std::vector<Type> tuples;

            if (column) {
                for (const auto& member : column->members()) {
                    if (member.isTuple() && member.elements().size() == count) {
                        tuples.push_back(member);
                    }
                }
            }

            if (column && tuples.empty()) {
                const auto members = column->members();
                const bool someTuple =
                    std::any_of(members.begin(), members.end(), [](const Type& m) { return m.isTuple(); });
                mismatch("a tuple of " + std::to_string(count) + " elements",
                         someTuple ? "the tuples of " + quoted(*column) + " have another number of elements"
                                   : std::string());
                for (const auto& element : pattern.elements) {
                    node.elements.push_back(analyzePattern(element, std::nullopt));
                }

                break;
            }

            node.kind = PatternNode::Kind::Tuple;

            if (column) {
                node.type = Type::unionOf(tuples);
                node.matched = node.type;
                node.tested = tuples.size() != column->members().size();
            }

            for (std::size_t i = 0; i < count; ++i) {
                std::optional<Type> elementColumn;

                if (column) {
                    std::vector<Type> parts;

                    for (const auto& tuple : tuples) {
                        parts.push_back(tuple.elements()[i]);
                    }

                    elementColumn = Type::unionOf(std::move(parts));
                }

                node.elements.push_back(analyzePattern(pattern.elements[i], elementColumn));
            }

            if (!column) {
                node.kind = PatternNode::Kind::Error;
            }

            break;
        }
        case MatchPattern::Kind::Alternatives: {
            node.kind = PatternNode::Kind::Alternatives;
            std::vector<Type> parts;
            bool known = true;

            for (const auto& element : pattern.elements) {
                node.elements.push_back(analyzePattern(element, column));

                if (node.elements.back().matched) {
                    parts.push_back(*node.elements.back().matched);
                }
                else {
                    known = false;
                }
            }

            node.matched = known && !parts.empty() ? std::optional(Type::unionOf(std::move(parts))) : std::nullopt;
            break;
        }
    }

    if (node.name) {
        node.nameType = node.matched;
    }

    return node;
}

namespace {

// T66: the arms that a `match` does not have, to be completed: with an empty body in a statement; in an expression only
// when its first value is a literal, whose type says what can stand there for now.
void addMissingArms(Diagnostic& diagnostic,
                    const std::vector<MatchArm>& arms,
                    const std::vector<std::string>& patterns,
                    const Token& closingBrace)
{
    if (arms.empty()) {
        return;
    }

    std::string body = "{ }";

    if (const auto& value = arms.front().value) {
        if (value->type() != Expr::Type::LITERAL) {
            return;
        }

        switch (static_cast<const LiteralExpr&>(*value).literal()->lexeme().variableType()) {
            case VariableType::Int:
                body = "0";
                break;
            case VariableType::Real:
                body = "0.0";
                break;
            case VariableType::Bool:
                body = "false";
                break;
            case VariableType::String:
                body = "\"\"";
                break;
            default:
                return;
        }

        body = "/* TODO */ " + body;
    }

    const auto& last = arms.back();
    const Span brace{closingBrace.span().start, closingBrace.span().start, closingBrace.span().fileId};
    Fix fix{patterns.size() == 1 ? "add an arm for " + quoted(patterns.front()) : "add the missing arms",
            {},
            Fix::Safety::Maybe};

    if (!last.commaAfter) {
        fix.edits.push_back(FixEdit{Span{last.span.end, last.span.end, last.span.fileId}, ",", {}});
    }

    std::string text;

    // On the lines before the `}`, with the indentation of the last arm, or all on one line as the others.
    if (closingBrace.line() > last.line) {
        const auto braceColumn = static_cast<std::size_t>(closingBrace.column());
        const auto armColumn = std::max(static_cast<std::size_t>(last.column), braceColumn);

        for (const auto& pattern : patterns) {
            text +=
                std::string(text.empty() ? armColumn - braceColumn : armColumn, ' ') + pattern + " => " + body + ",\n";
        }

        text += std::string(braceColumn, ' ');
    }
    else {
        for (const auto& pattern : patterns) {
            text += (text.empty() ? "" : ", ") + pattern + " => " + body;
        }

        text += " ";
    }

    fix.edits.push_back(FixEdit{brace, text, {}});
    diagnostic.fixes.push_back(std::move(fix));
}

} // namespace

bool ExpressionAnalyzer::analyzeMatchPatterns(const std::vector<MatchArm>& arms,
                                              const std::optional<Type>& subject,
                                              const Expr& subjectExpr,
                                              const Token& keyword,
                                              const Token* closingBrace)
{
    const auto errorsBefore = m_diagnostics.errorCount();
    std::vector<PatternNode> nodes;
    nodes.reserve(arms.size());

    for (const auto& arm : arms) {
        nodes.push_back(analyzePattern(arm.pattern, subject));
    }

    bool failed = m_diagnostics.errorCount() > errorsBefore;

    // The types matched by the arms without a guard so far: not in the values of the next arms.
    std::optional<Type> removed;
    bool all = false;

    for (std::size_t i = 0; i < arms.size(); ++i) {
        const auto& arm = arms[i];
        auto& node = nodes[i];
        MatchArmAnalysis analysis;
        const auto armErrors = m_diagnostics.errorCount();

        // The type of the values that reach the arm.
        std::optional<Type> narrowed = node.matched;

        if (narrowed && removed && !all) {
            if (auto rest = withoutMembers(*narrowed, *removed)) {
                narrowed = rest;
            }
        }

        if (node.kind == PatternNode::Kind::Any && subject && removed && !all) {
            narrowed = withoutMembers(*subject, *removed).value_or(*subject);
        }

        analysis.narrowed = narrowed;

        if (node.kind == PatternNode::Kind::Any && node.name) {
            node.nameType = narrowed;
        }

        if (!arm.guard && subject && !all) {
            if (const auto total = totalType(node, subject)) {
                if (isAssignable(*total, *subject)) {
                    all = true;
                }

                removed = removed ? Type::unionOf({*removed, *total}) : *total;
            }
        }

        // The names: the same in every alternative, with the same types; once each.
        std::vector<const PatternNode*> names;
        collectNames(node, names);
        std::map<std::string, const PatternNode*> byName;

        for (const auto* named : names) {
            const auto text = nameOf(named->name);

            if (const auto previous = byName.find(text); previous != byName.end()) {
                auto diagnostic = Diagnostic::error("E0201", "the name " + quoted(text) + " is given twice");
                diagnostic.primary = Label::at(named->name->span(), "given again here");
                diagnostic.secondary.push_back(Label::at(previous->second->name->span(), "first given here"));
                diagnostic.help.push_back("give each part its own name, or `_` for the parts not used");
                report(std::move(diagnostic));
                failed = true;
                continue;
            }

            byName[text] = named;
            analysis.names.push_back(named->name);
            analysis.nameTypes.push_back(named->nameType);
        }

        const auto checkAlternatives = [&](const auto& self, const PatternNode& at) -> void {
            for (const auto& element : at.elements) {
                self(self, element);
            }

            if (at.kind != PatternNode::Kind::Alternatives || at.elements.empty()) {
                return;
            }

            std::vector<const PatternNode*> first;
            collectNames(at.elements.front(), first);

            for (std::size_t k = 1; k < at.elements.size(); ++k) {
                const auto& alternative = at.elements[k];
                std::vector<const PatternNode*> other;
                collectNames(alternative, other);
                const auto find = [](const std::vector<const PatternNode*>& list, const std::string& name) {
                    const auto it = std::find_if(
                        list.begin(), list.end(), [&name](const PatternNode* n) { return nameOf(n->name) == name; });
                    return it == list.end() ? nullptr : *it;
                };
                const auto missingName = [&](const PatternNode& given, const PatternNode& without) {
                    const auto name = nameOf(given.name);
                    auto diagnostic = Diagnostic::error(
                        "E0343",
                        "the alternatives of a pattern give different names: " + quoted(name) + " is not in " +
                            quoted(without.source ? without.source->text() : std::string("_")));
                    diagnostic.primary = Label::at(without.source ? without.source->span : given.name->span(),
                                                   "without " + quoted(name));
                    diagnostic.secondary.push_back(Label::at(given.name->span(), "given here"));
                    diagnostic.notes.push_back("the value matched by any of the alternatives is given the same names");
                    report(std::move(diagnostic));
                    failed = true;
                };

                for (const auto* named : first) {
                    const auto* same = find(other, nameOf(named->name));

                    if (!same) {
                        missingName(*named, alternative);
                    }
                    else if (named->nameType && same->nameType && *named->nameType != *same->nameType) {
                        auto diagnostic = Diagnostic::error(
                            "E0343",
                            "the alternatives of a pattern give " + quoted(nameOf(named->name)) +
                                " different types: " + quoted(*named->nameType) + " and " + quoted(*same->nameType));
                        diagnostic.primary = Label::at(same->name->span(), "of type " + quoted(*same->nameType));
                        diagnostic.secondary.push_back(
                            Label::at(named->name->span(), "of type " + quoted(*named->nameType)));
                        report(std::move(diagnostic));
                        failed = true;
                    }
                }

                for (const auto* named : other) {
                    if (!find(first, nameOf(named->name))) {
                        missingName(*named, at.elements.front());
                    }
                }
            }
        };
        checkAlternatives(checkAlternatives, node);

        // The alternatives for the code.
        auto flats = expand(node, {});

        if (flats.size() > MAX_ALTERNATIVES) {
            auto diagnostic = Diagnostic::error(
                "E0346", "the pattern has more than " + std::to_string(MAX_ALTERNATIVES) + " alternatives");
            diagnostic.primary = Label::at(arm.pattern.span, "every `|` multiplies the alternatives around it");
            diagnostic.help.push_back("split the arm, or test a part in a guard");
            report(std::move(diagnostic));
            failed = true;
            flats.resize(MAX_ALTERNATIVES);
        }

        for (auto& flat : flats) {
            MatchAlternative alternative;
            alternative.tests = std::move(flat.tests);

            for (const auto& name : analysis.names) {
                const auto it = flat.names.find(nameOf(name));
                alternative.namePaths.push_back(it == flat.names.end() ? Path{} : it->second);
            }

            analysis.alternatives.push_back(std::move(alternative));
        }

        analysis.failed = hasError(node) || m_diagnostics.errorCount() > armErrors;
        arm.setAnalysis(std::move(analysis));
    }

    const bool patternErrors =
        failed || std::any_of(nodes.begin(), nodes.end(), [](const PatternNode& n) { return hasError(n); });
    if (!subject || patternErrors) {
        return !failed;
    }

    // The arms that no value reaches, the values that no arm matches.
    Coverage coverage(m_enums);
    std::vector<Coverage::Row> before;
    const std::vector<Type> types{*subject};

    for (std::size_t i = 0; i < arms.size(); ++i) {
        const auto& node = nodes[i];
        std::vector<const PatternNode*> alternatives;

        if (node.kind == PatternNode::Kind::Alternatives) {
            for (const auto& element : node.elements) {
                alternatives.push_back(&element);
            }
        }
        else {
            alternatives.push_back(&node);
        }

        auto rows = before;
        std::vector<const PatternNode*> unreachable;

        for (const auto* alternative : alternatives) {
            if (!coverage.useful(rows, {alternative}, types)) {
                unreachable.push_back(alternative);
            }

            rows.push_back({alternative});
        }

        if (unreachable.size() == alternatives.size()) {
            auto diagnostic = Diagnostic::warning("W0010", "this arm is never reached");
            diagnostic.primary = Label::at(arms[i].pattern.span, "no value reaches this pattern");
            diagnostic.notes.push_back(i == 0 ? "no value of type " + quoted(*subject) + " matches it"
                                              : "the arms before it match all its values");
            warn(std::move(diagnostic));
            auto analysis = arms[i].analysis();
            analysis.unreachable = true;
            arms[i].setAnalysis(std::move(analysis));
        }
        else {
            for (const auto* alternative : unreachable) {
                auto diagnostic = Diagnostic::warning("W0010", "this alternative is never reached");
                diagnostic.primary = Label::at(alternative->source->span, "no value reaches this pattern");
                diagnostic.notes.push_back("the patterns before it match all its values");
                warn(std::move(diagnostic));
            }
        }

        if (!arms[i].guard) {
            before.push_back({&node});
        }
    }

    constexpr std::size_t shown = 4;
    const auto missing = coverage.missing(before, types, shown);

    if (!missing.empty()) {
        std::vector<std::string> texts;

        for (std::size_t i = 0; i < missing.size() && i < shown; ++i) {
            texts.push_back(quoted(missing[i].front().text()));
        }

        if (missing.size() > shown) {
            texts.push_back("others");
        }

        const bool others = missing.size() == 1 && missing.front().front().text() == "_";
        auto diagnostic =
            Diagnostic::error("E0341", "the `match` does not cover every value of type " + quoted(*subject));
        diagnostic.primary = semantic::labelOn(
            subjectExpr, nullptr, others ? "no arm for the other values" : "no arm for " + listed(texts));
        diagnostic.secondary.push_back(Label::at(keyword.span(), "a `match` must cover every value"));

        if (std::any_of(arms.begin(), arms.end(), [](const MatchArm& arm) { return arm.guard != nullptr; })) {
            diagnostic.notes.push_back("an arm with a guard (`if`) does not count: its guard can be false");
        }

        diagnostic.help.push_back(others ? std::string("add an arm `_ => ...` for the other values")
                                  : missing.size() == 1
                                      ? "add an arm `" + missing.front().front().text() + " => ...`, or `_ => ...`"
                                      : "add arms for them, or an arm `_ => ...` for every other value");

        if (closingBrace) {
            std::vector<std::string> patterns;

            for (std::size_t i = 0; i < missing.size() && missing.size() <= shown; ++i) {
                patterns.push_back(missing[i].front().text());
            }

            if (patterns.empty()) {
                patterns.emplace_back("_");
            }

            addMissingArms(diagnostic, arms, patterns, *closingBrace);
        }

        report(std::move(diagnostic));
        failed = true;
    }

    return !failed;
}

ExpressionAnalyzer::NarrowingFrame ExpressionAnalyzer::armNarrowing(const Expr& subject, const MatchArm& arm)
{
    NarrowingFrame frame;
    const auto& narrowed = arm.analysis().narrowed;

    if (!narrowed) {
        return frame;
    }

    const auto [declaration, type] = narrowable(subject);

    if (declaration && *type != *narrowed && isAssignable(*type, *narrowed)) {
        frame[declaration] = *narrowed;
    }

    return frame;
}

Variant ExpressionAnalyzer::visit(const MatchExpr& expr)
{
    // T32a: the value, the patterns, then each arm with its names and the narrowed value.
    const auto expected = m_expected;
    m_expected.reset();
    const auto subjectType = analyze(*expr.subject());
    bool failed =
        !analyzeMatchPatterns(expr.arms(), subjectType, *expr.subject(), *expr.keyword(), expr.closingBrace().get()) ||
        !subjectType;
    std::vector<const Expr*> values;

    for (const auto& arm : expr.arms()) {
        auto frame = armNarrowing(*expr.subject(), arm);

        if (m_narrowings) {
            m_narrowings->push_back(std::move(frame));
        }

        // The names of the arm.
        const auto enclosing = m_env;
        std::shared_ptr<Environment> own;

        if (m_armScopes.enter) {
            m_env = m_armScopes.enter(arm);
        }
        else {
            own = std::make_shared<Environment>(std::const_pointer_cast<Environment>(m_env));
            own->setRecorder(nullptr);
            const auto& analysis = arm.analysis();

            for (std::size_t i = 0; i < analysis.names.size(); ++i) {
                std::ignore = own->define(Symbol::Kind::Constant, analysis.names[i], analysis.nameTypes[i], 0);
            }

            m_env = own;
        }

        std::size_t pushed = 0;

        if (arm.guard) {
            const auto& guardType = analyze(*arm.guard);

            if (!guardType) {
                failed = true;
            }
            else if (guardType->kind() != VariableType::Bool) {
                auto diagnostic =
                    Diagnostic::error("E0301", "the guard must be of type `bool`, found " + quoted(*guardType));
                diagnostic.primary = Label::at(arm.guard->span(), "expected `bool`, found " + quoted(*guardType));
                semantic::addTruthinessHelp(diagnostic, *guardType);
                report(std::move(diagnostic));
                failed = true;
            }
            else {
                // W0006, as for a condition.
                if (const auto& constant = arm.guard->constantValue()) {
                    auto diagnostic = Diagnostic::warning(
                        "W0006",
                        std::string("this condition is always ") + (constant->toIkiBool() ? "`true`" : "`false`"));
                    diagnostic.primary = Label::at(arm.guard->span());
                    warn(std::move(diagnostic));
                }

                if (m_narrowings) {
                    m_narrowings->push_back(conditionFacts(*arm.guard).whenTrue);
                    ++pushed;
                }
            }
        }

        if (!analyze(*arm.value, expected)) {
            failed = true;
        }

        values.push_back(arm.value.get());

        if (m_narrowings) {
            m_narrowings->resize(m_narrowings->size() - pushed - 1);
        }

        m_env = enclosing;

        if (m_armScopes.leave) {
            m_armScopes.leave();
        }
    }

    if (failed || values.empty()) {
        expr.setErrorType();
        return {};
    }

    // The type: as for the values of an `if`.
    std::vector<Type> types;

    for (const auto* value : values) {
        types.push_back(*value->analyzedType());
    }

    const auto type = commonType(types, expected);

    if (!type) {
        const auto& first = *values.front()->analyzedType();
        const Expr* other = values.front();

        for (const auto* value : values) {
            if (!isAssignable(first, *value->analyzedType())) {
                other = value;
                break;
            }
        }

        const auto& second = *other->analyzedType();
        auto diagnostic = Diagnostic::error(
            "E0328", "the values of the `match` have different types: " + quoted(first) + " and " + quoted(second));
        diagnostic.primary = semantic::labelOn(*other, nullptr, "this is of type " + quoted(second));
        diagnostic.secondary.push_back(semantic::labelOn(*values.front(), nullptr, "this is of type " + quoted(first)));
        diagnostic.notes.push_back(
            "the type of a `match` is the type of its values, or the one that contains the others");
        diagnostic.help.push_back("if both are meant, declare the type: `const x : " +
                                  Type::unionOf({first, second}).toString() + " = match (...) { ... };`");
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    // T32b.
    for (const auto* value : values) {
        converted(*value, *type);
    }

    expr.setAnalysis(*type, std::nullopt);
    return {};
}
