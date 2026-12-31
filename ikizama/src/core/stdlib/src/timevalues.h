#pragma once

// The values of the module `time` (T44g: time.cpp): the days of the calendar, the time zones, the instants (calendar.cpp), and
// their texts (timetext.cpp).
#include "support.h"

#include <unicode/timezone.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::core::stdlib::support::calendar {

using namespace common;

constexpr ikiint64_t MS_PER_SECOND = 1000;
constexpr ikiint64_t MS_PER_MINUTE = 60 * MS_PER_SECOND;
constexpr ikiint64_t MS_PER_HOUR = 60 * MS_PER_MINUTE;
constexpr ikiint64_t MS_PER_DAY = 24 * MS_PER_HOUR;

constexpr ikiint64_t MIN_YEAR = 1;
constexpr ikiint64_t MAX_YEAR = 9999;

// ---------------------------------------------------------------------------------------------------------------------
// The calendar

// The days since 1970-01-01 of a day that exists.
struct Day
{
    ikiint64_t number = 0;
};

struct YearMonthDay
{
    ikiint64_t year = 1970;
    ikiint64_t month = 1;
    ikiint64_t day = 1;
};

// ---------------------------------------------------------------------------------------------------------------------
// The time zones

struct Zone
{
    // "Europe/Rome", "UTC", "+02:00".
    std::string name;
    std::unique_ptr<const icu::TimeZone> rules;
};

using ZonePtr = std::shared_ptr<const Zone>;

// Reads a text from its start, a part at a time.
class TextReader
{
public:
    explicit TextReader(std::string_view text) : m_text(text)
    {
    }

    [[nodiscard]] bool atEnd() const
    {
        return m_text.empty();
    }

    [[nodiscard]] char next() const
    {
        return m_text.empty() ? '\0' : m_text.front();
    }

    [[nodiscard]] bool nextIsDigit() const
    {
        return next() >= '0' && next() <= '9';
    }

    bool take(char c)
    {
        if (m_text.empty() || m_text.front() != c) {
            return false;
        }

        m_text.remove_prefix(1);
        return true;
    }

    bool take(std::string_view word)
    {
        if (!m_text.starts_with(word)) {
            return false;
        }

        m_text.remove_prefix(word.size());
        return true;
    }

    // Exactly count digits.
    std::optional<ikiint64_t> digits(std::size_t count)
    {
        ikiint64_t value = 0;

        if (m_text.size() < count) {
            return std::nullopt;
        }

        for (std::size_t i = 0; i < count; ++i) {
            if (m_text[i] < '0' || m_text[i] > '9') {
                return std::nullopt;
            }

            value = value * 10 + (m_text[i] - '0');
        }

        m_text.remove_prefix(count);
        return value;
    }

    // One digit or more; nullopt also when the number does not fit.
    std::optional<ikiint64_t> number()
    {
        ikiint64_t value = 0;
        const auto [end, error] = std::from_chars(m_text.data(), m_text.data() + m_text.size(), value);

        if (!nextIsDigit() || error != std::errc()) {
            return std::nullopt;
        }

        m_text.remove_prefix(static_cast<std::size_t>(end - m_text.data()));
        return value;
    }

    void skipSpaces()
    {
        while (take(' ')) {
        }
    }

private:
    std::string_view m_text;
};

// ---------------------------------------------------------------------------------------------------------------------
// The values

ikiint64_t floorDivide(ikiint64_t a, ikiint64_t b);

// The first and the last day of the calendar.
extern const ikiint64_t FIRST_DAY;
extern const ikiint64_t LAST_DAY;

struct DateValue
{
    Day day;
};

struct DurationValue
{
    ikiint64_t milliseconds = 0;
};

struct DateTimeValue
{
    // Since 1970-01-01 00:00 UTC.
    ikiint64_t timestamp = 0;
    ZonePtr zone;
    // The local time minus UTC, and whether it has the hour of the daylight saving time.
    ikiint64_t offset = 0;
    bool isDaylightTime = false;

    // The milliseconds since 1970-01-01 00:00 on the clocks of the zone.
    [[nodiscard]] ikiint64_t local() const
    {
        return timestamp + offset;
    }
    [[nodiscard]] Day day() const
    {
        return {floorDivide(local(), MS_PER_DAY)};
    }
    [[nodiscard]] ikiint64_t timeOfDay() const
    {
        return local() - day().number * MS_PER_DAY;
    }
};

// The classes of the module, for the functions that make their instances (they live as long as the registry).
struct Classes
{
    const NativeClass* date = nullptr;
    const NativeClass* dateTime = nullptr;
    const NativeClass* duration = nullptr;
};

bool isLeap(ikiint64_t year);

ikiint64_t daysInMonth(ikiint64_t year, ikiint64_t month);

ikiint64_t dayNumber(const YearMonthDay& date);

YearMonthDay partsOf(Day day);

