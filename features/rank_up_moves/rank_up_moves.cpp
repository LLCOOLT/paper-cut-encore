// While Merlon's list of partners is open: what the partner under the cursor learns at the next rank.
// And Paper Cut's Legend rank, a fourth one past Ultra for Shine Sprites, with a new move (legend_moves.cpp). Once Bonetail is beaten and
// nobody is left for the game's own ranks, Merlon's scene gives it: the same list, question and light, with other words and another price.
// The game has just as many Shine Sprites as its own ranks cost (seven partners, two ranks, three each), so Bonetail's hoard holds the
// price of one: at her first fall and on each later trip to the Pit's last floor.

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <string>

#include "as/manager.h"
#include "battle_ui/battle_ui.h"
#include "encore/feature_events.h"
#include "encore/features.h"
#include "encore/legend_moves.h"
#include "encore/texts.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "msg/pm2.h"
#include "msg/tag.h"
#include "legend_moves.h"
#include "pages/pages.h"
#include "paper_cut/text_tags.h"
#include "port/achievements.h"
#include "port/discover.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "ui/hud/select_window.h"
#include "ui/hud/win_model.h"
#include "ui/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

const char* pce_GetPartyMove(s32 id, s32 rank);  // game/src/ui/hud/win_party.cpp
extern "C" const char* portTrGame(const char* text);

