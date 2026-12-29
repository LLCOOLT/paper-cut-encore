#ifndef PORT_QUIZ_SHOW_GAME_H
#define PORT_QUIZ_SHOW_GAME_H

/* What Thwomp's Quiz Show (core/include/port/party.h, core/src/aurora/quiz_show_screen_aurora.c) asks of the game it
 * runs in: the data its questions are made of, the sounds and music, the field under it. The GameCube game's answers:
 * port/src/aurora/quiz_show_aurora.c. Items, enemies and partners are numbers of the game's own; the enemies' are
 * port/party.h's (portPartyEnemyListed and the like). Every text stays valid until the same one is asked for again.
 * The shared side also draws with port/party.h's windows and text and reads portPartyPressed. */

#ifdef __cplusplus
extern "C" {
#endif

/* the shared side: draws the show; the game calls it once per picture after portQuizGameQueue asked for it. Its frame
   (portQuizShowFrame) runs 60 times a second */
void portQuizShowDraw(void);
void portQuizGameQueue(void);

/* a file is played (field or battle); in a battle now; the field is calm enough for the show to come up */
int portQuizGamePlayed(void);
int portQuizGameInBattle(void);
int portQuizGameReady(void);
/* on 1: the field stands still under the show and its status bar goes; on 0: it goes on */
void portQuizGameHold(int on);

/* an item or a badge. icon: its picture's number, 0 or less none; hp, fp what it restores; bp what the badge takes;
   sell what a shop gives for it, 0 when shops don't agree or don't take it; shopLeast and shopMost what the item shops
   ask for it, 0 when none has it; name and description NULL when it has none */
typedef struct PortQuizItem {
    int icon, hp, fp, bp, sell, shopLeast, shopMost;
    const char* name;
    const char* description;
} PortQuizItem;
/* fills out (zeros for a number that is no item); 1 when the show may ask about it */
int portQuizGameItem(int id, PortQuizItem* out);
/* the numbers the show draws from: count of them from first on; badge 1 the badges, 0 the items */
void portQuizGameItems(int badge, int* first, int* count);

/* Goombella's Tattle of an enemy, NULL without one: "<p>" or "<k>" between its pages */
const char* portQuizGameTattle(int unit);
/* the Tattle Log's place of an enemy, by a name that stays (NULL: none, or it lives all over), and its words */
const char* portQuizGamePlaceTag(int unit);
const char* portQuizGamePlaceName(const char* tag);

/* the areas' music: the place by portQuizGamePlaceTag's name, and the chapter the story gets there in */
typedef struct PortQuizTune {
    const char* music;
    const char* place;
    int chapter;
} PortQuizTune;
int portQuizGameTunes(void);
const PortQuizTune* portQuizGameTune(int i);

/* the Crystal Stars in the order Mario finds them (items), i 0-6; the first six partners in the order they join
   (portUiPartnerIcon's numbers), i 0-5; a partner's name; whether they have joined on this file; the chapters it has
   finished */
int portQuizGameStar(int i);
int portQuizGamePal(int i);
const char* portQuizGamePalName(int pal);
int portQuizGamePalJoined(int pal);
int portQuizGameChapters(void);

/* the sounds; the music: from was, what plays now, to want. A tune is PORT_QUIZ_MUSIC_TUNE + its number; none: the
   room's own goes on where it was held */
#define PORT_QUIZ_SOUND_START 0 /* a question */
#define PORT_QUIZ_SOUND_ROUND 1
#define PORT_QUIZ_SOUND_RIGHT 2
#define PORT_QUIZ_SOUND_GREAT 3
#define PORT_QUIZ_SOUND_WRONG 4
void portQuizGameSound(int sound);
#define PORT_QUIZ_MUSIC_NONE 0
#define PORT_QUIZ_MUSIC_SHOW 1
#define PORT_QUIZ_MUSIC_QUESTION 2
#define PORT_QUIZ_MUSIC_TUNE 3
void portQuizGameMusic(int want, int was);

/* the Thwomp says something, with a stomp or not; and how far up a round's card ends (2D units), so that he is
   seen under it: 0 in a game where he doesn't stand on the field */
void portQuizGameHost(int stomp);
float portQuizGameHostRoom(void);

/* one of the game's icons, its middle at (x, y); black: its shape only. The music note, in the game's font */
void portQuizGameIcon(int icon, float x, float y, float scale, int black, float alpha);
const char* portQuizGameNote(void);

/* the pointer this frame: 0 not there, 1 a click or a tap, else it moved; a key's place, for the touch controls; the
   show is about to read the pads as a menu does */
int portQuizGamePoint(float* x, float* y);
void portQuizGameKeyZone(float x0, float y0, float x1, float y1);
void portQuizGameMenuPads(void);

/* the most right answers in Thwomp's Trial kept on this device: rights 0 or more, keeps them; -1 only asks. A game that
   keeps none answers 0 (the record is then the session's) */
int portQuizGameTrialBest(int rights);
/* the quiz of the day (portQuizShowStartDay) is over */
void portQuizGameDayDone(int rights);

#ifdef __cplusplus
}
#endif

#endif
