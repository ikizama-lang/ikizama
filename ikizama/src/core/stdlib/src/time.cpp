// The `time` module of the standard library (T27, T44g): docs/stdlib.md. The clocks, and three immutable classes of
// values: `time::Date` (a day of the calendar, without a time zone), `time::DateTime` (an instant, in milliseconds since
// 1970, seen in a time zone) and `time::Duration` (an exact time, in milliseconds). The calendar is the Gregorian one, also
// before its introduction, for the years 1 to 9999; ICU gives the time zones and the texts of the languages.

#include "support.h"
#include "timevalues.h"

#include <unicode/timezone.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;
using namespace ikizama::core::stdlib::support::calendar;

namespace {
// Waits, a moment at a time: the host can interrupt the program, and the step limit ends a wait without end.
void sleep(NativeContext& context, std::chrono::milliseconds duration)
{
    constexpr std::chrono::milliseconds MOMENT(10);

    if (duration <= std::chrono::milliseconds::zero()) {
        return;
    }

    // What the program wrote until now is seen while it waits.
    context.out().flush();

    if (auto* determinism = context.determinism()) {
        determinism->wait(duration);
        context.countSteps(1);
        return;
    }

    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();

    while (true) {
        context.countSteps(1);
        // In milliseconds, as the duration: the instant of its end may not fit in the clock.
        const auto left = duration - std::chrono::floor<std::chrono::milliseconds>(Clock::now() - start);

        if (left <= std::chrono::milliseconds::zero()) {
            return;
        }

        std::this_thread::sleep_for(std::min(left, MOMENT));
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The declarations

template <typename Get>
void intProperty(NativeClass& klass, const char* name, const Type& type, Get get, const char* documentation)
{
    klass.property(
        name, type, [get](NativeContext&, Args args) { return scalar(ikiint64_t{get(args[0])}); }, {}, documentation);
}

// Values compared, sorted and hashed by a number, printed by a text.
template <typename Number, typename Text>
void valueClass(NativeClass& klass, Number number, Text text)
{
    klass
        .method("equals",
                fn({klass.type()}, BOOL),
                [number](NativeContext&, Args args) { return scalar(number(args[0]) == number(args[1])); },
                {"other"})
        .method("compare",
                fn({klass.type()}, INT),
                [number](NativeContext&, Args args) {
                    const ikiint64_t a = number(args[0]);
                    const ikiint64_t b = number(args[1]);
                    return scalar(ikiint64_t{a < b ? -1 : a > b ? 1 : 0});
                },
                {"other"})
        .method(
            "hash", fn({}, INT), [number](NativeContext&, Args args) { return scalar(ikiint64_t{number(args[0])}); })
        .method("toString", fn({}, STRING), [text](NativeContext& context, Args args) {
            return context.makeString(text(args[0]));
        });
    klass.implements(TypeConstraint::Ordered).implements(TypeConstraint::Key).implements(TypeConstraint::Printable);
    klass.document("compare", "-1, 0 or 1: whether this one is before, the same as or after `other` (`<` and `==`).");
    klass.immutable();
}

// The properties of a day, of a date and of a date and time.
template <typename Get>
void dayProperties(NativeClass& klass, const Type& weekday, Get day)
{
    intProperty(klass, "year", INT, [day](const Constant& c) { return partsOf(day(c)).year; }, "The year, 1–9999.");
    intProperty(klass, "month", INT, [day](const Constant& c) { return partsOf(day(c)).month; }, "The month, 1–12.");
    intProperty(
        klass, "day", INT, [day](const Constant& c) { return partsOf(day(c)).day; }, "The day of the month, 1–31.");
    intProperty(
        klass, "weekday", weekday, [day](const Constant& c) { return weekdayOf(day(c)); }, "The day of the week.");
    intProperty(
        klass, "dayOfYear", INT, [day](const Constant& c) { return dayOfYear(day(c)); }, "The day of the year, 1–366.");
}

void addDuration(NativeModule& time, NativeClass& duration, const Classes& classes)
{
    const auto type = duration.type();
    time.document("Duration",
                  "An exact time, in milliseconds, also negative: the difference of two `time::DateTime`, or made with "
                  "`time::Duration::hours(2)`. A day is always 24 hours; written `2h 5m`.");
    valueClass(duration, durationOf, [](const Constant& c) { return durationText(durationOf(c)); });

    const std::array<std::pair<const char*, ikiint64_t>, 5> units{{{"days", MS_PER_DAY},
                                                                   {"hours", MS_PER_HOUR},
                                                                   {"minutes", MS_PER_MINUTE},
                                                                   {"seconds", MS_PER_SECOND},
                                                                   {"milliseconds", 1}}};

    for (const auto& [name, unit] : units) {
        duration.staticFunction(name,
                                fn({INT}, type),
                                [classes, unit = unit](NativeContext& context, Args args) {
                                    return makeDuration(context, classes, checkedMultiply(asInt(args[0]), unit));
                                },
                                {"count"});
    }

    duration.staticFunction(
        "seconds",
        fn({REAL}, type),
        [classes](NativeContext& context, Args args) {
            const auto milliseconds = std::round(asReal(args[0]) * static_cast<ikireal64_t>(MS_PER_SECOND));

            // 2^63: the first real that does not fit.
            if (!(std::abs(milliseconds) < 9223372036854775808.0)) {
                invalidArgument("time::Duration::seconds: the number of seconds is not finite or too large");
            }

            return makeDuration(context, classes, static_cast<ikiint64_t>(milliseconds));
        },
        {"count"});
    duration.staticFunction(
        "parse",
        fn({STRING}, orError(type)),
        [classes](NativeContext& context, Args args) {
            const auto milliseconds = readDuration(asString(args[0]));
            return milliseconds ? makeDuration(context, classes, *milliseconds)
                                : notA(context, "a duration", asString(args[0]), "the form 1d 2h 5m 30s 250ms");
        },
        {"text"});
    // T82: `#[derive(json)]` (compilerjson.cpp).
    duration.staticFunction("$fromJson", fn({STRING}, orError(type)), [classes](NativeContext& context, Args args) {
        const auto milliseconds = readDuration(asString(args[0]));
        return milliseconds ? makeDuration(context, classes, *milliseconds)
                            : notA(context, "a duration", asString(args[0]), "the form 1d 2h 5m 30s 250ms");
    });
    duration.document("days", "A duration of `count` days of 24 hours.");
    duration.document("hours", "A duration of `count` hours.");
    duration.document("minutes", "A duration of `count` minutes.");
    duration.document("seconds", "A duration of `count` seconds; a real is rounded to the millisecond.");
    duration.document("milliseconds", "A duration of `count` milliseconds.");
    duration.document("parse",
                      "The duration written in a text as `toString` writes it (`2h 5m`, `90s`, `-1d 30s`), or the "
                      "`error` E0529.");

    duration.property(
        "totalMilliseconds",
        INT,
        [](NativeContext&, Args args) { return scalar(durationOf(args[0])); },
        {},
        "The whole duration in milliseconds.");

    const std::array<std::pair<const char*, const char*>, 4> totals{{{"totalDays", "days of 24 hours"},
                                                                     {"totalHours", "hours"},
                                                                     {"totalMinutes", "minutes"},
                                                                     {"totalSeconds", "seconds"}}};

    for (std::size_t i = 0; i < totals.size(); ++i) {
        duration.property(
            totals[i].first,
            REAL,
            [unit = units[i].second](NativeContext&, Args args) {
                return scalar(static_cast<ikireal64_t>(durationOf(args[0])) / static_cast<ikireal64_t>(unit));
            },
            {},
            std::string("The whole duration in ") + totals[i].second + ", with the fraction.");
    }

    // T82: the parts of its text; of a negative one they are negative, so that their sum is always the duration.
    const auto part = [&duration](const char* name, ikiint64_t unit, ikiint64_t count, const char* documentation) {
        intProperty(
            duration,
            name,
            INT,
            [unit, count](const Constant& c) {
                const auto value = durationOf(c) / unit;
                return count == 0 ? value : value % count;
            },
            documentation);
    };
    part("daysPart", MS_PER_DAY, 0, "The whole days of 24 hours: 1 in `1d 2h 5m`.");
    part("hoursPart", MS_PER_HOUR, 24, "The hours after the whole days, 0–23: 2 in `1d 2h 5m`.");
    part("minutesPart", MS_PER_MINUTE, 60, "The minutes after the whole hours, 0–59: 5 in `1d 2h 5m`.");
    part("secondsPart", MS_PER_SECOND, 60, "The seconds after the whole minutes, 0–59.");
    part("millisecondsPart", 1, MS_PER_SECOND, "The milliseconds after the whole seconds, 0–999.");

    duration.method("abs", fn({}, type), [classes](NativeContext& context, Args args) {
        const auto value = durationOf(args[0]);
        return makeDuration(context, classes, value < 0 ? checkedNegate(value) : value);
    });
    duration.document("abs", "The same duration, never negative.");
    duration.method("add",
                    fn({type}, type),
                    [classes](NativeContext& context, Args args) {
                        return makeDuration(context, classes, checkedAdd(durationOf(args[0]), durationOf(args[1])));
                    },
                    {"other"});
    duration.method("subtract",
                    fn({type}, type),
                    [classes](NativeContext& context, Args args) {
                        const auto a = durationOf(args[0]);
                        const auto b = durationOf(args[1]);

                        // -b does not exist for the smallest int.
                        if (b < 0 ? a > std::numeric_limits<ikiint64_t>::max() + b
                                  : a < std::numeric_limits<ikiint64_t>::min() + b) {
                            durationOverflow();
                        }

                        return makeDuration(context, classes, a - b);
                    },
                    {"other"});
    // `t - duration`: the operand on the right (`t - u` is DateTime.subtract).
    duration.method("subtractRight",
                    fn({classes.dateTime->type()}, classes.dateTime->type()),
                    [classes](NativeContext& context, Args args) {
                        const auto& from = dateTimeOf(args[1]);
                        return makeDateTime(
                            context,
                            classes,
                            checkedInstant("time::DateTime - time::Duration",
                                           checkedAdd(from.timestamp, checkedNegate(durationOf(args[0]))),
                                           from.zone));
                    },
                    {"from"});
    const auto multiply = [classes](NativeContext& context, Args args) {
        return makeDuration(context, classes, checkedMultiply(durationOf(args[0]), asInt(args[1])));
    };
    duration.method("multiply", fn({INT}, type), multiply, {"factor"});
    duration.method("multiplyRight", fn({INT}, type), multiply, {"factor"});
    duration.method("divide",
                    fn({INT}, type),
                    [classes](NativeContext& context, Args args) {
                        const auto divisor = asInt(args[1]);

                        if (divisor == 0) {
                            throw NativeError("E0500", "division by zero");
                        }

                        const auto value = durationOf(args[0]);
                        return makeDuration(context, classes, divisor == -1 ? checkedNegate(value) : value / divisor);
                    },
                    {"divisor"});
    duration.method("negate", fn({}, type), [classes](NativeContext& context, Args args) {
        return makeDuration(context, classes, checkedNegate(durationOf(args[0])));
    });
    duration.implements(TypeConstraint::Add)
        .implements(TypeConstraint::Subtract)
        .implements(TypeConstraint::Multiply)
        .implements(TypeConstraint::Divide)
        .implements(TypeConstraint::Negate);
    duration.document("add", "The sum of two durations: `a + b`.");
    duration.document("subtract", "The difference of two durations: `a - b`.");
    duration.document("subtractRight", "The instant this much before another: `t - duration`.");
    duration.document("multiply", "The duration `factor` times: `d * 3`.");
    duration.document("multiplyRight", "The duration `factor` times: `3 * d`.");
    duration.document("divide", "A part of the duration, the fractions of a millisecond dropped: `d / 2`.");
    duration.document("negate", "The opposite duration: `-d`.");
}

void addDate(
    NativeModule& time, NativeClass& date, const NativeEnum& weekday, const Type& format, const Classes& classes)
{
    const auto type = date.type();
    const auto day = [](const Constant& c) {
        return dateOf(c).day;
    };
    time.document("Date",
                  "A day of the calendar, without a time nor a time zone: a birthday, a deadline. Written "
                  "`2026-11-27`; compared, sorted and used as the key of a map by its day.");
    date.constructor({INT, INT, INT},
                     [classes](NativeContext& context, Args args) {
                         const YearMonthDay parts{asInt(args[0]), asInt(args[1]), asInt(args[2])};

                         if (const auto mistake = mistakeOf(parts); !mistake.empty()) {
                             invalidArgument("time::Date: " + mistake);
                         }

                         return makeDate(context, classes, {dayNumber(parts)});
                     },
                     {"year", "month", "day"});
    date.document("init", "A day of the calendar; one that does not exist is the runtime error E0505.");
    valueClass(
        date,
        [day](const Constant& c) { return day(c).number; },
        [day](const Constant& c) { return dateText(day(c)); });
    dayProperties(date, weekday.type(), day);
    intProperty(
        date,
        "daysInMonth",
        INT,
        [day](const Constant& c) {
            const auto parts = partsOf(day(c));
            return daysInMonth(parts.year, parts.month);
        },
        "How many days its month has, 28–31.");
    date.property(
        "isLeapYear",
        BOOL,
        [day](NativeContext&, Args args) { return scalar(isLeap(partsOf(day(args[0])).year)); },
        {},
        "Whether its year has 366 days.");

    intProperty(
        date,
        "weekOfYear",
        INT,
        [day](const Constant& c) { return (dayOfYear(thursdayOf(day(c))) - 1) / 7 + 1; },
        "The number of its week, 1–53 (ISO 8601): the week 1 is the one with the first Thursday of the year.");
    intProperty(
        date,
        "weekYear",
        INT,
        [day](const Constant& c) { return partsOf(thursdayOf(day(c))).year; },
        "The year of its week: near January 1 it can be the one before or after `year`.");

    date.staticFunction("today",
                        fn({STRING}, type),
                        [classes](NativeContext& context, Args args) {
                            constexpr const char* FUNCTION = "time::Date::today";
                            const auto now = checkedInstant(
                                FUNCTION, currentTimestamp(context), zoneOf(context, FUNCTION, asString(args[0])));
                            return makeDate(context, classes, now.day());
                        },
                        {{"zone", Variant(RawString("local"))}});
    date.staticFunction("parse",
                        fn({STRING, OPTIONAL_STRING, STRING}, orError(type)),
                        [classes](NativeContext& context, Args args) {
                            return parseDate(context, classes, asString(args[0]), args[1], args.subspan(2));
                        },
                        {"text", {"pattern", Variant()}, {"language", Variant(RawString("en"))}});
    // T82: `#[derive(json)]` (compilerjson.cpp).
    date.staticFunction("$fromJson", fn({STRING}, orError(type)), [classes](NativeContext& context, Args args) {
        return parseDate(context, classes, asString(args[0]), none(), {});
    });
    date.document("today", "The day it is now in a time zone (the one of the computer by default).");
    date.document("parse",
                  "The day written in a text, `2026-11-27` or as a pattern says (`\"dd/MM/yyyy\"`), or the `error` "
                  "E0529.");

    date.method("plusDays",
                fn({INT}, type),
                [classes](NativeContext& context, Args args) {
                    return makeDate(
                        context, classes, plusDays("time::Date.plusDays", dateOf(args[0]).day, asInt(args[1])));
                },
                {"count"});
    date.method("plusWeeks",
                fn({INT}, type),
                [classes](NativeContext& context, Args args) {
                    return makeDate(
                        context, classes, plusWeeks("time::Date.plusWeeks", dateOf(args[0]).day, asInt(args[1])));
                },
                {"count"});
    date.method("plusMonths",
                fn({INT}, type),
                [classes](NativeContext& context, Args args) {
                    return makeDate(
                        context, classes, plusMonths("time::Date.plusMonths", dateOf(args[0]).day, asInt(args[1])));
                },
                {"count"});
    date.method("plusYears",
                fn({INT}, type),
                [classes](NativeContext& context, Args args) {
                    constexpr const char* FUNCTION = "time::Date.plusYears";
                    return makeDate(context,
                                    classes,
                                    plusMonths(FUNCTION, dateOf(args[0]).day, monthsOfYears(FUNCTION, asInt(args[1]))));
                },
                {"count"});
    date.method(
        "daysUntil",
        fn({type}, INT),
        [](NativeContext&, Args args) { return scalar(dateOf(args[1]).day.number - dateOf(args[0]).day.number); },
        {"other"});
    date.method(
        "monthsUntil",
        fn({type}, INT),
        [](NativeContext&, Args args) { return scalar(monthsBetween(dateOf(args[0]).day, dateOf(args[1]).day)); },
        {"other"});
    date.method(
        "yearsUntil",
        fn({type}, INT),
        [](NativeContext&, Args args) { return scalar(monthsBetween(dateOf(args[0]).day, dateOf(args[1]).day) / 12); },
        {"other"});
    date.method(
        "atTime",
        fn({INT, INT, INT, STRING}, classes.dateTime->type()),
        [classes](NativeContext& context, Args args) {
            constexpr const char* FUNCTION = "time::Date.atTime";
            const auto time = checkedTimeOfDay(FUNCTION, asInt(args[1]), asInt(args[2]), asInt(args[3]), 0);
            return makeDateTime(
                context,
                classes,
                checkedLocalTime(FUNCTION, dateOf(args[0]).day, time, zoneOf(context, FUNCTION, asString(args[4]))));
        },
        {{"hour", Variant(ikiint64_t{0})},
         {"minute", Variant(ikiint64_t{0})},
         {"second", Variant(ikiint64_t{0})},
         {"zone", Variant(RawString("local"))}});
    date.method("format",
                fn({format, STRING}, STRING),
                [](NativeContext& context, Args args) {
                    // Its midnight in UTC, which every day has.
                    const DateTimeValue midnight{dateOf(args[0]).day.number * MS_PER_DAY, fixedZone(0)};
                    return formatted(context, "time::Date.format", args[1], asString(args[2]), midnight, true);
                },
                {"pattern", {"language", Variant(RawString("en"))}});
    date.document("plusDays", "The day `count` days later (before, when negative).");
    date.document("plusMonths",
                  "The same day `count` months later (before, when negative), or the last one of a shorter month: a "
                  "month after January 31 is February 28.");
    date.document("plusYears", "The same day `count` years later; February 29 becomes 28 when there is none.");
    date.document("daysUntil", "The days from this one to `other`, negative when `other` is before.");
    date.document("plusWeeks", "The same day of the week `count` weeks later (before, when negative).");
    date.document("monthsUntil",
                  "The whole months from this day to `other`, negative when it is before: a month is whole at the same "
                  "day (from January 31 to February 28 there are 0).");
    date.document("yearsUntil", "The whole years from this day to `other`: the age, from the day of birth.");
    date.document("atTime", "A time of this day in a time zone (midnight, in the one of the computer by default).");
    date.document("format",
                  "The day written as a pattern says (`\"dd/MM/yyyy\"`, `\"EEEE d MMMM\"`) or in a style of the "
                  "language (`time::Style::Long`).");
}

void addDateTime(
    NativeModule& time, NativeClass& dateTime, const NativeEnum& weekday, const Type& format, const Classes& classes)
{
    const auto type = dateTime.type();
    time.document("DateTime",
                  "An instant, to the millisecond, seen in a time zone. Written `2026-11-27T14:30:00+01:00`; two of "
                  "them are equal, and sorted, by the instant, whatever their zones.");
    dateTime.constructor(
        {INT, INT, INT, INT, INT, INT, INT, STRING},
        [classes](NativeContext& context, Args args) {
            constexpr const char* FUNCTION = "time::DateTime";
            const YearMonthDay parts{asInt(args[0]), asInt(args[1]), asInt(args[2])};

            if (const auto mistake = mistakeOf(parts); !mistake.empty()) {
                invalidArgument(std::string(FUNCTION) + ": " + mistake);
            }

            const auto time =
                checkedTimeOfDay(FUNCTION, asInt(args[3]), asInt(args[4]), asInt(args[5]), asInt(args[6]));
            return makeDateTime(
                context,
                classes,
                checkedLocalTime(FUNCTION, {dayNumber(parts)}, time, zoneOf(context, FUNCTION, asString(args[7]))));
        },
        {"year",
         "month",
         "day",
         {"hour", Variant(ikiint64_t{0})},
         {"minute", Variant(ikiint64_t{0})},
         {"second", Variant(ikiint64_t{0})},
         {"millisecond", Variant(ikiint64_t{0})},
         {"zone", Variant(RawString("local"))}});
    dateTime.document("init",
                      "The instant when the clocks of a time zone (the one of the computer by default) show this time. "
                      "A time skipped by the daylight saving time is moved forward (02:30 is 03:30), one that comes "
                      "twice is the first.");
    valueClass(
        dateTime,
        [](const Constant& c) { return dateTimeOf(c).timestamp; },
        [](const Constant& c) { return dateTimeText(dateTimeOf(c)); });
    dayProperties(dateTime, weekday.type(), [](const Constant& c) { return dateTimeOf(c).day(); });
    intProperty(
        dateTime,
        "hour",
        INT,
        [](const Constant& c) { return dateTimeOf(c).timeOfDay() / MS_PER_HOUR; },
        "The hour, 0–23.");
    intProperty(
        dateTime,
        "minute",
        INT,
        [](const Constant& c) { return dateTimeOf(c).timeOfDay() / MS_PER_MINUTE % 60; },
        "The minute, 0–59.");
    intProperty(
        dateTime,
        "second",
        INT,
        [](const Constant& c) { return dateTimeOf(c).timeOfDay() / MS_PER_SECOND % 60; },
        "The second, 0–59.");
    intProperty(
        dateTime,
        "millisecond",
        INT,
        [](const Constant& c) { return dateTimeOf(c).timeOfDay() % MS_PER_SECOND; },
        "The millisecond, 0–999.");
    intProperty(
        dateTime,
        "timestamp",
        INT,
        [](const Constant& c) { return dateTimeOf(c).timestamp; },
        "The milliseconds since 1970-01-01 00:00 UTC, as `time::now()`.");
    dateTime.property(
        "date",
        classes.date->type(),
        [classes](NativeContext& context, Args args) { return makeDate(context, classes, dateTimeOf(args[0]).day()); },
        {},
        "Its day, without the time.");
    dateTime.property(
        "zone",
        STRING,
        [](NativeContext& context, Args args) { return context.makeString(dateTimeOf(args[0]).zone->name); },
        {},
        "The name of its time zone: `Europe/Rome`, `UTC`, or `+02:00` for a fixed distance from UTC.");
    dateTime.property(
        "offset",
        classes.duration->type(),
        [classes](NativeContext& context, Args args) {
            return makeDuration(context, classes, dateTimeOf(args[0]).offset);
        },
        {},
        "How much the clocks of its zone are ahead of UTC at this instant.");
    dateTime.property(
        "isDaylightTime",
        BOOL,
        [](NativeContext&, Args args) { return scalar(dateTimeOf(args[0]).isDaylightTime); },
        {},
        "Whether its zone has the daylight saving time at this instant.");

    dateTime.staticFunction(
        "now",
        fn({STRING}, type),
        [classes](NativeContext& context, Args args) {
            constexpr const char* FUNCTION = "time::DateTime::now";
            return makeDateTime(
                context,
                classes,
                checkedInstant(FUNCTION, currentTimestamp(context), zoneOf(context, FUNCTION, asString(args[0]))));
        },
        {{"zone", Variant(RawString("local"))}});
    dateTime.staticFunction(
        "fromTimestamp",
        fn({INT, STRING}, type),
        [classes](NativeContext& context, Args args) {
            constexpr const char* FUNCTION = "time::DateTime::fromTimestamp";
            return makeDateTime(context,
                                classes,
                                checkedInstant(FUNCTION, asInt(args[0]), zoneOf(context, FUNCTION, asString(args[1]))));
        },
        {"milliseconds", {"zone", Variant(RawString("local"))}});
    dateTime.staticFunction(
        "parse",
        fn({STRING, OPTIONAL_STRING, STRING, STRING}, orError(type)),
        [classes](NativeContext& context, Args args) { return parseDateTime(context, classes, args); },
        {"text",
         {"pattern", Variant()},
         {"zone", Variant(RawString("local"))},
         {"language", Variant(RawString("en"))}});
    // T82: `#[derive(json)]` (compilerjson.cpp). The text must tell its zone: the same instant on every computer.
    dateTime.staticFunction("$fromJson", fn({STRING}, orError(type)), [classes](NativeContext& context, Args args) {
        return readDateTime(context, classes, asString(args[0]), nullptr);
    });
    dateTime.document("now", "This instant, in a time zone (the one of the computer by default).");
    dateTime.document("fromTimestamp", "The instant `milliseconds` after 1970-01-01 00:00 UTC (`time::now()`).");
    dateTime.document("parse",
                      "The date and time written in a text, as ISO 8601 (`2026-11-27T14:30+01:00`, `2026-11-27 14:30`) "
                      "or as a pattern says, or the `error` E0529. `zone` is the time zone of a text that does not "
                      "tell it.");

    dateTime.method("add",
                    fn({classes.duration->type()}, type),
                    [classes](NativeContext& context, Args args) {
                        const auto& value = dateTimeOf(args[0]);
                        return makeDateTime(context,
                                            classes,
                                            checkedInstant("time::DateTime + time::Duration",
                                                           checkedAdd(value.timestamp, durationOf(args[1])),
                                                           value.zone));
                    },
                    {"duration"});
    dateTime.method("subtract",
                    fn({type}, classes.duration->type()),
                    [classes](NativeContext& context, Args args) {
                        return makeDuration(
                            context, classes, dateTimeOf(args[0]).timestamp - dateTimeOf(args[1]).timestamp);
                    },
                    {"other"});
    dateTime.implements(TypeConstraint::Add).implements(TypeConstraint::Subtract);

    // The same time on the clocks of another day.
    const auto onAnotherDay = [classes](const char* function, Day (*move)(const std::string&, Day, ikiint64_t)) {
        return [classes, function, move](NativeContext& context, Args args) {
            const auto& value = dateTimeOf(args[0]);
            return makeDateTime(
                context,
                classes,
                checkedLocalTime(function, move(function, value.day(), asInt(args[1])), value.timeOfDay(), value.zone));
        };
    };
    dateTime.method("plusDays", fn({INT}, type), onAnotherDay("time::DateTime.plusDays", plusDays), {"count"});
    dateTime.method("plusWeeks", fn({INT}, type), onAnotherDay("time::DateTime.plusWeeks", plusWeeks), {"count"});
    dateTime.method("plusMonths", fn({INT}, type), onAnotherDay("time::DateTime.plusMonths", plusMonths), {"count"});
    dateTime.method("plusYears",
                    fn({INT}, type),
                    onAnotherDay("time::DateTime.plusYears",
                                 [](const std::string& function, Day day, ikiint64_t years) {
                                     return plusMonths(function, day, monthsOfYears(function, years));
                                 }),
                    {"count"});
    dateTime.method(
        "inZone",
        fn({STRING}, type),
        [classes](NativeContext& context, Args args) {
            constexpr const char* FUNCTION = "time::DateTime.inZone";
            return makeDateTime(
                context,
                classes,
                checkedInstant(FUNCTION, dateTimeOf(args[0]).timestamp, zoneOf(context, FUNCTION, asString(args[1]))));
        },
        {"zone"});
    dateTime.method("format",
                    fn({format, STRING}, STRING),
                    [](NativeContext& context, Args args) {
                        return formatted(
                            context, "time::DateTime.format", args[1], asString(args[2]), dateTimeOf(args[0]), false);
                    },
                    {"pattern", {"language", Variant(RawString("en"))}});
    dateTime.document("add", "The instant `duration` later: `t + duration` (`t - duration` before).");
    dateTime.document("subtract", "The time from `other` to this instant: `end - start`.");
    dateTime.document("plusDays",
                      "The same time `count` days later (before, when negative): not always 24 hours each, when the "
                      "clocks change.");
    dateTime.document("plusWeeks", "The same time `count` weeks later (before, when negative).");
    dateTime.document("plusMonths", "The same time `count` months later, on the last day of a shorter month.");
    dateTime.document("plusYears", "The same time `count` years later; February 29 becomes 28 when there is none.");
    dateTime.document("inZone", "The same instant in another time zone.");
    dateTime.document("format",
                      "The date and time written as a pattern says (`\"dd/MM/yyyy HH:mm\"`) or in a style of the "
                      "language (`time::Style::Long`, with the hours and minutes).");
}

} // namespace

SystemTime ikizama::core::stdlib::support::systemTime(NativeContext& context)
{
    if (const auto* determinism = context.determinism()) {
        return SystemTime(determinism->now());
    }

    return std::chrono::floor<SystemTime::duration>(std::chrono::system_clock::now());
}

void ikizama::core::stdlib::support::addTime(NativeRegistry& registry)
{
    auto& time = registry.module("time");
    time.add(
        "clock", fn({}, REAL), [](NativeContext& context, Args) { return scalar(seconds(monotonicTime(context))); });
    time.add("now", fn({}, INT), [](NativeContext& context, Args) { return scalar(currentTimestamp(context)); });
    // T44h: how long a function takes, its result dropped.
    const auto result = Type::typeParameter("T", "T");
    time.add("measure",
             Type::genericFunction({result}, {Type::function({}, result)}, REAL),
             [result](NativeContext& context, Args args) {
                 const auto start = monotonicTime(context);
                 context.callFunction(args[0], {}, result);
                 return scalar(seconds(monotonicTime(context) - start));
             });
    time.parameters("measure", {"work"});
    time.document(
        "measure",
        "Calls `work` once and returns the seconds it took, from the monotonic clock of `clock`. Its result is "
        "dropped; its runtime errors go on.");

    // T44g.
    time.add("localZone", fn({}, STRING), [](NativeContext& context, Args) {
        return context.makeString(localZone(context)->name);
    });
    time.document("localZone", "The name of the time zone of the computer (`Europe/Rome`), the one called `local`.");
    time.add("zones", fn({}, STRING_LIST), [](NativeContext& context, Args) {
        UErrorCode status = U_ZERO_ERROR;
        const std::unique_ptr<icu::StringEnumeration> ids(
            icu::TimeZone::createTimeZoneIDEnumeration(UCAL_ZONE_TYPE_CANONICAL_LOCATION, nullptr, nullptr, status));
        std::vector<RawString> names{"UTC"};

        while (U_SUCCESS(status) && ids) {
            const auto* id = ids->snext(status);

            if (!id) {
                break;
            }

            std::string name;
            id->toUTF8String(name);
            names.push_back(std::move(name));
        }

        std::sort(names.begin(), names.end());
        names.erase(std::unique(names.begin(), names.end()), names.end());
        return makeStringList(context, names);
    });
    time.document("zones", "The names of the time zones of the world (`Asia/Tokyo`), sorted, and `UTC`.");

    const auto& weekday = time.addEnum("Weekday",
                                       std::vector<std::pair<RawString, ikiint64_t>>{{"Monday", 1},
                                                                                     {"Tuesday", 2},
                                                                                     {"Wednesday", 3},
                                                                                     {"Thursday", 4},
                                                                                     {"Friday", 5},
                                                                                     {"Saturday", 6},
                                                                                     {"Sunday", 7}});
    time.document("Weekday", "A day of the week, from `Monday` (1) to `Sunday` (7).");
    const auto& style = time.addEnum("Style", {"Short", "Medium", "Long", "Full"});
    time.document("Style",
                  "How long the text of a date is in a language: from `Short` (11/27/26) to `Full` (Friday, November "
                  "27, 2026).");
    // A pattern, or a style.
    const auto format = Type::unionOf({STRING, style.type()});

    auto& duration = time.addClass("Duration");
    auto& date = time.addClass("Date");
    auto& dateTime = time.addClass("DateTime");
    const Classes classes{&date, &dateTime, &duration};
    addDuration(time, duration, classes);
    addDate(time, date, weekday, format, classes);
    addDateTime(time, dateTime, weekday, format, classes);

    // T82.
    time.add("sleep",
             fn({duration.type()}, NONE),
             [](NativeContext& context, Args args) {
                 sleep(context, std::chrono::milliseconds(durationOf(args[0])));
                 return none();
             },
             {"duration"});
    time.waits("sleep");
    time.document("sleep",
                  "Waits for this time; a duration of 0, or negative, does not wait. The whole program waits: in an "
                  "application with windows use `ui::after`.");
}
