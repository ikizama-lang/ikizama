// T83: the UUIDs of RFC 9562 (common/uuid.h), with the test vectors of its appendices, SHA-1 and MD5, the random numbers of
// the system. The module `uuid` is tested by the programs of tests/programs/stdlib.

#include <ikizama/core/common/md5.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/sha1.h>
#include <ikizama/core/common/uuid.h>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <set>
#include <string>

using namespace ::ikizama::core::common;

namespace {

constexpr Uuid DNS{0x6ba7b8109dad11d1, 0x80b400c04fd430c8};
// Tuesday, February 22, 2022, 14:22:22 in New York: the time of the vectors of the RFC.
constexpr std::int64_t RFC_TIME_MS = 1645557742000;

std::string hex(const std::string& bytes)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string text;

    for (const auto c : bytes) {
        const auto byte = static_cast<std::uint8_t>(c);
        text += digits[byte >> 4];
        text += digits[byte & 0xF];
    }

    return text;
}

Uuid parsed(const std::string& text)
{
    const auto uuid = parseUuid(text);
    EXPECT_TRUE(uuid) << text;
    return uuid.value_or(Uuid{});
}

// Always the same bits.
RandomBits constant(std::uint64_t bits)
{
    return [bits] {
        return bits;
    };
}

} // namespace

