#include <ikizama/core/common/md5.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

std::string ikizama::core::common::md5(std::string_view data)
{
    static constexpr std::array<std::uint32_t, 64> k = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
    static constexpr int shifts[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
    std::array<std::uint32_t, 4> h = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};

    // The message, a 1 bit, zeros and its length in bits (64 bits, little-endian) to a multiple of 64 bytes.
    std::string message(data);
    const auto bitLength = static_cast<std::uint64_t>(data.size()) * 8;
    message += static_cast<char>(0x80);

    while (message.size() % 64 != 56) {
        message += '\0';
    }

    for (int i = 0; i < 8; ++i) {
        message += static_cast<char>((bitLength >> (i * 8)) & 0xFF);
    }

    std::array<std::uint32_t, 16> w{};

    for (std::size_t block = 0; block < message.size(); block += 64) {
        for (std::size_t i = 0; i < 16; ++i) {
            const auto* p = reinterpret_cast<const unsigned char*>(message.data() + block + i * 4);
            w[i] = std::uint32_t{p[0]} | (std::uint32_t{p[1]} << 8) | (std::uint32_t{p[2]} << 16) |
                   (std::uint32_t{p[3]} << 24);
        }

        auto [a, b, c, d] = h;

        for (std::size_t i = 0; i < 64; ++i) {
            std::uint32_t f = 0;
            std::size_t word = 0;

            if (i < 16) {
                f = (b & c) | (~b & d);
                word = i;
            }
            else if (i < 32) {
                f = (d & b) | (~d & c);
                word = (5 * i + 1) % 16;
            }
            else if (i < 48) {
                f = b ^ c ^ d;
                word = (3 * i + 5) % 16;
            }
            else {
                f = c ^ (b | ~d);
                word = (7 * i) % 16;
            }

            const auto next = b + std::rotl(a + f + k[i] + w[word], shifts[i / 16][i % 4]);
            a = d;
            d = c;
            c = b;
            b = next;
        }

        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
    }

    std::string digest;

    for (const auto word : h) {
        for (int i = 0; i < 4; ++i) {
            digest += static_cast<char>((word >> (i * 8)) & 0xFF);
        }
    }

    return digest;
}
