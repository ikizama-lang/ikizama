// The `strings` module of the standard library (T27, T44a): docs/stdlib.md. The strings are UTF-8; the indexes and
// lengths count characters (code points).

#include "support.h"

#include <ikizama/core/common/formatting.h>
#include <ikizama/core/common/variant.h>

#include <unicode/coll.h>
#include <unicode/locid.h>
#include <unicode/uchar.h>
#include <unicode/stringoptions.h>
#include <unicode/unistr.h>

#include <charconv>
#include <cmath>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <sstream>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

std::string ikizama::core::stdlib::support::quote(const RawString& text)
{
    constexpr std::size_t MAX = 40;

    if (formatting::codePointCount(text) <= static_cast<std::int64_t>(MAX)) {
        return "\"" + text + "\"";
    }

    std::size_t end = 0;

    for (std::size_t count = 0; count < MAX && end < text.size(); ++end) {
        if ((static_cast<unsigned char>(text[end]) & 0xC0) != 0x80) {
            ++count;
        }
    }

    while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
        ++end;
    }

    return "\"" + text.substr(0, end) + "...\"";
}

icu::Locale ikizama::core::stdlib::support::localeOf(const std::string& function, const RawString& tag)
{
    UErrorCode status = U_ZERO_ERROR;
    auto locale = icu::Locale::forLanguageTag(tag, status);

    if (U_FAILURE(status) || tag.empty() || locale.isBogus()) {
        invalidArgument(function + ": " + quote(tag) + " is not a language tag (e.g. \"en\", \"tr\", \"ja-JP\")");
    }

    return locale;
}

namespace {

// Number of characters (code points) of a UTF-8 string.
ikiint64_t characterCount(const RawString& text)
{
    return formatting::codePointCount(text);
}

// Byte offset of the character with the given index (index <= characterCount(text)).
std::size_t byteOffset(const RawString& text, ikiint64_t index)
{
    std::size_t offset = 0;

    while (offset < text.size()) {
        if ((static_cast<unsigned char>(text[offset]) & 0xC0) != 0x80) {
            if (index == 0) {
                return offset;
            }

            --index;
        }

        ++offset;
    }

    return offset;
}

// The UTF-8 bytes of the character that starts at offset.
std::size_t characterLength(const RawString& text, std::size_t offset)
{
    auto end = offset + 1;

    while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
        ++end;
    }

    return end - offset;
}

icu::UnicodeString toIcu(const RawString& text)
{
    return icu::UnicodeString::fromUTF8(text);
}

RawString fromIcu(const icu::UnicodeString& text)
{
    RawString out;
    text.toUTF8String(out);
    return out;
}

// The collator of a language, made once per thread.
icu::Collator& collatorOf(const RawString& tag)
{
    thread_local std::map<RawString, std::unique_ptr<icu::Collator>> collators;
    auto& collator = collators[tag];

    if (!collator) {
        UErrorCode status = U_ZERO_ERROR;
        collator.reset(icu::Collator::createInstance(localeOf("strings::compare", tag), status));

        if (U_FAILURE(status) || !collator) {
            collators.erase(tag);
            throw NativeError("E0508", "strings::compare: no collation for " + quote(tag));
        }
    }

    return *collator;
}

ikiint64_t sign(int value)
{
    return value < 0 ? -1 : value > 0 ? 1 : 0;
}

// The index (in characters) of the first needle at or after the character from, -1 when there is none.
ikiint64_t findFrom(const RawString& text, const RawString& needle, ikiint64_t from)
{
    const auto length = characterCount(text);

    if (from < 0 || from > length) {
        invalidArgument("strings::find: the start " + std::to_string(from) + " is outside of a string of " +
                        std::to_string(length) + " character(s)");
    }

    const auto position = text.find(needle, byteOffset(text, from));
    return position == RawString::npos ? -1 : characterCount(text.substr(0, position));
}

bool isSpace(UChar32 c)
{
    return u_isUWhiteSpace(c);
}

RawString trim(const RawString& text, bool start, bool end)
{
    const auto unicode = toIcu(text);
    int32_t first = 0;
    int32_t last = unicode.length();

    while (start && first < last && isSpace(unicode.char32At(first))) {
        first = unicode.moveIndex32(first, 1);
    }

    while (end && last > first && isSpace(unicode.char32At(unicode.moveIndex32(last, -1)))) {
        last = unicode.moveIndex32(last, -1);
    }

    return fromIcu(icu::UnicodeString(unicode, first, last - first));
}

