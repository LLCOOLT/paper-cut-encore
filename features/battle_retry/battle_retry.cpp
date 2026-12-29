// Retry this battle: an entry in Tactics AND an instant in-place prompt on defeat that restores the player's
// pre-battle pouch snapshot and restarts the exact encounter immediately.

#include <stdio.h>

#include <algorithm>
#include <cstring>
#include <memory>

#include "adventure_core/core.h"
#include "encore/features.h"
#include "encore/online_battle.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "paper_cut/fights_rules.h"
#include "paper_cut/kit_window.h"
#include "port/ap_native.h"
#include "port/discover.h"
#include "port/settings.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "snd/battle.h"
#include "snd/bgm.h"
#include "snd/snd.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/npc.h"

namespace {

using namespace wld::btl;

struct Before {
    pouch::PouchData pouch;
    pouch::Switch flags;
    BattleSetData battle;  // what the enemies hold
    bool hasEnemy = false;
};
std::unique_ptr<Before> s_Before;
bool s_IsWanted = false;
bool s_PromptOpen = false;
bool s_Dismissed = false;
s32 s_Cursor = 0;  // 0: Retry Battle, 1: Game Over
PortUiOpen s_Ask;
pce::keys::Presses s_Presses;

wld::fld::npc::Npc* GetEnemy() {
    if (pouch::g_PouchData == nullptr) {
        return nullptr;
    }
    return static_cast<wld::fld::npc::Npc*>(pouch::g_PouchData->encount.entry.handle.get());
}

/** Not where a loss has to count: in a hardcore file, with permadeath, or in a battle that others fight too; nor where an
 * Archipelago server keeps what was sent and received meanwhile. */
bool IsAllowed() {
    return portApSessionOn() == 0 && pce::adventure::GetRecord("HARDCORE_ID") == 0 && pce::fights::GetChallenge("challenge_permadeath") == 0 && !pce::fights::IsLegend() && !pce_KeepsPresents();
}

bool IsOnDefeatEnabled() { return pce::fights::GetRule("gameover_retry") != 0; }

bool IsLossAllowedBattle() {
    return g_BattleWork != nullptr && g_BattleWork->m_FieldBattleInfo != nullptr &&
           g_BattleWork->m_FieldBattleInfo->m_SetData != nullptr &&
           (g_BattleWork->m_FieldBattleInfo->m_SetData->m_Flags & BATTLESET_FLAG_LOSS_ALLOWED) != 0;
}

void TriggerRetry() {
    s_PromptOpen = false;
    s_Dismissed = false;
    s_IsWanted = true;
    if (wld::fld::g_Manager != nullptr) {
        wld::fld::g_Manager->m_RequestGameOver = false;
        wld::fld::g_Manager->m_GameOverFrame = 0;
    }
    if (g_BattleWork != nullptr) {
        g_BattleWork->m_BattleFlags |= BATTLEFLAG_INTERRUPT | BATTLEFLAG_END;
    }
}

void TriggerGameOver() {
    s_PromptOpen = false;
    s_Dismissed = true;
    s_IsWanted = false;
    if (wld::fld::g_Manager != nullptr) {
        wld::fld::g_Manager->m_RequestGameOver = true;
        wld::fld::g_Manager->m_GameOverFrame = 1;
    }
}

const int ASK_FRAMES = 300;  // ten seconds: so long the second press on X counts
int s_AskLeft = 0;

/** "Don't offer this again", asked for once more: turns Retry on Game Over off, the same value as its row in the Settings. */
void StopOffering() {
    if (s_AskLeft <= 0) {
        s_AskLeft = ASK_FRAMES;
        portUiSfx(PORT_UI_SFX_MOVE);
        return;
    }
    s_AskLeft = 0;
    if (int* const isOn = portSettingsFind("gameover_retry")) {
        *isOn = 0;
        portSettingsApply();
        portSettingsSave();
    }
    fprintf(stderr, "[battle_retry] Retry on Game Over goes off\n");
    TriggerGameOver();
}

/** Posted in each frame of the question, so that it goes with it. */
void PostStopOffering() {
    s_AskLeft = std::max(s_AskLeft - 1, 0);
    portUiPostNotice("retry-off", PORT_UI_AT_BOTTOM, PORT_UI_ENGLISH,
                     s_AskLeft > 0 ? "{X} again: Retry on Game Over goes off. Settings turns it back on." : "{X}: don't offer this again");
}

pce::keys::Filter s_Filter([] { return s_PromptOpen; }, [](pce::input::PlayerState& pad) {
    const int limit = pce::input::STICK_MAX / 2;
    const uint32_t stick = pad.leftY > limit ? pce::input::Button_Up : pad.leftY < -limit ? pce::input::Button_Down : 0;
    const uint32_t pressed = s_Presses.update(pad.buttons | stick);
    if (pressed & (pce::input::Button_Up | pce::input::Button_Down)) {
        s_Cursor ^= 1;
        portUiSfx(PORT_UI_SFX_MOVE);
    } else if (pressed & pce::input::Button_X) {
        StopOffering();
    } else if (pressed & pce::input::Button_B) {
        TriggerGameOver();
    } else if (pressed & (pce::input::Button_A | pce::input::Button_Plus)) {
        if (s_Cursor == 0) {
            TriggerRetry();
        } else {
            TriggerGameOver();
        }
    }
    pce::keys::KeepAll(pad);
});

pce::hud::Updater s_Updater([] {
    if (!pce::hud::IsInBattle() || g_BattleWork == nullptr || wld::fld::g_Manager == nullptr) {
        s_PromptOpen = false;
        s_Dismissed = false;
        s_AskLeft = 0;
        return;
    }
    if (s_PromptOpen) {
        PostStopOffering();
    }
});

// The question, drawn as Paper Cut's own windows, in the kit's units (y up from the middle of the picture).
const float ASK_WIDTH = 380.0f, ASK_TOP = 90.0f, ASK_HEIGHT = 180.0f, KEY_WIDTH = 200.0f, KEY_HEIGHT = 30.0f, KEY_STEP = 38.0f;

void DrawAsk() {
    const float alpha = portUiDialogFade(&s_Ask, s_PromptOpen, -ASK_WIDTH * 0.5f, ASK_TOP, ASK_WIDTH, ASK_HEIGHT, 0x80);
    if (alpha <= 0.0f) {
        return;
    }
    const auto text = [](const char* label) { return pce::shared::ToUtf8(pce::hud::GetText(label)); };
    const unsigned char shown = static_cast<unsigned char>(255.0f * alpha);
    portUiTitleTab(0.0f, ASK_TOP + 14.0f, 180.0f, text("BATTLE_RETRY_PROMPT_TITLE").c_str(), shown);
    portUiText(0.0f, ASK_TOP - 28.0f, 0.7f, portUiFade(PORT_UI_INK, alpha), PORT_UI_CENTRE, ASK_WIDTH - 40.0f,
               text("BATTLE_RETRY_PROMPT_SUB").c_str());
    const char* const labels[] = {"BATTLE_RETRY_PROMPT_RETRY", "BATTLE_RETRY_PROMPT_GAMEOVER"};
    for (s32 i = 0; i < 2; i++) {
        const float top = ASK_TOP - 74.0f - KEY_STEP * static_cast<float>(i);
        portUiKey(-KEY_WIDTH * 0.5f, top, KEY_WIDTH, KEY_HEIGHT, s_Cursor == i, shown);
        portUiText(0.0f, top - 6.0f, 0.7f, portUiFade(PORT_UI_INK, alpha), PORT_UI_CENTRE, KEY_WIDTH - 16.0f, text(labels[i]).c_str());
    }
    if (s_PromptOpen) {
        portUiCursor(-KEY_WIDTH * 0.5f - 4.0f, ASK_TOP - 74.0f - KEY_STEP * static_cast<float>(s_Cursor) - KEY_HEIGHT * 0.5f);
    }
}

pce::paper_cut::KitWindow s_Window([] { return s_PromptOpen || s_Ask.live || s_Ask.closing; }, DrawAsk);

}  // namespace

