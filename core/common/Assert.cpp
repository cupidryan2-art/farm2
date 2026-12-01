#include "core/common/Assert.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

namespace farm {
namespace {
AssertHandler& handlerRef() {
    static AssertHandler handler;
    return handler;
}
} // namespace

AssertHandler setAssertHandler(AssertHandler handler) {
    return std::exchange(handlerRef(), std::move(handler));
}

void assertFailed(const char* expr, const char* file, int line, std::string message) {
    AssertInfo info{expr, file, line, std::move(message)};
    if (auto& h = handlerRef()) {
        h(info);  // may throw (tests); if it returns we still abort below
    }
    std::fprintf(stderr, "FARM_ASSERT failed: %s\n  at %s:%d\n  %s\n", info.expr, info.file,
                 info.line, info.message.c_str());
    std::abort();
}

} // namespace farm
