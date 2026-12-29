#ifndef PORT_PM64_TATTLE_H
#define PORT_PM64_TATTLE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The ROM's Tattle tattleMsg (section 0x1C) in the game's language, its HP and attack numbers as the enemy has them
 * here (hp 0 or less: the ROM's own); its length, 0 none. The one way every Paper Mario 64 enemy, boss and card gets it. */
int portPm64TattleText(int tattleMsg, int hp, int attack, char* out, int size);
/* A Tattle's HP and attack numbers rewritten in place (attack under 0: left): english is the same message in the ROM's
 * English, by whose words each number is known. A number that can't be told, or that the Tattle hasn't, is left: never
 * its Defense, a move's own power or any other. */
void portPm64TattleNumbers(char* text, size_t size, const char* english, int hp, int attack);

#ifdef __cplusplus
}
#endif

#endif
