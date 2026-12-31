/* Player Troubles (core/include/port/player_trouble.h): the fixed lists, the codes, the page's words and
 * <user>/troubles.txt. Nothing of the game: which of its items and enemies the lists' entries are, where the requesters
 * stand and the board are player_trouble_pc.c's, in the same order. */
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/place_names.h"
#include "port/player_trouble.h"
#include "port/settings.h"
#include "port/tr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- the lists (they only grow at their ends: a code keeps indices into them) --------------------------- */

static const char* const kRequesters[] = {
    "A Toad in Rogueport",
    "A Toadette in Rogueport",
    "A Toad in Petalburg",
    "A Toadette in Petalburg",
    "A Toad in Glitzville",
    "A Toad in Twilight Town",
    "A Boo in Creepy Steeple",
    "A Pianta in the Pianta Parlor",
};

static const char* const kItems[] = {
    "Mushroom",
    "Super Shroom",
    "Honey Syrup",
    "Maple Syrup",
    "Fire Flower",
    "Ice Storm",
    "Thunder Rage",
    "POW Block",
};

static const char* const kEnemies[] = {
    "Goomba",
    "Paragoomba",
    "Spiky Goomba",
    "Koopa Troopa",
    "Paratroopa",
    "Fuzzy",
    "Bandit",
    "Pale Piranha",
    "Cleft",
    "Boo",
};

static const char* const kBadges[] = {
    "Close Call",
    "Pretty Lucky",
    "Happy Heart",
    "Happy Flower",
    "Charge",
    "Multibounce",
    "Power Bounce",
    "Quake Hammer",
};

typedef struct Place {
    const char* name;
    const char* map;
    int spot; /* a spot of its own for a hidden item (player_trouble_pc.c has where) */
} Place;

static const Place kPlaces[] = {
    {"Petal Meadows", "hei_00", 0},
    {"Petalburg", "nok_00", 1},
    {"Hooktail Castle", "gon_00", 0},
    {"Boggly Woods", "win_00", 0},
    {"The Great Tree", "mri_00", 1},
    {"Glitzville", "tou_01", 1},
    {"Twilight Town", "usu_00", 1},
    {"Creepy Steeple", "jin_00", 1},
    {"Keelhaul Key", "muj_00", 1},
    {"Poshley Heights", "pik_00", 1},
    {"Fahr Outpost", "bom_02", 1},
    {"Rogueport Sewers", "tik_01", 1},
};

static const char* const kGreetings[] = {
    "Hello there!",
    "Oh, a hero! Just who I needed!",
    "Excuse me, do you have a moment?",
    "Psst! Over here!",
    "Hi! I'm so glad you came!",
    "Ahem. I have a favor to ask.",
    "Oh, thank goodness! Help!",
    "Good day to you!",
};

static const char* const kReasons[] = {
    "I'd do it myself, but I'm busy.",
    "It's for a friend.",
    "It's a long story.",
    "I'd owe you one!",
    "Please don't tell anyone.",
    "I just can't do it alone.",
    "It's very important to me.",
    "I've been waiting all day.",
};

static const char* const kThanks[] = {
    "Thank you so much!",
    "You're a real hero!",
    "I knew I could count on you!",
    "Wow, that was fast!",
    "You're the best!",
    "Thanks a bunch!",
    "I won't forget this!",
    "My hero!",
};

static const char* const kGoals[] = {"Bring an item", "Defeat enemies", "Reach a place", "Find a hidden item"};
static const char* const kRewards[] = {"Coins", "An item", "A badge"};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

int portTroubleListCount(int list) {
    switch (list) {
    case PORT_TROUBLE_LIST_REQUESTERS: return COUNT(kRequesters);
    case PORT_TROUBLE_LIST_ITEMS: return COUNT(kItems);
    case PORT_TROUBLE_LIST_ENEMIES: return COUNT(kEnemies);
    case PORT_TROUBLE_LIST_PLACES: return COUNT(kPlaces);
    case PORT_TROUBLE_LIST_BADGES: return COUNT(kBadges);
    case PORT_TROUBLE_LIST_GREETINGS: return COUNT(kGreetings);
    case PORT_TROUBLE_LIST_REASONS: return COUNT(kReasons);
    case PORT_TROUBLE_LIST_THANKS: return COUNT(kThanks);
    case PORT_TROUBLE_LIST_GOALS: return COUNT(kGoals);
    case PORT_TROUBLE_LIST_REWARDS: return COUNT(kRewards);
    default: return 0;
    }
}

