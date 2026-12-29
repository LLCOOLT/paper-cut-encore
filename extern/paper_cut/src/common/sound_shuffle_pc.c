/* The randomizer's music and sound shuffle, and the sound editor (core/include/port/sound_shuffle.h). */
#include "port/sound_shuffle.h"
#include "port/gameplus.h" /* portBgmOnDisc */

#include <stdlib.h>
#include <string.h>

#define MAX_BGM 0x400
#define MAX_SFX 0x10000 /* (the GameCube has under 0x2000, the original Switch game about 46,000) */
#define ID_BITS 0x1FFF /* a GameCube sound's number in its id; its flags are above */

static short sBgm[MAX_BGM]; /* index -> index, 0: as it is */
static unsigned short sSfx[MAX_SFX];
static short sEditBgm[MAX_BGM]; /* the editor's, which win */
static unsigned short sEditSfx[MAX_SFX];

static unsigned long long sState;

static unsigned next(void) {
    /* xorshift64*: its own numbers, never the game's */
    sState ^= sState >> 12;
    sState ^= sState << 25;
    sState ^= sState >> 27;
    return (unsigned)((sState * 0x2545F4914F6CDD1DULL) >> 32);
}

/* a family's members in table order, shuffled among themselves into map */
static void shuffleFamily(short* bgm, unsigned short* sfx, const int* members, int n) {
    static int order[MAX_SFX];
    int k;
    if (n < 2) {
        return;
    }
    for (k = 0; k < n; k++) {
        order[k] = members[k];
    }
    for (k = n - 1; k > 0; k--) {
        const int j = (int)(next() % (unsigned)(k + 1));
        const int t = order[k];
        order[k] = order[j];
        order[j] = t;
    }
    for (k = 0; k < n; k++) {
        if (bgm != NULL) {
            bgm[members[k]] = (short)order[k];
        } else {
            sfx[members[k]] = (unsigned short)order[k];
        }
    }
}

static int prefixed(const char* name, const char* prefix) {
    return strncmp(name, prefix, strlen(prefix)) == 0;
}

static int ends(const char* name, const char* end) {
    const size_t a = strlen(name), b = strlen(end);
    return a >= b && strcmp(name + a - b, end) == 0;
}

static int findName(int sfx, const char* name);

/* The original Switch game's names: a battle's track is BGM_BTL_X, with BGM_BTL_X_Think while a move is chosen and the like.
   Only the first is dealt; the others follow it (followBattles). */
static const char* const kBattleEnds[] = {"_Think", "_Win", "_Intro", "_Intro_Enemy", "_Intro_Mario"};

static int besides(const char* name, const char* end) {
    char other[96];
    if (strlen(name) + strlen(end) >= sizeof(other)) {
        return 0;
    }
    strcpy(other, name);
    strcat(other, end);
    return findName(0, other);
}

static int bgmClass(const char* name) {
    if (name[0] == '\0') {
        return 0;
    }
    if (prefixed(name, "BGM_FLD_")) {
        /* Bowser's stages last as long as their music; the takes for an echo or a room next door go with their own */
        return !ends(name, "_K") && strstr(name, "_K_") == NULL && !ends(name, "_Dry") && !ends(name, "_Filter") &&
               !ends(name, "_NoIntro") && !ends(name, "_SoundRoom") && !prefixed(name, "BGM_FLD_TTYD"); /* (the last: the door) */
    }
    if (prefixed(name, "BGM_BTL_")) {
        return besides(name, "_Think") > 0 ? 2 : 0;
    }
    if (prefixed(name, "BGM_STG")) {
        return 1; /* the areas' themes */
    }
    if (prefixed(name, "BGM_BATTLE") || prefixed(name, "BGM_BOSS")) {
        return 2; /* battles and bosses */
    }
    return 0;
}

/* what belongs to a battle's track goes where the track went */
static void followBattles(int count) {
    int i, k;
    for (i = 1; i < count; i++) {
        if (sBgm[i] <= 0 || !prefixed(portPsndBgmName(i), "BGM_BTL_")) {
            continue;
        }
        for (k = 0; k < (int)(sizeof(kBattleEnds) / sizeof(kBattleEnds[0])); k++) {
            const int from = besides(portPsndBgmName(i), kBattleEnds[k]);
            const int to = besides(portPsndBgmName(sBgm[i]), kBattleEnds[k]);
            if (from > 0 && from < count && to > 0) {
                sBgm[from] = (short)to;
            }
        }
    }
}

/* the family of a sound: its name's first two words (SFX_ENM_...), or 0 where it stays */
static int sameFamily(const char* a, const char* b) {
    const char* ea = strchr(a + 4, '_');
    const char* eb = strchr(b + 4, '_');
    const size_t la = ea != NULL ? (size_t)(ea - a) : strlen(a);
    const size_t lb = eb != NULL ? (size_t)(eb - b) : strlen(b);
    return la == lb && strncmp(a, b, la) == 0;
}

