#include "archive.h"

#include <ikizama/core/common/bytecode.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>

using ::ikizama::core::common::crc32;

using namespace ::ikizama::project;

namespace {

using Bytes = std::vector<std::byte>;

void append(Bytes& bytes, std::uint64_t value, int size)
{
    for (int i = 0; i < size; ++i) {
        bytes.push_back(static_cast<std::byte>(value >> (8 * i)));
    }
}

void append(Bytes& bytes, std::string_view text)
{
    const auto data = std::as_bytes(std::span(text));
    bytes.insert(bytes.end(), data.begin(), data.end());
}

// --- deflate ---

class BitWriter
{
public:
    explicit BitWriter(Bytes& out) : m_out(out)
    {
    }

    // The lowest bit first.
    void bits(std::uint32_t value, int count)
    {
        m_pending |= static_cast<std::uint64_t>(value) << m_count;
        m_count += count;

        while (m_count >= 8) {
            m_out.push_back(static_cast<std::byte>(m_pending));
            m_pending >>= 8;
            m_count -= 8;
        }
    }

    // A Huffman code: its highest bit first.
    void code(std::uint32_t value, int count)
    {
        std::uint32_t reversed = 0;

        for (int i = 0; i < count; ++i) {
            reversed |= ((value >> i) & 1u) << (count - 1 - i);
        }

        bits(reversed, count);
    }

