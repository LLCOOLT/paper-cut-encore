// The league of the Pianta Parlor. It reads the results from the game's own boards, which keep the best five of each game,
// so a result counts once it is good enough for its board. The switch is Paper Cut's setting "parlor_league".
#include <stdio.h>
#include <time.h>

#include <algorithm>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/manager.h"
#include "as/script.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "pages/pages.h"
#include "port/achievements.h"
#include "port/settings.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"

namespace pce {
namespace {

using features::Page;
using pages::Format;
using pages::GetText;
using pages::Number;

enum GameNumber { GAME_PLANE, GAME_PAPER, GAME_TUBE, GAME_BOAT, GAME_COUNT };
const s32 TIERS = 3;  // bronze, silver, gold
const s32 PAY[TIERS] = {10, 20, 40};
const s32 PAY_ALL = 100;
const s32 PAY_WEEK = 30;

struct Game {
    const char* card;  // the item that opens it
    bool isDistance;   // meters, more is better; else seconds, less is better
    s32 need[TIERS];
};
// The plane's are the results that the GameCube version's board begins with. The others are times, which that version
// didn't measure: they are estimates, and nobody has played for them yet.
const Game GAMES[GAME_COUNT] = {{"ITEM_KEY_MINIGAME1CARD", true, {270, 325, 375}},
                                {"ITEM_KEY_MINIGAME4CARD", false, {40, 32, 26}},
                                {"ITEM_KEY_MINIGAME3CARD", false, {60, 50, 42}},
                                {"ITEM_KEY_MINIGAME2CARD", false, {60, 50, 42}}};
const char WEEK_MET[] = "GSW_PCE_PARLOR_WEEK";  // ours, in the save: the last week whose target was met

bool IsOn() {
    const int* value = portSettingsFind("parlor_league");
    return value != nullptr && *value != 0;
}

std::string GetFlag(s32 game, s32 tier) { return "GSWF_PCE_PARLOR_" + std::to_string(game) + "_" + std::to_string(tier); }
bool HasMedal(s32 game, s32 tier) { return pouch::g_Switch->getGswf(GetFlag(game, tier).c_str()); }
s32 CountMedals() {
    s32 count = 0;
    for (s32 game = 0; game < GAME_COUNT; game++) {
        for (s32 tier = 0; tier < TIERS; tier++) {
            count += HasMedal(game, tier);
        }
    }
    return count;
}

bool IsGoodEnough(s32 game, s32 tier, f32 result) {
    const s32 need = GAMES[game].need[tier];
    // The boards have times in thousandths of a second.
    return result > 0.0f && (GAMES[game].isDistance ? result >= static_cast<f32>(need) : result <= static_cast<f32>(need) * 1000.0f);
}

/** The number of the week that begins on Monday with this day. */
s32 GetWeek(s32 year, s32 month, s32 day) {
    tm date = {};
    date.tm_year = year - 1900;
    date.tm_mon = month - 1;
    date.tm_mday = day;
    date.tm_hour = 12;
    // Noon, so that neither the time zone nor the summer time can make it another day. January 1st, 1970 was a Thursday.
    const time_t noon = mktime(&date);
    return noon <= 0 ? 0 : static_cast<s32>((noon / 86400 + 3) / 7);
}
s32 GetThisWeek() {
    const time_t now = time(nullptr);
    const tm* date = localtime(&now);
    return date != nullptr ? GetWeek(date->tm_year + 1900, date->tm_mon + 1, date->tm_mday) : 0;
}

struct Target {
    s32 game;
    s32 tier;
};
/** One of the games that are open, for silver or gold. */
Target GetTarget(s32 week) {
    std::vector<s32> open;
    for (s32 game = 0; game < GAME_COUNT; game++) {
        if (pouch::g_PouchData->checkItem(GAMES[game].card) != 0) {
            open.push_back(game);
        }
    }
    const s32 game = open.empty() ? week % GAME_COUNT : open[static_cast<size_t>(week * 7 + 3) % open.size()];
    return {game, 1 + week / GAME_COUNT % 2};
}

struct Result {
    f32 value;
    s32 week;
};
template <s32 Id>
void AddResults(const pouch::YuuRanking<Id>* board, std::vector<Result>* results) {
    for (s32 i = 0; i < pouch::YUU_RANKING_COUNT; i++) {
        s32 year = 0, month = 0, day = 0;
        if (board[i].record > 0.0f) {
            sscanf(board[i].date.c_str(), "%d/%d/%d", &year, &month, &day);
            results->push_back({board[i].record, year > 0 ? GetWeek(year, month, day) : 0});
        }
    }
}
std::vector<Result> GetResults(s32 game) {
    const auto& work = pouch::g_PouchData->yuugijouWork;
    std::vector<Result> results;
    switch (game) {
    case GAME_PLANE:
        AddResults(work.yuu00Ranking, &results);
        break;
    case GAME_PAPER:
        AddResults(work.yuu03Ranking, &results);
        break;
    case GAME_TUBE:
        AddResults(work.yuu02Ranking, &results);
        break;
    case GAME_BOAT:
        AddResults(work.yuu01Ranking, &results);
        break;
    }
    return results;
}

void Pay(s32 tokens, const std::u16string& text) {
    s32& own = pouch::g_PouchData->yuugijouWork.monte;
    own = std::min(own + tokens, pouch::COIN_MAX);
    pages::Notify(GetText("PARLOR_LEAGUE_TITLE"), text);
}

std::u16string GetGameName(s32 game) { return GetText("PARLOR_LEAGUE_GAME_" + std::to_string(game)); }
std::u16string GetTierName(s32 tier) { return GetText("PARLOR_LEAGUE_TIER_" + std::to_string(tier)); }
std::u16string GetNeed(s32 game, s32 tier) {
    return Format(GAMES[game].isDistance ? "PARLOR_LEAGUE_METERS" : "PARLOR_LEAGUE_SECONDS", {Number(GAMES[game].need[tier])});
}

void Update() {
    static s32 s_Wait = 0;
    if (!IsOn() || !features::IsInGame() || !features::IsFieldFree() || features::IsModeOn() || --s_Wait > 0) {
        return;
    }
    s_Wait = 60;
    const s32 week = GetThisWeek();
    const Target target = GetTarget(week);
    for (s32 game = 0; game < GAME_COUNT; game++) {
        for (const Result& result : GetResults(game)) {
            for (s32 tier = 0; tier < TIERS; tier++) {
                if (HasMedal(game, tier) || !IsGoodEnough(game, tier, result.value)) {
                    continue;
                }
                pouch::g_Switch->setGswf(GetFlag(game, tier).c_str(), true);
                portDiscoverUsed("parlor_league");
                portAchievementCounterBit("parlor_medals", game * TIERS + tier);
                Pay(PAY[tier], Format("PARLOR_LEAGUE_WON", {GetTierName(tier), GetGameName(game), Number(PAY[tier])}));
                if (CountMedals() == GAME_COUNT * TIERS) {
                    Pay(PAY_ALL, GetText("PARLOR_LEAGUE_WON_ALL"));
                }
            }
            if (game == target.game && result.week == week && IsGoodEnough(game, target.tier, result.value) && pouch::g_Switch->getGsw(WEEK_MET) != week) {
                pouch::g_Switch->setGsw(WEEK_MET, week);
                Pay(PAY_WEEK, GetText("PARLOR_LEAGUE_WON_WEEK"));
            }
        }
    }
}
features::EachFrame s_Frame(Update);

std::u16string GetBestMedal(s32 game) {
    for (s32 tier = TIERS - 1; tier >= 0; tier--) {
        if (HasMedal(game, tier)) {
            return GetTierName(tier);
        }
    }
    return GetText("PARLOR_LEAGUE_NONE");
}

void ShowCard() {
    Page page;
    if (!features::IsInGame() || !IsOn()) {
        page.text = [] { return GetText(features::IsInGame() ? "PARLOR_LEAGUE_OFF" : "PARLOR_LEAGUE_NO_FILE"); };
        page.rows = [] { return std::vector<Page::Row>(); };
        features::OpenPage(page);
        return;
    }
    page.text = [] {
        const s32 week = GetThisWeek();
        const Target target = GetTarget(week);
        return Format("PARLOR_LEAGUE_TEXT", {Number(CountMedals()), GetGameName(target.game), GetNeed(target.game, target.tier),
                                             GetText(pouch::g_Switch->getGsw(WEEK_MET) == week ? "PARLOR_LEAGUE_WEEK_MET" : "PARLOR_LEAGUE_WEEK_OPEN")});
    };
    page.rows = [] {
        std::vector<Page::Row> rows;
        for (s32 game = 0; game < GAME_COUNT; game++) {
            rows.push_back({Format("PARLOR_LEAGUE_ROW", {GetGameName(game), GetBestMedal(game)}), [game] {
                                Page about;
                                about.text = [game] {
                                    return Format("PARLOR_LEAGUE_ABOUT_GAME", {GetGameName(game), GetNeed(game, 0), GetNeed(game, 1), GetNeed(game, 2)});
                                };
                                about.rows = [] { return std::vector<Page::Row>(); };
                                features::OpenPage(about);
                            }});
        }
        return rows;
    };
    features::OpenPage(page);
}
features::OnButton s_Card("parlor_league.card", ShowCard);

/** Mario has read the Parlor's ranking board: the league's card follows, as he leaves it. */
features::EachFrame s_Board([] {
    static bool s_IsRead = false;
    if (!features::IsInGame() || pouch::g_PouchData->mapName != "gor_03") {
        s_IsRead = false;
        return;
    }
    if (as::g_Manager->findContext("ranking_cases").get() != nullptr) {
        s_IsRead = true;
    } else if (s_IsRead && features::IsFieldFree()) {
        s_IsRead = false;
        if (IsOn()) {
            ShowCard();
        }
    }
});

}  // namespace
}  // namespace pce
