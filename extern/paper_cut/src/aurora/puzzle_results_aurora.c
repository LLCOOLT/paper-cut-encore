/* A battle puzzle's end (core/include/port/battlex.h): its best kept, the Playbill, the results screen with its Retry and
 * Next, and the last result for who asks. The battle and who judges it: the game's side (port/puzzle_list.h). */
#include "port/battle_maker.h"
#include "port/battlex.h"
#include "port/playbill.h"
#include "port/puzzle_list.h"
#include "port/results.h"

#include <stdio.h>

void (*gPortPuzzleResultHook)(int puzzle, int daily, unsigned day, int solved, int turns);

static unsigned sResultCount;
static int sResultPuzzle, sResultSolved, sResultTurns, sResultMaster;

unsigned portPuzzleLastResult(int* puzzle, int* solved, int* turns) {
    *puzzle = sResultPuzzle;
    *solved = sResultSolved;
    *turns = sResultTurns;
    return sResultCount;
}

int portPuzzleLastResultMaster(void) {
    return sResultMaster;
}

/* the results screen's buttons (core/include/port/results.h): the same puzzle again, or the track's next */
static int sAfterPuzzle = -1, sAfterDaily, sAfterMaster;

static int nextInTrack(int i) {
    int list[PZ_MAX], n, k;
    if (i == PZ_MADE) {
        return -1;
    }
    n = portPuzzleTrackList(gPortPzPuzzles[i].info.track, list, PZ_MAX);
    for (k = 0; k + 1 < n; k++) {
        if (list[k] == i) {
            return list[k + 1];
        }
    }
    return -1;
}

static int resultsAct(unsigned action) {
    const char* why = "";
    if (sAfterPuzzle < 0) {
        return 0;
    }
    if (action == PORT_RESULTS_RETRY) {
        portPuzzleStartAsk(sAfterPuzzle, sAfterDaily, sAfterMaster, &why);
        return 1;
    }
    if (action == PORT_RESULTS_NEXT && nextInTrack(sAfterPuzzle) >= 0) {
        portPuzzleStartAsk(nextInTrack(sAfterPuzzle), 0, 0, &why);
        return 1;
    }
    return 0;
}