    void end()
    {
        if (m_count > 0) {
            bits(0, 8 - m_count);
        }
    }

private:
    Bytes& m_out;
    std::uint64_t m_pending = 0;
    int m_count = 0;
};

// A literal, the end of the block (256) or the code of a length, with the fixed codes.
void writeSymbol(BitWriter& out, std::uint32_t symbol)
{
    if (symbol < 144) {
        out.code(0x30 + symbol, 8);
    }
    else if (symbol < 256) {
        out.code(0x190 + symbol - 144, 9);
    }
    else if (symbol < 280) {
        out.code(symbol - 256, 7);
    }
    else {
        out.code(0xC0 + symbol - 280, 8);
    }
}

constexpr std::array<std::uint16_t, 29> LENGTHS{3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                                31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<std::uint16_t, 30> DISTANCES{1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                                  33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                                  1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};

void writeMatch(BitWriter& out, std::size_t length, std::size_t distance)
{
    const auto l =
        static_cast<std::size_t>(std::upper_bound(LENGTHS.begin(), LENGTHS.end(), length) - LENGTHS.begin()) - 1;
    writeSymbol(out, static_cast<std::uint32_t>(257 + l));
    // The codes of the lengths have extra bits from the ninth, one more every four; the last one has none.
    out.bits(static_cast<std::uint32_t>(length - LENGTHS[l]), l < 8 || l == 28 ? 0 : static_cast<int>(l / 4) - 1);
    const auto d =
        static_cast<std::size_t>(std::upper_bound(DISTANCES.begin(), DISTANCES.end(), distance) - DISTANCES.begin()) -
        1;
    out.code(static_cast<std::uint32_t>(d), 5);
    out.bits(static_cast<std::uint32_t>(distance - DISTANCES[d]), d < 4 ? 0 : static_cast<int>(d / 2) - 1);
}

} // namespace

std::vector<std::byte> ikizama::project::deflate(std::span<const std::byte> data)
{
    constexpr std::size_t WINDOW = 32768;
    constexpr std::size_t LONGEST = 258;
    constexpr std::size_t SHORTEST = 3;
    // How many earlier places with the same three bytes are tried.
    constexpr int TRIES = 16;
    constexpr std::size_t NONE = std::numeric_limits<std::size_t>::max();
    constexpr std::size_t HASHES = 1u << 15;

    Bytes result;
    result.reserve(data.size() / 2 + 16);
    BitWriter out(result);
    // The last block, with the fixed codes.
    out.bits(1, 1);
    out.bits(1, 2);

    const auto* const bytes = reinterpret_cast<const unsigned char*>(data.data());
    const auto size = data.size();
    std::vector<std::size_t> newest(HASHES, NONE);
    std::vector<std::size_t> earlier(WINDOW, NONE);
    const auto remember = [&](std::size_t at) {
        if (at + SHORTEST > size) {
            return NONE;
        }

        const auto value = bytes[at] | (std::uint32_t{bytes[at + 1]} << 8) | (std::uint32_t{bytes[at + 2]} << 16);
        auto& head = newest[(value * 2654435761u) >> 17];
        earlier[at % WINDOW] = head;
        return std::exchange(head, at);
    };

    for (std::size_t at = 0; at < size;) {
        std::size_t length = 0;
        std::size_t distance = 0;
        const auto limit = std::min(LONGEST, size - at);
        auto candidate = remember(at);

        for (int i = 0; i < TRIES && candidate != NONE && at - candidate <= WINDOW; ++i) {
            std::size_t same = 0;

            while (same < limit && bytes[candidate + same] == bytes[at + same]) {
                ++same;
            }

            if (same > length) {
                length = same;
                distance = at - candidate;

                if (same == limit) {
                    break;
                }
            }

            const auto next = earlier[candidate % WINDOW];

            // A place of the table taken by a newer one.
            if (next != NONE && next >= candidate) {
                break;
            }

            candidate = next;
        }

        if (length < SHORTEST) {
            writeSymbol(out, bytes[at++]);
            continue;
        }

        writeMatch(out, length, distance);

        for (std::size_t i = 1; i < length; ++i) {
            remember(at + i);
        }

        at += length;
    }

    writeSymbol(out, 256);
    out.end();
    return result;
}

// --- tar.gz ---

namespace {

// 1980-01-01, the first date of zip.
constexpr std::uint64_t DATE = 315532800;
constexpr std::size_t TAR_BLOCK = 512;

void pad(Bytes& bytes)
{
    bytes.resize((bytes.size() + TAR_BLOCK - 1) / TAR_BLOCK * TAR_BLOCK);
}

void tarEntry(Bytes& tar, const std::string& name, char type, unsigned mode, std::span<const std::byte> content)
{
    const auto start = tar.size();
    const auto octal = [&](std::uint64_t value, int digits) {
        std::array<char, 32> text{};
        std::snprintf(text.data(), text.size(), "%0*llo", digits, static_cast<unsigned long long>(value));
        append(tar, std::string_view(text.data()));
        tar.push_back(std::byte{0});
    };
    append(tar, name);
    tar.resize(start + 100);
    octal(mode, 7);
    octal(0, 7);
    octal(0, 7);
    octal(content.size(), 11);
    octal(DATE, 11);
    // The checksum is computed with spaces in its place.
    append(tar, "        ");
    tar.push_back(static_cast<std::byte>(type));
    tar.resize(start + 257);
    append(tar,
           std::string_view("ustar\0"
                            "00",
                            8));
    tar.resize(start + TAR_BLOCK);
    unsigned sum = 0;

    for (std::size_t i = start; i < tar.size(); ++i) {
        sum += std::to_integer<unsigned>(tar[i]);
    }

    std::array<char, 8> checksum{};
    std::snprintf(checksum.data(), checksum.size(), "%06o", sum);
    std::transform(
        checksum.begin(), checksum.end(), tar.begin() + static_cast<std::ptrdiff_t>(start + 148), [](char c) {
            return static_cast<std::byte>(c);
        });
    // "dddddd", a NUL, a space.
    tar[start + 155] = std::byte{' '};
    tar.insert(tar.end(), content.begin(), content.end());
    pad(tar);
}

} // namespace

std::vector<std::byte> ikizama::project::tarGz(const std::vector<ArchiveFile>& files)
{
    Bytes tar;

    for (const auto& file : files) {
        const auto ascii = std::all_of(
            file.path.begin(), file.path.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
        auto name = file.path;

        // A pax header gives the name that the plain one cannot hold.
        if (!ascii || name.size() > 100) {
            const auto rest = " path=" + file.path + "\n";
            auto size = rest.size();

            // The number counts its own digits.
            while (std::to_string(size).size() + rest.size() != size) {
                size = std::to_string(size).size() + rest.size();
            }

            const auto record = std::to_string(size) + rest;
            tarEntry(tar, "pax", 'x', 0644, std::as_bytes(std::span(record)));
            name.resize(std::min<std::size_t>(name.size(), 100));
        }

        tarEntry(tar, name, '0', file.executable ? 0755 : 0644, file.bytes);
    }

    tar.resize(tar.size() + 2 * TAR_BLOCK);
    // Deflate, no name, an unknown system.
    Bytes result;

    for (const auto byte : {0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 0, 0xFF}) {
        result.push_back(static_cast<std::byte>(byte));
    }

    const auto compressed = deflate(tar);
    result.insert(result.end(), compressed.begin(), compressed.end());
    append(result, crc32(tar), 4);
    append(result, tar.size() & 0xFFFFFFFFu, 4);
    return result;
}

// --- zip ---

std::vector<std::byte> ikizama::project::zip(const std::vector<ArchiveFile>& files)
{
    constexpr std::uint64_t LIMIT = 0xFFFFFFFFu;
    Bytes result;
    Bytes directory;

    for (const auto& file : files) {
        const auto offset = result.size();
        const auto compressed = deflate(file.bytes);
        Bytes common;
        // Version 2.0, names in UTF-8, deflate, 00:00:00 of 1980-01-01.
        append(common, 20, 2);
        append(common, 1u << 11, 2);
        append(common, 8, 2);
        append(common, 0, 2);
        append(common, (1u << 5) | 1u, 2);
        append(common, crc32(file.bytes), 4);
        append(common, compressed.size(), 4);
        append(common, file.bytes.size(), 4);
        append(common, file.path.size(), 2);
        append(common, 0, 2);

        append(result, 0x04034B50, 4);
        result.insert(result.end(), common.begin(), common.end());
        append(result, file.path);
        result.insert(result.end(), compressed.begin(), compressed.end());

        if (result.size() > LIMIT || file.bytes.size() > LIMIT) {
            throw std::runtime_error("a zip archive holds at most 4 GB");
        }

        append(directory, 0x02014B50, 4);
        // Made on Unix: the permissions are in the high half of the attributes.
        append(directory, (3u << 8) | 20u, 2);
        directory.insert(directory.end(), common.begin(), common.end());
        append(directory, 0, 2);
        append(directory, 0, 2);
        append(directory, 0, 2);
        append(directory, static_cast<std::uint64_t>(file.executable ? 0100755 : 0100644) << 16, 4);
        append(directory, offset, 4);
        append(directory, file.path);
    }

    const auto start = result.size();
    result.insert(result.end(), directory.begin(), directory.end());
    append(result, 0x06054B50, 4);
    append(result, 0, 4);
    append(result, files.size(), 2);
    append(result, files.size(), 2);
    append(result, directory.size(), 4);
    append(result, start, 4);
    append(result, 0, 2);
    return result;
}
