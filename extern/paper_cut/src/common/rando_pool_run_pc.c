/* The classic randomizer's run and what a file has of it (core/include/port/rando_pool.h): the finds this start's seed
 * put into the world, the mark that says a file was begun in it, and so which partners wait to be found on the file in
 * play. Only the file's own words are asked (port/save_access.h); the partners themselves, their items and their names
 * are each game's (Paper Cut: port/src/common/rando_pool_pc.c). */
#include "port/ap_native.h"
#include "port/open_world.h"
#include "port/rando_pool.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include <stdio.h>
#include <string.h>

#define FLAG_SET_UP (PORT_GSWF_RANDO_FINDS_FIRST + 20)
#define FLAG_FIND(bit) (PORT_GSWF_RANDO_FINDS_FIRST + (bit))
#define FLAG_BEGUN PORT_GSWF_RANDO_RUN_FIRST
#define FLAG_MARK (PORT_GSWF_RANDO_RUN_FIRST + 1) /* + bit 0..15 */

/* the classic randomizer's run (portRandoPoolRun) */
static unsigned sRunFinds, sRunPlaced, sRunMark;
static int sRunPm64Gate;

void portRandoPoolRun(unsigned finds, unsigned placed, int pm64Gate, unsigned mark) {
    sRunFinds = finds;
    sRunMark = mark & 0xFFFFu;
    sRunPlaced = placed;
    sRunPm64Gate = pm64Gate;
}

static unsigned fileMark(void) {
    unsigned v = 0;
    int i;
    for (i = 0; i < 16; i++) {
        v |= portSaveFlag(FLAG_MARK + i) ? 1u << i : 0u;
    }
    return v;
}

/* the file in play was begun in this start's classic run */
static int runsFile(void) {
    return (sRunFinds != 0 || sRunPm64Gate) && portSaveFlag(FLAG_BEGUN) && fileMark() == sRunMark;
}

/* a file 0.7.0's classic "PM64 partners" locked them on: no mark says which run's it is */
static int oldPm64File(void) {
    return !portSaveFlag(FLAG_BEGUN) && !portSaveFlag(FLAG_SET_UP) && !portOpenOn() && portPcApGated(PORT_PCAP_PM64) &&
           !portPcApOtherSlots();
}

/* an Archipelago slot's own file (ap_native.h portApFileSlot): what waits on it is the slot's, never a classic run's */
static int slotsOwnFile(void) {
    int no = 0;
    return portApFileSlot(&no) != 0 && !no;
}

int portRandoPoolPm64Gates(void) {
    return portSaveOpen() && sRunPm64Gate && !portOpenOn() && !slotsOwnFile() && (runsFile() || oldPm64File());
}

void portRandoPoolNewFile(void) {
    int i;
    if (!portSaveOpen()) {
        return;
    }
    for (i = PORT_GSWF_RANDO_FINDS_FIRST; i <= PORT_GSWF_RANDO_FINDS_LAST; i++) {
        portSaveFlagPut(i, 0);
    }
    for (i = PORT_GSWF_RANDO_RUN_FIRST; i <= PORT_GSWF_RANDO_RUN_LAST; i++) {
        portSaveFlagPut(i, 0);
    }
    if (sRunFinds == 0 && !sRunPm64Gate) {
        return;
    }
    portSaveFlagPut(FLAG_BEGUN, 1);
    for (i = 0; i < 16; i++) {
        if (sRunMark & (1u << i)) {
            portSaveFlagPut(FLAG_MARK + i, 1);
        }
    }
    printf("[randopool] a new file of this run (mark %04X, finds 0x%X)\n", sRunMark, sRunFinds);
    fflush(stdout);
}

int portRandoPoolIdle(void) {
    if (!portSaveOpen()) {
        return 0;
    }
    if (slotsOwnFile() && !portPcApOtherSlots() && portSaveFlag(FLAG_BEGUN)) {
        return 1; /* (begun in a classic run, a slot's since: nobody the run locked stays locked) */
    }
    if (portOpenOn()) {
        return 0;
    }
    if (portSaveFlag(FLAG_BEGUN) || portSaveFlag(FLAG_SET_UP)) {
        return !portPcApOtherSlots() && !runsFile();
    }
    return sRunMark == 0 && oldPm64File(); /* (with a classic run on, it is left as it is) */
}

static short sRunDazzle[15];

void portRandoPoolRunDazzle(const short items[15]) {
    if (items != NULL) {
        memcpy(sRunDazzle, items, sizeof(sRunDazzle));
    } else {
        memset(sRunDazzle, 0, sizeof(sRunDazzle));
    }
}

unsigned portRandoPoolRunPlaced(void) {
    return sRunPlaced;
}

int portRandoPoolRunDazzleItem(int n) {
    return n >= 0 && n < 15 ? sRunDazzle[n] : 0;
}

unsigned portRandoPoolFinds(void) {
    PortOpenRules rules;
    if (!portSaveOpen() || portApNativeOn() || portPcApOtherSlots() || slotsOwnFile()) {
        return 0;
    }
    if (portOpenOn()) {
        if (portOpenApFile()) {
            return 0;
        }
        portOpenRulesRead(&rules);
        return rules.finds;
    }
    return runsFile() ? sRunFinds : 0;
}

unsigned portRandoPoolWorldFinds(void) {
    return !portSaveOpen() || portApNativeOn() || portPcApOtherSlots() ? 0 : portOpenOn() ? portRandoPoolFinds() : sRunFinds;
}

unsigned portRandoPoolKinds(void) {
    const unsigned finds = portRandoPoolFinds();
    unsigned kinds = sRunPm64Gate && !portOpenOn() ? 1u << PORT_PCAP_PM64 : 0u;
    kinds |= finds & PORT_FINDS_PM64 ? 1u << PORT_PCAP_PM64 : 0u;
    kinds |= finds & PORT_FINDS_PIXLS ? 1u << PORT_PCAP_PIXL : 0u;
    kinds |= finds & PORT_FINDS_LUIGI ? 1u << PORT_PCAP_LUIGI : 0u;
    return kinds;
}

int portRandoPoolStars(void) {
    return portSaveOpen() && portOpenOn() && !portOpenApFile() && portSaveFlag(FLAG_FIND(0)) ? 1 : 0;
}
