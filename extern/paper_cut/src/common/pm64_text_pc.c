/* The Paper Mario 64 partners' names and their battle and menu words (port/include/port/pm64_text.h): the linked
 * ROM's where it has the game's text language, else Paper Cut's own. A native test goes through every partner,
 * move, release, text language and kind of ROM: tests/port/pm64_text_test.c. Which language the game's own text has is
 * for the game to say: portPm64TextLanguage and portPm64TextJapanese (port/src/common/pm64_text_game_pc.c). */
#include "port/pm64_text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/enemy_variant.h"
#include "port/pm64_enemy.h"
#include "port/pm64.h"
#include "port/tr.h"

/* the message ids' place of each partner by our id (Goombario, Kooper, Bombette, Parakarry, Watt, Sushie, Lakilester,
 * Bow): PM64's own order has Bow before Watt */
static const signed char kOrder[PM64_PARTNER_COUNT] = {-1, 0, 1, 2, 3, 5, 6, 7, 4};

/* Our own name and explanation of each move: what it does here (pm64_partner_pc.c sMoves). Each explanation fits the
 * battle's two-line help window in every language (tools/port/help_box_lint.py); every text has its translations in
 * port/assets/lang/<code>/pm64-moves-071.txt (tools/port/partner_text_lint.py). */
typedef struct {
    const char* name; /* NULL: the host's move is the same one, and the disc names it in the game's language */
    const char* desc;
} OwnMove;
static const OwnMove kOwnMoves[PM64_PARTNER_COUNT][4] = {
    {{NULL, NULL}, {NULL, NULL}, {NULL, NULL}, {NULL, NULL}},
    /* Goombario */
    {{"Headbonk", "Jump on one enemy's head, twice with good timing."},
     {NULL, NULL}, /* Tattle: Goombella's */
     {"Charge", "Save up strength for the next attack."},
     {"Multibonk", "Keep bouncing on one enemy as long as the timing holds."}},
    /* Kooper */
    {{"Shell Toss", "Slide a shell into the first enemy on the ground."},
     {"Power Shell", "Sweep a shell through every enemy on the ground."},
     {"Dizzy Shell", "Spin past every enemy on the ground to make them dizzy."},
     {"Fire Shell", "Roll a burning shell through every enemy on the ground."}},
    /* Bombette */
    {{"Body Slam", "Ram one enemy at full tilt."},
     {"Bomb", "Run up to one enemy and explode."},
     {"Power Bomb", "Blast every enemy on the ground."},
     {"Mega Bomb", "Blast every enemy with a giant explosion."}},
    /* Parakarry */
    {{"Sky Dive", "Swoop down on one enemy and kick it."},
     {"Shell Shot", "Shoot a winged shell at any one enemy."},
     {"Air Lift", "Grab one enemy and carry it out of the battle."},
     {"Air Raid", "Race through the air and ram every enemy."}},
    /* Watt */
    {{"Electro Dash", "Zap one enemy with a shock that ignores Defense."},
     {"Power Shock", "Try to paralyze one enemy with a strong shock."},
     {"Turbo Charge", "Raise Mario's Attack for a few turns."},
     {"Mega Shock", "Try to paralyze every enemy at once."}},
    /* Sushie */
    {{"Belly Flop", "Leap up and land flat on one enemy."},
     {"Squirt", "Spray one enemy with a strong jet of water."},
     {"Water Block", "Raise Mario's Defense for a few turns."},
     {"Tidal Wave", "Wash over every enemy with a big wave."}},
    /* Lakilester */
    {{"Spiny Flip", "Throw a Spiny at one enemy."},
     {"Spiny Surge", "Throw a whole heap of Spinies at every enemy."},
     {"Cloud Nine", "Wrap Mario in a cloud so that attacks may miss him."},
     {"Hurricane", "Try to blow the enemies out of the battle."}},
    /* Bow */
    {{"Smack", "Slap one enemy again and again."},
     {"Outta Sight", "Hide Mario from every attack. Bow skips her next turn."},
     {"Spook", "Scare the enemies so much that they run away."},
     {"Fan Smack", "Strike one enemy again and again with a paper fan."}},
};

