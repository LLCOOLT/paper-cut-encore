/* The Paper Mario 64 boss fights and the partners they bring (core/include/port/pm64.h): which fight frees whom, the
 * list's order and the boss of each fight. Whether one is beaten, and who joins, is the game's own (the GameCube's:
 * port/src/common/pm64_partner_pc.c). */
#include "port/pm64.h"

/* --- "Beat their boss": each partner's PM64 boss fight (modes_aurora.c's PM64 fights: Jr. Troopa 0 .. Bowser 9, the
 * Koopa Bros.' rematch 10) */
static const signed char kBossOf[PM64_PARTNER_COUNT] = {
    -1, 0,                             /* Goombario: Jr. Troopa */
    PM64_FIGHT_KOOPA_BROS,             /* Kooper: the Koopa Bros. */
    PM64_FIGHT_KOOPA_BROS_REMATCH,     /* Bombette: their rematch (once Bobbery has joined) */
    2,                                 /* Parakarry: Tutankoopa */
    4,                                 /* Watt: General Guy */
    5,                                 /* Sushie: Lava Piranha */
    6,                                 /* Lakilester: Huff N. Puff */
    3,                                 /* Bow: Tubba Blubba */
};

int portPm64FightBoss(int fight) {
    if (fight == PM64_FIGHT_KOOPA_BROS_REMATCH) {
        return PM64_FIGHT_KOOPA_BROS;
    }
    return fight >= 0 && fight < PM64_BOSS_RUSH_FIGHTS ? fight : -1;
}

int portPm64FightAt(int i) {
    if (i < 0 || i >= PM64_BOSS_FIGHTS) {
        return -1;
    }
    if (i <= PM64_FIGHT_KOOPA_BROS) {
        return i;
    }
    return i == PM64_FIGHT_KOOPA_BROS + 1 ? PM64_FIGHT_KOOPA_BROS_REMATCH : i - 1;
}

int portPm64BossOf(int p) {
    return p > 0 && p < PM64_PARTNER_COUNT ? kBossOf[p] : -1;
}

int portPm64BossPartners(int f, int out[2]) {
    int p, n = 0;
    for (p = 1; p < PM64_PARTNER_COUNT && n < 2; p++) {
        if (kBossOf[p] == f) {
            out[n++] = p;
        }
    }
    return n;
}
