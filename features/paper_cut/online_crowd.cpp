// The viewers' commands (port/crowd.h) done in this game's battles. Paper Cut's code reads the chats, and its queue
// (crowd_queue_pc.c) keeps what waits; what a command does is features/crowd_control's audience.
#include <stdio.h>

#include "crowd_control/audience.h"
#include "framework/kit.h"
#include "port/crowd.h"
#include "port/crowd_queue.h"
#include "tool_kit/tools.h"
#include "wld/btl/battle.h"
#include "wld/btl/break_slot.h"

namespace {

namespace crowd = pce::crowd;

static_assert(static_cast<int>(crowd::COMMAND_GIFT) == PORT_CROWD_GIFT && static_cast<int>(crowd::COMMAND_ROCK) == PORT_CROWD_ROCK &&
                  static_cast<int>(crowd::COMMAND_STAR) == PORT_CROWD_STAR && static_cast<int>(crowd::COMMAND_DRAIN) == PORT_CROWD_DRAIN &&
                  static_cast<int>(crowd::COMMAND_BINGO) == PORT_CROWD_BINGO && static_cast<int>(crowd::COMMAND_CHEER) == PORT_CROWD_CHEER &&
                  static_cast<int>(crowd::COMMAND_LEAVE) == PORT_CROWD_LEAVE && static_cast<int>(crowd::COMMAND_JOIN) == PORT_CROWD_JOIN &&
                  static_cast<int>(crowd::COMMAND_COUNT) == PORT_CROWD_COUNT,
              "the commands have the same numbers");

/** No spin of the slot runs, and its message is done. */
bool IsSlotIdle() { return wld::btl::g_BreakSlotWork.m_Phase == 0 && wld::btl::g_BreakSlotWork.m_MsgEvent.get() == nullptr; }

pce::features::EachFrame s_Frame([] {
    if (!pce::tools::IsInBattle() || wld::btl::g_BattleWork == nullptr || wld::btl::g_BattleWork->m_Audience == nullptr) {
        return;
    }
    portCrowdFrameCount();
    if (!crowd::IsAudienceReady()) {
        return;  // a scene, or a stage without rows of seats: the commands wait
    }
    const int command = portCrowdTake(IsSlotIdle() ? 1 : 0);
    if (command >= 0) {
        printf("[crowd] command %d\n", command);
        fflush(stdout);
        crowd::Do(static_cast<crowd::Command>(command));
    }
});

}  // namespace
