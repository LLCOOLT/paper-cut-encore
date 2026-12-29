#ifndef PORT_CLUE_NOTEBOOK_LIST_H
#define PORT_CLUE_NOTEBOOK_LIST_H
/* The clue notebook's list for the game's half of it (core/src/common/clue_notebook_list_pc.c). */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortClue {
    const char* group;
    const char* tag;  /* the message's */
    const char* file; /* the GameCube game's message file with it (a room's) */
    int first, last;  /* the pages of it that are the clue, in the GameCube game's English text */
} PortClue;
/* portClueCount() of them */
extern const PortClue portClues[];

#ifdef __cplusplus
}
#endif
#endif