// T82: the base of the digits of an int.
int checkBase(const char* function, ikiint64_t base)
{
    if (base < 2 || base > 36) {
        invalidArgument(std::string("strings::") + function + ": the base " + std::to_string(base) +
                        " is not between 2 and 36");
    }

    return static_cast<int>(base);
}

// T82: how many parts or replacements (`none`: no limit).
std::uint64_t limitOf(const char* function, const char* what, const Constant& value, ikiint64_t least)
{
    if (isNone(value)) {
        return std::numeric_limits<std::uint64_t>::max();
    }

    if (asInt(value) < least) {
        invalidArgument(std::string("strings::") + function + ": the " + what + " " + std::to_string(asInt(value)) +
                        " is less than " + std::to_string(least));
    }

    return static_cast<std::uint64_t>(asInt(value));
}

// T82: whether every character of a non-empty text has a property.
bool everyCharacter(const RawString& text, bool (*property)(UChar32))
{
    const auto unicode = toIcu(text);

    for (int32_t i = 0; i < unicode.length(); i = unicode.moveIndex32(i, 1)) {
        if (!property(unicode.char32At(i))) {
            return false;
        }
    }

    return !unicode.isEmpty();
}

void checkLength(const char* function, std::size_t bytes)
{
    if (bytes > MAX_STRING_BYTES) {
        invalidArgument(std::string("strings::") + function + ": the result would be longer than " +
                        std::to_string(MAX_STRING_BYTES) + " bytes");
    }
}

RawString applyTemplate(const RawString& text, const std::function<Variant(const std::string&)>& value)
{
    try {
        return formatting::formatTemplate(text, value);
    } catch (const formatting::FormatError& error) {
        invalidArgument(std::string("strings::format: ") + error.what());
    }
}

} // namespace

