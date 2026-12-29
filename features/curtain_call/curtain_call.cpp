// Paper Cut's curtain call and Your TTYD Wrapped (port/wrapped.h) in this game: everyone who was in the story takes a bow
// beside Mario, and the file's own numbers are on a page. What the lifetime stats (port/stats.h) don't count is counted here
// for each save slot: Game Overs, the partner's battles, the bosses' tries and the badges worn.
#include <stdio.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../game_ui/game_ui.h"
#include "../mode_kit/kit.h"
#include "../paper_cut/field_game.h"
#include "../paper_cut/field_numbers.h"
#include "../paper_cut/runs_start.h"
#include "evt/evt_story.h"
#include "mode_kit/story.h"
#include "port/labs.h"
#include "port/pause_forms.h"
#include "port/stats.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "port/wrapped.h"
#include "stage.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/btl/constants.h"
#include "wld/fld/manager.h"

extern "C" {
void portShotRequestUser(void);
int portKitSettingsUp(void);
}

namespace pce {
namespace {

using namespace modes;

struct Actor {
    int partner;         // pouch::PARTY_*, or 0
    const char* kind;    // or the enemy
    const char* model;   // the game's name for the character on a map
    const char* event;   // from this story event on he has been in the player's story; or the flag for it
};
const Actor CAST[] = {
    {pouch::PARTY_CHRISTINE, nullptr, "クリスチーヌ", nullptr},
    {pouch::PARTY_NOKOTARO, nullptr, "ノコタロウ", nullptr},
    {pouch::PARTY_CLOUD, nullptr, "クラウダ", nullptr},
    {pouch::PARTY_YOSHI, nullptr, "チビヨッシー", nullptr},
    {pouch::PARTY_VIVIAN, nullptr, "ビビアン", nullptr},
    {pouch::PARTY_BARREL, nullptr, "バレル", nullptr},
    {pouch::PARTY_CHUCHULINA, nullptr, "チュチュリーナ", nullptr},
    {0, "GESSO", "ゲッソー", "STG0_END"},
    {0, "GONBABA", "ゴンババ", "STG1_17"},
    {0, "MAGNUM_BATTENDER", "ボスロボット", "STG2_25"},
    {0, "CHAMPION", "ゴールド・ホークNPC", "STG3_30"},
    {0, "MACHO_GANCE", "ガンス", "STG3_33"},
    {0, "RAMPELL", "ランペル", "STG4_16"},
    {0, "CORTEZ", "コルテス", "STG5_33"},
    {0, "KANBU1", "第三勢力幹部", "STG5_43"},
    {0, "BUNBABA", "ブンババ", "STG8_04"},
    {0, "BATTEN_LEADER", "第三勢力総統", "STG8_16"},
    {0, "KOOPA", "クッパ", "STG8_16"},
    {0, "SHADOW_QUEEN", "影の女王", "STG8_END"},
    // This game's own two, once they are beaten.
    {0, "PRINCE_MASH", "キノシチョフ", "GSWF_TOU_PRINCE_1ST_WIN"},
    {0, "KOBURON", "コブロン", "GSWF_JON_KOBURON_KILLED"},
};

// The story's bosses whose tries count, by the GameCube game's numbers of them (port/src/common/wrapped_pc.c): a battle that
// has one of the two in it is that boss's, and the first gives it its name.
const int BOSSES[PORT_WRAPPED_BOSSES][2] = {
    {0x06, 0}, {0x08, 0}, {0x14, 0}, {0x17, 0}, {0x1f, 0x20}, {0x22, 0}, {0x41, 0}, {0x40, 0},    {0x3f, 0}, {0x4c, 0}, {0x4d, 0x4f},
    {0x5d, 0}, {0x63, 0}, {0x6b, 0}, {0x79, 0}, {0x84, 0},    {0x85, 0x86}, {0x87, 0}, {0x90, 0x91}, {0x92, 0}, {0x94, 0}, {0xab, 0},
};

int GetNumberOfKind(const std::string& kind) { return field::GetEnemyNumber("UNITKIND_ENEMY_" + kind); }

/** What a count of the file in play is kept as. A new game in the slot begins with none, so each has a number of its own. */
std::string GetKey(const std::string& count) {
    const std::string slot = "wrapped." + std::to_string(field::GetSlot());
    return slot + "." + std::to_string(GetSavedNumber(slot + ".game")) + "." + count;
}
int GetCount(const std::string& count) { return field::GetSlot() >= 0 ? GetSavedNumber(GetKey(count)) : 0; }

bool IsCounted() { return field::GetSlot() >= 0 && field::IsOwnPlay() && portStatsCountsFile() != 0; }

void CountBattle(const Battle& battle) {
    using namespace wld::btl;
    if (!IsCounted() || (battle.result != BATTLERESULT_WIN && battle.result != BATTLERESULT_LOSE && battle.result != BATTLERESULT_ESCAPE)) {
        return;
    }
    std::vector<std::pair<std::string, int>> counts;
    if (battle.partner != 0) {
        counts.push_back({GetKey("partner" + std::to_string(battle.partner)), 1});
    }
    for (int i = 0; i < PORT_WRAPPED_BOSSES; i++) {
        const int* boss = BOSSES[i];
        if (std::any_of(battle.kinds.begin(), battle.kinds.end(), [boss](const std::string& kind) {
                const int number = GetNumberOfKind(kind);
                return number != 0 && (number == boss[0] || number == boss[1]);
            })) {
            counts.push_back({GetKey("boss" + std::to_string(i)), 1});
        }
    }
    std::vector<std::string> worn;
    for (const std::string& badge : pouch::g_PouchData->equipBadges) {
        // Two of the same badge count as one.
        if (!badge.empty() && badge != "ITEM_NULL" && std::find(worn.begin(), worn.end(), badge) == worn.end()) {
            worn.push_back(badge);
            counts.push_back({GetKey("badge." + badge), 1});
        }
    }
    AddNumbers(counts);
}
BattleFunction s_CountBattle(CountBattle);

/** The Game Overs, and a new game's first moment. */
void Watch(bool) {
    static bool s_WasNew = false, s_WasOver = false;
    const bool isNew = field::GetSlot() >= 0 && field::IsNewFile();
    if (isNew && !s_WasNew) {
        AddNumbers({{"wrapped." + std::to_string(field::GetSlot()) + ".game", 1}});
    }
    s_WasNew = isNew;
    const bool isOver = wld::fld::g_Manager != nullptr && wld::fld::g_Manager->m_GameOverEnd;
    if (isOver && !s_WasOver && IsCounted()) {
        AddNumbers({{GetKey("game_overs"), 1}});
    }
    s_WasOver = isOver;
}
FrameFunction s_Watch(Watch);

std::string GetFavouriteBadge() {
    std::string best;
    int most = 0;
    for (const Item& item : GetItems()) {
        const int count = IsBadge(item) ? GetCount("badge." + item.id) : 0;
        if (count > most) {
            most = count;
            best = item.name;
        }
    }
    return best;
}
std::string GetFavouritePartner() {
    int best = 0, most = 0;
    for (int i = 1; i < pouch::PARTY_COUNT; i++) {
        const int count = GetCount("partner" + std::to_string(i));
        if (count > most) {
            most = count;
            best = i;
        }
    }
    return best != 0 ? GetPartnerName(best) : "";
}
std::string GetToughest() {
    int best = -1, most = 0;
    for (int i = 0; i < PORT_WRAPPED_BOSSES; i++) {
        const int count = GetCount("boss" + std::to_string(i));
        if (count > most) {
            most = count;
            best = i;
        }
    }
    if (best >= 0 && most > 1) {
        for (const Enemy& enemy : GetEnemies()) {
            if (GetNumberOfKind(enemy.kind) == BOSSES[best][0]) {
                return portUiGameFormat("%s (%d tries)", enemy.name.c_str(), most);
            }
        }
    }
    return best >= 0 ? portTrGame("First try, every time!") : "";
}

/** The card's rows, as the GameCube game's card has them. */
std::vector<std::string> GetCard() {
    const PortStats* stats = portStatsFile();
    const auto get = [stats](int number) { return stats != nullptr ? stats->v[number] : 0LL; };
    const long long minutes = get(PORT_STAT_PLAY_FRAMES) / (60 * 60);
    char time[32];
    snprintf(time, sizeof(time), "%lld:%02lld", minutes / 60, minutes % 60);
    const std::pair<const char*, std::string> ROWS[] = {
        {"Time played", time},
        {"Battles won", std::to_string(get(PORT_STAT_BATTLES_WON))},
        {"Superguards", std::to_string(get(PORT_STAT_SUPERGUARDS))},
        {"Coins gained", std::to_string(get(PORT_STAT_COINS))},
        {"Game Overs", std::to_string(GetCount("game_overs"))},
        {"Favorite partner", GetFavouritePartner()},
        {"Most-used badge", GetFavouriteBadge()},
        {"Toughest boss", GetToughest()},
    };
    std::vector<std::string> lines;
    for (const auto& row : ROWS) {
        lines.push_back(std::string(portTrGame(row.first)) + ": " + (row.second.empty() ? portTrGame("None yet") : row.second));
    }
    return lines;
}

int GetPageLines(char (*out)[PORT_PAUSE_LINE], int max) {
    int count = 0;
    for (const std::string& line : GetCard()) {
        if (count < max) {
            snprintf(out[count++], PORT_PAUSE_LINE, "%s", line.c_str());
        }
    }
    return count;
}
int PressOnPage(int button) {
    if (button == 'X') {
        portShotRequestUser();
        return 0;
    }
    return button == 'A' ? -1 : 0;
}
const char* GetPageHelp() { return "{X} Save a picture"; }

bool IsMet(const char* event) { return strncmp(event, "GSWF_", 5) == 0 ? pouch::g_Switch->getGswf(event) : HasReached(event); }

/** Whoever is in front of Mario, by name. (A notice stays for its own time, so the names fell behind the cast.) */
std::string s_Name;
bool s_IsMusicOn = false;  // the ending's, in place of the room's
FrameFunction s_ShowName([](bool) {
    if (s_IsMusicOn && !pce::features::IsModeOn() && IsInGame()) {  // (left in the middle, too)
        s_IsMusicOn = !RunScript("mode_kit/figure.as", "mode_kit_figure::end_music");
    }
    if (s_Name.empty()) {
        return;
    }
    if (!pce::features::IsModeOn()) {
        s_Name.clear();
        return;
    }
    static game_ui::Plate* const s_Plate = new game_ui::Plate(game_ui::PLATE_NAME);  // (as long as the program runs)
    s_Plate->set(features::ToWide(s_Name), 0.0f, 330.0f);
});

/** The next of the cast that this file has met comes out and bows. */
void Bow(size_t index) {
    const size_t count = sizeof(CAST) / sizeof(CAST[0]);
    while (index < count) {
        const Actor& actor = CAST[index];
        if (actor.partner != 0 ? pouch::g_PouchData->party[actor.partner].joined : IsMet(actor.event)) {
            break;
        }
        index++;
    }
    if (index == count) {
        s_Name.clear();
        // The finale: Mario and every partner of the file at once.
        std::vector<std::string> partners;
        for (const Actor& actor : CAST) {
            if (actor.partner != 0 && pouch::g_PouchData->party[actor.partner].joined) {
                partners.push_back(actor.model);
            }
        }
        CloseShow(partners, [] { Say(GetText("CURTAIN_CALL_END")); });
        return;
    }
    const Actor& actor = CAST[index];
    ShowFigure(actor.model, [&actor, index] {
        s_Name = actor.partner != 0 ? GetPartnerName(actor.partner) : GetEnemyName(actor.kind);
        BowFigure([index] { Bow(index + 1); });
    });
}
/** The show where Mario stands, for a stage that can't be reached. */
void ShowInRoom() {
    s_Name = portTrGame("Mario");
    s_IsMusicOn = true;
    OpenShow([] { Bow(0); });
}

Mode s_Mode("curtain_call", [] {
    static const char* const s_Units[pouch::PARTY_COUNT] = {"", "CHRISTINE", "NOKOTAROU", "BARREL", "YOSHI", "CLAUDA", "VIVIAN", "CHUCHURINA"};
    std::vector<curtain::Performer> cast;
    for (const Actor& actor : CAST) {
        if (actor.partner != 0 && pouch::g_PouchData->party[actor.partner].joined) {
            cast.push_back({std::string("PARTY_") + s_Units[actor.partner], GetPartnerName(actor.partner), true});
        } else if (actor.partner == 0 && IsMet(actor.event)) {
            cast.push_back({std::string("ENEMY_") + actor.kind, GetEnemyName(actor.kind), false});
        }
    }
    curtain::GoToStage(cast);
    Call("curtain_call::stage", [] {
        if (curtain::LeaveStage()) {
            Say(GetText("CURTAIN_CALL_END"));
        } else {
            ShowInRoom();
        }
    });
});

/** After the credits everybody bows by himself: once, as soon as the file that has just seen them is in Rogueport again. */
void WatchCredits(bool isFree) {
    static bool s_HasSeenCredits = false;
    if (!IsInGame() || !field::IsOwnPlay()) {
        return;  // (the title comes between the two)
    }
    const int story = GetStory();
    s_HasSeenCredits = s_HasSeenCredits ? story >= STORY_STG9_01_END_CREDITS : story == STORY_STG9_01_END_CREDITS;
    if (s_HasSeenCredits && isFree && story >= STORY_STG9_02_RETURN_TO_ROGUEPORT && portLabOn("curtain_call") != 0 &&
        runs::GetStartRefusal("curtain_call") == nullptr) {
        s_HasSeenCredits = false;
        runs::AskStart("curtain_call");
    }
}
FrameFunction s_WatchCredits(WatchCredits);

}  // namespace
}  // namespace pce

using namespace pce;

extern "C" {

int portCurtainOpen(void) { return IsInGame() && modes::HasReached(STORY_STG9_01_END_CREDITS) ? 1 : 0; }

int portCurtainReplay(const char** why) {
    *why = runs::GetStartRefusal("curtain_call");
    if (*why == nullptr && portCurtainOpen() == 0) {
        *why = "Once the file has seen the credits.";
    }
    if (*why != nullptr) {
        return 0;
    }
    runs::AskStart("curtain_call");
    return 1;
}

// On the menu's own page of lines; from the settings over the game it is a window once Mario can walk.
int portWrappedShow(const char** why) {
    static const PortPauseInfo s_Page = {"Your TTYD Wrapped", GetPageLines, PressOnPage, GetPageHelp, nullptr, nullptr, 0};
    if (!IsInGame()) {
        *why = "Start it in the field, with a file loaded.";
        return 0;
    }
    if (portKitSettingsUp() == 0) {
        portPauseInfoOpen(&s_Page);
        return 1;
    }
    Talk([] {
        std::string text = portTrGame("Your TTYD Wrapped");
        for (const std::string& line : GetCard()) {
            text += "\n" + line;
        }
        Say(text);
    });
    return 1;
}

}  // extern "C"
