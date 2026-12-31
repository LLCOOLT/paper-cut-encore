/* Enemy variants (core/include/port/enemy_variant.h): their format, a code read and written. The battle side is
 * port/src/common/enemy_variant_pc.c. */
#include "port/enemy_variant.h"
#include "port/code64.h"
#include "port/code_seal.h"
#include "port/gc_numbers.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kPrefix[] = "PCFOE1:";

static const char* const kMoveNames[PORT_VARIANT_MOVE_COUNT] = {
    "None",
    "Burn (like a Lava Bubble's flame)",
    "Freeze (like a Frost Piranha's breath)",
    "Poison (like a Poison Pokey's needles)",
    "Electrify (like a Dark Puff's charge)",
    "Sleep (like a Crazee Dayzee's song)",
    "Dizzy",
    "Confuse",
    "Shrink (like a Magikoopa's spell)",
    "Soften (defence down)",
    "Immobilize",
    "Drain (heals by the damage done)",
};

void portEnemyVariantInit(PortEnemyVariant* v, int baseKind) {
    memset(v, 0, sizeof(*v));
    v->baseKind = baseKind;
    v->hpPercent = 100;
    v->color = 0xFFFFFFFFu;
    v->sizePercent = 100;
}

const char* portEnemyVariantMoveName(int move) {
    return move >= 0 && move < PORT_VARIANT_MOVE_COUNT ? kMoveNames[move] : kMoveNames[0];
}

