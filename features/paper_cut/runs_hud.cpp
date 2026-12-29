// The modes' boxes on the picture (port/mode_hud.h) are Paper Cut's own code, drawn with its kit; here is what they ask of
// this game (port/mode_hud_game.h). ui_kit.cpp runs and draws them with the kit's windows.
#include <dolphin/vi.h>
#include <string.h>

#include <algorithm>

#include "coop/coop.h"
#include "fade/fade.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "port/speech.h"
#include "port/mode_hud.h"
#include "port/mode_hud_game.h"
#include "port/settings.h"
#include "port/ui_kit.h"
#include "port/ui_kit_draw.h"
#include "pouch/pouch.h"
#include "ui/hud/hud.h"
#include "wld/btl/battle.h"
#include "wld/btl/break_slot.h"
#include "wld/btl/work.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/ui/ui_caption.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

namespace {

namespace hud = pce::hud;

const float STATUS_BAR = 150.0f / hud::HEIGHT;  // how far down the status bar comes (as in ui_kit.cpp)
// How far down something comes that the boxes at the right give way to, as if BINGO's cards did, in the kit's units.
const float CARDS_BOTTOM = 72.0f;    // the cards themselves, at the right under the status bar
const float POINTS_BOTTOM = 292.0f;  // at a battle's end "Got Star Points!", its bar and the number at the bar's end
const float RIGHT_EDGE = 304.0f * 4.0f / 3.0f;  // half the picture's width in the kit's units

bool IsFaded() { return fade::g_Manager == nullptr || fade::g_Manager->isBright(fade::CH_Field); }

/** Mario comes into the room or leaves it. */
bool IsChangingRoom() {
    const wld::fld::maplink::Manager* const links = wld::fld::g_Manager->m_MaplinkManager;
    return links == nullptr || links->m_Step != wld::fld::maplink::Manager::STEP_FIELD;
}

/** One of the game's banners is across the battle's top, as at a match with a condition in the Glitz Pit. */
bool IsBannerUp() {
    namespace ui = wld::btl::ui;
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    const ui::UICaption* const caption =
        work->m_UIManager != nullptr ? static_cast<ui::UICaption*>(work->m_UIManager->m_UIs[ui::UI_INDEX_CAPTION].get()) : nullptr;
    return caption != nullptr && caption->m_State == ui::CAPTION_STATE_READY && caption->m_Step != ui::CAPTION_STEP_NONE;
}

bool AreCardsShown() {
    for (const wld::btl::BreakSlotReel& reel : wld::btl::g_BreakSlotWork.m_Reels) {
        if ((reel.m_Flags & wld::btl::BREAKSLOT_REEL_FLAG_DISP) != 0) {
            return true;
        }
    }
    return false;
}

bool IsBattleEnding() { return hud::IsInBattle() && wld::btl::BattleGetSeq(wld::btl::g_BattleWork, wld::btl::SEQ_END) != 0; }

/** What a list's entry or an attack's command does is written low in the middle. */
bool IsHelpUp(bool isChoosing) {
    namespace ui = wld::btl::ui;
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    const ui::UIHelpAC* const help =
        work->m_UIManager != nullptr ? static_cast<ui::UIHelpAC*>(work->m_UIManager->m_UIs[ui::UI_INDEX_HELP_AC].get()) : nullptr;
    return (isChoosing && work->m_Command != nullptr && work->m_Command->m_State >= wld::btl::COMMAND_STATE_WEAPON_OPEN) ||
           (help != nullptr && help->m_State != ui::HELP_AC_STATE_NONE);
}

/** A target is being chosen: the attack's and the enemy's names stand across the battle's top. */
bool IsTargetUp(bool isChoosing) {
    const wld::btl::CommandWork* const choice = wld::btl::g_BattleWork->m_Command;
    return isChoosing && choice != nullptr &&
           (choice->m_State == wld::btl::COMMAND_STATE_TARGET_OPEN || choice->m_State == wld::btl::COMMAND_STATE_TARGET);
}

/** The audience's number, low on the left. */
bool IsAudienceUp() {
    namespace ui = wld::btl::ui;
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    const ui::UIAudience* const audience =
        work->m_UIManager != nullptr ? static_cast<ui::UIAudience*>(work->m_UIManager->m_UIs[ui::UI_INDEX_AUDIENCE].get()) : nullptr;
    return audience != nullptr && audience->m_WindowVisible && pouch::g_PouchData->starStones != 0;
}

}  // namespace

extern "C" {

int portSettingsIsOpen(void);

void portModeHudGameState(PortModeHudState* out) {
    *out = PortModeHudState();
    if (!pce::features::IsInGame() || pouch::g_PouchData == nullptr) {
        out->noGame = 1;
        return;
    }
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    out->battle = work != nullptr && work->m_Active;
    out->field = !out->battle;
    out->fight = hud::IsInBattle();
    out->changing = out->field && IsChangingRoom();
    out->faded = IsFaded();
    out->titleCard = pouch::g_PouchData->mapName.compare(0, 4, "sys_") == 0;
    if (out->fight) {
        out->ending = IsBattleEnding();
        out->commandUp = pce::coop::IsChoosingCommand();
        out->ruleUp = !out->ending && (IsBannerUp() || IsTargetUp(out->commandUp != 0));
        out->lowWindowUp = IsHelpUp(out->commandUp != 0);
    }
    out->holdingBlack = 0;  // (only a run of fights does that, and none runs in this game yet)
    out->menuUp = out->field && portKitStartMenuUp();
    out->speechUp = portSpeechWindowUp() || portSettingsIsOpen() != 0;  // (the settings page covers the picture like a sign)
    // The bar is there or not: how far it is on its way isn't asked, the boxes have their own way in.
    const u16 flags = ui::hud::g_StatusWork.flags;
    out->barOpen = STATUS_BAR;
    out->barNow = (flags & ui::hud::STATUS_OPENING) != 0 && (flags & ui::hud::STATUS_WIN_HIDDEN) == 0 ? STATUS_BAR : 0.0f;
}

int portModeHudGameCalm(void) {
    return pce::features::IsInGame() && !hud::IsInBattle() && !IsChangingRoom() && IsFaded() ? 1 : 0;
}

unsigned portModeHudGameFrames(void) { return VIGetRetraceCount(); }

int portModeHudGameLetters(void) { return portKitRunning(); }

float portModeHudGameTextWidth(const char* gameText) { return portUiTextWidth(gameText, 1.0f); }

void portModeHudGameRoom(PortModeHudRoom* out) {
    *out = PortModeHudRoom();
    out->right = RIGHT_EDGE;
    out->cardsBottom = IsBattleEnding() ? POINTS_BOTTOM : hud::IsInBattle() && AreCardsShown() ? CARDS_BOTTOM : 0.0f;
    if (hud::IsInBattle() && IsAudienceUp()) {
        static const float PLATE[] = {-378.0f, -237.0f, -266.0f, -200.0f};
        out->plate = 1;
        std::copy(PLATE, PLATE + 4, out->plateAt);
    }
    // (The hints for the D-pad are Paper Cut's own, and nothing draws them here.)
}

}  // extern "C"
