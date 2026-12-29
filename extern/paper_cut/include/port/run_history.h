#ifndef PORT_RUN_HISTORY_H
#define PORT_RUN_HISTORY_H

/* The writing side of the runs' histories: the roguelike's (port/rogue.h, core/src/aurora/rogue_history_aurora.c) and
 * the Pit of 1000's (port/pit1000.h, core/src/aurora/pit1000_history_aurora.c). The modes call it as a run ends; the
 * pages read through the two headers. */
#include "port/pit1000.h"
#include "port/rogue.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the lock, once at start, before the page or the game asks */
void portRogueHistoryInit(void);
void portPit1000HistoryInit(void);
/* A run that ended, added to the file. causeTag: what ended it as the game calls it (the file alone keeps it), picks:
 * its rewards as "kind:id,kind:id" (""). Nothing is written while a replay plays. */
void portRogueHistoryAdd(const PortRogueRun* r, const char* causeTag, const char* picks);
void portPit1000HistoryAdd(const PortPit1000Run* r);

#ifdef __cplusplus
}
#endif

#endif
