#ifndef PORT_ONLINE_DIAG_H
#define PORT_ONLINE_DIAG_H

/* The parts of the online diagnostics (port/online_status.h) that every game has: core/src/common/online_diag_pc.c. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the last lines of the online log (portOnlineStatusLogLine keeps them), the oldest first */
int portOnlineDiagLines(void);
const char* portOnlineDiagLine(int i);
/* every "what" in s replaced with "with" (in place, s's room cap); a one-letter "what" is left */
void portOnlineDiagScrub(char* s, size_t cap, const char* what, const char* with);
/* the kind of device: "Windows", "Android"... */
const char* portOnlineDiagPlatform(void);

#ifdef __cplusplus
}
#endif

#endif
