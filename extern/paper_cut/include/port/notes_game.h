#ifndef PORT_NOTES_GAME_H
#define PORT_NOTES_GAME_H
/* What the paper notes (core/settings/features/notes.cpp) ask of a game. */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the word (its number in the notes' list) as the game's own text names it, in its language: in the game's encoding
   (game 1) or UTF-8 (game 0, into buf when it has to be made); NULL when the game has no name for it, and the notes'
   own words are used */
const char* portNoteGameWord(int word, int game, char* buf, size_t size);

#ifdef __cplusplus
}
#endif
#endif
