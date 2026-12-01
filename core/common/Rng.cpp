#include <cstdint>

#include "core/common/Rng.h"

#include "core/common/Assert.h"

namespace farm {
namespace {
uint64_t splitmix64(uint64_t& x) {
    uint64_t z = (x += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
constexpr uint32_t rotl(uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }
} // namespace

Rng::Rng(uint64_t seed) {
    uint64_t x = seed;
    const uint64_t a = splitmix64(x);
    const uint64_t b = splitmix64(x);
    s_ = {static_cast<uint32_t>(a), static_cast<uint32_t>(a >> 32), static_cast<uint32_t>(b),
          static_cast<uint32_t>(b >> 32)};
    if ((s_[0] | s_[1] | s_[2] | s_[3]) == 0) s_[0] = 1;  // all-zero state is invalid
}

uint32_t Rng::next() {
    const uint32_t result = rotl(s_[1] * 5u, 7) * 9u;
    const uint32_t t = s_[1] << 9;
    s_[2] ^= s_[0];
    s_[3] ^= s_[1];
    s_[1] ^= s_[2];
    s_[0] ^= s_[3];
    s_[2] ^= t;
    s_[3] = rotl(s_[3], 11);
    return result;
}

uint32_t Rng::below(uint32_t bound) {
    FARM_ASSERT(bound > 0, "Rng::below requires bound > 0");
    uint64_t m = static_cast<uint64_t>(next()) * bound;
    auto low = static_cast<uint32_t>(m);
    if (low < bound) {
        const uint32_t threshold = (0u - bound) % bound;
        while (low < threshold) {
            m = static_cast<uint64_t>(next()) * bound;
            low = static_cast<uint32_t>(m);
        }
    }
    return static_cast<uint32_t>(m >> 32);
}

int32_t Rng::range(int32_t lo, int32_t hi) {
    FARM_ASSERT(lo <= hi, "Rng::range requires lo <= hi");
    const auto span = static_cast<uint32_t>(static_cast<int64_t>(hi) - lo + 1);
    return static_cast<int32_t>(static_cast<int64_t>(lo) + (span == 0 ? next() : below(span)));
}

float Rng::unit() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }

} // namespace farm
