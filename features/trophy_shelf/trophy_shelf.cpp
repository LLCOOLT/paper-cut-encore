// The trophy shelf (the feature "trophy_shelf"; port/postgame.h): on a visit to Mario's house, what the player has earned
// stands on its furniture, each trophy one of the game's own items. Mario reads what one is for and when it was earned. The
// trophies and their words are Paper Cut's (port/src/aurora/trophy_shelf_aurora.c). Nothing is written, and the
// items can't be taken.
#include "trophy_shelf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sstream>
#include <string>
#include <vector>

#include "mode_kit/kit.h"
#include "paper_cut/world_numbers.h"
#include "port/glitz_career.h"
#include "port/labs.h"
#include "port/pit1000.h"
#include "port/playmodes.h"
#include "port/postgame.h"
#include "port/postgame_extra.h"
#include "port/practice.h"
#include "port/rogue_meta.h"
#include "port/tr.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace trophy_shelf {
namespace {

using namespace modes;

enum Record { NONE, TOWER, PIT_IN_COOP, PIT_1000, ROGUE, CAREER, ALL };

// The numbers of the GameCube game's items (paper_cut/world_numbers.h).
const int CHAMPS_BELT = 0x41, SKULL_GEM = 0x47, ULTRA_STONE = 0x58, UP_ARROW = 0x6c, GOLD_STAR = 0x74, STAR_PIECE = 0x7d, WHACKA_BUMP = 0xa5;

struct Trophy {
    const char* earned[4];  // the achievements that earn it, the best first: that one is shown
    Record record;          // what it also tells
    int item;               // when no achievement gives one
};
const Trophy TROPHIES[] = {
    {{"credits", "chapter8"}, NONE, 0},
    {{"pit_cleared", "pit_50"}, NONE, 0},
    {{"pit_whacka"}, NONE, 0},
    {{"bossrush_won"}, NONE, 0},
    {{"pm64_rush"}, NONE, 0},
    {{"refight_won"}, NONE, 0},
    {{"glitz_10"}, NONE, 0},
    {{"gc_hall", "gc_belt", "gc_major"}, CAREER, CHAMPS_BELT},
    {{"tower_top", "tower_20", "tower_10"}, TOWER, 0},
    {{"pitcoop_100", "pitcoop_25"}, PIT_IN_COOP, 0},
    {{"pit1000_won", "pit1000_100"}, PIT_1000, SKULL_GEM},
    {{"rogue_encore", "rogue_won"}, ROGUE, STAR_PIECE},
    {{"mq_done", "mq_chapter"}, NONE, 0},
    {{"hardcore_game", "hardcore_ch1"}, NONE, 0},
    {{"rando_everything", "rando_7", "rando_3", "rando_file"}, NONE, 0},
    {{"daily_7", "daily_done"}, NONE, 0},
    {{"party_all", "versus_won"}, NONE, 0},
    {{"raid_all", "raid_5", "raid_first"}, NONE, 0},
    {{"gold_medal"}, NONE, 0},
    {{}, ALL, GOLD_STAR},
};

struct Standing {
    const Trophy* trophy;
    int achievement;  // -1: only the record
    std::string item;
};
std::vector<Standing> s_Standing;

/** Tests: achievements that count as earned, "id,id"; what the player has really earned is left out then. */
const char* GetSeed() { return getenv("TTYD_TROPHY_SHELF_SEED"); }

/** The date, or null. */
const char* GetDateOf(int achievement) {
    if (achievement < 0) {
        return nullptr;
    }
    if (const char* const seed = GetSeed()) {
        const std::string ids = "," + std::string(seed) + ",";
        for (size_t at = 1; at < ids.size();) {
            const size_t end = ids.find(',', at);
            if (portAchievementFind(ids.substr(at, end - at).c_str()) == achievement) {
                return "2026-11-13";
            }
            at = end + 1;
        }
        return nullptr;
    }
    return portAchievementEarned(achievement);
}

int CountEarned(int* all) {
    int earned = 0;
    *all = 0;
    for (int i = 0; i < portAchievementCount(); i++) {
        if (portAchievementHidden(i) == 0) {
            ++*all;
            earned += GetDateOf(i) != nullptr ? 1 : 0;
        }
    }
    return earned;
}

/** `text` with its numbers and names. */
template <typename... Values>
std::string Fill(const char* text, Values... values) {
    char line[512];
    snprintf(line, sizeof(line), portPgTr(text), values...);
    return line;
}

std::string GetTime(unsigned long long ms) { return GetClock(static_cast<int>(ms / 1000)); }

/** The record's lines, "" while there is none. */
std::string TellRecord(Record record) {
    int number = 0;
    unsigned long long ms = 0;
    switch (record) {
        case ALL: {
            int all = 0;
            const int earned = CountEarned(&all);
            return earned > 0 ? Fill("Achievements: %d of %d earned on this file.", earned, all) : "";
        }
        case TOWER:
            portTowerBest(&number, &ms);
            return number <= 0 ? ""
                               : Fill("Paper Tower: the highest floor reached is %d.", number) +
                                     (ms > 0 ? "<p>" + Fill("Best time to the top: %s.", GetTime(ms).c_str()) : "");
        case PIT_IN_COOP:
            portPitCoopBest(&number, &ms);
            return number <= 0 ? ""
                               : Fill("Pit of 100 Trials in co-op: the deepest floor reached is %d.", number) +
                                     (ms > 0 ? "<p>" + Fill("Best time to the bottom: %s.", GetTime(ms).c_str()) : "");
        case PIT_1000: {
            PortPit1000Totals totals = {};
            if (portLabOn("pit1000")) {
                portPit1000HistoryTotals(&totals);
            }
            return totals.bestFloor <= 0 ? "" : Fill("Pit of 1000: the deepest floor reached is %d; runs played: %d.", totals.bestFloor, totals.runs);
        }
        case ROGUE:
            number = portLabOn("rogue") ? portRogueMedalsEarned() : 0;
            return number <= 0 ? "" : Fill("Roguelike mode: %d medals earned in all.", number);
        case CAREER: {
            PortGlitzCareerInfo career = {};
            if (portLabOn("glitz_career")) {
                portGlitzCareerInfo(&career);
            }
            return career.recordRank <= 0 ? ""
                                          : Fill("Glitz Pit career: the best place held is %d, with %d title defences and %d fans.",
                                                 static_cast<int>(career.recordRank), static_cast<int>(career.recordDefences), static_cast<int>(career.recordFans));
        }
        default:
            return "";
    }
}

std::string GetRecord(const Trophy& trophy) { return GetSeed() == nullptr || trophy.record == ALL ? TellRecord(trophy.record) : ""; }

/** What a trophy is for, in pages: its name with the day it was earned, how that is done, and the record. */
std::string GetTextOf(const Standing& standing) {
    std::string text;
    if (standing.achievement >= 0) {
        text = portPgTr(portAchievementName(standing.achievement));
        const char* const date = GetDateOf(standing.achievement);
        if (date != nullptr && date[0] != '\0') {
            char shown[32];
            portDateShown(date, shown, sizeof(shown));  // (in the order of the language)
            text += "\n" + Fill("Earned on %s.", shown);
        }
        text += "<p>" + std::string(portPgTr(portAchievementNote(standing.achievement)));
    }
    const std::string record = GetRecord(*standing.trophy);
    return text + (text.empty() || record.empty() ? "" : "<p>") + record;
}

}  // namespace

