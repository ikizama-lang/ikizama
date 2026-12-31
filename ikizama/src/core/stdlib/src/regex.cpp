// The `regex` module of the standard library (T44): docs/stdlib.md. The regular expressions of ICU as two immutable classes,
// `regex::Regex` and `regex::Match`. The engine is in common/regex.h; the positions here count characters (code points).

#include "support.h"

#include <ikizama/core/common/formatting.h>
#include <ikizama/core/common/regex.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

// The code of the `error` of a text that is not a regular expression.
constexpr const char* INVALID_REGEX = "E0531";
// A search that needs too much memory.
constexpr const char* TOO_COMPLEX = "E0532";
// What a step of the engine (RegexSearch::STEP_ATTEMPTS attempts) counts for the step limit of the program: about the loop
// iterations that take the same time.
constexpr std::size_t STEPS = 1000;

struct RegexData
{
    std::shared_ptr<const Regex> regex;
};

struct MatchData
{
    std::shared_ptr<const Regex> regex;
    // In characters.
    ikiint64_t start = 0;
    ikiint64_t end = 0;
    // The whole match, then the groups.
    std::vector<std::optional<std::string>> groups;
};

const std::shared_ptr<const Regex>& regexOf(const Constant& c)
{
    return hostData<RegexData>(c)->regex;
}

const MatchData& matchOf(const Constant& c)
{
    return *hostData<MatchData>(c);
}

RegexOptions optionsOf(Args args)
{
    return {.ignoreCase = asBool(args[1]), .multiline = asBool(args[2]), .dotAll = asBool(args[3])};
}

// "\"(a\" is not a regular expression: a parenthesis without the other one (at the index 0)".
std::string problemMessage(const RawString& pattern, const RegexProblem& problem)
{
    const auto character = icu::UnicodeString::fromUTF8(pattern).countChar32(0, problem.offset);
    return quote(pattern) + " is not a regular expression: " + problem.message + " (at the index " +
           std::to_string(character) + ")";
}

// The matches of an expression in a text, with their positions in characters.
class Search
{
public:
    Search(NativeContext& context, const Constant& regex, const RawString& text)
        : m_regex(regexOf(regex))
        , m_search(m_regex, text, [&context] { context.countSteps(STEPS); })
    {
    }

    [[nodiscard]] bool find()
    {
        return checked([&] { return m_search.find(); });
    }

    [[nodiscard]] bool matches()
    {
        return checked([&] { return m_search.matches(); });
    }

    // From a character of the text.
    [[nodiscard]] bool findFrom(ikiint64_t character)
    {
        const auto& text = m_search.text();
        const auto length = ikiint64_t{text.countChar32()};

        if (character < 0 || character > length) {
            invalidArgument("regex::Regex::find: the start " + std::to_string(character) +
                            " is outside of a string of " + std::to_string(length) + " character(s)");
        }

        const auto position = text.moveIndex32(0, static_cast<std::int32_t>(character));
        return checked([&] { return m_search.findFrom(position); });
    }

    // The last match; the matches are asked in their order.
    [[nodiscard]] MatchData match()
    {
        MatchData data;
        data.regex = m_regex;
        data.start = characterAt(m_search.start());
        data.end = characterAt(m_search.end());
        data.groups.reserve(static_cast<std::size_t>(m_regex->groupCount()) + 1);

        for (std::int32_t i = 0; i <= m_regex->groupCount(); ++i) {
            data.groups.push_back(m_search.group(i));
        }

        return data;
    }

    [[nodiscard]] const RegexSearch& engine() const
    {
        return m_search;
    }

private:
    std::shared_ptr<const Regex> m_regex;
    RegexSearch m_search;
    // The last position asked, in UTF-16 code units and in characters.
    std::int32_t m_position = 0;
    ikiint64_t m_character = 0;

    template <typename Work>
    static bool checked(const Work& work)
    {
        try {
            return work();
        } catch (const RegexTooComplex& e) {
            throw NativeError(TOO_COMPLEX, std::string("regex: ") + e.what());
        }
    }

