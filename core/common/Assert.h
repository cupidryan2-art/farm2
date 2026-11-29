#pragma once
// FARM_ASSERT is active in every build type: rule invariants (slot release idempotence,
// refill commit atomicity, ...) must fail loudly in release demos and tests too.
// Tests install a throwing handler so a violated invariant becomes a test failure.
#include <functional>
#include <string>

namespace farm {

struct AssertInfo {
    const char* expr;
    const char* file;
    int line;
    std::string message;
};

using AssertHandler = std::function<void(const AssertInfo&)>;

// Default handler prints to stderr and aborts. Returns the previous handler.
AssertHandler setAssertHandler(AssertHandler handler);
[[noreturn]] void assertFailed(const char* expr, const char* file, int line, std::string message);

} // namespace farm

#define FARM_ASSERT(cond, msg)                                                   \
    do {                                                                         \
        if (!(cond)) ::farm::assertFailed(#cond, __FILE__, __LINE__, (msg));     \
    } while (false)