/* Our own words of each partner: who it is, then its field ability ({X}: the partner button). The first sentence is
 * the Change Partner list's line. */
static const char* const kOwnPartner[PM64_PARTNER_COUNT] = {
    NULL,
    "A Goomba who jumps hard and knows every enemy. Press {X} and he tells you about this place or who's nearby.",
    "A Koopa who fights with his shell. Press {X} to send it out to hit switches and fetch things out of reach.",
    "A Bob-omb who blows up in the enemies' faces. Press {X} to set her off and blast cracked walls open.",
    "A Paratroopa mail carrier who attacks from the air. Press {X} and he carries Mario over gaps.",
    "A little ball of light whose shocks ignore Defense. Press {X} and Mario holds her up to light the dark.",
    "A Cheep Cheep who attacks and protects with water. Press {X} at the water and she carries Mario across.",
    "A cloud rider who throws Spinies. Press {X} and Mario rides along, even over spikes and lava.",
    "A Boo with a fast and furious slap. Press {X} and she makes Mario vanish from sight.",
};

int portPm64GameLanguage(void) {
    const int lang = portPm64TextLanguage();
    return lang > 0 ? lang : 0;
}

unsigned portPm64WordsKey(void) {
    unsigned k = portPm64Generation() + 1u;
    k = k * 8u + (unsigned)(portPm64TextLanguage() + 1);
    k = k * 64u + (unsigned)portTrLanguage();
    return k * 2u + (unsigned)(portPm64TextSjis() != 0);
}

int portPm64PartnerOrder(int p) {
    return p > 0 && p < PM64_PARTNER_COUNT ? kOrder[p] : -1;
}

unsigned portPm64MoveFullMsg(int p, int move) {
    return PM64_MSG(0x28, (unsigned)(portPm64PartnerOrder(p) * 13 + (move == 0 ? 7 : 9 + move)));
}

/* the ROM's words for message id in the game's text language: 1, or 0 (none in it, or letters the game's font
 * hasn't: a Japanese or an iQue ROM on the US and European releases) */
static int romWords(uint32_t id, char* out, size_t size, const char* button) {
    const int lang = portPm64TextLanguage();
    out[0] = '\0';
    if (lang < 0 || portPm64MessageTextButton(id, lang, out, size, button) <= 0) {
        out[0] = '\0';
        return 0;
    }
    return 1;
}

/* --- the badges and the food --- */

int portPm64Utf8(const char* text) {
    const unsigned char* p = (const unsigned char*)text;
    while (*p != 0) {
        int more = *p < 0x80 ? 0 : *p >= 0xC2 && *p < 0xE0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
        if (more < 0) {
            return 0;
        }
        for (p++; more > 0; more--, p++) {
            if ((*p & 0xC0) != 0x80) {
                return 0;
            }
        }
    }
    return 1;
}

int portPm64ItemWords(const char* english, unsigned nameMsg, const char* own, unsigned descMsg, char* name,
                      size_t nameSize, char* desc, size_t descSize) {
    int whose = PM64_WORDS_ROM;
    if (nameMsg == 0 || !romWords(nameMsg, name, nameSize, NULL)) {
        snprintf(name, nameSize, "%s", portTrMessage(english));
        whose = PM64_WORDS_OWN;
    } else {
        /* (the disc's names carry their gender for "Einen/Eine", "un/une": the ROM's have none, and every one was a
           he. Ours is the same noun more often than not) */
        const char* ours = portTrMessage(english);
        const char* word = ours[0] == '<' ? strchr(ours, '>') : NULL;
        if (word != NULL && strcmp(word + 1, name) == 0) {
            snprintf(name, nameSize, "%s", ours);
        }
    }
    if (descMsg == 0 || !romWords(descMsg, desc, descSize, NULL)) {
        snprintf(desc, descSize, "%s", own != NULL ? portTrMessage(own) : "");
    }
    return whose;
}

