/* The slot a file plays (core/include/port/ap_native.h, "One file, one slot" and "Paper Cut's own world"): which
 * Archipelago slot the file in play belongs to, which of Paper Cut's features a slot of its own world gates, what it has
 * found of them and how many of its items were given. All of it is kept in the file's own words (save_words.h), which
 * each game gives through port/save_access.h. */
#include "port/ap_native.h"
#include "port/open_world.h"
#include "port/rando_pool.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include "port/statesync.h" /* a co-op guest: the host's world, never written */
#include "port/superluigi.h" /* PORT_SL_FRIENDS */
#include <stdio.h>
#include <stdlib.h>

int portApInFile(void); /* core/archipelago/ttyd_ap.h */

/* --- Paper Cut's own world (port/include/port/ap_native.h): its own words (save_words.h's PCAP): the file's mark, the
 * gated kinds, then each kind's rows; the slot the file plays and its items given (PCAP_SLOT, PCAP_RECEIVED). Until
 * 0.7.0 they were the AP mod's location flags from GSWF 6002, which a TTYD slot's file uses (a seed's Paper Mario 64
 * partners marked such a file every frame): an older Paper Cut slot's file is moved over once, when its slot
 * connects (portPcApBind) */
#define PCAP_FLAG_FILE PORT_GSWF_PCAP_FIRST
#define PCAP_FLAG_GATED PORT_GSWF_PCAP_FIRST /* + kind (1..4) */
#define PCAP_FLAG_ROWS (PORT_GSWF_PCAP_FIRST + 8)
/* each kind's rows (a mode's row in the Modes list, a Special place's, a PM64 partner's, a Pixl's, kind 5 none (the
   apworld's coins), a Luigi's partner's: PORT_SL_FRIEND_* 1-6, its row 0 unused): where they start past
   PCAP_FLAG_ROWS, and how many */
static const int kPcapRowAt[7] = {0, 0, 64, 96, 112, 0, 128};
static const int kPcapRows[7] = {0, 64, 32, 16, 16, 0, 7};
_Static_assert(PORT_PCAP_PIXL == 4 && PORT_GSWF_PCAP_FIRST + 8 + 112 + 16 - 1 <= PORT_GSWF_PCAP_LAST,
               "Paper Cut's world's words: port/include/port/save_words.h");
/* Luigi's partners' gated mark: PCAP_FLAG_GATED + 5 and + 6 are the old-file marks below, so his is past his rows
   (PCAP 6856 + 8 + 128 + 7 = 6999, the range's last) */
#define PCAP_FLAG_GATED_LUIGI (PCAP_FLAG_ROWS + 128 + 7)
_Static_assert(PORT_PCAP_LUIGI == 6 && PCAP_FLAG_GATED_LUIGI <= PORT_GSWF_PCAP_LAST &&
                   PORT_SL_FRIENDS <= 7,
               "Luigi's partners in Paper Cut's world's words: port/include/port/save_words.h");
_Static_assert(PORT_GSW_PCAP_SLOT_FIRST + 3 <= PORT_GSW_PCAP_SLOT_LAST &&
                   PORT_GSW_PCAP_RECEIVED_FIRST + 1 <= PORT_GSW_PCAP_RECEIVED_LAST,
               "Paper Cut's world's words: port/include/port/save_words.h");
/* the layout before 0.7.0, read once to move a Paper Cut slot's file over */
#define PCAP_OLD_FILE PORT_GSWF_AP_LOCATIONS_FIRST
#define PCAP_OLD_GATED (PORT_GSWF_AP_LOCATIONS_FIRST + 1) /* + kind */
#define PCAP_OLD_ROWS (PORT_GSWF_AP_LOCATIONS_FIRST + 8)  /* + kind * 64 + index */
/* the marks past the gated kinds: an older file moved over whose slot isn't known yet (the first Paper Cut slot to
   connect takes it); the file looked at once for the old layout. + 7 stays unused (0.7.0 dev builds set it) */
#define PCAP_FLAG_OLD_UNBOUND (PORT_GSWF_PCAP_FIRST + 5)
#define PCAP_FLAG_OLD_LOOKED (PORT_GSWF_PCAP_FIRST + 6)
static void pcapOldLook(void);

