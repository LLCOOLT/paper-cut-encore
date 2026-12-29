/* Paper Cut's open world (core/include/port/open_world.h): what is only a table or a question to one, of no file and no
 * game: which chapter a room is of, where each chapter's own story and Rogueport's stretches begin, each partner's
 * item. The rest is Paper Cut's (port/src/common/open_world_pc.c). */
#include "port/open_world.h"
#include "port/open_world_tables.h"
#include "port/replay.h"
#include <stdlib.h>
#include <string.h>

const PortOpenMap kMaps[PORT_OPEN_MAPS] = {
    {"hei_", 1}, {"nok_", 1}, {"gon_", 1}, {"tik_02", 1},
    {"win_", 2}, {"mri_", 2}, {"tik_03", 2},
    {"tou_", 3},
    {"usu_", 4}, {"gra_", 4}, {"jin_", 4}, {"tik_08", 4},
    {"muj_", 5}, {"dou_", 5},
    {"rsh_", 6}, {"hom_", 6}, {"eki_", 6}, {"pik_", 6},
    {"bom_", 7}, {"moo_", 7}, {"aji_", 7}, /* (Peach's rooms too: her intermissions read their own chapters') */
    {"las_", 8},
};
/* the story a chapter not begun reads: what its way in waits for */
const int kChapterStart[10] = {0, PORT_OPEN_STORY_STG0_19_BLOOPER_BATTLE, PORT_OPEN_STORY_STG1_END_TO_STAGE_2,
                                      PORT_OPEN_STORY_STG2_47_AFTER_GETTING_THE_TICKET, PORT_OPEN_STORY_STG3_52_DARKLY,
                                      PORT_OPEN_STORY_STG4_37_TO_THE_PORT, PORT_OPEN_STORY_STG5_66_BELDAM_FINDS_OUT,
                                      PORT_OPEN_STORY_STG6_END_ULTRA_HAMMER, PORT_OPEN_STORY_STG7_26_THE_HIDEOUT_EXPLODES};
/* Rogueport's stretches: where each starts (stretch n after the n-th chapter
 * done) and where its story rests until the next */
const int kStretchStart[PORT_OPEN_STRETCHES] = {PORT_OPEN_STORY_STG0_19_BLOOPER_BATTLE, PORT_OPEN_STORY_STG1_21_A_MAIL_FROM_PEACH,
                                    PORT_OPEN_STORY_STG2_27_A_MAIL_FROM_PEACH, PORT_OPEN_STORY_STG3_34_RETURN_TO_ROGUEPORT,
                                    PORT_OPEN_STORY_STG4_16_LEAVING_TWILIGHT_TOWN, PORT_OPEN_STORY_STG5_59_01_A_MAIL_FROM_PEACH,
                                    PORT_OPEN_STORY_STG6_57_A_MAIL_FROM_PEACH};
/* (the fifth stops at Don Pianta ill: Keelhaul's wedding ring and the Train
 * Ticket after it are chapter 6's way in here, the ticket placed elsewhere;
 * the sixth at Frankly's research, before the Ultra Hammer chest and chapter
 * 7's pipe; the seventh chapter done opens no stretch: what follows it is
 * the Thousand-Year Door, chapter 8's way in) */
const int kStretchRest[PORT_OPEN_STRETCHES] = {PORT_OPEN_STORY_STG0_19_BLOOPER_BATTLE, PORT_OPEN_STORY_STG1_END_TO_STAGE_2,
                                   PORT_OPEN_STORY_STG2_47_AFTER_GETTING_THE_TICKET, PORT_OPEN_STORY_STG3_52_DARKLY,
                                   PORT_OPEN_STORY_STG4_31_FRANKLYS_HOUSE, PORT_OPEN_STORY_STG5_62_AN_ILL_DON_PIANTA,
                                   PORT_OPEN_STORY_STG6_72_THREE_MINUTES_LATER};

/* tests (the full-seed playthrough, rando_fullrun_pc.c): which story a value is of here (0 Rogueport's, the game's
 * own word; else a chapter's track), with the room it happens in (a chapter's own room is that chapter's, Peach's
 * aji_ rooms the chapter whose range the value is in) */
int portOpenMapChapter(const char* map) {
    size_t i;
    for (i = 0; map != NULL && i < PORT_OPEN_MAPS; i++) {
        if (strncmp(map, kMaps[i].prefix, strlen(kMaps[i].prefix)) == 0) {
            return kMaps[i].chapter;
        }
    }
    return 0;
}

int portOpenStoryTrackOf(int value, const char* map) {
    int c, range = 0, k;
    for (c = 1; c <= 8; c++) {
        if (value >= kChapterStart[c] && (c == 8 || value < kChapterStart[c + 1])) range = c;
    }
    c = portOpenMapChapter(map);
    if (c != 0 && strncmp(map, "aji_", 4) != 0) {
        return c;
    }
    if (c != 0) {
        return range != 0 ? range : c; /* (Peach's rooms: the chapter she follows) */
    }
    for (k = 0; k < PORT_OPEN_STRETCHES; k++) {
        if (value >= kStretchStart[k] && value <= kStretchRest[k]) return 0;
    }
    return range; /* (a Rogueport room past its stretch: the chapter whose story it is, the harbour's ship chapter 5's) */
}

/* each partner's item: the game's unused key items (Ms. Mowz has none: her place is a trouble, never shuffled) */
int portOpenPartnerToken(int partner) {
    static const short kToken[7] = {0, 0, PORT_OPEN_TOKEN_KOOPS, PORT_OPEN_TOKEN_BOBBERY, PORT_OPEN_TOKEN_YOSHI,
                                    PORT_OPEN_TOKEN_FLURRIE, PORT_OPEN_TOKEN_VIVIAN};
    return partner >= 0 && partner < 7 ? kToken[partner] : 0;
}

/* $TTYD_OPEN_SEED, a scripted run's seed: never online or in a replay, where
 * the randomizer's settings are the session's (the host's or the recording's) */
const char* portOpenTestSeed(void) {
    const char* v = getenv("TTYD_OPEN_SEED");
    if (v == NULL || v[0] == '\0' || portReplayActive()) {
        return NULL;
    }
    return v;
}
