#ifndef PORT_PLAY_AS_TEXT_H
#define PORT_PLAY_AS_TEXT_H

/* Play as, the picks' numbers and what the text calls them (core/src/common/play_as_text_pc.c). The rest of it, which
 * needs the game's models and poses, is core/include/port/luigi.h, which includes this. */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_PLAY_AS_MARIO 0
#define PORT_PLAY_AS_LUIGI 1
#define PORT_PLAY_AS_PEACH 2
#define PORT_PLAY_AS_BOWSER 3
#define PORT_PLAY_AS_COUNT 4

/* the built-in pick the game plays as now; Mario (none) while Brothers mode is on: Mario and Luigi as themselves (each
 * game's own) */
int portPlayAs(void);

/* The pick the text names (docs/PLAY_AS.md): the pick, but Mario in a
 * versus battle (always the brothers, Mario against Luigi) and while
 * Brothers mode is on (portPlayAs: no pick then, both brothers as themselves). */
int portPlayAsText(void);
/* its name in English ("Mario", "Luigi", "Peach", "Bowser"), for portTr */
const char* portPlayAsName(void);
/* text's encodings for portPlayAsSwapText: the game's (as msgSearch's, by
 * the game's language), Shift-JIS (the JP release's font), Latin-1 (the US
 * and EU releases' font), UTF-8 (the settings page) */
#define PORT_TEXT_GAME 0
#define PORT_TEXT_SJIS 1
#define PORT_TEXT_LATIN1 2
#define PORT_TEXT_UTF8 3
/* text may name Mario or the pick chr (the quick test before a swap) */
int portPlayAsHasName(const char* text, int chr);
/* text with Mario's and chr's names swapped both ways, by the game text's
 * rules (portLuigiText), into out (room for twice text and its end) */
void portPlayAsSwapText(const char* text, char* out, int chr, int enc);
/* the game's text language as tr.h numbers them (0 English .. 5 Japanese; 6 another: a translation of the
 * player's own), for a name put into the game's own text (a partner's character pack's name in the menus) */
int portPlayAsGameTextLang(void);
/* the same in a language of tr.h's (0 English .. 5 Japanese; another: names only): where text names
 * Mario, his pronouns follow the pick (Peach's are hers; docs/PLAY_AS.md). portPlayAsSwapText takes the
 * game's language for its messages, the menus' for Paper Cut's own. */
void portPlayAsSwapTextIn(const char* text, char* out, int chr, int enc, int lang);
/* the same for the game's message tag (its own phrases), or NULL */
void portPlayAsSwapTextTag(const char* text, char* out, int chr, int enc, int lang, const char* tag);
/* a phrase of the text's (play_as_text_pc.c's kPhrases) is the message tag's own, for chr */
int portPlayAsTagHasPhrases(const char* tag, int chr);
/* $TTYD_PLAY_AS_PRONOUN_TEST=1: the pronouns checked in each language, logged ("[play-as] pronoun ...") */
void portPlayAsPronounTest(void);
/* Paper Cut's own text (by its English) keeps Mario's name whoever the pick is (tr.cpp) */
int portPlayAsKeepsMario(const char* english);

#ifdef __cplusplus
}
#endif

#endif
