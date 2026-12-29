// Paper Cut's "Read text aloud" in a battle: the ring's command, the row of moves or items with its cost and its help, and the
// target, as the cursor moves; and its key "Battle status", which reads the whole battle whether the setting is on or not and
// writes the words in the game's help window meanwhile. It only looks at the battle's menus.
#include <stdio.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "battle_info/names.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/text_tags.h"
#include "port/bindings.h"
#include "port/speech.h"
#include "port/tr.h"
#include "shared/shared.h"
#include "speech.h"
#include "speech/battle.h"
#include "ui/hud/hud.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"

using namespace wld::btl;
using pce::shared::ToUtf8;
using unit::BTLUNIT;

namespace {

namespace menus = wld::btl::ui;

const pce::paper_cut::Setting s_Read("tts");
const int READ_ALL = 2;  // its choice "Messages and menus"

std::string Words(const char* english) { return ToUtf8(pce::paper_cut::ToPlainText(portTrGame(english))); }
std::string Game(const char* label) { return speech::GetSpoken(label); }

template <class... T>
std::string Fill(const char* english, T... values) {
    char line[600];
    snprintf(line, sizeof(line), Words(english).c_str(), values...);
    return line;
}

/** Said when it is another one than before; "" waits for the next menu, which says its first row again. */
void Say(const std::string& line) {
    static std::string s_Last;
    if (line == s_Last) {
        return;
    }
    if (s_Last.empty()) {
        portSpeechMenuAgain();
    }
    s_Last = line;
    if (!line.empty()) {
        portSpeechMenu(line.c_str());
    }
}

/** The number of a target among those with its name, 0 when no other has it. */
int GetPlace(const std::vector<BTLUNIT*>& units, size_t which) {
    int before = 0, alike = 0;
    for (size_t i = 0; i < units.size(); i++) {
        if (battle_info::GetUnitName(units[i]) == battle_info::GetUnitName(units[which])) {
            alike++;
            before += i < which;
        }
    }
    return alike > 1 ? before + 1 : 0;
}

std::string GetTarget() {
    const WeaponTargetWork& work = g_WeaponTargetWork;
    std::vector<BTLUNIT*> units;
    for (s32 i = 0; i < work.m_TargetCount; i++) {
        units.push_back(g_BattleWork->getUnit(work.m_Targets[work.m_Order[i]].m_UnitId));
    }
    // One finger points at one of them; a move on several has a finger on each.
    const bool isSingle = work.m_Weapon != nullptr && (work.m_Weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0;
    std::string line;
    for (size_t i = 0; i < units.size(); i++) {
        BTLUNIT* unit = units[i];
        if (unit == nullptr || (isSingle && static_cast<s32>(i) != work.m_Current)) {
            continue;
        }
        const std::string name = ToUtf8(battle_info::GetUnitName(unit));
        const int place = GetPlace(units, i);
        const bool isOurs = unit->m_Belong == wld::btl::unit::BTL_BELONG_PLAYER;
        std::string words = name + (place > 0 ? " " + std::to_string(place) : "");
        if (isOurs || battle_info::IsHpShown(unit)) {
            words = place > 0 ? Fill("%s %d: %d of %d HP", name.c_str(), place, unit->m_Hp, unit->m_MaxHp)
                              : Fill("%s: %d of %d HP", name.c_str(), unit->m_Hp, unit->m_MaxHp);
        }
        line += (line.empty() ? "" : ", ") + words;
    }
    return line;
}

std::string GetMenu() {
    CommandWork* command = g_BattleWork->m_Command;
    menus::Manager* manager = g_BattleWork->m_UIManager;
    if (command == nullptr || manager == nullptr || !manager->m_Created) {
        return std::string();
    }
    const menus::UILevelUp* const levelUp = manager->getUI<menus::UILevelUp>();
    const bool isFirst = g_BattleWork->m_SeqEnd == BTLSEQ_END_LEVEL_UP_CURTAIN && levelUp != nullptr && levelUp->m_SelectObjects[0].m_Visible;
    if (g_BattleWork->m_SeqEnd == BTLSEQ_END_LEVEL_UP_SELECT || isFirst) {
        const char* const help = g_ACHelpDisp.m_Message;  // (what each of the three blocks raises)
        return help != nullptr ? Game(help) : std::string();
    }
    if ((command->m_Flags & COMMAND_FLAG_SELECT_TARGET) != 0) {
        return GetTarget();
    }
    auto* list = manager->getUI<menus::UICommandList>();
    if (list != nullptr && list->m_Visible && list->m_State >= menus::COMMAND_LIST_KIND_WEAPON && list->m_State <= menus::COMMAND_LIST_KIND_MONOSIRI &&
        !list->m_SelectName.empty()) {
        std::string line = Game(list->m_SelectName.c_str());
        if (list->m_State == menus::COMMAND_LIST_KIND_CHANGE_PARTY && list->m_Entries->m_Index < list->m_Entries->m_Num) {
            const CommandParty& friendly = command->m_ChangeParty[list->m_Entries->m_Index];
            line = Fill("%s: %d of %d HP", line.c_str(), friendly.m_Cost, friendly.m_Count);
        } else if (list->m_SelectCostType == menus::COMMAND_COST_TYPE_FP) {
            line += ", " + std::to_string(list->m_SelectCost) + " " + Words("FP");
        } else if (list->m_SelectCostType == menus::COMMAND_COST_TYPE_STAR_POWER) {
            line += ", " + std::to_string(list->m_SelectCost) + " " + Words("Star Power");
        }
        return line + ". " + Game(list->m_Help);
    }
    auto* ring = manager->getUI<menus::UIRingCommand>();
    if (ring != nullptr && ring->m_State == menus::RING_COMMAND_STATE_OPEN && (command->m_Flags & COMMAND_FLAG_RING) != 0 && ring->m_Items != nullptr) {
        const BTLUNIT* unit = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
        const CommandCursor& cursor = unit != nullptr && unit->m_KindId != UNITKIND_MARIO ? command->m_PartyActClass : command->m_MarioActClass;
        return cursor.m_Index >= 0 && cursor.m_Index < cursor.m_Num ? Game(ring->m_Items[cursor.m_Index].m_Layout) : std::string();
    }
    return std::string();
}

/** ", asleep, poisoned", or nothing. */
std::string GetStatuses(BTLUNIT* unit) {
    static const struct {
        s32 status;
        const char* word;
    } WORDS[] = {
        {STATUS_SLEEP, "asleep"},           {STATUS_STAN, "immobilized"},     {STATUS_GURUGURU, "dizzy"},
        {STATUS_POISON, "poisoned"},        {STATUS_CONFUSION, "confused"},   {STATUS_BIRIBIRI, "electrified"},
        {STATUS_DODGE, "dodgy"},            {STATUS_FIRE, "burned"},          {STATUS_FREEZE, "frozen"},
        {STATUS_BIG, "huge"},               {STATUS_SMALL, "tiny"},           {STATUS_TUYOTUYO, "attack up"},
        {STATUS_YOWAYOWA, "attack down"},   {STATUS_HARD, "defense up"},      {STATUS_SOFT, "defense down"},
        {STATUS_CHARGE, "charged"},         {STATUS_OVERTURN, "flipped"},     {STATUS_TRANS, "invisible"},
        {STATUS_QUICK, "fast"},             {STATUS_SLOW, "slow"},            {STATUS_COUNTER, "payback"},
        {STATUS_BOMB_COUNTER, "hold fast"}, {STATUS_REGENERATION_HP, "HP regen"}, {STATUS_REGENERATION_FP, "FP regen"},
    };
    std::string text;
    for (const auto& word : WORDS) {
        if (unit->checkStatus(word.status)) {
            text += ", " + Words(word.word);
        }
    }
    return text;
}

int s_ShownFrames = 0;

bool ReadStatus() {
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active || g_BattleWork->getMario() == nullptr) {
        return false;
    }
    ::ui::hud::StatusValues values;
    ::ui::hud::GetStatusValues(&values);
    BTLUNIT* mario = g_BattleWork->getMario();
    BTLUNIT* partner = g_BattleWork->getParty();
    std::vector<std::string> lines;
    lines.push_back(Fill("Mario: %d of %d HP, %d of %d FP%s.", mario->m_Hp, mario->m_MaxHp, mario->getFp(), values.maxFp, GetStatuses(mario).c_str()));
    if (partner != nullptr) {
        const std::string name = ToUtf8(battle_info::GetUnitName(partner));
        lines.push_back(partner->m_Hp > 0 ? Fill("%s: %d of %d HP%s.", name.c_str(), partner->m_Hp, partner->m_MaxHp, GetStatuses(partner).c_str())
                                          : Fill("%s is down.", name.c_str()));
    }
    if (values.maxAp >= 100) {
        lines.push_back(Fill("Star Power: %d of %d.", values.ap / 100, values.maxAp / 100));
    }
    std::vector<BTLUNIT*> enemies;
    // (a part of a boss that isn't one to aim at, nor seen: the boss's other parts say it)
    const auto isUnseen = [](const BTLUNIT* unit) {
        return (unit->m_Attribute & wld::btl::unit::UNITATTR_Noncombatant) != 0 &&
               (unit->m_Attribute & (wld::btl::unit::UNITATTR_Hide | wld::btl::unit::UNITATTR_DispOff)) != 0;
    };
    for (s32 i = 0; i < BTLUNIT_MAX; i++) {
        BTLUNIT* unit = g_BattleWork->m_Units[i];
        if (unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER && unit->m_Hp > 0 && !battle_info::IsDead(unit) &&
            !isUnseen(unit)) {
            enemies.push_back(unit);
        }
    }
    std::stable_sort(enemies.begin(), enemies.end(), [](const BTLUNIT* a, const BTLUNIT* b) { return a->m_Position.get_x() < b->m_Position.get_x(); });
    lines.push_back(enemies.empty() ? Words("No enemies left.") : enemies.size() == 1 ? Words("One enemy:") : Fill("%d enemies:", static_cast<int>(enemies.size())));
    std::string said, shown;
    for (const std::string& line : lines) {
        said += (said.empty() ? "" : " ") + line;
    }
    // Written, two of a kind that are as well off are one line, "x2" beside the name.
    std::vector<std::pair<std::string, int>> kinds;
    std::vector<BTLUNIT*> firsts;
    const auto tell = [](BTLUNIT* unit, const std::string& name) {
        return battle_info::IsHpShown(unit) ? Fill("%s, %d of %d HP%s.", name.c_str(), unit->m_Hp, unit->m_MaxHp, GetStatuses(unit).c_str())
                                            : Fill("%s, HP not known%s.", name.c_str(), GetStatuses(unit).c_str());
    };
    for (BTLUNIT* unit : enemies) {
        const std::string words = tell(unit, ToUtf8(battle_info::GetUnitName(unit)));
        said += " " + words;
        const auto same = std::find_if(kinds.begin(), kinds.end(), [&](const auto& kind) { return kind.first == words; });
        if (same != kinds.end()) {
            same->second++;
        } else {
            kinds.push_back({words, 1});
            firsts.push_back(unit);
        }
    }
    for (size_t i = 0; i < kinds.size(); i++) {
        lines.push_back(kinds[i].second == 1 ? kinds[i].first : tell(firsts[i], ToUtf8(battle_info::GetUnitName(firsts[i])) + " x" + std::to_string(kinds[i].second)));
    }
    for (const std::string& line : lines) {
        shown += (shown.empty() ? "" : "\n") + line;
    }
    portSpeechSay(said.c_str());
    pce::game_ui::ShowHelp(pce::features::ToWide(shown));
    s_ShownFrames = 90 + static_cast<int>(shown.size()) * 2;  // (about 15 letters a second to read it, 3 seconds at the least)
    fprintf(stderr, "[battle status] %s\n", said.c_str());
    return true;
}

pce::features::EachFrame s_Frame([] {
    static const bool s_IsSet = [] {
        portBindingsSetHandler(PORT_BIND_BATTLE_STATUS, [](int, int isRepeat) { return isRepeat == 0 && ReadStatus() ? 1 : 0; });
        return true;
    }();
    (void)s_IsSet;
    const bool isInBattle = g_BattleWork != nullptr && g_BattleWork->m_Active;
    if (s_ShownFrames > 0 && (--s_ShownFrames == 0 || !isInBattle)) {
        s_ShownFrames = 0;
        pce::game_ui::HideHelp();
    }
    Say(isInBattle && s_Read.Get() == READ_ALL ? GetMenu() : std::string());
});

}  // namespace

bool pce::speech::ReadBattle() { return ReadStatus(); }
