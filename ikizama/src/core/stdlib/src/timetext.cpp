// The module `time`: the texts of its values, written and read: ISO 8601, the patterns, the styles of the languages (ICU).
#include "timevalues.h"

#include <unicode/gregocal.h>
#include <unicode/smpdtfmt.h>
#include <unicode/timezone.h>

#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace ikizama::core::stdlib::support::calendar {

// The code of the `error` of a text that is not a date, a time or a duration.
constexpr const char* INVALID_TEXT = "E0529";

// ---------------------------------------------------------------------------------------------------------------------
// The texts

std::string dateText(Day day)
{
    const auto date = partsOf(day);
    const auto year = std::to_string(date.year);
    return std::string(4 - year.size(), '0') + year + "-" + twoDigits(date.month) + "-" + twoDigits(date.day);
}

std::string dateTimeText(const DateTimeValue& value)
{
    const auto time = value.timeOfDay();
    auto text = dateText(value.day()) + "T" + twoDigits(time / MS_PER_HOUR) + ":" +
                twoDigits(time / MS_PER_MINUTE % 60) + ":" + twoDigits(time / MS_PER_SECOND % 60);

    if (const auto milliseconds = time % MS_PER_SECOND; milliseconds != 0) {
        const auto digits = std::to_string(milliseconds);
        text += "." + std::string(3 - digits.size(), '0') + digits;
    }

    return text + (value.zone->name == "UTC" ? "Z" : offsetText(value.offset));
}

struct DurationUnit
{
    std::string_view name;
    ikiint64_t milliseconds;
};

constexpr std::array<DurationUnit, 5> DURATION_UNITS{
    {{"d", MS_PER_DAY}, {"h", MS_PER_HOUR}, {"m", MS_PER_MINUTE}, {"s", MS_PER_SECOND}, {"ms", 1}}};

std::string durationText(ikiint64_t milliseconds)
{
    if (milliseconds == 0) {
        return "0s";
    }

    std::string text = milliseconds < 0 ? "-" : "";
    // Of the smallest int too.
    auto left =
        milliseconds < 0 ? ~static_cast<std::uint64_t>(milliseconds) + 1 : static_cast<std::uint64_t>(milliseconds);
    bool first = true;

    for (const auto& unit : DURATION_UNITS) {
        const auto size = static_cast<std::uint64_t>(unit.milliseconds);

        if (const auto count = left / size; count != 0) {
            text += (first ? "" : " ") + std::to_string(count) + std::string(unit.name);
            first = false;
        }

        left %= size;
    }

    return text;
}

[[noreturn]] void durationOverflow()
{
    throw NativeError("E0501", "integer overflow: the duration does not fit in an `int` of milliseconds");
}

ikiint64_t checkedAdd(ikiint64_t a, ikiint64_t b)
{
    using Limits = std::numeric_limits<ikiint64_t>;

    if (b > 0 ? a > Limits::max() - b : a < Limits::min() - b) {
        durationOverflow();
    }

    return a + b;
}

ikiint64_t checkedNegate(ikiint64_t a)
{
    if (a == std::numeric_limits<ikiint64_t>::min()) {
        durationOverflow();
    }

    return -a;
}

namespace {

std::optional<ikiint64_t> multiplied(ikiint64_t a, ikiint64_t b)
{
    using Limits = std::numeric_limits<ikiint64_t>;

    if (a == 0 || b == 0) {
        return 0;
    }

    if ((a == -1 && b == Limits::min()) || (b == -1 && a == Limits::min())) {
        return std::nullopt;
    }

    if (a != -1 && b != -1 &&
        (b > 0 ? (a > Limits::max() / b || a < Limits::min() / b) : (a < Limits::max() / b || a > Limits::min() / b))) {
        return std::nullopt;
    }

    return a * b;
}

} // namespace

ikiint64_t checkedMultiply(ikiint64_t a, ikiint64_t b)
{
    const auto result = multiplied(a, b);

    if (!result) {
        durationOverflow();
    }

    return *result;
}

