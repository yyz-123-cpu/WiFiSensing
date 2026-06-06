#ifndef TEST_COMMON_H
#define TEST_COMMON_H

#include <math.h>
#include <stdio.h>

static int test_failures;

#define TEST_FAIL(message)                                                     \
    do {                                                                       \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, (message));        \
        test_failures++;                                                       \
    } while (0)

#define TEST_ASSERT_TRUE(value)                                                \
    do {                                                                       \
        if (!(value)) {                                                        \
            TEST_FAIL("expected true");                                        \
        }                                                                      \
    } while (0)

#define TEST_ASSERT_FALSE(value)                                               \
    do {                                                                       \
        if (value) {                                                           \
            TEST_FAIL("expected false");                                       \
        }                                                                      \
    } while (0)

#define TEST_ASSERT_EQUAL_INT(expected, actual)                                \
    do {                                                                       \
        if ((expected) != (actual)) {                                          \
            TEST_FAIL("integer mismatch");                                     \
        }                                                                      \
    } while (0)

#define TEST_ASSERT_FLOAT_WITHIN(delta, expected, actual)                      \
    do {                                                                       \
        if (fabsf((expected) - (actual)) > (delta)) {                          \
            TEST_FAIL("float mismatch");                                       \
        }                                                                      \
    } while (0)

static int test_finish(void)
{
    return test_failures == 0 ? 0 : 1;
}

#endif
