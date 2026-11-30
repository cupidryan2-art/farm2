#pragma once
// FNV-1a 64-bit, fed with fixed-width values: deterministic state hashes for tests, replays
// and the solver's transposition table. Never feed size_t / long directly: their width differs
// between platforms (8 bytes on macOS, 4 in the WebAssembly build), cast to uint64_t.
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
        return add(static_cast<uint64_t>(s.size()));  // fixed width: size_t is 4 bytes in wasm32
    }
    uint64_t value() const { return h_; }

private:
    uint64_t h_ = 1469598103934665603ull;
};

} // namespace farm
