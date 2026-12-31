/* The Pit of 100 Trials in co-op (core/include/port/playmodes.h): a run
 * down the Pit from its first floor with the second player on the partner
 * (Multiplayer > Second player, turned on for the run and put back after),
 * the floor and the time over the picture, the deepest floor and the best
 * time to the bottom kept in <user>/modes.txt's neighbour pit_coop.txt.
 *
 * The start is the Pit's own: GSW_JON_FLOOR to 0, and the map change the
 * pipe in Rogueport's underground makes (jon_00, "dokan_2"). Players 3 and 4
 * who join take the partner's turns in rotation with player 2 (the partner
 * relay, second_player_pc.c), each with their own companion brought in free;
 * idle between turns, they sit in the crowd. The run ends
 * when Mario leaves the Pit (its pipe home, or the 100th floor's way out), at
 * a Game Over or at the title; then he goes back to the room he started in
 * if he isn't in Rogueport already, and the file's floor is
 * floor 1's again, however the run ended: only the Pit's own pipe home did
 * that, and a run left from the menu on a rest floor kept the rest floor's
 * number for the next visit, whose first room then had no way out. Online
 * (portPitCoopStartOnline, the
 * host's Pit together on the Online tab): every player's game starts the
 * same run, each player on their own Mario (no second player), and they go
 * down the floors together (statesync_modes_pc.inc). How Mario gets there and
 * back, the second player and the results screen are each game's own
 * (port/runs_game.h). */
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/playbill.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "port/runs_game.h"
#include "port/settings.h"
#include "port/statesync.h"
#include <stdio.h>

static int sActive;          /* a run under way */
static int sEntered;         /* the Pit's first map reached */
static int sStartAsked;      /* __atomic */
static int sStopAsked;       /* __atomic */
static int sOnline;          /* online: each player on their own Mario, no second player */
static unsigned long long sStartedAt;
static int sResultCount, sResultFloor;
static int sRunFloor; /* the deepest floor this run was on (the pipe home clears the file's before the run ends) */
static int sBeaten;   /* floor 100's Bonetail is gone: beaten now, or by this file before. A fall to him isn't the bottom */
static unsigned long long sResultMs;
static int sBestFloor;
static unsigned long long sBestMs;
static int sBestRead;

static void bestPath(char* out, size_t size) {
    snprintf(out, size, "%s/pit_coop.txt", portSettingsUserPath());
}

static void writeBest(void);

/* (again: it couldn't be read before, and what was reached meanwhile stands beside it: the better of the two) */
static void readBest(void) {
    char p[1024];
    unsigned long long ms;
    int floor, again;
    FILE* f;
    if (sBestRead) {
        return;
    }
    sBestRead = 1;
    bestPath(p, sizeof(p));
    again = portKeptHeld(p);
    f = portKeptOpen(p, "r", &sBestRead);
    if (f != NULL) {
        if (fscanf(f, "floor %d ms %llu", &floor, &ms) == 2) {
            sBestFloor = floor > sBestFloor ? floor : sBestFloor;
            sBestMs = sBestMs == 0 || (ms != 0 && ms < sBestMs) ? ms : sBestMs;
        }
        fclose(f);
        if (again) {
            writeBest();
        }
    }
}

static void writeBest(void) {
    char p[1024];
    FILE* f;
    bestPath(p, sizeof(p));
    f = portFileWriteOpen(p, "w");
    if (f != NULL) {
        fprintf(f, "floor %d ms %llu\n", sBestFloor, sBestMs);
        portFileWriteClose(f, p);
    }
}

int portPitCoopUnlocked(void) {
    return portPitCoopGameUnlocked();
}

int portPitCoopActive(void) {
    return __atomic_load_n(&sActive, __ATOMIC_SEQ_CST);
}

int portPitCoopFloor(void) {
    PortRunPlace now;
    portRunPlace(&now);
    return sActive && now.at != PORT_RUN_AT_NONE ? now.pitFloor + 1 : 0;
}

unsigned long long portPitCoopElapsed(void) {
    return sActive ? portRunClock() - sStartedAt : 0;
}

int portPitCoopResult(int* floor, unsigned long long* ms) {
    *floor = sResultFloor;
    *ms = sResultMs;
    return sResultCount;
}

int portPitCoopBest(int* floor, unsigned long long* ms) {
    readBest();
    *floor = sBestFloor;
    *ms = sBestMs;
    return sBestFloor > 0;
}

int portPitCoopStart(const char** why) {
    const char* refusal;
    PortRunPlace now;
    portRunPlace(&now);
    if (now.at != PORT_RUN_AT_FIELD || now.inBattle) {
        *why = "Start it in the field, with a file loaded.";
        return 0;
    }
    if (portReplayActive()) { /* (recording too: a start from the page is no input) */
        *why = "Not during a replay.";
        return 0;
    }
    if (!portPitCoopUnlocked()) {
        *why = "The Pit of 100 Trials opens once this file has found it (or after chapter 2).";
        return 0;
    }
    portRunPlace(&now);
    if (!sOnline && now.at == PORT_RUN_AT_FIELD && now.inPit) {
        /* (the floor he is on would be lost. Everyone's run online takes whoever is in it along, as ever) */
        *why = "Not in the Pit: leave it first.";
        return 0;
    }
    if ((refusal = portPitCoopGameRefusal()) != NULL) {
        /* (another mode, indoors, someone following Mario, and the story's stretches: the run ends in Rogueport, and
           from the Excess Express, Keelhaul Key or the Moon there was no way back; port/story_line.h) */
        *why = refusal;
        return 0;
    }
    __atomic_store_n(&sStartAsked, 1, __ATOMIC_SEQ_CST);
    return 1;
}

