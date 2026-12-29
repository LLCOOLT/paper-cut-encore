#pragma once
// What mods with code can read and change of the game, in numbers and texts only: no class of the game's reaches a mod.
// Items, flags, words and kinds of enemies go by the game's own names. Everything is for the main thread. A read without a
// game gives nothing or -1, a change is refused then.

#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace code_mods {
namespace game {

/** In the order of PCMOD_STAT_* (papercut_mod_api.h); those from STAT_LEVEL to STAT_MAX_BP can only be read. */
enum Stat {
    STAT_COINS,
    STAT_HP,
    STAT_MAX_HP,
    STAT_FP,
    STAT_MAX_FP,
    STAT_STAR_PIECES,
    STAT_SHINE_SPRITES,
    STAT_LEVEL,
    STAT_STAR_POINTS,
    STAT_SP,
    STAT_MAX_SP,
    STAT_BP,
    STAT_MAX_BP,
    STAT_COUNT,
};

/** A file is being played. */
bool IsReady();
int GetStat(int stat);
/** Keeps the value within what the game allows. */
bool SetStat(int stat, int value);
int GetRank();
int GetBootsLevel();
int GetHammerLevel();

struct Partner {
    bool hasJoined;
    int hp, maxHp, level;
};
/** The partner with Mario, 1 (Goombella) to 7 (Ms. Mowz); 0: none. */
int GetPartner();
bool GetPartnerStats(int id, Partner* partner);
bool SetPartnerHp(int id, int hp);

bool GetPosition(f32 place[3]);
bool SetPosition(const f32 place[3]);

/** The number of an item in the game's list, by its name such as "ITEM_USE_KINOKO"; -1: there is none. */
int FindItem(const char* name);
/** The opposite; null for a number that is none. */
const char* GetItemName(int item);
int CountItem(const char* name);
bool GiveItem(const char* name);
bool TakeItem(const char* name);
enum Bag { BAG_HELD, BAG_STORED, BAG_KEY_ITEMS, BAG_BADGES, BAG_EQUIPPED, BAG_COUNT };
std::vector<std::string> GetItems(Bag bag);

/** How far the story is: the place of its event in the game's list, and the event's name. */
int GetStory();
std::string GetStoryName();
bool SetStory(int number);
/** False: there is no such event, and the story stays where it is. */
bool SetStory(const char* name);
bool GetFlag(const char* name);
bool SetFlag(const char* name, bool isOn);
int GetWord(const char* name);
/** For flags, too: false for a new name that is too long or has other than letters, digits and "_", and when there are too many. */
bool SetWord(const char* name, int value);

/** The map Mario is on, such as "gor_01"; empty without a game. */
std::string GetMap();
std::string GetArea();

bool IsInBattle();
int GetTurn();
/** The units of the battle by their numbers. */
std::vector<int> GetUnits();
struct Unit {
    std::string kind;         // the game's name for it, such as "UNITKIND_PARTY_YOSHI"
    std::u16string shown;     // the name the player reads
    int side;                 // 0 Mario's, 1 the enemies', 2 the stage's
    int level, hp, maxHp, fp, maxFp;
    f32 place[3];
};
bool GetUnit(int id, Unit* unit);
/** The unit's side; -1: there is no such unit. */
int GetUnitSide(int id);
int GetMario();
int GetPartnerUnit();
bool SetUnitHp(int id, int hp);
bool SetUnitMaxHp(int id, int hp);
bool SetUnitFp(int id, int fp);

/** Gives a text of the game another wording until the program ends; null: the game's own again. False: too long, or too many already. */
bool SetMessage(const char* label, const char* text);

/** For everything of a mod's that is shown: without control characters, which are commands in the game's texts. */
std::u16string ToWide(const std::string& text);
std::string ToUtf8(const std::u16string& text);

}  // namespace game
}  // namespace code_mods
}  // namespace pce