    ikiint64_t characterAt(std::int32_t position)
    {
        m_character += m_search.text().countChar32(m_position, position - m_position);
        m_position = position;
        return m_character;
    }
};

Constant makeMatch(NativeContext& context, const NativeClass& klass, MatchData data)
{
    return context.makeInstance(klass, std::make_shared<MatchData>(std::move(data)));
}

// T82: how many parts or replacements (`none`: no limit), as `strings::split` and `strings::replace` take them.
std::uint64_t limitOf(const char* method, const char* what, const Constant& value, ikiint64_t least)
{
    if (isNone(value)) {
        return std::numeric_limits<std::uint64_t>::max();
    }

    if (asInt(value) < least) {
        invalidArgument(std::string("regex::Regex::") + method + ": the " + what + " " + std::to_string(asInt(value)) +
                        " is less than " + std::to_string(least));
    }

    return static_cast<std::uint64_t>(asInt(value));
}

// Calls replacement(out) for each of the first count matches, between the parts of the text that stay.
template <typename Replacement>
Constant replaceMatches(NativeContext& context, Search& search, std::uint64_t count, const Replacement& replacement)
{
    const auto& engine = search.engine();
    RawString out;
    std::int32_t last = 0;
    const auto keep = [&](std::int32_t end) {
        out += engine.text(last, end);

        if (out.size() > MAX_STRING_BYTES) {
            invalidArgument("regex::Regex::replace: the result would be longer than " +
                            std::to_string(MAX_STRING_BYTES) + " bytes");
        }
    };

    for (; count > 0 && search.find(); --count) {
        keep(engine.start());
        last = engine.end();
        replacement(out);
    }

    keep(engine.text().length());
    return context.makeString(std::move(out));
}

Constant replace(NativeContext& context, const NativeClass& matchClass, Args args)
{
    Search search(context, args[0], asString(args[1]));
    const auto& with = args[2];
    const auto count = limitOf("replace", "count", args[3], 0);

    if (with.p.data.as.ikiObject->type() != IkiObjectType::RawString) {
        return replaceMatches(context, search, count, [&](RawString& out) {
            const Constant match[] = {makeMatch(context, matchClass, search.match())};
            out += asString(context.callFunction(with, match, STRING));
        });
    }

    const auto parsed = RegexReplacement::parse(asString(with), *regexOf(args[0]));

    if (const auto* problem = std::get_if<std::string>(&parsed)) {
        invalidArgument("regex::Regex::replace: " + quote(asString(with)) + ": " + *problem);
    }

    return replaceMatches(context, search, count, [&](RawString& out) {
        std::get<RegexReplacement>(parsed).append(out, search.engine());
    });
}

Constant split(NativeContext& context, Args args)
{
    Search search(context, args[0], asString(args[1]));
    const auto& engine = search.engine();
    const auto length = engine.text().length();
    // At most as many parts, the last one with the rest of the text.
    const auto limit = limitOf("split", "limit", args[2], 1);
    std::vector<RawString> parts;
    std::int32_t last = 0;

    while (parts.size() + 1 < limit && search.find()) {
        const auto start = engine.start();
        const auto end = engine.end();

        // An empty match separates two characters, not a character from the start or the end of the text.
        if (start == end && (start == 0 || end == length)) {
            continue;
        }

        parts.push_back(engine.text(last, start));
        last = end;
    }

    parts.push_back(engine.text(last, length));
    return makeStringList(context, parts);
}

// The group of a match by its number or by its name.
const std::optional<std::string>& groupOf(const MatchData& match, const Constant& group)
{
    const auto count = match.regex->groupCount();

    if (isInt(group)) {
        const auto number = asInt(group);

        if (number < 0 || number > count) {
            invalidArgument("regex::Match::group: there is no group " + std::to_string(number) + ": the pattern has " +
                            std::to_string(count) + " group(s)");
        }

        return match.groups[static_cast<std::size_t>(number)];
    }

    const auto number = match.regex->groupNumber(asString(group));

    if (!number) {
        invalidArgument("regex::Match::group: no group of the pattern is called " + quote(asString(group)));
    }

    return match.groups[static_cast<std::size_t>(*number)];
}

