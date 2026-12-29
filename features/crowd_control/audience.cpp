#include "audience.h"

#include <algorithm>

#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/break_slot.h"
#include "wld/btl/constants.h"
#include "wld/system.h"

namespace pce {
namespace crowd {
namespace {

using namespace wld::btl;

// As in the GameCube version: a quarter of a crystal star's power, and five of the audience.
const s16 STAR_POWER = 25;
const s32 MEMBERS = 5;

/** Someone holds up `item` to throw it. Most members can't (they sleep, sit at the side...), so many are asked. */
void Throw(const char* item) {
    for (s32 i = 0; i < AUDIENCE_MAX; i++) {
        if (g_BattleWork->m_Audience->itemOn(wld::Irand(AUDIENCE_MAX), item, AUDIENCE_ITEM_MAX, false)) {
            return;
        }
    }
}

void AddStarPower(s16 amount) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    pouch.ap = std::min<s16>(std::max<s16>(pouch.ap + amount, 0), pouch.maxAp);
}

}  // namespace

bool IsAudienceReady() {
    return tools::IsInBattle() && g_BattleWork != nullptr && g_BattleWork->m_Audience != nullptr &&
           g_BattleWork->m_SeqStage >= BATTLE_STAGE_FIRST_ACT &&
           (g_BattleWork->m_BattleFlags & (BATTLEFLAG_END | BATTLEFLAG_BATTLE_ON_AUDIENCE_AREA)) == 0 &&
           (g_BattleWork->m_Audience->m_BaseFlags & (AUDIENCE_BASE_FLAG_LECTURE_MASK | audience::BATTLE_AUDIENCEBASE_FLAG_NO_DRAW)) == 0;
}

bool Do(Command command) {
    AudienceWork* audience = g_BattleWork->m_Audience;
    switch (command) {
    case COMMAND_GIFT: {
        const char* const GIFTS[] = {"ITEM_USE_KINOKO", "ITEM_USE_HONEY_SYRUP", "ITEM_USE_FIRE_FLOWER"};
        Throw(GIFTS[wld::Irand(3)]);
        break;
    }
    case COMMAND_ROCK:
        Throw(wld::Irand(2) != 0 ? "ITEM_TRASH_BRICK" : "ITEM_TRASH_EMPTY_CAN");
        break;
    case COMMAND_STAR:
        AddStarPower(STAR_POWER);
        break;
    case COMMAND_DRAIN:
        AddStarPower(-STAR_POWER);
        break;
    case COMMAND_BINGO:
        // A reel filled while the slot spins or its message shows would hold it up.
        if (g_BreakSlotWork.m_Phase != 0 || g_BreakSlotWork.m_MsgEvent.get() != nullptr) {
            return false;
        }
        for (s32 i = 0; i < BREAKSLOT_REEL_NUM && pouch::g_PouchData->starStones != 0 && g_BreakSlotWork.m_ReelNo < BREAKSLOT_REEL_NUM; i++) {
            BattleBreakSlot_PointInc();
        }
        break;
    case COMMAND_CHEER:
        // The cheer of the star power lesson: the game's own numbers.
        audience->joy(70, 30, 0, 2);
        audience->soundCheer();
        break;
    case COMMAND_LEAVE:
        audience->addNum(-MEMBERS);
        break;
    case COMMAND_JOIN:
        audience->addNum(MEMBERS);
        break;
    default:
        break;
    }
    return true;
}

}  // namespace crowd
}  // namespace pce