/* --- the enemies' versions (port/enemy_variant.h): their texts, and the Tattles' numbers --- */

/* A variant's name or Tattle that isn't the player's own: none, or the ROM's, kept in it by an older Paper Cut (its
 * English, or a Japanese ROM's; the Tattle cut at the field's end). Those follow the language as an empty one does. */
static int fromRom(const char* kept, uint32_t msg, size_t room) {
    char rom[PORT_PM64_TATTLE_MAX];
    size_t i = 0, k = 0;
    if (kept[0] == '\0' || !portPm64Utf8(kept)) {
        return 1; /* (typed text is UTF-8: this is a Japanese ROM's Shift-JIS, or cut in a letter) */
    }
    if (portPm64TextSjis()) { /* (no English here to compare: by its row of numbers) */
        return strstr(kept, "Max HP: ") != NULL && strstr(kept, "Defense Power: ") != NULL;
    }
    if (portPm64MessageText(msg, 0, rom, sizeof(rom)) <= 0) {
        return 0;
    }
    /* (a code's text has no '<' and '>', and its ends' spaces may be gone) */
    for (;; i++, k++) {
        while (rom[k] == '<' || rom[k] == '>') {
            k++;
        }
        if (kept[i] == '\0' || rom[k] == '\0' || kept[i] != rom[k]) {
            break;
        }
    }
    return kept[i] == '\0' && (rom[k] == '\0' || strlen(kept) + 4 >= room); /* whole, or cut where the field ends */
}

static const Pm64EnemyInfo* variantEnemy(const PortEnemyVariant* v) {
    return v != NULL && v->pm64 > 0 ? portPm64EnemyInfo(v->pm64 - 1) : NULL;
}

int portPm64VariantOwnTattle(const PortEnemyVariant* v) {
    const Pm64EnemyInfo* e = variantEnemy(v);
    return e != NULL ? !fromRom(v->tattle, PM64_MSG(0x1C, e->tattleMsg), sizeof(v->tattle))
                     : v != NULL && v->tattle[0] != '\0';
}

const char* portPm64VariantName(const PortEnemyVariant* v, char* out, int size) {
    const Pm64EnemyInfo* e = variantEnemy(v);
    if (size <= 0) {
        return out;
    }
    if (e != NULL && (strcmp(v->name, e->english) == 0 ||
                      (portPm64Linked() != PM64_NONE &&
                       fromRom(v->name, PM64_MSG(0x29, e->nameMsg), sizeof(v->name))))) {
        return portPm64EnemyName(v->pm64 - 1, out, size);
    }
    snprintf(out, (size_t)size, "%s", v != NULL ? v->name : "");
    return out;
}

/* --- the partners' names --------------------------------------------------------------------------------- */

/* the ROM's names: Menus_Party_<name>, read off the ROM's message table (section 0x1D: Goombario 0x07 to Lakilester
 * 0x0E, with Goompa at 0x0B and Bow after them at 0x0F) */
static const unsigned short kNameMsg[PM64_PARTNER_COUNT] = {0, 0x07, 0x08, 0x09, 0x0A, 0x0C, 0x0D, 0x0E, 0x0F};
/* (with no ROM name to read: a Japanese or an iQue ROM on the US and European releases) */
static const char* const kEnglishName[PM64_PARTNER_COUNT] = {
    "", "Goombario", "Kooper", "Bombette", "Parakarry", "Watt", "Sushie", "Lakilester", "Bow",
};
/* the Japanese release's names (マリオストーリー's, as Paper Cut's Japanese text names them: おプク, ポコピー,
 * レサレサ), Paper Cut's own text (a JP or iQue ROM's own text isn't decoded: pm64_pc.c); pm64_partner_pc.c's
 * kSjis the same in Shift-JIS */
