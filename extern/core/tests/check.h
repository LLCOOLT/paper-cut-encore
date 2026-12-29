#pragma once
// What a test program needs: CHECK, and an end that says how many there were. Made-up data only, and the network only
// on 127.0.0.1.

#include <stdio.h>

#include <atomic>

inline std::atomic<int> gChecks{0}, gFailures{0};

/** Counts the check and prints it when it fails; the program goes on. */
#define CHECK(condition)                                                           \
    do {                                                                           \
        gChecks++;                                                                 \
        if (!(condition)) {                                                        \
            gFailures++;                                                           \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
        }                                                                          \
    } while (0)

/** main's result. */
inline int Finish() {
    printf("%d checks, %d failed\n", gChecks.load(), gFailures.load());
    return gFailures == 0 ? 0 : 1;
}