static int pcapRowFlag(int kind, int index) {
    if (kind < PORT_PCAP_MODE || kind > PORT_PCAP_LUIGI || index < 0 || index >= kPcapRows[kind]) {
        return -1;
    }
    return PCAP_FLAG_ROWS + kPcapRowAt[kind] + index;
}

/* the kind's gated mark */
static int pcapGatedFlag(int kind) {
    return kind == PORT_PCAP_LUIGI ? PCAP_FLAG_GATED_LUIGI : PCAP_FLAG_GATED + kind;
}

static unsigned gswU32(int at) {
    return (unsigned)portSaveByte(at) | (unsigned)portSaveByte(at + 1) << 8 | (unsigned)portSaveByte(at + 2) << 16 |
           (unsigned)portSaveByte(at + 3) << 24;
}

static void gswU32Set(int at, unsigned v) {
    int i;
    for (i = 0; i < 4; i++) {
        portSaveBytePut(at + i, (int)(v >> (8 * i)));
    }
}

int portPcApFile(void) {
    if (!portSaveOpen()) {
        return 0;
    }
    if (!portSaveFlag(PCAP_FLAG_FILE)) {
        pcapOldLook(); /* (an older Paper Cut slot's file: its gates from its old marks, connected or not) */
    }
    return portSaveFlag(PCAP_FLAG_FILE) ? 1 : 0;
}

void portPcApMarkFile(unsigned gatedKinds) {
    int k;
    if (!portSaveOpen()) {
        return;
    }
    portSaveFlagPut(PCAP_FLAG_FILE, 1);
    for (k = PORT_PCAP_MODE; k <= PORT_PCAP_LUIGI; k++) {
        if (k > PORT_PCAP_PIXL && k != PORT_PCAP_LUIGI) {
            continue; /* (5: the apworld's coins, no gate) */
        }
        if (gatedKinds & (1u << k)) {
            portSaveFlagPut(pcapGatedFlag(k), 1);
        } else {
            portSaveFlagPut(pcapGatedFlag(k), 0);
        }
    }
}

void portPcApUnlock(int kind, int index) {
    const int flag = pcapRowFlag(kind, index);
    if (portSaveOpen() && flag >= 0) {
        portSaveFlagPut(flag, 1);
    }
}

int portPcApGated(int kind) {
    return portPcApFile() && portSaveFlag(pcapGatedFlag(kind)) ? 1 : 0;
}

int portPcApUnlocked(int kind, int index) {
    const int flag = pcapRowFlag(kind, index);
    return portSaveOpen() && flag >= 0 && portSaveFlag(flag) ? 1 : 0;
}

int portPcApLocked(int kind, int index) {
    const int flag = pcapRowFlag(kind, index);
    if (flag < 0 || portRandoPoolIdle() || !portPcApFile() || !portSaveFlag(pcapGatedFlag(kind))) {
        return 0;
    }
    return portSaveFlag(flag) ? 0 : 1;
}

int portPcApModeLocked(int modeRow) {
    return portPcApLocked(PORT_PCAP_MODE, modeRow);
}

unsigned portPcApReceived(void) {
    return portSaveOpen() ? (unsigned)portSaveByte(PORT_GSW_PCAP_RECEIVED_FIRST) |
                            (unsigned)portSaveByte(PORT_GSW_PCAP_RECEIVED_FIRST + 1) << 8
                      : 0;
}

void portPcApSetReceived(unsigned count) {
    if (portSaveOpen()) {
        if (count > 0xFFFFu) {
            count = 0xFFFFu;
        }
        portSaveBytePut(PORT_GSW_PCAP_RECEIVED_FIRST, (int)count);
        portSaveBytePut(PORT_GSW_PCAP_RECEIVED_FIRST + 1, (int)(count >> 8));
    }
}

/* a TTYD slot's file: the AP mod's (or the game's side built in) words in use. The received index is left out: an
   older Paper Cut slot's file counted its items there too (oldPcapFile tells them apart) */
static int ttydApSigns(void) {
    int i;
    if (portSaveByte(PORT_GSW_AP_DIRTY_FIRST) != 0) {
        return 1;
    }
    for (i = PORT_GSW_AP_COUNTERS_FIRST; i <= PORT_GSW_AP_COUNTERS_LAST; i++) {
        if (portSaveByte(i) != 0) {
            return 1;
        }
    }
    for (i = PORT_GSW_AP_LOCATIONS_FIRST; i <= PORT_GSW_AP_LOCATIONS_LAST; i++) {
        if (portSaveByte(i) != 0) {
            return 1;
        }
    }
    return 0;
}