TEST(UuidTests, digests)
{
    EXPECT_EQ(hex(sha1("")), "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    EXPECT_EQ(hex(sha1("abc")), "a9993e364706816aba3e25717850c26c9cd0d89d");
    EXPECT_EQ(hex(sha1("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")),
              "84983e441c3bd26ebaae4aa1f95129e5e54670f1");
    EXPECT_EQ(hex(sha1(std::string(1000000, 'a'))), "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
    EXPECT_EQ(hex(md5("")), "d41d8cd98f00b204e9800998ecf8427e");
    EXPECT_EQ(hex(md5("abc")), "900150983cd24fb0d6963f7d28e17f72");
    EXPECT_EQ(hex(md5("12345678901234567890123456789012345678901234567890123456789012345678901234567890")),
              "57edf4a22be3c955ac49da2e2107b67a");
}

TEST(UuidTests, textsAndBytes)
{
    const auto uuid = parsed("f81d4fae-7dec-11d0-a765-00a0c91e6bf6");
    EXPECT_EQ(uuid.high, 0xf81d4fae7dec11d0u);
    EXPECT_EQ(uuid.low, 0xa76500a0c91e6bf6u);
    EXPECT_EQ(uuidText(uuid), "f81d4fae-7dec-11d0-a765-00a0c91e6bf6");
    EXPECT_EQ(uuidFromBytes(uuidBytes(uuid)), uuid);
    EXPECT_EQ(hex(uuidBytes(uuid)), "f81d4fae7dec11d0a76500a0c91e6bf6");

    for (const auto* text : {"F81D4FAE-7DEC-11D0-A765-00A0C91E6BF6",
                             "f81d4fae7dec11d0a76500a0c91e6bf6",
                             "{f81d4fae-7dec-11d0-a765-00a0c91e6bf6}",
                             "urn:uuid:f81d4fae-7dec-11d0-a765-00a0c91e6bf6",
                             "URN:UUID:f81d4fae-7dec-11d0-a765-00a0c91e6bf6"}) {
        EXPECT_EQ(parseUuid(text), uuid) << text;
    }

    for (const auto* text : {"",
                             "{}",
                             "urn:uuid:",
                             "f81d4fae-7dec-11d0-a765-00a0c91e6bf",
                             "f81d4fae-7dec-11d0-a765-00a0c91e6bf66",
                             "f81d4fae-7dec-11d0-a765-00a0c91e6bfg",
                             "f81d4fae7-dec-11d0-a765-00a0c91e6bf6",
                             "f81d4fae-7dec-11d0-a76500a0c91e6bf6",
                             " f81d4fae-7dec-11d0-a765-00a0c91e6bf6",
                             "{f81d4fae-7dec-11d0-a765-00a0c91e6bf6",
                             "(f81d4fae-7dec-11d0-a765-00a0c91e6bf6)",
                             "{f81d4fae7dec11d0a76500a0c91e6bf6}",
                             "urn:uuid:{f81d4fae-7dec-11d0-a765-00a0c91e6bf6}"}) {
        EXPECT_FALSE(parseUuid(text)) << text;
    }

    EXPECT_FALSE(uuidFromBytes("123456789012345"));
    EXPECT_FALSE(uuidFromBytes("12345678901234567"));
}

TEST(UuidTests, orderedByTheirBytes)
{
    EXPECT_LT(parsed("00000000-0000-0000-ffff-ffffffffffff"), parsed("00000000-0000-0001-0000-000000000000"));
    EXPECT_LT(parsed("7fffffff-0000-0000-0000-000000000000"), parsed("80000000-0000-0000-0000-000000000000"));
}

// The appendix A of the RFC.
TEST(UuidTests, versionsOfTheRfc)
{
    const std::pair<const char*, int> versions[] = {{"C232AB00-9414-11EC-B3C8-9F6BDECED846", 1},
                                                    {"5df41881-3aed-3515-88a7-2f4a814cf09e", 3},
                                                    {"919108f7-52d1-4320-9bac-f847db4148a8", 4},
                                                    {"2ed6657d-e927-568b-95e1-2665a8aea6a2", 5},
                                                    {"1EC9414C-232A-6B00-B3C8-9F6BDECED846", 6},
                                                    {"017F22E2-79B0-7CC3-98C4-DC0C0C07398F", 7},
                                                    {"2489E9AD-2EE2-8E00-8EC9-32D5F69181C0", 8}};

    for (const auto& [text, version] : versions) {
        const auto uuid = parsed(text);
        EXPECT_EQ(uuidVersion(uuid), version) << text;
        EXPECT_EQ(uuidVariant(uuid), UuidVariant::Rfc) << text;

        if (version == 1 || version == 6 || version == 7) {
            EXPECT_EQ(uuidTimestamp(uuid), RFC_TIME_MS) << text;
        }
        else {
            EXPECT_FALSE(uuidTimestamp(uuid)) << text;
        }
    }

    EXPECT_EQ(uuidText(nameUuidMd5(DNS, "www.example.com")), "5df41881-3aed-3515-88a7-2f4a814cf09e");
    EXPECT_EQ(uuidText(nameUuidSha1(DNS, "www.example.com")), "2ed6657d-e927-568b-95e1-2665a8aea6a2");
}

TEST(UuidTests, variants)
{
    const std::pair<const char*, UuidVariant> variants[] = {
        {"00000000-0000-4000-7000-000000000000", UuidVariant::Ncs},
        {"00000000-0000-4000-8000-000000000000", UuidVariant::Rfc},
        {"00000000-0000-4000-b000-000000000000", UuidVariant::Rfc},
        {"00000000-0000-4000-c000-000000000000", UuidVariant::Microsoft},
        {"00000000-0000-4000-d000-000000000000", UuidVariant::Microsoft},
        {"00000000-0000-4000-e000-000000000000", UuidVariant::Future},
        {"ffffffff-ffff-ffff-ffff-ffffffffffff", UuidVariant::Future}};

    for (const auto& [text, variant] : variants) {
        EXPECT_EQ(uuidVariant(parsed(text)), variant) << text;
        EXPECT_EQ(uuidVersion(parsed(text)).has_value(), variant == UuidVariant::Rfc) << text;
    }
}

TEST(UuidTests, randomBitsAroundTheVersionAndTheVariant)
{
    EXPECT_EQ(uuidText(randomUuid(constant(0))), "00000000-0000-4000-8000-000000000000");
    EXPECT_EQ(uuidText(randomUuid(constant(~std::uint64_t{0}))), "ffffffff-ffff-4fff-bfff-ffffffffffff");
}

TEST(UuidTests, unixTimeGrowsInTheSameMillisecond)
{
    UnixTimeUuids uuids;
    // The largest steps: the 62 low bits are full, then the 12 high ones grow.
    const auto random = constant(~std::uint64_t{0});
    auto last = uuids.next(1000, random);
    EXPECT_EQ(uuidText(last), "00000000-03e8-77ff-bfff-ffffffffffff");
    const auto next = uuids.next(1000, random);
    EXPECT_EQ(uuidText(next), "00000000-03e8-7800-8000-0000ffffffff");
    EXPECT_LT(last, next);
    last = next;

    for (int i = 0; i < 1000; ++i) {
        const auto uuid = uuids.next(1000, random);
        ASSERT_LT(last, uuid);
        ASSERT_EQ(uuidTimestamp(uuid), 1000);
        ASSERT_EQ(uuidVersion(uuid), 7);
        last = uuid;
    }
}

TEST(UuidTests, unixTimeWithAClockPutBack)
{
    UnixTimeUuids uuids;
    const auto random = constant(5);
    const auto first = uuids.next(100000, random);
    // A little: the last millisecond goes on.
    const auto second = uuids.next(100000 - UnixTimeUuids::CLOCK_TOLERANCE_MS, random);
    EXPECT_LT(first, second);
    EXPECT_EQ(uuidTimestamp(second), 100000);
    // A lot: the new time.
    const auto third = uuids.next(100000 - UnixTimeUuids::CLOCK_TOLERANCE_MS - 1, random);
    EXPECT_EQ(uuidTimestamp(third), 100000 - UnixTimeUuids::CLOCK_TOLERANCE_MS - 1);
    // Before 1970: the first time there is.
    UnixTimeUuids old;
    EXPECT_EQ(uuidTimestamp(old.next(-5, random)), 0);
}

TEST(UuidTests, gregorianTime)
{
    // The vectors of the RFC: the clock sequence, then the node.
    GregorianTimeUuids uuids;
    auto random = [values = std::array<std::uint64_t, 2>{0x33C8, 0x9F6BDECED846}, i = 0]() mutable {
        return values.at(static_cast<std::size_t>(i++));
    };
    const auto ticks = RFC_TIME_MS * 10'000;
    const auto first = uuids.version1(ticks, random);
    EXPECT_EQ(uuidText(first), "c232ab00-9414-11ec-b3c8-9f6bdeced846");
    // The clock did not move on: a step of 100 ns more, never the same UUID, whatever the version.
    EXPECT_EQ(uuidText(uuids.version6(ticks, random)), "1ec9414c-232a-6b01-b3c8-9f6bdeced846");
    EXPECT_EQ(uuidText(uuids.version6(ticks - 1, random)), "1ec9414c-232a-6b02-b3c8-9f6bdeced846");
    // Put back a lot: another clock sequence.
    const auto back = uuids.version6(ticks - 3600LL * 10'000'000, random);
    EXPECT_EQ(uuidTimestamp(back), RFC_TIME_MS - 3600 * 1000);
    EXPECT_EQ(uuidText(back).substr(19), "b3c9-9f6bdeced846");
}

TEST(UuidTests, gregorianTimeBefore1970)
{
    GregorianTimeUuids uuids;
    EXPECT_EQ(uuidTimestamp(uuids.version1(-1, constant(0))), -1);
    // The node is never the address of a network card.
    EXPECT_EQ(uuidText(uuids.version1(0, constant(0))), "13814000-1dd2-11b2-8000-010000000000");
}

TEST(UuidTests, randomNumbersOfTheSystem)
{
    std::set<std::uint64_t> numbers;

    for (int i = 0; i < 1000; ++i) {
        std::uint64_t number = 0;
        ASSERT_TRUE(platform::randomBytes(&number, sizeof(number)));
        numbers.insert(number);
    }

    EXPECT_EQ(numbers.size(), 1000u);
    EXPECT_TRUE(platform::randomBytes(nullptr, 0));
}
