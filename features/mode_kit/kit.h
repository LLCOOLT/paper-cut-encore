#pragma once
// What the party, story and daily modes share: a list to choose from, texts with numbers, the names of the game's things,
// random numbers that are the same everywhere, the date, notices, a file for what the modes keep, and the way to other maps.
// The scripts reach it through the namespace "modes" (steps.cpp).

#include <functional>
#include <string>
#include <vector>

#include "math/vec3.h"
#include "types.h"

namespace pce {
namespace modes {

/** Random numbers of our own: the same text gives the same numbers on every computer, and the game's stay as they are. */
class Random {
public:
    explicit Random(const std::string& seed);
    u32 next();
    /** 0 to `count` - 1. */
    int below(int count);

private:
    u64 m_State;
};
/** Six letters and digits that nobody has had. */
std::string MakeSeed();

/** `text` with each "%s" replaced by the next of `values`. */
std::string Format(const std::string& text, const std::vector<std::string>& values);
/** The text of a label, of the features or of the game, without the game's control tags. */
std::string GetText(const std::string& label);
/** GetText and Format in one. */
std::string FormatLabel(const std::string& label, const std::vector<std::string>& values);
/** The text for a message window, with its marks and buttons ("<p>", "{A}"). The window breaks its lines and pages. */
std::u16string MakePages(const std::string& text);

/** Everything the game counts as an item: its id, and the name the player reads. */
struct Item {
    std::string id, name;
    int kind;  // wld::fld::item::ITEM_KIND_*
    int price, badgePoints, hp, fp;
};
/** The items and badges that have a name, in the game's order. */
const std::vector<Item>& GetItems();
/** The name of the item, or its id if there is no such item. */
std::string GetItemName(const std::string& id);
bool IsBadge(const Item& item);
bool IsUsable(const Item& item);

/** An enemy of the Tattle Log. */
struct Enemy {
    std::string kind;  // such as "KURIBOO"
    std::string name;
    int hp, attack, defense;
};
/** The enemies whose numbers the log shows. */
const std::vector<Enemy>& GetEnemies();
bool IsTattled(const std::string& kind);
/** The name and the log's words of any enemy, also of one whose numbers the log keeps to itself. */
std::string GetEnemyName(const std::string& kind);
std::string GetEnemyText(const std::string& kind);
/** The name of a unit that a battle's group calls `unit`; "": it has no place in the log, as parts of the stage. */
std::string GetUnitName(const char* unit);

/** How far the logs are filled. */
struct Count {
    int have, all;
};
Count CountTattles();
Count CountBadges();
Count CountRecipes();
/** The Troubles that are done. */
int CountTroubles();
/** The name of a partner, pouch::PARTY_*. */
std::string GetPartnerName(int partner);

/** The modes' own file, modes.txt in the save folder: numbers and short texts by name. It isn't part of the player's save. */
std::string GetSaved(const std::string& key);
int GetSavedNumber(const std::string& key);
void Save(const std::string& key, const std::string& value);
void SaveNumber(const std::string& key, int value);
/** Adds to several numbers, and writes the file only once. */
void AddNumbers(const std::vector<std::pair<std::string, int>>& numbers);

/** Days since 1970 and weeks from Monday to Sunday, by UTC, so that they change for everyone at the same moment. */
int GetDay();
int GetWeek();
/** "2026-01-31". */
std::string GetDate();
/** "1:02:03" or "2:03". */
std::string GetClock(int seconds);

/** Shows a line for a few seconds without stopping the game. */
void ShowNotice(const std::string& text);

bool IsInGame();
/** A mode is on: the pouch and the flags aren't the player's own for now. */
bool IsInMode();
/** Mario can walk. */
bool IsFree();
/** The player holds L and R for a moment: how a mode in which Mario walks is stopped. */
bool IsStopHeld();
/** Runs on every frame, also in a mode; `isFree`: Mario can walk. */
struct FrameFunction {
    explicit FrameFunction(void (*function)(bool isFree));
};

struct Battle {
    std::string id;                  // the game's name for it
    std::vector<std::string> kinds;  // the enemies it began with, such as "KURIBOO"
    int result;                      // wld::btl::BATTLERESULT_*
    int partner;                     // pouch::PARTY_*, 0 for none
    int turns;
};
/** Runs after each battle, also those of a mode. */
struct BattleFunction {
    explicit BattleFunction(void (*function)(const Battle& battle));
};
/** The last battle that ended. */
const Battle& GetLastBattle();

// ---------------------------------------------------------------------------------------------------------------------
// What a mode does, one step after another (steps.cpp). Each function below sets the next step and returns at once; what
// follows it goes into `next`. A mode that sets no further step is over. Its script only passes the steps on:
// see bingo/bingo.as.
// ---------------------------------------------------------------------------------------------------------------------

typedef std::function<void()> Next;

/** The mode `id` begins with `start`. */
struct Mode {
    Mode(const char* id, void (*start)());
};

/** Shows a text of any length. */
void Say(const std::string& text, Next next = nullptr);
/** Lets the player choose a row; -1: the last one, "Back", which the B Button takes too. The list can be long. */
void Ask(const std::string& text, const std::vector<std::string>& rows, std::function<void(int)> next,
         const std::string& backLabel = "MODE_KIT_BACK", int cursor = 0);
/** Only in a mode. A lost battle ends the mode after `next` and its messages. */
void Fight(const std::string& battle, std::function<void(bool isWon)> next);
/** Goes on when `isDone` says so. Mario can walk about until then if `canWalk`. */
void WaitFor(std::function<bool()> isDone, Next next, bool canWalk);
/** Gives the player's file coins, up to the most the game lets Mario have. */
void AddCoins(int count);

/**
 * Brings Mario to another map, by the entrance with this name or, for "", the map's first. After a mode he comes back by
 * himself. False: there is no such map or entrance.
 */
void GoTo(const std::string& map, const std::string& entrance, std::function<void(bool isThere)> next);

/** Calls a function of the feature's script, such as "gallery::show", and waits for it. */
void Call(const std::string& function, Next next);
/** Puts a character of the game beside Mario, by the game's name for him; TurnFigure, BowFigure and HideFigure go with it. */
void ShowFigure(const std::string& model, Next next);
void TurnFigure(Next next);
void BowFigure(Next next);
void HideFigure(Next next);
/** The curtain call's first and last moments: Mario greets under the ending's music; all these characters bow with him. */
void OpenShow(Next next);
void CloseShow(const std::vector<std::string>& models, Next next);
/** Leaves something for the scripts, which read it with modes::Get and modes::GetNumber, and write it with modes::Set. */
void SetScriptValue(const std::string& name, const std::string& value);
std::string GetScriptValue(const std::string& name);
/** Starts the function of a script beside the game, as "FOLDER/FILE.as", "FOLDER::NAME". False: one of it still runs. */
bool RunScript(const std::string& file, const std::string& function);

/**
 * Where a place of the GameCube version is in this game, and the other way round (room_offsets.cpp): its lengths are ten to
 * one of this game's, and most rooms were moved. Everything placed by the GameCube version's numbers goes through these.
 */
math::Vec3 ToRoom(const std::string& map, f32 x, f32 y, f32 z);
math::Vec3 FromRoom(const std::string& map, const math::Vec3& place);

/** Someone who stands on a map while Mario is on his adventure (people.cpp). */
struct Person {
    std::string name;   // his own, which no other character has
    std::string model;  // the game's name for the character, such as "キノピオ"
    std::string map;
    float x, y, z;  // as in the GameCube version (ToRoom)
    std::function<bool()> isWanted;
    Next talk;  // the first step when Mario talks to him
};
void AddPerson(const Person& person);
/** Where Mario stands, counted in the same way. False: he can't walk now. */
bool GetPlace(float* x, float* y, float* z);

/**
 * Runs once the mode has ended and Mario can walk: for what the player gets from it, as the file from before the mode is
 * put back.
 */
void AfterMode(std::function<void()> function);

/** Runs steps outside of a mode, once Mario can walk. */
void Talk(Next start);
bool IsTalking();

/** The console's keyboard. Nothing if the player left it. */
std::string AskText(const std::string& header, int maximum);

/** The story event that the game is at, such as "STG1_00", as its number in the GameCube version. */
int GetStory();
void SetStory(int number);
/** The number of the story event with this name, or -1. */
int FindStory(const std::string& name);

/** The player hasn't put the mode away (features/modes_shown). */
bool IsShown(const std::string& mode);

/** Counts something the features want to know (goals of the Playbill, for one). */
void ReportGoal(const std::string& mode, const std::string& goal);
struct GoalFunction {
    explicit GoalFunction(void (*function)(const std::string& mode, const std::string& goal));
};

}  // namespace modes
}  // namespace pce
