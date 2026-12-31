// The module `time`: the calendar, the time zones, the instants.
#include "timevalues.h"

#include <unicode/basictz.h>
#include <unicode/timezone.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace ikizama::core::stdlib::support::calendar {

bool isLeap(ikiint64_t year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

ikiint64_t daysInMonth(ikiint64_t year, ikiint64_t month)
{
    constexpr std::array<ikiint64_t, 12> days{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && isLeap(year) ? 29 : days[static_cast<std::size_t>(month - 1)];
}

ikiint64_t dayNumber(const YearMonthDay& date)
{
    const std::chrono::year_month_day day{std::chrono::year(static_cast<int>(date.year)),
                                          std::chrono::month(static_cast<unsigned>(date.month)),
                                          std::chrono::day(static_cast<unsigned>(date.day))};
    return std::chrono::sys_days(day).time_since_epoch().count();
}

const ikiint64_t FIRST_DAY = dayNumber({MIN_YEAR, 1, 1});
const ikiint64_t LAST_DAY = dayNumber({MAX_YEAR, 12, 31});

YearMonthDay partsOf(Day day)
{
    const std::chrono::year_month_day date{
        std::chrono::sys_days(std::chrono::days(static_cast<std::chrono::days::rep>(day.number)))};
    return {static_cast<int>(date.year()),
            static_cast<ikiint64_t>(static_cast<unsigned>(date.month())),
            static_cast<ikiint64_t>(static_cast<unsigned>(date.day()))};
}

ikiint64_t weekdayOf(Day day)
{
    return ((day.number + 3) % 7 + 7) % 7 + 1;
}

ikiint64_t dayOfYear(Day day)
{
    return day.number - dayNumber({partsOf(day).year, 1, 1}) + 1;
}

Day thursdayOf(Day day)
{
    return {day.number + 4 - weekdayOf(day)};
}

ikiint64_t floorDivide(ikiint64_t a, ikiint64_t b)
{
    return a / b - (a % b < 0 ? 1 : 0);
}

namespace {

[[noreturn]] void outOfCalendar(const std::string& function)
{
    invalidArgument(function + ": the result is out of the calendar (the years 1 to 9999)");
}

Day checkedDay(const std::string& function, ikiint64_t number)
{
    if (number < FIRST_DAY || number > LAST_DAY) {
        outOfCalendar(function);
    }

    return {number};
}

} // namespace

std::string mistakeOf(const YearMonthDay& date)
{
    if (date.year < MIN_YEAR || date.year > MAX_YEAR) {
        return "the year " + std::to_string(date.year) + " is not between 1 and 9999";
    }

    if (date.month < 1 || date.month > 12) {
        return "there is no month " + std::to_string(date.month);
    }

    if (date.day < 1 || date.day > daysInMonth(date.year, date.month)) {
        return "the month " + std::to_string(date.month) + " of " + std::to_string(date.year) + " has no day " +
               std::to_string(date.day);
    }

    return {};
}

Day plusDays(const std::string& function, Day day, ikiint64_t count)
{
    // More than the whole calendar: the sum could overflow.
    if (count < FIRST_DAY - LAST_DAY || count > LAST_DAY - FIRST_DAY) {
        outOfCalendar(function);
    }

    return checkedDay(function, day.number + count);
}

Day plusWeeks(const std::string& function, Day day, ikiint64_t count)
{
    // As above.
    if (count < FIRST_DAY - LAST_DAY || count > LAST_DAY - FIRST_DAY) {
        outOfCalendar(function);
    }

    return plusDays(function, day, count * 7);
}

ikiint64_t monthsBetween(Day from, Day to)
{
    const auto a = partsOf(from);
    const auto b = partsOf(to);
    const auto months = (b.year - a.year) * 12 + b.month - a.month;

    if (months > 0 && b.day < a.day) {
        return months - 1;
    }

    return months < 0 && b.day > a.day ? months + 1 : months;
}

Day plusMonths(const std::string& function, Day day, ikiint64_t count)
{
    constexpr ikiint64_t MONTHS = (MAX_YEAR + 1) * 12;

    if (count < -MONTHS || count > MONTHS) {
        outOfCalendar(function);
    }

    const auto date = partsOf(day);
    const auto months = date.year * 12 + date.month - 1 + count;
    const auto year = floorDivide(months, 12);

    if (year < MIN_YEAR || year > MAX_YEAR) {
        outOfCalendar(function);
    }

    const auto month = months - year * 12 + 1;
    return {dayNumber({year, month, std::min(date.day, daysInMonth(year, month))})};
}

ikiint64_t monthsOfYears(const std::string& function, ikiint64_t years)
{
    if (years < -MAX_YEAR || years > MAX_YEAR) {
        outOfCalendar(function);
    }

    return years * 12;
}

std::string twoDigits(ikiint64_t value)
{
    return (value < 10 ? "0" : "") + std::to_string(value);
}

std::string offsetText(ikiint64_t offset)
{
    const auto seconds = (offset < 0 ? -offset : offset) / MS_PER_SECOND;
    auto text = (offset < 0 ? "-" : "+") + twoDigits(seconds / 3600) + ":" + twoDigits(seconds / 60 % 60);

    if (seconds % 60 != 0) {
        text += ":" + twoDigits(seconds % 60);
    }

    return text;
}

ZonePtr fixedZone(ikiint64_t offset)
{
    const auto make = [](const std::string& name, const std::string& id) {
        return std::make_shared<Zone>(Zone{
            name,
            std::unique_ptr<const icu::TimeZone>(icu::TimeZone::createTimeZone(icu::UnicodeString::fromUTF8(id)))});
    };
    thread_local const ZonePtr utc = make("UTC", "UTC");
    const auto name = offsetText(offset);
    return offset == 0 ? utc : make(name, "GMT" + name);
}

std::optional<ikiint64_t> readOffset(TextReader& reader)
{
    if (reader.take('Z') || reader.take('z')) {
        return 0;
    }

    const bool negative = reader.next() == '-';

    if (!reader.take('+') && !reader.take('-')) {
        return std::nullopt;
    }

    const auto hours = reader.digits(2);
    std::optional<ikiint64_t> minutes = 0;
    std::optional<ikiint64_t> seconds = 0;

    if (reader.take(':')) {
        minutes = reader.digits(2);

        if (reader.take(':')) {
            seconds = reader.digits(2);
        }
    }
    else if (!reader.atEnd()) {
        minutes = reader.digits(2);
    }

    if (!hours || !minutes || !seconds || *minutes > 59 || *seconds > 59) {
        return std::nullopt;
    }

    const auto offset = *hours * MS_PER_HOUR + *minutes * MS_PER_MINUTE + *seconds * MS_PER_SECOND;

    if (offset > 18 * MS_PER_HOUR) {
        return std::nullopt;
    }

    return negative ? -offset : offset;
}

namespace {

// The time zone with a name of the IANA database, nullptr when there is none; made once per thread.
ZonePtr namedZone(const std::string& name)
{
    thread_local std::map<std::string, ZonePtr> zones;

    if (const auto it = zones.find(name); it != zones.end()) {
        return it->second;
    }

    // The other names that ICU makes a zone of ("GMT+2") are written "+02:00" here.
    if (name.starts_with("GMT+") || name.starts_with("GMT-") || name == "Etc/Unknown") {
        return nullptr;
    }

    std::unique_ptr<icu::TimeZone> rules(icu::TimeZone::createTimeZone(icu::UnicodeString::fromUTF8(name)));

    if (!rules || *rules == icu::TimeZone::getUnknown()) {
        return nullptr;
    }

    auto zone = std::make_shared<Zone>(Zone{name, std::move(rules)});
    zones.emplace(name, zone);
    return zone;
}

} // namespace

ZonePtr localZone(NativeContext& context)
{
    // T71.
    if (context.determinism()) {
        return fixedZone(0);
    }

    const std::unique_ptr<icu::TimeZone> system(icu::TimeZone::createDefault());

    if (!system) {
        return fixedZone(0);
    }

    icu::UnicodeString id;
    std::string name;
    system->getID(id).toUTF8String(name);

    if (auto zone = namedZone(name)) {
        return zone;
    }

    // A zone without a name of the database: its distance from UTC.
    const auto offset = static_cast<ikiint64_t>(system->getRawOffset());
    return fixedZone(offset > -18 * MS_PER_HOUR && offset < 18 * MS_PER_HOUR ? offset : 0);
}

ZonePtr zoneOf(NativeContext& context, const std::string& function, const RawString& name)
{
    if (name == "local") {
        return localZone(context);
    }

    if (name == "UTC") {
        return fixedZone(0);
    }

    if (name.starts_with('+') || name.starts_with('-')) {
        TextReader reader(name);

        if (const auto offset = readOffset(reader); offset && reader.atEnd()) {
            return fixedZone(*offset);
        }
    }
    else if (auto zone = namedZone(name)) {
        return zone;
    }

    invalidArgument(function + ": there is no time zone " + quote(name) +
                    " (e.g. \"Europe/Rome\", \"UTC\", \"+02:00\", \"local\")");
}

const DateValue& dateOf(const Constant& value)
{
    return *hostData<DateValue>(value);
}

const DateTimeValue& dateTimeOf(const Constant& value)
{
    return *hostData<DateTimeValue>(value);
}

ikiint64_t durationOf(const Constant& value)
{
    return hostData<DurationValue>(value)->milliseconds;
}

Constant makeDate(NativeContext& context, const Classes& classes, Day day)
{
    return context.makeInstance(*classes.date, std::make_shared<DateValue>(DateValue{day}));
}

Constant makeDuration(NativeContext& context, const Classes& classes, ikiint64_t milliseconds)
{
    return context.makeInstance(*classes.duration, std::make_shared<DurationValue>(DurationValue{milliseconds}));
}

Constant makeDateTime(NativeContext& context, const Classes& classes, DateTimeValue value)
{
    return context.makeInstance(*classes.dateTime, std::make_shared<DateTimeValue>(std::move(value)));
}

namespace {

// An instant in a zone; nullopt out of the calendar.
std::optional<DateTimeValue> instantIn(ikiint64_t timestamp, ZonePtr zone)
{
    // A day more on each side for the zones: no overflow below.
    if (timestamp < (FIRST_DAY - 1) * MS_PER_DAY || timestamp > (LAST_DAY + 2) * MS_PER_DAY) {
        return std::nullopt;
    }

    UErrorCode status = U_ZERO_ERROR;
    std::int32_t raw = 0;
    std::int32_t daylight = 0;
    zone->rules->getOffset(static_cast<UDate>(timestamp), false, raw, daylight, status);

    if (U_FAILURE(status)) {
        throw NativeError("E0508", "time: no rules for the time zone " + quote(zone->name));
    }

    DateTimeValue value{timestamp, std::move(zone), ikiint64_t{raw} + daylight, daylight != 0};
    const auto day = value.day().number;

    if (day < FIRST_DAY || day > LAST_DAY) {
        return std::nullopt;
    }

    return value;
}

} // namespace

DateTimeValue checkedInstant(const std::string& function, ikiint64_t timestamp, ZonePtr zone)
{
    auto value = instantIn(timestamp, std::move(zone));

    if (!value) {
        outOfCalendar(function);
    }

    return *std::move(value);
}

std::optional<DateTimeValue> localTime(Day day, ikiint64_t timeOfDay, ZonePtr zone)
{
    const auto local = day.number * MS_PER_DAY + timeOfDay;
    UErrorCode status = U_ZERO_ERROR;
    std::int32_t raw = 0;
    std::int32_t daylight = 0;

    if (const auto* rules = dynamic_cast<const icu::BasicTimeZone*>(zone->rules.get())) {
        rules->getOffsetFromLocal(
            static_cast<UDate>(local), UCAL_TZ_LOCAL_FORMER, UCAL_TZ_LOCAL_FORMER, raw, daylight, status);
    }
    else {
        zone->rules->getOffset(static_cast<UDate>(local), true, raw, daylight, status);
    }

    if (U_FAILURE(status)) {
        throw NativeError("E0508", "time: no rules for the time zone " + quote(zone->name));
    }

    return instantIn(local - raw - daylight, std::move(zone));
}

DateTimeValue checkedLocalTime(const std::string& function, Day day, ikiint64_t timeOfDay, ZonePtr zone)
{
    auto value = localTime(day, timeOfDay, std::move(zone));

    if (!value) {
        outOfCalendar(function);
    }

    return *std::move(value);
}

std::string mistakeOfTime(ikiint64_t hour, ikiint64_t minute, ikiint64_t second, ikiint64_t millisecond)
{
    const auto check = [](const char* what, ikiint64_t value, ikiint64_t maximum) {
        return value >= 0 && value <= maximum ? std::string()
                                              : std::string("the ") + what + " " + std::to_string(value) +
                                                    " is not between 0 and " + std::to_string(maximum);
    };

    for (const auto& mistake : {check("hour", hour, 23),
                                check("minute", minute, 59),
                                check("second", second, 59),
                                check("millisecond", millisecond, 999)}) {
        if (!mistake.empty()) {
            return mistake;
        }
    }

    return {};
}

ikiint64_t timeOfDay(ikiint64_t hour, ikiint64_t minute, ikiint64_t second, ikiint64_t millisecond)
{
    return hour * MS_PER_HOUR + minute * MS_PER_MINUTE + second * MS_PER_SECOND + millisecond;
}

ikiint64_t checkedTimeOfDay(
    const std::string& function, ikiint64_t hour, ikiint64_t minute, ikiint64_t second, ikiint64_t millisecond)
{
    if (const auto mistake = mistakeOfTime(hour, minute, second, millisecond); !mistake.empty()) {
        invalidArgument(function + ": " + mistake);
    }

    return timeOfDay(hour, minute, second, millisecond);
}

std::chrono::nanoseconds monotonicTime(NativeContext& context)
{
    if (const auto* determinism = context.determinism()) {
        return determinism->elapsed();
    }

    return std::chrono::steady_clock::now().time_since_epoch();
}

ikireal64_t seconds(std::chrono::nanoseconds time)
{
    return std::chrono::duration<ikireal64_t>(time).count();
}

ikiint64_t currentTimestamp(NativeContext& context)
{
    const auto now = systemTime(context).time_since_epoch();
    return static_cast<ikiint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

} // namespace ikizama::core::stdlib::support::calendar
