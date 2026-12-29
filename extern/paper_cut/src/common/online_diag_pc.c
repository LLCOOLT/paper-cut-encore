/* What the online diagnostics are made of that every game has (port/online_diag.h): the last lines of the online log, the
 * device's name, and the names taken out of a text that is posted where anyone reads it. */
#include "port/online_diag.h"
#include "port/online_status.h"
#include <stdio.h>
#include <string.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#define LOG_LINES 40
static char sLog[LOG_LINES][240];
static int sLogHead, sLogCount;

void portOnlineStatusLogLine(const char* line) {
    static const char* const kKept[] = {"net:", "co-op:", "join:", "quality:", "end:", "on:", "watch:", "invite:",
                                        "launch:"};
    size_t i;
    int keep = 0;
    for (i = 0; i < sizeof(kKept) / sizeof(kKept[0]) && !keep; i++) {
        keep = strncmp(line, kKept[i], strlen(kKept[i])) == 0;
    }
    if (!keep) {
        return;
    }
    {
        /* (full: the oldest goes) */
        const int at = sLogCount == LOG_LINES ? sLogHead : (sLogHead + sLogCount) % LOG_LINES;
        snprintf(sLog[at], sizeof(sLog[0]), "%s", line);
        if (sLogCount == LOG_LINES) {
            sLogHead = (sLogHead + 1) % LOG_LINES;
        } else {
            sLogCount++;
        }
    }
}

int portOnlineDiagLines(void) {
    return sLogCount;
}

const char* portOnlineDiagLine(int i) {
    return sLog[(sLogHead + i) % LOG_LINES];
}

/* every "what" in s replaced with "with" (in place, s's room cap) */
void portOnlineDiagScrub(char* s, size_t cap, const char* what, const char* with) {
    size_t wl, nl;
    char *cur, *at;
    if (s == NULL || what == NULL || with == NULL) {
        return;
    }
    wl = strlen(what);
    nl = strlen(with);
    if (wl < 2 || strcmp(what, with) == 0) {
        return; /* (a one-letter name would take letters out of every word) */
    }
    cur = s;
    while ((at = strstr(cur, what)) != NULL) {
        const size_t tail = strlen(at + wl);
        if ((size_t)(at - s) + nl + tail + 1 > cap) {
            break;
        }
        memmove(at + nl, at + wl, tail + 1);
        memcpy(at, with, nl);
        cur = at + nl;
    }
}

const char* portOnlineDiagPlatform(void) {
#if defined(__EMSCRIPTEN__)
    return "Browser";
#elif defined(__ANDROID__)
    return "Android";
#elif defined(__APPLE__) && TARGET_OS_IPHONE
    return "iPhone or iPad";
#elif defined(__APPLE__)
    return "Mac";
#elif defined(_WIN32)
    return "Windows";
#else
    return "Linux";
#endif
}
