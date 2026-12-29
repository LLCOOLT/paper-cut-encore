#ifndef PORT_LETTERS_GAME_H
#define PORT_LETTERS_GAME_H

/* What the letters from friends (core/src/common/letters_pc.c) ask of the game's own online side; the rest: letters.h. */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* n bytes of the system's randomness: 1, or 0 for none. */
int portLettersRandom(void* out, size_t n);
/* A clock in milliseconds that only goes on. */
unsigned long long portLettersMs(void);
/* Player p (1-4) of the room: 1 another player who is there, 0 nobody, -1 the player of this game. */
int portLettersPlayer(int p);
/* This game's letters address, said to the others in the room (theirs come back through portLettersHeard). */
void portLettersSay(const char* address);
/* The phrase and word are among the paper notes' (port/notes.h): 1, and *kept the word a letter takes with that phrase
 * (0 for one without a word); else 0. */
int portLettersPhrase(int phrase, int word, int* kept);
/* A notice over the picture (English, a literal). */
void portLettersNotice(const char* english);
/* Tests ($TTYD_SYNC_TEST_RELAY): the stand-in for the relay asked; its status, 0 no answer. */
int portLettersTestAsk(const char* path, const char* body, char* out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
