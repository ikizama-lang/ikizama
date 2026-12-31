#include <ikizama/core/common/determinism.h>

namespace ikizama {
namespace core {
namespace common {

namespace {

// Reads a text from its start, a part at a time.
class Reader
{
public:
    explicit Reader(std::string_view text) : m_text(text)
    {
    }

    // Exactly `count` decimal digits.
    std::optional<int> digits(std::size_t count)
    {
        if (m_text.size() < count) {
            return std::nullopt;
        }

        int value = 0;

        for (const char c : m_text.substr(0, count)) {
            if (c < '0' || c > '9') {
                return std::nullopt;
            }

            value = value * 10 + (c - '0');
        }

        m_text.remove_prefix(count);
        return value;
    }

    bool take(char c)
    {
        if (!m_text.starts_with(c)) {
            return false;
        }

        m_text.remove_prefix(1);
        return true;
    }

    [[nodiscard]] bool atEnd() const
    {
        return m_text.empty();
    }

private:
    std::string_view m_text;
};

// `hh:mm`.
std::optional<std::chrono::minutes> hoursAndMinutes(Reader& reader, int maxHour)
{
    const auto hour = reader.digits(2);

    if (!hour || !reader.take(':')) {
        return std::nullopt;
    }

    const auto minute = reader.digits(2);

    if (!minute || *hour > maxHour || *minute > 59) {
        return std::nullopt;
    }

    return std::chrono::hours(*hour) + std::chrono::minutes(*minute);
}

// `Z`, `+hh:mm` or `-hh:mm`.
std::optional<std::chrono::minutes> distanceFromUtc(Reader& reader)
{
    if (reader.take('Z')) {
        return std::chrono::minutes(0);
    }

    const bool behind = reader.take('-');

    if (!behind && !reader.take('+')) {
        return std::nullopt;
    }

    const auto distance = hoursAndMinutes(reader, 17);
    return distance && behind ? std::optional(-*distance) : distance;
}

} // namespace

std::optional<std::int64_t> parseInstant(std::string_view text)
{
    Reader reader(text);
    const auto year = reader.digits(4);
    const bool yearEnds = reader.take('-');
    const auto month = reader.digits(2);
    const bool monthEnds = reader.take('-');
    const auto day = reader.digits(2);

    if (!year || !yearEnds || !month || !monthEnds || !day) {
        return std::nullopt;
    }

    const std::chrono::year_month_day date(std::chrono::year(*year),
                                           std::chrono::month(static_cast<unsigned>(*month)),
                                           std::chrono::day(static_cast<unsigned>(*day)));

    if (!date.ok() || *year < 1) {
        return std::nullopt;
    }

    const auto first = std::chrono::sys_days(std::chrono::year(1) / 1 / 1);
    const auto end = std::chrono::sys_days(std::chrono::year(10000) / 1 / 1);
    std::chrono::sys_time<std::chrono::milliseconds> instant = std::chrono::sys_days(date);

    if (!reader.atEnd()) {
        if (!reader.take('T')) {
            return std::nullopt;
        }

        const auto time = hoursAndMinutes(reader, 23);

        if (!time) {
            return std::nullopt;
        }

        instant += *time;

        if (reader.take(':')) {
            const auto second = reader.digits(2);

            if (!second || *second > 59) {
                return std::nullopt;
            }

            instant += std::chrono::seconds(*second);

            if (reader.take('.')) {
                const auto millisecond = reader.digits(3);

                if (!millisecond) {
                    return std::nullopt;
                }

                instant += std::chrono::milliseconds(*millisecond);
            }
        }

        const auto distance = distanceFromUtc(reader);

        if (!distance || !reader.atEnd()) {
            return std::nullopt;
        }

        instant -= *distance;
    }

    if (instant < first || instant >= end) {
        return std::nullopt;
    }

    return static_cast<std::int64_t>(instant.time_since_epoch().count());
}

} // namespace common
} // namespace core
} // namespace ikizama