int portPitCoopStartOnline(const char** why) {
    int ok;
    sOnline = 1;
    ok = portPitCoopStart(why);
    if (!ok) {
        sOnline = 0;
    }
    return ok;
}

void portPitCoopStop(void) {
    __atomic_store_n(&sStopAsked, 1, __ATOMIC_SEQ_CST);
}

int portPitCoopAutosave(void) {
    /* autosave (port/src/common/autosave_pc.c): the run's floor kept as the deepest as soon as Mario is on it, as
       endRun would keep it (the story's file saves itself at the floor change) */
    int floor;
    PortRunPlace now;
    portRunPlace(&now);
    if (!sActive || !sEntered || now.at != PORT_RUN_AT_FIELD || !now.inPit) {
        return 0;
    }
    floor = now.pitFloor + 1;
    readBest();
    if (floor <= sBestFloor) {
        return 0;
    }
    sBestFloor = floor;
    writeBest();
    printf("[autosave] Pit in co-op: floor %d kept as the deepest\n", floor);
    fflush(stdout);
    return 1;
}

static void endRun(int goHome) {
    const int bottom = sEntered && sBeaten;
    sResultFloor = sEntered ? sRunFloor : 0;
    sResultMs = portRunClock() - sStartedAt;
    sResultCount++;
    readBest();
    if (sResultFloor > sBestFloor) {
        sBestFloor = sResultFloor;
    }
    if (bottom && (sBestMs == 0 || sResultMs < sBestMs)) {
        sBestMs = sResultMs;
    }
    writeBest();
    printf("[pit] co-op run over at floor %d, %llu ms%s\n", sResultFloor, sResultMs, bottom ? ": the Pit beaten" : "");
    fflush(stdout);
    if (sEntered) {
        /* the Playbill (port/playbill.h; per device, so each player's game online): a run down together is the
           Pit's run; ten floors together its co-op goal; the floors the Pit's ranks (25 a rank, as alone), and the
           bottom reached together its Superstar */
        portModePlayed(PB_PIT);
        if (sResultFloor >= 10) {
            portModeGoal(PB_PIT, "coop");
        }
        if (sResultFloor >= 50) {
            portModeGoal(PB_PIT, "floor50");
        }
        if (bottom) {
            portModeGoal(PB_PIT, "floor100");
            portModeRank(PB_PIT, 5);
        } else if (sResultFloor >= 25) {
            portModeRank(PB_PIT, sResultFloor / 25);
        }
        portPitCoopGameResults(sResultFloor, sResultMs, bottom, !goHome, sOnline);
    }
    sActive = 0;
    sEntered = 0;
    sOnline = 0;
    portPitCoopGameEnd(goHome);
}

void portPitCoopFileGone(void) {
    if (sActive) {
        endRun(0);
    }
    __atomic_store_n(&sStartAsked, 0, __ATOMIC_SEQ_CST);
    __atomic_store_n(&sStopAsked, 0, __ATOMIC_SEQ_CST);
}

void portPitCoopFrame(void) {
    PortRunPlace now;
    portPitCoopGameFrame();
    portRunPlace(&now);
    if (sActive) {
        if (now.at == PORT_RUN_AT_OVER || now.at == PORT_RUN_AT_TITLE) {
            endRun(0);
            return;
        }
        if (now.at != PORT_RUN_AT_FIELD) {
            return;
        }
        if (now.inPit) {
            const int floor = now.pitFloor + 1;
            sEntered = 1;
            if (floor > sRunFloor && floor <= 100) {
                sRunFloor = floor;
            }
            sBeaten |= floor == 100 && now.pitBeaten;
        } else if (sEntered || __atomic_load_n(&sStopAsked, __ATOMIC_SEQ_CST)) {
            __atomic_store_n(&sStopAsked, 0, __ATOMIC_SEQ_CST);
            endRun(1); /* out of the Pit */
            return;
        } else if (!now.changing && portRunClock() - sStartedAt > 10000) {
            endRun(0);
            return;
        }
        if (__atomic_exchange_n(&sStopAsked, 0, __ATOMIC_SEQ_CST)) {
            endRun(1);
        }
        return;
    }
    __atomic_store_n(&sStopAsked, 0, __ATOMIC_SEQ_CST);
    if (now.at == PORT_RUN_AT_TITLE || now.at == PORT_RUN_AT_OVER || (sOnline && !portStateSyncLinked())) {
        __atomic_store_n(&sStartAsked, 0, __ATOMIC_SEQ_CST);
        sOnline = 0;
    }
    /* (and once a menu is closed: the Start menu's page starts it too) */
    if (now.at == PORT_RUN_AT_FIELD && !now.inBattle && !now.changing && portPitCoopGameReady() &&
        __atomic_exchange_n(&sStartAsked, 0, __ATOMIC_SEQ_CST)) {
        sActive = 1;
        sEntered = 0;
        sRunFloor = 0;
        sBeaten = 0;
        sStartedAt = portRunClock();
        portPitCoopGameBegin(sOnline);
    }
}