namespace {

using namespace pce;

const s32 HIGHEST_RANK = 2;
const s32 COST_SHINES = 6;   // Paper Cut's price, and as many are in the hoard
const s32 SCENE_SHINES = 3;  // what the scene takes for a rank

const char OFFER[] =
    "Ho ho! Your friends have grown so strong... I sense a power sleeping beyond Ultra rank: the power of Legend! "
    "For 6 Shine Sprites, I can awaken it in one of your partners.";
const char SHORT[] = "Alas, you need 6 Shine Sprites. Come back when you have them!";
const char BYE[] = "Very well. Come back whenever you wish!";
const char DONE[] = "It is done! Your partner has reached Legend rank. A new move awaits in battle!";
const char HELP[] = "Awaken this partner's Legend rank: more HP and a new move.";
const u16 ASKED = 0xffff;    // instead of a tag: rows to choose from
bool s_IsAwakened = false;  // somebody has just got it, and he says so

// The partners in the order of the list's numbers.
const s32 PARTNERS[] = {pouch::PARTY_CHRISTINE, pouch::PARTY_NOKOTARO, pouch::PARTY_CLOUD,     pouch::PARTY_YOSHI,
                        pouch::PARTY_VIVIAN,    pouch::PARTY_BARREL,   pouch::PARTY_CHUCHULINA};

std::string RankFlag(s32 id) { return "GSWF_PCE_MASTER_RANK_" + std::to_string(id); }

// (off in a room, as in Paper Cut: a shared battle must have the same moves in every game)
bool IsLegendOn() { return pce_GetOption("rank_up_moves.legend_rank") != 0 && portStateSyncOn() == 0; }

/** In these modes everybody has the rank of the mode's own pouch, so the file's Legend ranks aren't in it (as in Paper Cut). */
bool AreRanksLent() {
    static const char* const MODES[] = {"battle_puzzles", "boss_refights", "boss_rush", "champions_medals", "endless_pit",
                                        "glitz_career",   "raid",          "roguelike", "versus"};
    return features::IsModeOn() && std::find(std::begin(MODES), std::end(MODES), features::GetModeId()) != std::end(MODES);
}

std::u16string MakeTag(u16 group, u16 type) {
    return {static_cast<char16_t>(LMS_CHAR_TAG), static_cast<char16_t>(group), static_cast<char16_t>(type), u'\0'};
}

/** Merlon's words, three lines in a window. `end`: the tag after the last one, 0: none. */
std::u16string MakeSpeech(const char* text, u16 end) {
    const std::u16string lines = game_ui::WrapHelp(paper_cut::ToGameText(portTrGame(text)));
    const std::u16string next = MakeTag(msg::TAG_GROUP_CONTROL, msg::TAG_KEY) + MakeTag(msg::TAG_GROUP_SYSTEM, msg::TAG_PAGE_BREAK);
    std::u16string out;
    int count = 0;
    for (const char16_t c : lines) {
        if (c == u'\n' && ++count % 3 == 0) {
            out += next;
        } else {
            out += c;
        }
    }
    return end != 0 ? out + MakeTag(msg::TAG_GROUP_CONTROL, end) : out;
}

/** The tag of a list of two rows, the second for the B Button, and the rows. */
std::u16string MakeQuestion() {
    const std::u16string yes = paper_cut::ToGameText(portTrGame("Awaken it")), no = paper_cut::ToGameText(portTrGame("Not now"));
    const size_t letters = std::max(yes.size(), no.size());
    const u16 parts[] = {LMS_CHAR_TAG, msg::TAG_GROUP_CONTROL, msg::TAG_CHOICE_CURSOR, 4 * sizeof(u16), 0, 1, static_cast<u16>(110 + 16 * letters), 40};
    std::u16string out;
    for (const u16 part : parts) {
        out += static_cast<char16_t>(part);
    }
    return out + yes + u"\n" + no;
}

/** The partner under the cursor, or -1. */
s32 GetChosen() {
    if (!hud::IsInGame() || ui::g_Manager == nullptr || ui::g_Manager->m_SelectWindow == nullptr) {
        return -1;
    }
    const ui::hud::SelectWork* work = ui::g_Manager->m_SelectWindow->m_Work;
    if (work == nullptr || work->getKindIndex() != ui::hud::WINMGR_SELECT_MODE_PARTYSELECT ||
        work->step < ui::hud::SELECT_STEP_SHOW_CURSOR || work->step >= ui::hud::SELECT_STEP_CLOSE ||
        (work->flags & ui::hud::WORK_CLOSED) != 0 || work->cursor < 0 || work->cursor >= work->itemCount) {
        return -1;
    }
    const s32 number = work->items[work->cursor].itemId;
    return number >= 0 && number < static_cast<s32>(std::size(PARTNERS)) ? PARTNERS[number] : -1;
}

// Whether this trip's hoard is taken: a floor above the last begins another trip.
const char HOARD_TAKEN[] = "GSWF_PCE_LEGEND_HOARD";
const s32 LAST_FLOOR = 100;

as::ScriptHandle s_HoardScript;

/** Bonetail's hoard comes as the game's own things do: held up, one after the other. */
void WatchHoard() {
    if (!IsLegendOn() || pouch::g_Switch == nullptr || pouch::g_PouchData == nullptr || pouch::g_PouchData->mapName.compare(0, 4, "jon_") != 0) {
        return;
    }
    const s32 floor = pouch::g_Switch->getGsw("GSW_JON_FLOOR") + 1;  // the game counts from 0
    const bool isTaken = pouch::g_Switch->getGswf(HOARD_TAKEN);
    if (floor < LAST_FLOOR && isTaken) {
        pouch::g_Switch->setGswf(HOARD_TAKEN, false);
    } else if (floor == LAST_FLOOR && !isTaken && pouch::g_Switch->getGswf("GSWF_JON_ZONBABA_DEAD") && pages::IsFieldFree()) {
        if (s_HoardScript.get() == nullptr) {
            s_HoardScript = features::LoadScript("rank_up_moves/hoard.as");
        }
        if (s_HoardScript.get() == nullptr) {
            return;
        }
        pouch::g_Switch->setGswf(HOARD_TAKEN, true);  // first, so that nobody gets it twice
        as::g_Manager->createContext("legend_hoard", s_HoardScript, "void legend_hoard::Give()", 0, 0, as::CONTEXT_MAIN_THREAD);
        fprintf(stderr, "[legend] Bonetail's hoard, on top of %d\n", pouch::g_PouchData->superCoin);
    }
}

/** The pouch works its partners' HP out anew when the option was changed. */
void WatchOption() {
    static int s_WasOn = -1;
    if (pouch::g_PouchData == nullptr || s_WasOn == static_cast<int>(IsLegendOn())) {
        return;
    }
    s_WasOn = IsLegendOn();
    pouch::g_PouchData->revisePartyParam();
}

hud::Updater s_Updater([] {
    if (hud::IsInGame()) {
        WatchOption();
        WatchHoard();
    }
});

/** What the partner under the cursor learns, or, past the last rank, its Legend rank. Empty: nothing is to be shown. */
std::u16string GetPreview(s32 id) {
    const s32 rank = pouch::g_PouchData->party[id].lv;
    if (rank >= HIGHEST_RANK && pce_OffersLegendRank()) {
        const wld::btl::data::WEAPON* const move = pce_CanBecomeLegend(id) ? legend::GetMove(id) : nullptr;
        if (move == nullptr) {
            return paper_cut::ToGameText(portTrGame("Only a partner at Ultra rank can reach Legend rank, and only once."));
        }
        return hud::GetGameText(move->m_MsgName) + u"  " + hud::GetText("RANK_UP_MOVES_COST", {hud::ToText(move->m_ItemValue)}) + u"\n" +
               hud::GetGameText(move->m_MsgExplain);
    }
    if (pce_GetOption("rank_up_moves.shows") == 0) {
        return std::u16string();
    }
    const char* const name = rank < HIGHEST_RANK ? pce_GetPartyMove(id, rank + 1) : nullptr;
    const wld::btl::data::WEAPON* const move = name != nullptr ? ui::hud::winGetWeapon(name) : nullptr;
    if (move == nullptr) {
        return hud::GetText("RANK_UP_MOVES_NONE");
    }
    return hud::GetText("RANK_UP_MOVES_NEXT", {hud::GetGameText(move->m_MsgName)}) + u"  " +
           hud::GetText("RANK_UP_MOVES_COST", {hud::ToText(move->m_ItemValue)}) + u"\n" + hud::GetGameText(move->m_MsgExplain);
}

}  // namespace