std::optional<ikiint64_t> readDuration(std::string_view text)
{
    TextReader reader(text);
    const bool negative = reader.take('-');
    ikiint64_t total = 0;
    std::size_t nextUnit = 0;
    bool any = false;

    while (!reader.atEnd()) {
        const auto count = reader.number();

        if (!count) {
            return std::nullopt;
        }

        // Each unit once, from the longest.
        std::optional<std::size_t> found;

        for (auto i = nextUnit; i < DURATION_UNITS.size() && !found; ++i) {
            // The `m` of "5ms" is not the one of the minutes.
            auto rest = reader;

            if (rest.take(DURATION_UNITS[i].name) && (rest.atEnd() || rest.next() == ' ' || rest.nextIsDigit())) {
                reader = rest;
                found = i;
            }
        }

        if (!found) {
            return std::nullopt;
        }

        const auto part = multiplied(*count, DURATION_UNITS[*found].milliseconds);

        if (!part || total > std::numeric_limits<ikiint64_t>::max() - *part) {
            return std::nullopt;
        }

        total += *part;
        nextUnit = *found + 1;
        any = true;

        if (reader.next() == ' ') {
            reader.skipSpaces();

            if (reader.atEnd()) {
                return std::nullopt;
            }
        }
    }

    if (!any) {
        return std::nullopt;
    }

    return negative ? -total : total;
}

namespace {

// "2026-11-27"; mistake is what is wrong with a day that does not exist.
std::optional<Day> readDate(TextReader& reader, std::string& mistake)
{
    const auto year = reader.digits(4);
    const auto month = year && reader.take('-') ? reader.digits(2) : std::nullopt;
    const auto day = month && reader.take('-') ? reader.digits(2) : std::nullopt;

    if (!day) {
        return std::nullopt;
    }

    const YearMonthDay date{*year, *month, *day};
    mistake = mistakeOf(date);

    if (!mistake.empty()) {
        return std::nullopt;
    }

    return Day{dayNumber(date)};
}

// "14:30", "14:30:05", "14:30:05.250" (the digits after the milliseconds are dropped).
std::optional<ikiint64_t> readTime(TextReader& reader, std::string& mistake)
{
    const auto hour = reader.digits(2);
    const auto minute = hour && reader.take(':') ? reader.digits(2) : std::nullopt;
    std::optional<ikiint64_t> second = 0;
    ikiint64_t millisecond = 0;

    if (minute && reader.take(':')) {
        second = reader.digits(2);

        if (second && (reader.take('.') || reader.take(','))) {
            if (!reader.nextIsDigit()) {
                return std::nullopt;
            }

            for (ikiint64_t unit = 100; reader.nextIsDigit(); unit /= 10) {
                millisecond += *reader.digits(1) * unit;
            }
        }
    }

    if (!minute || !second) {
        return std::nullopt;
    }

    mistake = mistakeOfTime(*hour, *minute, *second, millisecond);

    if (!mistake.empty()) {
        return std::nullopt;
    }

    return timeOfDay(*hour, *minute, *second, millisecond);
}

// ---------------------------------------------------------------------------------------------------------------------
// The texts of the languages (ICU)

// How a text is written: a pattern (`dd/MM/yyyy`), or a style of the language (`time::Style`, in the order of the enum).
struct Format
{
    std::string pattern;
    std::optional<ikiint64_t> style;
};

// Whether a pattern has a letter among these ones, outside of the quotes.
std::optional<char> findLetter(const std::string& pattern, std::string_view letters, bool among)
{
    bool quoted = false;

    for (const char c : pattern) {
        if (c == '\'') {
            quoted = !quoted;
        }
        else if (!quoted && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) &&
                 (letters.find(c) != std::string_view::npos) == among) {
            return c;
        }
    }

    return std::nullopt;
}

constexpr std::string_view DATE_LETTERS = "GyYuUrQqMLlwWdDFgEec";
constexpr std::string_view ZONE_LETTERS = "zZOvVXx";

[[noreturn]] void invalidPattern(const std::string& function, const std::string& pattern)
{
    invalidArgument(function + ": " + quote(pattern) + " is not a pattern of a date (e.g. \"dd/MM/yyyy HH:mm\")");
}

void checkPattern(const std::string& function, const std::string& pattern, bool onlyDate)
{
    if (pattern.empty()) {
        invalidPattern(function, pattern);
    }

    if (const auto letter = findLetter(pattern, DATE_LETTERS, false); onlyDate && letter) {
        invalidArgument(function + ": `" + *letter + "` in " + quote(pattern) +
                        " is not a part of a date without a time (write a text between ')");
    }
}

