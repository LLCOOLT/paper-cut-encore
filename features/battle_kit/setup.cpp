#include "setup.h"

#include <string.h>

#include <algorithm>
#include <random>

#include "encore/steady.h"
#include "framework/package.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace kit {

namespace btl = wld::btl;

int GetValue(const Setting& setting) {
    const int value = GetRecord(setting.record);
    return value >= 0 && value < static_cast<int>(setting.values.size()) ? value : 0;
}

void AskSettings(const Text& text, const std::vector<Action>& actions, const std::vector<const Setting*>& settings, const Action& leave,
                 size_t* cursor) {
    std::vector<Row> rows;
    for (const Action& action : actions) {
        rows.push_back({Say(action.label), [choose = action.choose, cursor, row = rows.size()] {
                            *cursor = row;
                            choose();
                        }});
    }
    for (const Setting* setting : settings) {
        const Text label = Say(setting->label, {Say(setting->values[GetValue(*setting)])});
        rows.push_back({label, [setting, cursor, row = rows.size()] {
                            *cursor = row;
                            std::vector<Row> values;
                            for (size_t i = 0; i < setting->values.size(); i++) {
                                const std::string& name = setting->values[i];
                                const std::string about = name + "_ABOUT";
                                const bool hasAbout = features::FindText(about.c_str()) != nullptr;
                                values.push_back({Say(name), [setting, i, about, hasAbout] {
                                                      SetRecord(setting->record, static_cast<int>(i));
                                                      if (hasAbout) {
                                                          Show(Say(about));
                                                      }
                                                  }});
                            }
                            // B takes the last row, so that has to be one that changes nothing.
                            values.push_back({Say("BATTLE_KIT_KEEP"), {}});
                            Ask(Say(setting->label, {Say(setting->values[GetValue(*setting)])}), values, static_cast<size_t>(GetValue(*setting)));
                        }});
    }
    rows.push_back({Say(leave.label), leave.choose});
    Ask(text, rows, *cursor);
}

const std::vector<std::string>& GetLoadouts() {
    static const std::vector<std::string> s_Loadouts = {"BATTLE_KIT_LOADOUT_OWN", "BATTLE_KIT_LOADOUT_MIDDLE", "BATTLE_KIT_LOADOUT_LATE"};
    return s_Loadouts;
}
const std::vector<std::string>& GetBadgeSets() {
    static const std::vector<std::string> s_Sets = {"BATTLE_KIT_BADGES_OWN", "BATTLE_KIT_BADGES_POWER", "BATTLE_KIT_BADGES_GUARD",
                                                    "BATTLE_KIT_BADGES_FLOWER", "BATTLE_KIT_BADGES_SHOW"};
    return s_Sets;
}

void Dress(int loadout, int badges) {
    static const std::vector<std::string> s_Sets[] = {
        {},
        {"ITEM_BADGE_POWER_PLUS", "ITEM_BADGE_GATSUN_JUMP", "ITEM_BADGE_GATSUN_NAGURI", "ITEM_BADGE_CHARGE", "ITEM_BADGE_PINCH_DE_GANBARU",
         "ITEM_BADGE_PINCH_DE_LUCKY"},
        {"ITEM_BADGE_BOUGYO_PLUS", "ITEM_BADGE_NICE_DE_BOUGYO", "ITEM_BADGE_HEART_FUERU", "ITEM_BADGE_ITUMO_GENKI", "ITEM_BADGE_PINCH_DE_MAMORU",
         "ITEM_BADGE_HAPPY_HEART"},
        {"ITEM_BADGE_FLOWER_FUERU", "ITEM_BADGE_FLOWER_SETUYAKU", "ITEM_BADGE_JISHIN_HAMMER", "ITEM_BADGE_TUGITUGI_JUMP",
         "ITEM_BADGE_HAPPY_FLOWER", "ITEM_BADGE_FIRE_NAGURI"},
        {"ITEM_BADGE_SUPER_APPEAL", "ITEM_BADGE_TIMING_OSHIEERU", "ITEM_BADGE_RENZOKU_JUMP", "ITEM_BADGE_COIN_MODORU", "ITEM_BADGE_TAMA_NI_LUCKY",
         "ITEM_BADGE_AC_EASY"},
    };
    int points = pouch::g_PouchData->maxBp;
    if (loadout > 0) {
        const Gear& gear = GetLoadout(loadout == 2);
        Wear(gear);
        points = gear.bp;
    }
    if (badges > 0 && badges < static_cast<int>(sizeof(s_Sets) / sizeof(s_Sets[0]))) {
        std::vector<std::string> worn;
        for (const std::string& badge : s_Sets[badges]) {
            const wld::fld::item::ItemData* data = wld::fld::item::GetData(badge.c_str());
            if (data != nullptr && data->needBp <= points) {
                points -= data->needBp;
                worn.push_back(badge);
            }
        }
        WearBadges(worn);
    }
    Rest(100);
}