bool legend::HasRank(s32 party) {
    return IsLegendOn() && !AreRanksLent() && party >= 1 && party < pouch::PARTY_COUNT && pouch::g_PouchData != nullptr && pouch::g_Switch != nullptr &&
           pouch::g_PouchData->party[party].lv >= HIGHEST_RANK && pouch::g_Switch->getGswf(RankFlag(party).c_str());
}

/**
 * For Merlon's list, whose help window says what the rank brings the partner under the cursor: the label of the same text with the move
 * after it. In front stands what the game says.
 */
const char* pce_GetRankUpHelp(const char* label) {
    const s32 id = GetChosen();
    const std::u16string text = id >= 0 ? GetPreview(id) : std::u16string();
    const u16* const own = text.empty() || msg::g_Manager == nullptr ? nullptr : msg::g_Manager->getText(label);
    if (own == nullptr) {
        return label;
    }
    char16_t words[0x400];
    msg::pm2::InsertValues values;
    const s32 length = msg::pm2::ExpandText(values, words, static_cast<s32>(sizeof(words)), label);
    static std::map<std::u16string, std::string> s_Labels;
    const std::u16string all = std::u16string(words, static_cast<size_t>(std::max(length, 0))) + u"\n" + game_ui::WrapHelp(text);
    std::string& made = s_Labels[all];
    if (made.empty()) {
        portDiscoverUsed("rankup_preview");
        made = "pc_rank_up_" + std::to_string(s_Labels.size());
        features::SetText(made, all);
    }
    return made.c_str();
}

bool pce_CanBecomeLegend(s32 party) {
    if (!pce_OffersLegendRank() || party < 1 || party >= pouch::PARTY_COUNT) {
        return false;
    }
    const pouch::PouchParty& member = pouch::g_PouchData->party[party];
    return member.joined && !member.away && member.lv >= HIGHEST_RANK && !legend::HasRank(party);
}

bool pce_OffersLegendRank() {
    if (!IsLegendOn() || pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr || pouch::g_PouchData->mapName != "gor_02" ||
        !pouch::g_Switch->getGswf("GSWF_JON_ZONBABA_DEAD")) {
        return false;
    }
    bool isAnyLeft = false;
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        const pouch::PouchParty& member = pouch::g_PouchData->party[id];
        if (member.joined && !member.away && member.lv < HIGHEST_RANK) {
            return false;  // the game's own ranks come first
        }
        isAnyLeft = isAnyLeft || (member.joined && !member.away && !legend::HasRank(id));
    }
    return isAnyLeft;
}