static int ttydApFile(void) {
    return gswU32(PORT_GSW_AP_RECEIVED_FIRST) != 0 || ttydApSigns();
}

/* a Paper Cut slot's file from before 0.7.0: the old mark and a gated mode or Special place (a slot's default; a seed's
   PM64 partners' marking cleared those on a TTYD slot's file every frame), no TTYD slot's words in use, and no AP
   location flag set where the old layout never wrote (the gap before its mode rows, and past its Pixl rows): a TTYD
   slot's file with any progress has some there */
static int oldPcapFile(void) {
    int f;
    if (!portSaveFlag(PCAP_OLD_FILE) ||
        !(portSaveFlag(PCAP_OLD_GATED + PORT_PCAP_MODE) || portSaveFlag(PCAP_OLD_GATED + PORT_PCAP_SPECIAL)) || ttydApSigns()) {
        return 0;
    }
    for (f = PCAP_OLD_GATED + PORT_PCAP_PIXL + 1; f < PCAP_OLD_ROWS + PORT_PCAP_MODE * 64; f++) {
        if (portSaveFlag(f)) {
            return 0;
        }
    }
    for (f = PCAP_OLD_ROWS + (PORT_PCAP_PIXL + 1) * 64; f <= PORT_GSWF_AP_LOCATIONS_LAST; f++) {
        if (portSaveFlag(f)) {
            return 0;
        }
    }
    return 1;
}

/* the old layout's gates, rows found and items given, moved over (the old flags are left as they are); the slot it
   played isn't known: the first Paper Cut slot to connect with it takes it (portPcApBind) */
static void pcapMigrate(void) {
    int k, i, rows = 0;
    for (k = PORT_PCAP_MODE; k <= PORT_PCAP_PIXL; k++) {
        if (portSaveFlag(PCAP_OLD_GATED + k)) {
            portSaveFlagPut(PCAP_FLAG_GATED + k, 1);
        }
        for (i = 0; i < 64; i++) {
            const int flag = pcapRowFlag(k, i);
            if (flag >= 0 && portSaveFlag(PCAP_OLD_ROWS + k * 64 + i)) {
                portSaveFlagPut(flag, 1);
                rows++;
            }
        }
    }
    portPcApSetReceived(gswU32(PORT_GSW_AP_RECEIVED_FIRST));
    portSaveFlagPut(PCAP_FLAG_OLD_UNBOUND, 1);
    portSaveFlagPut(PCAP_FLAG_FILE, 1);
    printf("[pcap] a Paper Cut slot's file from before 0.7.0 moved to its own words: %d rows found, %u items given\n",
           rows, portPcApReceived());
    fflush(stdout);
}

/* once a file, in play: an older Paper Cut slot's moved over (whether a slot is connected or not) */
static void pcapOldLook(void) {
    /* (only an AP file's: the old layout's mark set. A file that never had a slot gets no word of it, nor a co-op
       guest's view of the host's world) */
    if (!portApInFile() || !portSaveFlag(PCAP_OLD_FILE) || portSaveFlag(PCAP_FLAG_OLD_LOOKED) || portStateSyncCoopGuest()) {
        return;
    }
    portSaveFlagPut(PCAP_FLAG_OLD_LOOKED, 1);
    if (oldPcapFile()) {
        pcapMigrate();
    }
}

int portPcApBind(unsigned key) {
    unsigned bound;
    if (!portSaveOpen()) {
        return 0;
    }
    if (key == 0) {
        key = 1; /* (0: no slot) */
    }
    if (portPcApFile()) {
        /* marked: this slot's file, an older one moved over and not bound yet, or another's (another Paper Cut
           slot's, or a TTYD slot's with PM64 partners) */
        bound = gswU32(PORT_GSW_PCAP_SLOT_FIRST);
        if (bound == key) {
            return 1;
        }
        if (bound != 0 || !portSaveFlag(PCAP_FLAG_OLD_UNBOUND)) {
            return 0;
        }
        portSaveFlagPut(PCAP_FLAG_OLD_UNBOUND, 0);
    } else if (ttydApFile()) {
        return 0;
    } else {
        portPcApSetReceived(0); /* (a file new to the slot: its items from the first) */
    }
    gswU32Set(PORT_GSW_PCAP_SLOT_FIRST, key);
    printf("[pcap] the file in play is this Paper Cut slot's from now on (0x%08X)\n", key);
    fflush(stdout);
    return 1;
}

