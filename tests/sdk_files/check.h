#pragma once
// The smallest test helper: CHECK counts and reports failures, and main returns Report().

#include <stdio.h>

static int s_Checks = 0;
static int s_Failures = 0;

#define CHECK(condition)                                               \
    do {                                                               \
        s_Checks++;                                                    \
        if (!(condition)) {                                            \
            s_Failures++;                                              \
            printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
        }                                                              \
    } while (0)

static inline int Report(const char* name) {
    printf("%s: %d checks, %d failures\n", name, s_Checks, s_Failures);
    return s_Failures == 0 ? 0 : 1;
}
