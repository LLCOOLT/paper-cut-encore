// Save Blocks save at once (Settings, save_no_prompt): the block's question is answered with its first answer, Yes, as soon as
// it stands there. The question itself comes from the block's script, so it can't be left out; it only flashes by.
#include "comfort_setting.h"
#include "framework/kit.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "pace/pace.h"
#include "ui/hud/message_window.h"
#include "ui/hud/selector.h"

namespace {

using ui::hud::Selector;

const pce::paper_cut::Setting s_IsOn("save_no_prompt");

void SayYes(Selector* selector) {
    if (selector == nullptr || selector->m_State != Selector::STATE_CHOOSE || selector->m_Answered || !selector->m_Opened ||
        !selector->m_CellsActive || !selector->m_StateActive) {
        return;
    }
    // Yes or No, with No on B. Anything else (a warning that a save went wrong) is for the player.
    if (selector->m_RowCount != 2 || selector->m_CancelRow != 1) {
        return;
    }
    selector->m_CursorRow = 0;
    selector->m_Cursor = 0;
    selector->m_Answered = true;
    selector->m_State = Selector::STATE_PUSH;
}

pce::features::EachFrame s_Frame([] {
    if (!s_IsOn.IsOn() || !pce::features::IsSaveBlockBusy()) {
        return;
    }
    if (msg::g_Manager != nullptr) {
        for (msg::Message& message : msg::g_Manager->m_Messages) {
            if (message.m_State == msg::Message::STATE_PRINT) {
                message.m_Skip = true;
            }
            SayYes(message.m_Selector);
        }
    }
    if (ui::hud::g_MessageWindowManager != nullptr) {
        for (ui::hud::MessageWindow& window : ui::hud::g_MessageWindowManager->m_Windows) {
            SayYes(window.m_Selector);
        }
    }
});

}  // namespace