Constant textOrNone(NativeContext& context, const std::optional<std::string>& text)
{
    return text ? context.makeString(*text) : none();
}

void addMatch(NativeClass& klass)
{
    klass.property(
        "text",
        STRING,
        [](NativeContext& context, Args args) { return context.makeString(*matchOf(args[0]).groups[0]); },
        {},
        "The part of the text that matches.");
    klass.property(
        "start",
        INT,
        [](NativeContext&, Args args) { return scalar(matchOf(args[0]).start); },
        {},
        "The index of its first character in the text.");
    klass.property(
        "end",
        INT,
        [](NativeContext&, Args args) { return scalar(matchOf(args[0]).end); },
        {},
        "The index of the character after its last one.");
    klass.method(
        "group",
        fn({Type::unionOf({INT, STRING})}, OPTIONAL_STRING),
        [](NativeContext& context, Args args) { return textOrNone(context, groupOf(matchOf(args[0]), args[1])); },
        {"group"});
    klass.method("groups", fn({}, Type::list(OPTIONAL_STRING)), [](NativeContext& context, Args args) {
        const auto& groups = matchOf(args[0]).groups;
        std::vector<Constant> items;
        items.reserve(groups.size() - 1);

        for (std::size_t i = 1; i < groups.size(); ++i) {
            items.push_back(textOrNone(context, groups[i]));
        }

        return context.makeList(std::move(items));
    });
    klass.method("toString", fn({}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(*matchOf(args[0]).groups[0]);
    });
    klass.implements(TypeConstraint::Printable);
    klass.immutable();
    klass.document("group",
                   "The text of a group of the pattern, by its number (from 1; 0 is the whole match) or by its name; "
                   "`none` when the group took no part in the match.");
    klass.document("groups", "The texts of all the groups, from the group 1.");
    klass.document("toString", "Its `text`.");
}

void addMaking(NativeClass& klass)
{
    const auto parameters = [](bool checked) {
        std::vector<NativeParameter> list{{"pattern"},
                                          {"ignoreCase", Variant(ikibool_t{false})},
                                          {"multiline", Variant(ikibool_t{false})},
                                          {"dotAll", Variant(ikibool_t{false})}};
        list[0].regex = checked;
        return list;
    };
    const auto make = [&klass](NativeContext& context, std::shared_ptr<const Regex> regex) {
        return context.makeInstance(klass, std::make_shared<RegexData>(RegexData{std::move(regex)}));
    };
    klass.constructor(
        {STRING, BOOL, BOOL, BOOL},
        [make](NativeContext& context, Args args) {
            auto compiled = Regex::compile(asString(args[0]), optionsOf(args));

            if (const auto* problem = std::get_if<RegexProblem>(&compiled)) {
                invalidArgument("regex::Regex: " + problemMessage(asString(args[0]), *problem));
            }

            return make(context, std::get<std::shared_ptr<const Regex>>(std::move(compiled)));
        },
        parameters(true));
    klass.staticFunction(
        "parse",
        fn({STRING, BOOL, BOOL, BOOL}, orError(klass.type())),
        [make](NativeContext& context, Args args) {
            auto compiled = Regex::compile(asString(args[0]), optionsOf(args));

            if (const auto* problem = std::get_if<RegexProblem>(&compiled)) {
                return context.makeError(INVALID_REGEX, problemMessage(asString(args[0]), *problem));
            }

            return make(context, std::get<std::shared_ptr<const Regex>>(std::move(compiled)));
        },
        parameters(false));
    klass.document(
        "init",
        "The regular expression of a pattern, best written as a raw string (`r\"\\d+\"`). `ignoreCase`: upper "
        "and lower case are the same; `multiline`: `^` and `$` are also the start and the end of each line; "
        "`dotAll`: `.` is also a line break.");
    klass.document(
        "parse",
        "As `regex::Regex(...)`, for a pattern that comes from outside the program: the `error` E0531 when it is "
        "not a regular expression.");
}