static int clampi(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

/* --- codes --- */

/* text with ';' '=' '%' escaped as %XX */
static int putText(char* out, int at, int size, const char* key, const char* text) {
    int n = snprintf(out + at, (size_t)(size - at), ";%s=", key);
    if (n < 0 || at + n >= size) {
        return -1;
    }
    at += n;
    for (; *text; text++) {
        const unsigned char c = (unsigned char)*text;
        if (c == ';' || c == '=' || c == '%' || c < 0x20) {
            if (at + 3 >= size) {
                return -1;
            }
            snprintf(out + at, 4, "%%%02X", c);
            at += 3;
        } else {
            if (at + 1 >= size) {
                return -1;
            }
            out[at++] = (char)c;
        }
    }
    out[at] = 0;
    return at;
}

/* a name or tattle from a code: as text only. '<' and '>' (the game's message tags: a shared code's
   "<wait 9999>" or "<o>" would run where the name is shown) and control characters are left out */
static void getText(const char* in, int n, char* out, int size) {
    int i, len = 0;
    for (i = 0; i < n && len + 1 < size; i++) {
        char c;
        if (in[i] == '%' && i + 2 < n) {
            char hex[3] = {in[i + 1], in[i + 2], 0};
            c = (char)strtol(hex, NULL, 16);
            i += 2;
        } else {
            c = in[i];
        }
        if (c == '<' || c == '>' || ((unsigned char)c < 0x20 && c != '\n' && c != '\0')) {
            continue;
        }
        out[len++] = c;
    }
    out[len] = 0;
}

static int codeOf(const PortEnemyVariant* v, char* out, int size, int share) {
    char body[1024];
    int at;
    const int pre = (int)sizeof(kPrefix) - 1;
    at = snprintf(body, sizeof(body), "k=%d;h=%d;p=%d;a=%d;d=%d;c=%08X;s=%d;m=%d;x=%d", v->baseKind, v->hpPercent,
                  v->hpAdd, v->attack, v->defense, v->color, v->sizePercent, v->move, v->coins);
    if (at < 0 || at >= (int)sizeof(body)) {
        return 0;
    }
    if (v->pm64 > 0) { /* a Paper Mario 64 enemy (port/include/port/pm64_enemy.h) */
        const int n = snprintf(body + at, sizeof(body) - (size_t)at, ";g=%d", v->pm64);
        if (n < 0 || at + n >= (int)sizeof(body)) {
            return 0;
        }
        at += n;
    }
    if (v->spm > 0) { /* a Super Paper Mario enemy (port/include/port/spm_foes.h) */
        const int n = snprintf(body + at, sizeof(body) - (size_t)at, ";q=%d", v->spm);
        if (n < 0 || at + n >= (int)sizeof(body)) {
            return 0;
        }
        at += n;
    }
    if (v->name[0] != 0 && (at = putText(body, at, (int)sizeof(body), "n", v->name)) < 0) {
        return 0;
    }
    if (v->tattle[0] != 0 && (at = putText(body, at, (int)sizeof(body), "t", v->tattle)) < 0) {
        return 0;
    }
    if (size <= pre) {
        return 0;
    }
    if (share) {
        char seal[PORT_CODE_SEAL_MAX];
        const int n = portCodeSeal("z", body, seal);
        if (at + n < (int)sizeof(body)) {
            memmove(body + n, body, (size_t)at + 1);
            memcpy(body, seal, (size_t)n);
            at += n;
        }
    }
    memcpy(out, kPrefix, (size_t)pre);
    at = portCode64Encode((const unsigned char*)body, at, out + pre, size - pre);
    return at < 0 ? 0 : pre + at;
}

int portEnemyVariantCode(const PortEnemyVariant* v, char* out, int size) {
    return codeOf(v, out, size, 0);
}

int portEnemyVariantShareCode(const PortEnemyVariant* v, char* out, int size) {
    return codeOf(v, out, size, 1);
}

int portEnemyVariantParse(const char* code, PortEnemyVariant* out) {
    unsigned char body[1024];
    const char* start = code != NULL ? strstr(code, kPrefix) : NULL;
    const char* p;
    int n, haveKind = 0;
    if (start == NULL || (n = portCode64Decode(start + sizeof(kPrefix) - 1, body, (int)sizeof(body))) <= 0) {
        return 0;
    }
    portEnemyVariantInit(out, 0);
    p = portCodeUnseal("z", (const char*)body);
    if (p == NULL) {
        return 0; /* (cut short) */
    }
    while (*p) {
        const char* end = strchr(p, ';');
        const char* eq = strchr(p, '=');
        const int len = end != NULL ? (int)(end - p) : (int)strlen(p);
        if (eq == NULL || eq - p >= len || eq - p != 1) {
            return 0;
        }
        {
            const char key = p[0];
            const char* val = eq + 1;
            const int vlen = len - 2;
            char num[16];
            snprintf(num, sizeof(num), "%.*s", vlen < 15 ? vlen : 15, val);
            switch (key) {
                case 'k': /* (an enemy's: never Mario's or a partner's) */
                    out->baseKind = atoi(num);
                    haveKind = out->baseKind >= 1 && out->baseKind < GC_UNIT_MARIO;
                    break;
                case 'h': out->hpPercent = clampi(atoi(num), 10, 1000); break;
                case 'p': out->hpAdd = clampi(atoi(num), -99, 999); break;
                case 'a': out->attack = clampi(atoi(num), -9, 20); break;
                case 'd': out->defense = clampi(atoi(num), -9, 20); break;
                case 'c': out->color = (unsigned)strtoul(num, NULL, 16); break;
                case 's': out->sizePercent = clampi(atoi(num), 25, 300); break;
                case 'm': out->move = clampi(atoi(num), 0, PORT_VARIANT_MOVE_COUNT - 1); break;
                case 'x': out->coins = clampi(atoi(num), 0, 99); break;
                case 'n': getText(val, vlen, out->name, (int)sizeof(out->name)); break;
                case 't': getText(val, vlen, out->tattle, (int)sizeof(out->tattle)); break;
                case 'g': out->pm64 = clampi(atoi(num), 0, 255); break;
                case 'q': out->spm = clampi(atoi(num), 0, 255); break;
                default: break; /* a key a later version adds */
            }
        }
        if (end == NULL) {
            break;
        }
        p = end + 1;
    }
    return haveKind;
}