const char* portTroubleListName(int list, int i) {
    if (i < 0 || i >= portTroubleListCount(list)) {
        return "?";
    }
    switch (list) {
    case PORT_TROUBLE_LIST_REQUESTERS: return kRequesters[i];
    case PORT_TROUBLE_LIST_ITEMS: return kItems[i];
    case PORT_TROUBLE_LIST_ENEMIES: return kEnemies[i];
    case PORT_TROUBLE_LIST_PLACES: return portPlaceNameEnglish(kPlaces[i].name); /* (place_names.h) */
    case PORT_TROUBLE_LIST_BADGES: return kBadges[i];
    case PORT_TROUBLE_LIST_GREETINGS: return kGreetings[i];
    case PORT_TROUBLE_LIST_REASONS: return kReasons[i];
    case PORT_TROUBLE_LIST_THANKS: return kThanks[i];
    case PORT_TROUBLE_LIST_GOALS: return kGoals[i];
    case PORT_TROUBLE_LIST_REWARDS: return kRewards[i];
    default: return "?";
    }
}

const char* portTroublePlaceMap(int place) {
    return place >= 0 && place < COUNT(kPlaces) ? kPlaces[place].map : "";
}

const char* portTroublePlaceEnglish(int place) {
    return place >= 0 && place < COUNT(kPlaces) ? kPlaces[place].name : "?";
}

int portTroublePlaceHasSpot(int place) {
    return place >= 0 && place < COUNT(kPlaces) && kPlaces[place].spot;
}

int portTroublePlaceOfMap(const char* map) {
    int i;
    for (i = 0; map != NULL && i < COUNT(kPlaces); i++) {
        if (strcmp(kPlaces[i].map, map) == 0) {
            return i;
        }
    }
    return -1;
}

/* --- the codes ---------------------------------------------------------------------------------------- */

static int inList(int v, int list) {
    return v >= 0 && v < portTroubleListCount(list);
}

int portTroubleNormalize(PortTrouble* t) {
    if (!inList(t->requester, PORT_TROUBLE_LIST_REQUESTERS) || !inList(t->goal, PORT_TROUBLE_LIST_GOALS) ||
        !inList(t->reward, PORT_TROUBLE_LIST_REWARDS) || !inList(t->greet, PORT_TROUBLE_LIST_GREETINGS) ||
        !inList(t->reason, PORT_TROUBLE_LIST_REASONS) || !inList(t->thanks, PORT_TROUBLE_LIST_THANKS)) {
        return 0;
    }
    switch (t->goal) {
    case PORT_TROUBLE_DELIVER:
    case PORT_TROUBLE_FIND:
        if (!inList(t->target, PORT_TROUBLE_LIST_ITEMS)) {
            return 0;
        }
        break;
    case PORT_TROUBLE_DEFEAT:
        if (!inList(t->target, PORT_TROUBLE_LIST_ENEMIES)) {
            return 0;
        }
        break;
    default:
        if (!inList(t->target, PORT_TROUBLE_LIST_PLACES)) {
            return 0;
        }
        break;
    }
    if (t->goal == PORT_TROUBLE_DEFEAT) {
        t->count = t->count < 1 ? 1 : t->count > PORT_TROUBLE_COUNT_MAX ? PORT_TROUBLE_COUNT_MAX : t->count;
    } else {
        t->count = 0;
    }
    if (t->goal == PORT_TROUBLE_FIND) {
        if (!inList(t->place, PORT_TROUBLE_LIST_PLACES)) {
            return 0;
        }
        t->spot = t->spot != 0;
        if (!t->spot) {
            if (!kPlaces[t->place].spot) {
                return 0; /* (no spot of its own: the editor places it where Mario stands) */
            }
            t->x = t->y = t->z = 0;
        } else if (abs(t->x) > PORT_TROUBLE_SPOT_MAX || abs(t->y) > PORT_TROUBLE_SPOT_MAX ||
                   abs(t->z) > PORT_TROUBLE_SPOT_MAX) {
            return 0;
        }
    } else {
        t->place = t->spot = t->x = t->y = t->z = 0;
    }
    if (t->reward == PORT_TROUBLE_COINS) {
        t->value = t->value < PORT_TROUBLE_COINS_MIN   ? PORT_TROUBLE_COINS_MIN
                   : t->value > PORT_TROUBLE_COINS_MAX ? PORT_TROUBLE_COINS_MAX
                                                       : t->value;
    } else if (!inList(t->value, t->reward == PORT_TROUBLE_ITEM ? PORT_TROUBLE_LIST_ITEMS : PORT_TROUBLE_LIST_BADGES)) {
        return 0;
    }
    return 1;
}

