#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <stdexcept>
#include <string>

#include "core/common/Assert.h"

int main(int argc, char** argv) {
    // A violated FARM_ASSERT becomes a catchable exception, so tests can check invariants
    // (CHECK_THROWS) instead of aborting the whole test binary.
    farm::setAssertHandler([](const farm::AssertInfo& info) {
        throw std::logic_error(std::string("FARM_ASSERT: ") + info.expr + " — " + info.message);
    });
    doctest::Context ctx(argc, argv);
    return ctx.run();
}
