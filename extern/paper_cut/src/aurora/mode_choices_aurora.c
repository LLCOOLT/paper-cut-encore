/* The modes' small answers that need nothing of the game: Boss modes 2.0's choices for the next rush, the Paper
 * Mario 64 fights' names, and whether a refusal says that another mode runs (core/include/port/modes.h, pm64.h,
 * mode_leave.h). */
#include "port/labs.h"
#include "port/mode_leave.h"
#include "port/modes.h"
#include "port/pm64.h"

#include <string.h>

static int sV2Kit, sV2Rest, sV2Twists; /* __atomic: the choices for the next rush */

int portModeV2On(void) {
    return portLabOn("boss_modes2");
}

void portModeV2Set(int kit, int rest, int twists) {
    __atomic_store_n(&sV2Kit, kit >= 0 && kit < PORT_KIT_COUNT ? kit : 0, __ATOMIC_SEQ_CST);
    __atomic_store_n(&sV2Rest, rest >= 0 && rest < PORT_REST_COUNT ? rest : 0, __ATOMIC_SEQ_CST);
    __atomic_store_n(&sV2Twists, twists & PORT_TWIST_ALL, __ATOMIC_SEQ_CST);
}
int portModeV2Kit(void) {
    return __atomic_load_n(&sV2Kit, __ATOMIC_SEQ_CST);
}
int portModeV2Rest(void) {
    return __atomic_load_n(&sV2Rest, __ATOMIC_SEQ_CST);
}
int portModeV2Twists(void) {
    return __atomic_load_n(&sV2Twists, __ATOMIC_SEQ_CST);
}

/* In the fights' order (port/pm64.h), as the bosses' own sets name them (port/src/aurora/pm64_bosses/): the pages name a
 * fight also where there is no unit to ask */
const char* portPm64FightEnglish(int fight) {
    static const char* const kNames[PM64_BOSS_FIGHTS] = {
        "Jr. Troopa",   "Koopa Bros.",  "Tutankoopa",   "Tubba Blubba", "General Guy",           "Lava Piranha",
        "Huff N. Puff", "Crystal King", "Kammy Koopa",  "Bowser",       "Koopa Bros. (rematch)",
    };
    return fight >= 0 && fight < PM64_BOSS_FIGHTS ? kNames[fight] : "";
}

int portModeAnotherRuns(const char* why) {
    static const char* const kTexts[] = {
        "Another mode is running: finish it first.",
        "Not while another mode runs.",
        "Not while a mode runs.",
    };
    size_t i;
    for (i = 0; why != NULL && i < sizeof(kTexts) / sizeof(kTexts[0]); i++) {
        if (strcmp(why, kTexts[i]) == 0) {
            return 1;
        }
    }
    return 0;
}