void portTroubleToBytes(const PortTrouble* t, unsigned char* b) {
    b[0] = 1; /* the layout's version */
    b[1] = (unsigned char)t->requester;
    b[2] = (unsigned char)t->goal;
    b[3] = (unsigned char)t->target;
    b[4] = (unsigned char)t->count;
    b[5] = (unsigned char)t->place;
    b[6] = (unsigned char)t->spot;
    b[7] = (unsigned char)(t->x & 0xFF);
    b[8] = (unsigned char)((t->x >> 8) & 0xFF);
    b[9] = (unsigned char)(t->y & 0xFF);
    b[10] = (unsigned char)((t->y >> 8) & 0xFF);
    b[11] = (unsigned char)(t->z & 0xFF);
    b[12] = (unsigned char)((t->z >> 8) & 0xFF);
    b[13] = (unsigned char)t->reward;
    b[14] = (unsigned char)t->value;
    b[15] = (unsigned char)t->greet;
    b[16] = (unsigned char)t->reason;
    b[17] = (unsigned char)t->thanks;
}

/* 0 when the bytes aren't a sound Trouble of this layout */
int portTroubleFromBytes(const unsigned char* b, PortTrouble* t) {
    if (b[0] != 1) {
        return 0;
    }
    t->requester = b[1];
    t->goal = b[2];
    t->target = b[3];
    t->count = b[4];
    t->place = b[5];
    t->spot = b[6];
    t->x = (short)(b[7] | (b[8] << 8));
    t->y = (short)(b[9] | (b[10] << 8));
    t->z = (short)(b[11] | (b[12] << 8));
    t->reward = b[13];
    t->value = b[14];
    t->greet = b[15];
    t->reason = b[16];
    t->thanks = b[17];
    return portTroubleNormalize(t);
}

unsigned portTroubleCrc(const unsigned char* b, int n) {
    unsigned crc = 0xFFFF;
    int i, k;
    for (i = 0; i < n; i++) {
        crc ^= (unsigned)b[i] << 8;
        for (k = 0; k < 8; k++) {
            crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) : (crc << 1);
            crc &= 0xFFFF;
        }
    }
    return crc;
}

static const char kPrefix[] = "PCTROUBLE1:";
static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
#define CODE_BYTES (PORT_TROUBLE_DEF_BYTES + 2)