// The formatter of a language and a pattern or a style, made once per thread; its calendar is set at each use.
icu::SimpleDateFormat& formatterOf(const std::string& function,
                                   const Format& format,
                                   const RawString& language,
                                   bool onlyDate)
{
    constexpr std::size_t MAX_FORMATTERS = 64;
    thread_local std::map<std::string, std::unique_ptr<icu::SimpleDateFormat>> formatters;
    const auto key = language + '\n' +
                     (format.style ? std::to_string(*format.style) + (onlyDate ? "d" : "t") : "'" + format.pattern);

    if (const auto it = formatters.find(key); it != formatters.end()) {
        return *it->second;
    }

    auto locale = localeOf(function, language);
    UErrorCode status = U_ZERO_ERROR;
    // The same calendar for every language (the default of Thai is the Buddhist one).
    locale.setKeywordValue("calendar", "gregorian", status);
    std::unique_ptr<icu::SimpleDateFormat> formatter;

    if (format.style) {
        constexpr std::array styles{
            icu::DateFormat::kShort, icu::DateFormat::kMedium, icu::DateFormat::kLong, icu::DateFormat::kFull};
        const auto style = styles.at(static_cast<std::size_t>(*format.style));
        std::unique_ptr<icu::DateFormat> made(
            onlyDate ? icu::DateFormat::createDateInstance(style, locale)
                     : icu::DateFormat::createDateTimeInstance(style, icu::DateFormat::kShort, locale));

        if (auto* simple = dynamic_cast<icu::SimpleDateFormat*>(made.get())) {
            made.release();
            formatter.reset(simple);
        }
    }
    else {
        formatter =
            std::make_unique<icu::SimpleDateFormat>(icu::UnicodeString::fromUTF8(format.pattern), locale, status);
    }

    if (U_FAILURE(status) || !formatter) {
        throw NativeError("E0508", function + ": no dates for the language " + quote(language));
    }

    if (formatters.size() >= MAX_FORMATTERS) {
        formatters.clear();
    }

    return *formatters.emplace(key, std::move(formatter)).first->second;
}

// The Gregorian calendar also before its introduction, in 1582.
std::unique_ptr<icu::GregorianCalendar> makeCalendar(const icu::TimeZone& zone)
{
    UErrorCode status = U_ZERO_ERROR;
    auto calendar = std::make_unique<icu::GregorianCalendar>(zone, icu::Locale::getRoot(), status);
    calendar->setGregorianChange(static_cast<UDate>(FIRST_DAY - 400) * static_cast<UDate>(MS_PER_DAY), status);

    if (U_FAILURE(status)) {
        throw NativeError("E0508", "time: no calendar");
    }

    return calendar;
}

} // namespace

Constant formatted(NativeContext& context,
                   const std::string& function,
                   const Constant& how,
                   const RawString& language,
                   const DateTimeValue& value,
                   bool onlyDate)
{
    Format format;

    if (isInt(how)) {
        format.style = asInt(how);
    }
    else {
        format.pattern = asString(how);
        checkPattern(function, format.pattern, onlyDate);
    }

    const auto& formatter = formatterOf(function, format, language, onlyDate);
    UErrorCode status = U_ZERO_ERROR;
    const auto calendar = makeCalendar(*value.zone->rules);
    calendar->setTime(static_cast<UDate>(value.timestamp), status);
    icu::UnicodeString text;
    formatter.format(*calendar, text, nullptr, status);

    if (U_FAILURE(status)) {
        invalidPattern(function, format.pattern);
    }

    std::string result;
    text.toUTF8String(result);
    return context.makeString(result);
}

// What a text written with a pattern says.
struct Parsed
{
    Day day;
    ikiint64_t timeOfDay = 0;
    // The distance from UTC, when the pattern has the zone.
    std::optional<ikiint64_t> offset;
};