int Collect() {
    s_Standing.clear();
    if (!portLabOn("trophy_shelf")) {
        return 0;
    }
    for (const Trophy& trophy : TROPHIES) {
        int achievement = -1;
        for (const char* const id : trophy.earned) {
            const int i = id != nullptr ? portAchievementFind(id) : -1;
            // (Whacka's win is also in the player's file, for one who has the achievements off)
            if (i >= 0 && portAchievementHidden(i) == 0 &&
                (GetDateOf(i) != nullptr || (GetSeed() == nullptr && strcmp(id, "pit_whacka") == 0 && portPitWhackaBeaten() > 0))) {
                achievement = i;
                break;
            }
        }
        if (achievement < 0 && GetRecord(trophy).empty()) {
            continue;
        }
        int number = achievement >= 0 ? portAchievementItem(achievement) : 0;
        number = number > 0 ? number : trophy.item;
        if (number <= 0 && trophy.earned[0] != nullptr) {
            number = portAchievementItem(portAchievementFind(trophy.earned[0]));
        }
        number = number == UP_ARROW ? ULTRA_STONE : number;  // (as in Paper Cut: on a shelf the arrow looks like the menu's)
        // For Whacka it is the golden bump that this game gives for him.
        const char* const item = number == WHACKA_BUMP ? "ITEM_KEY_TANKOBU_GOLD" : paper_cut::FindItem(number);
        if (item == nullptr || wld::fld::item::GetData(item) == nullptr) {
            fprintf(stderr, "[trophy shelf] no item for number %d\n", number);
            continue;
        }
        s_Standing.push_back({&trophy, achievement, item});
        fprintf(stderr, "[trophy shelf] %s: %s\n", achievement >= 0 ? portAchievementName(achievement) : "a record", item);
    }
    SetScriptValue("shelf.count", std::to_string(s_Standing.size()));
    for (size_t i = 0; i < s_Standing.size(); i++) {
        SetScriptValue("shelf.item" + std::to_string(i), s_Standing[i].item);
    }
    SetScriptValue("shelf.read", "");
    return static_cast<int>(s_Standing.size());
}

bool IsAsked() { return !GetScriptValue("shelf.read").empty(); }

std::string TakeText() {
    std::istringstream numbers(GetScriptValue("shelf.read"));
    SetScriptValue("shelf.read", "");
    std::string text;
    for (size_t place = 0; numbers >> place;) {
        const std::string one = place < s_Standing.size() ? GetTextOf(s_Standing[place]) : "";
        text += (text.empty() || one.empty() ? "" : "<p>") + one;
    }
    return text;
}

}  // namespace trophy_shelf
}  // namespace pce