const std::vector<Boss> BOSSES = {
    {"CRUMP", "gor_00_01_off_1", nullptr, "STG0_19", 3},
    {"BLOOPER", "tik_gesso", nullptr, "STG0_END", 4},
    {"GOLD_FUZZY", "hei_10_01_off_1", nullptr, "STG1_07", 3},
    {"HOOKTAIL", "gon_11_01_off_1", nullptr, "STG1_17", 5},
    {"SIRENS", "win_00_04_off_1", nullptr, "STG2_08", 5},
    {"MAGNUS", "mri_mb", nullptr, "STG2_23", 4},
    {"GRUBBA", "tou_boss", nullptr, "STG3_33_03", 5},
    {"DOOPLISS", "jin_04_ramper", nullptr, "STG4_16", 5},
    {"CORTEZ", "muj_cortez", nullptr, "STG5_34", 6},
    {"CRUMP_SHIP", "muj_kanbu", nullptr, "STG5_58", 4},
    {"SMORG", "rsh_06_01_off_1", nullptr, "STG6_49", 6},
    {"MAGNUS_2", "aji_mbmkII", nullptr, "STG7_25_00", 5},
    {"GLOOMTAIL", "las_bunbaba", nullptr, "STG8_05", 6},
    {"GRODUS", "las_28_batten_leader", nullptr, "STG8_16", 6},
    {"BOWSER", "las_28_koopa", nullptr, "STG8_16", 5},
    {"QUEEN", "las_29_black_peach_1", "las_29_black_peach_2", "STG8_END", 9},
    // Those off the story's way, for the refights: Prince Mush and Whacka are this game's own.
    {"RAWK_HAWK", "tou_champ", nullptr, "STG3_33_03", 4},
    {"BONETAIL", "jon_100_01_off_1", nullptr, "GSWF_JON_ZONBABA_DEAD", 10},
    {"WHACKA", "jon_100_02_off_1", nullptr, "GSWF_JON_KOBURON_KILLED", 12},
    {"PRINCE_MUSH", "tou_exhibition", nullptr, "GSWF_TOU_PRINCE_1ST_WIN", 8},
};
const Boss& GetShadowQueen() { return BOSSES[STORY_BOSSES - 1]; }
bool IsBossBeaten(size_t boss) {
    const char* const sign = BOSSES[boss].unlock;
    return strncmp(sign, "GSWF_", 5) == 0 ? pouch::g_Switch->getGswf(sign) : IsStoryAt(sign);
}
Text GetBossName(size_t boss) { return Say(std::string("BATTLE_KIT_BOSS_") + BOSSES[boss].id); }

const std::vector<Team> TEAMS = {
    {"CHAMPION", "tou_champ"}, {"1", "tou_rank_1"},   {"2", "tou_rank_2"},   {"3", "tou_rank_3"},   {"4", "tou_rank_4"},   {"5", "tou_rank_5"},
    {"6", "tou_rank_6"},       {"7", "tou_rank_7"},   {"8", "tou_rank_8"},   {"9", "tou_rank_9"},   {"10", "tou_rank_10"}, {"11", "tou_rank_11"},
    {"12", "tou_rank_12"},     {"13", "tou_rank_13"}, {"14", "tou_rank_14"}, {"15", "tou_rank_15"}, {"16", "tou_rank_16"}, {"17", "tou_rank_17"},
    {"18", "tou_rank_18"},     {"19", "tou_rank_19"}, {"WINGS", "tou_add_1"}, {"DESTRUCTORS", "tou_add_2"},
};
Text GetTeamName(size_t team) { return Say(std::string("BATTLE_KIT_TEAM_") + TEAMS[team].id); }

bool IsPitOpen() { return IsStoryAt("STG3_34"); }

Battle GetGoldenTalon() {
    Battle battle;
    battle.name = "tou";
    battle.stage = "tou_champ";
    battle.foes = {{"チャンピオン", 1, 300, 3}, {"バーストワンワン", 2, 150, 1}};
    battle.flags = btl::BATTLESET_FLAG_BOSS;
    return battle;
}

