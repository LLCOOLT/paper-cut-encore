/* An open-world file's stamp read back (core/include/port/open_world.h): whether the file in play is one, its seed, goal
 * and rules, each chapter's own story, and which of its places are found. All of it is in the file's own words
 * (port/save_access.h). Stamping a file, and what the game does in it, are Paper Cut's (port/src/common/open_world_pc.c). */
#include "port/open_world.h"
#include "port/open_world_tables.h"
#include "port/rando_pool.h"
#include "port/save_access.h"
#include "port/save_words.h"
#include <stdio.h>
#include <string.h>

/* the game's side (core/archipelago/ttyd_ap.h) */
int portApGswfGet(int flag);
int portApGswGet(int index);

static const unsigned char kMagic[4] = {'P', 'C', 'O', 'W'};

int portOpenOn(void) {
    int i;
    for (i = 0; i < 4; i++) {
        if (!portSaveOpen() || portSaveByte(PORT_OPEN_MAGIC + i) != kMagic[i]) {
            return 0;
        }
    }
    return 1;
}

const char* portOpenFileSeed(void) {
    static char seed[PORT_OPEN_SEED_MAX];
    seed[0] = 0;
    if (portOpenOn()) {
        int i;
        for (i = 0; i < PORT_OPEN_SEED_MAX - 1; i++) {
            seed[i] = (char)portSaveByte(PORT_OPEN_SEED + i);
        }
        seed[PORT_OPEN_SEED_MAX - 1] = 0;
    }
    return seed;
}

int portOpenFileGoal(void) {
    return portOpenOn() && !(portSaveByte(PORT_OPEN_GOAL) & PORT_OPEN_GOAL_SHINES) ? portSaveByte(PORT_OPEN_GOAL) : 0;
}

int portOpenFileShineGoal(void) {
    return portOpenOn() && (portSaveByte(PORT_OPEN_GOAL) & PORT_OPEN_GOAL_SHINES) ? portSaveByte(PORT_OPEN_GOAL) & 0x7F : 0;
}

int portOpenApFile(void) {
    return portOpenOn() && (portSaveByte(PORT_OPEN_FLAGS) & PORT_OPEN_FLAG_AP) != 0;
}

int portOpenTrackValue(int chapter) {
    const int v = portSaveByte(PORT_OPEN_TRACKS + chapter * 2) | (portSaveByte(PORT_OPEN_TRACKS + chapter * 2 + 1) << 8);
    return v != 0 ? v : kChapterStart[chapter];
}

int portOpenChapterStory(int chapter) {
    return portOpenOn() && chapter >= 1 && chapter <= 8 ? portOpenTrackValue(chapter) : 0;
}

/* each chapter's story as its Crystal Star scene begins (gon_11, mri_01, tou_03, jin_04, muj_12, pik_03, aji_14) */
int portOpenChapterStarDone(int chapter) {
    static const int kStar[8] = {0,
                                 PORT_OPEN_STORY_STG1_17_FATHER_AND_SON_REUNITED,
                                 PORT_OPEN_STORY_STG2_25_AFTER_THE_BOSS_BATTLE,
                                 PORT_OPEN_STORY_STG3_32_BOSS_BATTLE,
                                 PORT_OPEN_STORY_STG4_15_03_THE_RUBY_STAR,
                                 PORT_OPEN_STORY_STG5_33_CORTEZ_AND_THE_TREASURE,
                                 PORT_OPEN_STORY_STG6_53_THE_REAL_GARNET_STAR,
                                 PORT_OPEN_STORY_STG7_20_LORD_CRUMP_DEFEATED};
    return portSaveOpen() && portOpenOn() && chapter >= 1 && chapter <= 7 && portOpenTrackValue(chapter) >= kStar[chapter] ? 1 : 0;
}

int portOpenPlaceFound(int type, int offset, int value) {
    if (type == 0 && portRandoPoolStars()) {
        /* (the Crystal Stars' places, the apworld's own words for them: here the chapter's story says it, only with
           something else there; before, the star held did) */
        static const short kPlace[7] = {1711, 1713, 1703, 1715, 1717, 1706, 1707};
        static const unsigned char kValue[7] = {8, 11, 20, 8, 10, 42, 16};
        int c;
        for (c = 0; c < 7; c++) {
            if (offset == kPlace[c] && value == kValue[c]) {
                return portOpenChapterStarDone(c + 1);
            }
        }
    }
    return type == 0 ? portApGswGet(offset) >= value : portApGswfGet(offset) != 0;
}

void portOpenStampRead(char* seed, int seedMax, unsigned* pools, int* goal, int* logic) {
    snprintf(seed, (size_t)seedMax, "%s", portOpenFileSeed());
    *pools = portOpenOn() ? portSaveByte(PORT_OPEN_POOLS) : 0;
    /* (from logic version 3 on the byte itself, a hunt's count with its mark: before, a hunt's places were made as for
     * all the Crystal Stars, not as its spoiler log and "Check this seed" have them; those files keep theirs) */
    *goal = portOpenOn() && portSaveByte(PORT_OPEN_LOGIC) >= 3 ? portSaveByte(PORT_OPEN_GOAL) : portOpenFileGoal();
    *logic = portOpenOn() ? portSaveByte(PORT_OPEN_LOGIC) : 0;
}

static unsigned fileBits(int first, int n) {
    unsigned v = 0;
    int i;
    for (i = 0; i < n; i++) {
        v |= portSaveFlag(first + i) ? 1u << i : 0;
    }
    return v;
}

void portOpenRulesRead(PortOpenRules* out) {
    const int on = portOpenOn();
    out->logic = on ? portSaveByte(PORT_OPEN_LOGIC) : 0;
    out->level = on ? portSaveByte(PORT_OPEN_RULES) : 0;
    out->tricks = on ? portSaveByte(PORT_OPEN_RULES + 1) : 0;
    out->extra = on ? portSaveByte(PORT_OPEN_RULES + 2) : 0;
    out->entrances = on ? portSaveByte(PORT_OPEN_RULES + 3) : 0;
    out->finds = on ? fileBits(PORT_GSWF_RANDO_FINDS_FIRST, 10) : 0;
    out->designs = on ? fileBits(PORT_GSWF_RANDO_FINDS_FIRST + 10, 8) : 0;
}
