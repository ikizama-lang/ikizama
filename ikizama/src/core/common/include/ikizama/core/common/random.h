#pragma once

#include <cstdint>

namespace ikizama {
namespace core {
namespace common {

// The generator of math::Random (T44a) and of the deterministic mode (T71), xoshiro256** (Blackman and Vigna) with its
// state filled by splitmix64 from the seed: the same sequence for a seed on every platform (integer arithmetic only; the
// reals are made from the integers with an exact operation).
class Xoshiro256
{
public:
    explicit Xoshiro256(std::uint64_t seed)
    {
        for (auto& word : m_state) {
            seed += 0x9E3779B97F4A7C15ULL;
            auto z = seed;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            word = z ^ (z >> 31);
        }
    }

    std::uint64_t next()
    {
        const auto result = rotl(m_state[1] * 5, 7) * 9;
        const auto t = m_state[1] << 17;
        m_state[2] ^= m_state[0];
        m_state[3] ^= m_state[1];
        m_state[1] ^= m_state[2];
        m_state[0] ^= m_state[3];
        m_state[2] ^= t;
        m_state[3] = rotl(m_state[3], 45);
        return result;
    }

    // Uniform in [0, range) (range > 0), without the bias of a plain remainder: the values below 2^64 mod range are
    // drawn again.
    std::uint64_t below(std::uint64_t range)
    {
        const auto threshold = (std::uint64_t{0} - range) % range;

        while (true) {
            const auto x = next();

            if (x >= threshold) {
                return x % range;
            }
        }
    }

    // Uniform in [0, 1): the 53 high bits, times 2^-53.
    double nextReal()
    {
        return static_cast<double>(next() >> 11) * 0x1.0p-53;
    }

private:
    static std::uint64_t rotl(std::uint64_t x, int k)
    {
        return (x << k) | (x >> (64 - k));
    }

    std::uint64_t m_state[4] = {};
};

} // namespace common
} // namespace core
} // namespace ikizama
