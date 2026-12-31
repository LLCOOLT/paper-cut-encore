// The gold that the game gives Mario while he wears the Gold Medal, also without wearing it: Paper Cut's Gold (port/gold_look.h),
// whose switch is on its Wardrobe page. The game gives the medal for the same three complete lists that Paper Cut counts.
#include "framework/kit.h"
#include "port/gold_look.h"
#include "port/savestate.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/model.h"
#include "wld/btl/unit/parts.h"
#include "wld/chr/chr.h"
#include "wld/chr/pera_model.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace gold_look {
namespace {

const char MEDAL[] = "ITEM_BADGE_SUPER_EMBLEM_GOLD";

void SetGold(wld::chr::ModelCtrl* model, bool isGold) {
    wld::chr::pera_model::SetEffectEnable(model, gfx::models::PeraChara::EFFECT_TYPE_GOLD, isGold);
}

void PaintField(bool isGold) {
    // Princess Peach and Bowser stay as they are.
    if (wld::fld::player::Player* player = features::GetPlayer(); player != nullptr && pouch::g_PouchData->side == pouch::SIDE_MARIO) {
        SetGold(&player->m_ModelLoads, isGold);
    }
}

void PaintBattle(bool isGold) {
    for (wld::btl::unit::BTLUNIT* unit : wld::btl::g_BattleWork->m_Units) {
        if (unit == nullptr || unit->m_KindId != wld::btl::UNITKIND_MARIO) {
            continue;
        }
        for (wld::btl::unit::UNITPARTS* part = unit->m_Parts; part != nullptr; part = part->m_Next) {
            if (part->m_Model.get() != nullptr) {
                SetGold(&part->m_Model.get()->m_ModelLoads, isGold);
            }
        }
    }
}

/** Says once that the file has earned it. What it had when it was loaded is no news. */
void TellNews(bool isInGame) {
    static int s_Had = -1;
    if (!isInGame) {
        s_Had = -1;
    } else if (features::IsFieldFree()) {
        const int has = portGoldLookUnlocked();
        if (has != 0 && s_Had == 0) {
            portSaveStateNotice(portTr("Gold unlocked: wear it from the Wardrobe."));
        }
        s_Had = has;
    }
}

// The models are made new on every map and in every battle, so it is said again and again.
void Update() {
    static int s_Frames = 0;
    static bool s_IsOn = false;
    if (++s_Frames % 4 != 0) {
        return;
    }
    const bool isInGame = features::IsInGame() && pouch::g_PouchData != nullptr;
    TellNews(isInGame);
    const bool isOn = isInGame && portGoldLookOn() != 0;
    if (!isInGame || (!isOn && !s_IsOn)) {
        return;
    }
    // One last time after it was turned off: then Mario is gold only if he wears the medal.
    s_IsOn = isOn;
    const bool isGold = isOn || pouch::g_PouchData->equipCheckBadge(MEDAL) > 0;
    if (!wld::fld::g_Manager->isBattle()) {
        PaintField(isGold);
    } else if (wld::btl::g_BattleWork != nullptr) {
        PaintBattle(isGold);
    }
}
features::EachFrame s_Update(Update);

}  // namespace
}  // namespace gold_look
}  // namespace pce

int portGoldLookUnlocked(void) {
    return pce::features::IsInGame() && pouch::g_PouchData != nullptr && pouch::g_PouchData->checkItem(pce::gold_look::MEDAL) != 0;
}

// Missing: the look of Mario's shadow (Paper Cut's reward for Doopliss). Its row isn't in the wardrobe, so nobody has it.
int portShadowLookUnlocked(void) { return 0; }
int portShadowLookChosen(void) { return 0; }
void portShadowLookSet(int) {}
