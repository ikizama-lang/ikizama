#pragma once

// T83: the UUIDs of RFC 9562 (the module `uuid` of the standard library): their texts and bytes, what they say, how the
// versions are made. Nothing here reads the clock nor the random numbers of the system: they are given.

#include <compare>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace ikizama {
namespace core {
namespace common {

// The 16 bytes, the first one in the high bits of `high`: compared as the bytes in their order.
struct Uuid
{
    std::uint64_t high = 0;
    std::uint64_t low = 0;

    [[nodiscard]] auto operator<=>(const Uuid&) const = default;
};

// 64 random bits.
using RandomBits = std::function<std::uint64_t()>;

// "f81d4fae-7dec-11d0-a765-00a0c91e6bf6".
[[nodiscard]] std::string uuidText(const Uuid& uuid);
// The UUID written as uuidText() writes it, also in upper case, without the hyphens, between braces or after `urn:uuid:`
// (these two with the hyphens); nullopt for another text.
[[nodiscard]] std::optional<Uuid> parseUuid(std::string_view text);
// The 16 bytes, and back: nullopt when they are not 16.
[[nodiscard]] std::string uuidBytes(const Uuid& uuid);
[[nodiscard]] std::optional<Uuid> uuidFromBytes(std::string_view bytes);

// Who defines the bits of a UUID (section 4.1).
enum class UuidVariant : std::uint8_t {
    Ncs,
    Rfc,
    Microsoft,
    Future
};

[[nodiscard]] UuidVariant uuidVariant(const Uuid& uuid);
// The version, 0 to 15; nullopt when the variant is not the one of the RFC, which gives the versions their meaning.
[[nodiscard]] std::optional<int> uuidVersion(const Uuid& uuid);
// When a UUID of version 1, 6 or 7 was made, in milliseconds since 1970; nullopt for the others.
[[nodiscard]] std::optional<std::int64_t> uuidTimestamp(const Uuid& uuid);

// Version 4: 122 random bits.
[[nodiscard]] Uuid randomUuid(const RandomBits& random);
// Versions 3 (MD5) and 5 (SHA-1): always the same one for a name in a namespace.
[[nodiscard]] Uuid nameUuidMd5(const Uuid& space, std::string_view name);
[[nodiscard]] Uuid nameUuidSha1(const Uuid& space, std::string_view name);

// Makes the UUIDs of version 7, each one greater than the one before (section 6.2, method 2): in a new millisecond the
// other bits are random, in the same one they grow by a random step. A clock put back a little does not change this: the
// last millisecond goes on; put back by more than CLOCK_TOLERANCE_MS, the new time is taken.
class UnixTimeUuids
{
public:
    static constexpr std::int64_t CLOCK_TOLERANCE_MS = 10'000;

    // milliseconds: the time, since 1970.
    [[nodiscard]] Uuid next(std::int64_t milliseconds, const RandomBits& random);

private:
    void restart(std::int64_t milliseconds, const RandomBits& random);

    std::int64_t m_milliseconds = -1;
    // The bits after the version (12) and after the variant (62).
    std::uint64_t m_highBits = 0;
    std::uint64_t m_lowBits = 0;
};

// Makes the UUIDs of versions 1 and 6, all different and growing in time: the time in steps of 100 ns (one more than the
// last when the clock did not move on), and a node and a clock sequence chosen at random, never the address of the network
// card (section 6.10). A clock put back changes the clock sequence.
class GregorianTimeUuids
{
public:
    // ticks: the time, in steps of 100 ns since 1970.
    [[nodiscard]] Uuid version1(std::int64_t ticks, const RandomBits& random);
    [[nodiscard]] Uuid version6(std::int64_t ticks, const RandomBits& random);

private:
    // The time of the next UUID, in steps of 100 ns since 1582.
    std::uint64_t nextTime(std::int64_t ticks, const RandomBits& random);
    // The variant, the clock sequence and the node.
    [[nodiscard]] std::uint64_t place() const;

    std::optional<std::uint64_t> m_time;
    std::uint64_t m_clockSequence = 0;
    std::uint64_t m_node = 0;
};

} // namespace common
} // namespace core
} // namespace ikizama