// 1 (Monday) to 7 (Sunday), as ISO 8601.
ikiint64_t weekdayOf(Day day);

ikiint64_t dayOfYear(Day day);

// The Thursday of the week of a day: the year that has it is the one of the week (ISO 8601).
Day thursdayOf(Day day);

// What is wrong with the parts of a day, empty when it exists.
std::string mistakeOf(const YearMonthDay& date);

Day plusDays(const std::string& function, Day day, ikiint64_t count);

Day plusWeeks(const std::string& function, Day day, ikiint64_t count);

// The whole months from a day to another one, negative when it is before: a month is whole at the same day.
ikiint64_t monthsBetween(Day from, Day to);

// The same day of another month, or the last day of a shorter one.
Day plusMonths(const std::string& function, Day day, ikiint64_t count);

ikiint64_t monthsOfYears(const std::string& function, ikiint64_t years);

std::string twoDigits(ikiint64_t value);

// "+02:00"; with the seconds, when it has them (the local times before the time zones).
std::string offsetText(ikiint64_t offset);

// A fixed distance from UTC, at most 18 hours (checked by the callers); the one of UTC made once per thread.
ZonePtr fixedZone(ikiint64_t offset);

// "Z", "+02:00", "+0200", "+02", also with seconds after a colon ("+00:49:56"): the offset in milliseconds.
std::optional<ikiint64_t> readOffset(TextReader& reader);

// The time zone of the computer; UTC when the system does not tell it, and in a deterministic run.
ZonePtr localZone(NativeContext& context);

// The zone of an argument `zone`: E0505 when there is none with this name.
ZonePtr zoneOf(NativeContext& context, const std::string& function, const RawString& name);

const DateValue& dateOf(const Constant& value);

const DateTimeValue& dateTimeOf(const Constant& value);

ikiint64_t durationOf(const Constant& value);

Constant makeDate(NativeContext& context, const Classes& classes, Day day);

Constant makeDuration(NativeContext& context, const Classes& classes, ikiint64_t milliseconds);

Constant makeDateTime(NativeContext& context, const Classes& classes, DateTimeValue value);

DateTimeValue checkedInstant(const std::string& function, ikiint64_t timestamp, ZonePtr zone);

// The instant when the clocks of a zone show a time. The clocks put forward skip some times: the time is moved forward
// by as much (02:30 is 03:30). Put back they show some times twice: the first one.
std::optional<DateTimeValue> localTime(Day day, ikiint64_t timeOfDay, ZonePtr zone);

DateTimeValue checkedLocalTime(const std::string& function, Day day, ikiint64_t timeOfDay, ZonePtr zone);

// What is wrong with a time of the day, empty when it exists.
std::string mistakeOfTime(ikiint64_t hour, ikiint64_t minute, ikiint64_t second, ikiint64_t millisecond);

ikiint64_t timeOfDay(ikiint64_t hour, ikiint64_t minute, ikiint64_t second, ikiint64_t millisecond);

ikiint64_t checkedTimeOfDay(
    const std::string& function, ikiint64_t hour, ikiint64_t minute, ikiint64_t second, ikiint64_t millisecond);

// The clock of `time::clock()` and `time::measure()`, which never goes back.
std::chrono::nanoseconds monotonicTime(NativeContext& context);

ikireal64_t seconds(std::chrono::nanoseconds time);

ikiint64_t currentTimestamp(NativeContext& context);

std::string dateText(Day day);

// ISO 8601: "2026-11-27T14:30:00+01:00", with the milliseconds when they are not 0.
std::string dateTimeText(const DateTimeValue& value);

// "2h 5m"; "0s" for nothing.
std::string durationText(ikiint64_t milliseconds);

[[noreturn]] void durationOverflow();

ikiint64_t checkedAdd(ikiint64_t a, ikiint64_t b);

ikiint64_t checkedNegate(ikiint64_t a);

ikiint64_t checkedMultiply(ikiint64_t a, ikiint64_t b);

// "2h 5m", "-1d 30s", "90m": nullopt when it is not a duration.
std::optional<ikiint64_t> readDuration(std::string_view text);

Constant formatted(NativeContext& context,
                   const std::string& function,
                   const Constant& how,
                   const RawString& language,
                   const DateTimeValue& value,
                   bool onlyDate);

Constant notA(NativeContext& context,
              const char* what,
              const RawString& text,
              const std::string& expected,
              const std::string& mistake = {});

Constant parseDate(
    NativeContext& context, const Classes& classes, const RawString& text, const Constant& pattern, Args language);

// ISO 8601, `2026-11-27T14:30:00+01:00`; zone is the one of a text that does not tell it (nullptr: it must).
Constant readDateTime(NativeContext& context, const Classes& classes, const RawString& text, ZonePtr zone);

Constant parseDateTime(NativeContext& context, const Classes& classes, Args args);

} // namespace ikizama::core::stdlib::support::calendar
