#pragma once
// FNV-1a 64-bit, fed with fixed-width values: deterministic state hashes for tests, replays
// and the solver's transposition table.
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <string>

namespace farm {

class Hasher {
public:
    template <class T>
    Hasher& add(const T& v) {
        static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>, "Hasher::add: plain values only");
        unsigned char bytes[sizeof(T)];
        std::memcpy(bytes, &v, sizeof(T));
        for (unsigned char b : bytes) { h_ ^= b; h_ *= 1099511628211ull; }
        return *this;
    }
    Hasher& addString(const std::string& s) {
        for (unsigned char b : s) { h_ ^= b; h_ *= 1099511628211ull; }
        return add(s.size());
    }
    uint64_t value() const { return h_; }

private:
    uint64_t h_ = 1469598103934665603ull;
};

} // namespace farm
