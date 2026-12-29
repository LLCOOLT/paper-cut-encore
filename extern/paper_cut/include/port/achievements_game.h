#ifndef PORT_ACHIEVEMENTS_GAME_H
#define PORT_ACHIEVEMENTS_GAME_H

/* What the achievements (core/src/common/achievements_pc.c, shared by both games) ask of the game that is played, and what
 * its side calls. The list, the counters and the page's functions: achievements.h and practice.h. */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* what a row is earned by (its number a, or b, in the list) */
typedef enum PortAchKind {
    K_STORY,   /* GSW 0 reached a */
    K_FLAG,    /* GSWF a set */
    K_STAR_PIECES,
    K_SHINES,
    K_RECIPES,
    K_BADGES,
    K_TATTLES,
    K_TROUBLES, /* of the 30 (a: the goal) */
    K_PARTNERS,
    K_LEVEL,
    K_COINS,
    K_COUNTER, /* a counter of the modes' (port/achievements.h) reached a */
    K_ROOMS,   /* rooms visited on the area maps (a: the goal, 0 all) */
    K_AREA,    /* every room of one area visited (key: the area) */
    K_GOLD,    /* every Tattle, badge and recipe (the Gold Medal, port/include/port/postgame_extra.h) */
    /* 0.5.0 */
    K_BITS,      /* a counter used as a set (portAchievementCounterBit): a of its bits */
    K_BIT,       /* the same: bit b set */
    K_STAT,      /* the lifetime stat b (port/stats.h) reached a */
    K_PARTY,     /* each of the six party games won */
    K_PIPES,     /* the underground's warp pipes opened */
    K_EMAILS,    /* a Mailbox SP letters read */
    K_STAR_POWER, /* the Star Power gauge's maximum (100 a gauge) */
    K_FULL_BAG,  /* the bag's 20 places filled */
    K_WORN,      /* a different badges worn (the "worn" counters' bits) */
    K_SHOP_PRIZE, /* a shop-points prize claimed */
    K_BROKE,     /* no coins after chapter 1 */
    K_PM64_DISHES, /* Paper Mario 64 dishes cooked (a; 0 all) */
    K_PM64_FOES,   /* Paper Mario 64 enemies met (a; 0 all) */
    K_PM64_SAVE,   /* a Paper Mario 64 save found on this device (port/pm64_save.h) */
    K_FLIP_SECRETS, /* flip-only secrets found on this file (a; the save's own flags: port/include/port/flip_secrets.h) */
} PortAchKind;

/* One past the last item number that may be a row's picture (the badges' last, the GameCube's numbers). */
#define PORT_ACH_ITEM_END 0x153

/* --- the game's side answers --- */
/* The game's data is there (its flags and pouch can be read). */
int portAchGameReady(void);
/* A file is played: in the field or a battle, not the opening or a mode begun at the title. guest: the record is a co-op
 * guest's, whose game has no file of its own. */
int portAchGamePlayed(int guest);
int portAchGameInField(void);
/* The opening of a new file, which nothing counts in yet (Paper Cut's: port/file_in_play.h). */
int portGameOpening(void);
int portAchGameInBattle(void);
/* The file loaded last, 0 the first (-1 none), and its player's name. */
int portAchGameSlot(void);
void portAchGameName(char* out, size_t size);
/* A co-op guest in the host's world: 1, the name its record goes by and the host's; and the host's world still in memory
 * after the session; and a guest's copy waiting to be kept in a file, by its record's name. */
int portAchGameGuest(char* key, size_t keySize, char* host, size_t hostSize);
int portAchGameGuestHeld(void);
int portAchGameCopyPending(char* key, size_t size);
/* A mode lends Mario a pouch, its maps or the story's words: only what modes count themselves is given meanwhile. */
int portAchGameLending(void);
/* How far a row of that kind is, with *goal its target (want, or all there are for want 0). Kinds counted by the shared
 * code (counters, stats, rooms, the story) don't come here. *goal 0: this game can't say. */
int portAchGameProgress(int kind, int want, int* goal);
/* 0: nothing in this game can earn the row of that name key, so it is neither listed nor counted in the total. */
int portAchGameHas(const char* slug);
/* What the game does, watched for the counters: as a file is loaded; each frame of play; every half a second of it; and
 * the next look starts afresh (what is reached already doesn't count as just reached). */
void portAchGameFileLoaded(void);
void portAchGameWatchFrame(void);
void portAchGameWatch(void);
void portAchGameWatchFresh(void);
/* An item's picture, as portAchievementIcon gives it (-1 none). */
int portAchGameIcon(int item);
/* A toast waits, or goes back to the queue: a battle ends (its Star Points fly over the top); a menu, a message or the
 * battle's own opening and menus are up; the room or battle isn't seen yet (a load, a fade). */
int portAchGameBattleEnding(void);
int portAchGameToastHeld(void);
int portAchGameSceneUp(void);
/* Tests only: the seconds of the game's own frames (under $TTYD_FAST), and a named picture taken now. */
double portAchGameFastSeconds(void);
void portAchGameShot(const char* name);

/* --- the shared code, for the game's side --- */
/* Counted now: achievements on, a file loaded, the practice tools not used since. */
int portAchievementsCounting(void);

#ifdef __cplusplus
}
#endif

#endif
