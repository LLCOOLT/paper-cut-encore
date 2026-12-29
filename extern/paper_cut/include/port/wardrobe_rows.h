#ifndef PORT_WARDROBE_ROWS_H
#define PORT_WARDROBE_ROWS_H

/* The Start menu's Wardrobe as a list (core/src/aurora/wardrobe_rows_aurora.c, docs/COSTUMES.md): its rows, their
 * values and notes and what choosing does. The game's own half draws them and shows who each dresses, and answers for
 * its Yoshi and for the rows it has nothing behind. Texts: labels in English (for portTrGame), values and help in the
 * game's language and encoding. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_WARD_HEADING, PORT_WARD_SUBHEADING, PORT_WARD_LOOKS, PORT_WARD_SLOT, PORT_WARD_YOSHI, PORT_WARD_PICKER,
    PORT_WARD_THEME, PORT_WARD_COSTUME, PORT_WARD_SKIN, PORT_WARD_STICKER_KIND, PORT_WARD_STICKER, PORT_WARD_STICK,
    PORT_WARD_PEEL,
    PORT_WARD_PM64, /* Mario's Paper Mario 64 look (port/pm64_media.h), with a ROM linked */
    PORT_WARD_GOLD, /* Gold, the Journal's reward look (port/gold_look.h): locked until the Gold Medal */
    PORT_WARD_HAIRSTYLE, /* Peach's hairstyle, Original or Ponytail (port/peach_hair.h, issue #146) */
    /* the saved looks (port/wardrobe_looks.h): the one chosen (left and right wear the next at
       once), save the look worn as a new one, save over the chosen one, rename it, delete it */
    PORT_WARD_LOOK, PORT_WARD_LOOK_SAVE, PORT_WARD_LOOK_OVER, PORT_WARD_LOOK_RENAME, PORT_WARD_LOOK_DELETE
};
enum {
    PORT_WARD_SHOW_MARIO, PORT_WARD_SHOW_HUD, PORT_WARD_SHOW_PARTNER, PORT_WARD_SHOW_STICKER,
    PORT_WARD_SHOW_BROTHER /* player 2's Luigi, Brothers mode */,
    PORT_WARD_SHOW_PEACH /* Peach herself (her model in her interludes), when someone else is played */
};

typedef struct PortWardrobeRow {
    int kind;
    int slot; /* PORT_WARD_SLOT's (PORT_COSMETIC_*); PORT_WARD_LOOKS's: whose (PORT_PLAY_AS_*) */
    const char* label;
    const char* note;
    int show;  /* PORT_WARD_SHOW_*: who stands on the page while it is selected */
    int party; /* PORT_WARD_SHOW_PARTNER's: the partner (PartyId: 1 Goombella .. 7 Ms. Mowz) */
    int indent; /* a part under its partner's name */
} PortWardrobeRow;
#define PORT_WARDROBE_ROWS_MAX 128

/* the rows now; changed (may be NULL): who is played changed since the last call, so they are others */
const PortWardrobeRow* portWardrobeRows(int* count, int* changed);
int portWardrobeHeading(const PortWardrobeRow* r);
const char* portWardrobeRowNote(const PortWardrobeRow* r);
const char* portWardrobeRowValue(const PortWardrobeRow* r);
/* row i's text for the help box; refusal: what the last press said, in the note's place (NULL: nothing) */
void portWardrobeRowHelp(int i, const char* refusal, char* text, size_t size);
/* left (-1) or right (1, and A) on a row: 1 if something changed; said: why part of a saved look wasn't worn, or NULL */
int portWardrobeRowStep(const PortWardrobeRow* r, int dir, const char** said);
/* A on a row of the saved looks but the first: what to say (English), done 0 when it wasn't done */
const char* portWardrobeLookAct(int row, int* done);
void portWardrobeRowsOpened(void);
int portWardrobeLookChosen(void); /* the saved look chosen, -1 none */
/* playing together online: the other player (1-4) whose character row i dresses, or 0; that player's name */
int portWardrobeRowPlayer(int i);
const char* portWardrobePlayerName(int player);
const char* portWardrobePickName(int pick); /* PORT_PLAY_AS_*'s, English */
/* the seven Yoshis, by the number the game gives them; his can't change now (a replay) */
const char* portWardrobeYoshiColourName(int colour);
unsigned portWardrobeYoshiRgb(int colour);
int portWardrobeYoshiLocked(void);

/* --- the game's half */
/* whether the game has something behind row r (each is asked as the rows are made) */
int portWardrobeRowFits(const PortWardrobeRow* r);
int portWardrobeYoshiColour(void);
void portWardrobeYoshiStep(int dir);

#ifdef __cplusplus
}
#endif

#endif