void ikizama::core::stdlib::support::addStrings(NativeRegistry& registry)
{
    auto& strings = registry.module("strings");
    strings.add("length", fn({STRING}, INT), [](NativeContext&, Args args) {
        return scalar(characterCount(asString(args[0])));
    });
    strings.add("substring", fn({STRING, INT, OPTIONAL_INT}, STRING), [](NativeContext& context, Args args) {
        const auto& text = asString(args[0]);
        const auto start = asInt(args[1]);
        const auto length = characterCount(text);

        // T82: without a count, up to the end.
        if (isNone(args[2])) {
            if (start < 0 || start > length) {
                invalidArgument("strings::substring: the start " + std::to_string(start) +
                                " is outside of a string of " + std::to_string(length) + " character(s)");
            }

            return context.makeString(text.substr(byteOffset(text, start)));
        }

        const auto count = asInt(args[2]);

        if (start < 0 || count < 0 || start > length || count > length - start) {
            invalidArgument("strings::substring: the range " + std::to_string(start) + ".." + std::to_string(start) +
                            "+" + std::to_string(count) + " is outside of a string of " + std::to_string(length) +
                            " character(s)");
        }

        const auto from = byteOffset(text, start);
        const auto to = byteOffset(text, start + count);
        return context.makeString(text.substr(from, to - from));
    });

    for (const auto& type : {NONE, BOOL, INT, REAL}) {
        strings.add("toString", fn({type}, STRING), [](NativeContext& context, Args args) {
            return context.makeString(Variant::fromConstant(args[0]).toString());
        });
    }

    // T33a: the text itself, so that the printable values (unions, a `T : printable`) are converted through it.
    strings.add("toString", fn({STRING}, STRING), [](NativeContext&, Args args) { return args[0]; });
    strings.convertToText("toString", fn({STRING}, STRING));
    // T65: the bytes of the text in UTF-8 (`s.toBytes()`).
    strings.add("toBytes", fn({STRING}, Type(VariableType::Bytes)), [](NativeContext& context, Args args) {
        return context.makeBytes(asString(args[0]));
    });
    // T82: in a base from 2 to 36 (without a prefix); `parseIntOrNone` gives `none` for what is not an int.
    strings.add("parseInt",
                fn({STRING, INT}, INT),
                [](NativeContext&, Args args) {
                    const auto& text = asString(args[0]);
                    const auto base = checkBase("parseInt", asInt(args[1]));
                    bool outOfRange = false;
                    const auto value = parseInteger(text, outOfRange, base);

                    if (!value) {
                        invalidArgument("strings::parseInt: " + quote(text) + " is not " +
                                        (outOfRange ? "in the range of `int`" : "an integer") +
                                        (base == 10 ? "" : " in base " + std::to_string(base)));
                    }

                    return scalar(*value);
                },
                {"text", {"base", Variant(ikiint64_t{10})}});
    strings.add("parseIntOrNone",
                fn({STRING, INT}, OPTIONAL_INT),
                [](NativeContext&, Args args) {
                    bool outOfRange = false;
                    const auto value =
                        parseInteger(asString(args[0]), outOfRange, checkBase("parseIntOrNone", asInt(args[1])));
                    return value ? scalar(*value) : none();
                },
                {"text", {"base", Variant(ikiint64_t{10})}});
    strings.add("parseRealOrNone",
                fn({STRING}, OPTIONAL_REAL),
                [](NativeContext&, Args args) {
                    bool outOfRange = false;
                    const auto value = parseNumber(asString(args[0]), outOfRange);
                    return value ? scalar(*value) : none();
                },
                {"text"});
    // T82: the digits of an int in a base, the opposite of `parseInt(text, base)`.
    strings.add("toBase",
                fn({INT, INT}, STRING),
                [](NativeContext& context, Args args) {
                    char buffer[72];
                    const auto [end, error] = std::to_chars(
                        buffer, buffer + sizeof(buffer), asInt(args[0]), checkBase("toBase", asInt(args[1])));
                    return context.makeString(RawString(buffer, end));
                },
                {"n", "base"});
    // T44a: a real written like the literals of the language, with an optional sign and exponent: `-1.5`, `2`,
    // `3e-2`; no spaces, no `inf` or `nan`.
    strings.add("parseReal", fn({STRING}, REAL), [](NativeContext&, Args args) {
        const auto& text = asString(args[0]);
        bool outOfRange = false;
        const auto value = parseNumber(text, outOfRange);

        if (!value) {
            invalidArgument("strings::parseReal: " + quote(text) +
                            (outOfRange ? " is out of the range of `real`" : " is not a number"));
        }

        return scalar(*value);
    });

    strings.add("split", fn({STRING, STRING, OPTIONAL_INT}, STRING_LIST), [](NativeContext& context, Args args) {
        const auto& text = asString(args[0]);
        const auto& separator = asString(args[1]);
        // T82: at most as many parts, the last one with the rest of the text.
        const auto limit = limitOf("split", "limit", args[2], 1);

        if (separator.empty()) {
            invalidArgument(
                "strings::split: the separator is empty (strings::characters splits a string into its "
                "characters)");
        }

        std::vector<RawString> parts;
        std::size_t start = 0;

        while (true) {
            const auto position = parts.size() + 1 < limit ? text.find(separator, start) : RawString::npos;

            if (position == RawString::npos) {
                parts.push_back(text.substr(start));
                break;
            }

            parts.push_back(text.substr(start, position - start));
            start = position + separator.size();
        }

        return makeStringList(context, parts);
    });
    // T33b: also the values of a `T : printable`, by their text (as `io::print` writes them).
    const NativeImplementation join = [](NativeContext& context, Args args) {
        const auto& items = asList(args[0]);
        const auto& separator = asString(args[1]);
        RawString out;

        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i > 0) {
                out += separator;
            }

            out += context.printableValue(items[i]).toString();
            checkLength("join", out.size());
        }

        return context.makeString(std::move(out));
    };
    const auto element = Type::typeParameter("T", "T", TypeConstraint::Printable);
    strings.add("join", fn({STRING_LIST, STRING}, STRING), join);
    strings.add("join", Type::genericFunction({element}, {Type::list(element), STRING}, STRING), join);
    strings.add("characters", fn({STRING}, STRING_LIST), [](NativeContext& context, Args args) {
        const auto& text = asString(args[0]);
        std::vector<RawString> characters;

        for (std::size_t offset = 0; offset < text.size();) {
            const auto length = characterLength(text, offset);
            characters.push_back(text.substr(offset, length));
            offset += length;
        }

        return makeStringList(context, characters);
    });
    strings.add("find",
                fn({STRING, STRING, INT}, INT),
                [](NativeContext&, Args args) {
                    return scalar(findFrom(asString(args[0]), asString(args[1]), asInt(args[2])));
                },
                {"text", "needle", {"from", Variant(ikiint64_t{0})}});
    strings.add("contains", fn({STRING, STRING}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(asString(args[0]).find(asString(args[1])) != RawString::npos));
    });
    strings.add("startsWith", fn({STRING, STRING}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(asString(args[0]).starts_with(asString(args[1]))));
    });
    strings.add("endsWith", fn({STRING, STRING}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(asString(args[0]).ends_with(asString(args[1]))));
    });
    strings.add("replace", fn({STRING, STRING, STRING, OPTIONAL_INT}, STRING), [](NativeContext& context, Args args) {
        const auto& text = asString(args[0]);
        const auto& from = asString(args[1]);
        const auto& to = asString(args[2]);
        // T82: only the first ones.
        auto left = limitOf("replace", "count", args[3], 0);

        if (from.empty()) {
            invalidArgument("strings::replace: the text to replace is empty");
        }

        RawString out;
        std::size_t start = 0;

        while (true) {
            const auto position = left > 0 ? text.find(from, start) : RawString::npos;

            if (position == RawString::npos) {
                out.append(text, start);
                break;
            }

            out.append(text, start, position - start);
            out += to;
            checkLength("replace", out.size());
            start = position + from.size();
            --left;
        }

        return context.makeString(std::move(out));
    });
    strings.add("trim", fn({STRING}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(trim(asString(args[0]), true, true));
    });
    strings.add("trimStart", fn({STRING}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(trim(asString(args[0]), true, false));
    });
    strings.add("trimEnd", fn({STRING}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(trim(asString(args[0]), false, true));
    });

    // The case of the letters (Unicode, with the rules of a language when one is given: "tr" maps `i` to `İ`).
    for (const bool upper : {true, false}) {
        const auto name = upper ? "toUpper" : "toLower";
        strings.add(name,
                    fn({STRING, OPTIONAL_STRING}, STRING),
                    [upper, name](NativeContext& context, Args args) {
                        auto text = toIcu(asString(args[0]));
                        const auto locale = isNone(args[1])
                                                ? icu::Locale::getRoot()
                                                : localeOf(std::string("strings::") + name, asString(args[1]));
                        return context.makeString(fromIcu(upper ? text.toUpper(locale) : text.toLower(locale)));
                    },
                    {"text", {"language", Variant()}});
    }

    // -1, 0 or 1: by code point, or in the order of the dictionaries of a language.
    strings.add("compare",
                fn({STRING, STRING, OPTIONAL_STRING}, INT),
                [](NativeContext&, Args args) {
                    if (isNone(args[2])) {
                        // The order of the UTF-8 bytes is the order of the code points.
                        return scalar(sign(asString(args[0]).compare(asString(args[1]))));
                    }

                    UErrorCode status = U_ZERO_ERROR;
                    const auto result =
                        collatorOf(asString(args[2])).compareUTF8(asString(args[0]), asString(args[1]), status);
                    if (U_FAILURE(status)) {
                        throw NativeError("E0508", "strings::compare: the collation failed");
                    }

                    return scalar(sign(result));
                },
                {"a", "b", {"language", Variant()}});
    // T82: more functions of the text.
    strings.add("isEmpty",
                fn({STRING}, BOOL),
                [](NativeContext&, Args args) { return scalar(static_cast<ikibool_t>(asString(args[0]).empty())); },
                {"text"});
    strings.add("isBlank",
                fn({STRING}, BOOL),
                [](NativeContext&, Args args) {
                    const auto& text = asString(args[0]);
                    return scalar(static_cast<ikibool_t>(text.empty() || everyCharacter(text, isSpace)));
                },
                {"text"});
    const std::pair<const char*, bool (*)(UChar32)> properties[] = {
        {"isLetter",
         [](UChar32 c) {
             return u_isalpha(c) != 0;
         }},
        {"isDigit",
         [](UChar32 c) {
             return u_isdigit(c) != 0;
         }},
        {"isWhitespace", isSpace},
        {"isUpper",
         [](UChar32 c) {
             return u_isUUppercase(c) != 0;
         }},
        {"isLower",
         [](UChar32 c) {
             return u_isULowercase(c) != 0;
         }},
        {"isAscii",
         [](UChar32 c) {
             return c < 0x80;
         }},
    };

    for (const auto& [name, property] : properties) {
        strings.add(name,
                    fn({STRING}, BOOL),
                    [property = property](NativeContext&, Args args) {
                        return scalar(static_cast<ikibool_t>(everyCharacter(asString(args[0]), property)));
                    },
                    {"text"});
    }

    // The lines without their ends, as `fs::readLines`: an end of line at the end of the text starts no other line.
    strings.add("lines",
                fn({STRING}, STRING_LIST),
                [](NativeContext& context, Args args) {
                    const auto& text = asString(args[0]);
                    std::vector<RawString> lines;

                    for (std::size_t start = 0; start < text.size();) {
                        const auto position = text.find('\n', start);
                        const auto next = position == RawString::npos ? text.size() : position + 1;
                        auto end = position == RawString::npos ? text.size() : position;

                        if (end > start && text[end - 1] == '\r') {
                            --end;
                        }

                        lines.push_back(text.substr(start, end - start));
                        start = next;
                    }

                    return makeStringList(context, lines);
                },
                {"text"});
    strings.add(
        "findLast",
        fn({STRING, STRING}, INT),
        [](NativeContext&, Args args) {
            const auto& text = asString(args[0]);
            const auto position = text.rfind(asString(args[1]));
            return scalar(position == RawString::npos ? ikiint64_t{-1} : characterCount(text.substr(0, position)));
        },
        {"text", "needle"});
    strings.add("count",
                fn({STRING, STRING}, INT),
                [](NativeContext&, Args args) {
                    const auto& text = asString(args[0]);
                    const auto& needle = asString(args[1]);

                    if (needle.empty()) {
                        invalidArgument("strings::count: the text to count is empty");
                    }

                    ikiint64_t count = 0;

                    for (auto position = text.find(needle); position != RawString::npos;
                         position = text.find(needle, position + needle.size())) {
                        ++count;
                    }

                    return scalar(count);
                },
                {"text", "needle"});

    for (const bool atStart : {true, false}) {
        const auto name = atStart ? "padStart" : "padEnd";
        strings.add(name,
                    fn({STRING, INT, STRING}, STRING),
                    [atStart, name](NativeContext& context, Args args) {
                        const auto& text = asString(args[0]);
                        const auto& fill = asString(args[2]);

                        if (fill.empty()) {
                            invalidArgument(std::string("strings::") + name + ": the text to fill with is empty");
                        }

                        // Not subtracted before the check: the smallest int would overflow.
                        const auto width = asInt(args[1]);

                        if (width <= 0) {
                            return args[0];
                        }

                        const auto missing = width - characterCount(text);

                        if (missing <= 0) {
                            return args[0];
                        }

                        const auto length = characterCount(fill);
                        const auto times = missing / length;
                        checkLength(name,
                                    static_cast<std::uint64_t>(times) >= MAX_STRING_BYTES / fill.size()
                                        ? MAX_STRING_BYTES + 1
                                        : text.size() + fill.size() * static_cast<std::size_t>(times + 1));
                        RawString padding;

                        for (ikiint64_t i = 0; i < times; ++i) {
                            padding += fill;
                        }

                        padding += fill.substr(0, byteOffset(fill, missing % length));
                        return context.makeString(atStart ? padding + text : text + padding);
                    },
                    {"text", "width", {"fill", Variant(RawString(" "))}});
    }

    strings.add("removePrefix",
                fn({STRING, STRING}, STRING),
                [](NativeContext& context, Args args) {
                    const auto& text = asString(args[0]);
                    const auto& prefix = asString(args[1]);
                    return text.starts_with(prefix) ? context.makeString(text.substr(prefix.size())) : args[0];
                },
                {"text", "prefix"});
    strings.add("removeSuffix",
                fn({STRING, STRING}, STRING),
                [](NativeContext& context, Args args) {
                    const auto& text = asString(args[0]);
                    const auto& suffix = asString(args[1]);
                    return text.ends_with(suffix) ? context.makeString(text.substr(0, text.size() - suffix.size()))
                                                  : args[0];
                },
                {"text", "suffix"});
    // At most `length` characters with the ellipsis (left out when it does not fit), without cutting a grapheme.
    strings.add("truncate",
                fn({STRING, INT, STRING}, STRING),
                [](NativeContext& context, Args args) {
                    const auto& text = asString(args[0]);
                    const auto length = asInt(args[1]);

                    if (length < 0) {
                        invalidArgument("strings::truncate: the length " + std::to_string(length) + " is negative");
                    }

                    if (characterCount(text) <= length) {
                        return args[0];
                    }

                    const auto& ellipsis = asString(args[2]);
                    const bool fits = characterCount(ellipsis) <= length;
                    auto left = fits ? length - characterCount(ellipsis) : length;
                    RawString out;

                    for (const auto& grapheme : graphemesOf(text)) {
                        left -= characterCount(grapheme);

                        if (left < 0) {
                            break;
                        }

                        out += grapheme;
                    }

                    return context.makeString(fits ? out + ellipsis : out);
                },
                {"text", "length", {"ellipsis", Variant(RawString("\u2026"))}});
    strings.add("reversed",
                fn({STRING}, STRING),
                [](NativeContext& context, Args args) {
                    const auto parts = graphemesOf(asString(args[0]));
                    RawString out;

                    for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
                        out += *it;
                    }

                    return context.makeString(std::move(out));
                },
                {"text"});
    // The first character in upper case (the title case of Unicode: `ǆ` becomes `ǅ`), the others as they are.
    strings.add("capitalize",
                fn({STRING, OPTIONAL_STRING}, STRING),
                [](NativeContext& context, Args args) {
                    const auto& text = asString(args[0]);

                    if (text.empty()) {
                        return args[0];
                    }

                    auto first = toIcu(text.substr(0, characterLength(text, 0)));
                    const auto locale =
                        isNone(args[1]) ? icu::Locale::getRoot() : localeOf("strings::capitalize", asString(args[1]));
                    first.toTitle(nullptr, locale, U_TITLECASE_NO_LOWERCASE | U_TITLECASE_NO_BREAK_ADJUSTMENT);
                    return context.makeString(fromIcu(first) + text.substr(characterLength(text, 0)));
                },
                {"text", {"language", Variant()}});
    strings.add("equalsIgnoreCase",
                fn({STRING, STRING}, BOOL),
                [](NativeContext&, Args args) {
                    return scalar(static_cast<ikibool_t>(
                        toIcu(asString(args[0])).caseCompare(toIcu(asString(args[1])), U_FOLD_CASE_DEFAULT) == 0));
                },
                {"text", "other"});
    strings.add("repeat", fn({STRING, INT}, STRING), [](NativeContext& context, Args args) {
        const auto& text = asString(args[0]);
        const auto count = asInt(args[1]);

        if (count < 0) {
            invalidArgument("strings::repeat: the count " + std::to_string(count) + " is negative");
        }

        if (!text.empty()) {
            checkLength("repeat",
                        static_cast<std::uint64_t>(count) > MAX_STRING_BYTES / text.size() ? MAX_STRING_BYTES + 1
                                                                                           : text.size() * count);
        }

        RawString out;
        out.reserve(text.size() * static_cast<std::size_t>(text.empty() ? 0 : count));

        for (ikiint64_t i = 0; i < count && !text.empty(); ++i) {
            out += text;
        }

        return context.makeString(std::move(out));
    });
    // T44a: the templates of the data (translations): `{0}`, `{}` or `{name}`, with the format specifications of the
    // interpolated strings.
    // T33b: the values are strings, or the values of a `T : printable` formatted by their type (`{0:.2}` of a real).
    const NativeImplementation formatList = [](NativeContext& context, Args args) {
        const auto& values = asList(args[1]);
        return context.makeString(applyTemplate(asString(args[0]), [&](const std::string& key) -> Variant {
            std::size_t index = 0;
            const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), index);

            if (error != std::errc() || end != key.data() + key.size()) {
                throw formatting::FormatError("the placeholder `{" + key +
                                              "}` has a name: the values are a list, the placeholders are `{0}`, "
                                              "`{1}`... or `{}`");
            }

            if (index >= values.size()) {
                throw formatting::FormatError("no value for the placeholder `{" + key + "}`: the list has " +
                                              std::to_string(values.size()) + " value(s)");
            }

            return context.printableValue(values[index]);
        }));
    };
    const NativeImplementation formatMap = [](NativeContext& context, Args args) {
        const auto* values = static_cast<const MapObject*>(args[1].p.data.as.ikiObject);
        return context.makeString(applyTemplate(asString(args[0]), [&](const std::string& key) -> Variant {
            // A linear search: the templates have few placeholders, the maps few keys.
            std::ptrdiff_t position = -1;

            for (std::size_t i = 0; i < values->entries().size(); ++i) {
                if (asString(values->entries()[i].first) == key) {
                    position = static_cast<std::ptrdiff_t>(i);
                    break;
                }
            }

            if (position < 0) {
                throw formatting::FormatError("no value for the placeholder `{" + key + "}`: the map has no key " +
                                              quote(key));
            }

            return context.printableValue(values->entries()[static_cast<std::size_t>(position)].second);
        }));
    };
    const auto printable = Type::typeParameter("T", "T", TypeConstraint::Printable);
    strings.add("format", fn({STRING, STRING_LIST}, STRING), formatList);
    strings.add("format", fn({STRING, Type::map(STRING, STRING)}, STRING), formatMap);
    strings.add("format", Type::genericFunction({printable}, {STRING, Type::list(printable)}, STRING), formatList);
    strings.add(
        "format", Type::genericFunction({printable}, {STRING, Type::map(STRING, printable)}, STRING), formatMap);
    // T63: the names of the parameters.
    strings.parameters("length", {"text"})
        .parameters("substring", {"text", "start", {"count", Variant()}})
        .parameters("toString", {"value"})
        .parameters("toBytes", {"text"})
        .parameters("parseReal", {"text"})
        .parameters("split", {"text", "separator", {"limit", Variant()}})
        .parameters("join", {"parts", "separator"})
        .parameters("characters", {"text"})
        .parameters("contains", {"text", "part"})
        .parameters("startsWith", {"text", "part"})
        .parameters("endsWith", {"text", "part"})
        .parameters("replace", {"text", "old", "new", {"count", Variant()}})
        .parameters("trim", {"text"})
        .parameters("trimStart", {"text"})
        .parameters("trimEnd", {"text"})
        .parameters("repeat", {"text", "count"})
        .parameters("format", {"template", "values"});
}