int portTroubleEncode(const PortTrouble* in, char* out, int size) {
    PortTrouble t = *in;
    unsigned char b[CODE_BYTES];
    unsigned v = 0, crc;
    int bits = 0, n, i;
    if (!portTroubleNormalize(&t)) {
        return 0;
    }
    portTroubleToBytes(&t, b);
    crc = portTroubleCrc(b, PORT_TROUBLE_DEF_BYTES);
    b[PORT_TROUBLE_DEF_BYTES] = (unsigned char)(crc >> 8);
    b[PORT_TROUBLE_DEF_BYTES + 1] = (unsigned char)(crc & 0xFF);
    n = (int)strlen(kPrefix);
    if (size < n + (CODE_BYTES * 8 + 5) / 6 + 1) {
        return 0;
    }
    memcpy(out, kPrefix, (size_t)n);
    for (i = 0; i < CODE_BYTES; i++) {
        v = (v << 8) | b[i];
        bits += 8;
        while (bits >= 6) {
            out[n++] = kB64[(v >> (bits - 6)) & 63];
            bits -= 6;
        }
    }
    if (bits > 0) {
        out[n++] = kB64[(v << (6 - bits)) & 63];
    }
    out[n] = '\0';
    return n;
}

int portTroubleDecode(const char* text, PortTrouble* out) {
    unsigned char b[CODE_BYTES + 4];
    const char* at;
    const char* next;
    unsigned v = 0;
    int bits = 0, n = 0;
    if (text == NULL || (at = strstr(text, kPrefix)) == NULL) {
        return 0;
    }
    while ((next = strstr(at + 1, kPrefix)) != NULL) {
        at = next; /* (the last one: a code pasted after a prefix typed or already there) */
    }
    for (at += strlen(kPrefix); *at != '\0'; at++) {
        const char* c;
        if (*at == ' ' || *at == '\n' || *at == '\r' || *at == '\t') {
            continue;
        }
        c = strchr(kB64, *at);
        if (c == NULL) {
            break; /* the code's end (other text after it) */
        }
        v = (v << 6) | (unsigned)(c - kB64);
        bits += 6;
        if (bits >= 8) {
            if (n >= CODE_BYTES) {
                return 0; /* too long */
            }
            b[n++] = (unsigned char)((v >> (bits - 8)) & 0xFF);
            bits -= 8;
        }
    }
    if (n != CODE_BYTES ||
        portTroubleCrc(b, PORT_TROUBLE_DEF_BYTES) != ((unsigned)b[PORT_TROUBLE_DEF_BYTES] << 8 | b[PORT_TROUBLE_DEF_BYTES + 1])) {
        return 0;
    }
    return portTroubleFromBytes(b, out);
}

int portTroubleEqual(const PortTrouble* a, const PortTrouble* b) {
    unsigned char x[PORT_TROUBLE_DEF_BYTES], y[PORT_TROUBLE_DEF_BYTES];
    PortTrouble s = *a, t = *b;
    if (!portTroubleNormalize(&s) || !portTroubleNormalize(&t)) {
        return 0;
    }
    portTroubleToBytes(&s, x);
    portTroubleToBytes(&t, y);
    return memcmp(x, y, sizeof(x)) == 0;
}

/* --- the page's summaries (UTF-8, the menu language) ---------------------------------------------------- */

static const char* targetName(const PortTrouble* t) {
    return portTroubleListName(t->goal == PORT_TROUBLE_DEFEAT  ? PORT_TROUBLE_LIST_ENEMIES
                               : t->goal == PORT_TROUBLE_REACH ? PORT_TROUBLE_LIST_PLACES
                                                               : PORT_TROUBLE_LIST_ITEMS,
                               t->target);
}

void portTroubleGoalText(const PortTrouble* t, char* out, int size) {
    const char* name = portTr(targetName(t));
    switch (t->goal) {
    case PORT_TROUBLE_DELIVER: snprintf(out, (size_t)size, portTr("Bring %s"), name); break;
    case PORT_TROUBLE_DEFEAT: snprintf(out, (size_t)size, portTr("Defeat %s x%d"), name, t->count); break;
    case PORT_TROUBLE_REACH: snprintf(out, (size_t)size, portTr("Go to %s"), name); break;
    default: snprintf(out, (size_t)size, portTr("Find %s"), name); break;
    }
}

void portTroubleRewardText(const PortTrouble* t, char* out, int size) {
    if (t->reward == PORT_TROUBLE_COINS) {
        snprintf(out, (size_t)size, portTr("%d coins"), t->value);
    } else {
        snprintf(out, (size_t)size, "%s",
                 portTr(portTroubleListName(t->reward == PORT_TROUBLE_ITEM ? PORT_TROUBLE_LIST_ITEMS
                                                                           : PORT_TROUBLE_LIST_BADGES,
                                            t->value)));
    }
}