namespace {

std::optional<Parsed> parsePattern(const std::string& function,
                                   const RawString& text,
                                   const std::string& pattern,
                                   const RawString& language,
                                   bool onlyDate)
{
    checkPattern(function, pattern, onlyDate);
    auto& formatter = formatterOf(function, Format{pattern, std::nullopt}, language, onlyDate);
    UErrorCode status = U_ZERO_ERROR;
    formatter.setLenient(false);
    formatter.setBooleanAttribute(UDAT_PARSE_PARTIAL_LITERAL_MATCH, false, status);
    formatter.setBooleanAttribute(UDAT_PARSE_MULTIPLE_PATTERNS_FOR_MATCH, false, status);
    // In UTC, where every time exists: the zone is applied after.
    const auto calendar = makeCalendar(*icu::TimeZone::getGMT());
    calendar->clear();
    calendar->setLenient(false);
    const auto unicode = icu::UnicodeString::fromUTF8(text);
    icu::ParsePosition position(0);
    formatter.parse(unicode, *calendar, position);

    if (position.getErrorIndex() >= 0 || position.getIndex() != unicode.length()) {
        return std::nullopt;
    }

    const auto instant = calendar->getTime(status);
    const auto offset = calendar->get(UCAL_ZONE_OFFSET, status) + calendar->get(UCAL_DST_OFFSET, status);

    // A day or a time that does not exist.
    if (U_FAILURE(status) || std::abs(instant) > static_cast<UDate>((LAST_DAY + 2) * MS_PER_DAY)) {
        return std::nullopt;
    }

    const auto local = static_cast<ikiint64_t>(instant) + offset;
    Parsed parsed;
    parsed.day.number = floorDivide(local, MS_PER_DAY);
    parsed.timeOfDay = local - parsed.day.number * MS_PER_DAY;

    if (parsed.day.number < FIRST_DAY || parsed.day.number > LAST_DAY) {
        return std::nullopt;
    }

    // "27/11/26" with `yyyy` is a mistake, not the year 26: a year before 1000 is written with its zeros.
    if (const auto year = partsOf(parsed.day).year; year < 1000 && pattern.find("yyyy") != std::string::npos) {
        const auto digits = std::to_string(year);

        if (text.find(std::string(4 - digits.size(), '0') + digits) == std::string::npos) {
            return std::nullopt;
        }
    }

    if (findLetter(pattern, ZONE_LETTERS, true)) {
        parsed.offset = offset;
    }

    return parsed;
}

} // namespace

Constant notA(NativeContext& context,
              const char* what,
              const RawString& text,
              const std::string& expected,
              const std::string& mistake)
{
    return context.makeError(
        INVALID_TEXT, quote(text) + " is not " + what + ": " + (mistake.empty() ? "expected " + expected : mistake));
}

Constant parseDate(
    NativeContext& context, const Classes& classes, const RawString& text, const Constant& pattern, Args language)
{
    constexpr const char* FUNCTION = "time::Date::parse";

    if (!isNone(pattern)) {
        const auto parsed = parsePattern(FUNCTION, text, asString(pattern), asString(language[0]), true);
        return parsed ? makeDate(context, classes, parsed->day)
                      : notA(context, "a date", text, "the form " + quote(asString(pattern)));
    }

    TextReader reader(text);
    std::string mistake;
    const auto day = readDate(reader, mistake);
    return day && reader.atEnd() ? makeDate(context, classes, *day)
                                 : notA(context, "a date", text, "the form 2026-11-27", mistake);
}

Constant readDateTime(NativeContext& context, const Classes& classes, const RawString& text, ZonePtr zone)
{
    TextReader reader(text);
    std::string mistake;
    const auto day = readDate(reader, mistake);
    const bool separated = day && (reader.take('T') || reader.take('t') || reader.take(' '));
    const auto time = separated ? readTime(reader, mistake) : std::nullopt;
    const std::string left = zone ? "the seconds and the zone" : "the seconds";

    if (time && !reader.atEnd()) {
        const auto offset = readOffset(reader);
        zone = offset && reader.atEnd() ? fixedZone(*offset) : nullptr;
    }

    if (time && zone) {
        if (auto value = localTime(*day, *time, std::move(zone))) {
            return makeDateTime(context, classes, *std::move(value));
        }
    }

    return notA(
        context, "a date and time", text, "the form 2026-11-27T14:30:00+01:00 (" + left + " can be left out)", mistake);
}

Constant parseDateTime(NativeContext& context, const Classes& classes, Args args)
{
    constexpr const char* FUNCTION = "time::DateTime::parse";
    const auto& text = asString(args[0]);
    // Also when the text has its own zone: a wrong name is a mistake of the program.
    const auto zone = zoneOf(context, FUNCTION, asString(args[2]));

    if (isNone(args[1])) {
        return readDateTime(context, classes, text, zone);
    }

    auto parsed = parsePattern(FUNCTION, text, asString(args[1]), asString(args[3]), false);

    if (parsed) {
        if (parsed->offset && std::abs(*parsed->offset) > 18 * MS_PER_HOUR) {
            parsed.reset();
        }
        else if (auto value =
                     localTime(parsed->day, parsed->timeOfDay, parsed->offset ? fixedZone(*parsed->offset) : zone)) {
            return makeDateTime(context, classes, *std::move(value));
        }
    }

    return notA(context, "a date and time", text, "the form " + quote(asString(args[1])));
}

} // namespace ikizama::core::stdlib::support::calendar
