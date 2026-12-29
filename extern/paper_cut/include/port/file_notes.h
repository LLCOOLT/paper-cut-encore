#ifndef PORT_FILE_NOTES_H
#define PORT_FILE_NOTES_H

/* What a save file keeps beside its save, for both games (core/src/common/file_notes_pc.c): the functions that ask it are in
 * gameplus.h (the badge loadouts), qol.h, troubles_more.h and chapter_goods.h; here is the record itself, for the game's
 * side of those features, and what it asks of the game. */
#include "port/gameplus.h"
#include "port/qol.h"

#ifdef __cplusplus
extern "C" {
#endif

/* a badge's numbers, the GameCube's item numbers: from the first to the one past the last */
#define PORT_NOTES_BADGE_MIN 0xF0
#define PORT_NOTES_BADGE_MAX 0x153

#define PORT_NOTES_BGM_WORDS ((0x106 + 31) / 32) /* the GameCube game's tracks: as many are always written */
#define PORT_NOTES_BGM_MOST 32 /* (room for 1024: the remake has more tracks) */
#define PORT_LOADOUT_MAX 64
#define PORT_NOTES_ART_WORDS 8 /* (our own room for 256 pictures; one past it counts as looked at) */

typedef struct PortLoadout {
    char name[PORT_LOADOUT_NAME];
    int count;
    short badges[PORT_LOADOUT_MAX];
} PortLoadout;

typedef struct PortFileNotes {
    int slot; /* the save slot loaded, -1 none */
    unsigned int heard[PORT_NOTES_BGM_MOST];
    PortLoadout loadouts[PORT_LOADOUT_COUNT];
    unsigned int seen[2]; /* the scenes seen on this file (portSceneSeen, qol_pc.c) */
    unsigned int inn[2];  /* the partner chats at inns heard on this file (portInnChatHeard, inn_chats_pc.c) */
    char fortunes[PORT_FORTUNE_COUNT][24]; /* Merluvlee's last readings, newest first (portFortuneRecord) */
    int stock; /* the shop stock last told of by the restock notice (portFileStock, qol_pc.c) */
    int tattles; /* Goombella's field Tattles heard on this file: their messages' hashes (portTattleHeard) */
    unsigned int tattle[PORT_TATTLE_MAX];
    int coopSet[3]; /* co-op players 2-4's badge sets: 1 + a loadout, 0 Mario's (portCoopBadgeSetOf) */
    int hadKnown; /* what it had when the chapters began to open its pictures and tracks (port/chapter_goods.h): */
    int hadPieces, hadSprites; /* its Star Pieces and Shine Sprites, and the chapters whose pictures were open (bits) */
    unsigned int hadChapters;
    unsigned int art[PORT_NOTES_ART_WORDS]; /* the Art page's pictures looked at (portArtSeen) */
    unsigned char troubleHint[31]; /* each Trouble's hint bought: its step, 0 none (portTroubleHintKept, troubles_more_pc.c) */
} PortFileNotes;

extern PortFileNotes gPortFileNotes;
/* The record of the file being played, read when it's another one's: 1, or 0 with no game. */
int portFileNotesLoad(void);
/* It has changed: written. */
void portFileNotesWrite(void);
/* A new game begins in the slot: its loadouts stay (they are the player's), the rest starts afresh. */
void portFileNotesNewGame(int slot);
/* The track was heard on the file being played. */
void portFileNotesTrackHeard(int id);

/* --- the game's side answers --- */
/* 1 while a game is played, its pouch and flags the file's: *slot its save slot (0 the first; -1 none, nothing is kept). */
int portFileNotesPlaying(int* slot);
/* The release's short name in the files' names ("us"). */
const char* portFileNotesRelease(void);
/* The record doesn't know yet what the file had before chapters opened pictures and tracks: noted now, if it's the player's
 * own file (hadKnown and the three after it). */
void portFileNotesHad(void);
/* Each game frame, first (portLoadoutFrame). */
void portFileNotesFrame(void);
/* The badges worn now, by number; their count. */
int portLoadoutWornNow(short* badges, int max);
/* Looks for these badges in the bag, a copy for each: how many are there, and *cost their BP. wear: worn now, and nothing
 * else (the BP were asked before). */
int portLoadoutFind(const short* badges, int count, int* cost, int wear);
int portLoadoutMaxBp(void);
/* 0 not in the field, 1 in it with a menu or a scene up, 2 free. */
int portLoadoutField(void);
/* What became of a loadout worn once the menu was closed. */
void portLoadoutSay(const char* text);

#ifdef __cplusplus
}
#endif

#endif