std::optional<ikiint64_t> ikizama::core::stdlib::support::parseInteger(const std::string& text,
                                                                       bool& outOfRange,
                                                                       int base)
{
    // An optional sign and digits, nothing else (no spaces).
    const char* begin = text.data();
    const char* end = text.data() + text.size();

    if (begin != end && *begin == '+') {
        ++begin;
    }

    ikiint64_t value = 0;
    const auto [ptr, error] = std::from_chars(begin, end, value, base);
    outOfRange = error == std::errc::result_out_of_range;

    if (begin == end || error != std::errc() || ptr != end) {
        return std::nullopt;
    }

    return value;
}

// Independent of the locale (std::from_chars of the reals is missing in Apple libc++).
std::optional<ikireal64_t> ikizama::core::stdlib::support::parseNumber(const std::string& text, bool& outOfRange)
{
    outOfRange = false;
    std::size_t i = 0;
    const auto digits = [&] {
        const auto start = i;

        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            ++i;
        }

        return i - start;
    };

    if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
        ++i;
    }

    auto mantissa = digits();

    if (i < text.size() && text[i] == '.') {
        ++i;
        mantissa += digits();
    }

    bool valid = mantissa > 0;

    if (valid && i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
        ++i;

        if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
            ++i;
        }

        valid = digits() > 0;
    }

    if (!valid || i != text.size()) {
        return std::nullopt;
    }

    std::istringstream stream(text[0] == '+' ? text.substr(1) : text);
    stream.imbue(std::locale::classic());
    ikireal64_t value = 0;
    stream >> value;

    if (stream.fail() || std::isinf(value)) {
        outOfRange = true;
        return std::nullopt;
    }

    return value;
}
