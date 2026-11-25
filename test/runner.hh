#ifndef CX_TEST_RUNNER_HH
#define CX_TEST_RUNNER_HH

#include <stdio.h>

#include "libcx/conf/macro.hh"

namespace cx {

struct TestState
{
    char const*  name;
    isize        cases;
    isize        failed_cases;
    isize        failures;
};

inln fn test_check(
    TestState& state, b32 passed, char const* expression, char const* file, isize line
) noexce -> b32 {
    if (!passed) {
        ++state.failures;
        fprintf(stderr, "%s:%ld: [%s] %s\n", file, line, state.name, expression);
    }
    return passed;
}

inln fn test_run(TestState& state, char const* name, void (*body)(TestState&) noexce) noexce -> void
{
    state.name = name;
    ++state.cases;
    isize failures = state.failures;
    body(state);
    if (state.failures != failures) {
        ++state.failed_cases;
    }
}

inln fn test_result(TestState const& state) noexce -> b32
{
    fprintf(stderr, "%ld cases, %ld failed (%ld failed checks)\n",
            state.cases, state.failed_cases, state.failures);
    return state.failures != 0;
}

} // namespace cx

#define CX_CHECK(state, ...) \
    cx::test_check(state, static_cast<b32>(!!(__VA_ARGS__)), #__VA_ARGS__, __FILE__, __LINE__)

#define CX_REQUIRE(state, ...)                       \
    do {                                             \
        if (!CX_CHECK(state, __VA_ARGS__)) return;   \
    } while (0)

#endif  // CX_TEST_RUNNER_HH