/* --- <user>/troubles.txt -------------------------------------------------------------------------------- */

#define LIST_MAX 64  /* your Troubles kept (<user>/troubles.txt) */

static void listPath(char* out, size_t size) {
    snprintf(out, size, "%s/troubles.txt", portSettingsUserPath());
}

int portTroubleFileRead(PortTrouble* out, int max) {
    char path[1024], line[512];
    int n = 0, read;
    FILE* f;
    listPath(path, sizeof(path));
    f = portKeptOpen(path, "r", &read); /* (there but not to be read now: the list isn't written over) */
    if (f == NULL) {
        return 0;
    }
    while (n < max && fgets(line, sizeof(line), f) != NULL) {
        if (line[0] != '#' && portTroubleDecode(line, &out[n])) {
            n++;
        }
    }
    fclose(f);
    return n;
}

/* the file's lines that no list read from it has: those past the most the game keeps, and what this version can't make
 * out (a later one's). A write puts them back as they are; NULL none */
static char* otherLines(const char* path) {
    char line[512];
    PortTrouble t;
    char* kept = NULL;
    size_t used = 0;
    int n = 0, start = 1, keep = 0;
    FILE* f = portFopen(path, "r");
    if (f == NULL) {
        return NULL;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        const size_t len = strlen(line);
        if (start) { /* (a line longer than this comes in parts) */
            keep = line[0] != '#' && line[strspn(line, " \t\r\n")] != '\0' &&
                   (!portTroubleDecode(line, &t) || n++ >= LIST_MAX);
        }
        start = len + 1 < sizeof(line) || line[len - 1] == '\n'; /* (len 0: zeros a power cut left) */
        if (keep) {
            char* more = (char*)realloc(kept, used + len + 2);
            if (more == NULL) {
                break;
            }
            kept = more;
            memcpy(kept + used, line, len + 1);
            used += len;
        }
    }
    fclose(f);
    if (kept != NULL && kept[used - 1] != '\n') {
        memcpy(kept + used, "\n", 2);
    }
    return kept;
}

int portTroubleFileWrite(const PortTrouble* list, int count) {
    char path[1024], code[64];
    char* others;
    int i;
    FILE* f;
    listPath(path, sizeof(path));
    f = portFopen(path, "r");
    if (f != NULL) {
        fclose(f);
    } else if (portPathKind(path) != 0) {
        return 0; /* (there but not to be read now, another program has it: the list to write was read from it as empty) */
    }
    others = otherLines(path);
    f = portFileWriteOpen(path, "w");
    if (f == NULL) {
        free(others);
        return 0;
    }
    fprintf(f, "# Paper Cut's Player Troubles: Modes > Your Troubles (a code a line)\n");
    for (i = 0; i < count; i++) {
        if (portTroubleEncode(&list[i], code, (int)sizeof(code)) > 0) {
            fprintf(f, "%s\n", code);
        }
    }
    if (others != NULL) {
        fputs(others, f);
        free(others);
    }
    return portFileWriteClose(f, path);
}

/* --- what happened to a Trouble -------------------------------------------------------------------------- */

static unsigned hashOf(const PortTrouble* t) {
    unsigned char b[PORT_TROUBLE_DEF_BYTES];
    portTroubleToBytes(t, b);
    return portTroubleCrc(b, PORT_TROUBLE_DEF_BYTES);
}

/* the Playbill's hook (player_trouble.h) */
void (*gPortTroublePlaybill)(int ev, unsigned hash);

unsigned portTroubleHash(const PortTrouble* t) {
    return hashOf(t);
}

void portTroubleTell(int ev, const PortTrouble* t) {
    if (gPortTroublePlaybill != NULL && t != NULL) {
        gPortTroublePlaybill(ev, hashOf(t));
    }
}
