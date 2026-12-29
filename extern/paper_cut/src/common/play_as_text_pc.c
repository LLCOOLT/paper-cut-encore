/* Play as, the text's part (core/include/port/play_as_text.h, docs/PLAY_AS.md "Text"): Mario's name and the pick's
 * swapped, his pronouns made hers for Peach, and the phrases that name the player another way. Nothing of the game: the
 * models, poses and messages are luigi_pc.c's. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/font_ext.h" /* portTextCharLen */
#include "port/play_as_picks.h"
#include "port/play_as_text.h"
#include "port/tr.h"
#include "port/versus.h"

#ifndef PORT_GAME_TEXT_UTF8
int _ismbblead(unsigned c); /* (the disc's game: a lead byte of its own text, driver/msgdrv.h) */
#endif

/* the pick's row (Mario's for one not in the table) */
static const PortPick* pickOf(int chr) {
    const PortPick* c = portPick(chr);
    return c != NULL ? c : portPick(PORT_PLAY_AS_MARIO);
}

/* ------------------------------------------------------------------ text */

/* Mario's and the pick's names in each spelling, swapped both ways in one
 * pass (so a name put in is never swapped back): the name, the letter a
 * shout draws out ("MARIOOO!", "LUIGIII!"). Entries 2k and 2k + 1 are Mario
 * and the pick; the Japanese ones in Shift-JIS (the game's text) and in UTF-8
 * (the port's settings page). Mario and Peach trade places (so "Princess
 * Peach" is "Princess Mario": he is the one held captive), as do Mario and
 * Bowser. */
/* (the names themselves: the picks' table, play_as_picks.h; a character pack's per language) */
#define NAMES 6
#define JP_MARIO_SJIS "\x83\x7D\x83\x8A\x83\x49" /* マリオ */
#define JP_MARIO_UTF8 "\xE3\x83\x9E\xE3\x83\xAA\xE3\x82\xAA"
/* the Japanese words a name is part of, per encoding: before Mario
 * (ペーパーマリオ), after Mario (マリオブラザーズ, マリオストーリー, マリオシリーズ,
 * マリオネット), after Luigi (ルイージマンション), before Peach (スピーチ, a speech) */
static const char* const kJpPaper[2] = {"\x83\x79\x81\x5B\x83\x70\x81\x5B",
                                        "\xE3\x83\x9A\xE3\x83\xBC\xE3\x83\x91\xE3\x83\xBC"};
static const char* const kJpMarioNotAfter[2][4] = {
    {"\x83\x75\x83\x89", "\x83\x58\x83\x67", "\x83\x56\x83\x8A", "\x83\x6C\x83\x62"},
    {"\xE3\x83\x96\xE3\x83\xA9", "\xE3\x82\xB9\xE3\x83\x88", "\xE3\x82\xB7\xE3\x83\xAA", "\xE3\x83\x8D\xE3\x83\x83"},
};
static const char* const kJpMansion[2] = {"\x83\x7D\x83\x93\x83\x56\x83\x87\x83\x93",
                                          "\xE3\x83\x9E\xE3\x83\xB3\xE3\x82\xB7\xE3\x83\xA7\xE3\x83\xB3"};
static const char* const kJpSu[2] = {"\x83\x58", "\xE3\x82\xB9"};

/* one swap's settings: the pick, the text's encoding, its language (for the pronouns: LANG_* below) */
typedef struct {
    int chr;
    int enc; /* PORT_TEXT_GAME, _SJIS, _LATIN1, _UTF8 */
    int lang;
    const char* tag; /* the game's message's tag (its own words: kPhrases), or NULL */
} Swap;

/* the text is in Japanese: Shift-JIS (5: LANG_JA, below) */
static int sjisText(const Swap* w) {
    return w->enc == PORT_TEXT_SJIS || (w->enc == PORT_TEXT_GAME && w->lang == 5);
}

/* name n: 0 Mario, 1 the pick, 2 MARIO, 3 the pick's in capitals (the text's language, in its encoding: a
 * character pack's name may have accents), 4 and 5 the two in Japanese; NULL: none in this text */
static const char* nameOf(const Swap* w, int n) {
    const int utf8 = w->enc == PORT_TEXT_UTF8;
    if (n < 4) {
        const char* name;
        size_t i;
        if ((n & 1) == 0) { /* (Mario's: NAME_IS_MARIO, below) */
            return n == 0 ? "Mario" : "MARIO";
        }
        name = portPickName(w->chr, w->lang >= 0 && w->lang < 5 ? w->lang : 0, n == 3, utf8);
        for (i = 0; name != NULL && sjisText(w) && name[i] != '\0'; i++) {
            if ((unsigned char)name[i] >= 0x80) {
                return NULL; /* (an accented name has no place in Shift-JIS) */
            }
        }
        return name;
    }
    if (w->enc == PORT_TEXT_LATIN1) {
        return NULL; /* (no Japanese in Latin-1) */
    }
    return portPickName(n == 4 ? PORT_PLAY_AS_MARIO : w->chr, 5, 0, utf8);
}

/* the letter a shout draws out after name n (its last; 0: none) */
static char stretchOf(const Swap* w, int n) {
    const char* name = nameOf(w, n);
    const size_t len = name != NULL ? strlen(name) : 0;
    return len > 0 && (unsigned char)name[len - 1] < 0x80 ? name[len - 1] : 0;
}
#define NAME_IS_JP(n) ((n) >= 4)
#define NAME_IS_MARIO(n) (((n) & 1) == 0)

/* the bytes of the character at s (one, or a whole double-byte one) */
static size_t charLen(const Swap* w, const char* s) {
    const unsigned char c = (unsigned char)s[0];
    switch (w->enc) {
        case PORT_TEXT_GAME: /* by the game's own rule (its language) */
#ifdef PORT_GAME_TEXT_UTF8
            return portTextCharLen(s);
#else
            return _ismbblead(c) && s[1] != '\0' ? 2 : 1;
#endif
        case PORT_TEXT_SJIS:
            return ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && s[1] != '\0' ? 2 : 1;
        case PORT_TEXT_UTF8: {
            size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1, k;
            for (k = 1; k < n; k++) {
                if (s[k] == '\0') {
                    return k;
                }
            }
            return n;
        }
        default:
            return 1;
    }
}

