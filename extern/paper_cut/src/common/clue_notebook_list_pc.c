/* The clue notebook's clues (core/include/port/clue_notebook.h): which messages of the story they are. Whether one was
 * read, and its words, are the game's half (Paper Cut's: port/src/common/clue_notebook_pc.c). */
#include "port/clue_notebook.h"
#include "port/clue_notebook_list.h"
#include "port/settings.h"
#include <stddef.h>

/* Each clue: its group (English), the message tag and the room whose message file has it, and the pages of it that
 * are the clue (the English text's: 0 the first; -1 to the end). A clue's flag is its place here, so the table only
 * ever grows at its end. */
const PortClue portClues[] = {
    /* Merlon's omen, as his crystal shows it (the verse alone) */
    {"Merlon's omen", "powerup_ev_02", "gor_02", 2, 3},
    /* the Puni elder, on what lies at the Great Tree's bottom */
    {"The Great Tree", "stg2_mri_e15_14", "mri_01", 2, 3},
    /* the Excess Express: the threat, then what the passengers and crew say */
    {"The Excess Express", "stg6_rsh_pro_03", "rsh_02", 0, -1},
    {"The Excess Express", "stg6_rsh_117", "rsh_02", 0, 2},
    {"The Excess Express", "stg6_rsh_111", "rsh_04", 1, 4},
    {"The Excess Express", "stg6_rsh_122", "rsh_02", 0, 0},
    {"The Excess Express", "stg6_rsh_169_04", "rsh_04", 0, 4},
    /* the X-Naut Fortress: the memo with the code of the day */
    {"The X-Naut Fortress", "stg7_aji_33", "aji_09", 0, -1},
    /* the Palace of Shadow's Riddle Tower: each room's plate */
    {"The Riddle Tower", "stg8_las_36", "las_11", 0, -1},
    {"The Riddle Tower", "stg8_las_37", "las_12", 0, -1},
    {"The Riddle Tower", "stg8_las_38", "las_13", 0, -1},
    {"The Riddle Tower", "stg8_las_39", "las_14", 0, -1},
    {"The Riddle Tower", "stg8_las_40", "las_15", 0, -1},
    {"The Riddle Tower", "stg8_las_41", "las_16", 0, -1},
    {"The Riddle Tower", "stg8_las_42", "las_17", 0, -1},
    {"The Riddle Tower", "stg8_las_43", "las_18", 0, -1},
};
#define CLUES ((int)(sizeof(portClues) / sizeof(portClues[0])))
int portClueNotebookOn(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("clue_notebook", 1, 0, 1);
    }
    return sOn != NULL && *sOn != 0;
}

int portClueCount(void) {
    return CLUES;
}

const char* portClueGroup(int i) {
    return i >= 0 && i < CLUES ? portClues[i].group : "";
}
