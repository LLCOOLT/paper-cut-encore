/* The roguelike's seed codes and the daily run's (core/include/port/rogue.h, docs/ROGUELIKE.md "Seed codes, the daily
 * run"): the same in every game, so a code read aloud is the same run and everyone has the same day. */
#include "port/rogue.h"
#include "port/date_seed.h"

#include <stdio.h>
#include <string.h>

int portRogueFloorsOf(int choice) {
    static const int kFloors[ROGUE_FLOOR_CHOICES] = {5, 10, 20, 30};
    return kFloors[choice >= 0 && choice < ROGUE_FLOOR_CHOICES ? choice : 1];
}

static const char kCodeLetters[33] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"; /* (no I, L, O, U: read aloud safely) */

static unsigned codeCheck(unsigned data) {
    unsigned x = data * 0x9E3779B1u;
    x ^= x >> 15;
    x *= 0x2C1B3C6Du;
    x ^= x >> 12;
    return x & 0x1FFu;
}

void portRogueCode(unsigned seed, int difficulty, int floorsChoice, char* out, int size) {
    const unsigned data = (seed % 100000u) | ((unsigned)(difficulty & 3) << 17) | ((unsigned)(floorsChoice & 3) << 19);
    const unsigned v = data | (codeCheck(data) << 21);
    char c[6];
    int i;
    for (i = 0; i < 6; i++) {
        c[5 - i] = kCodeLetters[(v >> (5 * i)) & 31u];
    }
    snprintf(out, (size_t)size, "%c%c%c-%c%c%c", c[0], c[1], c[2], c[3], c[4], c[5]);
}

int portRogueCodeRead(const char* text, unsigned* seed, int* difficulty, int* floorsChoice) {
    unsigned v = 0, data;
    int n = 0;
    for (; text != NULL && *text != '\0'; text++) {
        char ch = *text;
        const char* at;
        if (ch == '-' || ch == ' ') {
            continue;
        }
        if (ch >= 'a' && ch <= 'z') {
            ch = (char)(ch - 'a' + 'A');
        }
        ch = ch == 'O' ? '0' : (ch == 'I' || ch == 'L') ? '1' : ch;
        at = strchr(kCodeLetters, ch);
        if (ch == '\0' || at == NULL || n >= 6) {
            return 0;
        }
        v = (v << 5) | (unsigned)(at - kCodeLetters);
        n++;
    }
    data = v & 0x1FFFFFu;
    if (n != 6 || codeCheck(data) != (v >> 21) || (data & 0x1FFFFu) == 0 || (data & 0x1FFFFu) > 99999u ||
        ((data >> 17) & 3u) >= ROGUE_DIFFICULTIES) {
        return 0;
    }
    *seed = data & 0x1FFFFu;
    *difficulty = (int)((data >> 17) & 3u);
    *floorsChoice = (int)((data >> 19) & 3u);
    return 1;
}

unsigned portRogueDailySeed(unsigned day) {
    return 1u + portDateSeedOf(day ^ 0x524F4755u) % 99999u; /* (within the seed setting's 1..99999: a code) */
}

void portRogueDailyCode(unsigned day, char* out, int size) {
    portRogueCode(portRogueDailySeed(day), ROGUE_DAILY_DIFFICULTY, ROGUE_DAILY_FLOORS, out, size);
}