static int sfxShuffled(const char* name) {
    if (prefixed(name, "SE_")) { /* (the original Switch game's names) */
        return !prefixed(name, "SE_ENV") && !prefixed(name, "SE_SYS") && !ends(name, "_lp") && strstr(name, "_lp_") == NULL;
    }
    if (name[0] == '\0' || !prefixed(name, "SFX_")) {
        return 0;
    }
    /* ambient loops, the menus' sounds and the silences stay */
    return !prefixed(name, "SFX_AMB") && !prefixed(name, "SFX_OFF") && !prefixed(name, "SFX_CURSOR") &&
           !prefixed(name, "SFX_SYS") && !prefixed(name, "SFX_MENU") && strstr(name, "LOOP") == NULL;
}

void portSoundShuffleSet(unsigned long long seed, int music, int sounds) {
    static int members[MAX_SFX];
    static char done[MAX_SFX];
    int i, n;
    memset(sBgm, 0, sizeof(sBgm));
    memset(sSfx, 0, sizeof(sSfx));
    if (seed == 0 || (!music && !sounds)) {
        return;
    }
    sState = seed ^ 0x9E3779B97F4A7C15ULL;
    if (sState == 0) {
        sState = 1;
    }
    if (music) {
        int cls;
        const int count = portPsndBgmCount() < MAX_BGM ? portPsndBgmCount() : MAX_BGM;
        for (cls = 1; cls <= 2; cls++) {
            n = 0;
            for (i = 0; i < count; i++) {
                if (bgmClass(portPsndBgmName(i)) == cls) {
                    members[n++] = i;
                }
            }
            shuffleFamily(sBgm, NULL, members, n);
        }
        followBattles(count);
    }
    if (sounds) {
        const int count = portPsndSfxCount() < MAX_SFX ? portPsndSfxCount() : MAX_SFX;
        memset(done, 0, sizeof(done));
        for (i = 0; i < count; i++) {
            const char* name = portPsndSfxName(i);
            int j;
            if (done[i] || !sfxShuffled(name)) {
                continue;
            }
            n = 0;
            for (j = i; j < count; j++) {
                const char* other = portPsndSfxName(j);
                if (!done[j] && sfxShuffled(other) && sameFamily(name, other)) {
                    members[n++] = j;
                    done[j] = 1;
                }
            }
            shuffleFamily(NULL, sSfx, members, n);
        }
    }
}

void portSoundEditorClear(void) {
    memset(sEditBgm, 0, sizeof(sEditBgm));
    memset(sEditSfx, 0, sizeof(sEditSfx));
}

static int findName(int sfx, const char* name) {
    const int count = sfx ? portPsndSfxCount() : portPsndBgmCount();
    int i;
    if (name == NULL || name[0] == '\0') {
        return 0;
    }
    for (i = 1; i < count; i++) {
        if (strcmp(sfx ? portPsndSfxName(i) : portPsndBgmName(i), name) == 0) {
            return i;
        }
    }
    return 0;
}

void portSoundEditorSet(int sfx, const char* from, const char* to) {
    const int a = findName(sfx, from), b = findName(sfx, to);
    if (a <= 0) {
        return;
    }
    if (sfx) {
        if (a < MAX_SFX) {
            sEditSfx[a] = (unsigned short)b;
        }
    } else if (a < MAX_BGM) {
        sEditBgm[a] = (short)b;
    }
}

int portSoundRemapBgm(int index) {
    int to, n;
    if (index <= 0 || index >= MAX_BGM) {
        return index;
    }
    if (sEditBgm[index] > 0) {
        return sEditBgm[index];
    }
    to = sBgm[index] > 0 ? sBgm[index] : index;
    /* a track with no stream on the disc is silence: the one it was shuffled to instead (the rest of a seed's shuffle
       stays as it was) */
    for (n = 0; n < MAX_BGM && to != index && !portBgmOnDisc(to) && sBgm[to] > 0; n++) {
        to = sBgm[to];
    }
    return to;
}

int portSoundRemapSfx(int id) {
    /* (a game with more sounds than fit those bits hands over plain numbers) */
    const int bits = portPsndSfxCount() > ID_BITS + 1 ? MAX_SFX - 1 : ID_BITS;
    const int sid = id & bits;
    int to;
    if (sid <= 0 || sid >= MAX_SFX) {
        return id;
    }
    to = sEditSfx[sid] > 0 ? sEditSfx[sid] : sSfx[sid];
    return to > 0 ? (id & ~bits) | to : id;
}
