#ifndef PORT_OPEN_WORLD_HOST_H
#define PORT_OPEN_WORLD_HOST_H

/* What the open world's rules (core/src/common/open_world_rules_pc.c) ask of the game they run in, beside the file's own
 * words (port/save_access.h). Paper Cut answers in port/src/common/open_world_pc.c. */

#ifdef __cplusplus
extern "C" {
#endif

/* the story as the file itself has it (GSW 0): in an open-world file Rogueport's */
int portOpenHostStory(void);
void portOpenHostStoryPut(int story);
/* the room Mario is in, and the way he came in by ("" for none) */
const char* portOpenHostMap(void);
const char* portOpenHostEntrance(void);
/* 1 while Peach or Bowser is played */
int portOpenHostOther(void);
/* the Crystal Stars had, a bit each (bit 0 the map's own) */
int portOpenHostStars(void);
void portOpenHostStarPower(int power);
/* a partner's place in the party, by its number; and one who comes out because nobody is */
int portOpenHostPartner(int partner);
void portOpenHostPartnerPut(int partner, int joined);
void portOpenHostPartnerOut(int partner);
/* Mario without his name looks like himself again */
void portOpenHostShadowOff(void);
/* a room was entered: a joining scene's lines are its own again */
void portOpenHostRoomEntered(void);
/* 1 in a room, no way out of it taken; and with Mario free to walk, no fight, no scene */
int portOpenHostInRoom(void);
int portOpenHostFree(void);
/* a thing falls beside Mario, and its flag is set as he takes it: 0 if there is no room for it. Does one of this name lie here? */
int portOpenHostDrop(const char* name, int item, int flag);
int portOpenHostLies(const char* name);
/* the Glitz Pit's egg stops following Mario */
void portOpenHostEggGone(void);
/* what the Atomic Boo's scene throws out in this file, 0 for a badge */
int portOpenHostBooItem(void);
/* an item's picture for a notice, -1 for none */
int portOpenHostIcon(int item);
/* a scripted run's start: an item, a Crystal Star in hand */
void portOpenHostGive(int item);
void portOpenHostStarGive(int star);

/* --- the rules, for the game's own half --- */

/* each frame of the field: the things a place never gave, and what a file is told once */
void portOpenFrameThings(void);
/* the two of them only the game can do, in their place among the others */
void portOpenStepFrame(void);
void portOpenWrongLockFrame(void);
/* the chapter whose story this room reads, changing nothing; a chapter's own story set */
int portOpenTrackPeek(void);
void portOpenTrackPut(int chapter, int value);
/* what the rooms' scripts ask (port/open_world.h's portEvtOpen...) */
void portOpenRoomChapter(int chapter);
int portOpenAskNamelessReady(void);
const char* portOpenStationSays(void); /* a message's name, NULL: aboard */
int portOpenPoshleyPipe(void);
int portOpenTripReady(int trip);
int portOpenStorageKeyEarly(void);
int portOpenRanksBook(int major);
int portOpenYoshiMissing(void);
int portOpenYellowBlockEarly(void);
int portOpenMoonAgain(void);
int portOpenStretchStar(int index);
int portOpenSteepleKeyKept(void);
/* the partner whose joining scene plays now, whoever the seed put there (0: none) */
void portOpenLectureParty(int partner);
/* the flag of the egg's place at the Glitz Pit, and the note that the train's first ride was passed by */
enum { PORT_OPEN_YOSHI_PLACE = 6079, PORT_OPEN_TRAIN_SKIPPED = 6578 };
/* for the tests: a chapter's last step in its own rooms, whether it was ever done, noting it as done, the goal's stars */
int portOpenChapterDoneStep(int chapter);
int portOpenChapterEverDone(int chapter);
void portOpenChapterNoteDone(int chapter);
int portOpenGoalStars(void);
/* off the train with nothing done: chapter 6 waits for its start again; the way a room's door leads was moved by the file */
void portOpenTrainRoom(void);
int portOpenWayMoved(const char* room, const char* map, const char* bero);

#ifdef __cplusplus
}
#endif

#endif