/** The field is about to set up a battle. */
void pce_KeepBattleStart() {
    s_IsWanted = false;
    s_PromptOpen = false;
    s_Dismissed = false;
    s_Before.reset();
    if ((pce::fights::GetRule("battle_retry") == 0 && !IsOnDefeatEnabled()) || pce::features::IsModeOn() || !IsAllowed()) {
        return;
    }
    wld::fld::npc::Npc* enemy = GetEnemy();
    if (enemy == nullptr) {
        return;
    }
    s_Before.reset(new Before{*pouch::g_PouchData, *pouch::g_Switch, enemy->m_BattleSetData, true});
}

/** Mario is defeated and the game would go to Game Over now. True: it waits, the player is asked or fights again. */
bool pce_WaitsForRetry() {
    if (s_Dismissed || !IsOnDefeatEnabled() || s_Before == nullptr || pce::features::IsModeOn() || !IsAllowed() ||
        IsLossAllowedBattle()) {
        return false;
    }
    if (!s_PromptOpen && !s_IsWanted) {
        s_PromptOpen = true;
        s_Cursor = 0;
        portUiOpenStart(&s_Ask, 1);
    }
    return true;
}

/** Puts Retry at the end of Tactics, which has `count` entries now. There is room for it. */
s32 pce_AddRetry(CommandOperation* entries, s32 count) {
    if (s_Before == nullptr || pce::fights::GetRule("battle_retry") == 0 || !IsAllowed()) {
        return count;
    }
    CommandOperation& entry = entries[count];
    // "Do nothing" is in no list of the game, so it is free to mean this. The unit just waits, and the battle ends.
    entry.m_Kind = seq::ACT_OPERATION_NO_ACT;
    entry.m_Enable = true;
    entry.m_Disable = 0;
    entry.m_Cost = 0;
    entry.m_Icon = "ICON_ID_BATTLE_PARTY_CHANGE";
    entry.m_Help = "BATTLE_RETRY_HELP";
    strcpy(entry.m_Name, "BATTLE_RETRY_NAME");
    return count + 1;
}

