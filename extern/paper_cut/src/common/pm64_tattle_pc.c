/* The linked ROM's Tattles with an enemy's HP and attack of here (core/include/port/pm64_tattle.h). The partners' names
 * and words: port/src/common/pm64_text_pc.c. */
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/pm64_tattle.h"

#include <stdio.h>
#include <string.h>

/* A Tattle's numbers, told by what they are and never by their place alone: many have no attack number (Bowser's, a
 * Lava Bud's: "Max HP: 99, Defense Power: 2"), and the attack was written over the Defense there. The ROM's English
 * says it: the first number after "Max HP" and the first after "Attack Power" in the row of numbers (after a colon),
 * else in a sentence ("His Max HP is 20", "attack power is 4"). Another language's text is matched to the English of
 * the same message, number by number (below). */
#define TATTLE_NUMBERS 16

typedef struct {
    int at, end; /* in the text */
    int value;
    int row; /* it stands after a colon */
} TattleNumber;

static int tattleNumbers(const char* t, TattleNumber* out) {
    int i = 0, n = 0;
    while (t[i] != '\0' && n < TATTLE_NUMBERS) {
        int k = i;
        if (t[i] < '0' || t[i] > '9') {
            i++;
            continue;
        }
        out[n].at = i;
        out[n].value = 0;
        for (; t[i] >= '0' && t[i] <= '9'; i++) {
            out[n].value = out[n].value < 100000 ? out[n].value * 10 + (t[i] - '0') : out[n].value;
        }
        out[n].end = i;
        while (k > 0 && (t[k - 1] == ' ' || t[k - 1] == '\n' ||
                         ((unsigned char)t[k - 1] == 0xA0 && k > 1 && (unsigned char)t[k - 2] == 0xC2))) {
            k -= (unsigned char)t[k - 1] == 0xA0 ? 2 : 1;
        }
        out[n].row = k > 0 && t[k - 1] == ':';
        n++;
    }
    return n;
}

/* the words before place at of an English text end in `words` (any case, a line break as a space) */
static int endsWith(const char* t, int at, const char* words) {
    int k = (int)strlen(words);
    while (at > 0 && (t[at - 1] == ' ' || t[at - 1] == '\n' || t[at - 1] == ':')) {
        at--;
    }
    for (; k > 0 && at > 0; k--, at--) {
        const char a = t[at - 1] == '\n' ? ' ' : t[at - 1];
        const char b = words[k - 1];
        if ((a >= 'A' && a <= 'Z' ? a + 32 : a) != b) {
            return 0;
        }
    }
    return k == 0;
}

/* the English text's HP and attack numbers (their places among its n numbers), -1 none */
static void tattleKinds(const char* t, const TattleNumber* no, int n, int* hp, int* attack) {
    int i;
    *hp = *attack = -1;
    for (i = 0; i < n; i++) {
        if (*hp < 0 && endsWith(t, no[i].at, no[i].row ? "max hp" : "max hp is")) {
            *hp = i;
        }
        if (*attack < 0 && no[i].row && endsWith(t, no[i].at, "attack power") &&
            !endsWith(t, no[i].at, "hip attack power")) {
            *attack = i;
        }
    }
    for (i = 0; i < n && *attack < 0; i++) {
        /* (none in the row: a sentence's, a Lava Bud's) */
        *attack = !no[i].row && endsWith(t, no[i].at, "attack power is") ? i : -1;
    }
}

/* the number of another language's text that is the English one's number `which`, -1 not to be told: the same place
 * where both have the same numbers in the same order, or the rows of numbers have; else the one number in either with
 * its value (a sentence's number may be a word, or a sentence turned round) */
static int tattleSame(const TattleNumber* en, int enN, const TattleNumber* no, int n, int which) {
    int rows, i, k, at = -1, same;
    if (which < 0) {
        return -1;
    }
    for (rows = 0; rows < 2; rows++) {
        if (rows && !en[which].row) {
            break;
        }
        at = -1;
        for (i = k = 0, same = 1; same; i++, k++) {
            while (rows && i < enN && !en[i].row) {
                i++;
            }
            while (rows && k < n && !no[k].row) {
                k++;
            }
            if (i >= enN || k >= n) {
                same = i >= enN && k >= n;
                break;
            }
            same = en[i].value == no[k].value;
            at = i == which ? k : at;
        }
        if (same && at >= 0) {
            return at;
        }
    }
    for (i = 0; i < enN; i++) {
        if (i != which && en[i].value == en[which].value) {
            return -1;
        }
    }
    for (at = -1, i = 0; i < n; i++) {
        if (no[i].value == en[which].value) {
            if (at >= 0) {
                return -1;
            }
            at = i;
        }
    }
    return at;
}

static void putNumber(char* t, size_t size, const TattleNumber* no, int value) {
    char number[16];
    const size_t n = (size_t)snprintf(number, sizeof(number), "%d", value), tail = strlen(t + no->end) + 1;
    if ((size_t)no->at + n + tail > size) {
        return; /* (no room: the ROM's number) */
    }
    memmove(t + no->at + n, t + no->end, tail);
    memcpy(t + no->at, number, n);
}

void portPm64TattleNumbers(char* t, size_t size, const char* english, int hp, int attack) {
    TattleNumber en[TATTLE_NUMBERS], no[TATTLE_NUMBERS];
    const int enN = tattleNumbers(english, en), n = tattleNumbers(t, no);
    int h, a;
    tattleKinds(english, en, enN, &h, &a);
    h = tattleSame(en, enN, no, n, h);
    a = tattleSame(en, enN, no, n, a);
    /* (the later one first: the earlier's place stays) */
    if (a > h && a >= 0 && attack >= 0) {
        putNumber(t, size, &no[a], attack);
    }
    if (h >= 0 && hp > 0) {
        putNumber(t, size, &no[h], hp);
    }
    if (a >= 0 && a < h && attack >= 0) {
        putNumber(t, size, &no[a], attack);
    }
}

int portPm64TattleText(int tattleMsg, int hp, int attack, char* out, int size) {
    char english[PORT_PM64_TATTLE_MAX];
    const int lang = portPm64GameLanguage();
    int n;
    if (size <= 0) {
        return 0;
    }
    out[0] = '\0';
    if (tattleMsg < 0 || portPm64MessageText(PM64_MSG(0x1C, tattleMsg), lang, out, (size_t)size) <= 0) {
        return 0;
    }
    if (hp > 0) {
        n = portPm64MessageText(PM64_MSG(0x1C, tattleMsg), 0, english, sizeof(english));
        portPm64TattleNumbers(out, (size_t)size, n > 0 ? english : "", hp, attack);
    }
    return (int)strlen(out);
}
