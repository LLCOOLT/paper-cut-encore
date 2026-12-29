#ifndef PORT_DISCOVER_LIST_H
#define PORT_DISCOVER_LIST_H

/* What a game's ready notice needs of the list of features (core/src/common/discover_list.c); everybody else:
 * port/discover.h. */

#ifdef __cplusplus
extern "C" {
#endif

/* feature i is ready, not used and not told yet: a notice waits for it */
int portDiscoverWaits(int i);
/* the notice told it (portDiscoverSave after the last) */
void portDiscoverTold(int i);
void portDiscoverSave(void);
/* portDiscoverReady for a feature $TTYD_DISCOVER_READY lists (tests) */
void portDiscoverReadyInTest(const char* id);
/* the features that every game has from the start: for the game to call once Mario has reached Rogueport */
void portDiscoverReadyInTown(void);

/* A game that lacks some of the features says here whether it has this one: one it hasn't is never ready, told or listed
 * under Things to try. NULL: it has them all. */
extern int (*gPortDiscoverHere)(const struct PortDiscoverInfo* feature);

/* --- What the notice (core/src/common/discover_notice_pc.c) asks the game --- */

/* the opening storybook plays, before any file */
int portDiscoverOpening(void);
/* a file is played on the field, no battle */
int portDiscoverField(void);
/* why now is no quiet moment for a notice (English, for the log), NULL when it is one */
const char* portDiscoverBusy(void);
/* about every second: portDiscoverReady for each feature whose own check in the game says so */
void portDiscoverPollGame(void);

#ifdef __cplusplus
}
#endif

#endif
