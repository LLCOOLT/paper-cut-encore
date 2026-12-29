// One practice battle with a badge of the shop on, before it is bought. Nothing of the battle is kept.
#include <stdio.h>

#include <memory>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "badge_try/badge_try.h"
#include "encore/badge_try.h"
#include "encore/features.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "pages/pages.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/constants.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace {

// A battle of Petal Meadows with a Goomba in it: the practice takes its place and that Goomba alone.
const char AREA[] = "hei";
const char BATTLE[] = "hei_02_03_off_1";
const char DUMMY[] = "クリボー";
const s32 DUMMY_HP = 99;

struct Practice {
    std::string item;
    pouch::PouchData pouch;
    pouch::Switch flags;
    wld::btl::BattleSetGroup group;
    wld::btl::BattleSetUnit unit;
};
std::unique_ptr<Practice> s_Practice;
std::string s_Item;
as::ScriptHandle s_Script;
as::ContextHandle s_Ask, s_Buy;

bool IsRunning(const as::ContextHandle& handle) {
    const as::Context* context = handle.get();
    return context != nullptr && context->m_State == as::Context::STATE_RUNNING;
}

std::string GetArea(const std::string& map) { return map.substr(0, map.find('_')); }

/** Puts the player's file back as it was. */
void Restore() {
    if (s_Practice != nullptr) {
        wld::btl::data::LoadMapDispos(GetArea(s_Practice->pouch.mapName).c_str());
        *pouch::g_PouchData = s_Practice->pouch;
        *pouch::g_Switch = s_Practice->flags;
        s_Practice.reset();
    }
}

s32 s_Choice = 0;  // 0: nothing, 1: buy the badge, 2: try it first

/** Opens the question. Its page is shown by the script. */
void Ask() {
    as::Context::current()->done();
    s_Choice = 0;
    pages::CloseAll();
    pages::Page page;
    page.text = [] { return pages::GetText("BADGE_TRY_ASK"); };
    page.rows = [] {
        std::vector<pages::Row> rows;
        for (const s32 choice : {1, 2}) {
            rows.push_back({pages::GetText(choice == 1 ? "BADGE_TRY_BUY" : "BADGE_TRY_TRY"), [choice] {
                                s_Choice = choice;
                                pages::Close();
                            }});
        }
        return rows;
    };
    pages::Open(page);
}
s32 GetChoice() {
    as::Context::current()->done();
    return s_Choice;
}

/** Gets Mario and the enemy ready. False: the battle can't be. */
bool Begin(wld::fld::npc::NpcHandle handle) {
    as::Context::current()->done();
    wld::fld::npc::Npc* enemy = handle.get();
    if (enemy == nullptr || s_Practice != nullptr) {
        return false;
    }
    s_Practice.reset(new Practice);
    s_Practice->pouch = *pouch::g_PouchData;
    s_Practice->flags = *pouch::g_Switch;
    wld::btl::data::LoadMapDispos(AREA);
    enemy->m_BattleSetData.m_Group = nullptr;
    enemy->setBattleSetIdDirect(BATTLE);
    const wld::btl::BattleSetGroup* group = enemy->m_BattleSetData.m_Group;
    const wld::btl::BattleSetUnit* unit = nullptr;
    for (s32 i = 0; group != nullptr && i < group->m_UnitNum; i++) {
        if (std::string(group->m_Units[i].m_Kind) == DUMMY) {
            unit = &group->m_Units[i];
        }
    }
    pouch::PouchData* pouch = pouch::g_PouchData;
    if (unit == nullptr || !pouch::AddItem(s_Item.c_str())) {
        fprintf(stderr, "[badge_try] the practice battle can't be made\n");
        return false;
    }
    s_Practice->unit = *unit;
    s_Practice->group = *group;
    s_Practice->group.m_UnitNum = 1;
    s_Practice->group.m_Units = &s_Practice->unit;
    enemy->m_BattleSetData.m_Group = &s_Practice->group;
    enemy->m_BattleSetData.m_Flags |= wld::btl::BATTLESET_FLAG_LOSS_ALLOWED;
    // A new badge comes first in the list. It is worn whatever BP Mario has left: this is only to see what it does.
    pouch->equipBadgeIndex(0);
    pouch->reviseMarioParam();
    pouch->revisePartyParam();
    pouch->hp = pouch->maxHp;
    pouch->fp = pouch->maxFp;
    pouch->ap = pouch->maxAp;
    portDiscoverUsed("badge_try");
    return true;
}

