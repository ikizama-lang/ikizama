#include <ikizama/core/common/sha1.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

std::string ikizama::core::common::sha1(std::string_view data)
{
    std::array<std::uint32_t, 5> h = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};

    // The message, a 1 bit, zeros and its length in bits (64 bits, big-endian) to a multiple of 64 bytes.
    std::string message(data);
    const auto bitLength = static_cast<std::uint64_t>(data.size()) * 8;
    message += static_cast<char>(0x80);

    while (message.size() % 64 != 56) {
        message += '\0';
    }

    for (int i = 7; i >= 0; --i) {
        message += static_cast<char>((bitLength >> (i * 8)) & 0xFF);
    }

    std::array<std::uint32_t, 80> w{};

    for (std::size_t block = 0; block < message.size(); block += 64) {
        for (std::size_t i = 0; i < 16; ++i) {
            const auto* p = reinterpret_cast<const unsigned char*>(message.data() + block + i * 4);
            w[i] = (std::uint32_t{p[0]} << 24) | (std::uint32_t{p[1]} << 16) | (std::uint32_t{p[2]} << 8) |
                   std::uint32_t{p[3]};
        }

        for (std::size_t i = 16; i < 80; ++i) {
            w[i] = std::rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        auto [a, b, c, d, e] = h;

        for (std::size_t i = 0; i < 80; ++i) {
            std::uint32_t f = 0;
            std::uint32_t k = 0;

            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5a827999;
            }
            else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ed9eba1;
            }
            else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8f1bbcdc;
            }
            else {
                f = b ^ c ^ d;
                k = 0xca62c1d6;
            }

            const auto next = std::rotl(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = std::rotl(b, 30);
            b = a;
            a = next;
        }

        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }

    std::string digest;

    for (const auto word : h) {
        for (int i = 3; i >= 0; --i) {
            digest += static_cast<char>((word >> (i * 8)) & 0xFF);
        }
    }

    return digest;
}
