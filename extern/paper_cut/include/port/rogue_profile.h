#ifndef PORT_ROGUE_PROFILE_H
#define PORT_ROGUE_PROFILE_H

/* The roguelike's profile, for the run itself (core/src/aurora/rogue_profile_aurora.c); the pages ask through
 * core/include/port/rogue_meta.h. */

#ifdef __cplusplus
extern "C" {
#endif

void rogueProfileInit(void); /* its lock, at start */
/* once, with the Playbill on: the medals to spend become tickets, the unlocks bought the Playbill's */
void rogueProfileConvert(void);
/* a run ended (result ROGUE_*) with `cleared` floors done and `bosses` beaten: its medals, the next encore, what the
   Playbill and the achievements count; daily: it was today's run */
void rogueProfileEnded(int result, int cleared, int floors, int bosses, int difficulty, int encore, int daily);
const char* rogueProfileUnlockKey(int unlock); /* its word in the profile */
void rogueProfileSetMedals(int medals);        /* tests */

#ifdef __cplusplus
}
#endif

#endif
