// Quicker moments: the item-get pose, chests, Save Blocks and pipes.

#include <cstring>

#include "as/script.h"
#include "pace/pace.h"
#include "port/explore_aids.h"
#include "sys/system.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace {

using namespace wld::fld;

enum { MOMENT_ITEM, MOMENT_CHEST, MOMENT_SAVE_BLOCK, MOMENT_PIPE };  // portQuickMomentOn's

/** Whether a map object of this kind reacts to Mario just now. A kind is known by its script's name. */
bool IsReacting(bool (*isKind)(const char* script)) {
    if (mobj::g_Manager == nullptr) {
        return false;
    }
    for (wld::chr::Chr& chr : mobj::g_Manager->m_ChrList) {
        mobj::Mobj& object = static_cast<mobj::Mobj&>(chr);
        if (object.m_StateManager == nullptr || object.m_StateManager->m_Current == nullptr ||
            object.m_StateManager->m_Current->m_Id != mobj::MOBJ_STATE_REACTION) {
            continue;
        }
        const as::Script* script = object.m_Script.get();
        if (script != nullptr && isKind(script->m_Name)) {
            return true;
        }
    }
    return false;
}

bool IsSaveBlock(const char* script) { return strstr(script, "BlockSave") != nullptr; }

/** An ordinary chest. The black ones, which talk, keep their own time. */
bool IsChest(const char* script) {
    return strstr(script, "TreasureBox") != nullptr && strstr(script, "BlackTreasureBox") == nullptr;
}

/** Mario goes into a pipe or comes out of one, in the same room too. */
bool IsInPipe() {
    maplink::Manager* links = g_Manager != nullptr ? g_Manager->m_MaplinkManager : nullptr;
    if (links == nullptr) {
        return false;
    }
    maplink::LinkNode* link = nullptr;
    switch (links->m_Step) {
    case maplink::Manager::STEP_ENTER_START:
    case maplink::Manager::STEP_ENTER:
        link = &links->m_EnterLink;
        break;
    case maplink::Manager::STEP_EXIT_START:
    case maplink::Manager::STEP_EXIT:
    case maplink::Manager::STEP_EXIT_ACTION:
    case maplink::Manager::STEP_CANCEL_START:
    case maplink::Manager::STEP_CANCEL:
        link = links->getExitLink();
        break;
    default:
        break;
    }
    if (link == nullptr || link->nameOrNull() == nullptr) {
        return false;
    }
    const s32 type = link->getType();
    return type == maplink::LINK_TYPE_DOKAN || type == maplink::LINK_TYPE_DOKAN_BG;
}

}  // namespace

bool pce::features::IsSaveBlockBusy() { return g_Manager != nullptr && !g_IsInBattle && IsReacting(IsSaveBlock); }

f32 pce::features::GetMomentPace() {
    if (g_Manager == nullptr || g_IsInBattle) {
        return 1.0f;
    }
    // A chest reacts until the lesson on what was in it is over. When the player is to try the move, its time must be the
    // usual one: the Super Boots' second press has a few frames only.
    const auto* mario = player::g_Manager != nullptr ? player::GetMario() : nullptr;
    if (mario != nullptr && mario->m_LectureMode) {
        return 1.0f;
    }
    if ((portQuickMomentOn(MOMENT_ITEM) && (sys::GetActiveSystemFlags() & sys::SYSTEM_FLAG_ITEMGET) != 0) ||
        (portQuickMomentOn(MOMENT_CHEST) && IsReacting(IsChest)) ||
        (portQuickMomentOn(MOMENT_SAVE_BLOCK) && IsReacting(IsSaveBlock)) ||
        (portQuickMomentOn(MOMENT_PIPE) && IsInPipe())) {
        return 2.0f;
    }
    return 1.0f;
}