static const char* const kJapanese[PM64_PARTNER_COUNT] = {
    "", "クリオ", "カメキ", "ピンキー", "パレッタ",
    "アカリン", "おプク", "ポコピー", "レサレサ",
};

/* Where the names begin in section 0x1D of language lang's messages (the US ROM's: 0x07). Not taken on trust: a
 * ROM whose section has more or fewer messages before them would name each partner after another (Bow as
 * Goompa, four before her). Found by the two names every language has as they are, Peach then Mario, the last of
 * the run (Goombario .. Bow, Goombaria, Twink, Peach, Mario: Mario 12 after Goombario); 0x07 if they aren't
 * there. */
static int nameBase(int lang) {
    static unsigned sGen[4];
    static int sBase[4];
    char a[32], b[32];
    const unsigned gen = portPm64Generation() + 1;
    int i;
    if (lang < 0 || lang > 3) {
        return 0x07;
    }
    if (sGen[lang] == gen) {
        return sBase[lang];
    }
    sGen[lang] = gen;
    sBase[lang] = 0x07;
    for (i = 12; i < 0x60; i++) {
        if (portPm64MessageText(PM64_MSG(0x1D, i), lang, a, sizeof(a)) > 0 && strcmp(a, "Mario") == 0 &&
            portPm64MessageText(PM64_MSG(0x1D, i - 1), lang, b, sizeof(b)) > 0 && strcmp(b, "Peach") == 0) {
            sBase[lang] = i - 12;
            break;
        }
    }
    if (sBase[lang] != 0x07 || i == 0x60) {
        printf("[pm64] partner names: section 1D from %02X in language %d%s\n", sBase[lang], lang,
               i == 0x60 ? " (Peach and Mario not found: as the US ROM)" : "");
        fflush(stdout);
    }
    return sBase[lang];
}

const char* portPm64PartnerName(int p) {
    static char sName[PM64_PARTNER_COUNT][32];
    static unsigned sGen[PM64_PARTNER_COUNT];
    const int lang = portPm64GameLanguage();
    unsigned gen;
    if (p <= 0 || p >= PM64_PARTNER_COUNT) {
        return "";
    }
    if (portPm64TextJapanese()) {
        return kJapanese[p];
    }
    gen = (portPm64Generation() + 1) * 8u + (unsigned)lang;
    if (sGen[p] != gen) {
        const int at = nameBase(lang) + kNameMsg[p] - 0x07;
        sGen[p] = gen;
        if (portPm64MessageText(PM64_MSG(0x1D, at), lang, sName[p], sizeof(sName[p])) <= 0) {
            snprintf(sName[p], sizeof(sName[p]), "%s", kEnglishName[p]);
        }
    }
    return sName[p];
}

static int moveOk(int p, int move) {
    return p > 0 && p < PM64_PARTNER_COUNT && move >= 0 && move < 4;
}

int portPm64MoveWordsText(int p, int move, char* name, size_t nameSize, char* desc, size_t descSize) {
    const OwnMove* own;
    char probe[64];
    if (name != NULL && nameSize > 0) {
        name[0] = '\0';
    }
    if (desc != NULL && descSize > 0) {
        desc[0] = '\0';
    }
    if (!moveOk(p, move)) {
        return PM64_WORDS_HOST;
    }
    own = &kOwnMoves[p][move];
    if (name == NULL || nameSize == 0) {
        name = probe;
        nameSize = sizeof(probe);
    }
    if (romWords(PM64_MSG(0x2B, (unsigned)(kOrder[p] * 4 + move)), name, nameSize, NULL)) {
        /* (an explanation it lacks: ours, never a tag with no text) */
        if (desc != NULL && descSize > 0 &&
            !romWords(PM64_MSG(0x28, (unsigned)(kOrder[p] * 13 + 2 + move)), desc, descSize, NULL) &&
            own->desc != NULL) {
            snprintf(desc, descSize, "%s", portTrMessage(own->desc));
        }
        return PM64_WORDS_ROM;
    }
    if (own->name == NULL) {
        return PM64_WORDS_HOST;
    }
    snprintf(name, nameSize, "%s", portTrMessage(own->name));
    if (desc != NULL && descSize > 0) {
        snprintf(desc, descSize, "%s", portTrMessage(own->desc));
    }
    return PM64_WORDS_OWN;
}

