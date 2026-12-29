#ifndef PORT_DOJO_RESULTS_H
#define PORT_DOJO_RESULTS_H

/* What the dojo's results (core/src/common/dojo_results_pc.c) and the one that judges the presses share: Paper Cut's
 * port/src/common/dojo_pc.c, another game's own. */
#include "port/dojo.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the settings, once portDojoDeclare ran */
extern int* gPortDojoAssist[PORT_DOJO_TYPES]; /* "ac_assist_<key>": 0 off .. 3 most */
extern int* gPortDojoFeedback;                /* "dojo_feedback": the judging's window in every battle */

/* the results: the device's (portDojoReadLife first; gPortDojoLifeDirty when changed, then portDojoWriteLife) and
 * those since the dojo started */
extern PortDojoStats gPortDojoLife[PORT_DOJO_TYPES], gPortDojoSession[PORT_DOJO_TYPES];
extern int gPortDojoLifeDirty;
void portDojoReadLife(void);
void portDojoWriteLife(void);
/* one press: a hit or not, and when measured, how many frames outside the window it was (below 0 early) */
void portDojoAddTo(PortDojoStats* s, int hit, int measured, float offset);

/* PORT_DOJO_DUMMY_* */
extern int gPortDojoAttacks;

#ifdef __cplusplus
}
#endif

#endif
