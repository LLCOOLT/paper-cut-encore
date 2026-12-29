#ifndef PORT_TATTLES_LOG_H
#define PORT_TATTLES_LOG_H

/* The Tattle Log's Paper Cut page, what the game's side of it calls (core/src/common/tattles_log_pc.c); the page's own
 * functions and the modes' are in tattles_plus.h. */

#ifdef __cplusplus
extern "C" {
#endif

/* An entry by its key, or -1; entry i's key; and Goombella tattled it now (1: for the first time). */
int portTattlesPlusEntryOf(const char* key);
const char* portTattlesPlusEntryKey(int i);
int portTattlesPlusKeyMark(const char* key);
/* The raid's bosses listed (hp: a boss's HP for that many players, by its English name), and what a raid boss's Tattle
 * begins with in English (NULL: none of them). */
void portTattlesPlusAddRaids(int (*hp)(const char* english, int players));
const char* portTattlesPlusRaidIntro(const char* english);
/* A game message's text in the menu language, where the game's own way differs from portTrGame. */
extern const char* (*gPortTattlesGameText)(const char* english);
/* A text's {HP}, {ATK}, {DEF}, {BOSS}, {MOVE1}, {MOVE2} and {FLOOR} filled in. */
void portTattlesFillTokens(char* out, int size, const char* in, const char* boss, int hp, int atk, int def,
                           const char* move1, const char* move2, int floor);

#ifdef __cplusplus
}
#endif

#endif