/** The player chose "do nothing" in Tactics. */
void pce_ChooseRetry() {
    if (s_Before != nullptr) {
        s_IsWanted = true;
        g_BattleWork->m_BattleFlags |= BATTLEFLAG_INTERRUPT;
    }
}

/** The battle is over. True once if it is to start again. */
bool pce_TakeRetry() {
    const bool isWanted = s_IsWanted && s_Before != nullptr;
    s_IsWanted = false;
    if (isWanted) {
        portDiscoverUsed("battle_retry");
    }
    return isWanted;
}

/** The battle is cleared away. Puts back the player's file and what the enemies held, and starts the battle's music. */
void pce_RestoreBattleStart() {
    if (s_Before == nullptr) {
        return;
    }
    // The time that was played stays.
    const auto playTime = pouch::g_PouchData->playTime;
    *pouch::g_PouchData = s_Before->pouch;
    pouch::g_PouchData->playTime = playTime;
    *pouch::g_Switch = s_Before->flags;
    if (wld::fld::g_Manager != nullptr) {
        wld::fld::g_Manager->m_RequestGameOver = false;
        wld::fld::g_Manager->m_GameOverFrame = 0;
    }
    wld::fld::npc::Npc* enemy = GetEnemy();
    if (enemy != nullptr && s_Before->hasEnemy) {
        enemy->m_BattleSetData = s_Before->battle;
    }
    // The end of a battle brings back the sounds of the field: they are silenced again, as on the way into a battle.
    snd::envbgm::Mute(0.0f);
    snd::env::Stop(0.0f, false);
    snd::wind::Stop(0.0f);
    snd::PauseFieldSE(0.0f);
    if (g_BattleWork != nullptr && !g_BattleWork->m_ContinueFieldBGM) {
        const char* music = enemy != nullptr ? enemy->m_BattleSetData.m_Bgm : nullptr;
        snd::bgm::Pause(0.0f);
        snd::g_Battle->Play(music != nullptr && *music != '\0' ? music : "BGM_ZAKO_BATTLE1", 0);
    }
    snd::Battle::EnterBattle(0.0f);
}
