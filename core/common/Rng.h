#pragma once
// Deterministic RNG, identical on every platform/standard library:
// xoshiro128** seeded through splitmix64; range mapping is implemented here
// (Lemire's multiply-shift with rejection) instead of std::uniform_int_distribution,
// whose output differs between libc++ / libstdc++ / MSVC.
#include <array>
#include <cstdint>

namespace farm {

class Rng {
public:
    explicit Rng(uint64_t seed = 0x9E3779B97F4A7C15ull);

    uint32_t next();                       // full 32-bit output
    uint32_t below(uint32_t bound);        // uniform in [0, bound), bound > 0
    int32_t  range(int32_t lo, int32_t hi);// uniform in [lo, hi], lo <= hi
    float    unit();                       // uniform in [0, 1)

    // Full state, for Snapshot (save / load) and replay.
    std::array<uint32_t, 4> state() const { return s_; }
    void setState(const std::array<uint32_t, 4>& s) { s_ = s; }

    // Fisher–Yates shuffle using below(); deterministic for a given state.
    template <class RandomIt>
    void shuffle(RandomIt first, RandomIt last) {
        const auto n = last - first;
        for (auto i = n - 1; i > 0; --i) {
            const auto j = static_cast<decltype(i)>(below(static_cast<uint32_t>(i + 1)));
            auto tmp = first[i];
            first[i] = first[j];
            first[j] = tmp;
        }
    }

private:
    std::array<uint32_t, 4> s_{};
};

} // namespace farm
