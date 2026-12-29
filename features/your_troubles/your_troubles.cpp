// Lets the Troubles that players wrote happen (Paper Cut's page writes them and takes in their codes): the board lists them
// when Mario has looked through the game's own; the one who asks stands on his map, the goal is
// followed while the adventure goes on, and he pays when Mario comes back to him.
#include <algorithm>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../mode_kit/kit.h"
#include "hud/hud.h"
#include "../paper_cut/comfort_setting.h"
#include "port/player_trouble.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "shared/places.h"
#include "shared/shared.h"
#include "trouble.h"
#include "wld/btl/constants.h"

namespace pce {
namespace {

using namespace modes;
using namespace troubles;

const size_t MAX_LIST = 26;

std::vector<std::string> GetList(const char* key) {
    std::vector<std::string> list;
    std::string word;
    for (const char c : GetSaved(key) + " ") {
        if (c != ' ') {
            word += c;
        } else if (!word.empty()) {
            list.push_back(word);
            word.clear();
        }
    }
    return list;
}
void SaveList(const char* key, const std::vector<std::string>& list) {
    std::string text;
    for (const std::string& word : list) {
        text += (text.empty() ? "" : " ") + word;
    }
    Save(key, text);
}
bool IsInList(const char* key, const std::string& code) {
    const std::vector<std::string> list = GetList(key);
    return std::find(list.begin(), list.end(), code) != list.end();
}
void AddToList(const char* key, const std::string& code) {
    std::vector<std::string> list = GetList(key);
    if (std::find(list.begin(), list.end(), code) == list.end()) {
        list.push_back(code);
        SaveList(key, list);
    }
}

std::string GetTargetName(int enemy) { return GetEnemyName(ENEMIES[enemy]); }

/** As the game itself calls the area. */
std::string GetPlaceText(const Place& place) {
    const std::u16string own = shared::GetGameAreaName(place.map);
    return own.empty() ? GetText(place.label) : shared::ToUtf8(own);
}

std::string GetGoalText(const Trouble& trouble) {
    switch (trouble.goal) {
    case GOAL_DELIVER:
        return FormatLabel("YOUR_TROUBLES_DELIVER", {GetItemName(ITEMS[trouble.target])});
    case GOAL_DEFEAT:
        return FormatLabel("YOUR_TROUBLES_DEFEAT", {GetTargetName(trouble.target), std::to_string(trouble.count)});
    case GOAL_REACH:
        return FormatLabel("YOUR_TROUBLES_REACH", {GetPlaceText(PLACES[trouble.target])});
    default:
        return FormatLabel("YOUR_TROUBLES_FIND", {GetItemName(ITEMS[trouble.target]), GetPlaceText(PLACES[trouble.place])});
    }
}
std::string GetRewardText(const Trouble& trouble) {
    if (trouble.reward == REWARD_COINS) {
        return FormatLabel("YOUR_TROUBLES_COINS", {std::to_string(trouble.value)});
    }
    return GetItemName((trouble.reward == REWARD_ITEM ? ITEMS : BADGES)[trouble.value]);
}
std::string GetLine(const char* kind, int line) { return GetText(std::string("YOUR_TROUBLES_") + kind + "_" + std::to_string(line)); }

// ---------------------------------------------------------------------------------------------------------------------
// The Trouble that Mario has taken on
// ---------------------------------------------------------------------------------------------------------------------

bool GetActive(Trouble* trouble) {
    // Asked for on every frame, but only a new code has to be read.
    static std::string s_Code;
    static Trouble s_Trouble;
    static bool s_IsSound = false;
    const std::string code = GetSaved("trouble.active");
    if (code != s_Code) {
        s_Code = code;
        s_IsSound = !code.empty() && Decode(code, &s_Trouble);
    }
    *trouble = s_Trouble;
    return s_IsSound;
}
const paper_cut::Setting s_IsOn("player_troubles");
bool IsWorldOn() { return s_IsOn.IsOn(); }

/** The goal is reached; an item to deliver only has to be in the bag. */
bool IsReached(const Trouble& trouble) {
    if (trouble.goal == GOAL_DELIVER) {
        return pouch::g_PouchData->checkItem(ITEMS[trouble.target]) != 0;
    }
    return GetSavedNumber("trouble.progress") >= (trouble.goal == GOAL_DEFEAT ? trouble.count : 1);
}

void Advance(const Trouble& trouble, int count) {
    if (count == 0 || IsReached(trouble)) {
        return;
    }
    const int all = trouble.goal == GOAL_DEFEAT ? trouble.count : 1;
    const int progress = std::min(all, GetSavedNumber("trouble.progress") + count);
    SaveNumber("trouble.progress", progress);
    ShowNotice(progress == all ? GetText("YOUR_TROUBLES_REACHED") : FormatLabel("YOUR_TROUBLES_PROGRESS", {GetTargetName(trouble.target), std::to_string(progress), std::to_string(all)}));
}

void WatchBattle(const Battle& battle) {
    Trouble trouble;
    if (battle.result == wld::btl::BATTLERESULT_WIN && !features::IsModeOn() && IsWorldOn() && GetActive(&trouble) && trouble.goal == GOAL_DEFEAT) {
        Advance(trouble, static_cast<int>(std::count(battle.kinds.begin(), battle.kinds.end(), ENEMIES[trouble.target])));
    }
}
BattleFunction s_WatchBattle(WatchBattle);

void Watch(bool isFree) {
    Trouble trouble;
    if (!isFree || features::IsModeOn() || !IsWorldOn() || !GetActive(&trouble) || trouble.goal < GOAL_REACH || IsReached(trouble)) {
        return;
    }
    const Place& place = PLACES[trouble.goal == GOAL_REACH ? trouble.target : trouble.place];
    if (pouch::g_PouchData->mapName != place.map) {
        return;
    }
    if (trouble.goal == GOAL_REACH) {
        Advance(trouble, 1);
        return;
    }
    // A hidden item lies where Mario almost stands on it.
    const float REACH = 40.0f;
    float x, y, z;
    if (GetPlace(&x, &y, &z)) {
        const float dx = x - static_cast<float>(trouble.isOwnSpot ? trouble.x : place.x);
        const float dz = z - static_cast<float>(trouble.isOwnSpot ? trouble.z : place.z);
        if (dx * dx + dz * dz < REACH * REACH) {
            Advance(trouble, 1);
        }
    }
}
FrameFunction s_Watch(Watch);

void GiveUp();

bool Pay(const Trouble& trouble) {
    if (trouble.reward == REWARD_COINS) {
        AddCoins(trouble.value);
        return true;
    }
    return pouch::g_PouchData->getItem((trouble.reward == REWARD_ITEM ? ITEMS : BADGES)[trouble.value]);
}

void TalkToRequester() {
    Trouble trouble;
    if (!GetActive(&trouble)) {
        Say(GetText("YOUR_TROUBLES_NOTHING"));
        return;
    }
    if (!IsReached(trouble)) {
        Say(GetLine("GREETING", trouble.greeting) + "\n" + GetGoalText(trouble) + "\n" + GetLine("REASON", trouble.reason));
        return;
    }
    const auto finish = [trouble] {
        const std::string code = GetSaved("trouble.active");
        // The item goes first: it may make the room for the reward.
        if (trouble.goal == GOAL_DELIVER) {
            pouch::g_PouchData->removeItem(ITEMS[trouble.target]);
        }
        if (!Pay(trouble)) {
            if (trouble.goal == GOAL_DELIVER) {
                pouch::g_PouchData->getItem(ITEMS[trouble.target]);
            }
            Say(GetText("YOUR_TROUBLES_NO_ROOM"));
            return;
        }
        AddToList("trouble.paid", code);
        GiveUp();
        ReportGoal("troubles", "played");
        Say(GetLine("THANKS", trouble.thanks) + "\n" + FormatLabel("YOUR_TROUBLES_PAID", {GetRewardText(trouble)}));
    };
    if (trouble.goal == GOAL_DELIVER) {
        Ask(FormatLabel("YOUR_TROUBLES_HAND_OVER", {GetItemName(ITEMS[trouble.target])}), {GetText("MODE_KIT_YES")}, [finish](int row) {
            if (row == 0) {
                finish();
            }
        }, "MODE_KIT_NO");
        return;
    }
    finish();
}

struct People {
    People() {
        for (size_t i = 0; i < REQUESTERS.size(); i++) {
            const Requester& requester = REQUESTERS[i];
            const auto isWanted = [i] {
                Trouble trouble;
                return IsWorldOn() && GetActive(&trouble) && trouble.requester == static_cast<int>(i);
            };
            AddPerson({"your_troubles_" + std::to_string(i), requester.model, requester.map, static_cast<float>(requester.x),
                       static_cast<float>(requester.y), static_cast<float>(requester.z), isWanted, TalkToRequester});
        }
    }
};

// ---------------------------------------------------------------------------------------------------------------------
// The pages
// ---------------------------------------------------------------------------------------------------------------------

std::u16string Wide(const std::string& utf8) { return features::ToWide(utf8); }

/** The Troubles of Paper Cut's page (Settings > Player Troubles), which writes, shares and takes in their codes. */
std::vector<std::string> GetCodes() {
    std::vector<PortTrouble> list(MAX_LIST);
    list.resize(static_cast<size_t>(portTroubleFileRead(list.data(), static_cast<int>(list.size()))));
    std::vector<std::string> codes;
    for (const PortTrouble& trouble : list) {
        char code[64];
        Trouble known;
        if (portTroubleEncode(&trouble, code, sizeof(code)) > 0 && Decode(code, &known)) {
            codes.push_back(code);
        }
    }
    return codes;
}

void GiveUp() {
    Save("trouble.active", "");
    Save("trouble.progress", "");
}

void OpenTrouble(const std::string& code) {
    Trouble trouble;
    if (!Decode(code, &trouble)) {
        return;
    }
    features::Page page;
    page.text = [trouble] {
        return Wide(FormatLabel("YOUR_TROUBLES_SUMMARY", {GetText(REQUESTERS[trouble.requester].label), GetGoalText(trouble), GetRewardText(trouble)}));
    };
    page.rows = [code, trouble] {
        std::vector<features::Page::Row> rows;
        if (IsInList("trouble.paid", code)) {
            return rows;  // the list says so
        }
        rows.push_back({hud::GetText("YOUR_TROUBLES_TAKE"), [code, trouble] {
            Save("trouble.active", code);
            Save("trouble.progress", "");
            features::CloseAllPages();
            ShowNotice(FormatLabel("YOUR_TROUBLES_TAKEN", {GetText(REQUESTERS[trouble.requester].label), GetGoalText(trouble)}));
        }});
        return rows;
    };
    features::OpenPage(page);
}

void OpenBoard() {
    features::Page page;
    page.text = [] {
        Trouble active;
        return GetActive(&active) ? hud::GetText("YOUR_TROUBLES_ACTIVE", {Wide(GetText(REQUESTERS[active.requester].label)), Wide(GetGoalText(active))})
                                  : hud::GetText("YOUR_TROUBLES_OPEN");
    };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        Trouble trouble;
        if (GetActive(&trouble)) {
            rows.push_back({hud::GetText("YOUR_TROUBLES_GIVE_UP"), GiveUp});
        }
        for (const std::string& code : GetCodes()) {
            if (Decode(code, &trouble)) {
                const std::string mark = IsInList("trouble.paid", code) ? GetText("YOUR_TROUBLES_MARK") + " " : "";
                rows.push_back({Wide(mark + GetGoalText(trouble)), [code] { OpenTrouble(code); }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
}

hud::Painter s_Overlay([](hud::Canvas& canvas) {
    Trouble active;
    if (!IsWorldOn() || !hud::IsFieldFree() || features::IsModeOn() || pouch::g_PouchData == nullptr || !GetActive(&active)) {
        return;
    }
    // Over the head of whoever asked, on his map.
    const Requester& requester = REQUESTERS[active.requester];
    if (pouch::g_PouchData->mapName != requester.map) {
        return;
    }
    const bool isReady = IsReached(active);
    hud::Point screen = {0.0f, 0.0f};
    const math::Vec3 head = ToRoom(requester.map, static_cast<f32>(requester.x), static_cast<f32>(requester.y) + 48.0f, static_cast<f32>(requester.z));
    if (hud::Project(head, &screen)) {
        canvas.plate(screen.x, screen.y - 32.0f, hud::GetText(isReady ? "YOUR_TROUBLES_MARK_TURNIN" : "YOUR_TROUBLES_MARK_REQUEST"),
                     {.size = 18.0f, .color = isReady ? 0x80ff9cff : hud::YELLOW, .align = hud::ALIGN_CENTER}, 0x261830e8);
    }
});

/** Not when the program starts: the lists of trouble.cpp may be made after this file's objects. */
void AddRequesters(bool) { static People s_People; }
FrameFunction s_AddRequesters(AddRequesters);

}  // namespace

void troubles::OpenBoardSoon() {
    if (IsWorldOn() && !features::IsModeOn() && !portStateSyncOn() && !portReplayActive() && (!GetCodes().empty() || !GetSaved("trouble.active").empty())) {
        OpenBoard();
    }
}

}  // namespace pce