int portPcApTie(unsigned key) {
    unsigned bound;
    int no = 0;
    if (!portSaveOpen()) {
        return PORT_PCAP_OTHER;
    }
    if (portPcApFile()) {
        bound = gswU32(PORT_GSW_PCAP_SLOT_FIRST);
        if (bound == (key != 0 ? key : 1)) {
            return PORT_PCAP_OURS;
        }
        return bound == 0 && portSaveFlag(PCAP_FLAG_OLD_UNBOUND) ? PORT_PCAP_ASK : PORT_PCAP_OTHER;
    }
    if (ttydApFile() || portOpenApFile() || (portApFileSlot(&no) != 0 && !no)) {
        return PORT_PCAP_OTHER; /* (a TTYD slot's) */
    }
    bound = gswU32(PORT_GSW_PCAP_SLOT_FIRST);
    if (bound != 0) { /* (bound just now, by a new file or the player's yes: its first frame marks it) */
        return bound == (key != 0 ? key : 1) ? PORT_PCAP_OURS : PORT_PCAP_OTHER;
    }
    return PORT_PCAP_ASK;
}

/* --- the slot a file plays (port/include/port/ap_native.h) --- */
_Static_assert(PORT_GSWF_AP_SLOT_LAST - PORT_GSWF_AP_SLOT_FIRST == 32, "AP_SLOT: port/include/port/save_words.h");

unsigned portApFileSlot(int* no) {
    unsigned key = 0;
    int i;
    if (!portSaveOpen()) {
        return 0;
    }
    for (i = 0; i < 32; i++) {
        if (portSaveFlag(PORT_GSWF_AP_SLOT_FIRST + i)) {
            key |= 1u << i;
        }
    }
    if (no != NULL) {
        *no = key != 0 && portSaveFlag(PORT_GSWF_AP_SLOT_LAST) ? 1 : 0;
    }
    return key;
}

void portApFileSlotSet(unsigned key, int no) {
    const unsigned was = portApFileSlot(NULL);
    int i;
    if (!portSaveOpen()) {
        return;
    }
    if (key != was && was != 0) { /* (another slot: what the game gave of the one before isn't this one's) */
        for (i = PORT_GSW_AP_GIVEN_FIRST; i <= PORT_GSW_AP_GIVEN_LAST; i++) {
            portSaveBytePut(i, 0);
        }
        for (i = PORT_GSW_AP_COPIED_FIRST; i <= PORT_GSW_AP_COPIED_LAST; i++) {
            portSaveBytePut(i, 0);
        }
    }
    for (i = 0; i <= 32; i++) {
        if (i < 32 ? (key >> i) & 1u : key != 0 && no) {
            portSaveFlagPut(PORT_GSWF_AP_SLOT_FIRST + i, 1);
        } else {
            portSaveFlagPut(PORT_GSWF_AP_SLOT_FIRST + i, 0);
        }
    }
}

int portApFilePlayed(void) {
    return portSaveOpen() && ttydApFile() ? 1 : 0;
}

static unsigned sFileSerial = 1;
static int sFileLoaded; /* a save was loaded in this run (never a scripted run's own start again) */

void portApFileChanged(int loaded) {
    sFileSerial++;
    if (loaded) {
        sFileLoaded = 1;
    }
}

unsigned portApFileSerial(void) {
    return sFileSerial;
}

int portApFileScripted(void) {
    return !sFileLoaded && getenv("TTYD_MAP") != NULL && getenv("TTYD_AP_ASK") == NULL;
}

int portPcApOtherSlots(void) {
    return portPcApFile() && (gswU32(PORT_GSW_PCAP_SLOT_FIRST) != 0 || portSaveFlag(PCAP_FLAG_OLD_UNBOUND)) ? 1 : 0;
}

/* (every Special place is in the GameCube game: another build answers itself) */
__attribute__((weak)) int portPcApSpecialHere(int index) {
    (void)index;
    return 1;
}
