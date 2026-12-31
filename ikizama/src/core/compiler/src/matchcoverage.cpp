#include "matchcoverage.h"

// T32a: the patterns of `match` (what they test, the names they give, the values they cover) and the `match` expression.

#include <ikizama/core/compiler/semanticdiagnostics.h>

#include <algorithm>
#include <utility>

namespace ikizama::core::compiler {

using semantic::nameOf;
using semantic::quoted;

std::optional<Type> overlap(const Type& tested, const Type& column)
{
    if (isAssignable(tested, column)) {
        return column;
    }

    if (isAssignable(column, tested)) {
        return tested;
    }

    std::vector<Type> parts;

    for (const auto& member : column.members()) {
        if (isAssignable(tested, member)) {
            parts.push_back(member);
        }
    }

    for (const auto& member : tested.members()) {
        if (isAssignable(column, member)) {
            parts.push_back(member);
        }
    }

    if (parts.empty()) {
        return std::nullopt;
    }

    return Type::unionOf(std::move(parts));
}

bool Coverage::useful(const std::vector<Row>& rows, const Row& q, const std::vector<Type>& types)
{
    if (q.empty()) {
        return rows.empty();
    }

    const auto* head = q.front();

    if (head && head->kind == PatternNode::Kind::Alternatives) {
        for (const auto& element : head->elements) {
            Row alternative = q;
            alternative.front() = &element;

            if (useful(rows, alternative, types)) {
                return true;
            }
        }

        return false;
    }

    const auto expanded = expandRows(rows);
    const auto constructors = constructorsOf(types.front());
    const auto rest = [&](std::vector<const PatternNode*> arguments, const Constructor& c) {
        Row next = std::move(arguments);
        next.insert(next.end(), q.begin() + 1, q.end());
        auto nextTypes = c.arguments;
        nextTypes.insert(nextTypes.end(), types.begin() + 1, types.end());
        return std::make_pair(next, nextTypes);
    };

    if (isAny(head)) {
        bool unmentioned = false;

        for (const auto& c : constructors) {
            if (!mentioned(expanded, c)) {
                unmentioned = true;
                continue;
            }

            auto [next, nextTypes] = rest(std::vector<const PatternNode*>(c.arguments.size(), nullptr), c);

            if (useful(specialize(expanded, c, nullptr), next, nextTypes)) {
                return true;
            }
        }

        if (unmentioned) {
            return useful(
                defaultRows(expanded), Row(q.begin() + 1, q.end()), std::vector<Type>(types.begin() + 1, types.end()));
        }

        return false;
    }

    for (const auto& c : constructors) {
        const auto cover = covers(head, c);

        if (cover.kind == Cover::Kind::No) {
            continue;
        }

        auto [next, nextTypes] = rest(cover.arguments, c);

        if (useful(
                specialize(expanded, c, cover.kind == Cover::Kind::Partial ? &cover.part : nullptr), next, nextTypes)) {
            return true;
        }
    }

    return false;
}

std::vector<std::vector<Coverage::Witness>> Coverage::missing(const std::vector<Row>& rows,
                                                              const std::vector<Type>& types,
                                                              std::size_t limit)
{
    if (types.empty()) {
        return rows.empty() ? std::vector<std::vector<Witness>>{{}} : std::vector<std::vector<Witness>>{};
    }

    const auto expanded = expandRows(rows);
    std::vector<std::vector<Witness>> result;
    std::vector<Constructor> unmentioned;

    for (const auto& c : constructorsOf(types.front())) {
        if (result.size() > limit) {
            return result;
        }

        if (!mentioned(expanded, c)) {
            unmentioned.push_back(c);
            continue;
        }

        auto nextTypes = c.arguments;
        nextTypes.insert(nextTypes.end(), types.begin() + 1, types.end());

        for (auto& w : missing(specialize(expanded, c, nullptr), nextTypes, limit - result.size())) {
            Witness head{c,
                         std::vector<Witness>(w.begin(), w.begin() + static_cast<std::ptrdiff_t>(c.arguments.size()))};
            std::vector<Witness> full{head};
            full.insert(full.end(), w.begin() + static_cast<std::ptrdiff_t>(c.arguments.size()), w.end());
            result.push_back(std::move(full));
        }
    }

    if (!unmentioned.empty() && result.size() <= limit) {
        for (auto& w : missing(defaultRows(expanded), std::vector<Type>(types.begin() + 1, types.end()), limit)) {
            for (const auto& c : unmentioned) {
                std::vector<Witness> full{Witness{c, std::vector<Witness>(c.arguments.size())}};
                full.insert(full.end(), w.begin(), w.end());
                result.push_back(std::move(full));

                if (result.size() > limit) {
                    return result;
                }
            }
        }
    }

    return result;
}

bool Coverage::isAny(const PatternNode* node)
{
    return !node || node->kind == PatternNode::Kind::Any || node->kind == PatternNode::Kind::Error;
}

std::vector<Coverage::Constructor> Coverage::constructorsOf(const Type& type) const
{
    std::vector<Constructor> result;
    const auto members = type.members();
    const bool inUnion = members.size() > 1;

    for (const auto& member : members) {
        Constructor c;
        c.type = member;
        c.inUnion = inUnion;

        switch (member.kind()) {
            case VariableType::Bool:
                c.kind = Constructor::Kind::True;
                result.push_back(c);
                c.kind = Constructor::Kind::False;
                result.push_back(c);
                continue;
            case VariableType::None:
                c.kind = Constructor::Kind::None;
                result.push_back(c);
                continue;
            case VariableType::Tuple:
                c.kind = Constructor::Kind::Tuple;
                c.arguments = member.elements();
                result.push_back(c);
                continue;
            case VariableType::Enum:
                if (m_enums) {
                    if (const auto it = m_enums->find(member.classId());
                        it != m_enums->end() && !it->second.members.empty()) {
                        // T28b: the code tests its values.
                        it->second.used = true;

                        for (const auto& [name, value] : it->second.members) {
                            c.kind = Constructor::Kind::EnumValue;
                            c.enumValue = value;
                            c.text = member.toString() + "::" + name;
                            result.push_back(c);
                        }

                        continue;
                    }
                }

                break;
            case VariableType::Sum:
                if (const auto layout = member.layout(); layout && layout->complete) {
                    // T28b: the code tests its variants.
                    if (const auto it = m_enums ? m_enums->find(member.classId()) : EnumTable::const_iterator();
                        m_enums && it != m_enums->end()) {
                        it->second.used = true;
                    }

                    for (const auto& variant : layout->variants) {
                        if (!member.variant().empty() && variant.name != member.variant()) {
                            continue;
                        }

                        c.kind = Constructor::Kind::Variant;
                        c.type = member.variantType(variant.name);
                        // T35: the fields of a generic enum with the type arguments of the member.
                        c.arguments.clear();

                        for (const auto& field : variant.fieldTypes) {
                            c.arguments.push_back(field.substituted(member.typeBindings()));
                        }

                        c.fieldNames = variant.fieldNames;
                        c.text = member.sumOfVariant().toString() + "::" + variant.name;
                        result.push_back(c);
                    }

                    continue;
                }

                break;
            default:
                break;
        }

        c.kind = Constructor::Kind::Opaque;
        c.text = member.toString();
        result.push_back(c);
    }

    return result;
}

Coverage::Cover Coverage::covers(const PatternNode* head, const Constructor& c)
{
    Cover cover;

    if (isAny(head)) {
        cover.kind = Cover::Kind::Full;
        cover.arguments.resize(c.arguments.size(), nullptr);
        return cover;
    }

    switch (head->kind) {
        case PatternNode::Kind::Type:
            if (isAssignable(head->type, c.type)) {
                cover.kind = Cover::Kind::Full;
                cover.arguments.resize(c.arguments.size(), nullptr);
            }
            else if (const auto part = overlap(head->type, c.type)) {
                cover.kind = Cover::Kind::Partial;
                cover.part = Part{*part, std::nullopt};
            }

            break;
        case PatternNode::Kind::Value:
            if (c.kind == Constructor::Kind::True || c.kind == Constructor::Kind::False) {
                if (head->type.kind() == VariableType::Bool &&
                    static_cast<bool>(head->value.toIkiBool()) == (c.kind == Constructor::Kind::True)) {
                    cover.kind = Cover::Kind::Full;
                }
            }
            else if (c.kind == Constructor::Kind::EnumValue) {
                if (head->type == c.type && head->value.toIkiInt64() == c.enumValue) {
                    cover.kind = Cover::Kind::Full;
                }
            }
            else if (c.kind == Constructor::Kind::Opaque && head->type == c.type) {
                cover.kind = Cover::Kind::Partial;
                cover.part = Part{head->type, head->value};
            }

            break;
        case PatternNode::Kind::Tuple:
            if (c.kind == Constructor::Kind::Tuple && c.arguments.size() == head->elements.size() &&
                isAssignable(head->type, c.type)) {
                cover.kind = Cover::Kind::Full;

                for (const auto& element : head->elements) {
                    cover.arguments.push_back(&element);
                }
            }

            break;
        case PatternNode::Kind::Variant:
            if (c.kind == Constructor::Kind::Variant && c.type == head->type &&
                c.arguments.size() == head->elements.size()) {
                cover.kind = Cover::Kind::Full;

                for (const auto& element : head->elements) {
                    cover.arguments.push_back(&element);
                }
            }

            break;
        default:
            break;
    }

    return cover;
}

std::vector<Coverage::Row> Coverage::expandRows(const std::vector<Row>& rows)
{
    std::vector<Row> result;

    for (const auto& row : rows) {
        if (!row.empty() && row.front() && row.front()->kind == PatternNode::Kind::Alternatives) {
            std::vector<Row> alternatives;

            for (const auto& element : row.front()->elements) {
                Row alternative = row;
                alternative.front() = &element;
                alternatives.push_back(std::move(alternative));
            }

            auto expanded = expandRows(alternatives);
            result.insert(result.end(), expanded.begin(), expanded.end());
        }
        else {
            result.push_back(row);
        }
    }

    return result;
}

bool Coverage::mentioned(const std::vector<Row>& rows, const Constructor& c)
{
    return std::any_of(rows.begin(), rows.end(), [&c](const Row& row) {
        return !isAny(row.front()) && covers(row.front(), c).kind != Cover::Kind::No;
    });
}

std::vector<Coverage::Row> Coverage::specialize(const std::vector<Row>& rows, const Constructor& c, const Part* part)
{
    std::vector<Row> result;

    for (const auto& row : rows) {
        const auto cover = covers(row.front(), c);

        if (cover.kind == Cover::Kind::Full) {
            Row next = cover.arguments;
            next.insert(next.end(), row.begin() + 1, row.end());
            result.push_back(std::move(next));
        }
        else if (cover.kind == Cover::Kind::Partial && part && cover.part.contains(*part)) {
            Row next(c.arguments.size(), nullptr);
            next.insert(next.end(), row.begin() + 1, row.end());
            result.push_back(std::move(next));
        }
    }

    return result;
}

std::vector<Coverage::Row> Coverage::defaultRows(const std::vector<Row>& rows)
{
    std::vector<Row> result;

    for (const auto& row : rows) {
        if (isAny(row.front())) {
            result.emplace_back(row.begin() + 1, row.end());
        }
    }

    return result;
}

} // namespace ikizama::core::compiler
