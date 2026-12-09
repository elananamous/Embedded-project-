/*
 * test_runner.h - a tiny unit-test helper for code compiled on the PC.
 *
 *   TEST(name) { ... CHECK(cond); CHECK_EQ(a, b); ... }
 *   int main(void) { RUN(name); ...; return test_summary(); }
 */
#ifndef TEST_RUNNER_H
#define TEST_RUNNER_H

#include <stdio.h>

static int tests_run, tests_failed, current_failed;

#define TEST(name) static void name(void)

#define CHECK(cond) do { if (!(cond)) { \
    printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); current_failed = 1; } } while (0)

#define CHECK_EQ(a, b) do { long _a = (long)(a), _b = (long)(b); if (_a != _b) { \
    printf("  FAIL %s:%d: %s == %s (got %ld, expected %ld)\n", \
           __FILE__, __LINE__, #a, #b, _a, _b); current_failed = 1; } } while (0)

#define RUN(name) do { current_failed = 0; name(); tests_run++; \
    if (current_failed) { tests_failed++; printf("FAIL %s\n", #name); } \
    else printf("ok   %s\n", #name); } while (0)

static int test_summary(void) {
    printf("%d passed, %d failed\n", tests_run - tests_failed, tests_failed);
    return tests_failed ? 1 : 0;
}

#endif /* TEST_RUNNER_H */
