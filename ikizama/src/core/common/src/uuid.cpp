#include <ikizama/core/common/uuid.h>

#include <ikizama/core/common/md5.h>
#include <ikizama/core/common/sha1.h>

#include <algorithm>
#include <cstddef>

using namespace ikizama::core::common;

namespace {

constexpr std::uint64_t VERSION_MASK = 0xF000;
constexpr std::uint64_t VARIANT_RFC = std::uint64_t{0b10} << 62;
// The bits of the second half after the variant.
constexpr std::uint64_t LOW_BITS = (std::uint64_t{1} << 62) - 1;

constexpr std::int64_t TICKS_PER_MS = 10'000;
// The steps of 100 ns from 1582-10-15 (the Gregorian calendar) to 1970-01-01.
constexpr std::int64_t GREGORIAN_TO_UNIX = 0x01B21DD213814000;
constexpr std::uint64_t GREGORIAN_TIME_BITS = (std::uint64_t{1} << 60) - 1;

int hexValue(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }

    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }

    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }

    return -1;
}

bool isHyphenPlace(std::size_t index)
{
    return index == 8 || index == 13 || index == 18 || index == 23;
}

// 32 digits, with the hyphens in their places or without any.
std::optional<Uuid> parseDigits(std::string_view text, bool hyphens)
{
    if (text.size() != (hyphens ? 36u : 32u)) {
        return std::nullopt;
    }

    Uuid uuid;

    for (std::size_t i = 0; i < text.size(); ++i) {
        if (hyphens && isHyphenPlace(i)) {
            if (text[i] != '-') {
                return std::nullopt;
            }

            continue;
        }

        const auto value = hexValue(text[i]);

        if (value < 0) {
            return std::nullopt;
        }

        uuid.high = (uuid.high << 4) | (uuid.low >> 60);
        uuid.low = (uuid.low << 4) | static_cast<std::uint64_t>(value);
    }

    return uuid;
}

bool startsWithUrn(std::string_view text)
{
    constexpr std::string_view URN = "urn:uuid:";
    return text.size() >= URN.size() && std::equal(URN.begin(), URN.end(), text.begin(), [](char expected, char c) {
               return expected == (c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
           });
}

Uuid withVersion(Uuid uuid, std::uint64_t version)
{
    uuid.high = (uuid.high & ~VERSION_MASK) | (version << 12);
    uuid.low = (uuid.low & LOW_BITS) | VARIANT_RFC;
    return uuid;
}

Uuid fromDigest(const std::string& digest, std::uint64_t version)
{
    return withVersion(*uuidFromBytes(std::string_view(digest).substr(0, 16)), version);
}

} // namespace

std::string ikizama::core::common::uuidText(const Uuid& uuid)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string text;
    text.reserve(36);

    for (const auto half : {uuid.high, uuid.low}) {
        for (int shift = 60; shift >= 0; shift -= 4) {
            if (isHyphenPlace(text.size())) {
                text += '-';
            }

            text += digits[(half >> shift) & 0xF];
        }
    }

    return text;
}

std::optional<Uuid> ikizama::core::common::parseUuid(std::string_view text)
{
    if (text.size() == 38 && text.front() == '{' && text.back() == '}') {
        return parseDigits(text.substr(1, 36), true);
    }

    if (startsWithUrn(text)) {
        return parseDigits(text.substr(9), true);
    }

    return parseDigits(text, text.size() != 32);
}

std::string ikizama::core::common::uuidBytes(const Uuid& uuid)
{
    std::string bytes;
    bytes.reserve(16);

    for (const auto half : {uuid.high, uuid.low}) {
        for (int shift = 56; shift >= 0; shift -= 8) {
            bytes += static_cast<char>((half >> shift) & 0xFF);
        }
    }

    return bytes;
}

std::optional<Uuid> ikizama::core::common::uuidFromBytes(std::string_view bytes)
{
    if (bytes.size() != 16) {
        return std::nullopt;
    }

    Uuid uuid;

    for (const auto c : bytes) {
        uuid.high = (uuid.high << 8) | (uuid.low >> 56);
        uuid.low = (uuid.low << 8) | static_cast<std::uint8_t>(c);
    }

    return uuid;
}

UuidVariant ikizama::core::common::uuidVariant(const Uuid& uuid)
{
    const auto bits = uuid.low >> 61;

    if (bits < 0b100) {
        return UuidVariant::Ncs;
    }

    if (bits < 0b110) {
        return UuidVariant::Rfc;
    }

    return bits == 0b110 ? UuidVariant::Microsoft : UuidVariant::Future;
}

