// A card at the start of a battle with a foe that is met only once and isn't in the Tattle Log.

#include <string>
#include <unordered_set>

#include "battle_ui/battle_ui.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "paper_cut/characters_cards.h"
#include "paper_cut/comfort_setting.h"
#include "msg/text_writer.h"
#include "port/discover.h"
#include "port/game_tables.h"
#include "port/party.h"
#include "pouch/pouch.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/command.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"

namespace {

using namespace pce;
using namespace wld::btl;

const pce::paper_cut::Setting s_IsOn("missable_headsup");

const s32 WAIT_FRAMES = 30;  // into the first turn: before it the foes of a story battle talk
const s32 SHOWN_FRAMES = 165;

/** Every boss and every foe that no ordinary fight has, by Paper Cut's list of all fights. */
bool IsMetOnce(const std::string& kind) {
    static const std::unordered_set<std::string> s_Kinds = [] {
        std::unordered_set<std::string> kinds;
        for (int unit = 1; unit < PORT_PARTY_UNITS; unit++) {
            const char* const name = pce::paper_cut::GetEnemyKind(unit);
            if (name != nullptr && portEnemyOneTime(unit) != 0) {
                kinds.insert(std::string("UNITKIND_ENEMY_") + name);
            }
        }
        return kinds;
    }();
    return s_Kinds.count(kind) != 0;
}

s32 s_Frames = 0;  // since the first turn began
s32 s_ShownFrames = 0;

bool IsMissable() {
    for (unit::BTLUNIT* foe : g_BattleWork->m_Units) {
        if (foe == nullptr || foe->m_DataKindId != UNITKIND_ENEMY) {
            continue;
        }
        const ::ui::hud::MonosiriData* data = ::ui::hud::GetMonosiriData(foe->m_KindBase.c_str());
        if (data != nullptr && data->logText != nullptr && !::ui::hud::IsMonosiriDone(foe) && IsMetOnce(foe->m_KindBase.c_str())) {
            return true;
        }
    }
    return false;
}

hud::Updater s_Updater([] {
    if (!hud::IsInBattle()) {
        s_Frames = s_ShownFrames = 0;
        return;
    }
    if (s_ShownFrames > 0) {
        s_ShownFrames--;
    }
    if (g_BattleWork->m_SeqStage < BATTLE_STAGE_TURN) {
        return;
    }
    // Past the ring of commands the battle's own words of the attack stand at its place.
    if (s_ShownFrames > 0 && g_BattleWork->m_Command->m_State > COMMAND_STATE_RING) {
        s_ShownFrames = 0;
    }
    if (++s_Frames == WAIT_FRAMES && s_IsOn.IsOn() && !features::IsModeOn() &&
        pouch::g_PouchData->party[pouch::PARTY_CHRISTINE].joined && IsMissable()) {
        s_ShownFrames = SHOWN_FRAMES;
        portDiscoverUsed("missable_headsup");
    }
});

/** In the window with which the battle explains its commands, over the audience: Mario's commands open above him by then. */
hud::Updater s_Window([] {
    static battle_ui::Mark s_Explain("Batttle_Command_Explain");
    if (s_ShownFrames > 0) {
        s_Explain.set({hud::WIDTH * 0.5f, 915.0f}, 1.0f, 1.0f, {{"Command_Explain_In", 0}, {"Command_Explain_Type_Default", 1}},
                      {{"Txt_Explan", "ACtatsujin_Explain_00", hud::GetText("TATTLE_ALERT_TEXT"), msg::DRAW_FLAG_NONE, 920.0f}});
    }
});

}  // namespace