void addRegex(NativeClass& klass, const NativeClass& matchClass)
{
    const auto optionalMatch = Type::unionOf({matchClass.type(), NONE});
    klass.property(
        "pattern",
        STRING,
        [](NativeContext& context, Args args) { return context.makeString(regexOf(args[0])->text()); },
        {},
        "The pattern, as it was written.");
    klass.property(
        "groupCount",
        INT,
        [](NativeContext&, Args args) { return scalar(ikiint64_t{regexOf(args[0])->groupCount()}); },
        {},
        "The number of its groups in parentheses.");
    klass.method("contains",
                 fn({STRING}, BOOL),
                 [](NativeContext& context, Args args) {
                     return scalar(ikibool_t{Search(context, args[0], asString(args[1])).find()});
                 },
                 {"text"});
    klass.method("matches",
                 fn({STRING}, BOOL),
                 [](NativeContext& context, Args args) {
                     return scalar(ikibool_t{Search(context, args[0], asString(args[1])).matches()});
                 },
                 {"text"});
    klass.method("find",
                 fn({STRING, INT}, optionalMatch),
                 [&matchClass](NativeContext& context, Args args) {
                     Search search(context, args[0], asString(args[1]));
                     return search.findFrom(asInt(args[2])) ? makeMatch(context, matchClass, search.match()) : none();
                 },
                 {"text", {"from", Variant(ikiint64_t{0})}});
    klass.method(
        "findAll",
        fn({STRING}, Type::list(matchClass.type())),
        [&matchClass](NativeContext& context, Args args) {
            Search search(context, args[0], asString(args[1]));
            std::vector<Constant> matches;

            while (search.find()) {
                if (static_cast<ikiint64_t>(matches.size()) == MAX_LIST_LENGTH) {
                    invalidArgument("regex::Regex::findAll: more than " + std::to_string(MAX_LIST_LENGTH) + " matches");
                }

                matches.push_back(makeMatch(context, matchClass, search.match()));
            }

            return context.makeList(std::move(matches));
        },
        {"text"});
    klass.method("replace",
                 fn({STRING, Type::unionOf({STRING, fn({matchClass.type()}, STRING)}), OPTIONAL_INT}, STRING),
                 [&matchClass](NativeContext& context, Args args) { return replace(context, matchClass, args); },
                 {"text", "with", {"count", Variant()}});
    klass.method("split", fn({STRING, OPTIONAL_INT}, STRING_LIST), split, {"text", {"limit", Variant()}});
    klass.method("toString", fn({}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(regexOf(args[0])->text());
    });
    klass.implements(TypeConstraint::Printable);
    klass.immutable();
    klass.document("contains", "Whether a part of the text matches.");
    klass.document("matches", "Whether the whole text matches.");
    klass.document("find", "The first match that starts at the character `from` or after it, or `none`.");
    klass.document("findAll", "Every match, from the first; they do not overlap.");
    klass.document(
        "replace",
        "The text with every match replaced: by a text, where `$1` is a group, `${name}` a group by its name, "
        "`$0` the whole match and `$$` a `$`; or by what a function gives for the match. Only the first `count` ones, "
        "when given.");
    klass.document(
        "split",
        "The parts of the text between the matches; at most `limit` ones, when given, the last with the rest.");
    klass.document("toString", "Its `pattern`.");
}

} // namespace

void ikizama::core::stdlib::support::addRegex(NativeRegistry& registry)
{
    auto& module = registry.module("regex");
    auto& match = module.addClass("Match");
    module.document("Match", "A part of a text that matches a regular expression, with its groups.");
    addMatch(match);
    auto& klass = module.addClass("Regex");
    module.document(
        "Regex",
        "A regular expression (the syntax of ICU, close to the one of Perl and Java), made once and used on "
        "any number of texts: `regex::Regex(r\"\\d+\").findAll(text)`.");
    addMaking(klass);
    ::addRegex(klass, match);
    module.add("escape",
               fn({STRING}, STRING),
               [](NativeContext& context, Args args) { return context.makeString(escapeRegex(asString(args[0]))); },
               {"text"});
    module.document("escape",
                    "The pattern that matches exactly this text: a `\\` before the characters that mean something in a "
                    "pattern.");
}
