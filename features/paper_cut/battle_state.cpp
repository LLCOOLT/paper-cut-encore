// What Paper Cut's own code asks about battles and speech (port/include/port/overlay_place.h, battle_aids.h, battlex.h,
// party.h), answered with this game's battle and its message windows.
#include <stdio.h>

#include "coop/coop.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "port/battle_aids.h"
#include "port/battlex.h"
#include "port/overlay_place.h"
#include "port/party.h"
#include "ui/hud/hud.h"
#include "ui/hud/message_window.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/work.h"

namespace {

/** What somebody says, a sign or a page is on the picture. */
bool IsWindowOpen() {
    if (msg::g_Manager != nullptr) {
        for (const msg::Message& message : msg::g_Manager->m_Messages) {
            if (message.m_Label[0] != '\0' && message.m_State >= msg::Message::STATE_OPEN && message.m_State != msg::Message::STATE_FINISH) {
                return true;
            }
        }
    }
    if (ui::hud::g_MessageWindowManager == nullptr) {
        return false;
    }
    for (const ui::hud::MessageWindow& window : ui::hud::g_MessageWindowManager->m_Windows) {
        if ((window.m_Flags & ui::hud::MessageWindow::FLAG_OPEN) != 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

extern "C" {

int portSpeechWindowUp(void) { return IsWindowOpen(); }

int portBattleBubbleUp(void) { return pce::hud::IsInBattle() && IsWindowOpen(); }

int portBattleHudDown(void) {
    if (!pce::hud::IsInBattle() || wld::btl::g_BattleWork == nullptr) {
        return 0;
    }
    if (wld::btl::BattleGetSeq(wld::btl::g_BattleWork, wld::btl::SEQ_END) != 0) {
        return 1;  // Star Points and the results
    }
    // An action command waits or runs (from 1000 on it closes).
    const wld::btl::ACWork* const command = wld::btl::g_BattleWork->m_AC;
    if (command != nullptr && command->m_Step > 0 && command->m_Step < 1000) {
        return 1;
    }
    // A list of attacks, items or tactics reaches up to where the notices are.
    const wld::btl::CommandWork* const choice = wld::btl::g_BattleWork->m_Command;
    if (choice != nullptr && pce::coop::IsChoosingCommand() && choice->m_State >= wld::btl::COMMAND_STATE_WEAPON_OPEN) {
        return 1;
    }
    // The game closes Mario's status window for an attack and opens it again after.
    return (ui::hud::g_StatusWork.flags & (ui::hud::STATUS_OPENING | ui::hud::STATUS_OPEN_PENDING | ui::hud::STATUS_OPENED)) == 0;
}

// (portBattlexEnemyName: fights_numbers.cpp)

// (portBattlexSetUserVariants: features/enemy_maker, which looks at the list every frame)
unsigned portBattlexRefresh(void) { return 0; }

// Missing: the place of the button that swaps the two on a touch screen.
int portBattleSwapRect(float[4]) { return 0; }

}  // extern "C"
