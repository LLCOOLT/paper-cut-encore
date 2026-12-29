#pragma once
// The GameCube game's numbers for this game's names, for the files of this folder that begin with "field_": Paper Cut's
// own code counts items, flags, words and the story's steps, this game names them. The import of GameCube saves and the
// shared list of the story's events know which is which.

#include <string>

namespace pce {
namespace field {

/** This game's name of an item, or null when it has none like it. */
const char* GetItemName(int number);
/** The number of the item called `name`, 0 when the GameCube game has none like it. */
int GetItemNumber(const char* name);
/** The same for a badge that a loadout keeps: Paper Cut's own badges, the badge maker's, Paper Mario 64's and the folded ones as well. */
const char* GetBadgeName(int number);
int GetBadgeNumber(const std::string& badge);
/** The same for whatever the item editor shows: the linked games' badges, dishes and Things as well. */
const char* GetEditedItemName(int number);
int GetEditedItemNumber(const std::string& item);
/** Whether that number is one of the linked games', and whether its game is there and its setting on. */
bool IsLinkedItem(int number);
bool IsLinkedItemOn(int number);
/** This game's name of a saved flag (GSWF) or word (GSW), or null. */
const char* GetFlagName(int number);
const char* GetWordName(int number);

/** Whether the flag `name` is set in the file in play. */
bool IsSet(const std::string& name);
/** Whether the flag with this number is set; false too when this game has no such flag. */
bool IsSet(int number);

/** The number of an enemy ("UNITKIND_ENEMY_.."), 0 when the GameCube game has none like it. */
int GetEnemyNumber(const std::string& kind);

/** The story's step (GSW 0) of the file in play, -1 when none is played. A step only this game has is the one before it. */
int GetStory();
/** Whether the story has reached the step; false when no file is played. */
bool HasReached(int step);
/** Puts the story at the step, or the last one before it that this game has. */
void SetStory(int step);

/** One text of the game's own in UTF-8, without its commands; "" when there is none. */
std::string GetGameText(const char* label);
/** Copies `text` into `out`, cut between two letters where it is too long. The length that is there now. */
int Copy(const std::string& text, char* out, int size);

}  // namespace field
}  // namespace pce
