/* Where quick resume's save and the crash-safe snapshots are (core/include/port/resume.h, soft_crash.h). Cut out of
 * resume_aurora.c, which writes them. */
#include <stdio.h>

#include "port/resume.h"
#include "port/settings.h"
#include "port/soft_crash.h"

void portCrashSafePath(char* out, size_t size, const char* gameId, int which, int sidecar) {
    snprintf(out, size, "%s/crashsafe_%s_%d.%s", portSettingsUserPath(), gameId, which + 1, sidecar ? "txt" : "gci");
}

void portCrashSafeStatusPath(char* out, size_t size, const char* gameId) {
    snprintf(out, size, "%s/crashsafe_%s.txt", portSettingsUserPath(), gameId);
}

void portResumePath(char* out, size_t size, const char* gameId, int sidecar) {
    snprintf(out, size, "%s/resume_%s.%s", portSettingsUserPath(), gameId, sidecar ? "txt" : "gci");
}
