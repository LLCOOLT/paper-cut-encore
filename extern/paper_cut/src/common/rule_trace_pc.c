/* The tests' trace of the rules' decisions (core/include/port/rules.h: portRuleTrace), for every rule of both games. */
#include "port/rules.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* tests ($TTYD_RULE_TRACE=1): port/include/port/rules.h */
int portRuleTracing(void) {
    static int sTrace = -1;
    if (sTrace < 0) {
        const char* v = getenv("TTYD_RULE_TRACE");
        sTrace = v != NULL && v[0] == '1';
    }
    return sTrace;
}

static int sTraceHeld;

void portRuleTraceHold(int hold) {
    sTraceHeld = hold != 0;
}

void portRuleTrace(const char* key, int isOn, const char* fmt, ...) {
    static struct {
        const char* key;
        int told[2];
    } sKeys[160];
    static int sKeyCount;
    char what[160];
    va_list ap;
    int i;
    if (!portRuleTracing() || key == NULL || sTraceHeld) {
        return;
    }
    isOn = isOn != 0;
    for (i = 0; i < sKeyCount && strcmp(sKeys[i].key, key) != 0; i++) {
    }
    if (i == sKeyCount) {
        if (sKeyCount == (int)(sizeof(sKeys) / sizeof(sKeys[0]))) {
            return;
        }
        sKeys[sKeyCount].key = key; /* (the callers' string literals) */
        sKeys[sKeyCount].told[0] = sKeys[sKeyCount].told[1] = 0;
        sKeyCount++;
    }
    if (sKeys[i].told[isOn] >= 4) {
        return;
    }
    sKeys[i].told[isOn]++;
    va_start(ap, fmt);
    vsnprintf(what, sizeof(what), fmt, ap);
    va_end(ap);
    printf("[rule] %s %s: %s\n", key, isOn ? "on" : "off", what);
    fflush(stdout);
}
