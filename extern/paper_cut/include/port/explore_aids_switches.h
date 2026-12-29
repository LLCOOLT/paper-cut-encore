#ifndef PORT_EXPLORE_AIDS_SWITCHES_H
#define PORT_EXPLORE_AIDS_SWITCHES_H
/* What the game's half of the exploring helpers asks of their settings besides port/explore_aids.h
 * (core/src/common/explore_aids_switches_pc.c). */

#ifdef __cplusplus
extern "C" {
#endif

/* the settings known from now on (each switch does it too) */
void portExploreAidsDeclare(void);
/* "quick_moments" as a whole, whichever moments are picked */
int portQuickMomentsOn(void);

#ifdef __cplusplus
}
#endif
#endif
