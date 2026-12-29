#ifndef PORT_WORLD_NOW_H
#define PORT_WORLD_NOW_H
/* Where the story is now, for the settings that go with a place or wait for play (the check-in, Try changes, Settings
 * for now). Each game answers from its own state (this one: port/src/aurora/world_now_aurora.c). */
#ifdef __cplusplus
extern "C" {
#endif

/* a file is being played: the field and its menus, no title, battle, file screen or change of scene */
int portWorldPlaying(void);
/* and it is a save file, not the opening storybook or what a mode at the title plays */
int portWorldFilePlayed(void);
/* the opening storybook plays, before any file */
int portWorldOpening(void);
/* what is on the screen: PORT_WORLD_FIELD (no scene, menu or talk over it), _BATTLE or _FILES (the file screen) */
#define PORT_WORLD_FIELD 0
#define PORT_WORLD_BATTLE 1
#define PORT_WORLD_FILES 2
int portWorldAt(int place);
/* the field, and the player has Mario's controls */
int portWorldFree(void);
/* a menu of the game or the settings page is over it */
int portWorldMenuUp(void);
/* the room's short name ("gor_01"), "" when there is none */
const char* portWorldRoom(void);
/* who is played: 0 Mario, 1 Peach, 2 Bowser, -1 none yet */
int portWorldHero(void);
/* the room is a boss's of the story, not beaten on this file yet (the prologue's Lord Crump and Macho Grubba aren't
 * counted) */
int portWorldBossNear(void);

#ifdef __cplusplus
}
#endif

#endif