std::optional<int> ikizama::core::common::uuidVersion(const Uuid& uuid)
{
    if (uuidVariant(uuid) != UuidVariant::Rfc) {
        return std::nullopt;
    }

    return static_cast<int>((uuid.high & VERSION_MASK) >> 12);
}

std::optional<std::int64_t> ikizama::core::common::uuidTimestamp(const Uuid& uuid)
{
    const auto version = uuidVersion(uuid);

    if (version == 7) {
        return static_cast<std::int64_t>(uuid.high >> 16);
    }

    const auto first = uuid.high >> 32;
    const auto middle = (uuid.high >> 16) & 0xFFFF;
    const auto last = uuid.high & 0xFFF;
    std::uint64_t time = 0;

    if (version == 1) {
        time = (last << 48) | (middle << 32) | first;
    }
    else if (version == 6) {
        time = (first << 28) | (middle << 12) | last;
    }
    else {
        return std::nullopt;
    }

    const auto ticks = static_cast<std::int64_t>(time) - GREGORIAN_TO_UNIX;
    // Rounded down, also before 1970.
    return ticks / TICKS_PER_MS - (ticks % TICKS_PER_MS < 0 ? 1 : 0);
}

Uuid ikizama::core::common::randomUuid(const RandomBits& random)
{
    // Two statements: the order of the two calls is given (a seed gives the same UUIDs with every compiler).
    const auto high = random();
    const auto low = random();
    return withVersion({high, low}, 4);
}

Uuid ikizama::core::common::nameUuidMd5(const Uuid& space, std::string_view name)
{
    return fromDigest(md5(uuidBytes(space).append(name)), 3);
}

Uuid ikizama::core::common::nameUuidSha1(const Uuid& space, std::string_view name)
{
    return fromDigest(sha1(uuidBytes(space).append(name)), 5);
}

void UnixTimeUuids::restart(std::int64_t milliseconds, const RandomBits& random)
{
    m_milliseconds = milliseconds;
    // The first bit is 0, to leave room for the ones that follow in the same millisecond.
    m_highBits = random() & 0x7FF;
    m_lowBits = random() & LOW_BITS;
}

Uuid UnixTimeUuids::next(std::int64_t milliseconds, const RandomBits& random)
{
    // 48 bits: until the year 10889.
    milliseconds = std::clamp<std::int64_t>(milliseconds, 0, (std::int64_t{1} << 48) - 1);

    if (milliseconds > m_milliseconds || milliseconds < m_milliseconds - CLOCK_TOLERANCE_MS) {
        restart(milliseconds, random);
    }
    else {
        m_lowBits += (random() & 0xFFFFFFFF) + 1;

        if (m_lowBits > LOW_BITS) {
            m_lowBits &= LOW_BITS;
            ++m_highBits;
        }

        if (m_highBits > 0xFFF) {
            restart(m_milliseconds + 1, random);
        }
    }

    return withVersion({(static_cast<std::uint64_t>(m_milliseconds) << 16) | m_highBits, m_lowBits}, 7);
}

std::uint64_t GregorianTimeUuids::nextTime(std::int64_t ticks, const RandomBits& random)
{
    const auto time = static_cast<std::uint64_t>(ticks + GREGORIAN_TO_UNIX) & GREGORIAN_TIME_BITS;

    if (!m_time) {
        m_clockSequence = random() & 0x3FFF;
        // The bit of the multicast addresses, which no network card has.
        m_node = (random() & 0xFFFFFFFFFFFF) | (std::uint64_t{1} << 40);
        m_time = time;
        return time;
    }

    constexpr auto TOLERANCE = static_cast<std::uint64_t>(UnixTimeUuids::CLOCK_TOLERANCE_MS * TICKS_PER_MS);

    if (time > *m_time) {
        m_time = time;
    }
    else if (*m_time - time > TOLERANCE) {
        m_clockSequence = (m_clockSequence + 1) & 0x3FFF;
        m_time = time;
    }
    else {
        ++*m_time;
    }

    return *m_time;
}

std::uint64_t GregorianTimeUuids::place() const
{
    return (m_clockSequence << 48) | m_node;
}

Uuid GregorianTimeUuids::version1(std::int64_t ticks, const RandomBits& random)
{
    const auto time = nextTime(ticks, random);
    const auto high = (time << 32) | (((time >> 32) & 0xFFFF) << 16) | (time >> 48);
    return withVersion({high, place()}, 1);
}

Uuid GregorianTimeUuids::version6(std::int64_t ticks, const RandomBits& random)
{
    const auto time = nextTime(ticks, random);
    const auto high = ((time >> 12) << 16) | (time & 0xFFF);
    return withVersion({high, place()}, 6);
}