int portPm64MoveWords(int p, int move) {
    static signed char sWhose[PM64_PARTNER_COUNT][4];
    static unsigned sKey; /* (never 0: portPm64WordsKey) */
    const unsigned key = portPm64WordsKey();
    if (!moveOk(p, move)) {
        return PM64_WORDS_HOST;
    }
    if (key != sKey) {
        int q, k;
        sKey = key;
        for (q = 1; q < PM64_PARTNER_COUNT; q++) {
            for (k = 0; k < 4; k++) {
                sWhose[q][k] = (signed char)portPm64MoveWordsText(q, k, NULL, 0, NULL, 0);
            }
        }
    }
    return sWhose[p][move];
}

void portPm64MoveNameShown(int p, int move, char* out, size_t size) {
    char name[96];
    const int whose = portPm64MoveWordsText(p, move, name, sizeof(name), NULL, 0);
    if (size == 0) {
        return;
    }
    if (whose == PM64_WORDS_HOST) {
        out[0] = '\0';
    } else if (whose == PM64_WORDS_ROM && portPm64TextSjis()) {
        snprintf(out, size, "%s", name); /* (the game's encoding already) */
    } else {
        portTextForGame(name, out, size);
    }
}

int portPm64PartnerWords(int p, char* out, size_t size) {
    char raw[1024];
    size_t i, o = 0;
    int sjis;
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (p <= 0 || p >= PM64_PARTNER_COUNT) {
        return 0;
    }
    /* (PM64's partner menu text, the seventh of the partner's 13 messages. "Press <C-Down> to ...": PM64's field
       ability button as TTYD's, X ({X}: the game's icon, as the button prompts draw it), read at its glyph: the gap
       it left ("Press  to") missed Bombette's "Press <C-Down>." and Parakarry's "press<line> <C-Down> again") */
    if (!romWords(PM64_MSG(0x28, (unsigned)(kOrder[p] * 13 + 6)), raw, sizeof(raw), "{X}")) {
        snprintf(out, size, "%s", portTrMessage(kOwnPartner[p]));
        return PM64_WORDS_OWN;
    }
    sjis = portPm64TextSjis();
    /* (PM64's line breaks are its own box's: one text, laid out in the game's lines and pages after; a word broken at
       its hyphen joined again. A Japanese ROM's Shift-JIS keeps its own lines: the layout reads UTF-8 letters) */
    for (i = 0; raw[i] != '\0' && o + 2 < size; i++) {
        if (raw[i] == '\n' && !sjis) {
            if (o > 0 && out[o - 1] != ' ' && out[o - 1] != '-') {
                out[o++] = ' ';
            }
        } else {
            out[o++] = raw[i];
        }
    }
    while (o > 0 && out[o - 1] == ' ') {
        o--;
    }
    out[o] = '\0';
    return PM64_WORDS_ROM;
}

/* a Paper Mario 64 enemy's name and Tattle text for a battle (hp 0: its usual numbers) */
void portPm64VariantTexts(const PortEnemyVariant* v, int hp, int attack, char* name, int nameSize, char* tattle,
                          int tattleSize) {
    const Pm64EnemyInfo* e = v != NULL && v->pm64 > 0 ? portPm64EnemyInfo(v->pm64 - 1) : NULL;
    portPm64VariantName(v, name, nameSize);
    if (e == NULL || portPm64VariantOwnTattle(v)) {
        snprintf(tattle, (size_t)tattleSize, "%s", v->tattle);
        return;
    }
    if (hp <= 0) {
        portPm64VariantNumbers(v, &hp, &attack);
    }
    portPm64TattleText(e->tattleMsg, hp, attack, tattle, tattleSize);
}
