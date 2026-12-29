#pragma once
#include <string>

#include "encore/open_world.h"
// What the parts of the open world share (world_open.cpp, world_open_rooms.cpp).

namespace pce {
namespace paper_cut {

/** The item that stands for a partner to be found (pouch::PARTY_...), null for those who are never an item. */
const char* GetPartnerItem(int partner);
/** The same by the number the seeds have for him, null for any other number. A thing for another world has the name of the place
 *  (an Archipelago location) it lies at, if one is given. */
const char* FindOpenItem(int number, long long place = -1);
/** Another area was loaded: the things for other worlds are those of its places now. */
void ForgetRemoteItems();
/** The client's words for the thing at a place: its name with whose it is, or a line about it; empty when it has none. */
std::string GetRemoteText(long long place, bool isAbout);
/** Mario took the thing for another world at that place. */
void TakeRemoteItem(long long place);
/** The partner joins in his own scene: his place has given what the seed left there. */
void NotePartnerPlace(int partner);
/** The item that is ten coins at once. */
const char TEN_COINS[] = "PCE_TEN_COINS";
/** Whether a script function of this name runs now, or called the one that does. */
bool IsInScript(const char* function);
/** The number of the Trouble whose reward a script has just looked up, 0 for none (world_gifts.cpp). */
int GetPaidTrouble();
/** The GameCube game's number of a story event of this game. */
int GetStoryStep(int event);
/** Puts those things into the game's table of items, which was just loaded. */
void AddPartnerItems();
/** A map is about to be loaded: a file that has just begun becomes an open world, when one is set. */
void PrepareNewFile();
/** The same moment: Punio walks with Mario in chapter 2's rooms exactly as long as its story has him do so. */
void PrepareGuide();
/** A room was entered: nothing of the last one's scenes counts any more. */
void RoomEntered();

// The rooms' own questions, by the script function that asks. The stories are the GameCube game's numbers.
/** Before any question about the story: a room of two chapters says which of them the function belongs to. */
void PrepareQuestion();
/** The story as the function is to see it. */
int GetRoomStory(int story);
/** An answer of its own to the question whether the story is before, at or past `step`: true, and the story to compare. */
bool AnswerRoom(int step, pce_StoryQuestion question, int* story);
/** Whether the room mustn't move the story to `step` yet. */
bool LeavesStory(int step);

}  // namespace paper_cut
}  // namespace pce