void End() {
    as::Context::current()->done();
    Restore();
}

/** Starts the talk with which the shop sells the badge Mario stands at. */
void Buy() {
    as::Context::current()->done();
    s_Buy = as::g_Manager->createNamedContext("shop_buy", as::g_Manager->findScript("evt_badgeshop"), "void badgeshop::buy_evt()", 0,
                                              wld::fld::RUN_CTRL_SYSTEM, as::CONTEXT_MAIN_THREAD);
}
bool IsBuying() {
    as::Context::current()->done();
    return IsRunning(s_Buy);
}

as::RegisterNamespace s_Namespace("badge_try");
as::RegisterGlobalFunction s_AskFunction("badge_try", asFUNCTION(Ask), "void Ask()");
as::RegisterGlobalFunction s_GetChoiceFunction("badge_try", asFUNCTION(GetChoice), "int GetChoice()");
as::RegisterGlobalFunction s_BeginFunction("badge_try", asFUNCTION(Begin), "bool Begin(npc::Handle enemy)");
as::RegisterGlobalFunction s_EndFunction("badge_try", asFUNCTION(End), "void End()");
as::RegisterGlobalFunction s_BuyFunction("badge_try", asFUNCTION(Buy), "void Buy()");
as::RegisterGlobalFunction s_IsBuyingFunction("badge_try", asFUNCTION(IsBuying), "bool IsBuying()");

// That these numbers can be set in every phase of a battle is not proven.
/** The dummy never falls, and Mario's side has FP and Star Power without end: the practice is over when Mario runs away. */
void Update() {
    if (s_Practice == nullptr) {
        return;
    }
    if (!IsRunning(s_Ask)) {
        Restore();  // the script was stopped, as when the player goes back to the title
        return;
    }
    if (!wld::fld::g_Manager->isBattle() || wld::btl::g_BattleWork == nullptr) {
        return;
    }
    for (wld::btl::unit::BTLUNIT* unit : wld::btl::g_BattleWork->m_Units) {
        if (unit == nullptr) {
            continue;
        }
        if (unit->m_KindId == wld::btl::UNITKIND_MARIO || unit->m_KindId == wld::btl::UNITKIND_PARTY) {
            // Only at the last HP, so that badges for Danger can be seen working too.
            unit->m_Hp = unit->m_Hp == 1 ? unit->m_MaxHp : unit->m_Hp;
            unit->m_Fp = unit->m_MaxFp;
        } else if (unit->m_MaxHp > 0 && unit->m_Hp > 0) {
            unit->m_MaxHp = DUMMY_HP;
            unit->m_Hp = DUMMY_HP;
        }
    }
    pouch::g_PouchData->fp = pouch::g_PouchData->maxFp;
    pouch::g_PouchData->ap = pouch::g_PouchData->maxAp;
}
pages::RegisterFrame s_Update(Update);

}  // namespace

namespace badge_try {
bool IsPractice() { return s_Practice != nullptr; }
}  // namespace badge_try
}  // namespace pce

/** Asked by the game before it saves, as nothing of the practice is kept. */
bool pce_IsBadgePractice() { return pce::badge_try::IsPractice(); }

as::ContextHandle pce_AskBadgeTry(const char* item) {
    using namespace pce;
    if (pce_GetOption("badge_try.on") == 0) {
        return as::ContextHandle();
    }
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("badge_try/badge_try.as");
    }
    if (s_Script.get() == nullptr) {
        return as::ContextHandle();
    }
    s_Item = item;
    s_Ask = as::g_Manager->createNamedContext("badge_try", s_Script, "void badge_try::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
    return s_Ask;
}
