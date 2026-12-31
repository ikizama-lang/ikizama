#pragma once

// The patterns of a `match` analyzed (T32a: matchanalysis.cpp), and the coverage of the values by them.
#include <ikizama/core/compiler/expressionanalyzer.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::core::compiler {

using namespace common;

// A pattern analyzed against the type of the values it matches (its column).
struct ExpressionAnalyzer::PatternNode
{
    enum class Kind {
        // Any value (`_`, a name).
        Any,
        // A value of `type` (`int`, `n : int`, `Dog`, `Shape::Circle` without its fields).
        Type,
        // A value equal to `value`, of type `type` (`0`, `"yes"`, `true`, `Color::Red`, a constant).
        Value,
        // A tuple of `type` (the tuples of the column with as many elements), its elements matched by the elements.
        Tuple,
        // A value of the variant `type`, its fields (in the order of the declaration) matched by the elements.
        Variant,
        Alternatives,
        // A pattern with an error (reported): its names are still given, without a type.
        Error
    };
    Kind kind = Kind::Any;
    const MatchPattern* source = nullptr;
    // A name given to the value (Any, Type) and its type (empty: unknown).
    std::shared_ptr<Token> name;
    std::optional<Type> nameType;
    Type type;
    Variant value;
    // A value of the column can be of another type than `type`: its type is tested first.
    bool tested = false;
    // The type of the values matched (empty: unknown).
    std::optional<Type> matched;
    std::vector<PatternNode> elements;
};

using PatternNode = ExpressionAnalyzer::PatternNode;

// The part of a column that a type test matches: the column when the type contains it, else the members of each that
// the other contains (empty: none).
std::optional<Type> overlap(const Type& tested, const Type& column);

// The coverage of the values by patterns: the algorithm of the usefulness of a pattern (L. Maranget, "Warnings for
// pattern matching", 2007), on the constructors of the types: a union is its members; a `bool` is `true` and `false`;
// an enum its values; an enum with data its variants (with their fields); a tuple one constructor (with its elements);
// `none` one; every other type one that only `_` or a type covers (a literal of an `int` or a subclass covers a part of
// it, never all; T32c: a part covers the parts inside it, `Mammal` the one of `Dog`).
class Coverage
{
public:
    explicit Coverage(const EnumTable* enums) : m_enums(enums)
    {
    }

    struct Constructor
    {
        enum class Kind {
            True,
            False,
            None,
            EnumValue,
            Variant,
            Tuple,
            Opaque
        };
        Kind kind = Kind::Opaque;
        Type type;
        std::vector<Type> arguments;
        ikiint64_t enumValue = 0;
        // EnumValue, Variant: `Color::Red`; Opaque: the name of the type.
        std::string text;
        // Variant: the names of the fields (empty for the fields by position).
        std::vector<std::string> fieldNames;
        // One of several members of a union (an opaque constructor is then shown by its type, else as `_`).
        bool inUnion = false;
    };

    // A row of patterns, one per column; nullptr is `_`.
    using Row = std::vector<const PatternNode*>;

    struct Witness
    {
        std::optional<Constructor> constructor;
        std::vector<Witness> arguments;

        [[nodiscard]] std::string text() const
        {
            if (!constructor) {
                return "_";
            }

            const auto& c = *constructor;
            std::vector<std::string> texts;

            for (const auto& argument : arguments) {
                texts.push_back(argument.text());
            }

            const auto all = [&](bool named) {
                std::string result;

                for (std::size_t i = 0; i < texts.size(); ++i) {
                    if (named && texts[i] == "_") {
                        continue;
                    }

                    if (!result.empty()) {
                        result += ", ";
                    }

                    result += (named ? c.fieldNames[i] + ": " : std::string()) + texts[i];
                }

                return result;
            };

            switch (c.kind) {
                case Constructor::Kind::True:
                    return "true";
                case Constructor::Kind::False:
                    return "false";
                case Constructor::Kind::None:
                    return "none";
                case Constructor::Kind::EnumValue:
                    return c.text;
                case Constructor::Kind::Opaque:
                    return c.inUnion ? c.text : "_";
                case Constructor::Kind::Tuple:
                    return "(" + all(false) + ")";
                case Constructor::Kind::Variant: {
                    if (std::all_of(texts.begin(), texts.end(), [](const std::string& t) { return t == "_"; })) {
                        return c.text;
                    }

                    const bool named = !c.fieldNames.empty() && !c.fieldNames.front().empty();
                    return named ? c.text + " { " + all(true) + " }" : c.text + "(" + all(false) + ")";
                }
            }

            return "_";
        }
    };

    // Whether a value matches q and none of the rows (every type has the type of its column).
    [[nodiscard]] bool useful(const std::vector<Row>& rows, const Row& q, const std::vector<Type>& types);

    // The values that match none of the rows, at most limit of them (or one more, to tell that there are more).
    [[nodiscard]] std::vector<std::vector<Witness>> missing(const std::vector<Row>& rows,
                                                            const std::vector<Type>& types,
                                                            std::size_t limit);

private:
    // T32c: the part of a constructor that a pattern matches: the values of a type (a subclass, a narrower tuple), or
    // one value (a literal).
    struct Part
    {
        Type type;
        std::optional<Variant> value;

        // Whether every value of other is in this part.
        [[nodiscard]] bool contains(const Part& other) const
        {
            if (value) {
                return other.value && type == other.type && value->toString() == other.value->toString();
            }

            return isAssignable(type, other.type);
        }
    };

    struct Cover
    {
        enum class Kind {
            No,
            Full,
            Partial
        };
        Kind kind = Kind::No;
        std::vector<const PatternNode*> arguments;
        // Partial: what the pattern matches of the constructor.
        Part part;
    };

    static bool isAny(const PatternNode* node);
    std::vector<Constructor> constructorsOf(const Type& type) const;
    static Cover covers(const PatternNode* head, const Constructor& c);

    // The rows with their alternatives at the head as rows of their own.
    static std::vector<Row> expandRows(const std::vector<Row>& rows);
    static bool mentioned(const std::vector<Row>& rows, const Constructor& c);

    // The rows for the values of constructor c (part: of a part of it, matched by the patterns whose part contains it).
    static std::vector<Row> specialize(const std::vector<Row>& rows, const Constructor& c, const Part* part);
    static std::vector<Row> defaultRows(const std::vector<Row>& rows);

    const EnumTable* m_enums;
};

} // namespace ikizama::core::compiler