const std::vector<Condition> MINOR_CONDITIONS = {
    {btl::BATTLERULETYPE_ALL_GET_DAMAGE_COUNT, 3, "HURT"},
    {btl::BATTLERULETYPE_DONT_USE_JUMP, 1, "NO_JUMP"},
    {btl::BATTLERULETYPE_DONT_USE_HAMMER, 1, "NO_HAMMER"},
    {btl::BATTLERULETYPE_ALL_DONT_USE_FP, 1, "NO_FP"},
    {btl::BATTLERULETYPE_DONT_USE_SAC, 1, "NO_SPECIAL"},
    {btl::BATTLERULETYPE_ALL_DONT_USE_ITEM, 1, "NO_ITEM"},
    {btl::BATTLERULETYPE_ALL_DONT_CHANGE_PARTY, 1, "NO_CHANGE"},
    {btl::BATTLERULETYPE_WIN_AT_TURN, 5, "TURNS"},
    {btl::BATTLERULETYPE_USE_SAC, 1, "SPECIAL"},
    {btl::BATTLERULETYPE_ALL_APPEAL, 1, "APPEAL"},
};
const std::vector<Condition> MAJOR_CONDITIONS = {
    {btl::BATTLERULETYPE_ALL_GET_DAMAGE_COUNT, 5, "HURT"},
    {btl::BATTLERULETYPE_DONT_USE_JUMP, 1, "NO_JUMP"},
    {btl::BATTLERULETYPE_DONT_USE_HAMMER, 1, "NO_HAMMER"},
    {btl::BATTLERULETYPE_ALL_DONT_USE_FP, 1, "NO_FP"},
    {btl::BATTLERULETYPE_DONT_USE_SAC, 1, "NO_SPECIAL"},
    {btl::BATTLERULETYPE_ALL_DONT_USE_ITEM, 1, "NO_ITEM"},
    {btl::BATTLERULETYPE_ALL_DONT_CHANGE_PARTY, 1, "NO_CHANGE"},
    {btl::BATTLERULETYPE_WIN_AT_TURN, 5, "TURNS"},
    {btl::BATTLERULETYPE_USE_SAC, 1, "SPECIAL"},
    {btl::BATTLERULETYPE_ALL_DONT_GET_DAMAGE, 20, "DAMAGE"},
    {btl::BATTLERULETYPE_ALL_APPEAL, 3, "APPEALS"},
    {btl::BATTLERULETYPE_ALL_DONT_ATTACK_AT_TURN, 3, "WAIT"},
    {btl::BATTLERULETYPE_PARTY_DONT_ATTACK_AT_TURN, 255, "PARTNER_OFF"},
    {btl::BATTLERULETYPE_MARIO_DONT_ATTACK_AT_TURN, 255, "MARIO_OFF"},
};
Text GetConditionText(const Condition& condition) {
    return Say(std::string("BATTLE_KIT_RULE_") + condition.id, {Number(condition.count)});
}
void SetCondition(Battle* battle, const Condition& condition) {
    battle->rule = condition.rule;
    battle->ruleFrom = condition.count;
    battle->ruleTo = condition.count;
    battle->ruleText = GetConditionText(condition);
}

int GetMedals(const Result& result, int par) {
    return !result.isWon ? 0
                         : (result.rounds <= par ? MEDAL_PAR : 0) | (result.damageTaken == 0 ? MEDAL_UNTOUCHED : 0) |
                               (result.crowd >= 75 ? MEDAL_ENCORE : 0);
}
int CountMedals(int medals) { return (medals & 1) + (medals >> 1 & 1) + (medals >> 2 & 1); }
Text GetMedalNames(int medals) {
    static const char* const s_Names[] = {"BATTLE_KIT_MEDAL_PAR", "BATTLE_KIT_MEDAL_UNTOUCHED", "BATTLE_KIT_MEDAL_ENCORE"};
    std::vector<Text> names;
    for (int i = 0; i < 3; i++) {
        if (medals >> i & 1) {
            names.push_back(Say(s_Names[i]));
        }
    }
    return names.empty() ? Say("BATTLE_KIT_MEDAL_NONE") : Join(names);
}

int Draw(int count) {
    static std::mt19937 s_Random(std::random_device{}());
    return static_cast<int>(pce_GetSeed(s_Random()) % static_cast<unsigned>(std::max(1, count)));
}

}  // namespace kit
}  // namespace pce