/* the shared results screen: solved or not, the turns against par, the stars, what opened */
static void showResults(int was, int master, int solved, int turns, int gaveUp) {
    const PortPuzzleInfo* p = master ? portPuzzleMasterInfo(was) : portPuzzleInfo(was);
    static const char* const kStars[4] = {"...", "*..", "**.", "***"};
    char key[32];
    const int n = portPuzzleStars(was);
    if (p == NULL) {
        return;
    }
    if (gPortPzDaily) {
        snprintf(key, sizeof(key), "daily");
    } else {
        snprintf(key, sizeof(key), "puzzle.%d%s", was + 1, master ? "m" : "");
    }
    portResultsBegin(key, solved ? "Puzzle solved!" : "Not solved this time",
                     solved ? PORT_RESULTS_WON : gaveUp ? PORT_RESULTS_LEFT : PORT_RESULTS_LOST, 0);
    portResultsSubtitle(p->name);
    if (master) {
        portResultsStat("Variant", "Master variant");
    }
    portResultsStatInt("Turns", turns, solved ? PORT_RESULTS_LOWER : PORT_RESULTS_PLAIN);
    portResultsStatInt("Par", p->par, PORT_RESULTS_PLAIN);
    if (n > 0) { /* (none yet, a loss: no row; its "..." read as text cut short, r62's this_week_mouse) */
        portResultsStat("Stars", kStars[n <= 3 ? n : 3]);
    }
    if (solved && !master && n == 2 && portPuzzleMasterInfo(was) != NULL && !portPuzzleMasterSolved(was, NULL)) {
        portResultsReward(-1, "Its Master variant is open.");
    }
    if (!solved) {
        portResultsStat("Hint", p->hint);
    }
    portResultsBattleStats(NULL);
    sAfterPuzzle = was;
    sAfterDaily = gPortPzDaily;
    sAfterMaster = master;
    portResultsActions(PORT_RESULTS_RETRY | (nextInTrack(was) >= 0 && !master ? PORT_RESULTS_NEXT : 0) |
                           PORT_RESULTS_MODES | PORT_RESULTS_LEAVE,
                       resultsAct);
    portResultsNextLabel("Next puzzle");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

/* The Playbill (core/include/port/playbill.h): a finish pays a little; the goals (playbill_goals.inc: the first
   solved, ten at par, a Master, Today's); the rank from the stars (every puzzle's 3, the tutorial's 2, out of
   them all: 1 a star, then a fifth, two fifths, three, nine tenths); a track all solved, once each */
static void playbill(int was, int master, int solved) {
    static const char* const kTrackKeys[PORT_PUZZLE_TRACK_COUNT] = {
        "track_tutorial", "track_lethal", "track_hold", "track_crowd", "track_hitlist", "track_odd", "track_gauntlet",
    };
    int i, stars = 0, most = 0, atPar = 0, rank, list[PZ_MAX], n, all = 1;
    portModePlayed(PB_PUZZLES);
    if (!solved) {
        return;
    }
    portModeGoal(PB_PUZZLES, "first");
    if (master) {
        portModeGoal(PB_PUZZLES, "master");
    }
    if (gPortPzDaily) {
        portModeGoal(PB_PUZZLES, "daily");
    }
    for (i = 0; i < PORT_PZ_COUNT; i++) {
        const int s = portPuzzleStars(i);
        stars += s;
        most += gPortPzInfo[i].hasMaster ? 3 : 2;
        atPar += s >= 2;
    }
    if (atPar >= 10) {
        portModeGoal(PB_PUZZLES, "par10");
    }
    rank = stars * 10 >= most * 9 ? 5 : stars * 5 >= most * 3 ? 4 : stars * 5 >= most * 2 ? 3 : stars * 5 >= most ? 2
                                                                                                      : stars > 0;
    portModeRank(PB_PUZZLES, rank);
    printf("[puzzles] playbill: %d of %d stars, %d at par\n", stars, most, atPar);
    n = portPuzzleTrackList(gPortPzPuzzles[was].info.track, list, PZ_MAX);
    for (i = 0; i < n; i++) {
        all &= portPuzzleSolved(list[i], NULL);
    }
    if (all && n > 0) {
        portModeReward(PB_PUZZLES, PB_REWARD_BONUS, 15, kTrackKeys[gPortPzPuzzles[was].info.track]);
    }
}

void portPuzzleFinished(int solved, int turns, int gaveUp, const char* backTo) {
    const int was = gPortPzActive;
    const int master = gPortPzMaster;
    sResultPuzzle = was;
    sResultSolved = solved;
    sResultTurns = turns;
    sResultMaster = master;
    sResultCount++;
    if (was == PZ_MADE) {
        /* the battle maker's: nothing kept but its result (no best, no hook, no Playbill: a code anyone makes) */
        printf("[battle maker] %s %s in %d turns%s: back to %s\n", gPortPzMadeName, solved ? "won" : "lost", turns,
               gaveUp ? " (given up)" : "", backTo);
        fflush(stdout);
        portMadeResult(solved, turns);
        portResultsBegin("made", solved ? "Battle won!" : "Not won this time",
                         solved ? PORT_RESULTS_WON : gaveUp ? PORT_RESULTS_LEFT : PORT_RESULTS_LOST, 0);
        portResultsSubtitle(gPortPzMadeName);
        portResultsStatInt("Turns", turns, solved ? PORT_RESULTS_LOWER : PORT_RESULTS_PLAIN);
        portResultsStatInt("Turn limit", gPortPzInfo[PZ_MADE].maxTurns, PORT_RESULTS_PLAIN);
        portResultsBattleStats(NULL);
        sAfterPuzzle = PZ_MADE;
        sAfterDaily = 0;
        sAfterMaster = 0;
        portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, resultsAct);
        portResultsShow(PORT_RESULTS_IN_FIELD);
        return;
    }
    if (solved) {
        portPuzzleKeepBest(was, master, turns);
    }
    if (gPortPuzzleResultHook != NULL) {
        gPortPuzzleResultHook(was | (master ? PORT_PUZZLE_MASTER_BIT : 0), gPortPzDaily, portPuzzleDay(), solved, turns);
    }
    playbill(was, master, solved);
    printf("[puzzles] %d%s %s in %d turns%s (par %d): back to %s\n", was + 1, master ? " master" : "",
           solved ? "solved" : "failed", turns, gaveUp ? " (given up)" : "",
           (master ? portPuzzleMasterInfo(was) : portPuzzleInfo(was))->par,
           backTo);
    fflush(stdout);
    showResults(was, master, solved, turns, gaveUp);
}
