#pragma once
// What several battle modes let the player choose, and the opponents they have in common: settings that are kept,
// loadouts and sets of badges, the bosses of the story and the teams of the Glitz Pit.

#include "battle_kit.h"

namespace pce {
namespace kit {

/** A setting on a mode's first page. Its value is a record, so the next game starts with it. */
struct Setting {
    std::string record;
    std::string label;                // the text of its row, with %s for the value
    std::vector<std::string> values;  // the labels of the values; the first is the standard
};
int GetValue(const Setting& setting);

/** A row that does something else than change a setting. */
struct Action {
    std::string label;
    std::function<void()> choose;
};
/**
 * The first page of a mode: the actions, a row for each setting, and `leave` as the last row. It has to be asked again
 * after a setting was changed, as Mode::Next does by itself. `cursor` keeps the row.
 */
void AskSettings(const Text& text, const std::vector<Action>& actions, const std::vector<const Setting*>& settings, const Action& leave,
                 size_t* cursor);

// Functions, because settings are made before main and may come before a constant of another file.
/** As the player is, mid-game, late game. */
const std::vector<std::string>& GetLoadouts();
/** The player's own badges, and four sets, of which Mario wears as much as his points allow. */
const std::vector<std::string>& GetBadgeSets();
/** Dresses Mario by the numbers in these lists and fills up his points. The player's things are put back after the mode. */
void Dress(int loadout, int badges);

struct Boss {
    const char* id;          // in the names of records and texts ("BATTLE_KIT_BOSS_" and this)
    const char* battle;
    const char* secondHalf;  // the battle that follows when the first ended by itself, or null
    const char* unlock;      // the event of the story after which it is beaten, or the flag for it
    int par;                 // rounds
};
/** The bosses of the story in their order, and behind them those off its way. */
extern const std::vector<Boss> BOSSES;
const size_t STORY_BOSSES = 16;
const Boss& GetShadowQueen();
bool IsBossBeaten(size_t boss);
Text GetBossName(size_t boss);

/** The Glitz Pit's teams: 0 Rawk Hawk, 1 to 19 by rank, then two that come and go. */
struct Team {
    const char* id;  // in "BATTLE_KIT_TEAM_"
    const char* battle;
};
extern const std::vector<Team> TEAMS;
Text GetTeamName(size_t team);

/** Whether the Glitz Pit can be entered by the modes: after the story of its chapter. */
bool IsPitOpen();
/** The champion of old times: Rawk Hawk with more of everything, and two Chomps. */
Battle GetGoldenTalon();

/** A condition of the Glitz Pit. */
struct Condition {
    int rule;   // BATTLERULETYPE_*
    int count;  // the number in it: times, damage or turns; 1 for what must not be done at all
    const char* id;  // in "BATTLE_KIT_RULE_"
};
extern const std::vector<Condition> MINOR_CONDITIONS, MAJOR_CONDITIONS;
Text GetConditionText(const Condition& condition);
void SetCondition(Battle* battle, const Condition& condition);

/** What a battle won is worth: few rounds, no damage, a full house. A bit each. */
enum Medal { MEDAL_PAR = 1, MEDAL_UNTOUCHED = 2, MEDAL_ENCORE = 4 };
int GetMedals(const Result& result, int par);
int CountMedals(int medals);
/** Their names, or the text for none. */
Text GetMedalNames(int medals);

/** A number drawn by chance, from 0 to count - 1. */
int Draw(int count);

}  // namespace kit
}  // namespace pce
