#ifndef TEST_UTILS_H
#define TEST_UTILS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int tests_passed = 0;
static int tests_failed = 0;
static const char *current_test = "";

#define TEST_BEGIN() do { \
    tests_passed = 0; \
    tests_failed = 0; \
} while (0)

#define TEST(name) do { \
    current_test = name; \
} while (0)

#define TEST_END() do { \
    printf("\n=== %d passed, %d failed ===\n", tests_passed, tests_failed); \
} while (0)

#define ASSERT_EQ(expected, actual) do { \
    long long _e = (long long)(expected); \
    long long _a = (long long)(actual); \
    if (_e != _a) { \
        printf("FAIL %s: expected %lld, got %lld\n", \
               current_test, _e, _a); \
        tests_failed++; \
        return; \
    } \
    tests_passed++; \
} while (0)

#define ASSERT_TRUE(cond) do { \
    if (!(cond)) { \
        printf("FAIL %s: condition (%s) is false\n", \
               current_test, #cond); \
        tests_failed++; \
        return; \
    } \
    tests_passed++; \
} while (0)

#define ASSERT_MEM_EQ(expected, actual, len) do { \
    if (memcmp((expected), (actual), (len)) != 0) { \
        printf("FAIL %s: memory differs (%zu bytes)\n", \
               current_test, (size_t)(len)); \
        printf("  expected: "); \
        for (size_t _i = 0; _i < (size_t)(len); _i++) { \
            printf("%02x ", ((const unsigned char *)(expected))[_i]); \
        } \
        printf("\n  actual:   "); \
        for (size_t _i = 0; _i < (size_t)(len); _i++) { \
            printf("%02x ", ((const unsigned char *)(actual))[_i]); \
        } \
        printf("\n"); \
        tests_failed++; \
        return; \
    } \
    tests_passed++; \
} while (0)

#endif
