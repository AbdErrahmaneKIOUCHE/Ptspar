// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0
//
// Portable, seedable random number generation.
//
// std::shuffle and the std::*_distribution classes are implementation-defined:
// the same seed gives different results with libstdc++, libc++ and MSVC.
// To make every run of ptSpar reproducible bit-for-bit on any platform we only
// rely on std::mt19937_64 (whose output sequence is fixed by the C++ standard)
// and implement the derived operations (bounded integers, reals, shuffling)
// ourselves.

#ifndef PTSPAR_RNG_HPP
#define PTSPAR_RNG_HPP

#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace ptspar {

/// SplitMix64 finaliser: a good 64-bit mixing function used to derive seeds.
inline std::uint64_t splitmix64(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31U);
}

/// Seed of the `index`-th independent stream derived from a user seed
/// (used to give every trial its own, reproducible, random stream).
inline std::uint64_t derive_seed(std::uint64_t seed, std::uint64_t index) {
    return splitmix64(seed ^ splitmix64(index + 0x632BE59BD9B4E019ULL));
}

class Rng {
public:
    explicit Rng(std::uint64_t seed) : engine_(splitmix64(seed)) {}

    std::uint64_t next() { return engine_(); }

    /// Uniform integer in [0, n), n > 0 (unbiased rejection sampling).
    std::uint64_t below(std::uint64_t n) {
        const std::uint64_t threshold = (0 - n) % n;  // 2^64 mod n
        for (;;) {
            const std::uint64_t x = engine_();
            if (x >= threshold) return x % n;
        }
    }

    /// Uniform real in [0, 1) with 53 random bits.
    double uniform01() {
        return static_cast<double>(engine_() >> 11U) * (1.0 / 9007199254740992.0);
    }

    /// Fisher-Yates shuffle.
    template <typename T>
    void shuffle(std::vector<T>& v) {
        for (std::size_t i = v.size(); i > 1; --i) {
            const std::size_t j = static_cast<std::size_t>(below(i));
            std::swap(v[i - 1], v[j]);
        }
    }

private:
    std::mt19937_64 engine_;
};

}  // namespace ptspar

#endif  // PTSPAR_RNG_HPP