bool pce_CanRankHigher() { return pce_OffersLegendRank(); }

s32 pce_CountShinesForRank(s32 have) { return pce_OffersLegendRank() && have < COST_SHINES ? 0 : have; }

void pce_BecomeLegend(s32 party) {
    if (!pce_CanBecomeLegend(party)) {
        return;
    }
    // The scene has taken what the game's own ranks cost.
    pouch::g_PouchData->superCoin = static_cast<s16>(std::max(pouch::g_PouchData->superCoin - (COST_SHINES - SCENE_SHINES), 0));
    s_IsAwakened = true;
    pouch::g_Switch->setGswf(RankFlag(party).c_str(), true);
    pouch::g_PouchData->revisePartyParam();
    pouch::g_PouchData->party[party].hp = pouch::g_PouchData->party[party].maxHp;
    portAchievementCounterMax("legend_rank", 1);
    fprintf(stderr, "[legend] partner %d has Legend rank, %d Shine Sprites left\n", party, pouch::g_PouchData->superCoin);
}

bool pce_LoseLegend(s32 party) {
    if (!legend::HasRank(party)) {
        return false;
    }
    pouch::g_Switch->setGswf(RankFlag(party).c_str(), false);
    pouch::g_PouchData->revisePartyParam();
    pouch::PouchParty& own = pouch::g_PouchData->party[party];
    own.hp = std::min(own.hp, own.maxHp);
    fprintf(stderr, "[legend] partner %d is of Ultra rank again\n", party);
    return true;
}

void pce_ShowLegendStar(s32 party, f32 x, f32 y) {
    if (!legend::HasRank(party)) {
        return;
    }
    // The page's own two leave less room behind them than one takes. (The sign has its Shine 100 left of its middle.)
    const f32 PLACE_X = -713.0f, PLACE_Y = -224.0f, SCALE = 0.75f;
    static battle_ui::Mark s_Star("Info_Token");
    s_Star.without({"Mt_Base", "Mt_Txt_Num", "Mt_Txt_Num_Sdw"})
        .set({hud::WIDTH * 0.5f + x + PLACE_X + 100.0f * SCALE, hud::HEIGHT * 0.5f - (y + PLACE_Y)}, SCALE, {{"Info_Token_Type_Shine", 0}, {"Info_Token_In", 1}});
}

s32 pce_GetLegendHp(s32 party, s32 rank, s32 step) { return rank >= HIGHEST_RANK && legend::HasRank(party) ? step : 0; }

const char* pce_GetMerlonLabel(const char* label) {
    // What he says in his own scene while he offers Legend rank.
    static const struct {
        const char *own, *shown, *text;
        u16 end;  // the tag that it ends with, 0: none
    } TEXTS[] = {
        {"powerup_00", "pc_legend_offer", OFFER, msg::TAG_KEY}, {"powerup_00_01", "pc_legend_offer", OFFER, 0},
        {"powerup_00_02", "pc_legend_offer", OFFER, 0},         {"powerup_04", "pc_legend_which", HELP, 0},
        {"powerup_02", "pc_legend_sure", HELP, msg::TAG_STOP},  {"powerup_03", "pc_legend_ask", "", ASKED},
        {"powerup_01", "pc_legend_short", SHORT, msg::TAG_KEY}, {"powerup_13_01", "pc_legend_bye", BYE, msg::TAG_KEY},
        {"powerup_15", "pc_legend_done", DONE, 0},
    };
    if (label == nullptr || strncmp(label, "powerup_", 8) != 0) {
        return nullptr;
    }
    const bool isDone = strcmp(label, "powerup_15") == 0;
    if (isDone ? !s_IsAwakened : !pce_OffersLegendRank()) {
        return nullptr;
    }
    for (const auto& text : TEXTS) {
        if (strcmp(label, text.own) != 0) {
            continue;
        }
        features::SetText(text.shown, text.end == ASKED ? MakeQuestion() : MakeSpeech(text.text, text.end));
        return text.shown;
    }
    return nullptr;
}