/* a letter of a word in the Latin languages (ASCII, Latin-1's accented ones;
 * in UTF-8 an accented letter's first byte) */
static int isLetter(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c != 0xD7 && c != 0xF7);
}

static int startsWith(const char* s, const char* prefix) {
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

/* The name n starts at s + i as Mario's or the pick's name: not part of a
 * longer word or another game's or series' title ("Paper Mario", "Super Mario
 * Bros.", "MARIO SERIES THEME MUSIC", "Luigi's Mansion", マリオストーリー,
 * ルイージマンション). *end: past it and a shout's drawn-out letters, *stretch:
 * how many of those. prevWide: the character before is a double-byte one. */
static int nameAt(const Swap* w, const char* s, size_t i, int n, int prevWide, size_t* end, int* stretch) {
    const char* name = nameOf(w, n);
    const int u = w->enc == PORT_TEXT_UTF8;
    size_t len, k;
    const char* after;
    char stretchChr;

    if (name == NULL || nameOf(w, n ^ 1) == NULL || strncmp(s + i, name, len = strlen(name)) != 0) {
        return 0; /* (a name with nothing to swap it for, a pack's without one in this text, stays) */
    }
    k = i + len;
    *stretch = 0;
    if (NAME_IS_JP(n)) {
        size_t j;
        const size_t paper = strlen(kJpPaper[u]), su = strlen(kJpSu[u]);
        if (NAME_IS_MARIO(n)) {
            if (i >= paper && memcmp(s + i - paper, kJpPaper[u], paper) == 0) {
                return 0;
            }
            for (j = 0; j < 4; j++) {
                if (startsWith(s + k, kJpMarioNotAfter[u][j])) {
                    return 0;
                }
            }
        } else if (w->chr == PORT_PLAY_AS_LUIGI && startsWith(s + k, kJpMansion[u])) {
            return 0;
        } else if (w->chr == PORT_PLAY_AS_PEACH && i >= su && memcmp(s + i - su, kJpSu[u], su) == 0) {
            return 0; /* スピーチ, a speech */
        }
        *end = k;
        return 1;
    }
    if (i > 0 && !prevWide && isLetter((unsigned char)s[i - 1])) {
        return 0; /* the end of a longer word */
    }
    if (NAME_IS_MARIO(n) && i >= 6 && (s[i - 1] == ' ' || s[i - 1] == '\n') &&
        (strncmp(s + i - 6, "Paper", 5) == 0 || strncmp(s + i - 6, "PAPER", 5) == 0)) {
        return 0; /* the game's own title */
    }
    if (!NAME_IS_MARIO(n) && w->chr == PORT_PLAY_AS_PEACH &&
        ((i >= 7 && strncmp(s + i - 7, "Peachy", 6) == 0) || startsWith(s + i + 5, " Tart") ||
         startsWith(s + i + 5, "\nTart") || startsWith(s + i + 5, "-Torte"))) {
        return 0; /* the fruit: the Peachy Peach, the Peach Tart (Peach-Torte) */
    }
    stretchChr = stretchOf(w, n);
    while (stretchChr != '\0' && s[k] == stretchChr) {
        k++;
        (*stretch)++;
    }
    if (isLetter((unsigned char)s[k])) {
        /* "Marios", "Luigis" (German's genitive) are the name; "Mariole",
         * "Marioink" are other words */
        if (*stretch != 0 || (s[k] != 's' && s[k] != 'S') || isLetter((unsigned char)s[k + 1])) {
            return 0;
        }
    }
    if (*stretch == 0) {
        after = s + k;
        if (!NAME_IS_MARIO(n)) {
            if (w->chr != PORT_PLAY_AS_LUIGI) {
                after = ""; /* (no titles of their own in the text) */
            }
            /* Luigi's Mansion (Luigis Mansion, Luigi's|Mansion) */
            if (*after == '\'' && (after[1] == 's' || after[1] == 'S')) {
                after += 2;
            } else if (*after == 's' || *after == 'S') {
                after++;
            }
            if ((*after == ' ' || *after == '\n') && (startsWith(after + 1, "Mansion") || startsWith(after + 1, "MANSION"))) {
                return 0;
            }
        } else if (*after == ' ' || *after == '\n') {
            if (startsWith(after + 1, "Bro") || startsWith(after + 1, "BRO") || startsWith(after + 1, "SERIES")) {
                return 0; /* the Mario Bros., Super Mario Bros., the series */
            }
        }
    }
    *end = k;
    return 1;
}

static void put(char** o, const char* s, size_t len) {
    memcpy(*o, s, len);
    *o += len;
}

/* --- The pronouns: Mario's follow the pick where the text names him. Only Peach's differ from his
 * (Luigi and Bowser are "he" as he is). From a mention of Mario by name, not one that speaks to him
 * ("Mario, ...", "..., Mario!"), to the end of its sentence, and on into the next one when that
 * starts with one ("Mario's HP is low. His ..."), his are hers: "Mario's attack goes up by 2, but he
 * takes double damage" reads "Peach's attack ..., but she ...". The pick's own name (made Mario's)
 * ends it: whose pronoun is whose isn't clear then. Each language its own words, the text's language
 * (the game's, or the menus' for Paper Cut's own); a word that agrees with its noun, not its owner
 * (French son, Spanish su), stays. Peach's own (she, made Mario's) stay too. */
enum { LANG_EN, LANG_DE, LANG_FR, LANG_ES, LANG_IT, LANG_JA, LANG_OTHER };
/* when a word is his: always, before a noun (a space and a letter), not before one, before a German
 * noun (a space and a capital), not French's impersonal il (il y a, il faut) */
enum { PR_ANY, PR_NOUN, PR_NOT_NOUN, PR_CAP_NOUN, PR_PERSONAL };
typedef struct {
    const char* from; /* lower case; its Capitalized and UPPER forms too */
    const char* to;
    int when;
} Pronoun;
/* (longer words first; accented ones in Latin-1 and in UTF-8, each the same encoding as its text) */
static const Pronoun kPronounsEn[] = {
    {"himself", "herself", PR_ANY}, {"him", "her", PR_ANY}, {"his", "her", PR_NOUN},
    {"his", "hers", PR_NOT_NOUN},   {"he", "she", PR_ANY},  {NULL, NULL, 0},
};
static const Pronoun kPronounsDe[] = {
    {"seinen", "ihren", PR_ANY}, {"seinem", "ihrem", PR_ANY}, {"seiner", "ihrer", PR_ANY},
    {"seines", "ihres", PR_ANY}, {"seine", "ihre", PR_ANY},   {"sein", "ihr", PR_CAP_NOUN}, /* (not "sein", to be) */
    {"ihn", "sie", PR_ANY},      {"ihm", "ihr", PR_ANY},      {"er", "sie", PR_ANY},        {NULL, NULL, 0},
};
static const Pronoun kPronounsFr[] = {
    {"lui-m\xEAme", "elle-m\xEAme", PR_ANY}, {"lui-m\xC3\xAAme", "elle-m\xC3\xAAme", PR_ANY},
    {"il", "elle", PR_PERSONAL},             {NULL, NULL, 0},
};
static const Pronoun kPronounsEs[] = {
    {"\xE9l mismo", "ella misma", PR_ANY}, {"\xC3\xA9l mismo", "ella misma", PR_ANY},
    {"\xC9l mismo", "Ella misma", PR_ANY}, {"\xC3\x89l mismo", "Ella misma", PR_ANY},
    {"\xE9l", "ella", PR_ANY},             {"\xC3\xA9l", "ella", PR_ANY},
    {"\xC9l", "Ella", PR_ANY},             {"\xC3\x89l", "Ella", PR_ANY},
    {NULL, NULL, 0},
};
static const Pronoun kPronounsIt[] = {
    {"lui stesso", "lei stessa", PR_ANY}, {"se stesso", "se stessa", PR_ANY}, {"lui", "lei", PR_ANY}, {NULL, NULL, 0},
};
static const Pronoun* const kPronouns[LANG_OTHER] = {kPronounsEn, kPronounsDe, kPronounsFr,
                                                     kPronounsEs, kPronounsIt, NULL};
/* Japanese: the game's text has no kanji for "he" (its font has none: it writes カレ, and カノジョ for "she"), so
 * カレ (not カレー, curry, nor カレら, they) is カノジョ; [0] Shift-JIS, [1] UTF-8 */
static const char* const kJpHe[2] = {"\x83\x4A\x83\x8C", "\xE3\x82\xAB\xE3\x83\xAC"};
static const char* const kJpHeNot[2][2] = {{"\x81\x5B", "\x82\xE7"}, {"\xE3\x83\xBC", "\xE3\x82\x89"}};
static const char* const kJpShe[2] = {"\x83\x4A\x83\x6D\x83\x57\x83\x87", "\xE3\x82\xAB\xE3\x83\x8E\xE3\x82\xB8\xE3\x83\xA7"};
/* a sentence's end (。！？; the game's own text has no 。, its pages end them) and a name spoken to (、！ after
 * it). (UTF-8's 。 and 、, of the menus' Japanese, as bytes: patterns that are looked for, never drawn with the
 * game's font, which has neither) */
static const char kJpStopU8[] = {(char)0xE3, (char)0x80, (char)0x82, 0};
static const char kJpCommaU8[] = {(char)0xE3, (char)0x80, (char)0x81, 0};
static const char* const kJpEnds[2][3] = {{"\x81\x42", "\x81\x49", "\x81\x48"}, {kJpStopU8, "\xEF\xBC\x81", "\xEF\xBC\x9F"}};
static const char* const kJpCall[2][2] = {{"\x81\x41", "\x81\x49"}, {kJpCommaU8, "\xEF\xBC\x81"}};

static char caseOf(char c, int at, int form) {
    if (c >= 'a' && c <= 'z' && (form == 2 || (form == 1 && at == 0))) {
        return (char)(c - 'a' + 'A');
    }
    return c;
}

static int upperAt(const unsigned char* p) {
    return (p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 0xC0 && p[0] <= 0xDE && p[0] != 0xD7 && p[0] != 0xC3) ||
           (p[0] == 0xC3 && p[1] >= 0x80 && p[1] <= 0x9E && p[1] != 0x97); /* (Latin-1's, UTF-8's: Ä Ö Ü ...) */
}

/* one of the language's words for him at s + i (a word's start), put in o as hers: its length, or 0 */
static size_t pronounAt(const Swap* w, const char* s, size_t i, char** o) {
    const Pronoun* p;
    int form;
    if (w->lang < 0 || w->lang >= LANG_OTHER || kPronouns[w->lang] == NULL) {
        return 0;
    }
    for (p = kPronouns[w->lang]; p->from != NULL; p++) {
        const size_t len = strlen(p->from);
        for (form = 0; form < 3; form++) {
            const unsigned char* after = (const unsigned char*)s + i + len;
            size_t k;
            int noun;
            for (k = 0; k < len && s[i + k] == caseOf(p->from[k], (int)k, form); k++) {
            }
            if (k < len || isLetter(*after) || (w->enc == PORT_TEXT_UTF8 && *after >= 0x80 && *after < 0xC0)) {
                continue;
            }
            noun = after[0] == ' ' && isLetter(after[1]);
            if ((p->when == PR_NOUN && !noun) || (p->when == PR_NOT_NOUN && noun) ||
                (p->when == PR_CAP_NOUN && !(after[0] == ' ' && upperAt(after + 1))) ||
                (p->when == PR_PERSONAL && (startsWith((const char*)after, " y ") || startsWith((const char*)after, " faut") ||
                                            startsWith((const char*)after, " fallait") ||
                                            startsWith((const char*)after, " faudra")))) {
                continue;
            }
            for (k = 0; p->to[k] != '\0'; k++) {
                *(*o)++ = caseOf(p->to[k], (int)k, form);
            }
            return len;
        }
    }
    return 0;
}

/* --- The words around the name, and the phrases that name the player another way (docs/PLAY_AS.md, Text:
 * the rules). Tables in UTF-8, a Latin-1 text's made from them as it is read; Japanese also in Shift-JIS. A
 * space in a table's text is any one space or line break of the text's, and the text's own are kept. */
#define PK_L (1 << PORT_PLAY_AS_LUIGI)
#define PK_P (1 << PORT_PLAY_AS_PEACH)
#define PK_B (1 << PORT_PLAY_AS_BOWSER)
#define PK_PB (PK_P | PK_B)
#define PK_ALL (PK_L | PK_P | PK_B)

/* a man's word just before Mario's name (a title, "dear", "this") and Peach's for it; chain: only before a
 * word just made hers (Italian's il Signor Mario: la Signora Peach). Japanese has none before. */
typedef struct {
    int lang;
    const char* from;
    const char* to;
    int chain;
} Word;
/* a phrase for the picks (PK_*) in a language: anywhere (kPhrases: a nickname, a misremembered name, Luigi's
 * "big brother"; tag: only in that message, or those starting with it before a '*'), or just after Mario's
 * name, put in as Peach's (kAfter: "est devenu", "è arrivato"). key: a part of from in ASCII (or Japanese, in
 * each encoding) for the quick test that a text may have it ("": always) */
typedef struct {
    int picks;
    int lang;
    const char* tag;
    const char* from;
    const char* to;
    const char* fromSjis;
    const char* toSjis;
    const char* key;
    const char* keySjis;
} Phrase;
/* kBefore, kAfter and kPhrases: made from port/assets/play_as_text.txt by tools/port/playas_text_check.py tables */
#include "play_as_text_tables.inc"

/* a table's text in the text's encoding (buf: room for it) */
static const char* tableText(const Swap* w, const char* utf8, const char* sjis, char* buf, size_t size) {
    size_t n = 0;
    if (w->enc == PORT_TEXT_UTF8) {
        return utf8;
    }
    if (w->enc == PORT_TEXT_SJIS || (w->enc == PORT_TEXT_GAME && w->lang == LANG_JA)) {
        return sjis;
    }
    /* Latin-1: UTF-8's two-byte letters (U+0080..U+00FF) as one */
    for (; utf8 != NULL && *utf8 != '\0' && n + 1 < size; utf8++) {
        const unsigned char c = (unsigned char)*utf8;
        if ((c == 0xC2 || c == 0xC3) && utf8[1] != '\0') {
            buf[n++] = (char)(((c & 0x03) << 6) | ((unsigned char)utf8[1] & 0x3F));
            utf8++;
        } else {
            buf[n++] = (char)c;
        }
    }
    buf[n] = '\0';
    return utf8 != NULL ? buf : NULL;
}

/* the space or line break at s: its length (a space, a line break, the European disc's \r\n; Japanese's
 * full-width space in Shift-JIS or UTF-8), or 0 */
static size_t spaceAt(const char* s) {
    const unsigned char* u = (const unsigned char*)s;
    if (u[0] == ' ' || u[0] == '\n') {
        return 1;
    }
    if ((u[0] == '\r' && u[1] == '\n') || (u[0] == 0x81 && u[1] == 0x40)) {
        return 2;
    }
    return u[0] == 0xE3 && u[1] == 0x80 && u[2] == 0x80 ? 3 : 0;
}

/* from (in the text's encoding) at s + i, a space in it any one space or line break: its length, or 0. latin:
 * the text's word ends where from's does (a letter after it is another word) */
static size_t phraseAt(const char* s, size_t i, const char* from, int latin) {
    size_t k, j = i, n;
    if (from == NULL || from[0] == '\0') {
        return 0;
    }
    for (k = 0; from[k] != '\0'; k++) {
        if (from[k] != ' ') {
            if (s[j] != from[k]) {
                return 0;
            }
            j++;
        } else if ((n = spaceAt(s + j)) != 0 && (latin ? n < 3 && (unsigned char)s[j] != 0x81 : 1)) {
            j += n;
        } else {
            return 0;
        }
    }
    if (latin && isLetter((unsigned char)from[k - 1]) && isLetter((unsigned char)s[j])) {
        return 0;
    }
    return j - i;
}

/* to into o, each space of it the next space or line break of the text it stands for (src, srcLen) */
static void putPhrase(char** o, const char* to, const char* src, size_t srcLen) {
    size_t j = 0, n = 0;
    for (; *to != '\0'; to++) {
        if (*to != ' ') {
            *(*o)++ = *to;
            continue;
        }
        while (j < srcLen && (n = spaceAt(src + j)) == 0) {
            j++;
        }
        if (j < srcLen) {
            put(o, src + j, n);
            j += n;
        } else {
            *(*o)++ = ' ';
        }
    }
}

static int tagIs(const char* tag, const char* want) {
    const size_t n = strlen(want);
    if (tag == NULL) {
        return 0;
    }
    if (n > 0 && want[n - 1] == '*') {
        return strncmp(tag, want, n - 1) == 0;
    }
    return strcmp(tag, want) == 0;
}

/* a phrase of kPhrases for this swap at s + i (a word's start): put in o, its length, or 0; *named: it puts in
 * the pick's name (for Mario's: the pronouns after it are the pick's) */
static size_t phraseSwap(const Swap* w, const char* s, size_t i, char** o, int* named) {
    const int latin = w->lang != LANG_JA;
    size_t k;
    char from[160], to[160];
    for (k = 0; k < sizeof(kPhrases) / sizeof(kPhrases[0]); k++) {
        const Phrase* p = &kPhrases[k];
        const char* f;
        size_t len;
        if (!(p->picks & (1 << w->chr)) || (p->lang != w->lang) || (p->tag != NULL && !tagIs(w->tag, p->tag))) {
            continue;
        }
        if (latin ? ((unsigned char)p->from[0] < 0x80 && p->from[0] != s[i]) : (p->from[0] != s[i] && p->fromSjis[0] != s[i])) {
            continue; /* (the quick test: its first letter) */
        }
        f = tableText(w, p->from, p->fromSjis, from, sizeof(from));
        if ((len = phraseAt(s, i, f, latin)) != 0) {
            putPhrase(o, tableText(w, p->to, p->toSjis, to, sizeof(to)), s + i, len);
            {
                /* (the pick's name in this language too: Ombretta, Gumbrina, Goomélie) */
                const char* own = portPickName(w->chr, w->lang >= 0 && w->lang < 5 ? w->lang : 0, 0, 1);
                *named = strstr(p->from, "Mario") != NULL &&
                         (strstr(p->to, pickOf(w->chr)->name) != NULL || (own != NULL && strstr(p->to, own) != NULL));
            }
            return len;
        }
    }
    return 0;
}

/* Peach's name about to be put in for Mario's at o (after a space or a line break): the man's word before it
 * in out made hers (kBefore), and then a chain word before that one (il, del, mein, mon) */
static void beforePeach(const Swap* w, char* out, char** o) {
    char* end = *o; /* (just past the space after the word to look at) */
    int chained = 0;
    for (;;) {
        size_t k;
        char* at = NULL;
        size_t len = 0;
        const Word* b = NULL;
        char from[64], to[64], made[96];
        size_t sep;
        if (end <= out || (end[-1] != ' ' && end[-1] != '\n')) {
            return;
        }
        /* (its space: one, or the European disc's line break, two) */
        sep = end - out >= 2 && end[-1] == '\n' && end[-2] == '\r' ? 2 : 1;
        for (k = 0; k < sizeof(kBefore) / sizeof(kBefore[0]); k++) {
            const char* f;
            b = &kBefore[k];
            if (b->lang != w->lang || b->chain != chained) {
                continue;
            }
            f = tableText(w, b->from, NULL, from, sizeof(from));
            len = f != NULL ? strlen(f) : 0;
            if (len == 0 || (size_t)(end - sep - out) < len) {
                continue;
            }
            at = end - sep - len;
            if ((at > out && isLetter((unsigned char)at[-1])) || phraseAt(at, 0, f, 0) != len) {
                continue;
            }
            break;
        }
        if (k == sizeof(kBefore) / sizeof(kBefore[0])) {
            return;
        }
        {
            /* the word made hers in place, what follows it moved */
            char* m = made;
            const char* t = tableText(w, b->to, NULL, to, sizeof(to));
            size_t n;
            if (t == NULL || strlen(t) >= sizeof(made)) {
                return;
            }
            putPhrase(&m, t, at, len);
            n = (size_t)(m - made);
            memmove(at + n, at + len, (size_t)(*o - (at + len)));
            *o += (ptrdiff_t)n - (ptrdiff_t)len;
            memcpy(at, made, n);
        }
        end = at;
        chained = 1;
    }
}

/* after Peach's name, put in for Mario's: a man's words after it (kAfter) made hers, its length or 0 */
static size_t afterPeach(const Swap* w, const char* s, size_t i, char** o) {
    size_t k, t = i;
    char from[96], to[96];
    /* (past the game's commands just after the name and its line breaks: "Mario\n<wait 250>\nè un cattivo") */
    for (;;) {
        size_t u = t;
        while (s[u] == ' ' || s[u] == '\n' || s[u] == '\r') {
            u++;
        }
        if (w->enc == PORT_TEXT_UTF8 || s[u] != '<' || strchr(s + u, '>') == NULL) {
            break;
        }
        t = (size_t)(strchr(s + u, '>') - s) + 1;
    }
    for (k = 0; k < sizeof(kAfter) / sizeof(kAfter[0]); k++) {
        const Phrase* p = &kAfter[k];
        const char* f;
        const char* g;
        size_t len;
        int bare; /* (after a command, no space before the words: its own) */
        if (p->lang != w->lang) {
            continue;
        }
        f = tableText(w, p->from, p->fromSjis, from, sizeof(from));
        bare = t > i && f != NULL && f[0] == ' ' && s[t] != ' ' && s[t] != '\n' && s[t] != '\r';
        if ((len = phraseAt(s, t, bare ? f + 1 : f, w->lang != LANG_JA)) != 0) {
            g = tableText(w, p->to, p->toSjis, to, sizeof(to));
            put(o, s + i, t - i);
            putPhrase(o, bare && g[0] == ' ' ? g + 1 : g, s + t, len);
            return t - i + len;
        }
    }
    return 0;
}

/* the name at s + i .. end is spoken to, not of: "Mario, ...", "Mario!", "Thanks, Mario.", "Dear Mario," at its
 * clause's start (after a capital's word, a greeting's, punctuation other than ':'); not "If you see Mario, thank
 * him", "This is Mario, and he's...", "everyone: Mario, his friends" */
static int spokenTo(const char* s, size_t i, size_t end) {
    static const char* const kGreetings[] = {"dear", "dearest", "hey", "oh", "lieber", "liebster", "liebe", "cher",
                                             "querido", "caro", "carissimo", "hola", "ciao", "salut", "hallo"};
    size_t b = i, w;
    const char c = s[end];
    if (!(c == ',' || c == '!' || c == '?' || c == '.')) {
        return 0;
    }
    while (b > 0 && (s[b - 1] == ' ' || s[b - 1] == '\n')) {
        b--;
    }
    if (c == '.' && !(b > 0 && s[b - 1] == ',')) {
        return 0; /* (a sentence's end: only "..., Mario.") */
    }
    if (b == 0) {
        return 1;
    }
    if (s[b - 1] == ':') {
        return 0;
    }
    if (!isLetter((unsigned char)s[b - 1])) {
        return 1;
    }
    for (w = b; w > 0 && isLetter((unsigned char)s[w - 1]); w--) {
    }
    if (upperAt((const unsigned char*)s + w)) {
        return 1;
    }
    for (b = 0; b < sizeof(kGreetings) / sizeof(kGreetings[0]); b++) {
        const size_t n = strlen(kGreetings[b]);
        if (strncmp(s + w, kGreetings[b], n) == 0 && !isLetter((unsigned char)s[w + n])) {
            return 1;
        }
    }
    return 0;
}

/* s with Mario's and the pick's names swapped (and, for Peach, his pronouns hers where he is named);
 * out has room for twice s */
static void substitute(const Swap* w, const char* s, char* out) {
    char* o = out;
    size_t i = 0;
    int prevWide = 0;
    int n, st;
    size_t end;
    const int u = w->enc == PORT_TEXT_UTF8;
    const int jp = w->lang == LANG_JA && w->enc != PORT_TEXT_LATIN1;
    /* the pronouns: 0 not now; 1 in a sentence that names Mario; 2 at the next one's start */
    const int pronouns = pickOf(w->chr)->hers && w->lang >= 0 && w->lang < LANG_OTHER;
    int scope = 0;

    while (s[i] != '\0') {
        unsigned char c = (unsigned char)s[i];
        size_t cl;
        if (c == '<' && w->enc != PORT_TEXT_UTF8) { /* a command, <col ...>, <p>: as it is */
            if (startsWith(s + i, "<p>") || startsWith(s + i, "<k>")) {
                scope = scope != 0 ? 2 : 0; /* (a page turned, a key waited for: as a sentence's end) */
            }
            while (s[i] != '\0' && s[i] != '>') {
                *o++ = s[i++];
            }
            if (s[i] == '>') {
                *o++ = s[i++];
            }
            prevWide = 0;
            continue;
        }
        if (jp || i == 0 || prevWide || !isLetter((unsigned char)s[i - 1])) {
            int named = 0;
            const size_t len = phraseSwap(w, s, i, &o, &named); /* a nickname, a misremembered name (kPhrases) */
            if (len > 0) {
                if (pronouns && named) {
                    scope = 1;
                }
                i += len;
                if (named && pickOf(w->chr)->hers) {
                    i += afterPeach(w, s, i, &o); /* ("quell'Ombretta si è diretto": diretta) */
                }
                prevWide = 0;
                continue;
            }
        }
        for (n = 0; n < NAMES; n++) {
            if (nameAt(w, s, i, n, prevWide, &end, &st)) {
                const int other = n ^ 1;
                const char* to = nameOf(w, other);
                const int asPeach = pickOf(w->chr)->hers && NAME_IS_MARIO(n); /* (her grammar: Peach's, a pack's she) */
                if (asPeach && !NAME_IS_JP(n)) {
                    beforePeach(w, out, &o); /* "Mr." "Ms.", "il Signor" "la Signora" */
                }
                put(&o, to, strlen(to));
                for (; st > 0; st--) {
                    *o++ = stretchOf(w, other);
                }
                if (pronouns && !NAME_IS_MARIO(n)) {
                    scope = 0; /* (the pick's own name: whose pronoun is whose isn't clear) */
                } else if (pronouns && NAME_IS_JP(n)) {
                    scope = startsWith(s + end, kJpCall[u][0]) || startsWith(s + end, kJpCall[u][1]) ? 0 : 1;
                } else if (pronouns) {
                    scope = spokenTo(s, i, end) ? 0 : 1;
                }
                if (asPeach) {
                    end += afterPeach(w, s, end, &o); /* "est devenu" "est devenue" */
                }
                i = end;
                break;
            }
        }
        if (n < NAMES) {
            prevWide = NAME_IS_JP(n);
            continue;
        }
        if (scope != 0 && jp) {
            /* (not the end of a longer katakana word: a katakana or ー before it) */
            const int kanaBefore = u ? i >= 3 && (unsigned char)s[i - 3] == 0xE3 &&
                                           ((unsigned char)s[i - 2] == 0x83 || ((unsigned char)s[i - 2] == 0x82 &&
                                                                                 (unsigned char)s[i - 1] >= 0xA1))
                                     : i >= 2 && ((unsigned char)s[i - 2] == 0x83 ||
                                                  ((unsigned char)s[i - 2] == 0x81 && (unsigned char)s[i - 1] == 0x5B));
            if (!kanaBefore && startsWith(s + i, kJpHe[u]) && !startsWith(s + i + strlen(kJpHe[u]), kJpHeNot[u][0]) &&
                !startsWith(s + i + strlen(kJpHe[u]), kJpHeNot[u][1])) {
                put(&o, kJpShe[u], strlen(kJpShe[u]));
                i += strlen(kJpHe[u]);
                prevWide = 1;
                continue;
            }
            for (n = 0; n < 3; n++) {
                if (startsWith(s + i, kJpEnds[u][n])) {
                    scope = scope == 1 ? 2 : 0; /* (Japanese: on through the next sentence) */
                    break;
                }
            }
        } else if (scope != 0) {
            const unsigned char before = i > 0 ? (unsigned char)s[i - 1] : 0;
            /* (after a double-byte character, a word's start; in UTF-8 an accented letter's bytes are its word's) */
            const int wordStart =
                i == 0 || (prevWide && !u) || !(isLetter(before) || (u && before >= 0x80 && before < 0xC0));
            if (wordStart && isLetter(c)) {
                const size_t len = pronounAt(w, s, i, &o);
                if (len > 0) {
                    i += len;
                    scope = 1;
                    prevWide = 0;
                    continue;
                }
                if (scope == 2) {
                    scope = 0; /* (the next sentence doesn't start with one: he is someone else's now) */
                }
            }
            if (c == '.' || c == '!' || c == '?') {
                scope = 2;
            }
        }
        /* a double-byte character as a whole */
        cl = charLen(w, s + i);
        prevWide = cl > 1;
        put(&o, s + i, cl);
        i += cl;
    }
    *o = '\0';
}

int portPlayAsText(void) {
    const int chr = portPlayAsLook(); /* (a character pack's name, over its base) */
    /* a versus battle is the brothers' (Mario against Luigi, whoever is the
     * pick: battle_disp.c); Brothers mode turns the pick off (portPlayAs) */
    if (portVersusOn()) {
        return PORT_PLAY_AS_MARIO;
    }
    return chr;
}

const char* portPlayAsName(void) {
    return pickOf(portPlayAsText())->name;
}

int portPlayAsHasName(const char* text, int chr) {
    int n;
    if (text == NULL || chr <= PORT_PLAY_AS_MARIO || chr >= portPickCount()) {
        return 0;
    }
    if (strstr(text, "Mario") != NULL || strstr(text, "MARIO") != NULL || strstr(text, JP_MARIO_SJIS) != NULL ||
        strstr(text, JP_MARIO_UTF8) != NULL) {
        return 1;
    }
    /* the pick's, in every language and form it has */
    for (n = 0; n < 6 * 4; n++) {
        const char* name = portPickName(chr, n / 4, (n >> 1) & 1, n & 1);
        if (name != NULL && name[0] != '\0' && strstr(text, name) != NULL) {
            return 1;
        }
    }
    /* a phrase that names the player another way ("Mr. Mustache", "Captain 'Stache") */
    for (n = 0; n < (int)(sizeof(kPhrases) / sizeof(kPhrases[0])); n++) {
        const Phrase* p = &kPhrases[n];
        if ((p->picks & (1 << chr)) &&
            (p->key[0] == '\0' || strstr(text, p->key) != NULL || (p->keySjis != NULL && strstr(text, p->keySjis) != NULL))) {
            return 1;
        }
    }
    return 0;
}

void portPlayAsSwapTextTag(const char* text, char* out, int chr, int enc, int lang, const char* tag) {
    Swap w;
    w.chr = chr > PORT_PLAY_AS_MARIO && chr < portPickCount() ? chr : PORT_PLAY_AS_MARIO;
#ifdef PORT_GAME_TEXT_UTF8
    w.enc = enc == PORT_TEXT_GAME ? PORT_TEXT_UTF8 : enc; /* (that game's own text) */
#else
    w.enc = enc;
#endif
    w.lang = lang >= 0 && lang < LANG_OTHER ? lang : LANG_OTHER;
    w.tag = tag;
    substitute(&w, text, out);
}

void portPlayAsSwapTextIn(const char* text, char* out, int chr, int enc, int lang) {
    portPlayAsSwapTextTag(text, out, chr, enc, lang, NULL);
}

void portPlayAsSwapText(const char* text, char* out, int chr, int enc) {
    /* the game's messages: its language; Paper Cut's own: the menus' (core/include/port/tr.h: 0 English ..
       5 Japanese, the same order; a language pack's own, 6 and on, none) */
    portPlayAsSwapTextIn(text, out, chr, enc, enc == PORT_TEXT_GAME ? portPlayAsGameTextLang() : portTrLanguage());
}

/* a phrase of kPhrases is this message's own, for chr */
int portPlayAsTagHasPhrases(const char* tag, int chr) {
    size_t k;
    for (k = 0; tag != NULL && k < sizeof(kPhrases) / sizeof(kPhrases[0]); k++) {
        if ((kPhrases[k].picks & (1 << chr)) && kPhrases[k].tag != NULL && tagIs(tag, kPhrases[k].tag)) {
            return 1;
        }
    }
    return 0;
}

/* $TTYD_PLAY_AS_PRONOUN_TEST=1 (tr.cpp, once): Peach's pronouns in each language, checked ("[play-as] ...") */
void portPlayAsPronounTest(void) {
    static const struct {
        int lang;
        const char* in;
        const char* want;
    } kCases[] = {
        {LANG_EN, "Mario's attack goes up by 2, but he takes double damage.",
         "Peach's attack goes up by 2, but she takes double damage."},
        {LANG_EN, "Mario's HP is low. His defense drops, and the badge is his. He rests. Koops waves at him.",
         "Peach's HP is low. Her defense drops, and the badge is hers. She rests. Koops waves at him."},
        {LANG_EN, "Mario, he went that way! Thanks, Mario. He is gone.", "Peach, he went that way! Thanks, Peach. He is gone."},
        {LANG_EN, "Mario saw Peach and he waved. MARIO HIMSELF!", "Peach saw Mario and he waved. PEACH HERSELF!"},
        {LANG_EN, "The hero, the man: Mario took them himself, and then the theme...",
         "The hero, the man: Peach took them herself, and then the theme..."},
        {LANG_DE, "Mario greift an, aber er nimmt doppelten Schaden, und sein Hut f\xC3\xA4llt. Er kann es sein.",
         "Peach greift an, aber sie nimmt doppelten Schaden, und ihr Hut f\xC3\xA4llt. Sie kann es sein."},
        {LANG_DE, "Marios Angriff steigt, aber seine Abwehr sinkt, und es freut ihn. Es ist ihm egal.",
         "Peachs Angriff steigt, aber ihre Abwehr sinkt, und es freut sie. Es ist ihm egal."},
        {LANG_FR, "Mario attaque, mais il subit le double de d\xC3\xA9g\xC3\xA2ts. Il y a un risque.",
         "Peach attaque, mais elle subit le double de d\xC3\xA9g\xC3\xA2ts. Il y a un risque."},
        {LANG_ES, "Mario ataca, pero \xC3\xA9l recibe el doble de da\xC3\xB1o. \xC3\x89l mismo lo sabe.",
         "Peach ataca, pero ella recibe el doble de da\xC3\xB1o. Ella misma lo sabe."},
        {LANG_IT, "Mario attacca, ma lui subisce il doppio dei danni.", "Peach attacca, ma lei subisce il doppio dei danni."},
        /* (the words around the name, play_as_text.txt: a title before it, agreement after it, a nickname) */
        {LANG_EN, "Hello, Mr. Mario! If you see Mario, thank him. Hi, Mr. Mustache!",
         "Hello, Ms. Peach! If you see Peach, thank her. Hi, Miss Crown!"},
        {LANG_IT, "Lei non \xC3\xA8 il Signor Mario? Mario\n\xC3\xA8 arrivato.",
         "Lei non \xC3\xA8 la Signora Peach? Peach\n\xC3\xA8 arrivata."},
        {LANG_FR, "Cher M. Mario, Mario est devenu Superstar!", "Ch\xC3\xA8re Mme Peach, Peach est devenue Superstar!"},
        /* (マリオは　カレの　ボウシを　みた！: ピーチは　カノジョの ...) */
        {LANG_JA,
         "\xE3\x83\x9E\xE3\x83\xAA\xE3\x82\xAA\xE3\x81\xAF\xE3\x80\x80\xE3\x82\xAB\xE3\x83\xAC\xE3\x81\xAE\xE3\x80\x80"
         "\xE3\x83\x9C\xE3\x82\xA6\xE3\x82\xB7\xE3\x82\x92\xE3\x80\x80\xE3\x81\xBF\xE3\x81\x9F\xEF\xBC\x81",
         "\xE3\x83\x94\xE3\x83\xBC\xE3\x83\x81\xE3\x81\xAF\xE3\x80\x80\xE3\x82\xAB\xE3\x83\x8E\xE3\x82\xB8\xE3\x83\xA7"
         "\xE3\x81\xAE\xE3\x80\x80\xE3\x83\x9C\xE3\x82\xA6\xE3\x82\xB7\xE3\x82\x92\xE3\x80\x80\xE3\x81\xBF\xE3\x81\x9F"
         "\xEF\xBC\x81"},
    };
    static const char* const kLangName[LANG_OTHER] = {"en", "de", "fr", "es", "it", "ja"};
    char out[512];
    char luigi[512];
    size_t k;
    int bad = 0;
    for (k = 0; k < sizeof(kCases) / sizeof(kCases[0]); k++) {
        portPlayAsSwapTextIn(kCases[k].in, out, PORT_PLAY_AS_PEACH, PORT_TEXT_UTF8, kCases[k].lang);
        portPlayAsSwapTextIn(kCases[k].in, luigi, PORT_PLAY_AS_LUIGI, PORT_TEXT_UTF8, kCases[k].lang);
        if (strcmp(out, kCases[k].want) != 0) {
            bad++;
            printf("[play-as] pronouns %s %d: FAIL: %s\n", kLangName[kCases[k].lang], (int)k, out);
        } else {
            printf("[play-as] pronouns %s %d: ok\n", kLangName[kCases[k].lang], (int)k);
        }
        if (strstr(luigi, "she") != NULL || strstr(luigi, " sie ") != NULL || strstr(luigi, "elle") != NULL ||
            strstr(luigi, " lei ") != NULL) {
            bad++;
            printf("[play-as] pronouns %s %d: FAIL: Luigi's are hers: %s\n", kLangName[kCases[k].lang], (int)k, luigi);
        }
    }
    printf("[play-as] pronoun test done: %d problems\n", bad);
    fflush(stdout);
}

/* Paper Cut's own texts that keep Mario's name whoever the pick is, by their English (tr.cpp's playAs):
 * a choice that is a name itself (the Play as choice, a side, a sticker), Play as's and the voice
 * toggle's own help (and an achievement's "playing as Luigi"), the looks and colours named after the
 * brothers, versus (always the brothers: Mario's side against Luigi's), Brothers mode (Luigi with
 * Mario, and it turns Play as off), and the model files' names. */
int portPlayAsKeepsMario(const char* english) {
    static const char* const kWhole[] = {
        "Mario", "Luigi", "Peach", "Bowser", "Fire Mario", "Luigi green",
        /* the colour slots, each named after the one it dresses (cosmetics.cpp: all four's listed together) */
        "Mario's cap and shirt", "Mario's overalls", "Luigi's cap and shirt", "Luigi's overalls", "Peach's dress",
        "Peach's crown", "Peach's hair", "Peach's gloves", "Peach's earrings", "Peach's shoes", "Bowser's shell",
        "Bowser's hair", "Bowser's skin", "Bowser's horns and spikes", "Bowser's bracelets",
        "Mario's outline", "Luigi's outline", "Peach's outline", "Bowser's outline",
        /* versus's set-up lists (versus_setup_aurora.c) */
        "Mario's badges", "Mario's items", "Luigi's badges", "Luigi's items"};
    /* (each of versus's in words only versus uses: "Mario's side" alone was also the raid's and the dungeon
       master's, "Mario's badges" co-op's "your partner wears Mario's badges", and those are the pick's) */
    static const char* const kPart[] = {
        "Mario's place", "as his brother or his rivals",
        "Mario's side won", "Luigi's side", "Mario's player", "against Luigi", "against the computer's Luigi",
        "Mario on controller 1", "until Mario falls", "you're Mario's side", "you Mario's side", "Luigi joins Mario",
        "Luigi follows Mario", "walks Luigi", "Brothers mode's Luigi", "Mario is a_mario", "Play as", "playing as",
        "Luigi's higher jump", "While Luigi is picked",
        /* texts written for each pick already (the Wardrobe's tab and costume notes, wardrobe_aurora.c):
         * swapped again, Peach's would read "Mario, her partners" (the pick and Mario trade places) */
        "partners and the status bar look", "This outfit doesn't fit",
        /* the Restorations row's Vivian (#99): the partner as she was, not the player */
        "as in the Japanese release", "Vivian's lines",
        /* the feature's own name (the Party tab's page, the wheel's set, its setting): Luigi's, whoever is played;
           swapped, "Luigi & his partners" (Luigi played) read "Mario's partners" over Blooey and the rest */
        "Luigi's partners",
        /* (the challenge's name, from the Paper Mario 64 mods: port/luigi_challenge.h) */
        "Luigi's challenge",
        /* the Super Paper Mario sprites row's help (spm_playas.cpp): names the three picks themselves */
        "Luigi, Peach and Bowser are drawn from its sprites",
    };
    size_t k;
    if (english == NULL) {
        return 0;
    }
    for (k = 0; k < sizeof(kWhole) / sizeof(kWhole[0]); k++) {
        if (strcmp(english, kWhole[k]) == 0) {
            return 1;
        }
    }
    for (k = 0; k < sizeof(kPart) / sizeof(kPart[0]); k++) {
        if (strstr(english, kPart[k]) != NULL) {
            return 1;
        }
    }
    {
        /* a character pack's own name (the Character pack row's choice): it is a name itself, as the built-in
           picks' are; swapped, the pack picked read "Mario" in its own row (r55's char_packs run) */
        int c;
        for (c = 0; c < portPickCount(); c++) {
            const PortPick* p = portPick(c);
            if (p != NULL && p->pack >= 0 && p->name != NULL && strcmp(english, p->name) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

